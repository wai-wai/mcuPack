#pragma once

#include <extensionsystem/iplugin.h>

namespace McuPack::Internal {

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
};

} // namespace McuPack::Internal
