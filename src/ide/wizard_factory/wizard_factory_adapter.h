// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.2 `ide/wizard_factory` → `WizardFactoryAdapter`（v2.32：从 ui/ 搬到这里）。
//
// 为什么搬：`Core::BaseFileWizardFactory` 是 IDE 类型，而 §5.1 规定 IDE 类型只许出现在 ide/。
// 搬过来之后 ui/wizard 只剩 5 个纯 Qt Widgets 页面，一个 IDE 头都不 include。
//
// §6.13.3：新建工程向导的工厂。注册后出现在「文件 → 新建项目」，也由工具菜单直接打开。
// 生成动作只走 ProjectGenerator：本类不写文件内容，只把页面字段拼成 GenerationRequest。
//
// 写盘策略：生成器自己写盘（它已有 force / 冲突检测），这里把结果标记为
// CustomGeneratorAttribute + ForceOverwrite，框架不再重复写、也不再问“覆盖吗”。

#pragma once

#include <coreplugin/basefilewizardfactory.h>

namespace McuPack::App {
class SettingsStore;
}

namespace McuPack::Internal {

class WizardFactoryAdapter : public Core::BaseFileWizardFactory
{
    Q_OBJECT

public:
    explicit WizardFactoryAdapter(App::SettingsStore *settings, QObject *parent = nullptr);

protected:
    Core::BaseFileWizard *create(const Core::WizardDialogParameters &parameters) const override;
    Utils::Result<Core::GeneratedFiles> generateFiles(const QWizard *wizard) const override;
    Utils::Result<> postGenerateFiles(const QWizard *wizard,
                                      const Core::GeneratedFiles &files) const override;

private:
    App::SettingsStore *m_settings = nullptr;
};

} // namespace McuPack::Internal
