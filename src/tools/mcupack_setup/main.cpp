// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// McuPack 简易安装器（v2.181）——目标机双击即装/卸，替代 dist-install.cmd 批处理。
// 语义与 tools/setup/dist-install.ps1 对齐：
//   · 组件 5 件：plugin / serialport / debugcli / toolchain / ninja
//   · 硬门禁：Qt Creator 主版本 20.x + x64 + 内置 Qt 6.11.x（CompatVersion 20.0.0）
//   · 覆盖安装先留 .bak-<批次> 备份；回滚恢复最近一批；卸载默认留 .bak-uninstalled-*
//   · SHA256 复制前后校验
// 部署口径：exe 与 payload/ 同级（分发 zip 根）；IDE bin 自带全套 Qt DLL，
// windeployqt 出的最小依赖随包携带（离线首启也不落空）。

#include "../../mcupack_version.h"

#include <QApplication>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QStringList>
#include <QTableWidget>
#include <QTextBrowser>
#include <QVBoxLayout>

#include <QtEndian>
#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

// v2.197：IDE/Qt 门禁从清单派生（CMake 注入）；v20 包=20/6.11，v21 包=21/6.12。
// 兜底值保持历史行为，缺宏时仍按 v20 校验。
#ifndef MCUPACK_EXPECT_IDE_MAJOR
#define MCUPACK_EXPECT_IDE_MAJOR "20"
#endif
#ifndef MCUPACK_EXPECT_QT_MINOR
#define MCUPACK_EXPECT_QT_MINOR "6.11"
#endif

namespace {

constexpr int kMaxHashBytes = 1LL << 30;   // 单文件 hash 上限 1GB（防呆）

struct Component
{
    const char *key;
    QString relSrc;   // 相对 payload 根
    QString relDst;   // 相对 IDE 根
};

QString payloadDir()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("payload"));
}

const QVector<Component> &components()
{
    // v2.182：基础 5 件 + payload\cmsis\*.h 动态展开（CMSIS Core 头，装进插件资源
    // 平铺目录 cmsis/——目标机没有开发机的 sdk 布局，向导生成靠它兜 MCU-E004；
    // 插件 v2.184 起回落链同时认平铺 cmsis/ 与 cmsis/Include 两种布局）。
    // v2.184：payload\pyocd.exe（PyInstaller 单文件）存在则一并装进插件资源 bin\，
    // 与 ninja 同目录；目录注册进用户 PATH（见 setUserPathEntry）。
    // 旧 zip 无 cmsis/pyocd 时自然缺组，不报缺件。
    static QVector<Component> list;
    if (list.isEmpty()) {
        list = {
            { "plugin",     QStringLiteral("McuPack.dll"),
                            QStringLiteral("lib/qtcreator/plugins/McuPack.dll") },
            { "serialport", QStringLiteral("Qt6SerialPort.dll"),
                            QStringLiteral("bin/Qt6SerialPort.dll") },
            { "debugcli",   QStringLiteral("mcupack_debug.exe"),
                            QStringLiteral("bin/mcupack_debug.exe") },
            { "toolchain",  QStringLiteral("arm-none-eabi.cmake"),
                            QStringLiteral("lib/qtcreator/plugins/McuPack/cmake/arm-none-eabi.cmake") },
            { "ninja",      QStringLiteral("ninja.exe"),
                            QStringLiteral("lib/qtcreator/plugins/McuPack/bin/ninja.exe") },
        };
        const QDir cmsisDir(QDir(payloadDir()).filePath(QStringLiteral("cmsis")));
        const auto headers = cmsisDir.entryInfoList({ QStringLiteral("*.h") }, QDir::Files);
        list.reserve(list.size() + int(headers.size()) + 1);
        for (const QFileInfo &fi : headers) {
            list.append({ "cmsis", QStringLiteral("cmsis/") + fi.fileName(),
                          QStringLiteral("lib/qtcreator/plugins/McuPack/cmsis/") + fi.fileName() });
        }
        if (QFileInfo::exists(QDir(payloadDir()).filePath(QStringLiteral("pyocd.exe")))) {
            list.append({ "pyocd", QStringLiteral("pyocd.exe"),
                          QStringLiteral("lib/qtcreator/plugins/McuPack/bin/pyocd.exe") });
        }
    }
    return list;
}

