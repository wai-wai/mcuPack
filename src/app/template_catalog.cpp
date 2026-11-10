// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "template_catalog.h"

#include <QFileInfo>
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
    s.requiredAssets = {QStringLiteral("StdPeriph_Driver 源与头（pack 内 Device/StdPeriph_Driver）"),
                        QStringLiteral("stm32f10x_conf.h")};
    s.implemented = false;
    s.implementedNote = QStringLiteral("资产已在 pack 里（实测存在），但生成规则与 periph 裁剪未定稿，"
                                       "P1 第二批实现");
    return s;
}

TemplateSpec makeLl()
{
    TemplateSpec s = makeReg();
    s.kind = TemplateKind::Ll;
    s.id = QStringLiteral("ll");
    s.displayName = QStringLiteral("Cube LL");
    s.extraHeaders = {QStringLiteral("stm32f1xx_ll_*.h")};
    s.requiredAssets = {QStringLiteral("STM32CubeF1 的 Drivers/STM32F1xx_HAL_Driver/Inc/*_ll_*.h")};
    s.implemented = false;
    s.implementedNote = QStringLiteral("LL 头只在 CubeF1 里，pack 不含；需先落地 Cube 资产缓存（D23）");
    return s;
}

TemplateSpec makeHal()
{
    TemplateSpec s = makeReg();
    s.kind = TemplateKind::Hal;
    s.id = QStringLiteral("hal");
    s.displayName = QStringLiteral("Cube HAL");
    s.extraHeaders = {QStringLiteral("stm32f1xx_hal_conf.h"), QStringLiteral("stm32f1xx_hal_msp.c")};
    s.requiredAssets = {QStringLiteral("STM32CubeF1 的 HAL 驱动源与头")};
    s.implemented = false;
    s.implementedNote = QStringLiteral("同 LL：依赖 Cube 资产，排 P1 第三批");
    return s;
}

} // namespace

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

QStringList TemplateCatalog::missingAssets(const TemplateSpec &spec,
                                           const Domain::DeviceDescriptor &dev,
                                           const QStringList &packEntries)
{
    QStringList missing;
    if (!spec.implemented)
        missing << spec.implementedNote;

    // 设备头按 pdsc 的 compile@header 找：写全路径就按全路径比，只写文件名
    // 就在 Device/Include 下按 basename 比（与生成器的定位同口径）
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
                        ? QStringLiteral("pdsc 未给出设备头（header 字段为空）")
                        : QStringLiteral("pack 内找不到设备头：%1").arg(dev.compileHeader));

    for (const auto &asset : spec.requiredAssets) {
        if (asset.contains(QLatin1String("StdPeriph")) && dev.packName.isEmpty())
            missing << asset;
    }
    return missing;
}

QString TemplateCatalog::deviceSupportError(const TemplateSpec &spec,
                                            const Domain::DeviceDescriptor &dev)
{
    if (spec.kind != TemplateKind::Reg)
        return {};   // 其余模板实现落地时在此补充各自的系列约束

    const QString header = QFileInfo(dev.compileHeader).fileName();
    const bool f1Header = header.compare(QLatin1String("stm32f10x.h"), Qt::CaseInsensitive) == 0;
    bool f1Define = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("STM32F10X_"), Qt::CaseInsensitive))
            f1Define = true;
    }
    if (!f1Header && !f1Define) {
        return QStringLiteral("REG 模板的寄存器实现目前只面向 STM32F1："
                              "器件 %1（头 %2，define %3）不匹配，生成也不会可运行。")
            .arg(dev.name, header.isEmpty() ? QStringLiteral("(空)") : header,
                 dev.compileDefines.isEmpty() ? QStringLiteral("(空)")
                                              : dev.compileDefines.join(QStringLiteral(", ")));
    }
    if (dev.clockHz != 0 && dev.clockHz > 72000000u) {
        return QStringLiteral("器件时钟 %1 Hz 超过 REG 模板按 F1 上限生成的 72 MHz 时钟树。")
            .arg(dev.clockHz);
    }
    return {};
}

} // namespace McuPack::App
