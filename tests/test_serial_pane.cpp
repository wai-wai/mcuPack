// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 串口 printf 终端的真控件测试（v2.64 M45 / v2.65 §6.6.11）。
//
// CI 没有真 COM 口 —— ISerialLink 抽象就是为这一刻准备的：FakeLink 推字节流
// + 报固定端口名单，offscreen 真建 SerialPaneWidget，断言渲染 / 连接状态 /
// 设置落档与回填 / 环形截断 / 30ms 攒批 / hex 渲染 / 状态行。QSerialPortLink
// 本体不在此测（要真串口），逐码映射 serialErrorText 可离线断言；自动重连由
// 真机验收兜底（§6.6.11 验收条）。

#include "serial_pane/serial_pane.h"
#include "serial/serial_link.h"
#include "settings_scratch.h"
#include "settings_store.h"

#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QTimer>
#include <QtTest>

#include <functional>

using McuPack::App::ScratchSettingsStore;
using McuPack::Ide::SerialPaneWidget;
using McuPack::Infra::ISerialLink;
using McuPack::Infra::serialErrorText;

namespace {

// D47：负断言（攒批窗口内未上屏）不再依赖墙钟窗口。产品 queueChunk 每次 push
// 都重启 30ms 单发定时器，直接断言定时器 isActive() 即证明"仍在攒批、未到 flush
// 点"——这是确定性判据，CI 负载再大也不会因 qWait 睡过头而假红。见各用例。

// 产品的 flush 是 30ms SingleShot 定时器，到点依赖事件循环调度——固定短等待
// 在负载抖动下会错过到点（实测约 1/7 触发率，见 verify-L1 观察项）。正断言
// 一律轮询等条件成立（2s 超时才算失败）：断言语义不变，只修掉「60ms 必然
// 够」的错误时序假设，不放宽任何断言。
bool waitUntil(const std::function<bool()> &cond, int timeoutMs = 2000)
{
    if (cond())
        return true;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        QTest::qWait(10);
        if (cond())
            return true;
    }
    return false;
}

// 假链路：open/close 只翻状态、bytesReceived 手动推、端口名单固定——不碰任何硬件
class FakeLink final : public ISerialLink
{
public:
    explicit FakeLink(QObject *parent = nullptr) : ISerialLink(parent) {}

    bool open(const QString &portName, qint32 baudRate) override
    {
        if (m_failOpen) {
            m_lastError = QStringLiteral("无法打开串口：权限被拒绝（被其他程序占用？）");
            emit errorOccurred(m_lastError);
            emit stateChanged(false);
            return false;
        }
        m_open = true;
        m_lastPort = portName;
        m_lastBaud = baudRate;
        emit stateChanged(true);
        return true;
    }
    void close() override
    {
        if (!m_open)
            return;
        m_open = false;
        emit stateChanged(false);
    }
    bool isOpen() const override { return m_open; }
    QString lastError() const override { return m_lastError; }
    QStringList availablePortNames() const override { return { "COM5", "COM9" }; }

    void push(const QByteArray &data) { emit bytesReceived(data); }
    void fail(const QString &msg) { emit errorOccurred(msg); }
    // 复刻 QSerialPortLink 拔出时的真实信号序列（serial_link.cpp 轮询回调）：
    // errorOccurred(「…已拔出」) → close() → stateChanged(false)。
    // 旧用例 fail() 只发第一条，覆盖不到「断开提示冲掉错误提示」这个序列。
    void unplug(const QString &msg)
    {
        emit errorOccurred(msg);
        m_open = false;
        emit stateChanged(false);
    }

    QString m_lastPort;
    qint32 m_lastBaud = 0;
    QString m_lastError = QStringLiteral("no error");
    bool m_failOpen = false;   // 置位后 open() 走失败路径（连接失败状态行用例）

private:
    bool m_open = false;
};

QPlainTextEdit *textView(const SerialPaneWidget &pane)
{
    return pane.findChild<QPlainTextEdit *>();
}

QLabel *statusLabel(const SerialPaneWidget &pane)
{
    return pane.findChild<QLabel *>(QStringLiteral("statusLabel"));
}

QPushButton *connectButton(const SerialPaneWidget &pane)
{
    return pane.findChild<QPushButton *>(QStringLiteral("connectButton"));
}

} // namespace

