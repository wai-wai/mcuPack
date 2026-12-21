// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "debugserver/debug_server_supervisor.h"

#include "mcupacktr.h"

#include "error_codes.h"

#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QHostAddress>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTimer>

namespace McuPack::Infra {

QString debugBackendName(DebugBackend backend)
{
    switch (backend) {
    case DebugBackend::JLink:
        return QStringLiteral("jlink");
    case DebugBackend::OpenOcd:
        return QStringLiteral("openocd");
    case DebugBackend::PyOcd:
        break;
    }
    return QStringLiteral("pyocd");
}

QString debugMonitorResetCommand(DebugBackend backend)
{
    if (backend == DebugBackend::JLink)
        return QStringLiteral("monitor reset 0");   // 0 = 复位延时 0 ms，复位后核心停住
    return QStringLiteral("monitor reset halt");
}

// v2.48 M63-②：复位类型 → 后端方言命令。与 debugMonitorResetCommand 同级（文件顶部的
// 纯函数区），test_debugserver 直接拿返回值断言。
QStringList debugResetTypeCommands(DebugBackend backend, const QString &resetType)
{
    const QString type = resetType.trimmed().toLower();
    if (type.isEmpty() || type == QLatin1String("auto"))
        return {};   // 默认：不配置，走后端自己的复位语义
    QStringList out;
    if (backend == DebugBackend::JLink) {
        // J-Link 复位类型编号：0 = Normal（软复位 SYSRESETREQ）、1 = Core、
        // 2 = Reset pin（硬件）。vectreset 是 Cortex-M 矢量重映射复位，J-Link 无等价。
        if (type == QLatin1String("sysresetreq") || type == QLatin1String("core"))
            out << QStringLiteral("monitor RSetType 0");
        else if (type == QLatin1String("hw"))
            out << QStringLiteral("monitor RSetType 2");
        // vectreset / 未知：空 = 不配置
    } else if (backend == DebugBackend::OpenOcd) {
        // OpenOCD 的 reset_config：sysresetreq / vectreset / srst（硬件）。
        // core 复位在 Cortex-M 上就是 SYSRESETREQ，归并到 sysresetreq。
        if (type == QLatin1String("sysresetreq") || type == QLatin1String("core"))
            out << QStringLiteral("monitor reset_config sysresetreq");
        else if (type == QLatin1String("vectreset"))
            out << QStringLiteral("monitor reset_config vectreset");
        else if (type == QLatin1String("hw"))
            out << QStringLiteral("monitor reset_config srst_only");
        // 未知：空
    }
    // PyOcd：无复位类型等价（gdbserver 不透传 reset 配置），返回空——UI 据此置灰
    return out;
}

// v2.68（评审 A3 / P1）：F5 连接后的命令序列。顺序与旧 factory 拼装逐行对齐：
// 超时/内存映射 → 复位类型 → 全片擦除 → load → 校验 → 复位停住。
// 返回列表而不是拼好的串，是为了让「哪一项没接线」在测试里一眼看得出来。
// v2.114（M3 attach）：attachOnly=true 时只出前两条连接前置，不动目标状态。
int clampRemoteTimeout(int timeoutSec)
{
    if (timeoutSec <= 0)
        return 30;
    return qBound(1, timeoutSec, 600);
}

int clampSpeedKhz(int speedKhz)
{
    if (speedKhz <= 0)
        return 0;   // 0 = 不覆盖：后端默认 / J-Link 4000，老命令行逐字节不变
    return qBound(1, speedKhz, 12000);
}

// B1-1（v2.148）：F5/CLI 共享的 load 前段——复位类型 → 全片擦除。
// 段内容与既有方言函数逐字节同源（B1 复核：两端从未分叉的是内容，分叉的是拼装处）。
QStringList debugPreLoadGdbCommands(DebugBackend backend, const QString &resetType,
                                    bool eraseChip, const QString &deviceName)
{
    QStringList cmds;
    for (const QString &pre : debugResetTypeCommands(backend, resetType))
        cmds << pre;
    if (eraseChip) {
        for (const QString &erase : debugGdbEraseChipCommands(backend, deviceName))
            cmds << erase;
    }
    return cmds;
}

// B1-1：F5/CLI 共享的 load/verify 段——load → compare-sections。
QStringList debugLoadVerifyGdbCommands(bool loadImage, bool verifySections)
{
    QStringList cmds;
    if (loadImage)
        cmds << QStringLiteral("load");
    if (verifySections)
        cmds << QStringLiteral("compare-sections");
    return cmds;
}

QStringList buildF5ConnectCommands(const F5ConnectOptions &o)
{
    QStringList cmds{
        QStringLiteral("set remotetimeout %1").arg(clampRemoteTimeout(o.timeoutSec)),
        QStringLiteral("set mem inaccessible-by-default off"),
    };
    // v2.114（M3 attach）：仅连接模式连上已运行目标即可——load/校验/复位都会
    // 改变目标状态，与"attach 不动目标"的语义冲突，一律不发；擦除/复位类型
    // 前置也跳过。保留两条连接前置（超时 + 内存映射），真机断点/单步照常。
    if (o.attachOnly)
        return cmds;
    // B1-1：load 前段（复位类型 → 全片擦除）与 load/verify 段消费共享纯函数，
    // 输出与旧拼装逐字节一致（回归基线在 test_debugserver 的 F5 baseline 断言）。
    cmds << debugPreLoadGdbCommands(o.backend, o.resetType,
                                    o.eraseMode.compare(QLatin1String("chip"),
                                                        Qt::CaseInsensitive) == 0,
                                    o.deviceName);
    cmds << debugLoadVerifyGdbCommands(true, o.flashVerify);
    // v2.163：复位运行时尾部不发「复位停住」——方言序列（debugResetRunCommands）
    // 由调用方在软启动/DWT/看门注入之后追加；默认 false 输出与旧串逐字节一致
    //（回归基线在 test_debugserver 的 F5 baseline 与 f5RunAfterFlashOmitsResetHalt）。
    if (!o.runAfterFlash)
        cmds << debugMonitorResetCommand(o.backend);
    return cmds;
}

// v2.48 M63-①：烧录后复位运行的命令序列。J-Link 的 monitor reset 只认数字延时
//（v2.40 实证，"halt" 会被 server 拒掉），所以给 "monitor reset 0" + continue；
// OpenOCD 的 reset run 一条命令复位并跑；pyOCD gdbserver 的 monitor reset 复位停住，
// 再 continue 跑起来。
QStringList debugResetRunCommands(DebugBackend backend)
{
    switch (backend) {
    case DebugBackend::JLink:
        return {QStringLiteral("monitor reset 0"), QStringLiteral("continue")};
    case DebugBackend::OpenOcd:
        return {QStringLiteral("monitor reset run")};
    case DebugBackend::PyOcd:
        return {QStringLiteral("monitor reset"), QStringLiteral("continue")};
    }
    return {};
}

// v2.67（评审 A2 / P0）：--run 的成败只看 gdb 输出，不看进程有没有退出。
// 判据顺序刻意是「失败行 → 连接证据 → load 证据 → 成功」：
//   1) 失败行优先，避免输出里同时有 Loading section 和后续 MIS-MATCH 时误报成功；
//   2) 连不上 server 时 gdb 往往只打一行错误，没有 Remote debugging using；
//   3) load 证据用 "Loading section"（gdb 每次下载段都打）或 "Transfer rate"（load 收尾）。
// 关键词不用宽泛的 "error" / "no such file or directory" —— 源码调试信息缺失的
// warning 常带这些词，误判成烧录失败比漏报更烦人。证据不足一律 NoEvidence，
// 由调用方报人话，绝不静默当成功。
FlashRunEvidence evaluateFlashRun(const QString &gdbOutput, bool loadImage)
{
    const QString out = gdbOutput.toLower();

    static const QStringList kFailureMarkers{
        QStringLiteral("mis-match"),              // compare-sections 校验不一致
        QStringLiteral("load failed"),
        QStringLiteral("error writing"),
        QStringLiteral("error erasing"),
        QStringLiteral("cannot access memory"),
        QStringLiteral("remote connection closed"),
        QStringLiteral("target disconnected"),
        QStringLiteral("connection refused"),
        QStringLiteral("could not connect"),
        QStringLiteral("invalid remote reply"),
    };
    for (const QString &marker : kFailureMarkers) {
        if (out.contains(marker))
            return {FlashRunVerdict::Failed,
                    Tr::tr("gdb 输出含失败标记「%1」").arg(marker)};
    }
    // verify（compare-sections）通过时 gdb 是静默的，只有不一致才打 "MIS-MATCH"，
    // 已被上面的失败标记挡住，所以不需要额外的正面证据，也不必把 verify 开关传进来。

    // v2.122：连接证据两条等价串——① 传统 banner "Remote debugging using"；
    // ② detach 行 "[Inferior 1 (Remote target) detached]" 里的 "Remote target"。
    // 真机（gdb 13.2 -batch -nx + pyocd gdbserver）attach 时只打 ② 不打 ①，
    // 旧判据误报 E063；失败标记已在上面优先拦截，加这一条不会放宽成误判。
    //
    // v2.153：重排——load 落段证据本身蕴含连接成功（没有连接就没有 load），
    // 优先于连接证据检查。背景：--run 的 gdb 是被插件窗口收口 kill 的，打不出
    // detach 行；而 gdb 10.3（arm-none-eabi 工具链）经 extended-remote 连接时
    // 从不打 "Remote debugging using" banner（真机 T3 复现：pyOCD --run 的
    // gdb 输出只有连接停住位置行 + load 段，两个连接证据串都凑不齐 → 必然
    // E063）。load 证据存在时直接判成功；缺 load 证据时才退回连接证据检查。
    if (loadImage
        && (out.contains(QStringLiteral("loading section"))
            || out.contains(QStringLiteral("transfer rate")))) {
        return {FlashRunVerdict::Succeeded, {}};
    }
    // v2.159（§6.6.18）：连接证据补第三条——server 交互回显 "Resetting target"
    // （pyOCD `monitor reset` 的回应，真机样例 "Resetting target with halt"）。
    // loadImage=false 的会话（--run --no-load、attach 被 kill 没打出 detach 行）
    // 若 gdb 10.3 经 extended-remote 不打 banner，两条串凑不齐仍误报 E063；
    // monitor 回应只有连上 server 才打得出，是连接证据。loadImage=true 不受
    // 影响：load 证据分支在上面已优先收口。
    if (!out.contains(QStringLiteral("remote debugging using"))
        && !out.contains(QStringLiteral("remote target"))
        && !out.contains(QStringLiteral("resetting target")))
        return {FlashRunVerdict::NoEvidence,
                Tr::tr("没看到 gdb 与 server 交互的证据（连接 banner / detach 行 / monitor 回显）")};

    if (loadImage
        && !out.contains(QStringLiteral("loading section"))
        && !out.contains(QStringLiteral("transfer rate"))) {
        return {FlashRunVerdict::NoEvidence,
                Tr::tr("没看到 Loading section / Transfer rate，elf 可能没下载")};
    }

    return {FlashRunVerdict::Succeeded, {}};
}

bool debugStopMainNeedsContinueRetry(const QString &gdbOutput, bool loadImage)
{
    // ② 断点命中（含重试后命中）→ 不需要兜底。注意 "Breakpoint 1 at"（打断点
    // 本身）与 "Breakpoint 1, "（命中停住）一字之差，前者不是命中证据。
    if (gdbOutput.contains(QStringLiteral("Breakpoint 1, ")))
        return false;
    // ① 会话证据：loadImage=true 要求连接 + load 落段齐全（空片/烧写失败不兜底，
    //    重试只会白等）；loadImage=false（--no-load）只查连接 + 无失败标记——
    //    v2.155 真机实证：no-load 会话同样会踩 continue 竞态（reset 后首 continue
    //    被陈旧停止事件吞掉，SIGSEGV 停 SRAM），判据硬要 load 证据会漏掉它。
    if (evaluateFlashRun(gdbOutput, loadImage).verdict != FlashRunVerdict::Succeeded)
        return false;
    // ③ PC 落 SRAM：info registers pc 打出 "pc  0x2xxxxxxx"。固件正常停在 Flash
    //    断点时 PC 是 0x08xxxxxx；固件真跑在 SRAM 的场景在 MCU 烧录调试里几乎
    //    不存在，误重试一次的代价只是多花几秒，可接受。
    static const QRegularExpression sramPcRe(
        QStringLiteral("\\bpc\\s+0x2[0-9a-fA-F]{7}\\b"));
    return sramPcRe.match(gdbOutput).hasMatch();
}

int flashRunGdbWaitMs(int timeoutSec)
{
    return qBound(3000, qMax(1, timeoutSec) * 1000, 8000);
}

// OpenOCD 器件家族 → flash 驱动名（mass_erase 命令挂在驱动名下）。与
// openocdTargetConfig 同一套家族判定，别各写一份正则。
QString openocdFlashDriver(const QString &deviceName)
{
    static const QRegularExpression re(QStringLiteral("^STM32([A-Z]+)(\\d)"),
                                       QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = re.match(deviceName.trimmed().toUpper());
    if (!m.hasMatch())
        return {};
    const QString series = m.captured(1);
    const int digit = m.captured(2).toInt();
    if (series == QLatin1String("F"))
        return QStringLiteral("stm32f%1x").arg(digit);
    if (series == QLatin1String("G"))
        return QStringLiteral("stm32g%1x").arg(digit);
    if (series == QLatin1String("L"))
        return QStringLiteral("stm32l%1x").arg(digit);
    if (series == QLatin1String("H") && digit == 7)
        return QStringLiteral("stm32h7x");
    // F9-3：WBA 是 WB 的独立系列，正则捕获到的是 "WBA" 而不是 "WB"，
    // 此前两条都不命中 → mass_erase 命令表为空 → CLI 只打印"回退区域擦除"
    // 仍继续烧录，用户要的全片擦除静默降级。本地 xpack 0.12 自带 stm32wbax.cfg，
    // flash driver 名与之一致。H5 不在本表：随包 OpenOCD 无 stm32h5x.cfg，
    // buildDebugServerPlan 会在 plan 层明确报"不支持"，不在这里假装支持。
    if (series == QLatin1String("WBA"))
        return QStringLiteral("stm32wbax");
    if (series == QLatin1String("WB"))
        return QStringLiteral("stm32wbx");
    return {};
}

QStringList debugGdbEraseChipCommands(DebugBackend backend, const QString &deviceName)
{
    switch (backend) {
    case DebugBackend::JLink:
        // J-Link GDB Server：monitor flash erase = 全片擦除。真机实测（V8.12g）：
        // monitor erase 已不存在（server 回 "Target does not support this command"），
        // monitor help 列出的命令是 "flash erase"。
        return {QStringLiteral("monitor flash erase")};
    case DebugBackend::OpenOcd: {
        const QString driver = openocdFlashDriver(deviceName);
        if (driver.isEmpty())
            return {};
        // mass_erase 要求目标停机：gdb attach 不保证已 halt，先复位停住再擦
        return {QStringLiteral("monitor reset halt"),
                QStringLiteral("monitor %1 mass_erase 0").arg(driver)};
    }
    case DebugBackend::PyOcd:
        // gdbserver 没有 erase monitor 命令：走 pyocd erase --chip 预擦除进程
        break;
    }
    return {};
}

QStringList buildPyocdEraseArguments(const QString &targetName, const QString &packPath,
                                     const QString &probeUid)
{
    QStringList args{QStringLiteral("erase"), QStringLiteral("--chip"),
                     QStringLiteral("--target"), targetName};
    if (!packPath.isEmpty())
        args << QStringLiteral("--pack") << packPath;
    if (!probeUid.isEmpty())
        args << QStringLiteral("--uid") << probeUid;
    return args;
}

// 器件家族 → target cfg：覆盖 xpack 0.12 自带 scripts/target 里的 STM32 全家族。
// L0/L1 的 cfg 文件名没有 x（stm32l0.cfg），别顺手写成 stm32l0x.cfg。
QString openocdTargetConfig(const QString &deviceName)
{
    static const QRegularExpression re(QStringLiteral("^STM32([A-Z]+)(\\d)"),
                                       QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = re.match(deviceName.trimmed().toUpper());
    if (!m.hasMatch())
        return {};
    const QString series = m.captured(1);
    const int digit = m.captured(2).toInt();
    if (series == QLatin1String("F"))
        return QStringLiteral("target/stm32f%1x.cfg").arg(digit);
    if (series == QLatin1String("G"))
        return QStringLiteral("target/stm32g%1x.cfg").arg(digit);
    if (series == QLatin1String("U"))
        return QStringLiteral("target/stm32u%1x.cfg").arg(digit);
    if (series == QLatin1String("C"))
        return QStringLiteral("target/stm32c%1x.cfg").arg(digit);
    if (series == QLatin1String("H") && digit == 7)
        return QStringLiteral("target/stm32h7x.cfg");
    if (series == QLatin1String("L")) {
        if (digit == 0)
            return QStringLiteral("target/stm32l0.cfg");
        if (digit == 1)
            return QStringLiteral("target/stm32l1.cfg");
        return QStringLiteral("target/stm32l%1x.cfg").arg(digit);
    }
    if (series == QLatin1String("WB"))
        return QStringLiteral("target/stm32wbx.cfg");
    if (series == QLatin1String("WBA"))
        return QStringLiteral("target/stm32wbax.cfg");
    if (series == QLatin1String("WL"))
        return QStringLiteral("target/stm32wlx.cfg");
    return {};
}

QString openocdInterfaceConfig(const QString &probeKind)
{
    const QString k = probeKind.trimmed().toLower();
    if (k.isEmpty() || k == QLatin1String("cmsis-dap") || k == QLatin1String("cmsisdap")
        || k == QLatin1String("dap"))
        return QStringLiteral("interface/cmsis-dap.cfg");
    if (k == QLatin1String("stlink") || k == QLatin1String("st-link"))
        return QStringLiteral("interface/stlink.cfg");
    if (k == QLatin1String("jlink") || k == QLatin1String("j-link"))
        return QStringLiteral("interface/jlink.cfg");
    return {};
}

DebugBackend debugBackendFromName(const QString &name)
{
    const QString s = name.trimmed().toLower();
    if (s == QLatin1String("jlink") || s == QLatin1String("j-link")
        || s == QLatin1String("jlinkgdbserver")) {
        return DebugBackend::JLink;
    }
    if (s == QLatin1String("openocd"))
        return DebugBackend::OpenOcd;
    // 认不出就用默认后端：D12 已定 pyOCD 是默认，别因为一个拼错的字符串把调试彻底关掉
    return DebugBackend::PyOcd;
}

QStringList debugServerExecutableNames(DebugBackend backend)
{
    switch (backend) {
    case DebugBackend::JLink:
        return {QStringLiteral("JLinkGDBServerCL.exe"), QStringLiteral("JLinkGDBServerCL")};
    case DebugBackend::OpenOcd:
        return {QStringLiteral("openocd.exe"), QStringLiteral("openocd")};
    case DebugBackend::PyOcd:
        break;
    }
    return {QStringLiteral("pyocd.exe"), QStringLiteral("pyocd")};
}

// 显式目录 → <toolRoot>/sdk/<subdir>[→ /Scripts → /bin] → SEGGER 根 → PATH 的通用位置解析。
// resolveDebugServerExecutable 与 resolveJlinkCommanderExecutable（M70-③）共用，
// 保证"GDB server 找得到、commander 找不到"这类口径漂移不会发生。
static QString resolveExecutableByNames(const QStringList &names, const QString &explicitDir,
                                        const QString &toolRoot, const QStringList &sdkSubdirs)
{
    if (!explicitDir.isEmpty()) {
        for (const QString &name : names) {
            const QString path = QDir(explicitDir).filePath(name);
            if (QFileInfo::exists(path))
                return path;
        }
    }
    if (!toolRoot.isEmpty()) {
        for (const QString &sdkSubdir : sdkSubdirs) {
            const QString sdkDir = toolRoot + QStringLiteral("/sdk/") + sdkSubdir;
            for (const QString &name : names) {
                QString path = sdkDir + QLatin1Char('/') + name;
                if (QFileInfo::exists(path))
                    return path;
                // xpack 布局是 <tool>/bin/<exe>（openocd）；pip venv 布局是
                // <tool>/Scripts/<exe>（v2.92 起 pyOCD 装进 sdk/python311）
                path = sdkDir + QStringLiteral("/Scripts/") + name;
                if (QFileInfo::exists(path))
                    return path;
                path = sdkDir + QStringLiteral("/bin/") + name;
                if (QFileInfo::exists(path))
                    return path;
            }
        }
    }
    // SEGGER 安装包不往 PATH 里加（默认 <ProgramFiles>\SEGGER\JLink_Vxxx），
    // 显式扫标准安装根目录，目录名倒序取最新版本。根目录取自环境变量
    // （O2 减硬编码），缺省回退标准值，行为不变。
    const QStringList seggerRoots{
        qEnvironmentVariable("ProgramFiles", QStringLiteral("C:/Program Files"))
            + QStringLiteral("/SEGGER"),
        qEnvironmentVariable("ProgramFiles(x86)", QStringLiteral("C:/Program Files (x86)"))
            + QStringLiteral("/SEGGER"),
    };
    for (const QString &root : seggerRoots) {
        const QFileInfoList versions = QDir(root).entryInfoList(
            QStringList{QStringLiteral("JLink*")}, QDir::Dirs, QDir::Name | QDir::Reversed);
        for (const QFileInfo &dir : versions) {
            for (const QString &name : names) {
                const QString path = QDir(dir.absoluteFilePath()).filePath(name);
                if (QFileInfo::exists(path))
                    return path;
            }
        }
    }
    for (const QString &name : names) {
        const QString inPath = QStandardPaths::findExecutable(name);
        if (!inPath.isEmpty())
            return inPath;
    }
    return {};
}

QString resolveDebugServerExecutable(DebugBackend backend, const QString &explicitDir,
                                     const QString &toolRoot)
{
    // pyOCD 平铺目录（sdk/pyocd）与新 pip venv 目录（sdk/python311）都认
    const QStringList subdirs = backend == DebugBackend::PyOcd
            ? QStringList{QStringLiteral("pyocd"), QStringLiteral("python311")}
            : QStringList{debugBackendName(backend)};
    return resolveExecutableByNames(debugServerExecutableNames(backend), explicitDir,
                                    toolRoot, subdirs);
}

// ── v2.56 M70-③：OTA 烧镜像方言（§6.4.5 尾定盘）──────────────────────────────────
QStringList buildPyocdFlashArguments(const QString &targetName, const QString &packPath,
                                     const QString &probeUid, const QString &binPath,
                                     quint32 address)
{
    QStringList args{QStringLiteral("flash"), QStringLiteral("--target"), targetName};
    if (!packPath.isEmpty())
        args << QStringLiteral("--pack") << packPath;
    if (!probeUid.isEmpty())
        args << QStringLiteral("--uid") << probeUid;
    args << QStringLiteral("-a")
         << QStringLiteral("0x%1").arg(address, 8, 16, QLatin1Char('0'))
         << binPath;
    return args;
}

// A6：Tcl 花括号字面量——{内容} 里空格不切词、$ 与 [ 不展开；裸 } 在花括号内
// 无法表示（平衡花括号只算嵌套），{ 同理会被当嵌套起点。含这两个字符或换行
// 一律报错：烧录地址错了是真写到 flash，宁可失败不能静默。
QString tclBracedLiteral(const QString &value, QString *error)
{
    if (value.isEmpty()) {
        if (error)
            *error = Tr::tr("路径为空，无法拼进 OpenOCD 命令");
        return {};
    }
    if (value.contains(QLatin1Char('{')) || value.contains(QLatin1Char('}'))
        || value.contains(QLatin1Char('\n'))) {
        if (error)
            *error = Tr::tr("路径含 { } 或换行，无法安全写进 OpenOCD 命令（Tcl 花括号字面量限制）：%1")
                         .arg(value);
        return {};
    }
    return QStringLiteral("{%1}").arg(value);
}

// A6：J-Link Commander 脚本 loadfile/verifybin 的路径双引号字面量；内嵌双引号
// 会提前闭合字面量（引号后尾巴会被当命令解析），出现即报错。
QString jlinkQuotedLiteral(const QString &value, QString *error)
{
    if (value.isEmpty()) {
        if (error)
            *error = Tr::tr("路径为空，无法拼进 J-Link commander 脚本");
        return {};
    }
    if (value.contains(QLatin1Char('"')) || value.contains(QLatin1Char('\n'))) {
        if (error)
            *error = Tr::tr("路径含双引号或换行，无法安全写进 J-Link commander 脚本：%1")
                         .arg(value);
        return {};
    }
    return QStringLiteral("\"%1\"").arg(value);
}

QStringList buildOpenocdFlashArguments(const QString &deviceName, const QString &probeKind,
                                       const QString &probeUid, const QString &binPath,
                                       quint32 address, QString *error)
{
    const auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return QStringList();
    };
    const QString iface = openocdInterfaceConfig(probeKind);
    if (iface.isEmpty())
        return fail(Tr::tr("%1认不出的探针类型（%2），无法选 OpenOCD interface 配置")
                        .arg(Domain::errorTag(QStringLiteral("MCU-E031")), probeKind));
    const QString target = openocdTargetConfig(deviceName);
    if (target.isEmpty())
        return fail(Tr::tr("%1认不出的器件家族（%2），没有对应的 OpenOCD target 配置")
                        .arg(Domain::errorTag(QStringLiteral("MCU-E031")), deviceName));
    // A6：-c 的内容是整条 Tcl 命令，路径/序列号裸拼会被空格切词、被 $/[ 展开
    // F9-4：error 是可选出参，tclBracedLiteral 也允许 nullptr；此前失败分支
    // 直接 *error 会在调用方不关心理由时空指针解引用。走局部错误串，fail()
    // 内部再按 if (error) 回填，行为对现有调用方逐字不变。
    QString literalError;
    const QString bin = tclBracedLiteral(binPath, &literalError);
    if (bin.isEmpty())
        return fail(literalError);
    const QString addr = QStringLiteral("0x%1").arg(address, 8, 16, QLatin1Char('0'));
    QStringList args{QStringLiteral("-f"), iface};
    if (!probeUid.isEmpty()) {
        QString uidError;
        const QString uid = tclBracedLiteral(probeUid, &uidError);
        if (uid.isEmpty())
            return fail(Tr::tr("探针序列号无法写进 OpenOCD 命令：%1").arg(uidError));
        args << QStringLiteral("-c") << QStringLiteral("adapter serial %1").arg(uid);
    }
    args << QStringLiteral("-f") << target
         << QStringLiteral("-c") << QStringLiteral("init")
         << QStringLiteral("-c") << QStringLiteral("reset halt")
         << QStringLiteral("-c") << QStringLiteral("flash write_image erase %1 %2").arg(bin, addr)
         << QStringLiteral("-c") << QStringLiteral("verify_image %1 %2").arg(bin, addr)
         << QStringLiteral("-c") << QStringLiteral("shutdown");
    return args;
}

QStringList buildJlinkFlashCommands(const QString &binPath, quint32 address, QString *error)
{
    const QString bin = jlinkQuotedLiteral(binPath, error);
    if (bin.isEmpty())
        return {};
    const QString addr = QStringLiteral("0x%1").arg(address, 8, 16, QLatin1Char('0'));
    return {QStringLiteral("loadfile %1,%2").arg(bin, addr),
            QStringLiteral("verifybin %1,%2").arg(bin, addr),
            QStringLiteral("exit")};
}

QStringList buildJlinkCommanderArguments(const QString &deviceName, const QString &commandFile,
                                         int speedKhz)
{
    // commander 脚本执行失败也要退出码可判：-ExitOnError 1（J-Link commander 自带选项）
    // v2.115（M3 适配器速率）：speedKhz=0 沿用历史 4000；非 0 走钳位后的值。
    const int speed = clampSpeedKhz(speedKhz);
    return {QStringLiteral("-device"), deviceName,
            QStringLiteral("-if"), QStringLiteral("SWD"),
            QStringLiteral("-speed"), QString::number(speed > 0 ? speed : 4000),
            QStringLiteral("-autoconnect"), QStringLiteral("1"),
            QStringLiteral("-ExitOnError"), QStringLiteral("1"),
            QStringLiteral("-CommandFile"), commandFile};
}

QStringList jlinkCommanderExecutableNames()
{
    return {QStringLiteral("JLink.exe"), QStringLiteral("JLinkExe")};
}

QString resolveJlinkCommanderExecutable(const QString &explicitDir, const QString &toolRoot)
{
    return resolveExecutableByNames(jlinkCommanderExecutableNames(), explicitDir, toolRoot,
                                    QStringList{QStringLiteral("jlink")});
}

QString normalizeConnectMode(const QString &mode)
{
    const QString m = mode.trimmed().toLower();
    if (m.isEmpty() || m == QLatin1String("auto") || m == QLatin1String("default"))
        return QString();
    if (m == QLatin1String("under-reset") || m == QLatin1String("under_reset"))
        return QStringLiteral("under-reset");
    if (m == QLatin1String("pre-reset") || m == QLatin1String("pre_reset"))
        return QStringLiteral("pre-reset");
    return QString();
}

// pyocd gdbserver --target <dev> [--uid <sn>] [--connect <mode>] [-p port]（§6.6.5）
void appendPyOcdServerArguments(DebugServerPlan &plan, const DebugServerRequest &request,
                                const QString &uid, const QString &connectMode,
                                int speedKhz, const QString &port)
{
    plan.arguments << QStringLiteral("gdbserver") << QStringLiteral("--target")
                   << request.targetName;
    // v2.155（真机修正）：pyOCD --frequency 单位是 Hz（填 4000 实测 "4 kHz"）；J-Link/OpenOCD 才是 kHz，须 ×1000
    if (speedKhz > 0)
        plan.arguments << QStringLiteral("--frequency") << QString::number(speedKhz * 1000);
    if (!uid.isEmpty())
        plan.arguments << QStringLiteral("--uid") << uid;
    if (!connectMode.isEmpty()) {
        // 老 ST-Link 断点停不住就靠这个：复位线上挂住再连（M47）
        plan.arguments << QStringLiteral("--connect") << connectMode;
    }
    plan.arguments << QStringLiteral("-p") << port << QStringLiteral("--persist");   // v2.155：默认单会话，首 client detach 即退出——continue 竞态兜底的重连会话会撞死 server（真机实证），常驻交给 sup.stop() 收口
    if (!request.packPath.isEmpty())
        plan.arguments << QStringLiteral("--pack") << request.packPath;
    if (request.freezeWatchdog)   // v2.163：文案指向 M48 固件侧冻结，不再说「未接线」
        plan.notes << Tr::tr("看门狗冻结：由固件 SystemInit 注入 DBGMCU 冻结位（M48），调试器在位时生效，server 侧无需配置");
}

// openocd -f interface -c adapter serial/speed -f target -c gdb_port …（探针/器件映射）
void appendOpenOcdServerArguments(DebugServerPlan &plan, const DebugServerRequest &request,
                                  const QString &uid, int speedKhz, const QString &port,
                                  const QString &connectMode)
{
    const QString interfaceCfg = openocdInterfaceConfig(plan.probeKind);
    if (interfaceCfg.isEmpty()) {
        // v2.87 M28：探针类报错挂 MCU-E001（errorTag 未登记返空串，此处必挂上）
        plan.error = Domain::errorTag(QStringLiteral("MCU-E001"))
                     + Tr::tr("OpenOCD 认不出探针类型 \"%1\"（可用：cmsis-dap / stlink / jlink）")
                           .arg(plan.probeKind);
        return;
    }
    const QString targetCfg = openocdTargetConfig(request.targetName);
    if (targetCfg.isEmpty()) {
        plan.error = Tr::tr("%1OpenOCD 暂不支持器件 \"%2\"（家族→target cfg 映射没有这条）")
                         .arg(Domain::errorTag(QStringLiteral("MCU-E031")), request.targetName);
        return;
    }
    plan.arguments << QStringLiteral("-f") << interfaceCfg;
    if (!uid.isEmpty()) {
        // A6/v2.101 同款防护补全：烧录路径（openocdFlashArgs）早过
        // tclBracedLiteral，调试服务器计划这里也要过——uid 裸拼进
        // "-c adapter serial" 可被 { } $ 等切词/展开成任意 Tcl 命令。
        QString uidError;
        const QString uidLiteral = tclBracedLiteral(uid, &uidError);
        if (uidLiteral.isEmpty()) {
            plan.error = Tr::tr("探针序列号无法写进 OpenOCD 命令：%1").arg(uidError);
            return;
        }
        plan.arguments << QStringLiteral("-c")
                       << QStringLiteral("adapter serial %1").arg(uidLiteral);
    }
    // v2.115（M3）：OpenOCD 的 SWD 时钟是 Tcl "adapter speed <kHz>"，紧跟
    // interface 配置（uid 之后、target 之前）；0 时不带（沿用 cfg 默认）。
    if (speedKhz > 0)
        plan.arguments << QStringLiteral("-c")
                       << QStringLiteral("adapter speed %1").arg(speedKhz);
    plan.arguments << QStringLiteral("-f") << targetCfg
                   << QStringLiteral("-c") << QStringLiteral("gdb_port %1").arg(port);
    // v2.164（§6.6.23 真机排障）：OpenOCD 对 halt 态目标 detach 保持 halt（QtC 停止
    // 会话 = 引擎 interrupt+detach，真机实测停止后 COM8 零字节；pyOCD/J-Link 断连
    // 即 resume）。gdb_detach_resume 命令在本构建已移除，改钉 gdb-detach 事件钩子，
    // 对 halt 态目标恢复全速——三后端 detach=resume 语义统一（MI 级对照实验验证）。
    plan.arguments << QStringLiteral("-c")
                   << QStringLiteral("foreach t [target names] { $t configure -event gdb-detach { resume } }");
    // tcl(6666)/telnet(4444) 各自也会打一行 "listening on port"，不关掉会被
    // parseListeningPort 捷足先登，gdb 去连一个根本没开的 gdb 端口
    plan.arguments << QStringLiteral("-c") << QStringLiteral("telnet_port disabled")
                   << QStringLiteral("-c") << QStringLiteral("tcl_port disabled");
    plan.notes << Tr::tr("OpenOCD 不吃 .pack：target cfg 按器件家族映射（%1）")
                      .arg(targetCfg);
    if (!connectMode.isEmpty())
        plan.notes << Tr::tr("OpenOCD 没有 pyOCD --connect 等价参数，连接模式 %1 仅对 pyOCD 生效")
                          .arg(connectMode);
}

DebugServerPlan buildDebugServerPlan(const DebugServerRequest &request)
{
    DebugServerPlan plan;
    plan.backend = request.backend;
    plan.executable = request.executable;
    plan.targetName = request.targetName;
    plan.packPath = request.packPath;
    plan.probeUid = request.probeUid.trimmed();
    plan.connectMode = normalizeConnectMode(request.connectMode);
    plan.probeKind = request.probeKind.trimmed().toLower();
    plan.gdbPort = request.gdbPort;
    plan.freezeWatchdog = request.freezeWatchdog;
    // v2.197（四条链路复查）：回填钳位后的速率，供端口顺延重拼时保真。
    // 原先只在命令行里用局部变量 speedKhz，plan 自身不带这个值，
    // start() 顺延重建 request 时无处可取 → 用户设的 SWD 速率被静默丢弃。
    plan.speedKhz = clampSpeedKhz(request.speedKhz);

    if (request.executable.isEmpty()) {
        plan.error = Tr::tr("%1没找到调试服务器可执行文件（%2）")
                         .arg(Domain::errorTag(QStringLiteral("MCU-E030")),
                              debugServerExecutableNames(request.backend)
                                  .join(QStringLiteral(" / ")));
        return plan;
    }
    if (request.targetName.isEmpty() && request.backend != DebugBackend::OpenOcd) {
        plan.error = Tr::tr("器件名为空，无法推导调试目标（mcu_project.json 的 device.name）");
        return plan;
    }

    const QString port = QString::number(request.gdbPort > 0 ? request.gdbPort : 3333);
    const QString uid = plan.probeUid;
    const QString connectMode = plan.connectMode;
    // v2.115（M3 适配器速率）：0 = 不覆盖，下面三分支都不加速率参数 → 命令行
    // 与 v2.114 逐字节一致；非 0 才按各后端方言拼。
    // v2.197：直接用上面回填进 plan 的钳位值，命令行与 plan.speedKhz 同源，
    // 顺延重建时拿它还原 request，不会出现"命令行有速率、plan 没速率"的分裂。
    const int speedKhz = plan.speedKhz;

    switch (request.backend) {
    case DebugBackend::PyOcd:
        appendPyOcdServerArguments(plan, request, uid, connectMode, speedKhz, port);
        break;

    case DebugBackend::JLink:
        // JLinkGDBServerCL -device <dev> [-select USB=<sn>] -if SWD -speed <n> -port <port>
        // v2.115（M3）：-speed 0 时沿用历史 4000（零漂移基线），非 0 用钳位后的值。
        plan.arguments << QStringLiteral("-device") << request.targetName;
        if (!uid.isEmpty())
            plan.arguments << QStringLiteral("-select") << QStringLiteral("USB=%1").arg(uid);
        plan.arguments << QStringLiteral("-if") << QStringLiteral("SWD")
                       << QStringLiteral("-speed")
                       << QString::number(speedKhz > 0 ? speedKhz : 4000)
                       << QStringLiteral("-port") << port;
        plan.notes << Tr::tr("J-Link 不认 .pack：flash 算法走 SEGGER 自家库");
        if (!connectMode.isEmpty())
            plan.notes << Tr::tr("J-Link GDB Server 没有 --connect 等价参数，连接模式 %1 仅对 pyOCD 生效")
                              .arg(connectMode);
        break;

    case DebugBackend::OpenOcd:
        appendOpenOcdServerArguments(plan, request, uid, speedKhz, port, connectMode);
        break;
    }

    return plan;
}

DebugServerPlan rebuildPlanForChangedPort(const DebugServerPlan &plan, int actualPort)
{
    DebugServerRequest rebuilt;
    rebuilt.backend = plan.backend;
    rebuilt.executable = plan.executable;
    rebuilt.targetName = plan.targetName;
    rebuilt.packPath = plan.packPath;
    rebuilt.probeUid = plan.probeUid;
    rebuilt.connectMode = plan.connectMode;
    rebuilt.probeKind = plan.probeKind;
    rebuilt.freezeWatchdog = plan.freezeWatchdog;
    rebuilt.gdbPort = actualPort;
    // v2.197（四条链路复查）：以下两条是此前逐字段拷贝漏掉的——
    // ① speedKhz 原先根本没拷：DebugServerRequest 有此字段，但 plan 不带，
    //    重建时拿到默认 0 → 三后端方言的速率参数全丢（pyOCD --frequency /
    //    J-Link -speed 回落 4000 / OpenOCD adapter speed 消失）。
    // ② readyTimeoutMs 更是连 DebugServerRequest 字段都没有，重拼后必回落默认
    //    15000，CLI 的 --timeout 被砍半。
    // 现在从原 plan 原样还原，确保"换端口"不挟带任何配置漂移。
    rebuilt.speedKhz = plan.speedKhz;
    DebugServerPlan effective = buildDebugServerPlan(rebuilt);
    effective.readyTimeoutMs = plan.readyTimeoutMs > 0 ? plan.readyTimeoutMs
                                                       : effective.readyTimeoutMs;
    effective.notes << Tr::tr("GDB 端口 %1 被占用，顺延到 %2")
                           .arg(plan.gdbPort)
                           .arg(actualPort);
    return effective;
}

QProcessEnvironment debugServerProcessEnvironment()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
    return env;
}

int pickFreeTcpPort(int preferredPort, int maxTries)
{
    if (preferredPort <= 0 || preferredPort > 65535)
        return preferredPort;
    const int limit = qBound(1, maxTries, 100);
    for (int i = 0; i < limit; ++i) {
        const int port = preferredPort + i;
        if (port > 65535)
            break;
        QTcpServer probe;
        // 只试 IPv4 本机：GDB server 也是绑本机，别让 IPv6 栈的差异造成误判
        if (probe.listen(QHostAddress(QHostAddress::LocalHost), static_cast<quint16>(port))) {
            probe.close();
            return port;
        }
    }
    return preferredPort;   // 全被占：让 server 自己去报错，别在这里假装成功
}

QStringList buildGdbArguments(const GdbSessionOptions &options)
{
    QStringList args{QStringLiteral("-batch"), QStringLiteral("-nx")};

    QStringList commands;
    commands << QStringLiteral("set confirm off") << QStringLiteral("set pagination off");
    // pyOCD 给 gdb 的内存映射只含 Flash/RAM（PDSC 不声明外设总线区），gdb 拿到
    // 映射后默认拒读未列出地址（真机复现 "Cannot access memory at 0x40020000"）；
    // 关掉后读请求直达 gdbserver（真机解锁验证过）
    commands << QStringLiteral("set mem inaccessible-by-default off");
    commands << (options.useExtendedRemote
                      ? QStringLiteral("target extended-remote localhost:%1")
                            .arg(options.gdbPort)
                      : QStringLiteral("target remote localhost:%1").arg(options.gdbPort));
    // v2.120（M3 attach CLI 链）：仅连接模式连上已运行目标即可，与 F5 的
    // buildF5ConnectCommands 的 `if (o.attachOnly) return cmds;` 完全对称——
    // 连接前置（超时/内存映射/remote）已备齐，后面 load/复位/擦除/verify/
    // break main/continue 都会改变目标状态，与 attach 语义冲突，一律不发。
    if (options.attachOnly) {
        // v2.157：attach 收尾补 detach。真机（F407+J-Link V9+gdb 10.3）复现：
        // batch 下连接不打 "Remote debugging using" banner、序列无 detach 则
        // 进程结束时也不打 detach 行，evaluateFlashRun 的两条连接证据串都
        // 凑不齐 → 必落 E063。detach 只断 gdb 侧连接、目标恢复自由运行，
        // 与"attach 不动目标"语义兼容；其输出 "[Inferior 1 (Remote target)
        // detached]" 正好吃进连接证据判据。F5 的 buildF5ConnectCommands 对称
        // 路径（F5ConnectOptions::attachOnly）由 IDE 窗口收口断开，不受影响。
        commands << QStringLiteral("detach");
        for (const QString &command : commands)
            args << QStringLiteral("-ex") << command;
        args << options.elfPath;   // elf 仍给 gdb 取符号表（attach 要能看函数名/打断点）
        return args;
    }
    // M63-②：复位类型配置（连接后、复位/擦除前）
    for (const QString &pre : options.preCommands)
        commands << pre;
    // 全芯片擦除必须在 load 之前：先抹平整片 flash，load 再从零写
    for (const QString &erase : options.eraseCommands)
        commands << erase;
    // B1-1：load/verify 段消费共享纯函数（与 F5 同一份；CLI 的 loadImage/
    // verifySections 语义与 F5 的 true/flashVerify 一一对应）。
    commands << debugLoadVerifyGdbCommands(options.loadImage, options.verifySections);
    // B1-2（v2.150）：复位停住挪到 load/verify 之后——与 F5 的 buildF5ConnectCommands
    // load 后复位时序统一（真机验证过：load 后 gdb 会重插断点，复位停住 main 照停；
    // gdb target remote 连上即停机，load 前无需显式 halt）。旧序是 load 前复位，
    // load 后目标停在加载断点态，break main/continue 从复位前的旧 PC 起跑有半初始化
    // 残留；复位清干净后 break main 从干净复位态起跑。attach 分支已在前面上方截断，
    // 不会走到这里。
    if (!options.monitorCommand.isEmpty())
        commands << options.monitorCommand;
    if (options.runAfterFlash) {
        // M63-①：复位运行——不复位停不住在 main（纯烧录场景，Keil "Reset and Run" 对标）
        for (const QString &runCmd : options.resetRunCommands)
            commands << runCmd;
    } else {
        commands << QStringLiteral("break main") << QStringLiteral("continue")
                 << QStringLiteral("info registers pc") << QStringLiteral("bt");
    }

    for (const QString &command : commands)
        args << QStringLiteral("-ex") << command;
    args << options.elfPath;
    return args;
}

int parseListeningPort(const QString &line)
{
    // pyOCD: "GDB server listening on port 3333" / JLink: "Listening on TCP/IP port 3333"
    static const QRegularExpression re(QStringLiteral("listening[^0-9]{0,40}(\\d{2,5})"),
                                       QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = re.match(line);
    if (!match.hasMatch())
        return 0;
    const int reported = match.captured(1).toInt();
    // 端口必须落在合法区间：日志里别的数字（PID、速率、器件编号）被正则蹭到时要当没看见，
    // 否则会把一个假端口当成"已就绪"，gdb 就去连那个号。
    if (reported < 1 || reported > 65535)
        return 0;
    return reported;
}

namespace {

// v2.69（评审 A5）：QProcess::execute(taskkill …) 没有超时，taskkill 卡住时整条
// 回收链就悬在调用线程上。改成 QProcess 对象 + 有界 waitForFinished。
bool killProcessTreeBounded(qint64 pid, int waitMs)
{
#ifdef Q_OS_WIN
    if (pid <= 0)
        return false;
    const QString taskkill = QDir::fromNativeSeparators(
        qEnvironmentVariable("SystemRoot", QStringLiteral("C:\\Windows"))
        + QStringLiteral("/System32/taskkill.exe"));
    QProcess killer;
    killer.setProcessChannelMode(QProcess::MergedChannels);
    killer.start(taskkill, {QStringLiteral("/F"), QStringLiteral("/T"),
                            QStringLiteral("/PID"), QString::number(pid)});
    if (!killer.waitForStarted(300))
        return false;
    if (!killer.waitForFinished(waitMs)) {
        killer.kill();
        killer.waitForFinished(200);
        return false;
    }
    return true;
#else
    Q_UNUSED(pid);
    Q_UNUSED(waitMs);
    return false;
#endif
}

// F9-1：stop() 与 finishFailure() 必须用同一套有界回收。此前失败路径只做了
// taskkill + 单次 waitForFinished(500)，taskkill 失败（PID 失效/权限不足）时
// QProcess 仍带着活进程被 deleteLater —— 孤儿 GDB server 继续占探针和端口，
// 下次 start() 报"端口被占用"。这里把三段窗口收敛成一份事实，两条路径都调它。
void reapDebugServerProcess(QProcess *proc)
{
    if (!proc || proc->state() == QProcess::NotRunning)
        return;
    killProcessTreeBounded(proc->processId(), 500);
    if (!proc->waitForFinished(800)) {
        proc->terminate();
        if (!proc->waitForFinished(500)) {
            proc->kill();
            proc->waitForFinished(300);
        }
    }
}

} // namespace

// v2.69（评审 A4）：字节层切行，保证一个多字节字符不会跨块被劈开。
QList<QByteArray> splitCompleteByteLines(QByteArray &buffer)
{
    QList<QByteArray> lines;
    int pos;
    while ((pos = buffer.indexOf('\n')) >= 0) {
        QByteArray line = buffer.left(pos);
        buffer.remove(0, pos + 1);
        if (line.endsWith('\r'))
            line.chop(1);
        lines << line;
    }
    return lines;
}

void capPendingOutputBytes(QByteArray &buffer, qsizetype maxBytes)
{
    if (maxBytes <= 0 || buffer.size() <= maxBytes)
        return;
    // 保留尾部：无换行长流只有最新一段有诊断价值，旧前缀直接丢。
    buffer = buffer.last(maxBytes);
}

DecodedServerLine decodeServerLine(const QByteArray &lineBytes)
{
    DecodedServerLine out;
    // UTF-8 BOM 是编码标志不是正文：QString::fromUtf8 会把它消费掉，直接做往返校验
    // 会把一条合法 UTF-8 行误判成非法、错回退到 GBK。显式剥掉再判，正文仍走 UTF-8。
    static const QByteArray kBom("\xEF\xBB\xBF", 3);
    const QByteArray bytes = lineBytes.startsWith(kBom) ? lineBytes.mid(3) : lineBytes;
    const QString utf8 = QString::fromUtf8(bytes);
    // 往返校验：非法序列会被替换成 U+FFFD，再编码回去就对不上原始字节。
    if (utf8.toUtf8() == bytes) {
        out.text = utf8;
        out.usedUtf8 = true;
        return out;
    }
    out.text = QString::fromLocal8Bit(bytes);
    out.usedUtf8 = false;
    return out;
}

QString decodeProcessOutput(const QByteArray &bytes)
{
    QByteArray buffer = bytes;
    QStringList lines;
    const QList<QByteArray> complete = splitCompleteByteLines(buffer);
    for (const QByteArray &raw : complete)
        lines << decodeServerLine(raw).text;
    // 最后一行常常没有换行结尾（进程退出时的最后一批输出），别把它丢了。
    if (!buffer.isEmpty())
        lines << decodeServerLine(buffer).text;
    return lines.join(QLatin1Char('\n'));
}

QString pythonPathLiteral(const QString &path)
{
    // 路径里的任意字节都变成 [0-9a-f]：引号、反斜杠、换行、中文、emoji
    // 都不可能改变这一行 Python 的语法结构，单行约束也天然满足。
    return QStringLiteral("bytes.fromhex('%1').decode('utf-8')")
        .arg(QString::fromLatin1(path.toUtf8().toHex()));
}

QString buildGdbPythonScriptCommand(const QString &scriptPath)
{
    // 与 v2.69 之前的命令只差一个参数形式：仍是 exec(open(...).read())，
    // encoding='utf-8' 保留（脚本含中文注释，Windows 默认 GBK 会 UnicodeDecodeError）。
    return QStringLiteral("python exec(open(%1, encoding='utf-8').read())")
        .arg(pythonPathLiteral(scriptPath));
}

DebugServerSupervisor::DebugServerSupervisor(QObject *parent)
    : QObject(parent)
{
}

DebugServerSupervisor::~DebugServerSupervisor()
{
    // A5（v2.146）：析构是同步世界——事件循环可能已经没了，定时器状态机推进
    // 不了，两种未收口状态都必须在这里就地收掉，绝不把活进程交给 QProcess
    // 析构的 kill + waitForFinished(-1)（无上界，正是本立项要消灭的悬置点）。
    if (m_process) {
        QProcess *proc = m_process;
        m_process = nullptr;
        disconnect(proc, nullptr, this, nullptr);   // D39：摘除即断开
        reapDebugServerProcess(proc);
        delete proc;
    }
    if (m_reapProc) {
        if (m_reapTimer)
            m_reapTimer->stop();
        // 异步回收进行中被析构：降级为同步有界回收（进程已死时是 no-op）
        reapDebugServerProcess(m_reapProc);
        delete m_reapProc;
        m_reapProc = nullptr;
        m_reaping = false;
    }
}

bool DebugServerSupervisor::start(const DebugServerPlan &plan)
{
    if (!plan.isValid()) {
        m_lastError = plan.error.isEmpty() ? Tr::tr("调试服务器参数不完整") : plan.error;
        emit failed(m_lastError);
        return false;
    }

    stop();   // 单设备独占（§6.6.5）：同一探针不能同时挂两个 server

    // A5（v2.146）：stop() 已非阻塞——这里必须等旧进程真正收掉再起新的，
    // 否则 pickFreeTcpPort 会把旧 server 占的端口判成"占用"而顺延（旧行为是
    // 同步回收，start 内嵌的 stop 返回时端口已释放，语义必须保持一致）。
    waitForReaped(10000);

    m_log.clear();
    m_outBytes.clear();          // v2.69：新会话不继承上一条半行
    m_loggedDecoderFallback = false;
    m_readyEmitted = false;
    m_lastError.clear();

    // 端口先探测再启动：plan.gdbPort 是"希望"，实际端口要重拼一次命令行
    const int actualPort = pickFreeTcpPort(plan.gdbPort);
    DebugServerPlan effective = plan;
    if (actualPort != plan.gdbPort && plan.customCommandLine) {
        // 自定义命令行里端口是写死的，重拼会拼出一条完全不相干的命令
        m_lastError = Tr::tr("%1端口 %2 被占用，自定义命令行里无法替换端口；请换一个 --port 再试")
                          .arg(Domain::errorTag(QStringLiteral("MCU-E032")))
                          .arg(plan.gdbPort);
        emit failed(m_lastError);
        return false;
    }
    if (actualPort != plan.gdbPort) {
        // v2.197：重拼逻辑抽成纯函数（speedKhz / readyTimeoutMs 一并保真），
        // start() 与回归测试共用同一份，杜绝逐字段拷贝再次漏字段。
        effective = rebuildPlanForChangedPort(plan, actualPort);
        if (!effective.isValid()) {
            m_lastError = effective.error;
            emit failed(m_lastError);
            return false;
        }
    }
    m_gdbPort = effective.gdbPort;

    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_process->setProgram(effective.executable);
    m_process->setArguments(effective.arguments);
    m_process->setWorkingDirectory(QFileInfo(effective.executable).absolutePath());
    m_process->setProcessEnvironment(debugServerProcessEnvironment());

    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] { pumpOutput(); });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (m_stopping)
            return;
        if (error == QProcess::FailedToStart) {
            finishFailure(Tr::tr("%1调试服务器启动失败：%2")
                              .arg(Domain::errorTag(QStringLiteral("MCU-E033")))
                              .arg(m_process ? m_process->errorString() : QString()));
        }
    });
    connect(m_process, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus status) {
                if (m_stopping)
                    return;
                const QString why = status == QProcess::CrashExit
                    ? Tr::tr("%1调试服务器异常退出")
                          .arg(Domain::errorTag(QStringLiteral("MCU-E033")))
                    : Tr::tr("%1调试服务器退出（code %2）")
                          .arg(Domain::errorTag(QStringLiteral("MCU-E033")))
                          .arg(exitCode);
                finishFailure(why);
            });

    m_process->start();
    // R1：Windows 上 FailedToStart 的 errorOccurred 是 start() 内同步发的，
    // 上面的错误槽可能已把 m_process 置空并 emit failed——先脱钩再等启动
    if (!m_process)
        return false;
    if (!m_process->waitForStarted(3000)) {
        finishFailure(Tr::tr("%1调试服务器没能启动")
                          .arg(Domain::errorTag(QStringLiteral("MCU-E033"))));
        return false;
    }

    if (!m_readyTimer) {
        m_readyTimer = new QTimer(this);
        m_readyTimer->setSingleShot(true);
        connect(m_readyTimer, &QTimer::timeout, this, [this] {
            if (!m_process || m_readyEmitted)
                return;
            finishFailure(Tr::tr("%1调试服务器 %2 ms 内没有报 listening 端口")
                              .arg(Domain::errorTag(QStringLiteral("MCU-E033")))
                              .arg(m_readyTimeoutMs));
        });
    }
    m_readyTimeoutMs = effective.readyTimeoutMs > 0 ? effective.readyTimeoutMs : 15000;
    m_readyTimer->start(m_readyTimeoutMs);
    return true;
}

