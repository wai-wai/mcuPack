// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 生成器拆分的"渲染"半边（v2.31），M58 后只剩**通用骨架**。
//
// `ProjectGenerator` 原来 1001 行里，约 680 行是"给定事实 → 产出某个文件的文本"，
// 真正的编排只有 280 行。两者混在一个文件里的直接后果是：
//   * 想知道"生成一份工程到底按什么顺序做"，得先翻过 100 行的 startup 汇编字符串；
//   * 想给某个文件的内容加断言（比如 preset 里 MCU_USE_NANO 的取值），只能端到端生成一次再看。
// 这里把纯渲染函数拿出来：**不写盘、不抛异常、输入输出全是值**，所以可以直接对着
// 它们写断言，而不用起一次完整生成。
//
// M58：系列特定的硬件知识（F1 时钟树、GPIO CRL/CRH、USART 方案）已搬进 domain 的
// ICoreProfile。本层只组装通用骨架（newlib 桩、main 框架、向量表、CMake/preset），
// 硬件片段问档案要 —— 加一颗 F4 不需要改这里。

#pragma once

#include "project_generator.h"

#include "compiler_dialect.h"   // 阶段四 T4.4：PresetDialectFlags
#include "core_profile.h"
#include "template_catalog.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::App::ProjectRenderer {

// 生成文本一律 CRLF（工程会进 Windows 上的版本控制）
QString crlf();

QString toSlash(QString p);

// 外部字符串（器件名、工程名等）进 C 字符串字面量前的转义（审核问题 10）
QString cStringLiteral(const QString &raw);

// 同上，写进 CMakePresets.json 的值用 JSON 转义
QString jsonEscape(const QString &raw);

// 启动文件：向量表按 IRQn 序对齐设备头（SVD 只是兜底），系统异常 16 项固定。
// Gcc 走自建 copy/zero table + __libc_init_array（逐字节零回归）；
// AC6 走 armlib 的 __main（自动完成 .data/.bss），不引用 GNU 链接脚本的 copy/zero 符号。
QString startupSources(const QVector<QString> &vectors, const QString &device,
                       const QString &coreCpu);
QString startupSourcesAc6(const QVector<QString> &vectors, const QString &device,
                          const QString &coreCpu);
// 阶段五 T5.2：IAR/iccarm 方言——原生 #pragma weak + #pragma location，不用 GCC 的
// weak/alias 属性（实测 iccarm 8.32 不支持）。栈符号 __StackTop 用 DLIB 原生符号。
QString startupSourcesIar(const QVector<QString> &vectors, const QString &device,
                          const QString &coreCpu);

// syscalls.c：Gcc 走 newlib 通用骨架（_write/_sbrk + sys/stat.h，逐字节零回归）；
// AC6 走 armlib retarget（fputc，无 sys/stat.h 依赖）；
// IAR 走 DLIB retarget（__write，无 newlib 栈管理，堆由 --dlib_config 提供）。
QString syscallsSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                       const QString &uartName, QStringList *warnings);
QString syscallsSourceAc6(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                          const QString &uartName, QStringList *warnings);
QString syscallsSourceIar(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                          const QString &uartName, QStringList *warnings);
// 方言 retarget（AC6 fputc / IAR __write）复用档案 writeBody 的通用发送循环，
// lenExpr 为方言入口里存放长度的 int 局部变量名；返回 CRLF 拼接的语句行。
QString uartWriteLoopBody(const Domain::UartCode &code, const QString &lenExpr);
// 阶段五 T5.2：IAR POST_BUILD 的 hex/bin 命令行（单/多 target 共用）。
QStringList iarPostBuildLines(const QString &indent, const QString &targetExpr,
                              const QString &baseExpr);

