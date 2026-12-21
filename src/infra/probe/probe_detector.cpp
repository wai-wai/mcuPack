// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "probe_detector.h"

#include "mcupacktr.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QProcess>
#include <QFile>
#include <QRegularExpression>
#include <QThread>
#include <QUuid>

namespace McuPack::Infra {

namespace {

// 输出可能很长（pyOCD 在无探针时也会打一堆日志），留 4 KB 够排错又不撑爆日志
QString clipped(const QString &s, int maxBytes = 4096)
{
    if (s.size() <= maxBytes)
        return s;
    return s.left(maxBytes) + Tr::tr("\n... (截断)");
}

int indexOfNoCase(const QString &hay, const QString &needle, int from = 0)
{
    return hay.indexOf(needle, from, Qt::CaseInsensitive);
}

bool containsAny(const QString &hay, const QStringList &needles)
{
    for (const QString &n : needles) {
        if (indexOfNoCase(hay, n) >= 0)
            return true;
    }
    return false;
}

// 切一列：从 from 到 to（to < 0 表示到行尾），再 trim
QString sliceColumn(const QString &line, int from, int to)
{
    if (from < 0 || from >= line.size())
        return {};
    const int len = (to > from) ? (to - from) : (line.size() - from);
    return line.mid(from, len).trimmed();
}

bool isSeparatorLine(const QString &line)
{
    const QString t = line.trimmed();
    if (t.isEmpty())
        return true;
    // pyOCD 的表头分隔行：全是 - 或 = （允许夹杂空格）
    for (const QChar c : t) {
        if (c != QLatin1Char('-') && c != QLatin1Char('=') && c != QLatin1Char(' '))
            return false;
    }
    return true;
}

ProbeScanResult failFast(ProbeKind kind, const QString &output, const QString &why)
{
    ProbeScanResult r;
    r.kind = kind;
    r.ok = false;
    r.error = why;
    r.rawOutput = clipped(output);
    return r;
}

// ---- pyOCD ----
ProbeScanResult parsePyOcd(const QString &output, int exitCode)
{
    // 0.46 的输出形态：一张 "Probe/Board | Unique ID | Target" 的等宽表；
    // 没有探针时是一句 "No available debug probes are connected"。
    static const QStringList noProbeSignals{
        QStringLiteral("No available debug probes"),
        QStringLiteral("No debug probes"),
        QStringLiteral("No probes were found"),
        QStringLiteral("No connected probes"),
    };

    // 先找表头：同时含 Probe 与 Unique ID 的那一行。退出码检查放在表解析之后 ——
    // GBK 控制台 + 未知目标时 pyOCD 打完探针行才崩（退出码 1），数据已在表里。
    const QStringList lines = output.split(QLatin1Char('\n'));
    int header = -1;
    for (int i = 0; i < lines.size(); ++i) {
        if (indexOfNoCase(lines[i], QStringLiteral("Probe")) >= 0
            && indexOfNoCase(lines[i], QStringLiteral("Unique ID")) >= 0) {
            header = i;
            break;
        }
    }

    if (header >= 0) {
        const int colBoard = indexOfNoCase(lines[header], QStringLiteral("Probe"));
        const int colId = indexOfNoCase(lines[header], QStringLiteral("Unique ID"));
        const int colTarget = indexOfNoCase(lines[header], QStringLiteral("Target"));

        ProbeScanResult r;
        r.kind = ProbeKind::PyOcd;
        r.ok = true;
        r.rawOutput = clipped(output);

        for (int i = header + 1; i < lines.size(); ++i) {
            const QString &line = lines[i];
            if (isSeparatorLine(line))
                continue;
            if (line.size() <= colBoard)
                continue;

            // pyOCD 对"一个物理探针、多个 USB 接口"的探针（如 Air32 DAP 的
            // bulk v2 + HID v1）把后续接口打成无行号的续行：# 列为空、共享主行
            // 的 target 列（2026-11-21 真机实测：Arm Air32 CMSIS-DAP 长号 +
            // "air smaller-F103CC" 续行）。续行不是独立探针，跳过，否则设置页
            // 会把同一块板列成两条。判据：主行 # 列必有行号数字，续行没有。
            const bool continuationRow =
                !lines[i].left(qMax(colBoard, 0)).contains(QRegularExpression(QStringLiteral("\\d")));
            if (continuationRow && !r.probes.isEmpty())
                continue;

            ProbeInfo p;
            p.kind = ProbeKind::PyOcd;
            p.rawLine = line.trimmed();
            p.board = sliceColumn(line, colBoard, colId);
            p.uniqueId = (colId > 0) ? sliceColumn(line, colId, colTarget) : QString();
            p.target = (colTarget > 0) ? sliceColumn(line, colTarget, -1) : QString();

            // 真探针行必有 Unique ID 且不含空格；崩出来的 traceback 碎片
            // （"...codec can't encode character..."）两样至少缺一样，在这滤掉。
            // uid 恰为 "0" 的行也滤：pylink 1.7 的枚举结构与 SEGGER V8.12+ 的
            // JLINKARM_EMU_INFO 不再兼容，读出的序列号恒为 0、型号恒 unknown
            //（2026-11-21 真机实测）——这种条目传 --uid 0 只会让 pyOCD 永远等，
            // J-Link 该走 jlink 后端（序列号经 Commander ShowEmuList 拿，是准的）。
            const QString id = p.uniqueId.trimmed();
            if (p.board.isEmpty() || id.isEmpty() || id.contains(QLatin1Char(' '))
                || id == QLatin1String("0"))
                continue;
            r.probes.append(p);
        }

        if (!r.probes.isEmpty()) {
            if (exitCode != 0)
                r.toolNote = Tr::tr(
                                 "pyocd list 异常退出（退出码 %1），输出被截断；探针按已收到的内容识别")
                                 .arg(exitCode);
            return r;
        }
        // 表在但一行数据都没解析出来
        if (exitCode != 0)
            return failFast(ProbeKind::PyOcd, output,
                            Tr::tr("pyocd list 退出码 %1").arg(exitCode));
        r.noProbesReported = true;   // 表在、无数据行，仍算"没探针"
        return r;
    }

    // 没有表头
    if (exitCode != 0)
        return failFast(ProbeKind::PyOcd, output,
                        Tr::tr("pyocd list 退出码 %1").arg(exitCode));

    if (containsAny(output, noProbeSignals)) {
        ProbeScanResult r;
        r.kind = ProbeKind::PyOcd;
        r.ok = true;
        r.noProbesReported = true;
        r.rawOutput = clipped(output);
        return r;
    }
    return failFast(ProbeKind::PyOcd, output,
                    Tr::tr("认不出 pyocd list 的输出（既没有表头也没有「无探针」提示）"));
}

// ---- SEGGER J-Link ----
ProbeScanResult parseJLink(const QString &output, int exitCode)
{
    static const QStringList noProbeSignals{
        QStringLiteral("No emulators connected"),
        QStringLiteral("No emulators found"),
        QStringLiteral("No J-Link emulators"),
        QStringLiteral("No emulators are connected"),
        QStringLiteral("No Emulators"),
    };

    if (exitCode != 0)
        return failFast(ProbeKind::JLink, output,
                        Tr::tr("J-Link Commander 退出码 %1：%2")
                            .arg(exitCode)
                            .arg(clipped(output).simplified().left(200)));

    if (containsAny(output, noProbeSignals)) {
        ProbeScanResult r;
        r.kind = ProbeKind::JLink;
        r.ok = true;
        r.noProbesReported = true;
        r.rawOutput = clipped(output);
        return r;
    }

    // SEGGER 的输出里序列号是唯一稳定的字段：S/N: 12345678 / Serial No: ...
    // 型号出现在 Firmware: / "J-Link V8 compiled" 这类行里，取来当 board 显示。
    ProbeScanResult r;
    r.kind = ProbeKind::JLink;
    r.ok = true;
    r.rawOutput = clipped(output);

    QString lastFirmware;
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString &lineRaw : lines) {
        const QString line = lineRaw.trimmed();
        if (line.isEmpty())
            continue;

        const int fw = indexOfNoCase(line, QStringLiteral("Firmware:"));
        if (fw >= 0) {
            lastFirmware = line.mid(fw + 9).trimmed();
            continue;
        }

        const int pn = indexOfNoCase(line, QStringLiteral("ProductName:"));
        if (pn >= 0) {
            // "ProductName: J-Link PLUS" 行尾（或逗号前）是型号，拿来做显示名
            QString product = line.mid(pn + 12).trimmed();
            const int comma = product.indexOf(QLatin1Char(','));
            if (comma > 0)
                product = product.left(comma).trimmed();
            if (!product.isEmpty())
                lastFirmware = product;
        }

        // V8.x 的 ShowEmuList 行写 "Serial number: 602717758"，老固件/文档写 S/N:，两个都认
        int sn = indexOfNoCase(line, QStringLiteral("S/N:"));
        int snLen = 4;
        if (sn < 0) {
            sn = indexOfNoCase(line, QStringLiteral("Serial number:"));
            snLen = 14;
        }
        if (sn < 0)
            continue;

        QString id = line.mid(sn + snLen).trimmed();
        // 同一行后面可能还有别的字段（"Serial number: 0, ProductName: ..."），
        // 只取第一段——空格或逗号之前
        const int sp = id.indexOf(QLatin1Char(' '));
        if (sp > 0)
            id = id.left(sp);
        const int comma = id.indexOf(QLatin1Char(','));
        if (comma > 0)
            id = id.left(comma);
        if (id.isEmpty())
            continue;
        // 枚举坏态假条目：V8.12/V7.98 DLL（含 Commander 自身）在 USB 态异常时
        // Serial number 恒报 0 而 PnP 层序列号仍正常（2026-11-21 真机实测），
        // uid 0 的条目没法被任何后端使用，滤掉别进下拉
        if (id == QLatin1String("0"))
            continue;

        ProbeInfo p;
        p.kind = ProbeKind::JLink;
        p.board = lastFirmware.isEmpty() ? QStringLiteral("J-Link") : lastFirmware;
        p.uniqueId = id;
        p.rawLine = line;
        r.probes.append(p);
    }

