// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.107 M2：从 project_renderer.cpp 拆出的 main.c 家族渲染（纯函数）。
// mainSource 通用框架 + SPL/LL/HAL 三套模板 main（P0-4）+ 跨文件符号 extern C 包装。
// 分区/启动/CMake 渲染见 project_renderer.cpp / _partitions.cpp / _cmake.cpp。


#include "project_renderer.h"

#include "partitions.h"
#include "project_document.h"   // v2.124：USER CODE BEGIN/END 标记字面量同源

#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>

#include <algorithm>

namespace McuPack::App::ProjectRenderer {

const QString kCrLf = QStringLiteral("\r\n");

// 审核问题 10：器件名等外部字符串不能原样拼进 C 字符串字面量——名字里出现
// 引号/反斜杠会把生成代码变成另一段语义。控制字符用三位八进制（\x 后跟十六
// 进制字符会被 C 吃进同一个转义，\ooo 无歧义）。
QString cStringLiteral(const QString &raw)
{
    QString out;
    out.reserve(raw.size() + 2);
    for (const QChar ch : raw) {
        const ushort u = ch.unicode();
        if (ch == QLatin1Char('\\'))
            out += QStringLiteral("\\\\");
        else if (ch == QLatin1Char('"'))
            out += QStringLiteral("\\\"");
        else if (u == '\r')
            out += QStringLiteral("\\r");
        else if (u == '\n')
            out += QStringLiteral("\\n");
        else if (u == '\t')
            out += QStringLiteral("\\t");
        else if (u < 0x20 || u == 0x7f)
            out += QStringLiteral("\\%1").arg(u, 3, 8, QLatin1Char('0'));
        else
            out.append(ch);
    }
    return out;
}

// M49：跨文件符号声明区（定义都在 .c 侧）的按语言条件包装——C TU 里零影响，
// C++ TU 里保住 C 链接；同一份渲染函数双语言通吃，host_sim 的 cl 直编 C 不受影响。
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

// main.c：通用框架（printf / 延时 / 循环）+ 档案给出的 GPIO 点灯片段。
// 主频注释取档案上限，点灯的模式位/时钟使能问档案要 —— 不再写死 F1 的 CRL/72 MHz。
QString mainSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                   const QString &device, const GenerationRequest &req)
{
    const bool hasLed = !req.ledPort.isEmpty() && req.ledPort != QLatin1String("-");
    const QString port = req.ledPort.toUpper();
    const QString portObj = QStringLiteral("GPIO") + port;
    const int pin = req.ledPin;
    const QString mhz = QString::number(profile.maxClockHz() / 1000000u);

    // 注释里的串口与 syscalls.c 的实际选项一致（D14：大小写不敏感匹配档案方案，
    // 匹配不上回退第一个——与 syscallsSource 的解析同口径，注释不再与实际打印
    // 串口不一致）。档案无方案时与 syscalls 一致视为关闭（D19 配套）。
    const QVector<Domain::UartPlan> plans = profile.uartPlans();
    const QString defaultUart = plans.isEmpty() ? QString() : plans.first().name;
    const bool uartOff = req.printfUart == QLatin1String("-") || plans.isEmpty();
    QString uartName;
    if (!uartOff && !req.printfUart.trimmed().isEmpty()) {
        const QString wanted = req.printfUart.trimmed();
        uartName = defaultUart;   // 匹配不上时与 syscalls 的回退一致
        for (const Domain::UartPlan &p : plans) {
            if (wanted.compare(p.name, Qt::CaseInsensitive) == 0) {
                uartName = p.name;
                break;
            }
        }
    } else {
        uartName = defaultUart;
    }

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.%1 —— 由 McuPack 生成的最小可跑工程（%2）")
               .arg(req.cpp ? QStringLiteral("cpp") : QStringLiteral("c"), device);
    if (uartOff) {
        out << QStringLiteral(" * 行为：%1 MHz 主频（printf 输出已关闭）%2")
                   .arg(mhz,
                        hasLed ? QStringLiteral(" + %1P%2 点灯（%3电平点亮）")
                                     .arg(port, QString::number(pin),
                                          req.ledActiveLow ? QStringLiteral("低") : QStringLiteral("高"))
                               : QStringLiteral(""));
    } else {
        out << QStringLiteral(" * 行为：%1 MHz 主频 + %2 115200 打印一行%3")
                   .arg(mhz, uartName,
                        hasLed ? QStringLiteral(" + %1P%2 点灯（%3电平点亮）")
                                     .arg(port, QString::number(pin),
                                          req.ledActiveLow ? QStringLiteral("低") : QStringLiteral("高"))
                               : QStringLiteral(""));
    }
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#include <stdio.h>");
    out << QString();
    externCBegin(out);
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QStringLiteral("extern void SystemClock_Config(void);");
    out << QStringLiteral("extern volatile unsigned char g_mcupack_clock_failed;");
    out << QStringLiteral("void mcupack_uart_baud(uint32_t baud);");
    externCEnd(out);
    out << QString();
    if (hasLed) {
        // v2.79：LED 的寄存器访问式按档案家族出（与 coreVectorLayoutFor 的按内核出
        // 同构）。GD32E23x 起是 GD 宏式寄存器（REG32 函数宏）——无 GPIOx->ODR 结构体
        // 写法：输出电平走 GPIO_OCTL、翻转走 GPIO_TG（寄存器式翻转）。
        // v2.85：GD32F4xx（cm4-gd32f4）同为 GD 宏式，改用 id 含 gd32 判定（覆盖所有
        // GD 宏式档案，不再绑定具体内核前缀）；ST 各家（cm3/cm4-f4/cm7…）不含 gd32。
        // v2.169：HC32F460（cm4-hc32f460）是 HDSC 位段式（M4_PORT + 寄存器名内嵌
        // 引脚号 PCRxy/PODRx/POTRx）——电平走 PODR<port>、翻转走 POTR<port>（写 1
        // 翻转）；LED_PORT 只挂端口字母，寄存器名按字母拼。
        const bool gdMacroStyle = profile.id().contains(QStringLiteral("gd32"));
        const bool hc32Style = profile.id().contains(QStringLiteral("hc32"));
        // v2.172：SWM181（cm0-swm181）是 SWM 自有结构体式——GPIOx->DATA 读写
        // 同一寄存器（无 ODR/BSRR/OCTL/TG），电平与翻转都走 DATA 读改写。
        const bool swmStyle = profile.id().contains(QStringLiteral("swm181"));
        // v2.174：SWM190（cm0-swm190）虽同属 SWM 家族，但是**另一代**寄存器：
        // 电平/翻转走 GPIOx->ODR（不是 DATA，也不是 DATAPINx 原子寄存器），
        // 恰好与 ST 通用 else 分支同形态——单独显式分支只为与 181 区分并钉住。
        const bool swm190Style = profile.id().contains(QStringLiteral("swm190"));
        // v2.175：SWM201（cm0-swm201）与 190 同代——电平/翻转也走 GPIOx->ODR，
        // 显式分支只为与 181 的 DATA 区分、并与 190 并列钉住（共用 SWM2X1 CSL）。
        const bool swm201Style = profile.id().contains(QStringLiteral("swm201"));
        // v2.176：SWM211（cm0-swm211）与 190/201 同代——电平/翻转也走
        // GPIOx->ODR，显式分支与 190/201 并列钉住（共用 SWM2X1 CSL，时钟是
        // PLL 档但 GPIO 代际相同）。
        const bool swm211Style = profile.id().contains(QStringLiteral("swm211"));
        // v2.177：SWM260（cm0-swm260）M0 收官站——与 190/201/211 同代，电平/
        // 翻转走 GPIOx->ODR（CSL 独立目录但 GPIO 代际相同），并列钉住。
        const bool swm260Style = profile.id().contains(QStringLiteral("swm260"));
        // v2.178：SWM320（cm4-swm320）回归 **DATA 读写合一**（同 181 风格，
        // 无 ODR）——电平/翻转走 DATA 读改写，与 190/201/211/260 的 ODR 分支
        // 分开钉住（GPIO 代际差异最大的家族内分叉）。
        const bool swm320Style = profile.id().contains(QStringLiteral("swm320"));
        // v2.179：SWM341（cm33-swm341）虽是 CM33+DSP+FPU，但 GPIO 回归
        // **ODR**（同 190/201/211/260，非 320 的 DATA）——混合代际，显式
        // 分支与 M0 四个 ODR 站并列钉住（内核不同但 LED 电平式相同）。
        const bool swm341Style = profile.id().contains(QStringLiteral("swm341"));
        // v2.185：APM32E103（cm3-apm32e1）是 F103 克隆改名——电平寄存器叫
        // ODATA（非 ODR），无 BSRR；电平/翻转都走 ODATA 读改写，显式分支钉住。
        const bool apm32e1Style = profile.id().contains(QStringLiteral("apm32e1"));
        out << QStringLiteral("#define LED_PORT  %1").arg(hc32Style ? port : portObj);
        out << QStringLiteral("#define LED_PIN   %1u").arg(pin);
        out << QStringLiteral("#define LED_ON    %1").arg(req.ledActiveLow ? QStringLiteral("0u") : QStringLiteral("1u"));
        out << QStringLiteral("#define LED_OFF   %1").arg(req.ledActiveLow ? QStringLiteral("1u") : QStringLiteral("0u"));
        out << QString();
        out << QStringLiteral("static void led_init(void)");
        out << QStringLiteral("{");
        out << profile.gpioInitLines(port, QStringLiteral("LED_PORT"), pin, 0x2u);
        if (swmStyle || swm320Style) {
            out << QStringLiteral("    LED_PORT->DATA = (LED_PORT->DATA & ~(1u << LED_PIN)) | (LED_OFF << LED_PIN);");
        } else if (apm32e1Style) {
            out << QStringLiteral("    LED_PORT->ODATA = (LED_PORT->ODATA & ~(1u << LED_PIN)) | (LED_OFF << LED_PIN);");
        } else if (swm190Style || swm201Style || swm211Style || swm260Style || swm341Style) {
            out << QStringLiteral("    LED_PORT->ODR = (LED_PORT->ODR & ~(1u << LED_PIN)) | (LED_OFF << LED_PIN);");
        } else if (gdMacroStyle) {
            out << QStringLiteral("    GPIO_OCTL(LED_PORT) = (GPIO_OCTL(LED_PORT) & ~(1u << LED_PIN)) | (LED_OFF << LED_PIN);");
        } else if (hc32Style) {
            out << QStringLiteral("    M4_PORT->PODR%1 = (M4_PORT->PODR%1 & ~(1u << LED_PIN)) | (LED_OFF << LED_PIN);")
                       .arg(port);
        } else {
            out << QStringLiteral("    LED_PORT->ODR = (LED_PORT->ODR & ~(1u << LED_PIN)) | (LED_OFF << LED_PIN);");
        }
        out << QStringLiteral("}");
        out << QString();
        out << QStringLiteral("static void led_toggle(void)");
        out << QStringLiteral("{");
        if (swmStyle || swm320Style) {
            // v2.172/178：SWM181/320 无 ODR——DATA 读写合一，翻转 = 读改写
            out << QStringLiteral("    LED_PORT->DATA ^= (1u << LED_PIN);");
        } else if (apm32e1Style) {
            // v2.185：APM32E103 电平在 ODATA（非 ODR），翻转 = ODATA 读改写
            out << QStringLiteral("    LED_PORT->ODATA ^= (1u << LED_PIN);");
        } else if (swm190Style || swm201Style || swm211Style || swm260Style || swm341Style) {
            // v2.174/175/176/177/179：SWM190/201/211/260/341 电平在 ODR（非 DATA），翻转 = ODR 读改写
            out << QStringLiteral("    LED_PORT->ODR ^= (1u << LED_PIN);");
        } else if (gdMacroStyle) {
            if (profile.id().contains(QStringLiteral("gd32f1x0"))) {
                // v2.170：GD32F1x0 无 GPIO_TG 翻转寄存器（E23/F4 有）——OCTL 读改写
                out << QStringLiteral("    GPIO_OCTL(LED_PORT) ^= (1u << LED_PIN);");
            } else {
                out << QStringLiteral("    GPIO_TG(LED_PORT) = (1u << LED_PIN);");
            }
        } else if (hc32Style) {
            out << QStringLiteral("    M4_PORT->POTR%1 = (1u << LED_PIN);   /* 写 1 翻转 */").arg(port);
        } else {
            out << QStringLiteral("    LED_PORT->ODR ^= (1u << LED_PIN);");
        }
        out << QStringLiteral("}");
        out << QString();
    }
    out << QStringLiteral("/* 忙等延时：SystemCoreClock/32 ≈ 250 ms 半周期（-O0 下 volatile 循环");
    out << QStringLiteral(" * 一圈约 8 个周期），肉眼可见；时钟降级/换主频后自动跟随，不用重算 */");
    out << QStringLiteral("static void delay(volatile uint32_t n)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (n--) {");
    out << QStringLiteral("        __NOP();");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    // v2.124（M4-1）：用户全局区（自定义变量/函数原型），再生成时保留
    out << userCodeBeginLine(QStringLiteral("//"), QStringLiteral("UserGlobals"));
    out << userCodeEndLine(QStringLiteral("//"), QStringLiteral("UserGlobals"));
    out << QString();
    out << QStringLiteral("int main(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemClock_Config();");
    out << QStringLiteral("    mcupack_uart_baud(115200u);");
    out << QString();
    // 审核问题 10：器件名作 %s 实参（转义过）传给 printf，不进格式串——
    // 名字里的 % 会改变格式语义，读出栈上随机值。
    out << QStringLiteral("    printf(\"\\r\\n[mcupack] %s ready, core %lu Hz\\r\\n\", \"%1\", (unsigned long)SystemCoreClock);")
               .arg(cStringLiteral(device));
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        printf(\"[mcupack] 时钟降级：已退回内部时钟（检查外部晶振/焊接）\\r\\n\");");
    out << QStringLiteral("    }");
    if (hasLed) {
        out << QString();
        out << QStringLiteral("    led_init();");
        out << QStringLiteral("    printf(\"[mcupack] LED = P%1%2\\r\\n\");").arg(port).arg(pin);
    }
    out << QString();
    out << QStringLiteral("    for (;;) {");
    if (hasLed) {
        // v2.61 ⑥：多 target 工程 app_a/app_b 共用这份 main.c，tick 带槽名才分得清
        // 跑的是哪个槽。槽名由 CMakeLists 的 MCUPACK_SLOT_NAME 编译定义注入（每
        // target 一条）；#else 兜底——host_sim 的 cl 直编与本文件不挂 define。
        out << QStringLiteral("        led_toggle();");
        out << QStringLiteral("#ifdef MCUPACK_SLOT_NAME");
        out << QStringLiteral("        printf(\"[\" MCUPACK_SLOT_NAME \"] tick\\r\\n\");");
        out << QStringLiteral("#else");
        out << QStringLiteral("        printf(\"[mcupack] tick\\r\\n\");");
        out << QStringLiteral("#endif");
    }
    out << QStringLiteral("        delay(SystemCoreClock / 32u);");
    // v2.124（M4-1）：循环体内用户区（自定义周期任务），再生成时保留
    out << userCodeBeginLine(QStringLiteral("        //"), QStringLiteral("UserLoop"));
    out << userCodeEndLine(QStringLiteral("        //"), QStringLiteral("UserLoop"));
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

// ---- P0-4：SPL / LL / HAL 三套模板的 main.c ------------------------------
// 骨架与 mainSource 相同（printf ready / 时钟降级提示 / 点灯循环），初始化部分
// 各用各家库的 API。串口方案仍从档案的 uartPlans() 取：UartPlan 的时钟位名
// （RCC_APB2ENR_USART1EN 这类）按各库的命名规则翻译成自己的常量。

namespace {

// uartName 为空回退第一个方案；"-" 表示关闭（不生成 uart_init）。
const Domain::UartPlan *pickUartPlan(const QVector<Domain::UartPlan> &plans, const QString &uartName)
{
    if (plans.isEmpty())
        return nullptr;
    const QString requested = uartName.trimmed().isEmpty() ? plans.first().name : uartName.trimmed();
    for (const Domain::UartPlan &p : plans) {
        if (requested.compare(p.name, Qt::CaseInsensitive) == 0)
            return &p;
    }
    return &plans.first();
}

QString uartComment(const Domain::UartPlan &plan)
{
    QString letter = plan.port;
    letter.remove(QStringLiteral("GPIO"), Qt::CaseInsensitive);
    return QStringLiteral("TX=P%1%2 / RX=P%1%3").arg(letter).arg(plan.txPin).arg(plan.rxPin);
}

// main() 的公共段：printf ready / 降级提示 / led 初始化打印 / 循环。
// loopLines 是循环体（各模板自己的 toggle + tick + 延时）。
void appendMainBody(QStringList &out, const QString &device, bool hasLed, const QString &port,
                    int pin, const QStringList &loopLines)
{
    // 审核问题 10：器件名作 %s 实参（转义过）传给 printf，不进格式串
    out << QStringLiteral("    printf(\"\\r\\n[mcupack] %s ready, core %lu Hz\\r\\n\", \"%1\", (unsigned long)SystemCoreClock);")
               .arg(cStringLiteral(device));
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        printf(\"[mcupack] 时钟降级：已退回内部时钟（检查外部晶振/焊接）\\r\\n\");");
    out << QStringLiteral("    }");
    if (hasLed) {
        out << QString();
        out << QStringLiteral("    led_init();");
        out << QStringLiteral("    printf(\"[mcupack] LED = P%1%2\\r\\n\");").arg(port).arg(pin);
    }
    if (hasLed) {
        out << QString();
        // v2.124（M4-1）：主循环前用户初始化区（SPL/LL/HAL 共用）
        out << userCodeBeginLine(QStringLiteral("    //"), QStringLiteral("UserInit"));
        out << userCodeEndLine(QStringLiteral("    //"), QStringLiteral("UserInit"));
    }
    out << QString();
    out << QStringLiteral("    for (;;) {");
    out << loopLines;
    // v2.124（M4-1）：循环体内用户区，与 REG 模板同名同语义
    out << userCodeBeginLine(QStringLiteral("        //"), QStringLiteral("UserLoop"));
    out << userCodeEndLine(QStringLiteral("        //"), QStringLiteral("UserLoop"));
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
}

QStringList delayLoopLines(bool hasLed)
{
    QStringList loop;
    if (hasLed) {
        loop << QStringLiteral("        led_toggle();");
        // v2.61 ⑥：与 reg 模板同口径——槽名由 MCUPACK_SLOT_NAME 编译定义注入
        loop << QStringLiteral("#ifdef MCUPACK_SLOT_NAME");
        loop << QStringLiteral("        printf(\"[\" MCUPACK_SLOT_NAME \"] tick\\r\\n\");");
        loop << QStringLiteral("#else");
        loop << QStringLiteral("        printf(\"[mcupack] tick\\r\\n\");");
        loop << QStringLiteral("#endif");
    }
    loop << QStringLiteral("        delay(SystemCoreClock / 32u);");
    return loop;
}

QStringList halLoopLines(bool hasLed)
{
    QStringList loop;
    if (hasLed) {
        loop << QStringLiteral("        led_toggle();");
        // v2.61 ⑥：与 reg 模板同口径——槽名由 MCUPACK_SLOT_NAME 编译定义注入
        loop << QStringLiteral("#ifdef MCUPACK_SLOT_NAME");
        loop << QStringLiteral("        printf(\"[\" MCUPACK_SLOT_NAME \"] tick\\r\\n\");");
        loop << QStringLiteral("#else");
        loop << QStringLiteral("        printf(\"[mcupack] tick\\r\\n\");");
        loop << QStringLiteral("#endif");
    }
    loop << QStringLiteral("        HAL_Delay(200u);");
    return loop;
}

QStringList commonDelayFn()
{
    QStringList out;
    out << QStringLiteral("static void delay(volatile uint32_t n)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (n--) {");
    out << QStringLiteral("        __NOP();");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    return out;
}

} // namespace

// SPL：库结构体初始化（GPIO_InitTypeDef / USART_InitTypeDef）。外设时钟位名
// 由档案的 RCC_APB2ENR_USART1EN 翻译成 SPL 的 RCC_APB2Periph_USART1。
QString splMainSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                      const QString &device, const GenerationRequest &req)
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
    out << QString();
    out << QStringLiteral("#include <stdio.h>");
    out << QString();
    externCBegin(out);
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QStringLiteral("extern void SystemClock_Config(void);");
    out << QStringLiteral("extern volatile unsigned char g_mcupack_clock_failed;");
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
        // clockBit（RCC_APB1ENR_USART2EN）→ SPL 常量（RCC_APB1Periph_USART2），
        // 总线函数按档案的 clockReg 分派：APB1ENR → RCC_APB1PeriphClockCmd
        const QString bus = plan->clockReg.left(plan->clockReg.size() - 3);   // APB2ENR → APB2
        QString periph = plan->clockBit;
        periph.replace(QStringLiteral("ENR_"), QStringLiteral("Periph_"));
        // CMSIS 位名带 EN 后缀（USART1EN），SPL 外设常量不带（RCC_APB2Periph_USART1）
        if (periph.endsWith(QLatin1String("EN")))
            periph.chop(2);
        out << QStringLiteral("static void uart_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_InitTypeDef gpio;");
        out << QStringLiteral("    USART_InitTypeDef uart;");
        out << QStringLiteral("    /* %1 复用推挽 50MHz（TX）；RX 浮空输入 */").arg(uartComment(*plan));
        out << QStringLiteral("    RCC_APB2PeriphClockCmd(RCC_APB2Periph_%1, ENABLE);").arg(plan->port);
        out << QStringLiteral("    RCC_%1PeriphClockCmd(%2, ENABLE);").arg(bus, periph);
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
    out << QStringLiteral("int main(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemClock_Config();");
    if (!uartOff)
        out << QStringLiteral("    uart_init();");
    appendMainBody(out, device, hasLed, port, pin, delayLoopLines(hasLed));
    return out.join(kCrLf) + kCrLf;
}

