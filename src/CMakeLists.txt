# ------------------------------------------------------------------------------
# Qt Creator 20.0.2 外部插件构建（用 IDE 自带的 SDK，见 §3.1）
#   必需：CMAKE_PREFIX_PATH 同时包含 IDE 与 Qt 6.11.x msvc2022_64
#   公共设定（C++20 / AUTOMOC / QtCreator）在顶层 CMakeLists.txt
# ------------------------------------------------------------------------------

# ------------------------------------------------------------------------------
# §5.1 分层：domain（纯逻辑，无 IDE 依赖）/ infra（IO 与外部格式）/ app（编排）
# 插件入口只做“注册与转发”，不放业务规则（§5.5 禁上帝类）。
# ------------------------------------------------------------------------------
add_library(mcupack_domain STATIC
  domain/devicedescriptor.h
  domain/devicedescriptor.cpp
  domain/pdsc_reader.h
  domain/pdsc_reader.cpp
  domain/svd_interrupts.h
  domain/svd_interrupts.cpp
  domain/header_irqs.h
  domain/header_irqs.cpp
  domain/ld_script_builder.h
  domain/ld_script_builder.cpp
  # 阶段五 T5.1：AC6/armlink 方言（scatter 链接脚本 + armasm 符号 + 工具链文件渲染）
  domain/scatter_script_builder.h
  domain/scatter_script_builder.cpp
  domain/arm_toolchain_file.h
  domain/arm_toolchain_file.cpp
  # 阶段五 T5.2：IAR/ILINK 方言（icf 链接配置 + 工具链渲染）
  domain/icf_script_builder.h
  domain/icf_script_builder.cpp
  domain/partitions.h
  domain/partitions.cpp
  # Trae 需求⑦：单 App → Boot+双 App 结构升级的纯规则（分类/校验/迁移计划）
  domain/partition_upgrade.h
  domain/partition_upgrade.cpp
  # v2.56 M70-③：运行期表记录拼装/解码与槽选择（OTA 第一期纯函数）
  domain/rt_table.h
  domain/rt_table.cpp
  # A8：断点自动武装的纯决策规则（header-only，真值表可离线单测）
  domain/breakpoint_arm.h
  domain/i18n_util.h
  # D18：vendor 文件拷贝的编码解析（UTF-8 → GB18030 → 兜底，header-only）
  domain/vendor_text_codec.h
  # D22：SVD 数值解码（二进制 0b/# 与 k/m 缩放，header-only 可直测）
  domain/numeric_decode.h
  # M28：统一错误码与诊断 ID（MCU-E0xx 唯一数据源，header-only 可直测）
  domain/error_codes.h
  # 能力增强阶段二 T2.1/T2.2：ITM/SWO 与 RTT 解码纯函数（不碰 IO/IDE）
  domain/itm_swo_decode.h
  domain/itm_swo_decode.cpp
  domain/rtt_decode.h
  domain/rtt_decode.cpp
  # D1 调试深度延伸：FreeRTOS 线程列表解码纯函数（TCB/ListItem_t 镜像，不碰 IO/IDE）
  domain/rtos_thread_decode.h
  domain/rtos_thread_decode.cpp
  # D1 调试深度延伸：Live Watch 变量值解码 + 两帧差分纯函数（不碰 IO/IDE）
  domain/livewatch_decode.h
  domain/livewatch_decode.cpp
  # FreeRTOS 集成阶段二：组件计划纯函数（内核/heap/时钟堆→源码清单+配置宏表，不碰 IO/生成器）
  domain/freertos_component.h
  domain/freertos_component.cpp
  # LVGL 集成：版本兼容层 + 组件计划（版本表→API 能力档+源目录+桩驱动代码，预留 9.x 扩展）
  domain/lvgl_component.h
  domain/lvgl_component.cpp
  domain/toolchain_profile.h
  domain/toolchain_profile.cpp
  # 阶段四 T4.1：编译器方言策略（Gcc 零回归复用 cflags；IAR cpu/fpu 映射）
  domain/compiler_dialect.h
  domain/compiler_dialect.cpp
  # 阶段四 T4.5：引脚冲突检测纯函数（引脚描述数据 + 冲突判定，图形配置地基）
  domain/pin_conflict.h
  domain/pin_conflict.cpp
  # 阶段四 T4.6：时钟树计算纯函数（HSE→PLL→SYSCLK→AHB/APB + 合法性校验）
  domain/clock_tree.h
  domain/clock_tree.cpp
  # M58：内核/系列档案（时钟树、GPIO、printf 串口方案从生成器搬进档案）
  domain/core_profile.h
  domain/core_profile.cpp
  # 档案覆盖度诊断（能力增强规划阶段一 T1.1）：纯函数，不碰 IO/IDE
  domain/profile_coverage.h
  domain/profile_coverage.cpp
  domain/cm3_f1_profile.h
  domain/cm3_f1_profile.cpp
  domain/cm3_f1_clock.cpp
  domain/cm3_f1_uart.cpp
  domain/cm3_f1_pins.h
  domain/cm3_f2_profile.h
  domain/cm3_f2_profile.cpp
  domain/cm3_f2_clock.cpp
  domain/cm3_f2_uart.cpp
  domain/cm3_gd32f1x0_profile.h
  domain/cm3_gd32f1x0_profile.cpp
  domain/cm3_gd32f1x0_clock.cpp
  domain/cm3_gd32f1x0_uart.cpp
  # v2.188：GD32F10x（M3 / 108M / 旧 GD API 固件库）与 GD32F30x（M4F / 120M /
  # PMU 高驱动），官方 DFP 2.0.3 / 2.2.1 实盘
  domain/cm3_gd32f10x_profile.h
  domain/cm3_gd32f10x_profile.cpp
  domain/cm3_gd32f10x_clock.cpp
  domain/cm3_gd32f10x_uart.cpp
  domain/cm4_gd32f30x_profile.h
  domain/cm4_gd32f30x_profile.cpp
  domain/cm4_gd32f30x_clock.cpp
  domain/cm4_gd32f30x_uart.cpp
  # v2.190：MM32F103x8xB（M3 / 96M / MindMotion DFP 1.4.8 只带 CMSIS 头，REG-only，
  # GPIO 同 ST F103 而 PLL 走 PLLDN/PLLDM、UART 为 MM32 自有 TDR/CSR/BRR/FRA）
  domain/cm3_mm32f103_profile.h
  domain/cm3_mm32f103_profile.cpp
  domain/cm3_mm32f103_clock.cpp
  domain/cm3_mm32f103_uart.cpp
    domain/cm3_hk32f103a_profile.h
    domain/cm3_hk32f103a_profile.cpp
    domain/cm3_hk32f103a_clock.cpp
    domain/cm3_hk32f103a_uart.cpp
  # v2.192：CH32F103（M3 / 72M / 沁恒 WDFP 1.0.2：RCC CTLR/CFGR0/APB2PCENR，
  # GPIO CFGLR/CFGHR/OUTDR，USART STATR/DATAR/CTLR1，SPL API 与 ST 同形）
  domain/cm3_ch32f103_profile.h
  domain/cm3_ch32f103_profile.cpp
  domain/cm3_ch32f103_clock.cpp
  domain/cm3_ch32f103_uart.cpp
  # v2.193：CH32F203（M3 / 144M / 沁恒 WDFP 1.0.3：同 CH32 方言，仅 F203 子系列）
  domain/cm3_ch32f203_profile.h
  domain/cm3_ch32f203_profile.cpp
  domain/cm3_ch32f203_clock.cpp
  domain/cm3_ch32f203_uart.cpp
  # v2.189：AT32F403（M4F / 200M / AT32 自有库 crm_*+gpio_init+usart_init 四参，
  # cfglr/cfghr 每脚4位=(mode&0x08)|(out&0x04)|(drive&0x03)，小写位域 odt/sts_bit）
  domain/cm4_at32f403_profile.h
  domain/cm4_at32f403_profile.cpp
  domain/cm4_at32f403_clock.cpp
  domain/cm4_at32f403_uart.cpp
  # v2.185：APM32E103（M3 / 72M / F103 克隆改名：RCM/CFGLOW/CFGHIG/ODATA，
  # USART CTRL1/STS/DATA/BR 位段式）——Geehy DFP 实盘映射
  domain/cm3_apm32e1_profile.h
  domain/cm3_apm32e1_profile.cpp
  domain/cm3_apm32f1_profile.h
  domain/cm3_apm32f1_profile.cpp
  # v2.187：AIR32F103（ST F1 同构，72 MHz 官方档，pdsc 216M 标称不采信）
  domain/cm3_air32f103_profile.h
  domain/cm3_air32f103_profile.cpp
  domain/cm3_air32f103_clock.cpp
  domain/cm3_air32f103_uart.cpp
  domain/cm3_air32f103_pins.h
  # v2.172：SWM181（M0 / 48M 内部 HRC / GPIO DATA / UART0 单 DATA 寄存器）
  domain/cm0_swm181_profile.h
  domain/cm0_swm181_profile.cpp
  domain/cm0_swm181_clock.cpp
  domain/cm0_swm181_uart.cpp
  domain/cm0_swm190_profile.h
  domain/cm0_swm190_profile.cpp
  domain/cm0_swm190_clock.cpp
  domain/cm0_swm190_uart.cpp
  domain/cm0_swm201_profile.h
  domain/cm0_swm201_profile.cpp
  domain/cm0_swm201_clock.cpp
  domain/cm0_swm201_uart.cpp
  domain/cm0_swm211_profile.h
  domain/cm0_swm211_profile.cpp
  domain/cm0_swm211_clock.cpp
  domain/cm0_swm211_uart.cpp
  domain/cm0_swm260_profile.h
  domain/cm0_swm260_profile.cpp
  domain/cm0_swm260_clock.cpp
  domain/cm0_swm260_uart.cpp
  domain/cm4_swm320_profile.h
  domain/cm4_swm320_profile.cpp
  domain/cm4_swm320_clock.cpp
  domain/cm4_swm320_uart.cpp
  domain/cm33_swm341_profile.h
  domain/cm33_swm341_profile.cpp
  domain/cm33_swm341_clock.cpp
  domain/cm33_swm341_uart.cpp
  domain/cm0_air001_profile.h
  domain/cm0_air001_profile.cpp
  domain/cm0_air001_clock.cpp
  domain/cm0_air001_uart.cpp
  domain/cm0_py32f030_profile.h
  domain/cm0_py32f030_profile.cpp
  domain/cm0_py32f030_clock.cpp
  domain/cm0_py32f030_uart.cpp
  domain/cm0_py32f003_profile.h
  domain/cm0_py32f003_profile.cpp
  domain/cm0_py32f003_clock.cpp
  domain/cm0_py32f003_uart.cpp
  domain/cm0_py32f040_profile.h
  domain/cm0_py32f040_profile.cpp
  domain/cm0_py32f040_clock.cpp
  domain/cm0_py32f040_uart.cpp
  domain/cm0_cw32f030_profile.h
  domain/cm0_cw32f030_profile.cpp
  domain/cm0_cw32f030_clock.cpp
  domain/cm0_cw32f030_uart.cpp
  domain/cm4_n32g430_profile.h
  domain/cm4_n32g430_profile.cpp
  domain/cm4_n32g430_clock.cpp
  domain/cm4_n32g430_uart.cpp
  domain/cm0_f0_profile.h
  domain/cm0_f0_profile.cpp
  domain/cm0_f0_clock.cpp
  domain/cm0_f0_uart.cpp
  domain/cm0_g0_profile.h
  domain/cm0_g0_profile.cpp
  domain/cm0_g0_clock.cpp
  domain/cm0_g0_uart.cpp
  domain/cm0_c0_profile.h
  domain/cm0_c0_profile.cpp
  domain/cm0_c0_clock.cpp
  domain/cm0_c0_uart.cpp
  domain/cm0_l0_profile.h
  domain/cm0_l0_profile.cpp
  domain/cm0_l0_clock.cpp
  domain/cm0_l0_uart.cpp
  domain/cm23_gd32e23_profile.h
  domain/cm23_gd32e23_profile.cpp
  domain/cm23_gd32e23_clock.cpp
  domain/cm23_gd32e23_uart.cpp
  domain/cm33_l5_profile.h
  domain/cm33_l5_profile.cpp
  domain/cm33_l5_clock.cpp
  domain/cm33_l5_uart.cpp
  domain/cm33_u5_profile.h
  domain/cm33_u5_profile.cpp
  domain/cm33_u5_clock.cpp
  domain/cm33_u5_uart.cpp
  domain/cm33_h5_profile.h
  domain/cm33_h5_profile.cpp
  domain/cm33_h5_clock.cpp
  domain/cm33_h5_uart.cpp
  domain/cm7_f7_profile.h
  domain/cm7_f7_profile.cpp
  domain/cm7_f7_clock.cpp
  domain/cm7_f7_uart.cpp
  domain/cm7_h7_profile.h
  domain/cm7_h7_profile.cpp
  domain/cm7_h7_clock.cpp
  domain/cm7_h7_uart.cpp
  domain/cm4_f4_profile.h
  domain/cm4_f4_profile.cpp
  domain/cm4_f4_clock.cpp
  domain/cm4_f4_uart.cpp
  domain/cm4_f4_pins.h
  domain/cm4_gd32f4_profile.h
  domain/cm4_gd32f4_profile.cpp
  domain/cm4_gd32f4_clock.cpp
  domain/cm4_gd32f4_uart.cpp
  domain/cm4_hc32f460_profile.h
  domain/cm4_hc32f460_profile.cpp
  domain/cm4_hc32f460_clock.cpp
  domain/cm4_hc32f460_uart.cpp
)
target_include_directories(mcupack_domain PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/domain)
target_link_libraries(mcupack_domain PUBLIC Qt6::Core)

