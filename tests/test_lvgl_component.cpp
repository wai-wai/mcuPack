// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// LVGL 组件计划 / 版本兼容层离线用例：
//   - 版本表：支持版本（资产就绪）与已知版本（含预留）区分；新增版本只加表项。
//   - 能力档映射：8.3.11→V8 档（需 RTE 桩），预留 9.5.0→V9 档。
//   - 桩驱动渲染：V8 用 disp_drv/draw_buf/flush_ready(drv)；V9 用
//     display_create/set_buffers/set_flush_cb/flush_ready(disp)，第三参 px_map。
//   - 校验拒绝非法规格（零分辨率/非法色深/未知版本/资产未就绪版本），不虚报半套计划。
// 全部纯 domain 函数，不依赖生成器/IO/真机。

#include "lvgl_component.h"

#include <QtTest>

using namespace McuPack::Domain;

namespace {

LvglComponentSpec validSpec()
{
    LvglComponentSpec s;
    s.version = QStringLiteral("8.3.11");
    s.horRes = 64;
    s.verRes = 64;
    s.colorDepth = 16;
    return s;
}

} // namespace

class TestLvglComponent : public QObject
{
    Q_OBJECT

private slots:
    void supportedVersionsOnlyReadyAssets();
    void knownVersionsIncludeReserved();
    void v8311VersionInfo();
    void reservedV95VersionInfo();
    void defaultSpecValidPlan();
    void v8PortUsesLegacyApi();
    void v9PortUsesNewApi();
    void apiLevelStringRoundTrip();
    void confStrategyStringRoundTrip();
    void rejectsInvalidSpecs_data();
    void rejectsInvalidSpecs();
    void invalidPlanHasNoPartialAssets();
    void renderPortIsDataDriven();
    void planCarriesMinimalConf();
    void renderConfIsDataDriven();
};

void TestLvglComponent::supportedVersionsOnlyReadyAssets()
{
    const QStringList supported = lvglSupportedVersions();
    QVERIFY(supported.contains(QStringLiteral("8.3.11")));
    // 9.5.0 资产未纳入，不应出现在可选列表
    QVERIFY(!supported.contains(QStringLiteral("9.5.0")));
}

void TestLvglComponent::knownVersionsIncludeReserved()
{
    const QStringList known = lvglKnownVersions();
    QVERIFY(known.contains(QStringLiteral("8.3.11")));
    QVERIFY(known.contains(QStringLiteral("9.5.0")));   // 预留版本仍可见于诊断
}

void TestLvglComponent::v8311VersionInfo()
{
    const LvglVersionInfo info = lvglVersionInfo(QStringLiteral("8.3.11"));
    QVERIFY(info.assetReady);
    QCOMPARE(info.apiLevel, LvglApiLevel::V8);
    QCOMPARE(info.confStrategy, LvglConfStrategy::PackCmsisWithRte);
    QVERIFY(info.assetSubdir.isEmpty());   // 8.3.11 在资产根目录
    QVERIFY(info.displayApi.contains(QStringLiteral("disp_drv")));
}

void TestLvglComponent::reservedV95VersionInfo()
{
    const LvglVersionInfo info = lvglVersionInfo(QStringLiteral("9.5.0"));
    QVERIFY(!info.assetReady);   // 未纳入资产，不虚报为已支持
    QCOMPARE(info.apiLevel, LvglApiLevel::V9);
    QCOMPARE(info.assetSubdir, QStringLiteral("v9.5.0"));
}

void TestLvglComponent::defaultSpecValidPlan()
{
    const LvglComponentPlan p = planLvglComponent(validSpec());
    QVERIFY(p.valid);
    QVERIFY(p.error.isEmpty());
    QCOMPARE(p.version, QStringLiteral("8.3.11"));
    QCOMPARE(p.apiLevel, LvglApiLevel::V8);
    QCOMPARE(p.confHeaderName, QStringLiteral("lv_conf.h"));
    QVERIFY(!p.needsRteStub);   // 精简配置走 __has_include("lv_conf.h")，不碰 pack 的 RTE 配置头
    QCOMPARE(p.sourceDirs, QStringList{QStringLiteral("src")});
    QVERIFY(p.portSource.contains(QStringLiteral("lv_disp_drv_register")));
    QVERIFY(p.confHeaderSource.contains(QStringLiteral("#define LV_COLOR_DEPTH 16")));
}

void TestLvglComponent::v8PortUsesLegacyApi()
{
    const QString code = renderLvglPort(LvglApiLevel::V8, validSpec());
    QVERIFY(code.contains(QStringLiteral("lv_disp_draw_buf_init")));
    QVERIFY(code.contains(QStringLiteral("lv_disp_drv_register")));
    QVERIFY(code.contains(QStringLiteral("lv_disp_flush_ready(drv)")));
    QVERIFY(code.contains(QStringLiteral("lv_color_t")));
    // 不应出现 9.x 专有 API
    QVERIFY(!code.contains(QStringLiteral("lv_display_create")));
    QVERIFY(!code.contains(QStringLiteral("px_map")));
}

void TestLvglComponent::v9PortUsesNewApi()
{
    const QString code = renderLvglPort(LvglApiLevel::V9, validSpec());
    QVERIFY(code.contains(QStringLiteral("lv_display_create")));
    QVERIFY(code.contains(QStringLiteral("lv_display_set_buffers")));
    QVERIFY(code.contains(QStringLiteral("lv_display_set_flush_cb")));
    QVERIFY(code.contains(QStringLiteral("lv_display_flush_ready(disp)")));
    QVERIFY(code.contains(QStringLiteral("uint8_t *px_map")));
    // 不应出现 8.x 专有 API
    QVERIFY(!code.contains(QStringLiteral("lv_disp_drv_register")));
    QVERIFY(!code.contains(QStringLiteral("lv_disp_draw_buf_init")));
}

