// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.113（M2 收官）：CLI 参数解析层，从 main.cpp 逐字搬（仅去 static）。
// out()/usage() 经 debug_probe_internal.h 声明指向 main.cpp 的全局定义。
// F12-4（v2.144）：数值旗标统一校验（缺值/吞旗标/非法值都报错）；局部引用
// 别名改为直接 o-> 访问并拆出 applyNumericFlag，守住 noGiantFunctions 护栏。

#include "debug_probe_internal.h"

#include <QFileInfo>

namespace {

// F12-4：数值旗标 → 字段赋值（--port/--timeout/--warmup/--speed/--length）
void applyNumericFlag(const QString &flag, int v, ProbeOptions *o)
{
    if (flag == QLatin1String("--port"))
        o->port = v;
    else if (flag == QLatin1String("--timeout"))
        o->timeoutSec = v;
    else if (flag == QLatin1String("--warmup"))
        o->warmupMs = v;
    else if (flag == QLatin1String("--speed"))
        o->speedKhz = v;
    else if (flag == QLatin1String("--length"))
        o->readLength = v;
}

} // namespace

int parseArguments(const QStringList &args, ProbeOptions *o)
{
    QString missingValueFlag;   // F12-4：记录缺取值的旗标，循环结束后统一报错
    for (int i = 0; i < args.size(); ++i) {
        const QString &a = args.at(i);
        // F12-4：next() 缺值不再静默返空串。数值旗标传 numOnly=true——取值若是
        // 另一个旗标（如 --port --no-load）也按缺值处理，不把 --no-load 吞成值。
        const auto next = [&](bool numOnly) -> QString {
            const bool missing = (i + 1 >= args.size())
                                 || (numOnly && args.at(i + 1).startsWith(QLatin1String("--")));
            if (missing) {
                missingValueFlag = a;
                return QString();
            }
            return args.at(++i);
        };
        if (a == QLatin1String("--elf")) {
            o->elfPath = next(false);
        } else if (a == QLatin1String("--gdb")) {
            o->gdbPath = next(false);
        } else if (a == QLatin1String("--target")) {
            o->targetName = next(false);
        } else if (a == QLatin1String("--pack")) {
            o->packPath = next(false);
        } else if (a == QLatin1String("--backend")) {
            o->backendName = next(false);
        } else if (a == QLatin1String("--probe-kind")) {
            o->probeKind = next(false);   // OpenOCD 的 interface 选型：cmsis-dap / stlink / jlink
        } else if (a == QLatin1String("--uid")) {
            o->uidOption = next(false);   // D30：多探针钉死哪一块；pyOCD 空着会自动扫
        } else if (a == QLatin1String("--port") || a == QLatin1String("--timeout")
                   || a == QLatin1String("--warmup") || a == QLatin1String("--speed")
                   || a == QLatin1String("--length")) {
            // v2.115 M3 --speed：SWD 时钟 kHz，大值由 infra 钳位。F12-4：非法/缺值立即报错
            bool ok = false;
            const int v = next(true).toInt(&ok);
            if (!ok) {
                out() << a << " 需要（且只跟）一个十进制数值" << Qt::endl;
                return 5;
            }
            applyNumericFlag(a, v, o);
        } else if (a == QLatin1String("--server")) {
            o->serverExe = next(false);
        } else if (a == QLatin1String("--server-args")) {
            o->serverArgs = next(false);
        } else if (a == QLatin1String("--no-monitor")) {
            o->noMonitor = true;
        } else if (a == QLatin1String("--no-load")) {
            o->noLoad = true;
        } else if (a == QLatin1String("--verify")) {
            o->verify = true;
        } else if (a == QLatin1String("--run")) {
            // v2.48 M63-①：烧完复位运行（Keil "Reset and Run" 对标），不停 main 断点
            o->runAfterFlash = true;
        } else if (a == QLatin1String("--reset-type")) {
            // v2.48 M63-②：auto/hw/sysresetreq/core/vectreset（pyOCD 无等价，忽略并提示）
            o->resetType = next(false);
        } else if (a == QLatin1String("--connect")) {
            // v2.117：auto/under-reset/pre-reset（别名与非法值由 infra normalizeConnectMode 收口）
            o->connectMode = next(false);
        } else if (a == QLatin1String("--attach")) {
            // v2.120（M3 attach CLI 链）：仅连接已运行目标。与 startMode=attach
            // 一一对应；prepareGdbOptions 会短路 load/复位/擦除/verify。
            o->attachOnly = true;
        } else if (a == QLatin1String("--erase")) {
            const QString mode = next(false);
            if (mode.compare(QLatin1String("chip"), Qt::CaseInsensitive) == 0)
                o->eraseChip = true;
            else if (mode.compare(QLatin1String("sector"), Qt::CaseInsensitive) == 0)
                o->eraseChip = false;
            else {
                out() << "--erase 只认 sector / chip：" << mode << Qt::endl;
                return 5;
            }
        } else if (a == QLatin1String("--dry-run")) {
            o->dryRun = true;
        } else if (a == QLatin1String("--flash-image")) {
            o->flashImage = next(false);
        } else if (a == QLatin1String("--address")) {
            o->flashAddressText = next(false);
        } else if (a == QLatin1String("--read-memory")) {
            o->readMemoryText = next(false);
        } else if (a == QLatin1String("--out")) {
            o->readOut = next(false);
        } else if (a == QLatin1String("--decode-fault")) {
            // v2.116 M3：读 SCB 故障寄存器区（0xE000ED28,20B）并解码成人话报告
            o->decodeFault = true;
        } else if (a == QLatin1String("--help") || a == QLatin1String("-h")) {
            usage();
            return 0;
        } else {
            out() << "未知参数：" << a << Qt::endl;
            usage();
            return 5;
        }
    }

    // F12-4：字符串参数在参数表末尾缺取值（如 `mcupack_dbg --elf` 收尾）
    if (!missingValueFlag.isEmpty()) {
        out() << "参数 " << missingValueFlag << " 缺少取值" << Qt::endl;
        usage();
        return 5;
    }

    return 0;
}

