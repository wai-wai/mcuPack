// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// mcupack/mcu_project.json 的读取端（P0-3 的 RunConfiguration 与调试面板吃这份数据）。
// 与生成器的写入端成对：写是 ProjectGenerator，读在这里，两边字段名必须一一对上——
// 所以 test_generator 里有一条"生成 → 再读回来"的闭环用例，改名漏改会立刻红。

#pragma once

#include "freertos_component.h"
#include "lvgl_component.h"

#include <QJsonObject>
#include <QSet>
#include <QString>
#include <QStringList>

namespace McuPack::App {

// mcupack/ 元数据文件的相对路径——生成写盘、IDE 读取、升级/调整分区三端共用，
// 用常量收口（v2.109 D2-L：此前 14 处字面量散落，改名漏一处就是静默坏键）
inline constexpr char kMcuProjectJsonRelPath[] = "mcupack/mcu_project.json";

struct McuProjectDebug
{
    QString backend = QStringLiteral("pyocd");
    QString probeSerial;     // 空 = 自动选（D30）
    QString connectMode;     // 空/auto = 正常；under-reset / pre-reset（M47）
    QString probeKind;       // OpenOCD interface 选型：cmsis-dap/stlink/jlink，空 = cmsis-dap
    int portBase = 3333;
    bool freezeWatchdog = true;
    bool flashVerify = true;
    QString eraseMode = QStringLiteral("sector");  // sector（默认，按扇区）/ chip（全芯片擦除）
    int timeoutSec = 30;
    // v2.48 M63：下载后复位运行（Keil "Reset and Run" 对标）与复位类型细分。
    // resetType 只对 J-Link/OpenOCD 生效，pyOCD 无等价（Run 页置灰）。
    bool runAfterFlash = false;
    QString resetType = QStringLiteral("auto");    // auto/hw/sysresetreq/core/vectreset
    // v2.114（M3 attach）：启动方式三态——空 = 老工程（从 runAfterFlash 推导：
    // true→run / false→halt）；"halt" = 下载停 main；"run" = 下载并复位运行；
    // "attach" = 仅连接已运行目标（不烧录/不擦除/不复位，不停 main）。
    // 保留 runAfterFlash 字段兼容老工程，两者同时存在时以 startMode 为准。
    QString startMode;
    // v2.115（M3 适配器速率）：SWD 时钟 kHz。0 = 不覆盖，各后端用自己的默认
    //（J-Link Commander 仍 4000）；非 0 时按后端方言拼 --frequency / -speed /
    // adapter speed。老工程缺键 → 0，行为逐字节不变。
    int speedKhz = 0;

    // Run 页写回前先比对：值没变就不落盘（aspect 灌值触发的假变更不写 json）
    bool operator==(const McuProjectDebug &other) const
    {
        return backend == other.backend && probeSerial == other.probeSerial
               && connectMode == other.connectMode && probeKind == other.probeKind
               && portBase == other.portBase && freezeWatchdog == other.freezeWatchdog
               && flashVerify == other.flashVerify && eraseMode == other.eraseMode
               && timeoutSec == other.timeoutSec && runAfterFlash == other.runAfterFlash
               && resetType == other.resetType && startMode == other.startMode
               && speedKhz == other.speedKhz;
    }
    bool operator!=(const McuProjectDebug &other) const { return !(*this == other); }
};

struct McuProject
{
    QString projectName;
    QString deviceName;
    QString devicePack;      // "Keil.STM32F1xx_DFP@2.4.0"
    QString devicePackPath;  // pack 绝对路径（pyOCD 需要 --pack 才认 F1 目标）
    QString cpu;
    QString coreHeader;
    QString svdPath;
    QString templateId;      // reg / spl / ll / hal

    QString gccDir;
    QString cStd;
    bool cpp = false;        // M49：C++ 工程变体（toolchain.language == "cpp"）
    QString optLevelDebug;
    QString optLevelRelease;
    QString ldScript;        // "ld/stm32f103ze.ld"

    quint32 stackSize = 0;
    quint32 heapSize = 0;
    quint32 hseHz = 0;
    int interruptCount = 0;

    // v2.61 ⑦「调整分区」：ld 重建参数（生成器 M64-④⑤ 落档，此前只写不读）
    quint32 ramSizeOverride = 0;  // KB，0 = pack 默认
    bool useRam2 = false;

    QString printfUart;
    QString ledPort;
    int ledPin = -1;
    bool ledActiveLow = false;

