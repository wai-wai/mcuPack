// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "svd_interrupts.h"

#include <QXmlStreamReader>

#include <algorithm>

namespace McuPack::Domain {

QVector<InterruptEntry> SvdInterrupts::parse(const QByteArray &svd, QString *error)
{
    QVector<InterruptEntry> out;
    if (svd.isEmpty()) {
        if (error)
            *error = QStringLiteral("SVD 内容为空");
        return out;
    }

    QXmlStreamReader xml(svd);
    int depthInInterrupt = 0;
    QString pendingName;
    int pendingNumber = -1;

    // 两条收条目路径（正常闭合 / 文档截断补收）必须共用同一份去重口径，
    // 否则截断 SVD 末尾的同号条目会绕过检查，覆盖 vectorNames 里已有的名字。
    auto appendIfUnique = [&out](const QString &name, int number) {
        bool dup = std::any_of(out.cbegin(), out.cend(), [number](const InterruptEntry &e) {
            return e.number == number;
        });
        if (!dup)
            out.push_back({name, number});
    };

    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QStringView n = xml.name();
            if (n == QLatin1String("interrupt"))
                ++depthInInterrupt;
            else if (depthInInterrupt > 0 && n == QLatin1String("name"))
                pendingName = xml.readElementText().trimmed();
            else if (depthInInterrupt > 0 && n == QLatin1String("value")) {
                bool ok = false;
                pendingNumber = xml.readElementText().trimmed().toInt(&ok);
                // 与 header_irqs.cpp 同口径：超出合理范围的中断号不采信，
                // 否则 vectorNames 会被一条记录撑到巨大 resize
                if (!ok || pendingNumber >= 1024)
                    pendingNumber = -1;
            }
        } else if (xml.isEndElement() && xml.name() == QLatin1String("interrupt")) {
            --depthInInterrupt;
            if (!pendingName.isEmpty() && pendingNumber >= 0)
                appendIfUnique(pendingName, pendingNumber);
            pendingName.clear();
            pendingNumber = -1;
        }
    }

    // 文档在中途断掉时，最后一个 <interrupt> 可能没有闭合标签：
    // 只要 name/value 都齐了就先收下，再报错 —— 宁可留数据也不要静默丢。
    if (!pendingName.isEmpty() && pendingNumber >= 0) {
        appendIfUnique(pendingName, pendingNumber);
        pendingName.clear();
        pendingNumber = -1;
    }

    if (xml.hasError()) {
        if (error)
            *error = QStringLiteral("SVD 解析失败（%1）：%2")
                         .arg(xml.lineNumber())
                         .arg(xml.errorString());
    } else if (!xml.isEndDocument()) {
        // 有些 SVD 不是完整文档（缺结尾标签），已拿到的条目仍然可用，只报错不丢弃
        if (error)
            *error = QStringLiteral("SVD 文档不完整");
    }

    std::sort(out.begin(), out.end(),
              [](const InterruptEntry &a, const InterruptEntry &b) { return a.number < b.number; });
    return out;
}

QVector<QString> SvdInterrupts::vectorNames(const QVector<InterruptEntry> &entries,
                                            int *peripheralCount)
{
    QVector<QString> names;
    for (const auto &e : entries) {
        if (e.number < 0 || e.number >= 1024)
            continue;
        if (e.number >= names.size())
            names.resize(e.number + 1);
        names[e.number] = e.name;
    }
    if (peripheralCount)
        *peripheralCount = names.size();
    return names;
}

} // namespace McuPack::Domain
