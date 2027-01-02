// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 生成器端到端用例：拿本机真实的 F1 pack 生成一份工程，检查“事实有没有落到文件里”。
// pack 不在（新机器 clone 后没解压）就 skip —— 不让缺资产变成红灯。

#include "repo_root.h"
#include "generation_defaults.h"
#include "test_generator.h"

#include "device_resolver.h"
#include "fs/file_writer.h"
#include "ld_script_builder.h"
#include "pdsc_reader.h"
#include "mcu_project_file.h"
#include "board_presets.h"
#include "project_document.h"
#include "project_generator.h"
#include "use_cases/regenerate_project.h"
#include "svd_cache.h"
#include "svd_parser.h"
#include "template_catalog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSet>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#include <QCoreApplication>
#include <QTest>

using namespace McuPack;

namespace {

// 仓库根：优先环境变量，其次从可执行文件（<repo>/build/tests）往上找夹具，最后才用硬编码路径

// 夹具（46 KB，见 tests/data/README.md）；换真实 pack 临时验证时设 MCUPACK_F1_PACK
QString f1Pack()
{
    const QString env = qEnvironmentVariable("MCUPACK_F1_PACK");
    if (!env.isEmpty())
        return QDir::fromNativeSeparators(env);
    return mcupackRepoRoot() + QStringLiteral("/tests/data/packs/mini-f1.pack");
}

QString cmsisInclude()
{
    const QString env = qEnvironmentVariable("MCUPACK_CMSIS_INCLUDE");
    if (!env.isEmpty())
        return QDir::fromNativeSeparators(env);
    return mcupackRepoRoot() + QStringLiteral("/tests/data/cmsis/Include");
}

QString readFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(f.readAll());
}

// M51（v2.165）：断言某 include 块（按块头行定位）里确实含某目录行——
// PRIVATE 与 SYSTEM 两块并存时，contains() 全文匹配分不清目录落在哪一块。
// 块闭合行允许缩进（多 target 模板是 `    )`），按「trim 后 == ")"」找。
bool blockContainsDir(const QString &cmakeText, const QString &blockHead, const QString &dir)
{
    const int head = cmakeText.indexOf(blockHead);
    if (head < 0)
        return false;
    const QStringList lines = cmakeText.mid(head).split(QLatin1Char('\n'));
    QString block;
    for (int i = 1; i < lines.size(); ++i) {
        if (lines.at(i).trimmed() == QLatin1String(")"))
            break;
        block += lines.at(i) + QLatin1Char('\n');
    }
    return block.contains(dir);
}

bool writeFixtureFile(const QString &path, const QByteArray &data)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