// v2.146（A5）：模式完备性校验——函数体自 main.cpp 逐字搬迁（仅去 static 化的
// 条件判断改为按 opts 推导）。fault 模式读 SCB 走常规三后端，read 模式读运行期
// 表同理，都不认自定义 server；主流程则要求 elf 存在。
int validateModeOptions(const ProbeOptions &o)
{
    if (o.gdbPath.isEmpty()) {
        out() << "--gdb 必填" << Qt::endl;
        usage();
        return 5;
    }
    if (!QFileInfo::exists(o.gdbPath)) {
        out() << "gdb 不存在：" << o.gdbPath << Qt::endl;
        return 5;
    }
    const bool faultMode = o.decodeFault;
    const bool readMode = !o.readMemoryText.isEmpty();
    if (faultMode) {
        if (!o.serverExe.isEmpty()) {
            out() << "--decode-fault 不支持 --server（读 SCB 走常规三后端）" << Qt::endl;
            return 5;
        }
        if (o.targetName.isEmpty()) {
            out() << "--target 必填（器件名，mcu_project.json 的 device.name）" << Qt::endl;
            return 5;
        }
    } else if (readMode) {
        if (o.readOut.isEmpty() || o.readLength <= 0) {
            out() << "--read-memory 必须配 --out <file> 与 --length <字节数>" << Qt::endl;
            return 5;
        }
        if (!o.serverExe.isEmpty()) {
            out() << "--read-memory 不支持 --server（读运行期表走常规三后端）" << Qt::endl;
            return 5;
        }
        if (o.targetName.isEmpty()) {
            out() << "--target 必填（器件名，mcu_project.json 的 device.name）" << Qt::endl;
            return 5;
        }
    } else {
        if (o.elfPath.isEmpty()) {
            out() << "--elf 必填（--read-memory / --decode-fault 模式不需要）" << Qt::endl;
            usage();
            return 5;
        }
        if (!QFileInfo::exists(o.elfPath)) {
            out() << "elf 不存在：" << o.elfPath << Qt::endl;
            return 5;
        }
    }
    return 0;
}
