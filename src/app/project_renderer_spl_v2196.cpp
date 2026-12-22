// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.196：SPL（标准外设库）main.c 渲染 —— CW32 官方库与 NSING N32G430 SPL。
// 从 project_renderer_spl.cpp 拆出独立 TU（800 行护栏）：两种库的 API 都是
// 结构体初始化风格，但函数族与端口/串口命名完全不同。

#include "project_renderer.h"
#include "project_renderer_mains_util.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::App::ProjectRenderer {

namespace {

const QString kCrLf = QStringLiteral("\r\n");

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

// 两种 SPL 共用的文件头 + 显式 conf include + extern 声明 + 可选 assert_failed 钩子。
void splPrologue(QStringList &out, const GenerationRequest &req, const QString &device,
                 const QString &mhz, const Domain::UartPlan *plan, bool uartOff, bool hasLed,
                 const QString &deviceHeader, const FamilyTraits &fam, bool assertHook)
{
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.%1 —— 由 McuPack 生成的最小可跑工程（%2，官方固件库模板）")
               .arg(req.cpp ? QStringLiteral("cpp") : QStringLiteral("c"), device);
    if (uartOff) {
        out << QStringLiteral(" * 行为：%1 MHz 主频（printf 输出已关闭）%2")
                   .arg(mhz, hasLed ? QStringLiteral(" + 点灯循环") : QStringLiteral(""));
    } else {
        out << QStringLiteral(" * 行为：%1 MHz 主频 + %2 115200 打印一行%3")
                   .arg(mhz, plan->name, hasLed ? QStringLiteral(" + 点灯循环") : QStringLiteral(""));
    }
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
    if (assertHook)
        out << QStringLiteral("void assert_failed(uint8_t *file, uint32_t line);");
    externCEnd(out);
    out << QString();
    if (assertHook) {
        out << QStringLiteral("/* CW32 base_types.h 无条件开启 USE_FULL_ASSERT，库内 assert_param 需要该符号 */");
        externCBegin(out);
        out << QStringLiteral("void assert_failed(uint8_t *file, uint32_t line)");
        out << QStringLiteral("{");
        out << QStringLiteral("    (void)file;");
        out << QStringLiteral("    (void)line;");
        out << QStringLiteral("    for (;;) {");
        out << QStringLiteral("    }");
        out << QStringLiteral("}");
        externCEnd(out);
        out << QString();
    }
}

QString splTail(QStringList &out, const QString &device, bool uartOff, bool hasLed,
                const QString &port, int pin, const GenerationRequest &req)
{
    out << commonDelayFn();
    out << QStringLiteral("int main(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemClock_Config();");
    if (!uartOff)
        out << QStringLiteral("    uart_init();");
    appendMainBody(out, device, hasLed, port, pin, delayLoopLines(hasLed), req);
    return out.join(kCrLf) + kCrLf;
}

} // namespace

