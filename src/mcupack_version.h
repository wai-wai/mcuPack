#pragma once

// 插件版本单一来源 = src/McuPack.json 的 "Version"（v2.151，箱 4 收口）：
// CMake configure 期读 manifest 注入 MCUPACK_PLUGIN_VERSION 宏（三个含消费方的
// target 都注入：mcupack_app/ide/McuPack），本头文件只消费宏——手写字面量会
// 双源漂移（v2.109 只修了 manifest 侧 2.108.0，kPluginVersion 停 2.70.0，
// v2.71~v2.151 的 IDE 日志/关于页版本全部失真）。改版本时只动 McuPack.json。
// 用来回答"IDE 里跑的到底是哪个版本/哪次构建的 DLL"——日志与 About 插件页都能对上。
#ifndef MCUPACK_PLUGIN_VERSION
#error "MCUPACK_PLUGIN_VERSION 未注入：CMake 须从 McuPack.json 读 Version 注入本 target（见 src/CMakeLists.txt）"
#endif
namespace McuPack {

inline constexpr char kPluginVersion[] = MCUPACK_PLUGIN_VERSION;

// 编译时间戳：同一版本号的多次构建也能区分，是取证时最强的标识。
inline constexpr char kBuildStamp[] = __DATE__ " " __TIME__;

} // namespace McuPack
