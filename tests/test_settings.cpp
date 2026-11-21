// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.6 第 1 步的单测：SettingsStore 是设置页与向导的唯一入口，
// 它的默认值推导、脏检查快照、越界钳制都必须脱机可验证（不依赖 Qt Creator）。

#include "settings_scratch.h"
#include "settings_store.h"

#include "environment_check.h"
#include "environment_check_task.h"
#include "generation_defaults.h"
#include "pack_parse_task.h"
#include "pack_scan_task.h"
#include "thread_stop.h"
#include "toolchain_probe.h"

#include <QDir>
#include <QElapsedTimer>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

using McuPack::App::EnvironmentCheck;
using McuPack::App::EnvironmentCheckTask;
using McuPack::App::EnvironmentRequest;
using McuPack::App::GenerationDefaults;
using McuPack::App::PackParseResult;
using McuPack::App::PackParseTask;
using McuPack::App::PackScanTask;
using McuPack::App::SettingsStore;
using McuPack::App::stopThread;

class TestSettings : public QObject
{
    Q_OBJECT

private slots:
    void defaultsWithoutToolsRoot();
    void derivedDefaultsFromToolsRoot();
    void putSkipsUnchangedValue();
    void putEmitsWhenValueChanges();
    void snapshotTracksKeys();
    void clamping();
    void diagnosticSnapshotMatchesStore();
    void diagnosticTaskFinishesAndAgrees();
    void packParseTaskReadsFixture();
    void packScanTaskFindsFixturePacks();
    void threadStopWaitsInsteadOfAborting();
    void interruptedRunCaptureKillsChild();
    void scratchStoreIsIsolated();
    void scratchStoreSnapshotTracksEdits();
    void roundTripIsIdempotent();

private:
    QTemporaryDir m_dir;
};

void TestSettings::defaultsWithoutToolsRoot()
{
    QSettings ini(QDir(m_dir.path()).filePath(QStringLiteral("a.ini")), QSettings::IniFormat);
    SettingsStore store(&ini);

    // toolsRoot 现在是三级来源：设置项 → 环境变量 MCUPACK_TOOLS_ROOT → 自动探测（D27：不写死盘符）。
    // 本机可能真的探测到 tools 目录，所以这里只断言"设置项为空、结果要么空、要么是带 sdk/gcc-* 的真实工具根"。
    const QString root = store.env().toolsRoot();
    const bool detected = !QDir(root + QStringLiteral("/sdk"))
                               .entryList({QStringLiteral("gcc-*")}, QDir::Dirs | QDir::NoDotAndDotDot)
                               .isEmpty();
    QVERIFY(root.isEmpty() || detected);
    // 派生字段只能来自工具根：工具根为空时它们必须也为空
    QVERIFY(!root.isEmpty() || store.env().packRoots().isEmpty());
    QVERIFY(!root.isEmpty() || store.env().gccDir().isEmpty());
    QVERIFY(!root.isEmpty() || store.env().cmsisIncludeDir().isEmpty());

    // 与路径无关的默认值必须与规划 §6.13.2 一致
    QCOMPARE(store.generate().read().hseHz, 8000000u);
    QCOMPARE(store.generate().read().stackSize, 0x400u);
    QCOMPARE(store.generate().read().heapSize, 0xC00u);
    QCOMPARE(store.generate().read().cStd, QStringLiteral("gnu11"));
    QCOMPARE(store.generate().read().optLevelDebug, QStringLiteral("-O0"));
    QCOMPARE(store.generate().read().optLevelRelease, QStringLiteral("-Os"));
    QCOMPARE(store.debug().read().backend, QStringLiteral("pyocd"));
    QCOMPARE(store.generate().read().printfUart, QStringLiteral("USART1"));
    QVERIFY(store.debug().read().freezeWatchdog);
    QVERIFY(store.debug().read().flashVerify);
}

