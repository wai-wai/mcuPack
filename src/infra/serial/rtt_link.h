// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 能力增强规划 2026-12-20 阶段三：RTT 链路适配（infra 层）。
//
// 设计要点（见《能力增强规划_2026-12-20.md》阶段三）：
//   1) 与 QSerialPortLink 并列，实现 ISerialLink 的**输出信号契约**
//      （bytesReceived/stateChanged/errorOccurred），UI 窗格零改动即可接 RTT。
//   2) open(portName, baudRate) 的 portName 语义重定义为通道选择（如 "RTT:0"），
//      baudRate 忽略——RTT 无 COM 口/波特率，不与串口语义硬套。
//   3) 唯一与探针耦合的缝是 IRttMemoryAccess：真机实现（J-Link/OpenOCD 读目标
//      RAM）留阶段三真机接线；离线注入 FakeMemory 即可驱动全链路单测。
//   4) 解码复用 domain 的 rtt_decode 纯函数（阶段二），不重复实现。
//
// 本轮交付的是可离线验证的链路逻辑；真机探针实现/插件装配切换属 R 类验收，
// 不在此处虚报。

#pragma once

#include "serial/serial_link.h"

#include "rtt_decode.h"   // mcupack_domain PUBLIC include 路径（src/domain）

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE
class QTimer;
QT_END_NAMESPACE

namespace McuPack::Infra {

// 目标内存访问抽象：RTT 控制块与环形缓冲都在目标 RAM 里。
// 真机实现读/写探针连接的目标；离线单测注入假内存。
class IRttMemoryAccess
{
public:
    virtual ~IRttMemoryAccess() = default;
    // 从目标地址读 len 字节；成功返回字节（可短于 len=部分读），失败返回空 QByteArray。
    virtual QByteArray read(quint32 address, int len) = 0;
    // 向目标地址写字节；返回是否成功（推进 RdOff 用）。
    virtual bool write(quint32 address, const QByteArray &data) = 0;
};

// 控制块搜索方式：固定地址（已知 _SEGGER_RTT 符号地址）或 RAM 区间扫描。
// 两种都只依赖 IRttMemoryAccess，离线可测。
struct RttAttachOptions
{
    enum class Mode { FixedAddress, ScanRange } mode = Mode::FixedAddress;
    quint32 controlBlockAddress = 0;   // FixedAddress 用
    quint32 scanStart = 0;             // ScanRange 用
    quint32 scanLength = 0;
    int upChannel = 0;                 // 上行通道号（0 默认）
    int pollIntervalMs = 50;           // 轮询间隔
};

// RTT 链路：读控制块 → 选上行通道 → 读 span 字节 → emit bytesReceived → 推进 RdOff。
// 不碰 UI/IDE（infra 层），不碰具体探针（经 IRttMemoryAccess 注入）。
class RttLink final : public ISerialLink
{
    Q_OBJECT

public:
    explicit RttLink(IRttMemoryAccess *memory, QObject *parent = nullptr);
    ~RttLink() override;

    // ISerialLink 契约。portName 形如 "RTT:0"/"RTT:1"（通道号），baudRate 忽略。
    bool open(const QString &portName, qint32 baudRate) override;
    void close() override;
    bool isOpen() const override;
    QString lastError() const override;
    QStringList availablePortNames() const override;

    // 配置 attach 方式；未 open 时调用有效。
    void setAttachOptions(const RttAttachOptions &options);

private:
    void poll();                       // 定时轮询：解析控制块 + 读上行 + 推进
    bool attachControlBlock();         // 定位并解析控制块，缓存通道描述符
    int parseChannelFromPort(const QString &portName) const;

    IRttMemoryAccess *m_memory = nullptr;
    RttAttachOptions m_options;
    Domain::RttControlBlock m_cb;
    Domain::RttBufferDesc m_channel;
    quint32 m_controlBlockAddress = 0;   // attach 实际定位到的地址（ScanRange 时 ≠ options）
    bool m_channelValid = false;
    bool m_open = false;
    QString m_lastError;
    QTimer *m_pollTimer = nullptr;
};

} // namespace McuPack::Infra
