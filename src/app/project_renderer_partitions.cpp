// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.107 M2：从 project_renderer.cpp 拆出的分区相关渲染（纯函数）。
// partitions.h 头/表、boot 跳转样板、运行期表 store（M68 系列）。
// F1 内置 Flash 驱动渲染在 _partitions_flash.cpp（A28 拆出），
// 计划文件组装在 _partitions_plan.cpp（A25 拆出）；
// 其余渲染见 project_renderer.cpp / _mains.cpp / _cmake.cpp。


#include "project_renderer.h"

#include "partitions.h"

#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>

#include <algorithm>

namespace McuPack::App::ProjectRenderer {

const QString kCrLf = QStringLiteral("\r\n");

// M68-②：同一份头再给出分区表类型（boot/app 共享）——常量定义在 src/partitions.c，
// 落 .partition_table 段；boot 的跳转样板按它找 App 分区。
// 名称已在 PartitionLayoutValidator 校验过是标识符，这里只做大小写归一。
QString partitionsHeader(const Domain::PartitionLayout &layout)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partitions.h —— 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral(" * 分区地址与 ld 目录下链接脚本的 MEMORY 区一一对应；");
    out << QStringLiteral(" * 参数区没有代码段，只由这些宏给出位置与长度。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#ifndef MCUPACK_PARTITIONS_H");
    out << QStringLiteral("#define MCUPACK_PARTITIONS_H");
    out << QString();
    out << QStringLiteral("#include <stdint.h>");
    out << QString();
    QString active;
    for (const Domain::MemoryPartition &p : layout.partitions) {
        const QString upper = Domain::PartitionLayoutValidator::regionName(p.name);
        const QString base = QString::number(p.start, 16).toUpper().rightJustified(8, QLatin1Char('0'));
        const QString size = QString::number(p.size, 16).toUpper().rightJustified(8, QLatin1Char('0'));
        out << QStringLiteral("#define MCUPACK_REGION_%1_BASE 0x%2u").arg(upper, base);
        out << QStringLiteral("#define MCUPACK_REGION_%1_SIZE 0x%2u").arg(upper, size);
        // 与校验器/ld 构建同口径：activeImage 匹配不区分大小写
        if (p.name.compare(layout.activeImage, Qt::CaseInsensitive) == 0)
            active = upper;
    }
    out << QString();
    out << QStringLiteral("/* 启动镜像所在分区：链接脚本的全部代码段（.text/.rodata/拷贝表）落在这里 */");
    if (!active.isEmpty())
        out << QStringLiteral("#define MCUPACK_ACTIVE_IMAGE_%1 1").arg(active);
    out << QString();
    // M68-②：分区表（编译期常量，boot/app 共享同一份）。name[24] 而不是 16——
    // 校验器允许 16 字符名，C 字符串还要留 NUL。
    out << QStringLiteral("/* ---- 分区表（M68）：常量定义在 src/partitions.c，落 .partition_table 段 ---- */");
    out << QStringLiteral("#define MCUPACK_PARTITION_MAGIC      0x4D505442u  /* \"MPTB\" */");
    out << QStringLiteral("#define MCUPACK_PARTITION_VERSION    1u");
    out << QStringLiteral("#define MCUPACK_PARTITION_KIND_BOOT  0u");
    out << QStringLiteral("#define MCUPACK_PARTITION_KIND_APP   1u");
    out << QStringLiteral("#define MCUPACK_PARTITION_KIND_PARAM 2u");
    out << QStringLiteral("#define MCUPACK_PARTITION_NAME_LEN  24u  /* 分区名缓冲（16 字符上限 + NUL 余量） */");
    out << QString();
    out << QStringLiteral("typedef struct {");
    out << QStringLiteral("    uint32_t magic;        /* = MCUPACK_PARTITION_MAGIC */");
    out << QStringLiteral("    char     name[MCUPACK_PARTITION_NAME_LEN]; /* 分区名（大写，NUL 结尾） */");
    out << QStringLiteral("    uint32_t kind;         /* KIND_BOOT / KIND_APP / KIND_PARAM */");
    out << QStringLiteral("    uint32_t start;");
    out << QStringLiteral("    uint32_t size;");
    out << QStringLiteral("} mcupack_partition_t;");
    out << QString();
    out << QStringLiteral("typedef struct {");
    out << QStringLiteral("    uint32_t magic;");
    out << QStringLiteral("    uint32_t version;");
    out << QStringLiteral("    uint32_t count;");
    out << QStringLiteral("    mcupack_partition_t entries[%1];").arg(layout.partitions.size());
    out << QStringLiteral("} mcupack_partition_table_t;");
    out << QString();
    out << QStringLiteral("extern const mcupack_partition_table_t mcupack_partition_table;");
    out << QString();
    // M49：下面的函数定义在 .c 侧（partitions.c / partition_store.c）——C++ TU
    // include 本头时保住 C 链接；C TU 零影响。
    out << QStringLiteral("#ifdef __cplusplus");
    out << QStringLiteral("extern \"C\" {");
    out << QStringLiteral("#endif");
    // M68-③：运行期活动镜像表——有参数区才出。只覆盖「启动哪个 App」；
    // 分区几何仍是编译期事实（上面的宏 + .partition_table），改几何必须同时
    // 重烧 boot/app，把几何放进参数区只会引入第三份会漂移的事实。
    const Domain::MemoryPartition *param = nullptr;
    for (const Domain::MemoryPartition &p : layout.partitions) {
        if (p.kind == Domain::PartitionKind::Param) {
            param = &p;
            break;
        }
    }
    if (param) {
        const QString paramUpper = Domain::PartitionLayoutValidator::regionName(param->name);
        out << QStringLiteral("/* ---- 运行期活动镜像表（M68-③）：存参数区，双槽冗余防写表断电 ---- */");
        out << QStringLiteral("#define MCUPACK_RT_MAGIC       0x4D505452u  /* \"MPTR\" */");
        out << QStringLiteral("#define MCUPACK_RT_VERSION     2u");
        out << QStringLiteral("#define MCUPACK_RT_SLOT_COUNT  2u");
        out << QStringLiteral("/* 未确认启动上限（M70-⑤ 设备侧回滚）：attempts 连续涨到这个值，");
        out << QStringLiteral(" * boot 判该镜像起不来，自动切另一 App 槽。App 稳定后调");
        out << QStringLiteral(" * mcupack_rt_confirm() 清零。 */");
        out << QStringLiteral("#define MCUPACK_RT_MAX_ATTEMPTS 3u");
        out << QStringLiteral("/* 槽间距 = 擦除单元（每槽独占一页，擦一槽不伤邻槽）：");
        out << QStringLiteral(" * F1 高密度/互联/XL 页 2KB，其余 1KB */");
        out << QStringLiteral("#if defined(STM32F10X_HD) || defined(STM32F10X_XL) || defined(STM32F10X_CL)");
        out << QStringLiteral("#define MCUPACK_RT_SLOT_SIZE 2048u");
        out << QStringLiteral("#else");
        out << QStringLiteral("#define MCUPACK_RT_SLOT_SIZE 1024u");
        out << QStringLiteral("#endif");
        out << QStringLiteral("#define MCUPACK_RT_BASE MCUPACK_REGION_%1_BASE").arg(paramUpper);
        out << QString();
        out << QStringLiteral("#include <stddef.h>   /* offsetof（MCUPACK_RT_CRC_LEN 语义对照） */");
        out << QStringLiteral("typedef struct {");
        out << QStringLiteral("    uint32_t magic;      /* = MCUPACK_RT_MAGIC */");
        out << QStringLiteral("    uint32_t version;    /* = MCUPACK_RT_VERSION */");
        out << QStringLiteral("    uint32_t seq;        /* 单调递增；比较用带符号差（防回绕） */");
        out << QStringLiteral("    char     active[MCUPACK_PARTITION_NAME_LEN]; /* 活动 App 分区名（大写，NUL 结尾） */");
        out << QStringLiteral("    uint32_t attempts;   /* 未确认启动计数（M70-⑤）：boot 复位时 +1，");
        out << QStringLiteral("                          * App confirm 清零；到 MAX_ATTEMPTS 判死回退 */");
        out << QStringLiteral("    uint32_t crc;        /* CRC-32（反射 poly 0xEDB88320），覆盖前 40 字节 */");
        out << QStringLiteral("} mcupack_rt_record_t;");
        out << QStringLiteral("#define MCUPACK_RT_CRC_LEN 40u  /* magic+version+seq+active+attempts，crc 前 */");
        out << QString();
        out << QStringLiteral("/* 读：双槽过 magic/version/CRC 三关取 seq 最大者；全无效返回 -1 */");
        out << QStringLiteral("int mcupack_rt_load(mcupack_rt_record_t *out);");
        out << QStringLiteral("/* 写：只写最旧槽（断电只伤旧槽），erase→program→读回比对；成功 0。");
        out << QStringLiteral(" * 写入 attempts = 0（切换即确认新槽从零计数）。写路径全程关中断。 */");
        out << QStringLiteral("int mcupack_rt_save(const char *active_name);");
        out << QStringLiteral("/* 未确认启动计数 +1（M70-⑤）：boot 在跳转未确认镜像前调用。");
        out << QStringLiteral(" * 无表/写失败返回 -1（不影响本次跳转决策）。 */");
        out << QStringLiteral("int mcupack_rt_bump_attempts(void);");
        out << QStringLiteral("/* 未确认启动是否已达上限（M70-⑤ 判死判定）：最新有效表记录的");
        out << QStringLiteral(" * attempts >= MCUPACK_RT_MAX_ATTEMPTS 返回 1；无表/未达返回 0。 */");
        out << QStringLiteral("int mcupack_rt_attempts_ge_limit(void);");
        out << QStringLiteral("/* App 自报告（M70-⑤）：把本镜像（MCUPACK_SLOT_NAME 编译期注入）写回表、");
        out << QStringLiteral(" * attempts 清零——跑稳了就确认。已是 active 且 attempts=0 时幂等不写");
        out << QStringLiteral(" * （零 Flash 磨损）。未定义 MCUPACK_SLOT_NAME 时返回 -1。 */");
        out << QStringLiteral("int mcupack_rt_confirm(void);");
        out << QStringLiteral("/* App 侧切镜像（M70-⑤）：校验目标名在分区表命中 APP 类型后写表");
        out << QStringLiteral(" * （attempts=0）。成功 0 后由业务择机 NVIC_SystemReset()——boot 复位后");
        out << QStringLiteral(" * 按表跳新镜像。名字不命中/无表/写失败返回 -1，不复位。 */");
        out << QStringLiteral("int mcupack_rt_switch_to(const char *app_name);");
        out << QStringLiteral("/* Flash 擦/写钩子：默认 weak 返回 -1（load 只读可用，save 不可用）；");
        out << QStringLiteral(" * 家族驱动给强符号覆盖（F1 见 src/partition_flash_f1.c） */");
        out << QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size);");
        out << QStringLiteral("int mcupack_partition_flash_program(uint32_t addr, const uint8_t *data, uint32_t len);");
        out << QStringLiteral("#ifdef __cplusplus");
        out << QStringLiteral("}");
        out << QStringLiteral("#endif");
        out << QString();
    }
    out << QStringLiteral("#endif /* MCUPACK_PARTITIONS_H */");
    return out.join(kCrLf) + kCrLf;
}

