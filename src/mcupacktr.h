#pragma once

#include <QCoreApplication>

namespace McuPack {

// 统一翻译入口（P0 起所有用户可见字符串都走这里，见 §15 M9）
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(QtC::McuPack)
};

} // namespace McuPack
