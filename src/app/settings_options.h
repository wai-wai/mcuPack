// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 五组设置的**值对象**（v2.33 从 SettingsStore 的 76 个访问器拆出来）。
//
// 为什么拆：§5.4 第 1 条写的是"一个类 > 12 个公有方法必须先拆再合"。SettingsStore
// 一度有 76 个 getter/setter，两两成对、全在同一个类里 —— 读的人要先滚动三屏才能
// 确认"这个键归哪个子页"。
//
// 拆法不是把 76 个方法平均分到 5 个类（那样每个类仍有 15 个），而是**一组设置一个值对象**：
// 取全组只要 1 次 `read()`，写全组只要 1 次 `write()`。每个分组类因此只剩 2~7 个公有方法。
//
// **两类值必须分开（v2.32 踩过这个坑）**：
//   * `read()` 给的是"用户在界面上填的显式值"（键缺失 = 默认值），**不做推导**；
//   * `EnvironmentSettings` 另有 `toolsRoot()` / `packRoots()` / `gccDir()` /
//     `cmsisIncludeDir()` 四个**有效值**访问器，会按工具根推导 —— 业务代码用它，界面用 `read()`。
// 以前两者共用一个 API，结果页面显示推导值、用户点 OK 就把推导值固化成显式值。

#pragma once

#include <QString>
#include <QStringList>

namespace McuPack::App {

// 子页 1：环境与路径（工具根 / pack 根 / 工具链 / CMSIS 头 / 外部工具）
struct EnvironmentOptions
{
    QString toolsRoot;
    QStringList packRoots;
    bool packAutoScan = true;
    QString gccDir;
    QString gccPrefer = QStringLiteral("12.3");
    QString cmsisIncludeDir;
    QString pyocdDir;
    QString jlinkDir;
    QString openocdDir;
    QString aria2Path;
};

// 子页 2：生成默认
struct GenerateOptions
{
    QString defaultTemplate = QStringLiteral("reg");
    quint32 hseHz = 8000000;      // D24
    quint32 stackSize = 0x400;
    quint32 heapSize = 0xC00;
    QString optLevelDebug = QStringLiteral("-O0");
    QString optLevelRelease = QStringLiteral("-Os");
    QString cStd = QStringLiteral("gnu11");          // D26
    bool cppLanguage = false;                        // M49：默认 C；C++ = .cpp + 静态构造
    QString printfUart = QStringLiteral("USART1");
    QString ledPin = QStringLiteral("A5");           // "-" 表示不生成点灯代码
    bool autoBuildAfterGenerate = true;
    bool forceOverwrite = false;
};

// 子页 3：调试与烧录
struct DebugOptions
{
    QString backend = QStringLiteral("pyocd");       // D12
    QString probePreference = QStringLiteral("jlink-first");   // D30
    QString lastProbeSerial;                         // D30「记住上次序列号」：调试页/调试时写、只读展示
    int portBase = 3333;                            // §6.6.4
    bool freezeWatchdog = true;                     // D31
    bool flashVerify = true;
    QString eraseMode = QStringLiteral("sector");    // sector=区域擦除 / chip=全芯片擦除（Keil Utilities 对标）
    int timeoutSec = 30;
    // v2.48 M63：下载后复位运行（Keil "Reset and Run" 对标）与复位类型细分。
    // 只在 CLI / Ctrl+R 烧录链路生效；Run 页可随时改（写 mcu_project.json）。
    bool runAfterFlash = false;
    QString resetType = QStringLiteral("auto");      // auto/hw/sysresetreq/core/vectreset（pyOCD 无等价）
    // A8 断点武装后自动续跑（事件驱动 McuBreakpointArmer）：默认关，用户手动
    // 暂停绝不被顶掉；显式勾上才在停点武装完成后自动 continue
    bool autoResumeAfterArm = false;
};

// 子页 4：网络与下载
struct NetworkOptions
{
    bool offline = false;
    QString proxyMode = QStringLiteral("system");   // system / none / manual
    QString proxyHost;                              // manual 时生效
    int proxyPort = 0;                              // manual 时生效（0 = 未填，回落系统代理）
    // 加速前缀（v2.52 M69-②）：套在 GitHub 类 URL（github.com / objects.githubusercontent.com）
    // 前的镜像前缀，如 "https://ghfast.top/"；空 = 关闭。
    // 历史说明：该键曾存策略枚举（auto/official/github-mirror/manual），v2.52 改存前缀，
    // 老值在 read() 里一律归零（= 关闭），不会误当 URL 用。
    QString mirrorPrefix;
    int concurrent = 4;
    int keepPacksDays = 30;
};

// 子页 5：诊断与日志
struct LogOptions
{
    QString level = QStringLiteral("info");
    int keepDays = 7;
    QString lastDiagCheck;       // 上次自检结论，由诊断写、页面只读
};

// 串口终端（v2.64 M45，§6.6.10）：不在设置子页露出，只做「记住上次选择」的回填档
struct SerialOptions
{
    QString lastPort;                 // 空 = 没连过
    int lastBaud = 115200;
    QString lastDisplayMode = QStringLiteral("text");   // v2.65：text / hex（§6.6.11 定盘 3/5）
    bool showTimestamp = false;   // v2.66：行首本地时间戳（§6.6.12 定盘 1）
    bool autoScroll = true;
};

// 界面语言（i18n）：system = 跟随系统 locale；zh_CN = 中文（源语言，免 .qm）；
// en = 英文（加载 mcupack_en.qm）。切换后重启 IDE 生效。
struct GeneralOptions
{
    QString language = QStringLiteral("system");
};

} // namespace McuPack::App
