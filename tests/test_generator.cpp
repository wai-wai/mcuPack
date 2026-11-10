// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 生成器端到端用例：拿本机真实的 F1 pack 生成一份工程，检查“事实有没有落到文件里”。
// pack 不在（新机器 clone 后没解压）就 skip —— 不让缺资产变成红灯。

#include "generation_defaults.h"
#include "test_generator.h"

#include "device_resolver.h"
#include "mcu_project_file.h"
#include "project_generator.h"
#include "template_catalog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QCoreApplication>
#include <QTest>

using namespace McuPack;

namespace {

// 仓库根：优先环境变量，其次从可执行文件（<repo>/build/tests）往上找夹具，最后才用硬编码路径
QString repoRoot()
{
    const QString env = qEnvironmentVariable("MCUPACK_REPO");
    if (!env.isEmpty())
        return env;
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 5; ++i) {
        if (QFileInfo::exists(dir.filePath(QStringLiteral("tests/data/packs/mini-f1.pack"))))
            return dir.absolutePath();
        if (!dir.cdUp())
            break;
    }
    return QStringLiteral("E:/work/mcuPlugin");
}

// 夹具（46 KB，见 tests/data/README.md）；换真实 pack 临时验证时设 MCUPACK_F1_PACK
QString f1Pack()
{
    const QString env = qEnvironmentVariable("MCUPACK_F1_PACK");
    if (!env.isEmpty())
        return env;
    return repoRoot() + QStringLiteral("/tests/data/packs/mini-f1.pack");
}

QString cmsisInclude()
{
    const QString env = qEnvironmentVariable("MCUPACK_CMSIS_INCLUDE");
    if (!env.isEmpty())
        return env;
    return repoRoot() + QStringLiteral("/tests/data/cmsis/Include");
}

QString readFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(f.readAll());
}

} // namespace

void GeneratorTests::templateCatalogIsConsistent()
{
    const auto all = App::TemplateCatalog::all();
    QCOMPARE(all.size(), 4);
    QCOMPARE(App::TemplateCatalog::id(App::TemplateKind::Reg), QStringLiteral("reg"));
    App::TemplateSpec reg;
    QVERIFY(App::TemplateCatalog::find(App::TemplateKind::Reg, &reg));
    QVERIFY(reg.implemented);   // 本期只承诺 REG
    App::TemplateSpec spl;
    QVERIFY(App::TemplateCatalog::findById(QStringLiteral("spl"), &spl));
    QVERIFY(!spl.implemented);
}

void GeneratorTests::deviceResolverPrefersLongestPrefix()
{
    Domain::DeviceIndex idx;
    Domain::DeviceDescriptor a;
    a.name = QStringLiteral("STM32F103VC");
    Domain::DeviceDescriptor b;
    b.name = QStringLiteral("STM32F103V");
    b.variants = {QStringLiteral("STM32F103VBT6")};
    idx.devices = {a, b};

    QCOMPARE(App::DeviceResolver::resolve(idx, QStringLiteral("STM32F103VC")).strategy,
             QStringLiteral("exact-name"));
    QCOMPARE(App::DeviceResolver::resolve(idx, QStringLiteral("STM32F103VBT6")).strategy,
             QStringLiteral("exact-variant"));

    const auto order = App::DeviceResolver::resolve(idx, QStringLiteral("STM32F103VCT6"));
    QVERIFY(order.device != nullptr);
    QCOMPARE(order.strategy, QStringLiteral("order-code-prefix"));
    QCOMPARE(order.device->name, QStringLiteral("STM32F103VC"));   // 最长前缀胜出

    QVERIFY(App::DeviceResolver::resolve(idx, QStringLiteral("ATMEGA328")).device == nullptr);
}

