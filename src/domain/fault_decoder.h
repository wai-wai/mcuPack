// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.116（M3 能力对齐 · Fault 解码视图）：Cortex-M 故障寄存器纯解析。
//
// 背景：调试 HardFault 时，CFSR/HFSR/MMFAR/BFAR 的位域含义要对照 ARMv7-M
// （ARMv8-M 兼容）手册逐位查，新手常卡在"知道崩了但不知道哪一类"。这里把
// SCB 里一组离散寄存器值 → 结构化诊断（每类 fault 一条 finding + 人话汇总），
// 与 error_codes.h 同款：纯函数、header-only、中文 detail 字面量（domain 层不
// 引 QtC 的 Tr::tr，CLI/IDE 都能用）。
//
// 布局按 ARMv7-M B3.2.5~B3.2.16（M3/M4/M7；M0/M0+ 只支持 HardFault，CFSR 高
// 16 位 UFSR 与 MMFAR/BFAR 不存在，调用方把对应字段填 0 即自动不报）。
//   CFSR  0xE000ED28: [7:0]MFSR [15:8]BFSR [31:16]UFSR
//   HFSR  0xE000ED2C: FORCED(30) VECTTBL(1) DEBUGEVT(31，保留给调试事件)
//   DFSR  0xE000ED30: HALTED(3) BKPT(2) DWTTRAP(1) EXTERNAL(0)
//   MMFAR 0xE000ED34: 精确 MemManage 违规地址（MMARVALID=bit7 of MFSR 时有效）
//   BFAR  0xE000ED38: 精确 BusFault 违规地址（BFARVALID=bit7 of BFSR 时有效）

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::Domain {

struct FaultRegisters
{
    quint32 cfsr = 0;    // Configurable Fault Status Register
    quint32 hfsr = 0;    // HardFault Status Register
    quint32 dfsr = 0;    // Debug Fault Status Register
    quint32 mmfar = 0;   // MemManage Fault Address Register
    quint32 bfar = 0;    // BusFault Address Register
    // 栈帧（从 MSP/PSP 读出的 r0/r1/r2/r3/r12/LR/PC/xPSR）。0 = 未提供，
    // 报告里就不写"崩溃指令地址"那一段——不编造地址。
    quint32 pc = 0;
    quint32 lr = 0;
    quint32 xpsr = 0;
};

struct FaultFinding
{
    QString code;     // 稳定机器码，如 "MFSR.IACCVIOL"
    QString title;    // 中文短名，如 "指令访问违规"
    QString detail;   // 中文说明 + 排查建议
    bool hasAddress = false;
    quint32 address = 0;
};

struct FaultReport
{
    QVector<FaultFinding> findings;
    bool hardFaultForced = false;   // HFSR.FORCED：由可配置 fault 升级而来
    bool vectorTableFault = false;  // HFSR.VECTTBL：向量表读取失败
    QString summary;                // 人话汇总（可为空 = 没检出任何已知 fault）

    bool isEmpty() const { return findings.isEmpty() && !hardFaultForced && !vectorTableFault; }
};

namespace FaultDetail {

// 位定义收口，测试直接引用避免魔数漂移
inline constexpr quint32 kMfsrIaccViol = 1u << 0;
inline constexpr quint32 kMfsrDaccViol = 1u << 1;
inline constexpr quint32 kMfsrMunstkErr = 1u << 3;
inline constexpr quint32 kMfsrMstkErr = 1u << 4;
inline constexpr quint32 kMfsrMlsperr = 1u << 5;
inline constexpr quint32 kMfsrMmarValid = 1u << 7;
inline constexpr quint32 kBfsrIbusErr = 1u << 8;
inline constexpr quint32 kBfsrPrecisErr = 1u << 9;
inline constexpr quint32 kBfsrImprecisErr = 1u << 10;
inline constexpr quint32 kBfsrUnstkErr = 1u << 11;
inline constexpr quint32 kBfsrStkErr = 1u << 12;
inline constexpr quint32 kBfsrLspErr = 1u << 13;
inline constexpr quint32 kBfsrBfarValid = 1u << 15;
inline constexpr quint32 kUfsrUndefInstr = 1u << 16;
inline constexpr quint32 kUfsrInvState = 1u << 17;
inline constexpr quint32 kUfsrNoCp = 1u << 18;
inline constexpr quint32 kUfsrDivByZero = 1u << 20;   // 仅 ARMv8-M / 有 DIV_TZ 的核
inline constexpr quint32 kUfsrUnaligned = 1u << 24;   // 仅 ARMv8-M / 开 UNALIGN_TRP
inline constexpr quint32 kHfsrForced = 1u << 30;
inline constexpr quint32 kHfsrVectTbl = 1u << 1;

} // namespace FaultDetail

namespace Internal {

inline void addIfSet(QVector<FaultFinding> &out, quint32 reg, quint32 mask,
                     const char *code, const char *title, const char *detail)
{
    if (reg & mask)
        out.append({QString::fromLatin1(code), QString::fromUtf8(title),
                    QString::fromUtf8(detail), false, 0});
}

inline void addIfSetWithAddress(QVector<FaultFinding> &out, quint32 reg, quint32 mask,
                                const char *code, const char *title, const char *detail,
                                quint32 address)
{
    if (reg & mask)
        out.append({QString::fromLatin1(code), QString::fromUtf8(title),
                    QString::fromUtf8(detail), true, address});
}

} // namespace Internal

// 纯解析：不做任何 I/O、不访问目标。输入即调用方读到的寄存器原值。
inline FaultReport decodeFaultRegisters(const FaultRegisters &r)
{
    using namespace FaultDetail;
    FaultReport rep;
    QVector<FaultFinding> &f = rep.findings;

    // ---- MemManage Fault Status (CFSR[7:0]) ----
    Internal::addIfSet(f, r.cfsr, kMfsrIaccViol, "MFSR.IACCVIOL", "指令访问违规",
        "取指时触发 MPU/内存保护。检查向量表与代码区 MPU 配置、是否从 RAM 执行。");
    Internal::addIfSet(f, r.cfsr, kMfsrDaccViol, "MFSR.DACCVIOL", "数据访问违规",
        "读写越过了 MPU 允许区。检查指针/数组越界与 MPU region 设置。");
    Internal::addIfSet(f, r.cfsr, kMfsrMunstkErr, "MFSR.MUNSTKERR", "异常返回出栈失败",
        "异常返回时出栈访问违规，通常是栈指针被改坏或栈区 MPU 配错。");
    Internal::addIfSet(f, r.cfsr, kMfsrMstkErr, "MFSR.MSTKERR", "异常入口压栈失败",
        "进异常时压栈访问违规，优先怀疑主栈溢出（查 MSP 与链接脚本栈大小）。");
    Internal::addIfSet(f, r.cfsr, kMfsrMlsperr, "MFSR.MLSPERR", "惰性浮点压栈失败",
        "浮点上下文惰性保存时访问违规（带 FPU 的 M4F/M7）。");
    const bool mmarValid = (r.cfsr & kMfsrMmarValid) != 0;
    Internal::addIfSetWithAddress(f, r.cfsr, kMfsrIaccViol | kMfsrDaccViol,
        "MFSR.MMARINFO", "MemManage 违规地址",
        mmarValid ? "MMFAR 有效：下面地址即触发违规的访问地址。"
                  : "MMARVALID=0：MMFAR 无效，地址仅为参考，不能据此定位。",
        r.mmfar);

    // ---- BusFault Status (CFSR[15:8]) ----
    Internal::addIfSet(f, r.cfsr, kBfsrIbusErr, "BFSR.IBUSERR", "指令总线错误",
        "取指总线错误，地址不可靠（不精确）。先查 Flash/PSRAM 映射与时钟。");
    Internal::addIfSet(f, r.cfsr, kBfsrPrecisErr, "BFSR.PRECISERR", "精确总线错误",
        "数据访问总线错误，BFAR 有效时下面的地址就是出错指令访问的位置。");
    Internal::addIfSet(f, r.cfsr, kBfsrImprecisErr, "BFSR.IMPRECISERR", "不精确总线错误",
        "写缓冲异步错误，PC 指向的是错误之后的指令，BFAR 通常无效。用 DWT 回溯定位。");
    Internal::addIfSet(f, r.cfsr, kBfsrUnstkErr, "BFSR.UNSTKERR", "异常返回出栈总线错误",
        "异常返回出栈时总线错误，查栈区映射与 MSP。");
    Internal::addIfSet(f, r.cfsr, kBfsrStkErr, "BFSR.STKERR", "异常入口压栈总线错误",
        "进异常压栈时总线错误，多为栈越界或栈区未映射。");
    Internal::addIfSet(f, r.cfsr, kBfsrLspErr, "BFSR.LSPERR", "惰性浮点压栈总线错误",
        "带 FPU 内核惰性保存浮点寄存器时的总线错误。");
    const bool bfarValid = (r.cfsr & kBfsrBfarValid) != 0;
    Internal::addIfSetWithAddress(f, r.cfsr, kBfsrPrecisErr | kBfsrImprecisErr,
        "BFSR.BFARINFO", "BusFault 违规地址",
        bfarValid ? "BFAR 有效：下面地址即触发总线错误的访问地址。"
                  : "BFARVALID=0：BFAR 无效，地址仅为参考，不能据此定位。",
        r.bfar);

    // ---- UsageFault Status (CFSR[31:16]) ----
    Internal::addIfSet(f, r.cfsr, kUfsrUndefInstr, "UFSR.UNDEFINSTR", "未定义指令",
        "执行了处理器不认识的指令：查栈溢出覆盖返回地址、函数指针跳飞、代码区损坏。");
    Internal::addIfSet(f, r.cfsr, kUfsrInvState, "UFSR.INVSTATE", "无效状态",
        "尝试进入 ARM 状态或切到无效 ISA（Cortex-M 只支持 Thumb）。常见于跳转目标 bit0 未置 1。");
    Internal::addIfSet(f, r.cfsr, kUfsrNoCp, "UFSR.NOCP", "协处理器不存在",
        "访问了未使能/不存在的协处理器（典型：FPU 未开却执行浮点指令）。");
    Internal::addIfSet(f, r.cfsr, kUfsrDivByZero, "UFSR.DIVBYZERO", "除零",
        "除零且 CKCTRL.DIV_TZ 使能。检查除数来源。");
    Internal::addIfSet(f, r.cfsr, kUfsrUnaligned, "UFSR.UNALIGNED", "非对齐访问",
        "非对齐访问且 UNALIGN_TRP 使能。检查结构体打包与指针转换。");

    // ---- HardFault Status ----
    rep.hardFaultForced = (r.hfsr & kHfsrForced) != 0;
    rep.vectorTableFault = (r.hfsr & kHfsrVectTbl) != 0;
    if (rep.hardFaultForced) {
        f.append({QStringLiteral("HFSR.FORCED"), QStringLiteral("强制 HardFault"),
                  QStringLiteral("由 MemManage/BusFault/UsageFault 升级而来（这些异常被禁用或未处理）。"
                                 "真正原因看上面 CFSR 各位，本条只是升级标记。"),
                  false, 0});
    }
    if (rep.vectorTableFault) {
        f.append({QStringLiteral("HFSR.VECTTBL"), QStringLiteral("向量表读取失败"),
                  QStringLiteral("异常入口读向量表时总线错误：检查 VTOR 对齐与向量表所在存储器是否已初始化/映射。"),
                  false, 0});
    }

    // 汇总：没检出已知位时给明确说明，不让用户以为"解析成功=没问题"
    if (f.isEmpty()) {
        rep.summary = QStringLiteral("未检出已知 fault 位（CFSR/HFSR 全为 0 或未识别位）。"
                                     "若确实发生了 HardFault，请确认读的是故障时刻的 SCB 寄存器"
                                     "（复位后这些位已被清零）。");
    } else {
        QStringList titles;
        for (const FaultFinding &x : f)
            titles << x.title;
        rep.summary = QStringLiteral("检出 %1 项：%2。").arg(f.size()).arg(titles.join(QStringLiteral("、")));
        if (r.pc != 0)
            rep.summary += QStringLiteral("故障 PC=0x%1，LR=0x%2，xPSR=0x%3。")
                               .arg(r.pc, 8, 16, QLatin1Char('0'))
                               .arg(r.lr, 8, 16, QLatin1Char('0'))
                               .arg(r.xpsr, 8, 16, QLatin1Char('0'));
    }
    return rep;
}

// SCB 故障寄存器块的字节布局（小端），供调用方一次读连续区后切片。
// 0xE000ED28 起：CFSR(4) HFSR(4) DFSR(4) MMFAR(4) BFAR(4) = 20 字节
inline constexpr quint32 kScbFaultBase = 0xE000ED28u;
inline constexpr int kScbFaultBlockBytes = 20;

// 从 SCB 块小端原始数据解出寄存器值。
// 标准 20 字节全解；M0/M0+ 只有前 12 字节（无 MMFAR/BFAR）时按部分解码，
// 后两个寄存器留 0——调用方据此不报地址类 finding。少于 12 字节才拒绝。
inline bool decodeScbFaultBlock(const QByteArray &bytes, FaultRegisters *out)
{
    if (!out || bytes.size() < 12)
        return false;
    const auto u32 = [&bytes](int off) -> quint32 {
        return quint32(quint8(bytes.at(off)))
             | (quint32(quint8(bytes.at(off + 1))) << 8)
             | (quint32(quint8(bytes.at(off + 2))) << 16)
             | (quint32(quint8(bytes.at(off + 3))) << 24);
    };
    out->cfsr = u32(0);
    out->hfsr = u32(4);
    out->dfsr = u32(8);
    out->mmfar = (bytes.size() >= 16) ? u32(12) : 0;
    out->bfar = (bytes.size() >= 20) ? u32(16) : 0;
    return true;
}

} // namespace McuPack::Domain