void TestSettings::derivedDefaultsFromToolsRoot()
{
    // 造一个 mini tools 目录：packs/ + sdk/gcc-12.3/bin/arm-none-eabi-gcc.exe + sdk/cmsis/Include/core_cm3.h
    const QString root = QDir(m_dir.path()).filePath(QStringLiteral("tools"));
    QVERIFY(QDir().mkpath(root + QStringLiteral("/packs")));
    QVERIFY(QDir().mkpath(root + QStringLiteral("/sdk/gcc-12.3/bin")));
    QVERIFY(QDir().mkpath(root + QStringLiteral("/sdk/cmsis/Include")));
    QFile touch(root + QStringLiteral("/sdk/gcc-12.3/bin/arm-none-eabi-gcc.exe"));
    QVERIFY(touch.open(QIODevice::WriteOnly));
    touch.close();
    QFile core(root + QStringLiteral("/sdk/cmsis/Include/core_cm3.h"));
    QVERIFY(core.open(QIODevice::WriteOnly));
    core.close();

    QSettings ini(QDir(m_dir.path()).filePath(QStringLiteral("b.ini")), QSettings::IniFormat);
    SettingsStore store(&ini);
    { auto _o = store.env().read(); _o.toolsRoot = root; store.env().write(_o); }

    QCOMPARE(store.env().packRoots().size(), 2);   // <root>/packs 与 <root>
    QVERIFY(store.env().packRoots().first().endsWith(QStringLiteral("packs")));
    QCOMPARE(QDir::cleanPath(store.env().gccDir()),
             QDir::cleanPath(root + QStringLiteral("/sdk/gcc-12.3")));
    QCOMPARE(QDir::cleanPath(store.env().cmsisIncludeDir()),
             QDir::cleanPath(root + QStringLiteral("/sdk/cmsis/Include")));

    // gccPrefer 只是目录名的另一半（D27：不做版本比较）
    { auto _o = store.env().read(); _o.gccPrefer = QStringLiteral("10.3"); store.env().write(_o); }
    // 没有 gcc-10.3 → 回退扫 sdk/gcc-*，本机只造了 12.3，所以仍然解析到 12.3
    QCOMPARE(QDir::cleanPath(store.env().gccDir()),
             QDir::cleanPath(root + QStringLiteral("/sdk/gcc-12.3")));
    { auto _o = store.env().read(); _o.gccPrefer = QStringLiteral("12.3"); store.env().write(_o); }
    QCOMPARE(QDir::cleanPath(store.env().gccDir()),
             QDir::cleanPath(root + QStringLiteral("/sdk/gcc-12.3")));
}

void TestSettings::putSkipsUnchangedValue()
{
    // v2.33 语义：写「与默认相同」的值 == 删键（见 rawPut / putIfNotDefault），
    // 所以这里一律用**非默认**值来测「写一次发一次、重复写不再发」。
    // 干净存储上直接写默认值是 0 次信号，那条由 roundTripIsIdempotent 盯。
    QSettings ini(QDir(m_dir.path()).filePath(QStringLiteral("c.ini")), QSettings::IniFormat);
    SettingsStore store(&ini);
    QSignalSpy spy(&store, &SettingsStore::changed);

    { auto _o = store.generate().read(); _o.hseHz = 12000000u; store.generate().write(_o); }   // 键从"不存在"变"存在"
    QCOMPARE(spy.count(), 1);
    { auto _o = store.generate().read(); _o.hseHz = 12000000u; store.generate().write(_o); }   // 重复写同值 → 不再发信号
    QCOMPARE(spy.count(), 1);

    { auto _o = store.generate().read(); _o.hseHz = 8000000u; store.generate().write(_o); }    // 改回默认 → 删键，也是一次变化
    QCOMPARE(spy.count(), 2);
    { auto _o = store.generate().read(); _o.hseHz = 8000000u; store.generate().write(_o); }    // 再写默认 → 键本来就没有，不发
    QCOMPARE(spy.count(), 2);
}

