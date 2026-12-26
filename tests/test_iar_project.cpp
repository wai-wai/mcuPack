// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段五 T5.2：IAR 裸机工程方言纯函数单测。
//   * ICF 链接配置 / VTOR 锚点（domain）
//   * IAR 工具链文件渲染（domain）
//   * startup.c / syscalls.c 的 IAR 方言分支 + Gcc 零回归（app）
//   * CMakeLists 的 ielftool/objcopy 分支（app）
// 全部离线断言；真机 iccarm/ilinkarm/ielftool 编译链接在 T5.2 验收里另做。

#include <QtTest>

#include "icf_script_builder.h"
#include "arm_toolchain_file.h"
#include "ld_script_builder.h"
#include "project_renderer.h"
#include "core_profile.h"
#include "devicedescriptor.h"
#include "compiler_dialect.h"
#include "partitions.h"

using namespace McuPack;

namespace {

Domain::LdConfig f407Cfg()
{
    Domain::LdConfig cfg;
    cfg.romStart = 0x08000000u;
    cfg.romSize = 0x00080000u;   // 512 KB
    cfg.ramStart = 0x20000000u;
    cfg.ramSize = 0x00010000u;   // 64 KB
    cfg.stackSize = 0x400u;
    cfg.heapSize = 0xC00u;
    return cfg;
}

Domain::DeviceDescriptor f407Device()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32F407VE");
    dev.vendor = QStringLiteral("STMicroelectronics");
    dev.family = QStringLiteral("STM32F4");
    dev.compileHeader = QStringLiteral("Drivers/CMSIS/Device/ST/stm32f4xx.h");
    dev.compileDefines = {QStringLiteral("STM32F407xx")};
    dev.clockHz = 168000000u;
    Domain::MemoryRegion rom;
    rom.id = QStringLiteral("IROM1");
    rom.start = 0x08000000u;
    rom.size = 0x00080000u;
    rom.isStartup = true;
    Domain::MemoryRegion ram;
    ram.id = QStringLiteral("IRAM1");
    ram.start = 0x20000000u;
    ram.size = 0x00010000u;
    ram.isDefault = true;
    dev.memories = {rom, ram};
    return dev;
}

Domain::PartitionLayout twoSlotLayout()
{
    Domain::PartitionLayout layout;
    layout.activeImage = QStringLiteral("app_a");
    Domain::MemoryPartition boot;
    boot.name = QStringLiteral("boot");
    boot.start = 0x08000000u;
    boot.size = 0x00010000u;
    boot.kind = Domain::PartitionKind::Boot;
    Domain::MemoryPartition app;
    app.name = QStringLiteral("app_a");
    app.start = 0x08010000u;
    app.size = 0x00020000u;
    app.kind = Domain::PartitionKind::App;
    layout.partitions = {boot, app};
    return layout;
}

} // namespace

class TestIarProject : public QObject
{
    Q_OBJECT

private slots:
    void icfSingleImageLayout();
    void icfNoGnuCopyTable();
    void icfVtorAnchorExport();
    void icfPartitionActiveBase();
    void iarToolchainUsesIarTools();
    void iarToolchainIcfNotObjcopy();
    void iarToolchainForwardsAsmCpuFpu();
    void iarDialectDeclaresToolchainDirVar();
    void startupIarUsesPragmaWeakAndDlib();
    void startupIarCm3Vectors();
    void startupGccZeroRegression();
    void syscallsIarUsesWrite();
    void syscallsIarReusesNonStProfileWriteBody();
    void syscallsGccZeroRegression();
    void systemClockIarAddsPrototypes();
    void cmakeListsIarIelftool();
    void cmakeListsGccObjcopy();
};