// —— 最小 zip 打包助手（stored 模式）——仓库只有读端（QZipReader），测试要造 pack
// 必须自己写。只支持“无压缩单文件条目”，够覆盖“pdsc 在、资产缺”这类夹具。
quint32 zipCrc32(const QByteArray &data)
{
    quint32 crc = 0xFFFFFFFFu;
    for (const unsigned char ch : data) {
        crc ^= ch;
        for (int i = 0; i < 8; ++i)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

void appendU16(QByteArray *out, quint16 v)
{
    out->append(char(v & 0xFFu));
    out->append(char((v >> 8) & 0xFFu));
}

void appendU32(QByteArray *out, quint32 v)
{
    out->append(char(v & 0xFFu));
    out->append(char((v >> 8) & 0xFFu));
    out->append(char((v >> 16) & 0xFFu));
    out->append(char((v >> 24) & 0xFFu));
}

bool buildPack(const QString &path, const QByteArray &pdsc)
{
    const QString name = QStringLiteral("Audit.NoHeader.pdsc");
    const QByteArray nameBytes = name.toUtf8();
    const quint32 crc = zipCrc32(pdsc);
    const quint32 size = quint32(pdsc.size());

    QByteArray local;
    local.append("PK\x03\x04", 4);
    appendU16(&local, 20);   // version needed
    appendU16(&local, 0);    // flags
    appendU16(&local, 0);    // method: stored
    appendU16(&local, 0);    // time
    appendU16(&local, 0);    // date
    appendU32(&local, crc);
    appendU32(&local, size);
    appendU32(&local, size);
    appendU16(&local, quint16(nameBytes.size()));
    appendU16(&local, 0);    // extra
    local.append(nameBytes);
    local.append(pdsc);
    const quint32 localSize = quint32(local.size());

    QByteArray central;
    central.append("PK\x01\x02", 4);
    appendU16(&central, 20);   // version made by
    appendU16(&central, 20);   // version needed
    appendU16(&central, 0);    // flags
    appendU16(&central, 0);    // method
    appendU16(&central, 0);    // time
    appendU16(&central, 0);    // date
    appendU32(&central, crc);
    appendU32(&central, size);
    appendU32(&central, size);
    appendU16(&central, quint16(nameBytes.size()));
    appendU16(&central, 0);    // extra
    appendU16(&central, 0);    // comment
    appendU16(&central, 0);    // disk
    appendU16(&central, 0);    // internal attrs
    appendU32(&central, 0);    // external attrs
    appendU32(&central, 0);    // local header 偏移：唯一条目就在文件头（偏移 0）；
                               // 写成 central 起始偏移会让读取端寻址到中央目录字节
    central.append(nameBytes);

    QByteArray eocd;
    eocd.append("PK\x05\x06", 4);
    appendU16(&eocd, 0);
    appendU16(&eocd, 0);
    appendU16(&eocd, 1);   // entry count（disk / total）
    appendU16(&eocd, 1);
    appendU32(&eocd, quint32(central.size()));
    appendU32(&eocd, localSize);
    appendU16(&eocd, 0);

    const QByteArray blob = local + central + eocd;
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(blob) == blob.size();
}

} // namespace

void GeneratorTests::templateCatalogIsConsistent()
{
    const auto all = App::TemplateCatalog::all();
    QCOMPARE(all.size(), 4);
    QCOMPARE(App::TemplateCatalog::id(App::TemplateKind::Reg), QStringLiteral("reg"));
    App::TemplateSpec reg;
    QVERIFY(App::TemplateCatalog::find(App::TemplateKind::Reg, &reg));
    QVERIFY(reg.implemented);
    // P0-4 起四套模板全部可用（SPL 资产在 pack，LL/HAL 在 Cube 目录）
    for (const auto &spec : all)
        QVERIFY2(spec.implemented, qPrintable(spec.id));
    // cubeDeviceDefine 按器件名密度位分派（STM32F103Z[E]T6 → STM32F103xE）
    Domain::DeviceDescriptor zet6;
    zet6.name = QStringLiteral("STM32F103ZET6");
    QCOMPARE(App::TemplateCatalog::cubeDeviceDefine(zet6), QStringLiteral("STM32F103xE"));
    Domain::DeviceDescriptor c8;
    c8.name = QStringLiteral("STM32F103C8T6");
    QCOMPARE(App::TemplateCatalog::cubeDeviceDefine(c8), QStringLiteral("STM32F103xB"));
}

void GeneratorTests::deviceResolverPrefersLongestPrefix()
{
    Domain::DeviceIndex idx;
    Domain::DeviceDescriptor a;
    a.name = QStringLiteral("STM32F103VC");
    Domain::DeviceDescriptor b;
    b.name = QStringLiteral("STM32F103V");
    b.variants = {QStringLiteral("STM32F103VBT6")};
    Domain::DeviceDescriptor variant = b;
    variant.name = QStringLiteral("STM32F103VBT6");
    variant.variantOf = b.name;
    variant.variants.clear();
    idx.devices = {a, b, variant};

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
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    // A9：能力/版本由调用方探测后传入（这里模拟 12.3.1 的探测结果）
    req.toolchainProbed = true;
    req.toolchainReport.compilerVersion = QStringLiteral("12.3.1");
    req.toolchainReport.capabilities = {QStringLiteral("nanoSpecs"), QStringLiteral("nosysSpecs")};

    const App::GenerationResult res = App::ProjectGenerator::generate(req);
    QVERIFY2(res.ok, qPrintable(res.message));
    QCOMPARE(res.device, QStringLiteral("STM32F103ZE"));
    QCOMPARE(res.coreHeader, QStringLiteral("core_cm3.h"));
    // 审核问题 11：向量表以设备头 IRQn_Type 为准 —— F1 高密度 0..59 恰好 60 个外设中断，
    // 且符号是头的 TIM1_UP（SVD 名 TIM1_UP_TIM10 不许再出现，否则弱符号对不上手写 ISR）
    QCOMPARE(res.interruptCount, 60);

    const QString out = tmp.path();
    const QStringList expected = {QStringLiteral("/CMakeLists.txt"),
                                  QStringLiteral("/CMakePresets.json"),
                                  QStringLiteral("/src/startup.c"),
                                  QStringLiteral("/src/user/main.c"),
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
    QVERIFY(startup.contains(QStringLiteral("TIM1_UP_IRQHandler")));
    QVERIFY(!startup.contains(QStringLiteral("TIM1_UP_TIM10_IRQHandler")));
    QVERIFY(startup.contains(QStringLiteral("__StackTop")));

    // 审核问题 7：syscalls.c 的 BRR 必须写对时钟域 —— USART1 在 APB2（=主频），
    // USART2/3 在 APB1（运行期读 PPRE1 分频）。默认请求 USART1。
    const QString syscalls = readFile(out + QStringLiteral("/src/syscalls.c"));
    QVERIFY(syscalls.contains(QStringLiteral("USART1->BRR = (SystemCoreClock + baud / 2u) / baud;")));
    QVERIFY(!syscalls.contains(QStringLiteral("ppre1")));

    // M56：PLL 两处等待都必须限时，失败要回退 HSI 并留下降级标志
    const QString clock = readFile(out + QStringLiteral("/src/system_clock.c"));
    QVERIFY(clock.contains(QStringLiteral("g_mcupack_clock_failed = 0u")));
    // M65：VTOR 不许再写死 FLASH_BASE——必须引用 ld 的活动镜像基址符号
    QVERIFY(clock.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")));
    QVERIFY(!clock.contains(QStringLiteral("SCB->VTOR = FLASH_BASE;")));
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
    QCOMPARE(dbg.value(QStringLiteral("eraseMode")).toString(), QStringLiteral("sector"));
    QCOMPARE(dbg.value(QStringLiteral("timeoutSec")).toInt(), 30);
    QCOMPARE(dbg.value(QStringLiteral("runAfterFlash")).toBool(), false);   // v2.48 M63-①
    QCOMPARE(dbg.value(QStringLiteral("resetType")).toString(), QStringLiteral("auto"));
    QVERIFY(dbg.contains(QStringLiteral("probeSerial")));

    const QJsonObject rt = doc.object().value(QStringLiteral("runtime")).toObject();
    QCOMPARE(rt.value(QStringLiteral("printfUart")).toString(), QStringLiteral("USART1"));
    QCOMPARE(rt.value(QStringLiteral("vectorSource")).toString(), QStringLiteral("header"));
    QCOMPARE(rt.value(QStringLiteral("led")).toObject().value(QStringLiteral("pin")).toInt(), 5);

    // 审核问题 10：器件名走 %s 实参，不进 printf 的格式串
    const QString mainC = readFile(out + QStringLiteral("/src/user/main.c"));
    QVERIFY(mainC.contains(QStringLiteral(
        "printf(\"\\r\\n[mcupack] %s ready, core %lu Hz\\r\\n\", "
        "\"STM32F103ZE\", (unsigned long)SystemCoreClock);")));

    const QJsonObject tool = doc.object().value(QStringLiteral("toolchain")).toObject();
    QCOMPARE(tool.value(QStringLiteral("profile")).toString(), QStringLiteral("gcc-arm"));
    QVERIFY(!tool.value(QStringLiteral("version")).toString().isEmpty());
    QVERIFY(tool.value(QStringLiteral("useNano")).toBool());
    QVERIFY(tool.value(QStringLiteral("capabilities")).toArray().size() >= 2);
    QCOMPARE(tool.value(QStringLiteral("warnLevel")).toString(), QStringLiteral("all"));  // M64-③ 默认
}

// M49：C++ 工程变体端到端——main 换 .cpp、CMakeLists 开 CXX、json 落 language
void GeneratorTests::toolchainReportIsConsumedFromRequest()
{
    // A9：生成器不再自己起进程——能力开关只认调用方传入的报告。
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.outputDir = tmp.path();
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    // 故意指向有 specs 的真实工具链，却传一份"只有 nosys"的报告：
    // 若生成器还在自己探测，这里会探到 nano → 断言必然红。
    req.toolchainProbed = true;
    req.toolchainReport.capabilities = {QStringLiteral("nosysSpecs")};
    req.toolchainReport.programPaths.insert(QStringLiteral("cc"), QStringLiteral("fake-gcc"));

    const App::GenerationResult res = App::ProjectGenerator::generate(req);
    QVERIFY2(res.ok, qPrintable(res.message));
    QVERIFY(res.warnings.join(QLatin1Char('\n'))
                .contains(QStringLiteral("没有 nano.specs")));
    const QString presets = readFile(tmp.path() + QStringLiteral("/CMakePresets.json"));
    QVERIFY(presets.contains(QStringLiteral("\"MCU_USE_NANO\": \"OFF\"")));
    QVERIFY(presets.contains(QStringLiteral("\"MCU_USE_NOSYS\": \"ON\"")));
}

void GeneratorTests::generateF103ZeCpp()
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
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.cpp = true;

    const App::GenerationResult res = App::ProjectGenerator::generate(req);
    QVERIFY2(res.ok, qPrintable(res.message));

    const QString out = tmp.path();
    // main 换 .cpp；其余生成物保持 .c
    QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/user/main.cpp")));
    QVERIFY(!QFileInfo::exists(out + QStringLiteral("/src/user/main.c")));
    QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/startup.c")));
    QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/system_clock.c")));
    QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/syscalls.c")));

    const QString cm = readFile(out + QStringLiteral("/CMakeLists.txt"));
    QVERIFY(cm.contains(QStringLiteral("LANGUAGES C CXX ASM")));
    QVERIFY(cm.contains(QStringLiteral("    src/user/main.cpp")));
    QVERIFY(cm.contains(QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/src/user/*.cpp)")));

    const QString mainCpp = readFile(out + QStringLiteral("/src/user/main.cpp"));
    QVERIFY(mainCpp.contains(QStringLiteral("#ifdef __cplusplus")));
    QVERIFY(mainCpp.contains(QStringLiteral("extern \"C\" {")));

    // json 落档 language=cpp（「重新生成」还原变体的唯一事实来源）
    const App::McuProject meta = App::McuProject::read(
        out + QStringLiteral("/mcupack/mcu_project.json"));
    QVERIFY(meta.valid);
    QVERIFY(meta.cpp);
}

// v2.48 M64：用户宏/头目录/警告等级/附加链接参数/RAM 覆写/RAM2 + M63 落档
void GeneratorTests::m64TargetOptions()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.outputDir = tmp.path();
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    // M64-①②③⑥
    req.userDefines = {QStringLiteral("BOOTLOADER"), QStringLiteral("APP_VERSION=2"),
                       QStringLiteral("EVIL);message(FATAL_ERROR injected)#")};
    req.userIncludeDirs = {QStringLiteral("src/user"), QStringLiteral("D:/libs/mw/include"),
                           QStringLiteral("evil\");message(FATAL_ERROR injected)#")};
    req.warnLevel = QStringLiteral("werror");
    req.extraLinkFlags = {QStringLiteral("-Wl,--cref")};
    // M64-④⑤：F103ZE 只有 IRAM1（64 KB）——放大被忽略 + RAM2 勾选被忽略，双 warning
    req.ramSizeOverride = 0x20000;
    req.useRam2 = true;
    // M63-①②
    req.runAfterFlash = true;
    req.resetType = QStringLiteral("hw");

    const App::GenerationResult res = App::ProjectGenerator::generate(req);
    QVERIFY2(res.ok, qPrintable(res.message));
    QVERIFY2(res.warnings.join(QLatin1Char('\n'))
                 .contains(QStringLiteral("只允许缩小")),
             qPrintable(res.warnings.join(QLatin1Char('; '))));
    QVERIFY(res.warnings.join(QLatin1Char('\n')).contains(QStringLiteral("IRAM2")));
    // A10：CLI/JSON 入口的注入载荷被拒绝并留痕，不静默丢弃
    QVERIFY(res.warnings.join(QLatin1Char('\n')).contains(QStringLiteral("已忽略")));

    const QString out = tmp.path();
    // M64-①：宏进 target_compile_definitions（reg 模板的 defines 段）
    const QString cmakeLists = readFile(out + QStringLiteral("/CMakeLists.txt"));
    QVERIFY(cmakeLists.contains(QStringLiteral("target_compile_definitions(${PROJECT_NAME} PRIVATE")));
    QVERIFY(cmakeLists.contains(QStringLiteral("BOOTLOADER")));
    QVERIFY(cmakeLists.contains(QStringLiteral("APP_VERSION=2")));
    // M64-②：头目录进 target_include_directories（相对拼根、绝对原样）
    QVERIFY(cmakeLists.contains(
        QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/src/user")));
    QVERIFY(cmakeLists.contains(QStringLiteral("D:/libs/mw/include")));
    // A10：注入载荷不能进 CMakeLists（宏与目录两处都要挡住）
    QVERIFY(!cmakeLists.contains(QStringLiteral("FATAL_ERROR injected")));

    // M64-③⑥：警告等级 + 附加链接参数进 preset（每个 preset 都要带——v2.126 起
    // preset 数随 nano 探测在 2~3 之间浮动，按 binaryDir 计数对齐，不写死）
    const QString presets = readFile(out + QStringLiteral("/CMakePresets.json"));
    QCOMPARE(presets.count(QStringLiteral("\"MCU_WARN_LEVEL\": \"werror\"")),
             presets.count(QStringLiteral("\"binaryDir\"")));
    QCOMPARE(presets.count(QStringLiteral("\"MCU_EXTRA_LINK_FLAGS\": \"-Wl,--cref\"")),
             presets.count(QStringLiteral("\"binaryDir\"")));
    // M64-⑥：main.c 尾注给 .noinit 用法示例
    const QString mainC = readFile(out + QStringLiteral("/src/user/main.c"));
    QVERIFY(mainC.contains(QStringLiteral("section(\".noinit\")")));
    // M64-④⑤：覆写被忽略 → ld 用 pack 默认；RAM2 未落段
    const QString ld = readFile(out + QStringLiteral("/ld/stm32f103ze.ld"));
    QVERIFY(ld.contains(QStringLiteral("__RAM_SIZE = 0x00010000")));
    QVERIFY(!ld.contains(QStringLiteral("RAM2  (rwx)")));

    // M63-①② + M64 留档：json 落 debug/link/toolchain/顶层段
    const QJsonDocument doc = QJsonDocument::fromJson(
        readFile(out + QStringLiteral("/mcupack/mcu_project.json")).toUtf8());
    const QJsonObject dbg = doc.object().value(QStringLiteral("debug")).toObject();
    QCOMPARE(dbg.value(QStringLiteral("runAfterFlash")).toBool(), true);
    QCOMPARE(dbg.value(QStringLiteral("resetType")).toString(), QStringLiteral("hw"));
    // v2.114（M3）：老调用方只设 runAfterFlash=true → 推导 startMode=run
    QCOMPARE(dbg.value(QStringLiteral("startMode")).toString(), QStringLiteral("run"));
    // v2.115（M3 适配器速率）：req 未设 → 落 0（后端默认，老工程行为不变）
    QCOMPARE(dbg.value(QStringLiteral("speedKhz")).toInt(), 0);
    const QJsonObject link = doc.object().value(QStringLiteral("link")).toObject();
    QCOMPARE(link.value(QStringLiteral("ramSizeOverride")).toInt(), 0);   // 忽略后落 0
    QCOMPARE(link.value(QStringLiteral("useRam2")).toBool(), false);
    QCOMPARE(doc.object().value(QStringLiteral("toolchain"))
                 .toObject()
                 .value(QStringLiteral("warnLevel"))
                 .toString(),
             QStringLiteral("werror"));
    // A10：恶意项不落 mcu_project.json（重新生成也不会复活）
    QCOMPARE(doc.object().value(QStringLiteral("userDefines")).toArray().size(), 2);
    QCOMPARE(doc.object()
                 .value(QStringLiteral("userDefines"))
                 .toArray()
                 .at(0)
                 .toString(),
             QStringLiteral("BOOTLOADER"));
    QCOMPARE(doc.object()
                 .value(QStringLiteral("userIncludeDirs"))
                 .toArray()
                 .at(1)
                 .toString(),
             QStringLiteral("D:/libs/mw/include"));
    QCOMPARE(doc.object()
                 .value(QStringLiteral("extraLinkFlags"))
                 .toArray()
                 .at(0)
                 .toString(),
             QStringLiteral("-Wl,--cref"));

    // M64-③：认不出的警告等级回落 all 并给 warning
    QTemporaryDir tmp2;
    QVERIFY(tmp2.isValid());
    req.outputDir = tmp2.path();
    req.warnLevel = QStringLiteral("loud");
    const App::GenerationResult res2 = App::ProjectGenerator::generate(req);
    QVERIFY2(res2.ok, qPrintable(res2.message));
    QVERIFY(res2.warnings.join(QLatin1Char('\n')).contains(QStringLiteral("已回落 all")));
    const QString presets2 = readFile(tmp2.path() + QStringLiteral("/CMakePresets.json"));
    // v2.126：preset 数随 nano 探测浮动（2~3），按 binaryDir 计数对齐，不写死
    QCOMPARE(presets2.count(QStringLiteral("\"MCU_WARN_LEVEL\": \"all\"")),
             presets2.count(QStringLiteral("\"binaryDir\"")));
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
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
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

// 分区布局（boot + app + 参数）：请求里给了非空布局时，链接脚本必须改用分区 MEMORY
// 区（不再有整块 FLASH），并额外产出 src/partitions.h 给应用判位。
void GeneratorTests::generateWithPartitionsEmitsHeaderAndLayoutLd()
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
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    // 恰好铺满 F103ZE 的 512 K 代码区：boot 16K + app 480K + param 16K
    req.partitions.partitions = {
        {QStringLiteral("boot"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u},
        {QStringLiteral("app"), Domain::PartitionKind::App, 0x08004000u, 0x78000u},
        {QStringLiteral("param"), Domain::PartitionKind::Param, 0x0807C000u, 0x4000u}};
    req.partitions.activeImage = QStringLiteral("app");

    const App::GenerationResult res = App::ProjectGenerator::generate(req);
    QVERIFY2(res.ok, qPrintable(res.message));

    // 分区头：宏与布局一致，ACTIVE 指向 app
    QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/src/partitions.h")));
    const QString ph = readFile(tmp.path() + QStringLiteral("/src/partitions.h"));
    QVERIFY(ph.contains(QStringLiteral("#define MCUPACK_REGION_BOOT_BASE 0x08000000u")));
    QVERIFY(ph.contains(QStringLiteral("#define MCUPACK_REGION_APP_SIZE 0x00078000u")));
    QVERIFY(ph.contains(QStringLiteral("#define MCUPACK_REGION_PARAM_BASE 0x0807C000u")));
    QVERIFY(ph.contains(QStringLiteral("#define MCUPACK_ACTIVE_IMAGE_APP 1")));

    // 2026-12-24 定盘：BOOT+App+Param 也是多目标，生成 ld/boot.ld 与 ld/app_a.ld
    // 各链各的锚点；三分区 MEMORY 区在两份脚本里都齐，整块 FLASH 不许再出现。
    const QString ld = readFile(tmp.path() + QStringLiteral("/ld/app_a.ld"));
    const QString bootLd = readFile(tmp.path() + QStringLiteral("/ld/boot.ld"));
    QVERIFY(bootLd.contains(QStringLiteral("__MCUPACK_ACTIVE_BASE = __BOOT_BASE;")));
    QVERIFY(ld.contains(QStringLiteral(": ORIGIN = 0x08000000, LENGTH = 0x00004000")));
    QVERIFY(ld.contains(QStringLiteral(": ORIGIN = 0x08004000, LENGTH = 0x00078000")));
    QVERIFY(ld.contains(QStringLiteral(": ORIGIN = 0x0807C000, LENGTH = 0x00004000")));
    QVERIFY(ld.contains(QStringLiteral("__BOOT_BASE = 0x08000000;")));
    QVERIFY(ld.contains(QStringLiteral("__APP_SIZE = 0x00078000;")));
    QVERIFY(ld.contains(QStringLiteral("__PARAM_SIZE = 0x00004000;")));
    QVERIFY(ld.contains(QStringLiteral("} > APP")));
    QVERIFY(!ld.contains(QStringLiteral("> FLASH")));
    QVERIFY(ld.contains(QStringLiteral("启动镜像 = APP")));
    QVERIFY(ld.contains(QStringLiteral("__MCUPACK_ACTIVE_BASE = __APP_BASE;")));   // M65：VTOR 锚点
    QVERIFY(ld.contains(QStringLiteral("__RAM_BASE = 0x20000000;")));   // RAM 仍整块保留

    // M68-②：分区表常量（src/partitions.c 落 .partition_table 段）+ 收进显式源码表
    QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/src/partitions.c")));
    const QString ptab = readFile(tmp.path() + QStringLiteral("/src/partitions.c"));
    QVERIFY(ptab.contains(QStringLiteral("section(\".partition_table\")")));
    QVERIFY(ptab.contains(QStringLiteral("MCUPACK_PARTITION_KIND_BOOT")));
    QVERIFY(ptab.contains(QStringLiteral("MCUPACK_PARTITION_KIND_APP")));
    QVERIFY(ptab.contains(QStringLiteral("MCUPACK_PARTITION_KIND_PARAM")));
    QVERIFY(ld.contains(QStringLiteral(".partition_table :")));
    QVERIFY(ld.contains(QStringLiteral("KEEP(*(.partition_table))")));
    const QString cm = readFile(tmp.path() + QStringLiteral("/CMakeLists.txt"));
    QVERIFY(cm.contains(QStringLiteral("src/partitions.c")));
    // 多 target：boot / app_a 两个可执行目标 + 各自目标槽名
    QVERIFY(cm.contains(QStringLiteral("add_executable(boot")));
    QVERIFY(cm.contains(QStringLiteral("add_executable(app_a")));
    QVERIFY(cm.contains(QStringLiteral("MCUPACK_SLOT_NAME=\\\"APP\\\"")));
    // A29：多 target 并发链接不能共用默认 output.map（Windows 同名 map
    // 共享冲突）——per-target -Wl,-Map=<target>.map 覆盖默认旗标
    QVERIFY(cm.contains(QStringLiteral("-Wl,-Map=boot.map")));
    QVERIFY(cm.contains(QStringLiteral("-Wl,-Map=app_a.map")));

    // app 主程序是常规骨架，boot 跳转样板另落 src/boot/main.c
    const QString mainC = readFile(tmp.path() + QStringLiteral("/src/app/main.c"));
    QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/src/boot/main.c")));
    QVERIFY(!mainC.contains(QStringLiteral("__set_MSP")));
    // v2.61 ⑥：main.c 的 tick #ifdef 槽名 + #else 兜底
    QVERIFY(mainC.contains(QStringLiteral("#ifdef MCUPACK_SLOT_NAME")));
    QVERIFY(mainC.contains(QStringLiteral("printf(\"[mcupack] tick\\r\\n\");")));
}

// M68-② + 2026-12-24：有 BOOT 分区即多目标，boot 跳转样板固定落 src/boot/main.c
//（不再由 activeImage 替换 src/user/main.c；app 主程序落 src/app/main.c）
void GeneratorTests::bootActiveProjectReplacesMainWithJump()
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
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.partitions.partitions = {
        {QStringLiteral("boot"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u},
        {QStringLiteral("app"), Domain::PartitionKind::App, 0x08004000u, 0x78000u},
        {QStringLiteral("param"), Domain::PartitionKind::Param, 0x0807C000u, 0x4000u}};
    req.partitions.activeImage = QStringLiteral("boot");

    const App::GenerationResult res = App::ProjectGenerator::generate(req);
    QVERIFY2(res.ok, qPrintable(res.message));

    const QString mainC = readFile(tmp.path() + QStringLiteral("/src/boot/main.c"));
    QVERIFY(mainC.contains(QStringLiteral("#include \"partitions.h\"")));
    QVERIFY(mainC.contains(QStringLiteral("mcupack_partition_table")));
    QVERIFY(mainC.contains(QStringLiteral("MCUPACK_PARTITION_KIND_APP")));
    QVERIFY(mainC.contains(QStringLiteral("SCB->VTOR")));
    QVERIFY(mainC.contains(QStringLiteral("__set_MSP")));
    QVERIFY(mainC.contains(QStringLiteral("boot_fail")));

    // M70-④⑨：跳转前清硬件——停 SysTick / NVIC 全关 / RCC 外设时钟全清 / 时钟树回复位，
    // PRIMASK 恢复复位态；清理必须发生在换栈之前
    QVERIFY(mainC.contains(QStringLiteral("boot_deinit();")));
    QVERIFY(mainC.contains(QStringLiteral("SysTick->CTRL = 0u;")));
    QVERIFY(mainC.contains(QStringLiteral("NVIC->ICER[i] = 0xFFFFFFFFu;")));
    QVERIFY(mainC.contains(QStringLiteral("RCC->APB1ENR = 0u;")));
    QVERIFY(mainC.contains(QStringLiteral("RCC->APB2ENR = 0u;")));
    QVERIFY(mainC.contains(QStringLiteral("RCC->AHBENR = 0u;")));
    QVERIFY(mainC.contains(QStringLiteral("RCC->CFGR = 0u;")));
    QVERIFY(mainC.contains(QStringLiteral("RCC->CR |= RCC_CR_HSION;")));   // 实跑序列：先开 HSI
    QVERIFY(mainC.contains(QStringLiteral("__set_FAULTMASK(0);")));        // 故障掩码复位态
    QVERIFY(mainC.contains(QStringLiteral("__set_CONTROL(0);")));          // 切回 MSP
    QVERIFY(mainC.contains(QStringLiteral("__enable_irq()")));
    QVERIFY(mainC.indexOf(QStringLiteral("boot_deinit();"))
            < mainC.indexOf(QStringLiteral("__set_MSP(sp);")));

    // 分区头给出表类型与表符号（boot/app 共享同一份事实）
    const QString ph = readFile(tmp.path() + QStringLiteral("/src/partitions.h"));
    QVERIFY(ph.contains(QStringLiteral("mcupack_partition_table_t")));
    QVERIFY(ph.contains(QStringLiteral("extern const mcupack_partition_table_t")));
    QVERIFY(ph.contains(QStringLiteral("#define MCUPACK_ACTIVE_IMAGE_BOOT 1")));

    // ld 的 ACTIVE 锚点跟随目标（boot 目标 = __BOOT_BASE）
    const QString ld = readFile(tmp.path() + QStringLiteral("/ld/boot.ld"));
    QVERIFY(ld.contains(QStringLiteral("__MCUPACK_ACTIVE_BASE = __BOOT_BASE;")));
    QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/ld/app_a.ld")));
}

// M68-③：运行期活动镜像表——有参数区才出 store（CRC32 + 双槽冗余）；F1 家族
// 再带内置 Flash 驱动；boot 跳转样板先按运行期表找 App、回落第一个 App。
void GeneratorTests::runtimePartitionTableStoreF1Flash()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));

    // 恰好铺满 F103ZE 的 512 K：boot 16K + 双 App 各 240K + param 16K
    const QVector<Domain::MemoryPartition> otaLayout = {
        {QStringLiteral("boot"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u},
        {QStringLiteral("ota_a"), Domain::PartitionKind::App, 0x08004000u, 0x3C000u},
        {QStringLiteral("ota_b"), Domain::PartitionKind::App, 0x08040000u, 0x3C000u},
        {QStringLiteral("param"), Domain::PartitionKind::Param, 0x0807C000u, 0x4000u}};

    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        App::GenerationRequest req;
        req.packPath = pack;
        req.deviceName = QStringLiteral("STM32F103ZE");
        req.outputDir = tmp.path();
        req.kind = App::TemplateKind::Reg;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.cmsisIncludeDir = cmsisInclude();
        req.partitions.partitions = otaLayout;
        req.partitions.activeImage = QStringLiteral("boot");

        const App::GenerationResult res = App::ProjectGenerator::generate(req);
        QVERIFY2(res.ok, qPrintable(res.message));

        // A25：F1 有内置 Flash 驱动，不得出现 save 降级告警
        for (const QString &w : res.warnings)
            QVERIFY2(!w.contains(QStringLiteral("暂无内置分区 Flash 驱动")),
                     qPrintable(QStringLiteral("F1 不该有 save 降级告警: ") + w));

        // partitions.h：运行期表类型与 API（槽间距按 F1 高密度页 2KB，每槽独占一页）
        const QString ph = readFile(tmp.path() + QStringLiteral("/src/partitions.h"));
        QVERIFY(ph.contains(QStringLiteral("#define MCUPACK_RT_MAGIC       0x4D505452u")));
        QVERIFY(ph.contains(QStringLiteral("#define MCUPACK_RT_SLOT_COUNT  2u")));
        QVERIFY(ph.contains(QStringLiteral("#define MCUPACK_RT_SLOT_SIZE 2048u")));
        QVERIFY(ph.contains(QStringLiteral("#define MCUPACK_RT_BASE MCUPACK_REGION_PARAM_BASE")));
        QVERIFY(ph.contains(QStringLiteral("mcupack_rt_record_t")));
        QVERIFY(ph.contains(QStringLiteral("uint32_t seq;")));
        QVERIFY(ph.contains(QStringLiteral("uint32_t attempts;")));
        QVERIFY(ph.contains(QStringLiteral("#define MCUPACK_RT_CRC_LEN 40u")));
        QVERIFY(ph.contains(QStringLiteral("#define MCUPACK_RT_MAX_ATTEMPTS 3u")));
        QVERIFY(ph.contains(QStringLiteral("int mcupack_rt_load(mcupack_rt_record_t *out);")));
        QVERIFY(ph.contains(QStringLiteral("int mcupack_rt_save(const char *active_name);")));
        QVERIFY(ph.contains(QStringLiteral("int mcupack_rt_confirm(void);")));
        QVERIFY(ph.contains(QStringLiteral("int mcupack_rt_switch_to(const char *app_name);")));
        QVERIFY(ph.contains(QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size);")));
        QVERIFY(ph.contains(QStringLiteral("int mcupack_partition_flash_program(uint32_t addr, const uint8_t *data, uint32_t len);")));

        // store：CRC32 + 双槽仲裁 + 只写最旧槽 + weak 钩子
        QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/src/partition_store.c")));
        const QString store = readFile(tmp.path() + QStringLiteral("/src/partition_store.c"));
        QVERIFY(store.contains(QStringLiteral("0xEDB88320u")));
        QVERIFY(store.contains(QStringLiteral("rt_best_slot")));
        QVERIFY(store.contains(QStringLiteral("(int32_t)(r->seq - bestSeq) > 0")));
        QVERIFY(store.contains(QStringLiteral("((uint32_t)best ^ 1u)")));
        QVERIFY(store.contains(QStringLiteral("__attribute__((weak))")));

        // F1 家族才有的 Flash 驱动：解锁 KEY + 页擦 + 半字编程（HD 页 2KB）
        // A52：寄存器访问已改为 RT_* 双路宏（MCU 直访展开 / host 经控制器模型）
        QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/src/partition_flash_f1.c")));
        const QString flash = readFile(tmp.path() + QStringLiteral("/src/partition_flash_f1.c"));
        QVERIFY(flash.contains(QStringLiteral("RT_WR(FLASH->KEYR, KEY, 0x45670123u);")));
        QVERIFY(flash.contains(QStringLiteral("#define RT_PAGE_SIZE 2048u")));
        QVERIFY(flash.contains(QStringLiteral("RT_PROG_H(addr + i, half);")));

        const QString cm = readFile(tmp.path() + QStringLiteral("/CMakeLists.txt"));
        QVERIFY(cm.contains(QStringLiteral("src/partition_store.c")));
        QVERIFY(cm.contains(QStringLiteral("src/partition_flash_f1.c")));

        // boot 跳转样板：运行期表指定的 App 优先，回落第一个 App。
        // M70-④：boot+双 App 布局触发多 target——样板落 src/boot/main.c
        const QString mainC = readFile(tmp.path() + QStringLiteral("/src/boot/main.c"));
        QVERIFY(mainC.contains(QStringLiteral("#ifdef MCUPACK_RT_BASE")));
        QVERIFY(mainC.contains(QStringLiteral("mcupack_rt_load(&rt)")));
        QVERIFY(mainC.contains(QStringLiteral("char wanted[MCUPACK_PARTITION_NAME_LEN] = {0};")));
        QVERIFY(mainC.contains(QStringLiteral("wanted[k] = rt.active[k];")));
        QVERIFY(!mainC.contains(QStringLiteral("wanted = rt.active;"))); // 禁止指向局部 rt 的悬垂指针
        QVERIFY(mainC.contains(QStringLiteral("if (app == 0)")));

        // M70-④ 多 target：三目标 CMakeLists + 三份 ld + preset 不挂全局 MCU_LD_SCRIPT
        QVERIFY(cm.contains(QStringLiteral("add_executable(boot")));
        QVERIFY(cm.contains(QStringLiteral("add_executable(app_a")));
        QVERIFY(cm.contains(QStringLiteral("add_executable(app_b")));
        QVERIFY(cm.contains(QStringLiteral("src/boot/main.c")));
        QVERIFY(cm.contains(QStringLiteral("src/app/main.c")));
        // A1：app_a（主应用）输出名=工程名（req.projectName 空 → 器件名小写），
        // F5 的 buildKey/产物定位零适配接上
        QVERIFY(cm.contains(QStringLiteral("OUTPUT_NAME \"%1\"")
                                .arg(QStringLiteral("stm32f103ze"))));
        QVERIFY(cm.contains(QStringLiteral("-T \"${CMAKE_CURRENT_SOURCE_DIR}/ld/boot.ld\"")));
        QVERIFY(cm.contains(QStringLiteral("-T \"${CMAKE_CURRENT_SOURCE_DIR}/ld/app_a.ld\"")));
        QVERIFY(cm.contains(QStringLiteral("-T \"${CMAKE_CURRENT_SOURCE_DIR}/ld/app_b.ld\"")));
        // v2.61 ⑥：每 target 一条槽名编译定义（regionName 归一大写，与分区表同形）
        QVERIFY(cm.contains(QStringLiteral(
            "target_compile_definitions(boot PRIVATE MCUPACK_SLOT_NAME=\\\"BOOT\\\")")));
        QVERIFY(cm.contains(QStringLiteral(
            "target_compile_definitions(app_a PRIVATE MCUPACK_SLOT_NAME=\\\"OTA_A\\\")")));
        QVERIFY(cm.contains(QStringLiteral(
            "target_compile_definitions(app_b PRIVATE MCUPACK_SLOT_NAME=\\\"OTA_B\\\")")));
        QVERIFY(!cm.contains(QStringLiteral("src/user/main.c")));
        QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/ld/boot.ld")));
        QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/ld/app_a.ld")));
        QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/ld/app_b.ld")));
        QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/src/app/main.c")));
        const QString ldA = readFile(tmp.path() + QStringLiteral("/ld/app_a.ld"));
        QVERIFY(ldA.contains(QStringLiteral("__MCUPACK_ACTIVE_BASE = __OTA_A_BASE;")));
        const QString ldB = readFile(tmp.path() + QStringLiteral("/ld/app_b.ld"));
        QVERIFY(ldB.contains(QStringLiteral("__MCUPACK_ACTIVE_BASE = __OTA_B_BASE;")));
        const QString presets = readFile(tmp.path() + QStringLiteral("/CMakePresets.json"));
        QVERIFY(!presets.contains(QStringLiteral("MCU_LD_SCRIPT")));
        // 分区三件套只归 boot 目标；vendor 源归 app 目标（这里 reg 模板无 vendor，间接验）
        const int bootSeg = cm.indexOf(QStringLiteral("add_executable(boot"));
        const int appSeg = cm.indexOf(QStringLiteral("add_executable(app_a"));
        QVERIFY(cm.indexOf(QStringLiteral("src/partition_store.c")) < appSeg);
        QVERIFY(cm.indexOf(QStringLiteral("src/app/main.c")) > appSeg);
        Q_UNUSED(bootSeg);
    }

    // 同布局换 F4：store 在（load 纯读可用），F1 驱动不在
    const QString f4pack = mcupackRepoRoot() + QStringLiteral("/tools/Keil.STM32F4xx_DFP.2.17.1.pack");
    if (QFileInfo::exists(f4pack)) {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        App::GenerationRequest req;
        req.packPath = f4pack;
        req.deviceName = QStringLiteral("STM32F407VE");
        req.outputDir = tmp.path();
        req.kind = App::TemplateKind::Reg;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.cmsisIncludeDir = cmsisInclude();
        req.partitions.partitions = otaLayout;
        req.partitions.activeImage = QStringLiteral("boot");

        const App::GenerationResult res = App::ProjectGenerator::generate(req);
        QVERIFY2(res.ok, qPrintable(res.message));

        // A25→A44：F4 已挂扇区擦系内置驱动（partition_flash_f4.c），参数区 save
        // 不再走弱符号默认 -1，生成期无降级告警；驱动入 CMakeLists 登记。
        bool saveWarned = false;
        for (const QString &w : res.warnings)
            if (w.contains(QStringLiteral("暂无内置分区 Flash 驱动")))
                saveWarned = true;
        QVERIFY2(!saveWarned, "F4 已有内置驱动不应再给降级告警");

        // D16 补遗：F4 boot main 用 F4 位名（LATENCY_0WS / PRFTEN），
        // 不再生成 F1 专属名（此前 FLASH_ACR_PRFTBE 直接编不过）。
        const QString bootMain = readFile(tmp.path() + QStringLiteral("/src/boot/main.c"));
        QVERIFY(bootMain.contains(QStringLiteral("FLASH_ACR_LATENCY_0WS | FLASH_ACR_PRFTEN")));
        QVERIFY(!bootMain.contains(QStringLiteral("FLASH_ACR_PRFTBE")));

        const QString cm = readFile(tmp.path() + QStringLiteral("/CMakeLists.txt"));
        QVERIFY(cm.contains(QStringLiteral("src/partition_store.c")));
        QVERIFY(cm.contains(QStringLiteral("src/partition_flash_f4.c")));
        QVERIFY(!cm.contains(QStringLiteral("src/partition_flash_f1.c")));
        QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/src/partition_store.c")));
        QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/src/partition_flash_f4.c")));
        QVERIFY(!QFileInfo::exists(tmp.path() + QStringLiteral("/src/partition_flash_f1.c")));
        const QString ph = readFile(tmp.path() + QStringLiteral("/src/partitions.h"));
        QVERIFY(ph.contains(QStringLiteral("#define MCUPACK_RT_SLOT_SIZE 1024u")));
    }

    // A26：GD32F4（GD 宏式 RCU）分区工程的 boot main 必须走 RCU_* 位带宏，
    // 不能再生成 ST 结构体式 RCC->*（此前直接编不过）。
    const QString gd4pack = mcupackRepoRoot() + QStringLiteral("/tools/GigaDevice.GD32F4xx_DFP.3.5.0.pack");
    if (QFileInfo::exists(gd4pack)) {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        App::GenerationRequest req;
        req.packPath = gd4pack;
        req.deviceName = QStringLiteral("GD32F407ZG");
        req.outputDir = tmp.path();
        req.kind = App::TemplateKind::Reg;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.cmsisIncludeDir = cmsisInclude();
        req.partitions.partitions = otaLayout;
        req.partitions.activeImage = QStringLiteral("boot");

        const App::GenerationResult res = App::ProjectGenerator::generate(req);
        QVERIFY2(res.ok, qPrintable(res.message));

        // A25→A44：GD32F4 已挂扇区擦系内置驱动（partition_flash_gd32f4.c），
        // save 不再走弱符号默认 -1，生成期无降级告警。
        bool gdSaveWarned = false;
        for (const QString &w : res.warnings)
            if (w.contains(QStringLiteral("暂无内置分区 Flash 驱动")))
                gdSaveWarned = true;
        QVERIFY2(!gdSaveWarned, "GD32F4 已有内置驱动不应再给降级告警");
        QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/src/partition_flash_gd32f4.c")));

        const QString bootMain = readFile(tmp.path() + QStringLiteral("/src/boot/main.c"));
        QVERIFY(bootMain.contains(QStringLiteral("RCU_APB1EN = 0u;")));
        QVERIFY(bootMain.contains(QStringLiteral("RCU_AHB1EN = 0u;")));
        QVERIFY(bootMain.contains(QStringLiteral("RCU_CTL |= RCU_CTL_IRC16MEN;")));
        QVERIFY(bootMain.contains(QStringLiteral("RCU_CFG0_SCSS")));
        QVERIFY(!bootMain.contains(QStringLiteral("RCC->APB1ENR")));
        QVERIFY(!bootMain.contains(QStringLiteral("RCC->AHBENR")));
        QVERIFY(!bootMain.contains(QStringLiteral("RCC->AHB1ENR")));
        QVERIFY(!bootMain.contains(QStringLiteral("FLASH_ACR")));
    }

    // A27：F7 与 F4 同布局（AHB1/2/3 + APB1/2，无 AHBENR）——boot main 必须
    // 走 F4 同款分支，不能落进生成 RCC->AHBENR 的兜底（探测实证编不过）。
    const QString f7pack = mcupackRepoRoot() + QStringLiteral("/tools/Keil.STM32F7xx_DFP.2.13.0.pack");
    if (QFileInfo::exists(f7pack)) {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        App::GenerationRequest req;
        req.packPath = f7pack;
        req.deviceName = QStringLiteral("STM32F746ZG");
        req.outputDir = tmp.path();
        req.kind = App::TemplateKind::Reg;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        // F7 要 core_cm7.h——tests/data/cmsis 夹具只有 cm3/cm4，用 SDK 全量头。
        req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
        req.partitions.partitions = otaLayout;
        req.partitions.activeImage = QStringLiteral("boot");

        const App::GenerationResult res = App::ProjectGenerator::generate(req);
        QVERIFY2(res.ok, qPrintable(res.message));

        const QString bootMain = readFile(tmp.path() + QStringLiteral("/src/boot/main.c"));
        QVERIFY(bootMain.contains(QStringLiteral("RCC->AHB1ENR = 0u;")));
        QVERIFY(bootMain.contains(QStringLiteral("FLASH_ACR_LATENCY_0WS | FLASH_ACR_PRFTEN")));
        QVERIFY(!bootMain.contains(QStringLiteral("RCC->AHBENR")));
        QVERIFY(!bootMain.contains(QStringLiteral("FLASH_ACR_PRFTBE")));
    }

    // A27：H7 是 ST 变体——APB1 分 L/H、APB3/4 独立、AHB1-4、CSS 是 CSSHSEON、
    // 主 PLL 是 PLL1ON/PLL1RDY（还有 PLL2/3 同停）、FLASH 无 PRFTEN。
    const QString h7pack = mcupackRepoRoot() + QStringLiteral("/tools/Keil.STM32H7xx_DFP.2.4.0.pack");
    if (QFileInfo::exists(h7pack)) {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        App::GenerationRequest req;
        req.packPath = h7pack;
        req.deviceName = QStringLiteral("STM32H743ZGTx");
        req.outputDir = tmp.path();
        req.kind = App::TemplateKind::Reg;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
        req.partitions.partitions = otaLayout;
        req.partitions.activeImage = QStringLiteral("boot");

        const App::GenerationResult res = App::ProjectGenerator::generate(req);
        QVERIFY2(res.ok, qPrintable(res.message));

        const QString bootMain = readFile(tmp.path() + QStringLiteral("/src/boot/main.c"));
        QVERIFY(bootMain.contains(QStringLiteral("RCC->APB1LENR = 0u;")));
        QVERIFY(bootMain.contains(QStringLiteral("RCC->APB1HENR = 0u;")));
        QVERIFY(bootMain.contains(QStringLiteral("RCC->APB4ENR = 0u;")));
        QVERIFY(bootMain.contains(QStringLiteral("RCC->AHB4ENR = 0u;")));
        QVERIFY(bootMain.contains(QStringLiteral("RCC_CR_CSSHSEON")));
        QVERIFY(bootMain.contains(QStringLiteral("RCC_CR_PLL1ON | RCC_CR_PLL2ON | RCC_CR_PLL3ON")));
        QVERIFY(bootMain.contains(QStringLiteral("FLASH->ACR = FLASH_ACR_LATENCY_0WS;")));
        QVERIFY(!bootMain.contains(QStringLiteral("RCC->APB1ENR = 0u;")));
        QVERIFY(!bootMain.contains(QStringLiteral("RCC->AHBENR")));
        QVERIFY(!bootMain.contains(QStringLiteral("RCC_CR_CSSON")));
        QVERIFY(!bootMain.contains(QStringLiteral("FLASH_ACR_PRFTEN")));
    }

    // A27：HC32F460 走 HDSC 自有体系——外设时钟门是 MSTP 的 FCG1/2/3（FCG0
    // 挂 SRAM 时钟门绝不能清），时钟树是 SYSREG 的 CMU_*；不能生成 RCC->*。
    const QString hc32pack = mcupackRepoRoot() + QStringLiteral("/tools/HDSC.HC32F460.1.0.7.pack");
    if (QFileInfo::exists(hc32pack)) {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        App::GenerationRequest req;
        req.packPath = hc32pack;
        req.deviceName = QStringLiteral("HC32F460JETA");
        req.outputDir = tmp.path();
        req.kind = App::TemplateKind::Reg;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
        // HDSC pack 的 IROM1 基址是 0x00000000（0 地址总线别名），分区布局按它给。
        req.partitions.partitions = {
            {QStringLiteral("boot"), Domain::PartitionKind::Boot, 0x00000000u, 0x8000u},
            {QStringLiteral("app"), Domain::PartitionKind::App, 0x00008000u, 0x68000u},
            {QStringLiteral("param"), Domain::PartitionKind::Param, 0x00070000u, 0x8000u}};
        req.partitions.activeImage = QStringLiteral("boot");

        const App::GenerationResult res = App::ProjectGenerator::generate(req);
        QVERIFY2(res.ok, qPrintable(res.message));

        // A47：HC32F460 已有内置分区 Flash 驱动，不应再报 A25 弱符号降级告警。
        bool hcSaveWarned = false;
        for (const QString &w : res.warnings)
            if (w.contains(QStringLiteral("暂无内置分区 Flash 驱动")))
                hcSaveWarned = true;
        QVERIFY2(!hcSaveWarned, "HC32F460 分区工程仍报 A25 弱符号降级告警");

        const QString hcFlash = readFile(tmp.path() + QStringLiteral("/src/partition_flash_hc32f460.c"));
        QVERIFY(hcFlash.contains(QStringLiteral("RT_FAPRT_KEY1      0xFFFF0123u")));
        QVERIFY(hcFlash.contains(QStringLiteral("RT_FAPRT_KEY2      0xFFFF3210u")));
        QVERIFY(hcFlash.contains(QStringLiteral("RT_FWMC_PEMOD_SEC  (0x40u)")));
        QVERIFY(hcFlash.contains(QStringLiteral("M4_EFM->FWMC")));
        QVERIFY(!hcFlash.contains(QStringLiteral("FLASH->CR")));
        const QString hcCmake = readFile(tmp.path() + QStringLiteral("/CMakeLists.txt"));
        QVERIFY(hcCmake.contains(QStringLiteral("src/partition_flash_hc32f460.c")));

        const QString bootMain = readFile(tmp.path() + QStringLiteral("/src/boot/main.c"));
        QVERIFY(bootMain.contains(QStringLiteral("M4_MSTP->FCG1 = 0u;")));
        QVERIFY(bootMain.contains(QStringLiteral("M4_MSTP->FCG3 = 0u;")));
        QVERIFY(!bootMain.contains(QStringLiteral("M4_MSTP->FCG0")));
        QVERIFY(bootMain.contains(QStringLiteral("M4_SYSREG->CMU_CKSWR = 0u;")));
        QVERIFY(bootMain.contains(QStringLiteral("M4_SYSREG->CMU_PLLCR |= 0x01u;")));
        QVERIFY(bootMain.contains(QStringLiteral("M4_SYSREG->CMU_XTALCR |= 0x01u;")));
        QVERIFY(!bootMain.contains(QStringLiteral("RCC->APB1ENR")));
        QVERIFY(!bootMain.contains(QStringLiteral("RCC->AHB")));
        QVERIFY(!bootMain.contains(QStringLiteral("RCC->CR")));
        QVERIFY(!bootMain.contains(QStringLiteral("FLASH_ACR")));
    }

    // A31：M0+（G0/C0）与 M33（L5/U5/H5）家族 boot_deinit 寄存器名 +
    // FAULTMASK 架构门槛（M0+ 无此寄存器，调用会链接失败）。
    const QVector<Domain::MemoryPartition> smallLayout = {
        {QStringLiteral("boot"), Domain::PartitionKind::Boot, 0x08000000u, 0x1000u},
        {QStringLiteral("app"), Domain::PartitionKind::App, 0x08001000u, 0x6000u},
        {QStringLiteral("param"), Domain::PartitionKind::Param, 0x08007000u, 0x1000u}};
    struct A31Case {
        const char *device;
        const char *pack;
        const char *must;
        const char *mustNot;
        bool faultMask;
    };
    const A31Case a31Cases[] = {
        {"STM32G071RBTx", "/tools/Keil.STM32G0xx_DFP.1.4.0.pack",
         "RCC->APBENR1 = 0u;", "RCC->APB1ENR", false},
        {"STM32C031C6Tx", "/tools/Keil.STM32C0xx_DFP.1.0.0.pack",
         "RCC->APBENR2 = 0u;", "RCC_CR_PLLON", false},
        {"STM32L552ZETxQ", "/tools/Keil.STM32L5xx_DFP.1.4.0.pack",
         "RCC->APB1ENR1 = 0u;", "RCC->AHBENR", true},
        {"STM32U575ZITxQ", "/tools/Keil.STM32U5xx_DFP.2.2.1.pack",
         "RCC->CFGR1 = 0u;", "RCC->CFGR = 0u;", true},
        {"STM32H563ZITxQ", "/tools/Keil.STM32H5xx_DFP.1.3.0.pack",
         "RCC_CR_HSECSSON", "RCC_CR_CSSON", true},
    };
    for (const A31Case &c : a31Cases) {
        const QString cpack = mcupackRepoRoot() + QString::fromLatin1(c.pack);
        if (!QFileInfo::exists(cpack))
            continue;
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        App::GenerationRequest req;
        req.packPath = cpack;
        req.deviceName = QString::fromLatin1(c.device);
        req.outputDir = tmp.path();
        req.kind = App::TemplateKind::Reg;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
        req.partitions.partitions = smallLayout;
        req.partitions.activeImage = QStringLiteral("boot");
        const App::GenerationResult res = App::ProjectGenerator::generate(req);
        QVERIFY2(res.ok, qPrintable(res.message));
        const QString bootMain = readFile(tmp.path() + QStringLiteral("/src/boot/main.c"));
        QVERIFY2(bootMain.contains(QString::fromLatin1(c.must)), c.device);
        QVERIFY2(!bootMain.contains(QString::fromLatin1(c.mustNot)), c.device);
        QCOMPARE(bootMain.contains(QStringLiteral("__set_FAULTMASK")), c.faultMask);
        // A43：G0/C0 独立 Flash 驱动（smallLayout 含 Param，CR.PNB 页号 + 64 位双字编程）。
        const struct {
            const char *dev;
            const char *file;
            const char *reg;
        } a43g0[] = {
            {"STM32G071RBTx", "partition_flash_g0.c", "RT_CR_PNB"},
            {"STM32C031C6Tx", "partition_flash_c0.c", "RT_CR_PNB"},
        };
        for (const auto &d : a43g0) {
            if (QString::fromLatin1(c.device) != QLatin1String(d.dev))
                continue;
            const QString fl = readFile(tmp.path() + QStringLiteral("/src/")
                                        + QString::fromLatin1(d.file));
            const QString cm = readFile(tmp.path() + QStringLiteral("/CMakeLists.txt"));
            QVERIFY2(fl.contains(QLatin1String(d.reg)), d.dev);
            QVERIFY2(fl.contains(QStringLiteral("__ISB()")), d.dev);
            QVERIFY2(fl.contains(QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)")), d.dev);
            QVERIFY2(fl.contains(QStringLiteral("int mcupack_partition_flash_program(uint32_t addr,")), d.dev);
            QVERIFY2(cm.contains(QStringLiteral("src/") + QString::fromLatin1(d.file)), d.dev);
        }
    }

    // A32：新增架构家族（Cortex-M0 F0 / M3 F2 / M0+ L0 / M23 GD32E23）分区真编译缺陷回归。
    // F2 有独立 familyKey（A32 修复回落 f1 的问题，A44 起挂扇区擦系驱动）；
    // F0 无 VTOR，须走 __VTOR_PRESENT 编译门槛并给生成期告警。
    struct A32Case {
        const char *device;
        const char *pack;
        const char *must;
        const char *mustNot;
        bool faultMask;
        bool vtorGuard;
        bool vtorWarn;
    };
    const A32Case a32Cases[] = {
        {"STM32F030R8Tx", "/tools/Keil.STM32F0xx_DFP.2.1.1.pack",
         "RCC->APB2ENR = 0u;", "RCC->AHB1ENR", false, true, true},
        {"STM32F207ZG", "/tools/Keil.STM32F2xx_DFP.2.9.0.pack",
         "FLASH_ACR_LATENCY_0WS | FLASH_ACR_PRFTEN", "FLASH_ACR_PRFTBE", true, true, false},
        {"STM32L072CZTx", "/tools/Keil.STM32L0xx_DFP.2.3.0.pack",
         "RCC->APB2ENR = 0u;", "RCC->AHB1ENR", false, true, false},
        {"GD32E230C8T6", "/tools/GigaDevice.GD32E23x_DFP.2.6.0.pack",
         "RCU_CTL0 |= RCU_CTL0_IRC8MEN;", "RCC->CR", false, true, false},
    };
    for (const A32Case &c : a32Cases) {
        const QString cpack = mcupackRepoRoot() + QString::fromLatin1(c.pack);
        if (!QFileInfo::exists(cpack))
            continue;
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        App::GenerationRequest req;
        req.packPath = cpack;
        req.deviceName = QString::fromLatin1(c.device);
        req.outputDir = tmp.path();
        req.kind = App::TemplateKind::Reg;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
        req.partitions.partitions = smallLayout;
        req.partitions.activeImage = QStringLiteral("boot");
        const App::GenerationResult res = App::ProjectGenerator::generate(req);
        QVERIFY2(res.ok, qPrintable(res.message));
        const QString bootMain = readFile(tmp.path() + QStringLiteral("/src/boot/main.c"));
        QVERIFY2(bootMain.contains(QString::fromLatin1(c.must)), c.device);
        QVERIFY2(!bootMain.contains(QString::fromLatin1(c.mustNot)), c.device);
        QCOMPARE(bootMain.contains(QStringLiteral("__set_FAULTMASK")), c.faultMask);
        QCOMPARE(bootMain.contains(QStringLiteral("#if defined(__VTOR_PRESENT)")), c.vtorGuard);
        bool hasVtorWarn = false;
        for (const QString &w : res.warnings) {
            if (w.contains(QStringLiteral("无 VTOR")))
                hasVtorWarn = true;
        }
        QCOMPARE(hasVtorWarn, c.vtorWarn);
        // A43：F0（F1 同构 1KB/2KB 页）与 L0（PECR 双解锁 + 128B 页）驱动。
        // A53：f0 行加角色 ID 宏断言（L0 独立模型不在 F1 宏体系）。
        const struct {
            const char *dev;
            const char *file;
            const char *reg;
            const char *ar;
            const char *key;
        } a43f0l0[] = {
            {"STM32F030R8Tx", "partition_flash_f0.c", "FLASH->AR",  "FLASH->AR",   "FLASH->KEYR"},
            {"STM32L072CZTx", "partition_flash_l0.c", "FLASH->PECR", nullptr,      nullptr},
        };
        for (const auto &d : a43f0l0) {
            if (QString::fromLatin1(c.device) != QLatin1String(d.dev))
                continue;
            const QString fl = readFile(tmp.path() + QStringLiteral("/src/")
                                        + QString::fromLatin1(d.file));
            const QString cm = readFile(tmp.path() + QStringLiteral("/CMakeLists.txt"));
            QVERIFY2(fl.contains(QLatin1String(d.reg)), d.dev);
            QVERIFY2(fl.contains(QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)")), d.dev);
            QVERIFY2(fl.contains(QStringLiteral("int mcupack_partition_flash_program(uint32_t addr,")), d.dev);
            QVERIFY2(cm.contains(QStringLiteral("src/") + QString::fromLatin1(d.file)), d.dev);
            if (d.key == nullptr)
                continue;
            QVERIFY2(fl.contains(QStringLiteral("RT_WR(%1, KEY, 0x45670123u);").arg(QLatin1String(d.key))), d.dev);
            QVERIFY2(fl.contains(QStringLiteral("RT_WR(%1, AR, page);").arg(QLatin1String(d.ar))), d.dev);
            QVERIFY2(fl.contains(QStringLiteral("RT_OR(FLASH->CR, CR, RT_FLASH_CR_PER);")), d.dev);
            QVERIFY2(fl.contains(QStringLiteral("RT_PROG_H(addr + i, v);")), d.dev);
            QVERIFY2(fl.contains(QStringLiteral("#if !defined(MCUPACK_HOST_SIM)")), d.dev);
        }
        // A42：GD32E23x 宏式 FMC 驱动（smallLayout 含 Param）。
        if (QString::fromLatin1(c.device) == QLatin1String("GD32E230C8T6")) {
            const QString fl = readFile(tmp.path() + QStringLiteral("/src/partition_flash_gd32e23.c"));
            const QString cm = readFile(tmp.path() + QStringLiteral("/CMakeLists.txt"));
            QVERIFY2(fl.contains(QStringLiteral("FMC_CTL")), c.device);
            QVERIFY2(fl.contains(QStringLiteral("RT_WR(FMC_KEY, KEY, 0x45670123u);")), c.device);
            QVERIFY2(fl.contains(QStringLiteral("RT_WR(FMC_ADDR, AR, page);")), c.device);
            QVERIFY2(fl.contains(QStringLiteral("RT_OR(FMC_CTL, CR, RT_FLASH_CR_PER);")), c.device);
            QVERIFY2(fl.contains(QStringLiteral("RT_PROG_H(addr + i, v);")), c.device);
            QVERIFY2(fl.contains(QStringLiteral("#if !defined(MCUPACK_HOST_SIM)")), c.device);
            QVERIFY2(fl.contains(QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)")), c.device);
            QVERIFY2(cm.contains(QStringLiteral("src/partition_flash_gd32e23.c")), c.device);
        }
    }
    // F2 / GD32E23 双向细项断言（A32 实测位名，避免兜底回归）。
    {
        const QString f2 = mcupackRepoRoot() + QStringLiteral("/tools/Keil.STM32F2xx_DFP.2.9.0.pack");
        if (QFileInfo::exists(f2)) {
            QTemporaryDir tmp;
            QVERIFY(tmp.isValid());
            App::GenerationRequest req;
            req.packPath = f2;
            req.deviceName = QStringLiteral("STM32F207ZG");
            req.outputDir = tmp.path();
            req.kind = App::TemplateKind::Reg;
            req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
            req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
            req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
            req.partitions.partitions = smallLayout;
            req.partitions.activeImage = QStringLiteral("boot");
            const App::GenerationResult res = App::ProjectGenerator::generate(req);
            QVERIFY2(res.ok, qPrintable(res.message));
            const QString mainC = readFile(tmp.path() + QStringLiteral("/src/boot/main.c"));
            QVERIFY(mainC.contains(QStringLiteral("RCC->AHB1ENR = 0u;")));
            QVERIFY(mainC.contains(QStringLiteral("RCC->AHB3ENR = 0u;")));
            QVERIFY(!mainC.contains(QStringLiteral("RCC->AHBENR = 0u;")));
            // F2 归位独立家族：不再误生成 F1 专属 FLASH->AR 驱动。
            QVERIFY(!QFileInfo::exists(tmp.path()
                                       + QStringLiteral("/src/partition_flash_f1.c")));
        }
        const QString e23 = mcupackRepoRoot()
                            + QStringLiteral("/tools/GigaDevice.GD32E23x_DFP.2.6.0.pack");
        if (QFileInfo::exists(e23)) {
            QTemporaryDir tmp;
            QVERIFY(tmp.isValid());
            App::GenerationRequest req;
            req.packPath = e23;
            req.deviceName = QStringLiteral("GD32E230C8T6");
            req.outputDir = tmp.path();
            req.kind = App::TemplateKind::Reg;
            req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
            req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
            req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
            req.partitions.partitions = smallLayout;
            req.partitions.activeImage = QStringLiteral("boot");
            const App::GenerationResult res = App::ProjectGenerator::generate(req);
            QVERIFY2(res.ok, qPrintable(res.message));
            const QString mainC = readFile(tmp.path() + QStringLiteral("/src/boot/main.c"));
            QVERIFY(mainC.contains(QStringLiteral("RCU_AHBEN  = 0u;")));
            QVERIFY(mainC.contains(QStringLiteral("RCU_CTL0 &= (uint32_t)~(RCU_CTL0_HXTALEN | RCU_CTL0_CKMEN | RCU_CTL0_PLLEN);")));
            QVERIFY(!mainC.contains(QStringLiteral("RCU_CTL_IRC")));
        }
    }

    // A33：32 KB 小容量器件 5 目标双 BOOT 布局（BOOT/APP_A/BOOT2/APP_B/PARAM）
    // 的分区表、per-target CMake/map/ld、M0+ 无 VTOR 门槛与生成期告警回归。
    {
        const QString c0 = mcupackRepoRoot()
                           + QStringLiteral("/tools/Keil.STM32C0xx_DFP.1.0.0.pack");
        if (QFileInfo::exists(c0)) {
            QTemporaryDir tmp;
            QVERIFY(tmp.isValid());
            App::GenerationRequest req;
            req.packPath = c0;
            req.deviceName = QStringLiteral("STM32C031C6Tx");
            req.outputDir = tmp.path();
            req.kind = App::TemplateKind::Reg;
            req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
            req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
            req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
            req.partitions.partitions = {
                {QStringLiteral("BOOT"),  Domain::PartitionKind::Boot,  0x08000000u, 0x1000u},
                {QStringLiteral("APP_A"), Domain::PartitionKind::App,   0x08001000u, 0x2000u},
                {QStringLiteral("BOOT2"), Domain::PartitionKind::Boot,  0x08003000u, 0x1000u},
                {QStringLiteral("APP_B"), Domain::PartitionKind::App,   0x08004000u, 0x2000u},
                {QStringLiteral("PARAM"), Domain::PartitionKind::Param, 0x08006000u, 0x1000u}};
            req.partitions.activeImage = QStringLiteral("BOOT");
            const App::GenerationResult res = App::ProjectGenerator::generate(req);
            QVERIFY2(res.ok, qPrintable(res.message));
            const QString cm = readFile(tmp.path() + QStringLiteral("/CMakeLists.txt"));
            for (const char *stem : {"boot_a", "boot_b", "app_a", "app_b"}) {
                const QString s = QString::fromLatin1(stem);
                QVERIFY(cm.contains(QStringLiteral("add_executable(") + s));
                QVERIFY(cm.contains(QStringLiteral("-Wl,-Map=") + s
                                   + QStringLiteral(".map")));
                QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/ld/") + s
                                          + QStringLiteral(".ld")));
            }
            const QString pc = readFile(tmp.path() + QStringLiteral("/src/partitions.c"));
            QVERIFY(pc.contains(QStringLiteral("\"APP_B\", MCUPACK_PARTITION_KIND_APP, "
                                               "0x08004000u, 0x00002000u")));
            QVERIFY(!pc.contains(QStringLiteral("\"BOOT_A\"")));
            const QString bootMain = readFile(tmp.path() + QStringLiteral("/src/boot/main.c"));
            QVERIFY(bootMain.contains(QStringLiteral("#if defined(__VTOR_PRESENT)")));
            QVERIFY(!bootMain.contains(QStringLiteral("__set_FAULTMASK")));
            // A43：C0 已有内置 Flash 驱动（CR.PNB 页号 + 64 位双字），A25 告警不再触发。
            const QString fl = readFile(tmp.path() + QStringLiteral("/src/partition_flash_c0.c"));
            QVERIFY(fl.contains(QStringLiteral("RT_CR_PNB")));
            QVERIFY(cm.contains(QStringLiteral("src/partition_flash_c0.c")));
            bool hasVtorWarn = false;
            for (const QString &w : res.warnings) {
                QVERIFY2(!w.contains(QStringLiteral("暂无内置分区 Flash 驱动")), qPrintable(w));
                if (w.contains(QStringLiteral("无 VTOR")))
                    hasVtorWarn = true;
            }
            // C0 是 M0+（core_cm0plus.h 定义 __VTOR_PRESENT=1），只有 M0
            // 的 core_cm0.h 档案才打「无 VTOR」告警，此处须为 false。
            QVERIFY(!hasVtorWarn);
        }
    }

    // A34：国产/克隆家族（GD32F1x0 / Air001 / APM32E1 / SWM32）分区 boot_deinit
    // 真实寄存器体系双向断言（RCU_CTL0 / APBENR1/2 / RCM 位域 / SYS 门控）。
    struct A34Case {
        const char *device;
        const char *pack;
        bool zeroBase;
        const char *must;
        const char *mustNot;
    };
    const A34Case a34Cases[] = {
        {"GD32F103ZG",  "/tools/GigaDevice.GD32F10x_DFP.2.0.3.pack", false,
         "RCU_AHBEN  = 0u;", "RCC->"},
        {"GD32F130C8",  "/tools/GigaDevice.GD32F1x0_DFP.3.7.0.pack", false,
         "RCU_CTL0 |= RCU_CTL0_IRC8MEN;", "RCC->"},
        {"AIR001Dev",   "/tools/Keil.AIR001_DFP.1.1.0.pack",         false,
         "RCC->APBENR1 = 0u;", "RCC->APB1ENR"},
        {"APM32E103VE", "/tools/Geehy.APM32E1xx_DFP.1.0.4.pack",     false,
         "RCM->CTRL_B.HSIEN = 1u;", "RCC->"},
        {"SWM181xC",    "/tools/Synwit.SWM32_DFP.2.0.0.pack",        true,
         "SYS->CLKEN = 0u;", "RCC->"},
        {"SWM190xB",    "/tools/Synwit.SWM32_DFP.2.0.0.pack",        true,
         "SYS->CLKEN0 = 0u;", "RCC->"},
        {"SWM201x6",    "/tools/Synwit.SWM32_DFP.2.0.0.pack",        true,
         "SYS->CLKEN0 = 0u;", "RCC->"},
        {"SWM320xC",    "/tools/Synwit.SWM32_DFP.2.0.0.pack",        true,
         "SYS->CLKEN = 0u;", "RCC->"},
        {"SWM341xE",    "/tools/Synwit.SWM32_DFP.2.0.0.pack",        true,
         "SYS->CLKEN1 = 0u;", "RCC->"},
    };
    const QVector<Domain::MemoryPartition> zeroLayout = {
        {QStringLiteral("BOOT"), Domain::PartitionKind::Boot, 0x00000000u, 0x1000u},
        {QStringLiteral("APP"),  Domain::PartitionKind::App,  0x00001000u, 0x6000u}};
    for (const A34Case &c : a34Cases) {
        const QString cpack = mcupackRepoRoot() + QString::fromLatin1(c.pack);
        if (!QFileInfo::exists(cpack))
            continue;
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        App::GenerationRequest req;
        req.packPath = cpack;
        req.deviceName = QString::fromLatin1(c.device);
        req.outputDir = tmp.path();
        req.kind = App::TemplateKind::Reg;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
        req.partitions.partitions = c.zeroBase ? zeroLayout : smallLayout;
        req.partitions.activeImage = QStringLiteral("boot");
        const App::GenerationResult res = App::ProjectGenerator::generate(req);
        QVERIFY2(res.ok, qPrintable(res.message));
        const QString bootMain = readFile(tmp.path() + QStringLiteral("/src/boot/main.c"));
        QVERIFY2(bootMain.contains(QString::fromLatin1(c.must)), c.device);
        QVERIFY2(!bootMain.contains(QString::fromLatin1(c.mustNot)), c.device);
        // A42：GD32F10x/F1x0、APM32E1 克隆驱动 + AIR001 F0 风格驱动（smallLayout 含 Param）。
        // A53：克隆行加角色 ID 宏断言（key 列空 = PY32 体系独立模型，跳过）。
        const struct {
            const char *dev;
            const char *file;
            const char *reg;
            const char *ar;
            const char *key;
        } a42[] = {
            {"GD32F103ZG",  "partition_flash_gd32f10x.c", "FMC_CTL0",   "FMC_ADDR0", "FMC_KEY0"},
            {"GD32F130C8",  "partition_flash_gd32f1x0.c", "FMC_CTL",    "FMC_ADDR",  "FMC_KEY"},
            {"APM32E103VE", "partition_flash_apm32e1.c",  "FMC->CTRL2", "FMC->ADDR", "FMC->KEY"},
            {"AIR001Dev",   "partition_flash_air001.c",   "FLASH->CR",  nullptr,     nullptr},
        };
        for (const auto &d : a42) {
            if (QString::fromLatin1(c.device) != QLatin1String(d.dev))
                continue;
            const QString fl = readFile(tmp.path() + QStringLiteral("/src/")
                                        + QString::fromLatin1(d.file));
            const QString cm = readFile(tmp.path() + QStringLiteral("/CMakeLists.txt"));
            QVERIFY2(fl.contains(QLatin1String(d.reg)), d.dev);
            QVERIFY2(fl.contains(QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)")), d.dev);
            QVERIFY2(fl.contains(QStringLiteral("int mcupack_partition_flash_program(uint32_t addr,")), d.dev);
            QVERIFY2(cm.contains(QStringLiteral("src/") + QString::fromLatin1(d.file)), d.dev);
            if (d.key == nullptr)
                continue;
            QVERIFY2(fl.contains(QStringLiteral("RT_WR(%1, KEY, 0x45670123u);").arg(QLatin1String(d.key))), d.dev);
            QVERIFY2(fl.contains(QStringLiteral("RT_WR(%1, AR, page);").arg(QLatin1String(d.ar))), d.dev);
            QVERIFY2(fl.contains(QStringLiteral("RT_OR(%1, CR, RT_FLASH_CR_PER);").arg(QLatin1String(d.reg))), d.dev);
            QVERIFY2(fl.contains(QStringLiteral("RT_PROG_H(addr + i, v);")), d.dev);
            QVERIFY2(fl.contains(QStringLiteral("#if !defined(MCUPACK_HOST_SIM)")), d.dev);
        }
    }

    // A44：扇区擦系（ST F2/F4/F7 + GD32F4）分区 Flash 驱动——SN+SER+STRT 扇区擦、
    // PSIZE 字宽 + PG 32 位字编程；F7 STRT 后 __DSB()；GD32F4 bank1 SN 重映射
    //（CTL_SECTOR_NUMBER_* 常量）且寄存器走 FMC 宏式 REG32。
    // A54：扇区驱动寄存器访问走角色 ID 双路宏（RT_RD/WR/OR/AND/PROG_W/DSB）；
    // MCU 分支展开同语义，host 分支只传角色 ID（RT_REG_CR/SR/KEY）→ 四家族共用
    // 控制器模型（tests/host_sim/sim_partition_sector_drv.c）。
    {
        const struct {
            const char *device;
            const char *pack;
            const char *file;
            const char *must;
            const char *cr;
            const char *sr;
            const char *key;
        } a44[] = {
            {"STM32F207ZG", "/tools/Keil.STM32F2xx_DFP.2.9.0.pack",
             "partition_flash_f2.c", "FLASH->CR", "FLASH->CR", "FLASH->SR", "FLASH->KEYR"},
            {"STM32F407VG", "/tools/Keil.STM32F4xx_DFP.2.17.1.pack",
             "partition_flash_f4.c", "FLASH->CR", "FLASH->CR", "FLASH->SR", "FLASH->KEYR"},
            {"STM32F746ZG", "/tools/Keil.STM32F7xx_DFP.2.13.0.pack",
             "partition_flash_f7.c", "__DSB()", "FLASH->CR", "FLASH->SR", "FLASH->KEYR"},
            {"GD32F407ZG", "/tools/GigaDevice.GD32F4xx_DFP.3.5.0.pack",
             "partition_flash_gd32f4.c", "扇区 24..27 → SN 12..15", "FMC_CTL", "FMC_STAT", "FMC_KEY"},
        };
        for (const auto &c : a44) {
            const QString cpack = mcupackRepoRoot() + QString::fromLatin1(c.pack);
            if (!QFileInfo::exists(cpack))
                continue;
            QTemporaryDir tmp;
            QVERIFY(tmp.isValid());
            App::GenerationRequest req;
            req.packPath = cpack;
            req.deviceName = QString::fromLatin1(c.device);
            req.outputDir = tmp.path();
            req.kind = App::TemplateKind::Reg;
            req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
            req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
            req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
            req.partitions.partitions = smallLayout;
            req.partitions.activeImage = QStringLiteral("boot");
            const App::GenerationResult res = App::ProjectGenerator::generate(req);
            QVERIFY2(res.ok, qPrintable(res.message));
            const QString fl = readFile(tmp.path() + QStringLiteral("/src/")
                                        + QString::fromLatin1(c.file));
            // c.must 含中文（GD32F4 SN 重映射注释）：表是 const char*，必须按
            // UTF-8 解码——QLatin1String 会把多字节当 Latin-1 逐字节比较而错位。
            QVERIFY2(fl.contains(QString::fromUtf8(c.must)), c.device);
            QVERIFY2(fl.contains(QStringLiteral("RT_SN_MASK")), c.device);
            QVERIFY2(fl.contains(QStringLiteral("RT_PSIZE_WORD")), c.device);
            QVERIFY2(fl.contains(QStringLiteral("rt_sector_sn")), c.device);
            QVERIFY2(fl.contains(QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)")), c.device);
            QVERIFY2(fl.contains(QStringLiteral("int mcupack_partition_flash_program(uint32_t addr,")), c.device);
            // A54：双路宏与关键访问点（include 守卫 + 解锁/擦/写/清锁走角色 ID）
            const QString cr = QLatin1String(c.cr);
            const QString sr = QLatin1String(c.sr);
            QVERIFY2(fl.contains(QStringLiteral("#if !defined(MCUPACK_HOST_SIM)")), c.device);
            QVERIFY2(fl.contains(QStringLiteral("#define RT_RD(reg, id)     (reg)")), c.device);
            QVERIFY2(fl.contains(QStringLiteral("#define RT_WR(reg, id, v)  ((reg) = (v))")), c.device);
            QVERIFY2(fl.contains(QStringLiteral("#define RT_PROG_W(addr, v) (*(volatile uint32_t *)(uintptr_t)(addr) = (v))")), c.device);
            QVERIFY2(fl.contains(QStringLiteral("RT_WR(%1, KEY, 0x45670123u);").arg(QLatin1String(c.key))), c.device);
            QVERIFY2(fl.contains(QStringLiteral("RT_WR(%1, KEY, 0xCDEF89ABu);").arg(QLatin1String(c.key))), c.device);
            QVERIFY2(fl.contains(QStringLiteral("RT_WR(%1, CR, (RT_RD(%1, CR) & ~(RT_SN_MASK | RT_PSIZE_MASK))").arg(cr)), c.device);
            QVERIFY2(fl.contains(QStringLiteral("RT_OR(%1, CR, RT_CR_STRT);").arg(cr)), c.device);
            QVERIFY2(fl.contains(QStringLiteral("RT_WR(%1, CR, (RT_RD(%1, CR) & ~RT_PSIZE_MASK) | RT_PSIZE_WORD);").arg(cr)), c.device);
            QVERIFY2(fl.contains(QStringLiteral("RT_OR(%1, CR, RT_CR_PG);").arg(cr)), c.device);
            QVERIFY2(fl.contains(QStringLiteral("RT_AND(%1, CR, ~RT_CR_PG);").arg(cr)), c.device);
            QVERIFY2(fl.contains(QStringLiteral("RT_WR(%1, SR, stat & (RT_SR_EOP | RT_SR_ERRORS));").arg(sr)), c.device);
            QVERIFY2(fl.contains(QStringLiteral("RT_PROG_W(addr + i, v);")), c.device);
            // 原直接访问表达式不得残留（SR 清标志/置 SER/编程写内存）
            QVERIFY2(!fl.contains(QStringLiteral("%1 = stat & (RT_SR_EOP | RT_SR_ERRORS);").arg(sr)), c.device);
            QVERIFY2(!fl.contains(QStringLiteral("%1 |= RT_CR_SER;").arg(cr)), c.device);
            QVERIFY2(!fl.contains(QStringLiteral("*(volatile uint32_t *)(uintptr_t)(addr + i) = v;")), c.device);
            bool hasFlashWarn = false;
            for (const QString &w : res.warnings) {
                if (w.contains(QStringLiteral("暂无内置分区 Flash 驱动")))
                    hasFlashWarn = true;
            }
            QVERIFY2(!hasFlashWarn, c.device);
            const QString cm = readFile(tmp.path() + QStringLiteral("/CMakeLists.txt"));
            QVERIFY2(cm.contains(QStringLiteral("src/") + QString::fromLatin1(c.file)), c.device);
        }
        // 负向：F2/F4/GD32F4 无 __DSB()（F7 HAL 独有）；GD32F4 走 FMC 宏式而非 FLASH->。
        for (const auto &c : a44) {
            const QString cpack = mcupackRepoRoot() + QString::fromLatin1(c.pack);
            if (!QFileInfo::exists(cpack))
                continue;
            QTemporaryDir tmp;
            QVERIFY(tmp.isValid());
            App::GenerationRequest req;
            req.packPath = cpack;
            req.deviceName = QString::fromLatin1(c.device);
            req.outputDir = tmp.path();
            req.kind = App::TemplateKind::Reg;
            req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
            req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
            req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
            req.partitions.partitions = smallLayout;
            req.partitions.activeImage = QStringLiteral("boot");
            QVERIFY(App::ProjectGenerator::generate(req).ok);
            const QString fl = readFile(tmp.path() + QStringLiteral("/src/")
                                        + QString::fromLatin1(c.file));
            const bool isF7 = QString::fromLatin1(c.device).startsWith(QLatin1String("STM32F7"));
            const bool isGd = QString::fromLatin1(c.device).startsWith(QLatin1String("GD32F4"));
            QCOMPARE(fl.contains(QStringLiteral("__DSB()")), isF7);
            QCOMPARE(fl.contains(QStringLiteral("RT_DSB();")), isF7);
            QCOMPARE(fl.contains(QStringLiteral("FLASH->CR")), !isGd);
            QCOMPARE(fl.contains(QStringLiteral("FMC_CTL")), isGd);
        }
    }

    // A45：SWM32 七系列内置分区 Flash 驱动（FMC 直写 / SFC 串行 / IAP ROM 三模型），
    // 零基含 Param 布局（SWM 各家族 IROM1 均从 0x00000000 起）。
    {
        const QString swmPack = mcupackRepoRoot()
            + QStringLiteral("/tools/Synwit.SWM32_DFP.2.0.0.pack");
        if (QFileInfo::exists(swmPack)) {
            const QVector<Domain::MemoryPartition> swmLayout = {
                {QStringLiteral("BOOT"), Domain::PartitionKind::Boot, 0x00000000u, 0x1000u},
                {QStringLiteral("APP"), Domain::PartitionKind::App, 0x00001000u, 0x6000u},
                {QStringLiteral("PARAM"), Domain::PartitionKind::Param, 0x00007000u, 0x1000u}};
            struct A45Case {
                const char *device;
                const char *must;
                const char *mustNot;
            } a45[] = {
                {"SWM181xC", "0x51u", "FMC->ERASE"},
                {"SWM190xB", "SFC->CMD = 0x0Au", "FMC->ERASE"},
                {"SWM201x6", "(0xFFu << 24)", "SFC->CMD"},
                {"SWM211x8", "0x0B11FFACu", "SFC->CMD"},
                {"SWM260xB", "(1u << 31)", "SFC->CMD"},
                {"SWM320xC", "rt_iap_cache()", "SFC->CMD"},
                {"SWM341xE", "rt_iap_cache(FMC->CACHE", "SFC->CMD"},
            };
            for (const A45Case &c : a45) {
                QTemporaryDir tmp;
                QVERIFY(tmp.isValid());
                App::GenerationRequest req;
                req.packPath = swmPack;
                req.deviceName = QString::fromLatin1(c.device);
                req.outputDir = tmp.path();
                req.kind = App::TemplateKind::Reg;
                req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
                req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
                req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
                req.partitions.partitions = swmLayout;
                req.partitions.activeImage = QStringLiteral("boot");
                const App::GenerationResult res = App::ProjectGenerator::generate(req);
                QVERIFY2(res.ok, qPrintable(res.message));
                const QString file = QString::fromLatin1(c.device).left(6).toLower()
                                     + QStringLiteral(".c");
                const QString fl = readFile(tmp.path() + QStringLiteral("/src/partition_flash_")
                                            + file);
                const QString base = QString::fromLatin1(c.device).left(6).toLower();
                QVERIFY2(fl.contains(QStringLiteral("RT_FLASH_BASE    0x00000000u")), c.device);
                QVERIFY2(fl.contains(QString::fromUtf8(c.must)), c.device);
                QVERIFY2(!fl.contains(QString::fromUtf8(c.mustNot)), c.device);
                QVERIFY2(fl.contains(QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)")), c.device);
                QVERIFY2(fl.contains(QStringLiteral("int mcupack_partition_flash_program(uint32_t addr,")), c.device);
                bool hasFlashWarn = false;
                for (const QString &w : res.warnings)
                    if (w.contains(QStringLiteral("暂无内置分区 Flash 驱动")))
                        hasFlashWarn = true;
                QVERIFY2(!hasFlashWarn, c.device);
                const QString cm = readFile(tmp.path() + QStringLiteral("/CMakeLists.txt"));
                QVERIFY2(cm.contains(QStringLiteral("src/partition_flash_") + base
                                    + QStringLiteral(".c")), c.device);
            }
        }
    }

    // A46：ST L5/U5/H5/H7 内置分区 Flash 驱动——M33 非安全态（NSCR/NSSR/NSKEYR）
    // 与 H7 双 bank（独立 CR1/2、SR1/2、CCR1/2、KEYR1/2）两套模型互斥。
    {
        struct A46Case {
            const char *device;
            const char *pack;
            const char *key;
            const char *must;
            const char *mustNot;
        } a46[] = {
            {"STM32L552ZETxQ", "/tools/Keil.STM32L5xx_DFP.1.4.0.pack", "l5",
             "RT_DBANK_BIT    (1u << 22)", "FLASH->NSCCR"},
            {"STM32U575ZITxQ", "/tools/Keil.STM32U5xx_DFP.2.2.1.pack", "u5",
             "RT_DBANK_BIT    (1u << 21)", "FLASH->NSCCR"},
            {"STM32H563ZITxQ", "/tools/Keil.STM32H5xx_DFP.1.3.0.pack", "h5",
             "FLASH->NSCCR = stat & RT_SR_ERRORS", "RT_DBANK_BIT"},
            {"STM32H743ZGTx", "/tools/Keil.STM32H7xx_DFP.2.4.0.pack", "h7",
             "RT_BANK_SIZE    0x00100000u", "FLASH->NSCR"},
        };
        for (const A46Case &c : a46) {
            const QString cpack = mcupackRepoRoot() + QString::fromLatin1(c.pack);
            if (!QFileInfo::exists(cpack))
                continue;
            QTemporaryDir tmp;
            QVERIFY(tmp.isValid());
            App::GenerationRequest req;
            req.packPath = cpack;
            req.deviceName = QString::fromLatin1(c.device);
            req.outputDir = tmp.path();
            req.kind = App::TemplateKind::Reg;
            req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
            req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
            req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
            req.partitions.partitions = smallLayout;
            req.partitions.activeImage = QStringLiteral("boot");
            const App::GenerationResult res = App::ProjectGenerator::generate(req);
            QVERIFY2(res.ok, qPrintable(res.message));
            const QString fl = readFile(tmp.path() + QStringLiteral("/src/partition_flash_")
                                        + QString::fromLatin1(c.key) + QStringLiteral(".c"));
            QVERIFY2(fl.contains(QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)")), c.device);
            QVERIFY2(fl.contains(QStringLiteral("int mcupack_partition_flash_program(uint32_t addr,")), c.device);
            QVERIFY2(fl.contains(QString::fromUtf8(c.must)), c.device);
            QVERIFY2(!fl.contains(QString::fromUtf8(c.mustNot)), c.device);
            bool hasFlashWarn = false;
            for (const QString &w : res.warnings)
                if (w.contains(QStringLiteral("暂无内置分区 Flash 驱动")))
                    hasFlashWarn = true;
            QVERIFY2(!hasFlashWarn, c.device);
            const QString cm = readFile(tmp.path() + QStringLiteral("/CMakeLists.txt"));
            QVERIFY2(cm.contains(QStringLiteral("src/partition_flash_")
                                + QString::fromLatin1(c.key) + QStringLiteral(".c")), c.device);
        }
    }

    // A48：参数区双槽擦除单元与布局几何对齐——槽距按内置 Flash 驱动擦除单元
    // 生成；不满足「起址对齐且容量 ≥ 2×擦除单元」时置 GEOM_OK 0 + 人话告警，
    // 运行期写路径安全拒绝擦写，防擦掉相邻 Boot/App 或双槽同扇区。
    {
        const QVector<Domain::MemoryPartition> zeroSmallLayout = {
            {QStringLiteral("boot"), Domain::PartitionKind::Boot, 0x00000000u, 0x1000u},
            {QStringLiteral("app"), Domain::PartitionKind::App, 0x00001000u, 0x6000u},
            {QStringLiteral("param"), Domain::PartitionKind::Param, 0x00007000u, 0x1000u}};
        const QVector<Domain::MemoryPartition> zeroHcLayout = {
            {QStringLiteral("boot"), Domain::PartitionKind::Boot, 0x00000000u, 0x8000u},
            {QStringLiteral("app"), Domain::PartitionKind::App, 0x00008000u, 0x68000u},
            {QStringLiteral("param"), Domain::PartitionKind::Param, 0x00070000u, 0x8000u}};
        struct A48Case {
            const char *device;
            const char *pack;
            const QVector<Domain::MemoryPartition> *layout;
            quint32 unit;
            bool safe;
        } a48[] = {
            {"STM32H743ZGTx", "/tools/Keil.STM32H7xx_DFP.2.4.0.pack", &smallLayout,
             131072u, false},
            {"HC32F460JETA", "/tools/HDSC.HC32F460.1.0.7.pack", &zeroHcLayout,
             8192u, true},
            {"STM32F030R8Tx", "/tools/Keil.STM32F0xx_DFP.2.1.1.pack", &smallLayout,
             2048u, true},
            {"CW32F030C8", "/tools/WHXY.CW32F030_DFP.1.0.5.pack", &zeroSmallLayout,
             512u, true},
            {"CH32F103C8", "/tools/Keil.WCH32F1xx_DFP.1.0.2.pack", &smallLayout,
             128u, true},
        };
        for (const A48Case &c : a48) {
            const QString cpack = mcupackRepoRoot() + QString::fromLatin1(c.pack);
            if (!QFileInfo::exists(cpack))
                continue;
            QTemporaryDir tmp;
            QVERIFY(tmp.isValid());
            App::GenerationRequest req;
            req.packPath = cpack;
            req.deviceName = QString::fromLatin1(c.device);
            req.outputDir = tmp.path();
            req.kind = App::TemplateKind::Reg;
            req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
            req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
            req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
            req.partitions.partitions = *c.layout;
            req.partitions.activeImage = QStringLiteral("boot");
            const App::GenerationResult res = App::ProjectGenerator::generate(req);
            QVERIFY2(res.ok, qPrintable(res.message));
            const QString h = readFile(tmp.path() + QStringLiteral("/src/partitions.h"));
            const QString s = readFile(tmp.path() + QStringLiteral("/src/partition_store.c"));
            QVERIFY2(h.contains(QStringLiteral("#define MCUPACK_RT_ERASE_UNIT %1u")
                                .arg(c.unit)), c.device);
            QVERIFY2(h.contains(QStringLiteral("#define MCUPACK_RT_PARAM_GEOM_OK %1")
                                .arg(c.safe ? QStringLiteral("1") : QStringLiteral("0"))),
                     c.device);
            QCOMPARE(h.contains(QStringLiteral("#define MCUPACK_RT_SLOT_SIZE %1u")
                                .arg(c.unit)), c.safe);
            bool geomWarn = false;
            for (const QString &w : res.warnings)
                if (w.contains(QStringLiteral("擦除单元为"))
                    && w.contains(QStringLiteral("参数区写入已安全禁用")))
                    geomWarn = true;
            QCOMPARE(geomWarn, !c.safe);
            QVERIFY2(s.contains(QStringLiteral("A48：参数区与 Flash 擦除单元不匹配")), c.device);
        }
        // H7 合规大布局：参数区 256KB 且按 128KB 对齐 → 槽距抬至 128KB，无告警
        {
            const QString h7pack = mcupackRepoRoot()
                + QStringLiteral("/tools/Keil.STM32H7xx_DFP.2.4.0.pack");
            if (QFileInfo::exists(h7pack)) {
                QTemporaryDir tmp;
                QVERIFY(tmp.isValid());
                App::GenerationRequest req;
                req.packPath = h7pack;
                req.deviceName = QStringLiteral("STM32H743ZGTx");
                req.outputDir = tmp.path();
                req.kind = App::TemplateKind::Reg;
                req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
                req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
                req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
                req.partitions.partitions = {
                    {QStringLiteral("boot"), Domain::PartitionKind::Boot, 0x08000000u, 0x20000u},
                    {QStringLiteral("app"), Domain::PartitionKind::App, 0x08020000u, 0xA0000u},
                    {QStringLiteral("param"), Domain::PartitionKind::Param, 0x080C0000u, 0x40000u}};
                req.partitions.activeImage = QStringLiteral("boot");
                const App::GenerationResult res = App::ProjectGenerator::generate(req);
                QVERIFY2(res.ok, qPrintable(res.message));
                const QString h = readFile(tmp.path() + QStringLiteral("/src/partitions.h"));
                QVERIFY(h.contains(QStringLiteral("#define MCUPACK_RT_ERASE_UNIT 131072u")));
                QVERIFY(h.contains(QStringLiteral("#define MCUPACK_RT_SLOT_SIZE 131072u")));
                QVERIFY(h.contains(QStringLiteral("#define MCUPACK_RT_PARAM_GEOM_OK 1")));
                for (const QString &w : res.warnings)
                    QVERIFY2(!w.contains(QStringLiteral("参数区写入已安全禁用")), qPrintable(w));
            }
        }
        // F1 零回归：仍用编译期 #if 2048/1024，无 ERASE_UNIT/GEOM_OK，无几何告警
        {
            const QString f1pack = f1Pack();
            if (QFileInfo::exists(f1pack)) {
                QTemporaryDir tmp;
                QVERIFY(tmp.isValid());
                App::GenerationRequest req;
                req.packPath = f1pack;
                req.deviceName = QStringLiteral("STM32F103ZET6");
                req.outputDir = tmp.path();
                req.kind = App::TemplateKind::Reg;
                req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
                req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
                req.cmsisIncludeDir = cmsisInclude();
                req.partitions.partitions = smallLayout;
                req.partitions.activeImage = QStringLiteral("boot");
                const App::GenerationResult res = App::ProjectGenerator::generate(req);
                QVERIFY2(res.ok, qPrintable(res.message));
                const QString h = readFile(tmp.path() + QStringLiteral("/src/partitions.h"));
                QVERIFY(h.contains(QStringLiteral("#define MCUPACK_RT_SLOT_SIZE 2048u")));
                QVERIFY(!h.contains(QStringLiteral("MCUPACK_RT_ERASE_UNIT")));
                QVERIFY(!h.contains(QStringLiteral("MCUPACK_RT_PARAM_GEOM_OK")));
                for (const QString &w : res.warnings)
                    QVERIFY2(!w.contains(QStringLiteral("参数区写入已安全禁用")), qPrintable(w));
            }
        }
    }

    // A49：扇区擦系变长扇区几何——A48 仅按最小擦除单元（seg1）校验会把落在
    // 64/128/256KB 大扇区内的 PARAM 误判为安全；现按扇区图求槽 0/槽 1 的真实
    // 扇区，槽距取所在扇区大小。
    {
        struct A49Case {
            const char *device;
            const char *pack;
            quint32 paramStart;
            quint32 paramSize;
            quint32 unit;
            quint32 slot;
            bool safe;
        } a49[] = {
            // F4：32KB PARAM 落在 64KB 扇区（0x08010000 起）——旧校验误判安全
            {"STM32F407VE", "/tools/Keil.STM32F4xx_DFP.2.17.1.pack",
             0x08010000u, 0x8000u, 16384u, 0u, false},
            // F4：PARAM 256KB 占 0x08020000 起两个 128KB 扇区 → 安全，槽距 128KB
            {"STM32F407VE", "/tools/Keil.STM32F4xx_DFP.2.17.1.pack",
             0x08020000u, 0x40000u, 16384u, 131072u, true},
            // F2：16KB 最小单元 + 64KB 扇区，32KB PARAM 落在 64KB 扇区内
            {"STM32F207ZG", "/tools/Keil.STM32F2xx_DFP.2.9.0.pack",
             0x08010000u, 0x8000u, 16384u, 0u, false},
            // F7：PARAM 256KB 落在 256KB 扇区（0x08080000 起）只够一槽 → 不安全
            {"STM32F746ZG", "/tools/Keil.STM32F7xx_DFP.2.13.0.pack",
             0x08080000u, 0x40000u, 32768u, 0u, false},
            // F7：PARAM 512KB 占 0x08040000 起两个 256KB 扇区 → 安全，槽距 256KB
            {"STM32F746ZG", "/tools/Keil.STM32F7xx_DFP.2.13.0.pack",
             0x08040000u, 0x80000u, 32768u, 262144u, true},
            // GD32F4：128KB 扇区双槽合规
            {"GD32F407ZG", "/tools/GigaDevice.GD32F4xx_DFP.3.5.0.pack",
             0x08020000u, 0x40000u, 16384u, 131072u, true},
        };
        for (const A49Case &c : a49) {
            const QString cpack = mcupackRepoRoot() + QString::fromLatin1(c.pack);
            if (!QFileInfo::exists(cpack))
                continue;
            QTemporaryDir tmp;
            QVERIFY(tmp.isValid());
            App::GenerationRequest req;
            req.packPath = cpack;
            req.deviceName = QString::fromLatin1(c.device);
            req.outputDir = tmp.path();
            req.kind = App::TemplateKind::Reg;
            req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
            req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
            req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
            req.partitions.partitions = {
                {QStringLiteral("boot"), Domain::PartitionKind::Boot, 0x08000000u, 0x8000u},
                {QStringLiteral("app"), Domain::PartitionKind::App,
                 0x08008000u, c.paramStart - 0x08008000u},
                {QStringLiteral("param"), Domain::PartitionKind::Param,
                 c.paramStart, c.paramSize}};
            req.partitions.activeImage = QStringLiteral("boot");
            const App::GenerationResult res = App::ProjectGenerator::generate(req);
            QVERIFY2(res.ok, qPrintable(res.message));
            const QString h = readFile(tmp.path() + QStringLiteral("/src/partitions.h"));
            QVERIFY2(h.contains(QStringLiteral("#define MCUPACK_RT_ERASE_UNIT %1u")
                                .arg(c.unit)), c.device);
            QVERIFY2(h.contains(QStringLiteral("#define MCUPACK_RT_PARAM_GEOM_OK %1")
                                .arg(c.safe ? QStringLiteral("1") : QStringLiteral("0"))),
                     c.device);
            if (c.safe) {
                QVERIFY2(h.contains(QStringLiteral("#define MCUPACK_RT_SLOT_SIZE %1u")
                                    .arg(c.slot)), c.device);
                QVERIFY2(h.contains(QStringLiteral("所在扇区 %1 字节（最小擦除单元 %2 字节）")
                                    .arg(c.slot).arg(c.unit)), c.device);
            } else {
                QVERIFY2(!h.contains(QStringLiteral("#define MCUPACK_RT_SLOT_SIZE %1u")
                                     .arg(c.paramSize)), c.device);
            }
            bool geomWarn = false;
            for (const QString &w : res.warnings)
                if (w.contains(QStringLiteral("擦除单元为"))
                    && w.contains(QStringLiteral("参数区写入已安全禁用")))
                    geomWarn = true;
            QCOMPARE(geomWarn, !c.safe);
        }
    }

    // A50：partition_store.c 主机语义仿真守卫——MCUPACK_HOST_SIM 分支只服务
    // tests/host_sim -Partition（x86 无 Cortex-M 汇编 / 无 __attribute__((weak))）；
    // MCU 方言（GCC/AC6/IAR）不定义该宏，原内联汇编与弱符号钩子必须原样保留。
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        App::GenerationRequest req;
        req.packPath = mcupackRepoRoot() + QStringLiteral("/tests/data/packs/mini-f1.pack");
        req.deviceName = QStringLiteral("STM32F103ZET6");
        req.outputDir = tmp.path();
        req.kind = App::TemplateKind::Reg;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
        req.partitions.partitions = {
            {QStringLiteral("BOOT"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u},
            {QStringLiteral("APP"), Domain::PartitionKind::App, 0x08004000u, 0x78000u},
            {QStringLiteral("PARAM"), Domain::PartitionKind::Param, 0x0807C000u, 0x4000u}};
        req.partitions.activeImage = QStringLiteral("BOOT");
        const App::GenerationResult res = App::ProjectGenerator::generate(req);
        QVERIFY2(res.ok, qPrintable(res.message));
        const QString s = readFile(tmp.path() + QStringLiteral("/src/partition_store.c"));
        QVERIFY(s.contains(QStringLiteral("#if defined(MCUPACK_HOST_SIM)")));
        QVERIFY(s.contains(QStringLiteral("#ifndef MCUPACK_HOST_SIM   /* A50")));
        QVERIFY(s.contains(QStringLiteral("__asm volatile (\"mrs %0, primask\"")));
        QVERIFY(s.contains(QStringLiteral("__attribute__((weak)) int mcupack_partition_flash_erase")));
        const int hostAt = s.indexOf(QStringLiteral("static uint32_t rt_primask_get(void) { return 0u; }"));
        const int armAt = s.indexOf(QStringLiteral("__asm volatile (\"mrs %0, primask\""));
        QVERIFY2(hostAt > 0 && armAt > hostAt, qPrintable(s.left(4000)));
        // 守卫后的 ARM 分支与 weak 钩子都必须仍在 #else/#ifndef 的同一 #endif 之前闭合
        QVERIFY(s.count(QStringLiteral("#endif")) >= 4);
    }

    // A51：扇区擦系槽所在扇区宏——只有「槽所在扇区 > 最小擦除单元」的安全布局才
    // 输出 MCUPACK_RT_SLOT_SECTOR（host_sim -Partition 据此按扇区取整建模擦除）；
    // 均匀页系族（槽距 == 擦除单元）、不安全布局与 F1 均不得输出（零回归 + 不误导）。
    {
        struct A51Case {
            const char *device;
            const char *pack;
            quint32 paramStart;
            quint32 paramSize;
            quint32 unit;
            quint32 slot;
            bool sector;
        } a51[] = {
            {"STM32F407VE", "/tools/Keil.STM32F4xx_DFP.2.17.1.pack",
             0x08020000u, 0x40000u, 16384u, 131072u, true},
            {"STM32F746ZG", "/tools/Keil.STM32F7xx_DFP.2.13.0.pack",
             0x08040000u, 0x80000u, 32768u, 262144u, true},
            {"GD32F407ZG", "/tools/GigaDevice.GD32F4xx_DFP.3.5.0.pack",
             0x08020000u, 0x40000u, 16384u, 131072u, true},
            // F4：32KB PARAM 落 64KB 扇区（不安全）→ 不输出
            {"STM32F407VE", "/tools/Keil.STM32F4xx_DFP.2.17.1.pack",
             0x08010000u, 0x8000u, 16384u, 0u, false},
            // F0：2KB 均匀页，槽距 == 擦除单元 → 不输出
            {"STM32F030R8Tx", "/tools/Keil.STM32F0xx_DFP.2.1.1.pack",
             0x0800B000u, 0x4000u, 2048u, 2048u, false},
        };
        for (const A51Case &c : a51) {
            const QString cpack = mcupackRepoRoot() + QString::fromLatin1(c.pack);
            if (!QFileInfo::exists(cpack))
                continue;
            QTemporaryDir tmp;
            QVERIFY(tmp.isValid());
            App::GenerationRequest req;
            req.packPath = cpack;
            req.deviceName = QString::fromLatin1(c.device);
            req.outputDir = tmp.path();
            req.kind = App::TemplateKind::Reg;
            req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
            req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
            req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
            req.partitions.partitions = {
                {QStringLiteral("boot"), Domain::PartitionKind::Boot, 0x08000000u, 0x8000u},
                {QStringLiteral("app"), Domain::PartitionKind::App,
                 0x08008000u, c.paramStart - 0x08008000u},
                {QStringLiteral("param"), Domain::PartitionKind::Param,
                 c.paramStart, c.paramSize}};
            req.partitions.activeImage = QStringLiteral("boot");
            const App::GenerationResult res = App::ProjectGenerator::generate(req);
            QVERIFY2(res.ok, qPrintable(res.message));
            const QString h = readFile(tmp.path() + QStringLiteral("/src/partitions.h"));
            if (c.slot != 0u)
                QVERIFY2(h.contains(QStringLiteral("#define MCUPACK_RT_SLOT_SIZE %1u").arg(c.slot)),
                         c.device);
            if (c.sector) {
                QVERIFY2(h.contains(QStringLiteral("#define MCUPACK_RT_SLOT_SECTOR %1u")
                                    .arg(c.slot)), c.device);
                QVERIFY2(h.indexOf(QStringLiteral("#define MCUPACK_RT_SLOT_SIZE"))
                             < h.indexOf(QStringLiteral("#define MCUPACK_RT_SLOT_SECTOR")),
                         c.device);
            } else {
                QVERIFY2(!h.contains(QStringLiteral("MCUPACK_RT_SLOT_SECTOR")), c.device);
            }
            QVERIFY2(h.contains(QStringLiteral("#define MCUPACK_RT_ERASE_UNIT %1u").arg(c.unit)),
                     c.device);
        }
        // F1 零回归：同样不得出现 SLOT_SECTOR
        {
            const QString f1pack = f1Pack();
            if (QFileInfo::exists(f1pack)) {
                QTemporaryDir tmp;
                QVERIFY(tmp.isValid());
                App::GenerationRequest req;
                req.packPath = f1pack;
                req.deviceName = QStringLiteral("STM32F103ZET6");
                req.outputDir = tmp.path();
                req.kind = App::TemplateKind::Reg;
                req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
                req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
                req.cmsisIncludeDir = cmsisInclude();
                req.partitions.partitions = smallLayout;
                req.partitions.activeImage = QStringLiteral("boot");
                const App::GenerationResult res = App::ProjectGenerator::generate(req);
                QVERIFY2(res.ok, qPrintable(res.message));
                const QString h = readFile(tmp.path() + QStringLiteral("/src/partitions.h"));
                QVERIFY(!h.contains(QStringLiteral("MCUPACK_RT_SLOT_SECTOR")));
            }
        }
    }

    // A52：F1 驱动寄存器访问双路宏——MCU 分支直访外设（展开后与原直接访问同
    // 语义），host 仿真（MCUPACK_HOST_SIM）经 flash_ctl_* 控制器模型；原直接
    // 访问表达式必须已被包裹（驱动寄存器序列由 -PartitionDrv 在 PC 上真跑）。
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        App::GenerationRequest req;
        req.packPath = mcupackRepoRoot() + QStringLiteral("/tests/data/packs/mini-f1.pack");
        req.deviceName = QStringLiteral("STM32F103ZET6");
        req.outputDir = tmp.path();
        req.kind = App::TemplateKind::Reg;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
        req.partitions.partitions = {
            {QStringLiteral("BOOT"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u},
            {QStringLiteral("APP"), Domain::PartitionKind::App, 0x08004000u, 0x78000u},
            {QStringLiteral("PARAM"), Domain::PartitionKind::Param, 0x0807C000u, 0x4000u}};
        req.partitions.activeImage = QStringLiteral("BOOT");
        const App::GenerationResult res = App::ProjectGenerator::generate(req);
        QVERIFY2(res.ok, qPrintable(res.message));
        const QString s = readFile(tmp.path() + QStringLiteral("/src/partition_flash_f1.c"));
        // 器件头 include 随 MCU 分支条件化：host 仿真 TU 不依赖厂商器件头
        const int incGuard = s.indexOf(QStringLiteral("#if !defined(MCUPACK_HOST_SIM)"));
        QVERIFY2(incGuard > 0, qPrintable(s.left(2000)));
        QVERIFY2(s.indexOf(QStringLiteral("#include \"stm32f10x.h\""), incGuard) > incGuard,
                 qPrintable(s.left(2000)));
        // 双路宏：host 在前（模型路由，只展开寄存器角色 ID），MCU 在 #else（直访展开）
        const int hostAt = s.indexOf(QStringLiteral("#if defined(MCUPACK_HOST_SIM)"));
        const int elseAt = s.indexOf(QStringLiteral("#else"), hostAt);
        QVERIFY2(hostAt > 0 && elseAt > hostAt, qPrintable(s.left(4000)));
        QVERIFY(s.contains(QStringLiteral("enum { RT_REG_CR = 1, RT_REG_SR, RT_REG_AR, RT_REG_KEY };")));
        QVERIFY(s.contains(QStringLiteral("uint32_t flash_ctl_rd(unsigned reg);")));
        QVERIFY(s.contains(QStringLiteral("int flash_ctl_prog_hword(uint32_t addr, uint16_t v);")));
        QVERIFY(s.contains(QStringLiteral("int flash_ctl_prog_word(uint32_t addr, uint32_t v);")));
        QVERIFY(s.contains(QStringLiteral("#define RT_RD(reg, id)     (reg)")));
        QVERIFY(s.contains(QStringLiteral("#define RT_WR(reg, id, v)  ((reg) = (v))")));
        QVERIFY(s.contains(QStringLiteral("#define RT_OR(reg, id, v)  ((reg) |= (v))")));
        QVERIFY(s.contains(QStringLiteral("#define RT_AND(reg, id, v) ((reg) &= (v))")));
        QVERIFY(s.contains(
            QStringLiteral("#define RT_PROG_H(addr, v) (*(volatile uint16_t *)(uintptr_t)(addr) = (v))")));
        QVERIFY(s.contains(
            QStringLiteral("#define RT_PROG_W(addr, v) (*(volatile uint32_t *)(uintptr_t)(addr) = (v))")));
        // 访问点全部走宏（关键序列在 -PartitionDrv 的控制器模型下真跑）
        QVERIFY(s.contains(QStringLiteral("RT_WR(FLASH->KEYR, KEY, 0x45670123u);")));
        QVERIFY(s.contains(QStringLiteral("RT_WR(FLASH->KEYR, KEY, 0xCDEF89ABu);")));
        QVERIFY(s.contains(QStringLiteral("RT_WR(FLASH->AR, AR, page);")));
        QVERIFY(s.contains(QStringLiteral("RT_OR(FLASH->CR, CR, RT_FLASH_CR_STRT);")));
        QVERIFY(s.contains(QStringLiteral("RT_PROG_H(addr + i, half);")));
        // 原直接访问表达式不得残留
        QVERIFY(!s.contains(QStringLiteral("while (FLASH->SR &")));
        QVERIFY(!s.contains(QStringLiteral("FLASH->AR = page")));
        QVERIFY(!s.contains(
            QStringLiteral("*(volatile uint16_t *)(uintptr_t)(addr + i) = half")));
        QVERIFY(!s.contains(QStringLiteral("FLASH->CR |= RT_FLASH_CR_PER;")));
    }

    // A35：零基 32 KB OTA 三目标（SWM201x6）分区表、per-target ld 与 __MCUPACK_ACTIVE_BASE
    // 锚点；同时守 D42+A35 保留符号名在生成期被拦下（不得产出 __STACK_SIZE 二次定义）。
    {
        const QString swmPack = mcupackRepoRoot() + QStringLiteral("/tools/Synwit.SWM32_DFP.2.0.0.pack");
        if (QFileInfo::exists(swmPack)) {
            QTemporaryDir tmp;
            QVERIFY(tmp.isValid());
            App::GenerationRequest req;
            req.packPath = swmPack;
            req.deviceName = QStringLiteral("SWM201x6");
            req.outputDir = tmp.path();
            req.kind = App::TemplateKind::Reg;
            req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
            req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
            req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
            req.partitions.partitions = {
                {QStringLiteral("BOOT"),  Domain::PartitionKind::Boot,  0x00000000u, 0x1000u},
                {QStringLiteral("OTA_A"), Domain::PartitionKind::App,   0x00001000u, 0x3000u},
                {QStringLiteral("OTA_B"), Domain::PartitionKind::App,   0x00004000u, 0x3000u},
                {QStringLiteral("PARAM"), Domain::PartitionKind::Param, 0x00007000u, 0x1000u}};
            req.partitions.activeImage = QStringLiteral("BOOT");
            const App::GenerationResult res = App::ProjectGenerator::generate(req);
            QVERIFY2(res.ok, qPrintable(res.message));
            struct StemAnchor { const char *stem; const char *anchor; };
            const StemAnchor anchors[] = {
                {"boot", "__BOOT_BASE"}, {"app_a", "__OTA_A_BASE"}, {"app_b", "__OTA_B_BASE"}};
            for (const StemAnchor &sa : anchors) {
                const QString ld = readFile(tmp.path() + QStringLiteral("/ld/")
                                           + QString::fromLatin1(sa.stem) + QStringLiteral(".ld"));
                QVERIFY(ld.contains(QStringLiteral("__OTA_A_BASE = 0x00001000;")));
                QVERIFY(ld.contains(QStringLiteral("__OTA_B_BASE = 0x00004000;")));
                QVERIFY(ld.contains(QStringLiteral("__MCUPACK_ACTIVE_BASE = ")
                                   + QString::fromLatin1(sa.anchor) + QStringLiteral(";")));
                QCOMPARE(ld.count(QStringLiteral("__STACK_SIZE =")), 1);
            }
            QVERIFY(readFile(tmp.path() + QStringLiteral("/src/boot/main.c"))
                        .contains(QStringLiteral("SYS->CLKEN0 = 0u;")));
            // 保留符号名：GNU ld 允许重定义，会静默改写栈尺寸/VTOR 锚点，须在校验期拒绝。
            App::GenerationRequest bad = req;
            bad.force = true;
            QVERIFY(!bad.partitions.partitions.isEmpty());
            bad.partitions.partitions.first().name = QStringLiteral("STACK");
            bad.partitions.activeImage = QStringLiteral("STACK");
            const App::GenerationResult badRes = App::ProjectGenerator::generate(bad);
            QVERIFY2(!badRes.ok, "STACK partition name must be rejected");
            QVERIFY2(badRes.message.contains(QStringLiteral("STACK")), qPrintable(badRes.message));
        }
    }

    // A36：第二批国产/克隆家族分区多目标按真实设备头参数化 boot_deinit 与 GPIO LED
    // 寄存器；boot_deinit 已拆到独立 TU（800 行护栏），改此处不影响主 TU 行数。
    {
        struct A36Case {
            const char *device;
            const char *pack;
            bool zeroBase;
            const char *must;
            const char *mustNot;
            const char *appMust;
        };
        const A36Case a36Cases[] = {
            {"-AT32F403CCT6", "/tools/ArteryTek.AT32F403_DFP.2.1.6.pack", false,
             "CRM->ctrl_bit.hicken = 1u;", "RCC->", "LED_PORT->odt"},
            {"APM32F103RC",  "/tools/Geehy.APM32F1xx_DFP.1.2.0.pack",     false,
             "RCM->CTRL_B.PLL1EN = 0u;", "RCC->", "LED_PORT->ODATA"},
            {"GD32F303CB",   "/tools/GigaDevice.GD32F30x_DFP.2.2.1.pack", false,
             "RCU_AHBEN  = 0u;", "RCC->", ""},
            {"HK32F103RCT6", "/tools/HKMicroChip.HK32F103xxxxA_DFP.1.0.1.pack", false,
             "RCC->AHBENR = 0u;", "", ""},
            {"AIR32F103VE",  "/tools/Keil.AIR32F103_DFP.1.1.6.pack",      false,
             "RCC->AHBENR = 0u;", "", ""},
            {"CH32F103C8",   "/tools/Keil.WCH32F1xx_DFP.1.0.2.pack",      false,
             "RCC->AHBPCENR = 0u;", "RCC_CR_HSION", "LED_PORT->OUTDR"},
            {"CH32F203C8",   "/tools/Keil.WCH32F2xx_DFP.1.0.3.pack",      false,
             "RCC->CFGR0 = 0u;", "RCC_CR_HSION", "LED_PORT->OUTDR"},
            {"MM32F103CBT",  "/tools/MindMotion.MM32F103x8xB_DFP.1.4.8.pack", false,
             "RCC->AHBENR = 0u;", "", ""},
            {"N32G430C8L7",  "/tools/NSING.N32G430_DFP.1.1.1.pack",       false,
             "RCC->AHBPCLKEN = 0u;", "RCC_CR_HSION", ""},
            {"CW32F030C8",   "/tools/WHXY.CW32F030_DFP.1.0.5.pack",       true,
             "CW_SYSCTRL->CR0 = 0x5A5A0000u;", "RCC->", ""},
            // A37：PY32F0xx 是 F0 风格门控 + IOPENR + AHBENR 保 FLASHEN；
            // py32f003 无 PLL（头无 RCC_CR_PLLON/PLLRDY），030/040 有 System PLL。
            {"PY32F030x8",   "/tools/Puya.PY32F0xx_DFP.1.2.8.pack",       false,
             "RCC->AHBENR = RCC_AHBENR_FLASHEN;", "RCC->APB1ENR", "LED_PORT->ODR"},
            {"PY32F003x8",   "/tools/Puya.PY32F0xx_DFP.1.2.8.pack",       false,
             "RCC->APBENR1 = 0u;", "RCC_CR_PLLON", ""},
            {"PY32F040Cx8",  "/tools/Puya.PY32F0xx_DFP.1.2.8.pack",       false,
             "RCC->APBENR2 = 0u;", "RCC->APB2ENR", ""},
        };
        for (const A36Case &c : a36Cases) {
            const QString cpack = mcupackRepoRoot() + QString::fromLatin1(c.pack);
            if (!QFileInfo::exists(cpack))
                continue;
            QTemporaryDir tmp;
            QVERIFY(tmp.isValid());
            App::GenerationRequest req;
            req.packPath = cpack;
            req.deviceName = QString::fromLatin1(c.device);
            req.outputDir = tmp.path();
            req.kind = App::TemplateKind::Reg;
            req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
            req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
            req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
            req.ledPort = QStringLiteral("A");
            req.ledPin = 5;
            req.partitions.partitions = c.zeroBase ? zeroLayout : smallLayout;
            req.partitions.activeImage = QStringLiteral("boot");
            const App::GenerationResult res = App::ProjectGenerator::generate(req);
            QVERIFY2(res.ok, qPrintable(res.message));
            const QString bootMain = readFile(tmp.path() + QStringLiteral("/src/boot/main.c"));
            QVERIFY2(bootMain.contains(QString::fromLatin1(c.must)), c.device);
            if (c.mustNot[0])
                QVERIFY2(!bootMain.contains(QString::fromLatin1(c.mustNot)), c.device);
            if (c.appMust[0]) {
                const QString appMain = readFile(tmp.path() + QStringLiteral("/src/app/main.c"));
                QVERIFY2(appMain.contains(QString::fromLatin1(c.appMust)), c.device);
            }
            // AT32 需在 boot/main.c 显式包含 CRM 指针宏头（主头只给 CRM_BASE）。
            if (QString::fromLatin1(c.device) == QStringLiteral("-AT32F403CCT6"))
                QVERIFY(bootMain.contains(QStringLiteral("#include \"at32f403_crm.h\"")));
            // A39/A40：F1 克隆与 PY32 家族生成内置分区 Flash 驱动（强符号覆盖 save 弱钩子）。
            // A53：key/word 列——寄存器访问已统一为角色 ID 双路宏（RT_WR(<key>, KEY, …)），
            // 编程访存走 RT_PROG_H（半字）/ RT_PROG_W（N32G430 32 位字）；PY32 独立模型
            //（SER + 写 0xFF 扇区擦）不在 F1 宏体系内，key 列置空跳过宏断言。
            const struct {
                const char *dev;
                const char *file;
                const char *reg;   // CR 表达式
                const char *ar;    // 擦除地址寄存器表达式
                const char *key;
                bool wordProg;
            } a39[] = {
                {"AIR32F103VE", "partition_flash_air32f103.c", "FLASH->CR",   "FLASH->AR",   "FLASH->KEYR",   false},
                {"MM32F103CBT", "partition_flash_mm32f103.c", "FLASH->CR",   "FLASH->AR",   "FLASH->KEYR",   false},
                {"CH32F103C8",  "partition_flash_ch32f103.c", "FLASH->CTLR", "FLASH->ADDR", "FLASH->KEYR",   false},
                {"CH32F203C8",  "partition_flash_ch32f203.c", "FLASH->CTLR", "FLASH->ADDR", "FLASH->KEYR",   false},
                // A40：克隆家族第二批（APM32 成员改名/GD32 宏式/AT32 小写）+ PY32。
                {"APM32F103RC",   "partition_flash_apm32f1.c",   "FMC->CTRL2",  "FMC->ADDR",   "FMC->KEY",      false},
                {"GD32F303CB",    "partition_flash_gd32f30x.c",  "FMC_CTL0",    "FMC_ADDR0",   "FMC_KEY0",      false},
                {"-AT32F403CCT6", "partition_flash_at32f403.c",  "FLASH->ctrl", "FLASH->addr", "FLASH->unlock", false},
                {"PY32F030x8",    "partition_flash_py32.c",      "FLASH->CR",   nullptr,       nullptr,         false},
                {"PY32F040Cx8",   "partition_flash_py32.c",      "FLASH->CR",   nullptr,       nullptr,         false},
                // A41：HK32/N32 克隆家族 + CW32 独立 Flash 模型。
                {"HK32F103RCT6",  "partition_flash_hk32f103a.c", "FLASH->CR",   "FLASH->AR",   "FLASH->KEYR",   false},
                {"N32G430C8L7",   "partition_flash_n32g430.c",   "FLASH->CTRL", "FLASH->ADD",  "FLASH->KEY",    true},
                // CW32F030C8 在 A36Case 用 zeroLayout（无 Param），其驱动断言见 A36bCase（dualBoot0_64 含 Param）。
            };
            for (const auto &d : a39) {
                if (QString::fromLatin1(c.device) != QLatin1String(d.dev))
                    continue;
                const QString fl = readFile(tmp.path() + QStringLiteral("/src/")
                                            + QString::fromLatin1(d.file));
                const QString a39Cm = readFile(tmp.path() + QStringLiteral("/CMakeLists.txt"));
                QVERIFY2(fl.contains(QLatin1String(d.reg)), d.dev);
                QVERIFY2(fl.contains(QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)")), d.dev);
                QVERIFY2(fl.contains(QStringLiteral("int mcupack_partition_flash_program(uint32_t addr,")), d.dev);
                QVERIFY2(a39Cm.contains(QStringLiteral("src/") + QString::fromLatin1(d.file)), d.dev);
                if (d.key == nullptr)
                    continue;   // PY32 独立模型：无 F1 角色 ID 宏体系
                // A53：解锁/擦除走角色 ID 宏（MCU 分支展开寄存器表达式，同语义）
                QVERIFY2(fl.contains(QStringLiteral("RT_WR(%1, KEY, 0x45670123u);").arg(QLatin1String(d.key))), d.dev);
                QVERIFY2(fl.contains(QStringLiteral("RT_WR(%1, AR, page);").arg(QLatin1String(d.ar))), d.dev);
                QVERIFY2(fl.contains(QStringLiteral("RT_OR(%1, CR, RT_FLASH_CR_PER);").arg(QLatin1String(d.reg))), d.dev);
                QVERIFY2(fl.contains(QStringLiteral("RT_OR(%1, CR, RT_FLASH_CR_PG);").arg(QLatin1String(d.reg))), d.dev);
                QVERIFY2(fl.contains(QString::fromLatin1(d.wordProg
                                                             ? "RT_PROG_W(addr + i, v);"
                                                             : "RT_PROG_H(addr + i, v);")), d.dev);
                // host 仿真分支存在且寄存器表达式不直接参与宏外访问
                QVERIFY2(fl.contains(QStringLiteral("#if !defined(MCUPACK_HOST_SIM)")), d.dev);
                QVERIFY2(!fl.contains(QStringLiteral("%1 |= RT_FLASH_CR_PER;").arg(QLatin1String(d.reg))), d.dev);
            }
        }

        // A36b：A36 六家族 5 目标双 BOOT（dualboot128/64/0_64）的分区表与 per-target 链接脚本回归。
        // 取两个架构与寄存器体系差异最大的端点：AT32F403（M4F/CRM/非零基）与 CW32F030（M0/SYSCTRL/零基）。
        const QVector<Domain::MemoryPartition> dualBoot128 = {
            {QStringLiteral("BOOT"),   Domain::PartitionKind::Boot,  0x08000000u, 0x2000u},
            {QStringLiteral("APP_A"),  Domain::PartitionKind::App,   0x08002000u, 0xC000u},
            {QStringLiteral("BOOT2"),  Domain::PartitionKind::Boot,  0x0800E000u, 0x2000u},
            {QStringLiteral("APP_B"),  Domain::PartitionKind::App,   0x08010000u, 0xC000u},
            {QStringLiteral("PARAM"),  Domain::PartitionKind::Param, 0x0801C000u, 0x4000u}};
        // A36c：A36 余下四家族（HK32/AIR32/CH32F2/MM32，ST 式 RCC->AHBENR）双 BOOT 端点回归。
        // 取 ST 式代表 MM32F103CBT（M3/dualboot128）与 CH32 方言代表 CH32F203C8（M3/CH32 RCC/dualboot64）。
        const QVector<Domain::MemoryPartition> dualBoot64 = {
            {QStringLiteral("BOOT"),   Domain::PartitionKind::Boot,  0x08000000u, 0x1000u},
            {QStringLiteral("APP_A"),  Domain::PartitionKind::App,   0x08001000u, 0x6000u},
            {QStringLiteral("BOOT2"),  Domain::PartitionKind::Boot,  0x08007000u, 0x1000u},
            {QStringLiteral("APP_B"),  Domain::PartitionKind::App,   0x08008000u, 0x6000u},
            {QStringLiteral("PARAM"),  Domain::PartitionKind::Param, 0x0800E000u, 0x2000u}};
        const QVector<Domain::MemoryPartition> dualBoot0_64 = {
            {QStringLiteral("BOOT"),   Domain::PartitionKind::Boot,  0x00000000u, 0x1000u},
            {QStringLiteral("APP_A"),  Domain::PartitionKind::App,   0x00001000u, 0x6000u},
            {QStringLiteral("BOOT2"),  Domain::PartitionKind::Boot,  0x00007000u, 0x1000u},
            {QStringLiteral("APP_B"),  Domain::PartitionKind::App,   0x00008000u, 0x6000u},
            {QStringLiteral("PARAM"),  Domain::PartitionKind::Param, 0x0000E000u, 0x2000u}};
        struct A36bCase {
            const char *device;
            const char *pack;
            const QVector<Domain::MemoryPartition> *layout;
            const char *must;
            const char *mustNot;
            bool faultMask;
            quint32 boot2Base;
        };
        const A36bCase a36bCases[] = {
            {"-AT32F403CCT6", "/tools/ArteryTek.AT32F403_DFP.2.1.6.pack", &dualBoot128,
             "CRM->ctrl_bit.hicken = 1u;", "", true, 0x0800E000u},
            {"CW32F030C8",    "/tools/WHXY.CW32F030_DFP.1.0.5.pack",       &dualBoot0_64,
             "CW_SYSCTRL->CR0 = 0x5A5A0000u;", "", false, 0x00007000u},
            {"MM32F103CBT",   "/tools/MindMotion.MM32F103x8xB_DFP.1.4.8.pack", &dualBoot128,
             "RCC->AHBENR = 0u;", "", false, 0x0800E000u},
            {"CH32F203C8",    "/tools/Keil.WCH32F2xx_DFP.1.0.3.pack",      &dualBoot64,
             "RCC->CFGR0 = 0u;", "", true, 0x08007000u},
            // A38：PY32 双 BOOT 端点——F0 风格 IOPENR/APBENR 门 + py32f003 无硬件 PLL（M0+ 无 FAULTMASK）。
            {"PY32F003x8",    "/tools/Puya.PY32F0xx_DFP.1.2.8.pack",       &dualBoot64,
             "RCC->IOPENR = 0u;", "RCC_CR_PLLON", false, 0x08007000u},
        };
        for (const A36bCase &c : a36bCases) {
            QTemporaryDir tmp;
            QVERIFY(tmp.isValid());
            App::GenerationRequest req;
            req.packPath = mcupackRepoRoot() + QString::fromLatin1(c.pack);
            req.deviceName = QString::fromLatin1(c.device);
            req.outputDir = tmp.path();
            req.kind = App::TemplateKind::Reg;
            req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
            req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
            req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cmsis/Include");
            req.ledPort = QStringLiteral("A");
            req.ledPin = 5;
            req.partitions.partitions = *c.layout;
            req.partitions.activeImage = QStringLiteral("BOOT");
            const App::GenerationResult res = App::ProjectGenerator::generate(req);
            QVERIFY2(res.ok, qPrintable(res.message));
            const QString cm = readFile(tmp.path() + QStringLiteral("/CMakeLists.txt"));
            const QString bootMain = readFile(tmp.path() + QStringLiteral("/src/boot/main.c"));
            QVERIFY2(bootMain.contains(QString::fromLatin1(c.must)), c.device);
            if (c.mustNot[0] != '\0')
                QVERIFY2(!bootMain.contains(QString::fromLatin1(c.mustNot)), c.device);
            QCOMPARE(bootMain.contains(QStringLiteral("__set_FAULTMASK")), c.faultMask);
            for (const char *stem : {"boot_a", "boot_b", "app_a", "app_b"}) {
                QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/ld/") + QString::fromLatin1(stem) + QStringLiteral(".ld")));
                QVERIFY(cm.contains(QStringLiteral("add_executable(") + QString::fromLatin1(stem)));
                QVERIFY(cm.contains(QStringLiteral("-Wl,-Map=") + QString::fromLatin1(stem) + QStringLiteral(".map")));
            }
            const QString ph = readFile(tmp.path() + QStringLiteral("/src/partitions.h"));
            QVERIFY(ph.contains(QStringLiteral("BOOT2")));
            QVERIFY(ph.contains(QStringLiteral("PARAM")));
            const QString bootALd = readFile(tmp.path() + QStringLiteral("/ld/boot_a.ld"));
            const QString bootBLd = readFile(tmp.path() + QStringLiteral("/ld/boot_b.ld"));
            QVERIFY(bootALd.contains(QStringLiteral("__MCUPACK_ACTIVE_BASE = __BOOT_BASE;")));
            QVERIFY(bootBLd.contains(QStringLiteral("__MCUPACK_ACTIVE_BASE = __BOOT2_BASE;")));
            QVERIFY(bootBLd.contains(QStringLiteral("__BOOT2_BASE = 0x")
                                     + QString::number(c.boot2Base, 16).toUpper()
                                           .rightJustified(8, QLatin1Char('0'))));
            // A41：CW32 独立 Flash 模型驱动（dualBoot0_64 含 Param 才生成，A36Case zeroLayout 无 Param）。
            if (QString::fromLatin1(c.device) == QStringLiteral("CW32F030C8")) {
                const QString fl = readFile(tmp.path() + QStringLiteral("/src/partition_flash_cw32f030.c"));
                QVERIFY(fl.contains(QStringLiteral("CW_FLASH->CR1")));
                QVERIFY(fl.contains(QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)")));
                QVERIFY(fl.contains(QStringLiteral("int mcupack_partition_flash_program(uint32_t addr,")));
                QVERIFY(cm.contains(QStringLiteral("src/partition_flash_cw32f030.c")));
            }
        }
    }

    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        App::GenerationRequest req;
        req.packPath = pack;
        req.deviceName = QStringLiteral("STM32F103ZE");
        req.outputDir = tmp.path();
        req.kind = App::TemplateKind::Reg;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.cmsisIncludeDir = cmsisInclude();
        req.partitions.partitions = {
            {QStringLiteral("boot"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u},
            {QStringLiteral("app"), Domain::PartitionKind::App, 0x08004000u, 0x78000u}};
        req.partitions.activeImage = QStringLiteral("boot");

        const App::GenerationResult res = App::ProjectGenerator::generate(req);
        QVERIFY2(res.ok, qPrintable(res.message));

        const QString ph = readFile(tmp.path() + QStringLiteral("/src/partitions.h"));
        QVERIFY(!ph.contains(QStringLiteral("MCUPACK_RT_BASE")));
        QVERIFY(!ph.contains(QStringLiteral("mcupack_rt_load")));
        QVERIFY(!QFileInfo::exists(tmp.path() + QStringLiteral("/src/partition_store.c")));
        const QString cm = readFile(tmp.path() + QStringLiteral("/CMakeLists.txt"));
        QVERIFY(!cm.contains(QStringLiteral("partition_store")));
        const QString bootMain = readFile(tmp.path() + QStringLiteral("/src/boot/main.c"));
        QVERIFY(QFileInfo::exists(tmp.path() + QStringLiteral("/src/app/main.c")));
        QVERIFY(bootMain.contains(QStringLiteral("#ifdef MCUPACK_RT_BASE")));
    }
}

// 校验挡在生成之前：非法布局（这里用 BOOT/APP 重叠）必须整体拒绝，而不是带病产出。
void GeneratorTests::generateRejectsInvalidPartitions()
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
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.partitions.partitions = {
        {QStringLiteral("boot"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u},
        {QStringLiteral("app"), Domain::PartitionKind::App, 0x08002000u, 0x78000u}};
    req.partitions.activeImage = QStringLiteral("app");

    const App::GenerationResult res = App::ProjectGenerator::generate(req);
    QVERIFY(!res.ok);
    QVERIFY(res.message.contains(QStringLiteral("分区布局不合法")));
    QVERIFY(res.message.contains(QStringLiteral("重叠")));
    // 拒绝时不能留下半份工程
    QVERIFY(!QFileInfo::exists(tmp.path() + QStringLiteral("/src/partitions.h")));
}

// 四套模板都已实现，这道门槛改考"资产在不在"：
//   SPL 资产在 pack —— mini 夹具不带 StdPeriph_Driver，要明确拒绝；
//   HAL 资产在 Cube 目录 —— 没配 cubeDir 同样拒绝。
// 拒绝要给出"缺什么、去哪找"（而不是生成半成品工程）。
void GeneratorTests::unimplementedTemplateRejected()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));

    QTemporaryDir tmp;
    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.outputDir = tmp.path();
    req.kind = App::TemplateKind::Spl;

    const App::GenerationResult spl = App::ProjectGenerator::generate(req);
    QVERIFY(!spl.ok);
    QVERIFY(spl.message.contains(QStringLiteral("标准外设库")));
    QVERIFY(spl.message.contains(QStringLiteral("Device/StdPeriph_Driver/src/stm32f10x_rcc.c")));

    req.kind = App::TemplateKind::Hal;
    const App::GenerationResult hal = App::ProjectGenerator::generate(req);
    QVERIFY(!hal.ok);
    QVERIFY(hal.message.contains(QStringLiteral("找不到 Cube HAL 驱动目录")));
    QVERIFY(hal.message.contains(QStringLiteral("未配置")));
}

// P0-4 端到端：真实 F1 pack + STM32Cube 资产生成 SPL/LL/HAL 三套工程。
// 缺资产就 skip（红绿灯只反映代码缺陷）；能不能编过由 build.ps1 -Test 的
// 真编译门保证，这里断言"该出现的文件和库 API 都落进去了"。
void GeneratorTests::generateSplLlHalProjects()
{
    const QString pack = mcupackRepoRoot() + QStringLiteral("/tools/Keil.STM32F1xx_DFP.2.4.0.pack");
    const QString cube = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cube");
    if (!QFileInfo::exists(pack))
        QSKIP(qPrintable(QStringLiteral("本机没有 F1 DFP pack：") + pack));

    struct Variant
    {
        App::TemplateKind kind;
        const char *id;
        bool needsCube;
    };
    const QVector<Variant> variants = {
        {App::TemplateKind::Spl, "spl", false},
        {App::TemplateKind::Ll, "ll", true},
        {App::TemplateKind::Hal, "hal", true},
    };
    for (const Variant &v : variants) {
        if (v.needsCube && !QFileInfo::exists(cube))
            QSKIP(qPrintable(QStringLiteral("本机没有 STM32Cube 资产：") + cube));
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        App::GenerationRequest req;
        req.packPath = pack;
        req.deviceName = QStringLiteral("STM32F103ZE");
        req.outputDir = tmp.path();
        req.kind = v.kind;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.cmsisIncludeDir = cmsisInclude();
        req.cubeDir = cube;
        req.ledPort = QStringLiteral("E");   // 真板 ZET6 的 LED 在 PE5
        req.ledPin = 5;
        req.ledActiveLow = true;
        const App::GenerationResult res = App::ProjectGenerator::generate(req);
        QVERIFY2(res.ok, qPrintable(QStringLiteral("%1: %2").arg(v.id, res.message)));

        const QString out = tmp.path();
        const QString mainC = readFile(out + QStringLiteral("/src/user/main.c"));
        QVERIFY(mainC.contains(QStringLiteral("SystemClock_Config();")));
        const QJsonDocument doc = QJsonDocument::fromJson(
            readFile(out + QStringLiteral("/mcupack/mcu_project.json")).toUtf8());
        QCOMPARE(doc.object().value(QStringLiteral("template")).toString(),
                 QString::fromLatin1(v.id));

        if (qstrcmp(v.id, "spl") == 0) {
            QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/spl/stm32f10x_rcc.c")));
            QVERIFY(QFileInfo::exists(out + QStringLiteral("/include/stm32f10x_conf.h")));
            QVERIFY(QFileInfo::exists(out + QStringLiteral("/include/stm32f10x_usart.h")));
            const QString cmake = readFile(out + QStringLiteral("/CMakeLists.txt"));
            QVERIFY(cmake.contains(QStringLiteral("src/spl/stm32f10x_rcc.c")));
            QVERIFY(mainC.contains(QStringLiteral("USART_Init(USART1, &uart);")));
        } else {
            // LL/HAL 共同点：Cube 器件头进 include/vendor，器件 define 进编译定义
            QVERIFY(QFileInfo::exists(out + QStringLiteral("/include/vendor/stm32f1xx.h")));
            QVERIFY(QFileInfo::exists(out + QStringLiteral("/include/vendor/system_stm32f1xx.h")));
            const QString cmake = readFile(out + QStringLiteral("/CMakeLists.txt"));
            QVERIFY(cmake.contains(QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/include/vendor")));
            QVERIFY(cmake.contains(QStringLiteral("STM32F103xE")));
            // M51（v2.165）：include/vendor 进 SYSTEM PRIVATE 块，且不得再混进
            // 用户目录的 PRIVATE 块（v2165VendorIncludeSystem 的产物级复核）
            // moc 对宏参数里的括号敏感——含 ( 的块头 needle 先落局部常量
            const QString systemBlockHead =
                QStringLiteral("target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE");
            const QString plainBlockHead =
                QStringLiteral("target_include_directories(${PROJECT_NAME} PRIVATE");
            const QString vendorDir =
                QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/include/vendor");
            QVERIFY(cmake.contains(systemBlockHead));
            QVERIFY(blockContainsDir(cmake, systemBlockHead, vendorDir));
            QVERIFY(!blockContainsDir(cmake, plainBlockHead, vendorDir));
            if (qstrcmp(v.id, "ll") == 0) {
                QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/ll/stm32f1xx_ll_gpio.c")));
                QVERIFY(QFileInfo::exists(out + QStringLiteral("/include/vendor/stm32f1xx_ll_gpio.h")));
                QVERIFY(mainC.contains(QStringLiteral(
                    "LL_USART_SetBaudRate(USART1, clocks.PCLK2_Frequency, 115200u);")));
            } else {
                QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/hal/stm32f1xx_hal_uart.c")));
                // hal_flash.c 的 extern FLASH_PageErase 定义在 hal_flash_ex.c，基础集必须成对。
                QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/hal/stm32f1xx_hal_flash.c")));
                QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/hal/stm32f1xx_hal_flash_ex.c")));
                QVERIFY(QFileInfo::exists(out + QStringLiteral("/include/vendor/stm32f1xx_hal_conf.h")));
                QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/hal/mcu_presc_tables.c")));
                QVERIFY(mainC.contains(QStringLiteral("void SysTick_Handler(void)")));
                const QString conf = readFile(out + QStringLiteral("/include/vendor/stm32f1xx_hal_conf.h"));
                QVERIFY(conf.contains(QStringLiteral("#define HAL_UART_MODULE_ENABLED")));
                QVERIFY(conf.contains(QStringLiteral("/* #define HAL_ADC_MODULE_ENABLED */")));
            }
        }
    }
}

// D1 回归（评审 D1 / P1）：LL/HAL + 分区布局。boot 跳转样板与 F1 Flash 驱动
// 只把头名用于 #include，必须用 Cube 器件头（runtimeHeader = family.deviceHeader）
// ——pack 设备头在 LL/HAL 工程不落盘（第 6 步 if(!useCubeHeader)），旧代码
// include stm32f10x.h 生成即编不过。单 target boot（src/user/main.c）与
// 多 target（src/boot/main.c）两条路径都覆盖。
void GeneratorTests::generateLlHalPartitionUsesCubeHeader()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));
    const QString cube = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cube");
    if (!QFileInfo::exists(cube))
        QSKIP(qPrintable(QStringLiteral("本机没有 STM32Cube 资产：") + cube));

    // 1 BOOT + 1 APP + param：2026-12-24 定盘也出 boot/app_a 多目标
    const QVector<Domain::MemoryPartition> singleBoot = {
        {QStringLiteral("boot"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u},
        {QStringLiteral("app"), Domain::PartitionKind::App, 0x08004000u, 0x3C000u},
        {QStringLiteral("param"), Domain::PartitionKind::Param, 0x0807C000u, 0x4000u}};
    // 2 个 App：boot/app_a/app_b 多目标
    const QVector<Domain::MemoryPartition> dualApp = {
        {QStringLiteral("boot"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u},
        {QStringLiteral("ota_a"), Domain::PartitionKind::App, 0x08004000u, 0x3C000u},
        {QStringLiteral("ota_b"), Domain::PartitionKind::App, 0x08040000u, 0x3C000u},
        {QStringLiteral("param"), Domain::PartitionKind::Param, 0x0807C000u, 0x4000u}};

    struct Scenario
    {
        const char *id;
        QVector<Domain::MemoryPartition> layout;
        QString active;
        bool multi;
    };
    const QVector<Scenario> scenarios = {
        {"bootapp", singleBoot, QStringLiteral("boot"), true},
        {"ota", dualApp, QStringLiteral("boot"), true}};

    struct Variant
    {
        App::TemplateKind kind;
        const char *id;
    };
    const QVector<Variant> variants = {
        {App::TemplateKind::Ll, "ll"},
        {App::TemplateKind::Hal, "hal"}};

    for (const Variant &v : variants) {
        for (const Scenario &s : scenarios) {
            QTemporaryDir tmp;
            QVERIFY(tmp.isValid());
            App::GenerationRequest req;
            req.packPath = pack;
            req.deviceName = QStringLiteral("STM32F103ZE");
            req.outputDir = tmp.path();
            req.kind = v.kind;
            req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
            req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
            req.cmsisIncludeDir = cmsisInclude();
            req.cubeDir = cube;
            req.partitions.partitions = s.layout;
            req.partitions.activeImage = s.active;

            const App::GenerationResult res = App::ProjectGenerator::generate(req);
            QVERIFY2(res.ok, qPrintable(QStringLiteral("%1/%2: %3")
                                             .arg(v.id, s.id, res.message)));

            const QString out = tmp.path();
            // pack 设备头在 LL/HAL 工程不落盘；Cube 器件头在 include/vendor
            QVERIFY(!QFileInfo::exists(out + QStringLiteral("/include/stm32f10x.h")));
            QVERIFY(QFileInfo::exists(out + QStringLiteral("/include/vendor/stm32f1xx.h")));

            // F1 Flash 驱动只 include Cube 器件头
            const QString flash = readFile(out + QStringLiteral("/src/partition_flash_f1.c"));
            QVERIFY(flash.contains(QStringLiteral("#include \"stm32f1xx.h\"")));
            QVERIFY(!flash.contains(QStringLiteral("stm32f10x.h")));

            // boot main（multiTarget 落 src/boot/，单 target 就是 main 本体）
            const QString mainRel = s.multi ? QStringLiteral("/src/boot/main.c")
                                            : QStringLiteral("/src/user/main.c");
            const QString bootMain = readFile(out + mainRel);
            QVERIFY(bootMain.contains(QStringLiteral("#include \"stm32f1xx.h\"")));
            QVERIFY(!bootMain.contains(QStringLiteral("stm32f10x.h")));

            // M51（v2.165）：vendor 头目录进 SYSTEM PRIVATE 块——多 target 是
            // `${t}` foreach 块、单 target 是 `${PROJECT_NAME}` 块，都在且不含于 PRIVATE
            const QString cmake = readFile(out + QStringLiteral("/CMakeLists.txt"));
            // moc 对宏参数里的括号敏感——含 ( 的 needle 全部先落局部常量
            const QString vendorDir =
                QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/include/vendor");
            const QString systemHead = s.multi
                ? QStringLiteral("target_include_directories(${t} SYSTEM PRIVATE")
                : QStringLiteral("target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE");
            const QString plainHead = s.multi
                ? QStringLiteral("target_include_directories(${t} PRIVATE")
                : QStringLiteral("target_include_directories(${PROJECT_NAME} PRIVATE");
            QVERIFY(blockContainsDir(cmake, systemHead, vendorDir));
            QVERIFY(!blockContainsDir(cmake, plainHead, vendorDir));
        }
    }
}

// v2.47（M67 F4 全模板落地）：F4 家族端到端——家族特征、目录分支、资产路径、
// conf 头名、器件 define、LL 的 AHB1/AF7/四参波特率、HAL 的 Alternate。
// 文本断言；能不能编过由 build.ps1 -Test 的 *-f4 真编译门保证。
void GeneratorTests::generateF407Ve()
{
    // ---- 家族特征与目录分支（不依赖 pack）----
    const App::FamilyTraits f4 = App::familyTraitsFor(QStringLiteral("STM32F407VET6"));
    QCOMPARE(f4.key, QStringLiteral("f4"));
    QVERIFY(f4.halPrefix == QStringLiteral("stm32f4xx_") && !f4.supportsSpl
            && f4.gpioHasAlternate);
    const App::FamilyTraits f1 = App::familyTraitsFor(QStringLiteral("STM32F103ZET6"));
    QCOMPARE(f1.key, QStringLiteral("f1"));
    QVERIFY(f1.supportsSpl && f1.splPrefix == QStringLiteral("stm32f10x_"));
    // F4 器件 define：整线覆盖（密度位不参与分派）；F1 仍按密度
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32F407VET6");
    QCOMPARE(App::TemplateCatalog::cubeDeviceDefine(dev), QStringLiteral("STM32F407xx"));
    dev.name = QStringLiteral("STM32F411CEU6");
    QCOMPARE(App::TemplateCatalog::cubeDeviceDefine(dev), QStringLiteral("STM32F411xx"));
    // F4 外设目录：SPL 字段整族置空；bkp 消失；fsmc 走 ll_fsmc；i2c 带 _ex；
    // cec 的 HAL 在（F1 的 supportsSpl 收口块不能挡它）
    const QVector<App::PeripheralModule> f4Cat =
        App::TemplateCatalog::peripheralCatalog(QStringLiteral("f4"));
    QVERIFY(f4Cat.size() >= 14);
    for (const App::PeripheralModule &m : f4Cat)
        QVERIFY2(m.splSource.isEmpty() && m.splHeader.isEmpty()
                     && m.splExtraSources.isEmpty(),
                 qPrintable(QStringLiteral("F4 目录行 %1 不应带 SPL 字段").arg(m.key)));
    QVERIFY(!App::TemplateCatalog::peripheralFor(QStringLiteral("bkp"), QStringLiteral("f4")));
    const auto fsmc =
        App::TemplateCatalog::peripheralFor(QStringLiteral("fsmc"), QStringLiteral("f4"));
    QVERIFY(fsmc && fsmc->llSource == QStringLiteral("Src/stm32f4xx_ll_fsmc.c"));
    const auto i2c =
        App::TemplateCatalog::peripheralFor(QStringLiteral("i2c"), QStringLiteral("f4"));
    QVERIFY(i2c && i2c->halExtraSources.contains(QStringLiteral("Src/stm32f4xx_hal_i2c_ex.c")));
    QVERIFY(App::TemplateCatalog::peripheralFor(QStringLiteral("cec"), QStringLiteral("f4"))
                ->halSource == QStringLiteral("Src/stm32f4xx_hal_cec.c"));

    // ---- 端到端（真 pack + Cube F4）----
    const QString pack = mcupackRepoRoot() + QStringLiteral("/tools/Keil.STM32F4xx_DFP.2.17.1.pack");
    const QString cube = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cube");
    if (!QFileInfo::exists(pack))
        QSKIP(qPrintable(QStringLiteral("本机没有 F4 DFP pack：") + pack));
    if (!QFileInfo::exists(cube + QStringLiteral("/stm32f4xx-hal-driver")))
        QSKIP(qPrintable(QStringLiteral("本机没有 Cube F4 资产：") + cube));

    // 注意：lambda 里不能用 QVERIFY（宏里的 return; 与非 void 返回冲突），错误带出去；
    // QTemporaryDir 不可拷贝（QVector 装不下），用 std::vector<unique_ptr> 保活到断言结束
    auto gen = [&pack, &cube](App::TemplateKind kind,
                              std::vector<std::unique_ptr<QTemporaryDir>> *keep,
                              QString *mainOut, QString *cmakeOut) -> QString {
        keep->push_back(std::make_unique<QTemporaryDir>());
        if (!keep->back()->isValid())
            return {};
        App::GenerationRequest req;
        req.packPath = pack;
        req.deviceName = QStringLiteral("STM32F407VE");
        req.outputDir = keep->back()->path();
        req.kind = kind;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.cmsisIncludeDir = cmsisInclude();
        req.cubeDir = cube;
        req.ledPort = QStringLiteral("A");
        req.ledPin = 5;
        req.ledActiveLow = true;
        const App::GenerationResult res = App::ProjectGenerator::generate(req);
        if (!res.ok) {
            *cmakeOut = res.message;
            return {};
        }
        const QString out = keep->back()->path();
        *mainOut = readFile(out + QStringLiteral("/src/user/main.c"));
        *cmakeOut = readFile(out + QStringLiteral("/CMakeLists.txt"));
        return out;
    };

    // HAL：f4 conf 头/msp、器件头三件套、AF 矩阵补丁
    {
        std::vector<std::unique_ptr<QTemporaryDir>> keep;
        QString mainC, msg;
        const QString out = gen(App::TemplateKind::Hal, &keep, &mainC, &msg);
        QVERIFY2(!out.isEmpty(), qPrintable(msg));
        QVERIFY(QFileInfo::exists(out + QStringLiteral("/include/vendor/stm32f4xx.h")));
        QVERIFY(QFileInfo::exists(out + QStringLiteral("/include/vendor/stm32f407xx.h")));
        QVERIFY(QFileInfo::exists(out + QStringLiteral("/include/vendor/system_stm32f4xx.h")));
        QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/hal/stm32f4xx_hal_uart.c")));
        QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/hal/stm32f4xx_hal_flash.c")));
        QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/hal/stm32f4xx_hal_flash_ex.c")));
        QVERIFY(QFileInfo::exists(out + QStringLiteral("/include/vendor/stm32f4xx_hal_conf.h")));
        QVERIFY(mainC.contains(QStringLiteral("gpio.Alternate = GPIO_AF7_USART1;")));
        QVERIFY(mainC.contains(QStringLiteral("HAL_UART_Init(&huart) != HAL_OK")));
        QVERIFY(mainC.contains(QStringLiteral("LL_AHB1_GRP1")) == false); // HAL 不该混 LL
        QVERIFY(msg.contains(QStringLiteral("STM32F407xx"))); // gen 成功时 msg 是 CMakeLists 内容
    }
    // LL：AHB1 GPIO 时钟、AF7、四参 SetBaudRate（F4 的 16 倍过采样签名）
    {
        std::vector<std::unique_ptr<QTemporaryDir>> keep;
        QString mainC, cmake;
        const QString out = gen(App::TemplateKind::Ll, &keep, &mainC, &cmake);
        QVERIFY2(!out.isEmpty(), qPrintable(cmake));
        QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/ll/stm32f4xx_ll_gpio.c")));
        QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/ll/mcu_presc_tables.c")));
        QVERIFY(mainC.contains(QStringLiteral(
            "LL_AHB1_GRP1_EnableClock(LL_AHB1_GRP1_PERIPH_GPIOA);")));
        QVERIFY(mainC.contains(QStringLiteral("LL_GPIO_SetAFPin_0_7(GPIOA, LL_GPIO_PIN_9, LL_GPIO_AF_7);")));
        QVERIFY(mainC.contains(QStringLiteral(
            "LL_USART_SetBaudRate(USART1, clocks.PCLK2_Frequency, LL_USART_OVERSAMPLING_16, 115200u);")));
        QVERIFY(cmake.contains(QStringLiteral("STM32F407xx")));
    }
}

// v2.47：SPL 对 F4 拒绝生成——报人话（没有标准外设库），不产出半成品
void GeneratorTests::splRejectedOnF4()
{
    const QString pack = mcupackRepoRoot() + QStringLiteral("/tools/Keil.STM32F4xx_DFP.2.17.1.pack");
    if (!QFileInfo::exists(pack))
        QSKIP(qPrintable(QStringLiteral("本机没有 F4 DFP pack：") + pack));
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F407VE");
    req.outputDir = tmp.path();
    req.kind = App::TemplateKind::Spl;
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    const App::GenerationResult res = App::ProjectGenerator::generate(req);
    QVERIFY2(!res.ok, qPrintable(res.message));
    QVERIFY(res.message.contains(QStringLiteral("标准外设库")));
    QVERIFY(res.message.contains(QStringLiteral("LL")));
}

// v2.46-B 外设导入：勾选的模块真拷进工程、conf 头/宏开好、依赖随行；
// 不认识的 key 记 warning 但不失败。文本断言（能不能编过由 build.ps1 -Test
// 的 spl-peri/ll-peri/hal-peri 三组真编译门保证）。
void GeneratorTests::generateSelectedPeripherals()
{
    const QString pack = mcupackRepoRoot() + QStringLiteral("/tools/Keil.STM32F1xx_DFP.2.4.0.pack");
    const QString cube = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cube");
    if (!QFileInfo::exists(pack))
        QSKIP(qPrintable(QStringLiteral("本机没有 F1 DFP pack：") + pack));
    if (!QFileInfo::exists(cube))
        QSKIP(qPrintable(QStringLiteral("本机没有 STM32Cube 资产：") + cube));

    // ---- 目录本体 ----
    const QVector<App::PeripheralModule> catalog = App::TemplateCatalog::peripheralCatalog();
    QVERIFY(catalog.size() >= 15);
    QSet<QString> keys;
    for (const App::PeripheralModule &m : catalog)
        keys.insert(m.key);
    QCOMPARE(keys.size(), catalog.size());   // key 唯一
    const auto adc = App::TemplateCatalog::peripheralFor(QStringLiteral("adc"));
    QVERIFY(adc && !adc->splSource.isEmpty() && !adc->llSource.isEmpty() && !adc->halSource.isEmpty());
    QVERIFY(App::TemplateCatalog::peripheralFor(QStringLiteral("can"))->llSource.isEmpty());
    QVERIFY(App::TemplateCatalog::peripheralFor(QStringLiteral("dma"))->halSource.isEmpty());
    QVERIFY(App::TemplateCatalog::peripheralFor(QStringLiteral("rtc"))
                ->halExtraSources.join(QLatin1Char(','))
                .contains(QStringLiteral("hal_pwr.c")));
    QVERIFY(!App::TemplateCatalog::peripheralFor(QStringLiteral("nope")).has_value());
    // B+ 补收：SPL 全集收口（flash/dbgmcu/cec/sdio），cec 顺带给 HAL
    const auto flash = App::TemplateCatalog::peripheralFor(QStringLiteral("flash"));
    QVERIFY(flash && !flash->splSource.isEmpty() && flash->halSource.isEmpty());
    QVERIFY(App::TemplateCatalog::peripheralFor(QStringLiteral("dbgmcu")).has_value());
    const auto cec = App::TemplateCatalog::peripheralFor(QStringLiteral("cec"));
    QVERIFY(cec && !cec->splSource.isEmpty() && !cec->halSource.isEmpty()
            && cec->halConfMacro == QStringLiteral("HAL_CEC_MODULE_ENABLED"));
    QVERIFY(!App::TemplateCatalog::peripheralFor(QStringLiteral("sdio"))->splSource.isEmpty());

    auto gen = [&pack, &cube](App::TemplateKind kind, const QStringList &peri,
                              QStringList *warnings, QString *text) {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        App::GenerationRequest req;
        req.packPath = pack;
        req.deviceName = QStringLiteral("STM32F103ZE");
        req.outputDir = tmp.path();
        req.kind = kind;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.cmsisIncludeDir = cmsisInclude();
        req.cubeDir = cube;
        req.selectedPeripherals = peri;
        const App::GenerationResult res = App::ProjectGenerator::generate(req);
        QVERIFY2(res.ok, qPrintable(res.message));
        *warnings = res.warnings;
        *text = readFile(tmp.path() + QStringLiteral("/CMakeLists.txt"))
                + QLatin1Char('\n')
                + readFile(tmp.path() + QStringLiteral("/mcupack/mcu_project.json"))
                + QLatin1Char('\n')
                + readFile(tmp.path() + QStringLiteral("/src/user/main.c"));
    };

    // ---- SPL：adc+can+exti（can/exti 随行 misc）----
    {
        QStringList w;
        QString text;
        gen(App::TemplateKind::Spl, {QStringLiteral("adc"), QStringLiteral("can"),
                                     QStringLiteral("exti")},
            &w, &text);
        // 夹具会报 CMSIS 头补齐之类的环境警告（与外设无关）；外设相关的不该有
        QVERIFY2(!w.join(QLatin1Char('\n')).contains(QStringLiteral("外设")),
                 qPrintable(w.join(QLatin1Char('\n'))));
        QVERIFY(text.contains(QStringLiteral("src/spl/stm32f10x_adc.c")));
        QVERIFY(text.contains(QStringLiteral("src/spl/stm32f10x_can.c")));
        QVERIFY(text.contains(QStringLiteral("src/spl/misc.c")));
        QVERIFY(text.contains(QStringLiteral("peripherals")));
    }

    // ---- LL：adc（ll 无 can 会跳过并记 warning）----
    {
        QStringList w;
        QString text;
        gen(App::TemplateKind::Ll, {QStringLiteral("adc"), QStringLiteral("can")}, &w, &text);
        QVERIFY(w.join(QLatin1Char('\n')).contains(QStringLiteral("LL 模板没有")));
        QVERIFY(text.contains(QStringLiteral("src/ll/stm32f1xx_ll_adc.c")));
        QVERIFY(!text.contains(QStringLiteral("ll_can")));
        // D2：LL 工程的 main.c 尾注导航必须指向 src/ll/——旧实现按字段空否
        // 选分支，F1 三字段全非空永远命中 SPL 行（指向不存在的 src/spl/）
        QVERIFY(text.contains(QStringLiteral("库源 src/ll/")));
        QVERIFY(!text.contains(QStringLiteral("库源 src/spl/")));
    }

    // ---- HAL：spi+rtc（rtc 随行 pwr；没勾的 adc 宏保持注释）----
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        App::GenerationRequest req;
        req.packPath = pack;
        req.deviceName = QStringLiteral("STM32F103ZE");
        req.outputDir = tmp.path();
        req.kind = App::TemplateKind::Hal;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.cmsisIncludeDir = cmsisInclude();
        req.cubeDir = cube;
        req.selectedPeripherals = {QStringLiteral("spi"), QStringLiteral("rtc")};
        const App::GenerationResult res = App::ProjectGenerator::generate(req);
        QVERIFY2(res.ok, qPrintable(res.message));
        const QString out = tmp.path();
        QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/hal/stm32f1xx_hal_spi.c")));
        QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/hal/stm32f1xx_hal_rtc.c")));
        QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/hal/stm32f1xx_hal_rtc_ex.c")));
        QVERIFY(QFileInfo::exists(out + QStringLiteral("/src/hal/stm32f1xx_hal_pwr.c")));
        const QString conf =
            readFile(out + QStringLiteral("/include/vendor/stm32f1xx_hal_conf.h"));
        QVERIFY(conf.contains(QStringLiteral("#define HAL_SPI_MODULE_ENABLED")));
        QVERIFY(conf.contains(QStringLiteral("#define HAL_RTC_MODULE_ENABLED")));
        QVERIFY(conf.contains(QStringLiteral("/* #define HAL_ADC_MODULE_ENABLED */")));
        const QJsonDocument doc = QJsonDocument::fromJson(
            readFile(out + QStringLiteral("/mcupack/mcu_project.json")).toUtf8());
        QCOMPARE(doc.object().value(QStringLiteral("peripherals")).toArray().size(), 2);
    }

    // ---- 未知 key：不失败，记 warning ----
    {
        QStringList w;
        QString text;
        gen(App::TemplateKind::Spl, {QStringLiteral("adc"), QStringLiteral("bogus")}, &w, &text);
        QVERIFY(w.join(QLatin1Char('\n')).contains(QStringLiteral("bogus")));
    }
}

