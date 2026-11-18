// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.3 分区布局页（可选）：多 boot / 多 app / 多参数区，含双 App OTA 预设。
// 默认单镜像（空布局）= 既有行为；用户真的要分区时才往 GenerationRequest 填。
// 规则只此一份，在 Domain::PartitionLayoutValidator —— 本页只收集与反馈，
// 生成器写盘前还会用同一套校验再挡一道。不进 SettingsStore：分区是"这个工程"
// 的决定，不是"这台机器"的偏好。

#pragma once

#include "partitions.h"

#include <QStringList>
#include <QVector>
#include <QWizardPage>

class QComboBox;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

namespace McuPack::Ui {

class PartitionBar;

class PartitionPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit PartitionPage(QWidget *parent = nullptr);

    // P2 选中器件后调用：预设与地址校验都要拿代码区（IROM1/startup）
    void setDevice(const Domain::DeviceDescriptor *device);

    // 表格现状 → 布局。空布局 = 单镜像；名字/类型/起始/大小逐行还原。
    Domain::PartitionLayout partitionLayout() const;

    // v2.48 M64-④⑤：RAM 覆写（KB，0 = 取 pack 默认；只允许缩小）与第二 RAM 块（IRAM2/CCM）。
    // 覆写值非法时 ramValid() 为 false（isComplete 拦下）；超过器件容量由生成器忽略并记 warning。
    quint32 ramSizeOverride() const;
    bool useRam2() const;
    bool ramValid() const;

    bool isComplete() const override;

private:
    enum Preset { PresetSingle = 0, PresetBootAppParam = 1, PresetOta = 2 };

    void addRowAt(int row, const QString &name, Domain::PartitionKind kind, quint32 start,
                  quint32 sizeKb);
    void addRow(const QString &name, Domain::PartitionKind kind, quint32 start, quint32 sizeKb);
    void moveRow(int from, int to);
    void removeSelectedRows();
    void applyPreset(int preset);
    void setActiveImage(const QString &name);
    // 逐行还原成布局；起始地址不是合法十六进制时给出可读错误
    bool collectLayout(Domain::PartitionLayout *out, QString *error) const;
    void refreshActiveCombo();
    void refreshState();

public:
    // M68-①：拖动条交互的回写入口（PartitionBar::edgeMoved 的落点，公开给测试）。
    // 表格是单一数据来源——条上的编辑只回写表格单元格，重绘快照每次都从表格
    // 现状取；合法性仍由 PartitionLayoutValidator 把关。
    void applyEdgeMove(int row, bool startEdge, quint32 addr);
    // M70-⑤-b：编辑一处后全表联动重排（行序 = 地址序，逐行紧贴）
    void relayoutFrom(int changedRow);
    // v2.66：按类型添加分区（自动落位、BOOT≤2/App≤2 上限）。「添加分区」按钮
    // 弹类型菜单后走到这里；公开给测试直调（QMenu::exec 无法脱机自动化）。
    // false = 被拒绝（超上限/剩余空间不足），原因写进状态行。
    bool addPartition(Domain::PartitionKind kind);

public:
    // v2.61 ⑦「调整分区」对话框：清表后逐行还原已有布局（含启动镜像）——
    // 向导页本来只从空表/预设出发，对话框要的是"从工程现状出发"。
    // RAM 覆写与第二 RAM 块同源于工程存档（v2.48 M64-④⑤），随行还原——
    // 也是 noGodClasses 的接口面收敛：页面公有方法恒 ≤12。
    void loadLayout(const Domain::PartitionLayout &layout, quint32 ramSizeOverrideBytes = 0,
                    bool useRam2 = false);
    // 结构锁死：隐藏删除/预设按钮、禁用启动镜像下拉与名字/类型列——几何编辑
    // （容量/拖动/行重排）与「添加分区」（三类型，BOOT≤2/App≤2 上限）仍开放。
    void setStructureLocked(bool locked);
    // v2.66 L4：添加分区被拒时用模态弹窗代替状态行小字。默认关（向导页的
    // 状态行就在页脚，够醒目）；对话框宿主（升级/调整）里状态行远离视线，
    // 且连续操作时提示互相覆盖，用户感知 =「点了没反应」。
    void setAddRejectPopup(bool on);
    // v2.61 ⑦：按工程存档预填 RAM 覆写与第二 RAM 块（调整分区对话框只读展示，
    // ld 重建参数以 mcu_project.json 存档为准，与页面值无关）。

private:
    void updateBar();

    // 运行时反查 cellWidget 所在行——valueChanged 等连接不再捕获构造时的行号
    // （moveRow/删行/重建会让行号偏移，旧捕获 = relayoutFrom 指错行 = 满布局
    // 时钳错行、「改了弹回」；L4 实测）。找不到返回 -1（relayoutFrom 只重排）。
    int rowOfWidget(const QWidget *w) const;
    // 点单元格控件（容量框/类型下拉）不会更新 currentRow——FocusIn 时选中
    // 所在行，上移/下移与视觉反馈都以选中行为准
    bool eventFilter(QObject *obj, QEvent *ev) override;

    PartitionBar *m_bar = nullptr;
    QTableWidget *m_table = nullptr;
    QComboBox *m_active = nullptr;
    QLineEdit *m_ramKb = nullptr;        // M64-④：空 = 默认（pack）；十进制 KB
    QCheckBox *m_ram2Enabled = nullptr;  // M64-⑤
    QPushButton *m_add = nullptr;
    QPushButton *m_remove = nullptr;
    QPushButton *m_moveUp = nullptr;
    QPushButton *m_moveDown = nullptr;
    QVector<QPushButton *> m_presets;
    QLabel *m_state = nullptr;

    Domain::DeviceDescriptor m_device;
    bool m_hasDevice = false;
    bool m_layoutOk = true;
    bool m_structureLocked = false;
    bool m_addRejectPopup = false;
    // D63：loadLayout 载入的存档含非整 KB 分区（512 粒度遗留）时记录分区名，
    // refreshState 在状态行明示「保存将缩界」——页面数据模型是 KB 粒度，
    // 不再静默截断
    QStringList m_nonKbPartitions;
};

} // namespace McuPack::Ui