// 阶段五 T5.1：system_clock.c 的 VTOR 锚点声明按方言适配。
// Gcc：ld 的绝对符号，保持原样；AC6：绑定 scatter 的 ROM 执行区基址符号，
// 因为 armasm 的 DCD 存值再取地址会拿到 Flash 里的存储地址而非向量表基址。
// activeRegion：AC6 scatter 里承载向量表的执行区名（单镜像 ER_IROM1，分区=分区名）。
QString systemClockSourceAc6(const QString &systemClockSrc, const QString &activeRegion);
// 阶段五 T5.2：IAR 的 --require_prototypes 要求每个函数定义前有原型。档案生成的
// system_clock.c 只有定义没有原型，这里在 include 后插入提取出的原型（Gcc/AC6 不改）。
QString systemClockSourceIar(const QString &systemClockSrc);

// main.c：通用框架（printf / 延时 / 循环）+ 档案给出的 GPIO 点灯片段
QString mainSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                   const QString &device, const GenerationRequest &req);

// ---- P0-4 另外三套模板的 main.c（§9）：同一个"点灯 + printf + 时钟降级提示"骨架，
// 初始化部分各用各家库的 API（SPL 结构体 / LL 内联函数 / HAL 句柄）。
// 时钟树与 printf 通道仍是档案出的 system_clock.c / syscalls.c —— 四套模板共享。
// fam：家族特征（M66）——LL 的 GPIO 总线组 / 波特率签名、HAL 的 AF 矩阵按它分派；
// 缺省 F1（SPL 只存在于 F1，SPL 模板无需家族参数）。
QString splMainSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                      const QString &device, const GenerationRequest &req,
                      const FamilyTraits &fam);   // v2.186：按家族 API 风格分支
QString splMainSourceWhxy(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                         const QString &device, const GenerationRequest &req,
                         const FamilyTraits &fam);   // v2.196：CW32 官方库
QString splMainSourceNsing(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                          const QString &device, const GenerationRequest &req,
                          const FamilyTraits &fam);   // v2.196：N32G430 SPL
QString llMainSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                     const QString &device, const GenerationRequest &req,
                     const FamilyTraits &fam = familyTraitsFor(QString()));
QString halMainSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                      const QString &device, const GenerationRequest &req,
                      const FamilyTraits &fam = familyTraitsFor(QString()));

// SPL 的 stm32f10x_conf.h：Keil pack 里的模板 include 全部外设头还带
// RTE_Components.h（pack 专用），这里按裁剪集（RCC/GPIO/USART + 勾选的外设头）
// 重新生成。extraHeaders 是勾选模块的头文件名（stm32f10x_adc.h …）。
QString splConfSource(const QStringList &extraHeaders, const FamilyTraits &fam,
                      quint32 hseHz = 8000000u);   // v2.186：按家族风格出 conf；v2.189 hseHz 供 AT32 的 HEXT_VALUE 宏
QString splClockStem(const FamilyTraits &fam);   // v2.189：rcc/rcm/rcu/crm 按 SPL 风格出时钟词干
QString splUartStem(const FamilyTraits &fam);    // v2.196：usart / uart（CW32 叫 uart）

// HAL 的 stm32f1xx_hal_conf.h：拿 Cube 的 conf 模板只裁模块开关（基础集
// HAL/RCC/GPIO/UART/DMA/CORTEX/FLASH + 勾选外设的模块宏），其余保持模板原文。
QString halConfSource(const QString &confTemplate,
                      const QStringList &extraEnabledMacros = QStringList());

// HAL 的 <fam>_hal_msp.c：空 MspInit 钩子（用户把时钟/GPIO 搬进来的惯例落点）。
// halHeader：家族 HAL 主头（stm32f1xx_hal.h / stm32f4xx_hal.h）。
QString halMspSource(const QString &halHeader);

// 分频表：hal_rcc.c（HAL）与 ll_rcc.c 的 GetSystemClocksFreq（LL）都引用
// AHBPrescTable/APBPrescTable。原版定义在 Cube 的 system_stm32f4xx.c 系文件——那份
// 文件自带 SystemInit，与 src/system_clock.c 重名，所以这里只摘表
//（实盘核对：F1/F4 的两张表值完全一致，共用一份）。deviceHeader 是家族分发头。
QString halPrescTablesSource(const QString &deviceHeader);

