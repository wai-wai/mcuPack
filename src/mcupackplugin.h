#pragma once

#include <extensionsystem/iplugin.h>

#include <QPointer>

namespace McuPack::App {
class SettingsStore;
}

namespace McuPack::Internal {

class McuRunConfigurationFactory;
class MenuActions;
class WizardFactoryAdapter;
class McuPackOptionsPage;
class QtcSettingsBackend;

// 插件入口：只做组装（注册动作 / 向导 / 设置页 / Run 配置工厂），不承载业务逻辑（§5.4 规则 5）。
// 「不承载业务逻辑」是可执行的：`tests/test_layering.cpp::pluginEntryStaysAssemblyOnly()`
// 断言这个文件里不出现 QMessageBox / QFileDialog / EnvironmentCheckTask / PackParseTask。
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
    MenuActions *m_actions = nullptr;             // 菜单 + 四个动作 + worker 线程（ide/menu_actions）
    WizardFactoryAdapter *m_wizardFactory = nullptr;      // §6.13.3 新建工程向导（ide 适配器）
    QPointer<QObject> m_runConfigFactory;                 // P0-3：Run 配置工厂
};

} // namespace McuPack::Internal