// 插件资源 bin\ 目录（ninja.exe / pyocd.exe 落点）相对 IDE 根
QString bundledBinRel()
{
    return QStringLiteral("lib/qtcreator/plugins/McuPack/bin");
}

#ifdef Q_OS_WIN

// v2.184：把插件资源 bin\ 注册/摘除出用户 PATH（HKCU\Environment）。
// QSettings(NativeFormat) 写注册表，再广播 WM_SETTINGCHANGE——新启动的进程
// 即可见，Qt Creator 重启后 pyocd/ninja 靠 PATH 裸名兜底被所有解析点命中。
bool setUserPathEntry(const QString &binDir, bool add, QString *note)
{
    QSettings env(QStringLiteral("HKEY_CURRENT_USER\\Environment"), QSettings::NativeFormat);
    const QString cur = env.value(QStringLiteral("Path")).toString();
    const QStringList entries = cur.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    const QString native = QDir::toNativeSeparators(binDir);
    const bool has = entries.contains(native, Qt::CaseInsensitive);
    if (add && !has) {
        const QString merged = (entries.isEmpty()
                                    ? QStringList{ native }
                                    : QStringList(entries + QStringList{ native })).join(QLatin1Char(';'));
        env.setValue(QStringLiteral("Path"), merged);
        if (note)
            *note = QStringLiteral("已加入用户 PATH：%1").arg(native);
    } else if (!add && has) {
        QStringList kept;
        for (const QString &e : entries) {
            if (e.compare(native, Qt::CaseInsensitive) != 0)
                kept << e;
        }
        env.setValue(QStringLiteral("Path"), kept.join(QLatin1Char(';')));
        if (note)
            *note = QStringLiteral("已从用户 PATH 移除：%1").arg(native);
    } else {
        return false;   // 状态已是目标态，不动
    }
    env.sync();
    // 广播环境变量变更（.NET SetEnvironmentVariable 的等价行为）
    LRESULT res = 0;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0,
                        reinterpret_cast<LPARAM>(L"Environment"),
                        SMTO_ABORTIFHUNG, 2000, reinterpret_cast<PDWORD_PTR>(&res));
    return true;
}

#else

bool setUserPathEntry(const QString &, bool, QString *note = nullptr)
{
    if (note)
        *note = QStringLiteral("非 Windows 平台不注册 PATH");
    return false;
}

#endif

QString sha256(const QString &path, QString *error = nullptr)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return {};
    }
    if (f.size() > kMaxHashBytes) {
        if (error)
            *error = QStringLiteral("文件超过 1GB，拒绝校验");
        return {};
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    constexpr qint64 kChunk = 1LL << 20;
    while (!f.atEnd())
        hash.addData(f.read(kChunk));
    return QString::fromLatin1(hash.result().toHex());
}

#ifdef Q_OS_WIN

// 读取 PE machine 字段：0x8664 = x64。插件按 x64 编译，32 位 IDE 必拒。
bool peIsX64(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QByteArray mz = f.read(2);
    if (mz != "MZ")
        return false;
    if (!f.seek(0x3C))
        return false;
    QByteArray lfanewBytes = f.read(4);
    if (lfanewBytes.size() != 4)
        return false;
    const quint32 lfanew = qFromLittleEndian<quint32>(lfanewBytes.constData());
    if (!f.seek(lfanew))
        return false;
    const QByteArray sig = f.read(4);
    if (sig != QByteArray("PE\0\0", 4))
        return false;
    const QByteArray machine = f.read(2);
    if (machine.size() != 2)
        return false;
    return qFromLittleEndian<quint16>(machine.constData()) == 0x8664;
}

QString productVersion(const QString &path)
{
    const std::wstring w = QDir::toNativeSeparators(path).toStdWString();
    DWORD handle = 0;
    const DWORD size = GetFileVersionInfoSizeW(w.c_str(), &handle);
    if (size == 0)
        return {};
    QByteArray data(int(size), '\0');
    if (!GetFileVersionInfoW(w.c_str(), 0, size, data.data()))
        return {};
    VS_FIXEDFILEINFO *ffi = nullptr;
    UINT len = 0;
    if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<LPVOID *>(&ffi), &len) || !ffi)
        return {};
    return QStringLiteral("%1.%2.%3.%4")
        .arg(HIWORD(ffi->dwFileVersionMS))
        .arg(LOWORD(ffi->dwFileVersionMS))
        .arg(HIWORD(ffi->dwFileVersionLS))
        .arg(LOWORD(ffi->dwFileVersionLS));
}