    if (r.probes.isEmpty())
        r.noProbesReported = true;
    return r;
}

// R-P2：被停线程里的 pyocd / J-Link 枚举必须能感知打断（stopThread 先
// requestInterruption 再等 20s）——堵死在 waitForFinished 里等 terminate 的话
// 线程栈直接死掉、QProcess 析构不跑，pyocd 子进程成孤儿继续占住探针。
bool threadStopRequested()
{
    QThread *t = QThread::currentThread();
    return t && t->isInterruptionRequested();
}

// 等价 waitForFinished(timeoutMs)：200ms 分片轮询，打断或到点都 kill + 收尸
// 后早退（与原超时口径一致）。正常退出返回 true。
bool waitFinishedInterruptible(QProcess &p, int timeoutMs)
{
    QElapsedTimer clock;
    clock.start();
    while (!p.waitForFinished(200)) {
        if (threadStopRequested() || clock.elapsed() >= timeoutMs) {
            p.kill();
            p.waitForFinished(2000);
            return false;
        }
    }
    return true;
}

QString runCapture(const QString &exe, const QStringList &args, int timeoutMs, int *exitCodeOut,
                   bool utf8Output = false)
{
    if (exitCodeOut)
        *exitCodeOut = -1;
    if (!QFileInfo::exists(exe))
        return {};
    if (threadStopRequested())   // 已打断：不再起新子进程
        return {};

    QProcess p;
    // pip 版 pyocd.exe 是 Python 脚本：管道输出默认走系统 locale（中文 Windows = GBK），
    // 遇到 ✔/✖ 符号直接 UnicodeEncodeError（退出码 1 + traceback 混进输出）。
    // 固定 UTF-8，native 工具（J-Link）不认识这个变量，无副作用。
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
    p.setProcessEnvironment(env);
    p.setProgram(exe);
    p.setArguments(args);
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start();
    if (!p.waitForStarted(timeoutMs)) {
        // F9-5：同 toolchain_probe——启动超时也要 kill + 收尸，别把 pyOCD/J-Link
        // 枚举进程留在后台占住探针，栈上 QProcess 析构时还会打运行期警告。
        if (p.state() != QProcess::NotRunning) {
            p.kill();
            p.waitForFinished(2000);
        }
        return {};
    }
    if (!waitFinishedInterruptible(p, timeoutMs))
        return {};
    if (exitCodeOut)
        *exitCodeOut = (p.exitStatus() == QProcess::NormalExit) ? p.exitCode() : -1;
    const QByteArray raw = p.readAll();
    return utf8Output ? QString::fromUtf8(raw) : QString::fromLocal8Bit(raw);
}

} // namespace