// 审核问题 6：REG 的寄存器实现只面向 STM32F1 —— 非系列器件在生成前被挡下，
// 而不是产出一份编译不过/跑不起来的工程。
void GeneratorTests::deviceSupportGateRejectsNonF1()
{
    Domain::DeviceDescriptor f1;
    f1.name = QStringLiteral("STM32F103ZE");
    f1.compileHeader = QStringLiteral("Device/Include/stm32f10x.h");
    f1.compileDefines = {QStringLiteral("STM32F10X_HD")};
    f1.clockHz = 72000000u;
    App::TemplateSpec reg;
    QVERIFY(App::TemplateCatalog::find(App::TemplateKind::Reg, &reg));
    QVERIFY2(App::TemplateCatalog::deviceSupportError(reg, f1).isEmpty(),
             qPrintable(App::TemplateCatalog::deviceSupportError(reg, f1)));

    Domain::DeviceDescriptor f4 = f1;
    f4.name = QStringLiteral("STM32F407ZG");
    f4.compileHeader = QStringLiteral("Drivers/CMSIS/Device/ST/stm32f4xx.h");
    f4.compileDefines = {QStringLiteral("STM32F407xx")};
    f4.clockHz = 168000000u;
    // cm4-f4 注册后 F4 可生成；门槛测试换用没注册的 L 系列
    QVERIFY(App::TemplateCatalog::deviceSupportError(reg, f4).isEmpty());

    Domain::DeviceDescriptor l1 = f1;
    l1.name = QStringLiteral("STM32L151CB");
    l1.compileHeader = QStringLiteral("Device/Include/stm32l1xx.h");
    l1.compileDefines = {QStringLiteral("STM32L151xB")};
    const QString l1Error = App::TemplateCatalog::deviceSupportError(reg, l1);
    QVERIFY(!l1Error.isEmpty());
    // M58：门槛改由内核档案注册表判定 —— L 系列没有匹配档案，报错点名"内核档案"并列出已注册项
    QVERIFY(l1Error.contains(QStringLiteral("内核档案")));
    QVERIFY(l1Error.contains(QStringLiteral("cm3-f1")));
    QVERIFY(l1Error.contains(QStringLiteral("cm4-f4")));

    // 头像 F1 但时钟超 F1 上限：同样不许生成（时钟树按 72 MHz 生成）
    Domain::DeviceDescriptor overclocked = f1;
    overclocked.clockHz = 120000000u;
    QVERIFY(!App::TemplateCatalog::deviceSupportError(reg, overclocked).isEmpty());

    // 没有 F1 头也没有 F1 define 的合成器件：由头字段判非 F1
    Domain::DeviceDescriptor fake = f1;
    fake.compileHeader = QStringLiteral("Device/Include/custom_soc.h");
    fake.compileDefines.clear();
    QVERIFY(!App::TemplateCatalog::deviceSupportError(reg, fake).isEmpty());
}

