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

#include "fs/file_writer.h"
#include "partitions.h"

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

    // ---- §6.13.4 补齐的 6 个字段（原先只有 CLI 默认值，向导/设置页需要能改）----
    QString optLevelDebug = QStringLiteral("-O0");    // 写进 preset 的 MCU_OPT_LEVEL
    QString optLevelRelease = QStringLiteral("-Os");
    QString cStd = QStringLiteral("gnu11");           // 写进 preset 的 MCU_C_STD（D26）
    QString printfUart = QStringLiteral("USART1");    // syscalls.c 的 _write 走哪个串口；"-" = 关闭
    QString debugBackend = QStringLiteral("pyocd");   // pyocd / jlink / openocd（P0-3 用）
    QString probeSerial;                              // 探针序列号，空 = 自动选（D30）
    QString connectMode;                              // 空/auto = 正常；under-reset / pre-reset（M47）
    int portBase = 3333;                              // GDB Server 起始端口（§6.6.4）
    bool freezeWatchdog = true;                       // 调试时冻结 IWDG（D31 建议③）
    bool flashVerify = true;                          // 烧录后校验
    QString eraseMode = QStringLiteral("sector");     // sector=区域擦除 / chip=全芯片擦除
    int debugTimeoutSec = 30;                         // 调试会话超时（§6.6.4）

    // 空 = 不写进 preset（让 CMake 从 PATH 找 ninja）；非空才会覆盖。
    // 早先这里写死了 D:/Qt/Tools/Ninja/ninja.exe，换台机器就崩，违反 D27。
    QString ninjaPath;

    // 分区布局（boot + app + 参数区，可多个）。空布局 = 单镜像落 IROM1（现状）；
    // 非空时链接脚本改用 buildForLayout，并额外产出 src/partitions.h。
    // 校验规则见 PartitionLayoutValidator：生成时先校验，不合法直接拒绝。
    Domain::PartitionLayout partitions;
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