void DebugServerSupervisor::stop()
{
    if (m_readyTimer)
        m_readyTimer->stop();

    if (!m_process) {
        m_gdbPort = 0;
        return;   // 回收已在异步状态机里推进的话让它继续，不受重复 stop 影响
    }
    QProcess *proc = m_process;
    m_process = nullptr;   // 先摘：后面的 finished 信号不要再走失败路径
    m_gdbPort = 0;
    m_readyEmitted = false;
    // D39：光靠 m_stopping 布尔挡不住迟到信号——摘除即断开，彻底解耦。
    disconnect(proc, nullptr, this, nullptr);

    // M40b：GDB server 常是个壳（cmd / python launcher），杀壳会留下真占探针的
    // 子进程，所以回收链必须含 taskkill /T 整棵树。
    // A5（v2.146）：不再同步 reap——立即返回，回收交给定时器状态机
    //（terminate → 800 ms 仍在 → taskkill /T → 1 s 仍在 → kill → 1 s 仍在 →
    // 放弃记日志），stopped() 在回收完成后发出。CLI 的"退出前确认子进程没了"
    // 走 waitForReaped()；析构兜底保证不调它也不漏孤儿。
    if (proc->state() == QProcess::NotRunning) {
        proc->deleteLater();
        emit stopped();
        return;
    }
    beginReap(proc);
}