// 审核问题 10 的边界校验：ledPort 只认 A~G、ledPin 只认 0~15 —— 超界的请求
// 直接拒绝，而不是生成一份访问不存在 GPIO 的工程。
void GeneratorTests::rejectsInvalidLedPortAndPin()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    App::GenerationRequest req;
    req.packPath = f1Pack();
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.outputDir = tmp.filePath(QStringLiteral("project"));
    req.force = true;
    req.cmsisIncludeDir = cmsisInclude();
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");

    req.ledPort = QStringLiteral("H");   // F1 没有 GPIOH
    auto result = App::ProjectGenerator::generate(req);
    QVERIFY(!result.ok);
    QVERIFY2(result.message.contains(QStringLiteral("ledPort")), qPrintable(result.message));

    req.ledPort = QStringLiteral("E");
    req.ledPin = 16;
    result = App::ProjectGenerator::generate(req);
    QVERIFY(!result.ok);
    QVERIFY2(result.message.contains(QStringLiteral("ledPin")), qPrintable(result.message));

    req.ledPin = 5;
    req.ledPort = QStringLiteral("-");   // 不点灯是合法取值
    result = App::ProjectGenerator::generate(req);
    QVERIFY2(result.ok, qPrintable(result.message));
}

// 审核问题 8：CMSIS 缺核心头（core_cm3.h / cmsis_gcc.h / …）是必需资产缺失，
// 必须拒绝生成 —— 旧实现只给 warning，产出一份必挂的工程。
void GeneratorTests::missingCmsisRequiredHeaderFails()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString partial = tmp.filePath(QStringLiteral("partial-include"));
    QVERIFY(QDir().mkpath(partial));
    QVERIFY(writeFixtureFile(partial + QStringLiteral("/core_cm3.h"), QByteArrayLiteral("#pragma once\n")));
    // cmsis_gcc.h 缺失 → 必需集合不全

    App::GenerationRequest req;
    req.packPath = f1Pack();
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.outputDir = tmp.filePath(QStringLiteral("project"));
    req.force = true;
    req.cmsisIncludeDir = partial;
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    const auto result = App::ProjectGenerator::generate(req);
    QVERIFY(!result.ok);
    QVERIFY2(result.message.contains(QStringLiteral("CMSIS Core 必需头缺失")), qPrintable(result.message));
    QVERIFY(result.files.isEmpty());
    QVERIFY(!QFileInfo::exists(req.outputDir + QStringLiteral("/src")));
}