void TestSettings::putEmitsWhenValueChanges()
{
    QSettings ini(QDir(m_dir.path()).filePath(QStringLiteral("d.ini")), QSettings::IniFormat);
    SettingsStore store(&ini);
    QSignalSpy spy(&store, &SettingsStore::changed);

    { auto _o = store.generate().read(); _o.defaultTemplate = QStringLiteral("spl"); store.generate().write(_o); }
    QCOMPARE(spy.count(), 1);
    { auto _o = store.generate().read(); _o.defaultTemplate = QStringLiteral("custom"); store.generate().write(_o); }
    QCOMPARE(spy.count(), 2);
    QCOMPARE(store.generate().read().defaultTemplate, QStringLiteral("custom"));
    store.sync();

    // 落盘后可被新实例读到（向导与设置页共用一份 QSettings）
    QSettings again(QDir(m_dir.path()).filePath(QStringLiteral("d.ini")), QSettings::IniFormat);
    SettingsStore other(&again);
    QCOMPARE(other.generate().read().defaultTemplate, QStringLiteral("custom"));
}

void TestSettings::snapshotTracksKeys()
{
    QSettings ini(QDir(m_dir.path()).filePath(QStringLiteral("e.ini")), QSettings::IniFormat);
    SettingsStore store(&ini);

    const QByteArray before = store.snapshot();
    { auto _o = store.generate().read(); _o.cStd = QStringLiteral("c11"); store.generate().write(_o); }
    const QByteArray after = store.snapshot();
    QVERIFY(before != after);
    QVERIFY(after.contains("McuPack/"));          // 键前缀稳定
    QVERIFY(after.contains("\x1f"));              // key<US>value<RS>
    QVERIFY(after.contains("\x1e"));

    { auto _o = store.generate().read(); _o.cStd = QStringLiteral("c11"); store.generate().write(_o); }
    QCOMPARE(store.snapshot(), after);            // 同值不变
}

void TestSettings::clamping()
{
    QSettings ini(QDir(m_dir.path()).filePath(QStringLiteral("f.ini")), QSettings::IniFormat);
    SettingsStore store(&ini);

    { auto _o = store.debug().read(); _o.portBase = 80; store.debug().write(_o); }                       // 特权端口，必须钳回 3333
    QCOMPARE(store.debug().read().portBase, 3333);
    { auto _o = store.debug().read(); _o.portBase = 50000; store.debug().write(_o); }
    QCOMPARE(store.debug().read().portBase, 50000);

    { auto _o = store.network().read(); _o.concurrent = 99; store.network().write(_o); }
    QCOMPARE(store.network().read().concurrent, 4);
    { auto _o = store.network().read(); _o.concurrent = 8; store.network().write(_o); }
    QCOMPARE(store.network().read().concurrent, 8);

    { auto _o = store.generate().read(); _o.hseHz = 0; store.generate().write(_o); }
    QCOMPARE(store.generate().read().hseHz, 8000000u);
    { auto _o = store.generate().read(); _o.stackSize = 0; store.generate().write(_o); }
    QCOMPARE(store.generate().read().stackSize, 0x400u);
}

void TestSettings::diagnosticSnapshotMatchesStore()
{
    QSettings ini(QDir(m_dir.path()).filePath(QStringLiteral("diag.ini")), QSettings::IniFormat);
    ini.clear();
    ini.setValue(QStringLiteral("McuPack/paths/toolsRoot"), m_dir.path());
    ini.setValue(QStringLiteral("McuPack/packs/roots"), QStringList{m_dir.path()});
    SettingsStore store(&ini);

    // M61：诊断搬进 worker 线程后只吃 EnvironmentRequest 快照。
    // 快照必须与"直接传 SettingsStore"给出完全同一份结论，否则线程化就悄悄改了行为。
    const auto direct = EnvironmentCheck::run(store);
    const auto snapshot = EnvironmentCheck::run(EnvironmentRequest::from(store));
    QCOMPARE(snapshot.items.size(), direct.items.size());
    QCOMPARE(snapshot.errors(), direct.errors());
    QCOMPARE(snapshot.warnings(), direct.warnings());
    QCOMPARE(snapshot.toPlainText(), direct.toPlainText());
}