void TestIarProject::icfSingleImageLayout()
{
    const QString s = Domain::IcfScriptBuilder::build(f407Cfg());
    QVERIFY(s.contains(QStringLiteral("__ICFEDIT_region_ROM_start__ = 0x08000000")));
    QVERIFY(s.contains(QStringLiteral("__ICFEDIT_region_ROM_end__   = 0x0807FFFF")));
    QVERIFY(s.contains(QStringLiteral("__ICFEDIT_region_RAM_start__ = 0x20000000")));
    QVERIFY(s.contains(QStringLiteral("define region ROM_region")));
    QVERIFY(s.contains(QStringLiteral("define block CSTACK with alignment = 8, size = 0x400")));
    QVERIFY(s.contains(QStringLiteral("place at start of ROM_region { readonly section .isr_vector };")));
    QVERIFY(s.contains(QStringLiteral("initialize by copy { readwrite };")));
}

void TestIarProject::icfNoGnuCopyTable()
{
    const QString s = Domain::IcfScriptBuilder::build(f407Cfg());
    QVERIFY(!s.contains(QStringLiteral("__mcupack_copy_table")));
    QVERIFY(!s.contains(QStringLiteral("__mcupack_zero_table")));
    QVERIFY(!s.contains(QStringLiteral("MEMORY")));
    QVERIFY(!s.contains(QStringLiteral("SECTIONS")));
}

void TestIarProject::icfVtorAnchorExport()
{
    const QString s = Domain::IcfScriptBuilder::build(f407Cfg());
    QVERIFY(s.contains(QStringLiteral("define symbol __MCUPACK_ACTIVE_BASE        = 0x08000000;")));
    QVERIFY(s.contains(QStringLiteral("export symbol __MCUPACK_ACTIVE_BASE;")));
    // 栈符号显式导出（实测生成工程里 DLIB 未导出会报 Li005）。
    QVERIFY(s.contains(QStringLiteral("define symbol __StackTop                   = 0x20010000;")));
    QVERIFY(s.contains(QStringLiteral("export symbol __StackTop;")));
    // icf 注释必须 ASCII（ilinkarm 8.32 不认 UTF-8 中文注释）。
    for (int i = 0; i < s.size(); ++i)
        QVERIFY2(s.at(i).unicode() < 128, "icf must be ASCII-only");
}

void TestIarProject::icfPartitionActiveBase()
{
    QString err;
    const QString s = Domain::IcfScriptBuilder::buildForLayout(
        f407Device(), twoSlotLayout(), &err);
    QVERIFY2(!s.isEmpty(), qPrintable(err));
    QVERIFY(s.contains(QStringLiteral("define symbol __MCUPACK_ACTIVE_BASE        = 0x08010000;")));
    QVERIFY(s.contains(QStringLiteral("place at start of APP_A_region { readonly section .isr_vector };")));
    QVERIFY(s.contains(QStringLiteral("define region BOOT_region")));
}

void TestIarProject::iarToolchainUsesIarTools()
{
    const QString t = Domain::ArmToolchainFile::renderIar();
    QVERIFY(t.contains(QStringLiteral("bin/iccarm.exe")));
    QVERIFY(t.contains(QStringLiteral("bin/iasmarm.exe")));
    QVERIFY(t.contains(QStringLiteral("bin/ilinkarm.exe")));
    QVERIFY(t.contains(QStringLiteral("bin/ielftool.exe")));
    QVERIFY(t.contains(QStringLiteral("CMAKE_SYSTEM_NAME Generic")));
    QVERIFY(t.contains(QStringLiteral("CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY")));
}

void TestIarProject::iarToolchainIcfNotObjcopy()
{
    const QString t = Domain::ArmToolchainFile::renderIar();
    QVERIFY(t.contains(QStringLiteral("--config")));
    QVERIFY(t.contains(QStringLiteral("MCU_C_FLAGS")));
    QVERIFY(t.contains(QStringLiteral("MCU_LINK_FLAGS")));
    QVERIFY(t.contains(QStringLiteral("MCU_IAR_DIR")));
    QVERIFY(!t.contains(QStringLiteral("nano.specs")));
    QVERIFY(!t.contains(QStringLiteral("--dlib_config")));  // 链接器开关不含编译器开关
}

