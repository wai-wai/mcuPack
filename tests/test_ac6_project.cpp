// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段五 T5.1：AC6 裸机工程方言纯函数单测。
//   * scatter 链接脚本 / armasm 符号文件（domain）
//   * AC6 工具链文件渲染（domain）
//   * startup.c / syscalls.c 的 AC6 方言分支 + Gcc 零回归（app）
//   * CMakeLists 的 fromelf/objcopy 分支（app）
// 全部离线断言，不依赖真机；真机 armclang 编译链接在门禁脚本里另做。

#include <QtTest>

#include "scatter_script_builder.h"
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

class TestAc6Project : public QObject
{
    Q_OBJECT

private slots:
    void scatterSingleImageLayout();
    void scatterPartitionEmptyOrder();   // T5.3：EMPTY 执行区语法回归
    void scatterNoGnuCopyTable();
    void ac6ToolchainUsesArmclangAndFromelf();
    void ac6ToolchainScatterNotObjcopy();
    void startupAc6UsesMainAndNoGnuTables();
    void startupAc6Cm3Vectors();
    void startupGccZeroRegression();
    void syscallsAc6UsesRetarget();
    void syscallsAc6ReusesNonStProfileWriteBody();
    void syscallsGccZeroRegression();
    void systemClockAc6VtorBinding();
    void cmakeListsAc6Fromelf();
    void cmakeListsGccObjcopy();
};

void TestAc6Project::scatterSingleImageLayout()
{
    const QString s = Domain::ScatterScriptBuilder::build(f407Cfg());
    QVERIFY(s.contains(QStringLiteral("LR_IROM1 0x08000000 0x80000")));
    QVERIFY(s.contains(QStringLiteral("ER_IROM1 0x08000000 0x80000")));
    QVERIFY(s.contains(QStringLiteral("*.o (.isr_vector, +First)")));
    QVERIFY(s.contains(QStringLiteral("RW_IRAM1 0x20000000 0x10000")));
    QVERIFY(s.contains(QStringLiteral("ARM_LIB_STACK 0x20010000 EMPTY -0x400")));
    QVERIFY(s.contains(QStringLiteral("ARM_LIB_HEAP  +0 EMPTY 0xC00")));
}

void TestAc6Project::scatterPartitionEmptyOrder()
{
    QString err;
    const QString s = Domain::ScatterScriptBuilder::buildForLayout(
        f407Device(), twoSlotLayout(), &err);
    QVERIFY2(!s.isEmpty(), qPrintable(err));
    // 非启动的 Boot 槽在独立 load region 里 EMPTY 占位，语法 "base EMPTY size { }"——
    // 写成 "base size EMPTY" 会被 armlink 报 L6228E Expected '{'（真机坐实）。
    QVERIFY(s.contains(QStringLiteral("LR_BOOT 0x08000000 0x10000  {")));
    QVERIFY(s.contains(QStringLiteral("BOOT 0x08000000 EMPTY 0x10000  { }")));
    QVERIFY(!s.contains(QStringLiteral("BOOT 0x08000000 0x10000 EMPTY")));
    // activeImage=app_a 独占 load region 且为其首个执行区（root region），
    // 否则 armlink 报 L6202E/L6203E（InRoot$$Sections 与入口点必须在 root region）。
    QVERIFY(s.contains(QStringLiteral("LR_APP_A 0x08010000 0x20000  {")));
    QVERIFY(s.contains(QStringLiteral("APP_A 0x08010000 0x20000  {")));
    QVERIFY(s.contains(QStringLiteral("*.o (.isr_vector, +First)")));
    QVERIFY(s.contains(QStringLiteral("*(InRoot$$Sections)")));
    // RW/stack/heap 收进 activeImage 的 root load region。
    QVERIFY(s.contains(QStringLiteral("RW_IRAM1 0x20000000 0x10000  {")));
    QVERIFY(s.contains(QStringLiteral("ARM_LIB_STACK 0x20010000 EMPTY -0x400  { }")));
}

void TestAc6Project::scatterNoGnuCopyTable()
{
    const QString s = Domain::ScatterScriptBuilder::build(f407Cfg());
    QVERIFY(!s.contains(QStringLiteral("__mcupack_copy_table")));
    QVERIFY(!s.contains(QStringLiteral("__mcupack_zero_table")));
    QVERIFY(!s.contains(QStringLiteral("MEMORY")));
    QVERIFY(!s.contains(QStringLiteral("SECTIONS")));
}

