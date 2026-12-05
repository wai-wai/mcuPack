// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M45 串口 printf 终端（§6.6.10）：输出窗格「MCU 串口」。
//
// 落位 = Core::IOutputPane（与编译输出/应用程序输出并列）——D20 纪律：只用导出 API。
// 视图 = SerialPaneWidget（只读 QPlainTextEdit + 工具栏），串口 IO 经 infra/serial 的
// ISerialLink（测试注入 FakeLink，CI 无真 COM 也能全链路断言）。
//
// v2.65（§6.6.11）：30ms 批量上屏（QTimer debounce，bytesReceived 只攒不画）、
// hex/文本显示模式（记忆 serial/lastDisplayMode）、窗格内灰色状态行
// （连接/断开/连接失败/串口消息）。
//
// 首版裁定不做：发送/输入行、时间戳、hex 历史重放、mcu_project.json 联动预选
// （§6.6.10 定盘 6 + §6.6.11 定盘 6）。

#pragma once

#include <QWidget>

#include <coreplugin/ioutputpane.h>

QT_BEGIN_NAMESPACE
class QCheckBox;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTimer;
QT_END_NAMESPACE

namespace McuPack::App {
class SerialSettings;
}

namespace McuPack::Infra {
class ISerialLink;
}

namespace McuPack::Ide {

// v2.67（§6.6.13 定盘 2）：文本行渲染——合法 UTF-8 原样返回；含 U+FFFD（坏字节）
// 的行整体降级字节级转义（可打印 ASCII 与 \t 原样、其余 \xNN）。独立自由函数供单测直连。
QString renderTextLine(const QByteArray &line);

// 输出窗格本体（纯 QWidget，不认识 Qt Creator 类型——offscreen 可测）
class SerialPaneWidget final : public QWidget
{
    Q_OBJECT

public:
    // link 必给；拥有权归插件（mcupackplugin），本 widget 只借用。
    // D66：widget 由 IDE 输出窗格持有，生命周期可能晚于插件卸载（link 被删）——
    // 插件卸载时经 SerialPane 析构调 detachLink() 断开信号并置空，避免悬空。
    // settings 用于记忆上次端口/波特率/显示模式（可为空 = 不记忆）。
    SerialPaneWidget(Infra::ISerialLink *link, App::SerialSettings *settings,
                     QWidget *parent = nullptr);

    // 插件卸载时调用：断开与 link 的所有信号并置空 m_link（link 随后被删）。
    void detachLink();

    bool isConnected() const { return m_connected; }

    void clear();   // 清屏（含未完行缓冲；工具栏清屏按钮与 IOutputPane::clearContents 共用）

public slots:
    void refreshPorts();   // COM 口下拉重枚举（插拔 USB-TTL 后手动/打开时调）

private:
    void updateConnectUi();
    void setStatus(const QString &text);
    QString timestampPrefix() const;           // 「HH:mm:ss.zzz 」（关或空 = 空串，§6.6.12 定盘 2）
    void queueChunk(const QByteArray &data);   // bytesReceived 入口：只攒进 m_pending + 启动 debounce
    void flushPending();                       // debounce 到点：按当前显示模式渲染 m_pending
    void flushText();                          // 文本模式：行缓冲切行上屏
    void renderHex(const QByteArray &data);    // hex 模式：两位大写空格分隔，按行打包

    Infra::ISerialLink *m_link = nullptr;
    App::SerialSettings *m_settings = nullptr;
    QPlainTextEdit *m_text = nullptr;
    QLabel *m_statusLabel = nullptr;
    QComboBox *m_portCombo = nullptr;
    QComboBox *m_baudCombo = nullptr;
    QComboBox *m_modeCombo = nullptr;
    QPushButton *m_connectButton = nullptr;
    QPushButton *m_clearButton = nullptr;
    QCheckBox *m_autoScroll = nullptr;
    QCheckBox *m_timestamp = nullptr;
    QTimer *m_flushTimer = nullptr;
    QTimer *m_muteTimer = nullptr;   // 连接静默期 50ms：丢弃打开端口瞬间的同步抖动字节（§6.6.13）
    bool m_connected = false;
    // 拔出/致命错误的信号序列是 errorOccurred → close → stateChanged(false)，三者
    // 共用一个 QLabel：记住最近一条错误，断开时合并显示，别把错误原因冲掉
    // （§6.6.12 定盘 5；旧实现只留「[已断开]」，等同用户报的「拔线没提示」）。
    QString m_pendingError;
    // 上屏攒批缓冲：串口没有消息边界，UTF-8 多字节也可能被拆在两次 readyRead 里。
    // v2.65 起 bytesReceived 只攒这里，30ms debounce 到点才统一切行/上屏。
    QByteArray m_pending;
};

// IOutputPane 适配：把 widget 挂进 IDE 输出窗格（装配方向：ide → widget，同 debug_toolbar）
class SerialPane final : public Core::IOutputPane
{
    Q_OBJECT

public:
    explicit SerialPane(Infra::ISerialLink *link, App::SerialSettings *settings,
                        QObject *parent = nullptr);
    ~SerialPane() override;   // D66：卸载时先 detach widget 的 link 借用，防悬空

    QWidget *outputWidget(QWidget *parent) override;
    void clearContents() override;
    void visibilityChanged(bool visible) override;
    void setFocus() override;
    bool hasFocus() const override;
    bool canFocus() const override;
    bool canNavigate() const override;
    bool canNext() const override;
    bool canPrevious() const override;
    void goToNext() override;
    void goToPrev() override;

private:
    SerialPaneWidget *m_widget = nullptr;   // 惰性创建（outputWidget 首调；QtC 拥有）
    Infra::ISerialLink *m_link = nullptr;
    App::SerialSettings *m_settings = nullptr;
};

} // namespace McuPack::Ide
