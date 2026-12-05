// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.113（M2 收官）：mcupack_debug CLI 的跨 TU 共享声明。ProbeOptions 与
// parseArguments 从 main.cpp 逐字搬到 debug_probe_args.cpp（纯参数层，128 行
// 拖主文件过 800 files 基线）；out()/usage() 从匿名 namespace 提到全局作用域
// 供两 TU 共用（函数体逐字，调用点零改——匿名 namespace 内未限定查找会向外
// 找到全局同名函数）。挂码全留主文件，v291 计数断言不受影响。

#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QTextStream>

class QProcess;

namespace McuPack::Infra { class DebugServerSupervisor; struct GdbSessionOptions; }

// main.cpp 全局函数（v2.113 提升 out/usage 到全局供 args TU 共用）。
QTextStream &out();
void usage();

// v2.116（M3 Fault 解码）：debug_probe_fault TU 的 gdb dump + 解码入口。
// readyPort 由调用方（main.cpp 的 waitServerReady）给，本函数不拉 server，
// 只在各失败分支调 sup.stop()（与搬迁前逐字一致）。
int dumpAndDecodeFault(McuPack::Infra::DebugServerSupervisor &sup,
                       const QString &gdbPath, int readyPort, int timeoutSec);

struct ProbeOptions
{
    QString elfPath;
    QString gdbPath;
    QString targetName;
    QString packPath;
    QString serverExe;
    QString serverArgs;
    QString backendName = QStringLiteral("pyocd");
    QString probeKind;
    QString uidOption;
    int port = 3333;
    int timeoutSec = 30;
    int warmupMs = 800;
    bool noMonitor = false;
    bool noLoad = false;
    bool verify = false;
    bool eraseChip = false;
    bool runAfterFlash = false;            // v2.48 M63-①
    QString resetType = QStringLiteral("auto");   // v2.48 M63-②
    QString connectMode;                         // v2.117：auto/under-reset/pre-reset，空=后端默认
    int speedKhz = 0;                            // v2.115 M3：0=后端默认
    // v2.120（M3 attach CLI 链）：仅连接已运行目标，不下载不复位不停 main。
    // 与 F5 的 F5ConnectOptions::attachOnly / infra 的 GdbSessionOptions::attachOnly
    // 同名同语义。Run 配置的 startMode=attach 时由 debugCommandLine 发 --attach。
    bool attachOnly = false;
    bool dryRun = false;
    // v2.56 M70-③：OTA 两个独立模式（与主流程互斥）
    QString flashImage;
    QString flashAddressText;
    QString readMemoryText;
    QString readOut;
    int readLength = 0;
    bool decodeFault = false;                    // v2.116 M3：读 SCB 区解码 HardFault
};

int parseArguments(const QStringList &args, ProbeOptions *o);

// v2.160（§6.6.19）：--target 订购型号归一化（debug_probe_args TU）。有 --pack 且
// --target 非空时按 M38 的 App::DeviceResolver 三级匹配归一：order-code-prefix
// 命中改写为 pack 器件名 + [target] 人话行；exact 命中保持原样；未命中警示后
// 原样透传（pyOCD 通用目标名 cortex_m 不在 pack 里，不硬拦）。
void normalizeTargetOption(ProbeOptions &o);

// v2.146（A5）：模式完备性校验（--gdb 存在性 + fault/read/主流程各自必填项），
// 从 main.cpp 逐字搬——main.cpp 贴着 800 行 files 基线，A5 统一出口收敛
// 触发"新增超限必须先拆再合"。纯参数层校验，归属 args TU（v2.113 先例）。
// 返回 0 = 通过；非 0 = 已打印人话的退出码。
int validateModeOptions(const ProbeOptions &o);

// v2.153：停 main/--run 会话的烧录预算（毫秒）。真机实测（Air32 CMSIS-DAP +
// pyOCD gdbserver + F103ZE）：--speed 500 时 gdb load 7KB 固件要 112 秒
// （gdbserver 逐包写 flash 比 pyocd commander 直烧慢一个量级），30 秒窗口会把
// load 杀在半路——Flash 留空片、break main 必然落空。--timeout 保持原语义
// （连接/会话基础窗口），含 load 的会话在其上追加本预算；4MHz 下 load 只要
// 16 秒，120 秒余量充足。
constexpr int kGdbLoadSessionBudgetMs = 120000;

// v2.153：--run 会话的收口窗口（debug_probe_flashsession TU）。窗口 = 基础窗口
// + kGdbLoadSessionBudgetMs（loadImage 时）；期间 200ms 步进攒 stdout，一旦
// 看到 load 收尾标志（Transfer rate）再留 2s 给复位运行命令发出，就提前收口
// ——慢速 SWD 不再把 load 杀在半路，快速会话也不必干等满窗。返回是否自然
// 退出（false = 调用方须 kill）；raw 为攒下的原始输出（调用方再 decode）。
bool waitGdbSessionWindow(QProcess &gdb, int baseWindowMs, bool loadImage,
                          QByteArray *raw);

// v2.153：debug_probe_flashsession TU——continue 竞态兜底重试会话。判据在 infra
// 纯函数 debugStopMainNeedsContinueRetry（离线可断言），本函数只做兜底动作：
// 跳过 load 重连重试一次（server 须仍在运行，调用方不得提前 sup.stop()）。
// 返回重试会话的 gdb 输出（含 E062 标记；起不来返回空）。
QString runBreakMainContinueRetry(QProcess &gdb,
                                  McuPack::Infra::GdbSessionOptions gdbOptions,
                                  int timeoutSec);
