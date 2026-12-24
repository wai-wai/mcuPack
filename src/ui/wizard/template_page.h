// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.3 P3：模板、HSE、栈/堆、printf 串口、LED 引脚。
// 未实现的模板一律置灰并写出原因（不产出半成品）。

#pragma once

#include "template_catalog.h"

#include "freertos_component.h"
#include "lvgl_component.h"

#include <QWizardPage>

class QCheckBox;
class QComboBox;
class QGridLayout;
class QGroupBox;
class QLabel;
class QPushButton;
class QRadioButton;
class QSpinBox;

namespace McuPack::App {
class SettingsStore;
struct BoardPreset;   // v2.127（M4-3）板级预设，完整定义在 board_presets.h
}

namespace McuPack::Ui {

using App::TemplateKind;

// P3 页组件选择：FreeRTOS + LVGL 两组启停与规格。一个 getter 返回，避免
// TemplatePage 公有方法超过 12 个护栏（noGodClasses）。
struct FreertosSelection
{
    bool enabled = false;
    Domain::FreeRtosComponentSpec spec;
};

struct LvglSelection
{
    bool enabled = false;
    Domain::LvglComponentSpec spec;
};

struct ComponentSelection
{
    FreertosSelection freertos;
    LvglSelection lvgl;
};

class TemplatePage : public QWizardPage
{
    Q_OBJECT

public:
    explicit TemplatePage(App::SettingsStore &settings, QWidget *parent = nullptr);

    // P2 选中器件后调用：用于 RAM 校验与提示
    void setDevice(const Domain::DeviceDescriptor *device);

    TemplateKind kind() const;
    quint32 hseHz() const;
    quint32 stackSize() const;
    quint32 heapSize() const;
    QString printfUart() const;      // "-" = 关闭
    QString ledPort() const;         // "-" = 不点灯
    int ledPin() const;
    bool ledActiveLow() const;

    // v2.46-B 外设导入：勾选且当前模板有的 key 列表（外设目录的 key）
    QStringList selectedPeripherals() const;

    // 组件选择（FreeRTOS + LVGL）：一个 getter 聚合，守 12 公有方法护栏。
    ComponentSelection componentSelection() const;

    bool isComplete() const override;

private:
    void refreshState();
    // v2.47：外设勾选区按器件家族重建（家族没变的重入直接返回）
    void rebuildPeripheralChecks(const QString &familyKey);
    // v2.127（M4-3）：板级预设下拉按器件家族重建；选中即填充既有控件（填表器）
    void rebuildBoardPresets(const QString &familyKey);
    void applyBoardPreset(const App::BoardPreset &preset);

    QComboBox *m_boardPreset = nullptr;
    QString m_boardFamily;               // 预设下拉当前家族（重入去重）

    QComboBox *m_hse = nullptr;
    QSpinBox *m_hseCustom = nullptr;
    QSpinBox *m_stackKb = nullptr;
    QSpinBox *m_heapKb = nullptr;
    QComboBox *m_uart = nullptr;
    QComboBox *m_ledPort = nullptr;
    QSpinBox *m_ledPin = nullptr;
    QCheckBox *m_ledLow = nullptr;
    QLabel *m_state = nullptr;

    QGroupBox *m_periphBox = nullptr;    // 仅 SPL/LL/HAL 显示（REG 直写无库可导）
    QGridLayout *m_periphGrid = nullptr;

    // FreeRTOS 集成（阶段三）：五个控件都带 objectName，offscreen 测试按名找（防 F1/F2 断链）
    QGroupBox *m_freertosBox = nullptr;
    QCheckBox *m_freertosStartScheduler = nullptr;
    QComboBox *m_freertosCore = nullptr;
    QComboBox *m_freertosHeap = nullptr;
    QSpinBox *m_freertosClock = nullptr;   // MHz
    QSpinBox *m_freertosHeapKb = nullptr;  // KB

    // LVGL 全链路：四个控件都带 objectName，offscreen 测试按名找（防 F1/F2 断链）
    QGroupBox *m_lvglBox = nullptr;
    QComboBox *m_lvglVersion = nullptr;
    QSpinBox *m_lvglHorRes = nullptr;
    QSpinBox *m_lvglVerRes = nullptr;
    QSpinBox *m_lvglColorDepth = nullptr;
    QCheckBox *m_lvglTheme = nullptr;
    // v2.186：全选/反选（只作用当前模板可见的勾选框）
    QPushButton *m_selectAllPeriph = nullptr;
    QPushButton *m_invertPeriph = nullptr;
    QVector<QCheckBox *> m_periphChecks; // property("key") = 外设目录 key
    QString m_periphFamily; // v2.47：勾选区当前家族；初值必须空，否则构造函数 rebuildPeripheralChecks("f1") 会提前返回

    QVector<QRadioButton *> m_kindButtons;
    TemplateKind m_kind = TemplateKind::Reg;
    quint32 m_ramBytes = 0;          // 0 = 未知（跳过 RAM 校验）
    quint32 m_defaultHse = 8000000;
    quint32 m_defaultStack = 0x400;
    quint32 m_defaultHeap = 0xC00;
};

} // namespace McuPack::Ui
