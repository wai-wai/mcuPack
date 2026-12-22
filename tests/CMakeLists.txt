cmake_minimum_required(VERSION 3.20)

# §5.4 第 3 条：domain 必须能脱机单测。这里只用 Qt Test + ctest，不引入任何测试框架。
find_package(Qt6 REQUIRED COMPONENTS Test)

add_executable(test_domain
  test_domain.cpp
  test_domain.h
)
target_link_libraries(test_domain PRIVATE mcupack_domain Qt6::Test Qt6::Core)
add_test(NAME domain COMMAND test_domain)

# Trae 需求⑦：结构升级的领域规则（纯函数，不建工程目录、不需要 pack）
add_executable(test_partition_upgrade test_partition_upgrade.cpp)
target_link_libraries(test_partition_upgrade PRIVATE mcupack_domain Qt6::Test Qt6::Core)
add_test(NAME partition_upgrade COMMAND test_partition_upgrade)

# Trae 需求⑦：Write/Move/Delete 落盘事务（QTemporaryDir 内端到端 + 失败回滚）
add_executable(test_file_ops test_file_ops.cpp)
target_link_libraries(test_file_ops PRIVATE mcupack_infra Qt6::Test Qt6::Core)
add_test(NAME file_ops COMMAND test_file_ops)

# Trae 需求⑦：结构升级编排端到端（临时工程目录内，不碰真实工程）
add_executable(test_upgrade_project test_upgrade_project.cpp)
target_link_libraries(test_upgrade_project PRIVATE mcupack_app Qt6::Test Qt6::Core)
add_test(NAME upgrade_project COMMAND test_upgrade_project)

# Trae 需求⑦：真实 UpgradeArtifacts 拼装（最小变换 + 接上编排层跑完整升级）
add_executable(test_build_upgrade_artifacts test_build_upgrade_artifacts.cpp)
target_link_libraries(test_build_upgrade_artifacts PRIVATE mcupack_app Qt6::Test Qt6::Core)
add_test(NAME build_upgrade_artifacts COMMAND test_build_upgrade_artifacts)

# Trae 需求⑦ 第 4 项：mcu_project.json 可选 layout 段的纯函数读写/比对 + schema 前向兼容
add_executable(test_project_layout_record test_project_layout_record.cpp)
target_link_libraries(test_project_layout_record PRIVATE mcupack_app Qt6::Test Qt6::Core)
add_test(NAME project_layout_record COMMAND test_project_layout_record)

# Trae 需求⑦：独立结构升级对话框接线（offscreen 真建控件树 + 清单预览 / 禁用分支）
add_executable(test_upgrade_dialog test_upgrade_dialog.cpp)
target_link_libraries(test_upgrade_dialog PRIVATE mcupack_ui Qt6::Test Qt6::Core Qt6::Widgets)
add_test(NAME upgrade_dialog COMMAND test_upgrade_dialog)

# D7 回归：OTA 对话框 QProcess FailedToStart 归位（offscreen 真建控件树 + 伪工具触发）
add_executable(test_ota_dialog test_ota_dialog.cpp)
target_link_libraries(test_ota_dialog PRIVATE mcupack_ui Qt6::Test Qt6::Core Qt6::Widgets)
add_test(NAME ota_dialog COMMAND test_ota_dialog)

# v2.124（M4-1）：工程文档回填 + USER CODE 保护区合并纯函数（不依赖 pack）
add_executable(test_project_document test_project_document.cpp)
target_link_libraries(test_project_document PRIVATE mcupack_app Qt6::Test Qt6::Core)
add_test(NAME project_document COMMAND test_project_document)

# 生成器端到端用例：用 tests/data 里的 mini pack（缺夹具即失败，不再 skip）
add_executable(test_generator
  test_generator.cpp
  test_generator.h
)
target_link_libraries(test_generator PRIVATE mcupack_app Qt6::Test Qt6::Core)
add_test(NAME generator COMMAND test_generator)

# §6.13.6 第 1 步：设置存储（默认值推导 / 脏检查快照 / 越界钳制），完全脱机
add_executable(test_settings test_settings.cpp)
target_link_libraries(test_settings PRIVATE mcupack_app Qt6::Test Qt6::Core Qt6::Widgets)
add_test(NAME settings COMMAND test_settings)

# §6.13.6 第 2 步：Pack 索引（只给根目录也能列出 pack 与器件；夹具缺失即失败）
# M59 后 PackLocator 属 infra/pack，故这里只链 mcupack_infra，不再依赖 app
add_executable(test_pack_locator test_pack_locator.cpp)
target_link_libraries(test_pack_locator PRIVATE mcupack_infra Qt6::Test Qt6::Core)
add_test(NAME pack_locator COMMAND test_pack_locator)