// 审核问题 8：pack 内找不到设备头同样是必需资产缺失，拒绝生成。
void GeneratorTests::missingDeviceHeaderFails()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QByteArray xml = R"XML(<package vendor="Audit" name="NoHeader"><devices>
      <family Dname="NOHEAD">
        <device Dname="NOHEAD1">
          <compile header="Device/Include/stm32f10x.h" define="STM32F10X_HD"/>
          <memory id="IROM1" start="0x08000000" size="0x10000" startup="1"/>
          <memory id="IRAM1" start="0x20000000" size="0x4000"/>
        </device>
      </family>
    </devices></package>)XML";
    const QString packPath = tmp.filePath(QStringLiteral("noheader.pack"));
    QVERIFY(buildPack(packPath, xml));   // pdsc 在，但 zip 里没有那个头

    App::GenerationRequest req;
    req.packPath = packPath;
    req.deviceName = QStringLiteral("NOHEAD1");
    req.outputDir = tmp.filePath(QStringLiteral("project"));
    req.force = true;
    req.cmsisIncludeDir = cmsisInclude();
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    const auto result = App::ProjectGenerator::generate(req);
    QVERIFY(!result.ok);
    QVERIFY2(result.message.contains(QStringLiteral("必需资产缺失")), qPrintable(result.message));
    QVERIFY(result.files.isEmpty());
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