class TestSerialPane : public QObject
{
    Q_OBJECT

private slots:
    void rendersLinesAcrossChunks();
    void utf8SequenceSplitAcrossChunks();
    void longStreamTrimKeepsUtf8Boundary();
    void connectRoundTripWritesSettings();
    void longLineBufferStaysBounded();
    void ringBufferTruncates();
    void debounceBatchesWithinWindow();
    void hexModeRendersBytes();
    void statusLineShowsConnectionAndErrors();
    void displayModeRemembered();
    void timestampPrefixAndMemory();
    void autoScrollRemembered();   // F2：自动滚动勾选落档并重建回填
    void unplugKeepsErrorAndDisconnectInStatus();
    void muteWindowDropsGarbledHead();
    void renderTextLineEscapesBadBytes();
    void mapsErrorsToChinese();
};

// 分包到达的字节要拼成完整行：\r\n 收敛、UTF-8 多字节跨界不坏
void TestSerialPane::rendersLinesAcrossChunks()
{
    FakeLink link;
    SerialPaneWidget pane(&link, nullptr);
    auto *text = textView(pane);
    QVERIFY(text);

    link.push("[mcupack] tick\r\n");
    link.push("[mcupack] ti");
    link.push("ck\r\n");           // 一行拆两个 chunk
    link.push(QByteArray("P5=0x") + QByteArray(1, char(0xE5)) + "\r\n");
    QVERIFY(waitUntil([&] { return text->toPlainText().contains(QLatin1String("P5=0x")); }));

    const QString body = text->toPlainText();
    QCOMPARE(body.count(QLatin1String("[mcupack] tick")), 2);
    QVERIFY(body.contains(QLatin1String("P5=0x")));
    QVERIFY(!body.contains(QLatin1Char('\r')));   // CR 必须剥干净
}

// 跨块拆开的多字节 UTF-8 序列：不完整尾巴留在 m_pending 等下一块补齐，
// 补齐后才解码上屏——任何拆法都不允许出替换符（R-P2）
void TestSerialPane::utf8SequenceSplitAcrossChunks()
{
    FakeLink link;
    SerialPaneWidget pane(&link, nullptr);
    auto *text = textView(pane);

    const QByteArray zh("\xE4\xB8\xAD");   // 「中」的 3 字节 UTF-8 序列
    link.push("A" + zh.left(1));           // 拆法一：头块只带到首字节
    link.push(zh.mid(1) + "B\r\n");        // 次块补齐后两字节 + 行尾
    link.push("C" + zh.left(2));           // 拆法二：头块带到前两字节
    link.push(zh.mid(2) + "D\r\n");
    QVERIFY(waitUntil([&] { return text->toPlainText().contains(QLatin1String("D")); }));

    const QString body = text->toPlainText();
    QVERIFY(body.contains(QStringLiteral("A中B")));
    QVERIFY(body.contains(QStringLiteral("C中D")));
    QVERIFY(!body.contains(QStringLiteral("\uFFFD")));   // 不允许替换符
}

// 无换行长流的 4 KB 保尾切点必须落在完整 UTF-8 序列边界：按字节硬切会把
// 多字节字符拦腰切开，保尾后首行解码出替换符（R-P2）。8192 % 3 == 1，
// 硬切点正好落在延续字节上——本例对旧实现是确定性红
void TestSerialPane::longStreamTrimKeepsUtf8Boundary()
{
    FakeLink link;
    SerialPaneWidget pane(&link, nullptr);
    auto *text = textView(pane);

    QByteArray stream;
    stream.reserve(8192);
    while (stream.size() < 8192)
        stream += QByteArray("\xE4\xB8\xAD");   // 无换行的「中」重复流
    stream.truncate(8192);                      // 尾部截出半个「中」，留待次块补齐
    link.push(stream);
    link.push("\xAD\r\nafter\r\n");
    QVERIFY(waitUntil([&] { return text->toPlainText().endsWith(QLatin1String("after")); }));

    const QString body = text->toPlainText();
    QVERIFY(body.contains(QLatin1String("after")));
    QVERIFY(!body.contains(QStringLiteral("\uFFFD")));
}

