// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "debugserver/debug_server_supervisor.h"

#include <QDir>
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

QString resolveDebugServerExecutable(DebugBackend backend, const QString &explicitDir,
                                     const QString &toolRoot)
{
    const QStringList names = debugServerExecutableNames(backend);
    if (!explicitDir.isEmpty()) {
        for (const QString &name : names) {
            const QString path = QDir(explicitDir).filePath(name);
            if (QFileInfo::exists(path))
                return path;
        }
    }
    if (!toolRoot.isEmpty()) {
        const QString sdkDir = toolRoot + QStringLiteral("/sdk/") + debugBackendName(backend);
        for (const QString &name : names) {
            const QString path = sdkDir + QLatin1Char('/') + name;
            if (QFileInfo::exists(path))
                return path;
        }
    }
    // SEGGER 安装包不往 PATH 里加（默认 C:\Program Files\SEGGER\JLink_Vxxx），
    // 显式扫标准安装根目录，目录名倒序取最新版本。
    const QStringList seggerRoots{
        QStringLiteral("C:/Program Files/SEGGER"),
        QStringLiteral("C:/Program Files (x86)/SEGGER"),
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

DebugServerPlan buildDebugServerPlan(const DebugServerRequest &request)
{
    DebugServerPlan plan;
    plan.backend = request.backend;
    plan.executable = request.executable;
    plan.targetName = request.targetName;
    plan.packPath = request.packPath;
    plan.probeUid = request.probeUid.trimmed();
    plan.connectMode = normalizeConnectMode(request.connectMode);
    plan.gdbPort = request.gdbPort;
    plan.freezeWatchdog = request.freezeWatchdog;

    if (request.executable.isEmpty()) {
        plan.error = QStringLiteral("没找到调试服务器可执行文件（%1）")
                         .arg(debugServerExecutableNames(request.backend).join(QStringLiteral(" / ")));
        return plan;
    }
    if (request.targetName.isEmpty() && request.backend != DebugBackend::OpenOcd) {
        plan.error = QStringLiteral("器件名为空，无法推导调试目标（mcu_project.json 的 device.name）");
        return plan;
    }

    const QString port = QString::number(request.gdbPort > 0 ? request.gdbPort : 3333);
    const QString uid = plan.probeUid;
    const QString connectMode = plan.connectMode;

    switch (request.backend) {
    case DebugBackend::PyOcd:
        // pyocd gdbserver --target <dev> [--uid <sn>] [--connect <mode>] [-p port]（§6.6.5）
        plan.arguments << QStringLiteral("gdbserver") << QStringLiteral("--target")
                       << request.targetName;
        if (!uid.isEmpty())
            plan.arguments << QStringLiteral("--uid") << uid;
        if (!connectMode.isEmpty()) {
            // 老 ST-Link 断点停不住就靠这个：复位线上挂住再连（M47）
            plan.arguments << QStringLiteral("--connect") << connectMode;
        }
        plan.arguments << QStringLiteral("-p") << port;
        if (!request.packPath.isEmpty())
            plan.arguments << QStringLiteral("--pack") << request.packPath;
        if (request.freezeWatchdog)
            plan.notes << QStringLiteral("看门狗冻结：pyOCD 侧要靠 target 的 SVD/device 描述，本版未接线");
        break;

    case DebugBackend::JLink:
        // JLinkGDBServerCL -device <dev> [-select USB=<sn>] -if SWD -speed 4000 -port <port>
        plan.arguments << QStringLiteral("-device") << request.targetName;
        if (!uid.isEmpty())
            plan.arguments << QStringLiteral("-select") << QStringLiteral("USB=%1").arg(uid);
        plan.arguments << QStringLiteral("-if") << QStringLiteral("SWD")
                       << QStringLiteral("-speed") << QStringLiteral("4000")
                       << QStringLiteral("-port") << port;
        plan.notes << QStringLiteral("J-Link 不认 .pack：flash 算法走 SEGGER 自家库");
        if (!connectMode.isEmpty())
            plan.notes << QStringLiteral("J-Link GDB Server 没有 --connect 等价参数，连接模式 %1 仅对 pyOCD 生效")
                              .arg(connectMode);
        break;

    case DebugBackend::OpenOcd:
        // 还差 interface/target cfg 映射（§6.6.1 的映射表没落），先别拼一条只会报错的命令
        plan.error = QStringLiteral("OpenOCD 后端命令行未接线：缺 interface/target cfg 映射；"
                                    "P0-3 只跑 pyOCD（D12 的兜底后端留到 P3）");
        break;
    }

    return plan;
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
    commands << (options.useExtendedRemote
                      ? QStringLiteral("target extended-remote localhost:%1")
                            .arg(options.gdbPort)
                      : QStringLiteral("target remote localhost:%1").arg(options.gdbPort));
    if (!options.monitorCommand.isEmpty())
        commands << options.monitorCommand;
    if (options.loadImage)
        commands << QStringLiteral("load");
    commands << QStringLiteral("break main") << QStringLiteral("continue")
             << QStringLiteral("info registers pc") << QStringLiteral("bt");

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

QStringList splitCompleteLines(QString &buffer)
{
    QStringList lines;
    int newline = -1;
    while ((newline = buffer.indexOf(QLatin1Char('\n'))) >= 0) {
        QString line = buffer.left(newline);
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        buffer.remove(0, newline + 1);
        if (!line.trimmed().isEmpty())
            lines << line.trimmed();
    }
    // 一直不换行的输出（进度条之类）：只保留尾巴，别让它把内存吃穿，
    // 也别把半行当整行去匹配端口。
    if (buffer.size() > 8192)
        buffer = buffer.right(1024);
    return lines;
}

DebugServerSupervisor::DebugServerSupervisor(QObject *parent)
    : QObject(parent)
{
}

DebugServerSupervisor::~DebugServerSupervisor()
{
    stop();
}

bool DebugServerSupervisor::start(const DebugServerPlan &plan)
{
    if (!plan.isValid()) {
        m_lastError = plan.error.isEmpty() ? QStringLiteral("调试服务器参数不完整") : plan.error;
        emit failed(m_lastError);
        return false;
    }

    stop();   // 单设备独占（§6.6.5）：同一探针不能同时挂两个 server

    m_log.clear();
    m_readyEmitted = false;
    m_lastError.clear();

    // 端口先探测再启动：plan.gdbPort 是"希望"，实际端口要重拼一次命令行
    const int actualPort = pickFreeTcpPort(plan.gdbPort);
    DebugServerPlan effective = plan;
    if (actualPort != plan.gdbPort && plan.customCommandLine) {
        // 自定义命令行里端口是写死的，重拼会拼出一条完全不相干的命令
        m_lastError = QStringLiteral("端口 %1 被占用，自定义命令行里无法替换端口；请换一个 --port 再试")
                          .arg(plan.gdbPort);
        emit failed(m_lastError);
        return false;
    }
    if (actualPort != plan.gdbPort) {
        DebugServerRequest rebuilt;
        rebuilt.backend = plan.backend;
        rebuilt.executable = plan.executable;
        rebuilt.targetName = plan.targetName;
        rebuilt.packPath = plan.packPath;
        rebuilt.probeUid = plan.probeUid;
        rebuilt.connectMode = plan.connectMode;
        rebuilt.freezeWatchdog = plan.freezeWatchdog;
        rebuilt.gdbPort = actualPort;
        effective = buildDebugServerPlan(rebuilt);
        effective.notes << QStringLiteral("GDB 端口 %1 被占用，顺延到 %2")
                               .arg(plan.gdbPort)
                               .arg(actualPort);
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
            finishFailure(QStringLiteral("调试服务器启动失败：%1")
                              .arg(m_process ? m_process->errorString() : QString()));
        }
    });
    connect(m_process, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus status) {
                if (m_stopping)
                    return;
                const QString why = status == QProcess::CrashExit
                    ? QStringLiteral("调试服务器异常退出")
                    : QStringLiteral("调试服务器退出（code %1）").arg(exitCode);
                finishFailure(why);
            });

    m_process->start();
    // 只等"进程起来了"，不等它 listen：listen 由输出驱动，超时由定时器兜
    if (!m_process->waitForStarted(3000)) {
        finishFailure(QStringLiteral("调试服务器没能启动"));
        return false;
    }

    if (!m_readyTimer) {
        m_readyTimer = new QTimer(this);
        m_readyTimer->setSingleShot(true);
        connect(m_readyTimer, &QTimer::timeout, this, [this] {
            if (!m_process || m_readyEmitted)
                return;
            finishFailure(QStringLiteral("调试服务器 %1 ms 内没有报 listening 端口")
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
        return;
    }
    QProcess *proc = m_process;
    m_process = nullptr;   // 先摘：后面的 finished 信号不要再走失败路径
    m_stopping = true;

    if (proc->state() != QProcess::NotRunning) {
        const qint64 pid = proc->processId();
#ifdef Q_OS_WIN
        // M40b：GDB server 常是个壳（cmd / python launcher 之类），杀壳子会留下真占探针的子进程。
        // 用 taskkill /T 杀整棵树，再落到 QProcess 自己的 terminate/kill 兜底。
        if (pid > 0) {
            const QString taskkill = QDir::fromNativeSeparators(
                qEnvironmentVariable("SystemRoot", QStringLiteral("C:\\Windows"))
                + QStringLiteral("/System32/taskkill.exe"));
            QProcess::execute(taskkill,
                              {QStringLiteral("/F"), QStringLiteral("/T"),
                               QStringLiteral("/PID"), QString::number(pid)});
        }
#endif
        if (!proc->waitForFinished(3000)) {
            proc->terminate();
            if (!proc->waitForFinished(2000)) {
                proc->kill();
                proc->waitForFinished(1000);
            }
        }
    }
    proc->deleteLater();
    m_stopping = false;
    m_gdbPort = 0;
    m_readyEmitted = false;
    emit stopped();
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
    m_outBuffer += QString::fromLocal8Bit(m_process->readAllStandardOutput());
    const QStringList lines = splitCompleteLines(m_outBuffer);
    for (const QString &line : lines) {
        appendLog(line);
        handleReadyLine(line);
    }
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
        const qint64 pid = proc->processId();
#ifdef Q_OS_WIN
        if (pid > 0 && proc->state() != QProcess::NotRunning) {
            const QString taskkill = QDir::fromNativeSeparators(
                qEnvironmentVariable("SystemRoot", QStringLiteral("C:\\Windows"))
                + QStringLiteral("/System32/taskkill.exe"));
            QProcess::execute(taskkill, {QStringLiteral("/F"), QStringLiteral("/T"),
                                         QStringLiteral("/PID"), QString::number(pid)});
        }
#endif
        proc->waitForFinished(1000);
        proc->deleteLater();
        m_stopping = false;
    }
    m_gdbPort = 0;
    m_readyEmitted = false;
    emit failed(reason);
}

} // namespace McuPack::Infra