void DebugServerSupervisor::beginReap(QProcess *proc)
{
    m_reapProc = proc;
    m_reaping = true;
    m_reapStage = 0;
    proc->terminate();
    if (!m_reapTimer) {
        m_reapTimer = new QTimer(this);
        m_reapTimer->setSingleShot(true);
        connect(m_reapTimer, &QTimer::timeout, this, &DebugServerSupervisor::advanceReap);
    }
    m_reapTimer->start(800);   // Windows 控制台进程多半不理 WM_CLOSE，先给它 800 ms
}

void DebugServerSupervisor::advanceReap()
{
    if (!m_reapProc)
        return;
    if (m_reapProc->state() == QProcess::NotRunning) {
        finishReap();
        return;
    }
    switch (m_reapStage) {
    case 0:
        // terminate 没杀动 → taskkill /F /T 整棵树。有界等待（500 ms）发生在
        // 定时器回调里，即事件循环内部——调用方线程早在 stop() 返回时就解放了。
        killProcessTreeBounded(m_reapProc->processId(), 500);
        m_reapStage = 1;
        m_reapTimer->start(1000);
        break;
    case 1:
        m_reapProc->kill();
        m_reapStage = 2;
        m_reapTimer->start(1000);
        break;
    default:
        // kill 后 1 s 仍在：与同步版最坏路径同口径——尽力了，放行并记日志
        appendLog(Tr::tr("[log] 调试服务器进程未在回收窗口内退出，已放弃等待"));
        finishReap();
        break;
    }
}