// M68-②：分区表常量定义（src/partitions.c）。used 防优化掉（boot 靠它找 App），
// section(".partition_table") 由链接脚本 KEEP 收进 ROM。
QString partitionsTableSource(const Domain::PartitionLayout &layout)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partitions.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral(" * 分区表常量：boot/app 共享同一份事实（头在 src/partitions.h）。");
    out << QStringLiteral(" * 运行期「启动哪个 App」的切换表在参数区（M68-③，src/partition_store.c）——");
    out << QStringLiteral(" * 这里的几何仍是唯一事实，运行期表只覆盖活动镜像选择。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    out << QStringLiteral("const mcupack_partition_table_t mcupack_partition_table");
    out << QStringLiteral("    __attribute__((used, section(\".partition_table\"))) = {");
    out << QStringLiteral("    MCUPACK_PARTITION_MAGIC,");
    out << QStringLiteral("    MCUPACK_PARTITION_VERSION,");
    out << QStringLiteral("    %1u,").arg(layout.partitions.size());
    out << QStringLiteral("    {");
    for (const Domain::MemoryPartition &p : layout.partitions) {
        const QString upper = Domain::PartitionLayoutValidator::regionName(p.name);
        QString kind;
        if (p.kind == Domain::PartitionKind::Boot)
            kind = QStringLiteral("MCUPACK_PARTITION_KIND_BOOT");
        else if (p.kind == Domain::PartitionKind::Param)
            kind = QStringLiteral("MCUPACK_PARTITION_KIND_PARAM");
        else
            kind = QStringLiteral("MCUPACK_PARTITION_KIND_APP");
        const QString base = QString::number(p.start, 16).toUpper().rightJustified(8, QLatin1Char('0'));
        const QString size = QString::number(p.size, 16).toUpper().rightJustified(8, QLatin1Char('0'));
        out << QStringLiteral("        { MCUPACK_PARTITION_MAGIC, \"%1\", %2, 0x%3u, 0x%4u },")
                   .arg(upper, kind, base, size);
    }
    out << QStringLiteral("    }");
    out << QStringLiteral("};");
    return out.join(kCrLf) + kCrLf;
}

