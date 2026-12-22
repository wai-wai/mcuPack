// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcupacktr.h"
#include "wizard_factory/wizard_factory_adapter.h"

#include "generation_defaults.h"
#include "kit_setup/mcu_kit_setup.h"
#include "project_generator.h"
#include "settings_store.h"
#include "setup_log.h"
#include "use_cases/render_project.h"
#include "wizard/debug_page.h"
#include "wizard/pack_device_page.h"
#include "wizard/partition_page.h"
#include "wizard/project_page.h"
#include "wizard/summary_page.h"
#include "wizard/template_page.h"
#include "wizard/toolchain_page.h"

#include <coreplugin/basefilewizard.h>
#include <projectexplorer/customwizard/customwizard.h>
#include <utils/filepath.h>

#include <QDir>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>
#include <QScreen>
#include <QTimer>
#include <functional>

namespace McuPack::Internal {

// 装配方向：ide 认识 ui 的页面类，反过来不成立（ui 里一个 IDE 头都没有）
using Ui::DebugPage;
using Ui::PackDevicePage;
using Ui::PartitionPage;
using Ui::ProjectPage;
using Ui::SummaryPage;
using Ui::TemplatePage;
using Ui::ToolchainPage;

namespace {

// 用户实测反馈（2026-12-11）：P6 点完成遇到渲染失败（如 APM32E1 选 SPL）时
// QtC 基类的错误框一关，整个向导直接收场，填了六页的配置全没了。拦截 accept：
// 先跑一遍内存渲染，失败就亮错误 + 提供「返回修改」（回到 P3 模板页）/「关闭
// 向导」，向导保持打开。成功才放行基类完整流程（写盘询问 kit 接管不变）。
class McuPackWizard : public Core::BaseFileWizard
{
public:
    // 预检回调：返回空串 = 可以生成；非空 = 错误文案（不关向导）
    std::function<QString()> precheck;

    using Core::BaseFileWizard::BaseFileWizard;

    void accept() override
    {
        const QString error = precheck ? precheck() : QString();
        if (error.isEmpty()) {
            Core::BaseFileWizard::accept();
            return;
        }
        QMessageBox box(QMessageBox::Critical, tr("生成文件失败"), error, QMessageBox::NoButton, this);
        // 注意：不能叫 back/close，会遮蔽 QWizard::back()/close() 槽
        QPushButton *backBtn = box.addButton(tr("返回修改"), QMessageBox::AcceptRole);
        QPushButton *closeBtn = box.addButton(tr("关闭向导"), QMessageBox::DestructiveRole);
        backBtn->setToolTip(tr("回到 P3 模板页改选（模板/器件不匹配是失败首因）；其余页面已填内容不会丢。"));
        box.setDefaultButton(backBtn);
        box.exec();
        if (box.clickedButton() == backBtn) {
            // 生成失败的常见修复点在 P3（模板）与 P2（器件），直接带回那页。
            // QWizard 没有 setCurrentWidget（那是 QStackedWidget 的 API），
            // 只能经 pageIds() 反查模板页 id 后 setCurrentId() 跳页。
            if (auto *tpl = findChild<Ui::TemplatePage *>()) {
                int tplId = -1;
                for (int id : pageIds()) {
                    if (page(id) == static_cast<QWizardPage *>(tpl)) {
                        tplId = id;
                        break;
                    }
                }
                if (tplId >= 0)
                    setCurrentId(tplId);
                else if (currentId() > startId())
                    back();   // QWizard::back()：兜底回上一页
            } else {
                back();
            }
        } else {
            reject();
        }
    }
};

} // namespace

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
    auto *wizard = new McuPackWizard(this, parameters.extraValues());
    wizard->setWindowTitle(tr("新建 MCU Pack 工程"));