# P0-3 第二片：GDB server 命令行 + 端口顺延 + 进程回收（M40b）
add_executable(test_debugserver
  test_debugserver.cpp
  test_debugserver.h
)
target_link_libraries(test_debugserver PRIVATE mcupack_infra Qt6::Test Qt6::Core Qt6::Network)
add_test(NAME debugserver COMMAND test_debugserver)

# M35：探针枚举。前 8 例纯函数（喂文本），最后一例真跑本机 pyOCD —— 没插探针时
# 它必须明确报 0 个，而不是崩掉或返回空列表。
add_executable(test_probedetector
  test_probedetector.cpp
  test_probedetector.h
)
target_link_libraries(test_probedetector PRIVATE mcupack_app Qt6::Test Qt6::Core)
add_test(NAME probedetector COMMAND test_probedetector)

# 产物路径解析（v2.29）：BuildTargetInfo 优先，退化时 .elf / 无后缀都试。
# 纯文件系统判断，不链 IDE，所以能脱机跑。
add_executable(test_locator test_locator.cpp)
target_link_libraries(test_locator PRIVATE mcupack_app Qt6::Test Qt6::Core)
add_test(NAME locator COMMAND test_locator)

# 渲染层（v2.31）：生成器拆出来之后，单文件内容可以脱机断言（不需要 pack、不需要临时目录）
add_executable(test_renderer test_renderer.cpp)
target_link_libraries(test_renderer PRIVATE mcupack_app Qt6::Test Qt6::Core)
add_test(NAME renderer COMMAND test_renderer)

# M58：内核档案。CM3F1 事实 + 注册表选择 + 假 F4 档案证明渲染器/preset 对接口编程
# （加 F4 只加档案、生成器不改）。链 app 以便同时驱动渲染器；domain 经 app 传递可用。
add_executable(test_core_profile test_core_profile.cpp)
target_link_libraries(test_core_profile PRIVATE mcupack_app Qt6::Test Qt6::Core)
add_test(NAME core_profile COMMAND test_core_profile)

# 档案覆盖度诊断（能力增强规划阶段一 T1.1）：纯 domain 层分类/计数，假档案离线断言。
add_executable(test_profile_coverage test_profile_coverage.cpp)
target_link_libraries(test_profile_coverage PRIVATE mcupack_app Qt6::Test Qt6::Core)
add_test(NAME profile_coverage COMMAND test_profile_coverage)

# 调试深度地基（能力增强规划阶段二 T2.1~T2.3）：ITM/SWO 与 RTT 解码纯函数，录制字节流离线断言。
add_executable(test_trace_decode test_trace_decode.cpp)
target_link_libraries(test_trace_decode PRIVATE mcupack_domain Qt6::Test Qt6::Core)
add_test(NAME trace_decode COMMAND test_trace_decode)

# D1 调试深度延伸：FreeRTOS 线程列表解码纯函数，录制 RAM 镜像离线断言。
add_executable(test_rtos_thread_decode test_rtos_thread_decode.cpp)
target_link_libraries(test_rtos_thread_decode PRIVATE mcupack_domain Qt6::Test Qt6::Core)
add_test(NAME rtos_thread_decode COMMAND test_rtos_thread_decode)

# D1 调试深度延伸：Live Watch 变量值解码 + 两帧差分，录制字节流离线断言。
add_executable(test_livewatch_decode test_livewatch_decode.cpp)
target_link_libraries(test_livewatch_decode PRIVATE mcupack_domain Qt6::Test Qt6::Core)
add_test(NAME livewatch_decode COMMAND test_livewatch_decode)

# FreeRTOS 集成阶段二：组件计划纯函数，内核/heap/配置宏表离线断言。
add_executable(test_freertos_component test_freertos_component.cpp)
target_link_libraries(test_freertos_component PRIVATE mcupack_domain Qt6::Test Qt6::Core)
add_test(NAME freertos_component COMMAND test_freertos_component)

# LVGL 集成：版本兼容层 + 组件计划，8.x/9.x API 分支 + 版本表扩展性离线断言。
add_executable(test_lvgl_component test_lvgl_component.cpp)
target_link_libraries(test_lvgl_component PRIVATE mcupack_domain Qt6::Test Qt6::Core)
add_test(NAME lvgl_component COMMAND test_lvgl_component)

