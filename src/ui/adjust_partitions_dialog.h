// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.61 ⑦（M70-⑤ 收尾）：已有工程「调整分区」对话框。
// 定盘（规划文档 §6.4.5 M70-⑤ ⑦）：只改几何——复用 PartitionPage 的拖动条与
// 全表联动，结构（数量/类型/启动镜像）锁死；重写范围只碰「请勿手改」生成物
//（多 target 五件：三 ld + partitions.h/.c；单 target 三件），用户代码零接触。
// 分区几何是编译期事实（v2.50 定盘）：改完必须 boot+app 全部重烧才一致，
// flash 里的旧镜像不会自动搬家——完成提示必须带上这句。

#pragma once

#include "use_cases/adjust_partitions.h"

#include <QDialog>

class QLabel;
class QPushButton;

namespace McuPack::Ui {
class PartitionPage;
}

namespace McuPack::Internal {

class AdjustPartitionsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AdjustPartitionsDialog(const QString &projectDir, QWidget *parent = nullptr);

private:
    void apply();

    Ui::PartitionPage *m_page = nullptr;
    QLabel *m_state = nullptr;
    QPushButton *m_applyBtn = nullptr;
    App::AdjustPartitionsFacts m_facts;
    QString m_projectDir;
};

} // namespace McuPack::Internal