    auto *projectPage = new ProjectPage(*m_settings, wizard);
    auto *devicePage = new PackDevicePage(*m_settings, wizard);
    auto *templatePage = new TemplatePage(*m_settings, wizard);
    auto *partitionPage = new PartitionPage(wizard);
    auto *toolPage = new ToolchainPage(*m_settings, wizard);
    auto *debugPage = new DebugPage(*m_settings, wizard);
    auto *summaryPage = new SummaryPage(projectPage, devicePage, templatePage, partitionPage,
                                        toolPage, debugPage, wizard);

    // P2 选中器件 → P3 立刻拿到 RAM 做“栈+堆 ≤ RAM/4”校验；
    // 分区页同样要拿器件事实做代码区校验与预设。
    connect(devicePage, &PackDevicePage::deviceChanged,
            templatePage, &TemplatePage::setDevice);
    connect(devicePage, &PackDevicePage::deviceChanged,
            partitionPage, &PartitionPage::setDevice);

    wizard->addPage(projectPage);
    wizard->addPage(devicePage);
    wizard->addPage(templatePage);
    wizard->addPage(partitionPage);
    wizard->addPage(toolPage);
    wizard->addPage(debugPage);
    wizard->addPage(summaryPage);

    // 用户反馈：向导默认尺寸偏小，P2 的系列/搜索/器件/事实放不下。给一个初始尺寸与
    // 硬下限（QWizard 开页按当前页 hint 缩，全部页面统一口径就不会来回跳）。
    const QRect avail = wizard->screen()->availableGeometry();
    wizard->resize(qMin(980, avail.width() * 9 / 10), qMin(700, avail.height() * 9 / 10));
    wizard->setMinimumSize(qMin(780, avail.width() * 3 / 4), qMin(560, avail.height() * 3 / 4));

    // 预检 = 同一份 generateFiles 逻辑在内存里跑一遍（纯渲染，不写盘）：
    // 失败时 accept 拦截在错误框，向导不关。成功路径基类 accept 会再跑一次
    // generateFiles——渲染是纯内存操作，双跑可接受（SetupLog 多两行日志无害）。
    wizard->precheck = [this, wizard]() -> QString {
        // Result<T> = Utils::expected<T, QString>：error() 直接给文案
        const auto result = generateFiles(wizard);
        if (result)
            return QString();
        return result.error();
    };
    return wizard;
}