# 阶段四 T4.1：编译器方言策略（Gcc 零回归 + AC6/Clang target + IAR 映射），离线断言。
add_executable(test_compiler_dialect test_compiler_dialect.cpp)
target_link_libraries(test_compiler_dialect PRIVATE mcupack_domain Qt6::Test Qt6::Core)
add_test(NAME compiler_dialect COMMAND test_compiler_dialect)

# 阶段五 T5.1：AC6 裸机工程方言（scatter/armasm 符号/工具链文件 + startup/syscalls 分支 + Gcc 零回归）。
add_executable(test_ac6_project test_ac6_project.cpp)
target_link_libraries(test_ac6_project PRIVATE mcupack_app mcupack_domain Qt6::Test Qt6::Core)
add_test(NAME ac6_project COMMAND test_ac6_project)

# 阶段五 T5.2：IAR 裸机工程方言（icf 配置 / 工具链文件 / startup pragma / DLIB syscalls + Gcc 零回归）。
add_executable(test_iar_project test_iar_project.cpp)
target_link_libraries(test_iar_project PRIVATE mcupack_app mcupack_domain Qt6::Test Qt6::Core)
add_test(NAME iar_project COMMAND test_iar_project)

# 阶段四 T4.5：引脚冲突检测纯函数（端口归一 + 两类冲突 + 幂等/无效边界），离线断言。
add_executable(test_pin_conflict test_pin_conflict.cpp)
target_link_libraries(test_pin_conflict PRIVATE mcupack_domain Qt6::Test Qt6::Core)
add_test(NAME pin_conflict COMMAND test_pin_conflict)

# 阶段四 T4.6：时钟树计算纯函数（HSE→PLL→SYSCLK→AHB/APB + 合法性校验），离线断言。
add_executable(test_clock_tree test_clock_tree.cpp)
target_link_libraries(test_clock_tree PRIVATE mcupack_domain Qt6::Test Qt6::Core)
add_test(NAME clock_tree COMMAND test_clock_tree)

# 阶段四 T4.7：引脚与时钟配置对话框真控件测试（offscreen，T4.5/T4.6 驱动）。
add_executable(test_pin_clock_config test_pin_clock_config.cpp)
target_link_libraries(test_pin_clock_config PRIVATE mcupack_ui Qt6::Test Qt6::Core Qt6::Widgets)
add_test(NAME pin_clock_config COMMAND test_pin_clock_config)

# 阶段四 T4.2：多编译器 profile 工厂（AC6/IAR），全字段 JSON 往返 + 职责分离护栏。
add_executable(test_toolchain_profile test_toolchain_profile.cpp)
target_link_libraries(test_toolchain_profile PRIVATE mcupack_domain Qt6::Test Qt6::Core)
add_test(NAME toolchain_profile COMMAND test_toolchain_profile)

# 阶段四后续：ToolchainProbe 多编译器适配（判定纯函数离线断言 + 真机条件探测）。
add_executable(test_toolchain_probe test_toolchain_probe.cpp)
target_link_libraries(test_toolchain_probe PRIVATE mcupack_infra Qt6::Test Qt6::Core)
add_test(NAME toolchain_probe COMMAND test_toolchain_probe)

# RTT 链路适配（能力增强规划阶段三）：假内存注入驱动全链路，不依赖探针/真机。
add_executable(test_rtt_link test_rtt_link.cpp)
target_link_libraries(test_rtt_link PRIVATE mcupack_infra Qt6::Test Qt6::Core)
add_test(NAME rtt_link COMMAND test_rtt_link)

# 用例层（v2.30）：脱机跑 create_project / scan_devices / run_selfcheck。
# 这一组是"把编排从 UI 里拉出来"的直接回报：以前只能靠点向导验，现在能断言。
add_executable(test_usecases test_usecases.cpp)
target_link_libraries(test_usecases PRIVATE mcupack_app Qt6::Test Qt6::Core)
# M8：诊断包测试用 QZipReader 读回验证（与 test_packstore 同法推算 Qt6Core 私有头）
get_target_property(_qt6_core_includes_uc Qt6::Core INTERFACE_INCLUDE_DIRECTORIES)
foreach (_inc IN LISTS _qt6_core_includes_uc)
  if (_inc MATCHES "QtCore$")
    set(_qt6_core_inc_uc "${_inc}")
  endif ()
endforeach ()
if (_qt6_core_inc_uc)
  target_include_directories(test_usecases PRIVATE "${_qt6_core_inc_uc}/${Qt6_VERSION}")
endif ()
add_test(NAME usecases COMMAND test_usecases)

