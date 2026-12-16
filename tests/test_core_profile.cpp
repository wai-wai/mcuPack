// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M58：内核档案（ICoreProfile / CM3F1）的脱机用例。
//
// 三件事在这里钉死：
//   1. CM3F1 档案把原来散在生成器里的 F1 事实（时钟树/GPIO/串口/内核参数）如实给出；
//   2. 注册表是唯一的选档案入口 —— F1 命中 cm3-f1，F4 命中 cm4-f4，别的家族 nullptr。
//   3. 渲染器/preset 真的"问档案要"：喂一份**假 F4 档案**，产出里出现的是假档案的
//      片段而不是 F1 的 RCC/CRL/72 MHz —— 这就是"加 F4 只加档案、生成器不改"的可执行证明。

#include "cm0_air001_profile.h"
#include "cm0_py32f030_profile.h"
#include "cm0_py32f003_profile.h"
#include "cm0_py32f040_profile.h"
#include "cm0_cw32f030_profile.h"
#include "cm4_n32g430_profile.h"
#include "cm0_f0_profile.h"
#include "cm0_g0_profile.h"
#include "cm0_c0_profile.h"
#include "cm0_l0_profile.h"
#include "cm23_gd32e23_profile.h"
#include "cm33_l5_profile.h"
#include "cm33_u5_profile.h"
#include "cm33_h5_profile.h"
#include "cm3_f1_profile.h"
#include "cm3_f2_profile.h"
#include "cm3_gd32f1x0_profile.h"
#include "cm3_gd32f10x_profile.h"
#include "cm4_gd32f30x_profile.h"
#include "cm4_at32f403_profile.h"
#include "cm3_apm32e1_profile.h"
#include "cm3_apm32f1_profile.h"
#include "cm3_air32f103_profile.h"
#include "cm3_mm32f103_profile.h"
#include "cm3_hk32f103a_profile.h"
#include "cm3_ch32f103_profile.h"
#include "cm3_ch32f203_profile.h"
#include "cm0_swm181_profile.h"
#include "cm0_swm190_profile.h"
#include "cm0_swm201_profile.h"
#include "cm0_swm211_profile.h"
#include "cm0_swm260_profile.h"
#include "cm4_swm320_profile.h"
#include "cm33_swm341_profile.h"
#include "cm4_f4_profile.h"
#include "cm4_gd32f4_profile.h"
#include "cm4_hc32f460_profile.h"
#include "cm7_f7_profile.h"
#include "cm7_h7_profile.h"
#include "core_profile.h"
#include "project_renderer.h"

#include <QtTest>

using namespace McuPack;
using namespace McuPack::App;

namespace {

Domain::DeviceDescriptor makeF1()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32F103ZE");
    dev.compileHeader = QStringLiteral("Device/Include/stm32f10x.h");
    dev.compileDefines = {QStringLiteral("STM32F10X_HD")};
    dev.clockHz = 72000000u;
    return dev;
}

Domain::DeviceDescriptor makeF4()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32F407ZG");
    dev.compileHeader = QStringLiteral("Drivers/CMSIS/Device/ST/stm32f4xx.h");
    dev.compileDefines = {QStringLiteral("STM32F407xx")};
    dev.clockHz = 168000000u;
    return dev;
}

Domain::DeviceDescriptor makeF2()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32F207ZG");
    dev.compileHeader = QStringLiteral("Drivers/CMSIS/Device/ST/STM32F2xx/Include/stm32f2xx.h");
    dev.compileDefines = {QStringLiteral("STM32F207xx")};
    dev.clockHz = 120000000u;
    return dev;
}

// 合宙 Air001（Keil.AIR001_DFP）：pdsc compile@header 是分发头 air001xx.h（include
// pack 里不存在的 air001xx_hal.h），REG 真正用的 CMSIS 设备头是 air001_dev.h。
Domain::DeviceDescriptor makeAir001()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("AIR001Dev");
    dev.compileHeader = QStringLiteral("Device/Include/air001xx.h");
    dev.compileDefines = {QStringLiteral("AIR001")};
    dev.clockHz = 48000000u;
    return dev;
}

// F746（Keil.STM32F7xx_DFP 2.13.0）：pdsc compile@header 在 subFamily 层
// （stm32f7xx.h + STM32F746xx），Dclock 216 MHz = 档案上限。
Domain::DeviceDescriptor makeF7()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32F746ZG");
    dev.compileHeader = QStringLiteral("Drivers/CMSIS/Device/ST/STM32F7xx/Include/stm32f7xx.h");
    dev.compileDefines = {QStringLiteral("STM32F746xx")};
    dev.clockHz = 216000000u;
    return dev;
}

// H743（Keil.STM32H7xx_DFP 2.4.0）：pdsc compile@header 在 subFamily 层
// （stm32h7xx.h + STM32H743xx），Dclock 480 MHz = 档案上限。
Domain::DeviceDescriptor makeH7()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32H743ZGTx");
    dev.compileHeader = QStringLiteral("Drivers/CMSIS/Device/ST/STM32H7xx/Include/stm32h7xx.h");
    dev.compileDefines = {QStringLiteral("STM32H743xx")};
    dev.clockHz = 480000000u;
    return dev;
}

// F030（Keil.STM32F0xx_DFP 2.1.1）：pdsc compile@header 在 subFamily 层
// （stm32f0xx.h + STM32F030x8 风格 define，同 F1 时代），Dclock 48 MHz = 档案上限。
Domain::DeviceDescriptor makeF0()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32F030R8Tx");
    dev.compileHeader = QStringLiteral("Drivers/CMSIS/Device/ST/STM32F0xx/Include/stm32f0xx.h");
    dev.compileDefines = {QStringLiteral("STM32F030x8")};
    dev.clockHz = 48000000u;
    return dev;
}

// G071（Keil.STM32G0xx_DFP 1.4.0）：pdsc compile@header 在 subFamily 层
// （stm32g0xx.h + STM32G071xx 风格 define），Dclock 64 MHz = 档案上限。
Domain::DeviceDescriptor makeG0()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32G071RBTx");
    dev.compileHeader = QStringLiteral("Drivers/CMSIS/Device/ST/STM32G0xx/Include/stm32g0xx.h");
    dev.compileDefines = {QStringLiteral("STM32G071xx")};
    dev.clockHz = 64000000u;
    return dev;
}

// C031（Keil.STM32C0xx_DFP 1.0.0；2.0.0+ 移除 compile device header）：pdsc
// compile@header 在 subFamily 层（stm32c0xx.h + STM32C031xx 风格 define），
// Dclock 48 MHz = 档案上限（C0 无 PLL，HSI 48M 直达）。
Domain::DeviceDescriptor makeC0()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32C031C6Tx");
    dev.compileHeader = QStringLiteral("Drivers/CMSIS/Device/ST/STM32C0xx/Include/stm32c0xx.h");
    dev.compileDefines = {QStringLiteral("STM32C031xx")};
    dev.clockHz = 48000000u;
    return dev;
}

// L072CZ（Keil.STM32L0xx_DFP 2.3.0；3.0.0+ 移除 compile device header）：pdsc
// compile@header 在 subFamily 层（stm32l0xx.h + STM32L072xx 风格 define），
// Dclock 32 MHz = 档案上限（HSI16 ÷PLLDIV2 ×PLLMUL4）。
Domain::DeviceDescriptor makeL0()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32L072CZTx");
    dev.compileHeader = QStringLiteral("Drivers/CMSIS/Device/ST/STM32L0xx/Include/stm32l0xx.h");
    dev.compileDefines = {QStringLiteral("STM32L072xx")};
    dev.clockHz = 32000000u;
    return dev;
}

// GD32E230C8（GigaDevice.GD32E23x_DFP 2.6.0）：pdsc compile@header 在系列层
// （gd32e23x.h + GD32E23x 风格 define——E230/231/235 共用），Dclock 72 MHz = 档案上限。
Domain::DeviceDescriptor makeGd32E23()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("GD32E230C8T6");
    dev.compileHeader = QStringLiteral("Device/Include/gd32e23x.h");
    dev.compileDefines = {QStringLiteral("GD32E23x")};
    dev.clockHz = 72000000u;
    return dev;
}

// GD32F407ZG（GigaDevice.GD32F4xx_DFP 3.5.0）：pdsc compile@header 在系列层
// （Device/F4XX/Include/gd32f4xx.h + GD32F407 器件宏），Dclock 200 MHz = 档案上限
Domain::DeviceDescriptor makeGd32F4()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("GD32F407ZG");
    dev.compileHeader = QStringLiteral("Device/F4XX/Include/gd32f4xx.h");
    dev.compileDefines = {QStringLiteral("GD32F407")};
    dev.clockHz = 200000000u;
    return dev;
}

// HC32F460JETA（HDSC.HC32F460 1.0.7）：pdsc compile@header 逐器件指名（九个封装各自
// 一个自包含头），Dclock 200 MHz = 档案上限（超高速运行模式）
Domain::DeviceDescriptor makeHc32F460()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("HC32F460JETA");
    dev.compileHeader = QStringLiteral("Device/Include/HC32F460JETA.h");
    dev.compileDefines = {};
    dev.clockHz = 200000000u;
    return dev;
}

// GD32F130C8（GigaDevice.GD32F1x0_DFP 3.7.0）：pdsc compile@header 在系列层
// （Device/Include/gd32f1x0.h + GD32F1x0/GD32F130_150 define，全系同一头同一宏）。
// Dclock pdsc 乐观标 72M（两子族同值）——F130 真实上限 48M，分档在时钟树按前缀处理
Domain::DeviceDescriptor makeCm3Gd32f1x0()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("GD32F130C8");
    dev.compileHeader = QStringLiteral("Device/Include/gd32f1x0.h");
    dev.compileDefines = {QStringLiteral("GD32F1x0"), QStringLiteral("GD32F130_150"),
                          QStringLiteral("USE_STDPERIPH_DRIVER")};
    dev.clockHz = 72000000u;
    return dev;
}

// APM32E103VE（Geehy.APM32E1xx_DFP 1.0.4）：pdsc compile@header 在系列层
// （Device/Include/apm32e10x.h + APM32E10X_HD define，全系同一头同一宏）。
// Dclock 120 MHz —— 增强型 F103（官方 system 默认 SYSTEM_CLOCK_120MHz）。
Domain::DeviceDescriptor makeCm3Apm32e1()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("APM32E103VE");
    dev.compileHeader = QStringLiteral("Device/Include/apm32e10x.h");
    dev.compileDefines = {QStringLiteral("APM32E10X_HD"), QStringLiteral("USE_STDPERIPH_DRIVER")};
    dev.clockHz = 120000000u;
    return dev;
}
// CSL/SWM181/CMSIS/DeviceSupport/SWM181.h，**无 define 属性**（全库少见）。
// Dclock 48 MHz = 内部 HRC 上限；Flash 0x00000000 起 / IRAM 0x20000000。
Domain::DeviceDescriptor makeCm0Swm181()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("SWM181xC");
    dev.compileHeader = QStringLiteral("CSL/SWM181/CMSIS/DeviceSupport/SWM181.h");
    dev.compileDefines = {};
    dev.clockHz = 48000000u;
    // pdsc：IROM1 0x00000000/0x3E000（248K）、IRAM1 0x20000000/0x4000（16K）
    dev.memories = {{QStringLiteral("IROM1"), 0x00000000u, 0x3E000u, true, true},
                    {QStringLiteral("IRAM1"), 0x20000000u, 0x4000u, false, true}};
    return dev;
}

// SWM190xB（Synwit.SWM32_DFP 2.0.0）：pdsc compile@header 指向
// CSL/SWM190/CMSIS/DeviceSupport/SWM190.h，**无 define 属性**。
// Dclock 64 MHz = PLL 上限；首版目标 48 MHz（官方 SYS_CLK_48MHz 默认）。
// Flash 0x00000000 起 / IRAM 0x20000000，仅 x9/xB 两器件。
Domain::DeviceDescriptor makeCm0Swm190()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("SWM190xB");
    dev.compileHeader = QStringLiteral("CSL/SWM190/CMSIS/DeviceSupport/SWM190.h");
    dev.compileDefines = {};
    dev.clockHz = 64000000u;
    // pdsc：IROM1 0x00000000/0x1E000（120K）、IRAM1 0x20000000/0x5000（20K）
    dev.memories = {{QStringLiteral("IROM1"), 0x00000000u, 0x1E000u, true, true},
                    {QStringLiteral("IRAM1"), 0x20000000u, 0x5000u, false, true}};
    return dev;
}

// SWM201x6（Synwit.SWM32_DFP 2.0.0）：与 SWM211 共用 CSL/SWM2X1，
// compile@header=SWM2X1.h（CHIP_SWM201 宏 include SWM201.h）；门槛认 SWM201.h
// 头名或 SWM201 器件名前缀。pdsc IROM1 0x0/0x8000（32K）、IRAM1 0x20000000/0x2000（8K）。
Domain::DeviceDescriptor makeCm0Swm201()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("SWM201x6");
    dev.compileHeader = QStringLiteral("CSL/SWM2X1/SWM2X1_StdPeriph_Driver/SWM2X1.h");
    dev.compileDefines = {};
    dev.clockHz = 60000000u;
    dev.memories = {{QStringLiteral("IROM1"), 0x00000000u, 0x8000u, true, true},
                    {QStringLiteral("IRAM1"), 0x20000000u, 0x2000u, false, true}};
    return dev;
}

// SWM211x8（Synwit.SWM32_DFP 2.0.0）：唯一型号，与 SWM201 共用 CSL/SWM2X1，
// compile@header=SWM2X1.h（CHIP_SWM211 宏 include SWM211.h）；门槛认 SWM211.h
// 头名或 SWM211 器件名前缀。pdsc IROM1 0x0/0x10000（64K）、IRAM1 0x20000000/0x2000（8K）；
// pdsc Dclock=60M（官方默认档），描述 up to 90MHz（硬件上限）。
Domain::DeviceDescriptor makeCm0Swm211()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("SWM211x8");
    dev.compileHeader = QStringLiteral("CSL/SWM2X1/SWM2X1_StdPeriph_Driver/SWM2X1.h");
    dev.compileDefines = {};
    dev.clockHz = 60000000u;
    dev.memories = {{QStringLiteral("IROM1"), 0x00000000u, 0x10000u, true, true},
                    {QStringLiteral("IRAM1"), 0x20000000u, 0x2000u, false, true}};
    return dev;
}

// SWM260xB（Synwit.SWM32_DFP 2.0.0）：唯一型号，CSL 独立（CSL/SWM260/），
// compile@header=SWM260.h **自足**（非 SWM2X1.h 宏壳）；门槛认 SWM260.h 头名
// 或 SWM260 器件名前缀。pdsc IROM1 0x0/0x20000（128K）、IRAM1 0x20000000/0x2000（8K）；
// pdsc Dclock=64M（官方默认档是 48M HRC DBL）。
Domain::DeviceDescriptor makeCm0Swm260()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("SWM260xB");
    dev.compileHeader = QStringLiteral("CSL/SWM260/CMSIS/DeviceSupport/SWM260.h");
    dev.compileDefines = {};
    dev.clockHz = 64000000u;
    dev.memories = {{QStringLiteral("IROM1"), 0x00000000u, 0x20000u, true, true},
                    {QStringLiteral("IRAM1"), 0x20000000u, 0x2000u, false, true}};
    return dev;
}

// SWM320xC（Synwit.SWM32_DFP 2.0.0）：CSL 独立（CSL/SWM320/），头 SWM320.h
// 自足；**CM4 无 FPU**（pdsc Dfpu=0）。pdsc IROM1 0x0/0x40000（256K）、
// IRAM1 0x20000000/0x10000（64K）；pdsc Dclock=120M（官方默认档即 120M PLL）。
Domain::DeviceDescriptor makeCm4Swm320()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("SWM320xC");
    dev.compileHeader = QStringLiteral("CSL/SWM320/CMSIS/DeviceSupport/SWM320.h");
    dev.compileDefines = {};
    dev.clockHz = 120000000u;
    dev.memories = {{QStringLiteral("IROM1"), 0x00000000u, 0x40000u, true, true},
                    {QStringLiteral("IRAM1"), 0x20000000u, 0x10000u, false, true}};
    return dev;
}

// SWM341xE（Synwit.SWM32_DFP 2.0.0）：pdsc compile@header 在系列层（SWM341.h
// 独立自足），无 define；Dclock 120M，Flash 512K@0x0 / RAM 64K@0x20000000。
Domain::DeviceDescriptor makeCm33Swm341()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("SWM341xE");
    dev.compileHeader = QStringLiteral("CSL/SWM341/CMSIS/DeviceSupport/SWM341.h");
    dev.compileDefines = {};
    dev.clockHz = 120000000u;
    dev.memories = {{QStringLiteral("IROM1"), 0x00000000u, 0x80000u, true, true},
                    {QStringLiteral("IRAM1"), 0x20000000u, 0x10000u, false, true}};
    return dev;
}

// STM32L552ZETxQ（Keil.STM32L5xx_DFP 1.4.0）：pdsc compile@header 在系列层
// （stm32l5xx.h + STM32L552xx define），Dclock 110 MHz = 档案上限（M33 FPU）。
Domain::DeviceDescriptor makeL5()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32L552ZETxQ");
    dev.compileHeader = QStringLiteral("Drivers/CMSIS/Device/ST/STM32L5xx/Include/stm32l5xx.h");
    dev.compileDefines = {QStringLiteral("STM32L552xx")};
    dev.clockHz = 110000000u;
    return dev;
}

// STM32U575ZITxQ（Keil.STM32U5xx_DFP 2.2.1）：pdsc compile@header 在系列层
// （stm32u5xx.h + STM32U575xx define），Dclock 160 MHz = 档案上限（M33 FPU）。
Domain::DeviceDescriptor makeU5()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32U575ZITxQ");
    dev.compileHeader = QStringLiteral("Drivers/CMSIS/Device/ST/STM32U5xx/Include/stm32u5xx.h");
    dev.compileDefines = {QStringLiteral("STM32U575xx")};
    dev.clockHz = 160000000u;
    return dev;
}

// STM32H563ZITxQ（Keil.STM32H5xx_DFP 1.3.0）：pdsc compile@header 在系列层
// （stm32h5xx.h + STM32H563xx define），Dclock 250 MHz = 档案上限（M33 FPU）。
Domain::DeviceDescriptor makeH5()
{
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32H563ZITxQ");
    dev.compileHeader = QStringLiteral("Drivers/CMSIS/Device/ST/STM32H5xx/Include/stm32h5xx.h");
    dev.compileDefines = {QStringLiteral("STM32H563xx")};
    dev.clockHz = 250000000u;
    return dev;
}

// 假 F4 档案：每个方法都返回带 "FAKE" 标记的片段，便于断言渲染器确实取了档案的输出。
// 它不注册进 CoreProfileCatalog（注册表是生成器的唯一入口），只直接喂给渲染器，
// 证明渲染器对档案接口编程，而不是对 STM32F1 编程。
class FakeF4Profile : public Domain::ICoreProfile
{
public:
    QString id() const override { return QStringLiteral("cm4-f4"); }
    Domain::CoreSupport evaluate(const Domain::DeviceDescriptor &dev) const override
    {
        const bool f4 = dev.compileHeader.contains(QLatin1String("stm32f4xx.h"));
        return {f4, QString()};
    }
    QString coreHeader() const override { return QStringLiteral("core_cm4.h"); }
    Domain::ProcessorProfile processor() const override
    {
        Domain::ProcessorProfile p;
        p.id = QStringLiteral("cortex-m4");
        p.cpu = QStringLiteral("cortex-m4");
        p.fpu = QStringLiteral("fpufv4-sp-d16");
        p.floatAbi = QStringLiteral("hard");
        p.thumb = true;
        p.runtimeDir = QStringLiteral("thumb/v7e-m/fpv4-sp");
        return p;
    }
    QString systemHeaderName() const override { return QStringLiteral("system_stm32f4xx.h"); }
    QString systemHeaderSource(const QString &deviceHeader) const override
    {
        return QStringLiteral("/* FAKE system header for %1 */\n").arg(deviceHeader);
    }
    QString systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const override
    {
        return QStringLiteral("/* FAKE clock %1 @ %2 Hz */\n").arg(deviceHeader).arg(hseHz);
    }
    quint32 maxClockHz() const override { return 168000000u; }
    QString gpioPortRange() const override { return QStringLiteral("ABCDEFGHIJK"); }
    QStringList gpioInitLines(const QString &portLetter, const QString &portExpr,
                              int pin, unsigned mode) const override
    {
        return {QStringLiteral("    /* FAKE gpio %1 mode %2 */").arg(portLetter).arg(mode),
                QStringLiteral("    %1->FAKE = %2;").arg(portExpr).arg(pin)};
    }
    QVector<Domain::UartPlan> uartPlans() const override
    {
        return {{QStringLiteral("USART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2ENR"),
                 QStringLiteral("FAKE_USART1EN"), QStringLiteral("FAKE_IOPAEN"), false}};
    }
    Domain::UartCode uartCode(const Domain::UartPlan &plan) const override
    {
        Domain::UartCode code;
        code.baudBody = {QStringLiteral("    /* FAKE baud %1 */").arg(plan.name),
                         QStringLiteral("    FAKE_BRR = 42;")};
        code.writeBody = {QStringLiteral("    /* FAKE write */"),
                          QStringLiteral("    FAKE_DR = 1;")};
        return code;
    }
};

} // namespace

class TestCoreProfile : public QObject
{
    Q_OBJECT

private slots:
    void cm3f1IdentityAndCore();
    void cm3f1EvaluateGate();
    void cm3f1GpioInitLines();
    void cm3f1UartPlansAndCode();
    void cm3f1ClockTreePreservesM56();
    void cm3f1ClockPllMultiplierFromHse();
    void cm3f1SystemHeaderIsDeclarationsOnly();
    void cm4f4IdentityAndCore();
    void cm4f4EvaluateGate();
    void cm4f4GpioInitLines();
    void cm4f4UartPlansAndCode();
    void cm4f4ClockPllFromHse();
    void cm4f4ClockFallbackHsi();
    void cm4f4SystemHeaderIsDeclarationsOnly();
    void cm3f2IdentityAndCore();
    void cm3f2EvaluateGate();
    void cm3f2GpioInitLines();
    void cm3f2UartPlansAndCode();
    void cm3f2ClockPllFromHse();
    void cm3f2ClockFallbackHsi();
    void cm3f2SystemHeaderIsDeclarationsOnly();
    void cm0air001IdentityAndCore();
    void cm0air001EvaluateGate();
    void cm0air001GpioInitLines();
    void cm0air001UartPlansAndCode();
    void cm0air001ClockHsi24M();
    void cm0air001SystemHeaderIsDeclarationsOnly();
    void cm0py32f030IdentityClock48M();
    void cm0py32f003IdentityClock24M();
    void cm0py32f040IdentityClock48M();
    void cm0cw32f030IdentityClock64M();
    void cm4n32g430IdentityClock128M();
    void cm0f0IdentityAndCore();
    void cm0f0EvaluateGate();
    void cm0f0GpioInitLines();
    void cm0f0UartPlansAndCode();
    void cm0f0ClockPll48M();
    void cm0f0SystemHeaderIsDeclarationsOnly();
    void cm0g0IdentityAndCore();
    void cm0g0EvaluateGate();
    void cm0g0GpioInitLines();
    void cm0g0UartPlansAndCode();
    void cm0g0ClockPll64M();
    void cm0g0SystemHeaderIsDeclarationsOnly();
    void cm0c0IdentityAndCore();
    void cm0c0EvaluateGate();
    void cm0c0GpioInitLines();
    void cm0c0UartPlansAndCode();
    void cm0c0ClockHsi48M();
    void cm0c0SystemHeaderIsDeclarationsOnly();
    void cm0l0IdentityAndCore();
    void cm0l0EvaluateGate();
    void cm0l0GpioInitLines();
    void cm0l0UartPlansAndCode();
    void cm0l0ClockPll32M();
    void cm0l0SystemHeaderIsDeclarationsOnly();
    void cm23gd32e23IdentityAndCore();
    void cm23gd32e23EvaluateGate();
    void cm23gd32e23GpioInitLines();
    void cm23gd32e23UartPlansAndCode();
    void cm23gd32e23ClockPll72M();
    void cm23gd32e23SystemHeaderIsDeclarationsOnly();
    void cm4gd32f4IdentityAndCore();
    void cm4gd32f4EvaluateGate();
    void cm4gd32f4GpioInitLines();
    void cm4gd32f4UartPlansAndCode();
    void cm4gd32f4ClockPll200M();
    void cm4gd32f4SystemHeaderIsDeclarationsOnly();
    void cm4hc32f460IdentityAndCore();
    void cm4hc32f460EvaluateGate();
    void cm4hc32f460GpioInitLines();
    void cm4hc32f460UartPlansAndCode();
    void cm4hc32f460ClockPll200M();
    void cm4hc32f460SystemHeaderIsDeclarationsOnly();
    void cm3gd32f1x0IdentityAndCore();
    void cm3gd32f1x0EvaluateGate();
    void cm3gd32f1x0GpioInitLines();
    void cm3gd32f1x0UartPlansAndCode();
    void cm3gd32f1x0ClockDualTarget();
    void cm3gd32f1x0SystemHeaderIsDeclarationsOnly();
    void cm3apm32e1IdentityAndCore();
    void cm3apm32e1EvaluateGate();
    void cm3apm32e1GpioInitLines();
    void cm3apm32e1UartPlansAndCode();
    void cm3apm32e1ClockPll120M();
    void cm3apm32e1SystemHeaderIsDeclarationsOnly();
    void cm3apm32f1IdentityClock96M();
    void cm3air32f103IdentityAndClock72M();
    void cm3air32f103EvaluateIgnores216MClaim();
    void cm3gd32f10xIdentityClock108M();
    void cm4gd32f30xIdentityClock120M();
    void cm4at32f403IdentityClock200M();
    void cm3mm32f103IdentityClock96M();
    void cm3hk32f103aIdentityClock96M();
    void cm3ch32f103IdentityClock72M();
    void cm3ch32f203IdentityClock144M();
    void cm0swm181IdentityAndCore();
    void cm0swm181EvaluateGate();
    void cm0swm181GpioInitLines();
    void cm0swm181UartPlansAndCode();
    void cm0swm181ClockHrc48M();
    void cm0swm181SystemHeaderIsDeclarationsOnly();
    void cm0swm190IdentityAndCore();
    void cm0swm190EvaluateGate();
    void cm0swm190GpioInitLines();
    void cm0swm190UartPlansAndCode();
    void cm0swm190ClockHrc48M();
    void cm0swm190SystemHeaderIsDeclarationsOnly();
    void cm0swm201IdentityAndCore();
    void cm0swm201EvaluateGate();
    void cm0swm201GpioInitLines();
    void cm0swm201UartPlansAndCode();
    void cm0swm201ClockHrc60M();
    void cm0swm201SystemHeaderIsDeclarationsOnly();
    void cm0swm211IdentityAndCore();
    void cm0swm211EvaluateGate();
    void cm0swm211GpioInitLines();
    void cm0swm211UartPlansAndCode();
    void cm0swm211ClockPll60M();
    void cm0swm211SystemHeaderIsDeclarationsOnly();
    void cm0swm260IdentityAndCore();
    void cm0swm260EvaluateGate();
    void cm0swm260GpioInitLines();
    void cm0swm260UartPlansAndCode();
    void cm0swm260Clock48M();
    void cm0swm260SystemHeaderIsDeclarationsOnly();
    void cm4swm320IdentityAndCore();
    void cm4swm320EvaluateGate();
    void cm4swm320GpioInitLines();
    void cm4swm320UartPlansAndCode();
    void cm4swm320ClockPll120M();
    void cm4swm320SystemHeaderIsDeclarationsOnly();
    void cm33swm341IdentityAndCore();
    void cm33swm341EvaluateGate();
    void cm33swm341GpioInitLines();
    void cm33swm341UartPlansAndCode();
    void cm33swm341ClockPll120M();
    void cm33swm341SystemHeaderIsDeclarationsOnly();
    void cm33l5IdentityAndCore();
    void cm33l5EvaluateGate();
    void cm33l5GpioInitLines();
    void cm33l5UartPlansAndCode();
    void cm33l5ClockPll110M();
    void cm33l5SystemHeaderIsDeclarationsOnly();
    void cm33u5IdentityAndCore();
    void cm33u5EvaluateGate();
    void cm33u5GpioInitLines();
    void cm33u5UartPlansAndCode();
    void cm33u5ClockPll160M();
    void cm33u5SystemHeaderIsDeclarationsOnly();
    void cm33h5IdentityAndCore();
    void cm33h5EvaluateGate();
    void cm33h5GpioInitLines();
    void cm33h5UartPlansAndCode();
    void cm33h5ClockPll250M();
    void cm33h5SystemHeaderIsDeclarationsOnly();
    void cm7f7IdentityAndCore();
    void cm7f7EvaluateGate();
    void cm7f7GpioInitLines();
    void cm7f7UartPlansAndCode();
    void cm7f7ClockPll216M();
    void cm7f7ClockFallbackHsi();
    void cm7f7SystemHeaderIsDeclarationsOnly();
    void cm7h7IdentityAndCore();
    void cm7h7EvaluateGate();
    void cm7h7GpioInitLines();
    void cm7h7UartPlansAndCode();
    void cm7h7ClockPll480M();
    void cm7h7ClockFallbackHsi();
    void cm7h7SystemHeaderIsDeclarationsOnly();
    void catalogSelectsByDevice();
    void rendererConsumesProfileFragments();
    void presetsConsumeProcessorProfile();
};

void TestCoreProfile::cm3f1IdentityAndCore()
{
    const Domain::CM3F1Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm3-f1"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm3.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_stm32f10x.h"));
    QCOMPARE(p.maxClockHz(), 72000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDEFG"));

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m3"));
    QCOMPARE(proc.floatAbi, QStringLiteral("soft"));
    QVERIFY(proc.fpu.isEmpty());
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm3f1EvaluateGate()
{
    const Domain::CM3F1Profile p;
    const Domain::CoreSupport f1 = p.evaluate(makeF1());
    QVERIFY(f1.matches);
    QVERIFY(f1.error.isEmpty());

    QVERIFY(!p.evaluate(makeF4()).matches);   // F4 不属于 F1 档案

    Domain::DeviceDescriptor overclocked = makeF1();
    overclocked.clockHz = 120000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);                       // 系列相符……
    QVERIFY(!oc.error.isEmpty());              // ……但超频不可生成

    Domain::DeviceDescriptor noClock = makeF1();
    noClock.clockHz = 0;                       // 未给时钟：不拦（按上限生成）
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm3f1GpioInitLines()
{
    const Domain::CM3F1Profile p;
    // pin5 < 8 → CRL，shift = 5*4 = 20；推挽输出 2 MHz → mode 0x2
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 5, 0x2u);
    QCOMPARE(lines.size(), 3);
    QVERIFY(lines.at(0).contains(QStringLiteral("RCC->APB2ENR |= RCC_APB2ENR_IOPAEN;")));
    QVERIFY(lines.at(2).contains(
        QStringLiteral("LED_PORT->CRL = (LED_PORT->CRL & ~(0xFu << 20)) | (0x2 << 20);")));

    // pin10 >= 8 → CRH，shift = (10-8)*4 = 8
    const QStringList high = p.gpioInitLines(QStringLiteral("B"), QStringLiteral("GPIOB"), 10, 0xBu);
    QVERIFY(high.at(0).contains(QStringLiteral("RCC_APB2ENR_IOPBEN")));
    QVERIFY(high.at(2).contains(QStringLiteral("GPIOB->CRH = (GPIOB->CRH & ~(0xFu << 8)) | (0xB << 8);")));
}

void TestCoreProfile::cm3f1UartPlansAndCode()
{
    const Domain::CM3F1Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 3);
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QVERIFY(!plans.at(0).onApb1);
    QCOMPARE(plans.at(1).name, QStringLiteral("USART2"));
    QVERIFY(plans.at(1).onApb1);

    // USART1 在 APB2：BRR 按主频；不出现 PPRE1 分频
    const Domain::UartCode u1 = p.uartCode(plans.at(0));
    QVERIFY(u1.baudBody.join(QLatin1Char('\n'))
                .contains(QStringLiteral("USART1->BRR = (SystemCoreClock + baud / 2u) / baud;")));
    QVERIFY(!u1.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("ppre1")));
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->DR = (uint8_t)ptr[i];")));

    // USART2 在 APB1：运行期读 CFGR 的 PPRE1（审核问题 7）
    const Domain::UartCode u2 = p.uartCode(plans.at(1));
    const QString b2 = u2.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b2.contains(QStringLiteral("RCC->APB1ENR |= RCC_APB1ENR_USART2EN;")));
    QVERIFY(b2.contains(QStringLiteral("const uint32_t ppre1 = (RCC->CFGR >> 8) & 0x7u;")));
    QVERIFY(b2.contains(QStringLiteral("USART2->BRR = (pclk + baud / 2u) / baud;")));
}

void TestCoreProfile::cm3f1ClockTreePreservesM56()
{
    const Domain::CM3F1Profile p;
    const QString clock = p.systemClockSource(QStringLiteral("stm32f10x.h"), 8000000u, QString());
    QVERIFY(clock.contains(QStringLiteral("#define MCU_HSE_HZ 8000000u")));
    QVERIFY(clock.contains(QStringLiteral("#include \"stm32f10x.h\"")));
    QVERIFY(clock.contains(QStringLiteral("g_mcupack_clock_failed = 0u")));
    QCOMPARE(clock.count(QStringLiteral("0x20000u")), 2);   // PLLRDY + SWS 两处限时
    QVERIFY(clock.contains(QStringLiteral("(RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI")));
    QVERIFY(clock.contains(QStringLiteral("RCC_CFGR_SWS_HSI")));
    // M48：SystemInit 末尾无条件注入 DBGMCU 冻结位（F1 四位全在 CR）
    QVERIFY(clock.contains(QStringLiteral("DBGMCU->CR |= DBGMCU_CR_DBG_IWDG_STOP | DBGMCU_CR_DBG_WWDG_STOP;")));
    QVERIFY(clock.contains(QStringLiteral("DBGMCU->CR |= DBGMCU_CR_DBG_STOP | DBGMCU_CR_DBG_STANDBY;")));
}

void TestCoreProfile::cm3f1ClockPllMultiplierFromHse()
{
    const Domain::CM3F1Profile p;
    const auto src = [&](quint32 hse) {
        return p.systemClockSource(QStringLiteral("stm32f10x.h"), hse, QString());
    };

    // 8 MHz ×9 = 72 MHz（旧模板唯一支持的值，必须保持）
    const QString c8 = src(8000000u);
    QVERIFY(c8.contains(QStringLiteral("#define MCU_HSE_HZ 8000000u")));
    QVERIFY(c8.contains(QStringLiteral("RCC_CFGR_PLLMULL9")));
    QVERIFY(c8.contains(QStringLiteral("RCC->CR |= RCC_CR_PLLON;")));

    // 12 MHz ×6 = 72 MHz（实际板子晶振；旧模板会退 HSI，这里必须真配 PLL）
    const QString c12 = src(12000000u);
    QVERIFY(c12.contains(QStringLiteral("#define MCU_HSE_HZ 12000000u")));
    QVERIFY(c12.contains(QStringLiteral("RCC_CFGR_PLLMULL6")));
    QVERIFY(!c12.contains(QStringLiteral("RCC_CFGR_PLLMULL9")));
    QVERIFY(c12.contains(QStringLiteral("RCC->CR |= RCC_CR_PLLON;")));
    QVERIFY(c12.contains(QStringLiteral("g_mcupack_clock_failed = 0u")));
    QCOMPARE(c12.count(QStringLiteral("0x20000u")), 2);   // M56 限时结构对 12M 同样保留

    // 24 MHz ×3 = 72 MHz（泛化：不止 8/12 两个硬编码）
    QVERIFY(src(24000000u).contains(QStringLiteral("RCC_CFGR_PLLMULL3")));

    // 16 MHz：72/16=4.5 非整数 → 拉不到 72 MHz，停 HSI，不碰 PLL
    const QString c16 = src(16000000u);
    QVERIFY(c16.contains(QStringLiteral("#define MCU_HSE_HZ 16000000u")));
    QVERIFY(!c16.contains(QStringLiteral("RCC->CR |= RCC_CR_PLLON;")));
    QVERIFY(!c16.contains(QStringLiteral("RCC_CFGR_PLLMULL")));
    QVERIFY(c16.contains(QStringLiteral("SystemCoreClock = 8000000u;")));
    // M48：HSI 回退分支的 SystemInit 同样带冻结行——「无条件注入」的「无条件」
    QVERIFY(c16.contains(QStringLiteral("DBGMCU->CR |= DBGMCU_CR_DBG_IWDG_STOP | DBGMCU_CR_DBG_WWDG_STOP;")));
}

void TestCoreProfile::cm3f1SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM3F1Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("stm32f10x.h"));
    QVERIFY(h.contains(QStringLiteral("#ifndef SYSTEM_STM32F10X_H")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(!h.contains(QStringLiteral("void SystemInit(void)\n{")));   // 只声明，不定义
}

// ---- CM4F4：身份/门槛/GPIO/串口/时钟树/system 头，口径与 CM3F1 用例一致 ----

void TestCoreProfile::cm4f4IdentityAndCore()
{
    const Domain::CM4F4Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm4-f4"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm4.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_stm32f4xx.h"));
    QCOMPARE(p.maxClockHz(), 168000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDEFG"));

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m4"));
    QCOMPARE(proc.fpu, QStringLiteral("fpv4-sp-d16"));
    QCOMPARE(proc.floatAbi, QStringLiteral("hard"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v7e-m+fp/hard"));
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm4f4EvaluateGate()
{
    const Domain::CM4F4Profile p;
    const Domain::CoreSupport f4 = p.evaluate(makeF4());
    QVERIFY(f4.matches);
    QVERIFY(f4.error.isEmpty());

    QVERIFY(!p.evaluate(makeF1()).matches);   // F1 不属于 F4 档案

    Domain::DeviceDescriptor overclocked = makeF4();
    overclocked.clockHz = 200000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);                       // 系列相符……
    QVERIFY(!oc.error.isEmpty());              // ……但超 168 MHz 不可生成

    Domain::DeviceDescriptor noClock = makeF4();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm4f4GpioInitLines()
{
    const Domain::CM4F4Profile p;
    // pin5 推挽输出：GPIO 时钟在 AHB1，MODER=01（pin*2=10）
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 5, 0x2u);
    QCOMPARE(lines.size(), 4);
    QVERIFY(lines.at(0).contains(QStringLiteral("RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;")));
    QVERIFY(lines.at(2).contains(
        QStringLiteral("LED_PORT->MODER = (LED_PORT->MODER & ~(0x3u << 10)) | (0x1 << 10);")));
    QVERIFY(lines.at(3).contains(QStringLiteral("LED_PORT->OTYPER &= ~(0x1u << 5);")));

    // pin10：MODER shift = 20
    const QStringList high = p.gpioInitLines(QStringLiteral("B"), QStringLiteral("GPIOB"), 10, 0x2u);
    QVERIFY(high.at(0).contains(QStringLiteral("RCC_AHB1ENR_GPIOBEN")));
    QVERIFY(high.at(2).contains(QStringLiteral("(0x1 << 20);")));
}

void TestCoreProfile::cm4f4UartPlansAndCode()
{
    const Domain::CM4F4Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 3);
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QVERIFY(!plans.at(0).onApb1);
    QCOMPARE(plans.at(1).name, QStringLiteral("USART2"));
    QVERIFY(plans.at(1).onApb1);
    QVERIFY(plans.at(0).portClockBit.contains(QStringLiteral("AHB1ENR")));

    // USART1 在 APB2：BRR 按 CFGR 的 PPRE2（位 15..13）换算
    const Domain::UartCode u1 = p.uartCode(plans.at(0));
    const QString b1 = u1.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("RCC->APB2ENR |= RCC_APB2ENR_USART1EN;")));
    QVERIFY(b1.contains(QStringLiteral("const uint32_t ppre2 = (RCC->CFGR >> 13) & 0x7u;")));
    QVERIFY(b1.contains(QStringLiteral("USART1->BRR = (pclk + baud / 2u) / baud;")));
    QVERIFY(b1.contains(QStringLiteral("GPIOA->MODER = (GPIOA->MODER & ~(0x3u << 18)) | (0x2 << 18);")));
    QVERIFY(b1.contains(QStringLiteral("GPIOA->AFR[1]")));
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->DR = (uint8_t)ptr[i];")));

    // USART2 在 APB1：BRR 按 PPRE1（位 12..10）换算（审核问题 7 的 F4 版）
    const Domain::UartCode u2 = p.uartCode(plans.at(1));
    const QString b2 = u2.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b2.contains(QStringLiteral("RCC->APB1ENR |= RCC_APB1ENR_USART2EN;")));
    QVERIFY(b2.contains(QStringLiteral("const uint32_t ppre1 = (RCC->CFGR >> 10) & 0x7u;")));
    QVERIFY(b2.contains(QStringLiteral("USART2->BRR = (pclk + baud / 2u) / baud;")));
}

void TestCoreProfile::cm4f4ClockPllFromHse()
{
    const Domain::CM4F4Profile p;
    const auto src = [&](quint32 hse) {
        return p.systemClockSource(QStringLiteral("stm32f4xx.h"), hse, QString());
    };

    // 8 MHz：M=4（VCO in 2 MHz）×N=168 ÷P=2 → 168 MHz
    const QString c8 = src(8000000u);
    QVERIFY(c8.contains(QStringLiteral("#define MCU_HSE_HZ 8000000u")));
    QVERIFY(c8.contains(QStringLiteral("RCC->PLLCFGR = 4u | (168u << 6) | RCC_PLLCFGR_PLLSRC_HSE")));
    QVERIFY(c8.contains(QStringLiteral("RCC_CFGR_PPRE2_DIV2 | RCC_CFGR_PPRE1_DIV4")));
    QVERIFY(c8.contains(QStringLiteral("RCC->CR |= RCC_CR_PLLON;")));
    QVERIFY(c8.contains(QStringLiteral("PWR->CR |= PWR_CR_VOS;")));
    QVERIFY(c8.contains(QStringLiteral("FLASH_ACR_LATENCY_5WS")));
    QVERIFY(c8.contains(QStringLiteral("SystemCoreClock = 168000000u;")));
    QCOMPARE(c8.count(QStringLiteral("0x20000u")), 2);   // PLLRDY + SWS 两处限时（M56 结构）
    // M48：F4 的看门狗冻结位在 APB1FZ（与 F1 的 CR 不同），低功耗位在 CR
    QVERIFY(c8.contains(QStringLiteral("DBGMCU->APB1FZ |= DBGMCU_APB1_FZ_DBG_IWDG_STOP | DBGMCU_APB1_FZ_DBG_WWDG_STOP;")));
    QVERIFY(c8.contains(QStringLiteral("DBGMCU->CR |= DBGMCU_CR_DBG_STOP | DBGMCU_CR_DBG_STANDBY;")));

    // 12 MHz：M=6 ×N=168 ÷P=2
    const QString c12 = src(12000000u);
    QVERIFY(c12.contains(QStringLiteral("RCC->PLLCFGR = 6u | (168u << 6)")));

    // 25 MHz：不整除 2 MHz → VCO in 1 MHz，M=25 ×N=336
    const QString c25 = src(25000000u);
    QVERIFY(c25.contains(QStringLiteral("RCC->PLLCFGR = 25u | (336u << 6)")));

    // 16 MHz：M=8 ×N=168
    QVERIFY(src(16000000u).contains(QStringLiteral("RCC->PLLCFGR = 8u | (168u << 6)")));
}

void TestCoreProfile::cm4f4ClockFallbackHsi()
{
    const Domain::CM4F4Profile p;
    // HSE = 0：停 HSI 16 MHz，不碰 PLL，不写 PLLCFGR
    const QString c0 = p.systemClockSource(QStringLiteral("stm32f4xx.h"), 0u, QString());
    QVERIFY(!c0.contains(QStringLiteral("RCC->CR |= RCC_CR_PLLON;")));
    QVERIFY(!c0.contains(QStringLiteral("RCC->PLLCFGR")));
    QVERIFY(c0.contains(QStringLiteral("SystemCoreClock = 16000000u;")));
    QVERIFY(c0.contains(QStringLiteral("g_mcupack_clock_failed = 0u")));
    // M48：HSI 回退分支同样带冻结行（无条件注入）
    QVERIFY(c0.contains(QStringLiteral("DBGMCU->APB1FZ |= DBGMCU_APB1_FZ_DBG_IWDG_STOP | DBGMCU_APB1_FZ_DBG_WWDG_STOP;")));

    // SWS 超时回写 HSI 的 M56 结构保留（回退值是 16 MHz 的 HSI）
    const QString c8 = p.systemClockSource(QStringLiteral("stm32f4xx.h"), 8000000u, QString());
    QVERIFY(c8.contains(QStringLiteral("(RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI")));
    QVERIFY(c8.contains(QStringLiteral("RCC_CFGR_SWS_HSI")));
}

void TestCoreProfile::cm4f4SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM4F4Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("stm32f4xx.h"));
    QVERIFY(h.contains(QStringLiteral("#ifndef SYSTEM_STM32F4XX_H")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(!h.contains(QStringLiteral("void SystemInit(void)\n{")));   // 只声明，不定义
}

void TestCoreProfile::cm3f2IdentityAndCore()
{
    const Domain::CM3F2Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm3-f2"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm3.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_stm32f2xx.h"));
    QCOMPARE(p.maxClockHz(), 120000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDEFG"));

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m3"));
    QVERIFY(proc.fpu.isEmpty());                                // F2 无 FPU
    QCOMPARE(proc.floatAbi, QStringLiteral("soft"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v7-m/nofp"));
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm3f2EvaluateGate()
{
    const Domain::CM3F2Profile p;
    const Domain::CoreSupport f2 = p.evaluate(makeF2());
    QVERIFY(f2.matches);
    QVERIFY(f2.error.isEmpty());

    QVERIFY(!p.evaluate(makeF1()).matches);   // F1 不属于 F2 档案
    QVERIFY(!p.evaluate(makeF4()).matches);   // F4 也不属于（define 前缀 STM32F2/F4 在第 7 字符互斥）

    Domain::DeviceDescriptor overclocked = makeF2();
    overclocked.clockHz = 180000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);                       // 系列相符……
    QVERIFY(!oc.error.isEmpty());              // ……但超 120 MHz 不可生成

    Domain::DeviceDescriptor noClock = makeF2();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm3f2GpioInitLines()
{
    const Domain::CM3F2Profile p;
    // F2 与 F4 的 GPIO 位域同代：AHB1ENR 时钟 + MODER=01 + OTYPER 推挽
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 5, 0x2u);
    QCOMPARE(lines.size(), 4);
    QVERIFY(lines.at(0).contains(QStringLiteral("RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;")));
    QVERIFY(lines.at(2).contains(
        QStringLiteral("LED_PORT->MODER = (LED_PORT->MODER & ~(0x3u << 10)) | (0x1 << 10);")));
    QVERIFY(lines.at(3).contains(QStringLiteral("LED_PORT->OTYPER &= ~(0x1u << 5);")));

    const QStringList high = p.gpioInitLines(QStringLiteral("B"), QStringLiteral("GPIOB"), 10, 0x2u);
    QVERIFY(high.at(0).contains(QStringLiteral("RCC_AHB1ENR_GPIOBEN")));
    QVERIFY(high.at(2).contains(QStringLiteral("(0x1 << 20);")));
}

void TestCoreProfile::cm3f2UartPlansAndCode()
{
    const Domain::CM3F2Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 3);
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QVERIFY(!plans.at(0).onApb1);
    QCOMPARE(plans.at(1).name, QStringLiteral("USART2"));
    QVERIFY(plans.at(1).onApb1);
    QVERIFY(plans.at(0).portClockBit.contains(QStringLiteral("AHB1ENR")));

    // USART1 在 APB2（120 MHz）：BRR 按 CFGR 的 PPRE2（位 15..13）换算
    const Domain::UartCode u1 = p.uartCode(plans.at(0));
    const QString b1 = u1.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("RCC->APB2ENR |= RCC_APB2ENR_USART1EN;")));
    QVERIFY(b1.contains(QStringLiteral("const uint32_t ppre2 = (RCC->CFGR >> 13) & 0x7u;")));
    QVERIFY(b1.contains(QStringLiteral("USART1->BRR = (pclk + baud / 2u) / baud;")));
    QVERIFY(b1.contains(QStringLiteral("GPIOA->MODER = (GPIOA->MODER & ~(0x3u << 18)) | (0x2 << 18);")));
    QVERIFY(b1.contains(QStringLiteral("GPIOA->AFR[1]")));
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->DR = (uint8_t)ptr[i];")));

    // USART2 在 APB1（60 MHz 上限）：BRR 按 PPRE1（位 12..10）换算
    const Domain::UartCode u2 = p.uartCode(plans.at(1));
    const QString b2 = u2.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b2.contains(QStringLiteral("RCC->APB1ENR |= RCC_APB1ENR_USART2EN;")));
    QVERIFY(b2.contains(QStringLiteral("const uint32_t ppre1 = (RCC->CFGR >> 10) & 0x7u;")));
    QVERIFY(b2.contains(QStringLiteral("USART2->BRR = (pclk + baud / 2u) / baud;")));
}

void TestCoreProfile::cm3f2ClockPllFromHse()
{
    const Domain::CM3F2Profile p;
    const auto src = [&](quint32 hse) {
        return p.systemClockSource(QStringLiteral("stm32f2xx.h"), hse, QString());
    };

    // 8 MHz：M=4（VCO in 2 MHz）×N=120 ÷P=2 → 120 MHz
    const QString c8 = src(8000000u);
    QVERIFY(c8.contains(QStringLiteral("#define MCU_HSE_HZ 8000000u")));
    QVERIFY(c8.contains(QStringLiteral("RCC->PLLCFGR = 4u | (120u << 6) | RCC_PLLCFGR_PLLSRC_HSE")));
    QVERIFY(c8.contains(QStringLiteral("RCC_CFGR_PPRE2_DIV1 | RCC_CFGR_PPRE1_DIV2")));
    QVERIFY(c8.contains(QStringLiteral("RCC->CR |= RCC_CR_PLLON;")));
    QVERIFY(c8.contains(QStringLiteral("FLASH_ACR_LATENCY_3WS")));
    QVERIFY(c8.contains(QStringLiteral("SystemCoreClock = 120000000u;")));
    QCOMPARE(c8.count(QStringLiteral("0x20000u")), 2);   // PLLRDY + SWS 两处限时（M56 结构）
    // F2 与 F4 的关键差异：固定 120 MHz 档，不写 PWR 电压量程（真编译验证的唯一差异）
    QVERIFY(!c8.contains(QStringLiteral("PWR->CR |= PWR_CR_VOS;")));
    // M48：F2 与 F4 同款，看门狗冻结位在 APB1FZ
    QVERIFY(c8.contains(QStringLiteral("DBGMCU->APB1FZ |= DBGMCU_APB1_FZ_DBG_IWDG_STOP | DBGMCU_APB1_FZ_DBG_WWDG_STOP;")));
    QVERIFY(c8.contains(QStringLiteral("DBGMCU->CR |= DBGMCU_CR_DBG_STOP | DBGMCU_CR_DBG_STANDBY;")));

    // 12 MHz：M=6 ×N=120 ÷P=2
    const QString c12 = src(12000000u);
    QVERIFY(c12.contains(QStringLiteral("RCC->PLLCFGR = 6u | (120u << 6)")));

    // 25 MHz：不整除 2 MHz → VCO in 1 MHz，M=25 ×N=240
    const QString c25 = src(25000000u);
    QVERIFY(c25.contains(QStringLiteral("RCC->PLLCFGR = 25u | (240u << 6)")));

    // 16 MHz：M=8 ×N=120
    QVERIFY(src(16000000u).contains(QStringLiteral("RCC->PLLCFGR = 8u | (120u << 6)")));
}

void TestCoreProfile::cm3f2ClockFallbackHsi()
{
    const Domain::CM3F2Profile p;
    // HSE = 0：停 HSI 16 MHz，不碰 PLL，不写 PLLCFGR
    const QString c0 = p.systemClockSource(QStringLiteral("stm32f2xx.h"), 0u, QString());
    QVERIFY(!c0.contains(QStringLiteral("RCC->CR |= RCC_CR_PLLON;")));
    QVERIFY(!c0.contains(QStringLiteral("RCC->PLLCFGR")));
    QVERIFY(c0.contains(QStringLiteral("SystemCoreClock = 16000000u;")));
    QVERIFY(c0.contains(QStringLiteral("g_mcupack_clock_failed = 0u")));
    // M48：HSI 回退分支同样带冻结行（无条件注入）
    QVERIFY(c0.contains(QStringLiteral("DBGMCU->APB1FZ |= DBGMCU_APB1_FZ_DBG_IWDG_STOP | DBGMCU_APB1_FZ_DBG_WWDG_STOP;")));

    // SWS 超时回写 HSI 的 M56 结构保留（回退值是 16 MHz 的 HSI）
    const QString c8 = p.systemClockSource(QStringLiteral("stm32f2xx.h"), 8000000u, QString());
    QVERIFY(c8.contains(QStringLiteral("(RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI")));
    QVERIFY(c8.contains(QStringLiteral("RCC_CFGR_SWS_HSI")));
}

void TestCoreProfile::cm3f2SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM3F2Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("stm32f2xx.h"));
    QVERIFY(h.contains(QStringLiteral("#ifndef SYSTEM_STM32F2XX_H")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(!h.contains(QStringLiteral("void SystemInit(void)\n{")));   // 只声明，不定义
}

void TestCoreProfile::cm0air001IdentityAndCore()
{
    const Domain::CM0Air001Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm0-air001"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm0plus.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_air001xx.h"));
    QCOMPARE(p.maxClockHz(), 48000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABF"));   // SVD 实盘：GPIOA/B/F

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m0plus"));
    QVERIFY(proc.fpu.isEmpty());                                // M0+ 无 FPU
    QCOMPARE(proc.floatAbi, QStringLiteral("soft"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v6-m/nofp"));   // 离线真编译验证的 multilib
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm0air001EvaluateGate()
{
    const Domain::CM0Air001Profile p;
    const Domain::CoreSupport air = p.evaluate(makeAir001());
    QVERIFY(air.matches);
    QVERIFY(air.error.isEmpty());

    // pdsc 原名 air001xx.h 与重定向后的 air001_dev.h 都算命中
    Domain::DeviceDescriptor viaDevHeader = makeAir001();
    viaDevHeader.compileHeader = QStringLiteral("Device/Include/air001_dev.h");
    QVERIFY(p.evaluate(viaDevHeader).matches);

    // 头不认识时 define 兜底（AIR001 前缀）
    Domain::DeviceDescriptor viaDefine = makeAir001();
    viaDefine.compileHeader = QStringLiteral("Device/Include/other.h");
    QVERIFY(p.evaluate(viaDefine).matches);

    QVERIFY(!p.evaluate(makeF1()).matches);   // F1/F2/F4 都不属于 Air001
    QVERIFY(!p.evaluate(makeF2()).matches);
    QVERIFY(!p.evaluate(makeF4()).matches);

    Domain::DeviceDescriptor overclocked = makeAir001();
    overclocked.clockHz = 96000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);                       // 系列相符……
    QVERIFY(!oc.error.isEmpty());              // ……但超 48 MHz 不可生成

    Domain::DeviceDescriptor noClock = makeAir001();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm0air001GpioInitLines()
{
    const Domain::CM0Air001Profile p;
    // GPIO 位域与 F4 同代（MODER/OTYPER），端口时钟在 IOPENR（G0 风，非 AHB1ENR）
    const QStringList lines = p.gpioInitLines(QStringLiteral("B"), QStringLiteral("LED_PORT"), 0, 0x2u);
    QCOMPARE(lines.size(), 4);
    QVERIFY(lines.at(0).contains(QStringLiteral("RCC->IOPENR |= RCC_IOPENR_GPIOBEN;")));
    QVERIFY(lines.at(2).contains(
        QStringLiteral("LED_PORT->MODER = (LED_PORT->MODER & ~(0x3u << 0)) | (0x1 << 0);")));
    QVERIFY(lines.at(3).contains(QStringLiteral("LED_PORT->OTYPER &= ~(0x1u << 0);")));

    const QStringList other = p.gpioInitLines(QStringLiteral("F"), QStringLiteral("GPIOF"), 9, 0x2u);
    QVERIFY(other.at(0).contains(QStringLiteral("RCC_IOPENR_GPIOFEN")));
    QVERIFY(other.at(2).contains(QStringLiteral("(0x1 << 18);")));
}

void TestCoreProfile::cm0air001UartPlansAndCode()
{
    const Domain::CM0Air001Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    // 官方 PeripheralPins.c 实盘：USART1 TX=PA2/RX=PA3 AF1；USART2 TX=PA0/RX=PA1 AF9
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QCOMPARE(plans.at(0).txPin, 2);
    QCOMPARE(plans.at(0).rxPin, 3);
    QCOMPARE(plans.at(0).af, 1u);
    QCOMPARE(plans.at(1).name, QStringLiteral("USART2"));
    QCOMPARE(plans.at(1).txPin, 0);
    QCOMPARE(plans.at(1).rxPin, 1);
    QCOMPARE(plans.at(1).af, 9u);

    // USART1 时钟在 APBENR2，端口时钟在 IOPENR
    const Domain::UartCode u1 = p.uartCode(plans.at(0));
    const QString b1 = u1.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("RCC->IOPENR |= RCC_IOPENR_GPIOAEN;")));
    QVERIFY(b1.contains(QStringLiteral("RCC->APBENR2 |= RCC_APBENR2_USART1EN;")));
    QVERIFY(b1.contains(QStringLiteral("GPIOA->MODER = (GPIOA->MODER & ~(0x3u << 4)) | (0x2 << 4);")));
    QVERIFY(b1.contains(QStringLiteral("GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(0xFu << 8)) | (0x1 << 8);")));
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->DR = (uint8_t)ptr[i];")));

    // Air001 只有一个 APB 分频 PPRE（位 12..14）——两个方案同款读法
    QVERIFY(b1.contains(QStringLiteral("const uint32_t ppre = (RCC->CFGR >> 12) & 0x7u;")));
    QVERIFY(b1.contains(QStringLiteral("USART1->BRR = (pclk + baud / 2u) / baud;")));
    const Domain::UartCode u2 = p.uartCode(plans.at(1));
    const QString b2 = u2.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b2.contains(QStringLiteral("RCC->APBENR1 |= RCC_APBENR1_USART2EN;")));
    QVERIFY(b2.contains(QStringLiteral("GPIOA->MODER = (GPIOA->MODER & ~(0x3u << 0)) | (0x2 << 0);")));
    QVERIFY(b2.contains(QStringLiteral("(0x9 << 0);")));   // AF9
    QVERIFY(b2.contains(QStringLiteral("USART2->BRR = (pclk + baud / 2u) / baud;")));
}

void TestCoreProfile::cm0air001ClockHsi24M()
{
    const Domain::CM0Air001Profile p;
    // REG 固定档：HSI 24 MHz 直供（HSI_FS=100b），TRIM 按官方 SystemInit 模式
    // 从 0x1fff0f04 厂校区读入（参考工程 air001_cmt2119a_ok 真机验证）。
    const QString c = p.systemClockSource(QStringLiteral("air001_dev.h"), 8000000u, QString());
    QVERIFY(c.contains(QStringLiteral("#include \"air001_dev.h\"")));
    QVERIFY(c.contains(QStringLiteral("uint32_t SystemCoreClock = 8000000u;")));
    QVERIFY(c.contains(QStringLiteral("RCC->ICSCR = (RCC->ICSCR & 0xFFFF0000u) | (0x4u << RCC_ICSCR_HSI_FS_Pos)")));
    QVERIFY(c.contains(QStringLiteral("*(uint32_t *)0x1fff0f04u")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 24000000u;")));
    QCOMPARE(c.count(QStringLiteral("0x20000u")), 1);   // 只有 HSIRDY 一处限时（M56 结构）
    // 不碰 HSE/PLL/FLASH 延时——24 MHz 档 0 等待周期
    QVERIFY(!c.contains(QStringLiteral("RCC_CR_HSEON")));
    QVERIFY(!c.contains(QStringLiteral("RCC_CR_PLLON")));
    QVERIFY(!c.contains(QStringLiteral("FLASH->ACR")));
    QVERIFY(!c.contains(QStringLiteral("PWR->CR")));
    // M48：Air001 的冻结寄存器名是 APBFZ1（非 F4 的 APB1FZ），CR 只有 DBG_STOP
    QVERIFY(c.contains(QStringLiteral("DBGMCU->APBFZ1 |= DBGMCU_APB_FZ1_DBG_IWDG_STOP | DBGMCU_APB_FZ1_DBG_WWDG_STOP;")));
    QVERIFY(c.contains(QStringLiteral("DBGMCU->CR |= DBGMCU_CR_DBG_STOP;")));
    QVERIFY(!c.contains(QStringLiteral("DBG_STANDBY")));
}

void TestCoreProfile::cm0air001SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM0Air001Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("air001_dev.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    // 声明式：不许出现带函数体的定义（extern 行以分号结尾，精确匹配定义形态防子串误伤）
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("SYSTEM_AIR001XX_H")));
}

void TestCoreProfile::cm0py32f030IdentityClock48M()
{
    const Domain::CM0Py32f030Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm0-py32f030"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm0plus.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_py32f0xx.h"));
    QCOMPARE(p.maxClockHz(), 48000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABF"));
    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m0plus"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v6-m/nofp"));

    // 认领 PY32F030x8 / x6 + 拒绝同 pack 其它子系列与超频
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("PY32F030x8");
    dev.packName = QStringLiteral("Puya.PY32F0xx_DFP");
    dev.compileHeader = QStringLiteral("Drivers/CMSIS/Device/PY32F0xx/Include/py32f030x8.h");
    dev.clockHz = 48000000u;
    QVERIFY(p.evaluate(dev).matches && p.evaluate(dev).error.isEmpty());
    Domain::DeviceDescriptor x6 = dev;
    x6.name = QStringLiteral("PY32F030x6");
    x6.compileHeader = QStringLiteral("Drivers/CMSIS/Device/PY32F0xx/Include/py32f030x6.h");
    QVERIFY(p.evaluate(x6).matches && p.evaluate(x6).error.isEmpty());
    Domain::DeviceDescriptor other = dev;
    other.name = QStringLiteral("PY32F003x4");
    other.compileHeader = QStringLiteral("Drivers/CMSIS/Device/PY32F0xx/Include/py32f003x4.h");
    QVERIFY(!p.evaluate(other).matches);
    Domain::DeviceDescriptor oc = dev;
    oc.clockHz = 72000000u;
    QVERIFY(p.evaluate(oc).error.contains(QStringLiteral("[MCU-E005]")));

    // GPIO：IOPENR 端口时钟 + MODER=01 推挽输出（MODER/OTYPER 与 Air001/F4 同代）
    const QStringList g = p.gpioInitLines(QStringLiteral("F"), QStringLiteral("LED_PORT"), 9, 0x2u);
    QVERIFY(g.join(QLatin1Char('\n')).contains(QStringLiteral("RCC->IOPENR |= RCC_IOPENR_GPIOFEN;")));
    QVERIFY(g.join(QLatin1Char('\n')).contains(QStringLiteral("LED_PORT->MODER = (LED_PORT->MODER & ~(0x3u << 18)) | (0x1 << 18);")));
    QVERIFY(g.join(QLatin1Char('\n')).contains(QStringLiteral("LED_PORT->OTYPER &= ~(0x1u << 9);")));

    // 串口计划：USART1 PA9/PA10 AF1（APBENR2），USART2 PA2/PA3 AF4（APBENR1）
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QCOMPARE(plans.at(0).txPin, 9); QCOMPARE(plans.at(0).rxPin, 10); QCOMPARE(plans.at(0).af, 1u);
    QCOMPARE(plans.at(1).name, QStringLiteral("USART2"));
    QCOMPARE(plans.at(1).txPin, 2); QCOMPARE(plans.at(1).rxPin, 3); QCOMPARE(plans.at(1).af, 4u);
    const QString b1 = p.uartCode(plans.at(0)).baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("RCC->APBENR2 |= RCC_APBENR2_USART1EN;")));
    QVERIFY(b1.contains(QStringLiteral("GPIOA->MODER = (GPIOA->MODER & ~(0x3u << 18)) | (0x2 << 18);")));
    QVERIFY(b1.contains(QStringLiteral("GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(0xFu << 8)) | (0x1 << 8);")));
    QVERIFY(b1.contains(QStringLiteral("const uint32_t ppre = (RCC->CFGR >> 12) & 0x7u;")));
    QVERIFY(b1.contains(QStringLiteral("USART1->BRR = (pclk + baud / 2u) / baud;")));
    QVERIFY(b1.contains(QStringLiteral("USART1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;")));
    const QString b2 = p.uartCode(plans.at(1)).baudBody.join(QLatin1Char('\n'));
    QVERIFY(b2.contains(QStringLiteral("RCC->APBENR1 |= RCC_APBENR1_USART2EN;")));
    QVERIFY(b2.contains(QStringLiteral("GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(0xFu << 8)) | (0x4 << 8);")));
    QVERIFY(p.uartCode(plans.at(0)).writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->DR = (uint8_t)ptr[i];")));

    // 时钟：HSI 24M（FS=4 + 厂校 TRIM）→ PLL 固定 ×2 → 48M；1WS；无 HSE；限时 + 降级
    const QString c = p.systemClockSource(QStringLiteral("py32f030x8.h"), 8000000u, QStringLiteral("PY32F030x8"));
    QVERIFY(c.contains(QStringLiteral("#include \"py32f030x8.h\"")));
    QVERIFY(c.contains(QStringLiteral("(0x4u << RCC_ICSCR_HSI_FS_Pos)")));
    QVERIFY(c.contains(QStringLiteral("*(uint32_t *)0x1fff0f04u & 0x1fffu")));
    QVERIFY(c.contains(QStringLiteral("FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | FLASH_ACR_LATENCY;")));
    QVERIFY(c.contains(QStringLiteral("RCC->PLLCFGR &= ~RCC_PLLCFGR_PLLSRC;")));
    QVERIFY(c.contains(QStringLiteral("RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_1;")));
    QVERIFY(c.contains(QStringLiteral("(RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 48000000u;")));
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed")));
    QVERIFY(!c.contains(QStringLiteral("RCC_CR_HSEON")));
    QVERIFY(c.contains(QStringLiteral("DBGMCU->APBFZ1 |= DBGMCU_APB_FZ1_DBG_IWDG_STOP | DBGMCU_APB_FZ1_DBG_WWDG_STOP;")));
    QVERIFY(c.contains(QStringLiteral("DBGMCU->CR |= DBGMCU_CR_DBG_STOP;")));
    QCOMPARE(c.count(QStringLiteral("0x20000u")), 3);   // HSIRDY / PLLRDY / SWS 三处限时

    const QString h = p.systemHeaderSource(QStringLiteral("py32f030x8.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("SYSTEM_PY32F0XX_H")));
}
void TestCoreProfile::cm0py32f003IdentityClock24M()
{
    const Domain::CM0Py32f003Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm0-py32f003"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm0plus.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_py32f0xx.h"));
    QCOMPARE(p.maxClockHz(), 24000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABF"));
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("PY32F003x8");
    dev.packName = QStringLiteral("Puya.PY32F0xx_DFP");
    dev.compileHeader = QStringLiteral("Drivers/CMSIS/Device/PY32F0xx/Include/py32f003x8.h");
    dev.clockHz = 48000000u;
    QVERIFY(p.evaluate(dev).matches && p.evaluate(dev).error.isEmpty());
    Domain::DeviceDescriptor other = dev;
    other.name = QStringLiteral("PY32F030x8");
    other.compileHeader = QStringLiteral("Drivers/CMSIS/Device/PY32F0xx/Include/py32f030x8.h");
    QVERIFY(!p.evaluate(other).matches);
    Domain::DeviceDescriptor oc = dev;
    oc.clockHz = 72000000u;
    QVERIFY(p.evaluate(oc).error.contains(QStringLiteral("[MCU-E005]")));
    const QStringList g = p.gpioInitLines(QStringLiteral("F"), QStringLiteral("LED_PORT"), 9, 0x2u);
    QVERIFY(g.join(QLatin1Char('\n')).contains(QStringLiteral("RCC->IOPENR |= RCC_IOPENR_GPIOFEN;")));
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QCOMPARE(plans.at(0).af, 1u);
    QCOMPARE(plans.at(1).name, QStringLiteral("USART2"));
    QCOMPARE(plans.at(1).af, 4u);
    const QString c = p.systemClockSource(QStringLiteral("py32f003x8.h"), 8000000u, QStringLiteral("PY32F003x8"));
    QVERIFY(c.contains(QStringLiteral("#include \"py32f003x8.h\"")));
    QVERIFY(c.contains(QStringLiteral("(0x4u << RCC_ICSCR_HSI_FS_Pos)")));
    QVERIFY(c.contains(QStringLiteral("*(uint32_t *)0x1fff0f04u & 0x1fffu")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 24000000u;")));
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed")));
    QVERIFY(!c.contains(QStringLiteral("RCC_CR_PLLON")));
    QVERIFY(!c.contains(QStringLiteral("RCC_CR_HSEON")));
    QCOMPARE(c.count(QStringLiteral("0x20000u")), 1);
    QVERIFY(p.systemHeaderSource(QStringLiteral("py32f003x8.h")).contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
}

void TestCoreProfile::cm0py32f040IdentityClock48M()
{
    const Domain::CM0Py32f040Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm0-py32f040"));
    QCOMPARE(p.maxClockHz(), 48000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABF"));
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("PY32F040Cx8");
    dev.packName = QStringLiteral("Puya.PY32F0xx_DFP");
    dev.compileHeader = QStringLiteral("Drivers/CMSIS/Device/PY32F0xx/Include/py32f040cx8.h");
    dev.clockHz = 48000000u;
    QVERIFY(p.evaluate(dev).matches && p.evaluate(dev).error.isEmpty());
    Domain::DeviceDescriptor named = dev;
    named.name = QStringLiteral("PY32F040x8");
    named.compileHeader = QStringLiteral("Drivers/CMSIS/Device/PY32F0xx/Include/py32f040x8.h");
    QVERIFY(p.evaluate(named).matches && p.evaluate(named).error.isEmpty());
    Domain::DeviceDescriptor other = dev;
    other.name = QStringLiteral("PY32F003x8");
    other.compileHeader = QStringLiteral("Drivers/CMSIS/Device/PY32F0xx/Include/py32f003x8.h");
    QVERIFY(!p.evaluate(other).matches);
    Domain::DeviceDescriptor oc = dev;
    oc.clockHz = 72000000u;
    QVERIFY(p.evaluate(oc).error.contains(QStringLiteral("[MCU-E005]")));
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    const QString b = p.uartCode(plans.at(0)).baudBody.join(QLatin1Char('\n'));
    QVERIFY(b.contains(QStringLiteral("RCC->APBENR2 |= RCC_APBENR2_USART1EN;")));
    QVERIFY(b.contains(QStringLiteral("USART1->BRR = (pclk + baud / 2u) / baud;")));
    const QString c = p.systemClockSource(QStringLiteral("py32f040cx8.h"), 8000000u, QStringLiteral("PY32F040Cx8"));
    QVERIFY(c.contains(QStringLiteral("*(uint32_t *)0x1fff3208u & 0xFFFFu")));
    QVERIFY(c.contains(QStringLiteral("*(uint32_t *)0x1fff3348u << 16")));
    QVERIFY(c.contains(QStringLiteral("RCC_PLLCFGR_PLLSRC_HSI")));
    QVERIFY(c.contains(QStringLiteral("0x1u << FLASH_ACR_LATENCY_Pos")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 48000000u;")));
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed")));
    QCOMPARE(c.count(QStringLiteral("0x20000u")), 3);
    QVERIFY(!c.contains(QStringLiteral("RCC_CR_HSEON")));
}

void TestCoreProfile::cm0cw32f030IdentityClock64M()
{
    const Domain::CM0Cw32f030Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm0-cw32f030"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm0plus.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_cw32f030.h"));
    QCOMPARE(p.maxClockHz(), 64000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCF"));
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("CW32F030C8");
    dev.packName = QStringLiteral("WHXY.CW32F030_DFP");
    dev.compileHeader = QStringLiteral("Device/Include/CW32F030.h");
    dev.clockHz = 8000000u;
    QVERIFY(p.evaluate(dev).matches && p.evaluate(dev).error.isEmpty());
    Domain::DeviceDescriptor oc = dev;
    oc.clockHz = 72000000u;
    QVERIFY(p.evaluate(oc).error.contains(QStringLiteral("[MCU-E005]")));
    Domain::DeviceDescriptor other = dev;
    other.name = QStringLiteral("CW32L010C8");
    other.compileHeader = QStringLiteral("Device/Include/cw32l010.h");
    QVERIFY(!p.evaluate(other).matches);
    const QStringList g = p.gpioInitLines(QStringLiteral("B"), QStringLiteral("LED_PORT"), 8, 0x2u);
    const QString gs = g.join(QLatin1Char('\n'));
    QVERIFY(gs.contains(QStringLiteral("CW_SYSCTRL->AHBEN |= SYSCTRL_AHBEN_GPIOB_Msk;")));
    QVERIFY(gs.contains(QStringLiteral("LED_PORT->DIR &= ~(0x1u << 8);")));
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    QCOMPARE(plans.at(0).name, QStringLiteral("UART1"));
    QCOMPARE(plans.at(0).txPin, 8); QCOMPARE(plans.at(0).rxPin, 9); QCOMPARE(plans.at(0).af, 2u);
    QCOMPARE(plans.at(1).name, QStringLiteral("UART2"));
    QCOMPARE(plans.at(1).txPin, 2); QCOMPARE(plans.at(1).rxPin, 3);
    const Domain::UartCode uc = p.uartCode(plans.at(0));
    const QString b = uc.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b.contains(QStringLiteral("CW_SYSCTRL->APBEN2 |= SYSCTRL_APBEN2_UART1_Msk;")));
    QVERIFY(b.contains(QStringLiteral("CW_GPIOA->AFRH = (CW_GPIOA->AFRH & ~(0xFu << 0)) | (0x2u << 0);")));
    QVERIFY(b.contains(QStringLiteral("CW_GPIOA->AFRH = (CW_GPIOA->AFRH & ~(0xFu << 4)) | (0x2u << 4);")));
    QVERIFY(b.contains(QStringLiteral("uint32_t pclk = SystemCoreClock >> ((CW_SYSCTRL->CR0 >> 3) & 0x3u);")));
    QVERIFY(b.contains(QStringLiteral("CW_UART1->BRRI = (uint16_t)(brr >> 4);")));
    QVERIFY(b.contains(QStringLiteral("CW_UART1->CR1 = UARTx_CR1_TXEN_Msk | UARTx_CR1_RXEN_Msk;")));
    QVERIFY(uc.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("CW_UART1->TDR = (uint8_t)ptr[i];")));
    const QString c = p.systemClockSource(QStringLiteral("cw32f030.h"), 8000000u, QStringLiteral("CW32F030C8"));
    QVERIFY(c.contains(QStringLiteral("#include \"cw32f030.h\"")));
    QVERIFY(c.contains(QStringLiteral("CW_FLASH->CR2 = 0x5A5A0000u | 0x19u;")));
    QVERIFY(c.contains(QStringLiteral("CW_SYSCTRL->CR0 = 0x5A5A0000u | 0x2u;")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 64000000u;")));
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed")));
    QCOMPARE(c.count(QStringLiteral("0x20000u")), 2);
    QVERIFY(!c.contains(QStringLiteral("SYSCTRL_CR1_HSEEN_Msk")));
    const QString h = p.systemHeaderSource(QStringLiteral("cw32f030.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("#define GPIOA CW_GPIOA")));
    QVERIFY(h.contains(QStringLiteral("#define UART1 CW_UART1")));
}

void TestCoreProfile::cm4n32g430IdentityClock128M()
{
    const Domain::CM4N32g430Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm4-n32g430"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm4.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_n32g430.h"));
    QCOMPARE(p.maxClockHz(), 128000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCD"));
    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m4"));
    QCOMPARE(proc.fpu, QStringLiteral("fpv4-sp-d16"));
    QCOMPARE(proc.floatAbi, QStringLiteral("hard"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v7e-m+fp/hard"));
    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("N32G430C8L7");
    dev.packName = QStringLiteral("NSING.N32G430_DFP");
    dev.compileHeader = QStringLiteral("Device/Include/n32g430.h");
    dev.clockHz = 128000000u;
    QVERIFY(p.evaluate(dev).matches && p.evaluate(dev).error.isEmpty());
    Domain::DeviceDescriptor oc = dev;
    oc.clockHz = 144000000u;
    QVERIFY(p.evaluate(oc).error.contains(QStringLiteral("[MCU-E005]")));
    Domain::DeviceDescriptor other = dev;
    other.name = QStringLiteral("N32G030C8L7");
    other.compileHeader = QStringLiteral("Device/Include/n32g030.h");
    QVERIFY(!p.evaluate(other).matches);
    const QStringList g = p.gpioInitLines(QStringLiteral("C"), QStringLiteral("LED_PORT"), 13, 0x2u);
    const QString gs = g.join(QLatin1Char('\n'));
    QVERIFY(gs.contains(QStringLiteral("RCC->AHBPCLKEN |= RCC_AHBPCLKEN_IOPCEN;")));
    QVERIFY(gs.contains(QStringLiteral("LED_PORT->PMODE = (LED_PORT->PMODE & ~(0x3u << 26)) | (0x1u << 26);")));
    QVERIFY(gs.contains(QStringLiteral("LED_PORT->POTYPE &= ~(0x1u << 13);")));
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QCOMPARE(plans.at(0).txPin, 9); QCOMPARE(plans.at(0).rxPin, 10); QCOMPARE(plans.at(0).af, 5u);
    QCOMPARE(plans.at(1).name, QStringLiteral("USART2"));
    QCOMPARE(plans.at(1).txPin, 2); QCOMPARE(plans.at(1).rxPin, 3); QCOMPARE(plans.at(1).af, 5u);
    const Domain::UartCode uc1 = p.uartCode(plans.at(0));
    const QString b1 = uc1.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("RCC->APB2PCLKEN |= RCC_APB2PCLKEN_USART1EN;")));
    QVERIFY(b1.contains(QStringLiteral("RCC->AHBPCLKEN |= RCC_AHBPCLKEN_IOPAEN;")));
    QVERIFY(b1.contains(QStringLiteral("GPIOA->AFH = (GPIOA->AFH & ~(0xFu << 4)) | (0x5u << 4);")));
    QVERIFY(b1.contains(QStringLiteral("GPIOA->AFH = (GPIOA->AFH & ~(0xFu << 8)) | (0x5u << 8);")));
    QVERIFY(b1.contains(QStringLiteral("const uint32_t pres = (RCC->CFG >> 11) & 0x7u;")));
    QVERIFY(b1.contains(QStringLiteral("USART1->BRCF = (uint16_t)((pclk + baud / 2u) / baud);")));
    QVERIFY(b1.contains(QStringLiteral("USART1->CTRL1 = (uint16_t)(USART_CTRL1_UEN | USART_CTRL1_TXEN | USART_CTRL1_RXEN);")));
    QVERIFY(uc1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->DAT = (uint8_t)ptr[i];")));
    const Domain::UartCode uc2 = p.uartCode(plans.at(1));
    QVERIFY(uc2.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("RCC->APB1PCLKEN |= RCC_APB1PCLKEN_USART2EN;")));
    QVERIFY(uc2.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("const uint32_t pres = (RCC->CFG >> 8) & 0x7u;")));
    const QString c = p.systemClockSource(QStringLiteral("n32g430.h"), 8000000u, QStringLiteral("N32G430C8L7"));
    QVERIFY(c.contains(QStringLiteral("#include \"n32g430.h\"")));
    QVERIFY(c.contains(QStringLiteral("RCC->PLLHSIPRE |= RCC_PLLHSIPRE_PLLHSIPRE;")));
    QVERIFY(c.contains(QStringLiteral("RCC_CFG_PLLMULFCT32")));
    QVERIFY(c.contains(QStringLiteral("FLASH_AC_LATENCY_3 | FLASH_AC_ICAHEN")));
    QVERIFY(c.contains(QStringLiteral("RCC_CFG_APB2PRES_DIV2 | RCC_CFG_APB1PRES_DIV4")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 128000000u;")));
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed")));
    QCOMPARE(c.count(QStringLiteral("0x20000u")), 3);
    QVERIFY(!c.contains(QStringLiteral("RCC_CTRL_HSEEN")));
    const QString h = p.systemHeaderSource(QStringLiteral("n32g430.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("#define ODR POD")));
}

void TestCoreProfile::cm0f0IdentityAndCore()
{
    const Domain::CM0F0Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm0-f0"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm0.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_stm32f0xx.h"));
    QCOMPARE(p.maxClockHz(), 48000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDEF"));   // 设备头实盘：GPIOA..F

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m0"));
    QVERIFY(proc.fpu.isEmpty());                                // M0 无 FPU
    QCOMPARE(proc.floatAbi, QStringLiteral("soft"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v6-m/nofp"));   // 离线真编译验证的 multilib
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm0f0EvaluateGate()
{
    const Domain::CM0F0Profile p;
    const Domain::CoreSupport f0 = p.evaluate(makeF0());
    QVERIFY(f0.matches);
    QVERIFY(f0.error.isEmpty());

    // 头不认识时 define 兜底（STM32F0 前缀：STM32F030x8/F051x8/F072xB 风格）
    Domain::DeviceDescriptor viaDefine = makeF0();
    viaDefine.compileHeader = QStringLiteral("Device/Include/other.h");
    QVERIFY(p.evaluate(viaDefine).matches);

    QVERIFY(!p.evaluate(makeF1()).matches);   // F1/F2/F4/F7/H7/Air001 都不属于 F0
    QVERIFY(!p.evaluate(makeF2()).matches);
    QVERIFY(!p.evaluate(makeF4()).matches);
    QVERIFY(!p.evaluate(makeF7()).matches);
    QVERIFY(!p.evaluate(makeH7()).matches);
    QVERIFY(!p.evaluate(makeAir001()).matches);

    Domain::DeviceDescriptor overclocked = makeF0();
    overclocked.clockHz = 96000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);                       // 系列相符……
    QVERIFY(!oc.error.isEmpty());              // ……但超 48 MHz 不可生成

    Domain::DeviceDescriptor noClock = makeF0();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm0f0GpioInitLines()
{
    const Domain::CM0F0Profile p;
    // GPIO 位域与 F4 同代（MODER/OTYPER），端口时钟在 AHBENR（非 Air001 的 IOPENR）
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 5, 0x2u);
    QCOMPARE(lines.size(), 4);
    QVERIFY(lines.at(0).contains(QStringLiteral("RCC->AHBENR |= RCC_AHBENR_GPIOAEN;")));
    QVERIFY(lines.at(2).contains(
        QStringLiteral("LED_PORT->MODER = (LED_PORT->MODER & ~(0x3u << 10)) | (0x1 << 10);")));
    QVERIFY(lines.at(3).contains(QStringLiteral("LED_PORT->OTYPER &= ~(0x1u << 5);")));

    const QStringList other = p.gpioInitLines(QStringLiteral("F"), QStringLiteral("GPIOF"), 0, 0x2u);
    QVERIFY(other.at(0).contains(QStringLiteral("RCC_AHBENR_GPIOFEN")));
}

void TestCoreProfile::cm0f0UartPlansAndCode()
{
    const Domain::CM0F0Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    // 官方 PeripheralPins.c（F030R8T）实盘：USART1 TX=PA9/RX=PA10 AF1；USART2 TX=PA2/RX=PA3 AF1
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QCOMPARE(plans.at(0).txPin, 9);
    QCOMPARE(plans.at(0).rxPin, 10);
    QCOMPARE(plans.at(0).af, 1u);
    QVERIFY(!plans.at(0).onApb1);              // USART1 挂 APB2
    QCOMPARE(plans.at(1).name, QStringLiteral("USART2"));
    QCOMPARE(plans.at(1).txPin, 2);
    QCOMPARE(plans.at(1).rxPin, 3);
    QCOMPARE(plans.at(1).af, 1u);
    QVERIFY(plans.at(1).onApb1);               // USART2 挂 APB1

    // USART1 时钟在 APB2ENR、USART2 在 APB1ENR（经典分工），端口时钟在 AHBENR
    const Domain::UartCode u1 = p.uartCode(plans.at(0));
    const QString b1 = u1.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("RCC->AHBENR |= RCC_AHBENR_GPIOAEN;")));
    QVERIFY(b1.contains(QStringLiteral("RCC->APB2ENR |= RCC_APB2ENR_USART1EN;")));
    QVERIFY(b1.contains(QStringLiteral("GPIOA->MODER = (GPIOA->MODER & ~(0x3u << 18)) | (0x2 << 18);")));
    QVERIFY(b1.contains(QStringLiteral("GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(0xFu << 4)) | (0x1 << 4);")));
    // F0 新式 USART（与 F7 同代）：写循环 ISR/TDR，不是 Air001/F1 的 SR/DR
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->ISR & USART_ISR_TXE")));
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->TDR = (uint8_t)ptr[i];")));

    // F0 只有一个 APB 分频 PPRE（位 8..10）——两个方案同款读法
    QVERIFY(b1.contains(QStringLiteral("const uint32_t ppre = (RCC->CFGR >> 8) & 0x7u;")));
    QVERIFY(b1.contains(QStringLiteral("USART1->BRR = (pclk + baud / 2u) / baud;")));
    const Domain::UartCode u2 = p.uartCode(plans.at(1));
    const QString b2 = u2.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b2.contains(QStringLiteral("RCC->APB1ENR |= RCC_APB1ENR_USART2EN;")));
    QVERIFY(b2.contains(QStringLiteral("GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(0xFu << 8)) | (0x1 << 8);")));
    QVERIFY(b2.contains(QStringLiteral("USART2->BRR = (pclk + baud / 2u) / baud;")));
    // TDR 写法在 writeBody（发送循环），不在 baudBody
    QVERIFY(u2.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART2->TDR = (uint8_t)ptr[i];")));
}

void TestCoreProfile::cm0f0ClockPll48M()
{
    const Domain::CM0F0Profile p;
    // REG 固定档：HSI 8 MHz ÷2 ×12 = 48 MHz（CFGR 老结构 PLLSRC=0 + PLLMUL12）
    const QString c = p.systemClockSource(QStringLiteral("stm32f0xx.h"), 8000000u, QString());
    QVERIFY(c.contains(QStringLiteral("#include \"stm32f0xx.h\"")));
    QVERIFY(c.contains(QStringLiteral("uint32_t SystemCoreClock = 8000000u;")));
    QVERIFY(c.contains(QStringLiteral("FLASH->ACR = FLASH_ACR_PRFTBE | FLASH_ACR_LATENCY;")));
    QVERIFY(c.contains(QStringLiteral("RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_PLLSRC | RCC_CFGR_PLLMUL)) | RCC_CFGR_PLLMUL12;")));
    QVERIFY(c.contains(QStringLiteral("RCC->CR |= RCC_CR_PLLON;")));
    QVERIFY(c.contains(QStringLiteral("RCC_CFGR_SW_PLL")));
    QVERIFY(c.contains(QStringLiteral("RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 48000000u;")));
    QCOMPARE(c.count(QStringLiteral("0x20000u")), 2);   // PLLRDY 等待 + SWS 切换两处限时（M56 结构）
    // 不碰 HSE——F0 REG 固定档从 HSI/2 起步
    QVERIFY(!c.contains(QStringLiteral("RCC_CR_HSEON")));
    // Cortex-M0 没有 VTOR——不能写 SCB->VTOR（Air001 的 M0+ 设备头带 __VTOR_PRESENT=1 才写）
    QVERIFY(!c.contains(QStringLiteral("SCB->VTOR")));
    // M48：F0 的冻结成员是 APB1FZ、位宏带下划线 APB1_FZ_*，CR 有 DBG_STANDBY
    QVERIFY(c.contains(QStringLiteral("DBGMCU->APB1FZ |= DBGMCU_APB1_FZ_DBG_WWDG_STOP | DBGMCU_APB1_FZ_DBG_IWDG_STOP;")));
    QVERIFY(c.contains(QStringLiteral("DBGMCU->CR |= DBGMCU_CR_DBG_STOP | DBGMCU_CR_DBG_STANDBY;")));
}

void TestCoreProfile::cm0f0SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM0F0Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("stm32f0xx.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("SYSTEM_STM32F0XX_H")));
}

void TestCoreProfile::cm0g0IdentityAndCore()
{
    const Domain::CM0G0Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm0-g0"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm0plus.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_stm32g0xx.h"));
    QCOMPARE(p.maxClockHz(), 64000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDF"));   // 设备头实盘：无 GPIOE

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m0plus"));
    QVERIFY(proc.fpu.isEmpty());                                // M0+ 无 FPU
    QCOMPARE(proc.floatAbi, QStringLiteral("soft"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v6-m/nofp"));   // 离线真编译验证的 multilib
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm0g0EvaluateGate()
{
    const Domain::CM0G0Profile p;
    const Domain::CoreSupport g0 = p.evaluate(makeG0());
    QVERIFY(g0.matches);
    QVERIFY(g0.error.isEmpty());

    // 头不认识时 define 兜底（STM32G0 前缀：STM32G071xx/G070xx/G031xx 风格）
    Domain::DeviceDescriptor viaDefine = makeG0();
    viaDefine.compileHeader = QStringLiteral("Device/Include/other.h");
    QVERIFY(p.evaluate(viaDefine).matches);

    QVERIFY(!p.evaluate(makeF1()).matches);   // F1/F2/F4/F7/H7/F0/Air001 都不属于 G0
    QVERIFY(!p.evaluate(makeF2()).matches);
    QVERIFY(!p.evaluate(makeF4()).matches);
    QVERIFY(!p.evaluate(makeF7()).matches);
    QVERIFY(!p.evaluate(makeH7()).matches);
    QVERIFY(!p.evaluate(makeF0()).matches);
    QVERIFY(!p.evaluate(makeAir001()).matches);

    Domain::DeviceDescriptor overclocked = makeG0();
    overclocked.clockHz = 128000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);                       // 系列相符……
    QVERIFY(!oc.error.isEmpty());              // ……但超 64 MHz 不可生成

    Domain::DeviceDescriptor noClock = makeG0();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm0g0GpioInitLines()
{
    const Domain::CM0G0Profile p;
    // GPIO 位域与 F0/F4 同代（MODER/OTYPER），端口时钟在 IOPENR（Air001 同款）
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 5, 0x2u);
    QCOMPARE(lines.size(), 4);
    QVERIFY(lines.at(0).contains(QStringLiteral("RCC->IOPENR |= RCC_IOPENR_GPIOAEN;")));
    QVERIFY(lines.at(2).contains(
        QStringLiteral("LED_PORT->MODER = (LED_PORT->MODER & ~(0x3u << 10)) | (0x1 << 10);")));
    QVERIFY(lines.at(3).contains(QStringLiteral("LED_PORT->OTYPER &= ~(0x1u << 5);")));

    const QStringList other = p.gpioInitLines(QStringLiteral("F"), QStringLiteral("GPIOF"), 0, 0x2u);
    QVERIFY(other.at(0).contains(QStringLiteral("RCC_IOPENR_GPIOFEN")));
}

void TestCoreProfile::cm0g0UartPlansAndCode()
{
    const Domain::CM0G0Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    // 官方 PeripheralPins.c（G0 系列 variants）实盘：USART1 TX=PA9/RX=PA10 AF1；
    // USART2 TX=PA2/RX=PA3 AF1。外设时钟是 G0 特有命名 APBENR2/APBENR1。
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QCOMPARE(plans.at(0).txPin, 9);
    QCOMPARE(plans.at(0).rxPin, 10);
    QCOMPARE(plans.at(0).af, 1u);
    QVERIFY(!plans.at(0).onApb1);              // USART1 挂 APB2 总线（语义位）
    QCOMPARE(plans.at(1).name, QStringLiteral("USART2"));
    QCOMPARE(plans.at(1).txPin, 2);
    QCOMPARE(plans.at(1).rxPin, 3);
    QCOMPARE(plans.at(1).af, 1u);
    QVERIFY(plans.at(1).onApb1);               // USART2 挂 APB1 总线（语义位）

    // USART1 时钟在 APBENR2、USART2 在 APBENR1（G0 改名），端口时钟在 IOPENR
    const Domain::UartCode u1 = p.uartCode(plans.at(0));
    const QString b1 = u1.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("RCC->IOPENR |= RCC_IOPENR_GPIOAEN;")));
    QVERIFY(b1.contains(QStringLiteral("RCC->APBENR2 |= RCC_APBENR2_USART1EN;")));
    QVERIFY(b1.contains(QStringLiteral("GPIOA->MODER = (GPIOA->MODER & ~(0x3u << 18)) | (0x2 << 18);")));
    QVERIFY(b1.contains(QStringLiteral("GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(0xFu << 4)) | (0x1 << 4);")));
    // G0 无裸 TXE：发送轮询位叫 TXE_TXFNF（TXFIFO not empty 合并位），写 TDR
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->ISR & USART_ISR_TXE_TXFNF")));
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->TDR = (uint8_t)ptr[i];")));

    // G0 只有一个 APB 分频 PPRE（CFGR 位 12..14——与 F0 的位 8..10 位置不同）
    QVERIFY(b1.contains(QStringLiteral("const uint32_t ppre = (RCC->CFGR >> 12) & 0x7u;")));
    QVERIFY(b1.contains(QStringLiteral("USART1->BRR = (pclk + baud / 2u) / baud;")));
    const Domain::UartCode u2 = p.uartCode(plans.at(1));
    const QString b2 = u2.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b2.contains(QStringLiteral("RCC->APBENR1 |= RCC_APBENR1_USART2EN;")));
    QVERIFY(b2.contains(QStringLiteral("GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(0xFu << 8)) | (0x1 << 8);")));
    QVERIFY(u2.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART2->TDR = (uint8_t)ptr[i];")));
}

void TestCoreProfile::cm0g0ClockPll64M()
{
    const Domain::CM0G0Profile p;
    // REG 固定档：HSI 16 ÷1（M-1=0）×8（N 直接值）÷2（R-1=1）= 64 MHz（官方 UM 达标解）
    const QString c = p.systemClockSource(QStringLiteral("stm32g0xx.h"), 8000000u, QString());
    QVERIFY(c.contains(QStringLiteral("#include \"stm32g0xx.h\"")));
    QVERIFY(c.contains(QStringLiteral("uint32_t SystemCoreClock = 16000000u;")));
    QVERIFY(c.contains(QStringLiteral("FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_2;")));
    // PLL 编码三方向：M-1 / N 直接值（与 H7 相反）/ R-1
    QVERIFY(c.contains(QStringLiteral("(0u << RCC_PLLCFGR_PLLM_Pos)   /* M=1 → 写 M-1=0 */")));
    QVERIFY(c.contains(QStringLiteral("(8u << RCC_PLLCFGR_PLLN_Pos)   /* N=8 → 写直接值 */")));
    QVERIFY(c.contains(QStringLiteral("RCC_PLLCFGR_PLLREN")));
    QVERIFY(c.contains(QStringLiteral("(1u << RCC_PLLCFGR_PLLR_Pos);  /* R=2 → 写 R-1=1 */")));
    QVERIFY(c.contains(QStringLiteral("RCC->CR |= RCC_CR_PLLON;")));
    QVERIFY(c.contains(QStringLiteral("RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE_Msk | RCC_CFGR_PPRE_Msk | RCC_CFGR_SW_Msk))")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 64000000u;")));
    QCOMPARE(c.count(QStringLiteral("0x20000u")), 2);   // PLLRDY 等待 + SWS 切换两处限时（M56 结构）
    // 不碰 HSE、不碰 PWR（复位默认即 Range 1，RM0444 PWR_CR1=0x208 → VOS=01b）
    QVERIFY(!c.contains(QStringLiteral("RCC_CR_HSEON")));
    QVERIFY(!c.contains(QStringLiteral("PWR->")));
    // M0+ 有 VTOR（core_cm0plus.h 有该字段）——写 SCB->VTOR（F0 的 M0 不能写）
    QVERIFY(c.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")));
    // M48：G0 的调试外设叫 DBG（不叫 DBGMCU），成员 APBFZ1、位宏带下划线、CR 有 DBG_STANDBY
    QVERIFY(c.contains(QStringLiteral("DBG->APBFZ1 |= DBG_APB_FZ1_DBG_WWDG_STOP | DBG_APB_FZ1_DBG_IWDG_STOP;")));
    QVERIFY(c.contains(QStringLiteral("DBG->CR |= DBG_CR_DBG_STOP | DBG_CR_DBG_STANDBY;")));
}

void TestCoreProfile::cm0g0SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM0G0Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("stm32g0xx.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("SYSTEM_STM32G0XX_H")));
}

void TestCoreProfile::cm0c0IdentityAndCore()
{
    const Domain::CM0C0Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm0-c0"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm0plus.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_stm32c0xx.h"));
    QCOMPARE(p.maxClockHz(), 48000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDF"));   // 设备头实盘：无 GPIOE

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m0plus"));
    QVERIFY(proc.fpu.isEmpty());                                // M0+ 无 FPU
    QCOMPARE(proc.floatAbi, QStringLiteral("soft"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v6-m/nofp"));   // 离线真编译验证的 multilib
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm0c0EvaluateGate()
{
    const Domain::CM0C0Profile p;
    const Domain::CoreSupport c0 = p.evaluate(makeC0());
    QVERIFY(c0.matches);
    QVERIFY(c0.error.isEmpty());

    // 头不认识时 define 兜底（STM32C0 前缀：STM32C011xx/STM32C031xx 风格）
    Domain::DeviceDescriptor viaDefine = makeC0();
    viaDefine.compileHeader = QStringLiteral("Device/Include/other.h");
    QVERIFY(p.evaluate(viaDefine).matches);

    QVERIFY(!p.evaluate(makeF1()).matches);
    QVERIFY(!p.evaluate(makeF2()).matches);
    QVERIFY(!p.evaluate(makeF4()).matches);
    QVERIFY(!p.evaluate(makeF7()).matches);
    QVERIFY(!p.evaluate(makeH7()).matches);
    QVERIFY(!p.evaluate(makeF0()).matches);
    QVERIFY(!p.evaluate(makeG0()).matches);      // G0 不是 C0
    QVERIFY(!p.evaluate(makeAir001()).matches);

    Domain::DeviceDescriptor overclocked = makeC0();
    overclocked.clockHz = 72000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);                       // 系列相符……
    QVERIFY(!oc.error.isEmpty());              // ……但超 48 MHz 不可生成

    Domain::DeviceDescriptor noClock = makeC0();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm0c0GpioInitLines()
{
    const Domain::CM0C0Profile p;
    // GPIO 位域与 F0/F4/G0 同代（MODER/OTYPER），端口时钟在 IOPENR（同 G0/Air001）
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 5, 0x2u);
    QCOMPARE(lines.size(), 4);
    QVERIFY(lines.at(0).contains(QStringLiteral("RCC->IOPENR |= RCC_IOPENR_GPIOAEN;")));
    QVERIFY(lines.at(2).contains(
        QStringLiteral("LED_PORT->MODER = (LED_PORT->MODER & ~(0x3u << 10)) | (0x1 << 10);")));
    QVERIFY(lines.at(3).contains(QStringLiteral("LED_PORT->OTYPER &= ~(0x1u << 5);")));

    const QStringList other = p.gpioInitLines(QStringLiteral("F"), QStringLiteral("GPIOF"), 0, 0x2u);
    QVERIFY(other.at(0).contains(QStringLiteral("RCC_IOPENR_GPIOFEN")));
}

void TestCoreProfile::cm0c0UartPlansAndCode()
{
    const Domain::CM0C0Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    // ST 官方 STM32C0316-DK STCubeGenerated main.c 实盘：USART1 TX=PB6/RX=PB7 AF0
    // （不是 G0/F0 的 PA9/PA10 AF1！）；USART2 TX=PA2/RX=PA3 AF1。
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QCOMPARE(plans.at(0).port, QStringLiteral("GPIOB"));
    QCOMPARE(plans.at(0).txPin, 6);
    QCOMPARE(plans.at(0).rxPin, 7);
    QCOMPARE(plans.at(0).af, 0u);               // AF0 合法（G0 兜底会误改成 AF1）
    QVERIFY(!plans.at(0).onApb1);
    QCOMPARE(plans.at(1).name, QStringLiteral("USART2"));
    QCOMPARE(plans.at(1).txPin, 2);
    QCOMPARE(plans.at(1).rxPin, 3);
    QCOMPARE(plans.at(1).af, 1u);
    QVERIFY(plans.at(1).onApb1);

    // USART1 时钟在 APBENR2、USART2 在 APBENR1（同 G0），端口时钟 IOPENR
    const Domain::UartCode u1 = p.uartCode(plans.at(0));
    const QString b1 = u1.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("RCC->IOPENR |= RCC_IOPENR_GPIOBEN;")));
    QVERIFY(b1.contains(QStringLiteral("RCC->APBENR2 |= RCC_APBENR2_USART1EN;")));
    QVERIFY(b1.contains(QStringLiteral("GPIOB->MODER = (GPIOB->MODER & ~(0x3u << 12)) | (0x2 << 12);")));
    // AF0 必须原样输出（不能像 G0 那样兜底成 AF1）：PB6→AFR[0] shift 24、PB7→shift 28
    QVERIFY(b1.contains(QStringLiteral("GPIOB->AFR[0] = (GPIOB->AFR[0] & ~(0xFu << 24)) | (0x0 << 24);")));
    QVERIFY(b1.contains(QStringLiteral("GPIOB->AFR[0] = (GPIOB->AFR[0] & ~(0xFu << 28)) | (0x0 << 28);")));
    // C0 无裸 TXE：轮询 TXE_TXFNF，写 TDR（同 G0）
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->ISR & USART_ISR_TXE_TXFNF")));
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->TDR = (uint8_t)ptr[i];")));

    // C0 只有一个 APB 分频 PPRE（CFGR 位 12..14）
    QVERIFY(b1.contains(QStringLiteral("const uint32_t ppre = (RCC->CFGR >> 12) & 0x7u;")));
    QVERIFY(b1.contains(QStringLiteral("USART1->BRR = (pclk + baud / 2u) / baud;")));
    const Domain::UartCode u2 = p.uartCode(plans.at(1));
    const QString b2 = u2.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b2.contains(QStringLiteral("RCC->APBENR1 |= RCC_APBENR1_USART2EN;")));
    QVERIFY(b2.contains(QStringLiteral("GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(0xFu << 8)) | (0x1 << 8);")));
    QVERIFY(u2.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART2->TDR = (uint8_t)ptr[i];")));
}

void TestCoreProfile::cm0c0ClockHsi48M()
{
    const Domain::CM0C0Profile p;
    // REG 固定档：HSI 48 MHz 直达（无 PLL！清 SYSDIV÷1 + HSIDIV÷1）
    const QString c = p.systemClockSource(QStringLiteral("stm32c0xx.h"), 8000000u, QString());
    QVERIFY(c.contains(QStringLiteral("#include \"stm32c0xx.h\"")));
    QVERIFY(c.contains(QStringLiteral("uint32_t SystemCoreClock = 48000000u;")));
    // C0 无 PLL：无任何 PLLCFGR/PLLON，清 CR 两级分频 SYSDIV@2 + HSIDIV@11
    QVERIFY(!c.contains(QStringLiteral("PLLCFGR")));
    QVERIFY(!c.contains(QStringLiteral("RCC_CR_PLLON")));
    QVERIFY(c.contains(QStringLiteral("RCC->CR &= ~(RCC_CR_SYSDIV_Msk | RCC_CR_HSIDIV_Msk);")));
    // 48 MHz = FLASH_LATENCY_1 = FLASH_ACR_LATENCY_0（不是 G0 的 LATENCY_2）
    QVERIFY(c.contains(QStringLiteral("FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_0;")));
    QVERIFY(c.contains(QStringLiteral("RCC->CR |= RCC_CR_HSION;")));
    // SYSCLK 4 值编码 HSI=0（无 PLLRCLK=2），SW 写 0
    QVERIFY(c.contains(QStringLiteral("| 0u;                          /* SW = HSI      */")));
    QVERIFY(c.contains(QStringLiteral("RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE_Msk | RCC_CFGR_PPRE_Msk | RCC_CFGR_SW_Msk))")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 48000000u;")));
    // 不碰 HSE、不碰 PWR（C0 无 PLL 无电压档配置）
    QVERIFY(!c.contains(QStringLiteral("RCC_CR_HSEON")));
    QVERIFY(!c.contains(QStringLiteral("PWR->")));
    // M0+ 有 VTOR——写 SCB->VTOR（F0 的 M0 不能写）
    QVERIFY(c.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")));
    // M48：调试外设叫 DBG（同 G0），成员 APBFZ1、CR 有 DBG_STANDBY
    QVERIFY(c.contains(QStringLiteral("DBG->APBFZ1 |= DBG_APB_FZ1_DBG_WWDG_STOP | DBG_APB_FZ1_DBG_IWDG_STOP;")));
    QVERIFY(c.contains(QStringLiteral("DBG->CR |= DBG_CR_DBG_STOP | DBG_CR_DBG_STANDBY;")));
}

void TestCoreProfile::cm0c0SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM0C0Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("stm32c0xx.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("SYSTEM_STM32C0XX_H")));
}

void TestCoreProfile::cm0l0IdentityAndCore()
{
    const Domain::CM0L0Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm0-l0"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm0plus.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_stm32l0xx.h"));
    QCOMPARE(p.maxClockHz(), 32000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDEFGH"));   // 设备头定义端口 A~H 全集

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m0plus"));
    QVERIFY(proc.fpu.isEmpty());                                // M0+ 无 FPU
    QCOMPARE(proc.floatAbi, QStringLiteral("soft"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v6-m/nofp"));
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm0l0EvaluateGate()
{
    const Domain::CM0L0Profile p;
    const Domain::CoreSupport l0 = p.evaluate(makeL0());
    QVERIFY(l0.matches);
    QVERIFY(l0.error.isEmpty());

    // define 兜底（STM32L0 前缀：STM32L072xx/STM32L083xx 风格）
    Domain::DeviceDescriptor viaDefine = makeL0();
    viaDefine.compileHeader = QStringLiteral("Device/Include/other.h");
    QVERIFY(p.evaluate(viaDefine).matches);

    QVERIFY(!p.evaluate(makeF1()).matches);
    QVERIFY(!p.evaluate(makeF2()).matches);
    QVERIFY(!p.evaluate(makeF4()).matches);
    QVERIFY(!p.evaluate(makeF7()).matches);
    QVERIFY(!p.evaluate(makeH7()).matches);
    QVERIFY(!p.evaluate(makeF0()).matches);
    QVERIFY(!p.evaluate(makeG0()).matches);
    QVERIFY(!p.evaluate(makeC0()).matches);      // C0 不是 L0
    QVERIFY(!p.evaluate(makeAir001()).matches);

    Domain::DeviceDescriptor overclocked = makeL0();
    overclocked.clockHz = 48000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);
    QVERIFY(!oc.error.isEmpty());              // 超 32 MHz 不可生成

    Domain::DeviceDescriptor noClock = makeL0();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm0l0GpioInitLines()
{
    const Domain::CM0L0Profile p;
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 5, 0x2u);
    QCOMPARE(lines.size(), 4);
    QVERIFY(lines.at(0).contains(QStringLiteral("RCC->IOPENR |= RCC_IOPENR_GPIOAEN;")));
    QVERIFY(lines.at(2).contains(
        QStringLiteral("LED_PORT->MODER = (LED_PORT->MODER & ~(0x3u << 10)) | (0x1 << 10);")));
    QVERIFY(lines.at(3).contains(QStringLiteral("LED_PORT->OTYPER &= ~(0x1u << 5);")));

    const QStringList other = p.gpioInitLines(QStringLiteral("F"), QStringLiteral("GPIOF"), 0, 0x2u);
    QVERIFY(other.at(0).contains(QStringLiteral("RCC_IOPENR_GPIOFEN")));
}

void TestCoreProfile::cm0l0UartPlansAndCode()
{
    const Domain::CM0L0Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    // 官方 HAL AF 表（L072 段）：USART1=PA9/PA10 AF4、USART2=PA2/PA3 AF4
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QCOMPARE(plans.at(0).port, QStringLiteral("GPIOA"));
    QCOMPARE(plans.at(0).txPin, 9);
    QCOMPARE(plans.at(0).rxPin, 10);
    QCOMPARE(plans.at(0).af, 4u);
    QVERIFY(!plans.at(0).onApb1);               // USART1 挂 APB2
    QCOMPARE(plans.at(1).name, QStringLiteral("USART2"));
    QCOMPARE(plans.at(1).txPin, 2);
    QCOMPARE(plans.at(1).rxPin, 3);
    QCOMPARE(plans.at(1).af, 4u);
    QVERIFY(plans.at(1).onApb1);                // USART2 挂 APB1

    // 外设时钟 APB2ENR/APB1ENR（不是 G0/C0 的 APBENR2/APBENR1）
    const Domain::UartCode u1 = p.uartCode(plans.at(0));
    const QString b1 = u1.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("RCC->IOPENR |= RCC_IOPENR_GPIOAEN;")));
    QVERIFY(b1.contains(QStringLiteral("RCC->APB2ENR |= RCC_APB2ENR_USART1EN;")));
    // PA9→AFR[0] shift 36→AFR[1]? pin9>7 → AFR[1] shift (9-8)*4=4；PA10→AFR[1] shift 8
    QVERIFY(b1.contains(QStringLiteral("GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(0xFu << 4)) | (0x4 << 4);")));
    // L0 裸 TXE@7（不是 G0/C0 的 TXE_TXFNF）
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->ISR & USART_ISR_TXE")));
    QVERIFY(!u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("TXE_TXFNF")));
    // 双 APB：USART1 读 PPRE2@11、USART2 读 PPRE1@8
    QVERIFY(b1.contains(QStringLiteral("const uint32_t ppre = (RCC->CFGR >> 11) & 0x7u;")));
    QVERIFY(b1.contains(QStringLiteral("USART1->BRR = (pclk + baud / 2u) / baud;")));
    const Domain::UartCode u2 = p.uartCode(plans.at(1));
    const QString b2 = u2.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b2.contains(QStringLiteral("RCC->APB1ENR |= RCC_APB1ENR_USART2EN;")));
    QVERIFY(b2.contains(QStringLiteral("const uint32_t ppre = (RCC->CFGR >> 8) & 0x7u;")));
    QVERIFY(b2.contains(QStringLiteral("GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(0xFu << 8)) | (0x4 << 8);")));
}

void TestCoreProfile::cm0l0ClockPll32M()
{
    const Domain::CM0L0Profile p;
    // REG 固定档：HSI16 ÷PLLDIV2 ×PLLMUL4 = 32 MHz（复位默认 MSI 2 MHz）
    const QString c = p.systemClockSource(QStringLiteral("stm32l0xx.h"), 8000000u, QString());
    QVERIFY(c.contains(QStringLiteral("#include \"stm32l0xx.h\"")));
    QVERIFY(c.contains(QStringLiteral("uint32_t SystemCoreClock = 2097152u;")));   // 复位默认 MSI
    // PLLMUL 写 1=×4（查表 index）、PLLDIV 写 1=÷2（写值+1）
    QVERIFY(c.contains(QStringLiteral("(1u << RCC_CFGR_PLLMUL_Pos)")));
    QVERIFY(c.contains(QStringLiteral("(1u << RCC_CFGR_PLLDIV_Pos)")));
    QVERIFY(c.contains(QStringLiteral("RCC->CR |= RCC_CR_PLLON;")));
    QVERIFY(c.contains(QStringLiteral("RCC->CR &= ~RCC_CR_HSIDIVEN;")));
    // FLASH LATENCY 单 bit（1=1WS，不是 G0 的 LATENCY_2 / C0 的 LATENCY_0）
    QVERIFY(c.contains(QStringLiteral("FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY;")));
    // 双 APB：PPRE1@8/PPRE2@11（不是 G0/C0 单 PPRE@12）
    QVERIFY(c.contains(QStringLiteral("RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2")));
    // SYSCLK = PLL(3)
    QVERIFY(c.contains(QStringLiteral("| (3u << RCC_CFGR_SW_Pos);")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 32000000u;")));
    // 不碰 HSE（固定档走内部 HSI）
    QVERIFY(!c.contains(QStringLiteral("RCC_CR_HSEON")));
    // M0+ 有 VTOR
    QVERIFY(c.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")));
    // M48：调试外设叫 DBGMCU（不是 G0/C0 的 DBG）
    QVERIFY(c.contains(QStringLiteral("DBGMCU->APB1FZ |= DBGMCU_APB1_FZ_DBG_WWDG_STOP")));
    QVERIFY(c.contains(QStringLiteral("DBGMCU->CR |= DBGMCU_CR_DBG_STOP;")));
}

void TestCoreProfile::cm0l0SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM0L0Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("stm32l0xx.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("SYSTEM_STM32L0XX_H")));
}

void TestCoreProfile::cm23gd32e23IdentityAndCore()
{
    const Domain::CM23Gd32e23Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm23-gd32e23"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm23.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_gd32e23x.h"));
    QCOMPARE(p.maxClockHz(), 72000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCF"));   // RCU_AHBEN 位宏实盘：A/B/C/F

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m23"));
    QVERIFY(proc.fpu.isEmpty());                                // M23 无 FPU（pdsc Dfpu=0）
    QCOMPARE(proc.floatAbi, QStringLiteral("soft"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v8-m.base/nofp"));  // 离线真编译验证的 multilib
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm23gd32e23EvaluateGate()
{
    const Domain::CM23Gd32e23Profile p;
    const Domain::CoreSupport gd = p.evaluate(makeGd32E23());
    QVERIFY(gd.matches);
    QVERIFY(gd.error.isEmpty());

    // 头不认识时 define 兜底（GD32E23 前缀：GD32E23x——E230/231/235 共用）
    Domain::DeviceDescriptor viaDefine = makeGd32E23();
    viaDefine.compileHeader = QStringLiteral("Device/Include/other.h");
    QVERIFY(p.evaluate(viaDefine).matches);

    QVERIFY(!p.evaluate(makeF1()).matches);   // F1/F2/F4/F7/H7/F0/G0/Air001 都不属于 GD32E23x
    QVERIFY(!p.evaluate(makeF2()).matches);
    QVERIFY(!p.evaluate(makeF4()).matches);
    QVERIFY(!p.evaluate(makeF7()).matches);
    QVERIFY(!p.evaluate(makeH7()).matches);
    QVERIFY(!p.evaluate(makeF0()).matches);
    QVERIFY(!p.evaluate(makeG0()).matches);
    QVERIFY(!p.evaluate(makeC0()).matches);
    QVERIFY(!p.evaluate(makeAir001()).matches);

    Domain::DeviceDescriptor overclocked = makeGd32E23();
    overclocked.clockHz = 108000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);                       // 系列相符……
    QVERIFY(!oc.error.isEmpty());              // ……但超 72 MHz 不可生成

    Domain::DeviceDescriptor noClock = makeGd32E23();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm23gd32e23GpioInitLines()
{
    const Domain::CM23Gd32e23Profile p;
    // GD 宏式（非 ST 结构体式）：端口时钟 RCU_AHBEN（位宏 PAEN）、模式 2bit/pin 在
    // GPIO_CTL、上下拉 GPIO_PUD、推挽 GPIO_OMODE——不能复用 cm4_f4_pins.h
    const QStringList lines = p.gpioInitLines(QStringLiteral("C"), QStringLiteral("LED_PORT"), 13, 0x2u);
    QCOMPARE(lines.size(), 5);
    QVERIFY(lines.at(0).contains(QStringLiteral("RCU_AHBEN |= RCU_AHBEN_PCEN;")));
    QVERIFY(lines.at(2).contains(
        QStringLiteral("GPIO_CTL(LED_PORT) = (GPIO_CTL(LED_PORT) & ~(0x3u << 26)) | (0x1u << 26);")));
    QVERIFY(lines.at(3).contains(QStringLiteral("GPIO_PUD(LED_PORT) &= ~(0x3u << 26);")));
    QVERIFY(lines.at(4).contains(QStringLiteral("GPIO_OMODE(LED_PORT) &= ~(0x1u << 13);")));

    const QStringList other = p.gpioInitLines(QStringLiteral("F"), QStringLiteral("GPIOF"), 0, 0x2u);
    QVERIFY(other.at(0).contains(QStringLiteral("RCU_AHBEN_PFEN")));
}

void TestCoreProfile::cm23gd32e23UartPlansAndCode()
{
    const Domain::CM23Gd32e23Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    // GD32E230 datasheet AF 表实盘：USART0 TX=PA9/RX=PA10 AF1（默认）；
    // USART1 TX=PA2/RX=PA3 AF4（datasheet 括号 USART1_TX(4)——部分博客写 AF1 是错的）。
    QCOMPARE(plans.at(0).name, QStringLiteral("USART0"));
    QCOMPARE(plans.at(0).txPin, 9);
    QCOMPARE(plans.at(0).rxPin, 10);
    QCOMPARE(plans.at(0).af, 1u);
    QVERIFY(!plans.at(0).onApb1);              // USART0 挂 APB2 总线（语义位）
    QCOMPARE(plans.at(1).name, QStringLiteral("USART1"));
    QCOMPARE(plans.at(1).txPin, 2);
    QCOMPARE(plans.at(1).rxPin, 3);
    QCOMPARE(plans.at(1).af, 4u);              // datasheet 括号编号 AF4
    QVERIFY(plans.at(1).onApb1);               // USART1 挂 APB1 总线（语义位）

    // USART0 时钟在 RCU_APB2EN@14、USART1 在 RCU_APB1EN@17（GD 位宏名），
    // 端口时钟 RCU_AHBEN；寄存器访问是 GD 宏式（RCU_APB2EN |= ...，非 RCC-> 结构体）
    const Domain::UartCode u0 = p.uartCode(plans.at(0));
    const QString b0 = u0.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b0.contains(QStringLiteral("RCU_AHBEN |= RCU_AHBEN_PAEN;")));
    QVERIFY(b0.contains(QStringLiteral("RCU_APB2EN |= RCU_APB2EN_USART0EN;")));
    QVERIFY(b0.contains(QStringLiteral("GPIO_CTL(GPIOA) = (GPIO_CTL(GPIOA) & ~(0x3u << 18)) | (0x2u << 18);")));
    QVERIFY(b0.contains(QStringLiteral("GPIO_AFSEL1(GPIOA) = (GPIO_AFSEL1(GPIOA) & ~(0xFu << 4)) | (0x1u << 4);")));
    // USART 时钟源分频读 CFG0：APB2PSC@11（USART0）/ APB1PSC@8（USART1）
    QVERIFY(b0.contains(QStringLiteral("const uint32_t psc = (RCU_CFG0 >> 11) & 0x7u;")));
    // 16 过采样波特率公式（官方 usart_baudrate_set 实锤）
    QVERIFY(b0.contains(QStringLiteral("USART_BAUD(USART0) = (pclk + baud / 2u) / baud;")));
    // GD 位名 UEN/TEN/REN（非 ST 的 UE/TE/RE）
    QVERIFY(b0.contains(QStringLiteral("USART_CTL0(USART0) = USART_CTL0_UEN | USART_CTL0_TEN | USART_CTL0_REN;")));
    // 经典 SR 风格：轮询 USART_STAT_TBE@7，写 TDATA（非 F0/G0 的 ISR/TDR）
    QVERIFY(u0.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_STAT(USART0) & USART_STAT_TBE")));
    QVERIFY(u0.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_TDATA(USART0) = (uint8_t)ptr[i];")));

    const Domain::UartCode u1 = p.uartCode(plans.at(1));
    const QString b1 = u1.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("RCU_APB1EN |= RCU_APB1EN_USART1EN;")));
    QVERIFY(b1.contains(QStringLiteral("const uint32_t psc = (RCU_CFG0 >> 8) & 0x7u;")));
    // PA2/PA3 在 AFSEL0（pin<8），AF4
    QVERIFY(b1.contains(QStringLiteral("GPIO_AFSEL0(GPIOA) = (GPIO_AFSEL0(GPIOA) & ~(0xFu << 8)) | (0x4u << 8);")));
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_TDATA(USART1) = (uint8_t)ptr[i];")));
}

void TestCoreProfile::cm23gd32e23ClockPll72M()
{
    const Domain::CM23Gd32e23Profile p;
    // REG 固定档：HXTAL 8M ×9（PLLMF9 = 编码 7，倍频-2）= 72 MHz（官方序列同款解）
    const QString c = p.systemClockSource(QStringLiteral("gd32e23x.h"), 8000000u, QString());
    QVERIFY(c.contains(QStringLiteral("#include \"gd32e23x.h\"")));
    QVERIFY(c.contains(QStringLiteral("uint32_t SystemCoreClock = 8000000u;")));
    // FLASH 等待是 FMC_WS（非 ST 的 FLASH_ACR）：WSCNT=2 + PFEN 预取
    QVERIFY(c.contains(QStringLiteral("FMC_WS = (FMC_WS & (~FMC_WS_WSCNT)) | FMC_WS_PFEN | 0x2u;")));
    // PLL 配置：PLLMF 编码 = 倍频-2、PLLSEL 选 HXTAL、PLLDV 清零
    QVERIFY(c.contains(QStringLiteral("RCU_CFG0 |= RCU_PLLSRC_HXTAL | RCU_PLL_MUL9;")));
    QVERIFY(c.contains(QStringLiteral("RCU_CTL0 |= RCU_CTL0_PLLEN;")));
    // SYSCLK 3 值编码：SCS=2 切 PLL、等 SCSS=PLL(0x8)
    QVERIFY(c.contains(QStringLiteral("RCU_CKSYSSRC_PLL;")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 72000000u;")));
    QCOMPARE(c.count(QStringLiteral("0x20000u")), 3);   // HXTAL 稳定 + PLL 锁定 + SCSS 切换三处限时（M56 结构）
    // 官方 RCU_MODIFY_UP_2 展开：切 PLL 后 AHB 逐步 DIV2 → DIV1
    QVERIFY(c.contains(QStringLiteral("RCU_AHB_CKSYS_DIV2;")));
    QVERIFY(c.contains(QStringLiteral("RCU_AHB_CKSYS_DIV1;")));
    // 降级：HXTAL 没稳 / PLL 没锁 → 保持 IRC8M 8 MHz
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed = 1u;")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 8000000u;")));
    // M23 有 VTOR（core_cm23.h 有该字段）——写 SCB->VTOR
    QVERIFY(c.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")));
    // M48：GD 宏式 DBG_CTL0，位宏带下划线 _HOLD
    QVERIFY(c.contains(QStringLiteral("DBG_CTL0 |= DBG_CTL0_WWDGT_HOLD | DBG_CTL0_FWDGT_HOLD;")));
    // GD32E230 无 PWR 门槛操作（官方 72M 序列不碰 PMU）
    QVERIFY(!c.contains(QStringLiteral("PMU->")));
}

void TestCoreProfile::cm23gd32e23SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM23Gd32e23Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("gd32e23x.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("SYSTEM_GD32E23X_H")));
}

void TestCoreProfile::cm4gd32f4IdentityAndCore()
{
    const Domain::CM4Gd32f4Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm4-gd32f4"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm4.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_gd32f4xx.h"));
    QCOMPARE(p.maxClockHz(), 200000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDEFGHI"));   // RCU_AHB1EN 位宏 A~I

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m4"));
    QCOMPARE(proc.floatAbi, QStringLiteral("hard"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v7e-m+fp/hard"));  // 离线真编译 hard-float ELF
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm4gd32f4EvaluateGate()
{
    const Domain::CM4Gd32f4Profile p;
    const Domain::CoreSupport gd = p.evaluate(makeGd32F4());
    QVERIFY(gd.matches);
    QVERIFY(gd.error.isEmpty());

    // 头不认识时 define 兜底（GD32F4 前缀：整个 GD32F4xx 家族 GD32F405/407/425/427/450/470）
    Domain::DeviceDescriptor viaDefine = makeGd32F4();
    viaDefine.compileHeader = QStringLiteral("Device/F4XX/Include/other.h");
    QVERIFY(p.evaluate(viaDefine).matches);

    // GD32F4 档案与所有既有档案门槛互斥（含同为 GD 宏式的 GD32E23x）
    QVERIFY(!p.evaluate(makeGd32E23()).matches);
    QVERIFY(!p.evaluate(makeF1()).matches);
    QVERIFY(!p.evaluate(makeF4()).matches);
    QVERIFY(!p.evaluate(makeF7()).matches);
    QVERIFY(!p.evaluate(makeH7()).matches);
    QVERIFY(!p.evaluate(makeF0()).matches);
    QVERIFY(!p.evaluate(makeG0()).matches);
    QVERIFY(!p.evaluate(makeC0()).matches);
    QVERIFY(!p.evaluate(makeL0()).matches);
    QVERIFY(!p.evaluate(makeAir001()).matches);

    Domain::DeviceDescriptor overclocked = makeGd32F4();
    overclocked.clockHz = 240000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);                       // 系列相符……
    QVERIFY(!oc.error.isEmpty());              // ……但超 200 MHz 不可生成

    Domain::DeviceDescriptor noClock = makeGd32F4();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm4gd32f4GpioInitLines()
{
    const Domain::CM4Gd32f4Profile p;
    // GD 宏式（非 ST 结构体式）：端口时钟 RCU_AHB1EN（位宏 PAEN——E23x 是 RCU_AHBEN），
    // 模式 2bit/pin 在 GPIO_CTL、上下拉 GPIO_PUD、推挽 GPIO_OMODE
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 5, 0x2u);
    QCOMPARE(lines.size(), 5);
    QVERIFY(lines.at(0).contains(QStringLiteral("RCU_AHB1EN |= RCU_AHB1EN_PAEN;")));
    QVERIFY(lines.at(2).contains(
        QStringLiteral("GPIO_CTL(LED_PORT) = (GPIO_CTL(LED_PORT) & ~(0x3u << 10)) | (0x1u << 10);")));
    QVERIFY(lines.at(3).contains(QStringLiteral("GPIO_PUD(LED_PORT) &= ~(0x3u << 10);")));
    QVERIFY(lines.at(4).contains(QStringLiteral("GPIO_OMODE(LED_PORT) &= ~(0x1u << 5);")));

    const QStringList other = p.gpioInitLines(QStringLiteral("I"), QStringLiteral("GPIOI"), 0, 0x2u);
    QVERIFY(other.at(0).contains(QStringLiteral("RCU_AHB1EN_PIEN")));  // GD32F407 端口 A~I
}

void TestCoreProfile::cm4gd32f4UartPlansAndCode()
{
    const Domain::CM4Gd32f4Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    // GD32F407 与 STM32F407 引脚兼容，标准 AF7：USART0 PA9/PA10、USART1 PA2/PA3
    QCOMPARE(plans.at(0).name, QStringLiteral("USART0"));
    QCOMPARE(plans.at(0).txPin, 9);
    QCOMPARE(plans.at(0).rxPin, 10);
    QCOMPARE(plans.at(0).af, 7u);
    QVERIFY(!plans.at(0).onApb1);              // USART0 挂 APB2
    QCOMPARE(plans.at(1).name, QStringLiteral("USART1"));
    QCOMPARE(plans.at(1).txPin, 2);
    QCOMPARE(plans.at(1).rxPin, 3);
    QCOMPARE(plans.at(1).af, 7u);
    QVERIFY(plans.at(1).onApb1);               // USART1 挂 APB1

    // USART0 时钟在 RCU_APB2EN@4、USART1 在 RCU_APB1EN@17；端口时钟 RCU_AHB1EN
    const Domain::UartCode u0 = p.uartCode(plans.at(0));
    const QString b0 = u0.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b0.contains(QStringLiteral("RCU_AHB1EN |= RCU_AHB1EN_PAEN;")));
    QVERIFY(b0.contains(QStringLiteral("RCU_APB2EN |= RCU_APB2EN_USART0EN;")));
    QVERIFY(b0.contains(QStringLiteral("GPIO_CTL(GPIOA) = (GPIO_CTL(GPIOA) & ~(0x3u << 18)) | (0x2u << 18);")));
    // PA9 在 AFSEL1 SEL1@4，AF7（E23x 是 AF1）
    QVERIFY(b0.contains(QStringLiteral("GPIO_AFSEL1(GPIOA) = (GPIO_AFSEL1(GPIOA) & ~(0xFu << 4)) | (0x7u << 4);")));
    // GD32F4 的 APB2PSC@13（E23x 是 @11）
    QVERIFY(b0.contains(QStringLiteral("const uint32_t psc = (RCU_CFG0 >> 13) & 0x7u;")));
    QVERIFY(b0.contains(QStringLiteral("USART_BAUD(USART0) = (pclk + baud / 2u) / baud;")));
    QVERIFY(b0.contains(QStringLiteral("USART_CTL0(USART0) = USART_CTL0_UEN | USART_CTL0_TEN | USART_CTL0_REN;")));
    // 共享 USART_DATA（E23x 是 TDATA）+ USART_STAT0（E23x 是 USART_STAT）
    QVERIFY(u0.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_STAT0(USART0) & USART_STAT0_TBE")));
    QVERIFY(u0.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_DATA(USART0) = (uint8_t)ptr[i];")));

    const Domain::UartCode u1 = p.uartCode(plans.at(1));
    const QString b1 = u1.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("RCU_APB1EN |= RCU_APB1EN_USART1EN;")));
    // GD32F4 的 APB1PSC@10（E23x 是 @8）
    QVERIFY(b1.contains(QStringLiteral("const uint32_t psc = (RCU_CFG0 >> 10) & 0x7u;")));
    // PA2/PA3 在 AFSEL0（pin<8），AF7
    QVERIFY(b1.contains(QStringLiteral("GPIO_AFSEL0(GPIOA) = (GPIO_AFSEL0(GPIOA) & ~(0xFu << 8)) | (0x7u << 8);")));
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_DATA(USART1) = (uint8_t)ptr[i];")));
}

void TestCoreProfile::cm4gd32f4ClockPll200M()
{
    const Domain::CM4Gd32f4Profile p;
    // REG 固定档：HXTAL 25M ÷25 ×400 ÷2 = 200 MHz（独立 RCU_PLL + PMU 升压三步）
    const QString c = p.systemClockSource(QStringLiteral("gd32f4xx.h"), 25000000u, QString());
    QVERIFY(c.contains(QStringLiteral("#include \"gd32f4xx.h\"")));
    QVERIFY(c.contains(QStringLiteral("uint32_t SystemCoreClock = 16000000u;")));  // 复位默认 IRC16M
    // 独立 RCU_PLL 寄存器（E23x 是 CFG0 PLLMF 查表）：PSC=25/N=400/P=2/Q=9
    QVERIFY(c.contains(QStringLiteral("RCU_PLL = (25u | (400u << 6u)")));
    QVERIFY(c.contains(QStringLiteral("(9u << 24u)")));
    QVERIFY(c.contains(QStringLiteral("RCU_PLLSRC_HXTAL")));
    QVERIFY(c.contains(QStringLiteral("RCU_CTL |= RCU_CTL_PLLEN;")));
    // PMU 升压三步（GD32F4 独有，E23x 无）
    QVERIFY(c.contains(QStringLiteral("PMU_CTL |= PMU_CTL_LDOVS;")));
    QVERIFY(c.contains(QStringLiteral("PMU_CTL |= PMU_CTL_HDEN;")));
    QVERIFY(c.contains(QStringLiteral("PMU_CTL |= PMU_CTL_HDS;")));
    QVERIFY(c.contains(QStringLiteral("PMU_CS_HDRF")));
    QVERIFY(c.contains(QStringLiteral("PMU_CS_HDSRF")));
    // SYSCLK 走 PLLP（E23x 是 RCU_CKSYSSRC_PLL）
    QVERIFY(c.contains(QStringLiteral("RCU_CKSYSSRC_PLLP")));
    QVERIFY(c.contains(QStringLiteral("RCU_SCSS_PLLP")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 200000000u;")));
    // 总线：AHB DIV1 / APB1 DIV4 / APB2 DIV2（CFG0 位宏）
    QVERIFY(c.contains(QStringLiteral("RCU_APB1_CKAHB_DIV4")));
    QVERIFY(c.contains(QStringLiteral("RCU_APB2_CKAHB_DIV2")));
    // GD32F4 官方 system 不配 FMC 等待周期（E23x 配 FMC_WS+PFEN）
    QVERIFY(!c.contains(QStringLiteral("FMC_WS")));
    QVERIFY(!c.contains(QStringLiteral("PFEN")));
    // 降级：HXTAL/PLL 没锁 → 保持 IRC16M
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed = 1u;")));
    // M4 有 VTOR + GD 宏式 DBG_CTL0（位宏带 _HOLD）
    QVERIFY(c.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")));
    // 看门狗冻结在 DBG_CTL1（E23x 在 CTL0——GD32F4 冻结位分裂）
    QVERIFY(c.contains(QStringLiteral("DBG_CTL1 |= DBG_CTL1_WWDGT_HOLD | DBG_CTL1_FWDGT_HOLD;")));
}

void TestCoreProfile::cm4gd32f4SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM4Gd32f4Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("gd32f4xx.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("SYSTEM_GD32F4XX_H")));
}

void TestCoreProfile::cm4hc32f460IdentityAndCore()
{
    const Domain::CM4Hc32F460Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm4-hc32f460"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm4.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_hc32f460.h"));
    QCOMPARE(p.maxClockHz(), 200000000u);                        // 超高速运行模式上限
    QCOMPARE(p.gpioPortRange(), QStringLiteral("AB"));           // pack 头 PORT 结构体只有 A/B 全口

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m4"));
    QCOMPARE(proc.floatAbi, QStringLiteral("hard"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v7e-m+fp/hard"));  // 离线真编译 hard-float ELF
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm4hc32f460EvaluateGate()
{
    const Domain::CM4Hc32F460Profile p;
    const Domain::CoreSupport hc = p.evaluate(makeHc32F460());
    QVERIFY(hc.matches);
    QVERIFY(hc.error.isEmpty());

    // 头是 HC32F460 前缀即认（九个封装 JETA/JEUA/KETA/KEUA/PETB/PEHB/JCTA/KCTA/PCTB）
    Domain::DeviceDescriptor other = makeHc32F460();
    other.compileHeader = QStringLiteral("Device/Include/HC32F460KEUA.h");
    QVERIFY(p.evaluate(other).matches);

    // 与所有既有档案门槛互斥
    QVERIFY(!p.evaluate(makeGd32F4()).matches);
    QVERIFY(!p.evaluate(makeF1()).matches);
    QVERIFY(!p.evaluate(makeF4()).matches);
    QVERIFY(!p.evaluate(makeF7()).matches);
    QVERIFY(!p.evaluate(makeH7()).matches);
    QVERIFY(!p.evaluate(makeF0()).matches);
    QVERIFY(!p.evaluate(makeG0()).matches);
    QVERIFY(!p.evaluate(makeC0()).matches);
    QVERIFY(!p.evaluate(makeL0()).matches);
    QVERIFY(!p.evaluate(makeAir001()).matches);

    Domain::DeviceDescriptor overclocked = makeHc32F460();
    overclocked.clockHz = 240000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);                       // 系列相符……
    QVERIFY(!oc.error.isEmpty());              // ……但超 200 MHz 不可生成

    Domain::DeviceDescriptor noClock = makeHc32F460();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm4hc32f460GpioInitLines()
{
    const Domain::CM4Hc32F460Profile p;
    // HDSC 位段式（非 ST/GD）：GPIO 挂 HCLK 无时钟门控（不出时钟行）——复位默认
    // FSEL=0（GPO）+ 高阻，推挽输出只差 PCRxy.POUTE=1
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 5, 0x2u);
    QCOMPARE(lines.size(), 2);
    QVERIFY(lines.at(0).contains(QStringLiteral("推挽输出")));
    QVERIFY(lines.at(1).contains(QStringLiteral("M4_PORT->PCRA5_f.POUTE = 1u;")));
}

void TestCoreProfile::cm4hc32f460UartPlansAndCode()
{
    const Domain::CM4Hc32F460Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    // 通信功能任意映射（Datasheet 表 2-2）：USART1 PA2/PA3（Grp1，Func32/33）、
    // USART4 PB6/PB7（Grp2，Func36/37）
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QCOMPARE(plans.at(0).txPin, 2);
    QCOMPARE(plans.at(0).rxPin, 3);
    QCOMPARE(plans.at(0).af, 32u);
    QVERIFY(plans.at(0).onApb1);               // USART1~4 都挂 PCLK1
    QVERIFY(plans.at(0).portClockBit.isEmpty());   // GPIO 无时钟门控
    QCOMPARE(plans.at(1).name, QStringLiteral("USART4"));
    QCOMPARE(plans.at(1).txPin, 6);
    QCOMPARE(plans.at(1).rxPin, 7);
    QCOMPARE(plans.at(1).af, 36u);

    // 时钟门控 FCG 位 =0 供时钟（M4_MSTP->FCG1_f.USART1）；FSEL 直接写 Func 号
    //（RX = TX+1）；BRR 寄存值 = 商−1（RM 表 25-9）
    const Domain::UartCode u1 = p.uartCode(plans.at(0));
    const QString b1 = u1.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("M4_MSTP->FCG1_f.USART1 = 0u;")));
    QVERIFY(b1.contains(QStringLiteral("M4_PORT->PFSRA2_f.FSEL = 32u;")));
    QVERIFY(b1.contains(QStringLiteral("M4_PORT->PFSRA3_f.FSEL = 33u;")));
    QVERIFY(b1.contains(QStringLiteral("M4_PORT->PCRA3_f.PUU = 1u;")));
    // PCLK1S@4..6（GD32F4 的 APB1PSC@10）
    QVERIFY(b1.contains(QStringLiteral("const uint32_t psc = (M4_SYSREG->CMU_SCFGR >> 4) & 0x7u;")));
    QVERIFY(b1.contains(QStringLiteral("M4_USART1->BRR_f.DIV_INTEGER = ((pclk + baud / 2u) / (16u * baud)) - 1u;")));
    QVERIFY(b1.contains(QStringLiteral("M4_USART1->CR1_f.TE = 1u;")));
    QVERIFY(b1.contains(QStringLiteral("M4_USART1->CR1_f.RE = 1u;")));
    // TXE@7 轮询 + TDR/RDR 同址共享写 TDR
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("M4_USART1->SR_f.TXE")));
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("M4_USART1->DR_f.TDR = (uint8_t)ptr[i];")));

    const Domain::UartCode u4 = p.uartCode(plans.at(1));
    const QString b4 = u4.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b4.contains(QStringLiteral("M4_MSTP->FCG1_f.USART4 = 0u;")));
    QVERIFY(b4.contains(QStringLiteral("M4_PORT->PFSRB6_f.FSEL = 36u;")));
    QVERIFY(b4.contains(QStringLiteral("M4_PORT->PFSRB7_f.FSEL = 37u;")));
    QVERIFY(u4.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("M4_USART4->DR_f.TDR = (uint8_t)ptr[i];")));
}

void TestCoreProfile::cm4hc32f460ClockPll200M()
{
    const Domain::CM4Hc32F460Profile p;
    // REG 固定档：XTAL 8M ÷1 ×50 ÷2 = 200 MHz（VCO 400M，M/N/P 寄存值 = 系数−1）
    const QString c = p.systemClockSource(QStringLiteral("HC32F460JETA.h"), 8000000u, QString());
    QVERIFY(c.contains(QStringLiteral("#include \"HC32F460JETA.h\"")));
    QVERIFY(c.contains(QStringLiteral("uint32_t SystemCoreClock = 8000000u;")));  // 复位默认 MRC
    // PLL 配置：M=0 / N=49 / P=1（寄存值 = 系数−1：MPLLP 写 0），源 XTAL（PLLSRC=0）
    QVERIFY(c.contains(QStringLiteral("(49u << 8)")));
    QVERIFY(c.contains(QStringLiteral("(0u << 28)")));
    // MPLLOFF=0 才动作（关闭极性，复位 0x01 = 停止）
    QVERIFY(c.contains(QStringLiteral("M4_SYSREG->CMU_PLLCR_f.MPLLOFF = 0u;")));
    // 超高速模式切换（复位默认高速模式只到 168 MHz）
    QVERIFY(c.contains(QStringLiteral("M4_SYSREG->PWR_PWRC2_f.DVS = 0u;")));
    QVERIFY(c.contains(QStringLiteral("M4_SYSREG->PWR_MDSWCR = 0x10u;")));
    // FLASH 等待先配（200 MHz 档 FLWT=5）
    QVERIFY(c.contains(QStringLiteral("M4_EFM->FRMC_f.FLWT = 5u;")));
    // 总线 SCFGR：HCLKS=÷1 / PCLK1=÷2 / PCLK3=÷4 / PCLK4=÷2
    QVERIFY(c.contains(QStringLiteral("(0u << 24)")));
    QVERIFY(c.contains(QStringLiteral("(1u << 16)")));
    QVERIFY(c.contains(QStringLiteral("(2u << 12)")));
    // SYSCLK 走 CKSW=101（MPLL），等稳定 ≥30 us
    QVERIFY(c.contains(QStringLiteral("M4_SYSREG->CMU_CKSWR_f.CKSW = 5u;")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 200000000u;")));
    // 降级：XTAL/PLL 没锁 → 保持 MRC 8 MHz
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed = 1u;")));
    // M4 有 VTOR + hard-float 开 CPACR（官方 system 同款）
    QVERIFY(c.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")));
    QVERIFY(c.contains(QStringLiteral("SCB->CPACR |= (0xFu << 20);")));
    // 看门狗冻结在 MCUSTPCTL（HDSC 无 ST 的 DBGMCU 位名族）
    QVERIFY(c.contains(QStringLiteral("M4_DBGC->MCUSTPCTL_f.SWDTSTP = 1u;")));
    QVERIFY(c.contains(QStringLiteral("M4_DBGC->MCUSTPCTL_f.WDTSTP = 1u;")));
}

void TestCoreProfile::cm4hc32f460SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM4Hc32F460Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("HC32F460JETA.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("SYSTEM_HC32F460_H")));
}

void TestCoreProfile::cm3gd32f1x0IdentityAndCore()
{
    const Domain::CM3Gd32f1x0Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm3-gd32f1x0"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm3.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_gd32f1x0.h"));
    QCOMPARE(p.maxClockHz(), 72000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDF"));   // RCU_AHBEN 位宏实盘：A/B/C/D/F（无 E）

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m3"));
    QVERIFY(proc.fpu.isEmpty());                                // M3 无 FPU
    QCOMPARE(proc.floatAbi, QStringLiteral("soft"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v7-m/nofp"));  // 离线真编译验证的 multilib
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm3gd32f1x0EvaluateGate()
{
    const Domain::CM3Gd32f1x0Profile p;
    const Domain::CoreSupport gd = p.evaluate(makeCm3Gd32f1x0());
    QVERIFY(gd.matches);
    QVERIFY(gd.error.isEmpty());

    // 头不认识时 define 兜底（GD32F1 前缀：GD32F1x0——pdsc 写法，F130/F150 共用）
    Domain::DeviceDescriptor viaDefine = makeCm3Gd32f1x0();
    viaDefine.compileHeader = QStringLiteral("Device/Include/other.h");
    QVERIFY(p.evaluate(viaDefine).matches);

    QVERIFY(!p.evaluate(makeF1()).matches);   // F1（ST）的 define 也是 GD32F1 不沾边的
    QVERIFY(!p.evaluate(makeF2()).matches);
    QVERIFY(!p.evaluate(makeF4()).matches);
    QVERIFY(!p.evaluate(makeGd32E23()).matches);   // GD32E23 是 E 系列，F1 前缀不认
    QVERIFY(!p.evaluate(makeGd32F4()).matches);
    QVERIFY(!p.evaluate(makeHc32F460()).matches);
    QVERIFY(!p.evaluate(makeF7()).matches);
    QVERIFY(!p.evaluate(makeH7()).matches);
    QVERIFY(!p.evaluate(makeF0()).matches);
    QVERIFY(!p.evaluate(makeG0()).matches);
    QVERIFY(!p.evaluate(makeC0()).matches);
    QVERIFY(!p.evaluate(makeL0()).matches);
    QVERIFY(!p.evaluate(makeAir001()).matches);

    // 双主频分档不进 evaluate 门槛：pdsc 两子族 Dclock 都乐观标 72M（F130 真实上限
    // 48M）——按 48M 拒 F130 会把 pdsc 标 72M 的全部 F130 误杀；分档在时钟树按前缀。
    Domain::DeviceDescriptor pdscOptimistic = makeCm3Gd32f1x0();
    QVERIFY(p.evaluate(pdscOptimistic).error.isEmpty());

    Domain::DeviceDescriptor overclocked = makeCm3Gd32f1x0();
    overclocked.clockHz = 96000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);                       // 系列相符……
    QVERIFY(!oc.error.isEmpty());              // ……但超 72 MHz 可达上限不可生成

    Domain::DeviceDescriptor noClock = makeCm3Gd32f1x0();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm3gd32f1x0GpioInitLines()
{
    const Domain::CM3Gd32f1x0Profile p;
    // GD 宏式（非 ST 结构体式）：端口时钟 RCU_AHBEN（位宏 PAEN）、模式 2bit/pin 在
    // GPIO_CTL、上下拉 GPIO_PUD、推挽 GPIO_OMODE——与 E23 站同款
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 5, 0x2u);
    QCOMPARE(lines.size(), 5);
    QVERIFY(lines.at(0).contains(QStringLiteral("RCU_AHBEN |= RCU_AHBEN_PAEN;")));
    QVERIFY(lines.at(2).contains(
        QStringLiteral("GPIO_CTL(LED_PORT) = (GPIO_CTL(LED_PORT) & ~(0x3u << 10)) | (0x1u << 10);")));
    QVERIFY(lines.at(3).contains(QStringLiteral("GPIO_PUD(LED_PORT) &= ~(0x3u << 10);")));
    QVERIFY(lines.at(4).contains(QStringLiteral("GPIO_OMODE(LED_PORT) &= ~(0x1u << 5);")));

    // 端口 A/B/C/D/F（无 E）：PD 端口走 PDEN
    const QStringList other = p.gpioInitLines(QStringLiteral("D"), QStringLiteral("GPIOD"), 0, 0x2u);
    QVERIFY(other.at(0).contains(QStringLiteral("RCU_AHBEN_PDEN")));
}

void TestCoreProfile::cm3gd32f1x0UartPlansAndCode()
{
    const Domain::CM3Gd32f1x0Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    // 方案表 USART1 在前（向导 P3 默认串口 = 首方案，HC32 站先例）。
    // GD32F130xx datasheet Table 2-9 实盘：USART1 TX=PA2/RX=PA3 AF2（注脚：仅
    // x6/x8 器件）、USART0 TX=PA9/RX=PA10 AF1——与 E23 的 AF1/AF4 不同。
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QCOMPARE(plans.at(0).txPin, 2);
    QCOMPARE(plans.at(0).rxPin, 3);
    QCOMPARE(plans.at(0).af, 2u);              // datasheet Table 2-9：AF2
    QVERIFY(plans.at(0).onApb1);               // USART1 挂 APB1 总线（语义位）
    QCOMPARE(plans.at(1).name, QStringLiteral("USART0"));
    QCOMPARE(plans.at(1).txPin, 9);
    QCOMPARE(plans.at(1).rxPin, 10);
    QCOMPARE(plans.at(1).af, 1u);
    QVERIFY(!plans.at(1).onApb1);              // USART0 挂 APB2 总线（语义位）

    // USART1 时钟在 RCU_APB1EN@17、USART0 在 RCU_APB2EN@14（GD 位宏名），
    // 端口时钟 RCU_AHBEN；寄存器访问是 GD 宏式（RCU_APB1EN |= ...，非 RCC-> 结构体）
    const Domain::UartCode u1 = p.uartCode(plans.at(0));
    const QString b1 = u1.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("RCU_AHBEN |= RCU_AHBEN_PAEN;")));
    QVERIFY(b1.contains(QStringLiteral("RCU_APB1EN |= RCU_APB1EN_USART1EN;")));
    QVERIFY(b1.contains(QStringLiteral("GPIO_CTL(GPIOA) = (GPIO_CTL(GPIOA) & ~(0x3u << 4)) | (0x2u << 4);")));
    // PA2/PA3 在 AFSEL0（pin<8），AF2
    QVERIFY(b1.contains(QStringLiteral("GPIO_AFSEL0(GPIOA) = (GPIO_AFSEL0(GPIOA) & ~(0xFu << 8)) | (0x2u << 8);")));
    // USART 时钟源分频读 CFG0：APB1PSC@8（USART1）/ APB2PSC@11（USART0）
    QVERIFY(b1.contains(QStringLiteral("const uint32_t psc = (RCU_CFG0 >> 8) & 0x7u;")));
    // 16 过采样波特率公式（官方 usart_baudrate_set 实锤）
    QVERIFY(b1.contains(QStringLiteral("USART_BAUD(USART1) = (pclk + baud / 2u) / baud;")));
    // GD 位名 UEN/TEN/REN（非 ST 的 UE/TE/RE）
    QVERIFY(b1.contains(QStringLiteral("USART_CTL0(USART1) = USART_CTL0_UEN | USART_CTL0_TEN | USART_CTL0_REN;")));
    // 经典 SR 风格：轮询 USART_STAT_TBE@7，写 TDATA（非 F0/G0 的 ISR/TDR）
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_STAT(USART1) & USART_STAT_TBE")));
    QVERIFY(u1.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_TDATA(USART1) = (uint8_t)ptr[i];")));

    const Domain::UartCode u0 = p.uartCode(plans.at(1));
    const QString b0 = u0.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b0.contains(QStringLiteral("RCU_APB2EN |= RCU_APB2EN_USART0EN;")));
    QVERIFY(b0.contains(QStringLiteral("const uint32_t psc = (RCU_CFG0 >> 11) & 0x7u;")));
    // PA9/PA10 在 AFSEL1（pin>=8），AF1
    QVERIFY(b0.contains(QStringLiteral("GPIO_AFSEL1(GPIOA) = (GPIO_AFSEL1(GPIOA) & ~(0xFu << 4)) | (0x1u << 4);")));
    QVERIFY(u0.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_TDATA(USART0) = (uint8_t)ptr[i];")));
}

void TestCoreProfile::cm3gd32f1x0ClockDualTarget()
{
    const Domain::CM3Gd32f1x0Profile p;
    // 48M 解（GD32F130C8，门禁器件）：HXTAL 8M ×6（MUL6 = 编码 4，倍频-2），
    // Flash 1WS；APB1 一律 DIV2（36M 上限）；FMC_WS 无 PFEN（E23 照抄会编译失败）
    const QString c48 = p.systemClockSource(QStringLiteral("gd32f1x0.h"), 8000000u,
                                            QStringLiteral("GD32F130C8"));
    QVERIFY(c48.contains(QStringLiteral("#include \"gd32f1x0.h\"")));
    QVERIFY(c48.contains(QStringLiteral("uint32_t SystemCoreClock = 8000000u;")));
    QVERIFY(c48.contains(QStringLiteral("FMC_WS = (FMC_WS & (~FMC_WS_WSCNT)) | 0x1u;")));
    QVERIFY(!c48.contains(QStringLiteral("FMC_WS_PFEN")));   // F1x0 无预取位（E23 有）
    QVERIFY(c48.contains(QStringLiteral("RCU_CFG0 |= RCU_PLLSRC_HXTAL | RCU_PLL_MUL6;")));
    QVERIFY(c48.contains(QStringLiteral("RCU_APB1_CKAHB_DIV2 | RCU_APB2_CKAHB_DIV1;")));
    QVERIFY(c48.contains(QStringLiteral("SystemCoreClock = 48000000u;")));
    QCOMPARE(c48.count(QStringLiteral("0x20000u")), 3);   // HXTAL 稳定 + PLL 锁定 + SCSS 切换三处限时（M56 结构）
    // 官方 RCU_MODIFY_UP_2 展开：切 PLL 后 AHB 逐步 DIV2 → DIV1
    QVERIFY(c48.contains(QStringLiteral("RCU_AHB_CKSYS_DIV2;")));
    QVERIFY(c48.contains(QStringLiteral("RCU_AHB_CKSYS_DIV1;")));
    // 降级：HXTAL 没稳 / PLL 没锁 → 保持 IRC8M 8 MHz
    QVERIFY(c48.contains(QStringLiteral("g_mcupack_clock_failed = 1u;")));
    QVERIFY(c48.contains(QStringLiteral("SystemCoreClock = 8000000u;")));
    // M3 有 VTOR（core_cm3.h 有该字段）——写 SCB->VTOR；软复位清场含 USBDPSC
    QVERIFY(c48.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")));
    QVERIFY(c48.contains(QStringLiteral("RCU_CFG0_USBDPSC);")));
    // M48：GD 宏式 DBG_CTL0，位宏带下划线 _HOLD
    QVERIFY(c48.contains(QStringLiteral("DBG_CTL0 |= DBG_CTL0_WWDGT_HOLD | DBG_CTL0_FWDGT_HOLD;")));

    // 72M 解（GD32F150x）：×9（MUL9 = 编码 7）、Flash 2WS、SystemCoreClock 72M
    const QString c72 = p.systemClockSource(QStringLiteral("gd32f1x0.h"), 8000000u,
                                            QStringLiteral("GD32F150C8"));
    QVERIFY(c72.contains(QStringLiteral("FMC_WS = (FMC_WS & (~FMC_WS_WSCNT)) | 0x2u;")));
    QVERIFY(c72.contains(QStringLiteral("RCU_CFG0 |= RCU_PLLSRC_HXTAL | RCU_PLL_MUL9;")));
    QVERIFY(c72.contains(QStringLiteral("SystemCoreClock = 72000000u;")));

    // deviceName 空串回落 48M 档（F13x 默认解）
    const QString cDef = p.systemClockSource(QStringLiteral("gd32f1x0.h"), 8000000u, QString());
    QVERIFY(cDef.contains(QStringLiteral("RCU_PLL_MUL6;")));
    QVERIFY(cDef.contains(QStringLiteral("SystemCoreClock = 48000000u;")));
}

void TestCoreProfile::cm3gd32f1x0SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM3Gd32f1x0Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("gd32f1x0.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("SYSTEM_GD32F1X0_H")));
}

// ---- v2.185：cm3-apm32e1（Geehy APM32E103，F103 克隆改名）----

void TestCoreProfile::cm3apm32e1IdentityAndCore()
{
    const Domain::CM3Apm32e1Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm3-apm32e1"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm3.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_apm32e10x.h"));
    QCOMPARE(p.maxClockHz(), 120000000u);   // 增强型 F103：官方默认 120 MHz（HSE ×15）
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDEFG"));   // E103 引脚表 A..G

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m3"));
    QCOMPARE(proc.floatAbi, QStringLiteral("soft"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v7-m/nofp"));
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm3apm32e1EvaluateGate()
{
    const Domain::CM3Apm32e1Profile p;
    const Domain::CoreSupport apm = p.evaluate(makeCm3Apm32e1());
    QVERIFY(apm.matches);
    QVERIFY(apm.error.isEmpty());

    // 头不认识时 define 兜底（APM32E10X_ 前缀：pdsc 写 APM32E10X_HD）
    Domain::DeviceDescriptor viaDefine = makeCm3Apm32e1();
    viaDefine.compileHeader = QStringLiteral("Device/Include/other.h");
    QVERIFY(p.evaluate(viaDefine).matches);

    // ST/F1 头与 define 都不属于本档案
    Domain::DeviceDescriptor st = makeCm3Apm32e1();
    st.compileHeader = QStringLiteral("Device/Include/stm32f10x.h");
    st.compileDefines = {QStringLiteral("STM32F10X_HD")};
    QVERIFY(!p.evaluate(st).matches);

    // pdsc Dclock 标 120M、官方默认 120M —— 120M 不拒；超上限才 E005
    Domain::DeviceDescriptor at120 = makeCm3Apm32e1();
    QVERIFY(p.evaluate(at120).matches);
    QVERIFY(p.evaluate(at120).error.isEmpty());

    Domain::DeviceDescriptor overclocked = makeCm3Apm32e1();
    overclocked.clockHz = 144000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);
    QVERIFY(!oc.error.isEmpty());
}

void TestCoreProfile::cm3apm32e1GpioInitLines()
{
    const Domain::CM3Apm32e1Profile p;
    // F1 克隆位布局：端口时钟在 RCM->APB2CLKEN_B（位段 PAEN..PGEN），模式 4bit/pin
    // 在 CFGLOW（pin<8）/ CFGHIG（pin>=8）；寄存器名是 APM32 改名（非 CRL/CRH/ODR）
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 5, 0x2u);
    QVERIFY(lines.at(0).contains(QStringLiteral("RCM->APB2CLKEN_B.PAEN = 1u;")));
    QVERIFY(lines.at(2).contains(
        QStringLiteral("LED_PORT->CFGLOW = (LED_PORT->CFGLOW & ~(0xFu << 20)) | (0x2 << 20);")));

    // pin>=8 走 CFGHIG；端口 D 的时钟位段是 PDEN
    const QStringList high = p.gpioInitLines(QStringLiteral("B"), QStringLiteral("GPIOB"), 10, 0x2u);
    QVERIFY(high.at(0).contains(QStringLiteral("RCM->APB2CLKEN_B.PBEN = 1u;")));
    QVERIFY(high.at(2).contains(QStringLiteral("GPIOB->CFGHIG = (GPIOB->CFGHIG & ~(0xFu << 8)) | (0x2 << 8);")));
}

void TestCoreProfile::cm3apm32e1UartPlansAndCode()
{
    const Domain::CM3Apm32e1Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 3);
    // 方案表 USART1 在前（向导 P3 默认串口 = 首方案）；E103 高密度 1/2/3
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QCOMPARE(plans.at(0).txPin, 9);
    QCOMPARE(plans.at(0).rxPin, 10);
    QVERIFY(!plans.at(0).onApb1);              // USART1 在 APB2CLKEN
    QCOMPARE(plans.at(1).name, QStringLiteral("USART2"));
    QCOMPARE(plans.at(1).txPin, 2);
    QVERIFY(plans.at(1).onApb1);               // USART2/3 在 APB1CLKEN
    QCOMPARE(plans.at(2).name, QStringLiteral("USART3"));
    QCOMPARE(plans.at(2).port, QStringLiteral("GPIOB"));

    // USART1（APB2）：位段式时钟使能（pack 头无 RCM_APB2EN_USART1EN 位宏）
    const Domain::UartCode u1 = p.uartCode(plans.at(0));
    const QString b1 = u1.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("RCM->APB2CLKEN_B.PAEN = 1u;")));
    QVERIFY(b1.contains(QStringLiteral("RCM->APB2CLKEN_B.USART1EN = 1u;")));
    QVERIFY(b1.contains(QStringLiteral("USART1->BR = (SystemCoreClock + baud / 2u) / baud;")));
    QVERIFY(b1.contains(QStringLiteral("USART1->CTRL1_B.UEN = 1u;")));
    QVERIFY(b1.contains(QStringLiteral("USART1->CTRL1_B.TXEN = 1u;")));
    QVERIFY(b1.contains(QStringLiteral("USART1->CTRL1_B.RXEN = 1u;")));
    // TX=PA9（pin>=8）走 CFGHIG：复用推挽 0xB @ shift 4
    QVERIFY(b1.contains(QStringLiteral("GPIOA->CFGHIG = (GPIOA->CFGHIG & ~(0xFu << 4)) | (0xB << 4);")));
    // ……RX 上拉输入后还要 ODATA 拉高（APM32 的 ODR 叫 ODATA）
    QVERIFY(b1.contains(QStringLiteral("GPIOA->ODATA |= (1u << 10);")));
    // 经典 SR 风格：轮询 STS_B.TXBEFLG，写 DATA
    const QString w1 = u1.writeBody.join(QLatin1Char('\n'));
    QVERIFY(w1.contains(QStringLiteral("USART1->STS_B.TXBEFLG == 0u")));
    QVERIFY(w1.contains(QStringLiteral("USART1->DATA = (uint8_t)ptr[i];")));

    // USART2（APB1）：时钟使能位段在 APB1CLKEN_B，分频读 CFG bits 8..10
    const Domain::UartCode u2 = p.uartCode(plans.at(1));
    const QString b2 = u2.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b2.contains(QStringLiteral("RCM->APB1CLKEN_B.USART2EN = 1u;")));
    QVERIFY(b2.contains(QStringLiteral("const uint32_t ppsc = (RCM->CFG >> 8) & 0x7u;")));
    QVERIFY(b2.contains(QStringLiteral("USART2->BR = (pclk + baud / 2u) / baud;")));
}

void TestCoreProfile::cm3apm32e1ClockPll120M()
{
    const Domain::CM3Apm32e1Profile p;
    // 8M 晶振 ×15 → 120M（官方 SYSTEM_CLOCK_120MHz 档实锤）：FMC 等待 3WS（位段
    // WS）、APB1PSC=4（÷2）、PLLMULCFG = 13（编码 = 倍数-2，官方 ×15=13 同式）；
    // 切换与回退按 SCLKSEL/SCLKSELSTS 位段
    const QString c = p.systemClockSource(QStringLiteral("apm32e10x.h"), 8000000u,
                                          QStringLiteral("APM32E103VE"));
    QVERIFY(c.contains(QStringLiteral("#include \"apm32e10x.h\"")));
    QVERIFY(c.contains(QStringLiteral("uint32_t SystemCoreClock = 8000000u;")));
    QVERIFY(c.contains(QStringLiteral("RCM->CTRL_B.HSEEN = 1u;")));
    QVERIFY(c.contains(QStringLiteral("RCM->CTRL_B.HSERDYFLG")));
    QVERIFY(c.contains(QStringLiteral("FMC->CTRL1_B.PBEN = 1u;")));
    QVERIFY(c.contains(QStringLiteral("FMC->CTRL1_B.WS = 3u;")));
    QVERIFY(c.contains(QStringLiteral("RCM->CFG_B.PLLMULCFG = 13u;")));
    QVERIFY(c.contains(QStringLiteral("RCM->CFG_B.APB1PSC = 4u;")));
    QVERIFY(c.contains(QStringLiteral("RCM->CFG_B.SCLKSEL = 2u;")));
    QVERIFY(c.contains(QStringLiteral("RCM->CFG_B.SCLKSELSTS != 2u")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 120000000u;")));
    QCOMPARE(c.count(QStringLiteral("0x20000u")), 2);   // PLL 锁定 + SCLKSELSTS 切换两处限时（M56 结构）
    // 降级：HSE 没稳 / PLL 没锁 → 保持 HSI 8 MHz + 降级标志
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed = 1u;")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 8000000u;")));
    // M3 有 VTOR —— 写 SCB->VTOR；M48 调试期冻结走 DBGMCU->CFG_B 位段
    QVERIFY(c.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")));
    QVERIFY(c.contains(QStringLiteral("DBGMCU->CFG_B.IWDT_STS = 1u;")));
    QVERIFY(c.contains(QStringLiteral("DBGMCU->CFG_B.STANDBY_CLK_STS = 1u;")));

    // 12M 晶振：120/12=10 可达（×10 → 编码 8）
    const QString c12 = p.systemClockSource(QStringLiteral("apm32e10x.h"), 12000000u,
                                            QStringLiteral("APM32E103VE"));
    QVERIFY(c12.contains(QStringLiteral("RCM->CFG_B.PLLMULCFG = 8u;")));
    // 16M 晶振拉不到 120M（120/16=7.5）：整文件停在 HSI 解
    const QString c16 = p.systemClockSource(QStringLiteral("apm32e10x.h"), 16000000u,
                                            QStringLiteral("APM32E103VE"));
    QVERIFY(c16.contains(QStringLiteral("停在 HSI 8 MHz")));
    QVERIFY(!c16.contains(QStringLiteral("RCM->CTRL_B.PLLEN = 1u;")));
}

void TestCoreProfile::cm3apm32e1SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM3Apm32e1Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("apm32e10x.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("SYSTEM_APM32E10X_H")));
}

void TestCoreProfile::cm0swm181IdentityAndCore()
{
    const Domain::CM0Swm181Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm0-swm181"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm0.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_SWM181.h"));
    QCOMPARE(p.maxClockHz(), 48000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDE"));   // SYS_CLKEN_GPIOA..E @0..4

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m0"));
    QVERIFY(proc.fpu.isEmpty());                                  // M0 无 FPU
    QCOMPARE(proc.floatAbi, QStringLiteral("soft"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v6-m/nofp"));  // armv6-m soft-float
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm0swm181EvaluateGate()
{
    const Domain::CM0Swm181Profile p;
    const Domain::CoreSupport swm = p.evaluate(makeCm0Swm181());
    QVERIFY(swm.matches);
    QVERIFY(swm.error.isEmpty());

    // pdsc 无 define 属性：头名或器件名前缀两路都能认
    Domain::DeviceDescriptor viaName = makeCm0Swm181();
    viaName.compileHeader = QStringLiteral("CSL/other.h");
    QVERIFY(p.evaluate(viaName).matches);
    Domain::DeviceDescriptor viaHeader = makeCm0Swm181();
    viaHeader.name = QStringLiteral("SWM181xB");
    QVERIFY(p.evaluate(viaHeader).matches);

    // 同 pack 的其它六系列都不属于本档案（首版收窄到 SWM181 单站）
    Domain::DeviceDescriptor other = makeCm0Swm181();
    other.name = QStringLiteral("SWM190xC");
    other.compileHeader = QStringLiteral("CSL/SWM190/CMSIS/DeviceSupport/SWM190.h");
    QVERIFY(!p.evaluate(other).matches);
    QVERIFY(!p.evaluate(makeF1()).matches);
    QVERIFY(!p.evaluate(makeCm3Gd32f1x0()).matches);
    QVERIFY(!p.evaluate(makeAir001()).matches);

    Domain::DeviceDescriptor overclocked = makeCm0Swm181();
    overclocked.clockHz = 96000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);                       // 系列相符……
    QVERIFY(!oc.error.isEmpty());              // ……但超 48 MHz 不可生成

    Domain::DeviceDescriptor noClock = makeCm0Swm181();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm0swm181GpioInitLines()
{
    const Domain::CM0Swm181Profile p;
    // SWM 结构体式：SYS->CLKEN 开端口时钟、GPIOx->DIR 1bit/pin 定输出方向；
    // 电平/翻转在 GPIOx->DATA（渲染器 swm 分支负责）
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 5, 0x2u);
    QCOMPARE(lines.size(), 3);
    QVERIFY(lines.at(0).contains(QStringLiteral("SYS_CLKEN_GPIOA_Msk")));
    QVERIFY(lines.at(2).contains(QStringLiteral("LED_PORT->DIR |= (1u << 5);")));

    const QStringList other = p.gpioInitLines(QStringLiteral("E"), QStringLiteral("GPIOE"), 0, 0x2u);
    QVERIFY(other.at(0).contains(QStringLiteral("SYS_CLKEN_GPIOE_Msk")));
    QVERIFY(other.at(2).contains(QStringLiteral("GPIOE->DIR |= (1u << 0);")));
}

void TestCoreProfile::cm0swm181UartPlansAndCode()
{
    const Domain::CM0Swm181Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 1);
    QCOMPARE(plans.at(0).name, QStringLiteral("UART0"));
    QCOMPARE(plans.at(0).port, QStringLiteral("GPIOA"));
    QCOMPARE(plans.at(0).txPin, 0);
    QCOMPARE(plans.at(0).rxPin, 1);
    QCOMPARE(plans.at(0).clockBit, QStringLiteral("SYS_CLKEN_UART0_Msk"));

    const Domain::UartCode u = p.uartCode(plans.at(0));
    const QString b = u.baudBody.join(QLatin1Char('\n'));
    // 时钟统一在 SYS->CLKEN（无 APB 分频概念）
    QVERIFY(b.contains(QStringLiteral("SYS->CLKEN |= SYS_CLKEN_GPIOA_Msk;")));
    QVERIFY(b.contains(QStringLiteral("SYS->CLKEN |= SYS_CLKEN_UART0_Msk;")));
    // FUNMUX 任意引脚映射：TXD=101/RXD=100 写 PORTA->FUNMUX0 的 5bit 域
    QVERIFY(b.contains(QStringLiteral("PORTA->FUNMUX0 = (PORTA->FUNMUX0 & ~(0x1Fu << 0)) | ((FUNMUX_UART0_TXD - 100u) << 0);")));
    QVERIFY(b.contains(QStringLiteral("PORTA->FUNMUX0 = (PORTA->FUNMUX0 & ~(0x1Fu << 5)) | ((FUNMUX_UART0_RXD - 100u) << 5);")));
    QVERIFY(b.contains(QStringLiteral("GPIOA->DIR |= (1u << 0);")));
    // BAUDEN@13 必须写 1；官方波特率公式 SystemCoreClock/16/baud - 1
    QVERIFY(b.contains(QStringLiteral("UART0->CTRL |= UART_CTRL_BAUDEN_Msk;")));
    QVERIFY(b.contains(QStringLiteral("((SystemCoreClock / 16u / baud) - 1u) << UART_BAUD_BAUD_Pos")));
    QVERIFY(b.contains(QStringLiteral("UART0->CTRL |= UART_CTRL_EN_Msk;")));
    // 收发同一 DATA 寄存器 + TXIDLE@0 轮询（非 ST 的 TDR/RDR、非 GD 的 TDATA）
    const QString w = u.writeBody.join(QLatin1Char('\n'));
    QVERIFY(w.contains(QStringLiteral("UART0->CTRL & UART_CTRL_TXIDLE_Msk")));
    QVERIFY(w.contains(QStringLiteral("UART0->DATA = (uint8_t)ptr[i];")));
}

void TestCoreProfile::cm0swm181ClockHrc48M()
{
    const Domain::CM0Swm181Profile p;
    // HSE 参数仅留痕：内部 HRC 入口，传 8M 也不改目标频率
    const QString c = p.systemClockSource(QStringLiteral("SWM181.h"), 8000000u,
                                          QStringLiteral("SWM181xC"));
    QVERIFY(c.contains(QStringLiteral("#include \"SWM181.h\"")));
    QVERIFY(c.contains(QStringLiteral("#define MCU_HSE_HZ 8000000u")));
    QVERIFY(c.contains(QStringLiteral("void switchToRC24MHz(void)")));
    QVERIFY(c.contains(QStringLiteral("void switchToRC48MHz(void)")));
    QVERIFY(c.contains(QStringLiteral("(0u << SYS_HRCCR_DBL_Pos)")));
    QVERIFY(c.contains(QStringLiteral("(1u << SYS_HRCCR_DBL_Pos)")));
    QVERIFY(c.contains(QStringLiteral("SYS->CLKSEL |= (1u << SYS_CLKSEL_SYS_Pos);")));
    QVERIFY(c.contains(QStringLiteral("switchToRC48MHz();")));
    QVERIFY(c.contains(QStringLiteral("SYS->LRCCR = (1u << SYS_LRCCR_EN_Pos);")));
    QVERIFY(c.contains(QStringLiteral("for (i = 0; i < 10000u; ++i)")));
    QVERIFY(c.contains(QStringLiteral("? 48000000u : 24000000u")));
    // M0 无 VTOR：SystemInit 不写 SCB，也不碰 ST/GD 的寄存器
    QVERIFY(!c.contains(QStringLiteral("SCB->VTOR")));
    QVERIFY(!c.contains(QStringLiteral("RCC->")));
    QVERIFY(!c.contains(QStringLiteral("RCU_")));
}

void TestCoreProfile::cm0swm181SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM0Swm181Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("SWM181.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t CyclesPerUs;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void switchToRC24MHz(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void switchToRC48MHz(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("__SYSTEM_SWM181_H__")));
}

void TestCoreProfile::cm0swm190IdentityAndCore()
{
    const Domain::CM0Swm190Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm0-swm190"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm0.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_SWM190.h"));
    QCOMPARE(p.maxClockHz(), 64000000u);   // pdsc Dclock（PLL 上限）；首版目标 48M
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDE"));   // CLKEN0 A-D + CLKEN1 E

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m0"));
    QVERIFY(proc.fpu.isEmpty());                                  // M0 无 FPU
    QCOMPARE(proc.floatAbi, QStringLiteral("soft"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v6-m/nofp"));  // armv6-m soft-float
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm0swm190EvaluateGate()
{
    const Domain::CM0Swm190Profile p;
    const Domain::CoreSupport swm = p.evaluate(makeCm0Swm190());
    QVERIFY(swm.matches);
    QVERIFY(swm.error.isEmpty());

    // pdsc 无 define 属性：头名或器件名前缀两路都能认
    Domain::DeviceDescriptor viaName = makeCm0Swm190();
    viaName.compileHeader = QStringLiteral("CSL/other.h");
    QVERIFY(p.evaluate(viaName).matches);
    Domain::DeviceDescriptor viaHeader = makeCm0Swm190();
    viaHeader.name = QStringLiteral("SWM190x9");
    QVERIFY(p.evaluate(viaHeader).matches);

    // 同 pack 的其它系列都不属于本档案（每站只开一个系列）
    Domain::DeviceDescriptor other = makeCm0Swm190();
    other.name = QStringLiteral("SWM181xC");
    other.compileHeader = QStringLiteral("CSL/SWM181/CMSIS/DeviceSupport/SWM181.h");
    QVERIFY(!p.evaluate(other).matches);
    QVERIFY(!p.evaluate(makeF1()).matches);
    QVERIFY(!p.evaluate(makeCm0Swm181()).matches);

    Domain::DeviceDescriptor overclocked = makeCm0Swm190();
    overclocked.clockHz = 96000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);                       // 系列相符……
    QVERIFY(!oc.error.isEmpty());              // ……但超 64 MHz 不可生成

    Domain::DeviceDescriptor noClock = makeCm0Swm190();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm0swm190GpioInitLines()
{
    const Domain::CM0Swm190Profile p;
    // A-D 在 CLKEN0、E 在 CLKEN1；GPIOx->DIR 1bit/pin 定输出方向；
    // 电平/翻转在 GPIOx->ODR（渲染器 swm190 分支负责，非 181 的 DATA）
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 5, 0x2u);
    QCOMPARE(lines.size(), 3);
    QVERIFY(lines.at(0).contains(QStringLiteral("SYS_CLKEN0_GPIOA_Msk")));
    QVERIFY(lines.at(2).contains(QStringLiteral("LED_PORT->DIR |= (1u << 5);")));

    const QStringList other = p.gpioInitLines(QStringLiteral("E"), QStringLiteral("GPIOE"), 0, 0x2u);
    QVERIFY(other.at(0).contains(QStringLiteral("SYS_CLKEN1_GPIOE_Msk")));
    QVERIFY(other.at(2).contains(QStringLiteral("GPIOE->DIR |= (1u << 0);")));
}

void TestCoreProfile::cm0swm190UartPlansAndCode()
{
    const Domain::CM0Swm190Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 1);
    QCOMPARE(plans.at(0).name, QStringLiteral("UART0"));
    QCOMPARE(plans.at(0).port, QStringLiteral("GPIOA"));
    QCOMPARE(plans.at(0).txPin, 1);   // PA1=TX（与 181 的 PA0=TX 相反）
    QCOMPARE(plans.at(0).rxPin, 0);   // PA0=RX
    QCOMPARE(plans.at(0).clockBit, QStringLiteral("SYS_CLKEN0_UART0_Msk"));

    const Domain::UartCode u = p.uartCode(plans.at(0));
    const QString b = u.baudBody.join(QLatin1Char('\n'));
    // 时钟统一在 SYS->CLKEN0（无 APB 分频概念）
    QVERIFY(b.contains(QStringLiteral("SYS->CLKEN0 |= SYS_CLKEN0_GPIOA_Msk;")));
    QVERIFY(b.contains(QStringLiteral("SYS->CLKEN0 |= SYS_CLKEN0_UART0_Msk;")));
    // 官方 PORT_Init 内联展开写 FUNC0/1 的 4bit/pin：PA1=TX func=1、PA0=RX func=1
    // （不调库函数——生成器只产四源，链不到 CSL 的 SWM190_port.c）
    QVERIFY(b.contains(QStringLiteral("PORTA->FUNC0 = (PORTA->FUNC0 & ~(0x0Fu << 4)) | (1u << 4);")));
    QVERIFY(b.contains(QStringLiteral("PORTA->INEN &= ~(1u << 1);")));
    QVERIFY(b.contains(QStringLiteral("PORTA->FUNC0 = (PORTA->FUNC0 & ~(0x0Fu << 0)) | (1u << 0);")));
    QVERIFY(b.contains(QStringLiteral("PORTA->INEN |= (1u << 0);")));
    QVERIFY(b.contains(QStringLiteral("GPIOA->DIR |= (1u << 1);")));
    // BAUDEN@13 必须写 1；BAUD + FRAC 双段（官方公式 SYS_Freq/(16*BAUD+FRAC+1)）
    QVERIFY(b.contains(QStringLiteral("UART0->CTRL |= UART_CTRL_BAUDEN_Msk;")));
    QVERIFY(b.contains(QStringLiteral("((SystemCoreClock / baud) - 1u) / 16u) << UART_BAUD_BAUD_Pos")));
    QVERIFY(b.contains(QStringLiteral("((SystemCoreClock / baud) - 1u) % 16u) << UART_BAUD_FRAC_Pos")));
    QVERIFY(b.contains(QStringLiteral("UART0->CTRL |= UART_CTRL_EN_Msk;")));
    // 收发同一 DATA 寄存器 + TXIDLE@0 轮询
    const QString w = u.writeBody.join(QLatin1Char('\n'));
    QVERIFY(w.contains(QStringLiteral("UART0->CTRL & UART_CTRL_TXIDLE_Msk")));
    QVERIFY(w.contains(QStringLiteral("UART0->DATA = (uint8_t)ptr[i];")));
}

void TestCoreProfile::cm0swm190ClockHrc48M()
{
    const Domain::CM0Swm190Profile p;
    // HSE 参数仅留痕：内部 HRC 入口，传 8M 也不改目标频率
    const QString c = p.systemClockSource(QStringLiteral("SWM190.h"), 8000000u,
                                          QStringLiteral("SWM190xB"));
    QVERIFY(c.contains(QStringLiteral("#include \"SWM190.h\"")));
    QVERIFY(c.contains(QStringLiteral("#define MCU_HSE_HZ 8000000u")));
    QVERIFY(c.contains(QStringLiteral("void switchTo24MHz(void)")));
    QVERIFY(c.contains(QStringLiteral("void switchTo48MHz(void)")));
    QVERIFY(c.contains(QStringLiteral("(0u << SYS_HRCCR_DBL_Pos)")));
    QVERIFY(c.contains(QStringLiteral("(1u << SYS_HRCCR_DBL_Pos)")));
    QVERIFY(c.contains(QStringLiteral("SYS->CLKSEL |= (1u << SYS_CLKSEL_SYS_Pos);")));
    QVERIFY(c.contains(QStringLiteral("switchTo48MHz();")));
    QVERIFY(c.contains(QStringLiteral("SYS->CLKEN0 |= (1u << SYS_CLKEN0_ANAC_Pos);")));
    QVERIFY(c.contains(QStringLiteral("SYS_CLKSEL_CLK_DIVx_Msk")));
    QVERIFY(c.contains(QStringLiteral("? 48000000u : 24000000u")));
    // M0 无重定位寄存器：SystemInit 不写该锚点，也不碰 ST/GD 的寄存器
    QVERIFY(!c.contains(QStringLiteral("SCB->VTOR")));
    QVERIFY(!c.contains(QStringLiteral("RCC->")));
    QVERIFY(!c.contains(QStringLiteral("RCU_")));
}

void TestCoreProfile::cm0swm190SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM0Swm190Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("SWM190.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t CyclesPerUs;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void switchTo24MHz(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void switchTo48MHz(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("__SYSTEM_SWM190_H__")));
}

void TestCoreProfile::cm0swm201IdentityAndCore()
{
    const Domain::CM0Swm201Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm0-swm201"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm0.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_SWM201.h"));
    QCOMPARE(p.maxClockHz(), 60000000u);   // pdsc Dclock = 内部 HRC DBL 上限，首版目标即 60M
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABM"));   // SWM201 只有 A/B/M 三端口

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m0"));
    QVERIFY(proc.fpu.isEmpty());
    QCOMPARE(proc.floatAbi, QStringLiteral("soft"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v6-m/nofp"));
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm0swm201EvaluateGate()
{
    const Domain::CM0Swm201Profile p;
    const Domain::CoreSupport swm = p.evaluate(makeCm0Swm201());
    QVERIFY(swm.matches);
    QVERIFY(swm.error.isEmpty());

    // 头名或器件名前缀两路都能认（compile@header 是共用的 SWM2X1.h，不能认它）
    Domain::DeviceDescriptor viaName = makeCm0Swm201();
    viaName.compileHeader = QStringLiteral("CSL/other.h");
    QVERIFY(p.evaluate(viaName).matches);
    Domain::DeviceDescriptor viaHeader = makeCm0Swm201();
    viaHeader.name = QStringLiteral("SWM201xA");
    QVERIFY(p.evaluate(viaHeader).matches);

    // **共用 CSL 的 SWM211 必须被排除**（每站只开一个系列）——这是本站关键门槛
    Domain::DeviceDescriptor swm211 = makeCm0Swm201();
    swm211.name = QStringLiteral("SWM211x8");
    swm211.compileHeader = QStringLiteral("CSL/SWM2X1/SWM2X1_StdPeriph_Driver/SWM2X1.h");
    QVERIFY(!p.evaluate(swm211).matches);
    Domain::DeviceDescriptor other = makeCm0Swm201();
    other.name = QStringLiteral("SWM190xB");
    other.compileHeader = QStringLiteral("CSL/SWM190/CMSIS/DeviceSupport/SWM190.h");
    QVERIFY(!p.evaluate(other).matches);
    QVERIFY(!p.evaluate(makeCm0Swm181()).matches);
    QVERIFY(!p.evaluate(makeCm0Swm190()).matches);
    QVERIFY(!p.evaluate(makeF1()).matches);

    Domain::DeviceDescriptor overclocked = makeCm0Swm201();
    overclocked.clockHz = 96000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);
    QVERIFY(!oc.error.isEmpty());              // 超 60 MHz 不可生成

    Domain::DeviceDescriptor noClock = makeCm0Swm201();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm0swm201GpioInitLines()
{
    const Domain::CM0Swm201Profile p;
    // A/B/M 全在 CLKEN0（无 CLKEN1）；GPIOx->DIR 1bit/pin 定输出方向；
    // 电平/翻转在 GPIOx->ODR（渲染器 swm201 分支负责）
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 5, 0x2u);
    QCOMPARE(lines.size(), 3);
    QVERIFY(lines.at(0).contains(QStringLiteral("SYS_CLKEN0_GPIOA_Msk")));
    QVERIFY(!lines.at(0).contains(QStringLiteral("CLKEN1")));   // SWM201 无 CLKEN1
    QVERIFY(lines.at(2).contains(QStringLiteral("LED_PORT->DIR |= (1u << 5);")));

    const QStringList mPort = p.gpioInitLines(QStringLiteral("M"), QStringLiteral("GPIOM"), 3, 0x2u);
    QVERIFY(mPort.at(0).contains(QStringLiteral("SYS_CLKEN0_GPIOM_Msk")));
    QVERIFY(mPort.at(2).contains(QStringLiteral("GPIOM->DIR |= (1u << 3);")));
}

void TestCoreProfile::cm0swm201UartPlansAndCode()
{
    const Domain::CM0Swm201Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 1);
    QCOMPARE(plans.at(0).name, QStringLiteral("UART0"));
    QCOMPARE(plans.at(0).port, QStringLiteral("GPIOA"));
    QCOMPARE(plans.at(0).txPin, 1);   // PA1=TX
    QCOMPARE(plans.at(0).rxPin, 0);   // PA0=RX
    QCOMPARE(plans.at(0).clockBit, QStringLiteral("SYS_CLKEN0_UART0_Msk"));

    const Domain::UartCode u = p.uartCode(plans.at(0));
    const QString b = u.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b.contains(QStringLiteral("SYS->CLKEN0 |= SYS_CLKEN0_GPIOA_Msk;")));
    QVERIFY(b.contains(QStringLiteral("SYS->CLKEN0 |= SYS_CLKEN0_UART0_Msk;")));
    // 官方 PORT_Init 内联展开写 FUNC0/1 的 4bit/pin：**func=2**（190 是 1）
    QVERIFY(b.contains(QStringLiteral("PORTA->FUNC0 = (PORTA->FUNC0 & ~(0x0Fu << 4)) | (2u << 4);")));
    QVERIFY(b.contains(QStringLiteral("PORTA->INEN &= ~(1u << 1);")));
    QVERIFY(b.contains(QStringLiteral("PORTA->FUNC0 = (PORTA->FUNC0 & ~(0x0Fu << 0)) | (2u << 0);")));
    QVERIFY(b.contains(QStringLiteral("PORTA->INEN |= (1u << 0);")));
    QVERIFY(b.contains(QStringLiteral("GPIOA->DIR |= (1u << 1);")));
    // BAUD + FRAC 双段；**SWM201 无 BAUDEN**（不能照抄 190 的 BAUDEN 行）
    QVERIFY(!b.contains(QStringLiteral("BAUDEN")));
    QVERIFY(b.contains(QStringLiteral("((SystemCoreClock / baud) - 1u) / 16u) << UART_BAUD_BAUD_Pos")));
    QVERIFY(b.contains(QStringLiteral("((SystemCoreClock / baud) - 1u) % 16u) << UART_BAUD_FRAC_Pos")));
    QVERIFY(b.contains(QStringLiteral("UART0->CTRL |= UART_CTRL_EN_Msk;")));
    const QString w = u.writeBody.join(QLatin1Char('\n'));
    QVERIFY(w.contains(QStringLiteral("UART0->CTRL & UART_CTRL_TXIDLE_Msk")));
    QVERIFY(w.contains(QStringLiteral("UART0->DATA = (uint8_t)ptr[i];")));
}

void TestCoreProfile::cm0swm201ClockHrc60M()
{
    const Domain::CM0Swm201Profile p;
    // HSE 参数仅留痕：内部 HRC 入口，传 8M 也不改目标频率
    const QString c = p.systemClockSource(QStringLiteral("SWM201.h"), 8000000u,
                                          QStringLiteral("SWM201x6"));
    QVERIFY(c.contains(QStringLiteral("#include \"SWM201.h\"")));
    QVERIFY(c.contains(QStringLiteral("#define MCU_HSE_HZ 8000000u")));
    QVERIFY(c.contains(QStringLiteral("void switchTo30MHz(void)")));
    QVERIFY(c.contains(QStringLiteral("void switchTo60MHz(void)")));
    QVERIFY(c.contains(QStringLiteral("(0u << SYS_HRCCR_DBL_Pos)")));
    QVERIFY(c.contains(QStringLiteral("(1u << SYS_HRCCR_DBL_Pos)")));
    QVERIFY(c.contains(QStringLiteral("switchTo60MHz();")));
    QVERIFY(c.contains(QStringLiteral("SYS->CLKEN0 |= (1u << SYS_CLKEN0_ANAC_Pos);")));
    // 官方实锤：>48M 时写 0x4004A010 Flash 适应位（60M 档必需）
    QVERIFY(c.contains(QStringLiteral("0x4004A010u")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock > 48000000u")));
    // 分支表用 0/2/3/4（SWM201 无 PLL case 1）
    QVERIFY(c.contains(QStringLiteral("? 60000000u : 30000000u")));
    // M0 无重定位寄存器
    QVERIFY(!c.contains(QStringLiteral("SCB->VTOR")));
    QVERIFY(!c.contains(QStringLiteral("RCC->")));
    QVERIFY(!c.contains(QStringLiteral("RCU_")));
}

void TestCoreProfile::cm0swm201SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM0Swm201Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("SWM201.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t CyclesPerUs;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void switchTo30MHz(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void switchTo60MHz(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("__SYSTEM_SWM201_H__")));
}

void TestCoreProfile::cm0swm211IdentityAndCore()
{
    const Domain::CM0Swm211Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm0-swm211"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm0.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_SWM211.h"));
    // pdsc Dclock=60M 是官方默认档；90M 是官方描述 "up to 90MHz" 的硬件上限
    QCOMPARE(p.maxClockHz(), 90000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABM"));   // SWM211 只有 A/B/M 三端口

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m0"));
    QVERIFY(proc.fpu.isEmpty());
    QCOMPARE(proc.floatAbi, QStringLiteral("soft"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v6-m/nofp"));
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm0swm211EvaluateGate()
{
    const Domain::CM0Swm211Profile p;
    const Domain::CoreSupport swm = p.evaluate(makeCm0Swm211());
    QVERIFY(swm.matches);
    QVERIFY(swm.error.isEmpty());

    // 头名或器件名前缀两路都能认（compile@header 是共用的 SWM2X1.h，不能认它）
    Domain::DeviceDescriptor viaName = makeCm0Swm211();
    viaName.compileHeader = QStringLiteral("CSL/other.h");
    QVERIFY(p.evaluate(viaName).matches);
    Domain::DeviceDescriptor viaHeader = makeCm0Swm211();
    viaHeader.name = QStringLiteral("SWM211xA");
    QVERIFY(p.evaluate(viaHeader).matches);

    // **共用 CSL 的 SWM201 必须被排除**（每站只开一个系列）——这是本站关键门槛
    Domain::DeviceDescriptor swm201 = makeCm0Swm211();
    swm201.name = QStringLiteral("SWM201x6");
    QVERIFY(!p.evaluate(swm201).matches);
    Domain::DeviceDescriptor other = makeCm0Swm211();
    other.name = QStringLiteral("SWM190xB");
    other.compileHeader = QStringLiteral("CSL/SWM190/CMSIS/DeviceSupport/SWM190.h");
    QVERIFY(!p.evaluate(other).matches);
    QVERIFY(!p.evaluate(makeCm0Swm181()).matches);
    QVERIFY(!p.evaluate(makeCm0Swm190()).matches);
    QVERIFY(!p.evaluate(makeCm0Swm201()).matches);
    QVERIFY(!p.evaluate(makeF1()).matches);

    // 91M 超硬件上限 90M 才拒；pdsc Dclock 60M 在 90M 内放行
    Domain::DeviceDescriptor overclocked = makeCm0Swm211();
    overclocked.clockHz = 91000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);
    QVERIFY(!oc.error.isEmpty());

    Domain::DeviceDescriptor noClock = makeCm0Swm211();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm0swm211GpioInitLines()
{
    const Domain::CM0Swm211Profile p;
    // A/B/M 全在 CLKEN0（211 的 CLKEN1 只有 IOFILT/BTIMR/QEI，模板用不到）；
    // GPIOx->DIR 1bit/pin 定输出方向；电平/翻转在 GPIOx->ODR（渲染器 swm211 分支负责）
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 5, 0x2u);
    QCOMPARE(lines.size(), 3);
    QVERIFY(lines.at(0).contains(QStringLiteral("SYS_CLKEN0_GPIOA_Msk")));
    QVERIFY(!lines.at(0).contains(QStringLiteral("CLKEN1")));   // 模板只碰 CLKEN0
    QVERIFY(lines.at(2).contains(QStringLiteral("LED_PORT->DIR |= (1u << 5);")));

    const QStringList mPort = p.gpioInitLines(QStringLiteral("M"), QStringLiteral("GPIOM"), 3, 0x2u);
    QVERIFY(mPort.at(0).contains(QStringLiteral("SYS_CLKEN0_GPIOM_Msk")));
    QVERIFY(mPort.at(2).contains(QStringLiteral("GPIOM->DIR |= (1u << 3);")));
}

void TestCoreProfile::cm0swm211UartPlansAndCode()
{
    const Domain::CM0Swm211Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 1);
    QCOMPARE(plans.at(0).name, QStringLiteral("UART0"));
    QCOMPARE(plans.at(0).port, QStringLiteral("GPIOA"));
    QCOMPARE(plans.at(0).txPin, 1);   // PA1=TX
    QCOMPARE(plans.at(0).rxPin, 0);   // PA0=RX
    QCOMPARE(plans.at(0).clockBit, QStringLiteral("SYS_CLKEN0_UART0_Msk"));

    const Domain::UartCode u = p.uartCode(plans.at(0));
    const QString b = u.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b.contains(QStringLiteral("SYS->CLKEN0 |= SYS_CLKEN0_GPIOA_Msk;")));
    QVERIFY(b.contains(QStringLiteral("SYS->CLKEN0 |= SYS_CLKEN0_UART0_Msk;")));
    // 官方 PORT_Init 内联展开写 FUNC0/1 的 4bit/pin：**func=3**（190 是 1、201 是 2）
    QVERIFY(b.contains(QStringLiteral("PORTA->FUNC0 = (PORTA->FUNC0 & ~(0x0Fu << 4)) | (3u << 4);")));
    QVERIFY(b.contains(QStringLiteral("PORTA->INEN &= ~(1u << 1);")));
    QVERIFY(b.contains(QStringLiteral("PORTA->FUNC0 = (PORTA->FUNC0 & ~(0x0Fu << 0)) | (3u << 0);")));
    QVERIFY(b.contains(QStringLiteral("PORTA->INEN |= (1u << 0);")));
    QVERIFY(b.contains(QStringLiteral("GPIOA->DIR |= (1u << 1);")));
    // BAUD + FRAC 双段；**SWM211 无 BAUDEN**（不能照抄 190 的 BAUDEN 行）
    QVERIFY(!b.contains(QStringLiteral("BAUDEN")));
    QVERIFY(b.contains(QStringLiteral("((SystemCoreClock / baud) - 1u) / 16u) << UART_BAUD_BAUD_Pos")));
    QVERIFY(b.contains(QStringLiteral("((SystemCoreClock / baud) - 1u) % 16u) << UART_BAUD_FRAC_Pos")));
    QVERIFY(b.contains(QStringLiteral("UART0->CTRL |= UART_CTRL_EN_Msk;")));
    const QString w = u.writeBody.join(QLatin1Char('\n'));
    QVERIFY(w.contains(QStringLiteral("UART0->CTRL & UART_CTRL_TXIDLE_Msk")));
    QVERIFY(w.contains(QStringLiteral("UART0->DATA = (uint8_t)ptr[i];")));
}

void TestCoreProfile::cm0swm211ClockPll60M()
{
    const Domain::CM0Swm211Profile p;
    // HSE 参数仅留痕：PLL 源固定内部 HRC 12M，传 8M 也不改目标频率
    const QString c = p.systemClockSource(QStringLiteral("SWM211.h"), 8000000u,
                                          QStringLiteral("SWM211x8"));
    QVERIFY(c.contains(QStringLiteral("#include \"SWM211.h\"")));
    QVERIFY(c.contains(QStringLiteral("#define MCU_HSE_HZ 8000000u")));
    // 官方默认 SYS_CLK_PLL：switchTo12MHz + PLLInit（INDIV=3/FBDIV=30/OUTDIV=÷8 → 60M）
    QVERIFY(c.contains(QStringLiteral("void switchTo12MHz(void)")));
    QVERIFY(c.contains(QStringLiteral("void PLLInit(void)")));
    QVERIFY(c.contains(QStringLiteral("SYS->PLLLOCK")));
    QVERIFY(c.contains(QStringLiteral("(1u << SYS_PLLCR_INSEL_Pos)")));
    QVERIFY(c.contains(QStringLiteral("(1u << SYS_CLKSEL_CLK_Pos);   /* CLK <= PLL */")));
    QVERIFY(c.contains(QStringLiteral("switchTo12MHz();")));
    QVERIFY(c.contains(QStringLiteral("PLLInit();")));
    QVERIFY(c.contains(QStringLiteral("SYS->CLKEN0 |= (1u << SYS_CLKEN0_ANAC_Pos);")));
    // 官方 SystemInit 前半：BACKUP[3] HRC trim 恢复（未命名保留寄存器照抄）
    QVERIFY(c.contains(QStringLiteral("SYS->BACKUP[3]")));
    QVERIFY(c.contains(QStringLiteral("&SYS->HRCCR + 8u")));
    // 官方 SystemInit 后半：FMC Cache 清/开 + PORTB 上下拉修正 + PGACR CHIPID trim
    QVERIFY(c.contains(QStringLiteral("FMC->CACHE")));
    QVERIFY(c.contains(QStringLiteral("PORTB->PULLD")));
    QVERIFY(c.contains(QStringLiteral("SYS->PGACR")));
    QVERIFY(c.contains(QStringLiteral("SYS->CHIPID[3]")));
    // Flash 适应走 ROM IAP（与 201 直写 0x4004A010 完全不同）
    QVERIFY(c.contains(QStringLiteral("0x110004C1u")));
    QVERIFY(c.contains(QStringLiteral("0x0B11FFACu")));
    QVERIFY(c.contains(QStringLiteral("0x89241u")));
    QVERIFY(c.contains(QStringLiteral("0x8A241u")));
    QVERIFY(!c.contains(QStringLiteral("0x4004A010u")));
    // 分支表 case 1 = PLL（201 没有 case 1）
    QVERIFY(c.contains(QStringLiteral("SYS_PLLCR_INSEL_Msk) ? 12000000u : MCU_HSE_HZ")));
    // M0 无重定位寄存器
    QVERIFY(!c.contains(QStringLiteral("SCB->VTOR")));
    QVERIFY(!c.contains(QStringLiteral("RCC->")));
    QVERIFY(!c.contains(QStringLiteral("RCU_")));
}

void TestCoreProfile::cm0swm211SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM0Swm211Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("SWM211.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t CyclesPerUs;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void switchTo12MHz(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void PLLInit(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("__SYSTEM_SWM211_H__")));
}

void TestCoreProfile::cm0swm260IdentityAndCore()
{
    const Domain::CM0Swm260Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm0-swm260"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm0.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_SWM260.h"));
    // pdsc Dclock=64M 即档案上限（官方默认档 48M HRC DBL，硬件上限走 PLL/XTAL）
    QCOMPARE(p.maxClockHz(), 64000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCD"));   // SWM260 有 A/B/C/D 四端口

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m0"));
    QVERIFY(proc.fpu.isEmpty());
    QCOMPARE(proc.floatAbi, QStringLiteral("soft"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v6-m/nofp"));
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm0swm260EvaluateGate()
{
    const Domain::CM0Swm260Profile p;
    const Domain::CoreSupport swm = p.evaluate(makeCm0Swm260());
    QVERIFY(swm.matches);
    QVERIFY(swm.error.isEmpty());

    // 头名或器件名前缀两路都能认（SWM260.h 自足，两路本来就是同一系列）
    Domain::DeviceDescriptor viaName = makeCm0Swm260();
    viaName.compileHeader = QStringLiteral("CSL/other.h");
    QVERIFY(p.evaluate(viaName).matches);
    Domain::DeviceDescriptor viaHeader = makeCm0Swm260();
    viaHeader.name = QStringLiteral("SWM260xC");
    QVERIFY(p.evaluate(viaHeader).matches);

    // **其它 SWM 家族必须被排除**（每站只开一个系列）——这是本站关键门槛
    Domain::DeviceDescriptor other = makeCm0Swm260();
    other.name = QStringLiteral("SWM190xB");
    other.compileHeader = QStringLiteral("CSL/SWM190/CMSIS/DeviceSupport/SWM190.h");
    QVERIFY(!p.evaluate(other).matches);
    QVERIFY(!p.evaluate(makeCm0Swm181()).matches);
    QVERIFY(!p.evaluate(makeCm0Swm190()).matches);
    QVERIFY(!p.evaluate(makeCm0Swm201()).matches);
    QVERIFY(!p.evaluate(makeCm0Swm211()).matches);
    QVERIFY(!p.evaluate(makeF1()).matches);

    // 65M 超档案上限 64M 才提示；pdsc Dclock 64M 放行无错
    Domain::DeviceDescriptor overclocked = makeCm0Swm260();
    overclocked.clockHz = 65000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);
    QVERIFY(!oc.error.isEmpty());

    Domain::DeviceDescriptor noClock = makeCm0Swm260();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm0swm260GpioInitLines()
{
    const Domain::CM0Swm260Profile p;
    // A/B/C/D 全在 CLKEN0 @0..3；GPIOx->DIR 1bit/pin 定输出方向；
    // 电平/翻转在 GPIOx->ODR（渲染器 swm260 分支负责）
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 5, 0x2u);
    QCOMPARE(lines.size(), 3);
    QVERIFY(lines.at(0).contains(QStringLiteral("SYS_CLKEN0_GPIOA_Msk")));
    QVERIFY(!lines.at(0).contains(QStringLiteral("CLKEN1")));   // 模板只碰 CLKEN0
    QVERIFY(lines.at(2).contains(QStringLiteral("LED_PORT->DIR |= (1u << 5);")));

    const QStringList dPort = p.gpioInitLines(QStringLiteral("D"), QStringLiteral("GPIOD"), 3, 0x2u);
    QVERIFY(dPort.at(0).contains(QStringLiteral("SYS_CLKEN0_GPIOD_Msk")));
    QVERIFY(dPort.at(2).contains(QStringLiteral("GPIOD->DIR |= (1u << 3);")));
}

void TestCoreProfile::cm0swm260UartPlansAndCode()
{
    const Domain::CM0Swm260Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 1);
    QCOMPARE(plans.at(0).name, QStringLiteral("UART0"));
    QCOMPARE(plans.at(0).port, QStringLiteral("GPIOD"));   // UART0 不在 PA0/PA1！
    QCOMPARE(plans.at(0).txPin, 4);   // PORTD PIN4=TX（func=1）
    QCOMPARE(plans.at(0).rxPin, 5);   // PORTD PIN5=RX（func=1）
    QCOMPARE(plans.at(0).clockBit, QStringLiteral("SYS_CLKEN0_UART0_Msk"));

    const Domain::UartCode u = p.uartCode(plans.at(0));
    const QString b = u.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b.contains(QStringLiteral("SYS->CLKEN0 |= SYS_CLKEN0_GPIOD_Msk;")));
    QVERIFY(b.contains(QStringLiteral("SYS->CLKEN0 |= SYS_CLKEN0_UART0_Msk;")));
    // 官方 PORT_Init 内联展开写 FUNC0 的 4bit/pin：**func=1**（PIN4/PIN5 < PIN8）
    QVERIFY(b.contains(QStringLiteral("PORTD->FUNC0 = (PORTD->FUNC0 & ~(0x0Fu << 16)) | (1u << 16);")));
    QVERIFY(b.contains(QStringLiteral("PORTD->INEN &= ~(1u << 4);")));
    QVERIFY(b.contains(QStringLiteral("PORTD->FUNC0 = (PORTD->FUNC0 & ~(0x0Fu << 20)) | (1u << 20);")));
    QVERIFY(b.contains(QStringLiteral("PORTD->INEN |= (1u << 5);")));
    QVERIFY(b.contains(QStringLiteral("GPIOD->DIR |= (1u << 4);")));
    // **BAUDEN@13 必须写 1**（官方 UART_Init 实锤，同 190；201/211 无此位）
    QVERIFY(b.contains(QStringLiteral("UART0->CTRL |= UART_CTRL_BAUDEN_Msk;")));
    // BAUD 无 FRAC 纯整数分频（官方公式 SystemCoreClock/16/baud - 1）
    QVERIFY(!b.contains(QStringLiteral("UART_BAUD_FRAC")));
    QVERIFY(b.contains(QStringLiteral("(SystemCoreClock / 16u / baud - 1u) << UART_BAUD_BAUD_Pos")));
    QVERIFY(b.contains(QStringLiteral("UART0->CTRL |= UART_CTRL_EN_Msk;")));
    const QString w = u.writeBody.join(QLatin1Char('\n'));
    QVERIFY(w.contains(QStringLiteral("UART0->CTRL & UART_CTRL_TXIDLE_Msk")));
    QVERIFY(w.contains(QStringLiteral("UART0->DATA = (uint8_t)ptr[i];")));
}

void TestCoreProfile::cm0swm260Clock48M()
{
    const Domain::CM0Swm260Profile p;
    // HSE 参数仅留痕：时钟源固定内部 HRC（DBL 档），传 8M 也不改目标频率
    const QString c = p.systemClockSource(QStringLiteral("SWM260.h"), 8000000u,
                                          QStringLiteral("SWM260xB"));
    QVERIFY(c.contains(QStringLiteral("#include \"SWM260.h\"")));
    QVERIFY(c.contains(QStringLiteral("#define MCU_HSE_HZ 8000000u")));
    // 官方默认 SYS_CLK_48MHz：switchTo24/48MHz 双档（HRC DBL@1）
    QVERIFY(c.contains(QStringLiteral("void switchTo24MHz(void)")));
    QVERIFY(c.contains(QStringLiteral("void switchTo48MHz(void)")));
    QVERIFY(c.contains(QStringLiteral("(1u << SYS_HRCCR_DBL_Pos);   /* HRC = 48 MHz */")));
    QVERIFY(c.contains(QStringLiteral("(1u << SYS_CLKSEL_SYS_Pos);   /* SYSCLK <= HRC */")));
    QVERIFY(c.contains(QStringLiteral("switchTo48MHz();")));
    QVERIFY(c.contains(QStringLiteral("SYS->CLKEN0 |= (1u << SYS_CLKEN0_ANAC_Pos);")));
    // 官方 update 分支表：CLK@2 3bit（case 1=PLL 首版不走 default 兜底）
    QVERIFY(c.contains(QStringLiteral("(SYS->CLKSEL & SYS_CLKSEL_CLK_Msk) >> SYS_CLKSEL_CLK_Pos")));
    // Flash 适应**直写** 0x4004A010（同 201，非 211 的 ROM IAP）
    QVERIFY(c.contains(QStringLiteral("0x4004A010u")));
    QVERIFY(c.contains(QStringLiteral("(2u << 16)")));
    QVERIFY(!c.contains(QStringLiteral("0x110004C1u")));
    // 无 211 的 SystemInit 全套（BACKUP/PGACR/FMC Cache/PLLInit）
    QVERIFY(!c.contains(QStringLiteral("SYS->BACKUP")));
    QVERIFY(!c.contains(QStringLiteral("SYS->PGACR")));
    QVERIFY(!c.contains(QStringLiteral("FMC->CACHE")));
    QVERIFY(!c.contains(QStringLiteral("void PLLInit(void)")));
    // M0 无重定位寄存器
    QVERIFY(!c.contains(QStringLiteral("SCB->VTOR")));
    QVERIFY(!c.contains(QStringLiteral("RCC->")));
    QVERIFY(!c.contains(QStringLiteral("RCU_")));
}

void TestCoreProfile::cm0swm260SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM0Swm260Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("SWM260.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t CyclesPerUs;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void switchTo24MHz(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void switchTo48MHz(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("__SYSTEM_SWM260_H__")));
}

void TestCoreProfile::cm4swm320IdentityAndCore()
{
    const Domain::CM4Swm320Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm4-swm320"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm4.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_SWM320.h"));
    // pdsc Dclock=120M 即官方默认档（120M PLL）
    QCOMPARE(p.maxClockHz(), 120000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCMNP"));   // SWM320 有 A/B/C/M/N/P 六端口

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m4"));
    QVERIFY(proc.fpu.isEmpty());                             // **M4 无 FPU**（首个 soft M4）
    QCOMPARE(proc.floatAbi, QStringLiteral("soft"));
    // GCC 10.3 实测：-mcpu=cortex-m4 -mfloat-abi=soft → thumb/v7e-m/nofp
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v7e-m/nofp"));
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm4swm320EvaluateGate()
{
    const Domain::CM4Swm320Profile p;
    const Domain::CoreSupport swm = p.evaluate(makeCm4Swm320());
    QVERIFY(swm.matches);
    QVERIFY(swm.error.isEmpty());

    // 头名或器件名前缀两路都能认
    Domain::DeviceDescriptor viaName = makeCm4Swm320();
    viaName.compileHeader = QStringLiteral("CSL/other.h");
    QVERIFY(p.evaluate(viaName).matches);
    Domain::DeviceDescriptor viaHeader = makeCm4Swm320();
    viaHeader.name = QStringLiteral("SWM320xE");
    QVERIFY(p.evaluate(viaHeader).matches);

    // **其它 SWM 家族必须被排除**（每站只开一个系列）——这是本站关键门槛
    Domain::DeviceDescriptor other = makeCm4Swm320();
    other.name = QStringLiteral("SWM260xB");
    other.compileHeader = QStringLiteral("CSL/SWM260/CMSIS/DeviceSupport/SWM260.h");
    QVERIFY(!p.evaluate(other).matches);
    QVERIFY(!p.evaluate(makeCm0Swm181()).matches);
    QVERIFY(!p.evaluate(makeCm0Swm190()).matches);
    QVERIFY(!p.evaluate(makeCm0Swm201()).matches);
    QVERIFY(!p.evaluate(makeCm0Swm211()).matches);
    QVERIFY(!p.evaluate(makeCm0Swm260()).matches);
    QVERIFY(!p.evaluate(makeF1()).matches);
    QVERIFY(!p.evaluate(makeF4()).matches);

    // 121M 超档案上限 120M 才提示；pdsc Dclock 120M 放行无错
    Domain::DeviceDescriptor overclocked = makeCm4Swm320();
    overclocked.clockHz = 121000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);
    QVERIFY(!oc.error.isEmpty());

    Domain::DeviceDescriptor noClock = makeCm4Swm320();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm4swm320GpioInitLines()
{
    const Domain::CM4Swm320Profile p;
    // A/B/C/M/N/P 全在 CLKEN 单寄存器；GPIOx->DIR 定输出方向；
    // 电平/翻转在 GPIOx->DATA（读写合一，渲染器 swm320 分支归 DATA）
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 0, 0x2u);
    QCOMPARE(lines.size(), 3);
    QVERIFY(lines.at(0).contains(QStringLiteral("SYS_CLKEN0_GPIOA_Msk")) == false);
    QVERIFY(lines.at(0).contains(QStringLiteral("SYS_CLKEN_GPIOA_Msk")));   // 无 CLKEN0 后缀
    QVERIFY(!lines.at(0).contains(QStringLiteral("CLKEN1")));   // 模板只碰 CLKEN 单寄存器
    QVERIFY(lines.at(2).contains(QStringLiteral("LED_PORT->DIR |= (1u << 0);")));

    const QStringList mPort = p.gpioInitLines(QStringLiteral("M"), QStringLiteral("GPIOM"), 3, 0x2u);
    QVERIFY(mPort.at(0).contains(QStringLiteral("SYS_CLKEN_GPIOM_Msk")));
    QVERIFY(mPort.at(2).contains(QStringLiteral("GPIOM->DIR |= (1u << 3);")));
}

void TestCoreProfile::cm4swm320UartPlansAndCode()
{
    const Domain::CM4Swm320Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 1);
    QCOMPARE(plans.at(0).name, QStringLiteral("UART0"));
    QCOMPARE(plans.at(0).port, QStringLiteral("GPIOA"));   // FUNMUX 约定 PA0=RX/PA1=TX
    QCOMPARE(plans.at(0).txPin, 1);
    QCOMPARE(plans.at(0).rxPin, 0);
    QCOMPARE(plans.at(0).clockBit, QStringLiteral("SYS_CLKEN_UART0_Msk"));

    const Domain::UartCode u = p.uartCode(plans.at(0));
    const QString b = u.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b.contains(QStringLiteral("SYS->CLKEN |= SYS_CLKEN_GPIOA_Msk;")));
    QVERIFY(b.contains(QStringLiteral("SYS->CLKEN |= SYS_CLKEN_UART0_Msk;")));
    // **FUNMUX 机制**（PORT 单例 + SEL 2bit/pin + MUX0 5bit/pin，非 M0 家族的 FUNC0/1）
    QVERIFY(b.contains(QStringLiteral("PORT->PORTA_SEL = (PORT->PORTA_SEL & ~(0x03u << 2)) | (1u << 2);")));
    QVERIFY(b.contains(QStringLiteral("PORT->PORTA_MUX0 = (PORT->PORTA_MUX0 & ~(0x1Fu << 5)) | (0u << 5);")));
    QVERIFY(b.contains(QStringLiteral("PORT->PORTA_INEN |= (1u << 0);")));
    QVERIFY(!b.contains(QStringLiteral("PORTA->FUNC0")));   // M0 家族的 FUNC0/1 机制不得出现
    QVERIFY(b.contains(QStringLiteral("GPIOA->DIR |= (1u << 1);")));
    // **BAUDEN@13 必须写 1** + BAUD 无 FRAC 纯整数分频（同 260 公式）
    QVERIFY(b.contains(QStringLiteral("UART0->CTRL |= UART_CTRL_BAUDEN_Msk;")));
    QVERIFY(!b.contains(QStringLiteral("UART_BAUD_FRAC")));
    QVERIFY(b.contains(QStringLiteral("(SystemCoreClock / 16u / baud - 1u) << UART_BAUD_BAUD_Pos")));
    QVERIFY(b.contains(QStringLiteral("UART0->CTRL |= UART_CTRL_EN_Msk;")));
    const QString w = u.writeBody.join(QLatin1Char('\n'));
    QVERIFY(w.contains(QStringLiteral("UART0->CTRL & UART_CTRL_TXIDLE_Msk")));
    QVERIFY(w.contains(QStringLiteral("UART0->DATA = (uint8_t)ptr[i];")));
}

void TestCoreProfile::cm4swm320ClockPll120M()
{
    const Domain::CM4Swm320Profile p;
    // HSE 参数仅留痕：PLL 源固定内部 HRC 20M，传 8M 也不改目标频率
    const QString c = p.systemClockSource(QStringLiteral("SWM320.h"), 8000000u,
                                          QStringLiteral("SWM320xC"));
    QVERIFY(c.contains(QStringLiteral("#include \"SWM320.h\"")));
    QVERIFY(c.contains(QStringLiteral("#define MCU_HSE_HZ 8000000u")));
    // 官方默认 SYS_CLK_PLL：switchCLK_PLL + PLLInit（IN_DIV=5/FB_DIV=60/OUTDIV=÷8 → 120M）
    QVERIFY(c.contains(QStringLiteral("void switchCLK_PLL(void)")));
    QVERIFY(c.contains(QStringLiteral("void PLLInit(void)")));
    QVERIFY(c.contains(QStringLiteral("SYS->PLLLOCK")));
    QVERIFY(c.contains(QStringLiteral("(1u << SYS_PLLCR_INSEL_Pos)")));
    QVERIFY(c.contains(QStringLiteral("(1u << SYS_CLKSEL_LFCK_Pos)")));
    QVERIFY(c.contains(QStringLiteral("SYS_CLKSEL_SYS_Msk")));   // SYS=0（LFCK 路径）
    QVERIFY(c.contains(QStringLiteral("SYS->CLKDIV & SYS_CLKDIV_SYS_Msk")));   // update 的 ÷2 分支
    // **M4 有重定位寄存器**：SystemInit 写 VTOR 锚点（与 M0 档案的关键差异）
    QVERIFY(c.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")));
    QVERIFY(c.contains(QStringLiteral("SYS->CLKEN |= (1u << SYS_CLKEN_ANAC_Pos);")));
    // Flash 适应走 **ROM IAP 四档**（320 专属 0x11000681，每档独立参数对）
    QVERIFY(c.contains(QStringLiteral("0x11000681u")));
    QVERIFY(c.contains(QStringLiteral("0xabf41f25u")));
    QVERIFY(c.contains(QStringLiteral("0xabf42929u")));
    QVERIFY(c.contains(QStringLiteral("0xabf8524du")));
    QVERIFY(c.contains(QStringLiteral("0xabfc7a6eu")));
    QVERIFY(!c.contains(QStringLiteral("0x110004C1u")));   // 211 的 IAP 地址不得回灌
    QVERIFY(!c.contains(QStringLiteral("0x4004A010u")));  // 201/260 的直写不得回灌
    // 320 的 PLLDIV 位布局（FBDIV@0/INDIV@16/OUTDIV@24）
    QVERIFY(c.contains(QStringLiteral("(5u << SYS_PLLDIV_INDIV_Pos)")));
    QVERIFY(c.contains(QStringLiteral("(60u << SYS_PLLDIV_FBDIV_Pos)")));
    QVERIFY(c.contains(QStringLiteral("(0u << SYS_PLLDIV_OUTDIV_Pos)")));
    QVERIFY(!c.contains(QStringLiteral("SCB->VTOR = 0u")));
    QVERIFY(!c.contains(QStringLiteral("RCC->")));
    QVERIFY(!c.contains(QStringLiteral("RCU_")));
}

void TestCoreProfile::cm4swm320SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM4Swm320Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("SWM320.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t CyclesPerUs;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void switchCLK_PLL(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void PLLInit(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("__SYSTEM_SWM320_H__")));
}

void TestCoreProfile::cm33swm341IdentityAndCore()
{
    const Domain::CM33Swm341Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm33-swm341"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm33.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_SWM341.h"));
    // 官方 "up to 140MHz" 硬件上限；pdsc Dclock=120M 即官方默认档
    QCOMPARE(p.maxClockHz(), 140000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDEMN"));   // 七口（E 在 CLKEN1）

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m33"));
    // **CM33+DSP+SP_FPU**（首个带 FPU 的 SWM 站）——走 cm33-l5/u5/h5 同体系
    QCOMPARE(proc.fpu, QStringLiteral("fpv5-sp-d16"));
    QCOMPARE(proc.floatAbi, QStringLiteral("hard"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v8-m.main+fp/hard"));
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm33swm341EvaluateGate()
{
    const Domain::CM33Swm341Profile p;
    const Domain::CoreSupport swm = p.evaluate(makeCm33Swm341());
    QVERIFY(swm.matches);
    QVERIFY(swm.error.isEmpty());

    // 头名或器件名前缀两路都能认
    Domain::DeviceDescriptor viaName = makeCm33Swm341();
    viaName.compileHeader = QStringLiteral("CSL/other.h");
    QVERIFY(p.evaluate(viaName).matches);
    Domain::DeviceDescriptor viaHeader = makeCm33Swm341();
    viaHeader.name = QStringLiteral("SWM341xX");
    QVERIFY(p.evaluate(viaHeader).matches);

    // **其它 SWM 家族必须被排除**（每站只开一个系列）
    Domain::DeviceDescriptor other = makeCm33Swm341();
    other.name = QStringLiteral("SWM320xC");
    other.compileHeader = QStringLiteral("CSL/SWM320/CMSIS/DeviceSupport/SWM320.h");
    QVERIFY(!p.evaluate(other).matches);
    QVERIFY(!p.evaluate(makeCm0Swm181()).matches);
    QVERIFY(!p.evaluate(makeCm0Swm190()).matches);
    QVERIFY(!p.evaluate(makeCm0Swm201()).matches);
    QVERIFY(!p.evaluate(makeCm0Swm211()).matches);
    QVERIFY(!p.evaluate(makeCm0Swm260()).matches);
    QVERIFY(!p.evaluate(makeCm4Swm320()).matches);
    QVERIFY(!p.evaluate(makeF1()).matches);
    QVERIFY(!p.evaluate(makeF4()).matches);

    // 超 140M 才提示；pdsc Dclock 120M 放行无错
    Domain::DeviceDescriptor overclocked = makeCm33Swm341();
    overclocked.clockHz = 141000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);
    QVERIFY(!oc.error.isEmpty());

    Domain::DeviceDescriptor noClock = makeCm33Swm341();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm33swm341GpioInitLines()
{
    const Domain::CM33Swm341Profile p;
    // A/B/C/D/M/N 在 CLKEN0，E 在 CLKEN1（双门控）；DIR 定输出方向，
    // 电平/翻转在 GPIOx->ODR（渲染器 swm341 分支归 ODR，同 190/201/211/260）
    const QStringList lines = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("LED_PORT"), 0, 0x2u);
    QCOMPARE(lines.size(), 3);
    QVERIFY(lines.at(0).contains(QStringLiteral("SYS_CLKEN0_GPIOA_Msk")));
    QVERIFY(!lines.at(0).contains(QStringLiteral("CLKEN1")));
    QVERIFY(lines.at(2).contains(QStringLiteral("LED_PORT->DIR |= (1u << 0);")));

    const QStringList ePort = p.gpioInitLines(QStringLiteral("E"), QStringLiteral("GPIOE"), 5, 0x2u);
    QVERIFY(ePort.at(0).contains(QStringLiteral("SYS_CLKEN1_GPIOE_Msk")));
    QVERIFY(ePort.at(2).contains(QStringLiteral("GPIOE->DIR |= (1u << 5);")));
}

void TestCoreProfile::cm33swm341UartPlansAndCode()
{
    const Domain::CM33Swm341Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 1);
    QCOMPARE(plans.at(0).name, QStringLiteral("UART0"));
    QCOMPARE(plans.at(0).port, QStringLiteral("GPIOA"));
    // 官方 PA12=RX / PA13=TX func=1（不同于 190/201/211 的 PA0/PA1）
    QCOMPARE(plans.at(0).txPin, 13);
    QCOMPARE(plans.at(0).rxPin, 12);
    QCOMPARE(plans.at(0).clockBit, QStringLiteral("SYS_CLKEN0_UART0_Msk"));

    const Domain::UartCode u = p.uartCode(plans.at(0));
    const QString b = u.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b.contains(QStringLiteral("SYS->CLKEN0 |= SYS_CLKEN0_GPIOA_Msk;")));
    QVERIFY(b.contains(QStringLiteral("SYS->CLKEN0 |= SYS_CLKEN0_UART0_Msk;")));
    // FUNC0/1 4bit/pin（PA12/PA13 ≥ PIN8 → FUNC1 段），固定 func=1
    QVERIFY(b.contains(QStringLiteral("PORTA->FUNC1 = (PORTA->FUNC1 & ~(0x0Fu << 20)) | (1u << 20);")));
    QVERIFY(b.contains(QStringLiteral("PORTA->FUNC1 = (PORTA->FUNC1 & ~(0x0Fu << 16)) | (1u << 16);")));
    QVERIFY(b.contains(QStringLiteral("PORTA->INEN |= (1u << 12);")));
    QVERIFY(b.contains(QStringLiteral("GPIOA->DIR |= (1u << 13);")));
    // BAUD/FRAC 双段（同 201/211）+ **无波特率使能位**（异于 190/260/320）
    QVERIFY(b.contains(QStringLiteral("UART_BAUD_FRAC_Msk")));
    QVERIFY(!b.contains(QStringLiteral("UART_CTRL_BAUDEN_Msk")));
    QVERIFY(b.contains(QStringLiteral("((SystemCoreClock / baud) - 1u) / 16u")));
    QVERIFY(b.contains(QStringLiteral("UART0->CTRL |= UART_CTRL_EN_Msk;")));
    const QString w = u.writeBody.join(QLatin1Char('\n'));
    QVERIFY(w.contains(QStringLiteral("UART0->CTRL & UART_CTRL_TXIDLE_Msk")));
    QVERIFY(w.contains(QStringLiteral("UART0->DATA = (uint8_t)ptr[i];")));
}

void TestCoreProfile::cm33swm341ClockPll120M()
{
    const Domain::CM33Swm341Profile p;
    // HSE 参数仅留痕：PLL 源固定内部 HRC 20M，传 8M 也不改目标频率
    const QString c = p.systemClockSource(QStringLiteral("SWM341.h"), 8000000u,
                                          QStringLiteral("SWM341xE"));
    QVERIFY(c.contains(QStringLiteral("#include \"SWM341.h\"")));
    QVERIFY(c.contains(QStringLiteral("#define MCU_HSE_HZ 8000000u")));
    // 120M PLL：官方 switchToPLL/PLLInit 同款（HRC 20M IN5/FB60/OUT÷8）
    QVERIFY(c.contains(QStringLiteral("void switchToPLL(uint32_t div8)")));
    QVERIFY(c.contains(QStringLiteral("void PLLInit(void)")));
    QVERIFY(c.contains(QStringLiteral("SYS->PLLLOCK")));
    QVERIFY(c.contains(QStringLiteral("(1u << SYS_PLLCR_INSEL_Pos)")));
    QVERIFY(c.contains(QStringLiteral("SYS_CLKSEL_CLK_Msk")));
    QVERIFY(c.contains(QStringLiteral("(5u << SYS_PLLDIV_INDIV_Pos)")));
    QVERIFY(c.contains(QStringLiteral("(60u << SYS_PLLDIV_FBDIV_Pos)")));
    // ROM IAP 三参数五档（341 专属 0x11000431，flag 0x0B11FFAC）
    QVERIFY(c.contains(QStringLiteral("0x11000431u")));
    QVERIFY(c.contains(QStringLiteral("0x0B11FFACu")));
    QVERIFY(c.contains(QStringLiteral("flash_param_at_xMHz(150u)")));
    // CM33 有 VTOR + FPU CPACR（与 M0/M4 档案的关键差异）
    QVERIFY(c.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")));
    QVERIFY(c.contains(QStringLiteral("SCB->CPACR |= ((3UL << 20U) | (3UL << 22U));")));
    QVERIFY(c.contains(QStringLiteral("SYS_CLKEN0_ANAC_Pos")));
}

void TestCoreProfile::cm33swm341SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM33Swm341Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("SWM341.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t CyclesPerUs;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void switchTo20MHz(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void PLLInit(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("__SYSTEM_SWM341_H__")));
}

void TestCoreProfile::cm33l5IdentityAndCore()
{
    const Domain::CM33L5Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm33-l5"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm33.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_stm32l5xx.h"));
    QCOMPARE(p.maxClockHz(), 110000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDEFGH"));   // L552ZE LQFP144 A~H

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m33"));
    QCOMPARE(proc.fpu, QStringLiteral("fpv5-sp-d16"));          // M33 单精度 FPU（路线图指定）
    QCOMPARE(proc.floatAbi, QStringLiteral("hard"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v8-m.main+fp/hard"));  // 离线真编译验证
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm33l5EvaluateGate()
{
    const Domain::CM33L5Profile p;
    const Domain::CoreSupport l5 = p.evaluate(makeL5());
    QVERIFY(l5.matches);
    QVERIFY(l5.error.isEmpty());

    // 头不认识时 define 兜底（STM32L5 前缀：STM32L552xx/STM32L562xx）
    Domain::DeviceDescriptor viaDefine = makeL5();
    viaDefine.compileHeader = QStringLiteral("Drivers/CMSIS/other.h");
    QVERIFY(p.evaluate(viaDefine).matches);

    QVERIFY(!p.evaluate(makeF1()).matches);
    QVERIFY(!p.evaluate(makeF2()).matches);
    QVERIFY(!p.evaluate(makeF4()).matches);
    QVERIFY(!p.evaluate(makeF7()).matches);
    QVERIFY(!p.evaluate(makeH7()).matches);
    QVERIFY(!p.evaluate(makeF0()).matches);
    QVERIFY(!p.evaluate(makeG0()).matches);
    QVERIFY(!p.evaluate(makeC0()).matches);
    QVERIFY(!p.evaluate(makeAir001()).matches);
    QVERIFY(!p.evaluate(makeGd32E23()).matches);

    Domain::DeviceDescriptor overclocked = makeL5();
    overclocked.clockHz = 120000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);                       // 系列相符……
    QVERIFY(!oc.error.isEmpty());              // ……但超 110 MHz 不可生成

    Domain::DeviceDescriptor noClock = makeL5();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm33l5GpioInitLines()
{
    const Domain::CM33L5Profile p;
    // L5 端口时钟在 AHB2ENR（非 F4 的 AHB1ENR / G0 的 IOPENR / F0 的 AHBENR）；
    // MODER 位域与 F4 同代（复用 cm4_f4_pins.h）
    const QStringList lines = p.gpioInitLines(QStringLiteral("B"), QStringLiteral("LED_PORT"), 13, 0x2u);
    QCOMPARE(lines.size(), 4);
    QVERIFY(lines.at(0).contains(QStringLiteral("RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN;")));
    QVERIFY(lines.at(2).contains(
        QStringLiteral("LED_PORT->MODER = (LED_PORT->MODER & ~(0x3u << 26)) | (0x1 << 26);")));
    QVERIFY(lines.at(3).contains(QStringLiteral("LED_PORT->OTYPER &= ~(0x1u << 13);")));

    const QStringList other = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("GPIOA"), 0, 0x2u);
    QVERIFY(other.at(0).contains(QStringLiteral("RCC_AHB2ENR_GPIOAEN")));
}

void TestCoreProfile::cm33l5UartPlansAndCode()
{
    const Domain::CM33L5Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    // 官方 HAL gpio_ex.h 实盘：USART1 PA9/PA10 AF7、USART2 PA2/PA3 AF3
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QCOMPARE(plans.at(0).txPin, 9);
    QCOMPARE(plans.at(0).rxPin, 10);
    QCOMPARE(plans.at(0).af, 7u);
    QVERIFY(!plans.at(0).onApb1);              // USART1 挂 APB2
    QCOMPARE(plans.at(1).name, QStringLiteral("USART2"));
    QCOMPARE(plans.at(1).txPin, 2);
    QCOMPARE(plans.at(1).rxPin, 3);
    QCOMPARE(plans.at(1).af, 3u);              // AF3（非 G0 的 AF1）
    QVERIFY(plans.at(1).onApb1);               // USART2 挂 APB1

    const Domain::UartCode u2 = p.uartCode(plans.at(1));
    const QString b2 = u2.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b2.contains(QStringLiteral("RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;")));
    QVERIFY(b2.contains(QStringLiteral("RCC->APB1ENR1 |= RCC_APB1ENR1_USART2EN;")));
    QVERIFY(b2.contains(QStringLiteral("GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(0xFu << 8)) | (0x3 << 8);")));
    // 双 APB：USART2 按 PPRE1@8 读分频（非 G0 的单 PPRE@12）
    QVERIFY(b2.contains(QStringLiteral("const uint32_t ppre = (RCC->CFGR >> 8) & 0x7u;")));
    QVERIFY(b2.contains(QStringLiteral("USART2->BRR = (pclk + baud / 2u) / baud;")));
    QVERIFY(b2.contains(QStringLiteral("USART2->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;")));
    // 裸 TXE@7（G0 是 TXE_TXFNF 合并位），写 TDR
    const QString w2 = u2.writeBody.join(QLatin1Char('\n'));
    QVERIFY(w2.contains(QStringLiteral("USART2->ISR & USART_ISR_TXE")));
    QVERIFY(w2.contains(QStringLiteral("USART2->TDR = (uint8_t)ptr[i];")));

    const Domain::UartCode u1 = p.uartCode(plans.at(0));
    const QString b1 = u1.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("RCC->APB2ENR |= RCC_APB2ENR_USART1EN;")));
    QVERIFY(b1.contains(QStringLiteral("const uint32_t ppre = (RCC->CFGR >> 12) & 0x7u;")));  // PPRE2@12
    QVERIFY(b1.contains(QStringLiteral("(0x7 << 4)")));   // PA9 AF7 在 AFR[1]（pin>=8）
}

void TestCoreProfile::cm33l5ClockPll110M()
{
    const Domain::CM33L5Profile p;
    // REG 固定档：MSI 4M ÷1 ×55 ÷2 = 110 MHz（官方 stm32l5xx_helper.c 达标解）
    const QString c = p.systemClockSource(QStringLiteral("stm32l5xx.h"), 8000000u, QString());
    QVERIFY(c.contains(QStringLiteral("#include \"stm32l5xx.h\"")));
    QVERIFY(c.contains(QStringLiteral("uint32_t SystemCoreClock = 4000000u;")));
    // TrustZone 关闭态：RCC/FLASH/PWR 别名到 _NS（device header 未定义 CMSE=3）
    QVERIFY(c.contains(QStringLiteral("非安全区")));
    // M33 FPU：CPACR CP10/CP11 全访问 + VTOR
    QVERIFY(c.contains(QStringLiteral("SCB->CPACR |= ((3UL << 20U) | (3UL << 22U));")));
    QVERIFY(c.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")));
    // VOS Range 0：PWR 时钟 APB1ENR1@28 + VOS 清零 + VOSF 等待
    QVERIFY(c.contains(QStringLiteral("RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;")));
    QVERIFY(c.contains(QStringLiteral("PWR->CR1 &= ~PWR_CR1_VOS;")));
    QVERIFY(c.contains(QStringLiteral("PWR->SR2 & PWR_SR2_VOSF")));
    // PLL 三方向编码：M-1 / N 直接值 / (R/2)-1（非 G0 的 R-1）
    QVERIFY(c.contains(QStringLiteral("RCC_PLLCFGR_PLLSRC_0")));
    QVERIFY(c.contains(QStringLiteral("(0u << RCC_PLLCFGR_PLLM_Pos)")));
    QVERIFY(c.contains(QStringLiteral("(55u << RCC_PLLCFGR_PLLN_Pos)")));
    QVERIFY(c.contains(QStringLiteral("(0u << RCC_PLLCFGR_PLLR_Pos)")));
    QVERIFY(c.contains(QStringLiteral("RCC_PLLCFGR_PLLREN")));
    // 两段式：3WS → 5WS、AHB DIV2(0x8) → DIV1(0)；L5 无 PRFTEN
    QVERIFY(c.contains(QStringLiteral("FLASH->ACR = FLASH_ACR_LATENCY_3WS;")));
    QVERIFY(c.contains(QStringLiteral("FLASH->ACR = FLASH_ACR_LATENCY_5WS;")));
    QVERIFY(!c.contains(QStringLiteral("FLASH_ACR_PRFTEN")));
    QVERIFY(c.contains(QStringLiteral("(0x8u << RCC_CFGR_HPRE_Pos)")));
    // SW=PLL（CFGR_SW 4 值编码字面值 3u）+ SWS 等 0x3
    QVERIFY(c.contains(QStringLiteral("| 0x3u;")));
    QVERIFY(c.contains(QStringLiteral("(0x3u << RCC_CFGR_SWS_Pos)")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 110000000u;")));
    // 降级：PLL 没锁 / 没切过去 → 切回 MSI 4 MHz（M56）
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed = 1u;")));
    QVERIFY(c.contains(QStringLiteral("RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW_Msk);")));  // 超时写回 MSI
    // M48：DBGMCU（非 G0 的 DBG），成员 APB1FZR1 带 R
    QVERIFY(c.contains(QStringLiteral("DBGMCU->APB1FZR1 |= DBGMCU_APB1FZR1_DBG_WWDG_STOP;")));
}

void TestCoreProfile::cm33l5SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM33L5Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("stm32l5xx.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("SYSTEM_STM32L5XX_H")));
}

void TestCoreProfile::cm33u5IdentityAndCore()
{
    const Domain::CM33U5Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm33-u5"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm33.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_stm32u5xx.h"));
    QCOMPARE(p.maxClockHz(), 160000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDEFGHI"));   // U575ZI LQFP144 A~I

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m33"));
    QCOMPARE(proc.fpu, QStringLiteral("fpv5-sp-d16"));          // M33 单精度 FPU（路线图指定）
    QCOMPARE(proc.floatAbi, QStringLiteral("hard"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v8-m.main+fp/hard"));  // 离线真编译验证
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm33u5EvaluateGate()
{
    const Domain::CM33U5Profile p;
    const Domain::CoreSupport u5 = p.evaluate(makeU5());
    QVERIFY(u5.matches);
    QVERIFY(u5.error.isEmpty());

    // 头不认识时 define 兜底（STM32U5 前缀：STM32U575xx/STM32U585xx）
    Domain::DeviceDescriptor viaDefine = makeU5();
    viaDefine.compileHeader = QStringLiteral("Drivers/CMSIS/other.h");
    QVERIFY(p.evaluate(viaDefine).matches);

    QVERIFY(!p.evaluate(makeF1()).matches);
    QVERIFY(!p.evaluate(makeF2()).matches);
    QVERIFY(!p.evaluate(makeF4()).matches);
    QVERIFY(!p.evaluate(makeF7()).matches);
    QVERIFY(!p.evaluate(makeH7()).matches);
    QVERIFY(!p.evaluate(makeF0()).matches);
    QVERIFY(!p.evaluate(makeG0()).matches);
    QVERIFY(!p.evaluate(makeC0()).matches);
    QVERIFY(!p.evaluate(makeAir001()).matches);
    QVERIFY(!p.evaluate(makeGd32E23()).matches);
    QVERIFY(!p.evaluate(makeL5()).matches);
    QVERIFY(!p.evaluate(makeH5()).matches);

    Domain::DeviceDescriptor overclocked = makeU5();
    overclocked.clockHz = 200000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);                       // 系列相符……
    QVERIFY(!oc.error.isEmpty());              // ……但超 160 MHz 不可生成

    Domain::DeviceDescriptor noClock = makeU5();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm33u5GpioInitLines()
{
    const Domain::CM33U5Profile p;
    // U5 端口时钟在 AHB2ENR1（非 L5 的 AHB2ENR / F4 的 AHB1ENR / G0 的 IOPENR）；
    // MODER 位域与 F4 同代（复用 cm4_f4_pins.h）
    const QStringList lines = p.gpioInitLines(QStringLiteral("B"), QStringLiteral("LED_PORT"), 13, 0x2u);
    QCOMPARE(lines.size(), 4);
    QVERIFY(lines.at(0).contains(QStringLiteral("RCC->AHB2ENR1 |= RCC_AHB2ENR1_GPIOBEN;")));
    QVERIFY(lines.at(2).contains(
        QStringLiteral("LED_PORT->MODER = (LED_PORT->MODER & ~(0x3u << 26)) | (0x1 << 26);")));
    QVERIFY(lines.at(3).contains(QStringLiteral("LED_PORT->OTYPER &= ~(0x1u << 13);")));

    const QStringList other = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("GPIOA"), 0, 0x2u);
    QVERIFY(other.at(0).contains(QStringLiteral("RCC_AHB2ENR1_GPIOAEN")));
}

void TestCoreProfile::cm33u5UartPlansAndCode()
{
    const Domain::CM33U5Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    // 官方 HAL gpio_ex.h 实盘：USART1 PA9/PA10 AF7、USART2 PA2/PA3 AF3（同 L5）
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QCOMPARE(plans.at(0).txPin, 9);
    QCOMPARE(plans.at(0).rxPin, 10);
    QCOMPARE(plans.at(0).af, 7u);
    QVERIFY(!plans.at(0).onApb1);              // USART1 挂 APB2
    QCOMPARE(plans.at(1).name, QStringLiteral("USART2"));
    QCOMPARE(plans.at(1).txPin, 2);
    QCOMPARE(plans.at(1).rxPin, 3);
    QCOMPARE(plans.at(1).af, 3u);
    QVERIFY(plans.at(1).onApb1);               // USART2 挂 APB1

    const Domain::UartCode u2 = p.uartCode(plans.at(1));
    const QString b2 = u2.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b2.contains(QStringLiteral("RCC->AHB2ENR1 |= RCC_AHB2ENR1_GPIOAEN;")));
    QVERIFY(b2.contains(QStringLiteral("RCC->APB1ENR1 |= RCC_APB1ENR1_USART2EN;")));
    QVERIFY(b2.contains(QStringLiteral("GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(0xFu << 8)) | (0x3 << 8);")));
    // 双 APB：U5 分频在 CFGR2（PPRE1@4，L5 是 CFGR@8）
    QVERIFY(b2.contains(QStringLiteral("const uint32_t ppre = (RCC->CFGR2 >> 4) & 0x7u;")));
    QVERIFY(b2.contains(QStringLiteral("USART2->BRR = (pclk + baud / 2u) / baud;")));
    QVERIFY(b2.contains(QStringLiteral("USART2->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;")));
    // 裸 TXE@7（同 L5/F7，G0 是 TXE_TXFNF 合并位），写 TDR
    const QString w2 = u2.writeBody.join(QLatin1Char('\n'));
    QVERIFY(w2.contains(QStringLiteral("USART2->ISR & USART_ISR_TXE")));
    QVERIFY(w2.contains(QStringLiteral("USART2->TDR = (uint8_t)ptr[i];")));

    const Domain::UartCode u1 = p.uartCode(plans.at(0));
    const QString b1 = u1.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("RCC->APB2ENR |= RCC_APB2ENR_USART1EN;")));
    QVERIFY(b1.contains(QStringLiteral("const uint32_t ppre = (RCC->CFGR2 >> 8) & 0x7u;")));  // PPRE2@8
    QVERIFY(b1.contains(QStringLiteral("(0x7 << 4)")));   // PA9 AF7 在 AFR[1]（pin>=8）
}

void TestCoreProfile::cm33u5ClockPll160M()
{
    const Domain::CM33U5Profile p;
    // REG 固定档：HSI 16M ÷1 ×10 ÷1 = 160 MHz（ST 社区 CubeMX 生成代码同款）
    const QString c = p.systemClockSource(QStringLiteral("stm32u5xx.h"), 8000000u, QString());
    QVERIFY(c.contains(QStringLiteral("#include \"stm32u5xx.h\"")));
    QVERIFY(c.contains(QStringLiteral("uint32_t SystemCoreClock = 4000000u;")));
    // TrustZone 关闭态：RCC/FLASH/PWR 别名到 _NS（device header 未定义 CMSE=3）
    QVERIFY(c.contains(QStringLiteral("非安全区")));
    // M33 FPU：CPACR CP10/CP11 全访问 + VTOR
    QVERIFY(c.contains(QStringLiteral("SCB->CPACR |= ((3UL << 20U) | (3UL << 22U));")));
    QVERIFY(c.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")));
    // 电压 SCALE1：PWR 时钟 AHB3ENR + VOSR.VOS=SCALE1 + SVMSR ACTVOSRDY
    QVERIFY(c.contains(QStringLiteral("RCC->AHB3ENR |= RCC_AHB3ENR_PWREN;")));
    QVERIFY(c.contains(QStringLiteral("PWR->VOSR = (PWR->VOSR & ~PWR_VOSR_VOS)")));
    QVERIFY(c.contains(QStringLiteral("PWR_VOSR_VOS_0 | PWR_VOSR_VOS_1")));
    QVERIFY(c.contains(QStringLiteral("PWR->SVMSR & PWR_SVMSR_ACTVOSRDY")));
    // H7 家族式三输出 PLL1：M-1 / N-1 / R-1（非 L5 的 N 直接/(R/2)-1）
    QVERIFY(c.contains(QStringLiteral("RCC_PLL1CFGR_PLL1SRC_1")));
    QVERIFY(c.contains(QStringLiteral("RCC_PLL1CFGR_PLL1MBOOST_1")));
    QVERIFY(c.contains(QStringLiteral("RCC_PLL1CFGR_PLL1REN")));
    QVERIFY(c.contains(QStringLiteral("(0u << RCC_PLL1CFGR_PLL1M_Pos)")));
    QVERIFY(c.contains(QStringLiteral("(9u << RCC_PLL1DIVR_PLL1N_Pos)")));
    QVERIFY(c.contains(QStringLiteral("(0u << RCC_PLL1DIVR_PLL1R_Pos)")));
    QVERIFY(c.contains(QStringLiteral("RCC->CR |= RCC_CR_PLL1ON;")));
    QVERIFY(c.contains(QStringLiteral("RCC_CR_PLL1RDY")));
    // FLASH 有 PRFTEN（L5 无）、单段 LATENCY_4WS（非 L5 的 3WS→5WS）
    QVERIFY(c.contains(QStringLiteral("FLASH_ACR_LATENCY_4WS")));
    QVERIFY(c.contains(QStringLiteral("FLASH_ACR_PRFTEN")));
    // CFGR1/CFGR2 分离：SW=PLL(3) 在 CFGR1、PPRE 在 CFGR2（L5 是单 CFGR）
    QVERIFY(c.contains(QStringLiteral("RCC->CFGR2 = (RCC->CFGR2 &")));
    QVERIFY(c.contains(QStringLiteral("RCC_CFGR2_PPRE2_Msk")));
    QVERIFY(c.contains(QStringLiteral("RCC->CFGR1 = (RCC->CFGR1 & ~RCC_CFGR1_SW_Msk)")));
    QVERIFY(c.contains(QStringLiteral("(3u << RCC_CFGR1_SWS_Pos)")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 160000000u;")));
    // 降级：PLL 没锁 / 没切过去 → 切回 MSI 4 MHz（M56）
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed = 1u;")));
    QVERIFY(c.contains(QStringLiteral("RCC->CFGR1 = (RCC->CFGR1 & ~RCC_CFGR1_SW_Msk);")));
    // M48：DBGMCU（非 G0 的 DBG），成员 APB1FZR1 带 R
    QVERIFY(c.contains(QStringLiteral("DBGMCU->APB1FZR1 |= DBGMCU_APB1FZR1_DBG_WWDG_STOP;")));
}

void TestCoreProfile::cm33u5SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM33U5Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("stm32u5xx.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("SYSTEM_STM32U5XX_H")));
}

void TestCoreProfile::cm33h5IdentityAndCore()
{
    const Domain::CM33H5Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm33-h5"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm33.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_stm32h5xx.h"));
    QCOMPARE(p.maxClockHz(), 250000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDEFGHI"));   // H563ZI LQFP144 A~I

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m33"));
    QCOMPARE(proc.fpu, QStringLiteral("fpv5-sp-d16"));          // M33 单精度 FPU（路线图指定）
    QCOMPARE(proc.floatAbi, QStringLiteral("hard"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v8-m.main+fp/hard"));  // 离线真编译验证
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm33h5EvaluateGate()
{
    const Domain::CM33H5Profile p;
    const Domain::CoreSupport h5 = p.evaluate(makeH5());
    QVERIFY(h5.matches);
    QVERIFY(h5.error.isEmpty());

    // 头不认识时 define 兜底（STM32H5 前缀：STM32H563xx/STM32H573xx）
    Domain::DeviceDescriptor viaDefine = makeH5();
    viaDefine.compileHeader = QStringLiteral("Drivers/CMSIS/other.h");
    QVERIFY(p.evaluate(viaDefine).matches);

    QVERIFY(!p.evaluate(makeF1()).matches);
    QVERIFY(!p.evaluate(makeF2()).matches);
    QVERIFY(!p.evaluate(makeF4()).matches);
    QVERIFY(!p.evaluate(makeF7()).matches);
    QVERIFY(!p.evaluate(makeH7()).matches);
    QVERIFY(!p.evaluate(makeF0()).matches);
    QVERIFY(!p.evaluate(makeG0()).matches);
    QVERIFY(!p.evaluate(makeC0()).matches);
    QVERIFY(!p.evaluate(makeAir001()).matches);
    QVERIFY(!p.evaluate(makeGd32E23()).matches);
    QVERIFY(!p.evaluate(makeL5()).matches);
    QVERIFY(!p.evaluate(makeU5()).matches);

    Domain::DeviceDescriptor overclocked = makeH5();
    overclocked.clockHz = 300000000u;
    const Domain::CoreSupport oc = p.evaluate(overclocked);
    QVERIFY(oc.matches);                       // 系列相符……
    QVERIFY(!oc.error.isEmpty());              // ……但超 250 MHz 不可生成

    Domain::DeviceDescriptor noClock = makeH5();
    noClock.clockHz = 0;
    QVERIFY(p.evaluate(noClock).error.isEmpty());
}

void TestCoreProfile::cm33h5GpioInitLines()
{
    const Domain::CM33H5Profile p;
    // H5 端口时钟在 AHB2ENR（非 U5 的 AHB2ENR1 / F4 的 AHB1ENR / G0 的 IOPENR）；
    // MODER 位域与 F4 同代（复用 cm4_f4_pins.h）
    const QStringList lines = p.gpioInitLines(QStringLiteral("B"), QStringLiteral("LED_PORT"), 13, 0x2u);
    QCOMPARE(lines.size(), 4);
    QVERIFY(lines.at(0).contains(QStringLiteral("RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN;")));
    QVERIFY(lines.at(2).contains(
        QStringLiteral("LED_PORT->MODER = (LED_PORT->MODER & ~(0x3u << 26)) | (0x1 << 26);")));
    QVERIFY(lines.at(3).contains(QStringLiteral("LED_PORT->OTYPER &= ~(0x1u << 13);")));

    const QStringList other = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("GPIOA"), 0, 0x2u);
    QVERIFY(other.at(0).contains(QStringLiteral("RCC_AHB2ENR_GPIOAEN")));
}

void TestCoreProfile::cm33h5UartPlansAndCode()
{
    const Domain::CM33H5Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 2);
    // 官方 HAL gpio_ex.h 实盘：USART1 PA9/PA10 AF7、USART2 PA2/PA3 AF7（U5 的 USART2 是 AF3）
    QCOMPARE(plans.at(0).name, QStringLiteral("USART1"));
    QCOMPARE(plans.at(0).txPin, 9);
    QCOMPARE(plans.at(0).rxPin, 10);
    QCOMPARE(plans.at(0).af, 7u);
    QVERIFY(!plans.at(0).onApb1);              // USART1 挂 APB2
    QCOMPARE(plans.at(1).name, QStringLiteral("USART2"));
    QCOMPARE(plans.at(1).txPin, 2);
    QCOMPARE(plans.at(1).rxPin, 3);
    QCOMPARE(plans.at(1).af, 7u);
    QVERIFY(plans.at(1).onApb1);               // USART2 挂 APB1

    const Domain::UartCode u2 = p.uartCode(plans.at(1));
    const QString b2 = u2.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b2.contains(QStringLiteral("RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;")));
    QVERIFY(b2.contains(QStringLiteral("RCC->APB1LENR |= RCC_APB1LENR_USART2EN;")));
    QVERIFY(b2.contains(QStringLiteral("GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(0xFu << 8)) | (0x7 << 8);")));
    // 双 APB：H5 分频在 CFGR2（PPRE1@4，同 U5）
    QVERIFY(b2.contains(QStringLiteral("const uint32_t ppre = (RCC->CFGR2 >> 4) & 0x7u;")));
    QVERIFY(b2.contains(QStringLiteral("USART2->BRR = (pclk + baud / 2u) / baud;")));
    QVERIFY(b2.contains(QStringLiteral("USART2->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;")));
    // 裸 TXE@7（同 U5/L5/F7），写 TDR
    const QString w2 = u2.writeBody.join(QLatin1Char('\n'));
    QVERIFY(w2.contains(QStringLiteral("USART2->ISR & USART_ISR_TXE")));
    QVERIFY(w2.contains(QStringLiteral("USART2->TDR = (uint8_t)ptr[i];")));

    const Domain::UartCode u1 = p.uartCode(plans.at(0));
    const QString b1 = u1.baudBody.join(QLatin1Char('\n'));
    QVERIFY(b1.contains(QStringLiteral("RCC->APB2ENR |= RCC_APB2ENR_USART1EN;")));
    QVERIFY(b1.contains(QStringLiteral("const uint32_t ppre = (RCC->CFGR2 >> 8) & 0x7u;")));  // PPRE2@8
    QVERIFY(b1.contains(QStringLiteral("(0x7 << 4)")));   // PA9 AF7 在 AFR[1]（pin>=8）
}

void TestCoreProfile::cm33h5ClockPll250M()
{
    const Domain::CM33H5Profile p;
    // REG 固定档：HSE 25M ÷5（M 直接）×100（N-1=99）÷2（P-1） = 250 MHz
    const QString c = p.systemClockSource(QStringLiteral("stm32h5xx.h"), 25000000u, QString());
    QVERIFY(c.contains(QStringLiteral("#include \"stm32h5xx.h\"")));
    QVERIFY(c.contains(QStringLiteral("uint32_t SystemCoreClock = 64000000u;")));  // 复位 HSI 64M
    // TrustZone 关闭态：RCC/FLASH/PWR 别名到 _NS
    QVERIFY(c.contains(QStringLiteral("非安全区")));
    // M33 FPU：CPACR CP10/CP11 全访问 + VTOR
    QVERIFY(c.contains(QStringLiteral("SCB->CPACR |= ((3UL << 20U) | (3UL << 22U));")));
    QVERIFY(c.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")));
    // 电压 SCALE0：H5 无 PWR 时钟使能（无 AHB3ENR），直接写 VOSCR.VOS + VOSSR ACTVOSRDY
    QVERIFY(!c.contains(QStringLiteral("RCC->AHB3ENR")));
    QVERIFY(c.contains(QStringLiteral("PWR->VOSCR = (PWR->VOSCR & ~PWR_VOSCR_VOS)")));
    QVERIFY(c.contains(QStringLiteral("PWR_VOSCR_VOS_0 | PWR_VOSCR_VOS_1")));
    QVERIFY(c.contains(QStringLiteral("PWR->VOSSR & PWR_VOSSR_ACTVOSRDY")));
    // PLL1：M 直接写 5（U5 写 M-1）、N-1=99、P-1=1（U5 走 R）、HSE=11b、VCOSEL WIDE
    QVERIFY(c.contains(QStringLiteral("RCC_PLL1CFGR_PLL1SRC_0 | RCC_PLL1CFGR_PLL1SRC_1")));
    QVERIFY(c.contains(QStringLiteral("RCC_PLL1CFGR_PLL1VCOSEL_Pos")));
    QVERIFY(c.contains(QStringLiteral("(5u << RCC_PLL1CFGR_PLL1M_Pos)")));
    QVERIFY(c.contains(QStringLiteral("(99u << RCC_PLL1DIVR_PLL1N_Pos)")));
    QVERIFY(c.contains(QStringLiteral("(1u << RCC_PLL1DIVR_PLL1P_Pos)")));
    QVERIFY(c.contains(QStringLiteral("RCC_PLL1CFGR_PLL1PEN")));
    QVERIFY(!c.contains(QStringLiteral("RCC_PLL1CFGR_PLL1REN")));
    QVERIFY(c.contains(QStringLiteral("RCC_CR_HSEON")));
    QVERIFY(c.contains(QStringLiteral("RCC->CR |= RCC_CR_PLL1ON;")));
    QVERIFY(c.contains(QStringLiteral("RCC_CR_PLL1RDY")));
    // FLASH LATENCY_5WS（U5 是 4WS）+ PRFTEN
    QVERIFY(c.contains(QStringLiteral("FLASH_ACR_LATENCY_5WS")));
    QVERIFY(c.contains(QStringLiteral("FLASH_ACR_PRFTEN")));
    // CFGR1/CFGR2 分离：H5 有 PPRE3@12（U5 无）
    QVERIFY(c.contains(QStringLiteral("RCC->CFGR2 = (RCC->CFGR2 &")));
    QVERIFY(c.contains(QStringLiteral("RCC_CFGR2_PPRE3_Msk")));
    QVERIFY(c.contains(QStringLiteral("RCC->CFGR1 = (RCC->CFGR1 & ~RCC_CFGR1_SW_Msk)")));
    QVERIFY(c.contains(QStringLiteral("(3u << RCC_CFGR1_SWS_Pos)")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 250000000u;")));
    // 降级：PLL 没锁 / 没切过去 → 切回 HSI 64 MHz（M56）
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed = 1u;")));
    QVERIFY(c.contains(QStringLiteral("RCC->CFGR1 = (RCC->CFGR1 & ~RCC_CFGR1_SW_Msk);")));
    // M48：DBGMCU（非 G0 的 DBG），成员 APB1FZR1 带 R
    QVERIFY(c.contains(QStringLiteral("DBGMCU->APB1FZR1 |= DBGMCU_APB1FZR1_DBG_WWDG_STOP;")));
}

void TestCoreProfile::cm33h5SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM33H5Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("stm32h5xx.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("SYSTEM_STM32H5XX_H")));
}

void TestCoreProfile::cm7f7IdentityAndCore()
{
    const Domain::CM7F7Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm7-f7"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm7.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_stm32f7xx.h"));
    QCOMPARE(p.maxClockHz(), 216000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDEFG"));

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m7"));
    QCOMPARE(proc.fpu, QStringLiteral("fpv5-d16"));   // M7 DP FPU
    QCOMPARE(proc.floatAbi, QStringLiteral("hard"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v7e-m+dp/hard"));   // 本机 gcc-12.3 multilib 实存
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm7f7EvaluateGate()
{
    const Domain::CM7F7Profile p;
    const Domain::CoreSupport f7 = p.evaluate(makeF7());
    QVERIFY(f7.matches);
    QVERIFY(f7.error.isEmpty());

    // define 风格（STM32F746xx，混合大小写）也认
    Domain::DeviceDescriptor defOnly = makeF7();
    defOnly.compileHeader = QStringLiteral("Other/stm32foo.h");
    QVERIFY(p.evaluate(defOnly).matches);

    // 与 F1/F2/F4 在 define 第 7 字符互斥：F1/F2/F4 器件不属于 F7 档案
    QVERIFY(!p.evaluate(makeF2()).matches);
    QVERIFY(!p.evaluate(makeF4()).matches);
    QVERIFY(!p.evaluate(makeF1()).matches);
    QVERIFY(!p.evaluate(makeAir001()).matches);

    // 超上限 → matches 但给 error
    Domain::DeviceDescriptor overclocked = makeF7();
    overclocked.clockHz = 300000000u;
    const Domain::CoreSupport over = p.evaluate(overclocked);
    QVERIFY(over.matches);
    QVERIFY(!over.error.isEmpty());
}

void TestCoreProfile::cm7f7GpioInitLines()
{
    const Domain::CM7F7Profile p;
    // 与 F4 同代位域（离线真编译实验实锤）：AHB1ENR + MODER=01 + OTYPER 推挽
    const QStringList lines = p.gpioInitLines(QStringLiteral("B"), QStringLiteral("GPIOB"), 0, 0x2u);
    QVERIFY(lines.contains(QStringLiteral("    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;")));
    QVERIFY(lines.contains(QStringLiteral("    GPIOB->MODER = (GPIOB->MODER & ~(0x3u << 0)) | (0x1 << 0);")));
    QVERIFY(lines.contains(QStringLiteral("    GPIOB->OTYPER &= ~(0x1u << 0);   /* 推挽 */")));
}

void TestCoreProfile::cm7f7UartPlansAndCode()
{
    const Domain::CM7F7Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 3);
    QVERIFY(plans[0].onApb1 == false);   // USART1 在 APB2
    QVERIFY(plans[1].onApb1 == true);    // USART2 在 APB1

    const Domain::UartCode code = p.uartCode(plans[0]);
    // BRR 按 CFGR 实际分频位换算（审核问题 7，F1/F2/F4 同坑）
    QVERIFY(code.baudBody.contains(QStringLiteral("    const uint32_t ppre2 = (RCC->CFGR >> 13) & 0x7u;")));
    // F7 新式寄存器（离线真编译实验实锤的差异）：ISR/TDR，非 F4 的 SR/DR
    QVERIFY(code.writeBody.contains(QStringLiteral("        while ((USART1->ISR & USART_ISR_TXE) == 0u) {")));
    QVERIFY(code.writeBody.contains(QStringLiteral("        USART1->TDR = (uint8_t)ptr[i];")));
    QVERIFY(!code.writeBody.contains(QStringLiteral("USART1->SR")));
    QVERIFY(!code.writeBody.contains(QStringLiteral("USART1->DR")));
    // GPIO 复用与 F4 同代
    QVERIFY(code.baudBody.contains(QStringLiteral("    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;")));
    QVERIFY(code.baudBody.contains(QStringLiteral("    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;")));
}

void TestCoreProfile::cm7f7ClockPll216M()
{
    const Domain::CM7F7Profile p;
    // HSE 8 MHz：÷M=4 ×N=216 ÷P=2 → 216 MHz（VCO 432），APB1÷4（54）、APB2÷2（108）
    const QString c = p.systemClockSource(QStringLiteral("stm32f7xx.h"), 8000000u, QString());
    QVERIFY(c.contains(QStringLiteral("#include \"stm32f7xx.h\"")));
    QVERIFY(c.contains(QStringLiteral("RCC->PLLCFGR = 4u | (216u << 6) | RCC_PLLCFGR_PLLSRC_HSE | (9u << 24);")));
    QVERIFY(c.contains(QStringLiteral("RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE2_DIV2 | RCC_CFGR_PPRE1_DIV4")));
    QVERIFY(c.contains(QStringLiteral("FLASH_ACR_LATENCY_6WS")));
    QVERIFY(c.contains(QStringLiteral("FLASH_ACR_PRFTEN | FLASH_ACR_ARTEN")));
    // F7 无 ICEN/DCEN 位名（离线真编译实验的差异清单，负断言不会撞注释：注释写的是中文"无 ICEN/DCEN 位名"）
    QVERIFY(!c.contains(QStringLiteral("FLASH_ACR_ICEN")));
    QVERIFY(!c.contains(QStringLiteral("FLASH_ACR_DCEN")));
    // 216 MHz 必须升压：PWR CR1（非 F4 的 CR）VOS Scale 1，且先开 APB1 的 PWR 时钟
    QVERIFY(c.contains(QStringLiteral("RCC->APB1ENR |= RCC_APB1ENR_PWREN;")));
    QVERIFY(c.contains(QStringLiteral("PWR->CR1 = (PWR->CR1 & ~PWR_CR1_VOS) | PWR_CR1_VOS_1;")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 216000000u;")));
    QCOMPARE(c.count(QStringLiteral("0x20000u")), 2);   // M56：PLLRDY 与 SWS 两处限时
    // M48：F7 冻结位与 F4 同款在 APB1FZ
    QVERIFY(c.contains(QStringLiteral("DBGMCU->APB1FZ |= DBGMCU_APB1_FZ_DBG_IWDG_STOP | DBGMCU_APB1_FZ_DBG_WWDG_STOP;")));
}

void TestCoreProfile::cm7f7ClockFallbackHsi()
{
    const Domain::CM7F7Profile p;
    // 非 MHz 整数晶振拉不到 216 MHz：停 HSI 16 MHz，不碰 PLL（M56 结构）
    const QString c = p.systemClockSource(QStringLiteral("stm32f7xx.h"), 8001000u, QString());
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 16000000u;")));
    QVERIFY(!c.contains(QStringLiteral("RCC->PLLCFGR")));
    QVERIFY(!c.contains(QStringLiteral("RCC_CR_PLLON")));
}

void TestCoreProfile::cm7f7SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM7F7Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("stm32f7xx.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("SYSTEM_STM32F7XX_H")));
}

void TestCoreProfile::cm7h7IdentityAndCore()
{
    const Domain::CM7H7Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm7-h7"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm7.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_stm32h7xx.h"));
    QCOMPARE(p.maxClockHz(), 480000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDEFGHI"));   // LQFP144 真实端口 A~I

    const Domain::ProcessorProfile proc = p.processor();
    QCOMPARE(proc.cpu, QStringLiteral("cortex-m7"));
    QCOMPARE(proc.fpu, QStringLiteral("fpv5-d16"));   // M7 DP FPU（H743 双精度）
    QCOMPARE(proc.floatAbi, QStringLiteral("hard"));
    QCOMPARE(proc.runtimeDir, QStringLiteral("thumb/v7e-m+dp/hard"));
    QVERIFY(proc.thumb);
}

void TestCoreProfile::cm7h7EvaluateGate()
{
    const Domain::CM7H7Profile p;
    const Domain::CoreSupport h7 = p.evaluate(makeH7());
    QVERIFY(h7.matches);
    QVERIFY(h7.error.isEmpty());

    // define 风格（STM32H743xx，混合大小写）也认
    Domain::DeviceDescriptor defOnly = makeH7();
    defOnly.compileHeader = QStringLiteral("Other/stm32foo.h");
    QVERIFY(p.evaluate(defOnly).matches);

    // 与 F1/F2/F4/F7 在 define 前缀互斥（H vs F）：其他家族器件不属于 H7 档案
    QVERIFY(!p.evaluate(makeF7()).matches);
    QVERIFY(!p.evaluate(makeF2()).matches);
    QVERIFY(!p.evaluate(makeF4()).matches);
    QVERIFY(!p.evaluate(makeF1()).matches);
    QVERIFY(!p.evaluate(makeAir001()).matches);

    // 超上限 → matches 但给 error
    Domain::DeviceDescriptor overclocked = makeH7();
    overclocked.clockHz = 550000000u;
    const Domain::CoreSupport over = p.evaluate(overclocked);
    QVERIFY(over.matches);
    QVERIFY(!over.error.isEmpty());
}

void TestCoreProfile::cm7h7GpioInitLines()
{
    const Domain::CM7H7Profile p;
    // 与 F4 同代位域（离线真编译实验实锤），但端口时钟在 AHB4ENR（非 AHB1）
    const QStringList lines = p.gpioInitLines(QStringLiteral("B"), QStringLiteral("GPIOB"), 0, 0x2u);
    QVERIFY(lines.contains(QStringLiteral("    RCC->AHB4ENR |= RCC_AHB4ENR_GPIOBEN;")));
    QVERIFY(!lines.contains(QStringLiteral("RCC->AHB1ENR")));
    QVERIFY(lines.contains(QStringLiteral("    GPIOB->MODER = (GPIOB->MODER & ~(0x3u << 0)) | (0x1 << 0);")));
    QVERIFY(lines.contains(QStringLiteral("    GPIOB->OTYPER &= ~(0x1u << 0);   /* 推挽 */")));
}

void TestCoreProfile::cm7h7UartPlansAndCode()
{
    const Domain::CM7H7Profile p;
    const QVector<Domain::UartPlan> plans = p.uartPlans();
    QCOMPARE(plans.size(), 3);
    QVERIFY(plans[0].onApb1 == false);   // USART1 在 APB2
    QVERIFY(plans[1].onApb1 == true);    // USART2 在 APB1L（H7 拆 APB1L/H）
    // H7 的 USART2/3 时钟位在 APB1LENR（离线真编译实验实锤），端口时钟在 AHB4ENR
    QCOMPARE(plans[1].clockReg, QStringLiteral("APB1LENR"));
    QCOMPARE(plans[1].clockBit, QStringLiteral("RCC_APB1LENR_USART2EN"));
    QCOMPARE(plans[1].portClockBit, QStringLiteral("RCC_AHB4ENR_GPIOAEN"));
    QCOMPARE(plans[2].clockBit, QStringLiteral("RCC_APB1LENR_USART3EN"));

    const Domain::UartCode code = p.uartCode(plans[0]);
    // BRR 按 D1CFGR.HPRE + D2CFGR.D2PPRE2 实际分频位换算（H7 的 CFGR 里没有 HPRE/PPRE）
    QVERIFY(code.baudBody.contains(QStringLiteral("    const uint32_t hpre = (RCC->D1CFGR >> 0) & 0xFu;   /* 1000b=÷2 ... 1111b=÷512，其余=÷1 */")));
    QVERIFY(code.baudBody.contains(QStringLiteral("    const uint32_t ppre2 = (RCC->D2CFGR >> 10) & 0x7u;   /* 100=÷2 101=÷4 110=÷8 111=÷16 */")));
    QVERIFY(!code.baudBody.contains(QStringLiteral("RCC->CFGR >> 13")));
    // H7 无 USART_ISR_TXE——FIFO 版叫 TXFE；发送循环写 TDR（与 F7 同形）
    QVERIFY(code.writeBody.contains(QStringLiteral("        while ((USART1->ISR & USART_ISR_TXFE) == 0u) {")));
    QVERIFY(code.writeBody.contains(QStringLiteral("        USART1->TDR = (uint8_t)ptr[i];")));
    QVERIFY(!code.writeBody.contains(QStringLiteral("USART_ISR_TXE)")));   // TXFE 的子串不会撞（TXE 后紧跟 `)`）
    QVERIFY(!code.writeBody.contains(QStringLiteral("USART1->SR")));
    QVERIFY(!code.writeBody.contains(QStringLiteral("USART1->DR")));
    // 端口时钟 AHB4ENR（非 F4/F7 的 AHB1ENR）
    QVERIFY(code.baudBody.contains(QStringLiteral("    RCC->AHB4ENR |= RCC_AHB4ENR_GPIOAEN;")));
    QVERIFY(!code.baudBody.contains(QStringLiteral("RCC->AHB1ENR")));
    QVERIFY(code.baudBody.contains(QStringLiteral("    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;")));
}

void TestCoreProfile::cm7h7ClockPll480M()
{
    const Domain::CM7H7Profile p;
    // HSE 8 MHz：÷M=1 ×N=120 ÷P=2 → 480 MHz（VCO 960，宽 VCO 档 in=8MHz=RGE_3）
    const QString c = p.systemClockSource(QStringLiteral("stm32h7xx.h"), 8000000u, QString());
    QVERIFY(c.contains(QStringLiteral("#include \"stm32h7xx.h\"")));
    // H7 的 M/N/P 全是"值-1"编码（HAL 读回全部 +1U 实锤）：M-1=0、N-1=119、P-1=1
    QVERIFY(c.contains(QStringLiteral("RCC->PLLCKSELR = (0u << 4) | RCC_PLLCKSELR_PLLSRC_HSE;")));
    QVERIFY(c.contains(QStringLiteral("RCC->PLL1DIVR = (119u) | (1u << 9) | (3u << 16) | (3u << 24);")));
    QVERIFY(c.contains(QStringLiteral("    RCC->PLLCFGR = (2u << 2);   /* PLL1RGE 输入档；VCOSEL=0 宽档、FRACEN=0 */")));
    // ACLK 240 @VOS0 = 4WS + WRHIGHFREQ_1（RM0433 表 17）；无 PRFTEN/ARTEN 位名
    QVERIFY(c.contains(QStringLiteral("FLASH_ACR_LATENCY_4WS | FLASH_ACR_WRHIGHFREQ_1")));
    QVERIFY(!c.contains(QStringLiteral("FLASH_ACR_PRFTEN")));
    QVERIFY(!c.contains(QStringLiteral("FLASH_ACR_ARTEN")));
    // 480 MHz 必须 VOS0：SCUEN 解锁 + D3CR.VOS=00b（非 F7 的 CR1 VOS_1）
    QVERIFY(c.contains(QStringLiteral("PWR->CR3 |= PWR_CR3_SCUEN;")));
    QVERIFY(c.contains(QStringLiteral("PWR->D3CR = (PWR->D3CR & ~PWR_D3CR_VOS);")));
    QVERIFY(!c.contains(QStringLiteral("PWR_CR1_VOS")));
    // H7 的 PWR 无时钟使能位（APB4ENR 无 PWREN——完整代码形态的负断言，不撞注释）
    QVERIFY(!c.contains(QStringLiteral("RCC->APB4ENR |= RCC_APB4ENR_PWREN;")));
    // 总线分频在 D1/D2/D3CFGR（CFGR 里没有 HPRE/PPRE）
    QVERIFY(c.contains(QStringLiteral("RCC->D1CFGR = RCC_D1CFGR_D1CPRE_DIV1 | RCC_D1CFGR_HPRE_DIV2")));
    QVERIFY(c.contains(QStringLiteral("RCC->D2CFGR = RCC_D2CFGR_D2PPRE1_DIV2 | RCC_D2CFGR_D2PPRE2_DIV2;")));
    QVERIFY(c.contains(QStringLiteral("RCC->D3CFGR = RCC_D3CFGR_D3PPRE_DIV2;")));
    QVERIFY(!c.contains(QStringLiteral("RCC_CFGR_HPRE")));
    // PLL1 家族位名（非 F7 的 PLLON/PLLRDY/SW_PLL）
    QVERIFY(c.contains(QStringLiteral("RCC->CR |= RCC_CR_PLL1ON;")));
    QVERIFY(c.contains(QStringLiteral("RCC_CFGR_SW_PLL1")));
    QVERIFY(!c.contains(QStringLiteral("RCC_CR_PLLON")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 480000000u;")));
    QCOMPARE(c.count(QStringLiteral("0x20000u")), 3);   // M56：VOSRDY + PLL1RDY + SWS 三处限时
    // M48：H7 的 WWDG1 在 APB3FZ1、IWDG1 在 APB4FZ1（F4/F7 同在 APB1FZ）
    QVERIFY(c.contains(QStringLiteral("DBGMCU->APB3FZ1 |= DBGMCU_APB3FZ1_DBG_WWDG1;")));
    QVERIFY(c.contains(QStringLiteral("DBGMCU->APB4FZ1 |= DBGMCU_APB4FZ1_DBG_IWDG1;")));
    QVERIFY(!c.contains(QStringLiteral("DBGMCU->APB1FZ")));
    QVERIFY(c.contains(QStringLiteral("DBGMCU_CR_DBG_STOPD1 | DBGMCU_CR_DBG_STANDBYD1")));

    // HSE 25 MHz：÷M=5 ×N=192 ÷P=2（in=5MHz，N=192 ∈ [8,420]）——CubeMX 25M 档同解
    const QString c25 = p.systemClockSource(QStringLiteral("stm32h7xx.h"), 25000000u, QString());
    QVERIFY(c25.contains(QStringLiteral("RCC->PLLCKSELR = (4u << 4) | RCC_PLLCKSELR_PLLSRC_HSE;")));
    QVERIFY(c25.contains(QStringLiteral("RCC->PLL1DIVR = (191u) | (1u << 9) | (3u << 16) | (3u << 24);")));
    QVERIFY(c25.contains(QStringLiteral("RCC->PLLCFGR = (2u << 2);")));   // in=5MHz → RGE_2（4-8MHz 档）
}

void TestCoreProfile::cm7h7ClockFallbackHsi()
{
    const Domain::CM7H7Profile p;
    // 非 MHz 整数晶振拉不到 480 MHz：停 HSI 64 MHz，不碰 PLL（M56 结构；回退基准 64M 非 16M）
    const QString c = p.systemClockSource(QStringLiteral("stm32h7xx.h"), 12288000u, QString());
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 64000000u;")));
    QVERIFY(!c.contains(QStringLiteral("RCC->PLLCKSELR")));
    QVERIFY(!c.contains(QStringLiteral("RCC_CR_PLL1ON")));
}

void TestCoreProfile::cm7h7SystemHeaderIsDeclarationsOnly()
{
    const Domain::CM7H7Profile p;
    const QString h = p.systemHeaderSource(QStringLiteral("stm32h7xx.h"));
    QVERIFY(h.contains(QStringLiteral("extern uint32_t SystemCoreClock;")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemInit(void);")));
    QVERIFY(h.contains(QStringLiteral("extern void SystemCoreClockUpdate(void);")));
    QVERIFY(!h.contains(QStringLiteral("SystemInit(void)\n{")));
    QVERIFY(h.contains(QStringLiteral("SYSTEM_STM32H7XX_H")));
}

void TestCoreProfile::cm3apm32f1IdentityClock96M()
{
    const Domain::CM3Apm32f1Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm3-apm32f1"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm3.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_apm32f10x.h"));
    QCOMPARE(p.maxClockHz(), 96000000u);
    const QString c = p.systemClockSource(QStringLiteral("apm32f10x.h"), 8000000u,
                                          QStringLiteral("APM32F103C8"));
    QVERIFY(c.contains(QStringLiteral("#include \"apm32f10x.h\"")));
    QVERIFY(c.contains(QStringLiteral("RCM->CFG_B.PLL1MULCFG = 10u;")));  // ×12
    QVERIFY(c.contains(QStringLiteral("RCM->CTRL_B.PLL1EN = 1u;")));
    QVERIFY(c.contains(QStringLiteral("RCM->CTRL_B.PLL1RDYFLG")));
    QVERIFY(c.contains(QStringLiteral("FMC->CTRL1_B.WS = 2u;")));
    QVERIFY(c.contains(QStringLiteral("RCM->CFG_B.APB1PSC = 4u;")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 96000000u;")));
    // E1 的旧位名不得复活
    QVERIFY(!c.contains(QStringLiteral("PLLMULCFG = 13u")));
    Domain::DeviceDescriptor dev;
    dev.compileHeader = QStringLiteral("Device/Include/apm32f10x.h");
    dev.compileDefines = {QStringLiteral("APM32F103x8")};
    dev.clockHz = 96000000u;
    QVERIFY(p.evaluate(dev).matches);
}

void TestCoreProfile::cm3air32f103IdentityAndClock72M()
{
    const Domain::CM3Air32f103Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm3-air32f103"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm3.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_air32f10x.h"));
    QCOMPARE(p.maxClockHz(), 72000000u);
    const QString c = p.systemClockSource(QStringLiteral("air32f10x.h"), 8000000u,
                                          QStringLiteral("AIR32F103CB"));
    QVERIFY(c.contains(QStringLiteral("#include \"air32f10x.h\"")));
    QVERIFY(c.contains(QStringLiteral("RCC->CR |= RCC_CR_HSEON;")));
    QVERIFY(c.contains(QStringLiteral("RCC_CFGR_PLLMULL9;")));  // HSE 8M ×9 → 72M
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 72000000u;")));
}

void TestCoreProfile::cm3air32f103EvaluateIgnores216MClaim()
{
    const Domain::CM3Air32f103Profile p;
    Domain::DeviceDescriptor dev;
    dev.compileHeader = QStringLiteral("Device/Include/air32f10x.h");
    dev.compileDefines = {QStringLiteral("AIR32F10X_MD")};
    dev.clockHz = 216000000u;   // pdsc 标称，官方默认 72M
    QVERIFY(p.evaluate(dev).matches);
    QVERIFY(p.evaluate(dev).error.isEmpty());
    dev.clockHz = 250000000u;   // 超 pdsc 216M 标称 → E005
    const auto over = p.evaluate(dev);
    QVERIFY(over.matches);
    QVERIFY(over.error.contains(QStringLiteral("[MCU-E005] 器件时钟")));
}

void TestCoreProfile::cm3gd32f10xIdentityClock108M()
{
    const Domain::CM3Gd32f10xProfile p;
    QCOMPARE(p.id(), QStringLiteral("cm3-gd32f10x"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm3.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_gd32f10x.h"));
    QCOMPARE(p.maxClockHz(), 108000000u);
    QVERIFY(p.gpioPortRange().contains(QLatin1Char('G')));
    // M3 无 FPU
    QCOMPARE(p.processor().floatAbi, QStringLiteral("soft"));

    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("GD32F103C8");
    dev.compileHeader = QStringLiteral("Device/Include/gd32f10x.h");
    dev.compileDefines = {QStringLiteral("GD32F10X_MD USE_STDPERIPH_DRIVER")};
    dev.clockHz = 108000000u;
    const auto support = p.evaluate(dev);
    QVERIFY(support.matches);
    QVERIFY(support.error.isEmpty());
    // 旧 GD32F1x0 档案的 define 收紧后不再抢 GD32F10X_MD
    const Domain::CM3Gd32f1x0Profile old;
    QVERIFY(!old.evaluate(dev).matches);
    // CL 明确拒绝（25M HXTAL + PLL1 链路未支持）
    dev.compileDefines = {QStringLiteral("GD32F10X_CL USE_STDPERIPH_DRIVER")};
    QVERIFY(p.evaluate(dev).matches);
    QVERIFY(p.evaluate(dev).error.contains(QStringLiteral("PLL1")));
    dev.compileDefines = {QStringLiteral("GD32F10X_MD")};
    dev.clockHz = 120000000u;
    QVERIFY(p.evaluate(dev).error.contains(QStringLiteral("[MCU-E005] 器件时钟")));

    const QString c = p.systemClockSource(QStringLiteral("gd32f10x.h"), 8000000u,
                                          QStringLiteral("GD32F103C8"));
    QVERIFY(c.contains(QStringLiteral("RCU_CFG0_PREDV0")));
    QVERIFY(c.contains(QStringLiteral("RCU_PLL_MUL27")));
    QVERIFY(c.contains(QStringLiteral("RCU_PLLSRC_HXTAL")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 108000000u;")));
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed")));
    // GPIO_CTL0/CTL1 每脚 4 位（旧 GD 库），不能出现新库的 GPIO_CTL(x) 索引宏
    const QStringList gpio = p.gpioInitLines(QStringLiteral("A"), QStringLiteral("GPIOA"), 9, 0x2u);
    QVERIFY(gpio.join(QLatin1Char('\n')).contains(QStringLiteral("GPIO_CTL1(GPIOA)")));
    QVERIFY(!gpio.join(QLatin1Char('\n')).contains(QStringLiteral("GPIO_CTL(GPIOA)")));
    // 串口：USART1 PA2/PA3@APB1、USART0 PA9/PA10@APB2；旧库无 AF 矩阵
    QCOMPARE(p.uartPlans().size(), 2);
    QCOMPARE(p.uartPlans().first().name, QStringLiteral("USART1"));
    QCOMPARE(p.uartPlans().first().af, 0u);
    const Domain::UartCode uc = p.uartCode(p.uartPlans().first());
    QVERIFY(uc.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_DATA(USART1)")));
    QVERIFY(uc.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_STAT(USART1)")));
}

void TestCoreProfile::cm4gd32f30xIdentityClock120M()
{
    const Domain::CM4Gd32f30xProfile p;
    QCOMPARE(p.id(), QStringLiteral("cm4-gd32f30x"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm4.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_gd32f30x.h"));
    QCOMPARE(p.maxClockHz(), 120000000u);
    // M4F：hard ABI + 显式 FPU（只给 hard 不会自动 -mfpu）
    QCOMPARE(p.processor().floatAbi, QStringLiteral("hard"));
    QCOMPARE(p.processor().fpu, QStringLiteral("fpv4-sp-d16"));

    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("GD32F303CC");
    dev.compileHeader = QStringLiteral("Device/Include/gd32f30x.h");
    dev.compileDefines = {QStringLiteral("GD32F30X_HD")};
    dev.clockHz = 120000000u;
    const auto support = p.evaluate(dev);
    QVERIFY(support.matches);
    QVERIFY(support.error.isEmpty());
    dev.compileDefines = {QStringLiteral("GD32F30X_CL")};
    QVERIFY(p.evaluate(dev).error.contains(QStringLiteral("PLL1")));
    dev.compileDefines = {QStringLiteral("GD32F30X_HD")};
    dev.clockHz = 130000000u;
    QVERIFY(p.evaluate(dev).error.contains(QStringLiteral("[MCU-E005] 器件时钟")));

    const QString c = p.systemClockSource(QStringLiteral("gd32f30x.h"), 8000000u,
                                          QStringLiteral("GD32F303CC"));
    QVERIFY(c.contains(QStringLiteral("RCU_PLL_MUL30")));
    QVERIFY(c.contains(QStringLiteral("RCU_PLLSRC_HXTAL_IRC48M")));
    QVERIFY(c.contains(QStringLiteral("PMU_CTL_LDOVS")));
    QVERIFY(c.contains(QStringLiteral("PMU_CTL_HDEN")));
    QVERIFY(c.contains(QStringLiteral("PMU_CS_HDSRF")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 120000000u;")));
    QVERIFY(c.contains(QStringLiteral("SCB->CPACR")));
    const Domain::UartCode uc = p.uartCode(p.uartPlans().first());
    QVERIFY(uc.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_STAT0(USART1)")));
}

void TestCoreProfile::cm4at32f403IdentityClock200M()
{
    const Domain::CM4At32f403Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm4-at32f403"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm4.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_at32f403.h"));
    QCOMPARE(p.maxClockHz(), 200000000u);
    // M4F：hard ABI + 显式 FPU
    QCOMPARE(p.processor().floatAbi, QStringLiteral("hard"));
    QCOMPARE(p.processor().fpu, QStringLiteral("fpv4-sp-d16"));

    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("AT32F403RCT6");
    dev.compileHeader = QStringLiteral("Device/Include/at32f403.h");
    dev.compileDefines = {QStringLiteral("AT32F403RCT6")};
    dev.clockHz = 200000000u;
    const auto support = p.evaluate(dev);
    QVERIFY(support.matches);
    QVERIFY(support.error.isEmpty());
    // AT32F403A（另一代 DFP，at32f403a_407.h）不归本家族
    dev.compileHeader = QStringLiteral("Device/Include/at32f403a_407.h");
    dev.compileDefines = {QStringLiteral("AT32F403AVCT7")};
    QVERIFY(!p.evaluate(dev).matches);
    dev.compileHeader = QStringLiteral("Device/Include/at32f403.h");
    dev.compileDefines = {QStringLiteral("AT32F403RCT6")};
    dev.clockHz = 240000000u;
    QVERIFY(p.evaluate(dev).error.contains(QStringLiteral("[MCU-E005] 器件时钟")));

    const QString c = p.systemClockSource(QStringLiteral("at32f403.h"), 8000000u,
                                          QStringLiteral("AT32F403RCT6"));
    QVERIFY(c.contains(QStringLiteral("pllmult_l = 0x1u")));
    QVERIFY(c.contains(QStringLiteral("pllmult_h = 0x3u")));
    QVERIFY(c.contains(QStringLiteral("pllrange = 1u")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 200000000u;")));
    QVERIFY(c.contains(QStringLiteral("system_core_clock =")));
    QVERIFY(c.contains(QStringLiteral("system_core_clock_update")));
    QVERIFY(c.contains(QStringLiteral("SCB->CPACR")));
    // REG LED：cfglr/cfghr 每脚 4 位（库源公式值 0x1），时钟走 CRM 位域
    const QStringList gpio = p.gpioInitLines(QStringLiteral("C"), QStringLiteral("LED_PORT"), 13, 0x2u);
    QVERIFY(gpio.join(QLatin1Char('\n')).contains(QStringLiteral("CRM->apb2en_bit.gpiocen")));
    QVERIFY(gpio.join(QLatin1Char('\n')).contains(QStringLiteral("cfghr")));
    // 串口：USART1 PA9/PA10@APB2、USART2 PA2/PA3@APB1；REG 位域发送体
    QCOMPARE(p.uartPlans().size(), 2);
    QCOMPARE(p.uartPlans().first().name, QStringLiteral("USART1"));
    const Domain::UartCode uc2 = p.uartCode(p.uartPlans().first());
    QVERIFY(uc2.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("apb2en_bit.usart1en")));
    QVERIFY(uc2.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("->baudr")));
    QVERIFY(uc2.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("sts_bit.tdbe")));
    QVERIFY(uc2.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("->dt")));
}

void TestCoreProfile::cm3mm32f103IdentityClock96M()
{
    const Domain::CM3Mm32f103Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm3-mm32f103"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm3.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_MM32F103x8xB.h"));
    QCOMPARE(p.maxClockHz(), 96000000u);
    QVERIFY(p.gpioPortRange().contains(QLatin1Char('G')));
    QCOMPARE(p.processor().floatAbi, QStringLiteral("soft"));

    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("MM32F103CBT");
    dev.compileHeader = QStringLiteral("Device/MM32F103x8xB/Include/HAL_device.h");
    dev.compileDefines = {QStringLiteral("MM32F103CBT")};
    dev.clockHz = 96000000u;
    const auto support = p.evaluate(dev);
    QVERIFY(support.matches);
    QVERIFY(support.error.isEmpty());
    // xC/xE 子族（另一份 DFP）与别的 MM32 家族不归本档案
    Domain::DeviceDescriptor other = dev;
    other.name = QStringLiteral("MM32F103RCT");
    other.compileHeader = QStringLiteral("Device/MM32F103xCxE/Include/HAL_device.h");
    QVERIFY(!p.evaluate(other).matches);
    other.name = QStringLiteral("MM32L373");
    other.compileHeader = QStringLiteral("Device/MM32L3xx/Include/HAL_device.h");
    QVERIFY(!p.evaluate(other).matches);
    dev.clockHz = 120000000u;
    QVERIFY(p.evaluate(dev).error.contains(QStringLiteral("[MCU-E005] 器件时钟")));

    const QString c = p.systemClockSource(QStringLiteral("MM32F103x8xB.h"), 8000000u,
                                          QStringLiteral("MM32F103CBT"));
    QVERIFY(c.contains(QStringLiteral("RCC_CR_PLLDN")));
    QVERIFY(c.contains(QStringLiteral("((uint32_t)11u << 26)")));
    QVERIFY(c.contains(QStringLiteral("RCC_CR_PLLDM")));
    QVERIFY(c.contains(QStringLiteral("RCC_CFGR_PPRE1_DIV2")));
    QVERIFY(c.contains(QStringLiteral("FLASH_ACR_PRFTBE")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 96000000u;")));
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed")));
    // 12 MHz 晶振 → ×8（PLLDN=7）
    const QString c12 = p.systemClockSource(QStringLiteral("MM32F103x8xB.h"), 12000000u,
                                            QStringLiteral("MM32F103CBT"));
    QVERIFY(c12.contains(QStringLiteral("((uint32_t)7u << 26)")));
    // GPIO：CRL/CRH 每脚 4 位，端口时钟走 APB2ENR IOPxEN
    const QStringList gpio = p.gpioInitLines(QStringLiteral("C"), QStringLiteral("LED_PORT"), 13, 0x2u);
    QVERIFY(gpio.join(QLatin1Char('\n')).contains(QStringLiteral("RCC->APB2ENR |= RCC_APB2ENR_IOPCEN;")));
    QVERIFY(gpio.join(QLatin1Char('\n')).contains(QStringLiteral("LED_PORT->CRH")));
    // 串口：UART1 PA9/PA10@APB2、UART2 PA2/PA3@APB1、UART3 PB10/PB11@APB1
    QCOMPARE(p.uartPlans().size(), 3);
    QCOMPARE(p.uartPlans().first().name, QStringLiteral("UART1"));
    const Domain::UartCode uc = p.uartCode(p.uartPlans().first());
    QVERIFY(uc.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("UART1->BRR")));
    QVERIFY(uc.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("UART1->FRA")));
    QVERIFY(uc.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("UART_GCR_UARTEN")));
    QVERIFY(uc.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("UART_CSR_TXBUF_EMPTY")));
    QVERIFY(uc.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("UART1->TDR")));
    const Domain::UartCode uc2 = p.uartCode(p.uartPlans().at(1));
    QVERIFY(uc2.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("ppre1")));
}

void TestCoreProfile::cm3hk32f103aIdentityClock96M()
{
    const Domain::CM3Hk32f103aProfile p;
    QCOMPARE(p.id(), QStringLiteral("cm3-hk32f103a"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm3.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_hk32f103xxxxa.h"));
    QCOMPARE(p.maxClockHz(), 96000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCDE"));
    QCOMPARE(p.processor().floatAbi, QStringLiteral("soft"));

    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("HK32F103CBT6A");
    dev.packName = QStringLiteral("HKMicroChip.HK32F103xxxxA_DFP");
    dev.compileHeader = QStringLiteral("Device/Include/hk32f103xxxxa.h");
    dev.clockHz = 96000000u;
    const auto support = p.evaluate(dev);
    QVERIFY(support.matches);
    QVERIFY(support.error.isEmpty());
    // 旧 HK32F103（非 A）不归本档案：器件名同形但 pack/头不是 xxxxA
    Domain::DeviceDescriptor old = dev;
    old.name = QStringLiteral("HK32F103RCT6");
    old.packName = QStringLiteral("HKMicroChip.HK32F103_DFP");
    old.compileHeader = QStringLiteral("Device/Include/hk32f103.h");
    QVERIFY(!p.evaluate(old).matches);
    dev.clockHz = 120000000u;
    QVERIFY(p.evaluate(dev).error.contains(QStringLiteral("[MCU-E005] 器件时钟")));

    const QString c = p.systemClockSource(QStringLiteral("hk32f103xxxxa.h"), 8000000u,
                                          QStringLiteral("HK32F103CBT6A"));
    QVERIFY(c.contains(QStringLiteral("FLASH_ACR_PRFTBE | 4u")));
    QVERIFY(c.contains(QStringLiteral("(1u << 16)")));
    QVERIFY(c.contains(QStringLiteral("(10u << 18)")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 96000000u;")));
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed")));
    // 12 MHz 晶振 → ×8（编码 6）
    const QString c12 = p.systemClockSource(QStringLiteral("hk32f103xxxxa.h"), 12000000u,
                                            QStringLiteral("HK32F103CBT6A"));
    QVERIFY(c12.contains(QStringLiteral("(6u << 18)")));
    // 不能整除的晶振停在 HSI
    const QString c7 = p.systemClockSource(QStringLiteral("hk32f103xxxxa.h"), 7000000u,
                                           QStringLiteral("HK32F103CBT6A"));
    QVERIFY(!c7.contains(QStringLiteral("RCC_CR_PLLON")));

    const QStringList gpio = p.gpioInitLines(QStringLiteral("C"), QStringLiteral("LED_PORT"), 13, 0x2u);
    QVERIFY(gpio.join(QLatin1Char('\n')).contains(QStringLiteral("RCC->APB2ENR |= RCC_APB2ENR_IOPCEN;")));
    QVERIFY(gpio.join(QLatin1Char('\n')).contains(QStringLiteral("LED_PORT->CRH")));
    // 串口同 ST F103：USART1 PA9/PA10@APB2、USART2 PA2/PA3@APB1、USART3 PB10/PB11@APB1
    QCOMPARE(p.uartPlans().size(), 3);
    QCOMPARE(p.uartPlans().first().name, QStringLiteral("USART1"));
    const Domain::UartCode uc = p.uartCode(p.uartPlans().first());
    QVERIFY(uc.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->BRR")));
    QVERIFY(uc.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_CR1_UE")));
    QVERIFY(uc.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_SR_TXE")));
    QVERIFY(uc.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->DR")));
    const Domain::UartCode uc2 = p.uartCode(p.uartPlans().at(1));
    QVERIFY(uc2.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("ppre1")));
}

void TestCoreProfile::cm3ch32f103IdentityClock72M()
{
    const Domain::CM3Ch32f103Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm3-ch32f103"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm3.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_ch32f10x.h"));
    QCOMPARE(p.maxClockHz(), 72000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCD"));
    QCOMPARE(p.processor().floatAbi, QStringLiteral("soft"));

    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("CH32F103C8");
    dev.packName = QStringLiteral("Keil.WCH32F1xx_DFP");
    dev.compileHeader = QStringLiteral("Device/Include/ch32f10x.h");
    dev.clockHz = 72000000u;
    const auto support = p.evaluate(dev);
    QVERIFY(support.matches);
    QVERIFY(support.error.isEmpty());
    // 非 CH32F103 器件不归本档案
    Domain::DeviceDescriptor other = dev;
    other.name = QStringLiteral("CH32V103C8T6");
    other.packName = QStringLiteral("Keil.CH32V_DFP");
    other.compileHeader = QStringLiteral("Device/Include/ch32v10x.h");
    QVERIFY(!p.evaluate(other).matches);
    dev.clockHz = 96000000u;
    QVERIFY(p.evaluate(dev).error.contains(QStringLiteral("[MCU-E005] 器件时钟")));

    const QString c = p.systemClockSource(QStringLiteral("ch32f10x.h"), 8000000u,
                                          QStringLiteral("CH32F103C8"));
    QVERIFY(c.contains(QStringLiteral("FLASH_ACTLR_LATENCY_2")));
    QVERIFY(c.contains(QStringLiteral("RCC_PLLSRC_HSE")));
    QVERIFY(c.contains(QStringLiteral("(7u << 18)")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 72000000u;")));
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed")));
    // 12 MHz 晶振 → ×6（编码 4）
    const QString c12 = p.systemClockSource(QStringLiteral("ch32f10x.h"), 12000000u,
                                            QStringLiteral("CH32F103C8"));
    QVERIFY(c12.contains(QStringLiteral("(4u << 18)")));
    // 不能整除的晶振停在 HSI
    const QString c7 = p.systemClockSource(QStringLiteral("ch32f10x.h"), 7000000u,
                                           QStringLiteral("CH32F103C8"));
    QVERIFY(!c7.contains(QStringLiteral("RCC_PLLON")));

    const QStringList gpio = p.gpioInitLines(QStringLiteral("C"), QStringLiteral("LED_PORT"), 13, 0x2u);
    QVERIFY(gpio.join(QLatin1Char('\n')).contains(QStringLiteral("RCC->APB2PCENR |= RCC_IOPCEN;")));
    QVERIFY(gpio.join(QLatin1Char('\n')).contains(QStringLiteral("LED_PORT->CFGHR")));
    // 串口同 ST F103：USART1 PA9/PA10@APB2、USART2 PA2/PA3@APB1、USART3 PB10/PB11@APB1
    QCOMPARE(p.uartPlans().size(), 3);
    QCOMPARE(p.uartPlans().first().name, QStringLiteral("USART1"));
    const Domain::UartCode uc = p.uartCode(p.uartPlans().first());
    QVERIFY(uc.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->BRR")));
    QVERIFY(uc.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_CTLR1_UE")));
    QVERIFY(uc.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("GPIOA->CFGHR")));
    QVERIFY(uc.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_STATR_TXE")));
    QVERIFY(uc.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->DATAR")));
    const Domain::UartCode uc2 = p.uartCode(p.uartPlans().at(1));
    QVERIFY(uc2.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("ppre1")));
    QVERIFY(uc2.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("GPIOA->CFGLR")));
    // USART3：器件头漏 RCC_USART3EN 宏，寄存器代码写字面量 0x00040000
    const Domain::UartCode uc3 = p.uartCode(p.uartPlans().at(2));
    QVERIFY(uc3.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("0x00040000u")));
}

void TestCoreProfile::cm3ch32f203IdentityClock144M()
{
    const Domain::CM3Ch32f203Profile p;
    QCOMPARE(p.id(), QStringLiteral("cm3-ch32f203"));
    QCOMPARE(p.coreHeader(), QStringLiteral("core_cm3.h"));
    QCOMPARE(p.systemHeaderName(), QStringLiteral("system_ch32f20x.h"));
    QCOMPARE(p.maxClockHz(), 144000000u);
    QCOMPARE(p.gpioPortRange(), QStringLiteral("ABCD"));
    QCOMPARE(p.processor().floatAbi, QStringLiteral("soft"));

    Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("CH32F203C8");
    dev.packName = QStringLiteral("Keil.WCH32F2xx_DFP");
    dev.compileHeader = QStringLiteral("Device/Include/ch32f20x.h");
    dev.clockHz = 144000000u;
    const auto support = p.evaluate(dev);
    QVERIFY(support.matches);
    QVERIFY(support.error.isEmpty());
    // F205/F207/F208 同头同 pack，但 PLL 编码/晶振不同：明确拒绝
    Domain::DeviceDescriptor f207 = dev;
    f207.name = QStringLiteral("CH32F207VC");
    const auto s207 = p.evaluate(f207);
    QVERIFY(s207.matches);
    QVERIFY(s207.error.contains(QStringLiteral("只接入 CH32F203")));
    Domain::DeviceDescriptor other = dev;
    other.name = QStringLiteral("CH32V203C8T6");
    other.packName = QStringLiteral("Keil.CH32V_DFP");
    other.compileHeader = QStringLiteral("Device/Include/ch32v20x.h");
    QVERIFY(!p.evaluate(other).matches);
    dev.clockHz = 200000000u;
    QVERIFY(p.evaluate(dev).error.contains(QStringLiteral("[MCU-E005] 器件时钟")));

    const QString c = p.systemClockSource(QStringLiteral("ch32f20x.h"), 8000000u,
                                          QStringLiteral("CH32F203C8"));
    QVERIFY(c.contains(QStringLiteral("(15u << 18)")));   // D6/D8 编码 ×18 → raw 15
    QVERIFY(c.contains(QStringLiteral("RCC_PLLSRC_HSE")));
    QVERIFY(c.contains(QStringLiteral("SystemCoreClock = 144000000u;")));
    QVERIFY(c.contains(QStringLiteral("g_mcupack_clock_failed")));
    QVERIFY(!c.contains(QStringLiteral("FLASH->ACTLR")));   // 官方 SystemInit 不碰 ACTLR
    // 12 MHz 晶振 → ×12（raw 10）
    const QString c12 = p.systemClockSource(QStringLiteral("ch32f20x.h"), 12000000u,
                                            QStringLiteral("CH32F203C8"));
    QVERIFY(c12.contains(QStringLiteral("(10u << 18)")));
    const QString c7 = p.systemClockSource(QStringLiteral("ch32f20x.h"), 7000000u,
                                           QStringLiteral("CH32F203C8"));
    QVERIFY(!c7.contains(QStringLiteral("RCC_PLLON")));
    QVERIFY(p.systemHeaderSource(QStringLiteral("ch32f20x.h")).contains(QStringLiteral("extern uint32_t SystemCoreClock;")));

    const QStringList gpio = p.gpioInitLines(QStringLiteral("C"), QStringLiteral("LED_PORT"), 13, 0x2u);
    QVERIFY(gpio.join(QLatin1Char('\n')).contains(QStringLiteral("RCC->APB2PCENR |= RCC_IOPCEN;")));
    QVERIFY(gpio.join(QLatin1Char('\n')).contains(QStringLiteral("LED_PORT->CFGHR")));
    QCOMPARE(p.uartPlans().size(), 3);
    const Domain::UartCode uc = p.uartCode(p.uartPlans().first());
    QVERIFY(uc.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->BRR")));
    QVERIFY(uc.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_CTLR1_UE")));
    QVERIFY(uc.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("GPIOA->CFGHR")));
    QVERIFY(uc.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART_STATR_TXE")));
    QVERIFY(uc.writeBody.join(QLatin1Char('\n')).contains(QStringLiteral("USART1->DATAR")));
    const Domain::UartCode uc2 = p.uartCode(p.uartPlans().at(1));
    QVERIFY(uc2.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("ppre1")));
    const Domain::UartCode uc3 = p.uartCode(p.uartPlans().at(2));
    QVERIFY(uc3.baudBody.join(QLatin1Char('\n')).contains(QStringLiteral("0x00040000u")));
}

void TestCoreProfile::catalogSelectsByDevice()
{
    // 注册顺序即声明顺序；加系列 = all() 里加一行，这里钉住三十个都在
    QCOMPARE(Domain::CoreProfileCatalog::ids(),
             (QStringList{QStringLiteral("cm3-f1"), QStringLiteral("cm3-f2"),
                          QStringLiteral("cm3-gd32f1x0"), QStringLiteral("cm3-gd32f10x"),
                          QStringLiteral("cm4-gd32f30x"), QStringLiteral("cm4-at32f403"), QStringLiteral("cm3-apm32e1"), QStringLiteral("cm3-apm32f1"),
                          QStringLiteral("cm3-air32f103"), QStringLiteral("cm3-mm32f103"), QStringLiteral("cm3-hk32f103a"), QStringLiteral("cm3-ch32f103"), QStringLiteral("cm3-ch32f203"), QStringLiteral("cm0-swm181"),
                          QStringLiteral("cm0-swm190"), QStringLiteral("cm0-swm201"),
                          QStringLiteral("cm0-swm211"), QStringLiteral("cm0-swm260"),
                          QStringLiteral("cm4-swm320"), QStringLiteral("cm33-swm341"),
                          QStringLiteral("cm4-f4"), QStringLiteral("cm4-gd32f4"),
                          QStringLiteral("cm4-hc32f460"),
                          QStringLiteral("cm0-air001"), QStringLiteral("cm0-py32f030"), QStringLiteral("cm0-py32f003"), QStringLiteral("cm0-py32f040"), QStringLiteral("cm0-cw32f030"), QStringLiteral("cm4-n32g430"), QStringLiteral("cm0-f0"),
                          QStringLiteral("cm0-g0"), QStringLiteral("cm0-c0"),
                          QStringLiteral("cm0-l0"), QStringLiteral("cm7-f7"),
                          QStringLiteral("cm7-h7"), QStringLiteral("cm23-gd32e23"),
                          QStringLiteral("cm33-l5"), QStringLiteral("cm33-u5"),
                          QStringLiteral("cm33-h5")}));

    const Domain::ICoreProfile *f1 = Domain::CoreProfileCatalog::forDevice(makeF1());
    QVERIFY(f1 != nullptr);
    QCOMPARE(f1->id(), QStringLiteral("cm3-f1"));

    // M58 验收的落点：F4 = 一份档案 + 一行注册，生成器一行没动
    const Domain::ICoreProfile *f4 = Domain::CoreProfileCatalog::forDevice(makeF4());
    QVERIFY(f4 != nullptr);
    QCOMPARE(f4->id(), QStringLiteral("cm4-f4"));

    // v2.85：GD32F4 = 第二份 GD 宏式档案 + 一行注册，生成器一行没动
    const Domain::ICoreProfile *gd4 = Domain::CoreProfileCatalog::forDevice(makeGd32F4());
    QVERIFY(gd4 != nullptr);
    QCOMPARE(gd4->id(), QStringLiteral("cm4-gd32f4"));

    // v2.169：HC32F460 = 第三份非 ST 寄存器 API 档案 + 一行注册，生成器一行没动
    const Domain::ICoreProfile *hc460 = Domain::CoreProfileCatalog::forDevice(makeHc32F460());
    QVERIFY(hc460 != nullptr);
    QCOMPARE(hc460->id(), QStringLiteral("cm4-hc32f460"));

    // v2.170：GD32F1x0 = 首个 CM3+GD 宏式组合 + 一行注册，生成器一行没动
    const Domain::ICoreProfile *gdf1x0 = Domain::CoreProfileCatalog::forDevice(makeCm3Gd32f1x0());
    QVERIFY(gdf1x0 != nullptr);
    QCOMPARE(gdf1x0->id(), QStringLiteral("cm3-gd32f1x0"));

    // v2.188：GD32F10x/F30x 各一份档案 + 一行注册；define 收紧后不互抢
    Domain::DeviceDescriptor gd10 = makeCm3Gd32f1x0();
    gd10.name = QStringLiteral("GD32F103C8");
    gd10.compileHeader = QStringLiteral("Device/Include/gd32f10x.h");
    gd10.compileDefines = {QStringLiteral("GD32F10X_MD USE_STDPERIPH_DRIVER")};
    gd10.clockHz = 108000000u;
    const Domain::ICoreProfile *gdf10 = Domain::CoreProfileCatalog::forDevice(gd10);
    QVERIFY(gdf10 != nullptr);
    QCOMPARE(gdf10->id(), QStringLiteral("cm3-gd32f10x"));

    Domain::DeviceDescriptor gd30 = gd10;
    gd30.name = QStringLiteral("GD32F303CC");
    gd30.compileHeader = QStringLiteral("Device/Include/gd32f30x.h");
    gd30.compileDefines = {QStringLiteral("GD32F30X_HD")};
    gd30.clockHz = 120000000u;
    const Domain::ICoreProfile *gdf30 = Domain::CoreProfileCatalog::forDevice(gd30);
    QVERIFY(gdf30 != nullptr);
    QCOMPARE(gdf30->id(), QStringLiteral("cm4-gd32f30x"));

    // v2.189：AT32F403 一份档案 + 一行注册；403A 不被误吞
    Domain::DeviceDescriptor at32 = gd30;
    at32.name = QStringLiteral("AT32F403RCT6");
    at32.compileHeader = QStringLiteral("Device/Include/at32f403.h");
    at32.compileDefines = {QStringLiteral("AT32F403RCT6")};
    at32.clockHz = 200000000u;
    const Domain::ICoreProfile *at403 = Domain::CoreProfileCatalog::forDevice(at32);
    QVERIFY(at403 != nullptr);
    QCOMPARE(at403->id(), QStringLiteral("cm4-at32f403"));

    // v2.190：MM32F103 = 一份档案 + 一行注册；按器件名/器件头双路认领
    Domain::DeviceDescriptor mm32 = at32;
    mm32.name = QStringLiteral("MM32F103CBT");
    mm32.compileHeader = QStringLiteral("Device/MM32F103x8xB/Include/HAL_device.h");
    mm32.compileDefines = {QStringLiteral("MM32F103CBT")};
    mm32.clockHz = 96000000u;
    const Domain::ICoreProfile *mm = Domain::CoreProfileCatalog::forDevice(mm32);
    QVERIFY(mm != nullptr);
    QCOMPARE(mm->id(), QStringLiteral("cm3-mm32f103"));

    // v2.191：HK32F103A = 一份档案 + 一行注册；旧 HK32F103 不归本档案
    Domain::DeviceDescriptor hk = mm32;
    hk.name = QStringLiteral("HK32F103CBT6A");
    hk.packName = QStringLiteral("HKMicroChip.HK32F103xxxxA_DFP");
    hk.compileHeader = QStringLiteral("Device/Include/hk32f103xxxxa.h");
    hk.clockHz = 96000000u;
    const Domain::ICoreProfile *hkp = Domain::CoreProfileCatalog::forDevice(hk);
    QVERIFY(hkp != nullptr);
    QCOMPARE(hkp->id(), QStringLiteral("cm3-hk32f103a"));

    // v2.192：CH32F103 = 一份档案 + 一行注册；按器件名/器件头/pack 三路认领
    Domain::DeviceDescriptor ch32 = hk;
    ch32.name = QStringLiteral("CH32F103C8");
    ch32.packName = QStringLiteral("Keil.WCH32F1xx_DFP");
    ch32.compileHeader = QStringLiteral("Device/Include/ch32f10x.h");
    ch32.clockHz = 72000000u;
    const Domain::ICoreProfile *chp = Domain::CoreProfileCatalog::forDevice(ch32);
    QVERIFY(chp != nullptr);
    QCOMPARE(chp->id(), QStringLiteral("cm3-ch32f103"));

    // v2.193：CH32F203（WCH32F2xx）——只放行 F203 子系列，F207 由档案给明确错误
    Domain::DeviceDescriptor ch203 = ch32;
    ch203.name = QStringLiteral("CH32F203C8");
    ch203.packName = QStringLiteral("Keil.WCH32F2xx_DFP");
    ch203.compileHeader = QStringLiteral("Device/Include/ch32f20x.h");
    ch203.clockHz = 144000000u;
    const Domain::ICoreProfile *chp203 = Domain::CoreProfileCatalog::forDevice(ch203);
    QVERIFY(chp203 != nullptr);
    QCOMPARE(chp203->id(), QStringLiteral("cm3-ch32f203"));

    // v2.194：PY32F030（普冉 M0+，REG-only）——一行注册进目录即可被 forDevice 选中
    Domain::DeviceDescriptor py = ch32;
    py.name = QStringLiteral("PY32F030x8");
    py.packName = QStringLiteral("Puya.PY32F0xx_DFP");
    py.compileHeader = QStringLiteral("Drivers/CMSIS/Device/PY32F0xx/Include/py32f030x8.h");
    py.clockHz = 48000000u;
    const Domain::ICoreProfile *pyp = Domain::CoreProfileCatalog::forDevice(py);
    QVERIFY(pyp != nullptr);
    QCOMPARE(pyp->id(), QStringLiteral("cm0-py32f030"));

    // v2.195：PY32F003 / PY32F040 / CW32F030 / N32G430 —— 四家同批注册，各自认领
    Domain::DeviceDescriptor py3 = py;
    py3.name = QStringLiteral("PY32F003x8");
    py3.compileHeader = QStringLiteral("Drivers/CMSIS/Device/PY32F0xx/Include/py32f003x8.h");
    py3.clockHz = 48000000u;
    const Domain::ICoreProfile *py3p = Domain::CoreProfileCatalog::forDevice(py3);
    QVERIFY(py3p != nullptr);
    QCOMPARE(py3p->id(), QStringLiteral("cm0-py32f003"));
    Domain::DeviceDescriptor py4 = py;
    py4.name = QStringLiteral("PY32F040Cx8");
    py4.compileHeader = QStringLiteral("Drivers/CMSIS/Device/PY32F0xx/Include/py32f040cx8.h");
    py4.clockHz = 48000000u;
    const Domain::ICoreProfile *py4p = Domain::CoreProfileCatalog::forDevice(py4);
    QVERIFY(py4p != nullptr);
    QCOMPARE(py4p->id(), QStringLiteral("cm0-py32f040"));
    Domain::DeviceDescriptor cw = py4;
    cw.name = QStringLiteral("CW32F030C8");
    cw.packName = QStringLiteral("WHXY.CW32F030_DFP");
    cw.compileHeader = QStringLiteral("Device/Include/CW32F030.h");
    cw.clockHz = 8000000u;
    const Domain::ICoreProfile *cwp = Domain::CoreProfileCatalog::forDevice(cw);
    QVERIFY(cwp != nullptr);
    QCOMPARE(cwp->id(), QStringLiteral("cm0-cw32f030"));
    Domain::DeviceDescriptor n32 = cw;
    n32.name = QStringLiteral("N32G430C8L7");
    n32.packName = QStringLiteral("NSING.N32G430_DFP");
    n32.compileHeader = QStringLiteral("Device/Include/n32g430.h");
    n32.clockHz = 128000000u;
    const Domain::ICoreProfile *n32p = Domain::CoreProfileCatalog::forDevice(n32);
    QVERIFY(n32p != nullptr);
    QCOMPARE(n32p->id(), QStringLiteral("cm4-n32g430"));

    // v2.172：SWM181 = SWM32 家族首站 + 一行注册，生成器一行没动
    const Domain::ICoreProfile *swm181 = Domain::CoreProfileCatalog::forDevice(makeCm0Swm181());
    QVERIFY(swm181 != nullptr);
    QCOMPARE(swm181->id(), QStringLiteral("cm0-swm181"));

    // v2.174：SWM190 = 家族第二站 + 一行注册，生成器一行没动
    const Domain::ICoreProfile *swm190 = Domain::CoreProfileCatalog::forDevice(makeCm0Swm190());
    QVERIFY(swm190 != nullptr);
    QCOMPARE(swm190->id(), QStringLiteral("cm0-swm190"));

    // v2.175：SWM201 = 家族第三站 + 一行注册（共用 SWM2X1 CSL，生成器一行没动）
    const Domain::ICoreProfile *swm201 = Domain::CoreProfileCatalog::forDevice(makeCm0Swm201());
    QVERIFY(swm201 != nullptr);
    QCOMPARE(swm201->id(), QStringLiteral("cm0-swm201"));

    // v2.176：SWM211 = 家族第四站 + 一行注册（共用 SWM2X1 CSL，生成器一行没动）
    const Domain::ICoreProfile *swm211 = Domain::CoreProfileCatalog::forDevice(makeCm0Swm211());
    QVERIFY(swm211 != nullptr);
    QCOMPARE(swm211->id(), QStringLiteral("cm0-swm211"));

    // v2.177：SWM260 = M0 收官站 + 一行注册（CSL 独立目录，生成器一行没动）
    const Domain::ICoreProfile *swm260 = Domain::CoreProfileCatalog::forDevice(makeCm0Swm260());
    QVERIFY(swm260 != nullptr);
    QCOMPARE(swm260->id(), QStringLiteral("cm0-swm260"));

    // v2.178：SWM320 = 首个 soft M4 站 + 一行注册（CSL 独立目录，生成器一行没动）
    const Domain::ICoreProfile *swm320 = Domain::CoreProfileCatalog::forDevice(makeCm4Swm320());
    QVERIFY(swm320 != nullptr);
    QCOMPARE(swm320->id(), QStringLiteral("cm4-swm320"));

    // v2.179：SWM341 = 首个 CM33 SWM 站 + 一行注册（CSL 独立目录，生成器一行没动）
    const Domain::ICoreProfile *swm341 = Domain::CoreProfileCatalog::forDevice(makeCm33Swm341());
    QVERIFY(swm341 != nullptr);
    QCOMPARE(swm341->id(), QStringLiteral("cm33-swm341"));

    // v2.73：F2 = 一份档案 + 一行注册，同样生成器一行没动
    const Domain::ICoreProfile *f2 = Domain::CoreProfileCatalog::forDevice(makeF2());
    QVERIFY(f2 != nullptr);
    QCOMPARE(f2->id(), QStringLiteral("cm3-f2"));

    // v2.75：F7 = 一份档案 + 一行注册，同样生成器一行没动
    const Domain::ICoreProfile *f7 = Domain::CoreProfileCatalog::forDevice(makeF7());
    QVERIFY(f7 != nullptr);
    QCOMPARE(f7->id(), QStringLiteral("cm7-f7"));

    // v2.76：H7 = 一份档案 + 一行注册，同样生成器一行没动
    const Domain::ICoreProfile *h7 = Domain::CoreProfileCatalog::forDevice(makeH7());
    QVERIFY(h7 != nullptr);
    QCOMPARE(h7->id(), QStringLiteral("cm7-h7"));

    // v2.77：F0 = 一份档案 + 一行注册，同样生成器一行没动
    const Domain::ICoreProfile *f0 = Domain::CoreProfileCatalog::forDevice(makeF0());
    QVERIFY(f0 != nullptr);
    QCOMPARE(f0->id(), QStringLiteral("cm0-f0"));

    // v2.78：G0 = 一份档案 + 一行注册，同样生成器一行没动
    const Domain::ICoreProfile *g0 = Domain::CoreProfileCatalog::forDevice(makeG0());
    QVERIFY(g0 != nullptr);
    QCOMPARE(g0->id(), QStringLiteral("cm0-g0"));

    // v2.83：C0 = 一份档案 + 一行注册，同样生成器一行没动
    const Domain::ICoreProfile *c0 = Domain::CoreProfileCatalog::forDevice(makeC0());
    QVERIFY(c0 != nullptr);
    QCOMPARE(c0->id(), QStringLiteral("cm0-c0"));

    // v2.84：L0 = 一份档案 + 一行注册，同样生成器一行没动
    const Domain::ICoreProfile *l0 = Domain::CoreProfileCatalog::forDevice(makeL0());
    QVERIFY(l0 != nullptr);
    QCOMPARE(l0->id(), QStringLiteral("cm0-l0"));

    // v2.79：GD32E23x = 一份档案 + 一行注册，同样生成器一行没动
    const Domain::ICoreProfile *gd = Domain::CoreProfileCatalog::forDevice(makeGd32E23());
    QVERIFY(gd != nullptr);
    QCOMPARE(gd->id(), QStringLiteral("cm23-gd32e23"));

    const Domain::ICoreProfile *l5 = Domain::CoreProfileCatalog::forDevice(makeL5());
    QVERIFY(l5 != nullptr);
    QCOMPARE(l5->id(), QStringLiteral("cm33-l5"));

    // v2.81：U5 = 一份档案 + 一行注册，同样生成器一行没动
    const Domain::ICoreProfile *u5 = Domain::CoreProfileCatalog::forDevice(makeU5());
    QVERIFY(u5 != nullptr);
    QCOMPARE(u5->id(), QStringLiteral("cm33-u5"));

    const Domain::ICoreProfile *h5 = Domain::CoreProfileCatalog::forDevice(makeH5());
    QVERIFY(h5 != nullptr);
    QCOMPARE(h5->id(), QStringLiteral("cm33-h5"));

    // 不认识 L 系列（设备头是 stm32l1xx.h）→ 无档案
    Domain::DeviceDescriptor l1 = makeF1();
    l1.name = QStringLiteral("STM32L151CB");
    l1.compileHeader = QStringLiteral("Device/Include/stm32l1xx.h");
    l1.compileDefines = {QStringLiteral("STM32L151xB")};
    QVERIFY(Domain::CoreProfileCatalog::forDevice(l1) == nullptr);
}


// 核心验收：渲染器对档案接口编程。喂假 F4 档案，产出的是 FAKE 片段，不是 F1 的寄存器。
void TestCoreProfile::rendererConsumesProfileFragments()
{
    const FakeF4Profile fake;

    QStringList warnings;
    const QString sys = ProjectRenderer::syscallsSource(
        fake, QStringLiteral("stm32f4xx.h"), QStringLiteral("USART1"), &warnings);
    QVERIFY(warnings.isEmpty());
    QVERIFY(sys.contains(QStringLiteral("FAKE_BRR = 42;")));
    QVERIFY(sys.contains(QStringLiteral("/* FAKE baud USART1 */")));
    QVERIFY(sys.contains(QStringLiteral("FAKE_DR = 1;")));
    QVERIFY(sys.contains(QStringLiteral("#include \"stm32f4xx.h\"")));
    QVERIFY(!sys.contains(QStringLiteral("RCC->APB2ENR")));   // F1 的时钟使能不该出现
    QVERIFY(!sys.contains(QStringLiteral("ppre1")));

    // 选了假档案没有的串口 → 告警并回退到档案的第一个方案（仍是 FAKE，不是 USART1 的 F1 代码）
    warnings.clear();
    const QString bad = ProjectRenderer::syscallsSource(
        fake, QStringLiteral("stm32f4xx.h"), QStringLiteral("USART9"), &warnings);
    QVERIFY(!warnings.isEmpty());
    QVERIFY(bad.contains(QStringLiteral("FAKE_BRR = 42;")));

    GenerationRequest req;
    req.ledPort = QStringLiteral("A");
    req.ledPin = 5;
    req.printfUart = QStringLiteral("USART1");
    const QString mainC = ProjectRenderer::mainSource(
        fake, QStringLiteral("stm32f4xx.h"), QStringLiteral("STM32F407ZG"), req);
    QVERIFY(mainC.contains(QStringLiteral("LED_PORT->FAKE = 5;")));   // 档案给的 GPIO 片段
    QVERIFY(mainC.contains(QStringLiteral("168 MHz")));               // 档案的主频上限
    QVERIFY(!mainC.contains(QStringLiteral("72 MHz")));
    QVERIFY(!mainC.contains(QStringLiteral("CRL")));                  // F1 的 GPIO 寄存器不该出现
}

void TestCoreProfile::presetsConsumeProcessorProfile()
{
    const FakeF4Profile fake;
    GenerationRequest req;
    req.gccDir = QStringLiteral("C:/gcc");
    const QString presets = ProjectRenderer::presetsSource(
        QStringLiteral("p"), req, QStringLiteral("cortex-m4"), fake.processor(), true, true,
        QStringLiteral("p"));
    QVERIFY(presets.contains(QStringLiteral("\"MCU_CPU\": \"cortex-m4\"")));
    QVERIFY(presets.contains(QStringLiteral("\"MCU_FPU\": \"fpufv4-sp-d16\"")));
    QVERIFY(presets.contains(QStringLiteral("\"MCU_FLOAT_ABI\": \"hard\"")));
    QVERIFY(presets.contains(QStringLiteral("\"MCU_THUMB\": \"ON\"")));
}

QTEST_GUILESS_MAIN(TestCoreProfile)
#include "test_core_profile.moc"