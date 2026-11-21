// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M45：QSerialPort 包装实现。v2.65 错误枚举与自动重连见 serial_link.h / §6.6.11。

#include "serial_link.h"

#include "mcupacktr.h"

#include "error_codes.h"

#include <QSerialPortInfo>
#include <QTimer>

namespace McuPack::Infra {

QString serialErrorText(QSerialPort::SerialPortError error, const QString &detail)
{
    // v2.88 M28：打开/拔出/超时三类高频串口错挂 MCU-E0xx（低频读写类不挂）
    switch (error) {
    case QSerialPort::NoError:
        return QString();
    case QSerialPort::DeviceNotFoundError:
        return Tr::tr("%1串口设备不存在（可能已拔出）")
            .arg(Domain::errorTag(QStringLiteral("MCU-E041")));
    case QSerialPort::PermissionError:
        return Tr::tr("%1无法打开串口：权限被拒绝（被其他程序占用？）")
            .arg(Domain::errorTag(QStringLiteral("MCU-E040")));
    case QSerialPort::OpenError:
        return Tr::tr("%1串口已被打开")
            .arg(Domain::errorTag(QStringLiteral("MCU-E040")));
    case QSerialPort::WriteError:
        return Tr::tr("串口写入错误");
    case QSerialPort::ReadError:
        return Tr::tr("串口读取错误");
    case QSerialPort::ResourceError:
        return Tr::tr("%1串口资源错误（设备可能已拔出）")
            .arg(Domain::errorTag(QStringLiteral("MCU-E041")));
    case QSerialPort::UnsupportedOperationError:
        return Tr::tr("串口不支持该操作");
    case QSerialPort::TimeoutError:
        return Tr::tr("%1串口操作超时")
            .arg(Domain::errorTag(QStringLiteral("MCU-E042")));
    case QSerialPort::NotOpenError:
        return Tr::tr("串口未打开");
    case QSerialPort::UnknownError:
        break;
    }
    // 未知码不硬编码：带出 QSerialPort 原话兜底
    return detail.isEmpty() ? Tr::tr("未知串口错误") : detail;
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
        // 挂起重连期间端口已收掉：同一底层故障的回声错误（重复的 ReadError/
        // NotOpenError 等）不再经此重复上报——重连结果由 singleShot 回调统一
        // 收口（成功发 noticeOccurred，失败经 open() 自发 errorOccurred 报一次）
        if (m_reconnecting)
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
            // D35：不在 errorOccurred 槽内同步 close→open——QSerialPort 出错误信号时
            // 内部状态机尚在处理，Windows 上立刻重开句柄偶发 AccessDenied。排到下一
            // 事件循环 tick，让 Qt 先把错误路径收尾。
            // D41：open() 成功会复位 m_reconnectTried（用户显式 open 语义），但这次是
            // 错误恢复重连——重新置位，保证坏线只重连一次就报错关断，不会无限循环。
            const QString port = m_portName;
            const qint32 baud = m_baudRate;
            QTimer::singleShot(0, this, [this, port, baud] {
                if (!m_reconnecting)   // 期间可能被用户 close/析构，避免复活端口
                    return;
                m_reconnecting = false;
                if (open(port, baud)) {
                    m_reconnectTried = true;   // D41：重连成功也保持"已试过"
                    emit noticeOccurred(Tr::tr("串口读写出错，已自动重连 %1 @%2")
                                            .arg(port).arg(baud));
                }
            });
            m_reconnecting = true;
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
        m_lastError = Tr::tr("%1串口设备已消失（已拔出）")
                          .arg(Domain::errorTag(QStringLiteral("MCU-E041")));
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
    // D35：用户显式 open 撤销挂起的重连（关闭后立刻手动开，不让迟到回调覆盖）
    m_reconnecting = false;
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
    m_reconnecting = false;   // D35：用户显式 close 撤销挂起的重连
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
