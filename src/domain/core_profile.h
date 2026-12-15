// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.2 domain/core / M58：内核与系列档案。
//
// 生成器原来 100% 面向 STM32F1：时钟树的 RCC 位名、GPIO 的 CRL/CRH、printf 的
// USART1/2/3 方案全写在渲染函数里。M58 把这些"系列特定知识"搬进档案：
//   * 档案只回答"这颗内核/系列长什么样"——纯数据 + 纯字符串片段，无 IO、无 IDE；
//   * 渲染器（app）只剩通用骨架（newlib 桩、main 框架、向量表），硬件片段问档案要；
//   * 加一颗 F4 = 新增一份档案 + 在 CoreProfileCatalog 注册一行，生成器与渲染器不改。
//
// 纪律（§5.4 规则 1）：接口公有方法 ≤ 12，这里恰好 12 个；档案不携带可变状态，
// 注册表里放的是无状态的策略对象（不是"传状态的全局单例"）。

#pragma once

#include "devicedescriptor.h"
#include "toolchain_profile.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::Domain {

// 串口方案的"数据描述"（系列档案给出，渲染器据此组装通用骨架）。
// 字段名对齐 F1 的 RCC/USART 寄存器；换系列时由该系列档案给出自己的取值。
struct UartPlan
{
    QString name;          // USART1
    QString port;          // GPIOA
    int txPin = 0;
    int rxPin = 0;
    QString clockReg;      // 外设时钟寄存器：APB2ENR / APB1ENR / APBENR2（Air001）
    QString clockBit;      // 外设时钟位：RCC_APB2ENR_USART1EN
    QString portClockBit;  // 端口时钟位：RCC_APB2ENR_IOPAEN / RCC_IOPENR_GPIOAEN
    bool onApb1 = false;   // APB1 外设时钟要按 CFGR 的 PPRE1 分频换算（审核问题 7）
    unsigned af = 0;       // 复用编号（v2.74）：0 = 档案自己硬编码（F2/F4 的 AF7）；
                           // 非 0 = 按方案行取（Air001 的 USART1=AF1 / USART2=AF9）
};

// 串口的系列特定代码块：newlib 骨架（_read/_sbrk/… 与函数外壳）由渲染器组装，
// 这两段"碰硬件"的函数体由档案给出。disabled 分支由渲染器统一处理。
struct UartCode
{
    QStringList baudBody;   // void mcupack_uart_baud(uint32_t baud) 的函数体
    QStringList writeBody;  // int _write 的发送循环体
};

// 档案对器件的适配判定（审核问题 6 的系列门槛）：
//   matches=false → 这颗器件不属于本档案的系列（注册表据此选档案）；
//   matches=true 且 error 非空 → 系列相符但不可生成（如时钟超上限），error 给人看。
struct CoreSupport
{
    bool matches = false;
    QString error;
};

// 内核/系列档案接口。全部纯函数：给事实/参数，返回数据或 C 代码片段。
// 不认识 GenerationRequest（那是 app 层的请求对象），只收原始值与领域值对象，
// 因此领域层可以脱离 app/IDE 单测（§5.4 规则 7）。
class ICoreProfile
{
public:
    virtual ~ICoreProfile() = default;

    virtual QString id() const = 0;                                       // cm3-f1
    virtual CoreSupport evaluate(const DeviceDescriptor &dev) const = 0;  // 系列门槛
    virtual QString coreHeader() const = 0;                               // core_cm3.h
    virtual ProcessorProfile processor() const = 0;                       // -mcpu/-mfpu/-mfloat-abi
    virtual QString systemHeaderName() const = 0;                         // system_stm32f10x.h
    virtual QString systemHeaderSource(const QString &deviceHeader) const = 0;  // 合成声明头
    // v2.189：pack 官方 system 头与生成代码命名冲突时（AT32 官方头
    // #define SystemCoreClock system_core_clock，把模板的 extern uint32_t
    // SystemCoreClock 展开成 unsigned int 类型冲突），由 FamilyTraits
    // overridesPackSystemHeader 声明接管——pack 原版头跳过拷贝，统一走
    // systemHeaderSource 合成版（数据字段而非虚方法：保 noGodClasses ≤12 门禁）。
    // deviceName（v2.170）：器件名（如 GD32F130C8），双主频家族按前缀分档
    // （GD32F130=48M / GD32F150=72M）；单主频档案忽略此参。
    virtual QString systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const = 0;  // 时钟树整文件
    virtual quint32 maxClockHz() const = 0;                               // 系列主频上限
    virtual QString gpioPortRange() const = 0;                            // 合法端口字母 "ABCDEFG"
    // 配置一根 GPIO：时钟使能 + 模式位（F1 的 CRL/CRH）。portLetter 取时钟位，
    // portExpr 是代码里出现的寄存器表达式（GPIOA 或宏 LED_PORT）。
    virtual QStringList gpioInitLines(const QString &portLetter, const QString &portExpr,
                                      int pin, unsigned mode) const = 0;
    virtual QVector<UartPlan> uartPlans() const = 0;                      // 可用串口方案表
    virtual UartCode uartCode(const UartPlan &plan) const = 0;            // 串口硬件代码块
};

// 档案注册表：生成器只问它"这颗器件用哪份档案"，自己不做型号判断。
// 新增系列 = 在 all() 里加一行注册，生成器/渲染器/模板目录都不动（M58 验收）。
class CoreProfileCatalog
{
public:
    static QVector<const ICoreProfile *> all();
    static const ICoreProfile *forDevice(const DeviceDescriptor &dev);  // 首个 matches 的档案；无则 nullptr
    static QStringList ids();
};

} // namespace McuPack::Domain