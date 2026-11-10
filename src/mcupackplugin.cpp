#include "mcupackplugin.h"

#include "mcupacktr.h"

#include "environment_check.h"
#include "environment_check_task.h"
#include "pack_parse_task.h"
#include "pack_scan_task.h"
#include "options_page/options_page_adapter.h"
#include "settings_store.h"
#include "thread_stop.h"
#include "ide/mcurunconfigurationfactory.h"
#include "wizard_factory/wizard_factory_adapter.h"

#include <coreplugin/actionmanager/actioncontainer.h>
#include <coreplugin/actionmanager/actionmanager.h>
#include <coreplugin/coreconstants.h>
#include <coreplugin/icore.h>
#include <coreplugin/iwizardfactory.h>

#include <extensionsystem/pluginmanager.h>

#include <utils/filepath.h>

#include <utils/id.h>
#include <utils/qtcsettings.h>
#include <utils/store.h>

#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QFileDialog>
#include <QMenu>
#include <QMessageBox>
#include <QThread>

namespace McuPack::Internal {

// Utils::QtcSettings 是 **私有继承** QSettings（实测传 QSettings* 形参报 C2243），
// 所以设置页与向导只认 App::ISettingsBackend，这里做一层 5 个函数的适配。
class QtcSettingsBackend final : public App::ISettingsBackend
{
public:
    explicit QtcSettingsBackend(Utils::QtcSettings *settings)
        : m_settings(settings)
    {}

