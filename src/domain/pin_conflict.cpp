// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 引脚冲突检测实现（阶段四 T4.5）：纯函数，无 IO、无进程、无 IDE 依赖。

#include "pin_conflict.h"

#include <QHash>

namespace McuPack::Domain {

QString normalizePort(const QString &port)
{
    QString p = port.trimmed();
    if (p.startsWith(QLatin1String("GPIO"), Qt::CaseInsensitive))
        p.remove(0, 4);
    if (p.size() != 1)
        return QString();
    const QChar c = p.at(0).toUpper();
    // 只认可端口字母 A..G（现有档案 gpioPortRange 的并集上限）；
    // 越界字母视为无效，避免把 "X" 这类拼写错误静默放行。
    if (c < QLatin1Char('A') || c > QLatin1Char('G'))
        return QString();
    return QString(c);
}

QString pinLabel(const QString &port, int pin)
{
    const QString p = normalizePort(port);
    if (p.isEmpty() || pin < 0 || pin > 15)
        return QString();
    return QStringLiteral("P%1%2").arg(p).arg(pin);
}

namespace {

// 冲突判定：同一 (port,pin) 上两两比较。
//   * 功能名相同且 AF 相同 → 幂等，跳过；
//   * AF 不同 → AfCollision（含 GPIO(0) 与复用功能抢占）；
//   * 其余（功能不同、AF 同）→ DuplicatePin。
bool isConflict(const PinAssignment &a, const PinAssignment &b, PinConflictKind *kind)
{
    if (a.function == b.function && a.af == b.af)
        return false;
    if (a.af != b.af) {
        *kind = PinConflictKind::AfCollision;
        return true;
    }
    *kind = PinConflictKind::DuplicatePin;
    return true;
}

QString afText(unsigned af)
{
    return af == 0 ? QStringLiteral("GPIO") : QStringLiteral("AF%1").arg(af);
}

} // namespace

QVector<PinConflict> detectPinConflicts(const QVector<PinAssignment> &assignments)
{
    // 按 "port:pin" 分组，保留首次出现顺序 → 输出顺序稳定可断言。
    QHash<QString, QVector<int>> groups;
    QVector<QString> keyOrder;
    for (int i = 0; i < assignments.size(); ++i) {
        const PinAssignment &a = assignments.at(i);
        const QString port = normalizePort(a.port);
        if (port.isEmpty() || a.pin < 0 || a.pin > 15)
            continue; // 无效引脚不参与判定（不崩、不误报）
        const QString key = port + QLatin1Char(':') + QString::number(a.pin);
        if (!groups.contains(key))
            keyOrder.append(key);
        groups[key].append(i);
    }

    QVector<PinAssignment> valid;
    valid.reserve(assignments.size());
    for (int i = 0; i < assignments.size(); ++i) {
        PinAssignment a = assignments.at(i);
        a.port = normalizePort(a.port);
        valid.append(a);
    }

    QVector<PinConflict> out;
    for (const QString &key : keyOrder) {
        const QVector<int> &idx = groups.value(key);
        for (int m = 0; m < idx.size(); ++m) {
            for (int n = m + 1; n < idx.size(); ++n) {
                const PinAssignment &a = valid.at(idx.at(m));
                const PinAssignment &b = valid.at(idx.at(n));
                PinConflictKind kind;
                if (!isConflict(a, b, &kind))
                    continue;
                PinConflict c;
                c.kind = kind;
                c.port = a.port;
                c.pin = a.pin;
                c.location = pinLabel(a.port, a.pin);
                c.firstFunction = a.function;
                c.firstAf = a.af;
                c.secondFunction = b.function;
                c.secondAf = b.af;
                out.append(c);
            }
        }
    }
    return out;
}

QString describeConflict(const PinConflict &c)
{
    const QString type = c.kind == PinConflictKind::AfCollision
                             ? QStringLiteral("复用功能 AF 冲突") : QStringLiteral("引脚重复分配");
    return QStringLiteral("%1: %2(%3) 与 %4(%5) — %6")
        .arg(c.location, c.firstFunction, afText(c.firstAf),
             c.secondFunction, afText(c.secondAf), type);
}

} // namespace McuPack::Domain