// 分区布局头（src/partitions.h）：MCUPACK_REGION_<NAME>_BASE/SIZE 与启动镜像宏，
// 地址与 ld/<工程>.ld 的 MEMORY 区一一对应。M68-② 起还带分区表类型（boot/app
// 共享）。布局为空时调用方不应生成该文件。
// A48：eraseUnit 为该家族内置 Flash 驱动的最小擦除单元（0 = 沿用 F1 编译期
// 1024/2048 自适应宏）；paramGeomSafe=false 时运行期写路径安全拒绝擦写。
// A49：slotSize 为校验得出的槽距（槽所在扇区大小；0 = 取 eraseUnit）。扇区擦系
// 后段扇区更大，槽距按真实扇区而非最小单元。
QString partitionsHeader(const Domain::PartitionLayout &layout,
                         quint32 eraseUnit = 0u, quint32 slotSize = 0u,
                         bool paramGeomSafe = true);

// M68-②：分区表常量定义（src/partitions.c），used + section(".partition_table")，
// 链接脚本 KEEP 收进 ROM；boot 的跳转样板按它找 App 分区。
QString partitionsTableSource(const Domain::PartitionLayout &layout);

// M68-③：运行期活动镜像表读写（src/partition_store.c，家族中立）——CRC32 +
// 参数区双槽冗余（读 seq 最新，写永远只写最旧槽，防「写表断电」变砖）。
// 有 Param 分区才生成；Flash 擦/写走弱符号钩子。
QString partitionStoreSource();