// M68-②：boot 跳转样板（启动镜像 = Boot 分区时替换常规 main.c）。
// 关中断 → 分区表找活动 App → 校验初始 SP / Reset 向量 → boot_deinit 清硬件
// （停 SysTick/NVIC 全关/RCC 外设时钟全清/时钟树回复位，M70-④⑨）→ VTOR → 换栈跳转。
// 双 App 的 active 切换与 CRC 校验随 M68-③ 的运行期分区表落地。
QString bootMainSource(const QString &deviceHeader, bool cpp, const QString &familyKey)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.%1 —— boot 跳转样板，由 McuPack 生成（M68-②），请勿手改")
               .arg(cpp ? QStringLiteral("cpp") : QStringLiteral("c"));
    out << QStringLiteral(" * 启动镜像 = Boot 分区：复位后从分区表找 App，校验向量表基本合法性");
    out << QStringLiteral(" * 后跳过去。校验不过停在 boot_fail（WFI 死循环，调试器可在此断住）。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    out << QStringLiteral("static void boot_fail(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 无 App/向量校验不过：停在 boot。表记录 CRC 已在 rt_load 把关。 */");
    out << QStringLiteral("    for (;;)");
    out << QStringLiteral("        __WFI();");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* M70-④⑨：跳转前把 boot 开过的一切收干净——app 必须拿到「复位等价」状态，");
    out << QStringLiteral(" * 否则外设时钟/中断使能残留会让 app 一开中断就炸。");
    out << QStringLiteral(" * 寄存器名按家族组条件化（D16 + A26 ~ A34）：ST 式 RCC 结构体（位名参数化）、");
    out << QStringLiteral(" * GD 宏式 RCU_*、APM32E1 位域 RCM->、SWM SYS->、Air001 单组 APBENR1/2、");
    out << QStringLiteral(" * HC32F460 MSTP/CMU。非 F1 家族完整时钟树复位仍待专项真机验证。 */");
    out << QStringLiteral("static void boot_deinit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 1. 停系统滴答：不停的话 SysTick 会打进 app 的启动早期 */");
    out << QStringLiteral("    SysTick->CTRL = 0u;");
    out << QStringLiteral("    SysTick->LOAD = 0u;");
    out << QStringLiteral("    SysTick->VAL  = 0u;");
    out << QString();
    out << QStringLiteral("    /* 2. NVIC 全 8 组：先关断再清 pending（关了使能 pending 仍会挂着） */");
    out << QStringLiteral("    for (uint32_t i = 0u; i < 8u; ++i) {");
    out << QStringLiteral("        NVIC->ICER[i] = 0xFFFFFFFFu;");
    out << QStringLiteral("        NVIC->ICPR[i] = 0xFFFFFFFFu;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* 3. 外设时钟使能全清：时钟一关，外设寄存器整体回复位态——里面");
    out << QStringLiteral("     * 挂着的 TXEIE/RXNEIE 等中断使能随寄存器一起消失，");
    out << QStringLiteral("     * app 重新开时钟时拿到的是干净外设 */");
    // A32：F2 以器件头 stm32f2xx.h 识别，AHB1/2/3 与 ACR 同 F4/F7。
    const bool f2Header = deviceHeader.startsWith(QLatin1String("stm32f2"),
                                                  Qt::CaseInsensitive);
    const bool f4Like = familyKey == QLatin1String("f4")
                        || familyKey == QLatin1String("f7")
                        || f2Header;
    const bool gdStyle = familyKey == QLatin1String("gd32f4")
                         || familyKey == QLatin1String("gd32f10x")
                         || familyKey == QLatin1String("gd32e23")
                         || familyKey == QLatin1String("gd32f1x0");
    const bool swmStyle = familyKey == QLatin1String("swm181")
                          || familyKey == QLatin1String("swm190")
                          || familyKey == QLatin1String("swm201")
                          || familyKey == QLatin1String("swm211")
                          || familyKey == QLatin1String("swm260")
                          || familyKey == QLatin1String("swm320")
                          || familyKey == QLatin1String("swm341");
    if (gdStyle) {
        // A26：GD 宏式 RCU 是 REG32 位带宏，无 RCC 结构体——此前生成 RCC->* 直接编不过。
        out << QStringLiteral("    RCU_APB1EN = 0u;");
        out << QStringLiteral("    RCU_APB2EN = 0u;");
        if (familyKey == QLatin1String("gd32f4")) {
            out << QStringLiteral("    RCU_AHB1EN = 0u;");
            out << QStringLiteral("    RCU_AHB2EN = 0u;");
            out << QStringLiteral("    RCU_AHB3EN = 0u;");
        } else {
            // gd32f10x 与 gd32e23 都是单组 AHBEN（A32 实测 gd32e23x_rcu.h）。
            out << QStringLiteral("    RCU_AHBEN  = 0u;");
        }
    } else if (familyKey == QLatin1String("hc32f460")) {
        // A27：HC32 无 RCC 结构体，外设时钟门是 MSTP（PWC 域）的 FCG1/2/3。
        // 注意 FCG0 挂着 SRAMH/SRAM12/SRAM3/SRAMRET 的 RAM 时钟门——清零会打死
        // 正在跑的 CPU，FCG0 绝不能写（探测 A27 实证 hdsc 头 FCG0 位名）。
        out << QStringLiteral("    M4_MSTP->FCG1 = 0u;");
        out << QStringLiteral("    M4_MSTP->FCG2 = 0u;");
        out << QStringLiteral("    M4_MSTP->FCG3 = 0u;");
    } else if (familyKey == QLatin1String("apm32e1")) {
        // A34：APM32E10x（F103 克隆）时钟块叫 RCM，位域式无 RCC_CR_* 宏。
        out << QStringLiteral("    RCM->AHBCLKEN = 0u;");
        out << QStringLiteral("    RCM->APB1CLKEN = 0u;");
        out << QStringLiteral("    RCM->APB2CLKEN = 0u;");
    } else if (swmStyle) {
        // A34：SWM32 全系无 RCC，外设门控在 SYS->CLKEN（181/190）或 CLKEN0/1。
        if (familyKey == QLatin1String("swm181")
            || familyKey == QLatin1String("swm320")) {
            out << QStringLiteral("    SYS->CLKEN = 0u;");
        } else {
            out << QStringLiteral("    SYS->CLKEN0 = 0u;");
            out << QStringLiteral("    SYS->CLKEN1 = 0u;");
        }
    } else {
        // A31：ST 式 ENR 按家族参数化（G0/C0/Air001 为 APBENR1/2；U5/H5/H7 拆分总线）。
        QStringList enr;
        if (familyKey == QLatin1String("g0")
            || familyKey == QLatin1String("c0")
            || familyKey == QLatin1String("air001")) {
            enr << QStringLiteral("AHBENR")
                << QStringLiteral("APBENR1") << QStringLiteral("APBENR2");
        } else if (familyKey == QLatin1String("l5")) {
            enr << QStringLiteral("AHB1ENR") << QStringLiteral("AHB2ENR")
                << QStringLiteral("AHB3ENR")
                << QStringLiteral("APB1ENR1") << QStringLiteral("APB1ENR2")
                << QStringLiteral("APB2ENR");
        } else if (familyKey == QLatin1String("u5")) {
            enr << QStringLiteral("AHB1ENR") << QStringLiteral("AHB2ENR1")
                << QStringLiteral("AHB2ENR2") << QStringLiteral("AHB3ENR")
                << QStringLiteral("APB1ENR1") << QStringLiteral("APB1ENR2")
                << QStringLiteral("APB2ENR") << QStringLiteral("APB3ENR");
        } else if (familyKey == QLatin1String("h5")
                   || familyKey == QLatin1String("h7")) {
            enr << QStringLiteral("AHB1ENR") << QStringLiteral("AHB2ENR");
            if (familyKey == QLatin1String("h7"))
                enr << QStringLiteral("AHB3ENR") << QStringLiteral("AHB4ENR");
            else
                enr << QStringLiteral("AHB4ENR");
            enr << QStringLiteral("APB1LENR") << QStringLiteral("APB1HENR")
                << QStringLiteral("APB2ENR") << QStringLiteral("APB3ENR");
            if (familyKey == QLatin1String("h7"))
                enr << QStringLiteral("APB4ENR");
        } else if (f4Like) {
            enr << QStringLiteral("AHB1ENR") << QStringLiteral("AHB2ENR")
                << QStringLiteral("AHB3ENR")
                << QStringLiteral("APB1ENR") << QStringLiteral("APB2ENR");
        } else {
            enr << QStringLiteral("AHBENR")
                << QStringLiteral("APB1ENR") << QStringLiteral("APB2ENR");
        }
        for (const QString &r : enr)
            out << QStringLiteral("    RCC->%1 = 0u;").arg(r);
    }
    out << QString();
    out << QStringLiteral("    /* 4. 时钟树回复位态（与实跑验证的参考工程序列对齐）：");
    out << QStringLiteral("     * 先显式开 HSI 等就绪（不假设 boot 用户代码没关它），切回 HSI 等");
    out << QStringLiteral("     * SWS 落下，再关 PLL/HSE（PLL 必须在 SW != PLL 时才能关）；");
    out << QStringLiteral("     * 预分频随 CFGR=0 复位——app 的 SystemInit 按自己的节奏重新配 */");
    if (gdStyle) {
        // A26/A32/A34：GD 宏式位带；gd32f4 用 RCU_CTL+IRC16M，其余用 RCU_CTL(0)+IRC8M。
        const QString ctl = (familyKey == QLatin1String("gd32e23")
                             || familyKey == QLatin1String("gd32f1x0"))
                                ? QStringLiteral("RCU_CTL0")
                                : QStringLiteral("RCU_CTL");
        const QString hsi = familyKey == QLatin1String("gd32f4")
                                ? QStringLiteral("RCU_CTL_IRC16M")
                                : QStringLiteral("%1_IRC8M").arg(ctl);
        out << QStringLiteral("    %1 |= %2EN;").arg(ctl, hsi);
        out << QStringLiteral("    while ((%1 & %2STB) == 0u)").arg(ctl, hsi);
        out << QStringLiteral("        ;");
        out << QStringLiteral("    RCU_CFG0 = 0u;");
        out << QStringLiteral("    while ((RCU_CFG0 & RCU_CFG0_SCSS) != 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    %1 &= (uint32_t)~(%2_HXTALEN | %2_CKMEN | %2_PLLEN);")
                   .arg(ctl, ctl);
        out << QStringLiteral("    while ((%1 & %2_HXTALSTB) != 0u)").arg(ctl, ctl);
        out << QStringLiteral("        ;");
        out << QStringLiteral("    while ((%1 & %2_PLLSTB) != 0u)").arg(ctl, ctl);
        out << QStringLiteral("        ;");
    } else if (familyKey == QLatin1String("hc32f460")) {
        // A27：HC32 SYSREG CMU_*（无 RCC/HSERDY）：HRCCR=0 保 HRC，CKSWR=0 切回并等
        // CKSW=0，再停 MPLL/XTAL；SCFGR 预分频等完整复位待真机专项。
        out << QStringLiteral("    M4_SYSREG->CMU_HRCCR = 0u;");
        out << QStringLiteral("    M4_SYSREG->CMU_CKSWR = 0u;");
        out << QStringLiteral("    while ((M4_SYSREG->CMU_CKSWR & 0x07u) != 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    M4_SYSREG->CMU_PLLCR |= 0x01u;");
        out << QStringLiteral("    M4_SYSREG->CMU_XTALCR |= 0x01u;");
    } else if (familyKey == QLatin1String("apm32e1")) {
        // A34：RCM 位域式：HSIEN/HSIRDYFLG 开 HSI，CFG=0 切回，停 HSE/CSS/PLL。
        out << QStringLiteral("    RCM->CTRL_B.HSIEN = 1u;");
        out << QStringLiteral("    while (RCM->CTRL_B.HSIRDYFLG == 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    RCM->CFG = 0u;");
        out << QStringLiteral("    while (RCM->CFG_B.SCLKSELSTS != 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    RCM->CTRL_B.HSEEN = 0u;");
        out << QStringLiteral("    RCM->CTRL_B.CSSEN = 0u;");
        out << QStringLiteral("    RCM->CTRL_B.PLLEN = 0u;");
        out << QStringLiteral("    while (RCM->CTRL_B.HSERDYFLG != 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    while (RCM->CTRL_B.PLLRDYFLG != 0u)");
        out << QStringLiteral("        ;");
    } else if (swmStyle) {
        // A34：SWM 的 CLKSEL_SYS_Msk 把 SYSCLK 切回内部 HRC（181/190 是
        // HFCK，201/341 是 HRC）；HRC 保持运行，PLL/XTAL 完整复位待真机专项。
        out << QStringLiteral("    SYS->CLKSEL |= SYS_CLKSEL_SYS_Msk;");
    } else {
        // A27/A31：ST 式时钟树按家族差异参数化——U5/H5 用 CFGR1/RCC_CFGR1_SWS；
        // CSS 位 H7 是 CSSHSEON、H5 是 HSECSSON；PLL 位 H7 是 PLL1/2/3 同停，
        // U5/H5 是 PLL1ON/PLL1RDY，C0 无 PLL。
        QString cfgr = QStringLiteral("CFGR");
        QString sws = QStringLiteral("RCC_CFGR_SWS");
        QString css = QStringLiteral("RCC_CR_CSSON");
        QString pllOn = QStringLiteral("RCC_CR_PLLON");
        QString pllRdy = QStringLiteral("RCC_CR_PLLRDY");
        if (familyKey == QLatin1String("u5")
            || familyKey == QLatin1String("h5")) {
            cfgr = QStringLiteral("CFGR1");
            sws = QStringLiteral("RCC_CFGR1_SWS");
            pllOn = QStringLiteral("RCC_CR_PLL1ON");
            pllRdy = QStringLiteral("RCC_CR_PLL1RDY");
        }
        if (familyKey == QLatin1String("h7")) {
            css = QStringLiteral("RCC_CR_CSSHSEON");
            pllOn = QStringLiteral("RCC_CR_PLL1ON | RCC_CR_PLL2ON | RCC_CR_PLL3ON");
            pllRdy = QStringLiteral("RCC_CR_PLL1RDY | RCC_CR_PLL2RDY | RCC_CR_PLL3RDY");
        } else if (familyKey == QLatin1String("h5")) {
            css = QStringLiteral("RCC_CR_HSECSSON");
        }
        const QString clearBits = QStringLiteral("RCC_CR_HSEON | %1%2")
                                      .arg(css, familyKey == QLatin1String("c0")
                                                    ? QString()
                                                    : QStringLiteral(" | ") + pllOn);
        out << QStringLiteral("    RCC->CR |= RCC_CR_HSION;");
        out << QStringLiteral("    while ((RCC->CR & RCC_CR_HSIRDY) == 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    RCC->%1 = 0u;").arg(cfgr);
        out << QStringLiteral("    while ((RCC->%1 & %2) != 0u)").arg(cfgr, sws);
        out << QStringLiteral("        ;");
        out << QStringLiteral("    RCC->CR &= (uint32_t)~(%1);").arg(clearBits);
        out << QStringLiteral("    while ((RCC->CR & RCC_CR_HSERDY) != 0u)");
        out << QStringLiteral("        ;");
        if (familyKey != QLatin1String("c0")) {
            out << QStringLiteral("    while ((RCC->CR & %1) != 0u)").arg(pllRdy);
            out << QStringLiteral("        ;");
        }
    }
    out << QString();
    out << QStringLiteral("    /* 5. Flash 等待周期回 0（HSI 8M 对应零等待），预取保持 */");
    if (f4Like
        || familyKey == QLatin1String("u5")
        || familyKey == QLatin1String("h5")) {
        // D16 补遗 + A31：F4/F7/U5/H5 位名是 LATENCY_0WS / PRFTEN。
        out << QStringLiteral("    FLASH->ACR = FLASH_ACR_LATENCY_0WS | FLASH_ACR_PRFTEN;");
    } else if (familyKey == QLatin1String("g0")
               || familyKey == QLatin1String("c0")) {
        out << QStringLiteral("    FLASH->ACR = FLASH_ACR_LATENCY_0 | FLASH_ACR_PRFTEN;");
    } else if (familyKey == QLatin1String("f1")) {
        out << QStringLiteral("    FLASH->ACR = FLASH_ACR_LATENCY_0 | FLASH_ACR_PRFTBE;");
    } else if (familyKey == QLatin1String("air001")) {
        // A34：air001_dev.h 的 FLASH_ACR 只有 LATENCY 一位，无 PRFT* 宏。
        out << QStringLiteral("    FLASH->ACR = 0u;");
    } else if (familyKey == QLatin1String("apm32e1")) {
        // A34：APM32E10x 是 FMC->CTRL1_B.WS（位域式，无 FLASH->ACR）。
        out << QStringLiteral("    FMC->CTRL1_B.WS = 0u;");
    } else if (familyKey == QLatin1String("h7")
               || familyKey == QLatin1String("l5")) {
        // A27/A31：H7/L5 的 DFP 头只有 LATENCY_0WS，没有 PRFTEN 宏。
        out << QStringLiteral("    FLASH->ACR = FLASH_ACR_LATENCY_0WS;");
    } else {
        // 其他家族 FLASH 等待周期位名各异（GD32 是 FMC_*、HDSC 是自有体系……），
        // 复位默认即 HSI 8M 零等待，不显式写 ACR，留给 app 的 SystemInit 配置。
        out << QStringLiteral("    /* 非 F1/F4 家族：FLASH 等待周期位名各异，复位默认即零等待，不显式写 */");
    }
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int main(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    __disable_irq();");
    out << QString();
    out << QStringLiteral("    /* 取活动 App：运行期表指定的优先（M68-③，参数区双槽+CRC）；");
    out << QStringLiteral("     * 无表/名字不命中回落第一个 App（编译期事实） */");
    out << QStringLiteral("    const mcupack_partition_t *app = 0;");
    // 名称拷贝进函数作用域缓冲：不能让 wanted 指向下面局部 rt.active
    //（rt 出作用域即悬垂，GCC -Wdangling-pointer 会告警）。
    out << QStringLiteral("    char wanted[MCUPACK_PARTITION_NAME_LEN] = {0};");
    out << QStringLiteral("#ifdef MCUPACK_RT_BASE");
    out << QStringLiteral("    {");
    out << QStringLiteral("        mcupack_rt_record_t rt;");
    out << QStringLiteral("        if (mcupack_rt_load(&rt) == 0) {");
    out << QStringLiteral("            for (uint32_t k = 0u; k < MCUPACK_PARTITION_NAME_LEN; ++k) {");
    out << QStringLiteral("                wanted[k] = rt.active[k];");
    out << QStringLiteral("                if (rt.active[k] == '\\0')");
    out << QStringLiteral("                    break;");
    out << QStringLiteral("            }");
    out << QStringLiteral("            wanted[MCUPACK_PARTITION_NAME_LEN - 1u] = '\\0';");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("#endif");
    out << QStringLiteral("    if (wanted[0] != '\\0') {");
    out << QStringLiteral("        for (uint32_t i = 0u; i < mcupack_partition_table.count; ++i) {");
    out << QStringLiteral("            const mcupack_partition_t *p = &mcupack_partition_table.entries[i];");
    out << QStringLiteral("            if (p->kind != MCUPACK_PARTITION_KIND_APP)");
    out << QStringLiteral("                continue;");
    out << QStringLiteral("            uint32_t j = 0u;");
    out << QStringLiteral("            while (p->name[j] != '\\0' && p->name[j] == wanted[j])");
    out << QStringLiteral("                ++j;");
    out << QStringLiteral("            if (p->name[j] == '\\0' && wanted[j] == '\\0') {");
    out << QStringLiteral("                app = p;");
    out << QStringLiteral("                break;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* M70-⑤ 设备侧回滚安全网：表指定的镜像连续 MAX_ATTEMPTS 次启动");
    out << QStringLiteral("     * 没被 confirm（新镜像启动即挂死/复位循环）→ 判死，自动切另一 App");
    out << QStringLiteral("     * 槽。attempts < 上限则先 +1 再跳（本次也是未确认启动）。已确认");
    out << QStringLiteral("     * 镜像（attempts=0）零写表——正常运行零 Flash 磨损。单 App 无处");
    out << QStringLiteral("     * 可退时表不动（回退只会原地打转，白磨损）。 */");
    out << QStringLiteral("#ifdef MCUPACK_RT_BASE");
    out << QStringLiteral("    if (app != 0) {");
    out << QStringLiteral("        if (mcupack_rt_attempts_ge_limit()) {");
    out << QStringLiteral("            const mcupack_partition_t *other = 0;");
    out << QStringLiteral("            for (uint32_t i = 0u; i < mcupack_partition_table.count; ++i) {");
    out << QStringLiteral("                const mcupack_partition_t *p = &mcupack_partition_table.entries[i];");
    out << QStringLiteral("                if (p->kind != MCUPACK_PARTITION_KIND_APP || p == app)");
    out << QStringLiteral("                    continue;");
    out << QStringLiteral("                other = p;");
    out << QStringLiteral("                break;");
    out << QStringLiteral("            }");
    out << QStringLiteral("            if (other != 0) {");
    out << QStringLiteral("                if (mcupack_rt_save(other->name) == 0) {");
    out << QStringLiteral("                    app = other;   /* 判死回退：改跳备用槽 */");
    out << QStringLiteral("                }");
    out << QStringLiteral("                /* 写表失败：表可能坏，跳当前槽（编译期兜底逻辑在上） */");
    out << QStringLiteral("            }");
    out << QStringLiteral("        } else {");
    out << QStringLiteral("            mcupack_rt_bump_attempts();");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("#endif");
    out << QStringLiteral("    if (app == 0) {");
    out << QStringLiteral("        for (uint32_t i = 0u; i < mcupack_partition_table.count; ++i) {");
    out << QStringLiteral("            if (mcupack_partition_table.entries[i].kind == MCUPACK_PARTITION_KIND_APP) {");
    out << QStringLiteral("                app = &mcupack_partition_table.entries[i];");
    out << QStringLiteral("                break;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if (app == 0)");
    out << QStringLiteral("        boot_fail();");
    out << QString();
    out << QStringLiteral("    /* 向量表基本合法性：[0] 初始 SP（非 0、8 字节对齐），[1] Reset（Thumb 位、");
    out << QStringLiteral("     * 落在本分区内）。表记录的 CRC 在 rt_load 里已把关。 */");
    out << QStringLiteral("    const uint32_t *vt = (const uint32_t *)(uintptr_t)app->start;");
    out << QStringLiteral("    const uint32_t sp = vt[0];");
    out << QStringLiteral("    const uint32_t pc = vt[1];");
    out << QStringLiteral("    if (sp == 0u || (sp & 7u) != 0u)");
    out << QStringLiteral("        boot_fail();");
    out << QStringLiteral("    if ((pc & 1u) != 1u || pc < app->start || pc >= app->start + app->size)");
    out << QStringLiteral("        boot_fail();");
    out << QString();
    out << QStringLiteral("    /* 校验已过：清理硬件 → 换栈换向量表 → 跳。清理必须在换栈前，");
    out << QStringLiteral("     * 换栈后本函数再用栈就炸了。清理序列见 boot_deinit（CONTROL=0 切回 MSP");
    out << QStringLiteral("     * + PRIMASK 开；M3+ 家族额外清零 FAULTMASK）。 */");
    out << QStringLiteral("    boot_deinit();");
    // A31：FAULTMASK 仅 M3/M4/M7/M33 有；M0/M0+/M23（g0/c0/f0/l0/air001/
    // gd32e23 等）无此寄存器，调用 __set_FAULTMASK 会链接失败（G0/C0 实测
    // undefined reference）。正面清单外保守省略，FAULTMASK 复位态即 0。
    const bool hasFaultMask = familyKey == QLatin1String("f1")
                              || familyKey == QLatin1String("f2")
                              || familyKey == QLatin1String("f4")
                              || familyKey == QLatin1String("f7")
                              || familyKey == QLatin1String("h7")
                              || familyKey == QLatin1String("h5")
                              || familyKey == QLatin1String("l5")
                              || familyKey == QLatin1String("u5")
                              || familyKey == QLatin1String("apm32e1")
                              || familyKey == QLatin1String("gd32f4")
                              || familyKey == QLatin1String("gd32f10x")
                              || familyKey == QLatin1String("gd32f1x0")
                              || familyKey == QLatin1String("hc32f460");
    if (hasFaultMask)
        out << QStringLiteral("    __set_FAULTMASK(0);  /* 故障掩码复位态：app 自己控制 */");
    out << QStringLiteral("    __set_CONTROL(0);    /* 用 MSP（boot 里用过 PSP 也能安全切回） */");
    out << QStringLiteral("    __enable_irq();   /* PRIMASK 恢复复位态：app 启动代码不会替 boot 开中断 */");
    out << QStringLiteral("    __set_MSP(sp);");
    // A32：Cortex-M0（F0 等）无 VTOR，core_cm0.h 没有 SCB->VTOR 字段且设备头
    // 不定义 __VTOR_PRESENT——直接写会在真编译期报错。沿用 CMSIS 自身特性宏做
    // 编译门槛（M0+/M3/M4/M7/M23/M33 的设备头定义 __VTOR_PRESENT=1 时照常写）。
    out << QStringLiteral("#if defined(__VTOR_PRESENT) && (__VTOR_PRESENT == 1U)");
    out << QStringLiteral("    SCB->VTOR = app->start;");
    out << QStringLiteral("#else");
    out << QStringLiteral("    /* 本内核无 VTOR：向量表固定在 0x00000000，App 中断向量无法重定向；");
    out << QStringLiteral("     * 需器件级 remap/硬件支持，属 R 类真机专项（生成期已告警）。 */");
    out << QStringLiteral("#endif");
    out << QStringLiteral("    __DSB();");
    out << QStringLiteral("    __ISB();");
    out << QStringLiteral("    ((void (*)(void))(uintptr_t)pc)();");
    out << QString();
    out << QStringLiteral("    boot_fail();   /* 不应到达 */");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

// M68-③：运行期活动镜像表的读/写实现（src/partition_store.c，家族中立）。
// 双槽在参数区：读 = magic+version+CRC 三关 + seq 带符号差取最新；写 = 永远只写
// 「最旧」槽（最新有效槽永不动），写一半断电只伤旧槽，boot 下次复位仍读到旧表。
// 擦/写本体走 mcupack_partition_flash_erase/program 钩子（weak 默认 -1，F1 有驱动）。
QString partitionStoreSource()
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partition_store.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral(" * 运行期活动镜像表（M68-③）：参数区双槽冗余，防「写表写一半断电」变砖。");
    out << QStringLiteral(" * 记录类型与槽布局见 partitions.h；本文件不碰任何器件寄存器——");
    out << QStringLiteral(" * Flash 擦/写走弱符号钩子，家族驱动（F1 见 partition_flash_f1.c）覆盖。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    out << QStringLiteral("/* CRC-32（反射 poly 0xEDB88320）：无表逐位实现——48 字节记录不值得");
    out << QStringLiteral(" * 搬 256 项表进来，boot 启动时 384 次迭代无感。 */");
    out << QStringLiteral("static uint32_t rt_crc32(const uint8_t *data, uint32_t len)");
    out << QStringLiteral("{");
    out << QStringLiteral("    uint32_t crc = 0xFFFFFFFFu;");
    out << QStringLiteral("    for (uint32_t i = 0u; i < len; ++i) {");
    out << QStringLiteral("        crc ^= data[i];");
    out << QStringLiteral("        for (int bit = 0; bit < 8; ++bit)");
    out << QStringLiteral("            crc = (crc & 1u) ? (crc >> 1) ^ 0xEDB88320u : (crc >> 1);");
    out << QStringLiteral("    }");
    out << QStringLiteral("    return crc ^ 0xFFFFFFFFu;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static uint32_t rt_slot_addr(uint32_t slot)");
    out << QStringLiteral("{");
    out << QStringLiteral("    return MCUPACK_RT_BASE + slot * MCUPACK_RT_SLOT_SIZE;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 最新有效槽的下标；全无效（空片/全坏）返回 -1 */");
    out << QStringLiteral("static int rt_best_slot(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    int best = -1;");
    out << QStringLiteral("    uint32_t bestSeq = 0u;");
    out << QStringLiteral("    for (uint32_t i = 0u; i < MCUPACK_RT_SLOT_COUNT; ++i) {");
    out << QStringLiteral("        const mcupack_rt_record_t *r =");
    out << QStringLiteral("            (const mcupack_rt_record_t *)(uintptr_t)rt_slot_addr(i);");
    out << QStringLiteral("        if (r->magic != MCUPACK_RT_MAGIC || r->version != MCUPACK_RT_VERSION)");
    out << QStringLiteral("            continue;   /* 空槽（0xFF）或异版本记录 */");
    out << QStringLiteral("        if (rt_crc32((const uint8_t *)r, MCUPACK_RT_CRC_LEN) != r->crc)");
    out << QStringLiteral("            continue;   /* 写一半断电/位翻转：这个槽不可信 */");
    out << QStringLiteral("        /* 带符号差比较 seq：回绕时（0xFFFFFFFF→0）仍能分出新旧 */");
    out << QStringLiteral("        if (best < 0 || (int32_t)(r->seq - bestSeq) > 0) {");
    out << QStringLiteral("            best = (int)i;");
    out << QStringLiteral("            bestSeq = r->seq;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    return best;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_rt_load(mcupack_rt_record_t *out)");
    out << QStringLiteral("{");
    out << QStringLiteral("    const int best = rt_best_slot();");
    out << QStringLiteral("    if (best < 0)");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    *out = *(const mcupack_rt_record_t *)(uintptr_t)rt_slot_addr((uint32_t)best);");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 统一写路径（M70-⑤）：active 名 + attempts 拼记录、erase→program→读回比对。");
    out << QStringLiteral(" * 全程 PRIMASK 保存/恢复式关中断——boot 调用时本就关着（重复关无害），");
    out << QStringLiteral(" * App 调用时擦写期间不进中断（代码同 bank 取指 stall 由硬件保证，");
    out << QStringLiteral(" * 中断若放进来，handler 取指同样 stall 拉长写时序窗口）。");
    out << QStringLiteral(" * 本文件不 include 器件头（家族无关），PRIMASK 走 Cortex-M 通用内联汇编。 */");
    out << QStringLiteral("static uint32_t rt_primask_get(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    uint32_t v;");
    out << QStringLiteral("    __asm volatile (\"mrs %0, primask\" : \"=r\"(v));");
    out << QStringLiteral("    return v;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_irq_off(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    __asm volatile (\"cpsid i\" ::: \"memory\");");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_irq_on(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    __asm volatile (\"cpsie i\" ::: \"memory\");");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static int rt_write(const char *active_name, uint32_t attempts)");
    out << QStringLiteral("{");
    out << QStringLiteral("    const int best = rt_best_slot();");
    out << QStringLiteral("    /* 目标槽 = 最新有效槽的另一块（都无效 → 槽 0）。最新槽永不动：");
    out << QStringLiteral("     * 写一半断电只伤旧槽，boot 下次复位仍读得到旧表。 */");
    out << QStringLiteral("    const uint32_t target = (best >= 0) ? ((uint32_t)best ^ 1u) : 0u;");
    out << QStringLiteral("    const uint32_t seq = (best >= 0)");
    out << QStringLiteral("        ? ((const mcupack_rt_record_t *)(uintptr_t)rt_slot_addr((uint32_t)best))->seq + 1u");
    out << QStringLiteral("        : 1u;");
    out << QString();
    out << QStringLiteral("    mcupack_rt_record_t rec;");
    out << QStringLiteral("    rec.magic = MCUPACK_RT_MAGIC;");
    out << QStringLiteral("    rec.version = MCUPACK_RT_VERSION;");
    out << QStringLiteral("    rec.seq = seq;");
    out << QStringLiteral("    /* 名字 24 字节：最多 23 字符 + NUL（分区名 ≤16，绰绰有余） */");
    out << QStringLiteral("    uint32_t i = 0u;");
    out << QStringLiteral("    for (; i < 23u && active_name[i] != '\\0'; ++i)");
    out << QStringLiteral("        rec.active[i] = active_name[i];");
    out << QStringLiteral("    for (; i < 24u; ++i)");
    out << QStringLiteral("        rec.active[i] = '\\0';");
    out << QStringLiteral("    rec.attempts = attempts;");
    out << QStringLiteral("    rec.crc = rt_crc32((const uint8_t *)&rec, MCUPACK_RT_CRC_LEN);");
    out << QString();
    out << QStringLiteral("    const uint32_t pm = rt_primask_get();");
    out << QStringLiteral("    rt_irq_off();");
    out << QStringLiteral("    const uint32_t addr = rt_slot_addr(target);");
    out << QStringLiteral("    int rc = mcupack_partition_flash_erase(addr, MCUPACK_RT_SLOT_SIZE);");
    out << QStringLiteral("    if (rc == 0)");
    out << QStringLiteral("        rc = mcupack_partition_flash_program(addr, (const uint8_t *)&rec,");
    out << QStringLiteral("                                             (uint32_t)sizeof(rec));");
    out << QStringLiteral("    if (rc == 0) {");
    out << QStringLiteral("        /* 读回比对：写歪在本次就报出来，不留「下次复位才发现」的哑弹 */");
    out << QStringLiteral("        const uint8_t *w = (const uint8_t *)&rec;");
    out << QStringLiteral("        const uint8_t *r = (const uint8_t *)(uintptr_t)addr;");
    out << QStringLiteral("        for (uint32_t j = 0u; j < sizeof(rec); ++j) {");
    out << QStringLiteral("            if (w[j] != r[j]) {");
    out << QStringLiteral("                rc = -1;");
    out << QStringLiteral("                break;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if (pm == 0u)");
    out << QStringLiteral("        rt_irq_on();   /* 原本开着才恢复；boot 上下文保持关 */");
    out << QStringLiteral("    return rc;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_rt_save(const char *active_name)");
    out << QStringLiteral("{");
    out << QStringLiteral("    return rt_write(active_name, 0u);   /* 切换即确认：新槽从零计数 */");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_rt_bump_attempts(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    mcupack_rt_record_t rt;");
    out << QStringLiteral("    if (mcupack_rt_load(&rt) != 0)");
    out << QStringLiteral("        return -1;   /* 无表：boot 走编译期兜底，不必计数 */");
    out << QStringLiteral("    return rt_write(rt.active, rt.attempts + 1u);");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_rt_attempts_ge_limit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    mcupack_rt_record_t rt;");
    out << QStringLiteral("    if (mcupack_rt_load(&rt) != 0)");
    out << QStringLiteral("        return 0;   /* 无表：无从判死（编译期兜底） */");
    out << QStringLiteral("    return rt.attempts >= MCUPACK_RT_MAX_ATTEMPTS ? 1 : 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_rt_confirm(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("#ifdef MCUPACK_SLOT_NAME");
    out << QStringLiteral("    mcupack_rt_record_t rt;");
    out << QStringLiteral("    if (mcupack_rt_load(&rt) != 0)");
    out << QStringLiteral("        return -1;   /* 无表：无从确认（boot 每次都走编译期兜底，无回滚态） */");
    out << QStringLiteral("    if (rt.attempts == 0u)");
    out << QStringLiteral("        return 0;    /* 已确认：幂等不写，零 Flash 磨损 */");
    out << QStringLiteral("    return rt_write(rt.active, 0u);   /* 只清计数，不换 active */");
    out << QStringLiteral("#else");
    out << QStringLiteral("    return -1;   /* boot/无名镜像调 confirm 无意义 */");
    out << QStringLiteral("#endif");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_rt_switch_to(const char *app_name)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 名字必须命中分区表里的 APP 分区：写进一个不存在的名字，");
    out << QStringLiteral("     * boot 名字不命中会静默回落第一个 App——切换意图悄悄丢失。 */");
    out << QStringLiteral("    int hit = 0;");
    out << QStringLiteral("    for (uint32_t i = 0u; i < mcupack_partition_table.count; ++i) {");
    out << QStringLiteral("        const mcupack_partition_t *p = &mcupack_partition_table.entries[i];");
    out << QStringLiteral("        if (p->kind != MCUPACK_PARTITION_KIND_APP)");
    out << QStringLiteral("            continue;");
    out << QStringLiteral("        uint32_t j = 0u;");
    out << QStringLiteral("        while (p->name[j] != '\\0' && app_name[j] == p->name[j])");
    out << QStringLiteral("            ++j;");
    out << QStringLiteral("        if (p->name[j] == '\\0' && app_name[j] == '\\0') {");
    out << QStringLiteral("            hit = 1;");
    out << QStringLiteral("            break;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if (!hit)");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    return rt_write(app_name, 0u);");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 弱钩子：没有家族驱动时 save 不可用（返回 -1），load 纯读不受影响 */");
    out << QStringLiteral("__attribute__((weak)) int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)");
    out << QStringLiteral("{");
    out << QStringLiteral("    (void)addr;");
    out << QStringLiteral("    (void)size;");
    out << QStringLiteral("    return -1;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("__attribute__((weak)) int mcupack_partition_flash_program(uint32_t addr,");
    out << QStringLiteral("                                                          const uint8_t *data, uint32_t len)");
    out << QStringLiteral("{");
    out << QStringLiteral("    (void)addr;");
    out << QStringLiteral("    (void)data;");
    out << QStringLiteral("    (void)len;");
    out << QStringLiteral("    return -1;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}


} // namespace McuPack::App::ProjectRenderer
