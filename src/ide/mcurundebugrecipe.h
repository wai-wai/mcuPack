// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// B1-3（v2.149，R2-4）：F5 调试 recipe 拆减 helper 的声明。逻辑自
// mcurunconfigurationfactory.cpp 逐字搬迁、仅参数化，零行为变化。
// 职责分段：
//   makeF5DebugLaunch          起飞前准备：产物定位 → gdb 解析 → server request
//                              组装 → 探针 uid 四级匹配 → buildDebugServerPlan
//   resolvePyocdEraseUid       pyOCD 全芯片擦除的 uid 兜底扫描
//   buildAfterConnectCommands  连接后命令串（F5 前缀 + 软启动 + DWT + bp 看门）
//   setupPeripheralViews       SVD 外设寄存器视图接线
//   f5ServerKickerTask         gdbserver 进程任务（就绪 barrier + 超时兜底）
//   f5PyocdEraseTask           pyocd erase --chip 预擦除进程任务

#pragma once

#include "debugserver/debug_server_supervisor.h"
#include "executable_locator.h"
#include "mcu_project_file.h"

#include <debugger/debuggerruncontrol.h>
#include <projectexplorer/runcontrol.h>

#include <QtTaskTree/QBarrier>
#include <QtTaskTree/QTaskTree>

namespace McuPack::Internal {

class McuRunConfiguration;

// F5 起飞前准备汇总。error 非空 = 不能起飞（人话直出 errorTask）。
struct F5DebugLaunch
{
    App::ExecutableLocation exe;
    QString gdb;
    Infra::DebugServerRequest request;
    Infra::DebugServerPlan plan;
    QString error;
};

F5DebugLaunch makeF5DebugLaunch(ProjectExplorer::RunControl *rc, const App::McuProject &data,
                                McuRunConfiguration *mcuRc);

// pyOCD 全芯片擦除的 uid 兜底：扫不出唯一结论返回空（调用方回退区域擦除）。
QString resolvePyocdEraseUid(ProjectExplorer::RunControl *rc,
                             const Infra::DebugServerRequest &request,
                             const Infra::DebugServerPlan &plan);

// 连接后命令串：infra 前缀 + 软启动 + DWT 运行测量 + pyOCD 断点看门脚本。
// v2.163：runMode=true（复位运行）时软启动跳过、前缀尾部不发「复位停住」，
// 方言序列 debugResetRunCommands(backend) 在全部注入完成后尾追（continue
// 必须是整批命令的最后一条）。
QString buildAfterConnectCommands(ProjectExplorer::RunControl *rc, McuRunConfiguration *mcuRc,
                                  const App::McuProject &data, Infra::DebugBackend backend,
                                  bool attachOnly, bool runMode, const QString &exePath,
                                  const QString &bk);

// SVD 抽缓存 + 外设寄存器视图/浮动面板接线（拿不到只发警告，不挡调试主线）。
void setupPeripheralViews(ProjectExplorer::RunControl *rc, const App::McuProject &data,
                          Debugger::DebuggerRunParameters &rp);

QtTaskTree::ExecutableItem f5ServerKickerTask(ProjectExplorer::RunControl *rc,
                                              const Infra::DebugServerPlan &plan,
                                              const QtTaskTree::QStoredBarrier &ready);

QtTaskTree::ExecutableItem f5PyocdEraseTask(ProjectExplorer::RunControl *rc, const QString &exe,
                                            const QStringList &args);

} // namespace McuPack::Internal