void TestSettings::diagnosticTaskFinishesAndAgrees()
{
    QSettings ini(QDir(m_dir.path()).filePath(QStringLiteral("diag2.ini")), QSettings::IniFormat);
    ini.clear();
    ini.setValue(QStringLiteral("McuPack/packs/roots"), QStringList{m_dir.path()});
    SettingsStore store(&ini);

    // M61：任务在 worker 线程跑完并发出 QThread::finished；主线程随后读 report()。
    // 这里只断言"能跑完且与同步路径同一结论"——线程性由 QThread::run 语义保证。
    EnvironmentCheckTask task(EnvironmentRequest::from(store));
    QSignalSpy spy(&task, &QThread::finished);
    task.start();
    QVERIFY2(spy.wait(30000), "诊断任务 30 秒没跑完");
    QVERIFY(task.isFinished());
    QCOMPARE(task.report().toPlainText(), EnvironmentCheck::run(store).toPlainText());
}

// M61 的另外两个任务：此前只有诊断有测试，扫描/解析是"编进去没验过"。
// 夹具路径走 GenerationDefaults（与向导同一份推导），顺带交叉验证它。
void TestSettings::packParseTaskReadsFixture()
{
    const QString pack = GenerationDefaults::repositoryRoot()
                         + QStringLiteral("/tests/data/packs/mini-f1.pack");
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));

    PackParseTask task(pack);
    QSignalSpy spy(&task, &QThread::finished);
    task.start();
    QVERIFY2(spy.wait(30000), "解析任务 30 秒没跑完");
    QVERIFY(task.isFinished());

    const PackParseResult r = task.result();
    QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
    QCOMPARE(r.deviceCount, 95);            // 夹具 pdsc 就是 95 个 <device>
    QCOMPARE(r.packName, QStringLiteral("Keil.STM32F1xx_DFP"));
    QVERIFY(r.entryCount >= 3);
    QVERIFY(!r.deviceSummaries.isEmpty());
}

void TestSettings::packScanTaskFindsFixturePacks()
{
    const QString dir = GenerationDefaults::repositoryRoot() + QStringLiteral("/tests/data/packs");
    QVERIFY2(QFileInfo(dir).isDir(), qPrintable(QStringLiteral("夹具目录缺失：") + dir));

    PackScanTask task(QStringList{dir});
    QSignalSpy spy(&task, &QThread::finished);
    task.start();
    QVERIFY2(spy.wait(30000), "扫描任务 30 秒没跑完");
    QVERIFY(task.isFinished());

    const auto packs = task.packs();
    QVERIFY(!packs.isEmpty());
    bool usable = false;
    for (const auto &p : packs) {
        if (p.isUsable() && p.fileName.contains(QStringLiteral("mini-f1")))
            usable = true;
    }
    QVERIFY2(usable, "扫到的 mini-f1.pack 不可用（解析路径与 CLI 不一致）");
}

namespace {

// 故意不响应中断的线程：模拟 QProcess::waitForFinished 那种"停不下来"的任务。
class SlowThread : public QThread
{
protected:
    void run() override { QThread::msleep(1200); }
};

} // namespace

// 退出路径的核心保证：插件销毁时线程还在 run()，若直接 delete 会 qFatal 整个进程 abort。
// 这里跑真线程再 delete —— 一旦 stopThread 失效，这个测试进程会直接 abort（红得很明显）。
void TestSettings::scratchStoreIsIsolated()
{
    // 设置页的脏检查 / 诊断都靠"临时存储"：界面上的值灌进去，但不许漏到真实设置。
    // 这条断言验证的就是"漏不出去"——两个草稿互不影响，也不碰磁盘上的那份。
    McuPack::App::ScratchSettingsStore a;
    McuPack::App::ScratchSettingsStore b;
    { auto _o = a.store().generate().read(); _o.cStd = QStringLiteral("c99"); a.store().generate().write(_o); }
    QCOMPARE(b.store().generate().read().cStd, QStringLiteral("gnu11"));   // b 仍是默认值
    QCOMPARE(a.store().generate().read().cStd, QStringLiteral("c99"));
}

void TestSettings::scratchStoreSnapshotTracksEdits()
{
    // 脏检查的实现是"比 snapshot"，所以草稿的 snapshot 必须随写入变化
    McuPack::App::ScratchSettingsStore s;
    const QByteArray before = s.store().snapshot();
    { auto _o = s.store().debug().read(); _o.portBase = 4123; s.store().debug().write(_o); }
    const QByteArray after = s.store().snapshot();
    QVERIFY(before != after);
    QCOMPARE(s.store().debug().read().portBase, 4123);
}

