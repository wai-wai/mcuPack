// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trae 需求⑦：单 App → Boot+双 App「结构升级」独立入口。
//
// 与「调整分区…」刻意分开：那边只改几何、结构锁死、用户代码零接触；这边会改
// 工程形态（单 target → 三 target、src/user → src/app），所以独立菜单、独立
// 对话框、独立用例（规划「Trae 需求⑦ 定盘」）。
//
// 目标结构 = 1 BOOT + 2 App + 可选 1 参数区：复用 PartitionPage 的 OTA 预设，
// 再把结构锁死，只留几何可改——锁在这里是「目标结构不可变」，不是老菜单的
// 「维持现状」。参数区由复选框切换（会重算默认几何），有了它才生成运行期
// 活动镜像表、OTA 可用。落盘前必须展示 Write/Move/Delete 清单并二次确认。

#pragma once

#include "use_cases/upgrade_project_structure.h"

#include "devicedescriptor.h"
#include "partitions.h"

#include <QDialog>

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTimer;

namespace McuPack::Ui {
class PartitionPage;
}

namespace McuPack::Internal {

class UpgradePartitionsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit UpgradePartitionsDialog(const QString &projectDir, QWidget *parent = nullptr);

private:
    void refreshPreview();
    void apply();
    bool prepare(const Domain::PartitionLayout &layout);
    Domain::PartitionLayout defaultLayout() const;

    Ui::PartitionPage *m_page = nullptr;
    QPlainTextEdit *m_preview = nullptr;
    QLabel *m_state = nullptr;
    QPushButton *m_applyBtn = nullptr;
    QCheckBox *m_paramCheck = nullptr;
    QTimer *m_previewDebounce = nullptr;
    Domain::DeviceDescriptor m_device;
    App::UpgradeArtifacts m_artifacts;
    App::UpgradeOutcome m_outcome;
    QString m_projectDir;
};

} // namespace McuPack::Internal
