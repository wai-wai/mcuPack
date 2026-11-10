// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.2 / §6.13.5 / D22：全局设置的**唯一入口**。
//
// 纪律：
//   * 除本模块外，任何模块不许直接摸 QSettings（页面不拼键名，生成器不认识设置）。
//   * 键前缀统一 `McuPack/`，键名集中在 keyOf()，改键只改这一处。
//   * 构造时注入 QSettings：IDE 里传 Core::ICore::settings()，单测里传临时 INI，
//     所以本模块不依赖 Qt Creator，能脱机测（§5.4 第 3 条）。
//   * 这里只做“存取 + 默认值推导”，不做校验（校验在 app/EnvironmentCheck）。

#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariant>

class QSettings;

namespace McuPack::App {

// 最小设置后端接口。存在的理由：Qt Creator 的 Utils::QtcSettings 是 **私有继承** QSettings，
// 传不进 `QSettings*` 形参（实测 C2243）。用一个只有 5 个函数的接口把 IDE 与存储解耦：
//   * 单测/CLI 用 QSettingsBackend（临时 INI，完全脱机）
//   * 插件里用 QtcSettingsBackend（写进 IDE 自己的配置文件）
class ISettingsBackend
{
public:
    virtual ~ISettingsBackend() = default;

    virtual QVariant value(const QString &key, const QVariant &fallback = {}) const = 0;
    virtual void setValue(const QString &key, const QVariant &value) = 0;
    virtual bool contains(const QString &key) const = 0;
    virtual QStringList allKeys() const = 0;
    virtual void sync() = 0;
};

class QSettingsBackend final : public ISettingsBackend
{
public:
    explicit QSettingsBackend(QSettings *settings) : m_settings(settings) {}

    QVariant value(const QString &key, const QVariant &fallback) const override;
    void setValue(const QString &key, const QVariant &value) override;
    bool contains(const QString &key) const override;
    QStringList allKeys() const override;
    void sync() override;

private:
    QSettings *m_settings;
};

class SettingsStore : public QObject
{
    Q_OBJECT

public:
    explicit SettingsStore(ISettingsBackend *backend, QObject *parent = nullptr);
    // 便利构造：单测/CLI 直接给 QSettings
    explicit SettingsStore(QSettings *settings, QObject *parent = nullptr);
    ~SettingsStore() override;

    ISettingsBackend *backend() const { return m_backend; }
    bool isValid() const { return m_backend != nullptr; }

    // 键前缀：`McuPack/` + suffix
    static QString keyOf(const char *suffix);

    // ---------------------------------------------------------------- 子页 1 环境与路径
    QStringList packRoots() const;          // 空 → 由 toolsRoot 推导（<root>/packs、<root>）
    void setPackRoots(const QStringList &roots);
    // v2.32：设置页要显示"用户显式填的"，不是"推导出来的"。
    // 混用两者是踩过的真坑：页面 load 显示推导值 → 用户什么都没改 → 点 OK
    // 就把推导值固化成显式值，脏检查还会一直报"有未保存改动"。
    QStringList packRootsRaw() const;

    bool packAutoScan() const;              // 默认 true
    void setPackAutoScan(bool on);

    QString gccDir() const;                 // 空 → 由 toolsRoot 推导（sdk/gcc-<prefer> 优先）
    void setGccDir(const QString &dir);
    QString gccDirRaw() const;

    QString gccPrefer() const;              // 默认 "12.3"（D27：只当目录名用，不做版本比较）
    void setGccPrefer(const QString &value);

    QString cmsisIncludeDir() const;        // 空 → <toolsRoot>/sdk/cmsis/Include
    void setCmsisIncludeDir(const QString &dir);
    QString cmsisIncludeDirRaw() const;

    QString pyocdDir() const;
    void setPyocdDir(const QString &dir);
    QString jlinkDir() const;
    void setJlinkDir(const QString &dir);
    QString openocdDir() const;
    void setOpenocdDir(const QString &dir);
    QString aria2Path() const;
    void setAria2Path(const QString &path);

    // ---------------------------------------------------------------- 子页 2 生成默认
    QString defaultTemplate() const;        // 默认 "reg"
    void setDefaultTemplate(const QString &id);

