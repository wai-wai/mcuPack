// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pdsc_reader.h"

#include <QXmlStreamReader>

namespace McuPack::Domain {

namespace {

// Qt6 中 QXmlStreamAttributes::value() 返回 QStringView（QStringRef 已移除）
quint32 toNumber(QStringView v)
{
    bool ok = false;
    const quint32 n = v.toUInt(&ok, 0);   // base 0：自动识别 0x 前缀
    return ok ? n : 0u;
}

bool isTrue(QStringView v)
{
    // 只有显式 1/true 才算真。CMSIS-Pack 里 startup 省略表示“不是启动区”，
    // 若把缺省当 true，IRAM1 会被误标成 startup（实测踩过）。
    return v == u'1' || v.compare(u"true", Qt::CaseInsensitive) == 0;
}

} // namespace

DeviceIndex PdscReader::parse(const QByteArray &xml, QString *error, const Limits &limits)
{
    DeviceIndex index;

    if (xml.size() > limits.maxBytes) {
        if (error) {
            *error = QStringLiteral("pdsc 体积超限：%1 字节（上限 %2 字节）")
                         .arg(xml.size())
                         .arg(limits.maxBytes);
        }
        return {};
    }

    QXmlStreamReader r(xml);
    QStringList stack;                     // 元素栈，用来判断“直接子元素”
    DeviceDescriptor *current = nullptr;    // 当前 <device>
    QString family;
    QString subFamily;
    QString familyVendor;
    int depthInVariant = 0;                 // >0 表示在 <variant> 内
    int elementsSeen = 0;                   // M40：累计 StartElement 计数
    QString limitHit;                       // M40：撞上限的原因（非空即中止）

    // 族/子族级默认值（实测：F4 的 Dclock 在 <subFamily>，svd 在 <subFamily>；
    // F1 则写在每个 <device> 上）。device 内再次出现时覆盖继承值。
    struct Inherited
    {
        QString compileHeader;
        QStringList compileDefines;
        QString svdPath;
        quint32 clockHz = 0;
        QString processorName;
    } inherited;

    while (!r.atEnd()) {
        const QXmlStreamReader::TokenType token = r.readNext();

        if (token == QXmlStreamReader::EndElement) {
            const QString name = r.name().toString();
            if (!stack.isEmpty())
                stack.removeLast();
            if (name == QLatin1String("variant") && depthInVariant > 0)
                --depthInVariant;
            else if (name == QLatin1String("device"))
                current = nullptr;
            else if (name == QLatin1String("subFamily"))
                subFamily.clear();
            else if (name == QLatin1String("family")) {
                family.clear();
                familyVendor.clear();
            }
            continue;
        }

        if (token != QXmlStreamReader::StartElement)
            continue;

        const QString name = r.name().toString();
        const QXmlStreamAttributes a = r.attributes();
        const bool atPackageLevel = (stack.size() == 1 && stack.first() == QLatin1String("package"));

        stack.append(name);

        // M40：元素数与嵌套深度两道闸门，撞上就中止（不继续把畸形文档读完）
        if (++elementsSeen > limits.maxElements) {
            limitHit = QStringLiteral("元素数超限（> %1，疑似实体膨胀/畸形文档）").arg(limits.maxElements);
            break;
        }
        if (stack.size() > limits.maxDepth) {
            limitHit = QStringLiteral("XML 嵌套深度超限（> %1 层）").arg(limits.maxDepth);
            break;
        }

        if (name == QLatin1String("package")) {
            // 现代 pdsc 用子元素 <vendor>/<name>，老包也可能写成属性，两处都取
            if (index.vendor.isEmpty())
                index.vendor = a.value(QLatin1String("vendor")).toString();
            if (index.packName.isEmpty())
                index.packName = a.value(QLatin1String("name")).toString();
        } else if (atPackageLevel && name == QLatin1String("vendor")) {
            const QString text = r.readElementText().trimmed();
            if (index.vendor.isEmpty() && !text.isEmpty())
                index.vendor = text;
            stack.removeLast();
        } else if (atPackageLevel && name == QLatin1String("name")) {
            const QString text = r.readElementText().trimmed();
            if (index.packName.isEmpty() && !text.isEmpty())
                index.packName = text;
            stack.removeLast();
        } else if (name == QLatin1String("release")) {
            const QString v = a.value(QLatin1String("version")).toString();
            if (index.packVersion.isEmpty() && !v.isEmpty())
                index.packVersion = v;
        } else if (name == QLatin1String("family")) {
            family = a.value(QLatin1String("Dfamily")).toString();
            familyVendor = a.value(QLatin1String("Dvendor")).toString();
            subFamily.clear();
        } else if (name == QLatin1String("subFamily")) {
            subFamily = a.value(QLatin1String("DsubFamily")).toString();
        } else if (name == QLatin1String("device")) {
            index.devices.append(DeviceDescriptor{});
            current = &index.devices.last();
            current->name = a.value(QLatin1String("Dname")).toString();
            current->vendor = a.value(QLatin1String("Dvendor")).toString();
            if (current->vendor.isEmpty())
                current->vendor = familyVendor.isEmpty() ? index.vendor : familyVendor;
            current->family = family;
            current->subFamily = subFamily;
            current->packName = index.packName;
            current->packVersion = index.packVersion;
            // 先继承族/子族默认值，device 内后续元素再覆盖
            current->compileHeader = inherited.compileHeader;
            current->compileDefines = inherited.compileDefines;
            current->svdPath = inherited.svdPath;
            current->clockHz = inherited.clockHz;
            current->processorName = inherited.processorName;
        } else if (name == QLatin1String("variant")) {
            ++depthInVariant;
            if (current) {
                const QString v = a.value(QLatin1String("Dvariant")).toString();
                if (!v.isEmpty())
                    current->variants.append(v);
            }
        } else if (name == QLatin1String("processor")) {
            if (current) {
                current->processorName = a.value(QLatin1String("Pname")).toString();
                current->clockHz = toNumber(a.value(QLatin1String("Dclock")));
            } else {
                inherited.processorName = a.value(QLatin1String("Pname")).toString();
                inherited.clockHz = toNumber(a.value(QLatin1String("Dclock")));
            }
        } else if (name == QLatin1String("compile")) {
            const QString header = a.value(QLatin1String("header")).toString();
            const QString defs = a.value(QLatin1String("define")).toString();
            const QStringList defineList = defs.isEmpty()
                ? QStringList{}
                : defs.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            if (current) {
                if (!header.isEmpty())
                    current->compileHeader = header;
                if (!defineList.isEmpty())
                    current->compileDefines = defineList;
            } else {
                if (!header.isEmpty())
                    inherited.compileHeader = header;
                if (!defineList.isEmpty())
                    inherited.compileDefines = defineList;
            }
        } else if (name == QLatin1String("debug")) {
            const QString svd = a.value(QLatin1String("svd")).toString();
            if (!svd.isEmpty()) {
                if (current)
                    current->svdPath = svd;
                else
                    inherited.svdPath = svd;
            }
        } else if (name == QLatin1String("memory")) {
            // CMSIS-Pack 用 id 属性（不是 name）；F1 pack 实测 <memory id="IROM1" .../>
            if (current) {
                MemoryRegion m;
                m.id = a.value(QLatin1String("id")).toString();
                m.start = toNumber(a.value(QLatin1String("start")));
                m.size = toNumber(a.value(QLatin1String("size")));
                m.isStartup = isTrue(a.value(QLatin1String("startup")));
                m.isDefault = isTrue(a.value(QLatin1String("default")));
                // variant 里重复声明的同名区不覆盖设备级定义
                if (depthInVariant == 0 || current->findMemory(m.id) == nullptr)
                    current->memories.append(m);
            }
        } else if (name == QLatin1String("algorithm")) {
            if (current) {
                FlashAlgorithm algo;
                algo.name = a.value(QLatin1String("name")).toString();
                algo.start = toNumber(a.value(QLatin1String("start")));
                algo.size = toNumber(a.value(QLatin1String("size")));
                algo.isDefault = isTrue(a.value(QLatin1String("default")));
                if (!algo.name.isEmpty())
                    current->algorithms.append(algo);
            }
        }
    }

    if (!limitHit.isEmpty()) {
        if (error)
            *error = QStringLiteral("pdsc 解析中止（第 %1 行）：%2").arg(r.lineNumber()).arg(limitHit);
        return {};
    }

    if (r.hasError()) {
        if (error)
            *error = QStringLiteral("pdsc 解析失败（第 %1 行第 %2 列）：%3")
                         .arg(r.lineNumber())
                         .arg(r.columnNumber())
                         .arg(r.errorString());
        return {};
    }

    // CMSIS-Pack 的 pack 标识是 "<vendor>.<name>"（如 Keil.STM32F1xx_DFP）；
    // pdsc 里 <vendor>/<name> 是分开写的，这里拼回去。
    if (!index.packName.isEmpty() && !index.packName.contains(QLatin1Char('.'))
        && !index.vendor.isEmpty()) {
        index.packName = index.vendor + QLatin1Char('.') + index.packName;
    }

    // 回填 pack 名/版本（<release> 在包尾，设备在包中，故解析完统一补）
    // 注意：设备创建时拿到的是“还没拼 vendor 前缀”的名字，所以这里必须无条件覆盖，
    // 只在为空时回填会留下 "STM32F1xx_DFP" 而不是 "Keil.STM32F1xx_DFP"（实测踩过）。
    for (DeviceDescriptor &d : index.devices) {
        if (!index.packName.isEmpty())
            d.packName = index.packName;
        if (!index.packVersion.isEmpty())
            d.packVersion = index.packVersion;
    }

    if (index.devices.isEmpty() && error)
        *error = QStringLiteral("pdsc 内没有解析到任何 <device>");
    return index;
}

} // namespace McuPack::Domain