QString probeKindName(ProbeKind kind)
{
    switch (kind) {
    case ProbeKind::PyOcd: return QStringLiteral("pyocd");
    case ProbeKind::JLink: return QStringLiteral("jlink");
    }
    return QStringLiteral("unknown");
}

bool probeKindFromName(const QString &name, ProbeKind *out)
{
    const QString n = name.trimmed().toLower();
    if (n == QLatin1String("pyocd") || n == QLatin1String("py-ocd")) {
        if (out) *out = ProbeKind::PyOcd;
        return true;
    }
    if (n == QLatin1String("jlink") || n == QLatin1String("j-link")
        || n == QLatin1String("segger")) {
        if (out) *out = ProbeKind::JLink;
        return true;
    }
    return false;
}

QString ProbeInfo::describe() const
{
    QStringList parts;
    parts << probeKindName(kind);
    if (!board.isEmpty())
        parts << board;
    if (!uniqueId.isEmpty())
        parts << QStringLiteral("(%1)").arg(uniqueId);
    if (!target.isEmpty())
        parts << QStringLiteral("target=%1").arg(target);
    return parts.join(QLatin1Char(' '));
}

QString ProbeScanResult::summary() const
{
    const QString k = probeKindName(kind);
    QString s;
    if (!ok)
        s = Tr::tr("%1: 失败 —— %2").arg(k, error);
    else if (probes.isEmpty())
        s = Tr::tr("%1: 没有可用探针%2").arg(k,
            noProbesReported ? Tr::tr("（工具明确报告 0 个）") : QString());
    else
        s = Tr::tr("%1: %2 个探针").arg(k).arg(probes.size());
    if (!toolNote.isEmpty())
        s += Tr::tr("（%1）").arg(toolNote);
    return s;
}

