// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M45 串口 printf 终端实现。v2.65 攒批/hex/状态行见 serial_pane.h / §6.6.11。

#include "serial_pane.h"

#include "serial/serial_link.h"
#include "settings_groups.h"
#include "settings_options.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTextCursor>
#include <QTime>
#include <QTimer>
#include <QVBoxLayout>

namespace McuPack::Ide {

namespace {
constexpr int kMaxBlocks = 20000;        // 回显环形上限：约对应 §6.6.10 的 1 MB 量级
constexpr int kFlushIntervalMs = 30;     // 攒批窗口（§6.6.11 定盘 2，参考 serial-port 同参）
constexpr int kMuteIntervalMs = 50;      // 连接静默期：CH340 同步抖动窗口（§6.6.13 定盘 1）
constexpr int kHexBytesPerLine = 32;     // HEX 模式每行字节数（96 列以内）
constexpr int kMaxPending = 4096;        // 无换行长流保尾上限

// 含坏字节的行整体降级字节级转义：可打印 ASCII 与 \t 原样、其余 \xNN（§6.6.13 定盘 2）
QString escapeBytes(const QByteArray &line)
{
    QString out;
    out.reserve(line.size() * 4);
    for (char raw : line) {
        const uchar b = uchar(raw);
        if ((b >= 0x20 && b <= 0x7E) || b == '\t') {
            out += QLatin1Char(raw);
        } else {
            out += QLatin1String("\\x");
            out += QString::number(b, 16).rightJustified(2, QLatin1Char('0')).toUpper();
        }
    }
    return out;
}
}

QString renderTextLine(const QByteArray &line)
{
    const QString text = QString::fromUtf8(line);
    // U+FFFD 只会来自坏字节（fromUtf8 的替换符）；坏行整行转义，合法中文行不受影响
    if (!text.contains(QChar::ReplacementCharacter))
        return text;
    return escapeBytes(line);
}

SerialPaneWidget::SerialPaneWidget(Infra::ISerialLink *link, App::SerialSettings *settings,
                                   QWidget *parent)
    : QWidget(parent), m_link(link), m_settings(settings)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *bar = new QHBoxLayout;
    bar->setContentsMargins(4, 2, 4, 2);

    m_portCombo = new QComboBox(this);
    m_portCombo->setMinimumContentsLength(12);
    m_portCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_baudCombo = new QComboBox(this);
    // printf 工程固定 115200 生成（syscalls.c），其余波特率给非工程链路的调试留口
    for (int baud : {9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600})
        m_baudCombo->addItem(QString::number(baud), baud);
    m_baudCombo->setCurrentIndex(m_baudCombo->findData(115200));
    m_modeCombo = new QComboBox(this);
    m_modeCombo->setObjectName(QStringLiteral("displayModeCombo"));
    m_modeCombo->addItem(tr("文本"), QStringLiteral("text"));
    m_modeCombo->addItem(QStringLiteral("HEX"), QStringLiteral("hex"));
    m_connectButton = new QPushButton(tr("连接"), this);
    m_connectButton->setObjectName(QStringLiteral("connectButton"));
    m_clearButton = new QPushButton(tr("清屏"), this);
    m_autoScroll = new QCheckBox(tr("自动滚动"), this);
    m_autoScroll->setObjectName(QStringLiteral("autoScrollCheck"));
    m_autoScroll->setChecked(true);
    m_timestamp = new QCheckBox(tr("时间戳"), this);
    m_timestamp->setObjectName(QStringLiteral("timestampCheck"));
    m_timestamp->setToolTip(tr("行首加本地时间 HH:mm:ss.zzz"));
    m_baudCombo->setObjectName(QStringLiteral("baudCombo"));
    m_portCombo->setObjectName(QStringLiteral("portCombo"));

    bar->addWidget(m_portCombo);
    bar->addWidget(m_baudCombo);
    bar->addWidget(m_modeCombo);
    bar->addWidget(m_connectButton);
    bar->addWidget(m_clearButton);
    bar->addWidget(m_autoScroll);
    bar->addWidget(m_timestamp);
    bar->addStretch(1);
    layout->addLayout(bar);

    // 状态行（§6.6.11 定盘 4）：窗格内灰色一行，连接/断开/失败/串口消息都在这
    m_statusLabel = new QLabel(this);
    m_statusLabel->setObjectName(QStringLiteral("statusLabel"));
    m_statusLabel->setStyleSheet(QStringLiteral("color: gray; padding-left: 4px;"));
    m_statusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_statusLabel->hide();   // 没有状态变化前不占地方
    layout->addWidget(m_statusLabel);

