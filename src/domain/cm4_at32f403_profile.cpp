// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.189：CM4At32f403 档案的「数据与胶水」半边。时钟整文件在
// cm4_at32f403_clock.cpp，串口发送体在 cm4_at32f403_uart.cpp。
//
// AT32F403 是 Cortex-M4F（FPU）+ AT32 自有库：CRM 的 GPIO/USART1 在 APB2EN
// 位域（apb2en_bit.gpioXen/usart1en），GPIO 寄存器 F1 式 cfglr/cfghr 每脚 4 位
//（编码 = (mode & 0x08) | (out_type & 0x04) | (drive & 0x03)，库源
// at32f403_gpio.c 的 gpio_init 实锤）。200 MHz 官方档 = HEXT 8 MHz /2 ×50。
//
// 门槛区分注意：AT32F403A/407 是另一代 DFP（头 at32f403a_407.h、240 MHz、
// define AT32F403Axxx）——startsWith("AT32F403") 会误吞 403A，必须排除 A 尾。

#include "cm4_at32f403_profile.h"

#include <QTextStream>

namespace McuPack::Domain {

namespace {

QString headerBaseName(const QString &path)
{
    const int slash = qMax(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
    return slash >= 0 ? path.mid(slash + 1) : path;
}

// AT32F403 的 cfglr/cfghr 每脚 4 位：pin0-7 在 cfglr，pin8-15 在 cfghr。
QString cfgReg(const QString &portExpr, int pin)
{
    return QStringLiteral("%1->%2").arg(portExpr,
                                        pin < 8 ? QStringLiteral("cfglr") : QStringLiteral("cfghr"));
}

int cfgShift(int pin)
{
    return (pin % 8) * 4;
}

} // namespace

QString CM4At32f403Profile::id() const
{
    return QStringLiteral("cm4-at32f403");
}

CoreSupport CM4At32f403Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool atHeader = header.compare(QLatin1String("at32f403.h"), Qt::CaseInsensitive) == 0;
    bool atDefine = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("AT32F403"), Qt::CaseInsensitive)
            && !define.startsWith(QLatin1String("AT32F403A"), Qt::CaseInsensitive))
            atDefine = true;
    }
    if (!atHeader && !atDefine)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz())
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG/SPL 模板按 AT32F403 上限生成的 200 MHz 时钟树。")
                          .arg(dev.clockHz)};
    return {true, QString()};
}

QString CM4At32f403Profile::coreHeader() const
{
    return QStringLiteral("core_cm4.h");
}

// M4F：FPv4-SP FPU + hard-float（同 cm4-gd32f30x，工具链按 floatAbi 拼
// -mfpu=fpv4-sp-d16 -mfloat-abi=hard，multilib 走 thumb/v7e-m+fp/hard）。
ProcessorProfile CM4At32f403Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m4");
    p.cpu = QStringLiteral("cortex-m4");
    p.floatAbi = QStringLiteral("hard");
    p.fpu = QStringLiteral("fpv4-sp-d16");   // 必须显式给：只给 hard ABI 不会自动带 -mfpu
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v7e-m+fp/hard");
    return p;
}

QString CM4At32f403Profile::systemHeaderName() const
{
    return QStringLiteral("system_at32f403.h");
}

// pack 官方 system 头 #define SystemCoreClock system_core_clock——把生成代码
// 的 extern uint32_t SystemCoreClock 展开成 unsigned int（arm-none-eabi 的
// uint32_t 是 unsigned long）当场类型冲突。接管声明走 FamilyTraits
// overridesPackSystemHeader（tryAt32Traits 置 true）：pack 原版跳过，统一用
// 下面这份兼容头（官方命名与 CMSIS 命名并存，类型统一 uint32_t）。

quint32 CM4At32f403Profile::maxClockHz() const
{
    return 200000000u;
}

QString CM4At32f403Profile::gpioPortRange() const
{
    return QStringLiteral("ABCDEFG");
}

QStringList CM4At32f403Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                              int pin, unsigned mode) const
{
    QStringList out;
    out << QStringLiteral("    CRM->apb2en_bit.gpio%1en = 1u;").arg(portLetter.toLower());
    if (mode == 0x2u) {
        // 库源 gpio_init 公式：(mode & 0x08) | (out_type & 0x04) | (drive & 0x03)
        // = GPIO_MODE_OUTPUT(0x10) | PUSH_PULL(0x00) | STRONGER(0x01) → 0x1
        out << QStringLiteral("    /* 50 MHz 推挽输出：cfg 每脚 4 位 = 0x1（库源公式） */");
    } else {
        out << QStringLiteral("    /* GPIO 模式 0x%1（AT32F403 档案只翻译 0x2 = 推挽输出） */")
                   .arg(QString::number(mode, 16).toUpper());
    }
    out << QStringLiteral("    %1 = (%1 & ~(0xFu << %2)) | (0x1u << %2);")
               .arg(cfgReg(portExpr, pin)).arg(cfgShift(pin));
    return out;
}

QVector<UartPlan> CM4At32f403Profile::uartPlans() const
{
    // USART1 PA9/PA10@APB2、USART2 PA2/PA3@APB1（AT-START F403 默认映射，
    // 无重映射）。plan 的 clockBit/portClockBit 存官方库枚举名（SPL 分支直用）；
    // REG 分支按 name/port 现拼 CRM->apbXen_bit 位域。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2EN"),
         QStringLiteral("CRM_USART1_PERIPH_CLOCK"), QStringLiteral("CRM_GPIOA_PERIPH_CLOCK"), false, 0u},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1EN"),
         QStringLiteral("CRM_USART2_PERIPH_CLOCK"), QStringLiteral("CRM_GPIOA_PERIPH_CLOCK"), true, 0u},
    };
}

QString CM4At32f403Profile::systemHeaderSource(const QString &deviceHeader) const
{
    Q_UNUSED(deviceHeader);
    // 兼容头（接管 pack 官方版）：官方命名 system_core_clock/system_core_clock_
    // update 与生成代码命名 SystemCoreClock/SystemCoreClockUpdate 并存，类型统一
    // uint32_t；不定义 SystemCoreClock 宏（宏展开正是冲突根源）。官方 SPL 库源
    // 不引用 system_core_clock（crm_clocks_freq_get 读寄存器），声明只为兼容
    // 用户手写官方模板代码。
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：替换 pack 官方 system_at32f403.h（其\n"
           << "   #define SystemCoreClock system_core_clock 会与生成代码类型冲突）。\n"
           << "   官方命名与 CMSIS 命名并存，类型统一 uint32_t。 */\n"
           << "#ifndef SYSTEM_AT32F403_H\n"
           << "#define SYSTEM_AT32F403_H\n"
           << "\n#include <stdint.h>\n"
           << "\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n"
           << "\nextern uint32_t system_core_clock;        /* AT32 官方命名 */\n"
           << "extern uint32_t SystemCoreClock;         /* CMSIS 命名（生成代码用） */\n"
           << "extern void SystemInit(void);\n"
           << "extern void system_core_clock_update(void);\n"
           << "extern void SystemCoreClockUpdate(void);\n"
           << "\n#ifdef __cplusplus\n}\n#endif\n"
           << "\n#endif /* SYSTEM_AT32F403_H */\n";
    return out;
}

} // namespace McuPack::Domain