// ninja 三级解析（v2.39）：Qt/IDE 不自带 ninja，开发机靠工具根、安装态靠插件资源
// <plugins>/McuPack/bin/。这条链断了 preset 就不写 CMAKE_MAKE_PROGRAM，IDE configure
// 直接失败（M62 实测吃过这个亏）。
void GeneratorTests::generationDefaultsResolveNinja()
{
    // PATH 清空做确定性：有 PATH 命中时工具根候选轮不到。
    // D45：恢复用 qScopeGuard 兜底——QVERIFY 失败会提前 return，裸恢复行
    // 被跳过，PATH 留空把同进程后续用例连环打红。
    const QByteArray savedPath = qgetenv("PATH");
    qputenv("PATH", "");
    const auto restorePath = qScopeGuard([savedPath] { qputenv("PATH", savedPath); });

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString flat = tmp.filePath(QStringLiteral("ninja.exe"));
    { QFile f(flat); QVERIFY(f.open(QIODevice::WriteOnly)); }
    QCOMPARE(App::GenerationDefaults::resolveNinja(tmp.path()), flat);

    // 历史子布局 <toolsRoot>/ninja-win/ninja.exe
    QVERIFY(QDir(tmp.path()).mkpath(QStringLiteral("ninja-win")));
    QVERIFY(QFile::remove(flat));
    const QString nested = tmp.filePath(QStringLiteral("ninja-win/ninja.exe"));
    { QFile f(nested); QVERIFY(f.open(QIODevice::WriteOnly)); }
    QCOMPARE(App::GenerationDefaults::resolveNinja(tmp.path()), nested);

    // 工具根没有 + 测试进程旁没有 McuPack 资源 → 空（安装态兜底由 -Install 实测覆盖）
    QVERIFY(QFile::remove(nested));
    QVERIFY(App::GenerationDefaults::resolveNinja(tmp.path()).isEmpty());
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
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.hseHz = 8000000;
    req.ledPort = QStringLiteral("E");
    req.ledPin = 5;
    req.ledActiveLow = true;
    req.debugBackend = QStringLiteral("jlink");
    req.probeSerial = QStringLiteral("000123456789");
    req.connectMode = QStringLiteral("under-reset");
    req.portBase = 3344;
    req.freezeWatchdog = false;
    req.flashVerify = false;
    req.eraseMode = QStringLiteral("chip");
    req.debugTimeoutSec = 45;
    // v2.124（M4-1）：四个生成参数回读 + warnLevel（写端落盘、读端此前缺）
    req.warnLevel = QStringLiteral("werror");
    req.selectedPeripherals = {QStringLiteral("usart1"), QStringLiteral("gpioa")};
    req.userDefines = {QStringLiteral("FEATURE_A=1")};
    req.userIncludeDirs = {QStringLiteral("inc/custom")};
    req.extraLinkFlags = {QStringLiteral("-Wl,--cref")};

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
    QCOMPARE(p.debug.connectMode, QStringLiteral("under-reset"));
    QCOMPARE(p.debug.portBase, 3344);
    QVERIFY(!p.debug.freezeWatchdog);
    QVERIFY(!p.debug.flashVerify);
    QCOMPARE(p.debug.eraseMode, QStringLiteral("chip"));
    QCOMPARE(p.debug.timeoutSec, 45);
    // v2.124（M4-1）：写端落盘的五个字段这次能对称读回（再生成地基）
    QCOMPARE(p.warnLevel, QStringLiteral("werror"));
    QCOMPARE(p.selectedPeripherals, QStringList({QStringLiteral("usart1"), QStringLiteral("gpioa")}));
    QCOMPARE(p.userDefines, QStringList({QStringLiteral("FEATURE_A=1")}));
    QCOMPARE(p.userIncludeDirs, QStringList({QStringLiteral("inc/custom")}));
    QCOMPARE(p.extraLinkFlags, QStringList({QStringLiteral("-Wl,--cref")}));
    // 老工程缺键：空列表 / 默认档（不报错，与生成端默认一致）
    const auto legacyLists = App::McuProject::parse(
        QJsonDocument(QJsonObject({
            {QStringLiteral("schema"), QJsonValue(QStringLiteral("mcupack/1"))},
            {QStringLiteral("projectName"), QJsonValue(QStringLiteral("legacy"))},
            {QStringLiteral("device"), QJsonValue(QJsonObject({{QStringLiteral("name"), QJsonValue(QStringLiteral("STM32F103ZE"))}}))},
        })).toJson());
    QVERIFY(legacyLists.valid);
    QVERIFY(legacyLists.selectedPeripherals.isEmpty());
    QVERIFY(legacyLists.userDefines.isEmpty());
    QVERIFY(legacyLists.warnLevel == QStringLiteral("all"));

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

// v2.124（M4-1）：生成 → 解析 → 回填 → 再生成，产物逐字节等价（JSON 除 generatedAt）。
// 这是"再生成地基"的核心证据：JSON 落了的参数都能回填，回填后生成同一份工程。
void GeneratorTests::v2124BackfillRoundTrip()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));

    QTemporaryDir first;
    QTemporaryDir second;
    QVERIFY(first.isValid() && second.isValid());

    // 首次生成：给一组有辨识度的非默认参数，确认回填不是靠默认值蒙对
    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZET6");
    req.outputDir = first.path();
    req.projectName = QStringLiteral("roundtrip");
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.hseHz = 8000000;
    req.stackSize = 0x600;
    req.heapSize = 0x800;
    req.warnLevel = QStringLiteral("werror");
    // A18 立项复核（2026-12-03）：补强到原始验收用例广度——3 外设 + 2 define
    // + 自定义链接参数。多项列表钉住回读顺序保真与"多项不丢"（单元素蒙混不过
    // 丢项/乱序两类回归）。
    req.selectedPeripherals = {QStringLiteral("usart1"), QStringLiteral("gpioa"),
                               QStringLiteral("spi")};
    req.userDefines = {QStringLiteral("BOOT_MARK=7"), QStringLiteral("FEATURE_B=2")};
    req.userIncludeDirs = {QStringLiteral("inc/custom")};
    req.extraLinkFlags = {QStringLiteral("-Wl,--cref")};
    req.debugBackend = QStringLiteral("jlink");
    req.probeSerial = QStringLiteral("SN-42");
    req.portBase = 3344;
    req.debugSpeedKhz = 500;
    req.eraseMode = QStringLiteral("chip");
    req.startMode = QStringLiteral("attach");

    const App::GenerationResult gen1 = App::ProjectGenerator::generate(req);
    QVERIFY2(gen1.ok, qPrintable(gen1.message));

    // 解析 + 回填：env 用与首次生成相同的本机路径
    const App::McuProject project =
        App::McuProject::read(first.path() + QStringLiteral("/mcupack/mcu_project.json"));
    QVERIFY2(project.valid, qPrintable(project.error));

    App::RegenerationEnvironment env;
    env.toolchainFile = req.toolchainFile;
    env.cmsisIncludeDir = req.cmsisIncludeDir;
    env.cubeDir = req.cubeDir;
    env.ninjaPath = req.ninjaPath;
    const App::BackfillOutcome back = App::backfillRequestFromProject(project, env);
    QVERIFY2(back.ok, qPrintable(back.error));

    // 回填出的请求，工程参数逐项对得上（不是默认值巧合）
    QCOMPARE(back.request.packPath, req.packPath);
    QCOMPARE(back.request.deviceName, QStringLiteral("STM32F103ZE"));  // 订购型号→器件名
    QCOMPARE(back.request.kind, req.kind);
    QCOMPARE(back.request.projectName, req.projectName);
    QCOMPARE(back.request.gccDir, req.gccDir);
    QCOMPARE(back.request.stackSize, req.stackSize);
    QCOMPARE(back.request.heapSize, req.heapSize);
    QCOMPARE(back.request.warnLevel, req.warnLevel);
    QCOMPARE(back.request.userDefines, req.userDefines);
    QCOMPARE(back.request.userIncludeDirs, req.userIncludeDirs);
    QCOMPARE(back.request.extraLinkFlags, req.extraLinkFlags);
    QCOMPARE(back.request.selectedPeripherals, req.selectedPeripherals);
    QCOMPARE(back.request.debugBackend, req.debugBackend);
    QCOMPARE(back.request.probeSerial, req.probeSerial);
    QCOMPARE(back.request.portBase, req.portBase);
    QCOMPARE(back.request.debugSpeedKhz, req.debugSpeedKhz);
    QCOMPARE(back.request.startMode, req.startMode);

    // 再生成到第二目录，逐文件比对
    App::GenerationRequest req2 = back.request;
    req2.outputDir = second.path();
    const App::GenerationResult gen2 = App::ProjectGenerator::generate(req2);
    QVERIFY2(gen2.ok, qPrintable(gen2.message));
    QCOMPARE(gen2.files.size(), gen1.files.size());

    for (const QString &abs : gen1.files) {
        // generate() 返回绝对路径；转回相对路径，两边目录各自拼
        const QString rel = QDir(first.path()).relativeFilePath(abs);
        QFile f1(first.filePath(rel));
        QFile f2(second.filePath(rel));
        QVERIFY2(f1.open(QIODevice::ReadOnly), qPrintable(rel));
        QVERIFY2(f2.open(QIODevice::ReadOnly), qPrintable(rel));
        QByteArray a = f1.readAll();
        QByteArray b = f2.readAll();
        if (rel == QStringLiteral("mcupack/mcu_project.json")) {
            // generatedAt 每次生成都不同，抹掉这一行再比
            const auto stripTimestamp = [](QByteArray &bytes) {
                const QByteArrayList lines = bytes.split('\n');
                QByteArrayList kept;
                for (const QByteArray &line : lines) {
                    if (!line.contains("generatedAt"))
                        kept.append(line);
                }
                bytes = kept.join('\n');
            };
            stripTimestamp(a);
            stripTimestamp(b);
        }
        QVERIFY2(a == b, qPrintable(QStringLiteral("再生成内容不一致：") + rel));
    }

    // 无效工程 / 不认识模板 id：回填明确拒绝，不静默降级
    const App::BackfillOutcome invalid = App::backfillRequestFromProject(
        App::McuProject::parse(QByteArrayLiteral("{ bad")), env);
    QVERIFY(!invalid.ok);
    QVERIFY(!invalid.error.isEmpty());
}

// FreeRTOS 集成（阶段三）：数据层接线——freertos 段落档/读回/回填闭环。
// 默认关闭的老工程 JSON 不含 freertos 段（零回归）。
void GeneratorTests::freertosConfigRoundTrips()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZET6");
    req.outputDir = dir.path();
    req.projectName = QStringLiteral("frt_data");
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.freertosEnabled = true;
    req.freertosDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/freertos");
    req.freertosSpec.core = Domain::FreeRtosCore::CM4F;
    req.freertosSpec.heap = Domain::FreeRtosHeap::Heap5;
    req.freertosSpec.cpuClockHz = 168000000u;
    req.freertosSpec.tickRateHz = 500u;
    req.freertosSpec.totalHeapSize = 40960u;
    req.freertosSpec.maxPriorities = 7u;
    req.freertosSpec.minimalStackSize = 256u;
    req.freertosSpec.usePreemption = false;
    req.freertosSpec.supportStatic = false;

    const App::GenerationResult gen = App::ProjectGenerator::generate(req);
    QVERIFY2(gen.ok, qPrintable(gen.message));

    // 资产分相：核心源/port/heap/配置头落到 src/freertos/，且进 CMakeLists。
    QVERIFY(QFileInfo::exists(dir.path() + QStringLiteral("/src/freertos/tasks.c")));
    QVERIFY(QFileInfo::exists(dir.path() + QStringLiteral("/src/freertos/portable/GCC/ARM_CM4F/port.c")));
    QVERIFY(QFileInfo::exists(dir.path() + QStringLiteral("/src/freertos/portable/GCC/ARM_CM4F/portmacro.h")));
    QVERIFY(QFileInfo::exists(dir.path() + QStringLiteral("/src/freertos/portable/MemMang/heap_5.c")));
    QVERIFY(QFileInfo::exists(dir.path() + QStringLiteral("/src/freertos/include/FreeRTOSConfig.h")));
    QFile ch(dir.path() + QStringLiteral("/CMakeLists.txt"));
    QVERIFY(ch.open(QIODevice::ReadOnly));
    const QByteArray cmakeText = ch.readAll();
    QVERIFY(cmakeText.contains("src/freertos/tasks.c"));
    QVERIFY(cmakeText.contains("src/freertos/portable/GCC/ARM_CM4F/port.c"));
    QVERIFY(cmakeText.contains("src/freertos/include"));

    // 落档：JSON 有 freertos 段且值与 spec 一致（core/heap 用字符串）
    const QString jsonPath = dir.path() + QStringLiteral("/mcupack/mcu_project.json");
    QFile jf(jsonPath);
    QVERIFY(jf.open(QIODevice::ReadOnly));
    const QJsonDocument jd = QJsonDocument::fromJson(jf.readAll());
    const QJsonObject frt = jd.object().value(QStringLiteral("freertos")).toObject();
    QVERIFY(!frt.isEmpty());
    QCOMPARE(frt.value(QStringLiteral("enabled")).toBool(), true);
    QCOMPARE(frt.value(QStringLiteral("core")).toString(), QStringLiteral("CM4F"));
    QCOMPARE(frt.value(QStringLiteral("heap")).toString(), QStringLiteral("Heap5"));
    QCOMPARE(frt.value(QStringLiteral("cpuClockHz")).toInt(), 168000000);
    QCOMPARE(frt.value(QStringLiteral("tickRateHz")).toInt(), 500);
    QCOMPARE(frt.value(QStringLiteral("usePreemption")).toBool(), false);

    // 读回 + 回填
    const App::McuProject project = App::McuProject::read(jsonPath);
    QVERIFY2(project.valid, qPrintable(project.error));
    QVERIFY(project.freertosEnabled);
    QCOMPARE(project.freertosSpec.core, Domain::FreeRtosCore::CM4F);
    QCOMPARE(project.freertosSpec.heap, Domain::FreeRtosHeap::Heap5);
    QCOMPARE(project.freertosSpec.cpuClockHz, 168000000u);

    App::RegenerationEnvironment env;
    env.freertosDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/freertos");
    const App::BackfillOutcome back = App::backfillRequestFromProject(project, env);
    QVERIFY2(back.ok, qPrintable(back.error));
    QVERIFY(back.request.freertosEnabled);
    QCOMPARE(back.request.freertosSpec.core, Domain::FreeRtosCore::CM4F);
    QCOMPARE(back.request.freertosSpec.heap, Domain::FreeRtosHeap::Heap5);
    QCOMPARE(back.request.freertosSpec.totalHeapSize, 40960u);
    QCOMPARE(back.request.freertosDir, env.freertosDir);

    // 默认关闭：老口径 JSON 不含 freertos 段。
    QTemporaryDir dir2;
    QVERIFY(dir2.isValid());
    App::GenerationRequest plain = req;
    plain.outputDir = dir2.path();
    plain.projectName = QStringLiteral("no_frt");
    plain.freertosEnabled = false;
    const App::GenerationResult gen2 = App::ProjectGenerator::generate(plain);
    QVERIFY2(gen2.ok, qPrintable(gen2.message));
    QFile jf2(dir2.path() + QStringLiteral("/mcupack/mcu_project.json"));
    QVERIFY(jf2.open(QIODevice::ReadOnly));
    const QJsonObject root2 = QJsonDocument::fromJson(jf2.readAll()).object();
    QVERIFY(!root2.contains(QStringLiteral("freertos")));
}

// LVGL 集成（全链路）：数据层接线——lvgl 段落档/读回/回填闭环 + 资产收集。
// 默认关闭的老工程 JSON 不含 lvgl 段（零回归）。
void GeneratorTests::lvglConfigRoundTrips()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZET6");
    req.outputDir = dir.path();
    req.projectName = QStringLiteral("lvgl_data");
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.lvglEnabled = true;
    req.lvglDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/lvgl");
    req.lvglSpec.version = QStringLiteral("8.3.11");
    req.lvglSpec.horRes = 320;
    req.lvglSpec.verRes = 240;
    req.lvglSpec.colorDepth = 16;
    req.lvglSpec.useDefaultTheme = true;

    const App::GenerationResult gen = App::ProjectGenerator::generate(req);
    QVERIFY2(gen.ok, qPrintable(gen.message));

    // 2026-12-24：320x240x16 全帧缓冲 153,600B 超 F103ZE 64K RAM → 生成期直接
    // 告警（链接期 L6406E 的可读前置），不拦生成。
    QVERIFY2(gen.warnings.join(QLatin1Char('\n')).contains(QStringLiteral("帧缓冲")),
             qPrintable(gen.warnings.join(QLatin1Char(';'))));

    // 资产分相：全量 src + 顶层聚合头 + 精简配置 + 桩驱动落到 src/lvgl/，进 CMakeLists。
    QVERIFY(QFileInfo::exists(dir.path() + QStringLiteral("/src/lvgl/lvgl.h")));
    QVERIFY(QFileInfo::exists(dir.path() + QStringLiteral("/src/lvgl/src/core/lv_obj.c")));
    QVERIFY(QFileInfo::exists(dir.path() + QStringLiteral("/src/lvgl/lv_conf.h")));
    QVERIFY(QFileInfo::exists(dir.path() + QStringLiteral("/src/lvgl/lvgl_port.c")));
    const int srcCount = QDir(dir.path() + QStringLiteral("/src/lvgl/src"))
                             .entryList({"*.c"}, QDir::Files, QDir::Name).size();
    QVERIFY2(srcCount == 0, "顶层不应有 .c（全在子目录）");
    QFile ch(dir.path() + QStringLiteral("/CMakeLists.txt"));
    QVERIFY(ch.open(QIODevice::ReadOnly));
    const QByteArray cmakeText = ch.readAll();
    QVERIFY(cmakeText.contains("src/lvgl/src/core/lv_obj.c"));
    QVERIFY(cmakeText.contains("src/lvgl/lvgl_port.c"));
    QVERIFY(cmakeText.contains("src/lvgl"));   // include 目录

    // 精简配置回读：关掉大 widget，避免 64K RAM 溢出。
    QFile conf(dir.path() + QStringLiteral("/src/lvgl/lv_conf.h"));
    QVERIFY(conf.open(QIODevice::ReadOnly));
    const QByteArray confText = conf.readAll();
    QVERIFY(confText.contains("#define LV_USE_LABEL 1"));
    QVERIFY(confText.contains("#define LV_USE_WIN 0"));
    QVERIFY(confText.contains("#define LV_COLOR_DEPTH 16"));

    // main.c 真调用桩驱动（否则 --gc-sections 把 LVGL 全裁掉，集成是死代码）。
    QFile mainF(dir.path() + QStringLiteral("/src/user/main.c"));
    QVERIFY(mainF.open(QIODevice::ReadOnly));
    const QByteArray mainText = mainF.readAll();
    QVERIFY(mainText.contains("extern void lvgl_port_init(void);"));
    QVERIFY(mainText.contains("lvgl_port_init();"));

    // 落档：JSON 有 lvgl 段且值与 spec 一致。
    const QString jsonPath = dir.path() + QStringLiteral("/mcupack/mcu_project.json");
    QFile jf(jsonPath);
    QVERIFY(jf.open(QIODevice::ReadOnly));
    const QJsonObject lv = QJsonDocument::fromJson(jf.readAll()).object()
                               .value(QStringLiteral("lvgl")).toObject();
    QVERIFY(!lv.isEmpty());
    QCOMPARE(lv.value(QStringLiteral("enabled")).toBool(), true);
    QCOMPARE(lv.value(QStringLiteral("version")).toString(), QStringLiteral("8.3.11"));
    QCOMPARE(lv.value(QStringLiteral("horRes")).toInt(), 320);
    QCOMPARE(lv.value(QStringLiteral("verRes")).toInt(), 240);
    QCOMPARE(lv.value(QStringLiteral("colorDepth")).toInt(), 16);

    // 读回 + 回填。
    const App::McuProject project = App::McuProject::read(jsonPath);
    QVERIFY2(project.valid, qPrintable(project.error));
    QVERIFY(project.lvglEnabled);
    QCOMPARE(project.lvglSpec.version, QStringLiteral("8.3.11"));
    QCOMPARE(project.lvglSpec.horRes, quint16(320));
    App::RegenerationEnvironment env;
    env.lvglDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/lvgl");
    const App::BackfillOutcome back = App::backfillRequestFromProject(project, env);
    QVERIFY2(back.ok, qPrintable(back.error));
    QVERIFY(back.request.lvglEnabled);
    QCOMPARE(back.request.lvglSpec.verRes, quint16(240));
    QCOMPARE(back.request.lvglDir, env.lvglDir);

    // 默认关闭：老口径 JSON 不含 lvgl 段。
    QTemporaryDir dir2;
    QVERIFY(dir2.isValid());
    App::GenerationRequest plain = req;
    plain.outputDir = dir2.path();
    plain.projectName = QStringLiteral("no_lvgl");
    plain.lvglEnabled = false;
    const App::GenerationResult gen2 = App::ProjectGenerator::generate(plain);
    QVERIFY2(gen2.ok, qPrintable(gen2.message));
    QFile jf2(dir2.path() + QStringLiteral("/mcupack/mcu_project.json"));
    QVERIFY(jf2.open(QIODevice::ReadOnly));
    QVERIFY(!QJsonDocument::fromJson(jf2.readAll()).object().contains(QStringLiteral("lvgl")));
    QFile main2(dir2.path() + QStringLiteral("/src/user/main.c"));
    QVERIFY(main2.open(QIODevice::ReadOnly));
    QVERIFY(!main2.readAll().contains("lvgl_port_init"));
}

// LVGL 9.5.0（V9 能力档）：版本表 assetSubdir 指向 v9.5.0 子目录，顶层头清单
// 比 8.x 多两个，桩驱动与精简配置走 9.x API；数据层 round-trip 与 8.x 同链路。
void GeneratorTests::lvglV95RoundTrips()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZET6");
    req.outputDir = dir.path();
    req.projectName = QStringLiteral("lvgl_v95");
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.lvglEnabled = true;
    req.lvglDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/lvgl");
    req.lvglSpec.version = QStringLiteral("9.5.0");
    req.lvglSpec.horRes = 128;
    req.lvglSpec.verRes = 64;
    req.lvglSpec.colorDepth = 16;
    req.lvglSpec.useDefaultTheme = false;

    const App::GenerationResult gen = App::ProjectGenerator::generate(req);
    QVERIFY2(gen.ok, qPrintable(gen.message));
    // 128x64x16 = 16KB < 64K RAM：帧缓冲告警必须不出现（反向回归）。
    QVERIFY(!gen.warnings.join(QLatin1Char('\n')).contains(QStringLiteral("帧缓冲")));
    const QString root = dir.path() + QStringLiteral("/src/lvgl");
    QVERIFY(QFileInfo::exists(root + QStringLiteral("/lvgl.h")));
    QVERIFY(QFileInfo::exists(root + QStringLiteral("/lvgl_private.h")));
    QVERIFY(QFileInfo::exists(root + QStringLiteral("/lv_version.h")));
    QVERIFY(QFileInfo::exists(root + QStringLiteral("/src/display/lv_display.c")));
    QVERIFY(QFileInfo::exists(root + QStringLiteral("/src/drivers/display/st7735/lv_st7735.c")));

    QFile port(root + QStringLiteral("/lvgl_port.c"));
    QVERIFY(port.open(QIODevice::ReadOnly));
    const QByteArray portText = port.readAll();
    QVERIFY(portText.contains("lv_display_create"));
    QVERIFY(portText.contains("lv_display_set_flush_cb"));
    QVERIFY(!portText.contains("lv_disp_drv_register"));

    QFile conf(root + QStringLiteral("/lv_conf.h"));
    QVERIFY(conf.open(QIODevice::ReadOnly));
    const QByteArray confText = conf.readAll();
    QVERIFY(confText.contains("#define LV_USE_BUTTON 0"));
    QVERIFY(confText.contains("#define LV_USE_THEME_DEFAULT 0"));
    QVERIFY(confText.contains("#define LV_MEM_SIZE (12 * 1024U)"));

    QFile ch(dir.path() + QStringLiteral("/CMakeLists.txt"));
    QVERIFY(ch.open(QIODevice::ReadOnly));
    QVERIFY(ch.readAll().contains("src/lvgl/src/display/lv_display.c"));

    QFile mainF(dir.path() + QStringLiteral("/src/user/main.c"));
    QVERIFY(mainF.open(QIODevice::ReadOnly));
    QVERIFY(mainF.readAll().contains("lvgl_port_init();"));

    const QString jsonPath = dir.path() + QStringLiteral("/mcupack/mcu_project.json");
    const App::McuProject project = App::McuProject::read(jsonPath);
    QVERIFY2(project.valid, qPrintable(project.error));
    QVERIFY(project.lvglEnabled);
    QCOMPARE(project.lvglSpec.version, QStringLiteral("9.5.0"));
    QCOMPARE(project.lvglSpec.horRes, quint16(128));
    App::RegenerationEnvironment env;
    env.lvglDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/lvgl");
    const App::BackfillOutcome back = App::backfillRequestFromProject(project, env);
    QVERIFY2(back.ok, qPrintable(back.error));
    QVERIFY(back.request.lvglEnabled);
    QCOMPARE(back.request.lvglSpec.version, QStringLiteral("9.5.0"));
}

// 8.4.0 纳入验证：同 V8 档新增版本只加版本表一行，资产/配置/桩驱动/JSON 全链路通。
void GeneratorTests::lvglV840RoundTrips()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZET6");
    req.outputDir = dir.path();
    req.projectName = QStringLiteral("lvgl_v840");
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.lvglEnabled = true;
    req.lvglDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/lvgl");
    req.lvglSpec.version = QStringLiteral("8.4.0");
    req.lvglSpec.horRes = 128;
    req.lvglSpec.verRes = 64;
    req.lvglSpec.colorDepth = 16;
    req.lvglSpec.useDefaultTheme = true;

    const App::GenerationResult gen = App::ProjectGenerator::generate(req);
    QVERIFY2(gen.ok, qPrintable(gen.message));
    const QString root = dir.path() + QStringLiteral("/src/lvgl");
    QVERIFY(QFileInfo::exists(root + QStringLiteral("/lvgl.h")));
    QVERIFY(QFileInfo::exists(root + QStringLiteral("/src/core/lv_obj.c")));
    QVERIFY(QFileInfo::exists(root + QStringLiteral("/src/hal/lv_hal_disp.c")));
    QVERIFY(!QFileInfo::exists(root + QStringLiteral("/RTE_Components.h")));
    QVERIFY(!QFileInfo::exists(root + QStringLiteral("/lvgl_private.h")));

    QFile port(root + QStringLiteral("/lvgl_port.c"));
    QVERIFY(port.open(QIODevice::ReadOnly));
    const QByteArray portText = port.readAll();
    QVERIFY(portText.contains("lv_disp_drv_register"));
    QVERIFY(portText.contains("void lvgl_port_init(void);"));   // IAR --require_prototypes
    QVERIFY(!portText.contains("lv_display_create"));

    QFile conf(root + QStringLiteral("/lv_conf.h"));
    QVERIFY(conf.open(QIODevice::ReadOnly));
    const QByteArray confText = conf.readAll();
    QVERIFY(confText.contains("#define LV_USE_LABEL 1"));
    QVERIFY(confText.contains("#define LV_USE_WIN 0"));

    QFile ch(dir.path() + QStringLiteral("/CMakeLists.txt"));
    QVERIFY(ch.open(QIODevice::ReadOnly));
    const QByteArray cmakeText = ch.readAll();
    QVERIFY(cmakeText.contains("src/lvgl/src/core/lv_obj.c"));
    QVERIFY(cmakeText.contains("LV_CONF_INCLUDE_SIMPLE"));  // 不依赖 __has_include（IAR 8.32）

    QFile mainF(dir.path() + QStringLiteral("/src/user/main.c"));
    QVERIFY(mainF.open(QIODevice::ReadOnly));
    QVERIFY(mainF.readAll().contains("lvgl_port_init();"));

    const QString jsonPath = dir.path() + QStringLiteral("/mcupack/mcu_project.json");
    const App::McuProject project = App::McuProject::read(jsonPath);
    QVERIFY2(project.valid, qPrintable(project.error));
    QVERIFY(project.lvglEnabled);
    QCOMPARE(project.lvglSpec.version, QStringLiteral("8.4.0"));
    QCOMPARE(project.lvglSpec.horRes, quint16(128));
    App::RegenerationEnvironment env;
    env.lvglDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/lvgl");
    const App::BackfillOutcome back = App::backfillRequestFromProject(project, env);
    QVERIFY2(back.ok, qPrintable(back.error));
    QVERIFY(back.request.lvglEnabled);
    QCOMPARE(back.request.lvglSpec.version, QStringLiteral("8.4.0"));
}

// 组合场景：LVGL 与 FreeRTOS 同时启用——两套资产/JSON 段/main 接线共存，
// 互不覆盖。两组件各自的分相收集顺序执行（freertos 先、lvgl 后）。
void GeneratorTests::lvglWithRtCoexist()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZET6");
    req.outputDir = dir.path();
    req.projectName = QStringLiteral("lvgl_rt");
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.freertosEnabled = true;
    req.freertosDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/freertos");
    req.freertosSpec.core = Domain::FreeRtosCore::CM3;
    req.freertosSpec.heap = Domain::FreeRtosHeap::Heap4;
    req.freertosSpec.cpuClockHz = 72000000u;
    req.freertosSpec.totalHeapSize = 20480u;
    req.lvglEnabled = true;
    req.lvglDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/lvgl");
    req.lvglSpec.version = QStringLiteral("8.3.11");
    req.lvglSpec.horRes = 64;
    req.lvglSpec.verRes = 64;
    req.lvglSpec.colorDepth = 16;

    const App::GenerationResult gen = App::ProjectGenerator::generate(req);
    QVERIFY2(gen.ok, qPrintable(gen.message));

    // 两套资产同时落地，互不覆盖。
    QVERIFY(QFileInfo::exists(dir.path() + QStringLiteral("/src/freertos/tasks.c")));
    QVERIFY(QFileInfo::exists(dir.path() + QStringLiteral("/src/freertos/include/FreeRTOSConfig.h")));
    // 静态分配默认开：弱默认钩子随 AC6/armlink 全量链接所需一并落盘并登记源表。
    QVERIFY(QFileInfo::exists(dir.path() + QStringLiteral("/src/freertos/application_hooks.c")));
    QVERIFY(QFileInfo::exists(dir.path() + QStringLiteral("/src/lvgl/lvgl.h")));
    QVERIFY(QFileInfo::exists(dir.path() + QStringLiteral("/src/lvgl/lvgl_port.c")));

    QFile ch(dir.path() + QStringLiteral("/CMakeLists.txt"));
    QVERIFY(ch.open(QIODevice::ReadOnly));
    const QByteArray cmakeText = ch.readAll();
    QVERIFY(cmakeText.contains("src/freertos/tasks.c"));
    QVERIFY(cmakeText.contains("src/freertos/application_hooks.c"));
    QVERIFY(cmakeText.contains("src/lvgl/src/core/lv_obj.c"));

    // main 同时有 LVGL 桩初始化调用。
    QFile mf(dir.path() + QStringLiteral("/src/user/main.c"));
    QVERIFY(mf.open(QIODevice::ReadOnly));
    const QByteArray mainText = mf.readAll();
    QVERIFY(mainText.contains("extern void lvgl_port_init(void);"));
    QVERIFY(mainText.contains("lvgl_port_init();"));

    // 落档：JSON 双段都在。
    const QString jsonPath = dir.path() + QStringLiteral("/mcupack/mcu_project.json");
    QFile jf(jsonPath);
    QVERIFY(jf.open(QIODevice::ReadOnly));
    const QJsonObject root = QJsonDocument::fromJson(jf.readAll()).object();
    QVERIFY(root.contains(QStringLiteral("freertos")));
    QVERIFY(root.contains(QStringLiteral("lvgl")));

    // 读回 + 回填：两个 enabled 都还原。
    const App::McuProject project = App::McuProject::read(jsonPath);
    QVERIFY2(project.valid, qPrintable(project.error));
    QVERIFY(project.freertosEnabled);
    QVERIFY(project.lvglEnabled);
    App::RegenerationEnvironment env;
    env.freertosDir = req.freertosDir;
    env.lvglDir = req.lvglDir;
    const App::BackfillOutcome back = App::backfillRequestFromProject(project, env);
    QVERIFY2(back.ok, qPrintable(back.error));
    QVERIFY(back.request.freertosEnabled);
    QVERIFY(back.request.lvglEnabled);
}

// IAR 方言：FreeRTOS 走官方 portable/IAR/ARM_CMx（含 portasm.s），弱钩子改 #pragma weak。
void GeneratorTests::freertosIarPortAndHooks()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZET6");
    req.outputDir = dir.path();
    req.projectName = QStringLiteral("frt_iar");
    req.toolchainProfileId = QStringLiteral("iar");
    req.gccDir = QStringLiteral("C:/IAR EWARM/arm");
    req.cmsisIncludeDir = cmsisInclude();
    req.freertosEnabled = true;
    req.freertosDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/freertos");
    req.freertosSpec.core = Domain::FreeRtosCore::CM3;
    req.freertosSpec.heap = Domain::FreeRtosHeap::Heap4;
    req.freertosSpec.cpuClockHz = 72000000u;
    req.freertosSpec.totalHeapSize = 10240u;

    const App::GenerationResult gen = App::ProjectGenerator::generate(req);
    QVERIFY2(gen.ok, qPrintable(gen.message));

    const QString portPath = dir.path() + QStringLiteral("/src/freertos/portable/IAR/ARM_CM3/");
    QVERIFY(QFileInfo::exists(portPath + QStringLiteral("port.c")));
    QVERIFY(QFileInfo::exists(portPath + QStringLiteral("portasm.s")));
    QVERIFY(QFileInfo::exists(portPath + QStringLiteral("portmacro.h")));
    QVERIFY(!QFileInfo::exists(dir.path() + QStringLiteral("/src/freertos/portable/GCC")));

    QFile ch(dir.path() + QStringLiteral("/CMakeLists.txt"));
    QVERIFY(ch.open(QIODevice::ReadOnly));
    const QByteArray cmakeText = ch.readAll();
    QVERIFY(cmakeText.contains("src/freertos/portable/IAR/ARM_CM3/port.c"));
    QVERIFY(cmakeText.contains("src/freertos/portable/IAR/ARM_CM3/portasm.s"));
    QVERIFY(!cmakeText.contains("portable/GCC/ARM_CM3"));
    QVERIFY(cmakeText.contains("src/freertos/application_hooks.c"));

    QFile hh(dir.path() + QStringLiteral("/src/freertos/application_hooks.c"));
    QVERIFY(hh.open(QIODevice::ReadOnly));
    const QByteArray hooksText = hh.readAll();
    QVERIFY(hooksText.contains("#pragma weak vApplicationGetIdleTaskMemory"));
    QVERIFY(hooksText.contains("void vApplicationGetIdleTaskMemory(StaticTask_t **"));
    QVERIFY(!hooksText.contains("__attribute__((weak))"));

    const QStringList icfs = QDir(dir.path() + QStringLiteral("/ld"))
                                 .entryList({QStringLiteral("*.icf")}, QDir::Files, QDir::Name);
    QVERIFY2(!icfs.isEmpty(), "IAR project missing .icf link script");
    QFile icf(dir.path() + QStringLiteral("/ld/") + icfs.first());
    QVERIFY(icf.open(QIODevice::ReadOnly));
    QVERIFY(icf.readAll().contains("CSTACK"));
}

