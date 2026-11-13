// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "svd_parser.h"

#include <QFile>
#include <QXmlStreamReader>

#include <algorithm>

namespace McuPack::App {

namespace {

enum Access { AccessUnknown, AccessReadOnly, AccessWriteOnly, AccessReadWrite };

// 与 QtC peripheralregisterhandler 的 decodeNumeric 同口径（先十进制再十六进制），
// 用 64 位解析
quint64 decodeNumeric(const QString &text)
{
    bool ok = false;
    const quint64 result = text.toULongLong(&ok, 10);
    if (ok)
        return result;
    return text.toULongLong(&ok, 16);
}

struct ParsedField
{
    QString name;
    int bitOffset = 0;
    int bitWidth = 1;
};

struct ParsedRegister
{
    QString name;
    quint64 offset = 0;   // 相对外设基址
    int size = 32;
    QString access;       // "RO"/"WO"/"RW"，SVD 未给则空
    QList<ParsedField> fields;
};

QString mapAccess(const QString &svdAccess)
{
    if (svdAccess == QLatin1String("read-only"))
        return QStringLiteral("RO");
    if (svdAccess == QLatin1String("write-only"))
        return QStringLiteral("WO");
    if (svdAccess == QLatin1String("read-write"))
        return QStringLiteral("RW");
    return QString();
}

struct ParsedGroup
{
    QString name;
    QString description;
    quint64 baseAddress = 0;
    QList<ParsedRegister> registers;
};

void handleField(QXmlStreamReader &in, ParsedField &field)
{
    while (in.readNextStartElement()) {
        const auto elementName = in.name();
        if (elementName == QLatin1String("name")) {
            field.name = in.readElementText();
        } else if (elementName == QLatin1String("bitOffset")) {
            field.bitOffset = int(decodeNumeric(in.readElementText()));
        } else if (elementName == QLatin1String("bitWidth")) {
            field.bitWidth = int(decodeNumeric(in.readElementText()));
        } else {
            in.skipCurrentElement();
        }
    }
    if (field.bitWidth <= 0)
        field.bitWidth = 1;
}

void handleRegister(QXmlStreamReader &in, ParsedRegister &reg)
{
    while (in.readNextStartElement()) {
        const auto elementName = in.name();
        if (elementName == QLatin1String("name")) {
            reg.name = in.readElementText();
        } else if (elementName == QLatin1String("addressOffset")) {
            reg.offset = decodeNumeric(in.readElementText());
        } else if (elementName == QLatin1String("size")) {
            reg.size = int(decodeNumeric(in.readElementText()));
        } else if (elementName == QLatin1String("access")) {
            reg.access = mapAccess(in.readElementText());
        } else if (elementName == QLatin1String("fields")) {
            reg.fields.clear();
            while (in.readNextStartElement()) {
                if (in.name() == QLatin1String("field")) {
                    ParsedField field;
                    handleField(in, field);
                    if (!field.name.isEmpty())
                        reg.fields.push_back(field);
                } else {
                    in.skipCurrentElement();
                }
            }
        } else {
            in.skipCurrentElement();
        }
    }
    if (reg.size <= 0)
        reg.size = 32;
}

// derivedFrom 先整组拷贝（含寄存器表），再由自身元素覆盖（与 QtC handleGroup 同构）
void handleGroup(QXmlStreamReader &in, QList<ParsedGroup> &groups)
{
    ParsedGroup group;
    const auto fromGroupName = in.attributes().value(QLatin1String("derivedFrom"));
    if (!fromGroupName.isEmpty()) {
        const auto it = std::find_if(groups.cbegin(), groups.cend(),
                                     [fromGroupName](const ParsedGroup &g) {
            return fromGroupName == g.name;
        });
        if (it != groups.cend())
            group = *it;
    }
    while (in.readNextStartElement()) {
        const auto elementName = in.name();
        if (elementName == QLatin1String("name")) {
            group.name = in.readElementText();
        } else if (elementName == QLatin1String("description")) {
            group.description = in.readElementText();
        } else if (elementName == QLatin1String("baseAddress")) {
            group.baseAddress = decodeNumeric(in.readElementText());
        } else if (elementName == QLatin1String("registers")) {
            group.registers.clear();
            while (in.readNextStartElement()) {
                if (in.name() == QLatin1String("register")) {
                    ParsedRegister reg;
                    handleRegister(in, reg);
                    group.registers.push_back(reg);
                } else {
                    in.skipCurrentElement();
                }
            }
        } else {
            in.skipCurrentElement();
        }
    }
    groups.push_back(group);
}

} // namespace

QList<SvdPeripheral> parseSvdPeripherals(const QString &srcSvd, QString *error)
{
    if (error)
        error->clear();
    QFile f(srcSvd);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("无法打开 SVD：%1").arg(srcSvd);
        return {};
    }
    QXmlStreamReader in(&f);
    QList<ParsedGroup> groups;
    while (in.readNextStartElement()) {
        if (in.name() == QLatin1String("device")) {
            while (in.readNextStartElement()) {
                if (in.name() == QLatin1String("peripherals")) {
                    while (in.readNextStartElement()) {
                        if (in.name() == QLatin1String("peripheral"))
                            handleGroup(in, groups);
                        else
                            in.skipCurrentElement();
                    }
                } else {
                    in.skipCurrentElement();
                }
            }
        }
    }

    QList<SvdPeripheral> result;
    for (const ParsedGroup &group : groups) {
        if (group.registers.isEmpty())
            continue;
        SvdPeripheral periph;
        periph.name = group.name;
        periph.description = group.description;
        periph.baseAddress = group.baseAddress;
        for (const ParsedRegister &reg : group.registers) {
            SvdRegister out;
            out.name = reg.name;
            out.address = group.baseAddress + reg.offset;
            out.size = reg.size;
            out.access = reg.access;
            for (const ParsedField &field : reg.fields) {
                SvdField outField;
                outField.name = field.name;
                outField.bitOffset = field.bitOffset;
                outField.bitWidth = field.bitWidth;
                out.fields.push_back(outField);
            }
            periph.registers.push_back(out);
        }
        result.push_back(periph);
    }
    if (result.isEmpty() && error)
        *error = QStringLiteral("SVD 中解析不到任何寄存器：%1").arg(srcSvd);
    return result;
}

} // namespace McuPack::App
