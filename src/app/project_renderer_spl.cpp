// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.186：SPL（标准外设库）main.c 渲染，按家族 API 风格三分支——
//   * St（STM32F1 / AIR001）：RCC_APB2PeriphClockCmd / GPIO_Init 结构体式；
//   * Geehy（APM32E1）：RCM_EnableAPB2PeriphClock / GPIO_Config / USART_Config；
//   * Gd（GD32E23x / GD32F1x0 固件库）：rcu_periph_clock_enable / gpio_mode_set。
// 共享小件在 project_renderer_mains_util.h。printf 的 _write 始终走 syscalls
// 的寄存器代码（档案 uartCode），与库风格无关。

#include "project_renderer.h"
#include "project_renderer_mains_util.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::App::ProjectRenderer {

namespace {

const QString kCrLf = QStringLiteral("\r\n");

// 跨文件符号声明区的按语言条件包装（同 mains TU，v2.186 拆 TU 时复制）
void externCBegin(QStringList &out)
{
    out << QStringLiteral("#ifdef __cplusplus");
    out << QStringLiteral("extern \"C\" {");
    out << QStringLiteral("#endif");
}

void externCEnd(QStringList &out)
{
    out << QStringLiteral("#ifdef __cplusplus");
    out << QStringLiteral("}");
    out << QStringLiteral("#endif");
}

// SPL：库结构体初始化。v2.186 起按家族 API 风格三分支——ST 式（F1/AIR001：
// RCC_APB2PeriphClockCmd/GPIO_Init）、Geehy 式（APM32E1：RCM_EnableAPB2Periph
// Clock/GPIO_Config/USART_Config）、GD 式（GD32E23x/F1x0 固件库：rcu_periph_
// clock_enable/gpio_mode_set/usart_*_config）。printf 的 _write 始终走 syscalls
// 的寄存器代码（档案 uartCode），与库风格无关。

// v2.186：clockReg → SPL 总线号。APB2ENR（ST）/APBENR2（AIR）都取里面的数字；
// 没数字才走旧口径去尾三字符。
QString apbBusOf(const QString &clockReg)
{
    for (const QChar &ch : clockReg) {
        if (ch.isDigit())
            return QStringLiteral("APB%1").arg(ch);
    }
    return clockReg.left(clockReg.size() - 3);
}

// clockBit（RCC_APB2ENR_USART1EN / RCC_APBENR2_USART1EN）→ SPL 外设常量
// （RCC_APB2Periph_USART1）：取末段、去 EN 后缀、按总线号拼 ST 常量名。
QString stPeriphConstant(const Domain::UartPlan &plan)
{
    QString periph = plan.clockBit;
    periph = periph.mid(periph.lastIndexOf(QLatin1Char('_')) + 1);
    if (periph.endsWith(QLatin1String("EN")))
        periph.chop(2);
    return QStringLiteral("RCC_%1Periph_%2").arg(apbBusOf(plan.clockReg), periph);
}

QString splMainSourceSt(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                        const QString &device, const GenerationRequest &req,
                        const FamilyTraits &fam)
{
    const bool hasLed = !req.ledPort.isEmpty() && req.ledPort != QLatin1String("-");
    const QString port = req.ledPort.toUpper();
    const int pin = req.ledPin;
    const QString mhz = QString::number(profile.maxClockHz() / 1000000u);
    const QVector<Domain::UartPlan> plans = profile.uartPlans();
    const Domain::UartPlan *plan = pickUartPlan(plans, req.printfUart);
    const bool uartOff = req.printfUart == QLatin1String("-") || !plan;

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.%1 —— 由 McuPack 生成的最小可跑工程（%2，标准外设库模板）")
               .arg(req.cpp ? QStringLiteral("cpp") : QStringLiteral("c"), device);
    if (uartOff) {
        out << QStringLiteral(" * 行为：%1 MHz 主频（printf 输出已关闭）%2")
                   .arg(mhz, hasLed ? QStringLiteral(" + 点灯循环") : QStringLiteral(""));
    } else {
        out << QStringLiteral(" * 行为：%1 MHz 主频 + %2 115200 打印一行%3")
                   .arg(mhz, plan->name,
                        hasLed ? QStringLiteral(" + 点灯循环") : QStringLiteral(""));
    }
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    // v2.186：conf 显式 include——分发头不一定自动带 conf（apm32e10x.h 就不带；
    // F1/AIR 经 USE_STDPERIPH_DRIVER 链带，重复 include 有守卫无害）。conf 含
    // 基础三头 + 勾选外设头，SPL 类型与函数声明全靠它。
    out << QStringLiteral("#include \"%1\"").arg(fam.splConfHeader);
    out << QString();
    out << QStringLiteral("#include <stdio.h>");
    out << QString();
    externCBegin(out);
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QStringLiteral("extern void SystemClock_Config(void);");
    out << QStringLiteral("extern volatile unsigned char g_mcupack_clock_failed;");
    appendLvglExtern(out, req);
    externCEnd(out);
    out << QString();
    if (hasLed) {
        out << QStringLiteral("#define LED_PORT  GPIO%1").arg(port);
        out << QStringLiteral("#define LED_PIN   GPIO_Pin_%1").arg(pin);
        out << QStringLiteral("#define LED_ON    %1").arg(req.ledActiveLow ? QStringLiteral("Bit_RESET")
                                                                            : QStringLiteral("Bit_SET"));
        out << QStringLiteral("#define LED_OFF   %1").arg(req.ledActiveLow ? QStringLiteral("Bit_SET")
                                                                            : QStringLiteral("Bit_RESET"));
        out << QString();
        out << QStringLiteral("static void led_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_InitTypeDef gpio;");
        out << QStringLiteral("    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIO%1, ENABLE);").arg(port);
        out << QStringLiteral("    gpio.GPIO_Pin = GPIO_Pin_%1;").arg(pin);
        out << QStringLiteral("    gpio.GPIO_Mode = GPIO_Mode_Out_PP;");
        out << QStringLiteral("    gpio.GPIO_Speed = GPIO_Speed_50MHz;");
        out << QStringLiteral("    GPIO_Init(LED_PORT, &gpio);");
        out << QStringLiteral("    GPIO_WriteBit(LED_PORT, LED_PIN, LED_OFF);");
        out << QStringLiteral("}");
        out << QString();
        out << QStringLiteral("static void led_toggle(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_WriteBit(LED_PORT, LED_PIN,");
        out << QStringLiteral("                  (BitAction)(1u - GPIO_ReadOutputDataBit(LED_PORT, LED_PIN)));");
        out << QStringLiteral("}");
        out << QString();
    }
    if (!uartOff) {
        out << QStringLiteral("static void uart_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_InitTypeDef gpio;");
        out << QStringLiteral("    USART_InitTypeDef uart;");
        out << QStringLiteral("    /* %1 复用推挽 50MHz（TX）；RX 浮空输入 */").arg(uartComment(*plan));
        out << QStringLiteral("    RCC_APB2PeriphClockCmd(RCC_APB2Periph_%1, ENABLE);").arg(plan->port);
        out << QStringLiteral("    RCC_%1PeriphClockCmd(%2, ENABLE);")
                   .arg(apbBusOf(plan->clockReg), stPeriphConstant(*plan));
        out << QStringLiteral("    gpio.GPIO_Pin = GPIO_Pin_%1;").arg(plan->txPin);
        out << QStringLiteral("    gpio.GPIO_Mode = GPIO_Mode_AF_PP;");
        out << QStringLiteral("    gpio.GPIO_Speed = GPIO_Speed_50MHz;");
        out << QStringLiteral("    GPIO_Init(%1, &gpio);").arg(plan->port);
        out << QStringLiteral("    gpio.GPIO_Pin = GPIO_Pin_%1;").arg(plan->rxPin);
        out << QStringLiteral("    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;");
        out << QStringLiteral("    GPIO_Init(%1, &gpio);").arg(plan->port);
        out << QStringLiteral("    /* USART_Init 内部按 RCC 实际时钟算 BRR（APB1 分频也拿得准） */");
        out << QStringLiteral("    uart.USART_BaudRate = 115200u;");
        out << QStringLiteral("    uart.USART_WordLength = USART_WordLength_8b;");
        out << QStringLiteral("    uart.USART_StopBits = USART_StopBits_1;");
        out << QStringLiteral("    uart.USART_Parity = USART_Parity_No;");
        out << QStringLiteral("    uart.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;");
        out << QStringLiteral("    uart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;");
        out << QStringLiteral("    USART_Init(%1, &uart);").arg(plan->name);
        out << QStringLiteral("    USART_Cmd(%1, ENABLE);").arg(plan->name);
        out << QStringLiteral("}");
        out << QString();
    }
    out << commonDelayFn();
    appendFreertosPreamble(out, req, hasLed);
    out << QStringLiteral("int main(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemClock_Config();");
    if (!uartOff)
        out << QStringLiteral("    uart_init();");
    appendMainBody(out, device, hasLed, port, pin, delayLoopLines(hasLed), req);
    return out.join(kCrLf) + kCrLf;
}

// Geehy 式（APM32E1）：库 API 是 RCM/GPIO_Config/USART_Config 结构体式。
QString splMainSourceGeehy(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                           const QString &device, const GenerationRequest &req,
                           const FamilyTraits &fam)
{
    const bool hasLed = !req.ledPort.isEmpty() && req.ledPort != QLatin1String("-");
    const QString port = req.ledPort.toUpper();
    const int pin = req.ledPin;
    const QString mhz = QString::number(profile.maxClockHz() / 1000000u);
    const QVector<Domain::UartPlan> plans = profile.uartPlans();
    const Domain::UartPlan *plan = pickUartPlan(plans, req.printfUart);
    const bool uartOff = req.printfUart == QLatin1String("-") || !plan;

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.%1 —— 由 McuPack 生成的最小可跑工程（%2，官方标准外设库模板）")
               .arg(req.cpp ? QStringLiteral("cpp") : QStringLiteral("c"), device);
    if (uartOff) {
        out << QStringLiteral(" * 行为：%1 MHz 主频（printf 输出已关闭）%2")
                   .arg(mhz, hasLed ? QStringLiteral(" + 点灯循环") : QStringLiteral(""));
    } else {
        out << QStringLiteral(" * 行为：%1 MHz 主频 + %2 115200 打印一行%3")
                   .arg(mhz, plan->name,
                        hasLed ? QStringLiteral(" + 点灯循环") : QStringLiteral(""));
    }
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    // v2.186：conf 显式 include——分发头不一定自动带 conf（apm32e10x.h 就不带；
    // F1/AIR 经 USE_STDPERIPH_DRIVER 链带，重复 include 有守卫无害）。conf 含
    // 基础三头 + 勾选外设头，SPL 类型与函数声明全靠它。
    out << QStringLiteral("#include \"%1\"").arg(fam.splConfHeader);
    out << QString();
    out << QStringLiteral("#include <stdio.h>");
    out << QString();
    externCBegin(out);
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QStringLiteral("extern void SystemClock_Config(void);");
    out << QStringLiteral("extern volatile unsigned char g_mcupack_clock_failed;");
    appendLvglExtern(out, req);
    externCEnd(out);
    out << QString();
    if (hasLed) {
        out << QStringLiteral("#define LED_PORT  GPIO%1").arg(port);
        out << QStringLiteral("#define LED_PIN   GPIO_PIN_%1").arg(pin);
        out << QString();
        out << QStringLiteral("static void led_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_Config_T gpio;");
        out << QStringLiteral("    RCM_EnableAPB2PeriphClock(RCM_APB2_PERIPH_GPIO%1);").arg(port);
        out << QStringLiteral("    gpio.pin = GPIO_PIN_%1;").arg(pin);
        out << QStringLiteral("    gpio.mode = GPIO_MODE_OUT_PP;");
        out << QStringLiteral("    gpio.speed = GPIO_SPEED_50MHz;");
        out << QStringLiteral("    GPIO_Config(LED_PORT, &gpio);");
        // 初始灭灯：低电平点亮 = 输出高 = SetBit
        out << (req.ledActiveLow ? QStringLiteral("    GPIO_SetBit(LED_PORT, LED_PIN);")
                                 : QStringLiteral("    GPIO_ResetBit(LED_PORT, LED_PIN);"));
        out << QStringLiteral("}");
        out << QString();
        out << QStringLiteral("static void led_toggle(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    if (GPIO_ReadOutputBit(LED_PORT, LED_PIN))");
        out << QStringLiteral("        GPIO_ResetBit(LED_PORT, LED_PIN);");
        out << QStringLiteral("    else");
        out << QStringLiteral("        GPIO_SetBit(LED_PORT, LED_PIN);");
        out << QStringLiteral("}");
        out << QString();
    }
    if (!uartOff) {
        // clockBit（USART1EN）→ RCM_APB2_PERIPH_USART1；总线函数按 clockReg 的
        // 数字分派：APB2CLKEN → RCM_EnableAPB2PeriphClock，APB1CLKEN → APB1 版
        const QString bus = apbBusOf(plan->clockReg);   // APB2 / APB1
        QString periph = plan->clockBit;
        if (periph.endsWith(QLatin1String("EN")))
            periph.chop(2);   // USART1EN → USART1
        out << QStringLiteral("static void uart_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_Config_T gpio;");
        out << QStringLiteral("    USART_Config_T uart;");
        out << QStringLiteral("    /* %1 复用推挽 50MHz（TX）；RX 浮空输入 */").arg(uartComment(*plan));
        out << QStringLiteral("    RCM_EnableAPB2PeriphClock(RCM_APB2_PERIPH_%1);").arg(plan->port);
        out << QStringLiteral("    RCM_Enable%1PeriphClock(RCM_%1_PERIPH_%2);").arg(bus, periph);
        out << QStringLiteral("    gpio.pin = GPIO_PIN_%1;").arg(plan->txPin);
        out << QStringLiteral("    gpio.mode = GPIO_MODE_AF_PP;");
        out << QStringLiteral("    gpio.speed = GPIO_SPEED_50MHz;");
        out << QStringLiteral("    GPIO_Config(%1, &gpio);").arg(plan->port);
        out << QStringLiteral("    gpio.pin = GPIO_PIN_%1;").arg(plan->rxPin);
        out << QStringLiteral("    gpio.mode = GPIO_MODE_IN_FLOATING;");
        out << QStringLiteral("    GPIO_Config(%1, &gpio);").arg(plan->port);
        out << QStringLiteral("    /* USART_Config 内部按 RCM 实际时钟算 BR（APB1 分频也拿得准） */");
        out << QStringLiteral("    uart.baudRate = 115200u;");
        out << QStringLiteral("    uart.wordLength = USART_WORD_LEN_8B;");
        out << QStringLiteral("    uart.stopBits = USART_STOP_BIT_1;");
        out << QStringLiteral("    uart.parity = USART_PARITY_NONE;");
        out << QStringLiteral("    uart.mode = USART_MODE_TX_RX;");
        out << QStringLiteral("    uart.hardwareFlow = USART_HARDWARE_FLOW_NONE;");
        out << QStringLiteral("    USART_Config(%1, &uart);").arg(plan->name);
        out << QStringLiteral("    USART_Enable(%1);").arg(plan->name);
        out << QStringLiteral("}");
        out << QString();
    }
    out << commonDelayFn();
    appendFreertosPreamble(out, req, hasLed);
    out << QStringLiteral("int main(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemClock_Config();");
    if (!uartOff)
        out << QStringLiteral("    uart_init();");
    appendMainBody(out, device, hasLed, port, pin, delayLoopLines(hasLed), req);
    return out.join(kCrLf) + kCrLf;
}

// GD 式（GD32E23x / GD32F1x0 固件库）：rcu_periph_clock_enable + gpio_mode_set
// 宏式 API。USART0/1 引脚复用都是 AF1。
QString splMainSourceGd(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                        const QString &device, const GenerationRequest &req,
                        const FamilyTraits &fam)
{
    const bool hasLed = !req.ledPort.isEmpty() && req.ledPort != QLatin1String("-");
    const QString port = req.ledPort.toUpper();
    const int pin = req.ledPin;
    const QString mhz = QString::number(profile.maxClockHz() / 1000000u);
    const QVector<Domain::UartPlan> plans = profile.uartPlans();
    const Domain::UartPlan *plan = pickUartPlan(plans, req.printfUart);
    const bool uartOff = req.printfUart == QLatin1String("-") || !plan;

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.%1 —— 由 McuPack 生成的最小可跑工程（%2，官方固件库模板）")
               .arg(req.cpp ? QStringLiteral("cpp") : QStringLiteral("c"), device);
    if (uartOff) {
        out << QStringLiteral(" * 行为：%1 MHz 主频（printf 输出已关闭）%2")
                   .arg(mhz, hasLed ? QStringLiteral(" + 点灯循环") : QStringLiteral(""));
    } else {
        out << QStringLiteral(" * 行为：%1 MHz 主频 + %2 115200 打印一行%3")
                   .arg(mhz, plan->name,
                        hasLed ? QStringLiteral(" + 点灯循环") : QStringLiteral(""));
    }
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    // v2.186：conf 显式 include——分发头不一定自动带 conf（apm32e10x.h 就不带；
    // F1/AIR 经 USE_STDPERIPH_DRIVER 链带，重复 include 有守卫无害）。conf 含
    // 基础三头 + 勾选外设头，SPL 类型与函数声明全靠它。
    out << QStringLiteral("#include \"%1\"").arg(fam.splConfHeader);
    out << QString();
    out << QStringLiteral("#include <stdio.h>");
    out << QString();
    externCBegin(out);
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QStringLiteral("extern void SystemClock_Config(void);");
    out << QStringLiteral("extern volatile unsigned char g_mcupack_clock_failed;");
    appendLvglExtern(out, req);
    externCEnd(out);
    out << QString();
    if (hasLed) {
        out << QStringLiteral("#define LED_PORT  GPIO%1").arg(port);
        out << QStringLiteral("#define LED_PIN   GPIO_PIN_%1").arg(pin);
        out << QString();
        out << QStringLiteral("static void led_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    rcu_periph_clock_enable(RCU_GPIO%1);").arg(port);
        out << QStringLiteral("    gpio_mode_set(LED_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, LED_PIN);");
        out << QStringLiteral("    gpio_output_options_set(LED_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, LED_PIN);");
        // 初始灭灯：低电平点亮 = 输出高 = gpio_bit_set
        out << (req.ledActiveLow ? QStringLiteral("    gpio_bit_set(LED_PORT, LED_PIN);")
                                 : QStringLiteral("    gpio_bit_reset(LED_PORT, LED_PIN);"));
        out << QStringLiteral("}");
        out << QString();
        out << QStringLiteral("static void led_toggle(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    gpio_bit_toggle(LED_PORT, LED_PIN);");
        out << QStringLiteral("}");
        out << QString();
    }
    if (!uartOff) {
        // clockBit（RCU_APB2EN_USART0EN）→ RCU_USART0；GPIO 时钟从 port 拼
        QString periph = plan->clockBit;
        periph = periph.mid(periph.lastIndexOf(QLatin1Char('_')) + 1);
        if (periph.endsWith(QLatin1String("EN")))
            periph.chop(2);   // USART0EN → USART0
        out << QStringLiteral("static void uart_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    /* %1 TX=PA%2/RX=PA%3，复用 AF1 */")
                   .arg(uartComment(*plan)).arg(plan->txPin).arg(plan->rxPin);
        out << QStringLiteral("    rcu_periph_clock_enable(RCU_%1);").arg(plan->port);
        out << QStringLiteral("    rcu_periph_clock_enable(RCU_%1);").arg(periph);
        out << QStringLiteral("    gpio_af_set(%1, GPIO_AF_1, GPIO_PIN_%2);").arg(plan->port).arg(plan->txPin);
        out << QStringLiteral("    gpio_af_set(%1, GPIO_AF_1, GPIO_PIN_%2);").arg(plan->port).arg(plan->rxPin);
        out << QStringLiteral("    /* TX 复用推挽 50MHz；RX 复用输入上拉 */");
        out << QStringLiteral("    gpio_mode_set(%1, GPIO_MODE_AF, GPIO_PUPD_NONE, GPIO_PIN_%2);")
                   .arg(plan->port).arg(plan->txPin);
        out << QStringLiteral("    gpio_output_options_set(%1, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, GPIO_PIN_%2);")
                   .arg(plan->port).arg(plan->txPin);
        out << QStringLiteral("    gpio_mode_set(%1, GPIO_MODE_AF, GPIO_PUPD_PULLUP, GPIO_PIN_%2);")
                   .arg(plan->port).arg(plan->rxPin);
        out << QStringLiteral("    /* usart_baudrate_set 内部按 RCU 实际时钟算分频 */");
        out << QStringLiteral("    usart_deinit(%1);").arg(plan->name);
        out << QStringLiteral("    usart_baudrate_set(%1, 115200U);").arg(plan->name);
        out << QStringLiteral("    usart_word_length_set(%1, USART_WL_8BIT);").arg(plan->name);
        out << QStringLiteral("    usart_stop_bit_set(%1, USART_STB_1BIT);").arg(plan->name);
        out << QStringLiteral("    usart_parity_config(%1, USART_PM_NONE);").arg(plan->name);
        out << QStringLiteral("    usart_transmit_config(%1, USART_TRANSMIT_ENABLE);").arg(plan->name);
        out << QStringLiteral("    usart_receive_config(%1, USART_RECEIVE_ENABLE);").arg(plan->name);
        out << QStringLiteral("    usart_enable(%1);").arg(plan->name);
        out << QStringLiteral("}");
        out << QString();
    }
    out << commonDelayFn();
    appendFreertosPreamble(out, req, hasLed);
    out << QStringLiteral("int main(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemClock_Config();");
    if (!uartOff)
        out << QStringLiteral("    uart_init();");
    appendMainBody(out, device, hasLed, port, pin, delayLoopLines(hasLed), req);
    return out.join(kCrLf) + kCrLf;
}

// GD 旧版固件库（GD32F10x/GD32F30x，v2.188）：API 是 gpio_init(port,mode,speed,pin)
// + gpio_bit_set/reset + gpio_output_bit_get，没有 gpio_mode_set/gpio_af_set/
// gpio_bit_toggle（那是 E23x/F1x0/F4 的新库）。串口函数名与新版一致，仍按
// RCU 实际时钟算波特率；默认引脚不配 AFIO 重映射。
QString splMainSourceGdLegacy(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                              const QString &device, const GenerationRequest &req,
                              const FamilyTraits &fam)
{
    const bool hasLed = !req.ledPort.isEmpty() && req.ledPort != QLatin1String("-");
    const QString port = req.ledPort.toUpper();
    const int pin = req.ledPin;
    const QString mhz = QString::number(profile.maxClockHz() / 1000000u);
    const QVector<Domain::UartPlan> plans = profile.uartPlans();
    const Domain::UartPlan *plan = pickUartPlan(plans, req.printfUart);
    const bool uartOff = req.printfUart == QLatin1String("-") || !plan;

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.%1 —— 由 McuPack 生成的最小可跑工程（%2，官方固件库模板）")
               .arg(req.cpp ? QStringLiteral("cpp") : QStringLiteral("c"), device);
    if (uartOff)
        out << QStringLiteral(" * 行为：%1 MHz 主频（printf 输出已关闭）%2")
                   .arg(mhz, hasLed ? QStringLiteral(" + 点灯循环") : QStringLiteral(""));
    else
        out << QStringLiteral(" * 行为：%1 MHz 主频 + %2 115200 打印一行%3")
                   .arg(mhz, plan->name,
                        hasLed ? QStringLiteral(" + 点灯循环") : QStringLiteral(""));
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QStringLiteral("#include \"%1\"").arg(fam.splConfHeader);
    out << QString();
    out << QStringLiteral("#include <stdio.h>");
    out << QString();
    externCBegin(out);
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QStringLiteral("extern void SystemClock_Config(void);");
    out << QStringLiteral("extern volatile unsigned char g_mcupack_clock_failed;");
    appendLvglExtern(out, req);
    externCEnd(out);
    out << QString();
    if (hasLed) {
        out << QStringLiteral("#define LED_PORT  GPIO%1").arg(port);
        out << QStringLiteral("#define LED_PIN   GPIO_PIN_%1").arg(pin);
        out << QString();
        out << QStringLiteral("static void led_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    rcu_periph_clock_enable(RCU_GPIO%1);").arg(port);
        out << QStringLiteral("    gpio_init(LED_PORT, GPIO_MODE_OUT_PP, GPIO_OSPEED_50MHZ, LED_PIN);");
        out << (req.ledActiveLow ? QStringLiteral("    gpio_bit_set(LED_PORT, LED_PIN);")
                                 : QStringLiteral("    gpio_bit_reset(LED_PORT, LED_PIN);"));
        out << QStringLiteral("}");
        out << QString();
        out << QStringLiteral("static void led_toggle(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    if (gpio_output_bit_get(LED_PORT, LED_PIN) == SET)");
        out << QStringLiteral("        gpio_bit_reset(LED_PORT, LED_PIN);");
        out << QStringLiteral("    else");
        out << QStringLiteral("        gpio_bit_set(LED_PORT, LED_PIN);");
        out << QStringLiteral("}");
        out << QString();
    }
    if (!uartOff) {
        QString periph = plan->clockBit;
        periph = periph.mid(periph.lastIndexOf(QLatin1Char('_')) + 1);
        if (periph.endsWith(QLatin1String("EN")))
            periph.chop(2);
        out << QStringLiteral("static void uart_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    /* %1 TX=PA%2/RX=PA%3：旧 GD 库默认映射，无需 AFIO 重映射 */")
                   .arg(uartComment(*plan)).arg(plan->txPin).arg(plan->rxPin);
        out << QStringLiteral("    rcu_periph_clock_enable(RCU_%1);").arg(plan->port);
        out << QStringLiteral("    rcu_periph_clock_enable(RCU_%1);").arg(periph);
        out << QStringLiteral("    gpio_init(%1, GPIO_MODE_AF_PP, GPIO_OSPEED_50MHZ, GPIO_PIN_%2);")
                   .arg(plan->port).arg(plan->txPin);
        out << QStringLiteral("    gpio_init(%1, GPIO_MODE_IN_FLOATING, GPIO_OSPEED_50MHZ, GPIO_PIN_%2);")
                   .arg(plan->port).arg(plan->rxPin);
        out << QStringLiteral("    /* 库函数按 RCU 实际 APB 分频算 BAUD */");
        out << QStringLiteral("    usart_deinit(%1);").arg(plan->name);
        out << QStringLiteral("    usart_baudrate_set(%1, 115200U);").arg(plan->name);
        out << QStringLiteral("    usart_word_length_set(%1, USART_WL_8BIT);").arg(plan->name);
        out << QStringLiteral("    usart_stop_bit_set(%1, USART_STB_1BIT);").arg(plan->name);
        out << QStringLiteral("    usart_parity_config(%1, USART_PM_NONE);").arg(plan->name);
        out << QStringLiteral("    usart_transmit_config(%1, USART_TRANSMIT_ENABLE);").arg(plan->name);
        out << QStringLiteral("    usart_receive_config(%1, USART_RECEIVE_ENABLE);").arg(plan->name);
        out << QStringLiteral("    usart_enable(%1);").arg(plan->name);
        out << QStringLiteral("}");
        out << QString();
    }
    out << commonDelayFn();
    appendFreertosPreamble(out, req, hasLed);
    out << QStringLiteral("int main(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemClock_Config();");
    if (!uartOff)
        out << QStringLiteral("    uart_init();");
    appendMainBody(out, device, hasLed, port, pin, delayLoopLines(hasLed), req);
    return out.join(kCrLf) + kCrLf;
}

// v2.189：AT32（AT32F403，AT32 自有 API）：crm_periph_clock_enable(value, TRUE)/
// gpio_init 结构体 / usart_init 四参。
QString splMainSourceAt(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                        const QString &device, const GenerationRequest &req,
                        const FamilyTraits &fam)
{
    const bool hasLed = !req.ledPort.isEmpty() && req.ledPort != QLatin1String("-");
    const QString port = req.ledPort.toUpper();
    const int pin = req.ledPin;
    const QString mhz = QString::number(profile.maxClockHz() / 1000000u);
    const QVector<Domain::UartPlan> plans = profile.uartPlans();
    const Domain::UartPlan *plan = pickUartPlan(plans, req.printfUart);
    const bool uartOff = req.printfUart == QLatin1String("-") || !plan;

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.%1 —— 由 McuPack 生成的最小可跑工程（%2，官方固件库模板）")
               .arg(req.cpp ? QStringLiteral("cpp") : QStringLiteral("c"), device);
    if (uartOff)
        out << QStringLiteral(" * 行为：%1 MHz 主频（printf 输出已关闭）%2")
                   .arg(mhz, hasLed ? QStringLiteral(" + 点灯循环") : QStringLiteral(""));
    else
        out << QStringLiteral(" * 行为：%1 MHz 主频 + %2 115200 打印一行%3")
                   .arg(mhz, plan->name,
                        hasLed ? QStringLiteral(" + 点灯循环") : QStringLiteral(""));
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QStringLiteral("#include \"%1\"").arg(fam.splConfHeader);
    out << QString();
    out << QStringLiteral("#include <stdio.h>");
    out << QString();
    externCBegin(out);
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QStringLiteral("extern void SystemClock_Config(void);");
    out << QStringLiteral("extern volatile unsigned char g_mcupack_clock_failed;");
    appendLvglExtern(out, req);
    externCEnd(out);
    out << QString();
    if (hasLed) {
        out << QStringLiteral("#define LED_PORT  GPIO%1").arg(port);
        out << QStringLiteral("#define LED_PIN   GPIO_PINS_%1").arg(pin);
        out << QString();
        out << QStringLiteral("static void led_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    crm_periph_clock_enable(CRM_GPIO%1_PERIPH_CLOCK, TRUE);").arg(port);
        out << QStringLiteral("    gpio_init_type gpio_init_struct;");
        out << QStringLiteral("    gpio_default_para_init(&gpio_init_struct);");
        out << QStringLiteral("    gpio_init_struct.gpio_pins = LED_PIN;");
        out << QStringLiteral("    gpio_init_struct.gpio_mode = GPIO_MODE_OUTPUT;");
        out << QStringLiteral("    gpio_init_struct.gpio_out_type = GPIO_OUTPUT_PUSH_PULL;");
        out << QStringLiteral("    gpio_init_struct.gpio_pull = GPIO_PULL_NONE;");
        out << QStringLiteral("    gpio_init_struct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;");
        out << QStringLiteral("    gpio_init(LED_PORT, &gpio_init_struct);");
        out << (req.ledActiveLow ? QStringLiteral("    gpio_bits_write(LED_PORT, LED_PIN, TRUE);")
                                 : QStringLiteral("    gpio_bits_write(LED_PORT, LED_PIN, FALSE);"));
        out << QStringLiteral("}");
        out << QString();
        out << QStringLiteral("static void led_toggle(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    gpio_bits_toggle(LED_PORT, LED_PIN);");
        out << QStringLiteral("}");
        out << QString();
    }
    if (!uartOff) {
        out << QStringLiteral("static void uart_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    crm_periph_clock_enable(%1, TRUE);").arg(plan->portClockBit);
        out << QStringLiteral("    crm_periph_clock_enable(%1, TRUE);").arg(plan->clockBit);
        out << QStringLiteral("    /* %1 TX=PA%2（复用推挽）/ RX=PA%3（浮空输入），库默认映射 */")
                   .arg(uartComment(*plan)).arg(plan->txPin).arg(plan->rxPin);
        out << QStringLiteral("    gpio_init_type gpio_init_struct;");
        out << QStringLiteral("    gpio_default_para_init(&gpio_init_struct);");
        out << QStringLiteral("    gpio_init_struct.gpio_pins = GPIO_PINS_%1;").arg(plan->txPin);
        out << QStringLiteral("    gpio_init_struct.gpio_mode = GPIO_MODE_MUX;");
        out << QStringLiteral("    gpio_init_struct.gpio_out_type = GPIO_OUTPUT_PUSH_PULL;");
        out << QStringLiteral("    gpio_init_struct.gpio_pull = GPIO_PULL_NONE;");
        out << QStringLiteral("    gpio_init_struct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;");
        out << QStringLiteral("    gpio_init(%1, &gpio_init_struct);").arg(plan->port);
        out << QStringLiteral("    gpio_init_struct.gpio_pins = GPIO_PINS_%1;").arg(plan->rxPin);
        out << QStringLiteral("    gpio_init_struct.gpio_mode = GPIO_MODE_INPUT;");
        out << QStringLiteral("    gpio_init_struct.gpio_pull = GPIO_PULL_NONE;");
        out << QStringLiteral("    gpio_init(%1, &gpio_init_struct);").arg(plan->port);
        out << QStringLiteral("    /* 库函数按 CRM 实际 APB 分频算 BAUDR */");
        out << QStringLiteral("    usart_init(%1, 115200U, USART_DATA_8BITS, USART_STOP_1_BIT);")
                   .arg(plan->name);
        out << QStringLiteral("    usart_parity_selection_config(%1, USART_PARITY_NONE);")
                   .arg(plan->name);
        out << QStringLiteral("    usart_transmitter_enable(%1, TRUE);").arg(plan->name);
        out << QStringLiteral("    usart_receiver_enable(%1, TRUE);").arg(plan->name);
        out << QStringLiteral("    usart_enable(%1, TRUE);").arg(plan->name);
        out << QStringLiteral("}");
        out << QString();
    }
    out << commonDelayFn();
    appendFreertosPreamble(out, req, hasLed);
    out << QStringLiteral("int main(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemClock_Config();");
    if (!uartOff)
        out << QStringLiteral("    uart_init();");
    appendMainBody(out, device, hasLed, port, pin, delayLoopLines(hasLed), req);
    return out.join(kCrLf) + kCrLf;
}

} // namespace

QString splMainSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                      const QString &device, const GenerationRequest &req,
                      const FamilyTraits &fam)
{
    if (fam.splFlavor == FamilyTraits::SplFlavor::Geehy)
        return splMainSourceGeehy(profile, deviceHeader, device, req, fam);
    if (fam.splFlavor == FamilyTraits::SplFlavor::GdLegacy)
        return splMainSourceGdLegacy(profile, deviceHeader, device, req, fam);
    if (fam.splFlavor == FamilyTraits::SplFlavor::At)
        return splMainSourceAt(profile, deviceHeader, device, req, fam);
    if (fam.splFlavor == FamilyTraits::SplFlavor::Gd)
        return splMainSourceGd(profile, deviceHeader, device, req, fam);
    if (fam.splFlavor == FamilyTraits::SplFlavor::Whxy)
        return splMainSourceWhxy(profile, deviceHeader, device, req, fam);
    if (fam.splFlavor == FamilyTraits::SplFlavor::Nsing)
        return splMainSourceNsing(profile, deviceHeader, device, req, fam);
    return splMainSourceSt(profile, deviceHeader, device, req, fam);
}

} // namespace McuPack::App::ProjectRenderer