# 分层纪律的可执行版本（v2.32）：扫源码断言 ui/ 不 include IDE、页面不碰 QSettings。
# 只链 Qt Core —— 它读文件，不需要任何业务库，所以永远不会因为业务代码编译失败而误红。
add_executable(test_layering test_layering.cpp)
target_link_libraries(test_layering PRIVATE Qt6::Test Qt6::Core)
add_test(NAME layering COMMAND test_layering)

# 断点武装脚本 Python 单测（v2.108 M2/A7）：假 gdb 桩驱动 stop hook 与
# await 断点解析。机器没有 Python 解释器时静默跳过注册（本机 MCUPACK_CMAKE
# 环境下始终有 C:/py64，CI 无 Python 时其余 24 例照跑）。
find_package(Python3 COMPONENTS Interpreter QUIET)
if (Python3_Interpreter_FOUND)
  add_test(NAME bp_watch_py COMMAND ${Python3_EXECUTABLE}
           ${CMAKE_CURRENT_SOURCE_DIR}/test_bp_watch.py)
  set_tests_properties(bp_watch_py PROPERTIES ENVIRONMENT
           "MCUPACK_BP_WATCH_SRC=${CMAKE_SOURCE_DIR}/src/resources/bp_watch.py")
endif ()

# 设置页的真控件测试（v2.32）：用 offscreen 平台真建控件树，真 setValue / 真 apply，
# 再读 SettingsStore 断言五个子页的字段映射。它验的是"拆完还对不对"，不是"好不好看"。
add_executable(test_settings_ui test_settings_ui.cpp)
target_link_libraries(test_settings_ui PRIVATE mcupack_ui Qt6::Test Qt6::Core Qt6::Widgets)
add_test(NAME settings_ui COMMAND test_settings_ui)

# 串口 printf 终端的真控件测试（v2.64 M45）：FakeLink 推字节流，断言渲染/落档回填/环形截断
# mcupack_ide 的 menu_actions 引用 ui 里的对话框实现（McuPack.dll 平时把两库一起链），
# 测试单独链 ide 时必须把 mcupack_ui 带上，否则 5 个对话框符号无法解析。
add_executable(test_serial_pane test_serial_pane.cpp)
target_link_libraries(test_serial_pane PRIVATE mcupack_ide mcupack_ui Qt6::Test Qt6::Core Qt6::Widgets)
# mcupack_ide 链 QtC 的 Core/Utils，运行时要能加载 QtC 的 DLL（其他测试不碰 IDE 库，无此依赖）。
# 用 ENVIRONMENT_MODIFICATION 在测试运行时展开 PATH（普通 ENVIRONMENT 的 $ENV{} 在 configure
# 时就固化了，会漏掉 build.ps1 -Test 运行期才补的 Qt bin）。QtC 目录追加在尾部：QtC bin 自带
# 一套 Qt（6.11.2），排前面会把测试编译用的 Qt（6.11.3）顶掉，报 0xc0000139 入口点找不到。
get_filename_component(qtc_root "${QtCreator_DIR}/../../.." ABSOLUTE)
# 测试编译所用 Qt 的 bin 必须在 PATH 最前：QtC bin 自带一套 Qt（v20=6.11.2 /
# v21=6.12.1），若它排在编译 Qt 前面会被顶掉，Qt6SerialPort.dll 入口点不匹配
# （0xc0000139）。QT_QMAKE_EXECUTABLE 是 Qt6::qmake 的真实路径，取其 bin。
get_target_property(_qmake_exe Qt6::qmake IMPORTED_LOCATION)
if (_qmake_exe)
  get_filename_component(_qt_bin "${_qmake_exe}" DIRECTORY)
