// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M45：QSerialPort 包装实现。详见 serial_link.h。

#include "serial_link.h"

#include <QSerialPort>
#include <QSerialPortInfo>

namespace McuPack::Infra {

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
        m_lastError = m_port->errorString();
        emit errorOccurred(m_lastError);
        // 设备拔出等致命错误：QSerialPort 不会自动 close，这里统一收口
        if (err == QSerialPort::ResourceError && m_port->isOpen())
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
        m_lastError = m_port->errorString();
        emit errorOccurred(m_lastError);
        emit stateChanged(false);
        return false;
    }
    emit stateChanged(true);
    return true;
}

void QSerialPortLink::close()
{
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