bool ideRunning()
{
    QProcess p;
    p.start(QStringLiteral("tasklist"),
            { QStringLiteral("/FI"), QStringLiteral("IMAGENAME eq qtcreator.exe"),
              QStringLiteral("/NH") });
    if (!p.waitForFinished(3000))
        return false;   // 探测失败按未运行处理，后续复制失败会兜底报错
    return QString::fromLatin1(p.readAllStandardOutput())
        .contains(QStringLiteral("qtcreator.exe"), Qt::CaseInsensitive);
}

#else

bool peIsX64(const QString &) { return true; }
QString productVersion(const QString &) { return {}; }
bool ideRunning() { return false; }

#endif

QStringList ideSearchRoots()
{
    // MCUPACK_IDE_SEARCH_ROOTS 前置自定义搜索根（';' 分隔），便于非标准盘安装；
    // 默认根（D:/Qt、C:/Qt 等）作兜底保留（O2 减硬编码）。
    QStringList roots = { QStringLiteral("D:/Qt"), QStringLiteral("C:/Qt") };
    const QString custom = qEnvironmentVariable("MCUPACK_IDE_SEARCH_ROOTS");
    if (!custom.isEmpty()) {
        const QStringList customRoots = custom.split(u';', Qt::SkipEmptyParts);
        roots = customRoots + roots;
    }
    const QString pf = qEnvironmentVariable("ProgramFiles");
    const QString pf86 = qEnvironmentVariable("ProgramFiles(x86)");
    if (!pf.isEmpty())
        roots << pf + QStringLiteral("/Qt");
    if (!pf86.isEmpty())
        roots << pf86 + QStringLiteral("/Qt");
    const QString lad = qEnvironmentVariable("LOCALAPPDATA");
    if (!lad.isEmpty())
        roots << lad + QStringLiteral("/Programs/Qt");
    return roots;
}

// 有效 IDE = <root>/qtcreator-*/，含 bin\qtcreator.exe 与 lib\qtcreator\plugins
QStringList findIdes()
{
    QStringList found;
    for (const QString &root : ideSearchRoots()) {
        const QDir dir(root);
        if (!dir.exists())
            continue;
        for (const QFileInfo &sub : dir.entryInfoList({ QStringLiteral("qtcreator-*") }, QDir::Dirs)) {
            const QString ide = sub.absoluteFilePath();
            if (QFileInfo::exists(QDir(ide).filePath(QStringLiteral("bin/qtcreator.exe")))
                && QFileInfo(QDir(ide).filePath(QStringLiteral("lib/qtcreator/plugins"))).isDir()) {
                found << QDir::fromNativeSeparators(ide);
            }
        }
    }
    std::sort(found.begin(), found.end(), std::greater<QString>());
    found.removeDuplicates();
    return found;
}

struct IdeFacts
{
    QString version;   // qtcreator.exe 产品版本
    bool x64 = false;
    QString qtVersion; // 内置 Qt6Core.dll 产品版本
    bool valid = false;
    QString rejectReason;
};

IdeFacts inspectIde(const QString &ide)
{
    IdeFacts f;
    const QString exe = QDir(ide).filePath(QStringLiteral("bin/qtcreator.exe"));
    if (!QFileInfo::exists(exe)) {
        f.rejectReason = QStringLiteral("bin/qtcreator.exe 不存在");
        return f;
    }
    f.version = productVersion(exe);
    f.x64 = peIsX64(exe);
    f.qtVersion = productVersion(QDir(ide).filePath(QStringLiteral("bin/Qt6Core.dll")));
    const QString major = f.version.section(QLatin1Char('.'), 0, 0);
    const QString qtMinor = f.qtVersion.section(QLatin1Char('.'), 0, 1);
    if (major != QLatin1String(MCUPACK_EXPECT_IDE_MAJOR)) {
        f.rejectReason = QStringLiteral("Qt Creator 主版本须为 %1.x（当前 %2）")
                             .arg(QLatin1String(MCUPACK_EXPECT_IDE_MAJOR), f.version);
    } else if (!f.x64) {
        f.rejectReason = QStringLiteral("Qt Creator 必须是 64 位（x64）");
    } else if (qtMinor != QLatin1String(MCUPACK_EXPECT_QT_MINOR)) {
        f.rejectReason = QStringLiteral("IDE 内置 Qt 须为 %1.x（当前 %2）")
                             .arg(QLatin1String(MCUPACK_EXPECT_QT_MINOR), f.qtVersion);
    } else {
        f.valid = true;
    }
    return f;
}

} // namespace

