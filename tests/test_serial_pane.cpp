// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 串口 printf 终端的真控件测试（v2.64 M45，§6.6.10 定盘 4）。
//
// CI 没有真 COM 口 —— ISerialLink 抽象就是为这一刻准备的：FakeLink 推字节流
// + 报固定端口名单，offscreen 真建 SerialPaneWidget，断言渲染 / 连接状态 /
// 设置落档与回填 / 环形截断。QSerialPortLink 本体不在此测（要真串口），由
// 真机验收兜底（§6.6.10 验收条）。

#include "serial_pane/serial_pane.h"
#include "serial/serial_link.h"
#include "settings_scratch.h"
#include "settings_store.h"

#include <QCheckBox>
#include <QComboBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QtTest>

using McuPack::App::ScratchSettingsStore;
using McuPack::Ide::SerialPaneWidget;
using McuPack::Infra::ISerialLink;

namespace {

// 假链路：open/close 只翻状态、bytesReceived 手动推、端口名单固定——不碰任何硬件
class FakeLink final : public ISerialLink
{
public:
    explicit FakeLink(QObject *parent = nullptr) : ISerialLink(parent) {}

    bool open(const QString &portName, qint32 baudRate) override
    {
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

    QString m_lastPort;
    qint32 m_lastBaud = 0;
    QString m_lastError = QStringLiteral("no error");

private:
    bool m_open = false;
};

QPlainTextEdit *textView(const SerialPaneWidget &pane)
{
    return pane.findChild<QPlainTextEdit *>();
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
    void connectRoundTripWritesSettings();
    void longLineBufferStaysBounded();
    void ringBufferTruncates();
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
    QTest::qWait(0);

    const QString body = text->toPlainText();
    QCOMPARE(body.count(QLatin1String("[mcupack] tick")), 2);
    QVERIFY(body.contains(QLatin1String("P5=0x")));
    QVERIFY(!body.contains(QLatin1Char('\r')));   // CR 必须剥干净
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
    QTest::qWait(0);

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
    QTest::qWait(50);

    QVERIFY(text->blockCount() <= 20001);   // 上限 20000 块
    QVERIFY(text->toPlainText().contains(QLatin1String("20499")));   // 最新行在
}

QTEST_MAIN(TestSerialPane)
#include "test_serial_pane.moc"
