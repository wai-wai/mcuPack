// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcupacktr.h"
#include "debugger_settings_dialog.h"

#include "probe_scan_task.h"
#include "settings_store.h"
#include "probe/probe_detector.h"

#include "mcu_project_file.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace McuPack::Ui {

using Infra::ProbeInfo;
using Infra::ProbeScanResult;

DebuggerSettingsDialog::DebuggerSettingsDialog(App::SettingsStore &settings,
                                               const QString &projectDir, QWidget *parent)
    : QDialog(parent)
    , m_projectDir(projectDir)
    , m_settings(settings)
{
    setWindowTitle(Tr::tr("调试器设置"));
    setMinimumWidth(520);

    m_data = App::McuProject::read(
        QDir(m_projectDir).filePath(QLatin1String(McuPack::App::kMcuProjectJsonRelPath)));

    m_backend = new QComboBox(this);
    m_backend->addItem(Tr::tr("pyOCD（默认）"), QStringLiteral("pyocd"));
    m_backend->addItem(QStringLiteral("J-Link GDB Server"), QStringLiteral("jlink"));
    m_backend->addItem(Tr::tr("OpenOCD（兜底）"), QStringLiteral("openocd"));

    m_probeKind = new QComboBox(this);
    m_probeKind->addItem(Tr::tr("CMSIS-DAP（默认）"), QStringLiteral("cmsis-dap"));
    m_probeKind->addItem(QStringLiteral("ST-Link"), QStringLiteral("stlink"));
    m_probeKind->addItem(QStringLiteral("J-Link"), QStringLiteral("jlink"));

    m_connect = new QComboBox(this);
    m_connect->addItem(Tr::tr("正常连接"), QStringLiteral("auto"));
    m_connect->addItem(Tr::tr("连接期间保持复位（under-reset，老 ST-Link 适用）"),
                       QStringLiteral("under-reset"));
    m_connect->addItem(Tr::tr("连接前先复位一次（pre-reset，固件改过调试脚时用）"),
                       QStringLiteral("pre-reset"));

    m_serial = new QLineEdit(this);
    m_serial->setPlaceholderText(Tr::tr("探针序列号；留空 = 自动选（多探针时要求唯一或前缀匹配）"));

    m_probeCombo = new QComboBox(this);
    m_probeCombo->setEnabled(false);
    m_probeCombo->addItem(Tr::tr("还没探测——点右边的按钮"), QString());

    m_scan = new QPushButton(Tr::tr("探测探针"), this);

    m_hint = new QLabel(this);
    m_hint->setWordWrap(true);
    m_scanStatus = new QLabel(this);
    m_scanStatus->setWordWrap(true);

    auto *form = new QFormLayout;
    form->addRow(Tr::tr("调试后端："), m_backend);
    form->addRow(Tr::tr("探针序列号："), m_serial);
    auto *probeRow = new QHBoxLayout;
    probeRow->addWidget(m_probeCombo, 1);
    probeRow->addWidget(m_scan);
    form->addRow(QString(), probeRow);
    form->addRow(Tr::tr("探针类型（仅 OpenOCD）："), m_probeKind);
    form->addRow(Tr::tr("连接模式："), m_connect);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel,
                                         this);
    m_save = buttons->button(QDialogButtonBox::Save);
    connect(buttons, &QDialogButtonBox::accepted, this, &DebuggerSettingsDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *root = new QVBoxLayout(this);
    root->addLayout(form);
    root->addWidget(m_hint);
    root->addWidget(m_scanStatus);
    root->addWidget(buttons);

    if (!m_data.valid) {
        m_hint->setText(Tr::tr("🔴 读不到 mcupack/mcu_project.json：%1").arg(m_data.error));
        if (m_save)
            m_save->setEnabled(false);
        m_scan->setEnabled(false);
        return;
    }

    for (int i = 0; i < m_backend->count(); ++i) {
        if (m_backend->itemData(i).toString() == m_data.debug.backend)
            m_backend->setCurrentIndex(i);
    }
    for (int i = 0; i < m_probeKind->count(); ++i) {
        if (m_probeKind->itemData(i).toString() == m_data.debug.probeKind)
            m_probeKind->setCurrentIndex(i);
    }
    for (int i = 0; i < m_connect->count(); ++i) {
        if (m_connect->itemData(i).toString() == m_data.debug.connectMode)
            m_connect->setCurrentIndex(i);
    }
    m_serial->setText(m_data.debug.probeSerial);

    m_backends = Infra::ProbeDetector::defaultBackends(m_settings.env().toolsRoot());

    connect(m_backend, &QComboBox::currentIndexChanged, this,
            [this] { refreshBackendHint(); });
    connect(m_scan, &QPushButton::clicked, this, &DebuggerSettingsDialog::startProbeScan);
    connect(m_probeCombo, &QComboBox::activated, this, [this](int index) {
        const QString uid = m_probeCombo->itemData(index).toString();
        if (!uid.isEmpty())
            m_serial->setText(uid);
    });
    refreshBackendHint();
}

