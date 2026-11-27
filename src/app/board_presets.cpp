// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "board_presets.h"

namespace McuPack::App {

namespace {

// 板级预设表。取值口径（写错就是生成后点不亮灯 / printf 没输出，别凭印象改）：
//  - BluePill（STM32F103C8/CB 最小板）：LED 在 PC13 且阳极接 3.3V → 低电平点亮；
//    板载 8 MHz 晶振；串口常用 PA9/PA10 = USART1。
//  - NUCLEO-F103RB / F401RE / F411RE：用户 LED LD2 在 PA5，高电平点亮；
//    HSE 由 ST-LINK MCO 提供 8 MHz；ST-LINK VCP 默认接 USART2（PA2/PA3）。
// familyKeys 用 template_catalog 的 familyKey；GD32F103/AIR32F103 等兼容芯片
// 走 f1 默认分支，同样命中。
QVector<BoardPreset> makePresets()
{
    QVector<BoardPreset> out;

    BoardPreset bluepill;
    bluepill.key = QStringLiteral("bluepill-f103");
    bluepill.displayName = QStringLiteral("BluePill STM32F103C8/CB");
    bluepill.familyKeys = {QStringLiteral("f1")};
    bluepill.ledPort = QStringLiteral("C");
    bluepill.ledPin = 13;
    bluepill.ledActiveLow = true;
    bluepill.printfUart = QStringLiteral("USART1");
    bluepill.hseHz = 8000000;
    out.append(bluepill);

    BoardPreset nucleoF103;
    nucleoF103.key = QStringLiteral("nucleo-f103rb");
    nucleoF103.displayName = QStringLiteral("NUCLEO-F103RB");
    nucleoF103.familyKeys = {QStringLiteral("f1")};
    nucleoF103.ledPort = QStringLiteral("A");
    nucleoF103.ledPin = 5;
    nucleoF103.ledActiveLow = false;
    nucleoF103.printfUart = QStringLiteral("USART2");
    nucleoF103.hseHz = 8000000;
    out.append(nucleoF103);

    BoardPreset nucleoF401;
    nucleoF401.key = QStringLiteral("nucleo-f401re");
    nucleoF401.displayName = QStringLiteral("NUCLEO-F401RE");
    nucleoF401.familyKeys = {QStringLiteral("f4")};
    nucleoF401.ledPort = QStringLiteral("A");
    nucleoF401.ledPin = 5;
    nucleoF401.ledActiveLow = false;
    nucleoF401.printfUart = QStringLiteral("USART2");
    nucleoF401.hseHz = 8000000;
    out.append(nucleoF401);

    BoardPreset nucleoF411;
    nucleoF411.key = QStringLiteral("nucleo-f411re");
    nucleoF411.displayName = QStringLiteral("NUCLEO-F411RE");
    nucleoF411.familyKeys = {QStringLiteral("f4")};
    nucleoF411.ledPort = QStringLiteral("A");
    nucleoF411.ledPin = 5;
    nucleoF411.ledActiveLow = false;
    nucleoF411.printfUart = QStringLiteral("USART2");
    nucleoF411.hseHz = 8000000;
    out.append(nucleoF411);

    return out;
}

} // namespace

const QVector<BoardPreset> &allBoardPresets()
{
    static const QVector<BoardPreset> kPresets = makePresets();
    return kPresets;
}

const BoardPreset *boardPresetFor(const QString &key)
{
    for (const BoardPreset &p : allBoardPresets()) {
        if (p.key == key)
            return &p;
    }
    return nullptr;
}

QVector<const BoardPreset *> boardPresetsForFamily(const QString &familyKey)
{
    QVector<const BoardPreset *> out;
    for (const BoardPreset &p : allBoardPresets()) {
        if (p.familyKeys.contains(familyKey))
            out.append(&p);
    }
    return out;
}

} // namespace McuPack::App