void TestIarProject::iarToolchainForwardsAsmCpuFpu()
{
    // iasmarm 不接受 --cpu=Cortex-M4 形式，也不自动继承 iccarm 的 CPU/FPU；
    // 不转发则 CM4F portasm.s 的 VFP 指令报 Error[438]。
    const QString t = Domain::ArmToolchainFile::renderIar();
    QVERIFY(t.contains(QStringLiteral("--cpu=[^ ]+")));
    QVERIFY(t.contains(QStringLiteral("--fpu=[^ ]+")));
    QVERIFY(t.contains(QStringLiteral("string(REPLACE \"--cpu=\" \"--cpu \"")));
    QVERIFY(t.contains(QStringLiteral("string(REPLACE \"--fpu=\" \"--fpu \"")));
    QVERIFY(t.contains(QStringLiteral("CMAKE_ASM_FLAGS_INIT \"${MCU_IAR_ASM_CPU} ${MCU_IAR_ASM_FPU}\"")));
}

void TestIarProject::iarDialectDeclaresToolchainDirVar()
{
    Domain::ToolchainProfile tp = Domain::ToolchainProfile::iarArm();
    Domain::ProcessorProfile proc;
    proc.cpu = QStringLiteral("cortex-m4");
    proc.fpu = QStringLiteral("fpv4-sp-d16");
    proc.floatAbi = QStringLiteral("hard");
    proc.thumb = true;
    const Domain::PresetDialectFlags f = Domain::presetFlagsFor(tp, proc, Domain::CompilerDialect::Iar);
    QVERIFY(f.active);
    QCOMPARE(f.toolchainDirVar, QStringLiteral("MCU_IAR_DIR"));
    const Domain::PresetDialectFlags gcc = Domain::presetFlagsFor(
        Domain::ToolchainProfile::gccArm(), proc, Domain::CompilerDialect::Gcc);
    QVERIFY(gcc.toolchainDirVar.isEmpty());  // Gcc 零回归
}