void TestAc6Project::ac6ToolchainUsesArmclangAndFromelf()
{
    const QString t = Domain::ArmToolchainFile::renderAc6();
    QVERIFY(t.contains(QStringLiteral("bin/armclang.exe")));
    QVERIFY(t.contains(QStringLiteral("bin/armlink.exe")));
    QVERIFY(t.contains(QStringLiteral("bin/fromelf.exe")));
    QVERIFY(t.contains(QStringLiteral("${MCU_AC6_DIR}/include")));
    QVERIFY(t.contains(QStringLiteral("CMAKE_SYSTEM_NAME Generic")));
    QVERIFY(t.contains(QStringLiteral("CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY")));
}

void TestAc6Project::ac6ToolchainScatterNotObjcopy()
{
    const QString t = Domain::ArmToolchainFile::renderAc6();
    QVERIFY(t.contains(QStringLiteral("--scatter")));
    QVERIFY(t.contains(QStringLiteral("MCU_C_FLAGS")));
    QVERIFY(t.contains(QStringLiteral("MCU_LINK_FLAGS")));
    QVERIFY(!t.contains(QStringLiteral("objcopy")));
    QVERIFY(!t.contains(QStringLiteral("nano.specs")));
}

void TestAc6Project::startupAc6UsesMainAndNoGnuTables()
{
    QVector<QString> vectors;
    vectors << QStringLiteral("NMI") << QStringLiteral("HardFault");
    const QString s = App::ProjectRenderer::startupSourcesAc6(
        vectors, QStringLiteral("STM32F407VE"), QStringLiteral("cortex-m4"));
    QVERIFY(s.contains(QStringLiteral("__main()")));
    QVERIFY(s.contains(QStringLiteral("SystemInit()")));
    QVERIFY(s.contains(QStringLiteral("Image$$ARM_LIB_STACK$$ZI$$Limit")));
    QVERIFY(!s.contains(QStringLiteral("__mcupack_copy_table")));
    QVERIFY(!s.contains(QStringLiteral("__mcupack_zero_table")));
    QVERIFY(!s.contains(QStringLiteral("__libc_init_array")));
}

void TestAc6Project::startupAc6Cm3Vectors()
{
    // F103ZE + CM3：核心段须含 MemManage/BusFault/UsageFault（CM3 有、CM0+ 无），
    // 外设 IRQ 按 vectors 参数落地（WWDG/PVD/TAMPER 是 F1 特有，验证不硬编码 F4 中断集）。
    QVector<QString> vectors;
    vectors << QStringLiteral("WWDG") << QStringLiteral("PVD") << QStringLiteral("TAMPER");
    const QString s = App::ProjectRenderer::startupSourcesAc6(
        vectors, QStringLiteral("STM32F103ZE"), QStringLiteral("cortex-m3"));
    QVERIFY(s.contains(QStringLiteral("MemManage_Handler")));
    QVERIFY(s.contains(QStringLiteral("BusFault_Handler")));
    QVERIFY(s.contains(QStringLiteral("UsageFault_Handler")));
    QVERIFY(s.contains(QStringLiteral("void WWDG_IRQHandler(void) __attribute__((weak, alias(\"Default_Handler\")));")));
    QVERIFY(s.contains(QStringLiteral("    WWDG_IRQHandler,")));
    QVERIFY(s.contains(QStringLiteral("Image$$ARM_LIB_STACK$$ZI$$Limit")));
    QVERIFY(s.contains(QStringLiteral("__main()")));
    QVERIFY(!s.contains(QStringLiteral("__mcupack_copy_table")));
}

void TestAc6Project::startupGccZeroRegression()
{
    QVector<QString> vectors;
    vectors << QStringLiteral("NMI");
    const QString s = App::ProjectRenderer::startupSources(
        vectors, QStringLiteral("STM32F103ZE"), QStringLiteral("cortex-m3"));
    QVERIFY(s.contains(QStringLiteral("__mcupack_copy_table_start__")));
    QVERIFY(s.contains(QStringLiteral("__libc_init_array")));
    QVERIFY(!s.contains(QStringLiteral("__main()")));
}

