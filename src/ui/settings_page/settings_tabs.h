// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 设置页的五个子页，一个子页一个类（v2.32 从 McuPackSettingsWidget 拆出）。
//
// 为什么拆：原来是一个类同时管 35 个控件、5 组互不相干的字段，`pushToStore()`
// 一口气写 30 行。改任意一个键名都得确认另外 4 组没被带歪；想知道"这个 tab
// 到底读写哪些字段"，只能把 460 行从头读到尾。
//
// 拆的判据不是行数，而是**配对**：每个 tab 的 build / load / save 三件事放在
// 一起，读一遍就能确认"界面上的 A 对应设置里的 B"。跨 tab 的耦合只剩一处 ——
// 诊断要拿到"全店的待生效值"，那是主 widget 的事。

#pragma once

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTextEdit;

namespace McuPack::App {
class SettingsStore;
}

namespace McuPack::Internal {

// 一个子页 = 一组控件 + 它们在 SettingsStore 里的那一份字段。
// widget() 惰性建、只建一次：测试里也能只拿某一个 tab 用。
class SettingsTab
{
public:
    virtual ~SettingsTab() = default;

    QWidget *widget(QWidget *parent = nullptr);

    virtual void load(App::SettingsStore &store) = 0;
    virtual void save(App::SettingsStore &store) const = 0;

protected:
    virtual QWidget *createWidget(QWidget *parent) = 0;

private:
    QWidget *m_widget = nullptr;
};

// 子页 1：环境与路径。也是唯一带"运行诊断"的子页 —— 诊断要问的是路径对不对。
class PathsTab final : public SettingsTab
{
public:
    QTextEdit *reportView() const { return m_report; }
    QPushButton *diagnoseButton() const { return m_diagnose; }

    // 工具根一变，就把还空着的 gcc / CMSIS 头 / pack 根就地填上（不覆盖用户手填的）
    void refreshDerivedFields();

    void load(App::SettingsStore &store) override;
    void save(App::SettingsStore &store) const override;

protected:
    QWidget *createWidget(QWidget *parent) override;

private:
    QComboBox *m_language = nullptr;   // i18n：界面语言（system/zh_CN/en，重启生效）
    QLineEdit *m_toolsRoot = nullptr;
    QPlainTextEdit *m_packRoots = nullptr;
    QCheckBox *m_autoScan = nullptr;
    QLineEdit *m_gccDir = nullptr;
    QLineEdit *m_gccPrefer = nullptr;
    QLineEdit *m_cmsisDir = nullptr;
    QLineEdit *m_pyocdDir = nullptr;
    QLineEdit *m_jlinkDir = nullptr;
    QLineEdit *m_openocdDir = nullptr;
    QLineEdit *m_aria2 = nullptr;
    QPushButton *m_diagnose = nullptr;
    QTextEdit *m_report = nullptr;
};

// 子页 2：生成默认
class GenerateTab final : public SettingsTab
{
public:
    void load(App::SettingsStore &store) override;
    void save(App::SettingsStore &store) const override;

protected:
    QWidget *createWidget(QWidget *parent) override;

private:
    QComboBox *m_template = nullptr;
    QSpinBox *m_hseMhz = nullptr;
    QSpinBox *m_stackKb = nullptr;
    QSpinBox *m_heapKb = nullptr;
    QLineEdit *m_optDebug = nullptr;
    QLineEdit *m_optRelease = nullptr;
    QComboBox *m_cStd = nullptr;
    QComboBox *m_language = nullptr;   // M49：C / C++
    QComboBox *m_printfUart = nullptr;
    QLineEdit *m_led = nullptr;
    QCheckBox *m_autoBuild = nullptr;
    QCheckBox *m_force = nullptr;
};

// 子页 3：调试与烧录
class DebugTab final : public SettingsTab
{
public:
    void load(App::SettingsStore &store) override;
    void save(App::SettingsStore &store) const override;

protected:
    QWidget *createWidget(QWidget *parent) override;

private:
    QComboBox *m_backend = nullptr;
    QComboBox *m_probePref = nullptr;
    QSpinBox *m_portBase = nullptr;
    QCheckBox *m_freezeWatchdog = nullptr;
    QCheckBox *m_flashVerify = nullptr;
    QComboBox *m_eraseMode = nullptr;
    QSpinBox *m_debugTimeout = nullptr;
    QCheckBox *m_autoResume = nullptr;
};

// 子页 4：网络与下载
class NetworkTab final : public SettingsTab
{
public:
    void load(App::SettingsStore &store) override;
    void save(App::SettingsStore &store) const override;

protected:
    QWidget *createWidget(QWidget *parent) override;

private:
    QCheckBox *m_offline = nullptr;
    QComboBox *m_proxyMode = nullptr;
    QLineEdit *m_proxyHost = nullptr;
    QSpinBox *m_proxyPort = nullptr;
    QLineEdit *m_mirror = nullptr;      // v2.52：加速前缀（GitHub 镜像），空 = 关闭
    QSpinBox *m_concurrent = nullptr;
    QSpinBox *m_keepPacks = nullptr;
};

// 子页 5：诊断与日志。只读 —— 结论来自用例（run_selfcheck），本页不放自己的措辞。
class LogTab final : public SettingsTab
{
public:
    void load(App::SettingsStore &store) override;
    void save(App::SettingsStore &store) const override;

protected:
    QWidget *createWidget(QWidget *parent) override;

private:
    QComboBox *m_logLevel = nullptr;
    QSpinBox *m_logKeepDays = nullptr;
    QLabel *m_lastCheck = nullptr;
};

} // namespace McuPack::Internal