    QVariant value(const QString &key, const QVariant &fallback = {}) const override
    {
        return m_settings ? m_settings->value(Utils::keyFromString(key), fallback) : fallback;
    }
    void setValue(const QString &key, const QVariant &v) override
    {
        if (m_settings)
            m_settings->setValue(Utils::keyFromString(key), v);
    }
    void remove(const QString &key) override
    {
        if (m_settings)
            m_settings->remove(Utils::keyFromString(key));
    }
    bool contains(const QString &key) const override
    {
        return m_settings && m_settings->contains(Utils::keyFromString(key));
    }
    QStringList allKeys() const override
    {
        return m_settings ? m_settings->allKeys() : QStringList();   // QtcSettings::allKeys 复用 QSettings 的实现
    }
    void sync() override
    {
        if (m_settings)
            m_settings->sync();
    }

private:
    Utils::QtcSettings *m_settings;
};

McuPackPlugin::McuPackPlugin() = default;
McuPackPlugin::~McuPackPlugin()
{
    // 兜底：子对象 QThread 删除前必须已经停下，否则 Qt qFatal 直接 abort IDE。
    App::stopThread(m_diagTask);
    App::stopThread(m_parseTask);

    delete m_optionsPage;   // IOptionsPage 不归插件池所有
    m_optionsPage = nullptr;
    delete m_backend;       // SettingsStore 不持有注入的后端
    m_backend = nullptr;
}

ExtensionSystem::IPlugin::ShutdownFlag McuPackPlugin::aboutToShutdown()
{
    // 先摘工厂再停线程：ProjectExplorer 关项目时会问工厂要 creator，
    // 插件池销毁顺序不保证，留着悬空工厂会在退出时被回调。
    if (m_runConfigFactory) {
        ExtensionSystem::PluginManager::removeObject(m_runConfigFactory);
        delete m_runConfigFactory;
        m_runConfigFactory = nullptr;
    }

    // 退出路径上先停线程再让插件池销毁我。诊断最坏要跑几十秒（多次 QProcess 探测），
    // 这里等 20 s，超时由 stopThread 用 terminate 收尾。
    App::stopThread(m_diagTask);
    App::stopThread(m_parseTask);
    return SynchronousShutdown;
}

void McuPackPlugin::registerSettingsPage()
{
    // §6.13.2：工具 → 选项 → MCU Pack（5 个子页）
    m_optionsPage = new McuPackOptionsPage(m_settings);
}

void McuPackPlugin::initialize()
{
    // P-1 目标：证明“能编译、能加载、能挂菜单”。
    // P0-1 追加：菜单里能真的打开一个 .pack 并解析出器件（读包用 QZipReader，
    // 不依赖外部解压工具，见 infra/pack_archive.h）。
    // P0-2 追加：设置页（唯一 SettingsStore）+「环境诊断」（设置页与菜单同一份检查）。
    m_backend = new QtcSettingsBackend(Core::ICore::settings());
    m_settings = new App::SettingsStore(m_backend, this);
    registerSettingsPage();

    // §6.13.3：新建工程向导。注册进「文件 → 新建项目」，同时给一个菜单直达入口。
    // creator 里用 QPointer，插件被卸载后不会再返回悬空指针。
    m_wizardFactory = new WizardFactoryAdapter(m_settings, this);
    {
        QPointer<WizardFactoryAdapter> factory(m_wizardFactory);
        Core::IWizardFactory::registerFactoryCreator(
            [factory]() -> QList<Core::IWizardFactory *> {
                return factory ? QList<Core::IWizardFactory *>{factory}
                               : QList<Core::IWizardFactory *>{};
            });
    }

    const Utils::Id menuId = "McuPack.Menu";

    Core::ActionContainer *menu = Core::ActionManager::createMenu(menuId);
    menu->menu()->setTitle(Tr::tr("&MCU Pack"));
    Core::ActionManager::actionContainer(Core::Constants::M_TOOLS)->addMenu(menu);

    // 必须用全局 context：绑到自定义 context（如 "McuPack.MainView"）而该 context
    // 从未 activate()，动作会永久处于 disabled，连父菜单都会显示成灰色。
    Core::ActionBuilder newProject(this, "McuPack.NewProject");
    newProject.setText(Tr::tr("新建 MCU Pack 工程…"));
    newProject.setContext(Core::Context(Core::Constants::C_GLOBAL));
    newProject.addToContainer(menuId);
    newProject.addOnTriggered(this, [this] {
        if (!m_wizardFactory)
            return;
        m_wizardFactory->runWizard(Utils::FilePath::fromString(QDir::homePath()),
                                   Utils::Id(), QVariantMap(), true);
    });

    Core::ActionBuilder selfCheck(this, "McuPack.SelfCheck");
    selfCheck.setText(Tr::tr("环境诊断（P0-2）"));
    selfCheck.setContext(Core::Context(Core::Constants::C_GLOBAL));
    selfCheck.addToContainer(menuId);
    selfCheck.addOnTriggered(this, [this] {
        // M61：诊断走 worker 线程。GUI 线程只取一份设置快照，跑 QProcess 的活全在后台；
        // 这样工具缺失、网络盘、杀毒拦截时不会再把整个 IDE 卡住数秒。
        if (m_diagTask) {
            QMessageBox::information(nullptr, Tr::tr("MCU Pack"),
                                     Tr::tr("上一次环境诊断还在进行，请稍等。"));
            return;
        }
        const App::EnvironmentRequest request = App::EnvironmentRequest::from(*m_settings);
        auto *task = new App::EnvironmentCheckTask(request, this);
        m_diagTask = task;
        QApplication::setOverrideCursor(Qt::BusyCursor);
        connect(task, &QThread::finished, this, [this, task] {
            QApplication::restoreOverrideCursor();
            // 结论与落盘文本都来自用例（app/use_cases/run_selfcheck），入口只负责弹窗
            const App::SelfCheckOutcome outcome = task->outcome();
            {
                App::LogOptions log = m_settings->log().read();
                log.lastDiagCheck = outcome.plainText;
                m_settings->log().write(log);
            }
            QMessageBox box(QMessageBox::Information,
                            Tr::tr("MCU Pack 环境诊断"),
                            outcome.plainText,
                            QMessageBox::Ok);
            if (!outcome.ok())
                box.setIcon(QMessageBox::Warning);
            else if (outcome.warnings > 0)
                box.setIcon(QMessageBox::Information);
            box.exec();
            if (m_diagTask == task)
                m_diagTask = nullptr;
            task->deleteLater();
        });
        task->start();
    });

    // 设置页也挂一个菜单入口：工具菜单直达，不必记"选项 → MCU Pack"的路径
    Core::ActionBuilder openSettings(this, "McuPack.OpenSettings");
    openSettings.setText(Tr::tr("设置…（P0-2）"));
    openSettings.setContext(Core::Context(Core::Constants::C_GLOBAL));
    openSettings.addToContainer(menuId);
    openSettings.addOnTriggered(this, [] {
        Core::ICore::showSettings(Utils::Id::fromString(QStringLiteral("McuPack.Environment")),
                                  Utils::Id::fromString(QStringLiteral("McuPack.Settings")));
    });

    Core::ActionBuilder parsePack(this, "McuPack.ParsePack");
    parsePack.setText(Tr::tr("解析 Pack（P0-1 实测）"));
    parsePack.setContext(Core::Context(Core::Constants::C_GLOBAL));
    parsePack.addToContainer(menuId);
    parsePack.addOnTriggered(this, [this] {
        // 与诊断同一条守卫：解析没跑完时再点会叠线程 + 叠外部 tar/unzip 进程
        if (m_parseTask) {
            QMessageBox::information(nullptr, Tr::tr("MCU Pack"),
                                     Tr::tr("上一次 Pack 解析还在进行，请稍等。"));
            return;
        }

        const QString path = QFileDialog::getOpenFileName(
            nullptr, Tr::tr("选择 CMSIS-Pack"), QString(),
            Tr::tr("CMSIS-Pack (*.pack);;所有文件 (*)"));
        if (path.isEmpty())
            return;

        // M61：打开 + 读 pdsc + 解析全在 worker 线程（F4 那种走外部解压的包要 1 秒以上）
        QApplication::setOverrideCursor(Qt::BusyCursor);
        auto *task = new App::PackParseTask(path, this);
        m_parseTask = task;
        connect(task, &QThread::finished, this, [this, task] {
            QApplication::restoreOverrideCursor();
            if (m_parseTask == task)
                m_parseTask = nullptr;
            const App::PackParseResult r = task->result();
            if (!r.error.isEmpty()) {
                QMessageBox::warning(nullptr, Tr::tr("MCU Pack"), r.error);
                task->deleteLater();
                return;
            }

            QStringList lines;
            lines << Tr::tr("pack：%1 %2（vendor=%3）")
                         .arg(r.packName, r.packVersion, r.vendor)
                  << Tr::tr("pdsc：%1（%2 字节）").arg(r.pdsc).arg(r.pdscBytes)
                  << Tr::tr("文件条目：%1").arg(r.entryCount)
                  << Tr::tr("器件数：%1").arg(r.deviceCount)
                  << QString();
            lines << r.deviceSummaries;

            QMessageBox::information(nullptr, Tr::tr("MCU Pack"), lines.join(QLatin1Char('\n')));
            qDebug().noquote() << "[McuPack] parsed" << r.packName << r.packVersion
                               << "devices =" << r.deviceCount;
            task->deleteLater();
        });
        task->start();
    });

    // P0-3：Run 配置工厂。ProjectExplorer 已在 Dependencies 里，initialize() 时它已经启动；
    // 工厂只对目录里有 mcupack/mcu_project.json 的工程造配置（判据在 availableCreators）。
    m_runConfigFactory = new McuRunConfigurationFactory;
    ExtensionSystem::PluginManager::addObject(m_runConfigFactory);

    qDebug() << "[McuPack] plugin initialized (wizard + runconfig)";
}

void McuPackPlugin::extensionsInitialized()
{
    qDebug() << "[McuPack] extensionsInitialized";
}

} // namespace McuPack::Internal