void TestAc6Project::syscallsAc6UsesRetarget()
{
    const Domain::ICoreProfile *profile = Domain::CoreProfileCatalog::forDevice(f407Device());
    QVERIFY(profile != nullptr);
    QStringList warnings;
    const QString s = App::ProjectRenderer::syscallsSourceAc6(
        *profile, QStringLiteral("stm32f4xx.h"), QStringLiteral("USART1"), &warnings);
    QVERIFY(s.contains(QStringLiteral("fputc")));
    QVERIFY(s.contains(QStringLiteral("struct __FILE")));
    QVERIFY(!s.contains(QStringLiteral("sys/stat.h")));
    QVERIFY(!s.contains(QStringLiteral("_write")));
    QVERIFY(!s.contains(QStringLiteral("_sbrk")));
}

void TestAc6Project::syscallsAc6ReusesNonStProfileWriteBody()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("SWM181xC");
    dev.compileHeader = QStringLiteral("CSL/SWM181/CMSIS/DeviceSupport/SWM181.h");
    const Domain::ICoreProfile *profile = Domain::CoreProfileCatalog::forDevice(dev);
    QVERIFY(profile != nullptr);
    QStringList warnings;
    const QString s = App::ProjectRenderer::syscallsSourceAc6(
        *profile, QStringLiteral("SWM181.h"), QStringLiteral("UART0"), &warnings);
    QVERIFY(s.contains(QStringLiteral("int fputc")));
    QVERIFY(s.contains(QStringLiteral("const int txLen = 1;")));
    QVERIFY(s.contains(QStringLiteral("UART0->CTRL & UART_CTRL_TXIDLE_Msk")));
    QVERIFY(s.contains(QStringLiteral("UART0->DATA = (uint8_t)ptr[i]")));
    QVERIFY(s.contains(QStringLiteral("i < txLen")));
    QVERIFY(!s.contains(QStringLiteral("USART_SR_TXE")));
    QVERIFY(!s.contains(QStringLiteral("->SR")));
}

void TestAc6Project::syscallsGccZeroRegression()
{
    const Domain::ICoreProfile *profile = Domain::CoreProfileCatalog::forDevice(f407Device());
    QVERIFY(profile != nullptr);
    QStringList warnings;
    const QString s = App::ProjectRenderer::syscallsSource(
        *profile, QStringLiteral("stm32f4xx.h"), QStringLiteral("USART1"), &warnings);
    QVERIFY(s.contains(QStringLiteral("int _write")));
    QVERIFY(s.contains(QStringLiteral("void *_sbrk")));
    QVERIFY(s.contains(QStringLiteral("sys/stat.h")));
    QVERIFY(!s.contains(QStringLiteral("fputc")));
}

void TestAc6Project::systemClockAc6VtorBinding()
{
    const QString src = QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */\n"
                                       "void SystemInit(void) { SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE; }");
    const QString patched = App::ProjectRenderer::systemClockSourceAc6(src, QStringLiteral("ER_IROM1"));
    QVERIFY(patched.contains(QStringLiteral("__asm(\"Image$$ER_IROM1$$Base\")")));
    QVERIFY(!patched.contains(QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /*")));
    // 分区区名透传
    const QString part = App::ProjectRenderer::systemClockSourceAc6(src, QStringLiteral("APP_A"));
    QVERIFY(part.contains(QStringLiteral("Image$$APP_A$$Base")));
}

void TestAc6Project::cmakeListsAc6Fromelf()
{
    const QString s = App::ProjectRenderer::cmakeListsSource(
        QStringLiteral("demo"), {}, {}, {}, {}, false, {}, {},
        Domain::CompilerDialect::ArmClang);
    QVERIFY(!s.contains(QStringLiteral("mcupack_symbols.s")));
    QVERIFY(s.contains(QStringLiteral("${MCU_FROMELF} --i32")));
    QVERIFY(s.contains(QStringLiteral("${MCU_FROMELF} --bin")));
    QVERIFY(!s.contains(QStringLiteral("CMAKE_OBJCOPY")));
}

void TestAc6Project::cmakeListsGccObjcopy()
{
    const QString s = App::ProjectRenderer::cmakeListsSource(
        QStringLiteral("demo"), {}, {}, {}, {}, false, {}, {});
    QVERIFY(s.contains(QStringLiteral("${CMAKE_OBJCOPY} -O ihex")));
    QVERIFY(!s.contains(QStringLiteral("mcupack_symbols.s")));
    QVERIFY(!s.contains(QStringLiteral("MCU_FROMELF")));
}

QTEST_MAIN(TestAc6Project)
#include "test_ac6_project.moc"
