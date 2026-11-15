// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M45 串口 printf 终端（§6.6.10）：输出窗格「MCU 串口」。
//
// 落位 = Core::IOutputPane（与编译输出/应用程序输出并列）——D20 纪律：只用导出 API。
// 视图 = SerialPaneWidget（只读 QPlainTextEdit + 工具栏），串口 IO 经 infra/serial 的
// ISerialLink（测试注入 FakeLink，CI 无真 COM 也能全链路断言）。
//
// 首版裁定不做：发送/输入行、十六进制视图、时间戳、mcu_project.json 联动预选（§6.6.10 定盘 6）。

#pragma once

#include <QWidget>

#include <coreplugin/ioutputpane.h>

QT_BEGIN_NAMESPACE
class QCheckBox;
class QComboBox;
class QPlainTextEdit;
class QPushButton;
QT_END_NAMESPACE

namespace McuPack::App {
class SerialSettings;
}

namespace McuPack::Infra {
class ISerialLink;
}

namespace McuPack::Ide {

// 输出窗格本体（纯 QWidget，不认识 Qt Creator 类型——offscreen 可测）
class SerialPaneWidget final : public QWidget
{
    Q_OBJECT

public:
    // link 必给（拥有权归本 widget）；settings 用于记忆上次端口/波特率（可为空 = 不记忆）
    SerialPaneWidget(Infra::ISerialLink *link, App::SerialSettings *settings,
                     QWidget *parent = nullptr);

    bool isConnected() const { return m_connected; }

    void clear();   // 清屏（含未完行缓冲；工具栏清屏按钮与 IOutputPane::clearContents 共用）

public slots:
    void refreshPorts();   // COM 口下拉重枚举（插拔 USB-TTL 后手动/打开时调）

private:
    void updateConnectUi();
    void appendChunk(const QByteArray &data);

    Infra::ISerialLink *m_link = nullptr;
    App::SerialSettings *m_settings = nullptr;
    QPlainTextEdit *m_text = nullptr;
    QComboBox *m_portCombo = nullptr;
    QComboBox *m_baudCombo = nullptr;
    QPushButton *m_connectButton = nullptr;
    QPushButton *m_clearButton = nullptr;
    QCheckBox *m_autoScroll = nullptr;
    bool m_connected = false;
    // 未完行缓冲：串口没有消息边界，UTF-8 多字节也可能被拆在两次 readyRead 里——
    // 攒到出现 '\n' 才解码上屏，尾部残缺不丢。
    QByteArray m_pending;
};

// IOutputPane 适配：把 widget 挂进 IDE 输出窗格（装配方向：ide → widget，同 debug_toolbar）
class SerialPane final : public Core::IOutputPane
{
    Q_OBJECT

public:
    explicit SerialPane(Infra::ISerialLink *link, App::SerialSettings *settings,
                        QObject *parent = nullptr);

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
