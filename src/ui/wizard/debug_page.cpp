// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcupacktr.h"
#include "theme_palette.h"
#include "wizard/debug_page.h"

#include "settings_store.h"
#include "error_codes.h"
#include "probe_scan_task.h"
#include "probe/probe_detector.h"
#include "probe/probe_selector.h"
#include "debugserver/debug_server_supervisor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace McuPack::Ui {

using Infra::ProbeInfo;
using Infra::ProbeScanResult;

DebugPage::DebugPage(App::SettingsStore &settings, QWidget *parent)
    : QWizardPage(parent)
    , m_settings(settings)
{
    setTitle(tr("P5 · 调试与烧录"));
    setSubTitle(tr("这些值会写进 mcupack/mcu_project.json 的 debug 段。"
                   "编码阶段用不上调试器——探针可以先不配，编译完 F5 下载时自动扫描在线探针，"
                   "之后随时从 MCU Pack 菜单的「调试器设置…」修改。"));

    m_pyocdDir = settings.env().read().pyocdDir;
    m_jlinkDir = settings.env().read().jlinkDir;
    m_openocdDir = settings.env().read().openocdDir;
    m_backends = Infra::ProbeDetector::defaultBackends(settings.env().toolsRoot());

    m_backend = new QComboBox(this);
    m_backend->addItem(Tr::tr("pyOCD（默认）"), QStringLiteral("pyocd"));
    m_backend->addItem(QStringLiteral("J-Link GDB Server"), QStringLiteral("jlink"));
    m_backend->addItem(Tr::tr("OpenOCD（兜底）"), QStringLiteral("openocd"));
    for (int i = 0; i < m_backend->count(); ++i) {
        if (m_backend->itemData(i).toString() == settings.debug().read().backend)
            m_backend->setCurrentIndex(i);
    }

    m_serial = new QLineEdit(this);
    m_serial->setPlaceholderText(tr("可以先留空 = 下载时自动扫描（多探针时要求唯一或前缀匹配）"));
    m_serial->setObjectName(QStringLiteral("debugProbeSerial"));

    m_probeCombo = new QComboBox(this);
    m_probeCombo->setObjectName(QStringLiteral("debugProbeCombo"));
    m_probeCombo->setEnabled(false);
    m_probeCombo->addItem(tr("还没探测——点右边的按钮"), QString());

    m_scan = new QPushButton(tr("探测探针"), this);
    m_scan->setObjectName(QStringLiteral("debugProbeScan"));

    m_connect = new QComboBox(this);
    m_connect->setObjectName(QStringLiteral("debugConnectMode"));
    m_connect->addItem(tr("正常连接"), QStringLiteral("auto"));
    m_connect->addItem(tr("连接期间保持复位（under-reset，老 ST-Link 适用）"),
                       QStringLiteral("under-reset"));
    m_connect->addItem(tr("连接前先复位一次（pre-reset，固件改过调试脚时用）"),
                       QStringLiteral("pre-reset"));
    m_connect->setCurrentIndex(0);

    m_erase = new QComboBox(this);
    m_erase->setObjectName(QStringLiteral("debugEraseMode"));
    m_erase->addItem(tr("区域擦除（按扇区，速度快）"), QStringLiteral("sector"));
    m_erase->addItem(tr("全芯片擦除（整片抹平，慢；换镜像/救砖用）"), QStringLiteral("chip"));
    m_erase->setCurrentIndex(settings.debug().read().eraseMode == QLatin1String("chip") ? 1 : 0);

    m_port = new QSpinBox(this);
    m_port->setRange(1024, 65535);
    m_port->setValue(settings.debug().read().portBase);

    m_timeout = new QSpinBox(this);
    m_timeout->setRange(5, 300);
    m_timeout->setSuffix(tr(" 秒"));
    m_timeout->setValue(settings.debug().read().timeoutSec);

    // v2.163（§6.6.22 定盘 3）：向导的「调试时冻结 IWDG（D31 建议③）」复选框删除——
    // M48 后固件 SystemInit 末尾无条件注入 DBGMCU 冻结位（调试器在位才生效），
    // 生成器 req.freezeWatchdog 固定 true = json 默认值，生成物与旧工程兼容。

    m_verify = new QCheckBox(tr("烧录后校验（读回比对）"), this);
    m_verify->setChecked(settings.debug().read().flashVerify);

    m_hint = new QLabel(this);
    m_hint->setWordWrap(true);

    m_scanStatus = new QLabel(this);
    m_scanStatus->setWordWrap(true);

    QFormLayout *form = new QFormLayout;
    form->addRow(tr("后端："), m_backend);

    auto *probeRow = new QHBoxLayout;
    probeRow->addWidget(m_probeCombo, 1);
    probeRow->addWidget(m_scan);
    form->addRow(tr("探针（可选）："), m_serial);
    form->addRow(QString(), probeRow);
    form->addRow(tr("连接模式："), m_connect);
    form->addRow(tr("烧录擦除："), m_erase);
    form->addRow(tr("GDB Server 起始端口："), m_port);
    form->addRow(tr("调试超时："), m_timeout);
    form->addRow(QString(), m_verify);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->addLayout(form);
    root->addWidget(m_hint);
    root->addWidget(m_scanStatus);
    root->addStretch(1);

    connect(m_backend, &QComboBox::currentIndexChanged, this, [this] {
        refreshBackendHint();
        refreshState();
    });
    connect(m_scan, &QPushButton::clicked, this, &DebugPage::startProbeScan);
    connect(m_probeCombo, &QComboBox::activated, this, [this](int index) {
        // 手改也记住：D30 的"记住上次序列号"包括用户显式选的场景
        const QString uid = m_probeCombo->itemData(index).toString();
        if (!uid.isEmpty())
            m_serial->setText(uid);
    });
    connect(m_serial, &QLineEdit::textChanged, this, [this] { refreshState(); });

    refreshBackendHint();
    refreshState();
}

