#pragma once

#include <extensionsystem/iplugin.h>

#include <QPointer>

namespace McuPack::App {
class SettingsStore;
class EnvironmentCheckTask;
class PackParseTask;
}

namespace McuPack::Ui {
class McuPackWizardFactory;
}

namespace McuPack::Internal {

class McuRunConfigurationFactory;

class McuPackOptionsPage;
class QtcSettingsBackend;

// 插件入口：只做组装（注册动作 / 向导 / 设置页），不承载业务逻辑（§5.4 规则 5）
class McuPackPlugin final : public ExtensionSystem::IPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QtCreatorPlugin" FILE "McuPack.json")

public:
    McuPackPlugin();
    ~McuPackPlugin() final;

    void initialize() final;
    void extensionsInitialized() final;
    // IDE 退出时先把 worker 线程停住：插件销毁会 delete 仍在 run() 里的 QThread → qFatal → abort
    ExtensionSystem::IPlugin::ShutdownFlag aboutToShutdown() final;

private:
    void registerSettingsPage();

    App::SettingsStore *m_settings = nullptr;    // 唯一设置入口，页面与向导共用
    QtcSettingsBackend *m_backend = nullptr;     // 适配 Utils::QtcSettings（它私有继承 QSettings）
    McuPackOptionsPage *m_optionsPage = nullptr; // IOptionsPage 不是 QObject，手工持有
    QPointer<App::EnvironmentCheckTask> m_diagTask;    // M61：诊断在 worker 线程跑，防重复点
    QPointer<App::PackParseTask> m_parseTask;          // M61：解析同一份守卫，别叠线程
    Ui::McuPackWizardFactory *m_wizardFactory = nullptr;  // §6.13.3 新建工程向导
    QPointer<QObject> m_runConfigFactory;                 // P0-3：Run 配置工厂（RunConfigurationFactory 非 QObject）
};

} // namespace McuPack::Internal
