// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "template_catalog.h"

#include "core_profile.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QVector>

namespace McuPack::App {

namespace {

TemplateSpec makeReg()
{
    TemplateSpec s;
    s.kind = TemplateKind::Reg;
    s.id = QStringLiteral("reg");
    s.displayName = QStringLiteral("寄存器（REG）");
    s.sourceFiles = {QStringLiteral("main.c"), QStringLiteral("startup.c"),
                     QStringLiteral("system_clock.c"), QStringLiteral("syscalls.c")};
    s.extraHeaders = {QStringLiteral("stm32f10x.h"), QStringLiteral("core_cm3.h")};
    s.requiredAssets = {QStringLiteral("设备头（pdsc 的 header 字段）"),
                        QStringLiteral("CMSIS Core 头（core_cm3.h）")};
    s.implemented = true;
    return s;
}

TemplateSpec makeSpl()
{
    TemplateSpec s = makeReg();
    s.kind = TemplateKind::Spl;
    s.id = QStringLiteral("spl");
    s.displayName = QStringLiteral("标准外设库（SPL）");
    s.extraHeaders = {QStringLiteral("stm32f10x_conf.h"),
                      QStringLiteral("StdPeriph_Driver/inc/*.h")};
    // 裁剪规则（§6.4.2 最小可编译集）：模板示例只用 RCC/GPIO/USART，
    // 生成器只拷这三对外设的 .c/.h + 生成的 stm32f10x_conf.h。
    s.requiredAssets = {QStringLiteral("Device/StdPeriph_Driver/src/stm32f10x_rcc.c"),
                        QStringLiteral("Device/StdPeriph_Driver/src/stm32f10x_gpio.c"),
                        QStringLiteral("Device/StdPeriph_Driver/src/stm32f10x_usart.c"),
                        QStringLiteral("Device/StdPeriph_Driver/inc/stm32f10x_rcc.h"),
                        QStringLiteral("Device/StdPeriph_Driver/inc/stm32f10x_gpio.h"),
                        QStringLiteral("Device/StdPeriph_Driver/inc/stm32f10x_usart.h")};
    s.implemented = true;
    return s;
}

TemplateSpec makeLl()
{
    TemplateSpec s = makeReg();
    s.kind = TemplateKind::Ll;
    s.id = QStringLiteral("ll");
    s.displayName = QStringLiteral("Cube LL");
    s.extraHeaders = {QStringLiteral("stm32f1xx_ll_*.h")};
    // LL 与 HAL 同源 Cube（D15）：HAL 驱动仓库同时含 ll_*.c，只是取用集合不同。
    // 资产不在 pack 里，生成时按 cubeDir（STM32CubeF1 拆分仓库或整包布局都可）校验。
    s.requiredAssets = {QStringLiteral("stm32f1xx-hal-driver/Src/stm32f1xx_ll_rcc.c"),
                        QStringLiteral("stm32f1xx-hal-driver/Src/stm32f1xx_ll_gpio.c"),
                        QStringLiteral("stm32f1xx-hal-driver/Src/stm32f1xx_ll_usart.c"),
                        QStringLiteral("stm32f1xx-hal-driver/Src/stm32f1xx_ll_utils.c"),
                        QStringLiteral("cmsis-device-f1/Include/stm32f1xx.h")};
    s.implemented = true;
    return s;
}

TemplateSpec makeHal()
{
    TemplateSpec s = makeReg();
    s.kind = TemplateKind::Hal;
    s.id = QStringLiteral("hal");
    s.displayName = QStringLiteral("Cube HAL");
    s.extraHeaders = {QStringLiteral("stm32f1xx_hal_conf.h"), QStringLiteral("stm32f1xx_hal_msp.c")};
    s.requiredAssets = {QStringLiteral("stm32f1xx-hal-driver/Src/stm32f1xx_hal.c"),
                        QStringLiteral("stm32f1xx-hal-driver/Src/stm32f1xx_hal_rcc.c"),
                        QStringLiteral("stm32f1xx-hal-driver/Src/stm32f1xx_hal_gpio.c"),
                        QStringLiteral("stm32f1xx-hal-driver/Src/stm32f1xx_hal_uart.c"),
                        QStringLiteral("stm32f1xx-hal-driver/Inc/stm32f1xx_hal.h"),
                        QStringLiteral("cmsis-device-f1/Include/stm32f1xx.h")};
    s.implemented = true;
    return s;
}

// CubeF1 资产目录解析（D15/D23）。ST 有两种落地形态：
//   整包  <cubeDir>/Drivers/STM32F1xx_HAL_Driver + <cubeDir>/Drivers/CMSIS/Device/ST/STM32F1xx
//   拆分  <cubeDir>/stm32f1xx-hal-driver + <cubeDir>/cmsis-device-f1（GitHub master zip 即此形态，
//         HAL_Driver 与器件头是子模块，整包 zip 里是空的——实测踩过）
// cubeDir 本身就是仓库根的用法也容忍（用户直接指向 hal 仓库）。返回空串 = 该形态没找到。
QString dirWithFile(const QStringList &candidates, const QString &marker)
{
    for (const QString &dir : candidates) {
        if (QFileInfo(QDir(dir).filePath(marker)).isFile())
            return QDir::cleanPath(dir);
    }
    return {};
}

// Cube 器件头按密度分派（stm32f103xe.h 覆盖 C/D/E 三档）。密度位取自器件名：
// STM32F103Z[E]T6 → 'E'。表按 STM32F1 系列行（00/01/02/03/05/07）给出 suffix。
QString cubeDefineForDensity(const QString &line, QChar density)
{
    static const QHash<QString, QHash<QChar, const char *>> kTable = {
        {QStringLiteral("00"), {{'8', "xB"}, {'B', "xB"}, {'C', "xE"}, {'D', "xE"}, {'E', "xE"}, {'F', "xE"}, {'G', "xE"}}},
        {QStringLiteral("01"), {{'4', "x6"}, {'6', "x6"}, {'8', "xB"}, {'B', "xB"}, {'C', "xE"}, {'D', "xE"}, {'E', "xE"}, {'F', "xG"}, {'G', "xG"}}},
        {QStringLiteral("02"), {{'6', "x6"}, {'8', "xB"}, {'B', "xB"}}},
        {QStringLiteral("03"), {{'4', "x6"}, {'6', "x6"}, {'8', "xB"}, {'B', "xB"}, {'C', "xE"}, {'D', "xE"}, {'E', "xE"}, {'F', "xG"}, {'G', "xG"}}},
        {QStringLiteral("05"), {{'C', "xC"}, {'D', "xC"}, {'E', "xC"}}},
        {QStringLiteral("07"), {{'C', "xC"}, {'D', "xC"}, {'E', "xC"}}},
    };
    const auto rowIt = kTable.constFind(line);
    if (rowIt == kTable.constEnd())
        return {};
    const auto suffixIt = rowIt->constFind(density);
    if (suffixIt == rowIt->constEnd())
        return {};
    return QStringLiteral("STM32F1%1%2").arg(line, *suffixIt);
}

} // namespace

QString TemplateCatalog::cubeDeviceDefine(const Domain::DeviceDescriptor &dev)
{
    // STM32F103ZET6 → family "1" + line "03" + pin 'Z' + density 'E'
    static const QRegularExpression name(
        QStringLiteral("^STM32F1(\\d{2})([A-Z])([0-9A-Z])"));
    const auto m = name.match(dev.name);
    if (!m.hasMatch())
        return {};
    return cubeDefineForDensity(m.captured(1), m.captured(3).at(0));
}

QVector<TemplateSpec> TemplateCatalog::all()
{
    return {makeReg(), makeSpl(), makeLl(), makeHal()};
}

bool TemplateCatalog::find(TemplateKind kind, TemplateSpec *out)
{
    for (const auto &s : all()) {
        if (s.kind == kind) {
            if (out)
                *out = s;
            return true;
        }
    }
    return false;
}

bool TemplateCatalog::findById(const QString &id, TemplateSpec *out)
{
    for (const auto &s : all()) {
        if (s.id.compare(id, Qt::CaseInsensitive) == 0) {
            if (out)
                *out = s;
            return true;
        }
    }
    return false;
}

QString TemplateCatalog::id(TemplateKind kind)
{
    TemplateSpec s;
    return find(kind, &s) ? s.id : QString();
}

CubeDirs TemplateCatalog::resolveCubeDirs(const QString &cubeDir)
{
    CubeDirs d;
    if (cubeDir.isEmpty() || !QFileInfo::exists(cubeDir))
        return d;
    d.halRoot = dirWithFile({QDir(cubeDir).filePath(QStringLiteral("stm32f1xx-hal-driver")),
                             QDir(cubeDir).filePath(QStringLiteral("Drivers/STM32F1xx_HAL_Driver")),
                             cubeDir},
                            QStringLiteral("Inc/stm32f1xx_hal.h"));
    d.deviceRoot = dirWithFile({QDir(cubeDir).filePath(QStringLiteral("cmsis-device-f1")),
                                QDir(cubeDir).filePath(QStringLiteral("Drivers/CMSIS/Device/ST/STM32F1xx")),
                                cubeDir},
                               QStringLiteral("Include/stm32f1xx.h"));
    return d;
}

QStringList TemplateCatalog::missingAssets(const TemplateSpec &spec,
                                           const Domain::DeviceDescriptor &dev,
                                           const QStringList &packEntries,
                                           const QString &cubeDir)
{
    QStringList missing;
    if (!spec.implemented)
        missing << spec.implementedNote;

    // 设备头按 pdsc 的 compile@header 找：写全路径就按全路径比，只写文件名
    // 就在 Device/Include 下按 basename 比（与生成器的定位同口径）。
    // LL/HAL 的设备头来自 Cube，但 startup 向量仍从 pack 设备头抽（§6.4.1），
    // 所以四套模板都过这道检查。
    const QString headerName = QFileInfo(dev.compileHeader).fileName();
    bool headerInPack = false;
    for (const QString &entry : packEntries) {
        if (entry.compare(dev.compileHeader, Qt::CaseInsensitive) == 0
            || (entry.startsWith(QLatin1String("Device/Include/"), Qt::CaseInsensitive)
                && QFileInfo(entry).fileName().compare(headerName, Qt::CaseInsensitive) == 0)) {
            headerInPack = true;
            break;
        }
    }
    if (!headerInPack)
        missing << (dev.compileHeader.isEmpty()
                        ? QStringLiteral("pdsc 未给出设备头（header 字段为空）。所选 pack %1 %2 "
                                         "可能是纯 Flash 算法包（不带头文件），请改用带设备头的版本")
                              .arg(dev.packName, dev.packVersion)
                        : QStringLiteral("pack 内找不到设备头：%1").arg(dev.compileHeader));

    if (spec.kind == TemplateKind::Spl) {
        // SPL 资产就在 pack 里：requiredAssets 写的是 pack 内精确路径，逐条比对
        for (const QString &asset : spec.requiredAssets) {
            bool found = false;
            for (const QString &entry : packEntries) {
                if (entry.compare(asset, Qt::CaseInsensitive) == 0) {
                    found = true;
                    break;
                }
            }
            if (!found)
                missing << QStringLiteral("pack 内找不到 %1（所选 pack %2 %3 可能不含标准外设库）")
                               .arg(asset, dev.packName, dev.packVersion);
        }
    }

    if (spec.kind == TemplateKind::Ll || spec.kind == TemplateKind::Hal) {
        // LL/HAL 资产来自 Cube 目录（不在 pack 里），按真实文件校验
        const CubeDirs cube = resolveCubeDirs(cubeDir);
        if (cube.halRoot.isEmpty())
            missing << QStringLiteral("找不到 Cube HAL 驱动目录：需要 <Cube 目录>/stm32f1xx-hal-driver"
                                      "（拆分仓库）或 <Cube 目录>/Drivers/STM32F1xx_HAL_Driver（整包），"
                                      "当前 Cube 目录：%1")
                           .arg(cubeDir.isEmpty() ? QStringLiteral("（未配置）") : cubeDir);
        if (cube.deviceRoot.isEmpty())
            missing << QStringLiteral("找不到 Cube F1 器件头目录：需要 <Cube 目录>/cmsis-device-f1"
                                      "（拆分仓库）或 <Cube 目录>/Drivers/CMSIS/Device/ST/STM32F1xx（整包）");
        if (cube.halRoot.isEmpty() || cube.deviceRoot.isEmpty())
            return missing;

        for (const QString &asset : spec.requiredAssets) {
            // 资产路径带 "stm32f1xx-hal-driver/" / "cmsis-device-f1/" 前缀，映射到解析出的根
            QString rel = asset;
            QString root = cube.halRoot;
            if (rel.startsWith(QLatin1String("cmsis-device-f1/"))) {
                root = cube.deviceRoot;
                rel.remove(0, int(QStringLiteral("cmsis-device-f1/").size()));
            } else if (rel.startsWith(QLatin1String("stm32f1xx-hal-driver/"))) {
                rel.remove(0, int(QStringLiteral("stm32f1xx-hal-driver/").size()));
            } else if (rel.startsWith(QLatin1String("Drivers/"))) {
                rel.remove(0, int(QStringLiteral("Drivers/").size()));
                if (rel.startsWith(QLatin1String("CMSIS/"))) {
                    root = cube.deviceRoot;
                    rel.remove(0, int(QStringLiteral("CMSIS/Device/ST/STM32F1xx/").size()));
                }
            }
            if (!QFileInfo(QDir(root).filePath(rel)).isFile())
                missing << QStringLiteral("Cube 资产缺失：%1（%2）").arg(rel, root);
        }
    }
    return missing;
}

QString TemplateCatalog::deviceSupportError(const TemplateSpec &spec,
                                            const Domain::DeviceDescriptor &dev)
{
    // M58：系列门槛交给内核档案判定，这里不做任何型号分支。
    // 无匹配档案 → 不属于任何已实现系列；有档案但 error 非空 → 系列相符却不可生成（如超频）。
    // 四套模板共用档案（system_clock/syscalls 都是档案出的），门槛对全体生效。
    const Domain::ICoreProfile *profile = Domain::CoreProfileCatalog::forDevice(dev);
    if (!profile) {
        return QStringLiteral("%1 模板需要匹配的内核档案；器件 %2 没有可用档案"
                              "（已注册：%3），生成也不会可运行。")
            .arg(spec.displayName, dev.name, Domain::CoreProfileCatalog::ids().join(QStringLiteral(", ")));
    }
    if (spec.kind == TemplateKind::Ll || spec.kind == TemplateKind::Hal) {
        // Cube 器件头按密度 define 分派，器件名推不出 define 就没法编
        if (cubeDeviceDefine(dev).isEmpty())
            return QStringLiteral("器件 %1 推不出 Cube 器件 define（STM32F1xxxE 形态），"
                                  "LL/HAL 模板无法为它选器件头。").arg(dev.name);
    }
    return profile->evaluate(dev).error;
}

} // namespace McuPack::App