void TestIarProject::startupIarUsesPragmaWeakAndDlib()
{
    QVector<QString> vectors;
    vectors << QStringLiteral("NMI") << QStringLiteral("HardFault");
    const QString s = App::ProjectRenderer::startupSourcesIar(
        vectors, QStringLiteral("STM32F407VE"), QStringLiteral("cortex-m4"));
    QVERIFY(s.contains(QStringLiteral("#pragma weak NMI_Handler = Default_Handler")));
    QVERIFY(s.contains(QStringLiteral("#pragma location=\".isr_vector\"")));
    QVERIFY(s.contains(QStringLiteral("__iar_program_start()")));
    QVERIFY(s.contains(QStringLiteral("SystemInit()")));
    QVERIFY(s.contains(QStringLiteral("extern uint32_t __StackTop;")));
    QVERIFY(s.contains(QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE;")));
    // 不支持 GCC 属性语法
    QVERIFY(!s.contains(QStringLiteral("__attribute__")));
    QVERIFY(!s.contains(QStringLiteral("__mcupack_copy_table")));
}

void TestIarProject::startupIarCm3Vectors()
{
    // F103ZE + CM3：核心段 pragma weak 须含 MemManage/BusFault/UsageFault（CM3 有），
    // 外设 IRQ 按 vectors 参数落地（WWDG/PVD/TAMPER 是 F1 特有，验证不硬编码 F4 中断集）。
    QVector<QString> vectors;
    vectors << QStringLiteral("WWDG") << QStringLiteral("PVD") << QStringLiteral("TAMPER");
    const QString s = App::ProjectRenderer::startupSourcesIar(
        vectors, QStringLiteral("STM32F103ZE"), QStringLiteral("cortex-m3"));
    QVERIFY(s.contains(QStringLiteral("#pragma weak MemManage_Handler = Default_Handler")));
    QVERIFY(s.contains(QStringLiteral("#pragma weak BusFault_Handler = Default_Handler")));
    QVERIFY(s.contains(QStringLiteral("#pragma weak UsageFault_Handler = Default_Handler")));
    QVERIFY(s.contains(QStringLiteral("#pragma weak WWDG_IRQHandler = Default_Handler")));
    QVERIFY(s.contains(QStringLiteral("    WWDG_IRQHandler,")));
    QVERIFY(s.contains(QStringLiteral("#pragma location=\".isr_vector\"")));
    QVERIFY(s.contains(QStringLiteral("__iar_program_start()")));
    QVERIFY(!s.contains(QStringLiteral("__attribute__")));
}

void TestIarProject::startupGccZeroRegression()
{
    QVector<QString> vectors;
    vectors << QStringLiteral("NMI");
    const QString s = App::ProjectRenderer::startupSources(
        vectors, QStringLiteral("STM32F103ZE"), QStringLiteral("cortex-m3"));
    QVERIFY(s.contains(QStringLiteral("__attribute__((weak, alias")));
    QVERIFY(s.contains(QStringLiteral("__mcupack_copy_table_start__")));
    QVERIFY(s.contains(QStringLiteral("__libc_init_array")));
    QVERIFY(!s.contains(QStringLiteral("#pragma weak")));
    QVERIFY(!s.contains(QStringLiteral("__iar_program_start")));
}

void TestIarProject::syscallsIarUsesWrite()
{
    const Domain::ICoreProfile *profile = Domain::CoreProfileCatalog::forDevice(f407Device());
    QVERIFY(profile != nullptr);
    QStringList warnings;
    const QString s = App::ProjectRenderer::syscallsSourceIar(
        *profile, QStringLiteral("stm32f4xx.h"), QStringLiteral("USART1"), &warnings);
    QVERIFY(s.contains(QStringLiteral("__write(int handle")));
    QVERIFY(s.contains(QStringLiteral("handle != 1")));
    QVERIFY(!s.contains(QStringLiteral("sys/stat.h")));
    QVERIFY(!s.contains(QStringLiteral("int _write")));  // newlib 签名，非 DLIB 的 __write
    QVERIFY(!s.contains(QStringLiteral("_sbrk")));
    QVERIFY(!s.contains(QStringLiteral("fputc")));
}

void TestIarProject::syscallsIarReusesNonStProfileWriteBody()
{
    // IAR CM0 FreeRTOS 真编译门暴露：旧实现用正则硬提取 `->SR & ...` / `->DR`，
    // 对 SWM181（CTRL/TXIDLE_Msk + DATA）生成非法 C 代码。现直接复用档案 writeBody。
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("SWM181xC");
    dev.compileHeader = QStringLiteral("CSL/SWM181/CMSIS/DeviceSupport/SWM181.h");
    const Domain::ICoreProfile *profile = Domain::CoreProfileCatalog::forDevice(dev);
    QVERIFY(profile != nullptr);
    QStringList warnings;
    const QString s = App::ProjectRenderer::syscallsSourceIar(
        *profile, QStringLiteral("SWM181.h"), QStringLiteral("UART0"), &warnings);
    QVERIFY(s.contains(QStringLiteral("__write(int handle")));
    QVERIFY(s.contains(QStringLiteral("const int txLen = (int)len;")));
    QVERIFY(s.contains(QStringLiteral("UART0->CTRL & UART_CTRL_TXIDLE_Msk")));
    QVERIFY(s.contains(QStringLiteral("UART0->DATA = (uint8_t)ptr[i]")));
    QVERIFY(s.contains(QStringLiteral("i < txLen")));
    QVERIFY(!s.contains(QStringLiteral("USART_SR_TXE")));
    QVERIFY(!s.contains(QStringLiteral("->SR")));
}

void TestIarProject::syscallsGccZeroRegression()
{
    const Domain::ICoreProfile *profile = Domain::CoreProfileCatalog::forDevice(f407Device());
    QVERIFY(profile != nullptr);
    QStringList warnings;
    const QString s = App::ProjectRenderer::syscallsSource(
        *profile, QStringLiteral("stm32f4xx.h"), QStringLiteral("USART1"), &warnings);
    QVERIFY(s.contains(QStringLiteral("int _write")));
    QVERIFY(s.contains(QStringLiteral("void *_sbrk")));
    QVERIFY(s.contains(QStringLiteral("sys/stat.h")));
    QVERIFY(!s.contains(QStringLiteral("__write")));  // Gcc 路径无 DLIB 的 __write
}

void TestIarProject::systemClockIarAddsPrototypes()
{
    const QString src = QStringLiteral("#include \"stm32f4xx.h\"\n\n"
                                       "uint32_t SystemCoreClock = 16000000u;\n\n"
                                       "void SystemInit(void)\n{\n}\n\n"
                                       "void SystemClock_Config(void)\n{\n}\n");
    const QString patched = App::ProjectRenderer::systemClockSourceIar(src);
    QVERIFY(patched.contains(QStringLiteral("void SystemInit(void);")));
    QVERIFY(patched.contains(QStringLiteral("void SystemClock_Config(void);")));
    // 原型在定义之前
    QVERIFY(patched.indexOf(QStringLiteral("void SystemInit(void);"))
            < patched.lastIndexOf(QStringLiteral("void SystemInit(void)\n{")));
    // 无函数定义时不改原样（档案若改形态不硬改）
    const QString noDef = QStringLiteral("#include \"x.h\"\n\nuint32_t x = 1;\n");
    QCOMPARE(App::ProjectRenderer::systemClockSourceIar(noDef), noDef);
    // A34：头部注释后有空行、#include 在其后（SWM341 形态），原型不得先于
    // 设备头出现，否则 uint32_t 未定义（IAR Error[Pe020]）。
    const QString swm = QStringLiteral("/* header */\n\n"
                                       "#include \"SWM341.h\"\n\n"
                                       "void switchToPLL(uint32_t div8)\n{\n}\n");
    const QString swmPatched = App::ProjectRenderer::systemClockSourceIar(swm);
    QVERIFY(swmPatched.contains(QStringLiteral("void switchToPLL(uint32_t div8);")));
    QVERIFY(swmPatched.indexOf(QStringLiteral("void switchToPLL(uint32_t div8);"))
            > swmPatched.indexOf(QStringLiteral("#include \"SWM341.h\"")));
}

void TestIarProject::cmakeListsIarIelftool()
{
    const QString s = App::ProjectRenderer::cmakeListsSource(
        QStringLiteral("demo"), {}, {}, {}, {}, false, {}, {},
        Domain::CompilerDialect::Iar);
    QVERIFY(s.contains(QStringLiteral("${MCU_IELFTOOL}")));
    QVERIFY(s.contains(QStringLiteral("--ihex")));
    QVERIFY(s.contains(QStringLiteral("--bin")));
    QVERIFY(!s.contains(QStringLiteral("CMAKE_OBJCOPY")));
    QVERIFY(!s.contains(QStringLiteral("MCU_FROMELF")));

    QVector<App::ProjectRenderer::MultiTargetSpec> targets;
    App::ProjectRenderer::MultiTargetSpec spec;
    spec.target = QStringLiteral("app_a");
    spec.partitionName = QStringLiteral("app_a");
    spec.slotName = QStringLiteral("APP_A");
    targets.append(spec);
    const QString multi = App::ProjectRenderer::cmakeListsMultiTargetSource(
        QStringLiteral("demo"), {}, {}, {}, {}, targets, false, {}, {},
        Domain::CompilerDialect::Iar);
    QVERIFY(multi.contains(QStringLiteral("--config")));
    QVERIFY(multi.contains(QStringLiteral(".icf")));
    QVERIFY(multi.contains(QStringLiteral("${MCU_IELFTOOL}")));
}

void TestIarProject::cmakeListsGccObjcopy()
{
    const QString s = App::ProjectRenderer::cmakeListsSource(
        QStringLiteral("demo"), {}, {}, {}, {}, false, {}, {});
    QVERIFY(s.contains(QStringLiteral("${CMAKE_OBJCOPY} -O ihex")));
    QVERIFY(!s.contains(QStringLiteral("MCU_IELFTOOL")));
}

QTEST_MAIN(TestIarProject)
#include "test_iar_project.moc"