// M68-③：F1 内置 Flash 驱动（src/partition_flash_f1.c，仅 F1 家族生成）——
// 页擦 + 半字编程，强符号覆盖 store 的 weak 钩子。
QString partitionFlashF1Source(const QString &deviceHeader);
// A39/A40：F1 位布局兼容克隆家族的分区 Flash 驱动（src/partition_flash_<variant>.c）。
// variant：air32f103（2KB 页）/ mm32f103（1KB 页）共用 F1 寄存器名；
// ch32f1（CH32F103/F203，128B 页，寄存器 CTLR/STATR/ADDR）；
// apm32f1（APM32F103，2KB 页，控制器宏叫 FMC：FMC->CTRL2/STS/ADDR/KEY）；
// gd32f30x（GD32F303，2KB 页，GD 宏式 FMC_CTL0/FMC_STAT0/FMC_ADDR0/FMC_KEY0）；
// at32f403（AT32F403，2KB 页，小写成员 ctrl/sts/addr/unlock）；
// hk32f103a（HK32F103A，2KB 页，寄存器名与位布局同 F1）；
// n32g430（N32G430，2KB 页，成员 CTRL/STS/ADD/KEY，仅 32 位字编程）；
// A42：gd32f10x（1KB 页，FMC_CTL0/STAT0/ADDR0/KEY0）、
// gd32f1x0/gd32e23（1KB 页，FMC_CTL/STAT/ADDR/KEY）、
// apm32e1（1KB 页，FMC->CTRL2/STS/ADDR/KEY）；
// A43：f0（STM32F0，1KB/2KB 页按 HAL 器件宏分流，FLASH->CR/SR/AR/KEYR 与 F1 同构）。
QString partitionFlashF1CloneSource(const QString &deviceHeader, const QString &variant);
// A43：STM32G0/C0 分区 Flash 驱动（src/partition_flash_g0.c / partition_flash_c0.c）——
// 2KB 页、CR.PNB 页号 + PER/STRT bit16、SR.BSY1 bit16/EOP bit0、64 位双字编程。
QString partitionFlashStm32g0Source(const QString &deviceHeader, const QString &variant);
// A44：扇区擦系分区 Flash 驱动（src/partition_flash_<variant>.c）——
// f2/f4（4×16K+1×64K+余 128K 几何，SNB bit3..7）、f7（4×32K+1×128K+余 256K，
// SNB bit3..6，STRT 后 __DSB()）、gd32f4（FMC 宏式 REG32，bank1 SN 非直映按
// CTL_SECTOR_NUMBER_* 重映射）。SN+SER+STRT bit16 扇区擦、PSIZE 字宽 + PG
// 32 位字编程，key 序列同 ST。
QString partitionFlashSectorSource(const QString &deviceHeader, const QString &variant);
// A45：SWM32 七系列分区 Flash 驱动（src/partition_flash_<variant>.c）——
// fmc 直写（swm201 512B 页 / swm260 2KB 页）、sfc 串行控制器（swm190 4KB 扇区
// + 256B 页写）、iap ROM 入口（swm181/swm211/swm320/swm341，扇区 4K/1K/4K/4K、
// 写块 256B/8B/16B/16B）；IROM1 基址均 0x00000000，按官方 CSL 实盘核值。
QString partitionFlashSwmSource(const QString &deviceHeader, const QString &variant);
// A46：ST L5/U5/H5（Cortex-M33 非安全态）分区 Flash 驱动（src/partition_flash_<variant>.c）——
// NSCR/NSSR/NSKEYR + PER/SER + PNB + BKER/BKSEL + STRT，L5 8B 双字 / U5、H5 16B 四字编程；
// H5 用 NSCCR 清错且 CR 位布局独立，按官方 FlashPrg.c + 实盘器件头核值。
QString partitionFlashM33Source(const QString &deviceHeader, const QString &variant);
// A46：ST H7（Cortex-M7 双 bank）分区 Flash 驱动（src/partition_flash_h7.c）——
// 双 bank 独立 KEYR1/2、CR1/2、SR1/2、CCR1/2；SER + SNB + PSIZE(64bit) + START，
// 128KB 扇区、256-bit（8x32 位字）编程，按官方 FlashPrg.c 核值。
QString partitionFlashH7Source(const QString &deviceHeader);
// A47：HDSC HC32F460 分区 Flash 驱动（src/partition_flash_hc32f460.c）——
// M4_EFM->FAPRT 解锁 + FWMC.PEMOD(0x20 编程/0x40 扇区擦) + BUSHLDCTL，
// 零基 8KB 扇区、32 位字编程，按官方 FLM 反汇编与实盘器件头核值。
QString partitionFlashHc32Source(const QString &deviceHeader);
// A43：STM32L0 分区 Flash 驱动（src/partition_flash_l0.c）——
// 128B 页、PECR.ERASE+PROG + 写页首 0 擦、PEKEYR/PRGKEYR 双解锁、32 位字编程。
QString partitionFlashStm32l0Source(const QString &deviceHeader);
// A41：CW32F030（武汉芯源）独立 Flash 模型驱动（src/partition_flash_cw32f030.c）——
// CW_FLASH 高 16 位写保护 KEY 0x5A5A、CR1.MODE 页擦/页写 + 向页内地址写触发、
// 512B 页、PAGELOCK 页锁、ISR 错误位。
QString partitionFlashCw32Source(const QString &deviceHeader);
// A40/A42：PY32F0xx（Puya）与 AIR001（兆讯恒达，M0+）共用的 F0 风格分区 Flash
// 驱动（无 ADDR/PNB 页号寄存器；src/partition_flash_<variant>.c）——SER + 写 0xFF
// 触发扇区擦（粒度 FLASH_SECTOR_SIZE 头自带宏，PY32 4/8KB、AIR001 4KB）；
// PG + 页缓冲 32 位字编程（FLASH_PAGE_SIZE 128/256B），倒数第二字后置 PGSTRT
// 启动（Puya/AIR001 官方 FlashPrg.c 同款）。
QString partitionFlashPy32Source(const QString &deviceHeader,
                                 const QString &variant = QStringLiteral("py32"));