class SetupWindow : public QWidget
{
    Q_OBJECT

public:
    SetupWindow()
    {
        setWindowTitle(QStringLiteral("McuPack 安装器 v" MCUPACK_PLUGIN_VERSION));
        resize(760, 560);

        auto *ideLabel = new QLabel(QStringLiteral("Qt Creator（IDE）："));
        m_ideBox = new QComboBox;
        m_ideBox->setMinimumWidth(360);
        auto *refreshBtn = new QPushButton(QStringLiteral("刷新"));
        connect(refreshBtn, &QPushButton::clicked, this, &SetupWindow::refreshIdes);

        m_factsLabel = new QLabel;
        m_factsLabel->setWordWrap(true);

        m_table = new QTableWidget(0, 4);
        m_table->setHorizontalHeaderLabels({ QStringLiteral("组件"), QStringLiteral("状态"),
                                             QStringLiteral("落点"), QStringLiteral("备注") });
        m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
        m_table->verticalHeader()->setVisible(false);

        m_installBtn = new QPushButton(QStringLiteral("安装"));
        m_rollbackBtn = new QPushButton(QStringLiteral("回滚最近批次"));
        m_uninstallBtn = new QPushButton(QStringLiteral("卸载（留备份）"));
        m_purgeBtn = new QPushButton(QStringLiteral("彻底卸载（删备份）"));
        m_checkBtn = new QPushButton(QStringLiteral("检测"));

        m_log = new QTextBrowser;
        m_log->setMaximumHeight(160);

        auto *btnRow = new QHBoxLayout;
        btnRow->addWidget(m_checkBtn);
        btnRow->addWidget(m_installBtn);
        btnRow->addWidget(m_rollbackBtn);
        btnRow->addWidget(m_uninstallBtn);
        btnRow->addWidget(m_purgeBtn);

        auto *root = new QVBoxLayout(this);
        auto *ideRow = new QHBoxLayout;
        ideRow->addWidget(ideLabel);
        ideRow->addWidget(m_ideBox, 1);
        ideRow->addWidget(refreshBtn);
        root->addLayout(ideRow);
        root->addWidget(m_factsLabel);
        root->addWidget(m_table, 1);
        root->addLayout(btnRow);
        root->addWidget(m_log);

        connect(m_checkBtn, &QPushButton::clicked, this, &SetupWindow::doCheck);
        connect(m_installBtn, &QPushButton::clicked, this, &SetupWindow::doInstall);
        connect(m_rollbackBtn, &QPushButton::clicked, this, &SetupWindow::doRollback);
        connect(m_uninstallBtn, &QPushButton::clicked, this, &SetupWindow::doUninstall);
        connect(m_purgeBtn, &QPushButton::clicked, this, &SetupWindow::doPurge);
        connect(m_ideBox, &QComboBox::currentIndexChanged, this, [this] { probeIde(); });

        refreshIdes();
        log(QStringLiteral("payload：%1").arg(payloadDir()));
        doCheck();
    }

private:
    QString ide() const
    {
        return m_ideBox->currentData().toString();
    }

    void log(const QString &line)
    {
        m_log->append(line);
    }

    void refreshIdes()
    {
        QSignalBlocker blocker(m_ideBox);
        m_ideBox->clear();
        const QStringList ides = findIdes();
        for (const QString &ide : ides) {
            const IdeFacts f = inspectIde(ide);
            m_ideBox->addItem(QDir(ide).dirName() + QStringLiteral("  —  ")
                                  + (f.valid ? QStringLiteral("兼容")
                                             : QStringLiteral("不兼容（%1）").arg(f.rejectReason)),
                              ide);
        }
        if (ides.isEmpty()) {
            m_ideBox->addItem(QStringLiteral("（未检测到 Qt Creator %1.x）")
                                  .arg(QLatin1String(MCUPACK_EXPECT_IDE_MAJOR)), QString());
            m_factsLabel->setText(QStringLiteral(
                "未检测到 Qt Creator。本插件只匹配 %1.x x64（CompatVersion %1.0.0），"
                "请先安装官方 Qt Creator %1.x x64。")
                                      .arg(QLatin1String(MCUPACK_EXPECT_IDE_MAJOR)));
            m_factsLabel->setStyleSheet(QStringLiteral("color: #c00;"));
        } else {
            probeIde();
        }
        refreshTable();
    }