    quint32 hseHz() const;                  // D24：默认 8 MHz
    void setHseHz(quint32 hz);
    quint32 stackSize() const;              // 默认 0x400
    void setStackSize(quint32 bytes);
    quint32 heapSize() const;               // 默认 0xC00
    void setHeapSize(quint32 bytes);

    QString optLevelDebug() const;          // 默认 "-O0"
    void setOptLevelDebug(const QString &flags);
    QString optLevelRelease() const;        // 默认 "-Os"
    void setOptLevelRelease(const QString &flags);

    QString cStd() const;                   // 默认 "gnu11"（D26）
    void setCStd(const QString &std);

    QString printfUart() const;             // 默认 "USART1"（syscalls.c 的 _write 去哪）
    void setPrintfUart(const QString &uart);

    QString ledPin() const;                 // 默认 "A5"；"-" 表示不生成点灯代码
    void setLedPin(const QString &portPin);

    bool autoBuildAfterGenerate() const;    // 默认 true
    void setAutoBuildAfterGenerate(bool on);
    bool forceOverwrite() const;            // 默认 false
    void setForceOverwrite(bool on);

    // ---------------------------------------------------------------- 子页 3 调试与烧录
    QString debugBackend() const;           // 默认 "pyocd"（D12）
    void setDebugBackend(const QString &backend);
    QString probePreference() const;        // 默认 "jlink-first"（D30）
    void setProbePreference(const QString &value);
    int portBase() const;                   // 默认 3333（§6.6.4）
    void setPortBase(int port);
    bool freezeWatchdog() const;            // 默认 true（D31）
    void setFreezeWatchdog(bool on);
    bool flashVerify() const;               // 默认 true
    void setFlashVerify(bool on);
    int debugTimeoutSec() const;            // 默认 30
    void setDebugTimeoutSec(int sec);

    // ---------------------------------------------------------------- 子页 4 网络与下载
    bool offlineMode() const;               // 默认 false
    void setOfflineMode(bool on);
    QString proxyMode() const;              // system / none / manual，默认 system
    void setProxyMode(const QString &mode);
    QString mirror() const;                 // auto / official / github-mirror / manual，默认 auto
    void setMirror(const QString &value);
    int concurrent() const;                 // 默认 4
    void setConcurrent(int n);
    int keepPacksDays() const;              // 默认 30
    void setKeepPacksDays(int days);

    // ---------------------------------------------------------------- 子页 5 诊断与日志
    QString logLevel() const;               // 默认 "info"
    void setLogLevel(const QString &level);
    int logKeepDays() const;                // 默认 7
    void setLogKeepDays(int days);
    QString lastDiagCheck() const;          // 上次自检结论（缓存文本）
    void setLastDiagCheck(const QString &text);

    // ---------------------------------------------------------------- 默认值的来源
    // 路径类默认值需要一个参照物，否则 "空 = tools/packs" 无从推导。
    // 顺序：设置项 → 环境变量 MCUPACK_TOOLS_ROOT → 自动探测（见 guessToolsRoot）
    QString toolsRoot() const;
    QString toolsRootRaw() const;   // 只读显式值，不猜、不读环境变量
    void setToolsRoot(const QString &root);

    // 探测工具根：要求目录下有 sdk/gcc-*/bin/arm-none-eabi-gcc.exe。
    // 只在少数固定相对位置找（各盘的 mcuPlugin/tools、work/mcuPlugin/tools、tools、
    // ~/mcuPlugin/tools 等），不写死盘符（D27）。
    static QString guessToolsRoot();

    // 供页面判断“用户是否改过”：读一次全部键，比较用
    QByteArray snapshot() const;

    void sync();

signals:
    // 任一键被写入且值确实变化后触发（向导页据此刷新默认值）
    void changed();

private:
    QString str(const char *suffix, const QString &fallback = QString()) const;
    bool flag(const char *suffix, bool fallback) const;
    int number(const char *suffix, int fallback) const;
    void put(const char *suffix, const QVariant &value);
    QString deriveUnderToolsRoot(const QString &relative) const;

    ISettingsBackend *m_backend = nullptr;
    QSettingsBackend *m_ownedBackend = nullptr;   // 由 QSettings 便利构造创建时才有
};

} // namespace McuPack::App
