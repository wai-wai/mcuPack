#include "mcupackplugin.h"

#include "domain/i18n_util.h"
#include "ide/serial_pane/serial_pane.h"
#include "infra/serial/serial_link.h"

#include "mcupack_version.h"
#include "menu_actions.h"
#include "options_page/options_page_adapter.h"
#include "settings_store.h"
#include "thread_stop.h"
#include "ide/kit_setup/mcu_kit_setup.h"
#include "ide/mcurunconfigurationfactory.h"
#include "wizard_factory/wizard_factory_adapter.h"

#include <coreplugin/icore.h>
#include <coreplugin/iwizardfactory.h>

#include <extensionsystem/pluginmanager.h>

#include <utils/qtcsettings.h>

#include <QDebug>
#include <QCoreApplication>
#include <QLocale>
#include <QPointer>

namespace McuPack::Internal {

// Utils::QtcSettings 是 **私有继承** QSettings（实测传 QSettings* 形参报 C2243），
// 所以设置页与向导只认 App::ISettingsBackend，这里做一层 6 个函数的适配。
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
    if (m_actions)
        m_actions->stopTasks();

    delete m_optionsPage;   // IOptionsPage 不归插件池所有
    m_optionsPage = nullptr;
    delete m_backend;       // SettingsStore 不持有注入的后端
    m_backend = nullptr;
}

// §5.4 规则 5：这个文件**只组装**。菜单动作、文案拼接、弹窗、worker 线程的编排
// 全在 `ide/menu_actions`；结论文本在 `app/use_cases/run_selfcheck` 与 `app/pack_report`。
// `tests/test_layering.cpp::pluginEntryStaysAssemblyOnly()` 会拦住把它们写回来的改动。
ExtensionSystem::IPlugin::ShutdownFlag McuPackPlugin::aboutToShutdown()
{
    // 先摘工厂再停线程：ProjectExplorer 关项目时会问工厂要 creator，
    // 插件池销毁顺序不保证，留着悬空工厂会在退出时被回调。
    if (m_runConfigFactory) {
        ExtensionSystem::PluginManager::removeObject(m_runConfigFactory);
        delete m_runConfigFactory;
        m_runConfigFactory = nullptr;
    }

    // v2.64 M45：串口窗格同样先摘再删（IOutputPane 在插件池里，退出顺序不保证）
    if (m_serialPane) {
        ExtensionSystem::PluginManager::removeObject(m_serialPane);
        delete m_serialPane;
        m_serialPane = nullptr;
    }
    if (m_serialLink) {
        delete m_serialLink;
        m_serialLink = nullptr;
    }

    // 退出路径上先停线程再让插件池销毁我。诊断最坏要跑几十秒（多次 QProcess 探测），
    // 这里等 20 s，超时由 stopThread 用 terminate 收尾。
    if (m_actions)
        m_actions->stopTasks();
    return SynchronousShutdown;
}

void McuPackPlugin::registerSettingsPage()
{
    // §6.13.2：工具 → 选项 → MCU Pack（5 个子页）
    m_optionsPage = new McuPackOptionsPage(m_settings);
}

void McuPackPlugin::initialize()
{
    // 唯一的设置入口：页面、向导、菜单动作共用同一份 SettingsStore
    m_backend = new QtcSettingsBackend(Core::ICore::settings());
    m_settings = new App::SettingsStore(m_backend, this);

    // i18n：按语言设置装 QTranslator。源语言是中文，zh 不用装；en 装插件资源里的
    // mcupack_en.qm（CMake lrelease 产出，qt_add_resources 挂 /i18n 前缀）。
    // 切换语言重启生效（QtC 惯例），translator 挂在 this 上随插件卸载自动摘除。
    const QString uiLang = Domain::resolveUiLanguage(
        m_settings->general().read().language, QLocale::system().name());
    if (uiLang == QStringLiteral("en")) {
        m_translator = new QTranslator(this);
        if (m_translator->load(QStringLiteral(":/i18n/mcupack_en.qm")))
            QCoreApplication::installTranslator(m_translator);
        else {
            // 资源缺失时不静默吞掉：英文界面整段失效时留一条可 grep 的线索
            qWarning().noquote() << QStringLiteral(
                "[McuPack] mcupack_en.qm 加载失败，界面回退中文源语言（期望资源：%1）")
                                     .arg(QStringLiteral(":/i18n/mcupack_en.qm"));
            m_translator->deleteLater();   // 资源缺失时退回源语言
            m_translator = nullptr;   // C7：deleteLater 后立刻脱钩，不留悬空成员
        }
    }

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

    // 菜单与四个动作（实现见 ide/menu_actions）
    m_actions = new MenuActions(m_settings, m_wizardFactory, this);
    m_actions->registerActions();

    // 打开 mcupack 工程时的主动修复（旧版自建 BC 缺构建步骤 → 构建零反应）
    McuKitSetup::installOpenAdoptHook();

    // P0-3：Run 配置工厂。ProjectExplorer 已在 Dependencies 里，initialize() 时它已经启动；
    // 工厂只对目录里有 mcupack/mcu_project.json 的工程造配置（判据在 availableCreators）。
    m_runConfigFactory = new McuRunConfigurationFactory;
    ExtensionSystem::PluginManager::addObject(m_runConfigFactory);
    // 只有 RC 工厂时 Ctrl+R 静默无动作：还需要一个能"跑"这个 RC 的 RunWorkerFactory
    registerRunWorkerFactories();

    // v2.64 M45 串口 printf 终端（§6.6.10）：输出窗格「MCU 串口」。
    // link 归 pane 独占使用、生命周期跟插件走（IOutputPane 本体由插件池收）。
    m_serialSettings = &m_settings->serial();
    m_serialLink = new Infra::QSerialPortLink(this);
    m_serialPane = new Ide::SerialPane(m_serialLink, m_serialSettings, this);
    ExtensionSystem::PluginManager::addObject(m_serialPane);

    // 版本 + 编译时间戳进 General Messages：IDE 里跑的是哪次构建的 DLL，一眼可辨。
    qInfo().noquote() << QStringLiteral("[McuPack] v%1 (built %2)")
                             .arg(QLatin1String(McuPack::kPluginVersion),
                                  QLatin1String(McuPack::kBuildStamp));
    qDebug() << "[McuPack] plugin initialized (wizard + menu + runconfig)";
}

void McuPackPlugin::extensionsInitialized()
{
    qDebug() << "[McuPack] extensionsInitialized";
}

} // namespace McuPack::Internal
