// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "wizard_factory/wizard_factory_adapter.h"

#include "generation_defaults.h"
#include "project_generator.h"
#include "settings_store.h"
#include "use_cases/create_project.h"
#include "wizard/debug_page.h"
#include "wizard/pack_device_page.h"
#include "wizard/project_page.h"
#include "wizard/summary_page.h"
#include "wizard/template_page.h"
#include "wizard/toolchain_page.h"

#include <coreplugin/basefilewizard.h>
#include <utils/filepath.h>

#include <QDir>
#include <QFileInfo>

namespace McuPack::Internal {

// 装配方向：ide 认识 ui 的页面类，反过来不成立（ui 里一个 IDE 头都没有）
using Ui::DebugPage;
using Ui::PackDevicePage;
using Ui::ProjectPage;
using Ui::SummaryPage;
using Ui::TemplatePage;
using Ui::ToolchainPage;

WizardFactoryAdapter::WizardFactoryAdapter(App::SettingsStore *settings, QObject *parent)
    : m_settings(settings)
{
    if (parent)
        setParent(parent);   // 基类没有暴露带 parent 的构造函数
    setId(Utils::Id::fromString(QStringLiteral("McuPack.Project")));
    setDisplayName(tr("MCU Pack 工程"));
    setDescription(tr("从 CMSIS-Pack 的器件事实生成一个能直接 cmake --preset debug 的裸机工程。"));
    setCategory(QStringLiteral("MCU"));
    setDisplayCategory(tr("MCU"));
    // 非空 → kind() 判成 ProjectWizard（IWizardFactory 就是这么区分的）
    setSupportedProjectTypes({Utils::Id::fromString(QStringLiteral("McuPack.Project"))});
}

Core::BaseFileWizard *WizardFactoryAdapter::create(const Core::WizardDialogParameters &parameters) const
{
    auto *wizard = new Core::BaseFileWizard(this, parameters.extraValues());
    wizard->setWindowTitle(tr("新建 MCU Pack 工程"));

    auto *projectPage = new ProjectPage(*m_settings, wizard);
    auto *devicePage = new PackDevicePage(*m_settings, wizard);
    auto *templatePage = new TemplatePage(*m_settings, wizard);
    auto *toolPage = new ToolchainPage(*m_settings, wizard);
    auto *debugPage = new DebugPage(*m_settings, wizard);
    auto *summaryPage = new SummaryPage(projectPage, devicePage, templatePage,
                                        toolPage, debugPage, wizard);

    // P2 选中器件 → P3 立刻拿到 RAM 做“栈+堆 ≤ RAM/4”校验
    connect(devicePage, &PackDevicePage::deviceChanged,
            templatePage, &TemplatePage::setDevice);

    wizard->addPage(projectPage);
    wizard->addPage(devicePage);
    wizard->addPage(templatePage);
    wizard->addPage(toolPage);
    wizard->addPage(debugPage);
    wizard->addPage(summaryPage);
    return wizard;
}

Utils::Result<Core::GeneratedFiles> WizardFactoryAdapter::generateFiles(const QWizard *wizard) const
{
    const auto *projectPage = wizard->findChild<const ProjectPage *>();
    const auto *devicePage = wizard->findChild<const PackDevicePage *>();
    const auto *templatePage = wizard->findChild<const TemplatePage *>();
    const auto *toolPage = wizard->findChild<const ToolchainPage *>();
    const auto *debugPage = wizard->findChild<const DebugPage *>();
    if (!projectPage || !devicePage || !templatePage || !toolPage || !debugPage)
        return Utils::make_unexpected(tr("向导页面不完整，无法生成。"));

    App::GenerationRequest req;
    req.packPath = devicePage->packPath();
    req.deviceName = devicePage->deviceName();
    req.outputDir = projectPage->outputDir();
    req.projectName = projectPage->projectName();
    req.force = projectPage->overwrite();

    req.kind = templatePage->kind();
    req.hseHz = templatePage->hseHz();
    req.stackSize = templatePage->stackSize();
    req.heapSize = templatePage->heapSize();
    req.printfUart = templatePage->printfUart();
    req.ledPort = templatePage->ledPort();
    req.ledPin = templatePage->ledPin();
    req.ledActiveLow = templatePage->ledActiveLow();

    // P4 / P5 的数据一律从页面读：设置页只是它们的默认值来源。
    req.gccDir = toolPage->gccDir();
    req.cmsisIncludeDir = m_settings->env().cmsisIncludeDir();
    req.toolchainFile = App::GenerationDefaults::toolchainFile();
    req.optLevelDebug = toolPage->optLevelDebug();
    req.optLevelRelease = toolPage->optLevelRelease();
    req.cStd = toolPage->cStd();
    req.debugBackend = debugPage->backend();
    req.probeSerial = debugPage->probeSerial();
    req.portBase = debugPage->portBase();
    req.freezeWatchdog = debugPage->freezeWatchdog();
    req.flashVerify = debugPage->flashVerify();
    req.debugTimeoutSec = debugPage->debugTimeoutSec();

    if (req.outputDir.isEmpty())
        return Utils::make_unexpected(tr("目录为空。"));
    if (req.packPath.isEmpty() || req.deviceName.isEmpty())
        return Utils::make_unexpected(tr("还没选 pack / 器件。"));

    // 编排交给用例（app/use_cases/create_project）：包括"哪个文件算工程"这条规则，
    // 以前写在这里的回调里，CLI 想打开工程时只能抄一遍。
    const App::CreatedProject created = App::createProject(req);
    if (!created.ok)
        return Utils::make_unexpected(created.error);

    Core::GeneratedFiles files;
    for (const QString &path : std::as_const(created.files)) {
        Core::GeneratedFile file{Utils::FilePath::fromString(path)};
        file.setAttributes(Core::GeneratedFile::CustomGeneratorAttribute
                           | Core::GeneratedFile::ForceOverwrite);
        if (path == created.projectFile)
            file.setAttributes(file.attributes() | Core::GeneratedFile::OpenProjectAttribute);
        files.append(file);
    }

    // 生成器的 warning 不能吞：Qt Creator 会把它当“生成成功但有话要说”
    if (!created.warnings.isEmpty())
        qWarning().noquote() << "[McuPack] wizard:" << created.warnings.join(QStringLiteral("; "));

    return files;
}

Utils::Result<> WizardFactoryAdapter::postGenerateFiles(const QWizard *wizard,
                                                        const Core::GeneratedFiles &files) const
{
    Q_UNUSED(wizard)
    return postGenerateOpenEditors(files);
}

} // namespace McuPack::Internal
