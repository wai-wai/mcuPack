// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A45：SWM32 七系列（Synwit.SWM32_DFP.2.0.0）内置分区 Flash 驱动渲染（纯函数）。
// 独立 TU 延续 A44「先拆再合」纪律（主 flash TU 与扇区 TU 均已贴 800 行护栏）；
// 每类模型按 prelude / erase / program 分段，守函数 ≤120 行护栏。
//
// 实盘依据：pack 内 CSL/SWMxxx/*_StdPeriph_Driver/*_flash.c 官方实现 + 器件头
// （SWM181.h / SWM190.h / SWM201.h / SWM211.h / SWM260.h / SWM320.h / SWM341.h）。
// 七系列 flash 控制器分三类，且 IROM1 基址均为 0x00000000（非 ST 的 0x08000000）：
//   1) FMC 直写（SWM201 / SWM260）：FMC->ERASE 页号 + REQ，FMC->ADDR WREN + 逐字
//      FMC->DATA，FMC->STAT 忙位；页 512B/2KB，容量 32KB/128KB。
//   2) SFC 串行控制器（SWM190）：SFC->CFG/CMD/GO 发 0x0A 扇区擦（4KB），
//      0x41000000+addr 内存映射逐字页写（256B 页）。
//   3) IAP ROM 函数指针（SWM181 / SWM211 / SWM320 / SWM341）：按官方 CSL 固定 ROM
//      入口调用，扇区 4KB/1KB/4KB/4KB，写块 256B/8B/16B/16B，各带 cache clear。
// 强符号覆盖 partition_store.c 的 weak 擦/写钩子；位掩码自带。真编译不验证运行期
// ROM 入口、页/扇区几何与擦写时序（R 类需硬件在环）。

#include "project_renderer.h"

#include <QString>
#include <QStringList>

