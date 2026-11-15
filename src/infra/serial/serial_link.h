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

#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>

class QSerialPort;

namespace McuPack::Infra {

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
    // open/close 后必发（true=已连接）
    void stateChanged(bool open);
};

// QSerialPort 包装：信号桥接 + 缓冲。错误一律转 QString 发 errorOccurred，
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
};

} // namespace McuPack::Infra