# Qt6::CorePrivate 只提供私有头（QZipReader / QZipWriter，Qt 6.11 放在 QtCore 里）
# infra/pack：定位、解压、读 pack 条目（M59 裁定：PackLocator/PackArchive 都归这里）
add_library(mcupack_infra STATIC
  infra/pack/pack_archive.h
  infra/pack/pack_archive.cpp
  infra/pack/pack_locator.h
  infra/pack/pack_locator.cpp
  # v2.51 M69-①：pidx 索引解析与本地缓存（§6.8.7）
  infra/pack/pack_index.h
  infra/pack/pack_index.cpp
  # v2.51 M69-①：Qt 原生下载器（https-only / 大小上限 / 超时重试）
  infra/net/pack_downloader.h
  infra/net/pack_downloader.cpp
  # v2.52 M69-②：aria2 引擎（RPC→CLI，调用规范 §6.8.6）
  infra/net/aria2_downloader.h
  infra/net/aria2_downloader.cpp
  # v2.53 M69-②尾款：引擎选择唯一入口（纯函数）
  infra/net/download_engine.h
  infra/net/download_engine.cpp
  infra/toolchain_probe.h
  infra/toolchain_probe.cpp
  infra/debugserver/debug_server_supervisor.h
  infra/debugserver/debug_server_supervisor.cpp
  # M35：探针枚举（只回答"有哪些探针"，用哪个由 D30 决定）
  infra/probe/probe_detector.h
  infra/probe/probe_detector.cpp
  infra/probe/probe_selector.h
  infra/probe/probe_selector.cpp
  # v2.31：写盘归 infra（原先藏在生成器的匿名 namespace 里）
  infra/fs/file_writer.h
  infra/fs/file_writer.cpp
  # v2.64 M45 串口终端：ISerialLink 抽象（测试注入 FakeLink）+ QSerialPort 包装（§6.6.10）
  infra/serial/serial_link.h
  infra/serial/serial_link.cpp
  # 能力增强阶段三：RTT 链路适配（探针内存访问注入，与 QSerialPortLink 并列）
  infra/serial/rtt_link.h
  infra/serial/rtt_link.cpp
  # M8：一键诊断包（zip I/O 归 infra，与 pack_archive 同层复用 QtCore 私有头）
  infra/diagnostic_bundle.h
  infra/diagnostic_bundle.cpp
)
target_include_directories(mcupack_infra PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/infra)
target_include_directories(mcupack_infra PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})   # mcupacktr.h（C1：infra 用户可见文案走 Tr::tr）
target_link_libraries(mcupack_infra PUBLIC mcupack_domain Qt6::Core Qt6::Network Qt6::SerialPort)   # SerialPort：v2.64 M45 串口终端