    void probeIde()
    {
        const QString dir = ide();
        if (dir.isEmpty()) {
            m_factsLabel->setText(QStringLiteral("未选择 IDE。"));
            return;
        }
        const IdeFacts f = inspectIde(dir);
        const QString expect = QStringLiteral("%1.x x64 + Qt %2.x")
                                   .arg(QLatin1String(MCUPACK_EXPECT_IDE_MAJOR),
                                        QLatin1String(MCUPACK_EXPECT_QT_MINOR));
        QString text = QStringLiteral("IDE：%1    版本：%2    架构：%3    内置 Qt：%4    （期望 %5）")
                           .arg(dir, f.version.isEmpty() ? QStringLiteral("(未读到)") : f.version,
                                f.x64 ? QStringLiteral("x64") : QStringLiteral("非x64/未知"),
                                f.qtVersion.isEmpty() ? QStringLiteral("(未读到)") : f.qtVersion,
                                expect);
        m_factsLabel->setText(text);
        m_factsLabel->setStyleSheet(f.valid ? QStringLiteral("color: #070;")
                                            : QStringLiteral("color: #c00;"));
    }

    void refreshTable()
    {
        const QString root = ide();
        const QString pay = payloadDir();
        m_table->setRowCount(components().size());
        for (int i = 0; i < components().size(); ++i) {
            const Component &c = components().at(i);
            const QString src = QDir(pay).filePath(c.relSrc);
            const QString dst = root.isEmpty() ? QString() : QDir(root).filePath(c.relDst);
            const bool srcOk = QFileInfo::exists(src);
            const bool dstOk = !dst.isEmpty() && QFileInfo::exists(dst);
            QString status;
            QString note;
            if (!srcOk) {
                status = QStringLiteral("缺源文件");
                note = src;
            } else if (dst.isEmpty()) {
                status = QStringLiteral("未选择 IDE");
            } else if (!dstOk) {
                status = QStringLiteral("未安装");
            } else {
                const QString srcHash = sha256(src);
                const QString dstHash = sha256(dst);
                if (srcHash == dstHash) {
                    status = QStringLiteral("已是最新");
                } else {
                    status = QStringLiteral("需更新");
                    note = QStringLiteral("src %1… / dst %2…")
                               .arg(srcHash.left(8), dstHash.left(8));
                }
            }
            m_table->setItem(i, 0, new QTableWidgetItem(QString::fromLatin1(c.key)));
            m_table->setItem(i, 1, new QTableWidgetItem(status));
            m_table->setItem(i, 2, new QTableWidgetItem(dst.isEmpty() ? c.relDst : dst));
            m_table->setItem(i, 3, new QTableWidgetItem(note));
        }
    }

    bool preflight(QString *why)
    {
        const QString dir = ide();
        if (dir.isEmpty()) {
            *why = QStringLiteral("未检测到可用的 Qt Creator：请先安装 %1.x x64")
                       .arg(QLatin1String(MCUPACK_EXPECT_IDE_MAJOR));
            return false;
        }
        const IdeFacts f = inspectIde(dir);
        if (!f.valid) {
            *why = f.rejectReason;
            return false;
        }
        for (const Component &c : components()) {
            if (!QFileInfo::exists(QDir(payloadDir()).filePath(c.relSrc))) {
                *why = QStringLiteral("payload 缺件：%1（分发包不完整？）").arg(c.relSrc);
                return false;
            }
        }
        if (ideRunning()) {
            *why = QStringLiteral("Qt Creator 正在运行，请先完全退出再操作（插件不支持热加载）");
            return false;
        }
        return true;
    }

    // 返回最近的备份批次（从各组件落点的 .bak-<批次> 文件里取最大时间戳）
    QString latestBatch() const
    {
        const QString root = ide();
        QStringList stamps;
        for (const Component &c : components()) {
            const QDir dstDir(QDir(root).filePath(QFileInfo(c.relDst).path()));
            const QString base = QFileInfo(c.relDst).fileName();
            for (const QFileInfo &fi :
                 dstDir.entryInfoList({ base + QStringLiteral(".bak-*") }, QDir::Files)) {
                stamps << fi.fileName().mid(base.length() + 5);   // ".bak-" 之后
            }
        }
        std::sort(stamps.begin(), stamps.end(), std::greater<QString>());
        return stamps.isEmpty() ? QString() : stamps.first();
    }

