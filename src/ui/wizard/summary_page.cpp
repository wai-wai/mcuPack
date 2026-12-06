// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "wizard/summary_page.h"

#include "partitions.h"
#include "core_profile.h"
#include "template_catalog.h"
#include "theme_palette.h"
#include "wizard/debug_page.h"
#include "wizard/pack_device_page.h"
#include "wizard/partition_page.h"
#include "wizard/project_page.h"
#include "wizard/template_page.h"
#include "wizard/toolchain_page.h"

#include <QDir>
#include <QFileInfo>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace McuPack::Ui {

SummaryPage::SummaryPage(ProjectPage *project, PackDevicePage *device, TemplatePage *tpl,
                         PartitionPage *partition, ToolchainPage *tool, DebugPage *debug,
                         QWidget *parent)
    : QWizardPage(parent)
    , m_project(project)
    , m_device(device)
    , m_template(tpl)
    , m_partition(partition)
    , m_toolchain(tool)
    , m_debug(debug)
{
    setTitle(tr("P6 · 汇总"));
    setSubTitle(tr("点「完成」后才会写盘：清单先在内存里渲染，落盘交给 Qt Creator，覆盖前逐文件询问。"));

    m_view = new QTextBrowser(this);
    m_view->setOpenExternalLinks(false);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->addWidget(m_view);
}