Utils::Result<Core::GeneratedFiles> WizardFactoryAdapter::generateFiles(const QWizard *wizard) const
{
    const auto *projectPage = wizard->findChild<const ProjectPage *>();
    const auto *devicePage = wizard->findChild<const PackDevicePage *>();
    const auto *templatePage = wizard->findChild<const TemplatePage *>();
    const auto *partitionPage = wizard->findChild<const PartitionPage *>();
    const auto *toolPage = wizard->findChild<const ToolchainPage *>();
    const auto *debugPage = wizard->findChild<const DebugPage *>();
    if (!projectPage || !devicePage || !templatePage || !partitionPage || !toolPage || !debugPage)
        return Utils::make_unexpected(tr("向导页面不完整，无法生成。"));

    App::GenerationRequest req;
    req.packPath = devicePage->packPath();
    req.deviceName = devicePage->deviceName();
    req.outputDir = projectPage->outputDir();
    req.projectName = projectPage->projectName();

    req.kind = templatePage->kind();
    req.hseHz = templatePage->hseHz();
    req.stackSize = templatePage->stackSize();
    req.heapSize = templatePage->heapSize();
    req.printfUart = templatePage->printfUart();
    req.ledPort = templatePage->ledPort();
    req.ledPin = templatePage->ledPin();
    req.ledActiveLow = templatePage->ledActiveLow();
    req.selectedPeripherals = templatePage->selectedPeripherals();   // v2.46-B
    // FreeRTOS 集成（阶段三）：P3 页勾选即把官方内核编进工程；资产根由环境提供。
    const McuPack::Ui::ComponentSelection comps = templatePage->componentSelection();
    req.freertosEnabled = comps.freertos.enabled;
    req.freertosSpec = comps.freertos.spec;
    req.freertosDir = m_settings->env().toolsRoot() + QStringLiteral("/sdk/freertos");
    // LVGL 全链路：P3 页勾选即把官方图形库编进工程；资产根由环境提供。
    req.lvglEnabled = comps.lvgl.enabled;
    req.lvglSpec = comps.lvgl.spec;
    req.lvglDir = m_settings->env().toolsRoot() + QStringLiteral("/sdk/lvgl");

    // 分区：空布局 = 单镜像（现状）；非法布局在分区页就被拦下，这里拿到即合法。
    req.partitions = partitionPage->partitionLayout();
    req.ramSizeOverride = partitionPage->ramSizeOverride();   // v2.48 M64-④
    req.useRam2 = partitionPage->useRam2();                   // v2.48 M64-⑤

    // P4 / P5 的数据一律从页面读：设置页只是它们的默认值来源。
    req.gccDir = toolPage->gccDir();
    // A9：P4 页的探测跑在后台线程，报告在这里交给生成器；没探测就走历史默认。
    if (toolPage->probed()) {
        req.toolchainProbed = true;
        req.toolchainReport = toolPage->toolchainReport();
    }
    req.ninjaPath = App::GenerationDefaults::resolveNinja(m_settings->env().toolsRoot());
    req.cmsisIncludeDir = m_settings->env().cmsisIncludeDir();
    req.cubeDir = m_settings->env().cubeDir();   // ll/hal 模板用；缺了由生成器门槛拒绝
    req.toolchainFile = App::GenerationDefaults::toolchainFile();
    req.optLevelDebug = toolPage->optLevelDebug();
    req.optLevelRelease = toolPage->optLevelRelease();
    req.cStd = toolPage->cStd();
    req.cpp = toolPage->cppLanguage();                  // v2.63 M49
    req.userDefines = toolPage->userDefines();          // v2.48 M64-①
    req.userIncludeDirs = toolPage->userIncludeDirs();  // v2.48 M64-②
    req.warnLevel = toolPage->warnLevel();              // v2.48 M64-③
    req.debugBackend = debugPage->backend();
    req.probeSerial = debugPage->probeSerial();
    req.connectMode = debugPage->connectMode();
    req.portBase = debugPage->portBase();
    // v2.163：向导的冻结 IWDG 复选框已删（§6.6.22）——固件侧 M48 无条件注入
    // DBGMCU 冻结位，开关 obsolete；固定 true = json 默认值，生成物兼容不变。
    req.freezeWatchdog = true;
    req.flashVerify = debugPage->flashVerify();
    req.eraseMode = debugPage->eraseMode();
    req.debugTimeoutSec = debugPage->debugTimeoutSec();

    if (req.outputDir.isEmpty())
        return Utils::make_unexpected(tr("目录为空。"));
    if (req.packPath.isEmpty() || req.deviceName.isEmpty())
        return Utils::make_unexpected(tr("还没选 pack / 器件。"));

    // 渲染（v2.36）：这里绝不能写盘。Qt Creator 的 promptOverwrite 只看"盘上有没有
    // 这个文件"，谁在它检查前写盘，谁就造出"每次生成必弹覆盖框"——连写进全新空目录
    // 都弹。清单连内容一起交出去，写盘是基类 writeFiles 的事，覆盖与否它逐文件问。
    // 日志落点先定在工程目录：渲染失败也有迹可循。outputDir 已是完整工程目录
    // （ProjectPage::outputDir = base + projectName），不能重复拼接。
    SetupLog::begin(QDir(req.outputDir).absolutePath());
    SetupLog::write(QStringLiteral("[generate] device=%1 hse=%2Hz gccDir=%3 ninja=%4")
                        .arg(req.deviceName)
                        .arg(req.hseHz)
                        .arg(req.gccDir, req.ninjaPath));
    const App::RenderedProjectOutcome rendered = App::renderProject(req);
    if (!rendered.ok) {
        SetupLog::write(Tr::tr("[generate] 渲染失败：%1").arg(rendered.error));
        return Utils::make_unexpected(rendered.error);
    }
    SetupLog::write(Tr::tr("[generate] 渲染成功：%1 个文件").arg(rendered.files.size()));

    Core::GeneratedFiles files;
    for (const App::RenderedFile &file : std::as_const(rendered.files)) {
        Core::GeneratedFile generated{Utils::FilePath::fromString(file.path)};
        // v2.132：字节直写必须 setBinaryContents + setBinary(true) 成对。QtC 的
        // GeneratedFilePrivate::writeContents 只有 binary==true 才走 FileSaver 原样落盘；
        // 否则走 TextFileFormat，其 CRLF 模式对 QString 做 naive 替换 \n→\r\n
        // （qtcreator src/libs/utils/textfileformat.cpp writeFile）——渲染层已带
        // \r\n 的文件被再转一层产出 \r\r\n，再生成时逐行全不同，曾喂出 diff 挂死。
        // 渲染层对模板拼组文件输出 \r\n、对拷贝的 CMSIS 头输出 LF，故此前只有
        // CMakeLists/README/ld 三个模板文件被污染、CMSIS 头反而"正常"。
        generated.setBinaryContents(file.contents.toUtf8());
        generated.setBinary(true);
        // 不能带 CustomGeneratorAttribute：writeFiles 把它当作"自定义向导已自己写好盘"
        // 而跳过写盘，文件就真的一个都不写了。
        if (file.path == rendered.projectFile)
            generated.setAttributes(Core::GeneratedFile::OpenProjectAttribute);
        files.append(generated);
    }

    // 生成器的 warning 不能吞：Qt Creator 会把它当“生成成功但有话要说”
    if (!rendered.warnings.isEmpty())
        qWarning().noquote() << "[McuPack] wizard:" << rendered.warnings.join(QStringLiteral("; "));

    return files;
}