namespace McuPack::App::ProjectRenderer {

namespace {
const QString kCrLf = QStringLiteral("\r\n");

void appendSwmHeader(QStringList &out, const QString &deviceHeader,
                     const QString &variant, const QString &model,
                     const QString &pageSize, const QString &flashSize)
{
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partition_flash_%1.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）").arg(variant);
    out << QStringLiteral(" * SWM32 内置 Flash 驱动（A45，%1 模型）：为 partition_store.c 的擦/写钩子供实现。").arg(model);
    out << QStringLiteral(" * 位掩码与 ROM 入口按 Synwit.SWM32_DFP.2.0.0 官方 CSL 实盘核值；IROM1 基址 0x00000000。");
    out << QStringLiteral(" * 真编译不验证运行期 ROM 入口、页/扇区几何与擦写时序。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    // IAR --require_prototypes：强符号覆盖的擦/写钩子必须在同一 TU 有原型。
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    out << QStringLiteral("#define RT_FLASH_BASE    0x00000000u");
    out << QStringLiteral("#define RT_ERASE_PAGE    %1u").arg(pageSize);
    out << QStringLiteral("#define RT_FLASH_SIZE    %1u").arg(flashSize);
    out << QString();
}

// 通用分页框架：擦除按页向下取整覆盖 [addr, addr+size)；编程按写块切分，
// 保证单块不跨页/擦除块（SWM 官方 FLASH_Write 均禁止跨页，参数槽可能跨多页）。
// padChunk=true（IAP ROM 模型）：写块必须整块提交，尾部与不足块以 0xFF 补齐
//（对已擦区域写 1 无副作用），避免越界读 data 与非对齐调用 ROM 入口。
void appendSwmEraseHook(QStringList &out, const QString &eraseBody)
{
    out << QStringLiteral("static int rt_erase_page(uint32_t start)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (start >= RT_FLASH_SIZE)");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    __disable_irq();");
    for (const QString &line : eraseBody.trimmed().split(QLatin1Char('\n')))
        out << line;
    out << QStringLiteral("    __enable_irq();");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (size == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    const uint32_t last = addr + size - 1u;");
    out << QStringLiteral("    uint32_t cur = (addr / RT_ERASE_PAGE) * RT_ERASE_PAGE;");
    out << QStringLiteral("    while (cur <= last) {");
    out << QStringLiteral("        if (rt_erase_page(cur) != 0)");
    out << QStringLiteral("            return -1;");
    out << QStringLiteral("        cur += RT_ERASE_PAGE;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
}

void appendSwmProgramHook(QStringList &out, const QString &writeChunk,
                          const QString &align, bool padChunk, const QString &writeBody)
{
    out << QStringLiteral("#define RT_WRITE_CHUNK  %1u").arg(writeChunk);
    out << QStringLiteral("#define RT_WRITE_ALIGN  %1u").arg(align);
    out << QString();
    out << QStringLiteral("static int rt_write_chunk(uint32_t addr, const uint8_t *data, uint32_t len)");
    out << QStringLiteral("{");
    out << QStringLiteral("    __disable_irq();");
    for (const QString &line : writeBody.trimmed().split(QLatin1Char('\n')))
        out << line;
    out << QStringLiteral("    __enable_irq();");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_partition_flash_program(uint32_t addr, const uint8_t *data, uint32_t len)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (len == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    if (addr >= RT_FLASH_SIZE || (addr + len) > RT_FLASH_SIZE)");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    if ((addr & (RT_WRITE_ALIGN - 1u)) != 0u)");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    uint32_t off = 0u;");
    out << QStringLiteral("    while (off < len) {");
    out << QStringLiteral("        const uint32_t room = RT_ERASE_PAGE - (addr % RT_ERASE_PAGE);");
    out << QStringLiteral("        uint32_t n = len - off;");
    out << QStringLiteral("        if (n > room)");
    out << QStringLiteral("            n = room;");
    out << QStringLiteral("        if (n > RT_WRITE_CHUNK)");
    out << QStringLiteral("            n = RT_WRITE_CHUNK;");
    if (padChunk) {
        out << QStringLiteral("        uint8_t chunk[RT_WRITE_CHUNK];");
        out << QStringLiteral("        for (uint32_t b = 0u; b < RT_WRITE_CHUNK; ++b)");
        out << QStringLiteral("            chunk[b] = (b < n) ? data[off + b] : 0xFFu;");
        out << QStringLiteral("        if (rt_write_chunk(addr + off, chunk, RT_WRITE_CHUNK) != 0)");
        out << QStringLiteral("            return -1;");
    } else {
        out << QStringLiteral("        if (rt_write_chunk(addr + off, data + off, n) != 0)");
        out << QStringLiteral("            return -1;");
    }
    out << QStringLiteral("        off += n;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
}

// 32 位字打包：按 len 字节组字，尾部不足 4 字节的高位补 0xFF（已擦区写 1 安全）。
const QString kSwmWordPack = QStringLiteral(
    "    for (uint32_t i = 0u; i < len; i += 4u) {\n"
    "        uint32_t word = 0xFFFFFFFFu;\n"
    "        for (uint32_t b = 0u; b < 4u && (i + b) < len; ++b)\n"
    "            word &= ~((uint32_t)data[i + b] << (8u * b));\n"
    "%1\n"
    "    }");

struct SwmFmcSpec {
    const char *variant;
    const char *pageSize;
    const char *flashSize;
    const char *reqMask;      // FMC->ERASE 请求位掩码
    const char *pagePos;      // FMC->ERASE 页号位偏移
    const char *pageShift;    // 地址 >> pageShift 得页号
    const char *nopCount;     // 官方库 REQ 后 __NOP() 个数
};

// SWM201 / SWM260（FMC 直写）：页号 + REQ 启动扇区擦，WREN + 逐字 DATA 编程。
QString partitionFlashSwmFmcSource(const QString &deviceHeader, const SwmFmcSpec &spec)
{
    QStringList out;
    appendSwmHeader(out, deviceHeader, QLatin1String(spec.variant), QStringLiteral("FMC 直写"),
                    QLatin1String(spec.pageSize), QLatin1String(spec.flashSize));
    const QString eraseBody = QStringLiteral(
        "    FMC->ERASE = %1 | ((start >> %2) << %3);\n"
        "%4"
        "    while (FMC->STAT & (1u << 0))   /* ERASEBUSY */\n"
        "        ;")
        .arg(QLatin1String(spec.reqMask), QLatin1String(spec.pageShift),
             QLatin1String(spec.pagePos),
             QString(spec.nopCount).toInt() > 0
                 ? QStringLiteral("    __NOP(); __NOP(); __NOP(); __NOP(); __NOP(); __NOP(); __NOP();\n")
                 : QString());
    appendSwmEraseHook(out, eraseBody);
    const QString writeBody = kSwmWordPack.arg(QStringLiteral(
        "        FMC->DATA = word;\n"
        "        while (FMC->ADDR & (1u << 30))   /* BUSY */\n"
        "            ;")) + QStringLiteral(
        "\n    while (FMC->STAT & (1u << 1))   /* PROGBUSY */\n"
        "        ;\n"
        "    FMC->ADDR = 0u;");
    appendSwmProgramHook(out, QLatin1String(spec.pageSize), QStringLiteral("4"), false, writeBody);
    return out.join(kCrLf) + kCrLf;
}

// SWM190（SFC 串行控制器）：0x0A 扇区擦（4KB），0x41000000 映射逐字页写（256B）。
QString partitionFlashSwmSfcSource(const QString &deviceHeader)
{
    QStringList out;
    appendSwmHeader(out, deviceHeader, QStringLiteral("swm190"), QStringLiteral("SFC 串行控制器"),
                    QStringLiteral("4096"), QStringLiteral("0x1E000"));
    const QString eraseBody = QStringLiteral(
        "    SFC->ADDR = start;\n"
        "    SFC->CFG &= ~(0xFu << 0);\n"
        "    SFC->CFG |= (1u << 12) | (1u << 5) | (7u << 0);   /* WREN + CMDWREN + CMDTYPE(7) */\n"
        "    SFC->CMD = 0x0Au;   /* FLASH_CMD_ERASE_SECT */\n"
        "    SFC->GO = 1u;\n"
        "    while (SFC->GO)\n"
        "        ;\n"
        "    SFC->CFG &= ~(1u << 12);\n"
        "    if (SFC->IF & ((1u << 1) | (1u << 2)))   /* ERR / TO */\n"
        "        return -1;");
    appendSwmEraseHook(out, eraseBody);
    const QString writeBody = QStringLiteral("    SFC->CFG |= (1u << 12);   /* WREN */\n")
        + kSwmWordPack.arg(QStringLiteral(
            "        *((volatile uint32_t *)(0x41000000u + addr + i)) = word;"))
        + QStringLiteral(
            "\n    while (SFC->SR & (1u << 0))   /* BUSY */\n"
            "        ;\n"
            "    SFC->CFG &= ~(1u << 12);\n"
            "    if (SFC->IF & ((1u << 1) | (1u << 2)))\n"
            "        return -1;");
    appendSwmProgramHook(out, QStringLiteral("256"), QStringLiteral("4"), false, writeBody);
    return out.join(kCrLf) + kCrLf;
}

struct SwmIapSpec {
    const char *variant;
    const char *pageSize;
    const char *writeChunk;
    const char *flashSize;
    const char *eraseAddr;     // ROM 入口（整型常量）
    const char *eraseSig;      // 函数指针签名（参数类型表）
    const char *eraseArg;      // 实参表（%1 = start 绝对地址）
    const char *writeAddr;
    const char *writeSig;
    const char *writeArg;      // 实参表（%1 = addr, %2 = data, %3 = len）
    const char *cacheClear;    // 擦/写后的 cache 失效语句
    const char *writePre;      // 写前附加语句（SWM181 清 FIFO）
};

void appendSwmIapPrelude(QStringList &out, const SwmIapSpec &spec)
{
    out << QStringLiteral("typedef int (*rt_iap_erase_fn)(%1);").arg(QLatin1String(spec.eraseSig));
    out << QStringLiteral("typedef int (*rt_iap_write_fn)(%1);").arg(QLatin1String(spec.writeSig));
    out << QStringLiteral("static const rt_iap_erase_fn rt_iap_erase = (rt_iap_erase_fn)%1u;")
               .arg(QLatin1String(spec.eraseAddr));
    out << QStringLiteral("static const rt_iap_write_fn rt_iap_write = (rt_iap_write_fn)%1u;")
               .arg(QLatin1String(spec.writeAddr));
    if (QLatin1String(spec.variant) == QLatin1String("swm320")) {
        // SWM320 另有独立 cache reset ROM 入口（void (*)(void)）。
        out << QStringLiteral("typedef void (*rt_iap_cache_fn)(void);");
        out << QStringLiteral("static const rt_iap_cache_fn rt_iap_cache = (rt_iap_cache_fn)0x11000601u;");
    } else if (QLatin1String(spec.variant) == QLatin1String("swm341")) {
        // SWM341 cache reset 带 2 参数（uint32_t cache, uint32_t magic）。
        out << QStringLiteral("typedef void (*rt_iap_cache_fn)(uint32_t, uint32_t);");
        out << QStringLiteral("static const rt_iap_cache_fn rt_iap_cache = (rt_iap_cache_fn)0x11000401u;");
    }
    out << QString();
}

QString partitionFlashSwmIapSource(const QString &deviceHeader, const SwmIapSpec &spec)
{
    QStringList out;
    appendSwmHeader(out, deviceHeader, QLatin1String(spec.variant), QStringLiteral("IAP ROM"),
                    QLatin1String(spec.pageSize), QLatin1String(spec.flashSize));
    appendSwmIapPrelude(out, spec);
    const QString eraseBody = QStringLiteral("    (void)rt_iap_erase(%1);\n%2")
        .arg(QString(QLatin1String(spec.eraseArg)).arg(QStringLiteral("start")),
             QLatin1String(spec.cacheClear));
    appendSwmEraseHook(out, eraseBody);
    // IAP 写块整块提交（padChunk=true）：块缓冲由上层以 0xFF 补齐，无越界读。
    // 按 32 位字打包到局部数组；块最大 256B（SWM181），M0 栈可承载。
    QString writeBody = QStringLiteral("    uint32_t buf[RT_WRITE_CHUNK / 4u];\n")
        + kSwmWordPack.arg(QStringLiteral("        buf[i / 4u] = word;"));
    if (spec.writePre && spec.writePre[0])
        writeBody += QLatin1Char('\n') + QLatin1String(spec.writePre);
    writeBody += QLatin1Char('\n') + QStringLiteral("    (void)rt_iap_write(%1);\n%2")
        .arg(QString(QLatin1String(spec.writeArg))
                 .arg(QStringLiteral("addr"), QStringLiteral("(uint32_t)buf"),
                      QStringLiteral("len")),
             QLatin1String(spec.cacheClear));
    appendSwmProgramHook(out, QLatin1String(spec.writeChunk), QStringLiteral("4"), true, writeBody);
    return out.join(kCrLf) + kCrLf;
}

} // namespace

QString partitionFlashSwmSource(const QString &deviceHeader, const QString &variant)
{
    static const SwmFmcSpec kFmc[] = {
        // SWM201：512B 页 / 32KB，REQ 0xFF<<24 + PAGE bit9（addr>>9），7×NOP。
        {"swm201", "512", "0x8000", "(0xFFu << 24)", "9", "9", "7"},
        // SWM260：2KB 页 / 128KB，REQ bit31 + PAGE bit10（addr>>11），无 NOP。
        {"swm260", "2048", "0x20000", "(1u << 31)", "10", "11", "0"},
    };
    for (const SwmFmcSpec &s : kFmc) {
        if (variant == QLatin1String(s.variant))
            return partitionFlashSwmFmcSource(deviceHeader, s);
    }
    if (variant == QLatin1String("swm190"))
        return partitionFlashSwmSfcSource(deviceHeader);

    // IAP ROM 四家族：入口/签名/扇区/写块/校验 magic 逐项对齐官方 CSL *_flash.c。
    static const SwmIapSpec kIap[] = {
        {"swm181", "4096", "256", "0x3E000", "0x1000601",
         "uint32_t, uint32_t, uint32_t, uint32_t", "%1, 0u, 0u, 0x51u",
         "0x1000601", "uint32_t, uint32_t, uint32_t, uint32_t",
         "%1, %2, %3, 0x52u",
         "",
         "    FLASH->CR = (1u << 23);   /* FFCLR */\n    FLASH->CR = 0u;"},
        {"swm211", "1024", "8", "0x10000", "0x11000401",
         "uint32_t, uint32_t", "%1 / 0x400u, 0x0B11FFACu",
         "0x11000451", "uint32_t, uint32_t, uint32_t",
         "%1, %2, %3 / 8u",
         "    FMC->CACHE |= (1u << 18);   /* CCLR */", ""},
        {"swm320", "4096", "16", "0x40000", "0x11000781",
         "uint32_t", "%1 / 0x1000u",
         "0x11000801", "uint32_t, uint32_t, uint32_t",
         "%1, %2, %3 / 16u",
         "    rt_iap_cache();", ""},
        {"swm341", "4096", "16", "0x80000", "0x11000471",
         "uint32_t, uint32_t", "%1 / 4096u, 0x0B11FFACu",
         "0x110004C1", "uint32_t, uint32_t, uint32_t, uint32_t",
         "%1, %2, %3 / 16u, 0x0B11FFACu",
         "    rt_iap_cache(FMC->CACHE | (1u << 18), 0x0B11FFACu);", ""},
    };
    for (const SwmIapSpec &s : kIap) {
        if (variant == QLatin1String(s.variant))
            return partitionFlashSwmIapSource(deviceHeader, s);
    }
    return {};
}

} // namespace McuPack::App::ProjectRenderer
