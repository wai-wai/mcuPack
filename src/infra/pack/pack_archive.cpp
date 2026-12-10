// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pack/pack_archive.h"

#include "mcupacktr.h"

#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>

#include <QtCore/private/qzipreader_p.h>

namespace McuPack::Infra {

PackArchive::PackArchive(const QString &packPath, const Limits &limits)
    : m_packPath(packPath)
    , m_limits(limits)
{
    // v2.181：目录形态——商店/手动导入的落库结果就是解压目录
    // <packsRoot>/<vendor>/<pack>/<version>/，pdsc 是磁盘散文件。
    if (QFileInfo(packPath).isDir()) {
        m_dirMode = true;
        return;
    }

    m_zip = std::make_unique<QZipReader>(packPath);
    if (!m_zip->isReadable()) {
        m_error = Tr::tr("pack 打不开或不是合法 zip：%1（status=%2）")
                      .arg(packPath)
                      .arg(int(m_zip->status()));
        m_zip.reset();
        return;
    }

    // M40：条目数与声明的解压总量在打开时就判，别等到解析器逐条读到一半才发现
    QString why;
    if (!checkCatalog(filePaths(), &why)) {
        m_error = Tr::tr("%1：%2").arg(packPath, why);
        m_zip.reset();
    }
}

PackArchive::~PackArchive() = default;

bool PackArchive::checkCatalog(const QStringList &paths, QString *why) const
{
    if (paths.size() > m_limits.maxEntries) {
        if (why) {
            *why = Tr::tr("条目数超限：%1 条 > 上限 %2（疑似 zip 条目爆炸）")
                       .arg(paths.size())
                       .arg(m_limits.maxEntries);
        }
        return false;
    }
    if (m_dirMode)
        return true;   // 目录形态没有中央目录可查；单条/累计限额照常在 read 路径把关
    qint64 total = 0;
    for (const QZipReader::FileInfo &info : m_zip->fileInfoList()) {
        if (info.isDir || !info.isValid())
            continue;
        total += qint64(info.size);
        if (total > m_limits.maxTotalBytes) {
            if (why) {
                *why = Tr::tr("声明的解压总量超限：> %1 MB（上限 %2 MB，疑似 zip bomb）")
                           .arg(total / (1024 * 1024))
                           .arg(m_limits.maxTotalBytes / (1024 * 1024));
            }
            return false;
        }
    }
    return true;
}

qint64 PackArchive::declaredSize(const QString &entry) const
{
    if (!m_zip)
        return -1;
    for (const QZipReader::FileInfo &info : m_zip->fileInfoList()) {
        if (info.isFile && info.filePath == entry)
            return qint64(info.size);
    }
    return -1;
}

QStringList PackArchive::filePaths() const
{
    QStringList out;
    if (m_dirMode) {
        // 目录形态：递归列出包根下全部文件，相对路径与 zip 条目同口径（'/' 分隔）
        QDirIterator it(m_packPath, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            if (out.size() >= m_limits.maxEntries)
                break;   // 与 zip 条目数上限同闸；不置 error，读路径会如实报缺条目
            out.append(QDir(m_packPath).relativeFilePath(it.next()));
        }
        return out;
    }
    if (!m_zip)
        return out;
    const auto entries = m_zip->fileInfoList();
    out.reserve(entries.size());
    for (const QZipReader::FileInfo &info : entries) {
        if (!info.isDir && info.isValid())
            out.append(info.filePath);
    }
    return out;
}

bool PackArchive::contains(const QString &entry) const
{
    if (m_dirMode)
        return QFileInfo(resolveEntryFile(entry)).isFile();
    if (!m_zip)
        return false;
    for (const QZipReader::FileInfo &info : m_zip->fileInfoList()) {
        if (info.isFile && info.filePath == entry)
            return true;
    }
    return false;
}

QByteArray PackArchive::read(const QString &entry)
{
    if (m_dirMode) {
        // 目录形态：直接读磁盘文件；M40 限额走与 zip 相同的预检/后检
        const QString file = resolveEntryFile(entry);
        if (file.isEmpty()) {
            m_error = Tr::tr("pack 内不存在：%1").arg(entry);
            return {};
        }
        const qint64 size = QFileInfo(file).size();
        if (size > m_limits.maxEntryBytes) {
            m_error = Tr::tr("单条解压大小超限：%1 声明 %2 MB（上限 %3 MB）")
                          .arg(entry)
                          .arg(size / (1024 * 1024))
                          .arg(m_limits.maxEntryBytes / (1024 * 1024));
            return {};
        }
        QFile io(file);
        if (!io.open(QIODevice::ReadOnly)) {
            m_error = Tr::tr("读取失败：%1（%2）").arg(file, io.errorString());
            return {};
        }
        return acceptSize(entry, io.readAll());
    }
    if (!m_zip) {
        if (m_error.isEmpty())
            m_error = Tr::tr("pack 未打开");
        return {};
    }
    m_readMethod.clear();

    // M40：读之前先按中央目录声明的 size 预检，避免把一条几百 MB 的东西解进内存
    const qint64 declared = declaredSize(entry);
    if (declared > m_limits.maxEntryBytes) {
        m_error = Tr::tr("单条解压大小超限：%1 声明 %2 MB（上限 %3 MB）")
                      .arg(entry)
                      .arg(declared / (1024 * 1024))
                      .arg(m_limits.maxEntryBytes / (1024 * 1024));
        return {};
    }

    const QByteArray data = m_zip->fileData(entry);
    if (!data.isEmpty())
        return acceptSize(entry, data);
    if (!contains(entry)) {
        m_error = Tr::tr("pack 内不存在：%1").arg(entry);
        return {};
    }
    // D77：条目在、声明大小 0 = 合法的空文件（占位符 .gitkeep / 空配置），
    // 直接返回空数组，不要误判成"QZipReader 解不开"去白跑外部工具再报错。
    // declared 已在 :113 按 M40 预检时取出，这里复用。
    if (declared == 0) {
        m_error.clear();
        return {};
    }
    // 条目在、声明非空但读出空：QZipReader 解不开这种 zip（extra field 变体 / version 788 警告）
    const QByteArray fallback = readExternal(entry);
    if (!fallback.isEmpty())
        return acceptSize(entry, fallback);
    if (m_error.isEmpty()) {
        m_error = Tr::tr("QZipReader 解不出 %1，且系统里找不到可用的解压工具"
                                 "（tar / bsdtar / 7z）").arg(entry);
    }
    return {};
}

QByteArray PackArchive::acceptSize(const QString &entry, const QByteArray &data)
{
    // 读后再按实际长度复核：中央目录可以声明一个很小的 size 而真实解压很大
    if (qint64(data.size()) > m_limits.maxEntryBytes) {
        m_error = Tr::tr("单条解压大小超限：%1 实际 %2 MB（上限 %3 MB）")
                      .arg(entry)
                      .arg(data.size() / (1024 * 1024))
                      .arg(m_limits.maxEntryBytes / (1024 * 1024));
        return {};
    }
    m_totalRead += data.size();
    if (m_totalRead > m_limits.maxTotalBytes) {
        m_error = Tr::tr("累计解压总量超限：已读 %1 MB（上限 %2 MB）")
                      .arg(m_totalRead / (1024 * 1024))
                      .arg(m_limits.maxTotalBytes / (1024 * 1024));
        return {};
    }
    return data;
}

QByteArray PackArchive::readExternal(const QString &entry)
{
    const QString pack = QDir::fromNativeSeparators(m_packPath);
    // PATH 上 "tar" 可能是 GNU tar（不支持 zip 抽取），实测这种顺序下会静默失败。
    // 所以先钉死 Windows 自带的 bsdtar（System32\tar.exe），再退回按名字找。
    QStringList candidates;
#ifdef Q_OS_WIN
    const QString systemRoot = qEnvironmentVariable("SystemRoot", QStringLiteral("C:/Windows"));
    const QString bsdtar = QDir(systemRoot).filePath(QStringLiteral("System32/tar.exe"));
    if (QFileInfo(bsdtar).isFile())
        candidates << bsdtar;
    const QString bsdtar2 = QDir(systemRoot).filePath(QStringLiteral("System32/bsdtar.exe"));
    if (QFileInfo(bsdtar2).isFile())
        candidates << bsdtar2;
#endif
    for (const char *name : {"bsdtar", "tar", "7z", "7za", "unzip"}) {
        const QString exe = QStandardPaths::findExecutable(QString::fromLatin1(name));
        if (!exe.isEmpty() && QFileInfo(exe).isFile() && !candidates.contains(exe))
            candidates << exe;
    }

    QByteArray out;
    // D43：外部工具是 QZipReader 解不开特定 zip 时的兜底，只抽一个 pdsc（几十 KB）。
    // 原每候选 60 秒超时×5 = 最坏冻结 UI 5 分钟（未 prime 路径上
    // PackLocator 同步调 read 触发）。主路径现已 worker 化 + prime（见 pack_parse_task.h），
    // 但兜底仍须有界：单候选 8s、跨候选总预算 20s，到点 kill 换下一个/放弃。
    constexpr int kPerCandidateMs = 8000;
    constexpr qint64 kTotalBudgetMs = 20000;
    QElapsedTimer budget;
    budget.start();
    for (const QString &exe : candidates) {
        if (budget.hasExpired(kTotalBudgetMs))
            break;
        const QString base = QFileInfo(exe).fileName().toLower();
        QStringList args;
        if (base.startsWith(QLatin1String("7z")))
            args = {QStringLiteral("x"), QStringLiteral("-so"), pack, entry};
        else if (base.startsWith(QLatin1String("unzip")))
            args = {QStringLiteral("-p"), pack, entry};   // Info-ZIP 抽到 stdout
        else
            args = {QStringLiteral("-xOf"), pack, entry}; // bsdtar

        QProcess process;
        process.setProgram(exe);
        process.setArguments(args);
        process.start();
        // R-P2：分片等待 + 打断检查（PackParseTask/ChipCatalogTask 被 stopThread 强停前
        // 先 requestInterruption）——打断或到点都 kill + 收尸，不留孤儿 tar/7z 进程，
        // run() 也能走正常返回让栈上 QProcess 析构收尾。
        QElapsedTimer candidateClock;
        candidateClock.start();
        bool finished = false;
        while (!(finished = process.waitForFinished(200))) {
            QThread *worker = QThread::currentThread();
            if (candidateClock.elapsed() >= kPerCandidateMs
                || (worker && worker->isInterruptionRequested())) {
                process.kill();
                process.waitForFinished(2000);
                break;
            }
        }
        if (!finished)
            continue;
        if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
            continue;
        out = process.readAllStandardOutput();
        if (!out.isEmpty()) {
            m_readMethod = base;
            m_error.clear();
            return out;
        }
    }
    return out;
}

QString PackArchive::resolveEntryFile(const QString &entry) const
{
    // 条目路径统一 '/' 分隔（zip 口径）；反斜杠也兜底归一
    QString rel = entry;
    rel.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (rel.startsWith(QLatin1Char('/')))
        rel.remove(0, 1);
    if (rel.isEmpty())
        return {};
    const QDir root(m_packPath);
    const QString cleaned = QDir::cleanPath(root.absolutePath() + QLatin1Char('/') + rel);
    // M5 同源防护：解析结果必须仍在包根内（拒绝 .. 越界与盘符）
    if (!cleaned.startsWith(root.absolutePath() + QLatin1Char('/')))
        return {};
    return cleaned;
}

QString PackArchive::findPdsc() const
{
    if (m_dirMode) {
        // 直下 *.pdsc 优先（CMSIS-Pack 规定包根唯一；商店落库必然在这里），
        // 兜底递归——与 zip 分支的"根目录优先"口径一致
        const QDir root(m_packPath);
        const QStringList direct =
            root.entryList({QStringLiteral("*.pdsc")}, QDir::Files, QDir::Name);
        if (!direct.isEmpty())
            return direct.first();
        QDirIterator it(m_packPath, {QStringLiteral("*.pdsc")}, QDir::Files,
                        QDirIterator::Subdirectories);
        return it.hasNext() ? QDir(m_packPath).relativeFilePath(it.next()) : QString();
    }
    if (!m_zip)
        return {};
    QString fallback;
    for (const QZipReader::FileInfo &info : m_zip->fileInfoList()) {
        if (!info.isFile || !info.filePath.endsWith(QLatin1String(".pdsc"), Qt::CaseInsensitive))
            continue;
        if (!info.filePath.contains(QLatin1Char('/')))   // 根目录优先
            return info.filePath;
        if (fallback.isEmpty())
            fallback = info.filePath;
    }
    return fallback;
}

bool PackArchive::extractEntry(const QString &entry, const QString &destDir, QString *error)
{
    auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return false;
    };