Utils::Result<> WizardFactoryAdapter::postGenerateFiles(const QWizard *wizard,
                                                        const Core::GeneratedFiles &files) const
{
    // M62：自动建/选 MCU Kit 并在工程打开后附加 target，免掉"没有合适套件"的手动配置。
    const auto *toolPage = wizard->findChild<const ToolchainPage *>();
    QString projectFile;
    for (const Core::GeneratedFile &file : files)
        if (file.attributes().testFlag(Core::GeneratedFile::OpenProjectAttribute))
            projectFile = file.filePath().toString();
    if (toolPage && !projectFile.isEmpty()) {
        const QString gccRoot = toolPage->gccDir();
        const QString gdbExe = McuKitSetup::resolveArmGdb(gccRoot);
        const QString ninjaExe = App::GenerationDefaults::resolveNinja(m_settings->env().toolsRoot());
        SetupLog::write(QStringLiteral("[postGenerate] projectFile=%1").arg(projectFile));
        // kit 注册与接管全部挪出同步路径：Finish 立刻返回、工程立即显示，
        // 这些工作在事件循环空闲时做（接管自身还有"等解析结束"保护）。
        QTimer::singleShot(0, this, [gccRoot, gdbExe, ninjaExe, projectFile]() {
            ProjectExplorer::Kit *kit = McuKitSetup::ensureArmKit(gccRoot, gdbExe, ninjaExe);
            if (!kit)
                SetupLog::write(Tr::tr("[postGenerate] ensureArmKit 返回空 kit"));
            McuKitSetup::attachWhenOpened(Utils::FilePath::fromString(projectFile), kit, true);
            SetupLog::write(Tr::tr("[postGenerate] 已挂接工程打开后的 target 接管回调"));
        });
    }
    // 基类默认的 postGenerateOpenEditors 只开文本编辑器，不消费 OpenProjectAttribute ——
    // Qt Creator 20 里整个工程"自动打开"逻辑在 ProjectExplorer 的 postGenerateOpen
    // （CustomProjectWizard 的静态函数，内置工程向导都走它）。
    return ProjectExplorer::CustomProjectWizard::postGenerateOpen(files);
}

} // namespace McuPack::Internal