    m_text = new QPlainTextEdit(this);
    m_text->setReadOnly(true);
    m_text->setMaximumBlockCount(kMaxBlocks);
    m_text->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_text->setPlaceholderText(tr("连接串口后，MCU 的 printf 输出会显示在这里。"));
    layout->addWidget(m_text, 1);

    // 30ms 攒批：bytesReceived 只攒 m_pending，到点统一切行上屏
    // （挡 9600~115200 下的单字节 readyRead 风暴，不改主线程模型）
    m_flushTimer = new QTimer(this);
    m_flushTimer->setObjectName(QStringLiteral("flushTimer"));  // D47：测试据此断言攒批定时器状态
    m_flushTimer->setInterval(kFlushIntervalMs);
    m_flushTimer->setSingleShot(true);
    connect(m_flushTimer, &QTimer::timeout, this, &SerialPaneWidget::flushPending);

    // 连接静默期：打开端口瞬间 CH340 波特率未同步稳，头 50ms 字节不可信，丢弃
    m_muteTimer = new QTimer(this);
    m_muteTimer->setObjectName(QStringLiteral("muteTimer"));  // D47：测试据此断言静默期状态
    m_muteTimer->setInterval(kMuteIntervalMs);
    m_muteTimer->setSingleShot(true);

    connect(m_connectButton, &QPushButton::clicked, this, [this] {
        if (!m_link)   // D66：插件已卸载、link 被 detach，按钮残留点击不再解引用
            return;
        if (m_connected) {
            m_pendingError.clear();   // 手动断开不继承上一次错误
            m_link->close();
            return;
        }
        const QString port = m_portCombo->currentText();
        if (port.isEmpty())
            return;
        const int baud = m_baudCombo->currentData().toInt();
        if (!m_link->open(port, baud)) {
            // 失败提示由 errorOccurred 分支给出；状态行再补一句「连接失败」语义
            setStatus(tr("[连接失败：%1]").arg(m_link->lastError()));
            return;
        }
        if (m_settings) {
            App::SerialOptions opt = m_settings->read();
            opt.lastPort = port;
            opt.lastBaud = baud;
            m_settings->write(opt);
        }
    });
    connect(m_clearButton, &QPushButton::clicked, this, &SerialPaneWidget::clear);
    connect(m_link, &Infra::ISerialLink::stateChanged, this, [this](bool open) {
        m_connected = open;
        updateConnectUi();
        // 静默期只跟连接态走：连接启动（丢同步抖动字节），断开停表
        if (open)
            m_muteTimer->start();
        else
            m_muteTimer->stop();
        if (open) {
            m_pendingError.clear();
            setStatus(tr("[已连接 %1 @%2]")
                          .arg(m_portCombo->currentText()).arg(m_baudCombo->currentData().toInt()));
        } else if (!m_pendingError.isEmpty()) {
            // 拔出探测/ResourceError 的真实序列是 errorOccurred → close → stateChanged(false)。
            // 三条都落在同一个 QLabel，旧实现让「[已断开]」把错误原因冲掉；这里合并成一行，
            // 让「为什么断开」与「已断开」同时可见（§6.6.12 定盘 5 的验收要求）。
            setStatus(tr("[串口错误] %1 · [已断开]").arg(m_pendingError));
            m_pendingError.clear();
        } else {
            setStatus(tr("[已断开]"));
        }
    });
    connect(m_link, &Infra::ISerialLink::errorOccurred, this, [this](const QString &msg) {
        m_pendingError = msg;
        setStatus(tr("[串口错误] %1").arg(msg));
    });
    connect(m_link, &Infra::ISerialLink::noticeOccurred, this, [this](const QString &msg) {
        setStatus(tr("[串口] %1").arg(msg));
    });
    connect(m_link, &Infra::ISerialLink::bytesReceived, this,
            [this](const QByteArray &data) { queueChunk(data); });