// 点「连接」→ open 收到下拉参数 + lastPort/lastBaud 落档；按钮变「断开」，再点 = 断开；
// 重建 widget（模拟重开 IDE）→ 从设置回填上次的端口与波特率
void TestSerialPane::connectRoundTripWritesSettings()
{
    ScratchSettingsStore scratch;
    FakeLink link;

    {
        SerialPaneWidget pane(&link, &scratch.store().serial());
        auto *portCombo = pane.findChild<QComboBox *>(QStringLiteral("portCombo"));
        auto *baudCombo = pane.findChild<QComboBox *>(QStringLiteral("baudCombo"));
        QVERIFY(portCombo && baudCombo);
        // FakeLink 报 COM5/COM9 —— 构造时 refreshPorts 填进下拉
        QCOMPARE(portCombo->count(), 2);
        portCombo->setCurrentText(QStringLiteral("COM9"));
        baudCombo->setCurrentIndex(baudCombo->findData(230400));

        QTest::mouseClick(connectButton(pane), Qt::LeftButton);
        QVERIFY(link.isOpen());
        QCOMPARE(link.m_lastPort, QStringLiteral("COM9"));
        QCOMPARE(link.m_lastBaud, 230400);
        QCOMPARE(connectButton(pane)->text(), QObject::tr("断开"));

        // 落档（按钮槽里 write）
        const auto opt = scratch.store().serial().read();
        QCOMPARE(opt.lastPort, QStringLiteral("COM9"));
        QCOMPARE(opt.lastBaud, 230400);

        QTest::mouseClick(connectButton(pane), Qt::LeftButton);   // 断开
        QVERIFY(!link.isOpen());
    }

    // 重开：回填 COM9 / 230400
    SerialPaneWidget pane(&link, &scratch.store().serial());
    auto *portCombo = pane.findChild<QComboBox *>(QStringLiteral("portCombo"));
    auto *baudCombo = pane.findChild<QComboBox *>(QStringLiteral("baudCombo"));
    QCOMPARE(portCombo->currentText(), QStringLiteral("COM9"));
    QCOMPARE(baudCombo->currentData().toInt(), 230400);
}

// 无换行的持续输出：m_pending 保 4 KB 尾部，不无界增长、后续行仍正常上屏
void TestSerialPane::longLineBufferStaysBounded()
{
    FakeLink link;
    SerialPaneWidget pane(&link, nullptr);
    auto *text = textView(pane);

    link.push(QByteArray(8192, 'x'));   // 无换行长流
    link.push(QByteArray("\r\nafter\r\n"));
    QVERIFY(waitUntil([&] { return text->toPlainText().endsWith(QLatin1String("after")); }));

    QVERIFY(text->toPlainText().endsWith(QLatin1String("after")));
}

// 回显环形上限（setMaximumBlockCount）：超量旧行被丢、总量有界、最新行在
void TestSerialPane::ringBufferTruncates()
{
    FakeLink link;
    SerialPaneWidget pane(&link, nullptr);
    auto *text = textView(pane);

    for (int i = 0; i < 20500; ++i)
        link.push(QByteArray::number(i) + "\r\n");
    QVERIFY(waitUntil([&] { return text->toPlainText().contains(QLatin1String("20499")); }));

    QVERIFY(text->blockCount() <= 20001);   // 上限 20000 块
    QVERIFY(text->toPlainText().contains(QLatin1String("20499")));   // 最新行在
}

// 30ms 攒批（§6.6.11 定盘 2）：bytesReceived 只攒不画，窗口内文本区不动，
// 到点才整批上屏——挡单字节 readyRead 风暴
void TestSerialPane::debounceBatchesWithinWindow()
{
    FakeLink link;
    SerialPaneWidget pane(&link, nullptr);
    auto *text = textView(pane);
    QVERIFY(text);

    auto *flushTimer = pane.findChild<QTimer *>(QStringLiteral("flushTimer"));
    QVERIFY(flushTimer);

    link.push("[mcupack] tick\r\n");
    // D47：不以墙钟窗口判"未到点"——直接断言定时器被重启且处于活动态。
    QVERIFY(flushTimer->isActive());
    QVERIFY(text->toPlainText().isEmpty());

    link.push("[mcupack] more\r\n");   // 窗口内续到：定时器再重启，仍不上屏
    QVERIFY(flushTimer->isActive());
    QVERIFY(text->toPlainText().isEmpty());

    QVERIFY(waitUntil([&] { return text->toPlainText().contains(QLatin1String("[mcupack] more")); }));
    const QString body = text->toPlainText();
    QVERIFY(body.contains(QLatin1String("[mcupack] tick")));
    QVERIFY(body.contains(QLatin1String("[mcupack] more")));
}

