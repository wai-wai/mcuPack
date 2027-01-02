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

#include "partitions.h"
#include "project_renderer.h"

#include "cm3_f1_profile.h"
#include "cm0_cw32f030_profile.h"
#include "cm4_n32g430_profile.h"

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
    void presetsDialectFieldsAndGccZeroRegression();   // T4.4
    void presetsReleaseSizeFollowsNanoProbe();   // v2.126 / M4-4：release-size 变体随探测结果出没
    void readmeSizeVariantFollowsPreset();       // v2.126：README 与 preset 清单一致
    void mainSkipsLedWhenPortEmpty();
    void systemClockCarriesHse();
    void readmeCountsInterrupts();
    void cStringEscapesQuotesAndControlChars();
    void jsonEscapeKeepsPresetsValid();
    void presetsEscapeUserStrings();
    void mainPrintfKeepsDeviceOutOfFormatString();
    void uartBrrUsesTheRightClockDomain();
    void mainCommentUartMatchesSyscallsPlan();   // D14/D19
    void partitionsHeaderEmitsRegionMacros();
    void rtTemplatesCarryRollbackAndAppApis();
    void splMainUsesSplApis();
    void v2196WhxyNsingSplMain();
    void llMainUsesLlApis();
    void halMainDefinesSysTickHandler();
    void lvglWiringAcrossTemplates();    // LVGL 四模板接线：REG/SPL(含 CW32+N32)/LL/HAL + C++ 外部链接 + 默认零回归
    void regMainDelayFollowsCoreClock();
    void halConfTrimsModuleSwitches();
    void cmakeCarriesSlotDefine();
    void mainTickGuardsSlotName();
    void cppVariantSwitchesExtensionAndGuardsC();   // M49
    void cmakeRejectsUserTokenInjection();          // A10
    void flashDriverReportsErrors();                // A12
    void startupCoreVectorLayouts();                // v2.74：M0+ 与 M3/M4 核心异常段不同
    void swm181StartupVectorMagic();                // v2.173：SWM181 保留槽8/9/10 启动配置魔数
    void swm190StartupVectorMagic();                // v2.174：SWM190 槽10 MEM_CONFIG=0，槽8/9 仍为 0
    void swm201StartupVectorZeros();                // v2.175：SWM201 槽4..10/12..13 官方全 0
    void swm211StartupVectorZeros();                // v2.176：SWM211 槽4..10/12..13 官方全 0（结构与 201 一致）
    void swm260StartupVectorZeros();                // v2.177：SWM260 槽4..10/12..13 官方全 0（M0 收官站）
    void swm341StartupVectorV7mZeros();             // v2.179：SWM341 CM33 无 TrustZone——槽7/8/9/10/13 官方全 0（无 SecureFault）
};