ProbeScanResult parseProbeListing(ProbeKind kind, const QString &output, int exitCode,
                                  const QString &stderrText)
{
    // stderr 并进 output 一起看：mergeted 通道时调用方传空即可
    QString text = output;
    if (!stderrText.isEmpty())
        text = text + QLatin1Char('\n') + stderrText;

    return (kind == ProbeKind::JLink) ? parseJLink(text, exitCode)
                                      : parsePyOcd(text, exitCode);
}

// ---- 配置 uid ↔ 在线探针 匹配 ----

namespace {

int commonPrefixLength(const QString &a, const QString &b)
{
    const int n = qMin(a.size(), b.size());
    int i = 0;
    while (i < n && a.at(i) == b.at(i))
        ++i;
    return i;
}

QString probeListText(const QList<ProbeInfo> &probes)
{
    QStringList lines;
    for (const ProbeInfo &p : probes)
        lines << QStringLiteral("    - ") + p.describe();
    return lines.join(QLatin1Char('\n'));
}

} // namespace

ProbeUidResolution resolveProbeUidFromList(const QString &configuredUid,
                                           const QList<ProbeInfo> &probes)
{
    QList<ProbeInfo> valid;
    for (const ProbeInfo &p : probes) {
        // uid "0" = pylink 与 SEGGER V8.12+ 枚举结构不兼容的假条目（2026-11-21 实测），
        // 与 parsePyOcd 的过滤口径一致——这里再滤一道，防调用方拿原始列表绕进来
        if (p.uniqueId.isEmpty() || p.uniqueId == QLatin1String("0"))
            continue;
        valid.append(p);
    }

    ProbeUidResolution r;

    if (configuredUid.trimmed().isEmpty()) {
        if (valid.isEmpty()) {
            // 交后端自挑（老行为）：pyOCD 没给 uid 会自己枚举，有它自己的报错路径
            r.passThrough = true;
            return r;
        }
        if (valid.size() == 1) {
            r.uid = valid.first().uniqueId;
            r.note = Tr::tr("未配置探针 uid，自动选定唯一在线探针 %1（%2）")
                         .arg(valid.first().uniqueId, valid.first().board);
            return r;
        }
        r.note = Tr::tr("在线探针有 %1 个而未配置 uid，无法自动选定，请在设置里选一个：\n%2")
                     .arg(valid.size())
                     .arg(probeListText(valid));
        return r;
    }

    const QString cfg = configuredUid.trimmed();
    for (const ProbeInfo &p : valid) {
        if (p.uniqueId == cfg) {
            r.uid = cfg;
            r.passThrough = true;
            return r;
        }
    }
    // 前缀命中 → 原样传，pyOCD 原生支持前缀匹配。短于 8 位的前缀不放行：
    // "0" 这种单字符会把长 uid 全匹配上，命中假条目时就是"永远等"的根源。
    if (cfg.size() >= 8) {
        for (const ProbeInfo &p : valid) {
            if (p.uniqueId.startsWith(cfg)) {
                r.uid = cfg;
                r.passThrough = true;
                return r;
            }
        }
    }

    // 配置 uid 没命中任何在线探针：uid 漂移（重插 USB）/探针换了/拔了
    if (valid.isEmpty()) {
        r.note = Tr::tr("配置的探针 uid %1 不在线，也没有其他 pyOCD 探针在线。"
                        "确认探针已接 USB 后重试").arg(cfg);
        return r;
    }
    if (valid.size() == 1) {
        r.uid = valid.first().uniqueId;
        r.note = Tr::tr("配置的探针 uid %1 没匹配上（探针重插后序列号可能变化），"
                        "已自动切到唯一在线探针 %2（%3）")
                     .arg(cfg, valid.first().uniqueId, valid.first().board);
        return r;
    }
    // 多探针：反向前缀（探针 uid 是配置的前缀，漂移只增不减时命中）
    // 或公共前缀 ≥8 位唯一化；仍歧义就报清单，绝不猜。
    QList<ProbeInfo> candidates;
    for (const ProbeInfo &p : valid) {
        if (cfg.startsWith(p.uniqueId) || commonPrefixLength(p.uniqueId, cfg) >= 8)
            candidates.append(p);
    }
    if (candidates.size() == 1) {
        r.uid = candidates.first().uniqueId;
        r.note = Tr::tr("配置的探针 uid %1 没匹配上，按公共前缀唯一匹配到 %2（%3）")
                     .arg(cfg, candidates.first().uniqueId, candidates.first().board);
        return r;
    }
    r.note = Tr::tr("配置的探针 uid %1 不在线，且在线探针有 %2 个、无法唯一区分，"
                    "请在设置里重新选择：\n%3")
                 .arg(cfg).arg(valid.size()).arg(probeListText(valid));
    return r;
}