void GeneratorTests::halFreeRtosTickBridge()
{
    const QString pack = mcupackRepoRoot() + QStringLiteral("/tools/Keil.STM32F1xx_DFP.2.4.0.pack");
    const QString cube = mcupackRepoRoot() + QStringLiteral("/tools/sdk/cube");
    if (!QFileInfo::exists(pack) || !QFileInfo::exists(cube))
        QSKIP("Missing F1 DFP pack or STM32Cube assets");

    struct Variant
    {
        App::TemplateKind kind;
        bool withFrt;
    };
    const QVector<Variant> variants = {
        {App::TemplateKind::Hal, true},   // 冲突组合：SysTick 让位 port，HAL_IncTick 走 tick hook
        {App::TemplateKind::Hal, false},  // 裸 HAL 零回归
        {App::TemplateKind::Reg, true},   // 裸 REG+FreeRTOS 零回归
    };
    for (const Variant &v : variants) {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        App::GenerationRequest req;
        req.packPath = pack;
        req.deviceName = QStringLiteral("STM32F103ZE");
        req.outputDir = dir.path();
        req.kind = v.kind;
        req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.cmsisIncludeDir = cmsisInclude();
        req.cubeDir = cube;
        req.freertosEnabled = v.withFrt;
        req.freertosDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/freertos");
        req.freertosSpec.core = Domain::FreeRtosCore::CM3;
        req.freertosSpec.heap = Domain::FreeRtosHeap::Heap4;
        req.freertosSpec.cpuClockHz = 72000000u;
        req.freertosSpec.totalHeapSize = 10240u;
        const App::GenerationResult gen = App::ProjectGenerator::generate(req);
        QVERIFY2(gen.ok, qPrintable(gen.message));

        const QString mainC = readFile(dir.path() + QStringLiteral("/src/user/main.c"));
        const bool hasSysTick = mainC.contains(QStringLiteral("void SysTick_Handler(void)"));
        const bool hasTickHook = mainC.contains(QStringLiteral("void vApplicationTickHook(void)"));
        if (v.kind == App::TemplateKind::Hal && v.withFrt) {
            QVERIFY(!hasSysTick);
            QVERIFY(hasTickHook);
            QVERIFY(mainC.contains(QStringLiteral("HAL_IncTick();")));
            const QString frtCfg = readFile(
                dir.path() + QStringLiteral("/src/freertos/include/FreeRTOSConfig.h"));
            QVERIFY(frtCfg.contains(QStringLiteral("#define configUSE_TICK_HOOK 1")));
            const QString hooks = readFile(
                dir.path() + QStringLiteral("/src/freertos/application_hooks.c"));
            QVERIFY(hooks.contains(
                QStringLiteral("__attribute__((weak)) void vApplicationTickHook(void) {}")));
        } else {
            QVERIFY(!hasTickHook);
            if (v.kind == App::TemplateKind::Hal && !v.withFrt) {
                QVERIFY(hasSysTick);   // 裸 HAL 自带 SysTick_Handler -> HAL_IncTick
            } else {
                QVERIFY(!hasSysTick);  // REG+FreeRTOS：SysTick 由 FreeRTOS port 提供
                const QString frtCfg = readFile(
                    dir.path() + QStringLiteral("/src/freertos/include/FreeRTOSConfig.h"));
                QVERIFY(frtCfg.contains(QStringLiteral("#define configUSE_TICK_HOOK 0")));
            }
        }
    }
}

void GeneratorTests::freertosStartSchedulerTemplate()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZET6");
    req.outputDir = dir.path();
    req.projectName = QStringLiteral("frt_sched");
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.freertosEnabled = true;
    req.freertosDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/freertos");
    req.freertosSpec.core = Domain::FreeRtosCore::CM3;
    req.freertosSpec.heap = Domain::FreeRtosHeap::Heap4;
    req.freertosSpec.cpuClockHz = 72000000u;
    req.freertosSpec.totalHeapSize = 10240u;
    req.freertosSpec.startScheduler = true;

    const App::GenerationResult gen = App::ProjectGenerator::generate(req);
    QVERIFY2(gen.ok, qPrintable(gen.message));
    const QString mainPath = dir.path() + QStringLiteral("/src/user/main.c");
    const QString mainC = readFile(mainPath);
    QVERIFY(mainC.contains(QStringLiteral("#include \"FreeRTOS.h\"")));
    QVERIFY(mainC.contains(QStringLiteral("#include \"task.h\"")));
    QVERIFY(mainC.contains(QStringLiteral("static void mcupack_freertos_task(void *arg);")));
    QVERIFY(mainC.contains(QStringLiteral("xTaskCreate(")));
    QVERIFY(mainC.contains(QStringLiteral("vTaskStartScheduler();")));
    QVERIFY(mainC.contains(QStringLiteral("vTaskDelay(pdMS_TO_TICKS(200u));")));
    QVERIFY(!mainC.contains(QStringLiteral("xTaskCreateStatic(")));

    // JSON 落档 / 读回 / 回填：startScheduler 必须随 freertos 段往返。
    const QString jsonPath = dir.path() + QStringLiteral("/mcupack/mcu_project.json");
    const App::McuProject project = App::McuProject::read(jsonPath);
    QVERIFY2(project.valid, qPrintable(project.error));
    QVERIFY(project.freertosSpec.startScheduler);
    App::RegenerationEnvironment env;
    env.freertosDir = req.freertosDir;
    const App::BackfillOutcome back = App::backfillRequestFromProject(project, env);
    QVERIFY2(back.ok, qPrintable(back.error));
    QVERIFY(back.request.freertosSpec.startScheduler);

    // 静态分配分支：supportDynamic=false 时走 xTaskCreateStatic + 静态 TCB/栈。
    QTemporaryDir staticDir;
    QVERIFY(staticDir.isValid());
    req.outputDir = staticDir.path();
    req.freertosSpec.supportDynamic = false;
    const App::GenerationResult staticGen = App::ProjectGenerator::generate(req);
    QVERIFY2(staticGen.ok, qPrintable(staticGen.message));
    const QString staticMain = readFile(staticDir.path() + QStringLiteral("/src/user/main.c"));
    QVERIFY(staticMain.contains(QStringLiteral("xTaskCreateStatic(")));
    QVERIFY(staticMain.contains(QStringLiteral("static StaticTask_t mcupackFrtTcb;")));
    QVERIFY(staticMain.contains(QStringLiteral("static StackType_t mcupackFrtStack[")));
    QVERIFY(staticMain.contains(QStringLiteral("vTaskStartScheduler();")));

    // 默认关闭零回归：同样规格但不启调度器，main.c 一字不提内核 API。
    QTemporaryDir offDir;
    QVERIFY(offDir.isValid());
    req.outputDir = offDir.path();
    req.freertosSpec.supportDynamic = true;
    req.freertosSpec.startScheduler = false;
    const App::GenerationResult offGen = App::ProjectGenerator::generate(req);
    QVERIFY2(offGen.ok, qPrintable(offGen.message));
    const QString offMain = readFile(offDir.path() + QStringLiteral("/src/user/main.c"));
    QVERIFY(!offMain.contains(QStringLiteral("vTaskStartScheduler")));
    QVERIFY(!offMain.contains(QStringLiteral("mcupack_freertos_task")));
}

// 2026-12-24 用户定盘：Boot+App+Param（1 BOOT + 1 App + Param）也产出
// boot / app_a 两个构建目标；三方言链接脚本后缀各按方言（.ld/.sct/.icf），
// 供 IDE 侧按实盘文件与 layout.multiTarget 推导构建/运行目标。
void GeneratorTests::bootAppParamMultiTargetAcrossDialects()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));

    struct DialectCase
    {
        const char *profile;
        const char *ext;
    };
    const DialectCase cases[] = {
        {"gcc", ".ld"},
        {"ac6", ".sct"},
        {"iar", ".icf"}};

    for (const auto &c : cases) {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        App::GenerationRequest req;
        req.packPath = pack;
        req.deviceName = QStringLiteral("STM32F103ZE");
        req.outputDir = dir.path();
        req.projectName = QStringLiteral("bootapp");
        req.kind = App::TemplateKind::Reg;
        req.toolchainProfileId = QString::fromLatin1(c.profile);
        req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
        req.gccDir = QString::fromLatin1(c.profile) == QLatin1String("iar")
                         ? QStringLiteral("C:/IAR EWARM/arm")
                         : mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
        req.cmsisIncludeDir = cmsisInclude();
        req.partitions.partitions = {
            {QStringLiteral("BOOT"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u},
            {QStringLiteral("APP"), Domain::PartitionKind::App, 0x08004000u, 0x78000u},
            {QStringLiteral("PARAM"), Domain::PartitionKind::Param, 0x0807C000u, 0x4000u}};
        req.partitions.activeImage = QStringLiteral("BOOT");

        const App::GenerationResult gen = App::ProjectGenerator::generate(req);
        QVERIFY2(gen.ok, qPrintable(QStringLiteral("%1: %2").arg(c.profile, gen.message)));
        const QString ext = QString::fromLatin1(c.ext);
        QVERIFY2(QFileInfo::exists(dir.path() + QStringLiteral("/ld/boot") + ext),
                 qPrintable(QStringLiteral("%1 缺 ld/boot%2").arg(c.profile, ext)));
        QVERIFY2(QFileInfo::exists(dir.path() + QStringLiteral("/ld/app_a") + ext),
                 qPrintable(QStringLiteral("%1 缺 ld/app_a%2").arg(c.profile, ext)));
        const QString cm = readFile(dir.path() + QStringLiteral("/CMakeLists.txt"));
        QVERIFY(cm.contains(QStringLiteral("add_executable(boot")));
        QVERIFY(cm.contains(QStringLiteral("add_executable(app_a")));
        QVERIFY(QFileInfo::exists(dir.path() + QStringLiteral("/src/boot/main.c")));
        QVERIFY(QFileInfo::exists(dir.path() + QStringLiteral("/src/app/main.c")));
        // IAR --require_prototypes：F1 Flash 驱动强符号覆盖擦/写钩子，
        // 必须在同一 TU include partitions.h 看到原型（否则 Error[Pa045]）。
        const QString flash = readFile(dir.path() + QStringLiteral("/src/partition_flash_f1.c"));
        QVERIFY(flash.contains(QStringLiteral("#include \"partitions.h\"")));
        const QString json = readFile(dir.path() + QStringLiteral("/mcupack/mcu_project.json"));
        QVERIFY(json.contains(QStringLiteral("\"script\": \"ld/boot") + ext + QStringLiteral("\"")));
    }
}

// v2.125（M4-1）：再生成三段式——手改的 USER CODE 区与用户代码文件都不被覆盖。
// v2.127（M4-3）：板级预设数据表 —— key 唯一、按家族过滤、取值口径有人盯
// （BluePill PC13 低有效 USART1；NUCLEO PA5 高有效 USART2）。写错口径就是
// 生成后点不亮灯 / printf 没输出，这里钉死。
void GeneratorTests::v2127BoardPresets()
{
    const QVector<App::BoardPreset> all = App::allBoardPresets();
    QVERIFY2(all.size() >= 4, "板级预设数量骤减——表是不是被误删了？");
    QSet<QString> keys;
    for (const App::BoardPreset &p : all) {
        QVERIFY(!p.key.isEmpty());
        QVERIFY(!p.displayName.isEmpty());
        QVERIFY(!p.familyKeys.isEmpty());
        QVERIFY2(!keys.contains(p.key), qPrintable(QStringLiteral("重复 key：") + p.key));
        keys.insert(p.key);
        // HSE 必须落在 P3 的合法区间（1~50 MHz）；串口取值与 P3 下拉 userData 同域
        QVERIFY(p.hseHz >= 1000000u && p.hseHz <= 50000000u);
        QVERIFY(p.printfUart == QLatin1String("-")
                || p.printfUart.startsWith(QLatin1String("USART")));
        // LED 端口要么空（不点灯）要么单字母 A~G，引脚 0~15
        QVERIFY(p.ledPort.isEmpty()
                || (p.ledPort.size() == 1 && p.ledPort >= QLatin1String("A")
                    && p.ledPort <= QLatin1String("G")));
        QVERIFY(p.ledPort.isEmpty() || (p.ledPin >= 0 && p.ledPin <= 15));
    }

    // 家族过滤：f1 → BluePill + NUCLEO-F103RB；f4 → 两块 NUCLEO；未知家族 → 空
    QCOMPARE(App::boardPresetsForFamily(QStringLiteral("f1")).size(), 2);
    QCOMPARE(App::boardPresetsForFamily(QStringLiteral("f4")).size(), 2);
    QVERIFY(App::boardPresetsForFamily(QStringLiteral("nope")).isEmpty());

    // 精确查 + 取值口径
    const App::BoardPreset *bp = App::boardPresetFor(QStringLiteral("bluepill-f103"));
    QVERIFY(bp);
    QCOMPARE(bp->ledPort, QStringLiteral("C"));
    QCOMPARE(bp->ledPin, 13);
    QVERIFY(bp->ledActiveLow);   // 阳极接 3.3V：低电平点亮
    QCOMPARE(bp->printfUart, QStringLiteral("USART1"));
    QCOMPARE(bp->hseHz, 8000000u);

    const App::BoardPreset *nuc = App::boardPresetFor(QStringLiteral("nucleo-f411re"));
    QVERIFY(nuc);
    QCOMPARE(nuc->ledPort, QStringLiteral("A"));
    QCOMPARE(nuc->ledPin, 5);
    QVERIFY(!nuc->ledActiveLow);
    QCOMPARE(nuc->printfUart, QStringLiteral("USART2"));
    QCOMPARE(nuc->hseHz, 8000000u);

    QVERIFY(App::boardPresetFor(QStringLiteral("nope")) == nullptr);
}

void GeneratorTests::v2125RegeneratePreservesUserCodeAndProtectedRegion()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZET6");
    req.outputDir = tmp.path();
    req.projectName = QStringLiteral("regen");
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.hseHz = 8000000;
    const App::GenerationResult gen = App::ProjectGenerator::generate(req);
    QVERIFY2(gen.ok, qPrintable(gen.message));

    // 手改：在 CMakeLists 的 UserCMake 保护区里塞自定义行；改 src/user/main.c
    const QString cmakePath = tmp.filePath(QStringLiteral("CMakeLists.txt"));
    QFile cf(cmakePath);
    QVERIFY(cf.open(QIODevice::ReadOnly));
    QString cmakeText = QString::fromUtf8(cf.readAll());
    cf.close();
    QVERIFY(cmakeText.contains(QStringLiteral("USER CODE BEGIN UserCMake")));
    // 生成器落 CRLF，锚点不带换行，插在 BEGIN 行之后（新行用 \n 无所谓，合并按行处理）
    cmakeText.replace(QStringLiteral("# USER CODE BEGIN UserCMake"),
                      QStringLiteral("# USER CODE BEGIN UserCMake\nadd_library(mylib STATIC extra.c)"));
    QVERIFY(writeFixtureFile(cmakePath, cmakeText.toUtf8()));
    const QString userMain = tmp.filePath(QStringLiteral("src/user/main.c"));
    QVERIFY(writeFixtureFile(userMain,
                             QStringLiteral("/* 我的代码，不许被覆盖 */\nint mine(void){return 1;}\n")
                                 .toUtf8()));

    // 读事实 + 算计划（不落盘）：此时盘上文件还是手改后的
    App::RegenerationEnvironment env;
    env.toolchainFile = req.toolchainFile;
    env.cmsisIncludeDir = req.cmsisIncludeDir;
    const App::RegenerationFacts facts = App::readRegenerationFacts(tmp.path(), env);
    QVERIFY2(facts.ok, qPrintable(facts.error));
    const App::RegenerationPlan plan = App::planRegeneration(facts);
    QVERIFY2(plan.ok, qPrintable(plan.error));
    // 用户代码文件即使出现在 render 清单里也被标记跳过
    bool sawUserSkip = false;
    for (const App::RegenerationChange &ch : plan.changes) {
        if (ch.relativePath.endsWith(QStringLiteral("src/user/main.c"))) {
            QVERIFY(ch.userCodeSkipped);
            sawUserSkip = true;
        }
    }
    QVERIFY(sawUserSkip);
    QVERIFY(plan.preserved.contains(QStringLiteral("CMakeLists.txt")));

    // 落盘
    QString err;
    QVERIFY2(App::applyRegeneration(tmp.path(), plan, &err), qPrintable(err));

    // 断言：保护区内用户行还在，用户代码逐字节没动
    QFile cf2(cmakePath);
    QVERIFY(cf2.open(QIODevice::ReadOnly));
    const QString cmakeAfter = QString::fromUtf8(cf2.readAll());
    QVERIFY(cmakeAfter.contains(QStringLiteral("add_library(mylib STATIC extra.c)")));
    QFile uf(userMain);
    QVERIFY(uf.open(QIODevice::ReadOnly));
    QVERIFY(QString::fromUtf8(uf.readAll()).contains(QStringLiteral("我的代码，不许被覆盖")));
}

// v2.134：零改动再生成时，内容与渲染产物一致的盘上文件标记 upToDate 且不进
// plan.writes——全量重写会 touch 所有生成物 mtime，零 diff 也拖 CMake 重新配置。
void GeneratorTests::v2134RegenerateSkipsUpToDateWrites()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZET6");
    req.outputDir = tmp.path();
    req.projectName = QStringLiteral("regen");
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.hseHz = 8000000;
    const App::GenerationResult gen = App::ProjectGenerator::generate(req);
    QVERIFY2(gen.ok, qPrintable(gen.message));

    // 手不改任何文件：马上算再生成计划。只有 mcu_project.json 因 generatedAt
    // 时间戳每次渲染必变而进 writes，其余生成物都应 upToDate 跳过。
    App::RegenerationEnvironment env;
    env.toolchainFile = req.toolchainFile;
    env.cmsisIncludeDir = req.cmsisIncludeDir;
    const App::RegenerationFacts facts = App::readRegenerationFacts(tmp.path(), env);
    QVERIFY2(facts.ok, qPrintable(facts.error));
    const App::RegenerationPlan plan = App::planRegeneration(facts);
    QVERIFY2(plan.ok, qPrintable(plan.error));

    bool sawCmakeUpToDate = false;
    for (const App::RegenerationChange &ch : plan.changes) {
        if (ch.relativePath == QLatin1String("CMakeLists.txt")) {
            QVERIFY(ch.existed);
            QVERIFY2(ch.upToDate, "CMakeLists 零改动却没标 upToDate——跳过写盘逻辑失效？");
            QVERIFY(ch.diffPreview.isEmpty());
            sawCmakeUpToDate = true;
        }
    }
    QVERIFY(sawCmakeUpToDate);
    bool cmakeInWrites = false;
    for (const Infra::TextFile &w : plan.writes) {
        if (w.relativePath == QLatin1String("CMakeLists.txt"))
            cmakeInWrites = true;
    }
    QVERIFY2(!cmakeInWrites, "upToDate 文件混进了 plan.writes——mtime 会白 touch");
    // 落盘后 CMakeLists 逐字节不变
    QFile cf(tmp.filePath(QStringLiteral("CMakeLists.txt")));
    QVERIFY(cf.open(QIODevice::ReadOnly));
    const QString before = QString::fromUtf8(cf.readAll());
    cf.close();
    QString err;
    QVERIFY2(App::applyRegeneration(tmp.path(), plan, &err), qPrintable(err));
    QVERIFY(cf.open(QIODevice::ReadOnly));
    QVERIFY2(QString::fromUtf8(cf.readAll()) == before, "跳过写盘后 CMakeLists 反而变了？");
}

// v2.46-C「Run 页随时换调试器」：updateDebug 只动 debug 段，其余段原样保留；
// 字段映射与生成器写盘共用 debugSectionToJson——这边跑一遍闭环，改名漏改会红。
void GeneratorTests::updateDebugRewritesOnlyDebugSection()
{
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZET6");
    req.outputDir = tmp.path();
    req.projectName = QStringLiteral("dbgwrite");
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.hseHz = 8000000;
    req.ledPort = QStringLiteral("E");
    req.ledPin = 5;

    const App::GenerationResult res = App::ProjectGenerator::generate(req);
    QVERIFY2(res.ok, qPrintable(res.message));

    const QString jsonPath = tmp.path() + QStringLiteral("/mcupack/mcu_project.json");
    const App::McuProject before = App::McuProject::read(jsonPath);
    QVERIFY2(before.valid, qPrintable(before.error));
    // R13：req 未显式设置，flashVerify 走默认 true——生成落盘后再读回应一致
    QVERIFY(before.debug.flashVerify == true);

    App::McuProjectDebug next = before.debug;
    next.backend = QStringLiteral("openocd");
    next.probeSerial = QStringLiteral("fedcba987654");
    next.connectMode = QStringLiteral("pre-reset");
    next.eraseMode = QStringLiteral("chip");
    next.flashVerify = true;
    next.portBase = 5555;
    next.timeoutSec = 99;
    next.startMode = QStringLiteral("attach");   // v2.114 M3：仅连接三态
    next.speedKhz = 1800;   // v2.115 M3：适配器速率
    QString err;
    QVERIFY2(App::McuProject::updateDebug(jsonPath, next, &err), qPrintable(err));

    const App::McuProject after = App::McuProject::read(jsonPath);
    QVERIFY2(after.valid, qPrintable(after.error));
    // debug 段换新
    QCOMPARE(after.debug.backend, QStringLiteral("openocd"));
    QCOMPARE(after.debug.probeSerial, QStringLiteral("fedcba987654"));
    QCOMPARE(after.debug.connectMode, QStringLiteral("pre-reset"));
    QCOMPARE(after.debug.eraseMode, QStringLiteral("chip"));
    QVERIFY(after.debug.flashVerify);
    QCOMPARE(after.debug.portBase, 5555);
    QCOMPARE(after.debug.timeoutSec, 99);
    // v2.114（M3 attach）：startMode 三态闭环；attach 时旧字段 runAfterFlash
    // 归一为 false，避免只读旧字段的工具误判成"下载并运行"
    QCOMPARE(after.debug.startMode, QStringLiteral("attach"));
    QCOMPARE(after.debug.speedKhz, 1800);   // v2.115 M3：写读闭环
    const QJsonObject afterDbg =
        QJsonDocument::fromJson(readFile(jsonPath).toUtf8()).object().value(QStringLiteral("debug")).toObject();
    QVERIFY(!afterDbg.value(QStringLiteral("runAfterFlash")).toBool());
    // 老工程（无 startMode 键，runAfterFlash=true）→ 推导 startMode=run
    QJsonObject legacy = QJsonDocument::fromJson(readFile(jsonPath).toUtf8()).object();
    QJsonObject legacyDbg = legacy.value(QStringLiteral("debug")).toObject();
    legacyDbg.remove(QStringLiteral("startMode"));
    legacyDbg[QStringLiteral("runAfterFlash")] = true;
    legacy[QStringLiteral("debug")] = legacyDbg;
    const App::McuProject fromLegacy = App::McuProject::parse(QJsonDocument(legacy).toJson());
    QVERIFY2(fromLegacy.valid, qPrintable(fromLegacy.error));
    QCOMPARE(fromLegacy.debug.startMode, QStringLiteral("run"));
    // v2.115（M3）：老工程（无 speedKhz 键）→ 0，后端默认不被悄悄改写
    legacyDbg.remove(QStringLiteral("speedKhz"));
    legacy[QStringLiteral("debug")] = legacyDbg;
    const App::McuProject fromNoSpeed =
        App::McuProject::parse(QJsonDocument(legacy).toJson());
    QVERIFY2(fromNoSpeed.valid, qPrintable(fromNoSpeed.error));
    QCOMPARE(fromNoSpeed.debug.speedKhz, 0);
    // 其余段原样保留
    QCOMPARE(after.projectName, before.projectName);
    QCOMPARE(after.deviceName, before.deviceName);
    QCOMPARE(after.templateId, before.templateId);
    QCOMPARE(after.gccDir, before.gccDir);
    QCOMPARE(after.hseHz, before.hseHz);
    QCOMPARE(after.ledPort, before.ledPort);
    QCOMPARE(after.ledPin, before.ledPin);
    QCOMPARE(after.interruptCount, before.interruptCount);

    // 写不动的文件要给人话，不能静默假成功
    QString err2;
    QVERIFY(!App::McuProject::updateDebug(
        tmp.path() + QStringLiteral("/no-such-dir/mcu_project.json"), next, &err2));
    QVERIFY(!err2.isEmpty());

    // F13-1（v2.145）：dirtyKeys 非空 = 字段级合并——仅覆盖 dirty 键，盘上
    // 其余键（兄弟 RC 落盘的值）原样保留；陈旧缓存的键不整段冲掉盘上值。
    {
        // 模拟兄弟 RC 先落盘：backend=jlink、speedKhz=500
        App::McuProjectDebug sibling = after.debug;
        sibling.backend = QStringLiteral("jlink");
        sibling.speedKhz = 500;
        QVERIFY2(App::McuProject::updateDebug(jsonPath, sibling, &err), qPrintable(err));
        // 本 RC 持陈旧缓存，只改 connectMode 且只声明 dirty=connectMode
        App::McuProjectDebug mine = before.debug;
        mine.connectMode = QStringLiteral("under-reset");
        const QSet<QString> dirty{QStringLiteral("connectMode")};
        QVERIFY2(App::McuProject::updateDebug(jsonPath, mine, &err, dirty),
                 qPrintable(err));
        const App::McuProject merged = App::McuProject::read(jsonPath);
        QVERIFY2(merged.valid, qPrintable(merged.error));
        QCOMPARE(merged.debug.backend, QStringLiteral("jlink"));   // 兄弟的键保留
        QCOMPARE(merged.debug.speedKhz, 500);                       // 兄弟的键保留
        QCOMPARE(merged.debug.connectMode, QStringLiteral("under-reset")); // 我的键生效
        QVERIFY(merged.debug.flashVerify == after.debug.flashVerify);      // 其余键不冲
        // 盘上陌生键（旧工具写入的）在合并时原样保留
        QJsonObject raw = QJsonDocument::fromJson(readFile(jsonPath).toUtf8()).object();
        QJsonObject dbg = raw.value(QStringLiteral("debug")).toObject();
        dbg[QStringLiteral("futureKey")] = QStringLiteral("keep-me");
        raw[QStringLiteral("debug")] = dbg;
        QFile rewritten(jsonPath);
        QVERIFY(rewritten.open(QIODevice::WriteOnly | QIODevice::Truncate));
        rewritten.write(QJsonDocument(raw).toJson(QJsonDocument::Indented)
                            .replace("\n", "\r\n"));
        rewritten.close();
        QVERIFY2(App::McuProject::updateDebug(jsonPath, merged.debug, &err,
                                              QSet<QString>{QStringLiteral("speedKhz")}),
                 qPrintable(err));
        const QJsonObject afterMerge =
            QJsonDocument::fromJson(readFile(jsonPath).toUtf8()).object()
                .value(QStringLiteral("debug")).toObject();
        QCOMPARE(afterMerge.value(QStringLiteral("futureKey")).toString(),
                 QStringLiteral("keep-me"));
    }
}

void GeneratorTests::rejectsUnsafeProjectNames_data()
{
    QTest::addColumn<QString>("name");
    const QStringList names{QStringLiteral("../../escape"), QStringLiteral("..\\escape"),
                            QStringLiteral("/absolute"), QStringLiteral("C:/absolute"),
                            QStringLiteral("a:b"), QStringLiteral("a b"), QStringLiteral("a\"b"),
                            QStringLiteral(".."), QStringLiteral("trailing."), QStringLiteral("CON"),
                            QStringLiteral("nul.txt"), QStringLiteral("${name}"), QStringLiteral("a\nb")};
    for (int i = 0; i < names.size(); ++i)
        QTest::newRow(qPrintable(QString::number(i))) << names.at(i);
}

void GeneratorTests::rejectsUnsafeProjectNames()
{
    QFETCH(QString, name);
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString root = tmp.filePath(QStringLiteral("project"));
    const QString existing = root + QStringLiteral("/ld/original.ld");
    const QString outside = tmp.filePath(QStringLiteral("escape.ld"));
    QVERIFY(writeFixtureFile(existing, "original"));
    QVERIFY(writeFixtureFile(outside, "outside"));

    App::GenerationRequest req;
    req.packPath = f1Pack();
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.projectName = name;
    req.outputDir = root;
    req.force = true;
    const auto result = App::ProjectGenerator::generate(req);
    QVERIFY(!result.ok);
    QVERIFY2(result.message.contains(QStringLiteral("非法工程名")), qPrintable(result.message));
    QVERIFY(result.files.isEmpty());
    QCOMPARE(readFile(existing), QStringLiteral("original"));
    QCOMPARE(readFile(outside), QStringLiteral("outside"));
    QVERIFY(!QFileInfo::exists(root + QStringLiteral("/src")));
}

void GeneratorTests::acceptsPortableProjectName()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    App::GenerationRequest req;
    req.packPath = f1Pack();
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.projectName = QStringLiteral("board-1.v2");
    req.outputDir = tmp.filePath(QStringLiteral("nested/project"));
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    const auto result = App::ProjectGenerator::generate(req);
    QVERIFY2(result.ok, qPrintable(result.message));
    QVERIFY(QFileInfo::exists(req.outputDir + QStringLiteral("/ld/board-1.v2.ld")));
    for (const QString &path : result.files)
        QVERIFY2(path.startsWith(req.outputDir + QLatin1Char('/')) && QFileInfo(path).isFile(), qPrintable(path));
}

void GeneratorTests::failedAssetReadPreservesExistingProject()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    App::GenerationRequest req;
    req.packPath = f1Pack();
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.outputDir = tmp.filePath(QStringLiteral("project"));
    req.force = true;
    req.cmsisIncludeDir = cmsisInclude();
    req.toolchainFile = tmp.filePath(QStringLiteral("not-a-file"));
    QVERIFY(QDir().mkpath(req.toolchainFile));
    const QString existing = req.outputDir + QStringLiteral("/ld/stm32f103ze.ld");
    QVERIFY(writeFixtureFile(existing, "original linker script"));

    const auto result = App::ProjectGenerator::generate(req);
    QVERIFY(!result.ok);
    QVERIFY2(result.message.contains(QStringLiteral("读工具链文件失败")), qPrintable(result.message));
    QVERIFY(result.files.isEmpty());
    QCOMPARE(readFile(existing), QStringLiteral("original linker script"));
    QVERIFY(!QFileInfo::exists(req.outputDir + QStringLiteral("/src")));
}

void GeneratorTests::outputConflictPreservesExistingProject()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    App::GenerationRequest req;
    req.packPath = f1Pack();
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.outputDir = tmp.filePath(QStringLiteral("project"));
    req.force = true;
    req.cmsisIncludeDir = cmsisInclude();
    // 审核问题 8：工具链文件是必需资产，必须在冲突检查之前配齐，才能走到写盘的冲突路径
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    const QString existing = req.outputDir + QStringLiteral("/ld/stm32f103ze.ld");
    QVERIFY(writeFixtureFile(existing, "original linker script"));
    QVERIFY(QDir().mkpath(req.outputDir + QStringLiteral("/mcupack/mcu_project.json")));

    const auto result = App::ProjectGenerator::generate(req);
    QVERIFY(!result.ok);
    QVERIFY2(result.message.contains(QStringLiteral("类型冲突")), qPrintable(result.message));
    QVERIFY(result.files.isEmpty());
    QCOMPARE(readFile(existing), QStringLiteral("original linker script"));
    QVERIFY(!QFileInfo::exists(req.outputDir + QStringLiteral("/src")));
}

void GeneratorTests::rejectsUnsafeOutputPaths_data()
{
    QTest::addColumn<QString>("path");
    const QStringList paths{QStringLiteral("../outside.txt"), QStringLiteral("a/../../outside.txt"),
                            QStringLiteral("/absolute"), QStringLiteral("C:/absolute"),
                            QStringLiteral("..\\outside.txt"), QStringLiteral("a:stream"),
                            QStringLiteral("a//b"), QStringLiteral("a/./b"),
                            QStringLiteral("a./b"), QStringLiteral("a /b"),
                            QStringLiteral("con.txt"), QStringLiteral("a/LPT1"), QString()};
    for (int i = 0; i < paths.size(); ++i)
        QTest::newRow(qPrintable(QString::number(i))) << paths.at(i);
}

void GeneratorTests::rejectsUnsafeOutputPaths()
{
    QFETCH(QString, path);
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString root = tmp.filePath(QStringLiteral("project"));
    QVERIFY(writeFixtureFile(root + QStringLiteral("/keep.txt"), "original"));
    QVERIFY(writeFixtureFile(tmp.filePath(QStringLiteral("outside.txt")), "outside"));
    QString error;
    QVERIFY(!Infra::writeTextFiles(root, {{QStringLiteral("keep.txt"), QStringLiteral("changed")},
                                        {path, QStringLiteral("bad")}}, true, &error));
    QVERIFY2(error.contains(QStringLiteral("非法输出相对路径")), qPrintable(error));
    QCOMPARE(readFile(root + QStringLiteral("/keep.txt")), QStringLiteral("original"));
    QCOMPARE(readFile(tmp.filePath(QStringLiteral("outside.txt"))), QStringLiteral("outside"));
}

void GeneratorTests::rejectsDuplicateOutputPaths()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(writeFixtureFile(tmp.filePath(QStringLiteral("keep.txt")), "original"));
    QString error;
    QVERIFY(!Infra::writeTextFiles(tmp.path(),
                                  {{QStringLiteral("keep.txt"), QStringLiteral("first")},
                                   {QStringLiteral("KEEP.txt"), QStringLiteral("second")}}, true, &error));
    QVERIFY2(error.contains(QStringLiteral("重复")), qPrintable(error));
    QCOMPARE(readFile(tmp.filePath(QStringLiteral("keep.txt"))), QStringLiteral("original"));
}

void GeneratorTests::rejectsLinkedOutputPaths_data()
{
    QTest::addColumn<bool>("linkedRoot");
    QTest::newRow("root") << true;
    QTest::newRow("subdirectory") << false;
}

void GeneratorTests::rejectsLinkedOutputPaths()
{
    QFETCH(bool, linkedRoot);
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString outside = tmp.filePath(QStringLiteral("outside"));
    const QString root = tmp.filePath(QStringLiteral("project"));
    const QString link = linkedRoot ? root : root + QStringLiteral("/linked");
    QVERIFY(writeFixtureFile(outside + QStringLiteral("/keep.txt"), "outside"));
    QVERIFY(QDir().mkpath(QFileInfo(link).absolutePath()));
#ifdef Q_OS_WIN
    QCOMPARE(QProcess::execute(qEnvironmentVariable("ComSpec"),
                              {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"),
                               QDir::toNativeSeparators(link), QDir::toNativeSeparators(outside)}), 0);
#else
    QVERIFY(QFile::link(outside, link));
#endif
    QString error;
    const QString relative = linkedRoot ? QStringLiteral("keep.txt") : QStringLiteral("linked/keep.txt");
    const bool written = Infra::writeTextFiles(root, {{relative, QStringLiteral("changed")}}, true, &error);
#ifdef Q_OS_WIN
    const bool removed = QDir().rmdir(link);
#else
    const bool removed = QFile::remove(link);
#endif
    QVERIFY(!written);
    QVERIFY2(error.contains(QStringLiteral("符号链接或目录联接")), qPrintable(error));
    QCOMPARE(readFile(outside + QStringLiteral("/keep.txt")), QStringLiteral("outside"));
    QVERIFY(removed);
}

