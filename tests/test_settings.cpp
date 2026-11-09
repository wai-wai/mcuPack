// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.6 第 1 步的单测：SettingsStore 是设置页与向导的唯一入口，
// 它的默认值推导、脏检查快照、越界钳制都必须脱机可验证（不依赖 Qt Creator）。

#include "settings_store.h"

#include <QDir>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using McuPack::App::SettingsStore;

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

private:
    QTemporaryDir m_dir;
};

void TestSettings::defaultsWithoutToolsRoot()
{
    QSettings ini(QDir(m_dir.path()).filePath(QStringLiteral("a.ini")), QSettings::IniFormat);
    SettingsStore store(&ini);

    // toolsRoot 现在是三级来源：设置项 → 环境变量 MCUPACK_TOOLS_ROOT → 自动探测（D27：不写死盘符）。
    // 本机可能真的探测到 tools 目录，所以这里只断言"设置项为空、结果要么空、要么是带 sdk/gcc-* 的真实工具根"。
    const QString root = store.toolsRoot();
    const bool detected = !QDir(root + QStringLiteral("/sdk"))
                               .entryList({QStringLiteral("gcc-*")}, QDir::Dirs | QDir::NoDotAndDotDot)
                               .isEmpty();
    QVERIFY(root.isEmpty() || detected);
    // 派生字段只能来自工具根：工具根为空时它们必须也为空
    QVERIFY(!root.isEmpty() || store.packRoots().isEmpty());
    QVERIFY(!root.isEmpty() || store.gccDir().isEmpty());
    QVERIFY(!root.isEmpty() || store.cmsisIncludeDir().isEmpty());

    // 与路径无关的默认值必须与规划 §6.13.2 一致
    QCOMPARE(store.hseHz(), 8000000u);
    QCOMPARE(store.stackSize(), 0x400u);
    QCOMPARE(store.heapSize(), 0xC00u);
    QCOMPARE(store.cStd(), QStringLiteral("gnu11"));
    QCOMPARE(store.optLevelDebug(), QStringLiteral("-O0"));
    QCOMPARE(store.optLevelRelease(), QStringLiteral("-Os"));
    QCOMPARE(store.debugBackend(), QStringLiteral("pyocd"));
    QCOMPARE(store.printfUart(), QStringLiteral("USART1"));
    QVERIFY(store.freezeWatchdog());
    QVERIFY(store.flashVerify());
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
    store.setToolsRoot(root);

    QCOMPARE(store.packRoots().size(), 2);   // <root>/packs 与 <root>
    QVERIFY(store.packRoots().first().endsWith(QStringLiteral("packs")));
    QCOMPARE(QDir::cleanPath(store.gccDir()),
             QDir::cleanPath(root + QStringLiteral("/sdk/gcc-12.3")));
    QCOMPARE(QDir::cleanPath(store.cmsisIncludeDir()),
             QDir::cleanPath(root + QStringLiteral("/sdk/cmsis/Include")));

    // gccPrefer 只是目录名的另一半（D27：不做版本比较）
    store.setGccPrefer(QStringLiteral("10.3"));
    // 没有 gcc-10.3 → 回退扫 sdk/gcc-*，本机只造了 12.3，所以仍然解析到 12.3
    QCOMPARE(QDir::cleanPath(store.gccDir()),
             QDir::cleanPath(root + QStringLiteral("/sdk/gcc-12.3")));
    store.setGccPrefer(QStringLiteral("12.3"));
    QCOMPARE(QDir::cleanPath(store.gccDir()),
             QDir::cleanPath(root + QStringLiteral("/sdk/gcc-12.3")));
}

void TestSettings::putSkipsUnchangedValue()
{
    QSettings ini(QDir(m_dir.path()).filePath(QStringLiteral("c.ini")), QSettings::IniFormat);
    SettingsStore store(&ini);
    QSignalSpy spy(&store, &SettingsStore::changed);

    store.setHseHz(8000000u);          // 首次写入：键从"不存在"变"存在"
    QCOMPARE(spy.count(), 1);
    store.setHseHz(8000000u);          // 重复写同值 → 不再发信号
    QCOMPARE(spy.count(), 1);

    store.setHseHz(12000000u);
    QCOMPARE(spy.count(), 2);
    store.setHseHz(12000000u);
    QCOMPARE(spy.count(), 2);
}

void TestSettings::putEmitsWhenValueChanges()
{
    QSettings ini(QDir(m_dir.path()).filePath(QStringLiteral("d.ini")), QSettings::IniFormat);
    SettingsStore store(&ini);
    QSignalSpy spy(&store, &SettingsStore::changed);

    store.setDefaultTemplate(QStringLiteral("reg"));
    QCOMPARE(spy.count(), 1);
    store.setDefaultTemplate(QStringLiteral("spl"));
    QCOMPARE(spy.count(), 2);
    QCOMPARE(store.defaultTemplate(), QStringLiteral("spl"));
    store.sync();

    // 落盘后可被新实例读到（向导与设置页共用一份 QSettings）
    QSettings again(QDir(m_dir.path()).filePath(QStringLiteral("d.ini")), QSettings::IniFormat);
    SettingsStore other(&again);
    QCOMPARE(other.defaultTemplate(), QStringLiteral("spl"));
}

void TestSettings::snapshotTracksKeys()
{
    QSettings ini(QDir(m_dir.path()).filePath(QStringLiteral("e.ini")), QSettings::IniFormat);
    SettingsStore store(&ini);

    const QByteArray before = store.snapshot();
    store.setCStd(QStringLiteral("c11"));
    const QByteArray after = store.snapshot();
    QVERIFY(before != after);
    QVERIFY(after.contains("McuPack/"));          // 键前缀稳定
    QVERIFY(after.contains("\x1f"));              // key<US>value<RS>
    QVERIFY(after.contains("\x1e"));

    store.setCStd(QStringLiteral("c11"));
    QCOMPARE(store.snapshot(), after);            // 同值不变
}

void TestSettings::clamping()
{
    QSettings ini(QDir(m_dir.path()).filePath(QStringLiteral("f.ini")), QSettings::IniFormat);
    SettingsStore store(&ini);

    store.setPortBase(80);                       // 特权端口，必须钳回 3333
    QCOMPARE(store.portBase(), 3333);
    store.setPortBase(50000);
    QCOMPARE(store.portBase(), 50000);

    store.setConcurrent(99);
    QCOMPARE(store.concurrent(), 4);
    store.setConcurrent(8);
    QCOMPARE(store.concurrent(), 8);

    store.setHseHz(0);
    QCOMPARE(store.hseHz(), 8000000u);
    store.setStackSize(0);
    QCOMPARE(store.stackSize(), 0x400u);
}

QTEST_MAIN(TestSettings)
#include "test_settings.moc"