void GeneratorTests::generateF103Ze()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.outputDir = tmp.path();
    req.kind = App::TemplateKind::Reg;
    req.gccDir = repoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = repoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();

    const App::GenerationResult res = App::ProjectGenerator::generate(req);
    QVERIFY2(res.ok, qPrintable(res.message));
    QCOMPARE(res.device, QStringLiteral("STM32F103ZE"));
    QCOMPARE(res.coreHeader, QStringLiteral("core_cm3.h"));
    QVERIFY(res.interruptCount >= 60);   // F1 实测 68 项（0..67）

    const QString out = tmp.path();
    const QStringList expected = {QStringLiteral("/CMakeLists.txt"),
                                  QStringLiteral("/CMakePresets.json"),
                                  QStringLiteral("/src/startup.c"),
                                  QStringLiteral("/src/main.c"),
                                  QStringLiteral("/src/syscalls.c"),
                                  QStringLiteral("/src/system_clock.c"),
                                  QStringLiteral("/ld/stm32f103ze.ld"),
                                  QStringLiteral("/include/stm32f10x.h"),
                                  // M63：夹具的 Device/Include 里没有 system_stm32f10x.h，
                                  // 而 stm32f10x.h 无条件 include 它 —— 生成器必须自己合成，
                                  // 否则全新 clone 生成出来的工程第一次编译就 fatal error。
                                  QStringLiteral("/include/system_stm32f10x.h"),
                                  QStringLiteral("/include/core_cm3.h"),
                                  QStringLiteral("/cmake/arm-none-eabi.cmake"),
                                  QStringLiteral("/mcupack/mcu_project.json")};
    for (const QString &rel : expected)
        QVERIFY2(QFileInfo::exists(out + rel), qPrintable(rel));

    // 合成的头只给声明，实现仍在 system_clock.c（不能和 ST 原版头重复定义）
    const QString systemHeader = readFile(out + QStringLiteral("/include/system_stm32f10x.h"));
    QVERIFY(systemHeader.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(systemHeader.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(!systemHeader.contains(QStringLiteral("void SystemInit(void)\n{")));

    const QString startup = readFile(out + QStringLiteral("/src/startup.c"));
    QVERIFY(startup.contains(QStringLiteral("g_pfnVectors")));
    QVERIFY(startup.contains(QStringLiteral("USART1_IRQHandler")));
    QVERIFY(startup.contains(QStringLiteral("__StackTop")));

    // M56：PLL 两处等待都必须限时，失败要回退 HSI 并留下降级标志
    const QString clock = readFile(out + QStringLiteral("/src/system_clock.c"));
    QVERIFY(clock.contains(QStringLiteral("g_mcupack_clock_failed = 0u")));
    QCOMPARE(clock.count(QStringLiteral("0x20000u")), 2);   // PLLRDY + SWS 两处各一个超时预算
    QVERIFY(!clock.contains(QStringLiteral("while ((RCC->CR & RCC_CR_PLLRDY) == 0u) {\n    }")));
    // 第二处超时（等 SWS 切到 PLL）必须把 SW 写回 HSI，否则硬件稍后锁定就是 72/8 MHz 不一致
    QVERIFY(clock.contains(QStringLiteral("(RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI")));
    QVERIFY(clock.contains(QStringLiteral("RCC_CFGR_SWS_HSI")));

    const QString ld = readFile(out + QStringLiteral("/ld/stm32f103ze.ld"));
    QVERIFY(ld.contains(QStringLiteral("__ROM_SIZE = 0x00080000")));
    QVERIFY(ld.contains(QStringLiteral("__RAM_SIZE = 0x00010000")));

    // v2.29：产物后缀只能走 target 属性。工具链文件里设 CMAKE_EXECUTABLE_SUFFIX 会被
    // CMake 在 project() 之后清掉（配置完 target 的 SUFFIX 仍是 S-NOTFOUND），
    // 所以生成器必须在 add_executable 之后用 set_target_properties 钉一次。
    const QString cmakeLists = readFile(out + QStringLiteral("/CMakeLists.txt"));
    QVERIFY2(cmakeLists.contains(
                 QStringLiteral("set_target_properties(${PROJECT_NAME} PROPERTIES SUFFIX \".elf\")")),
             qPrintable(cmakeLists.left(400)));

    // M60：内核参数与 newlib 开关必须由 ToolchainProfile + ToolchainProbe 的结果落盘，
    // 不能靠生成时手写。这里的 gccDir 是本机 12.3，nano/nosys 两套 specs 都在 → 应为 ON。
    const QString presets = readFile(out + QStringLiteral("/CMakePresets.json"));
    QVERIFY(presets.contains(QStringLiteral("\"MCU_CPU\": \"cortex-m3\"")));
    QVERIFY(presets.contains(QStringLiteral("\"MCU_FLOAT_ABI\": \"soft\"")));
    QVERIFY(presets.contains(QStringLiteral("\"MCU_USE_NANO\": \"ON\"")));
    QVERIFY(presets.contains(QStringLiteral("\"MCU_USE_NOSYS\": \"ON\"")));

    const QJsonDocument doc = QJsonDocument::fromJson(
        readFile(out + QStringLiteral("/mcupack/mcu_project.json")).toUtf8());
    QVERIFY(doc.isObject());
    const QJsonObject dev = doc.object().value(QStringLiteral("device")).toObject();
    QCOMPARE(dev.value(QStringLiteral("name")).toString(), QStringLiteral("STM32F103ZE"));
    QCOMPARE(doc.object().value(QStringLiteral("template")).toString(), QStringLiteral("reg"));

    // §6.13.3 P5 的 6 个字段必须有落点，否则"向导收集了但没人用"就是同一类缺陷。
    const QJsonObject dbg = doc.object().value(QStringLiteral("debug")).toObject();
    QCOMPARE(dbg.value(QStringLiteral("backend")).toString(), QStringLiteral("pyocd"));
    QCOMPARE(dbg.value(QStringLiteral("portBase")).toInt(), 3333);
    QVERIFY(dbg.value(QStringLiteral("freezeWatchdog")).toBool());
    QVERIFY(dbg.value(QStringLiteral("flashVerify")).toBool());
    QCOMPARE(dbg.value(QStringLiteral("timeoutSec")).toInt(), 30);
    QVERIFY(dbg.contains(QStringLiteral("probeSerial")));

    const QJsonObject rt = doc.object().value(QStringLiteral("runtime")).toObject();
    QCOMPARE(rt.value(QStringLiteral("printfUart")).toString(), QStringLiteral("USART1"));
    QCOMPARE(rt.value(QStringLiteral("led")).toObject().value(QStringLiteral("pin")).toInt(), 5);

    const QJsonObject tool = doc.object().value(QStringLiteral("toolchain")).toObject();
    QCOMPARE(tool.value(QStringLiteral("profile")).toString(), QStringLiteral("gcc-arm"));
    QVERIFY(!tool.value(QStringLiteral("version")).toString().isEmpty());
    QVERIFY(tool.value(QStringLiteral("useNano")).toBool());
    QVERIFY(tool.value(QStringLiteral("capabilities")).toArray().size() >= 2);
}

void GeneratorTests::generateVct6UsesSmallerMemory()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103VCT6");   // 用订购型号走别名匹配
    req.outputDir = tmp.path();
    req.gccDir = repoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = repoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();

    const App::GenerationResult res = App::ProjectGenerator::generate(req);
    QVERIFY2(res.ok, qPrintable(res.message));
    QCOMPARE(res.device, QStringLiteral("STM32F103VC"));
    // F1 2.4.0 没有 <variant>，必须走前缀推导并明确告知用户
    QVERIFY(res.warnings.join(QLatin1Char('|')).contains(QStringLiteral("前缀匹配")));

    const QString ld = readFile(tmp.path() + QStringLiteral("/ld/stm32f103vc.ld"));
    QVERIFY(ld.contains(QStringLiteral("__ROM_SIZE = 0x00040000")));   // 256 KB
    QVERIFY(ld.contains(QStringLiteral("__RAM_SIZE = 0x0000C000")));   // 48 KB
}

