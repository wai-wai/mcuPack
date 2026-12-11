// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.185：P4 的「在线下载 GCC」对话框。目标用户是不知道去哪下、不会选版本的人：
//   * 版本下拉：只列已真机验证的 xpack-arm-none-eabi-gcc（12.3.1 推荐 / 10.3.1）；
//   * 镜像下拉：官方 GitHub 直连 + 内置加速前缀（ghproxy.net / gh-proxy.com /
//     github.moeyy.xyz）——GitHub 直连在国内经常拉不动，加速前缀可一键切换，
//     也支持自定义 URL；两种都走 PackDownloader 的降级链（前缀源失败自动退官方）；
//   * 「复制链接」：给想用浏览器/迅雷的用户，下载后手工解压再「浏览…」选目录；
//   * 下载完成用系统自带 tar.exe（Win10 1803+）解 tar.gz，自动探测
//     xpack-arm-none-eabi-gcc-*/bin/arm-none-eabi-gcc.exe 并回填 P4 的 gcc 目录。
// 复用 Infra::PackDownloader（https-only、代理、降级链、进度、取消全继承）。

#pragma once

#include <QDialog>
#include <QProcess>   // 槽签名用 QProcess::ExitStatus（嵌套类型不能前向声明）
#include <QString>
#include <QTemporaryDir>

class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QTimer;

namespace McuPack::Infra {
class PackDownloader;
class Aria2Downloader;
}

namespace McuPack::App {
class SettingsStore;
}

namespace McuPack::Ui {

class GccDownloadDialog : public QDialog
{
    Q_OBJECT

public:
    explicit GccDownloadDialog(App::SettingsStore &settings, QWidget *parent = nullptr);
    ~GccDownloadDialog() override;

    QString gccDir() const { return m_gccDir; }

signals:
    void gccDirChosen(const QString &dir);

private:
    // ---- 组装 ----
    QUrl officialUrl() const;               // 版本 → xpack release URL
    QString archiveName() const;            // 版本 → tar.gz 文件名
    void rebuildUrl();                      // 版本+镜像 → URL 行（自定义镜像不动用户输入）

    // ---- 流程 ----
    void startDownload();
    void cancelDownload();                  // v2.186：下载/解压中可取消，不再只能干等
    void onDownloadProgress(qint64 received, qint64 total);
    void onDownloadFinished(const QString &destPath, const QString &error);
    void startExtract();
    void onExtractFinished(int exitCode, QProcess::ExitStatus status);
    QString detectGccRoot() const;          // destDir 下找 xpack-*/bin/arm-none-eabi-gcc.exe
    void finishSuccess(const QString &dir);
    void setStatusFail(const QString &text);
    void setBusy(bool busy);

    App::SettingsStore &m_settings;
    QComboBox *m_version = nullptr;
    QComboBox *m_mirror = nullptr;
    QLineEdit *m_url = nullptr;
    QLineEdit *m_destDir = nullptr;
    QPushButton *m_download = nullptr;
    QPushButton *m_cancel = nullptr;        // v2.186
    QPushButton *m_copyLink = nullptr;
    QProgressBar *m_bar = nullptr;
    QLabel *m_status = nullptr;
    QTimer *m_stallTimer = nullptr;         // v2.186：20s 无进度 → 提示换源
    Infra::PackDownloader *m_downloader = nullptr;   // Qt 原生引擎（aria2 失败也落这里）
    Infra::Aria2Downloader *m_aria2 = nullptr;       // v2.185：≥50MB 且 aria2c 在位时优先
    QProcess *m_tar = nullptr;
    QTemporaryDir *m_tmp = nullptr;
    QString m_archive;      // 当前下载的 tar.gz 落盘路径
    QString m_gccDir;       // 成功后探测到的 gcc 根目录
};

} // namespace McuPack::Ui