    if (m_dirMode)
        return fail(Tr::tr("已是解压目录形态，无需再解压"));
    if (!m_zip)
        return fail(Tr::tr("pack 未打开"));
    if (!contains(entry))
        return fail(Tr::tr("pack 内不存在：%1").arg(entry));

    // ---- zip-slip 防护（M5）----
    if (entry.contains(QLatin1String("..")) || entry.startsWith(QLatin1Char('/'))
        || entry.startsWith(QLatin1Char('\\')) || entry.contains(QLatin1Char('\\'))
        || entry.contains(QLatin1Char(':'))) {
        return fail(Tr::tr("拒绝可疑路径：%1").arg(entry));
    }

    const QDir targetRoot(destDir);
    const QString cleaned = QDir::cleanPath(targetRoot.absolutePath() + QLatin1Char('/') + entry);
    if (!cleaned.startsWith(targetRoot.absolutePath() + QLatin1Char('/')))
        return fail(Tr::tr("目标路径越界：%1").arg(cleaned));

    // R10：read() 失败一律走 m_error（D77 空文件成功路径会显式清掉），
    // 判空数据会把合法的 0 字节条目（占位符 .gitkeep / 空配置）误判成失败。
    m_error.clear();
    const QByteArray data = read(entry);
    if (!m_error.isEmpty())
        return fail(m_error);

    QFile out(cleaned);
    QDir().mkpath(QFileInfo(cleaned).absolutePath());
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return fail(Tr::tr("写文件失败：%1（%2）").arg(cleaned, out.errorString()));
    if (out.write(data) != data.size())
        return fail(Tr::tr("写入不完整：%1").arg(cleaned));

    return true;
}

} // namespace McuPack::Infra
