// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.56 M70-③：OTA 第一期「更新备用槽」对话框（§6.4.5 尾定盘，三步一屏）：
//   选 bin → 检测槽（读参数区 2×槽距，展示活动/备用/表状态）→ 开始更新
//   （烧备用槽 + 拼 40 字节运行期表记录烧进最旧槽）→ 完成「复位后生效，
//   旧槽仍在，异常可回切」。回滚不另做 UI = 互换再执行一次。
// 编排全在本地事实（mcu_project.json + 生成物 partitions.c）与 mcupack_debug
// 两个 OTA 模式上：本对话框不直接碰探针进程。

#pragma once

#include "mcu_project_file.h"
#include "use_cases/ota_slots.h"

#include <QDialog>
#include <QProcess>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTemporaryDir;

namespace McuPack::Internal {

class OtaUpdateDialog : public QDialog
{
    Q_OBJECT

public:
    explicit OtaUpdateDialog(const QString &initialProjectDir, QWidget *parent = nullptr);
    ~OtaUpdateDialog() override;

    // v2.161 移 public：test_ota_dialog 直连断言 --gdb 在基础参数里
    QStringList debugBaseArguments() const;

private slots:
    void browseProjectDir();
    void browseImage();
    void startDetect();     // 第 2 步：读运行期表判槽
    void startUpdate();     // 第 3 步：烧备用槽 + 写表
    void onProcessFinished(int exitCode, QProcess::ExitStatus status);
    void onProcessError(QProcess::ProcessError error);   // D7：FailedToStart 不发 finished

private:
    enum class Step
    {
        Idle,
        Detect,       // mcupack_debug --read-memory
        FlashImage,   // mcupack_debug --flash-image <bin>
        FlashRecord,  // mcupack_debug --flash-image <40 字节记录>
    };

    bool collectInputs(QString *error);   // 工程 json + partitions.c + 工具路径
    void log(const QString &line);
    bool runDebugTool(const QStringList &args, const QString &phase);

    QLineEdit *m_projectDir = nullptr;
    QLineEdit *m_imagePath = nullptr;
    QPushButton *m_detectBtn = nullptr;
    QPushButton *m_updateBtn = nullptr;
    QLabel *m_summary = nullptr;
    QPlainTextEdit *m_log = nullptr;

    QProcess m_proc;
    Step m_step = Step::Idle;
    App::McuProject m_project;
    QVector<App::OtaPartition> m_partitions;
    std::optional<App::OtaSlotPlan> m_plan;
    QString m_detectedDir;   // D26：检测成功时的工程目录快照（startUpdate 校验时效）
    QString m_gdbPath;
    QString m_debugTool;
    QTemporaryDir *m_temp = nullptr;
};

} // namespace McuPack::Internal
