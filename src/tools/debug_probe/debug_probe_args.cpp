// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.113（M2 收官）：CLI 参数解析层，从 main.cpp 逐字搬（仅去 static）。
// out() 经 debug_probe_internal.h 声明指向 main.cpp 的全局定义；usage() 定义体
// v2.160 也搬到本 TU（main.cpp 贴 800 行基线）。
// F12-4（v2.144）：数值旗标统一校验（缺值/吞旗标/非法值都报错）；局部引用
// 别名改为直接 o-> 访问并拆出 applyNumericFlag，守住 noGiantFunctions 护栏。

#include "debug_probe_internal.h"

// v2.160（§6.6.19）：--target 订购型号归一化——复用 M38 的三级匹配（app 层唯一事实源）
#include "device_resolver.h"
#include "pack/pack_locator.h"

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

// v2.160（§6.6.19）：usage() 定义体从 main.cpp 逐字搬（main.cpp 贴 800 行 files
// 基线；声明在 internal.h，v2.113 起两 TU 共用）。文案逐字，口径零变化。
void usage()
{
    out() << "mcupack_debug --elf <elf> --gdb <gdb> --target <device>\n"
          << "  [--backend pyocd|jlink|openocd] [--probe-kind cmsis-dap|stlink|jlink]\n"
          << "  [--pack <pack>] [--port 3333] [--uid <sn>]\n"
          << "  [--server <exe> --server-args \"a;b;c\"] [--no-monitor] [--no-load]\n"
          << "  [--verify] [--erase sector|chip] [--run] [--reset-type auto|hw|sysresetreq|core|vectreset]\n"
          << "  [--speed <kHz>] [--connect auto|under-reset|pre-reset] [--timeout 30] [--dry-run]\n"
          << "      --speed 0=后端默认(1..12000)  --connect 空/auto=后端默认（仅 pyOCD 生效）\n"
          << "      --attach  仅连接已运行目标：不下载/不复位/不擦除/不停 main（对应 startMode=attach）\n"
          << "OTA（v2.56，与主流程互斥）：\n"
          << "  --flash-image <bin> --address 0xADDR      探针直写指定地址并 verify\n"
          << "  --read-memory 0xADDR --length N --out F   server+gdb 读一段内存\n"
          << "  --decode-fault                            读 SCB 0xE000ED28 20B 解码 HardFault\n"
          << Qt::endl;
}

// v2.160（§6.6.19）：--target 订购型号归一化。pyOCD 的 --target 只认 pack 里的
// 器件名（STM32F103ZE），传订购型号（STM32F103ZET6）直接 "Target type … not
// recognized"（§6.6.17 第 1 条使用约束）；J-Link GDBServer 对未知 -device 早期
// 退出 + ready 假阳性（v2.157 新坑①）。有 --pack 时按 M38 的 DeviceResolver
// 三级匹配归一：exact 命中保持原样（现行配方如 stm32f103rc 零变化）；
// order-code-prefix 命中改写为 pack 器件名并打印人话；未命中不拦截——pyOCD
// 通用目标名（cortex_m）不在 pack 里，硬拦会误伤，警示后原样透传，错误仍由
// 后端自己的报错收口。调用点在 main() OTA 分诊之前（四模式全覆盖）。
void normalizeTargetOption(ProbeOptions &o)
{
    if (o.packPath.isEmpty() || o.targetName.isEmpty())
        return;
    McuPack::Infra::PackLocator locator;
    if (const McuPack::Domain::DeviceIndex *idx = locator.deviceIndex(o.packPath)) {
        const McuPack::App::ResolvedDevice resolved =
            McuPack::App::DeviceResolver::resolve(*idx, o.targetName);
        if (resolved.device) {
            if (resolved.strategy == QLatin1String("order-code-prefix")
                && resolved.device->name != o.targetName) {
                out() << "[target] 订购型号 " << o.targetName << " 按前缀匹配到器件 "
                      << resolved.device->name << "（--target 已归一化）" << Qt::endl;
                o.targetName = resolved.device->name;
            }
        } else {
            out() << "[target] 警示：pack 里没有器件 " << o.targetName
                  << "（已按器件名/订购型号/前缀三级匹配），--target 原样透传"
                  << "（若后端认不出请核对器件名）" << Qt::endl;
        }
    } else {
        out() << "[target] 警示：pack 打不开或解析失败（" << locator.lastError()
              << "），--target 原样透传" << Qt::endl;
    }
}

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