// hex 模式（§6.6.11 定盘 3）：两位大写、空格分隔、不走行缓冲（二进制没有行边界）
void TestSerialPane::hexModeRendersBytes()
{
    FakeLink link;
    SerialPaneWidget pane(&link, nullptr);
    auto *text = textView(pane);
    auto *modeCombo = pane.findChild<QComboBox *>(QStringLiteral("displayModeCombo"));
    QVERIFY(modeCombo && modeCombo->count() == 2);

    modeCombo->setCurrentIndex(modeCombo->findData(QStringLiteral("hex")));
    link.push("hello\r\n");
    QVERIFY(waitUntil([&] { return text->toPlainText().contains(QLatin1String("68 65 6C 6C 6F 0D 0A")); }));

    const QString body = text->toPlainText();
    QVERIFY(body.contains(QLatin1String("68 65 6C 6C 6F 0D 0A")));   // "hello\r\n"

    // 切回文本：后续数据按行渲染（不重放历史 hex 行）
    modeCombo->setCurrentIndex(modeCombo->findData(QStringLiteral("text")));
    link.push("[mcupack] back\r\n");
    QVERIFY(waitUntil([&] { return text->toPlainText().contains(QLatin1String("[mcupack] back")); }));
    QVERIFY(text->toPlainText().contains(QLatin1String("[mcupack] back")));
}

// 状态行（§6.6.11 定盘 4）：连接/断开/运行中错误/连接失败都落在窗格内灰色一行
void TestSerialPane::statusLineShowsConnectionAndErrors()
{
    FakeLink link;
    SerialPaneWidget pane(&link, nullptr);
    auto *status = statusLabel(pane);
    QVERIFY(status);

    QTest::mouseClick(connectButton(pane), Qt::LeftButton);   // 连上：[已连接 COM5 @115200]
    QCOMPARE(status->text(), QStringLiteral("[已连接 COM5 @115200]"));

    link.fail(QStringLiteral("串口资源错误（设备可能已拔出）"));
    QVERIFY(status->text().contains(QStringLiteral("串口错误")));
    QVERIFY(status->text().contains(QStringLiteral("拔出")));

    QTest::mouseClick(connectButton(pane), Qt::LeftButton);   // 断开：[已断开]
    QVERIFY(status->text().contains(QStringLiteral("已断开")));

    link.m_failOpen = true;
    QTest::mouseClick(connectButton(pane), Qt::LeftButton);   // 打不开：[连接失败：…]
    QVERIFY(status->text().startsWith(QStringLiteral("[连接失败：")));
    QVERIFY(status->text().contains(QStringLiteral("权限被拒绝")));
}

// 显示模式记忆（§6.6.11 定盘 5）：切换即落档，重建 widget 回填
void TestSerialPane::displayModeRemembered()
{
    ScratchSettingsStore scratch;
    FakeLink link;

    {
        SerialPaneWidget pane(&link, &scratch.store().serial());
        auto *modeCombo = pane.findChild<QComboBox *>(QStringLiteral("displayModeCombo"));
        modeCombo->setCurrentIndex(modeCombo->findData(QStringLiteral("hex")));
        QCOMPARE(scratch.store().serial().read().lastDisplayMode, QStringLiteral("hex"));
    }

    SerialPaneWidget pane(&link, &scratch.store().serial());
    auto *modeCombo = pane.findChild<QComboBox *>(QStringLiteral("displayModeCombo"));
    QCOMPARE(modeCombo->currentData().toString(), QStringLiteral("hex"));
}

