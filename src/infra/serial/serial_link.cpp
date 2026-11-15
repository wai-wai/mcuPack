// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M45：QSerialPort 包装实现。v2.65 错误枚举与自动重连见 serial_link.h / §6.6.11。

#include "serial_link.h"

#include <QSerialPortInfo>
#include <QTimer>

namespace McuPack::Infra {

QString serialErrorText(QSerialPort::SerialPortError error, const QString &detail)
{
    switch (error) {
    case QSerialPort::NoError:
        return QString();
    case QSerialPort::DeviceNotFoundError:
        return QStringLiteral("串口设备不存在（可能已拔出）");
    case QSerialPort::PermissionError:
        return QStringLiteral("无法打开串口：权限被拒绝（被其他程序占用？）");
    case QSerialPort::OpenError:
        return QStringLiteral("串口已被打开");
    case QSerialPort::WriteError:
        return QStringLiteral("串口写入错误");
    case QSerialPort::ReadError:
        return QStringLiteral("串口读取错误");
    case QSerialPort::ResourceError:
        return QStringLiteral("串口资源错误（设备可能已拔出）");
    case QSerialPort::UnsupportedOperationError:
        return QStringLiteral("串口不支持该操作");
    case QSerialPort::TimeoutError:
        return QStringLiteral("串口操作超时");
    case QSerialPort::NotOpenError:
        return QStringLiteral("串口未打开");
    case QSerialPort::UnknownError:
        break;
    }
    // 未知码不硬编码：带出 QSerialPort 原话兜底
    return detail.isEmpty() ? QStringLiteral("未知串口错误") : detail;
}

QSerialPortLink::QSerialPortLink(QObject *parent) : ISerialLink(parent)
{
    m_port = new QSerialPort(this);
    connect(m_port, &QSerialPort::readyRead, this, [this] {
        const QByteArray data = m_port->readAll();
        if (!data.isEmpty())
            emit bytesReceived(data);
    });
    connect(m_port, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError err) {
        // NoError 是每次操作后的例行复位，不是错误
        if (err == QSerialPort::NoError)
            return;
        // 读/写 IO 错且端口还在：同参数自动重连一次（§6.6.11 定盘 1）
        if ((err == QSerialPort::ReadError || err == QSerialPort::WriteError) && m_port->isOpen()) {
            if (m_reconnectTried) {
                m_lastError = serialErrorText(err, m_port->errorString());
                emit errorOccurred(m_lastError);
                close();
                return;
            }
            m_reconnectTried = true;
            m_port->close();   // 直接落盘端口，open() 里再抬
            if (open(m_portName, m_baudRate))
                emit noticeOccurred(QStringLiteral("串口读写出错，已自动重连 %1 @%2")
                                        .arg(m_portName).arg(m_baudRate));
            return;   // 重连失败时 open() 已发错误消息与 stateChanged(false)
        }
        m_lastError = serialErrorText(err, m_port->errorString());
        // 拔出探测可能已把端口收掉（§6.6.12 定盘 5 护栏）：之后才到的 ResourceError
        // 是同一事件的回声，不再发第二遍错误
        if (err == QSerialPort::ResourceError && !m_port->isOpen())
            return;
        emit errorOccurred(m_lastError);
        // 设备拔出等致命错误：QSerialPort 不会自动 close，这里统一收口
        if (err == QSerialPort::ResourceError && m_port->isOpen())
            close();
    });
    // 拔出探测：CDC 静默移除不发 ResourceError，轮询名单兜底（1s，仅连接中跑）
    m_presenceTimer = new QTimer(this);
    m_presenceTimer->setInterval(1000);
    connect(m_presenceTimer, &QTimer::timeout, this, [this] {
        if (!m_port->isOpen())
            return;
        if (availablePortNames().contains(m_portName))
            return;
        m_lastError = QStringLiteral("串口设备已消失（已拔出）");
        emit errorOccurred(m_lastError);
        close();
    });
}

QSerialPortLink::~QSerialPortLink()
{
    close();
}

bool QSerialPortLink::open(const QString &portName, qint32 baudRate)
{
    if (m_port->isOpen())
        close();
    m_lastError.clear();
    m_port->setPortName(portName);
    m_port->setBaudRate(baudRate);
    // printf 终端是 8N1 收流，不流控——与生成工程的串口初始化一致（syscalls.c 同款）
    if (!m_port->open(QIODevice::ReadOnly)) {
        // 失败时 QSerialPort 已自发 errorOccurred（信号路径里映射成中文），这里只落 lastError
        m_lastError = serialErrorText(m_port->error(), m_port->errorString());
        emit stateChanged(false);
        return false;
    }
    m_portName = portName;
    m_baudRate = baudRate;
    m_reconnectTried = false;
    m_presenceTimer->start();
    emit stateChanged(true);
    return true;
}

void QSerialPortLink::close()
{
    m_presenceTimer->stop();
    if (!m_port->isOpen())
        return;
    m_port->close();
    emit stateChanged(false);
}

bool QSerialPortLink::isOpen() const
{
    return m_port && m_port->isOpen();
}

QString QSerialPortLink::lastError() const
{
    return m_lastError;
}

QStringList QSerialPortLink::availablePortNames() const
{
    QStringList names;
    const auto infos = QSerialPortInfo::availablePorts();
    names.reserve(infos.size());
    for (const QSerialPortInfo &info : infos)
        names << info.portName();
    return names;
}

} // namespace McuPack::Infra
