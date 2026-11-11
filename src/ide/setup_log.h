#pragma once

#include <QString>

namespace McuPack::Internal {

// 向导 / KitSetup 自动配置链路的落盘日志，写到生成工程目录的 mcupack/setup_log.txt。
// 目的：事后独立分析 IDE 里自动配置到底走到哪一步（哪个构建、哪些参数、哪层失败），
// 不依赖用户截图 General Messages。
// 仅在 UI 线程使用（向导流程天然单线程），不加锁。
class SetupLog
{
public:
    // 设定本次向导会话的日志落点（工程目录）并写版本头。后续 write 都追加到该文件。
    static void begin(const QString &projectDir);

    // 追加一行带时间戳的日志；begin 之前调用被忽略（此时还没有落点）。
    static void write(const QString &message);
};

} // namespace McuPack::Internal