# app 层：编排（生成器 / 模板目录 / 订购别名 / 设置与包索引），不认识具体型号，也不碰 UI
add_library(mcupack_app STATIC
  app/template_catalog.h
  app/template_catalog.cpp
  app/template_catalog_f103_clones.h
  app/template_catalog_f103_clones.cpp
  # v2.188：GD32F10x/F30x 家族特征（主 TU 800 行护栏）
  app/template_catalog_gd_legacy.h
  app/template_catalog_gd_legacy.cpp
  # v2.189：AT32F403 家族特征拆 TU（主文件 800 行护栏）
  app/template_catalog_at32.h
  app/template_catalog_at32.cpp
  app/template_catalog_mm32.h
  app/template_catalog_mm32.cpp
    app/template_catalog_hk32.h
    app/template_catalog_hk32.cpp
    app/template_catalog_ch32.h
    app/template_catalog_ch32.cpp
    app/template_catalog_py32.cpp
  app/template_catalog_peripherals.cpp   # v2.111：275 行外设目录拆独立 TU（原 cpp 降到 565 行出基线）
  app/device_resolver.h
  app/device_resolver.cpp
  app/project_generator.h
  app/project_generator_internal.h   # v2.112：RenderCtx + 21 分相声明，主/assets/plan 三 TU 共享
  app/project_generator.cpp
  app/project_generator_assets.cpp
  app/project_generator_freertos.cpp
  app/project_generator_components.cpp
  app/project_generator_assets_toolchain.cpp
  app/project_generator_plan.cpp
  app/project_generator_partitions_plan.cpp
  app/project_generator_patch_v2196.cpp
  # v2.31：生成器拆分 —— 渲染（纯文本，可断言）与编排分开
  # v2.107 M2：渲染再按产物拆文件（骨架/main 家族/分区/构建系统）
  app/project_renderer.h
  app/project_renderer.cpp
  app/project_renderer_ac6.cpp
  app/project_renderer_iar.cpp
  app/project_renderer_uart.cpp
  app/project_renderer_mains.cpp
  app/project_renderer_mains_util.h
  # v2.186：SPL main 按家族 API 风格三分支
  app/project_renderer_spl.cpp
  app/project_renderer_spl_v2196.cpp
  app/project_renderer_partitions.cpp
  app/project_renderer_partitions_deinit.cpp
  app/project_renderer_partitions_flash.cpp
  app/project_renderer_partitions_flash_py32.cpp
  app/project_renderer_partitions_flash_sector.cpp
  app/project_renderer_partitions_flash_swm.cpp
  app/project_renderer_partitions_flash_m33.cpp
  app/project_renderer_partitions_flash_h7.cpp
  app/project_renderer_partitions_flash_hc32.cpp
  app/project_renderer_partitions_geometry.cpp
  app/project_renderer_cmake.cpp
  app/settings_scratch.h
  app/settings_scratch.cpp
  app/settings_store.h
  app/settings_store.cpp
  app/settings_groups.cpp
  app/settings_options.h
  app/settings_groups.h
  app/environment_check.h
  app/environment_check.cpp
  app/environment_check_task.h
  app/environment_check_task.cpp
  app/pack_scan_task.h
  app/pack_scan_task.cpp
  # v2.51 M69-①：商店安装任务（下载→校验→落库）
  app/pack_store_task.h
  app/pack_store_task.cpp
  # v2.185：PackDownloader::Options 组装收口（此前三处 UI 各自手拼 offline/proxy）
  app/net_download_options.h
  app/net_download_options.cpp
  app/installed_packs.h
  app/installed_packs.cpp
  # v2.52 M69-②：工具链下载中心清单与判定（§6.8.4）
  app/tool_catalog.h
  app/tool_catalog.cpp
  app/probe_scan_task.h
  app/probe_scan_task.cpp
  app/pack_parse_task.h
  app/pack_parse_task.cpp
  # v2.39 P2：按芯片系列聚合（worker 壳 + 用例）
  app/chip_catalog_task.h
  app/chip_catalog_task.cpp
  app/generation_defaults.h
  app/generation_defaults.cpp
  app/thread_stop.h
  app/thread_stop.cpp
  # v2.134（审核 M1）：再生成规划 worker 壳（读事实 + 算计划离开 UI 线程）
  app/regenerate_plan_task.h
  app/regenerate_plan_task.cpp
  app/toolchain_probe_task.h
  app/toolchain_probe_task.cpp
  app/mcu_project_file.h
  app/mcu_project_file.cpp
  # v2.127（M4-3）：板级预设纯数据表（UI P3 下拉 + CLI --board 共用）
  app/board_presets.h
  app/board_presets.cpp
  # v2.124（M4-1）：工程元数据 → GenerationRequest 回填（再生成地基）
  app/project_document.h
  app/project_document.cpp
  # P1 外设寄存器视图：pack 内 SVD 抽到工程缓存（QtC Peripherals 树的原料）
  app/svd_cache.h
  app/svd_cache.cpp
  # 浮动外设面板：SVD 只读解析（外设 → 寄存器，含 derivedFrom，与 QtC 同口径）
  app/svd_parser.h
  app/svd_parser.cpp
  # 产物路径的唯一来源（v2.29：不再硬拼 buildDir/projectName）
  app/executable_locator.h
  app/executable_locator.cpp
  # §5.2 用例层（v2.30）：一个用例一个文件，UI/线程类只做壳
  app/use_cases/create_project.h
  app/use_cases/create_project.cpp
  # v2.36：向导工厂的 generateFiles 必须无副作用 —— 渲染进内存，写盘交给 Qt Creator
  app/use_cases/render_project.h
  app/use_cases/render_project.cpp
  # v2.125（M4-1）：工程再生成三段式（读事实 / 算计划 / 事务落盘）+ diff 纯函数
  app/project_diff.h
  app/project_diff.cpp
  app/use_cases/regenerate_project.h
  app/use_cases/regenerate_project.cpp
  app/use_cases/scan_devices.h
  app/use_cases/scan_devices.cpp
  # v2.51 M69-①：pack 安装用例（校验链 + 解压落库 + 登记）
  app/use_cases/install_pack.h
  app/use_cases/install_pack.cpp
  # v2.54 M70-①：已装 pack 更新提示（本地 installed.json × 缓存索引 对账，不碰网络）
  app/use_cases/check_pack_updates.h
  app/use_cases/check_pack_updates.cpp
  # v2.56 M70-③：OTA 槽判定（分区表解析 + 运行期表仲裁）
  app/use_cases/ota_slots.h
  app/use_cases/ota_slots.cpp
  # v2.61 M70-⑤ 收尾：已有工程「调整分区」（读现状 + 只重写生成物，用户代码零接触）
  app/use_cases/adjust_partitions.h
  app/use_cases/adjust_partitions.cpp
  # Trae 需求⑦：结构升级编排（读现状 → 纯函数校验 → Write/Move/Delete 事务落盘）
  app/use_cases/upgrade_project_structure.h
  app/use_cases/upgrade_project_structure.cpp
  # Trae 需求⑦：从现有单 App 工程最小变换出三份生成物（复用多 target 渲染器）
  app/use_cases/build_upgrade_artifacts.h
  app/use_cases/build_upgrade_artifacts.cpp
  # Trae 需求⑦ 第 4 项：mcu_project.json 可选 layout 段的纯函数读写/比对（不升顶层 schema）
  app/project_layout_record.h
  app/project_layout_record.cpp
  # v2.39 P2：包 → 芯片系列 的聚合与过滤（纯函数，可单测）
  app/use_cases/chip_catalog.h
  app/use_cases/chip_catalog.cpp
  app/use_cases/run_selfcheck.h
  app/use_cases/run_selfcheck.cpp
  # v2.34：解析结果的「给人看的几行」从插件入口搬出来（纯函数，可逐字断言）
  app/pack_report.h
  app/pack_report.cpp
)
target_include_directories(mcupack_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/app)
# src/ 根只给 PRIVATE：为了 app 层能用统一的 Tr（mcupacktr.h 只依赖 QCoreApplication），
# 不把它变成对外可见的搜索路径。
target_include_directories(mcupack_app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(mcupack_app PUBLIC mcupack_infra)
# 插件版本号唯一真源 = McuPack.json 的 Version（QtC 元数据同源）；
# generatedBy 落盘元数据从它取（v2.109 D2-M2：此前硬编码 0.1.0 失真）。
# v2.151（箱 4）：mcupack_version.h 的 kPluginVersion 也改为消费本宏
# （手写 2.70.0 双源漂移，IDE 日志/关于页 v2.71~151 全部失真）——
# 三个含消费方的 target 都要注入，缺一处编译期 #error 即红。
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/McuPack.json" _mcupack_meta)
string(REGEX MATCH "\"Version\"[ \t]*:[ \t]*\"([^\"]+)\"" _mcupack_ver "${_mcupack_meta}")
set(MCUPACK_VERSION_DEF MCUPACK_PLUGIN_VERSION="${CMAKE_MATCH_1}")
# v2.197：安装器 IDE/Qt 门禁也从清单派生（CompatVersion 主版本 + 编译 Qt 小版本）。
# v20 包 CompatVersion=20.0.0/Qt 6.11 → 20 + 6.11；切到 v21 清单后自动变 21 + 6.12。
string(REGEX MATCH "\"CompatVersion\"[ \t]*:[ \t]*\"([^\"]+)\"" _mcupack_compat "${_mcupack_meta}")
string(REGEX REPLACE "^([0-9]+)\\..*$" "\\1" _mcupack_ide_major "${CMAKE_MATCH_1}")
string(REGEX MATCH "^([0-9]+\\.[0-9]+)" _mcupack_qt_minor "${QTC_QT_VERSION}")
set(MCUPACK_IDE_GATE_DEF MCUPACK_EXPECT_IDE_MAJOR="${_mcupack_ide_major}" MCUPACK_EXPECT_QT_MINOR="${_mcupack_qt_minor}")
# v2.197 修复：安装器 .rc 的四处版本字段也从 manifest 单一真源派生。
# 此前 .rc 数值字段随升版更新、字符串块 FileVersion/ProductVersion 却漏改
# （v2.196 曾专门修一次，v2.197 又漂移 → 包内 setup.exe 版本资源落后一版）。
# 根治：改成 .rc.in 模板由 configure_file 生成，升版本只改 McuPack.json 一处。
# 注意 CMAKE_MATCH_1 已被上面的 CompatVersion REGEX 覆盖，这里从版本串重取
string(REGEX MATCH "\"Version\"[ \t]*:[ \t]*\"([^\"]+)\"" _mcupack_ver_again "${_mcupack_meta}")
set(MCUPACK_VERSION_DOT "${CMAKE_MATCH_1}")
string(REPLACE "." "," MCUPACK_RC_VERSION_COMMA "${MCUPACK_VERSION_DOT}")
# rc.exe 图标路径用正斜杠绝对路径，避免生成到 build 目录后相对路径失效
file(TO_CMAKE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/tools/mcupack_setup/mcupack.ico" _mcupack_rc_icon)
set(MCUPACK_RC_ICON_PATH "${_mcupack_rc_icon}")
configure_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/tools/mcupack_setup/mcupack_setup.rc.in"
  "${CMAKE_CURRENT_BINARY_DIR}/tools/mcupack_setup/mcupack_setup.rc"
  @ONLY)
target_compile_definitions(mcupack_app PRIVATE ${MCUPACK_VERSION_DEF})

# ui 层：只摆控件 + 校验 + 写回 SettingsStore；不认识 cmake、不写工程文件
add_library(mcupack_ui STATIC
  # v2.166（M41-①）：语义状态色按 IDE 亮/暗主题自适应（QPalette 亮度判别，纯 Qt）
  ui/theme_palette.h
  ui/theme_palette.cpp
  # 阶段四 T4.7：引脚与时钟配置对话框（图形配置的可离线验证切片，T4.5/T4.6 驱动）
  ui/pin_clock_config_dialog.h
  ui/pin_clock_config_dialog.cpp
  # v2.32：设置页拆成「纯 Qt 控件」+「ide 适配器」，ui 层不再 include coreplugin
  ui/settings_page/mcupack_settings_widget.h
  ui/settings_page/mcupack_settings_widget.cpp
  ui/settings_page/settings_tabs.h
  ui/settings_page/settings_tabs.cpp
  # v2.51 M69-①：Pack 商店（在线下载与落库的最小闭环）
  ui/pack_store_dialog.h
  ui/pack_store_dialog.cpp
  # v2.183（§9 P4 收尾）：简易 Pack 管理器——列表/禁用启用/删除/登记簿对账
  ui/pack_manager_dialog.h
  ui/pack_manager_dialog.cpp
  # v2.52 M69-②：工具链下载中心
  ui/tool_center_dialog.h
  ui/tool_center_dialog.cpp
  # v2.54 M70-①：已装 pack 更新提示（仅提示 + 打开商店，不自动更新）
  ui/pack_updates_dialog.h
  ui/pack_updates_dialog.cpp
  # v2.56 M70-③：OTA 第一期（更新备用槽）对话框
  ui/ota_update_dialog.h
  ui/ota_update_dialog.cpp

  ui/debugger_settings_dialog.h
  ui/debugger_settings_dialog.cpp
  # v2.61 M70-⑤ 收尾：已有工程「调整分区」对话框（复用 PartitionPage，结构锁死）
  ui/adjust_partitions_dialog.h
  ui/adjust_partitions_dialog.cpp
  # Trae 需求⑦：单 App → Boot+双 App 独立入口（清单预览 + 二次确认，不复用老对话框）
  ui/upgrade_partitions_dialog.h
  ui/upgrade_partitions_dialog.cpp
  # v2.125（M4-1）：再生成预览对话框（只读 diff + 二次确认）
  ui/regenerate_preview_dialog.h
  ui/regenerate_preview_dialog.cpp
  ui/wizard/project_page.h
  ui/wizard/project_page.cpp
  ui/wizard/pack_device_page.h
  ui/wizard/pack_device_page.cpp
  ui/wizard/template_page.h
  ui/wizard/template_page.cpp
  ui/wizard/partition_bar.h
  ui/wizard/partition_bar.cpp
  ui/wizard/partition_page.h
  ui/wizard/partition_page.cpp
  ui/wizard/toolchain_page.h
  ui/wizard/toolchain_page.cpp
  # v2.185：P4 在线下载 GCC（内置加速镜像 + 系统 tar 解压 + 自动探测回填）
  ui/wizard/gcc_download_dialog.h
  ui/wizard/gcc_download_dialog.cpp
  ui/wizard/debug_page.h
  ui/wizard/debug_page.cpp
  ui/wizard/summary_page.h
  ui/wizard/summary_page.cpp
)
# ide 层：ProjectExplorer 集成（Run 配置）。它必须认识 IDE 的类型，所以不能放 app。
add_library(mcupack_ide STATIC
  ide/mcurunconfiguration.h
  ide/mcurunconfiguration.cpp
  ide/mcurunconfigurationfactory.h
  ide/mcurunconfigurationfactory.cpp
  ide/mcurundebugrecipe.h
  ide/mcurundebugrecipe.cpp
  # A8：pyOCD 运行中新增断点的自动武装适配器（事件驱动替代 gdb 轮询）
  ide/breakpoint_armer.h
  ide/breakpoint_armer.cpp
  # v2.32：向导工厂搬进 ide（BaseFileWizardFactory 是 IDE 类型）
  ide/wizard_factory/wizard_factory_adapter.h
  ide/wizard_factory/wizard_factory_adapter.cpp
  # v2.32：IOptionsPage 的包装（ui 那边只剩纯 QWidget）
  ide/options_page/options_page_adapter.h
  ide/options_page/options_page_adapter.cpp
  # v2.34：菜单与四个动作（含 worker 线程与弹窗）—— 插件入口只组装（§5.4 规则 5）
  ide/menu_actions.h
  ide/menu_actions.cpp
  # 浮动调试工具条：动作借 ActionManager 命令、视图按钮重开误关的调试 dock
  ide/debug_toolbar.h
  ide/debug_toolbar.cpp

  ide/debug_views.h
  ide/debug_views.cpp
  # 浮动外设面板：展开外设挂观察、收起移除，顶部 hex/dec 切换
  # v2.110 M2 拆分：共享 role 常量/工具（registry）、独立寄存器窗口（viewer，Q_OBJECT 在 .h）、
  # 窗口位置记忆日志（window_log）——主文件从 1015 行降到 773 行
  ide/peripherals_registry.h
  ide/peripherals_viewer.h
  ide/peripherals_viewer.cpp
  ide/peripherals_window_log.cpp
  ide/peripherals_panel.h
  ide/peripherals_panel.cpp
  # M62：生成后自动注册 arm-none-eabi 工具链 + MCU Kit 并附加到工程（免手动选 Kit）
  ide/kit_setup/mcu_kit_setup.h
  ide/kit_setup/mcu_kit_setup.cpp
  # v2.39：向导/KitSetup 链路日志落盘到工程目录（mcupack/setup_log.txt），事后可独立取证
  ide/setup_log.h
  ide/setup_log.cpp
  # v2.64 M45 串口 printf 终端：IOutputPane「MCU 串口」输出窗格（§6.6.10）
  ide/serial_pane/serial_pane.h
  ide/serial_pane/serial_pane.cpp
)
target_include_directories(mcupack_ide PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/ide)
# 适配器要组装 ui 的页面类（装配方向：ide → ui，ui 不认识 ide）
target_include_directories(mcupack_ide PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/ui)
# src/ 根只给 PRIVATE：ide/menu_actions 要用统一的 Tr（mcupacktr.h 只依赖 QCoreApplication）
target_include_directories(mcupack_ide PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
# v2.151（箱 4）：kPluginVersion 消费 MCUPACK_PLUGIN_VERSION 宏（版本唯一真源
# = McuPack.json），setup_log/menu_actions 的版本显示随 manifest 走
target_compile_definitions(mcupack_ide PRIVATE ${MCUPACK_VERSION_DEF})
target_link_libraries(mcupack_ide PUBLIC mcupack_app QtCreator::ProjectExplorer QtCreator::Core
                                       QtCreator::CMakeProjectManager QtCreator::Debugger
                                       QtCreator::QtSupport)

target_include_directories(mcupack_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/ui)
# ui 层的 Tr::tr 需要 src 根下的 mcupacktr.h（i18n M-i18n）
target_include_directories(mcupack_ui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
# ui 只链 app + Widgets：不链 QtCreator::Core 是对上一条纪律的强制检查——
# 如果哪天有人在 ui/ 里 include 了 coreplugin 头，这里会直接链接失败，
# 而不是靠人记得"别写"。
target_link_libraries(mcupack_ui PUBLIC mcupack_app Qt6::Widgets)

# QZipReader 在 Qt6 的私有头里（QtCore模块内），且该类是 Q_CORE_EXPORT，可直接用。
# 当前 Qt 安装没有导出 Qt6::CorePrivate 目标，这里从头目录推算私有头路径：
#   <Qt>/include/QtCore/<ver>/  →  #include <QtCore/private/qzipreader_p.h>
get_target_property(_qt6_core_includes Qt6::Core INTERFACE_INCLUDE_DIRECTORIES)
foreach (_inc IN LISTS _qt6_core_includes)
  if (_inc MATCHES "QtCore$")
    set(_qt6_core_inc "${_inc}")
  endif ()
endforeach ()
if (_qt6_core_inc)
  target_include_directories(mcupack_infra PRIVATE "${_qt6_core_inc}/${Qt6_VERSION}")
else ()
  message(FATAL_ERROR "找不到 Qt6Core 头目录，无法使用 QZipReader")
endif ()

# 自检小工具：不必开 IDE，直接跑 pack 解析与断言
add_executable(mcupack_pdsc_probe tools/pdsc_probe/main.cpp)
target_link_libraries(mcupack_pdsc_probe PRIVATE mcupack_infra)

# 自检小工具（M44 / D27）：对多套 gcc 跑同一份 ToolchainProfile，断言能力集合一致
add_executable(mcupack_toolchain_probe tools/toolchain_probe/main.cpp)
target_link_libraries(mcupack_toolchain_probe PRIVATE mcupack_infra)

# 生成器 CLI（M1）：不进 IDE 也能产出工程，用于回归与“手工救砖”
add_executable(mcupack_gen tools/gen_probe/main.cpp)
target_link_libraries(mcupack_gen PRIVATE mcupack_app)

# Pack 索引 CLI（P0-2 第 2 步验收）：不传 --pack 也能列出全部 pack 与器件
add_executable(mcupack_packs tools/packs_probe/main.cpp)
target_link_libraries(mcupack_packs PRIVATE mcupack_app)

# 档案覆盖度诊断 CLI（能力增强规划阶段一 T1.2）：看已装 pack 有多少器件能生成工程
add_executable(mcupack_coverage tools/coverage_probe/main.cpp)
target_link_libraries(mcupack_coverage PRIVATE mcupack_app)

# 方言开关核对 CLI（阶段四 T4.3）：列出各 profile 的编译开关供人工核对；
# 组装逻辑在 domain/compiler_dialect::flagsFor，本工具只做 IO/呈现。
add_executable(mcupack_dialect tools/dialect_probe/main.cpp)
target_link_libraries(mcupack_dialect PRIVATE mcupack_domain)

# 调试链路 CLI（P0-3 第二片 b）：起 GDB server → gdb attach → break main。
# Run 配置的 runnable() 就指这里，所以"F5 能跑"不依赖任何 IDE 内部类。
add_executable(mcupack_debug
  tools/debug_probe/main.cpp
  tools/debug_probe/debug_probe_args.cpp
  tools/debug_probe/debug_probe_fault.cpp
  tools/debug_probe/debug_probe_flashsession.cpp
  tools/debug_probe/debug_probe_internal.h
)
target_link_libraries(mcupack_debug PRIVATE mcupack_infra mcupack_app)
# v2.160（§6.6.19）：mcupack_debug 链 mcupack_app——--target 订购型号归一化复用
# App::DeviceResolver（M38 三级匹配唯一事实源，不复制第二份规则）；
# 依赖方向 tools→app→infra 不变。

# 分发 GUI 安装器（v2.181）：目标机双击即装/卸，替代 dist-install.cmd 批处理。
# 刻意不链 mcupack_infra/app——安装器不碰插件业务库，只依赖 Qt Widgets，
# 部署在分发 zip 根，最小 Qt 依赖（windeployqt）随包携带。
# v2.182：WIN32 = GUI 子系统入口（双击不再弹控制台黑窗）；.rc 带图标与版本信息，
# .qrc 嵌同一份 ico 供 setWindowIcon（任务栏/Alt-Tab 用 exe 图标）
add_executable(mcupack_setup WIN32
    tools/mcupack_setup/main.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/tools/mcupack_setup/mcupack_setup.rc"
    tools/mcupack_setup/setup.qrc)
target_link_libraries(mcupack_setup PRIVATE Qt6::Widgets)
# v2.182：GUI 安装器标题/关于也要真版本（同源 manifest，不手写第四份）
target_compile_definitions(mcupack_setup PRIVATE ${MCUPACK_VERSION_DEF} ${MCUPACK_IDE_GATE_DEF})
if (WIN32)
  target_link_libraries(mcupack_setup PRIVATE version)   # GetFileVersionInfo（IDE/Qt 版本探测）
endif ()

# 注意：外部构建必须写 QtCreator:: 前缀。
# IDE 内部构建时目标名是裸 `Core`，而 QtCreatorAPI.cmake 是先 get_property(TARGET)
# 再剥前缀，所以外部构建写 `Core` 会报 “could not find TARGET Core”。
add_qtc_plugin(McuPack
  SKIP_TRANSLATION
  PLUGIN_DEPENDS QtCreator::Core QtCreator::ProjectExplorer QtCreator::CMakeProjectManager
                 QtCreator::Debugger QtCreator::QtSupport
  SOURCES
    mcupackplugin.cpp
    mcupackplugin.h
    mcupacktr.h
)

# 插件本体链接内部静态库（§5.5：单 dll + 内部静态库，运行期只有 McuPack.dll）
target_link_libraries(McuPack PRIVATE mcupack_ui mcupack_ide)

# ---------------------------------------------------------------- i18n（M-i18n）
# .ts 提交在仓库（src/i18n/mcupack_en.ts，lupdate 手工维护），构建时 lrelease 出
# .qm 并经 qt_add_resources 挂到 /i18n 前缀；运行侧 QTranslator 加载
# :/i18n/mcupack_en.qm（mcupackplugin.cpp initialize）。
find_package(Qt6 REQUIRED COMPONENTS LinguistTools)
set(MCUPACK_I18N_TS ${CMAKE_CURRENT_SOURCE_DIR}/i18n/mcupack_en.ts)
set(MCUPACK_I18N_QM ${CMAKE_CURRENT_BINARY_DIR}/i18n/mcupack_en.qm)
add_custom_command(
  OUTPUT ${MCUPACK_I18N_QM}
  COMMAND Qt6::lrelease -silent ${MCUPACK_I18N_TS} -qm ${MCUPACK_I18N_QM}
  DEPENDS ${MCUPACK_I18N_TS}
  COMMENT "lrelease mcupack_en.ts -> mcupack_en.qm"
  VERBATIM)
add_custom_target(mcupack_i18n ALL DEPENDS ${MCUPACK_I18N_QM})
qt_add_resources(McuPack "mcupack_i18n_res"
  PREFIX "/i18n"
  BASE ${CMAKE_CURRENT_BINARY_DIR}/i18n
  FILES ${MCUPACK_I18N_QM})
add_dependencies(McuPack mcupack_i18n)
# v2.108 M2/A7：断点武装脚本从 C++ 原始串移入资源文件，运行期落盘到工程目录
qt_add_resources(McuPack "mcupack_bp_watch_res"
  PREFIX "/mcupack"
  BASE ${CMAKE_CURRENT_SOURCE_DIR}/resources
  FILES resources/bp_watch.py)
# 插件入口打版本日志要用 mcupack_version.h（src 根）
target_include_directories(McuPack PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
# v2.151（箱 4）：同 mcupack_ide——mcupackplugin.cpp 的版本显示走 manifest 单源
target_compile_definitions(McuPack PRIVATE ${MCUPACK_VERSION_DEF})

# 源码含中文注释：MSVC 必须显式 /utf-8，否则按本地代码页解析会乱码甚至报错
if (MSVC)
  foreach (tgt McuPack mcupack_domain mcupack_infra mcupack_app mcupack_ide mcupack_ui
               mcupack_pdsc_probe mcupack_toolchain_probe mcupack_gen mcupack_packs
               mcupack_coverage mcupack_dialect mcupack_debug mcupack_setup)
    if (TARGET ${tgt})
      target_compile_options(${tgt} PRIVATE /utf-8 /W3 /permissive-)
    endif ()
  endforeach ()
endif ()

# ------------------------------------------------------------------------------
# 产物：<build>/McuPack.dll
# 安装：拷到 <IDE>/lib/qtcreator/plugins/（见 build.ps1 -Install）
# ------------------------------------------------------------------------------
message(STATUS "McuPack: IDE=${IDE_VERSION} COMPAT=${IDE_VERSION_COMPAT} Qt=${QTC_QT_VERSION}")