    void doCheck()
    {
        refreshTable();
        const QString dir = ide();
        if (dir.isEmpty()) {
            log(QStringLiteral("[检测] 未检测到兼容 IDE"));
            return;
        }
        const IdeFacts f = inspectIde(dir);
        log(f.valid ? QStringLiteral("[检测] %1 兼容（%2.x x64 + Qt %3.x）")
                          .arg(dir, QLatin1String(MCUPACK_EXPECT_IDE_MAJOR),
                               QLatin1String(MCUPACK_EXPECT_QT_MINOR))
                    : QStringLiteral("[检测] %1 不兼容：%2").arg(dir, f.rejectReason));
        log(QStringLiteral("[检测] payload：%1").arg(payloadDir()));
    }

    void doInstall()
    {
        QString why;
        if (!preflight(&why)) {
            log(QStringLiteral("[失败] %1").arg(why));
            QMessageBox::warning(this, windowTitle(), why);
            return;
        }
        const QString root = ide();
        const QString pay = payloadDir();
        const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));

        // 先全量探明状态，全部"已是最新"时不动文件
        struct Row { QString src, dst; bool upToDate; };
        QVector<Row> rows;
        bool allUpToDate = true;
        for (const Component &c : components()) {
            Row r { QDir(pay).filePath(c.relSrc), QDir(root).filePath(c.relDst), false };
            r.upToDate = QFileInfo::exists(r.dst)
                         && sha256(r.src) == sha256(r.dst);
            allUpToDate = allUpToDate && r.upToDate;
            rows << r;
        }
        if (allUpToDate) {
            log(QStringLiteral("[跳过] 组件全部已是最新（hash 一致）"));
            QString pathNote;
            if (setUserPathEntry(QDir(root).filePath(bundledBinRel()), true, &pathNote))
                log(QStringLiteral("  [PATH] %1").arg(pathNote));
            QMessageBox::information(this, windowTitle(),
                                     QStringLiteral("所有组件已是最新，无需重装。"));
            return;
        }

        int done = 0;
        for (const Row &r : rows) {
            if (r.upToDate)
                continue;
            QDir().mkpath(QFileInfo(r.dst).path());
            if (QFileInfo::exists(r.dst)) {
                const QString bak = r.dst + QStringLiteral(".bak-") + stamp;
                if (!QFile::copy(r.dst, bak)) {
                    const QString msg = QStringLiteral("备份失败：%1").arg(bak);
                    log(QStringLiteral("[失败] %1").arg(msg));
                    QMessageBox::critical(this, windowTitle(), msg);
                    return;
                }
                log(QStringLiteral("  [备份] %1").arg(bak));
            }
            if (!QFile::copy(r.src, r.dst)) {
                const QString msg = QStringLiteral("复制失败：%1 → %2").arg(r.src, r.dst);
                log(QStringLiteral("[失败] %1").arg(msg));
                QMessageBox::critical(this, windowTitle(), msg);
                return;
            }
            QString hashError;
            const QString actual = sha256(r.dst, &hashError);
            if (actual.isEmpty() || actual != sha256(r.src)) {
                const QString msg = QStringLiteral("校验不一致：%1（%2）").arg(r.dst, hashError);
                log(QStringLiteral("[失败] %1").arg(msg));
                QFile::remove(r.dst);
                QMessageBox::critical(this, windowTitle(), msg);
                return;
            }
            ++done;
            log(QStringLiteral("  [安装] %1").arg(r.dst));
        }
        log(QStringLiteral("[完成] 安装 %1 件，批次 %2").arg(done).arg(stamp));
        {
            QString pathNote;
            if (setUserPathEntry(QDir(root).filePath(bundledBinRel()), true, &pathNote)) {
                log(QStringLiteral("  [PATH] %1").arg(pathNote));
                log(QStringLiteral("[提示] PATH 变更对新启动的进程生效；Qt Creator 重启后即可探测到 pyocd/ninja"));
            }
        }
        log(QStringLiteral("[提示] 启动 Qt Creator → 帮助 → 关于插件 确认 MCU Pack 已加载；插件不支持热加载"));
        QMessageBox::information(this, windowTitle(),
                                 QStringLiteral("安装完成（%1 件，批次 %2）。\n"
                                                "启动 Qt Creator 后到「帮助 → 关于插件」确认 MCU Pack 已加载。")
                                     .arg(done).arg(stamp));
        refreshTable();
    }

    void doRollback()
    {
        const QString root = ide();
        if (root.isEmpty()) {
            QMessageBox::warning(this, windowTitle(), QStringLiteral("未检测到 IDE。"));
            return;
        }
        const QString stamp = latestBatch();
        if (stamp.isEmpty()) {
            QMessageBox::information(this, windowTitle(), QStringLiteral("没有可回滚的备份批次。"));
            return;
        }
        int done = 0;
        for (const Component &c : components()) {
            const QString dst = QDir(root).filePath(c.relDst);
            const QString bak = dst + QStringLiteral(".bak-") + stamp;
            if (!QFileInfo::exists(bak))
                continue;
            QFile::remove(dst);
            if (!QFile::copy(bak, dst)) {
                log(QStringLiteral("[失败] 回滚失败：%1").arg(dst));
                QMessageBox::critical(this, windowTitle(), QStringLiteral("回滚失败：%1").arg(dst));
                return;
            }
            ++done;
            log(QStringLiteral("  [回滚] %1").arg(dst));
        }
        log(QStringLiteral("[完成] 回滚批次 %1（%2 件）").arg(stamp).arg(done));
        refreshTable();
    }

    void uninstall(bool purge)
    {
        const QString root = ide();
        if (root.isEmpty()) {
            QMessageBox::warning(this, windowTitle(), QStringLiteral("未检测到 IDE。"));
            return;
        }
        if (ideRunning()) {
            const QString msg = QStringLiteral("Qt Creator 正在运行，请先完全退出。");
            log(QStringLiteral("[失败] %1").arg(msg));
            QMessageBox::warning(this, windowTitle(), msg);
            return;
        }
        const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
        for (const Component &c : components()) {
            const QString dst = QDir(root).filePath(c.relDst);
            if (!QFileInfo::exists(dst))
                continue;
            if (purge) {
                QFile::remove(dst);
                log(QStringLiteral("  [删除] %1").arg(dst));
            } else {
                // 非 purge：改名留底，可手工恢复
                const QString bak = dst + QStringLiteral(".bak-uninstalled-") + stamp;
                if (QFile::rename(dst, bak))
                    log(QStringLiteral("  [留底] %1").arg(bak));
                else
                    log(QStringLiteral("  [警告] 无法删除或改名：%1").arg(dst));
            }
        }
        if (purge) {
            // 彻底卸载连各组件的 .bak-* 备份一起清，并移除插件资源目录
            for (const Component &c : components()) {
                const QDir dstDir(QDir(root).filePath(QFileInfo(c.relDst).path()));
                const QString base = QFileInfo(c.relDst).fileName();
                for (const QFileInfo &fi :
                     dstDir.entryInfoList({ base + QStringLiteral(".bak-*") }, QDir::Files))
                    QFile::remove(fi.absoluteFilePath());
            }
            QDir(QDir(root).filePath(QStringLiteral("lib/qtcreator/plugins/McuPack")))
                .removeRecursively();
        }
        log(purge ? QStringLiteral("[完成] 彻底卸载（含备份）")
                  : QStringLiteral("[完成] 卸载（旧文件留 .bak-uninstalled-%1，可手工恢复）").arg(stamp));
        {
            QString pathNote;
            if (setUserPathEntry(QDir(root).filePath(bundledBinRel()), false, &pathNote))
                log(QStringLiteral("  [PATH] %1").arg(pathNote));
        }
        refreshTable();
    }

    void doUninstall() { uninstall(false); }
    void doPurge() { uninstall(true); }

    QComboBox *m_ideBox = nullptr;
    QLabel *m_factsLabel = nullptr;
    QTableWidget *m_table = nullptr;
    QTextBrowser *m_log = nullptr;
    QPushButton *m_installBtn = nullptr;
    QPushButton *m_rollbackBtn = nullptr;
    QPushButton *m_uninstallBtn = nullptr;
    QPushButton *m_purgeBtn = nullptr;
    QPushButton *m_checkBtn = nullptr;
};

#include "main.moc"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationVersion(MCUPACK_PLUGIN_VERSION);
    QApplication::setApplicationDisplayName(QStringLiteral("McuPack 安装器 v" MCUPACK_PLUGIN_VERSION));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/mcupack/setup.ico")));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/mcupack/setup.ico")));
    SetupWindow w;
    w.show();
    return app.exec();
}