// 武汉芯源 CW32F030（M0+，64MHz）：RCC_AHBPeriphClk_Enable / GPIO_Init 结构体 /
// USART_Init（UART1→CW_UART1，外设头 cw32f030_uart.h，符号仍是 USART_*）。
QString splMainSourceWhxy(const Domain::ICoreProfile &profile, const QString &deviceHeader,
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
    splPrologue(out, req, device, mhz, plan, uartOff, hasLed, deviceHeader, fam, true);
    if (hasLed) {
        out << QStringLiteral("#define LED_PORT  CW_GPIO%1").arg(port);
        out << QStringLiteral("#define LED_PIN   GPIO_PIN_%1").arg(pin);
        out << QString();
        out << QStringLiteral("static void led_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_InitTypeDef gpio;");
        out << QStringLiteral("    RCC_AHBPeriphClk_Enable(RCC_AHB_PERIPH_GPIO%1, ENABLE);").arg(port);
        out << QStringLiteral("    gpio.Pins = LED_PIN;");
        out << QStringLiteral("    gpio.Mode = GPIO_MODE_OUTPUT_PP;");
        out << QStringLiteral("    gpio.Speed = GPIO_SPEED_HIGH;");
        out << QStringLiteral("    gpio.IT = GPIO_IT_NONE;");
        out << QStringLiteral("    GPIO_Init(LED_PORT, &gpio);");
        out << (req.ledActiveLow ? QStringLiteral("    GPIO_WritePin(LED_PORT, LED_PIN, GPIO_Pin_SET);")
                                 : QStringLiteral("    GPIO_WritePin(LED_PORT, LED_PIN, GPIO_Pin_RESET);"));
        out << QStringLiteral("}");
        out << QString();
        out << QStringLiteral("static void led_toggle(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_TogglePin(LED_PORT, LED_PIN);");
        out << QStringLiteral("}");
        out << QString();
    }
    if (!uartOff) {
        const QString clkFn = plan->onApb1 ? QStringLiteral("RCC_APBPeriphClk_Enable1")
                                           : QStringLiteral("RCC_APBPeriphClk_Enable2");
        const QString periph = QStringLiteral("RCC_%1_PERIPH_%2")
                                   .arg(plan->onApb1 ? QStringLiteral("APB1") : QStringLiteral("APB2"),
                                        plan->name);
        out << QStringLiteral("static void uart_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_InitTypeDef gpio;");
        out << QStringLiteral("    USART_InitTypeDef uart;");
        out << QStringLiteral("    /* %1 TX=PA%2/RX=PA%3，默认复用 AF2 */")
                   .arg(uartComment(*plan)).arg(plan->txPin).arg(plan->rxPin);
        out << QStringLiteral("    RCC_AHBPeriphClk_Enable(RCC_AHB_PERIPH_%1, ENABLE);").arg(plan->port);
        out << QStringLiteral("    %1(%2, ENABLE);").arg(clkFn, periph);
        out << QStringLiteral("    PA%1_AFx_%2TXD();")
                   .arg(QString::number(plan->txPin).rightJustified(2, QLatin1Char('0')), plan->name);
        out << QStringLiteral("    PA%1_AFx_%2RXD();")
                   .arg(QString::number(plan->rxPin).rightJustified(2, QLatin1Char('0')), plan->name);
        out << QStringLiteral("    gpio.Pins = GPIO_PIN_%1;").arg(plan->txPin);
        out << QStringLiteral("    gpio.Mode = GPIO_MODE_OUTPUT_PP;");
        out << QStringLiteral("    gpio.Speed = GPIO_SPEED_HIGH;");
        out << QStringLiteral("    gpio.IT = GPIO_IT_NONE;");
        out << QStringLiteral("    GPIO_Init(CW_%1, &gpio);").arg(plan->port);
        out << QStringLiteral("    gpio.Pins = GPIO_PIN_%1;").arg(plan->rxPin);
        out << QStringLiteral("    gpio.Mode = GPIO_MODE_INPUT_PULLUP;");
        out << QStringLiteral("    GPIO_Init(CW_%1, &gpio);").arg(plan->port);
        out << QStringLiteral("    /* 库函数按 USART_UclkFreq 算 BRRI/BRRF；PCLK=SYSCLK=64MHz */");
        out << QStringLiteral("    uart.USART_BaudRate = 115200U;");
        out << QStringLiteral("    uart.USART_Over = USART_Over_16;");
        out << QStringLiteral("    uart.USART_Source = USART_Source_PCLK;");
        out << QStringLiteral("    uart.USART_UclkFreq = SystemCoreClock;");
        out << QStringLiteral("    uart.USART_StartBit = USART_StartBit_FE;");
        out << QStringLiteral("    uart.USART_StopBits = USART_StopBits_1;");
        out << QStringLiteral("    uart.USART_Parity = USART_Parity_No;");
        out << QStringLiteral("    uart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;");
        out << QStringLiteral("    uart.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;");
        out << QStringLiteral("    USART_Init(CW_%1, &uart);").arg(plan->name);
        out << QStringLiteral("}");
        out << QString();
    }
    return splTail(out, device, uartOff, hasLed, port, pin, req);
}

