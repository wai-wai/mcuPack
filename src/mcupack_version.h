#pragma once

// 插件版本单一来源。改版本时只动这里，并同步 src/McuPack.json 的 "Version"。
// 用来回答"IDE 里跑的到底是哪个版本/哪次构建的 DLL"——日志与 About 插件页都能对上。
namespace McuPack {

inline constexpr char kPluginVersion[] = "2.40.0";

// 编译时间戳：同一版本号的多次构建也能区分，是取证时最强的标识。
inline constexpr char kBuildStamp[] = __DATE__ " " __TIME__;

} // namespace McuPack