ProbeUidResolution resolvePyOcdProbeUid(const QString &configuredUid, const QString &toolRoot)
{
    ProbeUidResolution r;
    // 只枚举 pyocd 后端：scanAll 还会跑 J-Link Commander（好几秒），这里用不着
    QList<ProbeBackend> backends;
    for (const ProbeBackend &b : ProbeDetector::defaultBackends(toolRoot)) {
        if (b.kind == ProbeKind::PyOcd)
            backends.append(b);
    }
    if (backends.isEmpty()) {
        r.passThrough = true;   // 找不到 pyocd.exe：交后端走它自己的报错路径
        return r;
    }
    const ProbeScanResult scan = ProbeDetector(backends).scan(backends.first());
    if (!scan.ok) {
        if (configuredUid.trimmed().isEmpty()) {
            r.passThrough = true;   // 没配置也没扫到：交后端
            return r;
        }
        r.note = Tr::tr("pyOCD 探针枚举失败（%1），无法核对配置的 uid %2")
                     .arg(scan.error, configuredUid.trimmed());
        return r;
    }
    return resolveProbeUidFromList(configuredUid, scan.probes);
}

QList<ProbeBackend> ProbeDetector::defaultBackends(const QString &toolRoot)
{
    QList<ProbeBackend> list;

    // pyOCD 优先：它直接吃 .pack，与包同源（Q4）。
    // 查找顺序：环境变量 → <toolRoot>/sdk/pyocd/pyocd.exe →
    // <toolRoot>/sdk/python311/Scripts/pyocd.exe（pip venv 布局）→ PATH 上的裸名。
    auto pickExe = [](const QString &envName, const QStringList &candidates,
                      const QString &bareName) -> QString {
        const QString fromEnv = qEnvironmentVariable(envName.toLatin1().constData());
        if (!fromEnv.isEmpty())
            return fromEnv;
        for (const QString &c : candidates) {
            if (!c.isEmpty() && QFileInfo::exists(c))
                return c;
        }
        return bareName;   // 交给 PATH 解析；找不到会在 scan() 里变成 failedToStart
    };

    ProbeBackend pyocd;
    pyocd.kind = ProbeKind::PyOcd;
    pyocd.args = {QStringLiteral("list")};
    pyocd.timeoutMs = 20000;
    pyocd.exe = pickExe(
        QStringLiteral("MCUPACK_PYOCD"),
        {toolRoot.isEmpty() ? QString()
                            : toolRoot + QStringLiteral("/sdk/pyocd/pyocd.exe"),
         toolRoot.isEmpty() ? QString()
                            : toolRoot + QStringLiteral("/sdk/python311/Scripts/pyocd.exe")},
        QStringLiteral("pyocd.exe"));
    list.append(pyocd);

    // J-Link：SEGGER 装在各版本子目录里（JLink_V812 / JLink_V794 ...），
    // 环境变量优先，否则扫 Program Files 下最靠后的那个版本目录
    // （根目录取自环境变量，O2 减硬编码，缺省回退标准值）。
    QStringList jlinkCandidates;
    const QStringList roots{
        qEnvironmentVariable("ProgramFiles", QStringLiteral("C:/Program Files"))
            + QStringLiteral("/SEGGER"),
        qEnvironmentVariable("ProgramFiles(x86)", QStringLiteral("C:/Program Files (x86)"))
            + QStringLiteral("/SEGGER")};
    for (const QString &root : roots) {
        const QDir dir(root);
        if (!dir.exists())
            continue;
        // 按目录名倒序取第一个，等价于"用最新装的版本"
        const QStringList subs = dir.entryList({QStringLiteral("JLink*")}, QDir::Dirs | QDir::NoDotAndDotDot,
                                               QDir::Name | QDir::Reversed);
        for (const QString &sub : subs) {
            const QString exe = dir.filePath(sub + QStringLiteral("/JLink.exe"));
            if (QFileInfo::exists(exe)) {
                jlinkCandidates.append(exe);
                break;
            }
        }
    }

    ProbeBackend jlink;
    jlink.kind = ProbeKind::JLink;
    jlink.args = {};   // scan() 里补 -CommandScript
    jlink.timeoutMs = 20000;
    jlink.exe = pickExe(QStringLiteral("MCUPACK_JLINK"), jlinkCandidates,
                        QStringLiteral("JLink.exe"));
    list.append(jlink);

    return list;
}

