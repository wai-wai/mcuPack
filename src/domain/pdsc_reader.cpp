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
    // pdsc 规范数值是十进制或 0x 十六进制；不能用 base 0，否则 "010" 会被当八进制解析成 8
    const quint32 n = v.startsWith(QLatin1String("0x")) || v.startsWith(QLatin1String("0X"))
                          ? v.toUInt(&ok, 16)
                          : v.toUInt(&ok, 10);
    return ok ? n : 0u;
}

bool isTrue(QStringView v)
{
    // 只有显式 1/true 才算真。CMSIS-Pack 里 startup 省略表示“不是启动区”，
    // 若把缺省当 true，IRAM1 会被误标成 startup（实测踩过）。
    return v == u'1' || v.compare(u"true", Qt::CaseInsensitive) == 0;
}

void applyFacts(DeviceDescriptor &d, const QString &element, const QXmlStreamAttributes &a)
{
    if (element == QLatin1String("processor")) {
        if (a.hasAttribute(QLatin1String("Pname")))
            d.processorName = a.value(QLatin1String("Pname")).toString();
        if (a.hasAttribute(QLatin1String("Dclock")))
            d.clockHz = toNumber(a.value(QLatin1String("Dclock")));
    } else if (element == QLatin1String("compile")) {
        if (a.hasAttribute(QLatin1String("header")))
            d.compileHeader = a.value(QLatin1String("header")).toString();
        if (a.hasAttribute(QLatin1String("define")))
            d.compileDefines = a.value(QLatin1String("define")).toString()
                                   .split(QLatin1Char(' '), Qt::SkipEmptyParts);
    } else if (element == QLatin1String("debug")) {
        if (a.hasAttribute(QLatin1String("svd")))
            d.svdPath = a.value(QLatin1String("svd")).toString();
    } else if (element == QLatin1String("memory")) {
        const QString id = a.value(a.hasAttribute(QLatin1String("id"))
                                       ? QLatin1String("id") : QLatin1String("name")).toString();
        if (id.isEmpty())
            return;
        qsizetype pos = 0;
        while (pos < d.memories.size()
               && d.memories.at(pos).id.compare(id, Qt::CaseInsensitive) != 0) {
            ++pos;
        }
        if (pos == d.memories.size()) {
            MemoryRegion memory;
            memory.id = id;
            d.memories.append(memory);
        }
        MemoryRegion &memory = d.memories[pos];
        if (a.hasAttribute(QLatin1String("start")))
            memory.start = toNumber(a.value(QLatin1String("start")));
        if (a.hasAttribute(QLatin1String("size")))
            memory.size = toNumber(a.value(QLatin1String("size")));
        if (a.hasAttribute(QLatin1String("startup")))
            memory.isStartup = isTrue(a.value(QLatin1String("startup")));
        if (a.hasAttribute(QLatin1String("default")))
            memory.isDefault = isTrue(a.value(QLatin1String("default")));
    } else if (element == QLatin1String("algorithm")) {
        const QString name = a.value(QLatin1String("name")).toString();
        if (name.isEmpty())
            return;
        qsizetype pos = 0;
        while (pos < d.algorithms.size() && d.algorithms.at(pos).name != name)
            ++pos;
        if (pos == d.algorithms.size()) {
            FlashAlgorithm algorithm;
            algorithm.name = name;
            d.algorithms.append(algorithm);
        }
        FlashAlgorithm &algorithm = d.algorithms[pos];
        if (a.hasAttribute(QLatin1String("start")))
            algorithm.start = toNumber(a.value(QLatin1String("start")));
        if (a.hasAttribute(QLatin1String("size")))
            algorithm.size = toNumber(a.value(QLatin1String("size")));
        if (a.hasAttribute(QLatin1String("default")))
            algorithm.isDefault = isTrue(a.value(QLatin1String("default")));
    }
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
    QStringList stack;
    struct Scope
    {
        QString element;
        QXmlStreamAttributes attributes;
        QVector<QPair<QString, QXmlStreamAttributes>> declarations;
        DeviceDescriptor resolved;
        qsizetype parent = -1;
        qsizetype depth = 0;
        bool hasVendor = false;
    };
    QVector<Scope> scopes;
    QVector<qsizetype> activeScopes;
    int elementsSeen = 0;
    QString limitHit;

    while (!r.atEnd()) {
        const QXmlStreamReader::TokenType token = r.readNext();

        if (token == QXmlStreamReader::EndElement) {
            if (!activeScopes.isEmpty() && scopes.at(activeScopes.last()).depth == stack.size())
                activeScopes.removeLast();
            if (!stack.isEmpty())
                stack.removeLast();
            continue;
        }

        if (token != QXmlStreamReader::StartElement)
            continue;

        const QString name = r.name().toString();
        const QXmlStreamAttributes a = r.attributes();
        const bool atPackageLevel = (stack.size() == 1 && stack.first() == QLatin1String("package"));
        const bool atDevicesLevel = (stack.size() == 2 && stack.first() == QLatin1String("package")
                                     && stack.last() == QLatin1String("devices"));
        const bool atScopeLevel = !activeScopes.isEmpty()
            && scopes.at(activeScopes.last()).depth == stack.size();
        const QString parent = stack.isEmpty() ? QString{} : stack.last();
        const bool parentIsGroup = parent == QLatin1String("family") || parent == QLatin1String("subFamily");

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
        } else if ((atDevicesLevel && name == QLatin1String("family"))
                   || (atScopeLevel
                       && ((parentIsGroup && (name == QLatin1String("subFamily") || name == QLatin1String("device")))
                           || (parent == QLatin1String("device") && name == QLatin1String("variant"))))) {
            Scope scope;
            scope.element = name;
            scope.attributes = a;
            scope.parent = atScopeLevel ? activeScopes.last() : -1;
            scope.depth = stack.size();
            scopes.append(scope);
            activeScopes.append(scopes.size() - 1);
        } else if (atScopeLevel) {
            if (name == QLatin1String("processor") || name == QLatin1String("compile")
                || name == QLatin1String("debug") || name == QLatin1String("memory")
                || name == QLatin1String("algorithm")) {
                scopes[activeScopes.last()].declarations.append({name, a});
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

    // 延迟解析：CMSIS-Pack 的继承与声明顺序无关——写在子设备之后的父级事实
    // 同样要生效，所以解析时只记录声明，读完后再按 父→子 顺序统一合并。
    for (qsizetype i = 0; i < scopes.size(); ++i) {
        Scope &scope = scopes[i];
        DeviceDescriptor d = scope.parent >= 0 ? scopes.at(scope.parent).resolved
                                               : DeviceDescriptor{};
        const QXmlStreamAttributes &a = scope.attributes;
        scope.hasVendor = a.hasAttribute(QLatin1String("Dvendor"))
            || (scope.parent >= 0 && scopes.at(scope.parent).hasVendor);
        if (a.hasAttribute(QLatin1String("Dvendor")))
            d.vendor = a.value(QLatin1String("Dvendor")).toString();
        if (scope.element == QLatin1String("family") && a.hasAttribute(QLatin1String("Dfamily")))
            d.family = a.value(QLatin1String("Dfamily")).toString();
        if (scope.element == QLatin1String("subFamily") && a.hasAttribute(QLatin1String("DsubFamily")))
            d.subFamily = a.value(QLatin1String("DsubFamily")).toString();
        if (scope.element == QLatin1String("device")) {
            if (a.hasAttribute(QLatin1String("Dname"))) {
                d.name = a.value(QLatin1String("Dname")).toString();
                // v2.189：Artery 的 pdsc 把 Dname 写成 "-AT32F403CCT6"（前导
                // '-'），直接透传会让家族 traits 判定落空、工程名 toLower 变
                // "-at32…" 被判非法。规范化掉前导杠（其他厂商 Dname 无杠，不受影响）。
                while (d.name.startsWith(QLatin1Char('-')))
                    d.name.remove(0, 1);
            }
        } else if (scope.element == QLatin1String("variant")) {
            d.variantOf = scopes.at(scope.parent).resolved.name;
            d.name = a.value(QLatin1String("Dvariant")).toString();
            while (d.name.startsWith(QLatin1Char('-')))
                d.name.remove(0, 1);
            d.variants.clear();
        }
        for (const auto &declaration : scope.declarations)
            applyFacts(d, declaration.first, declaration.second);
        scope.resolved = d;
    }

    QVector<QStringList> variantNames(scopes.size());
    for (qsizetype i = 0; i < scopes.size(); ++i) {
        const Scope &scope = scopes.at(i);
        if (scope.element == QLatin1String("variant") && !scope.resolved.name.isEmpty())
            variantNames[scope.parent].append(scope.resolved.name);
    }
    for (qsizetype i = 0; i < scopes.size(); ++i) {
        const Scope &scope = scopes.at(i);
        const bool isDevice = scope.element == QLatin1String("device");
        const bool isVariant = scope.element == QLatin1String("variant")
            && !scope.resolved.name.isEmpty();
        if (!isDevice && !isVariant)
            continue;
        DeviceDescriptor d = scope.resolved;
        if (isDevice)
            d.variants = variantNames.at(i);
        if (!scope.hasVendor)
            d.vendor = index.vendor;
        index.devices.append(d);
    }

    // CMSIS-Pack 的 pack 标识是 "<vendor>.<name>"（如 Keil.STM32F1xx_DFP）；
    // pdsc 里 <vendor>/<name> 是分开写的，这里拼回去。
    if (!index.packName.isEmpty() && !index.packName.contains(QLatin1Char('.'))
        && !index.vendor.isEmpty()) {
        index.packName = index.vendor + QLatin1Char('.') + index.packName;
    }

    // 包名/版本可能在设备之后出现，统一回填完整 pack 标识。
    for (DeviceDescriptor &d : index.devices) {
        if (!index.packName.isEmpty())
            d.packName = index.packName;
        if (!index.packVersion.isEmpty())
            d.packVersion = index.packVersion;
    }

    // v2.53：devices 为空不再是错误——无 <device> 的 pdsc 是合法的驱动/中间件包
    // （mdwpack 类）；是否可装、如何提示由调用方（安装用例 / 扫描 / 向导）决定。
    return index;
}

} // namespace McuPack::Domain
