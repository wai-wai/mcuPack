// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "options_page/options_page_adapter.h"

#include "settings_page/mcupack_settings_widget.h"

#include <utils/filepath.h>
#include <utils/id.h>

#include <QVBoxLayout>

namespace McuPack::Internal {

using App::SettingsStore;

namespace {

// IOptionsPageWidget 实质上就是"带 apply/cancel/isDirty 三个钩子的 QWidget"。
// 界面本体在 McuPackSettingsWidget（纯 QWidget）里，本类只做转发 ——
// IDE 类型止步于这一层，`ui/` 那边永远不知道 IOptionsPageWidget 存在。
class OptionsPageWidgetAdapter final : public Core::IOptionsPageWidget
{
public:
    explicit OptionsPageWidgetAdapter(SettingsStore *store)
        : m_form(new McuPackSettingsWidget(store))
    {
        QVBoxLayout *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(m_form);
        setDirtyChecker([this] { return m_form->isDirtyNow(); });
    }

    void apply() override { m_form->applyToStore(); }
    void cancel() override { m_form->revert(); }
    bool isDirty() const override { return m_form->isDirtyNow(); }

private:
    McuPackSettingsWidget *m_form = nullptr;
};

} // namespace

McuPackOptionsPage::McuPackOptionsPage(SettingsStore *store)
    : Core::IOptionsPage(true)
    , m_store(store)
{
    const Utils::Id category = Utils::Id::fromString(QStringLiteral("McuPack.Environment"));
    Core::IOptionsPage::registerCategory(category, QStringLiteral("MCU Pack"), Utils::FilePath());

    setId(Utils::Id::fromString(QStringLiteral("McuPack.Settings")));
    setDisplayName(QStringLiteral("MCU Pack"));
    setCategory(category);
    setWidgetCreator([this] { return new OptionsPageWidgetAdapter(m_store); });
    setFixedKeywords({QStringLiteral("mcu"), QStringLiteral("pack"), QStringLiteral("cmsis"),
                      QStringLiteral("arm"), QStringLiteral("gcc"), QStringLiteral("pyocd")});
}

McuPackOptionsPage::~McuPackOptionsPage() = default;

} // namespace McuPack::Internal