void TestLvglComponent::apiLevelStringRoundTrip()
{
    for (LvglApiLevel level : {LvglApiLevel::V8, LvglApiLevel::V9}) {
        const QString s = lvglApiLevelToString(level);
        QVERIFY(!s.isEmpty());
        LvglApiLevel out = LvglApiLevel::V8;
        QVERIFY(lvglApiLevelFromString(s, out));
        QCOMPARE(out, level);
    }
    LvglApiLevel out = LvglApiLevel::V8;
    QVERIFY(!lvglApiLevelFromString(QStringLiteral("V10"), out));
}

void TestLvglComponent::confStrategyStringRoundTrip()
{
    for (LvglConfStrategy st : {LvglConfStrategy::PackCmsisWithRte,
                                LvglConfStrategy::PackCmsisNoRte}) {
        const QString s = lvglConfStrategyToString(st);
        QVERIFY(!s.isEmpty());
        LvglConfStrategy out = LvglConfStrategy::PackCmsisWithRte;
        QVERIFY(lvglConfStrategyFromString(s, out));
        QCOMPARE(out, st);
    }
}

void TestLvglComponent::rejectsInvalidSpecs_data()
{
    QTest::addColumn<LvglComponentSpec>("spec");
    QTest::addColumn<QString>("reason");

    LvglComponentSpec zeroW = validSpec(); zeroW.horRes = 0;
    QTest::newRow("zero-width") << zeroW << QStringLiteral("分辨率");
    LvglComponentSpec zeroH = validSpec(); zeroH.verRes = 0;
    QTest::newRow("zero-height") << zeroH << QStringLiteral("分辨率");
    LvglComponentSpec badDepth = validSpec(); badDepth.colorDepth = 24;
    QTest::newRow("bad-depth") << badDepth << QStringLiteral("颜色深度");
    LvglComponentSpec unknown = validSpec(); unknown.version = QStringLiteral("7.11.0");
    QTest::newRow("unknown-version") << unknown << QStringLiteral("未知");
    LvglComponentSpec notReady = validSpec(); notReady.version = QStringLiteral("9.5.0");
    QTest::newRow("asset-not-ready") << notReady << QStringLiteral("尚未纳入");
}

void TestLvglComponent::rejectsInvalidSpecs()
{
    QFETCH(LvglComponentSpec, spec);
    QFETCH(QString, reason);
    QString error;
    QVERIFY(!validateLvglSpec(spec, error));
    QVERIFY2(error.contains(reason), qPrintable(error));
}

void TestLvglComponent::invalidPlanHasNoPartialAssets()
{
    LvglComponentSpec spec = validSpec();
    spec.colorDepth = 0;   // 非法
    const LvglComponentPlan p = planLvglComponent(spec);
    QVERIFY(!p.valid);
    QVERIFY(!p.error.isEmpty());
    QVERIFY(p.sourceDirs.isEmpty());
    QVERIFY(p.portSource.isEmpty());
    QVERIFY(p.version.isEmpty());
}

void TestLvglComponent::renderPortIsDataDriven()
{
    LvglComponentSpec spec = validSpec();
    spec.horRes = 320;
    spec.verRes = 240;
    spec.colorDepth = 32;
    const QString v8 = renderLvglPort(LvglApiLevel::V8, spec);
    const QString v9 = renderLvglPort(LvglApiLevel::V9, spec);
    QVERIFY(v8.contains(QStringLiteral("320 * 240")));   // 分辨率来自规格
    QVERIFY(v9.contains(QStringLiteral("320, 240")));
    QVERIFY(v9.contains(QStringLiteral("(32 / 8)")));    // 色深来自规格
}

void TestLvglComponent::planCarriesMinimalConf()
{
    const LvglComponentPlan p = planLvglComponent(validSpec());
    QVERIFY(p.valid);
    // 精简配置关掉 pack 默认开启的大 widget（bss 75K→58.5K，适配 64K RAM）。
    QVERIFY(p.confHeaderSource.contains(QStringLiteral("#define LV_USE_LABEL 1")));
    QVERIFY(p.confHeaderSource.contains(QStringLiteral("#define LV_USE_WIN 0")));
    QVERIFY(p.confHeaderSource.contains(QStringLiteral("#define LV_USE_LIST 0")));
    QVERIFY(p.confHeaderSource.contains(QStringLiteral("#define LV_IMG_CACHE_DEF_SIZE 0")));
    QVERIFY(p.confHeaderSource.contains(QStringLiteral("MCU_LV_CONF_H")));
}

void TestLvglComponent::renderConfIsDataDriven()
{
    LvglComponentSpec spec = validSpec();
    spec.colorDepth = 32;
    spec.useDefaultTheme = false;
    const QString conf = renderLvglConf(LvglConfStrategy::PackCmsisWithRte, spec);
    QVERIFY(conf.contains(QStringLiteral("#define LV_COLOR_DEPTH 32")));
    QVERIFY(conf.contains(QStringLiteral("#define LV_USE_THEME_DEFAULT 0")));
    // 两种 pack 策略共用精简配置渲染
    QCOMPARE(renderLvglConf(LvglConfStrategy::PackCmsisNoRte, spec), conf);
}

QTEST_MAIN(TestLvglComponent)
#include "test_lvgl_component.moc"
