// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RTT 链路实现（见 rtt_link.h）。轮询驱动：每 tick 读控制块 → 定位上行通道
// → 读最新 WrOff/RdOff → 经 rtt_decode 算 span → 从 buffer 镜像取字节 →
// emit bytesReceived → 写回推进后的 RdOff。全部内存访问经 IRttMemoryAccess。

#include "serial/rtt_link.h"

#include "mcupacktr.h"

#include <QTimer>

namespace McuPack::Infra {
namespace {

constexpr int kIdProbeStep = 4;      // 扫描步长（RTT 控制块 4B 对齐）
constexpr int kControlBlockBytes = 24;   // 最小固定头
constexpr int kDescriptorBytes = 24;
constexpr int kMaxChannels = 64;         // 与 rtt_decode 钳制上限一致
// 读控制块窗口：固定头 + 通道描述符数组。parseRttControlBlock 按 maxUp 实际解析，
// 多读的字节忽略；只给 24B 固定头会让描述符解析越界误判为坏控制块。
constexpr int kControlBlockWindow = kControlBlockBytes + kMaxChannels * kDescriptorBytes;

// 把 "RTT:0" 解析成通道号；非法返回 -1。
int channelFromName(const QString &name)
{
    if (!name.startsWith(QLatin1String("RTT:"), Qt::CaseInsensitive))
        return -1;
    bool ok = false;
    const int ch = name.mid(4).toInt(&ok);
    return (ok && ch >= 0) ? ch : -1;
}

// 在 RAM 区间里扫描 "SEGGER RTT" ID，返回控制块地址；未找到返回 0。
quint32 scanForControlBlock(IRttMemoryAccess *mem, quint32 start, quint32 length)
{
    const QByteArray window = mem->read(start, static_cast<int>(length));
    if (window.size() < 11)
        return 0;
    for (int i = 0; i + 11 <= window.size(); i += kIdProbeStep) {
        if (window.mid(i, 10) == QByteArray("SEGGER RTT") && window[i + 10] == '\0')
            return start + static_cast<quint32>(i);
    }
    return 0;
}

} // namespace

RttLink::RttLink(IRttMemoryAccess *memory, QObject *parent)
    : ISerialLink(parent), m_memory(memory)
{
    m_pollTimer = new QTimer(this);
    connect(m_pollTimer, &QTimer::timeout, this, &RttLink::poll);
}

RttLink::~RttLink()
{
    close();
}

void RttLink::setAttachOptions(const RttAttachOptions &options)
{
    if (!m_open)
        m_options = options;
}

int RttLink::parseChannelFromPort(const QString &portName) const
{
    return channelFromName(portName);
}

bool RttLink::open(const QString &portName, qint32 baudRate)
{
    Q_UNUSED(baudRate)
    if (!m_memory) {
        m_lastError = Tr::tr("RTT 内存访问未注入");
        emit errorOccurred(m_lastError);
        emit stateChanged(false);
        return false;
    }
    const int ch = channelFromName(portName);
    if (ch < 0) {
        m_lastError = Tr::tr("RTT 通道名无效（应为 RTT:0 形式）");
        emit errorOccurred(m_lastError);
        emit stateChanged(false);
        return false;
    }
    m_options.upChannel = ch;
    if (!attachControlBlock()) {
        emit errorOccurred(m_lastError);
        emit stateChanged(false);
        return false;
    }
    m_open = true;
    m_pollTimer->setInterval(m_options.pollIntervalMs > 0 ? m_options.pollIntervalMs : 50);
    m_pollTimer->start();
    emit stateChanged(true);
    return true;
}

void RttLink::close()
{
    if (!m_open)
        return;
    m_open = false;
    m_pollTimer->stop();
    m_channelValid = false;
    emit stateChanged(false);
}

bool RttLink::isOpen() const
{
    return m_open;
}

QString RttLink::lastError() const
{
    return m_lastError;
}

QStringList RttLink::availablePortNames() const
{
    // 通道号由控制块决定，未 attach 时给默认通道 0；UI 下拉可用。
    const int count = m_cb.maxUpBuffers > 0 ? static_cast<int>(m_cb.maxUpBuffers) : 1;
    QStringList names;
    for (int i = 0; i < qMin(count, 16); ++i)
        names << QStringLiteral("RTT:%1").arg(i);
    return names;
}

bool RttLink::attachControlBlock()
{
    quint32 cbAddr = m_options.controlBlockAddress;
    if (m_options.mode == RttAttachOptions::Mode::ScanRange) {
        cbAddr = scanForControlBlock(m_memory, m_options.scanStart, m_options.scanLength);
        if (cbAddr == 0) {
            m_lastError = Tr::tr("RAM 区间内未找到 RTT 控制块");
            return false;
        }
    }
    m_controlBlockAddress = cbAddr;   // 缓存实际地址，poll 重读描述符要用
    const QByteArray head = m_memory->read(cbAddr, kControlBlockWindow);
    if (!Domain::parseRttControlBlock(head, 0, &m_cb)) {
        m_lastError = Tr::tr("RTT 控制块无效（ID 不匹配或字段越界）");
        return false;
    }
    if (m_options.upChannel < 0 || m_options.upChannel >= m_cb.upBuffers.size()) {
        m_lastError = Tr::tr("RTT 上行通道 %1 不存在").arg(m_options.upChannel);
        return false;
    }
    m_channel = m_cb.upBuffers[m_options.upChannel];
    m_channelValid = true;
    return true;
}

void RttLink::poll()
{
    if (!m_open || !m_memory || !m_channelValid)
        return;
    // 每次轮询重读描述符：WrOff/RdOff 由目标/主机各自更新，需取最新值。
    // 复用 domain 的 parseRttDescriptor（同一字段布局），不重复解码逻辑。
    const int descOffset = 24 + m_options.upChannel * kDescriptorBytes;
    const QByteArray desc = m_memory->read(m_controlBlockAddress + descOffset,
                                           kDescriptorBytes);
    Domain::RttBufferDesc live = m_channel;
    Domain::RttBufferDesc fresh;
    if (Domain::parseRttDescriptor(desc, 0, &fresh))
        live = fresh;   // 读到最新值就用；短读/失败沿用缓存，不误判为空

    const Domain::RttReadSpan span = Domain::rttUpReadSpan(live.size, live.readOffset,
                                                           live.writeOffset);
    if (span.total <= 0)
        return;
    const QByteArray ring = m_memory->read(live.bufferAddr, static_cast<int>(live.size));
    const QByteArray payload = Domain::readRttUpPayload(ring, span);
    if (!payload.isEmpty())
        emit bytesReceived(payload);

    // 推进 RdOff = (RdOff + 实际读取长度) % size。长度以 span.total 为准
    // （镜像短读时少推进，避免跳过目标尚未写完的区域）。
    const quint32 consumed = static_cast<quint32>(payload.size());
    if (consumed > 0 && live.size > 0) {
        const quint32 next = (live.readOffset + consumed) % live.size;
        const int rdAddr = static_cast<int>(m_controlBlockAddress + descOffset + 16);
        QByteArray bytes;
        bytes.append(static_cast<char>(next & 0xFFu));
        bytes.append(static_cast<char>((next >> 8) & 0xFFu));
        bytes.append(static_cast<char>((next >> 16) & 0xFFu));
        bytes.append(static_cast<char>((next >> 24) & 0xFFu));
        m_memory->write(rdAddr, bytes);
    }
}

} // namespace McuPack::Infra