// 时间戳（§6.6.12 定盘 1/2）：开戳后行首命中 HH:mm:ss.zzz 前缀；关戳原样；
// showTimestamp 落档并重建回填
void TestSerialPane::timestampPrefixAndMemory()
{
    ScratchSettingsStore scratch;
    FakeLink link;

    {
        SerialPaneWidget pane(&link, &scratch.store().serial());
        auto *text = textView(pane);
        auto *stamp = pane.findChild<QCheckBox *>(QStringLiteral("timestampCheck"));
        QVERIFY(stamp && !stamp->isChecked());   // 默认关

        link.push("[mcupack] bare\r\n");
        QVERIFY(waitUntil([&] { return text->toPlainText().contains(QLatin1String("[mcupack] bare")); }));
        QVERIFY(text->toPlainText().contains(QStringLiteral("[mcupack] bare")));

        stamp->setChecked(true);
        link.push("[mcupack] tick\r\n");
        QVERIFY(waitUntil([&] {
            return text->toPlainText().contains(
                QRegularExpression(QStringLiteral("\\d{2}:\\d{2}:\\d{2}\\.\\d{3} \\[mcupack\\] tick")));
        }));

        // 行首 = HH:mm:ss.zzz + 空格 + 原行
        static const QRegularExpression re(
            QStringLiteral("\\d{2}:\\d{2}:\\d{2}\\.\\d{3} \\[mcupack\\] tick"));
        QVERIFY(text->toPlainText().contains(re));
        // 关戳时的旧行不被重排（历史不带戳）
        static const QRegularExpression bareRe(
            QStringLiteral("\\d{2}:\\d{2}:\\d{2}\\.\\d{3} \\[mcupack\\] bare"));
        QVERIFY(!text->toPlainText().contains(bareRe));
        QCOMPARE(scratch.store().serial().read().showTimestamp, true);
    }

    // 重建回填：勾选态恢复
    SerialPaneWidget pane(&link, &scratch.store().serial());
    auto *stamp = pane.findChild<QCheckBox *>(QStringLiteral("timestampCheck"));
    QVERIFY(stamp->isChecked());
}

// F2（2026-12-22 审核）：自动滚动勾选必须落档并重建回填。
// 原实现只在构造时从设置回填，改了不写回 —— 会话内生效、重启丢失。
void TestSerialPane::autoScrollRemembered()
{
    ScratchSettingsStore scratch;
    FakeLink link;
    QVERIFY(scratch.store().serial().read().autoScroll);   // 默认开

    {
        SerialPaneWidget pane(&link, &scratch.store().serial());
        auto *scroll = pane.findChild<QCheckBox *>(QStringLiteral("autoScrollCheck"));
        QVERIFY(scroll && scroll->isChecked());
        scroll->setChecked(false);
        QCOMPARE(scratch.store().serial().read().autoScroll, false);
    }

    // 重建回填：勾选态恢复为关闭
    SerialPaneWidget pane(&link, &scratch.store().serial());
    auto *scroll = pane.findChild<QCheckBox *>(QStringLiteral("autoScrollCheck"));
    QVERIFY(scroll && !scroll->isChecked());
}

// 拔出探测的状态行（§6.6.12 定盘 5）：errorOccurred 后紧接 close → stateChanged(false)，
// 两条信息必须同时可见。1s 轮询本体在 QSerialPortLink 里（要真 COM 口），此处只验
// UI 对「同一事件连续两条信号」的合并策略；轮询由真机验收兜底。
void TestSerialPane::unplugKeepsErrorAndDisconnectInStatus()
{
    FakeLink link;
    SerialPaneWidget pane(&link, nullptr);
    auto *status = statusLabel(pane);

    QTest::mouseClick(connectButton(pane), Qt::LeftButton);
    QVERIFY(link.isOpen());
    QVERIFY(pane.isConnected());

    link.unplug(QStringLiteral("串口设备已消失（已拔出）"));

    const QString text = status->text();
    QVERIFY(text.contains(QStringLiteral("串口错误")));
    QVERIFY(text.contains(QStringLiteral("串口设备已消失（已拔出）")));
    QVERIFY(text.contains(QStringLiteral("已断开")));
    QVERIFY(!link.isOpen());
    QVERIFY(!pane.isConnected());
    QCOMPARE(connectButton(pane)->text(), QObject::tr("连接"));

    // 回归：旧错误不能被带到下一次连接/手动断开
    QTest::mouseClick(connectButton(pane), Qt::LeftButton);   // 重新连接
    QCOMPARE(status->text(), QStringLiteral("[已连接 COM5 @115200]"));
    QTest::mouseClick(connectButton(pane), Qt::LeftButton);   // 手动断开
    QCOMPARE(status->text(), QStringLiteral("[已断开]"));
}