void TestRenderer::cmakeListsCarriesElfSuffix()
{
    // v2.29 的教训：后缀只能由 target 属性给，工具链文件里设会被 CMake 清掉
    const QString txt = ProjectRenderer::cmakeListsSource(
        QStringLiteral("stm32f103ze"), {QStringLiteral("STM32F10X_HD")});
    QVERIFY(txt.contains(QStringLiteral("set_target_properties(${PROJECT_NAME} PROPERTIES SUFFIX \".elf\")")));
    QVERIFY(txt.contains(QStringLiteral("STM32F10X_HD")));
    // v2.46-A：用户代码区 GLOB —— 右键往 src/user/ 加 .c 即进编译，不用手改 CMakeLists
    QVERIFY(txt.contains(QStringLiteral("file(GLOB MCU_USER_SOURCES CONFIGURE_DEPENDS")));
    QVERIFY(txt.contains(QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/src/user/*.c)")));
    QVERIFY(txt.contains(QStringLiteral("    src/user/main.c")));
    QVERIFY(txt.contains(QStringLiteral("    ${MCU_USER_SOURCES}")));
    // 生成物仍是显式列表（不归用户管），不许被 GLOB 吃掉
    QVERIFY(txt.contains(QStringLiteral("    src/startup.c")));
    QVERIFY(txt.contains(QStringLiteral("    src/system_clock.c")));
    QVERIFY(txt.contains(QStringLiteral("    src/syscalls.c")));

    // L4 实测回归：工具链兜底必须在 project() 之前（kit 默认构建配置不带
    // CMAKE_TOOLCHAIN_FILE，探测期平台误判 Windows-GNU 会挂）
    QVERIFY(txt.indexOf(QStringLiteral("set(CMAKE_TOOLCHAIN_FILE"))
            < txt.indexOf(QStringLiteral("project(")));
    QVERIFY(txt.contains(QStringLiteral("if (NOT CMAKE_TOOLCHAIN_FILE)")));
    QVERIFY(txt.contains(
        QStringLiteral("cmake/arm-none-eabi.cmake")));
    // 生成时 GCC 目录一并兜底（kit 也不带 MCU_GCC_DIR）
    QVERIFY(!txt.contains(QStringLiteral("MCU_GCC_DIR")));   // 未传 gccDir 不硬编码
    const QString withGcc = ProjectRenderer::cmakeListsSource(
        QStringLiteral("p"), {}, {}, {}, {}, false,
        QStringLiteral("E:/tools/gcc-12.3"));
    QVERIFY(withGcc.indexOf(QStringLiteral("set(CMAKE_TOOLCHAIN_FILE"))
            < withGcc.indexOf(QStringLiteral("project(")));
    QVERIFY(withGcc.contains(QStringLiteral("set(MCU_GCC_DIR \"E:/tools/gcc-12.3\"")));
}

// M49：C++ 变体——CMake 开 CXX 语言 + glob 收 .cpp + main 换 .cpp；
// 四套 main 的跨文件符号声明区包 #ifdef __cplusplus extern "C"。
void TestRenderer::cppVariantSwitchesExtensionAndGuardsC()
{
    // C 默认：现状不变，也不该出现 CXX
    const QString c = ProjectRenderer::cmakeListsSource(QStringLiteral("p"), {});
    QVERIFY(c.contains(QStringLiteral("project(p LANGUAGES C ASM)")));
    QVERIFY(!c.contains(QStringLiteral("CXX")));
    QVERIFY(c.contains(QStringLiteral("    src/user/main.c")));
    QVERIFY(!c.contains(QStringLiteral("*.cpp")));

    // C++ 变体：语言、glob、显式 main 三处切换
    const QString cpp = ProjectRenderer::cmakeListsSource(QStringLiteral("p"), {},
                                                          {}, {}, {}, true);
    QVERIFY(cpp.contains(QStringLiteral("project(p LANGUAGES C CXX ASM)")));
    QVERIFY(cpp.contains(QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/src/user/*.cpp)")));
    QVERIFY(cpp.contains(QStringLiteral("    ${MCU_USER_CPP_SOURCES}")));
    QVERIFY(cpp.contains(QStringLiteral("    src/user/main.cpp")));
    // 生成物保持 .c（M49 定盘 2）
    QVERIFY(cpp.contains(QStringLiteral("    src/startup.c")));

    // 多 target：boot/app 的 glob 与显式 main 同步切换
    Domain::PartitionLayout mtLayout;
    mtLayout.partitions = {
        { QStringLiteral("BOOT"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u },
        { QStringLiteral("A"), Domain::PartitionKind::App, 0x08004000u, 0x3C000u },
        { QStringLiteral("B"), Domain::PartitionKind::App, 0x08040000u, 0x3C000u },
    };
    const QString mt = ProjectRenderer::cmakeListsMultiTargetSource(
        QStringLiteral("p"), {}, {}, {}, {},
        ProjectRenderer::multiTargetSpecs(mtLayout), true);
    QVERIFY(mt.contains(QStringLiteral("project(p LANGUAGES C CXX ASM)")));
    QVERIFY(mt.contains(QStringLiteral("src/boot/main.cpp")));
    QVERIFY(mt.contains(QStringLiteral("src/app/main.cpp")));
    QVERIFY(mt.contains(QStringLiteral("src/boot/*.cpp)")));
    QVERIFY(mt.contains(QStringLiteral("src/app/*.cpp)")));
    // 多 target 版同样兜底在 project() 之前
    QVERIFY(mt.indexOf(QStringLiteral("set(CMAKE_TOOLCHAIN_FILE"))
            < mt.indexOf(QStringLiteral("project(")));
    // v2.70 构建缓存自愈：两个模板都要有，且必须在 project() 之后
    //（toolchain 在 project() 里注入 MCU_LD_SCRIPT，自愈只能修它之后的事）
    QVERIFY(mt.contains(QStringLiteral("剔除失效链接脚本参数")));
    QVERIFY(mt.contains(QStringLiteral("set(CMAKE_EXE_LINKER_FLAGS \"${_mcupack_flags}\" CACHE STRING \"\" FORCE)")));
    QVERIFY(mt.indexOf(QStringLiteral("project(p LANGUAGES C CXX ASM)"))
            < mt.indexOf(QStringLiteral("剔除失效链接脚本参数")));
    const QString singleHeal = ProjectRenderer::cmakeListsSource(
        QStringLiteral("p"), {}, {}, {}, QString(), false);
    QVERIFY(singleHeal.contains(QStringLiteral("剔除失效链接脚本参数")));
    QVERIFY(singleHeal.indexOf(QStringLiteral("project(p LANGUAGES C ASM)"))
            < singleHeal.indexOf(QStringLiteral("剔除失效链接脚本参数")));

    // 四套 main + boot 样板：跨文件符号声明区包 extern "C"（C++ TU 保 C 链接）
    GenerationRequest cppReq;
    cppReq.ledPort = QStringLiteral("A");
    cppReq.ledPin = 5;
    cppReq.cpp = true;
    const Domain::CM3F1Profile profile;
    const QString regMain = ProjectRenderer::mainSource(
        profile, QStringLiteral("stm32f10x.h"), QStringLiteral("STM32F103ZE"), cppReq);
    QVERIFY(regMain.contains(QStringLiteral("#ifdef __cplusplus")));
    QVERIFY(regMain.contains(QStringLiteral("extern \"C\" {")));
    QVERIFY(regMain.contains(QStringLiteral("void mcupack_uart_baud(uint32_t baud);")));

    GenerationRequest cReq = cppReq;
    cReq.cpp = false;
    const QString cMain = ProjectRenderer::mainSource(
        profile, QStringLiteral("stm32f10x.h"), QStringLiteral("STM32F103ZE"), cReq);
    // C TU 里 guard 仍在（#ifdef 兜底），行为零影响
    QVERIFY(cMain.contains(QStringLiteral("#ifdef __cplusplus")));
    QVERIFY(cMain.contains(QStringLiteral("extern \"C\" {")));
}

void TestRenderer::presetsToggleNanoAndNosys()
{
    GenerationRequest req;
    req.gccDir = QStringLiteral("C:/gcc");
    const Domain::CM3F1Profile profile;
    const QString off = ProjectRenderer::presetsSource(
        QStringLiteral("p"), req, QStringLiteral("cortex-m3"), profile.processor(), false, false,
        QStringLiteral("p"));
    QVERIFY(off.contains(QStringLiteral("\"MCU_USE_NANO\": \"OFF\"")));
    QVERIFY(off.contains(QStringLiteral("\"MCU_USE_NOSYS\": \"OFF\"")));

    const QString on = ProjectRenderer::presetsSource(
        QStringLiteral("p"), req, QStringLiteral("cortex-m3"), profile.processor(), true, true,
        QStringLiteral("p"));
    QVERIFY(on.contains(QStringLiteral("\"MCU_USE_NANO\": \"ON\"")));
    QVERIFY(on.contains(QStringLiteral("\"MCU_USE_NOSYS\": \"ON\"")));
}

void TestRenderer::presetsDialectFieldsAndGccZeroRegression()
{
    // T4.4：Gcc（默认 dialect）输出必须与不传参数逐字节一致——零回归护栏。
    GenerationRequest req;
    req.gccDir = QStringLiteral("C:/gcc");
    const Domain::CM3F1Profile profile;
    const QString base = ProjectRenderer::presetsSource(
        QStringLiteral("p"), req, QStringLiteral("cortex-m3"), profile.processor(), true, true,
        QStringLiteral("p"));
    const Domain::PresetDialectFlags gcc;
    const QString withGcc = ProjectRenderer::presetsSource(
        QStringLiteral("p"), req, QStringLiteral("cortex-m3"), profile.processor(), true, true,
        QStringLiteral("p"), gcc);
    QCOMPARE(withGcc, base);
    QVERIFY(!withGcc.contains(QStringLiteral("MCU_DIALECT")));
    QVERIFY(!withGcc.contains(QStringLiteral("MCU_C_FLAGS")));

    // 非 Gcc：写入方言字段，JSON 仍合法，且 GCC 风格字段仍在（工具链文件兼容）。
    Domain::PresetDialectFlags ac6;
    ac6.active = true;
    ac6.dialectId = QStringLiteral("ARM Compiler 6 (armclang)");
    ac6.cFlags = QStringLiteral("--target=arm-arm-none-eabi -mcpu=cortex-m3");
    ac6.cxxFlags = ac6.cFlags;
    ac6.linkFlags = QStringLiteral("--verbose");
    ac6.systemProcessor = QStringLiteral("cortex-m3");
    ac6.ccProgram = QStringLiteral("bin/armclang.exe");
    ac6.toolchainDirVar = QStringLiteral("MCU_AC6_DIR");   // T5.3：开箱即用注入
    const QString withAc6 = ProjectRenderer::presetsSource(
        QStringLiteral("p"), req, QStringLiteral("cortex-m3"), profile.processor(), true, true,
        QStringLiteral("p"), ac6);
    QVERIFY(withAc6.contains(QStringLiteral("\"MCU_DIALECT\": \"ARM Compiler 6 (armclang)\"")));
    QVERIFY(withAc6.contains(QStringLiteral("\"MCU_C_FLAGS\": \"--target=arm-arm-none-eabi -mcpu=cortex-m3\"")));
    QVERIFY(withAc6.contains(QStringLiteral("\"MCU_SYSTEM_PROCESSOR\": \"cortex-m3\"")));
    QVERIFY(withAc6.contains(QStringLiteral("\"MCU_CC_PROGRAM\": \"bin/armclang.exe\"")));
    // T5.3：工具链目录变量随 preset 注入，值取 --gcc（req.gccDir），AC6 工程开箱即用。
    QVERIFY(withAc6.contains(QStringLiteral("\"MCU_AC6_DIR\": \"C:/gcc\"")));
    QVERIFY(withAc6.contains(QStringLiteral("\"MCU_CPU\"")));  // 既有字段保留
    const QJsonDocument doc = QJsonDocument::fromJson(withAc6.toUtf8());
    QVERIFY2(doc.isObject(), "方言 preset 不是合法 JSON");
}

void TestRenderer::presetsOmitNinjaWhenNotGiven()
{
    // 早先这里写死过 D:/Qt/Tools/Ninja/ninja.exe，换台机器就崩（D27）
    GenerationRequest req;
    req.gccDir = QStringLiteral("C:/gcc");
    const Domain::CM3F1Profile profile;
    QVERIFY(!ProjectRenderer::presetsSource(QStringLiteral("p"), req, QStringLiteral("cortex-m3"),
                                            profile.processor(), true, true,
                                            QStringLiteral("p"))
                 .contains(QStringLiteral("CMAKE_MAKE_PROGRAM")));

    req.ninjaPath = QStringLiteral("D:/Qt/Tools/Ninja/ninja.exe");
    QVERIFY(ProjectRenderer::presetsSource(QStringLiteral("p"), req, QStringLiteral("cortex-m3"),
                                           profile.processor(), true, true,
                                           QStringLiteral("p"))
                .contains(QStringLiteral("CMAKE_MAKE_PROGRAM")));
}

// v2.126（M4-4）：release-size 变体（-Os + nano.specs）随 newlib-nano 探测结果出没——
// 探测说支持才有这个 preset（强制给只会链接失败），且 MCU_OPT_LEVEL 固定 -Os
// 不随 optLevelRelease 调档漂移。
void TestRenderer::presetsReleaseSizeFollowsNanoProbe()
{
    GenerationRequest req;
    req.gccDir = QStringLiteral("C:/gcc");
    req.optLevelRelease = QStringLiteral("-O2");   // 用户把 release 调成速度档
    const Domain::CM3F1Profile profile;

    const QString withNano = ProjectRenderer::presetsSource(
        QStringLiteral("p"), req, QStringLiteral("cortex-m3"), profile.processor(), true, true,
        QStringLiteral("p"));
    QVERIFY(withNano.contains(QStringLiteral("\"name\": \"release-size\"")));
    QVERIFY(withNano.contains(QStringLiteral("\"displayName\": \"p (Release (Size))\"")));
    QVERIFY(withNano.contains(QStringLiteral("\"binaryDir\": \"${sourceDir}/build/release-size\"")));
    QVERIFY(withNano.contains(
        QStringLiteral("{ \"name\": \"release-size\", \"configurePreset\": \"release-size\" }")));
    // 尺寸变体的优化档固定 -Os，release preset 仍用用户调的档——两者不串
    QVERIFY(withNano.contains(QStringLiteral("\"MCU_OPT_LEVEL\": \"-Os\"")));
    QVERIFY(withNano.contains(QStringLiteral("\"MCU_OPT_LEVEL\": \"-O2\"")));
    const QJsonDocument doc1 = QJsonDocument::fromJson(withNano.toUtf8());
    QVERIFY2(doc1.isObject(), "带 release-size 的 CMakePresets.json 不是合法 JSON");

    const QString noNano = ProjectRenderer::presetsSource(
        QStringLiteral("p"), req, QStringLiteral("cortex-m3"), profile.processor(), false, true,
        QStringLiteral("p"));
    QVERIFY(!noNano.contains(QStringLiteral("release-size")));
    const QJsonDocument doc2 = QJsonDocument::fromJson(noNano.toUtf8());
    QVERIFY2(doc2.isObject(), "不带 release-size 的 CMakePresets.json 不是合法 JSON");
}

void TestRenderer::readmeSizeVariantFollowsPreset()
{
    const QString with = ProjectRenderer::readmeSource(
        QStringLiteral("p"), QStringLiteral("STM32F103ZE"), QStringLiteral("Keil.STM32F1xx_DFP@2.4.0"),
        QStringLiteral("Cube HAL"), 3, false, false, true);
    QVERIFY(with.contains(QStringLiteral("cmake --preset release-size")));
    QVERIFY(with.contains(QStringLiteral("build/release-size/")));

    const QString without = ProjectRenderer::readmeSource(
        QStringLiteral("p"), QStringLiteral("STM32F103ZE"), QStringLiteral("Keil.STM32F1xx_DFP@2.4.0"),
        QStringLiteral("Cube HAL"), 3, false, false, false);
    QVERIFY(!without.contains(QStringLiteral("release-size")));
}

void TestRenderer::mainSkipsLedWhenPortEmpty()
{
    GenerationRequest req;
    req.ledPort = QStringLiteral("A");
    req.ledPin = 5;
    const Domain::CM3F1Profile profile;
    const QString withLed = ProjectRenderer::mainSource(
        profile, QStringLiteral("stm32f10x.h"), QStringLiteral("STM32F103ZE"), req);
    QVERIFY(withLed.contains(QStringLiteral("GPIOA")));

    QVERIFY(withLed.contains(QStringLiteral("static void led_init(void)")));

    // 板子上没有 LED 时不该凭空生成点灯代码。注意不能只断言 "led" 子串 ——
    // 注释里也会提到 LED，那种断言过不了也证明不了什么。
    req.ledPort.clear();
    const QString withoutLed = ProjectRenderer::mainSource(
        profile, QStringLiteral("stm32f10x.h"), QStringLiteral("STM32F103ZE"), req);
    QVERIFY(!withoutLed.contains(QStringLiteral("GPIOA")));
    QVERIFY(!withoutLed.contains(QStringLiteral("static void led_init(void)")));
    QVERIFY(!withoutLed.contains(QStringLiteral("#define LED_PORT")));
}

void TestRenderer::systemClockCarriesHse()
{
    const Domain::CM3F1Profile profile;
    const QString txt = profile.systemClockSource(QStringLiteral("stm32f10x.h"), 8000000u, QString());
    QVERIFY(txt.contains(QStringLiteral("#define MCU_HSE_HZ 8000000u")));
    QVERIFY(txt.contains(QStringLiteral("#include \"stm32f10x.h\"")));

    const QString other = profile.systemClockSource(QStringLiteral("stm32f10x.h"), 12000000u, QString());
    QVERIFY(other.contains(QStringLiteral("#define MCU_HSE_HZ 12000000u")));
}

void TestRenderer::readmeCountsInterrupts()
{
    const QString txt = ProjectRenderer::readmeSource(QStringLiteral("p"), QStringLiteral("STM32F103ZE"),
                                                      QStringLiteral("Keil.STM32F1xx_DFP@2.4.0"),
                                                      QStringLiteral("Cube HAL"), 60, false);
    QVERIFY(txt.contains(QStringLiteral("60 个外设中断")));
    QVERIFY(txt.contains(QStringLiteral("Keil.STM32F1xx_DFP@2.4.0")));
    QVERIFY(txt.contains(QStringLiteral("Cube HAL 模板")));
    // v2.46-D：reg 模板的 README 要说明「LED 直写寄存器是设计使然」，库模板不出现这段
    const QString regTxt = ProjectRenderer::readmeSource(QStringLiteral("p"), QStringLiteral("STM32F103ZE"),
                                                         QStringLiteral("Keil.STM32F1xx_DFP@2.4.0"),
                                                         QStringLiteral("寄存器（REG）"), 60, true);
    QVERIFY(regTxt.contains(QStringLiteral("设计使然")));
    QVERIFY(!txt.contains(QStringLiteral("设计使然")));
}

// 审核问题 10：外部字符串进 C 字符串字面量必须转义——引号/反斜杠改变语义，
// 控制字符用三位八进制（\x 会把后面的十六进制字符吃进同一个转义）。
void TestRenderer::cStringEscapesQuotesAndControlChars()
{
    QCOMPARE(ProjectRenderer::cStringLiteral(QStringLiteral("STM32F103ZE")),
             QStringLiteral("STM32F103ZE"));
    QCOMPARE(ProjectRenderer::cStringLiteral(QStringLiteral("a\"b")),
             QStringLiteral("a\\\"b"));
    QCOMPARE(ProjectRenderer::cStringLiteral(QStringLiteral("a\\b")),
             QStringLiteral("a\\\\b"));
    QCOMPARE(ProjectRenderer::cStringLiteral(QStringLiteral("a\nb")),
             QStringLiteral("a\\nb"));
    QCOMPARE(ProjectRenderer::cStringLiteral(QStringLiteral("a\tb")),
             QStringLiteral("a\\tb"));
    QCOMPARE(ProjectRenderer::cStringLiteral(QString(QChar(0x1B))),
             QStringLiteral("\\033"));
    QCOMPARE(ProjectRenderer::cStringLiteral(QString(QChar(0x7F))),
             QStringLiteral("\\177"));
    // \033 后跟字母不能被吞：三位八进制保证下一位原样
    QCOMPARE(ProjectRenderer::cStringLiteral(QString(QChar(0x1B)) + QLatin1Char('a')),
             QStringLiteral("\\033a"));
}

void TestRenderer::jsonEscapeKeepsPresetsValid()
{
    QCOMPARE(ProjectRenderer::jsonEscape(QStringLiteral("a\"b")),
             QStringLiteral("a\\\"b"));
    QCOMPARE(ProjectRenderer::jsonEscape(QStringLiteral("a\\b")),
             QStringLiteral("a\\\\b"));
    QCOMPARE(ProjectRenderer::jsonEscape(QStringLiteral("a\nb\tc")),
             QStringLiteral("a\\nb\\tc"));
    QCOMPARE(ProjectRenderer::jsonEscape(QString(QChar(0x01))),
             QStringLiteral("\\u0001"));
    QCOMPARE(ProjectRenderer::jsonEscape(QStringLiteral("plain")),
             QStringLiteral("plain"));
}

// 审核问题 10：preset 是严格 JSON，用户输入（工程名、路径、cStd、优化档）先转义再拼。
void TestRenderer::presetsEscapeUserStrings()
{
    GenerationRequest req;
    req.gccDir = QStringLiteral("C:/my gcc");      // 带空格的路径照样合法
    req.cStd = QStringLiteral("c11");
    req.optLevelDebug = QStringLiteral("-Og");
    const Domain::CM3F1Profile profile;
    const QString presets = ProjectRenderer::presetsSource(
        QStringLiteral("we\"ird"), req, QStringLiteral("cortex-m3"), profile.processor(), true,
        true, QStringLiteral("we\"ird.ld"));
    QVERIFY(presets.contains(QStringLiteral("\"displayName\": \"we\\\"ird (Debug)\"")));
    QVERIFY(presets.contains(QStringLiteral("\"displayName\": \"we\\\"ird (Release)\"")));
    QVERIFY(presets.contains(QStringLiteral("\"MCU_GCC_DIR\": \"C:/my gcc\"")));
    QVERIFY(presets.contains(QStringLiteral("\"MCU_LD_SCRIPT\": \"${sourceDir}/ld/we\\\"ird.ld\"")));
    // 上面转义后的 JSON 必须还能被解析回原值
    const QJsonDocument doc = QJsonDocument::fromJson(presets.toUtf8());
    QVERIFY2(doc.isObject(), "presetsSource 的输出不是合法 JSON");
    QCOMPARE(doc.object().value(QStringLiteral("configurePresets")).toArray().at(0)
                 .toObject().value(QStringLiteral("displayName")).toString(),
             QStringLiteral("we\"ird (Debug)"));
}

void TestRenderer::mainPrintfKeepsDeviceOutOfFormatString()
{
    GenerationRequest req;
    req.ledPort = QStringLiteral("-");
    const Domain::CM3F1Profile profile;
    const QString mainC = ProjectRenderer::mainSource(
        profile, QStringLiteral("stm32f10x.h"), QStringLiteral("We%rd\"X"), req);
    // 器件名不得进格式串；作 %s 的实参要转义
    QVERIFY(mainC.contains(QStringLiteral("printf(\"\\r\\n[mcupack] %s ready, core %lu Hz\\r\\n\", "
                                         "\"We%rd\\\"X\", (unsigned long)SystemCoreClock);")));
}

// 审核问题 7：BRR 必须按 APB 时钟域算 —— USART1 在 APB2（=主频）；
// USART2/3 在 APB1，时钟在运行期读 CFGR 的 PPRE1 位域（时钟降级后 CFGR 仍保留 ÷2）。
void TestRenderer::uartBrrUsesTheRightClockDomain()
{
    const Domain::CM3F1Profile profile;
    QStringList warnings;
    const QString uart1 = ProjectRenderer::syscallsSource(
        profile, QStringLiteral("stm32f10x.h"), QStringLiteral("USART1"), &warnings);
    QVERIFY(uart1.contains(QStringLiteral("USART1->BRR = (SystemCoreClock + baud / 2u) / baud;")));
    QVERIFY(!uart1.contains(QStringLiteral("ppre1")));
    QVERIFY(warnings.isEmpty());

    const QString uart2 = ProjectRenderer::syscallsSource(
        profile, QStringLiteral("stm32f10x.h"), QStringLiteral("USART2"), &warnings);
    QVERIFY(uart2.contains(QStringLiteral("RCC->APB1ENR |= RCC_APB1ENR_USART2EN;")));
    QVERIFY(uart2.contains(QStringLiteral("const uint32_t ppre1 = (RCC->CFGR >> 8) & 0x7u;")));
    QVERIFY(uart2.contains(QStringLiteral("if (ppre1 >= 0x4u)")));
    QVERIFY(uart2.contains(QStringLiteral("pclk >>= (ppre1 - 0x3u);")));
    QVERIFY(uart2.contains(QStringLiteral("USART2->BRR = (pclk + baud / 2u) / baud;")));
    QVERIFY(!uart2.contains(QStringLiteral("USART2->BRR = (SystemCoreClock")));
    QVERIFY(warnings.isEmpty());

    const QString uart3 = ProjectRenderer::syscallsSource(
        profile, QStringLiteral("stm32f10x.h"), QStringLiteral("USART3"), nullptr);
    QVERIFY(uart3.contains(QStringLiteral("USART3->BRR = (pclk + baud / 2u) / baud;")));

    // 不支持的串口：告警并回退 USART1，不悄悄生成错的东西
    warnings.clear();
    const QString bad = ProjectRenderer::syscallsSource(
        profile, QStringLiteral("stm32f10x.h"), QStringLiteral("UART4"), &warnings);
    QVERIFY(!warnings.isEmpty());
    QVERIFY(bad.contains(QStringLiteral("USART1->BRR = (SystemCoreClock + baud / 2u) / baud;")));

    const QString off = ProjectRenderer::syscallsSource(
        profile, QStringLiteral("stm32f10x.h"), QStringLiteral("-"), nullptr);
    QVERIFY(!off.contains(QStringLiteral("BRR")));
    QVERIFY(off.contains(QStringLiteral("(void)baud;")));
}

// D14/D19：main.c 注释里的串口必须与 syscalls.c 的实际方案一致（大小写不敏感
// 匹配档案方案、匹配不上回退第一个）；档案无串口方案且用户明确请求时，
// printf 关闭要留 warning，main 注释如实说"已关闭"而不是谎称会打印。
void TestRenderer::mainCommentUartMatchesSyscallsPlan()
{
    const Domain::CM3F1Profile profile;
    GenerationRequest req;
    req.ledPort = QStringLiteral("-");

    // D14：小写请求 → 注释显示档案方案名 USART2（与 syscalls 实际一致）
    req.printfUart = QStringLiteral("usart2");
    const QString mainLc = ProjectRenderer::mainSource(
        profile, QStringLiteral("stm32f10x.h"), QStringLiteral("STM32F103ZE"), req);
    QVERIFY(mainLc.contains(QStringLiteral("USART2 115200")));
    QVERIFY(!mainLc.contains(QStringLiteral("usart2")));

    // D14：档案不支持的请求 → 注释回退 USART1（与 syscalls 的回退一致）
    req.printfUart = QStringLiteral("UART4");
    const QString mainBad = ProjectRenderer::mainSource(
        profile, QStringLiteral("stm32f10x.h"), QStringLiteral("STM32F103ZE"), req);
    QVERIFY(mainBad.contains(QStringLiteral("USART1 115200")));

    // D19：档案无串口方案 + 明确请求 → syscalls 留 warning，main 注释说"已关闭"
    class EmptyUartProfile : public Domain::CM3F1Profile
    {
    public:
        QVector<Domain::UartPlan> uartPlans() const override { return {}; }
    };
    EmptyUartProfile empty;
    req.printfUart = QStringLiteral("USART1");
    QStringList warnings;
    const QString sys = ProjectRenderer::syscallsSource(
        empty, QStringLiteral("stm32f10x.h"), QStringLiteral("USART1"), &warnings);
    QVERIFY(sys.contains(QStringLiteral("printf 输出已关闭")));
    QVERIFY2(!warnings.isEmpty(), "D19：档案无方案且明确请求串口时必须留 warning");
    const QString mainOff = ProjectRenderer::mainSource(
        empty, QStringLiteral("stm32f10x.h"), QStringLiteral("STM32F103ZE"), req);
    QVERIFY(mainOff.contains(QStringLiteral("printf 输出已关闭")));
}

// 分区布局：partitions.h 的宏必须与 ld 的 MEMORY 区、__<NAME>_* 符号一一对应，
// 启动镜像额外给 ACTIVE 宏（应用程序用它判断自己落在哪个分区）。
void TestRenderer::partitionsHeaderEmitsRegionMacros()
{
    Domain::PartitionLayout layout;
    layout.partitions = {{QStringLiteral("boot"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u},
                         {QStringLiteral("app"), Domain::PartitionKind::App, 0x08004000u, 0x78000u},
                         {QStringLiteral("param"), Domain::PartitionKind::Param, 0x0807C000u, 0x4000u}};
    layout.activeImage = QStringLiteral("app");

    const QString h = ProjectRenderer::partitionsHeader(layout);
    QVERIFY(h.contains(QStringLiteral("#define MCUPACK_REGION_BOOT_BASE 0x08000000u")));
    QVERIFY(h.contains(QStringLiteral("#define MCUPACK_REGION_BOOT_SIZE 0x00004000u")));
    QVERIFY(h.contains(QStringLiteral("#define MCUPACK_REGION_APP_BASE 0x08004000u")));
    QVERIFY(h.contains(QStringLiteral("#define MCUPACK_REGION_APP_SIZE 0x00078000u")));
    QVERIFY(h.contains(QStringLiteral("#define MCUPACK_REGION_PARAM_BASE 0x0807C000u")));
    QVERIFY(h.contains(QStringLiteral("#define MCUPACK_REGION_PARAM_SIZE 0x00004000u")));
    QVERIFY(h.contains(QStringLiteral("#define MCUPACK_ACTIVE_IMAGE_APP 1")));
    QVERIFY(!h.contains(QStringLiteral("MCUPACK_ACTIVE_IMAGE_BOOT")));
    QVERIFY(!h.contains(QStringLiteral("MCUPACK_ACTIVE_IMAGE_PARAM")));
    // include 守卫 + 可独立编译的形状
    QVERIFY(h.contains(QStringLiteral("#ifndef MCUPACK_PARTITIONS_H")));
    QVERIFY(h.contains(QStringLiteral("#endif /* MCUPACK_PARTITIONS_H */")));

    // 生成文本一律 CRLF：每个 LF 都必须是 CRLF 的一部分
    QCOMPARE(h.count(QLatin1Char('\n')), h.count(QStringLiteral("\r\n")));
}

// ---- P0-4：SPL / LL / HAL 三套模板的 main.c 渲染 ----
// 断言"各家库的 API 真的落进去了"：初始化用库函数/结构体，而不是寄存器直写；
// 库常量必须从档案的 UartPlan 位名正确翻译（RCC_APB2ENR_USART1EN → 各家命名）。
void TestRenderer::splMainUsesSplApis()
{
    GenerationRequest req;
    req.ledPort = QStringLiteral("E");
    req.ledPin = 5;
    req.ledActiveLow = true;
    const Domain::CM3F1Profile profile;
    const QString mainC = ProjectRenderer::splMainSource(
        profile, QStringLiteral("stm32f10x.h"), QStringLiteral("STM32F103ZE"), req,
        familyTraitsFor(QStringLiteral("f1")));
    QVERIFY(mainC.contains(QStringLiteral("RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1, ENABLE);")));
    QVERIFY(mainC.contains(QStringLiteral("USART_Init(USART1, &uart);")));
    QVERIFY(mainC.contains(QStringLiteral("GPIO_Mode_Out_PP")));
    QVERIFY(mainC.contains(QStringLiteral("#define LED_PIN   GPIO_Pin_5")));
    QVERIFY(mainC.contains(QStringLiteral("GPIO_WriteBit(LED_PORT, LED_PIN, LED_OFF);")));
    // 时钟树/printf 通道与 REG 模板共享：main 只管调档案出的 SystemClock_Config
    QVERIFY(mainC.contains(QStringLiteral("SystemClock_Config();")));
    QVERIFY(!mainC.contains(QStringLiteral("GPIOA->ODR")));
}

void TestRenderer::v2196WhxyNsingSplMain()
{
    GenerationRequest req;
    req.ledPort = QStringLiteral("C");
    req.ledPin = 13;
    req.printfUart = QStringLiteral("UART2");
    const Domain::CM0Cw32f030Profile cw;
    const FamilyTraits cwf = familyTraitsFor(QStringLiteral("CW32F030C8"));
    QVERIFY(cwf.supportsSpl);
    const QString cwMain = ProjectRenderer::splMainSource(
        cw, QStringLiteral("cw32f030.h"), QStringLiteral("CW32F030C8"), req, cwf);
    QVERIFY(cwMain.contains(QStringLiteral("USART_Init(CW_UART2, &uart);")));
    QVERIFY(cwMain.contains(QStringLiteral("PA02_AFx_UART2TXD();")));
    QVERIFY(cwMain.contains(QStringLiteral("GPIO_Init(CW_GPIOA, &gpio);")));
    QVERIFY(cwMain.contains(QStringLiteral("void assert_failed(uint8_t *file, uint32_t line)")));
    const QString cwConf = ProjectRenderer::splConfSource({}, cwf);
    QVERIFY(cwConf.contains(QStringLiteral("#include \"base_types.h\"")));
    QVERIFY(cwConf.contains(QStringLiteral("#include \"cw32f030_uart.h\"")));
    QVERIFY(!cwConf.contains(QStringLiteral("#define assert_param(expr)")));

    GenerationRequest nreq;
    nreq.ledPort = QStringLiteral("A");
    nreq.ledPin = 8;
    nreq.printfUart = QStringLiteral("USART2");
    const Domain::CM4N32g430Profile n32;
    const FamilyTraits nf = familyTraitsFor(QStringLiteral("N32G430C8L7"));
    QVERIFY(nf.supportsSpl);
    const QString nMain = ProjectRenderer::splMainSource(
        n32, QStringLiteral("n32g430.h"), QStringLiteral("N32G430C8L7"), nreq, nf);
    QVERIFY(nMain.contains(QStringLiteral("RCC_APB1_Peripheral_Clock_Enable(RCC_APB1_PERIPH_USART2);")));
    QVERIFY(nMain.contains(QStringLiteral("gpio.GPIO_Alternate = GPIO_AF5_USART2;")));
    QVERIFY(nMain.contains(QStringLiteral("USART_Initializes(USART2, &uart);")));
    QVERIFY(nMain.contains(QStringLiteral("GPIO_Pin_Toggle(LED_PORT, LED_PIN);")));
    const QString nConf = ProjectRenderer::splConfSource({}, nf);
    QVERIFY(nConf.contains(QStringLiteral("#include \"n32g430_usart.h\"")));
    QVERIFY(nConf.contains(QStringLiteral("#define assert_param(expr)")));
}

void TestRenderer::llMainUsesLlApis()
{
    GenerationRequest req;
    req.ledPort = QStringLiteral("E");
    req.ledPin = 5;
    const Domain::CM3F1Profile profile;
    const QString mainC = ProjectRenderer::llMainSource(
        profile, QStringLiteral("stm32f1xx.h"), QStringLiteral("STM32F103ZE"), req);
    // USART1 在 APB2：PCLK2；换成 USART2 必须落到 APB1/PCLK1（审核问题 7 的 LL 版）
    QVERIFY(mainC.contains(QStringLiteral("LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_USART1);")));
    QVERIFY(mainC.contains(QStringLiteral("LL_USART_SetBaudRate(USART1, clocks.PCLK2_Frequency, 115200u);")));
    QVERIFY(mainC.contains(QStringLiteral("LL_GPIO_MODE_ALTERNATE")));
    QVERIFY(mainC.contains(QStringLiteral("#define LED_PIN   LL_GPIO_PIN_5")));

    GenerationRequest req2;
    req2.ledPort = QStringLiteral("-");
    req2.printfUart = QStringLiteral("USART2");
    const QString uart2 = ProjectRenderer::llMainSource(
        profile, QStringLiteral("stm32f1xx.h"), QStringLiteral("STM32F103ZE"), req2);
    QVERIFY(uart2.contains(QStringLiteral("LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_USART2);")));
    QVERIFY(uart2.contains(QStringLiteral("LL_USART_SetBaudRate(USART2, clocks.PCLK1_Frequency, 115200u);")));
}

void TestRenderer::halMainDefinesSysTickHandler()
{
    GenerationRequest req;
    req.ledPort = QStringLiteral("E");
    req.ledPin = 5;
    req.ledActiveLow = true;
    const Domain::CM3F1Profile profile;
    const QString mainC = ProjectRenderer::halMainSource(
        profile, QStringLiteral("stm32f1xx.h"), QStringLiteral("STM32F103ZE"), req);
    // HAL_Init 开了 SysTick 中断：不接 HAL_IncTick 的话 HAL_Delay 卡死（§9 HAL 模板备注）
    QVERIFY(mainC.contains(QStringLiteral("void SysTick_Handler(void);")));  // IAR --require_prototypes
    QVERIFY(mainC.contains(QStringLiteral("void SysTick_Handler(void)\r\n{")));
    QVERIFY(mainC.contains(QStringLiteral("HAL_IncTick();")));
    QVERIFY(mainC.contains(QStringLiteral("__HAL_RCC_USART1_CLK_ENABLE();")));
    QVERIFY(mainC.contains(QStringLiteral("HAL_UART_Init(&huart) != HAL_OK")));
    QVERIFY(mainC.contains(QStringLiteral("for (;;) {}")));   // 初始化失败不静默
    QVERIFY(mainC.contains(QStringLiteral("GPIO_MODE_OUTPUT_PP")));
    QVERIFY(mainC.contains(QStringLiteral("#define LED_ON    GPIO_PIN_RESET")));
    QVERIFY(mainC.contains(QStringLiteral("HAL_Delay(200u);")));
}

// LVGL 桩驱动接线（四套模板）：REG 之外，SPL/LL/HAL 也必须把 lvgl_port_init
// 落进 main，否则 --gc-sections 把 LVGL 全裁掉——工程能编但集成是死的。
// 声明统一放 extern "C" 块：C++ 工程生成时才能链到 C 侧 lvgl_port.c。
void TestRenderer::lvglWiringAcrossTemplates()
{
    const Domain::CM3F1Profile f1;
    const Domain::CM0Cw32f030Profile cw;
    const Domain::CM4N32g430Profile n32;

    GenerationRequest on;
    on.lvglEnabled = true;
    on.ledPort = QStringLiteral("E");
    on.ledPin = 5;
    GenerationRequest off = on;
    off.lvglEnabled = false;

    const auto assertWired = [](const QString &mainC) {
        const int decl = mainC.indexOf(QStringLiteral("extern void lvgl_port_init(void);"));
        const int call = mainC.indexOf(QStringLiteral("    lvgl_port_init();"));
        QVERIFY(decl > 0);
        QVERIFY(call > decl);
        // 调用必须早于 USER CODE 初始化区：用户区里可以放心调 lv_*。
        const int userInit = mainC.indexOf(QStringLiteral("UserInit"));
        if (userInit > 0)
            QVERIFY(call < userInit);
    };
    const auto assertOff = [](const QString &mainC) {
        QVERIFY(!mainC.contains(QStringLiteral("lvgl_port_init")));
    };

    assertWired(ProjectRenderer::mainSource(f1, QStringLiteral("stm32f10x.h"),
                                            QStringLiteral("STM32F103ZE"), on));
    assertWired(ProjectRenderer::splMainSource(f1, QStringLiteral("stm32f10x.h"),
                                               QStringLiteral("STM32F103ZE"), on,
                                               familyTraitsFor(QStringLiteral("f1"))));
    assertWired(ProjectRenderer::llMainSource(f1, QStringLiteral("stm32f1xx.h"),
                                              QStringLiteral("STM32F103ZE"), on));
    assertWired(ProjectRenderer::halMainSource(f1, QStringLiteral("stm32f1xx.h"),
                                               QStringLiteral("STM32F103ZE"), on));
    // v2.196 的 SPL 两家族走独立 TU 的 splTail：共用 helper 不能漏掉它们。
    assertWired(ProjectRenderer::splMainSource(cw, QStringLiteral("cw32f030.h"),
                                               QStringLiteral("CW32F030C8"), on,
                                               familyTraitsFor(QStringLiteral("CW32F030C8"))));
    assertWired(ProjectRenderer::splMainSource(n32, QStringLiteral("n32g430.h"),
                                               QStringLiteral("N32G430C8L7"), on,
                                               familyTraitsFor(QStringLiteral("N32G430C8L7"))));

    // 默认关闭：四套模板都不多写一个字（老工程零回归）。
    assertOff(ProjectRenderer::mainSource(f1, QStringLiteral("stm32f10x.h"),
                                          QStringLiteral("STM32F103ZE"), off));
    assertOff(ProjectRenderer::splMainSource(f1, QStringLiteral("stm32f10x.h"),
                                             QStringLiteral("STM32F103ZE"), off,
                                             familyTraitsFor(QStringLiteral("f1"))));
    assertOff(ProjectRenderer::llMainSource(f1, QStringLiteral("stm32f1xx.h"),
                                            QStringLiteral("STM32F103ZE"), off));
    assertOff(ProjectRenderer::halMainSource(f1, QStringLiteral("stm32f1xx.h"),
                                             QStringLiteral("STM32F103ZE"), off));

    // C++ 工程：声明必须落在 extern "C" 块内（块尾 #endif 紧随其后）。
    GenerationRequest cpp = on;
    cpp.cpp = true;
    const QString cppMain = ProjectRenderer::splMainSource(
        f1, QStringLiteral("stm32f10x.h"), QStringLiteral("STM32F103ZE"), cpp,
        familyTraitsFor(QStringLiteral("f1")));
    const int declCpp = cppMain.indexOf(QStringLiteral("extern void lvgl_port_init(void);"));
    const int blockBegin = cppMain.indexOf(QStringLiteral("#ifdef __cplusplus"));
    const int blockEnd = cppMain.indexOf(QStringLiteral("#ifdef __cplusplus"), blockBegin + 1);
    QVERIFY(declCpp > blockBegin);
    QVERIFY(declCpp < blockEnd);   // 位于 extern "C" 块内（块尾的 #ifdef 之前）
}

// 闪烁修复（v2.45）：delay 值必须随主频走（SystemCoreClock/32 ≈ 250 ms 半周期），
// 不能回到旧的 200000 固定值——72 MHz 下只有 ~20 ms，25 Hz 翻转肉眼看是常亮。
void TestRenderer::regMainDelayFollowsCoreClock()
{
    GenerationRequest req;
    req.ledPort = QStringLiteral("E");
    req.ledPin = 5;
    req.ledActiveLow = true;
    const Domain::CM3F1Profile profile;
    const QString mainC = ProjectRenderer::mainSource(
        profile, QStringLiteral("stm32f10x.h"), QStringLiteral("STM32F103ZE"), req);
    QVERIFY(mainC.contains(QStringLiteral("delay(SystemCoreClock / 32u);")));
    QVERIFY(!mainC.contains(QStringLiteral("delay(200000u);")));
}

// conf 模板裁剪：只留本模板用的 7 个模块，注释态的模块也不许被误开
void TestRenderer::halConfTrimsModuleSwitches()
{
    const QString conf = ProjectRenderer::halConfSource(QStringLiteral(
        "#define HAL_MODULE_ENABLED\n"
        "#define HAL_ADC_MODULE_ENABLED\n"
        "/* #define HAL_GPIO_MODULE_ENABLED */\n"
        "#define HAL_UART_MODULE_ENABLED\n"));
    QVERIFY(conf.contains(QStringLiteral("#define HAL_MODULE_ENABLED")));
    QVERIFY(conf.contains(QStringLiteral("/* #define HAL_ADC_MODULE_ENABLED */")));
    QVERIFY(conf.contains(QStringLiteral("#define HAL_GPIO_MODULE_ENABLED")));
    QVERIFY(conf.contains(QStringLiteral("#define HAL_UART_MODULE_ENABLED")));
    // 注释态那行包含 "#define HAL_ADC_MODULE_ENABLED" 子串，所以要带行首断言
    QVERIFY(!conf.contains(QStringLiteral("\n#define HAL_ADC_MODULE_ENABLED")));

    // D55：被裁掉的模块行必须带回原行尾注释（Cube 模板里的外设说明）
    const QString withTail = ProjectRenderer::halConfSource(QStringLiteral(
        "#define HAL_ADC_MODULE_ENABLED  /* ADC 外设，仅演示 */\n"));
    QVERIFY(withTail.contains(
        QStringLiteral("/* #define HAL_ADC_MODULE_ENABLED */  /* ADC 外设，仅演示 */")));

    // 本就是注释态的行：行尾注释同样不能丢
    const QString alreadyCommented = ProjectRenderer::halConfSource(QStringLiteral(
        "/* #define HAL_I2C_MODULE_ENABLED */  /* I2C 关闭说明 */\n"));
    QVERIFY(alreadyCommented.contains(
        QStringLiteral("/* #define HAL_I2C_MODULE_ENABLED */  /* I2C 关闭说明 */")));
}

// v2.61 ⑥：tick 带槽名——槽名由 CMakeLists 的 MCUPACK_SLOT_NAME 编译定义注入
void TestRenderer::cmakeCarriesSlotDefine()
{
    // 单 target 分区工程：启动镜像槽名进编译定义（带引号宏的 CMake 惯用法）
    const QString single = ProjectRenderer::cmakeListsSource(
        QStringLiteral("p"), {}, {}, {}, QStringLiteral("OTA_A"));
    QVERIFY(single.contains(QStringLiteral("MCUPACK_SLOT_NAME=\\\"OTA_A\\\"")));
    // 非分区工程不带定义（main.c 的 #else 兜底接住）
    const QString plain = ProjectRenderer::cmakeListsSource(QStringLiteral("p"), {});
    QVERIFY(!plain.contains(QStringLiteral("MCUPACK_SLOT_NAME")));

    // 多 target：boot/app_a/app_b 各一条，各指各的分区真名（v2.66 泛化：specs 动态推导）
    Domain::PartitionLayout mtLayout;
    mtLayout.partitions = {
        { QStringLiteral("BOOT"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u },
        { QStringLiteral("OTA_A"), Domain::PartitionKind::App, 0x08004000u, 0x3C000u },
        { QStringLiteral("OTA_B"), Domain::PartitionKind::App, 0x08040000u, 0x3C000u },
    };
    const QString multi = ProjectRenderer::cmakeListsMultiTargetSource(
        QStringLiteral("p"), {}, {}, {}, {}, ProjectRenderer::multiTargetSpecs(mtLayout));
    QVERIFY(multi.contains(QStringLiteral(
        "target_compile_definitions(boot PRIVATE MCUPACK_SLOT_NAME=\\\"BOOT\\\")")));
    QVERIFY(multi.contains(QStringLiteral(
        "target_compile_definitions(app_a PRIVATE MCUPACK_SLOT_NAME=\\\"OTA_A\\\")")));
    QVERIFY(multi.contains(QStringLiteral(
        "target_compile_definitions(app_b PRIVATE MCUPACK_SLOT_NAME=\\\"OTA_B\\\")")));
    // app_a 的定义不能跑进 boot 段（每 target 私有，串了就是 app_a 打 boot 的名）
    QVERIFY(multi.indexOf(QStringLiteral("MCUPACK_SLOT_NAME=\\\"BOOT\\\""))
            < multi.indexOf(QStringLiteral("add_executable(app_a")));
}

void TestRenderer::mainTickGuardsSlotName()
{
    GenerationRequest req;
    req.ledPort = QStringLiteral("A");
    req.ledPin = 5;
    const Domain::CM3F1Profile profile;
    // reg 模板：#ifdef 槽名 + #else 兜底（host_sim 的 cl 直编不挂 define）
    const QString mainC = ProjectRenderer::mainSource(
        profile, QStringLiteral("stm32f10x.h"), QStringLiteral("STM32F103ZE"), req);
    QVERIFY(mainC.contains(QStringLiteral("#ifdef MCUPACK_SLOT_NAME")));
    QVERIFY(mainC.contains(QStringLiteral("printf(\"[\" MCUPACK_SLOT_NAME \"] tick\\r\\n\");")));
    QVERIFY(mainC.contains(QStringLiteral("#else")));
    QVERIFY(mainC.contains(QStringLiteral("printf(\"[mcupack] tick\\r\\n\");")));
    QVERIFY(mainC.contains(QStringLiteral("#endif")));
    // HAL 模板同口径（loopLines 公共段走 halLoopLines）
    const QString hal = ProjectRenderer::halMainSource(
        profile, QStringLiteral("stm32f10x.h"), QStringLiteral("STM32F103ZE"), req);
    QVERIFY(hal.contains(QStringLiteral("printf(\"[\" MCUPACK_SLOT_NAME \"] tick\\r\\n\");")));
}

// ---- M70-⑤：运行期表 v2——设备侧回滚 + App 侧 confirm/switch_to ----
// 三件生成物（partitions.h / partition_store.c / boot main.c）一次看全：
// 记录格式（attempts 字段 + CRC_LEN 40）、新 API 面、boot 决策链的计数与判死。
void TestRenderer::rtTemplatesCarryRollbackAndAppApis()
{
    Domain::PartitionLayout layout;
    layout.partitions = {{QStringLiteral("boot"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u},
                         {QStringLiteral("OTA_A"), Domain::PartitionKind::App, 0x08004000u, 0x3C000u},
                         {QStringLiteral("OTA_B"), Domain::PartitionKind::App, 0x08040000u, 0x3C000u},
                         {QStringLiteral("param"), Domain::PartitionKind::Param, 0x0807C000u, 0x4000u}};
    layout.activeImage = QStringLiteral("boot");

    // partitions.h：v2 记录 + 新 API 声明 + 计数上限
    const QString h = ProjectRenderer::partitionsHeader(layout);
    QVERIFY(h.contains(QStringLiteral("#define MCUPACK_RT_VERSION     2u")));
    QVERIFY(h.contains(QStringLiteral("uint32_t attempts;")));
    QVERIFY(h.contains(QStringLiteral("#define MCUPACK_RT_CRC_LEN 40u")));
    QVERIFY(h.contains(QStringLiteral("#define MCUPACK_RT_MAX_ATTEMPTS 3u")));
    QVERIFY(h.contains(QStringLiteral("int mcupack_rt_bump_attempts(void);")));
    QVERIFY(h.contains(QStringLiteral("int mcupack_rt_attempts_ge_limit(void);")));
    QVERIFY(h.contains(QStringLiteral("int mcupack_rt_confirm(void);")));
    QVERIFY(h.contains(QStringLiteral("int mcupack_rt_switch_to(const char *app_name);")));

    // partition_store.c：统一写路径 + PRIMASK 保存/恢复 + 三个新 API 实现
    const QString store = ProjectRenderer::partitionStoreSource();
    QVERIFY(store.contains(QStringLiteral("static int rt_write(const char *active_name, uint32_t attempts)")));
    QVERIFY(store.contains(QStringLiteral("rt_primask_get()")));
    QVERIFY(store.contains(QStringLiteral("cpsid i")));
    QVERIFY(store.contains(QStringLiteral("rec.attempts = attempts;")));
    QVERIFY(store.contains(QStringLiteral("return rt_write(active_name, 0u);")));
    QVERIFY(store.contains(QStringLiteral("return rt_write(rt.active, rt.attempts + 1u);")));
    QVERIFY(store.contains(QStringLiteral("#ifdef MCUPACK_SLOT_NAME")));
    QVERIFY(store.contains(QStringLiteral("rt.attempts >= MCUPACK_RT_MAX_ATTEMPTS ? 1 : 0")));
    // confirm 幂等：已确认（attempts=0）不写
    QVERIFY(store.contains(QStringLiteral("if (rt.attempts == 0u)")));
    // switch_to：名字必须命中分区表 APP
    QVERIFY(store.contains(QStringLiteral("int mcupack_rt_switch_to(const char *app_name)")));
    QVERIFY(store.contains(QStringLiteral("p->kind != MCUPACK_PARTITION_KIND_APP")));

    // boot main.c：未确认计数 + 判死回退（M70-⑤ 决策链）
    const QString boot = ProjectRenderer::bootMainSource(QStringLiteral("stm32f10x.h"), false);
    QVERIFY(boot.contains(QStringLiteral("mcupack_rt_attempts_ge_limit()")));
    QVERIFY(boot.contains(QStringLiteral("mcupack_rt_bump_attempts();")));
    QVERIFY(boot.contains(QStringLiteral("mcupack_rt_save(other->name)")));
    QVERIFY(boot.contains(QStringLiteral("p->kind != MCUPACK_PARTITION_KIND_APP || p == app")));
    // D16：boot_deinit 的时钟清零寄存器按家族条件化——F1 的 AHBENR vs
    // F4 的 AHB1/2/3ENR（F4 CMSIS 无 AHBENR，写死会生成即编不过）
    QVERIFY(boot.contains(QStringLiteral("RCC->AHBENR = 0u;")));
    QVERIFY(!boot.contains(QStringLiteral("RCC->AHB1ENR")));
    const QString bootF4 = ProjectRenderer::bootMainSource(
        QStringLiteral("stm32f4xx.h"), false, QStringLiteral("f4"));
    QVERIFY(bootF4.contains(QStringLiteral("RCC->AHB1ENR = 0u;")));
    QVERIFY(bootF4.contains(QStringLiteral("RCC->AHB2ENR = 0u;")));
    QVERIFY(bootF4.contains(QStringLiteral("RCC->AHB3ENR = 0u;")));
    QVERIFY(!bootF4.contains(QStringLiteral("RCC->AHBENR = 0u;")));
}

void TestRenderer::cmakeRejectsUserTokenInjection()
{
    // A10：白名单纯函数——合法 token 放行，注入载荷拒绝
    QVERIFY(ProjectRenderer::isSafeCMakeDefine(QStringLiteral("BOOTLOADER")));
    QVERIFY(ProjectRenderer::isSafeCMakeDefine(QStringLiteral("APP_VERSION=2")));
    QVERIFY(!ProjectRenderer::isSafeCMakeDefine(
        QStringLiteral("FOO);add_custom_command(TARGET p POST_BUILD COMMAND calc)#")));
    QVERIFY(!ProjectRenderer::isSafeCMakeDefine(QStringLiteral("FOO=\"x\"")));
    // D15：白名单必须 ASCII——Unicode 感知的 isLetterOrNumber 会让 CJK 当
    // letter 放行，错误推迟到构建期
    QVERIFY(!ProjectRenderer::isSafeCMakeDefine(QStringLiteral("启动加载")));
    QVERIFY(!ProjectRenderer::isSafeCMakeDefine(QStringLiteral("BOOT_启动=1")));
    QVERIFY(!ProjectRenderer::isSafeCMakeDefine(QStringLiteral("FOO=版本1")));
    QVERIFY(ProjectRenderer::isSafeCMakeDir(QStringLiteral("src/user")));
    QVERIFY(ProjectRenderer::isSafeCMakeDir(QStringLiteral("D:/libs/含 空格/include")));
    QVERIFY(!ProjectRenderer::isSafeCMakeDir(
        QStringLiteral("x\"); message(FATAL_ERROR injected) #")));
    QVERIFY(!ProjectRenderer::isSafeCMakeDir(QStringLiteral("a\nb")));
    // D3：pack 条目名 / vendor 文件名白名单——合法 ASCII 名放行，路径穿越 /
    // CMake 元字符 / CJK / 空与超长一律拒绝（这些名字会拼进 add_executable）
    QVERIFY(ProjectRenderer::isSafeVendorFileName(QStringLiteral("stm32f10x_adc.c")));
    QVERIFY(ProjectRenderer::isSafeVendorFileName(QStringLiteral("stm32f4xx-hal+drv.h")));
    QVERIFY(!ProjectRenderer::isSafeVendorFileName(QStringLiteral("../evil.c")));
    QVERIFY(!ProjectRenderer::isSafeVendorFileName(
        QStringLiteral("x.c);add_custom_command(TARGET p POST_BUILD COMMAND calc)#")));
    QVERIFY(!ProjectRenderer::isSafeVendorFileName(QStringLiteral("a/b.c")));
    QVERIFY(!ProjectRenderer::isSafeVendorFileName(QStringLiteral("a b.c")));
    QVERIFY(!ProjectRenderer::isSafeVendorFileName(QStringLiteral("..")));
    QVERIFY(!ProjectRenderer::isSafeVendorFileName(QStringLiteral("启动.c")));
    QVERIFY(!ProjectRenderer::isSafeVendorFileName(QString()));

    const QStringList evilDefines = {
        QStringLiteral("BOOTLOADER"),
        QStringLiteral("FOO);add_custom_command(TARGET p POST_BUILD COMMAND calc)#"),
    };
    const QStringList evilDirs = {
        QStringLiteral("src/user"),
        QStringLiteral("x\"); message(FATAL_ERROR injected) #"),
    };
    const QString single = ProjectRenderer::cmakeListsSource(
        QStringLiteral("p"), evilDefines, {}, evilDirs, {}, false,
        QStringLiteral("C:/tools/gcc with space"));
    QVERIFY(single.contains(QStringLiteral("BOOTLOADER")));
    QVERIFY(!single.contains(QStringLiteral("add_custom_command(TARGET p POST_BUILD COMMAND calc)")));
    QVERIFY(!single.contains(QStringLiteral("FATAL_ERROR injected")));
    QVERIFY(single.contains(QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/src/user")));
    // gccDir 带空格要加引号且能安全抵达 CMakeLists
    QVERIFY(single.contains(QStringLiteral("set(MCU_GCC_DIR \"C:/tools/gcc with space\"")));

    // 多 target 模板同样挡住（两套 CMakeLists 模板共用同一份事实）
    Domain::PartitionLayout mt;
    mt.partitions = {
        { QStringLiteral("BOOT"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u },
        { QStringLiteral("OTA_A"), Domain::PartitionKind::App, 0x08004000u, 0x3C000u },
    };
    const QString multi = ProjectRenderer::cmakeListsMultiTargetSource(
        QStringLiteral("p"), evilDefines, evilDirs, {}, {},
        ProjectRenderer::multiTargetSpecs(mt));
    QVERIFY(multi.contains(QStringLiteral("BOOTLOADER")));
    QVERIFY(!multi.contains(QStringLiteral("add_custom_command(TARGET p POST_BUILD COMMAND calc)")));
    QVERIFY(!multi.contains(QStringLiteral("FATAL_ERROR injected")));
}

void TestRenderer::flashDriverReportsErrors()
{
    const QString drv = ProjectRenderer::partitionFlashF1Source(QStringLiteral("stm32f10x.h"));

    // A12：页大小宏仍在（与 validator 的 flashPageSize 推导同源）
    QVERIFY(drv.contains(QStringLiteral("#define RT_PAGE_SIZE 2048u")));
    QVERIFY(drv.contains(QStringLiteral("#define RT_PAGE_SIZE 1024u")));
    // 错误位宏 + 等 BSY 后读 SR 并写 1 清标志
    QVERIFY(drv.contains(QStringLiteral("#define RT_FLASH_SR_PGERR")));
    QVERIFY(drv.contains(QStringLiteral("#define RT_FLASH_SR_WRPRTERR")));
    QVERIFY(drv.contains(QStringLiteral("static int rt_wait_done(void)")));
    QVERIFY(drv.contains(QStringLiteral(
        "RT_WR(FLASH->SR, SR, sr & (RT_FLASH_SR_PGERR | RT_FLASH_SR_WRPRTERR));")));
    // 擦/写两条路径都把失败向上返回，不再无条件 return 0
    QVERIFY(drv.contains(QStringLiteral("擦除失败不再假装成功")));
    QVERIFY(drv.contains(QStringLiteral("写保护/校验错不再假装成功")));
    // 擦除与编程各调用一次 rt_wait_done（函数定义签名带 void，不计入空括号）
    QCOMPARE(drv.count(QStringLiteral("rt_wait_done()")), 2);
}

void TestRenderer::startupCoreVectorLayouts()
{
    // v2.74：核心异常段按内核出（cpu 来自档案的 processor()）。M0+ 与 M3/M4 的
    // 保留槽位置不同——硬套 M3 布局会让外部中断向量整体错位 3 个槽
    //（离线真编译 + 参考工程 startup_air001_dev.s 双重核实）。
    const QVector<QString> externals{QStringLiteral("WWDG"), QStringLiteral("PVD")};

    // M0+：16 项核心布局（HardFault 与 SVC 之间 7 个保留、SVC 后 2 个），
    // 无 MemManage/BusFault/UsageFault/DebugMon
    const QString m0 = ProjectRenderer::startupSources(
        externals, QStringLiteral("AIR001Dev"), QStringLiteral("cortex-m0plus"));
    QVERIFY(!m0.contains(QStringLiteral("MemManage_Handler")));
    QVERIFY(!m0.contains(QStringLiteral("BusFault_Handler")));
    QVERIFY(!m0.contains(QStringLiteral("UsageFault_Handler")));
    QVERIFY(!m0.contains(QStringLiteral("DebugMon_Handler")));
    QVERIFY(m0.contains(QStringLiteral("NMI_Handler,")));
    QVERIFY(m0.contains(QStringLiteral("HardFault_Handler,")));
    // HardFault 后紧跟连续 7 个保留，再是 SVC（对齐 M0+ 硬件向量序号：SVC 在槽 11）
    QVERIFY(m0.contains(QStringLiteral(
        "    HardFault_Handler,\r\n"
        "    Default_Handler,              /* 保留 4..10（M0+ 无 MemManage/BusFault/UsageFault） */")));
    QVERIFY(m0.contains(QStringLiteral("    SVC_Handler,")));
    QVERIFY(m0.contains(QStringLiteral(
        "    PendSV_Handler,\r\n    SysTick_Handler,\r\n    WWDG_IRQHandler,")));
    QCOMPARE(m0.count(QStringLiteral("    Default_Handler,")), 9);   // 7+2 核心保留（此例外部无空洞）

    // M3/M4：原 16 项布局不动（回归锚）
    const QString m3 = ProjectRenderer::startupSources(
        externals, QStringLiteral("STM32F103ZE"), QStringLiteral("cortex-m3"));
    QVERIFY(m3.contains(QStringLiteral("MemManage_Handler,")));
    QVERIFY(m3.contains(QStringLiteral("UsageFault_Handler,")));
    QVERIFY(m3.contains(QStringLiteral("DebugMon_Handler,")));
    QVERIFY(m3.contains(QStringLiteral("    UsageFault_Handler,\r\n"
                                      "    Default_Handler,              /* 保留 */")));
    QCOMPARE(m3.count(QStringLiteral("    Default_Handler,")), 5);   // 4+1 核心保留（此例外部无空洞）
    QVERIFY(m3.contains(QStringLiteral(
        "    PendSV_Handler,\r\n    SysTick_Handler,\r\n    WWDG_IRQHandler,")));

    // v2.75：M7 与 M3/M4 同 16 项 v7-M 布局（coreVectorLayoutFor 默认分支）——
    // F7 门禁的向量表不另写，锚住这一等价性
    const QString m7 = ProjectRenderer::startupSources(
        externals, QStringLiteral("STM32F746ZG"), QStringLiteral("cortex-m7"));
    QVERIFY(m7.contains(QStringLiteral("MemManage_Handler,")));
    QVERIFY(m7.contains(QStringLiteral("DebugMon_Handler,")));
    QCOMPARE(m7.count(QStringLiteral("    Default_Handler,")), 5);
    QVERIFY(m7.contains(QStringLiteral(
        "    PendSV_Handler,\r\n    SysTick_Handler,\r\n    WWDG_IRQHandler,")));
}

void TestRenderer::swm181StartupVectorMagic()
{
    // v2.173：官方 startup_SWM181.s（arm/gcc/iar 三套一致）把 ARMv6-M 的
    // 架构保留槽 8/9/10 复用为启动配置魔数；填 Default_Handler 会让真机读不到
    // 配置字。槽10 取 0（16K SRAM + Cache）而非 GCC/IAR 示例默认 3（8K SRAM），
    // 与 DFP IRAM1=0x4000、生成链接脚本的 16K RAM 一致。
    const QVector<QString> externals{QStringLiteral("WWDG"), QStringLiteral("PVD")};
    const QString swm = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM181xC"), QStringLiteral("cortex-m0"));
    QVERIFY(swm.contains(QStringLiteral(
        "    HardFault_Handler,\r\n"
        "    Default_Handler,              /* 保留 4..7；槽8..10 为 SWM181 启动配置 */\r\n"
        "    Default_Handler,              /* 保留 */\r\n"
        "    Default_Handler,              /* 保留 */\r\n"
        "    Default_Handler,              /* 保留 */\r\n"
        "    (vector_t)0x0B11FFACu,        /* SWM181 槽8：启动识别码 */\r\n"
        "    (vector_t)0x6000u,             /* SWM181 槽9：启动配置字 */\r\n"
        "    (vector_t)0u,                  /* SWM181 槽10：SRAM_SWITCH=0 → 16K SRAM + Cache */\r\n"
        "    SVC_Handler,")));

    // 同系列 x9/xB/xC 的 IRAM1 都是 0x4000，共用同一组配置字
    const QString swmB = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM181xB"), QStringLiteral("cortex-m0"));
    QVERIFY(swmB.contains(QStringLiteral("    (vector_t)0x0B11FFACu,")));
    QVERIFY(swmB.contains(QStringLiteral("    (vector_t)0u,")));

    // 其它 M0/M0+ 档案零影响（回归锚：AIR001 仍是 7+2 个 Default_Handler）
    const QString air = ProjectRenderer::startupSources(
        externals, QStringLiteral("AIR001Dev"), QStringLiteral("cortex-m0plus"));
    QVERIFY(!air.contains(QStringLiteral("0x0B11FFAC")));
    QVERIFY(!air.contains(QStringLiteral("SRAM_SWITCH")));
    QCOMPARE(air.count(QStringLiteral("    Default_Handler,")), 9);
}

void TestRenderer::swm190StartupVectorMagic()
{
    // v2.174：SWM190 官方 startup 仅槽10 是 MEM_CONFIG（0=Cache On 120K/20K，
    // Keil ARM 默认；GCC/IAR 默认 2=Cache Off 32K/4K）。取 0 匹配 pdsc IRAM1=20K。
    // 槽8/9 官方本就是 0（与 SWM181 的三魔数不同），槽11 SVC 不得错位。
    const QVector<QString> externals{QStringLiteral("WWDG"), QStringLiteral("PVD")};
    const QString swm = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM190xB"), QStringLiteral("cortex-m0"));
    QVERIFY(swm.contains(QStringLiteral(
        "    HardFault_Handler,\r\n"
        "    Default_Handler,              /* 保留 4..10（M0+ 无 MemManage/BusFault/UsageFault） */\r\n"
        "    Default_Handler,              /* 保留 */\r\n"
        "    Default_Handler,              /* 保留 */\r\n"
        "    Default_Handler,              /* 保留 */\r\n"
        "    Default_Handler,              /* 保留 */\r\n"
        "    Default_Handler,              /* 保留 */\r\n"
        "    (vector_t)0u,                  /* SWM190 槽10：MEM_CONFIG=0 → Cache On + 20K SRAM */\r\n"
        "    SVC_Handler,")));
    // x9 同配置（两型号 IRAM1 都是 20K）
    const QString swm9 = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM190x9"), QStringLiteral("cortex-m0"));
    QVERIFY(swm9.contains(QStringLiteral("    (vector_t)0u,                  /* SWM190 槽10")));

    // SWM181 三魔数不被 190 分支污染；其它 M0 零影响
    const QString swm181 = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM181xC"), QStringLiteral("cortex-m0"));
    QVERIFY(swm181.contains(QStringLiteral("0x0B11FFACu")));
    QVERIFY(!swm181.contains(QStringLiteral("MEM_CONFIG")));
    const QString air = ProjectRenderer::startupSources(
        externals, QStringLiteral("AIR001Dev"), QStringLiteral("cortex-m0plus"));
    QVERIFY(!air.contains(QStringLiteral("MEM_CONFIG")));
    QCOMPARE(air.count(QStringLiteral("    Default_Handler,")), 9);
}

void TestRenderer::swm201StartupVectorZeros()
{
    // v2.175：SWM201 官方 startup_SWM201.s 槽 4..10 / 12..13 全填 0（无 181
    // 魔数、无 190 MEM_CONFIG）。逐行钉住槽序：table[2..8] + table[10..11] 是 0，
    // 槽 11 SVC、14/15 PendSV/SysTick 不得错位。
    const QVector<QString> externals{QStringLiteral("WWDG"), QStringLiteral("PVD")};
    const QString swm = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM201x6"), QStringLiteral("cortex-m0"));
    QVERIFY(swm.contains(QStringLiteral(
        "    HardFault_Handler,\r\n"
        "    0u,                            /* SWM201 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM201 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM201 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM201 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM201 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM201 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM201 官方 startup：保留槽填 0 */\r\n"
        "    SVC_Handler,\r\n"
        "    0u,                            /* SWM201 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM201 官方 startup：保留槽填 0 */\r\n"
        "    PendSV_Handler,")));
    // 槽8/9 不能再出现 181 魔数、槽10 不能出现 190 MEM_CONFIG
    QVERIFY(!swm.contains(QStringLiteral("0x0B11FFACu")));
    QVERIFY(!swm.contains(QStringLiteral("MEM_CONFIG")));

    // 181/190 分支不被 201 污染；其它 M0 零影响
    const QString swm181 = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM181xC"), QStringLiteral("cortex-m0"));
    QVERIFY(swm181.contains(QStringLiteral("0x0B11FFACu")));
    const QString swm190 = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM190xB"), QStringLiteral("cortex-m0"));
    QVERIFY(swm190.contains(QStringLiteral("MEM_CONFIG")));
    const QString air = ProjectRenderer::startupSources(
        externals, QStringLiteral("AIR001Dev"), QStringLiteral("cortex-m0plus"));
    QVERIFY(!air.contains(QStringLiteral("SWM201")));
    QCOMPARE(air.count(QStringLiteral("    Default_Handler,")), 9);
}

void TestRenderer::swm211StartupVectorZeros()
{
    // v2.176：SWM211 官方 startup_SWM211.s（arm/gcc 有，IAR 无）槽 4..10 /
    // 12..13 同样全填 0（无 181 魔数、无 190 MEM_CONFIG），结构与 201 一致。
    // 逐行钉住槽序：table[2..8] + table[10..11] 是 0，槽 11 SVC、14/15
    // PendSV/SysTick 不得错位。
    const QVector<QString> externals{QStringLiteral("WWDG"), QStringLiteral("PVD")};
    const QString swm = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM211x8"), QStringLiteral("cortex-m0"));
    QVERIFY(swm.contains(QStringLiteral(
        "    HardFault_Handler,\r\n"
        "    0u,                            /* SWM211 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM211 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM211 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM211 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM211 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM211 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM211 官方 startup：保留槽填 0 */\r\n"
        "    SVC_Handler,\r\n"
        "    0u,                            /* SWM211 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM211 官方 startup：保留槽填 0 */\r\n"
        "    PendSV_Handler,")));
    // 槽8/9 不能再出现 181 魔数、槽10 不能出现 190 MEM_CONFIG
    QVERIFY(!swm.contains(QStringLiteral("0x0B11FFACu")));
    QVERIFY(!swm.contains(QStringLiteral("MEM_CONFIG")));

    // 181/190/201 分支不被 211 污染；其它 M0 零影响
    const QString swm181 = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM181xC"), QStringLiteral("cortex-m0"));
    QVERIFY(swm181.contains(QStringLiteral("0x0B11FFACu")));
    const QString swm190 = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM190xB"), QStringLiteral("cortex-m0"));
    QVERIFY(swm190.contains(QStringLiteral("MEM_CONFIG")));
    const QString swm201 = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM201x6"), QStringLiteral("cortex-m0"));
    QVERIFY(swm201.contains(QStringLiteral("SWM201 官方 startup：保留槽填 0")));
    const QString air = ProjectRenderer::startupSources(
        externals, QStringLiteral("AIR001Dev"), QStringLiteral("cortex-m0plus"));
    QVERIFY(!air.contains(QStringLiteral("SWM211")));
    QCOMPARE(air.count(QStringLiteral("    Default_Handler,")), 9);
}

void TestRenderer::swm260StartupVectorZeros()
{
    // v2.177：SWM260 官方 startup_SWM260.s（arm/gcc 一致）槽 4..10 / 12..13
    // 全填 0——同 201/211 槽形（无 181 魔数、无 190 MEM_CONFIG）。
    // 逐行钉住槽序：table[2..8] + table[10..11] 是 0，槽 11 SVC、14/15
    // PendSV/SysTick 不得错位。
    const QVector<QString> externals{QStringLiteral("WWDG"), QStringLiteral("PVD")};
    const QString swm = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM260xB"), QStringLiteral("cortex-m0"));
    QVERIFY(swm.contains(QStringLiteral(
        "    HardFault_Handler,\r\n"
        "    0u,                            /* SWM260 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM260 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM260 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM260 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM260 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM260 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM260 官方 startup：保留槽填 0 */\r\n"
        "    SVC_Handler,\r\n"
        "    0u,                            /* SWM260 官方 startup：保留槽填 0 */\r\n"
        "    0u,                            /* SWM260 官方 startup：保留槽填 0 */\r\n"
        "    PendSV_Handler,")));
    // 槽8/9 不能再出现 181 魔数、槽10 不能出现 190 MEM_CONFIG
    QVERIFY(!swm.contains(QStringLiteral("0x0B11FFACu")));
    QVERIFY(!swm.contains(QStringLiteral("MEM_CONFIG")));

    // 181/190/201/211 分支不被 260 污染；其它 M0 零影响
    const QString swm181 = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM181xC"), QStringLiteral("cortex-m0"));
    QVERIFY(swm181.contains(QStringLiteral("0x0B11FFACu")));
    const QString swm190 = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM190xB"), QStringLiteral("cortex-m0"));
    QVERIFY(swm190.contains(QStringLiteral("MEM_CONFIG")));
    const QString swm201 = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM201x6"), QStringLiteral("cortex-m0"));
    QVERIFY(swm201.contains(QStringLiteral("SWM201 官方 startup：保留槽填 0")));
    const QString swm211 = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM211x8"), QStringLiteral("cortex-m0"));
    QVERIFY(swm211.contains(QStringLiteral("SWM211 官方 startup：保留槽填 0")));
    const QString air = ProjectRenderer::startupSources(
        externals, QStringLiteral("AIR001Dev"), QStringLiteral("cortex-m0plus"));
    QVERIFY(!air.contains(QStringLiteral("SWM260")));
    QCOMPARE(air.count(QStringLiteral("    Default_Handler,")), 9);
}

void TestRenderer::swm341StartupVectorV7mZeros()
{
    // v2.179：SWM341 官方 startup_SWM341.s（arm/gcc 一致）核心段走 v7-M 槽形：
    // UsageFault 后槽7/8/9/10 全 0（**无 SecureFault**，Dmpu=0 无 TrustZone），
    // SVC@11 / DebugMon@12 / 槽13=0 / PendSV@14 / SysTick@15。硬套 CM33 通用
    // 分支会在槽7 插 SecureFault_Handler，与官方错位。
    const QVector<QString> externals{QStringLiteral("UART0"), QStringLiteral("UART1")};
    const QString swm = ProjectRenderer::startupSources(
        externals, QStringLiteral("SWM341xE"), QStringLiteral("cortex-m33"));
    QVERIFY(swm.contains(QStringLiteral(
        "    UsageFault_Handler,\r\n"
        "    0u,                            /* SWM341 官方 startup：保留槽填 0（无 SecureFault） */\r\n"
        "    0u,                            /* SWM341 官方 startup：保留槽填 0（无 SecureFault） */\r\n"
        "    0u,                            /* SWM341 官方 startup：保留槽填 0（无 SecureFault） */\r\n"
        "    0u,                            /* SWM341 官方 startup：保留槽填 0（无 SecureFault） */\r\n"
        "    SVC_Handler,\r\n"
        "    DebugMon_Handler,\r\n"
        "    0u,                            /* SWM341 官方 startup：保留槽填 0（无 SecureFault） */\r\n"
        "    PendSV_Handler,\r\n"
        "    SysTick_Handler,")));
    QVERIFY(!swm.contains(QStringLiteral("SecureFault_Handler,")));

    // 其它 CM33 站（L5/U5/H5）零污染：仍走通用 CM33 分支（槽7 SecureFault）
    const QString l5 = ProjectRenderer::startupSources(
        externals, QStringLiteral("STM32L552ZETxQ"), QStringLiteral("cortex-m33"));
    QVERIFY(l5.contains(QStringLiteral("SecureFault_Handler,")));
    const QString u5 = ProjectRenderer::startupSources(
        externals, QStringLiteral("STM32U575ZITxQ"), QStringLiteral("cortex-m33"));
    QVERIFY(u5.contains(QStringLiteral("SecureFault_Handler,")));
}

QTEST_GUILESS_MAIN(TestRenderer)
#include "test_renderer.moc"