// 国民技术 N32G430（M4F，128MHz）：RCC_*_Peripheral_Clock_Enable /
// GPIO_Peripheral_Initialize（GPIO_InitType）/ USART_Initializes + USART_Enable。
QString splMainSourceNsing(const Domain::ICoreProfile &profile, const QString &deviceHeader,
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
    splPrologue(out, req, device, mhz, plan, uartOff, hasLed, deviceHeader, fam, false);
    if (hasLed) {
        out << QStringLiteral("#define LED_PORT  GPIO%1").arg(port);
        out << QStringLiteral("#define LED_PIN   GPIO_PIN_%1").arg(pin);
        out << QString();
        out << QStringLiteral("static void led_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_InitType gpio;");
        out << QStringLiteral("    RCC_AHB_Peripheral_Clock_Enable(RCC_AHB_PERIPH_GPIO%1);").arg(port);
        out << QStringLiteral("    GPIO_Structure_Initialize(&gpio);");
        out << QStringLiteral("    gpio.Pin = LED_PIN;");
        out << QStringLiteral("    gpio.GPIO_Mode = GPIO_MODE_OUT_PP;");
        out << QStringLiteral("    gpio.GPIO_Pull = GPIO_NO_PULL;");
        out << QStringLiteral("    gpio.GPIO_Slew_Rate = GPIO_SLEW_RATE_FAST;");
        out << QStringLiteral("    gpio.GPIO_Current = GPIO_DS_2MA;");
        out << QStringLiteral("    GPIO_Peripheral_Initialize(LED_PORT, &gpio);");
        out << (req.ledActiveLow ? QStringLiteral("    GPIO_Pins_Set(LED_PORT, LED_PIN);")
                                 : QStringLiteral("    GPIO_Pins_Reset(LED_PORT, LED_PIN);"));
        out << QStringLiteral("}");
        out << QString();
        out << QStringLiteral("static void led_toggle(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_Pin_Toggle(LED_PORT, LED_PIN);");
        out << QStringLiteral("}");
        out << QString();
    }
    if (!uartOff) {
        const QString clkFn = plan->onApb1 ? QStringLiteral("RCC_APB1_Peripheral_Clock_Enable")
                                           : QStringLiteral("RCC_APB2_Peripheral_Clock_Enable");
        const QString periph = QStringLiteral("RCC_%1_PERIPH_%2")
                                   .arg(plan->onApb1 ? QStringLiteral("APB1") : QStringLiteral("APB2"),
                                        plan->name);
        out << QStringLiteral("static void uart_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_InitType gpio;");
        out << QStringLiteral("    USART_InitType uart;");
        out << QStringLiteral("    /* %1 TX/RX 复用 AF5（USART1 APB2、USART2 APB1） */").arg(uartComment(*plan));
        out << QStringLiteral("    RCC_AHB_Peripheral_Clock_Enable(RCC_AHB_PERIPH_%1);").arg(plan->port);
        out << QStringLiteral("    %1(%2);").arg(clkFn, periph);
        out << QStringLiteral("    GPIO_Structure_Initialize(&gpio);");
        out << QStringLiteral("    gpio.Pin = GPIO_PIN_%1;").arg(plan->txPin);
        out << QStringLiteral("    gpio.GPIO_Mode = GPIO_MODE_AF_PP;");
        out << QStringLiteral("    gpio.GPIO_Pull = GPIO_NO_PULL;");
        out << QStringLiteral("    gpio.GPIO_Alternate = GPIO_AF5_%1;").arg(plan->name);
        out << QStringLiteral("    GPIO_Peripheral_Initialize(%1, &gpio);").arg(plan->port);
        out << QStringLiteral("    gpio.Pin = GPIO_PIN_%1;").arg(plan->rxPin);
        out << QStringLiteral("    gpio.GPIO_Pull = GPIO_PULL_UP;");
        out << QStringLiteral("    GPIO_Peripheral_Initialize(%1, &gpio);").arg(plan->port);
        out << QStringLiteral("    /* 库函数按 RCC 实际 APB1/2 分频算 BRCF */");
        out << QStringLiteral("    USART_Structure_Initializes(&uart);");
        out << QStringLiteral("    uart.BaudRate = 115200U;");
        out << QStringLiteral("    USART_Initializes(%1, &uart);").arg(plan->name);
        out << QStringLiteral("    USART_Enable(%1);").arg(plan->name);
        out << QStringLiteral("}");
        out << QString();
    }
    return splTail(out, device, uartOff, hasLed, port, pin, req);
}

} // namespace McuPack::App::ProjectRenderer