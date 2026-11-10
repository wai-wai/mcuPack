// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.3 P6：汇总。只读，不收集字段；每次进入页面时从前面五页现读一遍。
// 不编造"预计 Flash/RAM 占用"——生成前拿不到，宁可写清楚"生成后由 size 报"。

#pragma once

#include <QWizardPage>

class QTextBrowser;

namespace McuPack::Ui {

class ProjectPage;
class PackDevicePage;
class PartitionPage;
class TemplatePage;
class ToolchainPage;
class DebugPage;

class SummaryPage : public QWizardPage
{
    Q_OBJECT

public:
    SummaryPage(ProjectPage *project, PackDevicePage *device, TemplatePage *tpl,
                PartitionPage *partition, ToolchainPage *tool, DebugPage *debug,
                QWidget *parent = nullptr);

protected:
    void initializePage() override;   // 用户改完前页再回来时刷新

private:
    ProjectPage *m_project = nullptr;
    PackDevicePage *m_device = nullptr;
    TemplatePage *m_template = nullptr;
    PartitionPage *m_partition = nullptr;
    ToolchainPage *m_toolchain = nullptr;
    DebugPage *m_debug = nullptr;
    QTextBrowser *m_view = nullptr;
};

} // namespace McuPack::Ui
