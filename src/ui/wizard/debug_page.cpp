// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "wizard/debug_page.h"

#include "settings_store.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QVBoxLayout>

namespace McuPack::Ui {

DebugPage::DebugPage(App::SettingsStore &settings, QWidget *parent)
    : QWizardPage(parent)
{
    setTitle(tr("P5 · 调试与烧录"));
    setSubTitle(tr("这些值会写进 mcupack/mcu_project.json 的 debug 段；真正启动调试在 P0-3。"));

    m_pyocdDir = settings.env().read().pyocdDir;
    m_jlinkDir = settings.env().read().jlinkDir;
    m_openocdDir = settings.env().read().openocdDir;

    m_backend = new QComboBox(this);
    m_backend->addItem(QStringLiteral("pyOCD（默认）"), QStringLiteral("pyocd"));
    m_backend->addItem(QStringLiteral("J-Link GDB Server"), QStringLiteral("jlink"));
    m_backend->addItem(QStringLiteral("OpenOCD（兜底）"), QStringLiteral("openocd"));
    for (int i = 0; i < m_backend->count(); ++i) {
        if (m_backend->itemData(i).toString() == settings.debug().read().backend)
            m_backend->setCurrentIndex(i);
    }

    m_serial = new QLineEdit(this);
    m_serial->setPlaceholderText(tr("探针序列号；留空 = 自动选第一个（D30）"));

    m_port = new QSpinBox(this);
    m_port->setRange(1024, 65535);
    m_port->setValue(settings.debug().read().portBase);

    m_timeout = new QSpinBox(this);
    m_timeout->setRange(5, 300);
    m_timeout->setSuffix(tr(" 秒"));
    m_timeout->setValue(settings.debug().read().timeoutSec);

    m_freeze = new QCheckBox(tr("调试时冻结 IWDG（D31 建议③）"), this);
    m_freeze->setChecked(settings.debug().read().freezeWatchdog);

    m_verify = new QCheckBox(tr("烧录后校验（读回比对）"), this);
    m_verify->setChecked(settings.debug().read().flashVerify);

    m_hint = new QLabel(this);
    m_hint->setWordWrap(true);

    QFormLayout *form = new QFormLayout;
    form->addRow(tr("后端："), m_backend);
    form->addRow(tr("探针："), m_serial);
    form->addRow(tr("GDB Server 起始端口："), m_port);
    form->addRow(tr("调试超时："), m_timeout);
    form->addRow(QString(), m_freeze);
    form->addRow(QString(), m_verify);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->addLayout(form);
    root->addWidget(m_hint);
    root->addStretch(1);

    connect(m_backend, &QComboBox::currentIndexChanged, this, [this] {
        refreshBackendHint();
        refreshState();
    });

    refreshBackendHint();
    refreshState();
}

QString DebugPage::backend() const
{
    return m_backend->currentData().toString();
}

QString DebugPage::probeSerial() const
{
    return m_serial->text().trimmed();
}

int DebugPage::portBase() const
{
    return m_port->value();
}

bool DebugPage::freezeWatchdog() const
{
    return m_freeze->isChecked();
}

bool DebugPage::flashVerify() const
{
    return m_verify->isChecked();
}

int DebugPage::debugTimeoutSec() const
{
    return m_timeout->value();
}

bool DebugPage::isComplete() const
{
    // 后端可执行缺失不拦：工程本身没问题，用户可能打算装好再调；
    // 但要在页面上说清楚，别让人以为"点 F5 就该通"。
    return true;
}

void DebugPage::refreshBackendHint()
{
    const QString backend = this->backend();
    QString exe;
    QString dir;
    if (backend == QLatin1String("pyocd")) {
        dir = m_pyocdDir;
        exe = QStringLiteral("pyocd.exe");
    } else if (backend == QLatin1String("jlink")) {
        dir = m_jlinkDir;
        exe = QStringLiteral("JLinkGDBServerCL.exe");
    } else {
        dir = m_openocdDir;
        exe = QStringLiteral("openocd.exe");
    }

    if (dir.isEmpty()) {
        m_hint->setText(tr("🔴 设置页里还没配 %1 的目录；生成不受影响，但 P0-3 之前点不了调试。")
                            .arg(exe));
        m_hint->setStyleSheet(QStringLiteral("color:#c0392b;"));
        return;
    }
    const QString path = QDir(dir).filePath(exe);
    if (!QFileInfo(path).isFile()) {
        m_hint->setText(tr("🔴 %1 下没有 %2。").arg(QDir::toNativeSeparators(dir), exe));
        m_hint->setStyleSheet(QStringLiteral("color:#c0392b;"));
        return;
    }
    m_hint->setText(tr("🟢 找到：%1").arg(QDir::toNativeSeparators(path)));
    m_hint->setStyleSheet(QStringLiteral("color:#1e8449;"));
}

void DebugPage::refreshState()
{
    emit completeChanged();
}

} // namespace McuPack::Ui
