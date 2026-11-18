#pragma once

#include <QString>

namespace McuPack::Domain {

// 界面语言解析（i18n）：
//   setting = "en"    → 英文（加载 mcupack_en.qm）
//   setting = "zh_CN" → 中文（源语言，不加载 .qm）
//   setting = "system"→ 按 QLocale 系统名判断：zh* → 中文，其余 → 英文
// 返回值即「生效语言」："zh_CN" 或 "en"。systemLocaleName 形如 "zh_CN"/"en_US"，
// 直接传 QLocale::system().name()；单测用假值注入，不依赖运行环境。
inline QString resolveUiLanguage(const QString &setting, const QString &systemLocaleName)
{
    if (setting == QStringLiteral("en"))
        return QStringLiteral("en");
    if (setting == QStringLiteral("zh_CN"))
        return QStringLiteral("zh_CN");
    // system：中文环境免翻译，其他语言先给英文（后续加语言改这里 + .ts）
    return systemLocaleName.startsWith(QStringLiteral("zh"), Qt::CaseInsensitive)
               ? QStringLiteral("zh_CN")
               : QStringLiteral("en");
}

} // namespace McuPack::Domain