// LL：内联函数直配。外设时钟位名翻译成 LL_APB2_GRP1_PERIPH_USART1 这类。
// 家族差异（M66）：F1 的 GPIO 在 APB2、F4 的 GPIO 在 AHB1；F4 支持 8/16 倍
// 过采样（SetBaudRate 四参签名）且 AF 矩阵要给引脚 AF 号（USART1/2/3 都是 AF7）。
QString llMainSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                     const QString &device, const GenerationRequest &req,
                     const FamilyTraits &fam)
{
    const bool isF4 = fam.key == QLatin1String("f4");
    const QString gpioBus = isF4 ? QStringLiteral("AHB1_GRP1") : QStringLiteral("APB2_GRP1");
    const bool hasLed = !req.ledPort.isEmpty() && req.ledPort != QLatin1String("-");
    const QString port = req.ledPort.toUpper();
    const int pin = req.ledPin;
    const QString mhz = QString::number(profile.maxClockHz() / 1000000u);
    const QVector<Domain::UartPlan> plans = profile.uartPlans();
    const Domain::UartPlan *plan = pickUartPlan(plans, req.printfUart);
    const bool uartOff = req.printfUart == QLatin1String("-") || !plan;

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.%1 —— 由 McuPack 生成的最小可跑工程（%2，Cube LL 模板）")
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
    out << QStringLiteral("#include \"%1ll_bus.h\"").arg(fam.halPrefix);
    out << QStringLiteral("#include \"%1ll_rcc.h\"").arg(fam.halPrefix);
    out << QStringLiteral("#include \"%1ll_gpio.h\"").arg(fam.halPrefix);
    out << QStringLiteral("#include \"%1ll_usart.h\"").arg(fam.halPrefix);
    out << QString();
    out << QStringLiteral("#include <stdio.h>");
    out << QString();
    externCBegin(out);
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QStringLiteral("extern void SystemClock_Config(void);");
    out << QStringLiteral("extern volatile unsigned char g_mcupack_clock_failed;");
    externCEnd(out);
    out << QString();
    if (hasLed) {
        out << QStringLiteral("#define LED_PORT  GPIO%1").arg(port);
        out << QStringLiteral("#define LED_PIN   LL_GPIO_PIN_%1").arg(pin);
        out << QString();
        out << QStringLiteral("static void led_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    /* GPIO 时钟：%1 上在 %2 */")
                   .arg(port, isF4 ? QStringLiteral("AHB1") : QStringLiteral("APB2"));
        out << QStringLiteral("    LL_%1_EnableClock(LL_%1_PERIPH_GPIO%2);").arg(gpioBus, port);
        out << QStringLiteral("    LL_GPIO_SetPinMode(LED_PORT, LED_PIN, LL_GPIO_MODE_OUTPUT);");
        out << QStringLiteral("    LL_GPIO_SetPinOutputType(LED_PORT, LED_PIN, LL_GPIO_OUTPUT_PUSHPULL);");
        out << QStringLiteral("    LL_GPIO_SetPinSpeed(LED_PORT, LED_PIN, LL_GPIO_SPEED_FREQ_LOW);");
        out << QStringLiteral("    /* 初始灭灯 */");
        out << (req.ledActiveLow ? QStringLiteral("    LL_GPIO_SetOutputPin(LED_PORT, LED_PIN);")
                                 : QStringLiteral("    LL_GPIO_ResetOutputPin(LED_PORT, LED_PIN);"));
        out << QStringLiteral("}");
        out << QString();
        out << QStringLiteral("static void led_toggle(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    LL_GPIO_TogglePin(LED_PORT, LED_PIN);");
        out << QStringLiteral("}");
        out << QString();
    }
    if (!uartOff) {
        // RCC_APB2ENR_USART1EN → LL_APB2_GRP1_PERIPH_USART1 / RCC_APB1ENR_USART2EN
        // → LL_APB1_GRP1_PERIPH_USART2；LL 位名与 CMSIS 一一对应但常量不带 EN 后缀
        QString periph = plan->clockBit;
        periph.replace(QStringLiteral("RCC_APB2ENR_"), QStringLiteral("LL_APB2_GRP1_PERIPH_"));
        periph.replace(QStringLiteral("RCC_APB1ENR_"), QStringLiteral("LL_APB1_GRP1_PERIPH_"));
        if (periph.endsWith(QLatin1String("EN")))
            periph.chop(2);
        const bool onApb2 = plan->clockReg == QLatin1String("APB2ENR");
        out << QStringLiteral("static void uart_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    LL_RCC_ClocksTypeDef clocks;");
        out << QStringLiteral("    /* %1 复用推挽（TX）；RX 浮空输入 */").arg(uartComment(*plan));
        out << QStringLiteral("    LL_%1_EnableClock(LL_%1_PERIPH_%2);").arg(gpioBus, plan->port);
        out << QStringLiteral("    LL_%1_EnableClock(%2);")
                   .arg(onApb2 ? QStringLiteral("APB2_GRP1") : QStringLiteral("APB1_GRP1"), periph);
        out << QStringLiteral("    LL_GPIO_SetPinMode(%1, LL_GPIO_PIN_%2, LL_GPIO_MODE_ALTERNATE);")
                   .arg(plan->port).arg(plan->txPin);
        out << QStringLiteral("    LL_GPIO_SetPinOutputType(%1, LL_GPIO_PIN_%2, LL_GPIO_OUTPUT_PUSHPULL);")
                   .arg(plan->port).arg(plan->txPin);
        out << QStringLiteral("    LL_GPIO_SetPinSpeed(%1, LL_GPIO_PIN_%2, LL_GPIO_SPEED_FREQ_HIGH);")
                   .arg(plan->port).arg(plan->txPin);
        if (isF4) {
            // F4 的 AF 矩阵：USART1/2/3 都在 AF7，TX/RX 都要挂上（实盘踩过 RX 漏配）
            out << QStringLiteral("    LL_GPIO_SetAFPin_0_7(%1, LL_GPIO_PIN_%2, LL_GPIO_AF_7);")
                       .arg(plan->port).arg(plan->txPin);
            out << QStringLiteral("    LL_GPIO_SetPinMode(%1, LL_GPIO_PIN_%2, LL_GPIO_MODE_ALTERNATE);")
                       .arg(plan->port).arg(plan->rxPin);
            out << QStringLiteral("    LL_GPIO_SetAFPin_0_7(%1, LL_GPIO_PIN_%2, LL_GPIO_AF_7);")
                       .arg(plan->port).arg(plan->rxPin);
        } else {
            out << QStringLiteral("    LL_GPIO_SetPinMode(%1, LL_GPIO_PIN_%2, LL_GPIO_MODE_FLOATING);")
                       .arg(plan->port).arg(plan->rxPin);
        }
        out << QStringLiteral("    LL_USART_SetTransferDirection(%1, LL_USART_DIRECTION_TX_RX);")
                   .arg(plan->name);
        if (isF4) {
            out << QStringLiteral("    /* F4 支持 8/16 倍过采样：四参 SetBaudRate 直接收过采样档 */");
            out << QStringLiteral("    /* 波特率按该串口所在总线时钟算：USART1 在 APB2，USART2/3 在 APB1 */");
            out << QStringLiteral("    LL_RCC_GetSystemClocksFreq(&clocks);");
            out << QStringLiteral("    LL_USART_SetBaudRate(%1, clocks.%2_Frequency, LL_USART_OVERSAMPLING_16, 115200u);")
                       .arg(plan->name, onApb2 ? QStringLiteral("PCLK2") : QStringLiteral("PCLK1"));
        } else {
            out << QStringLiteral("    /* F1 的 CMSIS 头不定义 USART_CR1_OVER8：LL 只支持 16 倍过采样，");
            out << QStringLiteral("     * LL_USART_SetOverSampling 在 F1 上整个编译掉了，直接配波特率 */");
            out << QStringLiteral("    /* 波特率按该串口所在总线时钟算：USART1 在 APB2，USART2/3 在 APB1 */");
            out << QStringLiteral("    LL_RCC_GetSystemClocksFreq(&clocks);");
            out << QStringLiteral("    LL_USART_SetBaudRate(%1, clocks.%2_Frequency, 115200u);")
                       .arg(plan->name, onApb2 ? QStringLiteral("PCLK2") : QStringLiteral("PCLK1"));
        }
        out << QStringLiteral("    LL_USART_Enable(%1);").arg(plan->name);
        out << QStringLiteral("}");
        out << QString();
    }
    out << commonDelayFn();
    out << QStringLiteral("int main(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemClock_Config();");
    if (!uartOff)
        out << QStringLiteral("    uart_init();");
    appendMainBody(out, device, hasLed, port, pin, delayLoopLines(hasLed));
    return out.join(kCrLf) + kCrLf;
}

