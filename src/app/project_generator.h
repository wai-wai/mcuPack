// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.2 / M1 / M24：工程生成器（REG 模板已落地）。
// 输入是“器件事实 + 模板 + 工具链路径”，输出是一个能 `cmake --preset debug` 直接编的工程。
//
// 分层：本模块属于 app（编排），只依赖 domain（事实与规则）与 infra（读 pack）。
// 不做任何 UI，也不认识具体型号 —— 型号差异全部来自 DeviceDescriptor 与 SVD。

#pragma once

#include "template_catalog.h"

#include "freertos_component.h"
#include "lvgl_component.h"

#include "fs/file_writer.h"
#include "partitions.h"
#include "toolchain_probe.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::App {

struct GenerationRequest
{
    QString packPath;      // .pack 文件
    QString deviceName;    // 器件名或订购型号（STM32F103ZE / STM32F103ZET6）
    TemplateKind kind = TemplateKind::Reg;
    QString outputDir;

    QString projectName;   // 空则用器件名小写
    QString gccDir;        // tools/sdk/gcc-12.3（写进 preset 的 MCU_GCC_DIR）
    // 阶段四 T4.4：工具链 profile id（gcc-arm / ac6 / iar）。空 = 从
    // toolchainReport.profileId 推导；非 Gcc 时 preset 写方言开关串字段。
    QString toolchainProfileId;
    // A9：工具链能力由调用方探测后传入（向导走 ToolchainProbeTask 异步，CLI 显式同步）。
    // 生成器本身不再起进程——toolchainProbed=false 时保持历史默认（nano/nosys 都开）。
    Infra::ToolchainReport toolchainReport;
    bool toolchainProbed = false;
    // v2.136（F6-1）：再生成时由工程 JSON 的 tool.useNano/useNosys 显式还原。
    // 默认 false = 走既有探测/未探测默认逻辑（向导与 CLI 首次生成不用改）。
    // true 时直接使用下面两项，不再从 capabilities 反推——未探测工程会写出
    // useNano=true 但 capabilities=[] 的组合，反推会误把开关翻成 OFF，且
    // release-size preset 变体随之消失。
    bool useNanoNosysFromProject = false;
    bool projectUseNano = true;
    bool projectUseNosys = true;
    QString toolchainFile; // 仓库的 cmake/arm-none-eabi.cmake（会拷进工程）
    QString cmsisIncludeDir; // tools/sdk/cmsis/Include
    QString cubeDir;       // tools/sdk/cube（LL/HAL 模板的 STM32Cube 资产根，空 = 缺失）

    QString cpu = QStringLiteral("cortex-m3"); // pdsc 没写 Pname 时的兜底
    quint32 stackSize = 0x400;
    quint32 heapSize = 0xC00;
    quint32 hseHz = 8000000;   // D24 默认 8 MHz
    bool force = false;        // 目标目录已有文件时是否覆盖

    // 示例代码的 LED 引脚（生成器不再写死 PA5；不同板子 LED 落在哪根脚是事实问题）
    QString ledPort = QStringLiteral("A"); // GPIOA..GPIOG，空 = 不生成 LED 点灯代码
    int ledPin = 5;                        // 0..15
    bool ledActiveLow = false;             // 板子上 LED 阳极接 3.3V 时为 true

    // v2.46-B 外设导入：勾选的外设 key 列表（TemplateCatalog::peripheralCatalog 的 key）。
    // 只对 SPL/LL/HAL 生效；key 不认识或该模板没有的会跳过并记 warning。
    QStringList selectedPeripherals;

    // ---- v2.48 M64：Keil Target/C/C++/Linker 对标的六个配置口（§6.4.3）----
    // M64-① 用户全局宏（Keil C/C++ → Define）：合并进 target_compile_definitions。
    QStringList userDefines;
    // M64-② 用户头目录（Keil Include Paths）：相对工程根，进 target_include_directories。
    QStringList userIncludeDirs;
    // M64-③ 警告等级：none / normal(-Wall) / all(-Wall -Wextra，默认=历史行为) /
    // werror(-Wall -Wextra -Werror)。进 preset 的 MCU_WARN_LEVEL。
    QString warnLevel = QStringLiteral("all");
    // M64-④ RAM 覆写（Keil Target → IRAM1 手改）：0 = 取 pack 默认；
    // >0 只允许**缩小**（给 boot 共享 RAM 留口），超过 pack 容量会被忽略并记 warning。
    quint32 ramSizeOverride = 0;
    // M64-⑤ 第二 RAM 块（Keil Target → IRAM2，如 F4 的 CCM）：勾选后 ld 落 RAM2 区
    // 与 .data2/.bss2 段。器件没有 IRAM2 时忽略并记 warning。
    bool useRam2 = false;
    // M64-⑥ 附加链接参数（Keil Linker → Misc controls）：进 preset 的
    // MCU_EXTRA_LINK_FLAGS；非空时 main.c 追加 .noinit 段用法示例。
    QStringList extraLinkFlags;

