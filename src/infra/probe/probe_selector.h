// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// D30/M47 探针选择 —— 「默认零点击，异常时手选」里的"默认"半边。
//
// ProbeDetector 只回答"有哪些探针"；这里回答"该用哪个"：
//   1. 用户上次用的序列号还在位 → 直接用它（换线/换口不影响，靠 uid 不靠顺序）；
//   2. 否则按 preference 给的探针类型优先级取第一个（J-Link > CMSIS-DAP > ST-Link 等）；
//   3. 认不出的板子排最后，绝不当默认。
// 纯函数、无进程无 UI：选不上时必须说出为什么，让 UI 能把它转成可操作提示。

#pragma once

#include <QList>
#include <QString>

#include "probe/probe_detector.h"

namespace McuPack::Infra {

enum class ProbeRole { JLink, CmsisDap, StLink, Unknown };

QString probeRoleName(ProbeRole role);

// 按 board 名分类（J-Link 的 Firmware 行、pyOCD 的 Probe/Board 列都过得去）
ProbeRole probeRoleFor(const ProbeInfo &probe);

// preference 取设置里的 debug/probePreference：
// "jlink-first"（默认）/ "dap-first" / "stlink-first"；认不出按 jlink-first。
// rememberedSerial 非空且能在结果里找到（大小写不敏感）时它优先。
// 只有扫描 ok 且探针带非空 uniqueId 的才可被选中（D30 靠 uid 钉死探针）。
// 选中返回 true；选不上返回 false 且 *reason 给人话原因。
bool selectProbe(const QList<ProbeScanResult> &results,
                 const QString &preference,
                 const QString &rememberedSerial,
                 ProbeInfo *out,
                 QString *reason);

} // namespace McuPack::Infra
