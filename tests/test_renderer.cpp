// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 生成器拆分（v2.31）的"渲染半边"用例。
//
// 这些断言以前做不到 —— 想知道 preset 里 MCU_USE_NANO 到底是 ON 还是 OFF，
// 唯一办法是真生成一份工程、打开文件、肉眼找。渲染函数独立之后，
// 它们就是普通纯函数：给参数、断言字符串，不需要临时目录、不需要 pack。
//
// 注意：这里刻意**不**断言"排版好看"，只断言"事实有没有落进去"。

#include "project_renderer.h"

#include <QtTest>

using namespace McuPack;
using namespace McuPack::App;

class TestRenderer : public QObject
{
    Q_OBJECT

private slots:
    void cmakeListsCarriesElfSuffix();
    void presetsToggleNanoAndNosys();
    void presetsOmitNinjaWhenNotGiven();
    void mainSkipsLedWhenPortEmpty();
    void systemClockCarriesHse();
    void readmeCountsInterrupts();
};

void TestRenderer::cmakeListsCarriesElfSuffix()
{
    // v2.29 的教训：后缀只能由 target 属性给，工具链文件里设会被 CMake 清掉
    const QString txt = ProjectRenderer::cmakeListsSource(
        QStringLiteral("stm32f103ze"), {QStringLiteral("STM32F10X_HD")});
    QVERIFY(txt.contains(QStringLiteral("set_target_properties(${PROJECT_NAME} PROPERTIES SUFFIX \".elf\")")));
    QVERIFY(txt.contains(QStringLiteral("STM32F10X_HD")));
}

void TestRenderer::presetsToggleNanoAndNosys()
{
    GenerationRequest req;
    req.gccDir = QStringLiteral("C:/gcc");
    const QString off = ProjectRenderer::presetsSource(
        QStringLiteral("p"), req, QStringLiteral("cortex-m3"), false, false);
    QVERIFY(off.contains(QStringLiteral("\"MCU_USE_NANO\": \"OFF\"")));
    QVERIFY(off.contains(QStringLiteral("\"MCU_USE_NOSYS\": \"OFF\"")));

    const QString on = ProjectRenderer::presetsSource(
        QStringLiteral("p"), req, QStringLiteral("cortex-m3"), true, true);
    QVERIFY(on.contains(QStringLiteral("\"MCU_USE_NANO\": \"ON\"")));
    QVERIFY(on.contains(QStringLiteral("\"MCU_USE_NOSYS\": \"ON\"")));
}

void TestRenderer::presetsOmitNinjaWhenNotGiven()
{
    // 早先这里写死过 D:/Qt/Tools/Ninja/ninja.exe，换台机器就崩（D27）
    GenerationRequest req;
    req.gccDir = QStringLiteral("C:/gcc");
    QVERIFY(!ProjectRenderer::presetsSource(QStringLiteral("p"), req, QStringLiteral("cortex-m3"),
                                            true, true)
                 .contains(QStringLiteral("CMAKE_MAKE_PROGRAM")));

    req.ninjaPath = QStringLiteral("D:/Qt/Tools/Ninja/ninja.exe");
    QVERIFY(ProjectRenderer::presetsSource(QStringLiteral("p"), req, QStringLiteral("cortex-m3"),
                                           true, true)
                .contains(QStringLiteral("CMAKE_MAKE_PROGRAM")));
}

void TestRenderer::mainSkipsLedWhenPortEmpty()
{
    GenerationRequest req;
    req.ledPort = QStringLiteral("A");
    req.ledPin = 5;
    const QString withLed = ProjectRenderer::mainSource(
        QStringLiteral("stm32f10x.h"), QStringLiteral("STM32F103ZE"), req);
    QVERIFY(withLed.contains(QStringLiteral("GPIOA")));

    QVERIFY(withLed.contains(QStringLiteral("static void led_init(void)")));

    // 板子上没有 LED 时不该凭空生成点灯代码。注意不能只断言 "led" 子串 ——
    // 注释里也会提到 LED，那种断言过不了也证明不了什么。
    req.ledPort.clear();
    const QString withoutLed = ProjectRenderer::mainSource(
        QStringLiteral("stm32f10x.h"), QStringLiteral("STM32F103ZE"), req);
    QVERIFY(!withoutLed.contains(QStringLiteral("GPIOA")));
    QVERIFY(!withoutLed.contains(QStringLiteral("static void led_init(void)")));
    QVERIFY(!withoutLed.contains(QStringLiteral("#define LED_PORT")));
}

void TestRenderer::systemClockCarriesHse()
{
    const QString txt = ProjectRenderer::systemClockSource(QStringLiteral("stm32f10x.h"), 8000000u);
    QVERIFY(txt.contains(QStringLiteral("#define MCU_HSE_HZ 8000000u")));
    QVERIFY(txt.contains(QStringLiteral("#include \"stm32f10x.h\"")));

    const QString other = ProjectRenderer::systemClockSource(QStringLiteral("stm32f10x.h"), 12000000u);
    QVERIFY(other.contains(QStringLiteral("#define MCU_HSE_HZ 12000000u")));
}

void TestRenderer::readmeCountsInterrupts()
{
    const QString txt = ProjectRenderer::readmeSource(QStringLiteral("p"), QStringLiteral("STM32F103ZE"),
                                                      QStringLiteral("Keil.STM32F1xx_DFP@2.4.0"), 60);
    QVERIFY(txt.contains(QStringLiteral("60 个外设中断")));
    QVERIFY(txt.contains(QStringLiteral("Keil.STM32F1xx_DFP@2.4.0")));
}

QTEST_GUILESS_MAIN(TestRenderer)
#include "test_renderer.moc"