    // v2.124（M4-1 再生成地基）：写端落盘但此前没有回读的生成参数。
    // 缺键 → 空列表/默认档，老工程兼容；回填 GenerationRequest 与 round-trip 用。
    QStringList selectedPeripherals;   // 顶层 peripherals（v2.46-B 写入）
    QStringList userDefines;           // 顶层 userDefines（M64-① 写入，已净化）
    QStringList userIncludeDirs;       // 顶层 userIncludeDirs（M64-② 写入，已净化）
    QStringList extraLinkFlags;        // 顶层 extraLinkFlags（M64-⑥ 写入）
    QString warnLevel;                 // toolchain.warnLevel（M64-③，缺键用默认 all）

    // v2.136（F6-1）：首次生成探测出的 newlib 开关与留档。写端 project_generator_plan
    // 落 tool.useNano/useNosys/version/capabilities；再生成据此原样还原，避免"未探测
    // 默认 true"覆盖掉「工具链缺 nano.specs」的既有配置（连 release-size preset 都会漂移）。
    // 缺 useNano/useNosys 键 → hasNanoNosysInJson=false，老工程保持历史行为。
    bool useNano = true;
    bool useNosys = true;
    bool hasNanoNosysInJson = false;
    QString toolchainVersion;
    QStringList toolchainCapabilities;

    // FreeRTOS 集成（阶段三）：freertos 段落档。缺段 = 未启用（老工程零回归）。
    bool freertosEnabled = false;
    Domain::FreeRtosComponentSpec freertosSpec;

    // LVGL 集成（全链路）：lvgl 段落档。缺段 = 未启用（老工程零回归）。
    bool lvglEnabled = false;
    Domain::LvglComponentSpec lvglSpec;

    McuProjectDebug debug;

    bool valid = false;
    QString error;

    // 不存在 / 读不开 / 不是 mcupack/1 → valid=false 且 error 有人话
    static McuProject read(const QString &path);
    // v2.167（M7-②）：fallbackName 非空且经 deriveProjectName 净化后合法时，
    // 旧工程缺失的顶层 projectName 用它兜底（v2.22 之前的工程不再硬拒）。
    static McuProject parse(const QByteArray &json,
                            const QString &fallbackName = QString());

    // v2.167（M7-②）：目录名 → 合法工程名。[^A-Za-z0-9_] → _，数字开头前缀 _，
    // 结果为空或全 _（如全中文目录）→ 返回空串（调用方沿用原报错）。
    static QString deriveProjectName(const QString &dirName);

    // v2.46-C「Run 页随时换调试器」：把 debug 段写回 mcupack/mcu_project.json，
    // 其余段原样保留。字段名的唯一来源是 debugSectionToJson——生成器与这里
    // 共用，改名只改一处。失败返回 false 且 error 给人话。
    // F13-1（v2.145）：dirtyKeys 非空时只覆盖这些键（字段级合并，以盘上 debug
    // 段为底）——多 target 工程三套 RC（boot/app_a/app_b）共享同一 json，各 RC
    // 只落自己真正改过的键，兄弟 RC 落盘的其余键不被陈旧缓存整段冲掉；空 = 全
    // 字段写回（调试器设置对话框等"读过就写"的调用方维持旧语义）。
    static bool updateDebug(const QString &path, const McuProjectDebug &debug,
                            QString *error = nullptr,
                            const QSet<QString> &dirtyKeys = QSet<QString>());
};

// v2.70（评审 A19 / P2）：工程 JSON 的数值字段不能再"读到非法值就静默变 0"。
// 旧 toU32 把 stackSize:-1 / "abc" / 1.5 / 4294967296 一律变 0 —— 栈大小 0
// 会进链接脚本，运行期 HardFault 极难定位，而且错误发生在几步之外。
struct U32FieldSpec
{
    const char *key = nullptr;
    quint32 minValue = 0;
    quint32 maxValue = 0;
    quint32 defaultValue = 0;   // 缺键时用（旧工程兼容，不报错）
};

struct U32FieldResult
{
    quint32 value = 0;
    bool ok = true;
    QString error;   // 人话：含 section.key、实际值、允许区间
};

// 纯函数，可离线断言。缺键 → defaultValue；显式值必须是整数、非负且落在
// [minValue, maxValue]，否则 ok=false 且 error 说明怎么改。
U32FieldResult readU32Field(const QJsonObject &object, const U32FieldSpec &spec,
                            const QString &section);

// debug 段 ↔ JSON 的唯一字段映射（生成器写入端与 updateDebug 共用）
QJsonObject debugSectionToJson(const McuProjectDebug &debug);

} // namespace McuPack::App