void GeneratorTests::unimplementedTemplateRejected()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));

    QTemporaryDir tmp;
    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.outputDir = tmp.path();
    req.kind = App::TemplateKind::Hal;

    const App::GenerationResult res = App::ProjectGenerator::generate(req);
    QVERIFY(!res.ok);
    QVERIFY(res.message.contains(QStringLiteral("未实现")));
}

// §6.13.5：向导与命令行共用的路径推导。找不到 toolchain 文件时生成器只 warning，
// 这里必须真的找到，否则向导产出的工程配置不了。
void GeneratorTests::generationDefaultsFindToolchain()
{
    const QString tc = App::GenerationDefaults::toolchainFile();
    QVERIFY2(!tc.isEmpty(), "推导不出仓库根（GenerationDefaults::repositoryRoot() 返回空）");
    QVERIFY2(QFileInfo::exists(tc), qPrintable(QStringLiteral("工具链文件不存在：") + tc));

    // 环境变量优先：指到哪里就用哪里
    const QString root = App::GenerationDefaults::repositoryRoot();
    QVERIFY(QFileInfo::exists(root + QStringLiteral("/cmake/arm-none-eabi.cmake")));
}


// 写端（ProjectGenerator）与读端（McuProject::parse）成对：字段名改一边漏另一边，这里立刻红。
// P0-3 的 RunConfiguration 就读这份数据，不许它靠猜。
void GeneratorTests::generatedProjectJsonReadsBack()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZET6");
    req.outputDir = tmp.path();
    req.projectName = QStringLiteral("readback");
    req.gccDir = repoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = repoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.hseHz = 8000000;
    req.ledPort = QStringLiteral("E");
    req.ledPin = 5;
    req.ledActiveLow = true;
    req.debugBackend = QStringLiteral("jlink");
    req.probeSerial = QStringLiteral("000123456789");
    req.portBase = 3344;
    req.freezeWatchdog = false;
    req.flashVerify = false;
    req.debugTimeoutSec = 45;

    const App::GenerationResult res = App::ProjectGenerator::generate(req);
    QVERIFY2(res.ok, qPrintable(res.message));

    const App::McuProject p =
        App::McuProject::read(tmp.path() + QStringLiteral("/mcupack/mcu_project.json"));
    QVERIFY2(p.valid, qPrintable(p.error));

    QCOMPARE(p.projectName, QStringLiteral("readback"));
    QCOMPARE(p.deviceName, QStringLiteral("STM32F103ZE"));
    QCOMPARE(p.devicePack, QStringLiteral("Keil.STM32F1xx_DFP@2.4.0"));
    QCOMPARE(p.templateId, QStringLiteral("reg"));
    QCOMPARE(p.hseHz, 8000000u);
    QCOMPARE(p.stackSize, 0x400u);
    QCOMPARE(p.heapSize, 0xC00u);
    QVERIFY(p.ldScript.endsWith(QStringLiteral(".ld")));
    QVERIFY(!p.gccDir.contains(QLatin1Char('\\')));   // 读回来统一成正斜杠
    QCOMPARE(p.printfUart, QStringLiteral("USART1"));
    QCOMPARE(p.ledPort, QStringLiteral("E"));
    QCOMPARE(p.ledPin, 5);
    QVERIFY(p.ledActiveLow);
    QVERIFY(p.interruptCount > 0);

    QCOMPARE(p.debug.backend, QStringLiteral("jlink"));
    QCOMPARE(p.debug.probeSerial, QStringLiteral("000123456789"));
    QCOMPARE(p.debug.portBase, 3344);
    QVERIFY(!p.debug.freezeWatchdog);
    QVERIFY(!p.debug.flashVerify);
    QCOMPARE(p.debug.timeoutSec, 45);

    // 坏输入：不是 mcupack/1、不是 JSON、device.name 空 —— 一律 valid=false 且有原因
    const auto badSchema = App::McuProject::parse(QStringLiteral("{\"schema\":\"other/1\"}").toUtf8());
    QVERIFY(!badSchema.valid);
    QVERIFY(!badSchema.error.isEmpty());

    const auto badJson = App::McuProject::parse(QByteArrayLiteral("{ not json"));
    QVERIFY(!badJson.valid);
    QVERIFY(!badJson.error.isEmpty());

    const auto noDevice = App::McuProject::parse(
        QStringLiteral("{\"schema\":\"mcupack/1\",\"device\":{}}").toUtf8());
    QVERIFY(!noDevice.valid);
    QVERIFY(noDevice.error.contains(QStringLiteral("device.name")));

    // v2.22 之前的旧工程：有 device 段、顶层没有 projectName —— Run 配置拼不出产物路径，
    // 必须当场报出来，而不是让"还没构建产物（）"这种空路径的提示去糊过去。
    const auto legacy = App::McuProject::parse(
        QStringLiteral("{\"schema\":\"mcupack/1\",\"device\":{\"name\":\"STM32F103ZE\"}}").toUtf8());
    QVERIFY(!legacy.valid);
    QVERIFY(legacy.error.contains(QStringLiteral("projectName")));
}

QTEST_MAIN(GeneratorTests)