ProbeDetector::ProbeDetector(const QList<ProbeBackend> &backends)
    : m_backends(backends)
{
}

ProbeScanResult ProbeDetector::scan(const ProbeBackend &backend) const
{
    ProbeBackend b = backend;

    // J-Link 的枚举没有一行式命令行，只能给它一个 commander script。
    // 坑（实测踩出来的）：
    //   1. 参数是 -CommandFile，V8.12 不认 -CommandScript；
    //   2. 不能用 QTemporaryFile：它的引擎为了 autoRemove 在父进程里保留
    //      重复句柄，J-Link Commander 打开脚本会撞共享冲突（"Could not open
    //      J-Link Command File"，退出码 1）。改用普通 QFile + 唯一文件名，
    //      close 后句柄确定释放，扫完手动删。
    QString scriptPath;
    if (b.kind == ProbeKind::JLink && b.args.isEmpty()) {
        scriptPath = QDir::tempPath() + QLatin1Char('/') + QStringLiteral("mcupack-probe-")
                     + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)
                     + QStringLiteral(".jlink");
        QFile script(scriptPath);
        if (script.open(QIODevice::WriteOnly | QIODevice::Text)) {
            script.write("ShowEmuList\nExit\n");
            script.close();
            b.args = {QStringLiteral("-CommandFile"), scriptPath};
        } else {
            ProbeScanResult r;
            r.kind = b.kind;
            r.error = Tr::tr("无法创建 J-Link 命令脚本（临时目录不可写）");
            return r;
        }
    }

    if (b.exe.isEmpty()) {
        // D74：早退也须清理上面已写出的 J-Link 脚本，避免每次扫描残留 *.jlink
        if (!scriptPath.isEmpty())
            QFile::remove(scriptPath);
        ProbeScanResult r;
        r.kind = b.kind;
        r.error = Tr::tr("未配置可执行文件");
        return r;
    }

    // 带路径的 exe 必须先确认存在；裸名（不含分隔符）交给 QProcess 走 PATH。
    const bool hasDirPart = b.exe.contains(QLatin1Char('/'))
                            || b.exe.contains(QLatin1Char('\\'));
    if (hasDirPart && !QFileInfo::exists(b.exe)) {
        if (!scriptPath.isEmpty())
            QFile::remove(scriptPath);
        ProbeScanResult r;
        r.kind = b.kind;
        r.error = Tr::tr("未找到 %1").arg(b.exe);
        return r;
    }

    int exitCode = -1;
    const QString out = runCapture(b.exe, b.args, b.timeoutMs, &exitCode,
                                   b.kind == ProbeKind::PyOcd);
    if (!scriptPath.isEmpty())
        QFile::remove(scriptPath);
    if (exitCode == -1 && out.isEmpty()) {
        ProbeScanResult r;
        r.kind = b.kind;
        r.error = Tr::tr("%1 没能跑起来（未安装 / 不在 PATH / 超时）").arg(b.exe);
        return r;
    }
    return parseProbeListing(b.kind, out, exitCode, QString());
}

QList<ProbeScanResult> ProbeDetector::scanAll() const
{
    QList<ProbeScanResult> all;
    for (const ProbeBackend &b : m_backends) {
        // ProbeScanTask 被 stopThread 强停：剩余后端不再枚举（runCapture 已不起新子进程）
        if (threadStopRequested())
            break;
        all.append(scan(b));
    }
    return all;
}

QString ProbeDetector::describeAll(const QList<ProbeScanResult> &results)
{
    QStringList lines;
    int total = 0;
    for (const ProbeScanResult &r : results) {
        total += r.probes.size();
        lines << r.summary();
        for (const ProbeInfo &p : r.probes)
            lines << QStringLiteral("    - ") + p.describe();
    }
    lines << Tr::tr("合计: %1 个探针").arg(total);
    return lines.join(QLatin1Char('\n'));
}

} // namespace McuPack::Infra
