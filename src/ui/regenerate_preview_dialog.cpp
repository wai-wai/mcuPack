// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "regenerate_preview_dialog.h"

#include "mcupacktr.h"

#include <algorithm>

#include <QDialogButtonBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QVBoxLayout>

namespace McuPack::Internal {

RegeneratePreviewDialog::RegeneratePreviewDialog(const App::RegenerationPlan &plan,
                                                 QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(Tr::tr("再生成预览"));
    resize(760, 520);

    auto *layout = new QVBoxLayout(this);
    QStringList lines;
    const int skipped = std::count_if(plan.changes.cbegin(), plan.changes.cend(),
                                      [](const App::RegenerationChange &c) {
                                          return c.userCodeSkipped;
                                      });
    lines << Tr::tr("将写入 %1 个生成物；%2 个保护区已回填；%3 个用户代码文件跳过（不动）。")
                 .arg(plan.writes.size()).arg(plan.preserved.size()).arg(skipped);
    lines << QString();
    for (const App::RegenerationChange &ch : plan.changes) {
        if (ch.userCodeSkipped) {
            lines << Tr::tr("[跳过] %1").arg(ch.relativePath);
        } else if (!ch.diffPreview.isEmpty()) {
            lines << QStringLiteral("=== ") + ch.relativePath + QStringLiteral(" ===");
            lines << ch.diffPreview;
        } else {
            lines << Tr::tr("[未变] %1").arg(ch.relativePath);
        }
    }
    for (const QString &w : plan.warnings)
        lines << Tr::tr("[警告] %1").arg(w);

    auto *summary = new QLabel(Tr::tr("确认后覆盖生成物；USER CODE 保护区内的改动会保留。"), this);
    layout->addWidget(summary);
    auto *preview = new QPlainTextEdit(this);
    preview->setReadOnly(true);
    preview->setPlainText(lines.join(QLatin1Char('\n')));
    layout->addWidget(preview, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

} // namespace McuPack::Internal
