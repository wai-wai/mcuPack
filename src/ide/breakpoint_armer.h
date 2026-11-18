// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A8（2026-11-18）：pyOCD 运行中新增 C++ 断点的自动武装适配器（IDE 侧）。
//
// 职责边界（与 domain/breakpoint_arm.h 的纯策略分离）：
//   · 本类只做 QtC 事件链接线 —— 跟随 EngineManager 当前 engine，监听它
//     breakHandler() model 的 rowsInserted，判断「新增 + 运行中 + C++ 断点」后
//     调 engine->handleExecInterrupt() 主动停一次，让 pyOCD 借机 flush FPB；
//   · 「该不该停」的判定全交给 Domain::decideArm（纯函数、可离线单测）；
//   · 停点把 await 断点落成真断点的动作留在 gdb Python 的 stop hook（见
//     mcurunconfigurationfactory.cpp 的 kBreakpointArmScript）——C++ 无法写 FPB。
//
// 相比旧方案（gdb 每 300ms 轮询签名 + 主动 interrupt + 0.5s 无条件 continue）：
//   · 不再轮询文本，改听 QtC 原生 model 信号，语义可靠、无后台定时器；
//   · 自动续跑是显式策略且默认关（setAutoResume），用户手动暂停绝不被顶掉；
//   · 删除/禁用断点、非 C++ 断点、目标本就停着 —— 一律不打扰。

#pragma once

#include <QObject>
#include <QPointer>

class QAbstractItemModel;
class QModelIndex;

namespace Debugger {
namespace Internal {
class DebuggerEngine;
} // namespace Internal
} // namespace Debugger

namespace McuPack::Ide {

class McuBreakpointArmer : public QObject
{
    Q_OBJECT

public:
    explicit McuBreakpointArmer(QObject *parent = nullptr);
    ~McuBreakpointArmer() override;

    // 显式策略：停点武装后是否自动续跑。默认 false —— 用户手动暂停优先。
    void setAutoResume(bool on) { m_autoResume = on; }
    bool autoResume() const { return m_autoResume; }

private slots:
    void onEngineChanged();
    void onBreakpointsInserted(const QModelIndex &parent, int first, int last);

private:
    void bindEngine();
    void unbindEngine();

    QPointer<Debugger::Internal::DebuggerEngine> m_engine;
    QPointer<QAbstractItemModel> m_breakpointModel;
    bool m_autoResume = false;
};

} // namespace McuPack::Ide