void SummaryPage::initializePage()
{
    QStringList lines;
    lines << QStringLiteral("<h3>%1</h3>").arg(tr("将要生成"));

    // ---- 工程 ----
    const QString out = m_project->outputDir();
    lines << QStringLiteral("<b>%1</b> %2").arg(tr("目录："),
                                                QDir::toNativeSeparators(out).toHtmlEscaped());
    if (m_project->projectName().isEmpty())
        lines << tr("工程名：留空 → 用器件名小写");
    else
        lines << tr("工程名：%1").arg(m_project->projectName().toHtmlEscaped());

    const QFileInfo outInfo(out);
    if (outInfo.exists() && !QDir(out).isEmpty() && !m_project->overwrite()) {
        lines << QStringLiteral("<span style='color:%1'>%2</span>")
                     .arg(statusError().name(QColor::HexRgb),
                          tr("冲突：目标目录已有文件，且没有勾选覆盖 → 生成会被拒绝"));
    }

    // ---- 器件 ----
    if (const Domain::DeviceDescriptor *dev = m_device->device()) {
        lines << tr("器件：%1（%2）").arg(dev->name, dev->packName + QLatin1Char('@')
                                                          + dev->packVersion);
        lines << tr("Flash / RAM：%1 KB / %2 KB").arg(dev->codeSizeBytes() / 1024)
                     .arg(dev->dataSizeBytes() / 1024);
    } else {
        lines << QStringLiteral("<span style='color:%1'>%2</span>")
                     .arg(statusError().name(QColor::HexRgb), tr("还没选器件"));
    }

    // ---- 模板与时钟 ----
    App::TemplateSpec spec;
    const QString tpl = App::TemplateCatalog::find(m_template->kind(), &spec)
                            ? spec.displayName
                            : QStringLiteral("?");
    lines << tr("模板：%1；HSE %2 MHz").arg(tpl).arg(m_template->hseHz() / 1000000);
    lines << tr("栈 %1 KB / 堆 %2 KB").arg(m_template->stackSize() / 1024)
                 .arg(m_template->heapSize() / 1024);
    lines << tr("printf：%1").arg(m_template->printfUart() == QLatin1String("-")
                                     ? tr("关闭")
                                     : m_template->printfUart());
    lines << tr("LED：%1").arg(m_template->ledPort() == QLatin1String("-")
                                   ? tr("不点灯")
                                   : QStringLiteral("P%1%2%3")
                                         .arg(m_template->ledPort())
                                         .arg(m_template->ledPin())
                                         .arg(m_template->ledActiveLow() ? tr("（低电平点亮）")
                                                                         : QString()));
    // v2.46-B：外设导入清单（空 = 只用基础集）
    QStringList periphNames;
    for (const QString &key : m_template->selectedPeripherals()) {
        if (const auto m = App::TemplateCatalog::peripheralFor(key))
            periphNames << m->displayName;
    }
    lines << tr("外设导入：%1").arg(periphNames.isEmpty()
                                       ? tr("无（仅基础集）")
                                       : periphNames.join(QStringLiteral("、")));

    // ---- 分区 ----
    const Domain::PartitionLayout layout = m_partition->partitionLayout();
    if (layout.isEmpty()) {
        lines << tr("分区：单镜像（不分区）");
    } else {
        QStringList parts;
        quint32 total = 0;
        for (const auto &p : std::as_const(layout.partitions)) {
            const char *kindName = p.kind == Domain::PartitionKind::Boot
                                       ? "boot"
                                       : (p.kind == Domain::PartitionKind::Param ? "param" : "app");
            parts << QStringLiteral("%1(%2K %3)")
                         .arg(p.name.toHtmlEscaped())
                         .arg(p.size / 1024)
                         .arg(QLatin1String(kindName));
            total += p.size;
        }
        lines << tr("分区：%1；启动镜像 %2，共 %3 KB")
                     .arg(parts.join(QStringLiteral(" + ")), layout.activeImage.toHtmlEscaped())
                     .arg(total / 1024);
    }
    // v2.48 M64-④⑤
    {
        const quint32 ramKb = m_partition->ramSizeOverride() / 1024u;
        lines << tr("RAM：默认取 pack%1；IRAM2：%2")
                     .arg(ramKb > 0 ? tr("（覆写 %1 KB）").arg(ramKb) : QString())
                     .arg(m_partition->useRam2() ? tr("启用（.data2/.bss2）") : tr("不启用"));
    }

    // ---- 工具链 ----
    lines << tr("gcc：%1（%2）")
                 .arg(QDir::toNativeSeparators(m_toolchain->gccDir()),
                      m_toolchain->toolchainReport().ok ? tr("已探测可用")
                                             : (m_toolchain->probed() ? tr("探测不可用")
                                                                      : tr("未探测，生成器会再探一次")));
    lines << tr("优化：debug %1 / release %2；C 标准 %3；语言 %4")
                 .arg(m_toolchain->optLevelDebug(), m_toolchain->optLevelRelease(),
                      m_toolchain->cStd(),
                      m_toolchain->cppLanguage() ? QStringLiteral("C++") : QStringLiteral("C"));
    // v2.48 M64-①②③
    lines << tr("用户宏：%1；头目录：%2；警告等级：%3")
                 .arg(m_toolchain->userDefines().join(QLatin1Char(' ')),
                      m_toolchain->userIncludeDirs().join(QStringLiteral("; ")),
                      m_toolchain->warnLevel());

    // ---- 调试 ----
    // v2.163：冻结看门狗摘出摘要（向导复选框已删，开关 obsolete，§6.6.22）
    lines << tr("调试：%1；端口 %2；超时 %3 s；%4%5")
                 .arg(m_debug->backend())
                 .arg(m_debug->portBase())
                 .arg(m_debug->debugTimeoutSec())
                 .arg(m_debug->flashVerify() ? tr("烧录校验；") : tr("不校验；"))
                 .arg(m_debug->eraseMode() == QLatin1String("chip") ? tr("全芯片擦除")
                                                                    : tr("区域擦除"));

    // ---- 文件 ----
    lines << QStringLiteral("<hr><b>%1</b>").arg(tr("生成器会落盘这些（实际清单以生成结果为准）："));
    const Domain::DeviceDescriptor *devForFiles = m_device->device();
    const Domain::ICoreProfile *profile =
        devForFiles ? Domain::CoreProfileCatalog::forDevice(*devForFiles) : nullptr;
    const QString systemHeader = profile ? profile->systemHeaderName()
                                         : QStringLiteral("system_stm32f10x.h");
    const QString fileList = QStringLiteral(
        "CMakeLists.txt · CMakePresets.json · README.md · cmake/arm-none-eabi.cmake · "
        "ld/&lt;器件&gt;.ld · src/{startup,system_clock,syscalls,main}.c · "
        "include/{器件头, %1, core_*.h, cmsis_*.h} · mcupack/mcu_project.json").arg(systemHeader);
    if (layout.isEmpty())
        lines << fileList;
    else
        lines << QStringLiteral("%1 · <b>src/partitions.h</b>").arg(fileList);
    lines << QStringLiteral("<i>%1</i>")
                 .arg(tr("实际 Flash/RAM 占用要等编译后才知道（生成阶段没有 size 结果），"
                         "所以这里不给预测数字。"));

    m_view->setHtml(lines.join(QStringLiteral("<br>")));
}

} // namespace McuPack::Ui
