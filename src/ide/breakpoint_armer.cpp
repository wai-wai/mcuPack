// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "breakpoint_armer.h"

#include "domain/breakpoint_arm.h"
#include "settings_groups.h"

#include <debugger/breakhandler.h>
#include <debugger/debuggerengine.h>
#include <debugger/enginemanager.h>

#include <coreplugin/icore.h>
#include <utils/qtcsettings.h>

#include <QAbstractItemModel>
#include <QModelIndex>
#include <QTimer>

using namespace McuPack;

namespace McuPack::Ide {

McuBreakpointArmer::McuBreakpointArmer(QObject *parent)
    : QObject(parent)
{
    auto *manager = Debugger::Internal::EngineManager::instance();
    connect(manager, &Debugger::Internal::EngineManager::currentEngineChanged,
            this, &McuBreakpointArmer::onEngineChanged);
    bindEngine();  // 插件加载晚于会话时也能接管当前 engine
    // 续跑完全由本类在 C++ 侧决策/执行（handleExecContinue）；gdb stop hook
    // 永不自动 continue，避免旧版"0.5s 定时器顶掉用户手动暂停"的边角。
}

McuBreakpointArmer::~McuBreakpointArmer()
{
    unbindEngine();
}

void McuBreakpointArmer::onEngineChanged()
{
    unbindEngine();
    bindEngine();
}

void McuBreakpointArmer::bindEngine()
{
    m_engine = Debugger::Internal::EngineManager::currentEngine();
    if (!m_engine)
        return;
    Debugger::Internal::BreakHandler *handler = m_engine->breakHandler();
    if (!handler) {
        m_engine.clear();
        return;
    }
    m_breakpointModel = handler->model();
    if (!m_breakpointModel) {
        m_engine.clear();
        return;
    }
    connect(m_breakpointModel, &QAbstractItemModel::rowsInserted,
            this, &McuBreakpointArmer::onBreakpointsInserted);
}

void McuBreakpointArmer::unbindEngine()
{
    if (m_breakpointModel)
        disconnect(m_breakpointModel, nullptr, this, nullptr);
    m_breakpointModel.clear();
    m_engine.clear();
}

void McuBreakpointArmer::onBreakpointsInserted(const QModelIndex &parent, int first, int last)
{
    // 只看顶层断点行的新增；子断点（一个断点展开的多处地址）不单独触发
    if (parent.isValid() || !m_engine || !m_breakpointModel)
        return;

    // 类型过滤不能走 BreakHandler::breakpoints()：该符号虽在私有头声明，但
    // Debugger.lib 未导出（链接 LNK2019）。改为只认「顶层断点行的新增 +
    // 目标全速」——会话启动时断点批量插入发生在停在 main 时（state !=
    // InferiorRunOk），运行中往 model 插顶层行几乎只会是用户新增断点。
    // 宁可在极少数非源码断点新增时多停一次，也不依赖未导出的私有符号。
    (void)first;
    (void)last;

    // 会话在跑 = engine 在册；目标全速 = InferiorRunOk。
    // autoResume 每次事件实时读（C2：设置页「调试与烧录」写
    // McuPack/debug/autoResumeAfterArm，与 App::DebugSettings 同键），
    // 不在插件初始化时快照——用户改设置不必重启
    const bool autoResume = Core::ICore::settings()
                                ->value(Utils::keyFromString(
                                            QLatin1String(App::kDebugAutoResumeFullKey)),
                                        false)
                                .toBool();
    const Domain::ArmInput in{true,
                              m_engine->state() == Debugger::InferiorRunOk,
                              true,   // rowsInserted 即"新增"
                              true,   // 类型过滤放宽（见上）
                              autoResume};
    const Domain::ArmDecision decision = Domain::decideArm(in);
    if (!decision.interruptTarget)
        return;

    // 主动停一次：走 QtC 的公开入口（工具栏"暂停"同款），gdb 会向 pyOCD 发
    // \x03，目标 halt 时 pyOCD 把 pending 的 Z1 写进 FPB；随后 gdb 的 stop
    // hook 把 await 断点落成真断点（见 kBreakpointArmScript）。
    m_engine->handleExecInterrupt();

    if (decision.resumeAfterArm) {
        // 显式开启自动续跑时，延迟一拍再 continue（gdb 停点回调里立刻
        // continue 会吞掉下一个 *stopped 应答，旧版真机实测的坑）。以 engine
        // 为 context，会话结束自动取消，不会悬空。
        QPointer<Debugger::Internal::DebuggerEngine> guard = m_engine;
        QTimer::singleShot(500, guard.data(), [guard] {
            // R7：500ms 窗口内用户可能自己下了暂停/停在了别处——目标已停时再
            // continue 会把刚武装好的断点当场放跑。
            if (guard && guard->state() == Debugger::InferiorRunOk)
                guard->handleExecContinue();
        });
    }
}

} // namespace McuPack::Ide