// M68-②：boot 跳转样板（启动镜像 = Boot 分区时替换常规 main.c）：
// 关中断 → 运行期表指定的 App 优先、回落第一个 App（M68-③）→ 校验初始 SP /
// Reset 向量 → VTOR → 换栈跳转。cpp：C++ 变体注释随语言（M49）。
// D16：familyKey（"f1"/"f4"）决定 boot_deinit 里外设时钟清零寄存器名——F1 只有
// AHBENR，F4 是 AHB1ENR/AHB2ENR/AHB3ENR 三条。默认 f1 保持既有调用兼容。
QString bootMainSource(const QString &deviceHeader, bool cpp = false,
                       const QString &familyKey = QStringLiteral("f1"));

// A36：boot_deinit() 硬件清理序列渲染（独立 TU，守 800 行护栏）；
// familyKey 决定外设时钟门/时钟树/Flash ACR 的真实寄存器名。
QString bootDeinitSource(const QString &deviceHeader, const QString &familyKey);

// A10（2026-11-18）：用户宏 / 头目录直接进入 CMakeLists，必须在这里（唯一可信边界）
// 拦住注入（如 `"); add_custom_command(...); #`）。纯函数，UI / 生成器 / 测试共用。
// 宏：只接受 C 标识符 NAME 或 NAME=VALUE，VALUE 限 [A-Za-z0-9_.+/:-]；其余拒绝。
bool isSafeCMakeDefine(const QString &raw);
// 目录：拒绝换行、引号、美元、分号（可断句或展开的元字符），其余（含中文/空格）放行；
// 渲染时统一走 cmakeQuotedString。
bool isSafeCMakeDir(const QString &raw);
// D3：pack 内 zip 条目名 / 拷贝到生成物的文件名白名单。这些名字会拼进
// CMakeLists 的 add_executable（extraSources）与落盘路径（vendorFiles），
// 必须拒绝路径穿越与可断句元字符。只接受 ASCII [A-Za-z0-9][A-Za-z0-9_.+-]*，
// 长度上限，且不得为 "." / ".."。纯函数，生成器 / 测试共用。
bool isSafeVendorFileName(const QString &raw);
// CMake 引号内字符串转义（反斜杠 / 双引号 / $ / ;），用于 gccDir 与头目录。
QString cmakeQuotedString(const QString &raw, bool escapeDollar = true);

// slotName：分区工程的启动镜像分区名——进 MCUPACK_SLOT_NAME 编译定义，
// main.c 的 tick 打印带槽名（v2.61 ⑥）；非分区工程传空（tick 走 #ifdef 兜底）。
// cpp：C++ 变体（M49）——project() 开 CXX、用户区 glob 加收 .cpp、main 换 .cpp；
// startup/system_clock/syscalls 等生成物保持 .c。
// vendorIncludeDirs：第三方头目录（M51，v2.165）——进 SYSTEM PRIVATE 块（-isystem），
// 厂商头警告不再淹没用户代码；用户目录维持 PRIVATE 块。
QString cmakeListsSource(const QString &projectName, const QStringList &defines,
                         const QStringList &extraSources = {},
                         const QStringList &extraIncludeDirs = {},
                         const QString &slotName = {}, bool cpp = false,
                         const QString &gccDir = {},
                         const QStringList &vendorIncludeDirs = {},
                         Domain::CompilerDialect dialect = Domain::CompilerDialect::Gcc);

// M70-④ / v2.66 泛化：boot+app 单工程多 target（布局含 ≥1 BOOT 且 ≥1 App 时启用）。
// 每 BOOT/App 分区一个可执行目标：boot 链 BOOT 分区（跳转样板 + 运行期表三件套），
// app 各链一次（每分区一份链接脚本，同一份 app 源码）。
// 用户只改 src/boot/ 与 src/app/ 两个源码目录（glob 自动收编）。
// cpp：C++ 变体（M49）——同 cmakeListsSource。

