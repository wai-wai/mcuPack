// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "run_selfcheck.h"

#include <QStringList>

namespace McuPack::App {

SelfCheckOutcome runSelfCheck(const EnvironmentRequest &request)
{
    SelfCheckOutcome out;
    out.report = EnvironmentCheck::run(request);
    out.errors = out.report.errors();
    out.warnings = out.report.warnings();

    // 结论措辞只在这里定：UI 不再自己拼 "3 个错误，8 个警告" 这种句式
    if (out.errors > 0) {
        out.headline = QStringLiteral("先修掉 %1 个错误项再生成（另有 %2 个警告）")
                           .arg(out.errors)
                           .arg(out.warnings);
    } else if (out.warnings > 0) {
        out.headline = QStringLiteral("可以生成工程，但有 %1 个警告项值得先看一眼")
                           .arg(out.warnings);
    } else {
        out.headline = QStringLiteral("可以生成工程");
    }

    QStringList lines;
    lines << out.report.toPlainText() << QString() << out.headline;
    out.plainText = lines.join(QLatin1Char('\n'));
    return out;
}

SelfCheckOutcome runSelfCheck(const SettingsStore &settings)
{
    // 快照必须在这个线程取（QSettings 无跨线程保证）；之后纯数据跑，可以搬到 worker
    return runSelfCheck(EnvironmentRequest::from(settings));
}

} // namespace McuPack::App