    // 显示模式切换：立即生效于后续数据（不重放历史）；已攒未显示的字节按新模式渲染
    connect(m_modeCombo, &QComboBox::currentIndexChanged, this, [this](int) {
        if (m_settings) {
            App::SerialOptions opt = m_settings->read();
            opt.lastDisplayMode = m_modeCombo->currentData().toString();
            m_settings->write(opt);
        }
        m_flushTimer->start();
    });
    // 时间戳切换：落档 + 对后续 flush 生效（不重排历史，§6.6.12 定盘 3）
    connect(m_timestamp, &QCheckBox::toggled, this, [this](bool on) {
        if (m_settings) {
            App::SerialOptions opt = m_settings->read();
            opt.showTimestamp = on;
            m_settings->write(opt);
        }
    });
    // 自动滚动同样落档（F2）：原来只从设置回填、改了不写回，重启丢失用户选择
    connect(m_autoScroll, &QCheckBox::toggled, this, [this](bool on) {
        if (m_settings) {
            App::SerialOptions opt = m_settings->read();
            opt.autoScroll = on;
            m_settings->write(opt);
        }
    });

    refreshPorts();
    if (m_settings) {
        const App::SerialOptions opt = m_settings->read();
        if (!opt.lastPort.isEmpty()) {
            const int at = m_portCombo->findText(opt.lastPort);
            if (at >= 0)
                m_portCombo->setCurrentIndex(at);
        }
        const int at = m_baudCombo->findData(opt.lastBaud);
        if (at >= 0)
            m_baudCombo->setCurrentIndex(at);
        const int mode = m_modeCombo->findData(opt.lastDisplayMode);
        if (mode >= 0)
            m_modeCombo->setCurrentIndex(mode);
        m_timestamp->setChecked(opt.showTimestamp);
        m_autoScroll->setChecked(opt.autoScroll);
    }
    updateConnectUi();
}

void SerialPaneWidget::detachLink()
{
    // D66：插件卸载时 link 即将被删，而本 widget 由 IDE 持有可能晚于 link 销毁。
    // 先断开所有 link→widget 信号（否则 link 析构时虽自动断开，但 widget 的按钮
    // lambda 仍会调 m_link），再置空，后续任何直接调用因判空而安全。
    if (m_link) {
        disconnect(m_link, nullptr, this, nullptr);
        m_link = nullptr;
    }
    m_connected = false;
    updateConnectUi();
}

void SerialPaneWidget::clear()
{
    m_pending.clear();
    m_text->clear();
}

void SerialPaneWidget::refreshPorts()
{
    const QString keep = m_portCombo->currentText();
    m_portCombo->clear();
    // D66：link 可能已被 detach（插件卸载），此时无端口可枚举
    const QStringList ports = m_link ? m_link->availablePortNames() : QStringList{};
    m_portCombo->addItems(ports);
    const int at = m_portCombo->findText(keep);
    m_portCombo->setCurrentIndex(at >= 0 ? at : 0);
}

void SerialPaneWidget::updateConnectUi()
{
    m_connectButton->setText(m_connected ? tr("断开") : tr("连接"));
    m_portCombo->setEnabled(!m_connected);
    m_baudCombo->setEnabled(!m_connected);
}

void SerialPaneWidget::setStatus(const QString &text)
{
    m_statusLabel->setText(text);
    m_statusLabel->show();
}

QString SerialPaneWidget::timestampPrefix() const
{
    if (!m_timestamp->isChecked())
        return QString();
    return QTime::currentTime().toString(QStringLiteral("HH:mm:ss.zzz")) + QLatin1Char(' ');
}

void SerialPaneWidget::queueChunk(const QByteArray &data)
{
    if (m_muteTimer->isActive())
        return;   // 连接静默期（§6.6.13 定盘 1）：打开端口瞬间的同步抖动字节直接丢
    m_pending += data;
    // D71：HEX 模式无行边界，flushPending 会整批 renderHex——持续数据流反复
    // restart 攒批定时器期间 m_pending 可无界增长，单次渲染数 MB 长卡顿。
    // HEX 丢最旧字节不破坏行结构，按 kMaxPending 保尾（与文本无换行流同口径）。
    if (m_modeCombo->currentData() == QLatin1String("hex") && m_pending.size() > kMaxPending)
        m_pending = m_pending.right(kMaxPending);
    // 已在攒批窗口内则顺延（持续到流不断重启定时器，攒成大批一次画）
    m_flushTimer->start();
}

void SerialPaneWidget::flushPending()
{
    if (m_pending.isEmpty())
        return;
    if (m_modeCombo->currentData() == QLatin1String("hex")) {
        // 二进制流没有行边界：整批直接 hex 渲染，不走行缓冲
        // D71：防御性保尾——模式切到 HEX 前攒的文本缓冲可能已超大，避免单次渲染卡顿
        if (m_pending.size() > kMaxPending)
            m_pending = m_pending.right(kMaxPending);
        renderHex(m_pending);
        m_pending.clear();
        return;
    }
    flushText();
}