// 多 target 规格：一个可执行目标的全部事实
struct MultiTargetSpec
{
    QString target;        // CMake target 名：boot / boot_a / boot_b / app_a / app_b
    bool isBoot = false;
    QString partitionName; // 分区名原样（ld 的 ACTIVE anchor / activeImage 匹配用）
    QString slotName;      // regionName 归一大写（MCUPACK_SLOT_NAME 编译定义用）
};

// 依据布局生成 target 列表（BOOT/App 分区各自按起始地址排序）：
// 1 boot → boot；2 boot → boot_a/boot_b；1 app → app_a；2 app → app_a/app_b。
// 第一个 app 目标即主应用（输出名 = 工程名，F5 零适配，A1 约定）。
QVector<MultiTargetSpec> multiTargetSpecs(const Domain::PartitionLayout &layout);

// v2.70 L4：构建缓存自愈段（两个 CMakeLists 模板共用，插在 project() 之后）。
QStringList linkerFlagsSelfHealLines();

// RWX 静音段的行清单（自愈段的组成部分，也可单独注入存量 CMakeLists）。
QStringList rwxSilenceLines();

// v2.72 存量迁移：给「McuPack 生成的 CMakeLists」补 RWX 静音段——binutils
// 2.39+ 的 LOAD segment RWX 提示是裸机固件噪音（L4 实测）。已含该段（新模板
// 生成的都含）原样返回空串（changed=false）；锚点优先自愈段末尾
//（unset(_mcupack_ts) 行后），缺自愈段的老生成物退回 project( 行后插入；
// 连锚点都找不到（非 McuPack 生成物/手写 CMakeLists）不动。文本出 CRLF。
QString ensureRwxSilenceInCMake(const QString &cmakeText, bool *changed = nullptr);

QString cmakeListsMultiTargetSource(const QString &projectName, const QStringList &defines,
                                    const QStringList &extraIncludeDirs,
                                    const QStringList &bootExtraSources,
                                    const QStringList &appExtraSources,
                                    const QVector<MultiTargetSpec> &targets, bool cpp = false,
                                    const QString &gccDir = {},
                                    const QStringList &vendorIncludeDirs = {},
                                    Domain::CompilerDialect dialect = Domain::CompilerDialect::Gcc);

// preset 的内核开关（-mcpu/-mfpu/-mfloat-abi/-mthumb）来自档案的 ProcessorProfile，
// 不再写死 cortex-m3（M58 / D27）。
// ldScriptName：单 target 传项目名（preset 挂 ld/<name>.ld）；多 target 传空——
// 三个目标各挂各的 ld，preset 不能把某一份挂到全局链接参数上。
// dialect（阶段四 T4.4）：非 Gcc 时按方言写 C/CXX/link 开关串；Gcc（默认空）
// 时逐字节保持既有 MCU_CPU/MCU_FPU 路径，零回归。
QString presetsSource(const QString &projectName, const GenerationRequest &req,
                      const QString &cpu, const Domain::ProcessorProfile &proc,
                      bool useNano, bool useNosys, const QString &ldScriptName,
                      const Domain::PresetDialectFlags &dialect = {});

// ledDirectRegister：reg 模板为 true —— README 里说明 LED 直写寄存器是设计使然（v2.46-D）。
// cpp：C++ 变体（M49）—— README 的 main 扩展名与用户区添加文件的提示随语言走。
// sizeVariant（v2.126 / M4-4）：CMakePresets 里有没有 release-size preset——只在
// 工具链探测支持 newlib-nano 时为 true，README 与实际 preset 清单保持一致。
QString readmeSource(const QString &projectName, const QString &device, const QString &pack,
                     const QString &templateName, int interruptCount, bool ledDirectRegister,
                     bool cpp = false, bool sizeVariant = false);

} // namespace McuPack::App::ProjectRenderer