DebugPage::~DebugPage()
{
    // 页面销毁时扫描可能还在跑：先断开再接住线程（同 PackDevicePage 的纪律）
    if (m_scanTask) {
        m_scanTask->disconnect(this);
        delete m_scanTask;   // ProbeScanTask 析构里会 wait
        m_scanTask = nullptr;
    }
}

QString DebugPage::backend() const
{
    return m_backend->currentData().toString();
}

QString DebugPage::probeSerial() const
{
    return m_serial->text().trimmed();
}

QString DebugPage::connectMode() const
{
    return m_connect->currentData().toString();
}

QString DebugPage::eraseMode() const
{
    return m_erase->currentData().toString();
}

int DebugPage::portBase() const
{
    return m_port->value();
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
    const Infra::DebugBackend kind = Infra::debugBackendFromName(backend());
    QString dir;
    if (kind == Infra::DebugBackend::PyOcd)
        dir = m_pyocdDir;
    else if (kind == Infra::DebugBackend::JLink)
        dir = m_jlinkDir;
    else
        dir = m_openocdDir;

    // 与诊断、mcupack_debug 同一口径：显式目录 → 工具根 sdk/<tool> → PATH（v2.37）。
    // 原来只查设置目录，于是"工具根下装了 pyocd、设置目录留空"会被误报成红字。
    const QString path =
        Infra::resolveDebugServerExecutable(kind, dir, m_settings.env().toolsRoot());
    if (path.isEmpty()) {
        // v2.89 M28：UI 一行式挂 MCU-E030（tr 字面量不动，i18n .ts 不受影响）
        m_hint->setText(Domain::errorTag(QStringLiteral("MCU-E030"))
                        + tr("🔴 没找到 %1（设置目录、工具根 sdk、PATH 都没有）；"
                             "生成不受影响，但 P0-3 之前点不了调试。")
                              .arg(Infra::debugServerExecutableNames(kind).constFirst()));
        m_hint->setStyleSheet(statusStyle(statusError()));
        return;
    }
    m_hint->setText(tr("🟢 找到：%1").arg(QDir::toNativeSeparators(path)));
    m_hint->setStyleSheet(statusStyle(statusSuccess()));
}