void DebuggerSettingsDialog::refreshBackendHint()
{
    const QString backend = m_backend->currentData().toString();
    if (backend == QLatin1String("openocd")) {
        m_probeKind->setEnabled(true);
        m_hint->setText(Tr::tr("OpenOCD 靠「探针类型」选 interface 配置，pyOCD/J-Link 不用这一项。"));
    } else {
        m_probeKind->setEnabled(false);
        if (backend == QLatin1String("pyocd"))
            m_hint->setText(Tr::tr("pyOCD：探针序列号留空自动选；填前缀（≥8 位）可容忍重插后序列号尾段漂移。"));
        else
            m_hint->setText(Tr::tr("J-Link：序列号来自 J-Link Commander；留空 = 自动选唯一探针。"));
    }
}

void DebuggerSettingsDialog::startProbeScan()
{
    if (m_scanTask)
        return;
    m_scan->setEnabled(false);
    m_scanStatus->setText(Tr::tr("正在探测探针（pyOCD / J-Link，几秒钟）…"));
    m_scanTask = new App::ProbeScanTask(m_backends, this);
    connect(m_scanTask, &QThread::finished, this, &DebuggerSettingsDialog::applyScanResults);
    m_scanTask->start();
}

void DebuggerSettingsDialog::applyScanResults()
{
    if (!m_scanTask)
        return;
    const QList<ProbeScanResult> results = m_scanTask->results();
    m_scanTask->deleteLater();
    m_scanTask = nullptr;
    m_scan->setEnabled(true);

    QStringList lines;
    m_probeCombo->blockSignals(true);
    m_probeCombo->clear();
    for (const ProbeScanResult &r : results) {
        if (!r.ok)
            continue;
        for (const ProbeInfo &p : r.probes) {
            if (p.uniqueId.trimmed().isEmpty())
                continue;
            const QString label = QStringLiteral("%1（%2）")
                                      .arg(p.describe(), Infra::probeKindName(p.kind));
            m_probeCombo->addItem(label, p.uniqueId.trimmed());
        }
        if (!r.error.isEmpty() && !r.noProbesReported)
            lines << r.error;
    }
    if (m_probeCombo->count() == 0)
        m_probeCombo->addItem(Tr::tr("没有可选的探针"), QString());
    m_probeCombo->blockSignals(false);
    m_probeCombo->setEnabled(m_probeCombo->count() > 0);

    if (m_probeCombo->count() > 0 && m_probeCombo->itemData(0).isValid()
        && !m_probeCombo->itemData(0).toString().isEmpty()) {
        // 已填的序列号仍在在线清单里就高亮它；不在也不动用户的填写
        const QString current = m_serial->text().trimmed();
        for (int i = 0; i < m_probeCombo->count(); ++i) {
            const QString uid = m_probeCombo->itemData(i).toString();
            if (uid == current || (!current.isEmpty() && uid.startsWith(current))) {
                m_probeCombo->setCurrentIndex(i);
                break;
            }
        }
        m_scanStatus->setText(Tr::tr("✅ 探测到 %1 个可用探针；点选后自动填进序列号框。")
                                  .arg(m_probeCombo->count()));
    } else {
        m_scanStatus->setText(lines.isEmpty()
                                  ? Tr::tr("未探测到可用探针（检查 USB 与驱动）")
                                  : Tr::tr("🔴 探测失败：%1").arg(lines.join(QLatin1Char('；'))));
    }
}

void DebuggerSettingsDialog::save()
{
    if (!m_data.valid)
        return;
    // 保存时重读一遍再只改本对话框管的四项：不覆盖用户在 Run 页改的其他字段
    App::McuProject fresh = App::McuProject::read(
        QDir(m_projectDir).filePath(QLatin1String(McuPack::App::kMcuProjectJsonRelPath)));
    if (!fresh.valid) {
        m_scanStatus->setText(Tr::tr("🔴 读不到 mcupack/mcu_project.json：%1").arg(fresh.error));
        return;
    }
    App::McuProjectDebug next = fresh.debug;
    next.backend = m_backend->currentData().toString();
    next.probeSerial = m_serial->text().trimmed();
    next.probeKind = m_backend->currentData().toString() == QLatin1String("openocd")
                         ? m_probeKind->currentData().toString()
                         : QString();
    next.connectMode = m_connect->currentData().toString();

    QString error;
    if (!App::McuProject::updateDebug(
            QDir(m_projectDir).filePath(QLatin1String(McuPack::App::kMcuProjectJsonRelPath)), next,
            &error)) {
        m_scanStatus->setText(Tr::tr("🔴 保存失败：%1").arg(error));
        return;
    }
    accept();
}

} // namespace McuPack::Ui