// HAL：句柄初始化 + MspInit 惯例。SysTick_Handler 在这里接 HAL_IncTick
// （HAL_Init 开了 SysTick 中断，不接的话 HAL_Delay 直接卡死）。
// 家族差异（M66）：F4 起 AF 矩阵，串口引脚要给 gpio.Alternate（USART1/2/3 = AF7）。
QString halMainSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                      const QString &device, const GenerationRequest &req,
                      const FamilyTraits &fam)
{
    const bool isF4 = fam.key == QLatin1String("f4");
    const bool hasLed = !req.ledPort.isEmpty() && req.ledPort != QLatin1String("-");
    const QString port = req.ledPort.toUpper();
    const int pin = req.ledPin;
    const QString mhz = QString::number(profile.maxClockHz() / 1000000u);
    const QVector<Domain::UartPlan> plans = profile.uartPlans();
    const Domain::UartPlan *plan = pickUartPlan(plans, req.printfUart);
    const bool uartOff = req.printfUart == QLatin1String("-") || !plan;

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.%1 —— 由 McuPack 生成的最小可跑工程（%2，Cube HAL 模板）")
               .arg(req.cpp ? QStringLiteral("cpp") : QStringLiteral("c"), device);
    if (uartOff) {
        out << QStringLiteral(" * 行为：%1 MHz 主频（printf 输出已关闭）%2")
                   .arg(mhz, hasLed ? QStringLiteral(" + HAL_Delay 点灯循环") : QStringLiteral(""));
    } else {
        out << QStringLiteral(" * 行为：%1 MHz 主频 + %2 115200 打印一行%3")
                   .arg(mhz, plan->name,
                        hasLed ? QStringLiteral(" + HAL_Delay 点灯循环") : QStringLiteral(""));
    }
    out << QStringLiteral(" * printf 仍走 syscalls.c 的寄存器 _write（不依赖 HAL_UART_Transmit）");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#include <stdio.h>");
    out << QString();
    externCBegin(out);
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QStringLiteral("extern void SystemClock_Config(void);");
    out << QStringLiteral("extern volatile unsigned char g_mcupack_clock_failed;");
    externCEnd(out);
    out << QString();
    if (hasLed) {
        out << QStringLiteral("#define LED_PORT  GPIO%1").arg(port);
        out << QStringLiteral("#define LED_PIN   GPIO_PIN_%1").arg(pin);
        out << QStringLiteral("#define LED_ON    %1").arg(req.ledActiveLow ? QStringLiteral("GPIO_PIN_RESET")
                                                                            : QStringLiteral("GPIO_PIN_SET"));
        out << QStringLiteral("#define LED_OFF   %1").arg(req.ledActiveLow ? QStringLiteral("GPIO_PIN_SET")
                                                                              : QStringLiteral("GPIO_PIN_RESET"));
        out << QString();
        out << QStringLiteral("static void led_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_InitTypeDef gpio = {0};");
        out << QStringLiteral("    __HAL_RCC_GPIO%1_CLK_ENABLE();").arg(port);
        out << QStringLiteral("    gpio.Pin = GPIO_PIN_%1;").arg(pin);
        out << QStringLiteral("    gpio.Mode = GPIO_MODE_OUTPUT_PP;");
        out << QStringLiteral("    gpio.Speed = GPIO_SPEED_FREQ_LOW;");
        out << QStringLiteral("    HAL_GPIO_Init(LED_PORT, &gpio);");
        out << QStringLiteral("    HAL_GPIO_WritePin(LED_PORT, LED_PIN, LED_OFF);");
        out << QStringLiteral("}");
        out << QString();
        out << QStringLiteral("static void led_toggle(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    HAL_GPIO_TogglePin(LED_PORT, LED_PIN);");
        out << QStringLiteral("}");
        out << QString();
    }
    if (!uartOff) {
        out << QStringLiteral("static void uart_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_InitTypeDef gpio = {0};");
        out << QStringLiteral("    UART_HandleTypeDef huart = {0};");
        out << QStringLiteral("    /* %1 复用推挽（TX）；RX 上拉输入 */").arg(uartComment(*plan));
        out << QStringLiteral("    __HAL_RCC_%1_CLK_ENABLE();").arg(plan->port);
        out << QStringLiteral("    __HAL_RCC_%1_CLK_ENABLE();").arg(plan->name);
        out << QStringLiteral("    gpio.Pin = GPIO_PIN_%1;").arg(plan->txPin);
        out << QStringLiteral("    gpio.Mode = GPIO_MODE_AF_PP;");
        out << QStringLiteral("    gpio.Speed = GPIO_SPEED_FREQ_HIGH;");
        if (isF4)
            out << QStringLiteral("    gpio.Alternate = GPIO_AF7_%1;").arg(plan->name);
        out << QStringLiteral("    HAL_GPIO_Init(%1, &gpio);").arg(plan->port);
        out << QStringLiteral("    gpio.Pin = GPIO_PIN_%1;").arg(plan->rxPin);
        if (isF4) {
            // F4 的 RX 也走 AF 矩阵（INPUT 模式接不到 USART）
            out << QStringLiteral("    gpio.Mode = GPIO_MODE_AF_PP;");
            out << QStringLiteral("    gpio.Pull = GPIO_PULLUP;");
            out << QStringLiteral("    gpio.Alternate = GPIO_AF7_%1;").arg(plan->name);
        } else {
            out << QStringLiteral("    gpio.Mode = GPIO_MODE_INPUT;");
            out << QStringLiteral("    gpio.Pull = GPIO_PULLUP;");
        }
        out << QStringLiteral("    HAL_GPIO_Init(%1, &gpio);").arg(plan->port);
        out << QStringLiteral("    /* HAL_UART_Init 按实际 PCLK 算 BRR，并回调 HAL_UART_MspInit */");
        out << QStringLiteral("    huart.Instance = %1;").arg(plan->name);
        out << QStringLiteral("    huart.Init.BaudRate = 115200u;");
        out << QStringLiteral("    huart.Init.WordLength = UART_WORDLENGTH_8B;");
        out << QStringLiteral("    huart.Init.StopBits = UART_STOPBITS_1;");
        out << QStringLiteral("    huart.Init.Parity = UART_PARITY_NONE;");
        out << QStringLiteral("    huart.Init.Mode = UART_MODE_TX_RX;");
        out << QStringLiteral("    huart.Init.HwFlowCtl = UART_HWCONTROL_NONE;");
        out << QStringLiteral("    huart.Init.OverSampling = UART_OVERSAMPLING_16;");
        out << QStringLiteral("    if (HAL_UART_Init(&huart) != HAL_OK) {");
        out << QStringLiteral("        /* 初始化失败不应静默继续：printf 会无声丢数据，停机便于 J-Link 定位 */");
        out << QStringLiteral("        for (;;) {}");
        out << QStringLiteral("    }");
        out << QStringLiteral("}");
        out << QString();
    }
    out << QStringLiteral("/* HAL_InitTick 开了 SysTick 中断：不接 HAL_IncTick 的话 HAL_Delay 卡死 */");
    out << QStringLiteral("void SysTick_Handler(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    HAL_IncTick();");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int main(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemClock_Config();   /* 先配主频，HAL_Init 的 1 ms tick 按主频算 */");
    out << QStringLiteral("    HAL_Init();");
    if (!uartOff)
        out << QStringLiteral("    uart_init();");
    appendMainBody(out, device, hasLed, port, pin, halLoopLines(hasLed));
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::App::ProjectRenderer