void DebugPage::refreshState()
{
    emit completeChanged();
}

void DebugPage::startProbeScan()
{
    // 重复点击直接拦下（M61 的防重入纪律）
    if (m_scanTask)
        return;

    m_scan->setEnabled(false);
    m_probeCombo->setEnabled(false);
    m_scanStatus->setText(tr("正在探测探针（pyOCD / J-Link，几秒钟）…"));
    m_scanStatus->setStyleSheet(QString());

    m_scanTask = new App::ProbeScanTask(m_backends, this);
    connect(m_scanTask, &QThread::finished, this, [this] {
        if (!m_scanTask)
            return;
        const QList<ProbeScanResult> results = m_scanTask->results();
        m_scanTask->deleteLater();
        m_scanTask = nullptr;
        m_scan->setEnabled(true);

        Infra::ProbeInfo picked;
        QString reason;
        const bool found = Infra::selectProbe(results, m_settings.debug().read().probePreference,
                                              m_settings.debug().read().lastProbeSerial,
                                              &picked, &reason);
        if (!found) {
            m_probeCombo->clear();
            m_probeCombo->addItem(tr("没有可选的探针"), QString());
            // v2.89 M28：扫描失败一行式挂 MCU-E001（前缀 + 原选择器 reason 全保留）。
            // v2.185：橙色警告而非红色错误——探针是可选项，别让用户以为向导走不下去。
            m_scanStatus->setText(tr("🟡 %1\n%2\n\n"
                                     "不阻塞：探针可以不配，直接点「下一步」——编码阶段用不上调试器。\n"
                                     "现在插上烧录器（J-Link / ST-Link / DAP-Link）后点「探测探针」重试也行；\n"
                                     "或者继续生成，编译完按 F5 下载时会自动扫描在线探针，到时再插再扫都可以。")
                                      .arg(Domain::errorTag(QStringLiteral("MCU-E001")), reason));
            m_scanStatus->setStyleSheet(statusStyle(statusWarning()));
            refreshState();
            return;
        }

        m_probeCombo->blockSignals(true);
        m_probeCombo->clear();
        int pickIndex = 0;
        for (const ProbeScanResult &r : results) {
            if (!r.ok)
                continue;
            for (const ProbeInfo &p : r.probes) {
                if (p.uniqueId.trimmed().isEmpty())
                    continue;
                const QString label = QStringLiteral("%1（%2）")
                                          .arg(p.describe(), Infra::probeKindName(p.kind));
                m_probeCombo->addItem(label, p.uniqueId.trimmed());
                if (QString::compare(p.uniqueId.trimmed(), picked.uniqueId.trimmed(),
                                     Qt::CaseInsensitive) == 0)
                    pickIndex = m_probeCombo->count() - 1;
            }
        }
        m_probeCombo->blockSignals(false);
        m_probeCombo->setEnabled(m_probeCombo->count() > 0);
        m_probeCombo->setCurrentIndex(pickIndex);

        adoptProbe(picked, reason);
    });
    m_scanTask->start();
}

void DebugPage::adoptProbe(const ProbeInfo &probe, const QString &reason)
{
    m_serial->setText(probe.uniqueId.trimmed());

    App::DebugOptions opt = m_settings.debug().read();
    if (opt.lastProbeSerial != probe.uniqueId.trimmed()) {
        opt.lastProbeSerial = probe.uniqueId.trimmed();
        m_settings.debug().write(opt);
    }

    m_scanStatus->setText(tr("🟢 已选 %1 —— %2").arg(probe.describe(), reason));
    m_scanStatus->setStyleSheet(statusStyle(statusSuccess()));
    refreshState();
}

} // namespace McuPack::Ui