endif()
add_test(NAME serial_pane COMMAND test_serial_pane)
set_tests_properties(serial_pane PROPERTIES
  ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${_qt_bin};PATH=path_list_append:${qtc_root}/bin;PATH=path_list_append:${qtc_root}/lib/qtcreator/plugins")
# v21 专项：test_serial_pane 链了 IDE 的 QtCreator::Core，其 Qt6TaskTree 等 DLL
# 来自 IDE 内置 Qt 6.12.1，与编译用 Qt 6.12.0 微版本混载会让 ctest 报 0xc0000139
# （2026-12-19 复核：手动按同顺序设 PATH 运行 exe 同样 0xc0000139；去掉 QtC bin
# 则 0xc0000135 缺 QtCreator::Core——两套 Qt 无法共存，PATH 技巧绕不过。对比 v20
# 编译 Qt 6.11.3 / QtC 内置 6.11.2 ABI 恰好兼容故 27/27 全过。属测试宿主 DLL 解析
# 边缘问题，不影响插件 DLL 本身——v21 插件已由 build-qtc21 真编译验证）。仅 v21 禁用。
if (IDE_VERSION VERSION_GREATER_EQUAL 21)
  set_tests_properties(serial_pane PROPERTIES DISABLED TRUE)
endif()

# 分区向导页的真控件测试：offscreen 真点预设、真改表格，断言布局还原与 isComplete。
add_executable(test_partition_page test_partition_page.cpp)
target_link_libraries(test_partition_page PRIVATE mcupack_ui Qt6::Test Qt6::Core Qt6::Widgets)
add_test(NAME partition_page COMMAND test_partition_page)

# 工程向导第 1 页的真控件测试（M50）：真打非 ASCII / 结尾点 / 超长 / 空格路径，
# 断言「该拦的拦、该提醒的提醒」与 isComplete 联动（v2.156：非 ASCII 降级为警示）。
add_executable(test_project_page
  test_project_page.cpp
  test_project_page.h
)
target_link_libraries(test_project_page PRIVATE mcupack_ui Qt6::Test Qt6::Core Qt6::Widgets)
add_test(NAME project_page COMMAND test_project_page)

# v2.127（M4-3）：P3 模板页板级预设的真控件测试（offscreen）——预设按家族重建、
# 选中填表、换家族不重置合法选择；顺带补上该页此前零测试的冒烟。
add_executable(test_template_page test_template_page.cpp)
target_link_libraries(test_template_page PRIVATE mcupack_ui Qt6::Test Qt6::Core Qt6::Widgets)
add_test(NAME template_page COMMAND test_template_page)

# §6.8.7 M69-①：Pack 商店全链路（pidx 解析/缓存 → 下载器 → 安装用例 → 落库）。
# 网络夹具 = 同进程 QTcpServer 本地 HTTP（回环 http 豁免是下载器明说的单测通道）。
add_executable(test_packstore test_packstore.cpp)
target_link_libraries(test_packstore PRIVATE mcupack_app Qt6::Test Qt6::Core Qt6::Network)
# 测试里用 QZipWriter 造坏 pack 夹具（与 src/CMakeLists 同法推算 Qt6Core 私有头路径）
get_target_property(_qt6_core_includes_store Qt6::Core INTERFACE_INCLUDE_DIRECTORIES)
foreach (_inc IN LISTS _qt6_core_includes_store)
  if (_inc MATCHES "QtCore$")
    set(_qt6_core_inc_store "${_inc}")
  endif ()
endforeach ()
if (_qt6_core_inc_store)
  target_include_directories(test_packstore PRIVATE "${_qt6_core_inc_store}/${Qt6_VERSION}")
endif ()
add_test(NAME packstore COMMAND test_packstore)

# §6.8.7 M69-②：工具链下载中心（release JSON 解析 / 版本抓取 / aria2 纯函数与路径解析）。
# aria2 真进程用例在 aria2c.exe 缺席时 QSKIP——插件默认不捆绑 GPL 组件。
add_executable(test_toolcenter test_toolcenter.cpp)
target_link_libraries(test_toolcenter PRIVATE mcupack_app Qt6::Test Qt6::Core Qt6::Network)
# QZipWriter 同样需要 Qt6Core 私有头（与 test_packstore 同法推算）
get_target_property(_qt6_core_includes_tool Qt6::Core INTERFACE_INCLUDE_DIRECTORIES)
foreach (_inc IN LISTS _qt6_core_includes_tool)
  if (_inc MATCHES "QtCore$")
    set(_qt6_core_inc_tool "${_inc}")
  endif ()
endforeach ()
if (_qt6_core_inc_tool)
  target_include_directories(test_toolcenter PRIVATE "${_qt6_core_inc_tool}/${Qt6_VERSION}")
endif ()
add_test(NAME toolcenter COMMAND test_toolcenter)

if (MSVC)
  foreach (tgt test_domain test_generator test_settings test_pack_locator test_debugserver
               test_probedetector test_locator test_usecases test_renderer test_core_profile
               test_layering test_settings_ui test_partition_page test_project_page
               test_packstore test_toolcenter test_upgrade_dialog test_ota_dialog
               test_partition_upgrade test_file_ops test_upgrade_project
               test_build_upgrade_artifacts test_project_layout_record test_serial_pane
               test_template_page test_profile_coverage test_trace_decode test_rtt_link
               test_rtos_thread_decode test_livewatch_decode test_freertos_component
               test_lvgl_component test_compiler_dialect test_toolchain_profile test_toolchain_probe
               test_pin_conflict test_clock_tree
               test_pin_clock_config)
    target_compile_options(${tgt} PRIVATE /utf-8 /W3 /permissive-)
  endforeach ()
endif ()