void DebugServerSupervisor::finishReap()
{
    QProcess *proc = m_reapProc;
    m_reapProc = nullptr;
    m_reaping = false;
    m_reapStage = 0;
    if (m_reapTimer)
        m_reapTimer->stop();
    if (proc)
        proc->deleteLater();
    emit stopped();
}

bool DebugServerSupervisor::waitForReaped(int timeoutMs)
{
    if (!m_reaping)
        return true;
    QEventLoop loop;
    // DirectConnection：finishReap 在定时器回调里同步发 stopped，必须立刻
    // 退出内层循环而不是等它排进队列（外层栈可能已经开撒了）。
    connect(this, &DebugServerSupervisor::stopped, &loop, &QEventLoop::quit,
            Qt::DirectConnection);
    if (timeoutMs > 0)
        QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    loop.exec();
    return !m_reaping;
}

bool DebugServerSupervisor::isRunning() const
{
    return m_process && m_process->state() != QProcess::NotRunning;
}

qint64 DebugServerSupervisor::processId() const
{
    return m_process ? m_process->processId() : -1;
}

void DebugServerSupervisor::pumpOutput()
{
    if (!m_process)
        return;
    // v2.69（评审 A4）：字节层攒到完整行再整行解码，别把跨块的 UTF-8 字符切坏。
    // 旧的 QString 层行缓冲先解码再切行，一个汉字被切成两半就永久变成 U+FFFD。
    m_outBytes += m_process->readAllStandardOutput();
    // D40 + R11：先切出完整行再对无换行尾巴做 8KB 帽——先帽后切会把一次突发里
    // 已完整可处理的行整行丢掉，还可能把行劈成两半（切行会消费 buffer 里的整行）。
    constexpr qsizetype kMaxPendingOutputBytes = 8 * 1024;  // 与 v2.69 前 QString 版 8KB 帽同口径
    for (const QByteArray &raw : splitCompleteByteLines(m_outBytes)) {
        const DecodedServerLine decoded = decodeServerLine(raw);
        appendLog(decoded.text);
        if (!decoded.usedUtf8 && !m_loggedDecoderFallback) {
            m_loggedDecoderFallback = true;
            appendLog(Tr::tr(
                "[log] 调试服务器输出不是 UTF-8，本会话按本地代码页解码"));
        }
        handleReadyLine(decoded.text);
    }
    capPendingOutputBytes(m_outBytes, kMaxPendingOutputBytes);
}

void DebugServerSupervisor::appendLog(const QString &line)
{
    m_log.append(line);
    while (m_log.size() > 200)
        m_log.removeFirst();
}

void DebugServerSupervisor::handleReadyLine(const QString &line)
{
    if (m_readyEmitted)
        return;
    const int reported = parseListeningPort(line);
    if (reported <= 0)
        return;
    m_readyEmitted = true;
    if (m_readyTimer)
        m_readyTimer->stop();
    m_gdbPort = reported;
    emit ready(m_gdbPort);
}

void DebugServerSupervisor::finishFailure(const QString &reason)
{
    if (m_readyTimer)
        m_readyTimer->stop();
    m_lastError = reason;
    appendLog(reason);
    if (m_process) {
        QProcess *proc = m_process;
        m_process = nullptr;
        m_stopping = true;
        disconnect(proc, nullptr, this, nullptr);   // D39：同 stop()，摘除即断开迟到信号
        // F9-1：与 stop() 调用同一个三段有界回收，失败路径不再只做 taskkill + 单次 wait
        reapDebugServerProcess(proc);
        proc->deleteLater();
        m_stopping = false;
    }
    m_gdbPort = 0;
    m_readyEmitted = false;
    emit failed(reason);
}

} // namespace McuPack::Infra