void TestSettings::threadStopWaitsInsteadOfAborting()
{
    auto *t = new SlowThread;
    t->start();
    QThread::msleep(50);
    QVERIFY(t->isRunning());

    QVERIFY2(stopThread(t, 5000), "wait 超时且 terminate 也没停下来");
    QVERIFY(t->isFinished());
    delete t;
    QVERIFY(true);   // 走到这里 = 没有 qFatal
}

// R-P2 回归：被停线程里堵在 QProcess::waitForFinished 的 run() 必须对
// requestInterruption 有反应（200ms 分片轮询）。否则 stopThread 只能等 20s
// 超时后 terminate——线程栈直接死掉、QProcess 析构不跑，pyocd/gcc 子进程成
// 孤儿继续占串口/探针。用 ping.exe 挂 30s 当"不肯退出的子进程"：
// 老实现 waitForFinished(30s) 必红；新实现打断后 kill 子进程约 1s 内返回。
void TestSettings::interruptedRunCaptureKillsChild()
{
    const QString ping = QStandardPaths::findExecutable(QStringLiteral("ping.exe"));
    if (ping.isEmpty())
        QSKIP("ping.exe 不可用（非 Windows 环境）");

    class CapThread : public QThread
    {
    public:
        QString ping;
        void run() override
        {
            // 超时 30s：老实现会堵满；新实现打断后 kill + 收尸早退，子进程不孤儿
            McuPack::Infra::ToolchainProbe::runCapture(
                ping, {QStringLiteral("-n"), QStringLiteral("30"),
                       QStringLiteral("127.0.0.1")},
                30000, nullptr);
        }
    };

    CapThread t;
    t.ping = ping;
    t.start();
    QTest::qWait(500);          // 让 runCapture 进入 waitForFinished 等待段
    QVERIFY(t.isRunning());
    QElapsedTimer clock;
    clock.start();
    t.requestInterruption();
    QVERIFY2(t.wait(8000), "打断后 runCapture 仍堵满 30s —— QProcess 等待未分片检查打断");
    QVERIFY2(clock.elapsed() < 8000, "打断后过久才返回");
}


void TestSettings::roundTripIsIdempotent()
{
    // 这版的核心语义：read() 只返回「用户显式填的」，write() 只落「与默认不同」的字段。
    // 所以干净存储上整组 read→write 必须一个键都不产生 —— 挡的是 v2.32 那个 bug 的复发
    // （用户什么都没改，一 load 一 save 就把默认值/推导值写成显式键，默认值以后再也改不动）。
    McuPack::App::InMemorySettingsBackend backend;
    SettingsStore store(&backend);

    const QByteArray empty = store.snapshot();
    QVERIFY2(empty.isEmpty(), "新建的存储不该有任何键");

    store.env().write(store.env().read());
    store.generate().write(store.generate().read());
    store.debug().write(store.debug().read());
    store.network().write(store.network().read());
    store.log().write(store.log().read());
    QCOMPARE(store.snapshot(), empty);          // 五个组都写了一遍，仍然零键

    // 写一个非默认值：只该产生这一个键
    auto g = store.generate().read();
    g.hseHz = 12000000u;
    store.generate().write(g);
    const QByteArray touched = store.snapshot();
    QVERIFY(touched != empty);
    QCOMPARE(backend.allKeys().size(), 1);      // 只落了 hseHz，其余十项仍是默认、没有落盘

    // 再整组 read→write 一次：快照必须一模一样（幂等）
    store.generate().write(store.generate().read());
    QCOMPARE(store.snapshot(), touched);

    // 改回默认：键应该被删掉（写默认 == 删键）
    auto back = store.generate().read();
    back.hseHz = 8000000u;
    store.generate().write(back);
    QCOMPARE(store.snapshot(), empty);
    QCOMPARE(backend.allKeys().size(), 0);
}

QTEST_MAIN(TestSettings)
#include "test_settings.moc"