void SerialPaneWidget::flushText()
{
    // 戳值 = flush 时刻：30ms 攒批内多行会同戳（§6.6.12 定盘 2，接受）
    const QString stamp = timestampPrefix();
    int start = 0;
    for (int i = 0; i < m_pending.size(); ++i) {
        if (m_pending.at(i) != '\n')
            continue;
        // \r\n / \n 都收敛成一行；appendPlainText 会补换行，CR 必须剥掉
        QByteArray line = m_pending.mid(start, i - start);
        if (line.endsWith('\r'))
            line.chop(1);
        m_text->appendPlainText(stamp + renderTextLine(line));
        start = i + 1;
    }
    if (start > 0) {
        m_pending.remove(0, start);
    } else if (m_pending.size() > kMaxPending) {
        // 行太长（无换行的持续输出）：保 4 KB 尾部，防 m_pending 无界增长。
        // 保尾切点必须落在完整 UTF-8 序列起点：按字节硬切会把多字节字符（中文等）
        // 拦腰切开，保尾后首行解码出替换符。0x80~0xBF 是延续字节，向前跳过即
        // 回到序列起点（跨块的不完整尾巴本就留在 m_pending 等下一块补齐，
        // 见上方按 '\n' 切行逻辑）。
        int cut = m_pending.size() - kMaxPending;
        while (cut < m_pending.size() && uchar(m_pending.at(cut)) >= 0x80
               && uchar(m_pending.at(cut)) < 0xC0)
            ++cut;
        m_pending.remove(0, cut);
    }
    if (m_autoScroll->isChecked())
        m_text->moveCursor(QTextCursor::End);   // 追加后拉到末尾（QPlainTextEdit 光标在末尾时保持滚底）
}

void SerialPaneWidget::renderHex(const QByteArray &data)
{
    // 二进制没有行语义：每批只在首行打一戳（§6.6.12 定盘 2）
    QString out = timestampPrefix();
    for (int base = 0; base < data.size(); base += kHexBytesPerLine) {
        const int count = qMin(kHexBytesPerLine, data.size() - base);
        for (int i = 0; i < count; ++i) {
            if (i)
                out += QLatin1Char(' ');
            out += QString::number(uchar(data.at(base + i)), 16).rightJustified(2, QLatin1Char('0')).toUpper();
        }
        if (base + count < data.size())
            out += QLatin1Char('\n');
    }
    m_text->appendPlainText(out);
    if (m_autoScroll->isChecked())
        m_text->moveCursor(QTextCursor::End);
}

// ---------------------------------------------------------------- SerialPane（IOutputPane）

SerialPane::SerialPane(Infra::ISerialLink *link, App::SerialSettings *settings, QObject *parent)
    : IOutputPane(parent), m_link(link), m_settings(settings)
{
    // QtC 20：displayName / 状态栏优先级走 setter（非虚函数），id 是窗格的唯一识别符
    setId(Utils::Id("McuPack.SerialPane"));
    setDisplayName(tr("MCU 串口"));
    setPriorityInStatusBar(50);   // 普通档：低于编译输出，高于调试器杂项
}

SerialPane::~SerialPane()
{
    // D66：插件 shutdown 里先 delete m_serialPane 再 delete m_serialLink。
    // m_widget 归 IDE 输出窗格持有、可能晚于两者销毁，析构时先切断它对 link
    // 的借用，避免后续按钮点击/重枚举解引用已删的 link。
    if (m_widget)
        m_widget->detachLink();
}

QWidget *SerialPane::outputWidget(QWidget *parent)
{
    if (!m_widget)
        m_widget = new SerialPaneWidget(m_link, m_settings, parent);
    return m_widget;
}

void SerialPane::clearContents()
{
    if (m_widget)
        m_widget->clear();
}

void SerialPane::visibilityChanged(bool visible)
{
    if (visible && m_widget)
        m_widget->refreshPorts();   // 每次亮出窗格重枚举 COM 口（插拔 USB-TTL 后自然刷新）
}

void SerialPane::setFocus()
{
    if (m_widget)
        m_widget->setFocus();
}

bool SerialPane::hasFocus() const
{
    return m_widget && m_widget->hasFocus();
}

bool SerialPane::canFocus() const
{
    return m_widget != nullptr;
}

bool SerialPane::canNavigate() const
{
    return false;
}

bool SerialPane::canNext() const
{
    return false;
}

bool SerialPane::canPrevious() const
{
    return false;
}

void SerialPane::goToNext() {}

void SerialPane::goToPrev() {}

} // namespace McuPack::Ide