void GeneratorTests::rollsBackCommittedFiles()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(writeFixtureFile(tmp.filePath(QStringLiteral("keep.txt")), "original"));
    QString error;
    const QVector<Infra::TextFile> files{
        {QStringLiteral("keep.txt"), QStringLiteral("changed")},
        {QStringLiteral("block"), QStringLiteral("not a directory")},
        {QStringLiteral("block/child.txt"), QStringLiteral("cannot commit")}
    };
    QVERIFY(!Infra::writeTextFiles(tmp.path(), files, true, &error));
    QVERIFY2(error.contains(QStringLiteral("类型冲突")), qPrintable(error));
    QVERIFY(!error.contains(QStringLiteral("回滚未完成")));
    QCOMPARE(readFile(tmp.filePath(QStringLiteral("keep.txt"))), QStringLiteral("original"));
    QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("block"))));
}

void GeneratorTests::rollsBackCreatedDirectories()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString root = tmp.filePath(QStringLiteral("new/project"));
    QString error;
    QVERIFY(!Infra::writeTextFiles(root,
                                  {{QStringLiteral("nested/first.txt"), QStringLiteral("first")},
                                   {QStringLiteral("block"), QStringLiteral("not a directory")},
                                   {QStringLiteral("block/child.txt"), QStringLiteral("cannot commit")}},
                                  false, &error));
    QVERIFY2(error.contains(QStringLiteral("类型冲突")), qPrintable(error));
    QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("new"))));
}

void GeneratorTests::preservesUnrelatedFilesOnSuccess()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(writeFixtureFile(tmp.filePath(QStringLiteral("keep.txt")), "original"));
    QVERIFY(writeFixtureFile(tmp.filePath(QStringLiteral("user.txt")), "user data"));
    QString error;
    QVERIFY2(Infra::writeTextFiles(tmp.path(),
                                  {{QStringLiteral("keep.txt"), QStringLiteral("changed")},
                                   {QStringLiteral("src/new.txt"), QStringLiteral("new")}}, true, &error),
             qPrintable(error));
    QCOMPARE(readFile(tmp.filePath(QStringLiteral("keep.txt"))), QStringLiteral("changed"));
    QCOMPARE(readFile(tmp.filePath(QStringLiteral("user.txt"))), QStringLiteral("user data"));
    QCOMPARE(readFile(tmp.filePath(QStringLiteral("src/new.txt"))), QStringLiteral("new"));
}

void GeneratorTests::hiddenFilesRequireOverwrite()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(writeFixtureFile(tmp.filePath(QStringLiteral(".hidden")), "user data"));
    QString error;
    QVERIFY(!Infra::writeTextFiles(tmp.path(), {{QStringLiteral("new.txt"), QStringLiteral("new")}}, false, &error));
    QVERIFY2(error.contains(QStringLiteral("非空")), qPrintable(error));
    QCOMPARE(readFile(tmp.filePath(QStringLiteral(".hidden"))), QStringLiteral("user data"));
    QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("new.txt"))));
}

#ifdef Q_OS_WIN
void GeneratorTests::rollsBackWhenExistingFileIsLocked()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString first = tmp.filePath(QStringLiteral("first.txt"));
    const QString locked = tmp.filePath(QStringLiteral("locked.txt"));
    QVERIFY(writeFixtureFile(first, "first original"));
    QVERIFY(writeFixtureFile(locked, "locked original"));
    const HANDLE handle = CreateFileW(reinterpret_cast<LPCWSTR>(locked.utf16()), GENERIC_READ,
                                      FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    QVERIFY(handle != INVALID_HANDLE_VALUE);
    QString error;
    const bool written = Infra::writeTextFiles(tmp.path(),
                                              {{QStringLiteral("first.txt"), QStringLiteral("changed")},
                                               {QStringLiteral("new/file.txt"), QStringLiteral("new")},
                                               {QStringLiteral("locked.txt"), QStringLiteral("changed")}},
                                              true, &error);
    CloseHandle(handle);
    QVERIFY(!written);
    QVERIFY2(error.contains(QStringLiteral("备份原文件失败")), qPrintable(error));
    QVERIFY(!error.contains(QStringLiteral("回滚未完成")));
    QCOMPARE(readFile(first), QStringLiteral("first original"));
    QCOMPARE(readFile(locked), QStringLiteral("locked original"));
    QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("new"))));
}
#endif

#ifdef Q_OS_WIN
void GeneratorTests::rejectsUnavailableOutputRoot()
{
    const QFileInfoList drives = QDir::drives();
    QString unavailable;
    for (const QChar letter : QStringLiteral("QRSTUVWXYZ")) {
        const QString root = QString(letter) + QStringLiteral(":/");
        bool taken = false;
        for (const QFileInfo &drive : drives) {
            if (drive.absolutePath().compare(root, Qt::CaseInsensitive) == 0) {
                taken = true;
                break;
            }
        }
        if (!taken) {
            unavailable = root;
            break;
        }
    }
    if (unavailable.isEmpty())
        QSKIP("所有候选盘符都已映射，无法构造不存在的根");
    QString error;
    // 旧实现在这里会死循环（根不存在时 absolutePath 原地返回）
    QVERIFY(!Infra::writeTextFiles(unavailable + QStringLiteral("mcupack/project"),
                                  {{QStringLiteral("a.txt"), QStringLiteral("a")}}, false, &error));
    QVERIFY2(error.contains(QStringLiteral("输出根目录不存在")), qPrintable(error));
}

void GeneratorTests::rollbackReportsLockedCreatedDirectory()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString locked = tmp.filePath(QStringLiteral("locked.txt"));
    QVERIFY(writeFixtureFile(locked, "locked original"));
    const HANDLE fileHandle = CreateFileW(reinterpret_cast<LPCWSTR>(locked.utf16()), GENERIC_READ,
                                          FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                          FILE_ATTRIBUTE_NORMAL, nullptr);
    QVERIFY(fileHandle != INVALID_HANDLE_VALUE);

    //  watcher：等 nested/first.txt 装上后抓住 sub 目录句柄（不带 FILE_SHARE_DELETE），
    //  回滚时 rmdir(sub) 必然失败，验证失败会被报告而不是静默吞掉。
    const QString sub = tmp.filePath(QStringLiteral("sub"));
    std::atomic<HANDLE> dirHandle{INVALID_HANDLE_VALUE};
    std::thread watcher([&] {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (std::chrono::steady_clock::now() < deadline) {
            if (QFileInfo::exists(tmp.filePath(QStringLiteral("sub/first.txt")))) {
                dirHandle = CreateFileW(reinterpret_cast<LPCWSTR>(sub.utf16()), GENERIC_READ,
                                        FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                        FILE_FLAG_BACKUP_SEMANTICS, nullptr);
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    QVector<Infra::TextFile> files{{QStringLiteral("sub/first.txt"), QStringLiteral("first")}};
    for (int i = 0; i < 30; ++i)
        files.append({QStringLiteral("pad-%1.txt").arg(i), QStringLiteral("padding")});
    files.append({QStringLiteral("locked.txt"), QStringLiteral("changed")});
    QString error;
    const bool written = Infra::writeTextFiles(tmp.path(), files, true, &error);
    watcher.join();
    if (dirHandle != INVALID_HANDLE_VALUE)
        CloseHandle(dirHandle);
    CloseHandle(fileHandle);
    QVERIFY(!written);
    QVERIFY2(error.contains(QStringLiteral("备份原文件失败")), qPrintable(error));
    QVERIFY2(error.contains(QStringLiteral("无法移除已创建的目录")), qPrintable(error));
    QVERIFY2(error.contains(QStringLiteral("保留恢复目录")), qPrintable(error));
    QVERIFY(QFileInfo::exists(sub));
    QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("sub/first.txt"))));
    QCOMPARE(readFile(locked), QStringLiteral("locked original"));
}
#else
void GeneratorTests::stagesInsideOutputWhenParentReadOnly()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString parent = tmp.filePath(QStringLiteral("shared"));
    const QString output = parent + QStringLiteral("/project");
    QVERIFY(QDir().mkpath(output));
    QVERIFY(QFile::setPermissions(parent, QFile::ReadOwner | QFile::ExeOwner));
    QString error;
    const bool written = Infra::writeTextFiles(output, {{QStringLiteral("a.txt"), QStringLiteral("a")}},
                                             false, &error);
    QFile::setPermissions(parent, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    QVERIFY2(written, qPrintable(error));
    QCOMPARE(readFile(output + QStringLiteral("/a.txt")), QStringLiteral("a"));
}
#endif

void GeneratorTests::resolvesVariantFacts()
{
    const QByteArray xml = R"XML(<package vendor="Audit" name="Variants"><devices>
      <family Dfamily="Family"><device Dname="BASE1234">
        <compile header="Base.h" define="BASE"/>
        <memory id="IROM1" start="0x08000000" size="0x10000" startup="1"/>
        <memory id="IRAM1" start="0x20000000" size="0x4000"/>
        <variant Dvariant="BASE1234S"><compile header="Small.h" define="SMALL"/>
          <memory id="IROM1" size="0x8000"/></variant>
        <variant Dvariant="BASE1234L"><compile header="Large.h" define="LARGE"/>
          <memory id="IROM1" size="0x20000"/></variant>
      </device></family></devices></package>)XML";
    QString error;
    const auto index = Domain::PdscReader::parse(xml, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    const auto smallVariant = App::DeviceResolver::resolve(index, QStringLiteral("base1234-s"));
    const auto large = App::DeviceResolver::resolve(index, QStringLiteral("BASE1234L"));
    QVERIFY(smallVariant.device && large.device);
    QCOMPARE(smallVariant.strategy, QStringLiteral("exact-variant"));
    QCOMPARE(large.strategy, QStringLiteral("exact-variant"));
    QCOMPARE(smallVariant.device->name, QStringLiteral("BASE1234S"));
    QCOMPARE(smallVariant.device->compileHeader, QStringLiteral("Small.h"));
    QCOMPARE(large.device->compileHeader, QStringLiteral("Large.h"));
    QVERIFY(Domain::LdScriptBuilder::buildFor(*smallVariant.device, &error)
                .contains(QStringLiteral("__ROM_SIZE = 0x00008000")));
    QVERIFY(Domain::LdScriptBuilder::buildFor(*large.device, &error)
                .contains(QStringLiteral("__ROM_SIZE = 0x00020000")));
    const auto parent = App::DeviceResolver::resolve(index, QStringLiteral("BASE1234"));
    QVERIFY(parent.device);
    QCOMPARE(parent.strategy, QStringLiteral("exact-name"));
    QCOMPARE(parent.device->codeSizeBytes(), 0x10000u);
    QVERIFY(!App::DeviceResolver::resolve(index, QStringLiteral("BASE1234S1234")).device);
}

// ---- P1 外设寄存器视图：SVD 缓存 ----

void GeneratorTests::svdCachePathMirrorsPackEntry()
{
    using namespace App;
    const QString project = QStringLiteral("C:/prj/demo");
    // 缓存镜像 pack 内相对路径：json 的 svd 怎么写，缓存就怎么放
    QCOMPARE(svdCachePath(project, QStringLiteral("SVD/STM32F103xx.svd")),
             QDir::fromNativeSeparators(QDir(project).filePath(
                 QStringLiteral("mcupack/SVD/STM32F103xx.svd"))));
    // 可疑条目一律给空：缓存分支不许成为穿越后门
    QVERIFY(svdCachePath(project, QString()).isEmpty());
    QVERIFY(svdCachePath(project, QStringLiteral("../evil.svd")).isEmpty());
    QVERIFY(svdCachePath(project, QStringLiteral("/abs.svd")).isEmpty());
    QVERIFY(svdCachePath(project, QStringLiteral("a\\b.svd")).isEmpty());
    QVERIFY(svdCachePath(project, QStringLiteral("C:/x.svd")).isEmpty());
}

void GeneratorTests::extractsSvdFromPackIntoCache()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString project = tmp.path();

    QString error;
    const QString svd = App::extractSvdToCache(
        f1Pack(), QStringLiteral("SVD/STM32F103xx.svd"), project, &error);
    QVERIFY2(!svd.isEmpty(), qPrintable(error));
    QVERIFY(svd.endsWith(QStringLiteral("mcupack/SVD/STM32F103xx.svd")));
    QFileInfo info(svd);
    QVERIFY(info.exists());
    QVERIFY(info.size() > 0);
    QFile f(svd);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QVERIFY(f.read(16).startsWith(QStringLiteral("<?xml").toUtf8()));
    f.close();

    // 重抽覆盖：把缓存改坏再抽，内容应恢复
    QVERIFY(f.open(QIODevice::ReadWrite));
    QVERIFY(f.resize(3));
    f.close();
    QString error2;
    const QString again = App::extractSvdToCache(
        f1Pack(), QStringLiteral("SVD/STM32F103xx.svd"), project, &error2);
    QCOMPARE(again, svd);
    QVERIFY(QFileInfo(svd).size() > 3);
}

void GeneratorTests::svdCacheFallsBackToStaleCopyWhenPackUnavailable()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString project = tmp.path();

    // 工程 json 带 svd 但 pack 路径失效：没有缓存 → 拿不到，且给得出原因
    QString error;
    const QString none = App::extractSvdToCache(
        QStringLiteral("Z:/no/such.pack"), QStringLiteral("SVD/STM32F103xx.svd"),
        project, &error);
    QVERIFY(none.isEmpty());
    QVERIFY(!error.isEmpty());

    // 有旧缓存 → 退回旧缓存，调试不因 SVD 断
    QDir().mkpath(QDir(project).filePath(QStringLiteral("mcupack/SVD")));
    QFile stale(QDir(project).filePath(QStringLiteral("mcupack/SVD/STM32F103xx.svd")));
    QVERIFY(stale.open(QIODevice::WriteOnly));
    stale.write("<stale/>");
    stale.close();
    QString error2;
    const QString fallback = App::extractSvdToCache(
        QStringLiteral("Z:/no/such.pack"), QStringLiteral("SVD/STM32F103xx.svd"),
        project, &error2);
    QCOMPARE(fallback, stale.fileName());
    QVERIFY(error2.isEmpty());
}

// ---- 浮动外设面板：SVD 只读解析 ----

void GeneratorTests::svdParserResolvesPeripheralsAndDerivedGroups()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QString error;
    const QString svd = App::extractSvdToCache(
        f1Pack(), QStringLiteral("SVD/STM32F103xx.svd"), tmp.path(), &error);
    QVERIFY2(!svd.isEmpty(), qPrintable(error));

    const auto peripherals = App::parseSvdPeripherals(svd, &error);
    QVERIFY2(!peripherals.isEmpty(), qPrintable(error));

    // STM32F103xx.svd：31 个定义外设 + 22 个 derivedFrom（整表继承父寄存器换基址）
    QCOMPARE(peripherals.size(), 53);
    int totalRegisters = 0;
    for (const auto &periph : peripherals)
        totalRegisters += periph.registers.size();
    QCOMPARE(totalRegisters, 722);   // 449 定义 + 273 继承

    const auto gpioa = std::find_if(peripherals.cbegin(), peripherals.cend(),
                                    [](const App::SvdPeripheral &p) {
        return p.name == QStringLiteral("GPIOA");
    });
    QVERIFY2(gpioa != peripherals.cend(), "GPIOA 缺失");
    QCOMPARE(gpioa->baseAddress, 0x40010800ull);
    const auto crl = std::find_if(gpioa->registers.cbegin(), gpioa->registers.cend(),
                                  [](const App::SvdRegister &r) {
        return r.name == QStringLiteral("CRL");
    });
    QVERIFY2(crl != gpioa->registers.cend(), "GPIOA CRL 缺失");
    QCOMPARE(crl->address, 0x40010800ull);   // 基址 + 0

    // derivedFrom="GPIOA" 的 GPIOB：寄存器表照搬，但地址必须落在自己的基址上
    const auto gpiob = std::find_if(peripherals.cbegin(), peripherals.cend(),
                                    [](const App::SvdPeripheral &p) {
        return p.name == QStringLiteral("GPIOB");
    });
    QVERIFY2(gpiob != peripherals.cend(), "GPIOB 缺失");
    QCOMPARE(gpiob->baseAddress, 0x40010C00ull);
    QCOMPARE(gpiob->registers.size(), gpioa->registers.size());
    const auto bcr = std::find_if(gpiob->registers.cbegin(), gpiob->registers.cend(),
                                  [](const App::SvdRegister &r) {
        return r.name == QStringLiteral("CRL");
    });
    QVERIFY2(bcr != gpiob->registers.cend(), "GPIOB CRL 缺失");
    QCOMPARE(bcr->address, 0x40010C00ull);   // 不能泄漏 GPIOA 的地址

    // 位域随寄存器整表继承：GPIOA CRL 有 MODE0/CNF0/...，GPIOB CRL 同样齐全
    QCOMPARE(crl->access, QStringLiteral("RW"));
    QCOMPARE(gpioa->registers.size(), gpiob->registers.size());
    QCOMPARE(bcr->fields.size(), crl->fields.size());
    QVERIFY2(!crl->fields.isEmpty(), "GPIOA CRL 位域缺失");
    const auto mode0 = std::find_if(crl->fields.cbegin(), crl->fields.cend(),
                                    [](const App::SvdField &f) {
        return f.name == QStringLiteral("MODE0");
    });
    QVERIFY2(mode0 != crl->fields.cend(), "CRL MODE0 缺失");
    QCOMPARE(mode0->bitOffset, 0);
    QCOMPARE(mode0->bitWidth, 2);
    const auto cnf7 = std::find_if(crl->fields.cbegin(), crl->fields.cend(),
                                   [](const App::SvdField &f) {
        return f.name == QStringLiteral("CNF7");
    });
    QVERIFY2(cnf7 != crl->fields.cend(), "CRL CNF7 缺失");
    QCOMPARE(cnf7->bitOffset, 30);
    QCOMPARE(cnf7->bitWidth, 2);
}

void GeneratorTests::svdParserRejectsMissingFile()
{
    QString error;
    QVERIFY(App::parseSvdPeripherals(QStringLiteral("Z:/no/such.svd"), &error).isEmpty());
    QVERIFY(!error.isEmpty());
}

// v2.70 评审 A19：旧 toU32 把 -1 / "abc" / 1.5 / 超 quint32 一律变 0，
// stackSize 进链接脚本后是运行期 HardFault，而且错误发生在几步之外。
// 现在要当场报人话；同时合法值与"缺字段的旧工程"必须一字不改地照旧。
void GeneratorTests::mcuProjectRejectsInvalidNumericFields()
{
    const QString head = QStringLiteral(
        "{\"schema\":\"mcupack/1\",\"projectName\":\"p\",\"device\":{\"name\":\"STM32F103ZE\"}");
    const auto parseWith = [&head](const QString &extra) {
        return App::McuProject::parse((head + extra + QStringLiteral("}")).toUtf8());
    };

    // ① 合法值回归（与 generatedProjectJsonReadsBack 同口径）
    const auto good = parseWith(QStringLiteral(
        ",\"link\":{\"stackSize\":1024,\"heapSize\":3072,\"ramSizeOverride\":0},"
        "\"runtime\":{\"hseHz\":8000000,\"interrupts\":60}"));
    QVERIFY2(good.valid, qPrintable(good.error));
    QCOMPARE(good.stackSize, 1024u);
    QCOMPARE(good.heapSize, 3072u);
    QCOMPARE(good.ramSizeOverride, 0u);
    QCOMPARE(good.hseHz, 8000000u);
    QCOMPARE(good.interruptCount, 60);   // 合法值逐字节保真（回读不改报告字段）

    // ② 缺 link / runtime 段：v2.22 之前的老工程仍可读（默认值，不报错）
    const auto legacy = parseWith(QString());
    QVERIFY2(legacy.valid, qPrintable(legacy.error));
    QCOMPARE(legacy.stackSize, 0u);
    QCOMPARE(legacy.hseHz, 0u);
    QCOMPARE(legacy.interruptCount, 0);   // 缺 interrupts 键回退 0，旧工程照读

    // ③ 0 是合法语义的字段不能被误拒（heap 0 / ram override 0 / hse 0 = HSI）
    const auto zeros = parseWith(QStringLiteral(
        ",\"link\":{\"stackSize\":512,\"heapSize\":0,\"ramSizeOverride\":0},"
        "\"runtime\":{\"hseHz\":0}"));
    QVERIFY2(zeros.valid, qPrintable(zeros.error));

    // ④ 非法值：valid=false + error 含字段全名，绝不静默变 0
    const QStringList bad = {
        QStringLiteral(",\"link\":{\"stackSize\":-1}"),
        QStringLiteral(",\"link\":{\"stackSize\":0}"),
        QStringLiteral(",\"link\":{\"stackSize\":\"abc\"}"),
        QStringLiteral(",\"link\":{\"stackSize\":1.5}"),
        QStringLiteral(",\"link\":{\"stackSize\":4294967296}"),
        QStringLiteral(",\"link\":{\"stackSize\":null}"),
        QStringLiteral(",\"link\":{\"heapSize\":true}"),
        QStringLiteral(",\"runtime\":{\"hseHz\":100000001}"),
        // O1：interrupts 非法值不再静默变 0（负数/小数/字符串/越界/null）
        QStringLiteral(",\"runtime\":{\"interrupts\":-1}"),
        QStringLiteral(",\"runtime\":{\"interrupts\":1.5}"),
        QStringLiteral(",\"runtime\":{\"interrupts\":\"abc\"}"),
        QStringLiteral(",\"runtime\":{\"interrupts\":65536}"),
        QStringLiteral(",\"runtime\":{\"interrupts\":null}"),
    };
    for (const QString &extra : bad) {
        const auto p = parseWith(extra);
        QVERIFY2(!p.valid, qPrintable(extra));
        QVERIFY2(!p.error.isEmpty(), qPrintable(extra));
    }
    const auto stackBad = parseWith(QStringLiteral(",\"link\":{\"stackSize\":-1}"));
    QVERIFY(stackBad.error.contains(QStringLiteral("link.stackSize")));
    QVERIFY(stackBad.error.contains(QStringLiteral("-1")));
    const auto hseBad = parseWith(QStringLiteral(",\"runtime\":{\"hseHz\":100000001}"));
    QVERIFY(hseBad.error.contains(QStringLiteral("runtime.hseHz")));
    // O1：error 必须带字段全名 runtime.interrupts 与实际值，便于定位
    const auto interruptsBad = parseWith(QStringLiteral(",\"runtime\":{\"interrupts\":-1}"));
    QVERIFY(interruptsBad.error.contains(QStringLiteral("runtime.interrupts")));
    QVERIFY(interruptsBad.error.contains(QStringLiteral("-1")));
}

void GeneratorTests::v2135RegenerateKeepsNinjaPath()
{
    // v2.135 / F5-2：env.ninjaPath 必须贯穿回填→渲染→再生成，CMAKE_MAKE_PROGRAM 不丢。
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString ninja = QStringLiteral("D:/tools/ninja/ninja.exe");
    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZET6");
    req.outputDir = tmp.path();
    req.projectName = QStringLiteral("regen_ninja");
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.hseHz = 8000000;
    req.ninjaPath = ninja;
    const App::GenerationResult gen = App::ProjectGenerator::generate(req);
    QVERIFY2(gen.ok, qPrintable(gen.message));

    const QString presetPath = tmp.filePath(QStringLiteral("CMakePresets.json"));
    auto readPreset = [&presetPath]() -> QString {
        QFile f(presetPath);
        if (!f.open(QIODevice::ReadOnly))
            return QString();
        return QString::fromUtf8(f.readAll());
    };
    const QString before = readPreset();
    QVERIFY2(!before.isEmpty(), "读不到首次生成的 CMakePresets.json");
    QVERIFY2(before.contains(QStringLiteral("CMAKE_MAKE_PROGRAM")),
             "首次生成未写 CMAKE_MAKE_PROGRAM——夹具前提不成立");

    App::RegenerationEnvironment env;
    env.toolchainFile = req.toolchainFile;
    env.cmsisIncludeDir = req.cmsisIncludeDir;
    env.ninjaPath = ninja;   // IDE 修复后的行为：与首次生成同一来源
    const App::RegenerationFacts facts = App::readRegenerationFacts(tmp.path(), env);
    QVERIFY2(facts.ok, qPrintable(facts.error));
    QCOMPARE(facts.request.ninjaPath, ninja);
    const App::RegenerationPlan plan = App::planRegeneration(facts, /*computeDiff=*/false);
    QVERIFY2(plan.ok, qPrintable(plan.error));
    QString err;
    QVERIFY2(App::applyRegeneration(tmp.path(), plan, &err), qPrintable(err));
    const QString after = readPreset();
    QVERIFY2(!after.isEmpty(), "读不到再生成后的 CMakePresets.json");
    QVERIFY2(after.contains(QStringLiteral("CMAKE_MAKE_PROGRAM")),
             "再生成抹掉 CMAKE_MAKE_PROGRAM——ninjaPath 未回填（F5-2）");
    QVERIFY2(after.contains(ninja), "再生成后的 ninja 路径与首次生成不一致");
}

void GeneratorTests::v2135PeripheralForConcurrentValueSemantics()
{
    // v2.135 / F5-1：v2.134 把 render 挪进 worker 后，peripheralFor 会被 worker
    // 与主线程向导（P3/摘要页）并发调用。旧实现（无锁 static QHash 缓存 + 返回
    // 缓存内部指针）在首次插入时可能写坏缓存 / 让指针失效。用全新 familyKey
    // 强制首次插入发生在并发窗口内；每个线程独立校验值拷贝内容。
    const QString family = QStringLiteral("stress_concurrent_f1");
    std::atomic<int> mismatches(0);
    const auto worker = [&family, &mismatches](int seed) {
        const QStringList keys = {QStringLiteral("adc"), QStringLiteral("can"),
                                  QStringLiteral("rtc"), QStringLiteral("__absent__")};
        for (int i = 0; i < 400; ++i) {
            const QString key = keys.at((i + seed) % keys.size());
            const auto m = App::TemplateCatalog::peripheralFor(key, family);
            if (key == QStringLiteral("__absent__")) {
                if (m.has_value())
                    ++mismatches;
            } else if (!m.has_value() || m->key != key || m->displayName.isEmpty()) {
                ++mismatches;
            }
        }
    };
    std::thread t1(worker, 0), t2(worker, 1), t3(worker, 2), t4(worker, 3);
    worker(4);   // 主线程参与，模拟向导与 worker 并发
    t1.join();
    t2.join();
    t3.join();
    t4.join();
    QCOMPARE(mismatches.load(), 0);
}

void GeneratorTests::v2136RegenerateKeepsNewlibSwitches()
{
    // v2.136 / F6-1：首次探测发现工具链缺 nano.specs（useNano=false）的工程，
    // 再生成必须保持 OFF、release-size preset 变体不出现；version/capabilities
    // 也要原样保真，否则 JSON 被抹空、preset 变体漂移（第 6 轮审核发现）。
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));
    QTemporaryDir first;
    QTemporaryDir second;
    QVERIFY(first.isValid() && second.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZET6");
    req.outputDir = first.path();
    req.projectName = QStringLiteral("nonano");
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    req.toolchainProbed = true;                                    // 模拟探测过
    req.toolchainReport.compilerVersion = QStringLiteral("12.3.1-no-nano");
    req.toolchainReport.capabilities = {QStringLiteral("nosysSpecs")};  // 没有 nanoSpecs

    const App::GenerationResult gen1 = App::ProjectGenerator::generate(req);
    QVERIFY2(gen1.ok, qPrintable(gen1.message));

    const auto readBytes = [](const QString &path) -> QByteArray {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    const QByteArray preset1 = readBytes(first.filePath(QStringLiteral("CMakePresets.json")));
    QVERIFY2(!preset1.isEmpty(), "读不到首次生成的 CMakePresets.json");
    QVERIFY(preset1.contains("\"MCU_USE_NANO\": \"OFF\""));
    QVERIFY(!preset1.contains("\"name\": \"release-size\""));   // F6-1 后果之一

    const App::McuProject project =
        App::McuProject::read(first.filePath(QStringLiteral("mcupack/mcu_project.json")));
    QVERIFY2(project.valid, qPrintable(project.error));
    QVERIFY(project.hasNanoNosysInJson);
    QVERIFY(!project.useNano);
    QVERIFY(project.useNosys);
    QCOMPARE(project.toolchainVersion, QStringLiteral("12.3.1-no-nano"));
    QCOMPARE(project.toolchainCapabilities, QStringList{QStringLiteral("nosysSpecs")});

    // IDE/CLI 再生成的真实路径：env 未探测，只能靠 JSON 留档还原
    App::RegenerationEnvironment env;
    env.toolchainFile = req.toolchainFile;
    env.cmsisIncludeDir = req.cmsisIncludeDir;
    const App::BackfillOutcome back = App::backfillRequestFromProject(project, env);
    QVERIFY2(back.ok, qPrintable(back.error));
    QVERIFY(back.request.useNanoNosysFromProject);
    QVERIFY(!back.request.projectUseNano);
    QCOMPARE(back.request.toolchainReport.compilerVersion, project.toolchainVersion);
    QCOMPARE(back.request.toolchainReport.capabilities, project.toolchainCapabilities);

    App::GenerationRequest req2 = back.request;
    req2.outputDir = second.path();
    const App::GenerationResult gen2 = App::ProjectGenerator::generate(req2);
    QVERIFY2(gen2.ok, qPrintable(gen2.message));
    const QByteArray preset2 = readBytes(second.filePath(QStringLiteral("CMakePresets.json")));
    QCOMPARE(preset2, preset1);   // 逐字节：OFF 与无 release-size 变体都保持

    // JSON 除 generatedAt 外逐字节一致（version/capabilities 未被抹空）
    const auto stripTimestamp = [](QByteArray &bytes) {
        QByteArrayList kept;
        for (const QByteArray &line : bytes.split('\n')) {
            if (!line.contains("generatedAt"))
                kept.append(line);
        }
        bytes = kept.join('\n');
    };
    QByteArray json1 = readBytes(first.filePath(QStringLiteral("mcupack/mcu_project.json")));
    QByteArray json2 = readBytes(second.filePath(QStringLiteral("mcupack/mcu_project.json")));
    stripTimestamp(json1);
    stripTimestamp(json2);
    QCOMPARE(json2, json1);

    // 老工程（缺 useNano/useNosys 键）不误判为 OFF：回退历史默认 true
    QByteArrayList legacyLines;
    for (const QByteArray &line : json1.split('\n')) {
        if (!line.contains("useNano") && !line.contains("useNosys"))
            legacyLines.append(line);
    }
    const App::McuProject legacy = App::McuProject::parse(legacyLines.join('\n'));
    QVERIFY2(legacy.valid, qPrintable(legacy.error));
    QVERIFY(!legacy.hasNanoNosysInJson);
    QVERIFY(legacy.useNano && legacy.useNosys);
}

void GeneratorTests::v2137RegenerateBacksUpDroppedRegions()
{
    // v2.137 / F6-2：模板升级删掉旧保护区时，用户行必须抢救到备份文件；
    // 第二轮再生成不得重复写入/追加（幂等），备份不冒充生成物。
    const QString pack = f1Pack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(QStringLiteral("夹具缺失：") + pack));
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZET6");
    req.outputDir = tmp.path();
    req.projectName = QStringLiteral("dropbackup");
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = cmsisInclude();
    const App::GenerationResult gen = App::ProjectGenerator::generate(req);
    QVERIFY2(gen.ok, qPrintable(gen.message));

    // 在 CMakeLists.txt 里塞一个"旧工程有、新模板无"的保护区 + 自定义用户行
    const QString cmPath = tmp.filePath(QStringLiteral("CMakeLists.txt"));
    QFile cm(cmPath);
    QVERIFY(cm.open(QIODevice::ReadOnly));
    QString cmText = QString::fromUtf8(cm.readAll());
    cm.close();
    const QString anchor = QStringLiteral("# USER CODE END UserCMake");
    QVERIFY(cmText.contains(anchor));
    cmText.replace(anchor, anchor + QStringLiteral("\n# USER CODE BEGIN LegacyCustom\n")
                               + QStringLiteral("add_compile_definitions(LEGACY_KEEP=1)\n")
                               + QStringLiteral("# USER CODE END LegacyCustom\n"));
    QVERIFY(cm.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(cm.write(cmText.toUtf8()), static_cast<qint64>(cmText.toUtf8().size()));
    cm.close();

    App::RegenerationEnvironment env;
    env.toolchainFile = req.toolchainFile;
    env.cmsisIncludeDir = req.cmsisIncludeDir;
    const App::RegenerationFacts facts = App::readRegenerationFacts(tmp.path(), env);
    QVERIFY2(facts.ok, qPrintable(facts.error));
    const App::RegenerationPlan plan = App::planRegeneration(facts, /*computeDiff=*/false);
    QVERIFY2(plan.ok, qPrintable(plan.error));

    const QString backupRel = QStringLiteral("mcupack/dropped_CMakeLists.txt.txt");
    bool inWrites = false;
    for (const Infra::TextFile &w : plan.writes) {
        if (w.relativePath == backupRel)
            inWrites = true;
    }
    QVERIFY2(inWrites, "丢弃区未进入备份写入计划");
    QString err;
    QVERIFY2(App::applyRegeneration(tmp.path(), plan, &err), qPrintable(err));

    QFile bf(tmp.filePath(backupRel));
    QVERIFY(bf.open(QIODevice::ReadOnly));
    const QString backup = QString::fromUtf8(bf.readAll());
    QVERIFY(backup.contains(QStringLiteral("USER CODE BEGIN LegacyCustom")));
    QVERIFY(backup.contains(QStringLiteral("add_compile_definitions(LEGACY_KEEP=1)")));
    QFile outCm(cmPath);
    QVERIFY(outCm.open(QIODevice::ReadOnly));
    QVERIFY(!QString::fromUtf8(outCm.readAll()).contains(QStringLiteral("LegacyCustom")));

    // 第二轮：旧区已随上一轮落盘消失，备份不应再写、也不应重复追加
    const App::RegenerationFacts facts2 = App::readRegenerationFacts(tmp.path(), env);
    const App::RegenerationPlan plan2 = App::planRegeneration(facts2, /*computeDiff=*/false);
    for (const Infra::TextFile &w : plan2.writes)
        QVERIFY2(w.relativePath != backupRel, "第二轮又写了备份，抢救备份不幂等");
    QFile bf2(tmp.filePath(backupRel));
    QVERIFY(bf2.open(QIODevice::ReadOnly));
    QCOMPARE(QString::fromUtf8(bf2.readAll()), backup);
}

QTEST_MAIN(GeneratorTests)