    // ---- v2.48 M63：烧录第二期（§6.6.9）----
    // M63-① 下载后复位运行（Keil "Reset and Run" 对标）：true = 烧完复位跑起来，
    // 不停在 main 断点（纯烧录场景）；false = 停 main 断点（调试场景，历史行为）。
    bool runAfterFlash = false;
    // v2.114（M3 attach）：启动方式三态——空 = 老口径（从 runAfterFlash 推导）；
    // halt / run / attach。写入 mcu_project.json 的 debug.startMode，RC Run 页消费。
    QString startMode;
    // M63-② 复位类型细分：auto（默认，不配置）/ hw / sysresetreq / core / vectreset。
    // 只对 J-Link/OpenOCD 生效，pyOCD 无等价（UI 置灰）。
    QString resetType = QStringLiteral("auto");

    // ---- §6.13.4 补齐的 6 个字段（原先只有 CLI 默认值，向导/设置页需要能改）----
    QString optLevelDebug = QStringLiteral("-O0");    // 写进 preset 的 MCU_OPT_LEVEL
    QString optLevelRelease = QStringLiteral("-Os");
    QString cStd = QStringLiteral("gnu11");           // 写进 preset 的 MCU_C_STD（D26）
    // M49：C++ 工程变体——main 换 .cpp、project() 开 CXX、链接跑 __libc_init_array。
    // C++ 标准钉 gnu++17（工具链文件 CMAKE_CXX_FLAGS_INIT），不做第二标准口。
    bool cpp = false;
    QString printfUart = QStringLiteral("USART1");    // syscalls.c 的 _write 走哪个串口；"-" = 关闭
    QString debugBackend = QStringLiteral("pyocd");   // pyocd / jlink / openocd（P0-3 用）
    QString probeSerial;                              // 探针序列号，空 = 自动选（D30）
    QString connectMode;                              // 空/auto = 正常；under-reset / pre-reset（M47）
    int portBase = 3333;                              // GDB Server 起始端口（§6.6.4）
    bool freezeWatchdog = true;                       // 调试时冻结 IWDG（D31 建议③）
    bool flashVerify = true;                          // 烧录后校验
    QString eraseMode = QStringLiteral("sector");     // sector=区域擦除 / chip=全芯片擦除
    int debugTimeoutSec = 30;                         // 调试会话超时（§6.6.4）
    // v2.115（M3 适配器速率）：SWD 时钟 kHz，0 = 后端默认；写 mcu_project.json
    // 的 debug.speedKhz，Run 页与 CLI 共用同一拼装函数。
    int debugSpeedKhz = 0;

    // 空 = 不写进 preset（让 CMake 从 PATH 找 ninja）；非空才会覆盖。
    // 早先这里写死了 D:/Qt/Tools/Ninja/ninja.exe，换台机器就崩，违反 D27。
    QString ninjaPath;

    // 分区布局（boot + app + 参数区，可多个）。空布局 = 单镜像落 IROM1（现状）；
    // 非空时链接脚本改用 buildForLayout，并额外产出 src/partitions.h。
    // 校验规则见 PartitionLayoutValidator：生成时先校验，不合法直接拒绝。
    Domain::PartitionLayout partitions;

    // ---- FreeRTOS 集成（阶段三全链路）----
    // 默认关闭：老工程/老调用方零回归（不写 freertos 段、不拷资产、不改 CMakeLists）。
    // 开启时 spec 生效（内核/heap/时钟/堆/优先级/特性），freertosDir 是本机受控资产根
    //（tools/sdk/freertos，像 cubeDir 一样由调用方传，不硬编码仓库路径、不落 JSON）。
    bool freertosEnabled = false;
    Domain::FreeRtosComponentSpec freertosSpec;
    QString freertosDir;

    // ---- LVGL 集成（全链路线）----
    // 默认关闭：老工程/老调用方零回归（不写 lvgl 段、不拷资产、不改 CMakeLists）。
    // 开启时 spec 生效（版本/分辨率/色深/主题），lvglDir 是本机受控资产根
    //（tools/sdk/lvgl，像 cubeDir 一样由调用方传，不硬编码仓库路径、不落 JSON）。
    bool lvglEnabled = false;
    Domain::LvglComponentSpec lvglSpec;
    QString lvglDir;
};

struct GenerationResult
{
    bool ok = false;
    QString message;
    QStringList files;
    QStringList warnings;
    QString device;
    QString projectName;
    QString coreHeader;
    int interruptCount = 0;
};

class ProjectGenerator
{
public:
    // render：只算不写。文件以（相对路径 + 内容）交还调用方，输出目录非空也不拦 ——
    // 覆盖与否由调用方决定（CLI 在 generate 里拦，IDE 交给 Qt Creator 的覆盖对话框）。
    struct RenderedProject
    {
        bool ok = false;
        QString message;
        QVector<Infra::TextFile> files; // 相对 outputDir 的路径 + 文本；本函数不写盘
        QStringList warnings;
        QString device;
        QString projectName;
        QString coreHeader;
        int interruptCount = 0;
    };

    static RenderedProject render(const GenerationRequest &req);
    static GenerationResult generate(const GenerationRequest &req);
};

} // namespace McuPack::App