// 错误逐码映射（§6.6.11 定盘 1）：infra 层自由函数，离线可断言；
// QSerialPortLink 的重连路径要真串口，真机验收兜底。
// v2.67（§6.6.13 定盘 1）：连接静默期 50ms——打开端口瞬间 CH340 同步抖动的坏字节
// 直接丢弃，过窗后的数据正常上屏（重插乱码治理）
void TestSerialPane::muteWindowDropsGarbledHead()
{
    FakeLink link;
    SerialPaneWidget pane(&link, nullptr);
    auto *text = textView(pane);

    QTest::mouseClick(connectButton(pane), Qt::LeftButton);   // 连接成功 → 静默期启动
    QVERIFY(link.isOpen());
    auto *mute = pane.findChild<QTimer *>(QStringLiteral("muteTimer"));
    QVERIFY(mute && mute->isActive());
    link.push(QByteArray("junk") + char(0xFF) + "\r\n");   // 同步抖动期的坏字节
    // 等静默期真正结束再推正常流（不写死 70ms：门禁满载下机器卡顿会错过固定窗口）
    QVERIFY(waitUntil([&] { return !mute->isActive(); }, 10000));
    link.push("[mcupack] ok\r\n");
    QVERIFY(waitUntil([&] { return text->toPlainText().contains(QStringLiteral("[mcupack] ok")); }, 10000));

    const QString body = text->toPlainText();
    QVERIFY(!body.contains(QStringLiteral("junk")));   // 抖动字节被静默期吞掉，永不上屏
}

// v2.67（§6.6.13 定盘 2）：renderTextLine——合法 UTF-8 原样；含坏字节的行整体降级 \xNN 转义
void TestSerialPane::renderTextLineEscapesBadBytes()
{
    using McuPack::Ide::renderTextLine;
    // 合法中文行不受影响（U+FFFD 不出现）
    QCOMPARE(renderTextLine(QByteArray("P5=0xE5 中文")),
             QStringLiteral("P5=0xE5 中文"));
    // 坏字节行 → 整行字节级转义（可打印 ASCII 原样、坏字节 \xNN）
    QCOMPARE(renderTextLine(QByteArray("OK") + char(0xFF) + "bad"), QStringLiteral("OK\\xFFbad"));
    QCOMPARE(renderTextLine(QByteArray("\x80\x81")), QStringLiteral("\\x80\\x81"));
    // \t 原样保留
    QCOMPARE(renderTextLine(QByteArray("a\tb")), QStringLiteral("a\tb"));
}

// v2.88 M28：打开/拔出/超时三类高频错挂 MCU-E0xx 前缀（E040/E041/E042）
void TestSerialPane::mapsErrorsToChinese()
{
    QCOMPARE(serialErrorText(QSerialPort::PermissionError, {}),
             QStringLiteral("[MCU-E040] 无法打开串口：权限被拒绝（被其他程序占用？）"));
    QVERIFY(serialErrorText(QSerialPort::OpenError, {})
                .startsWith(QStringLiteral("[MCU-E040] ")));
    QVERIFY(serialErrorText(QSerialPort::DeviceNotFoundError, {})
                .startsWith(QStringLiteral("[MCU-E041] ")));
    QVERIFY(serialErrorText(QSerialPort::DeviceNotFoundError, {}).contains(QStringLiteral("不存在")));
    QVERIFY(serialErrorText(QSerialPort::ResourceError, {})
                .startsWith(QStringLiteral("[MCU-E041] ")));
    QVERIFY(serialErrorText(QSerialPort::ResourceError, {}).contains(QStringLiteral("拔出")));
    QVERIFY(serialErrorText(QSerialPort::TimeoutError, {})
                .startsWith(QStringLiteral("[MCU-E042] ")));
    QVERIFY(serialErrorText(QSerialPort::TimeoutError, {}).contains(QStringLiteral("超时")));
    QVERIFY(serialErrorText(QSerialPort::NoError, {}).isEmpty());
    // 低频错不挂码（口径：只挂高频三类）
    QCOMPARE(serialErrorText(QSerialPort::WriteError, {}), QStringLiteral("串口写入错误"));
    QCOMPARE(serialErrorText(QSerialPort::NotOpenError, {}), QStringLiteral("串口未打开"));
    // 未知码带出原话兜底
    QCOMPARE(serialErrorText(QSerialPort::UnknownError, QStringLiteral("weird")), QStringLiteral("weird"));
}

QTEST_MAIN(TestSerialPane)
#include "test_serial_pane.moc"
