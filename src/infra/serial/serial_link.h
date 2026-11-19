// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M45 串口 printf 终端：串口链路抽象（infra 层）。
//
// 为什么抽接口：CI / 单测环境没有真 COM 口 —— UI（ide/serial_pane）只认识
// ISerialLink，测试注入 FakeLink 推字节流就能断言渲染与状态；只有这个实现
// 真正碰 QSerialPort。UI↔IO 边界全走信号（§6.6.10 定盘 3）。
//
// 只收不写（M45 首版裁定）：printf 终端，不提供 send()。
//
// v2.65（§6.6.11）：错误逐码映射中文（serialErrorText）、读/写 IO 错自动重连
// 一次（成功发 noticeOccurred 人话提示，失败走拔出流程）、拔出断开。

#pragma once

#include <QByteArray>
#include <QObject>
#include <QSerialPort>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE
class QTimer;
QT_END_NAMESPACE

namespace McuPack::Infra {

// QSerialPort::SerialPortError → 中文人话（v2.65 定盘 1）。独立成自由函数：
// 逐码映射可在单测里离线断言（QSerialPortLink 本体要真串口）。
QString serialErrorText(QSerialPort::SerialPortError error, const QString &detail);

class ISerialLink : public QObject
{
    Q_OBJECT

public:
    explicit ISerialLink(QObject *parent = nullptr) : QObject(parent) {}
    ~ISerialLink() override = default;

    virtual bool open(const QString &portName, qint32 baudRate) = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
    virtual QString lastError() const = 0;

    // 系统当前可用串口名。做成虚方法而非静态：UI 的端口下拉从 link 实例拿列表，
    // FakeLink 在测试里返回固定名单，端口下拉的回填逻辑才能离线断言。
    virtual QStringList availablePortNames() const = 0;

signals:
    // 收到任意字节（不做行切分——渲染策略归 UI 层）
    void bytesReceived(const QByteArray &data);
    // open 失败或运行中错误（设备拔出等）；连接成功不发
    void errorOccurred(const QString &message);
    // 非错误的值得说一声的事（v2.65：IO 错自动重连成功）。与 errorOccurred
    // 分开：状态行提示语气不同，上层不用靠解析消息文本区分好坏。
    void noticeOccurred(const QString &message);
    // open/close 后必发（true=已连接）
    void stateChanged(bool open);
};

// QSerialPort 包装：信号桥接 + 缓冲。错误一律转中文 QString 发 errorOccurred，
// 不把 QSerialPort::SerialPortError 枚举漏到上层（UI 不该认识 SerialPort 类型）。
class QSerialPortLink final : public ISerialLink
{
    Q_OBJECT

public:
    explicit QSerialPortLink(QObject *parent = nullptr);
    ~QSerialPortLink() override;

    bool open(const QString &portName, qint32 baudRate) override;
    void close() override;
    bool isOpen() const override;
    QString lastError() const override;
    QStringList availablePortNames() const override;

private:
    QSerialPort *m_port = nullptr;
    QString m_lastError;
    // 拔出探测（§6.6.12 定盘 5）：Windows 对 USB CDC 静默移除不发 ResourceError，
    // 连接中 1s 轮询端口名单，消失 = 拔出。close 即停表，重连重启。
    QTimer *m_presenceTimer = nullptr;
    // 自动重连（§6.6.11 定盘 1）：记住最近一次成功 open 的参数，Read/Write 错
    // 同参数重连一次；成功 open 后复位。多次重试/退避首版不做。
    QString m_portName;
    qint32 m_baudRate = 0;
    bool m_reconnectTried = false;
    // D35：错误恢复重连排到下一事件循环 tick（不在 errorOccurred 槽内同步
    // close→open）。此标志标记"有挂起的重连"，用户显式 open/close 时撤销，
    // 避免迟到回调把用户刚关的端口又打开。
    bool m_reconnecting = false;
};

} // namespace McuPack::Infra
