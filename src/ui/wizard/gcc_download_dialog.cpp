// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcupacktr.h"
#include "theme_palette.h"
#include "wizard/gcc_download_dialog.h"

#include "settings_store.h"
#include "net_download_options.h"
#include "net/aria2_downloader.h"
#include "net/download_engine.h"
#include "net/pack_downloader.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QProcess>
#include <QTimer>
#include <QVBoxLayout>
#include <QUrl>

namespace McuPack::Ui {

namespace {

// 已真机验证的两个 xpack 版本（URL 形态见 xpack-dev-tools release 页；win32-x64
// 指 MinGW 宿主工具链，不含构建器）。镜像前缀是"前缀 + 原串"改写式。
struct GccRelease
{
    const char *label;
    const char *urlTail;   // release download 路径（拼在 GitHub 域后面）
    const char *archive;   // tar.gz 文件名（= urlTail 最后一段）
};
const GccRelease kReleases[] = {
    { "xpack GCC 12.3.1-1.1（推荐，已验证）",
      "v12.3.1-1.1/xpack-arm-none-eabi-gcc-12.3.1-1.1-win32-x64.tar.gz",
      "xpack-arm-none-eabi-gcc-12.3.1-1.1-win32-x64.tar.gz" },
    { "xpack GCC 10.3.1-2.1（旧版，已验证）",
      "v10.3.1-2.1/xpack-arm-none-eabi-gcc-10.3.1-2.1-win32-x64.tar.gz",
      "xpack-arm-none-eabi-gcc-10.3.1-2.1-win32-x64.tar.gz" },
};

struct Mirror
{
    const char *label;
    const char *prefix;   // 空 = 官方直连；"custom" = 用户手输 URL 档
};
// 加速前缀是"前缀 + 原串"改写式。这些公共服务时好时坏（ghproxy.net 在用户
// 目标机实测不可达，2026-12-11），多备几个 + 停滞提示 + 取消按钮兜底。
const Mirror kMirrors[] = {
    { "ghfast.top 加速", "https://ghfast.top/" },
    { "ghproxy.net 加速", "https://ghproxy.net/" },
    { "gh-proxy.com 加速", "https://gh-proxy.com/" },
    { "github.moeyy.xyz 加速", "https://github.moeyy.xyz/" },
    { "GitHub 官方（直连）", "" },
    { "自定义 URL（手输）", "custom" },
};

QString kGithubBase() { return QStringLiteral("https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases/download/"); }

} // namespace

GccDownloadDialog::GccDownloadDialog(App::SettingsStore &settings, QWidget *parent)
    : QDialog(parent)
    , m_settings(settings)
{
    setWindowTitle(tr("在线下载 GCC（arm-none-eabi）"));
    resize(640, 320);

    m_version = new QComboBox(this);
    for (const GccRelease &r : kReleases)
        m_version->addItem(tr(r.label), QLatin1String(r.urlTail));

    m_mirror = new QComboBox(this);
    for (const Mirror &m : kMirrors)
        m_mirror->addItem(tr(m.label), QLatin1String(m.prefix));

    m_url = new QLineEdit(this);
    m_url->setToolTip(tr("可编辑：换镜像自动填入；选自定义后自己粘完整 URL（https）"));

    m_destDir = new QLineEdit(this);
    const QString toolsRoot = m_settings.env().toolsRoot();
    m_destDir->setText(QDir::toNativeSeparators(QDir(toolsRoot).filePath(QStringLiteral("sdk"))));
    m_destDir->setToolTip(tr("解压目标（父目录）；解压后自动探测 xpack-*/bin/arm-none-eabi-gcc.exe"));

    QPushButton *browse = new QPushButton(tr("浏览…"), this);
    m_download = new QPushButton(tr("开始下载"), this);
    m_download->setObjectName(QStringLiteral("gccDownloadStart"));
    m_cancel = new QPushButton(tr("取消"), this);
    m_cancel->setEnabled(false);   // 忙时才可用
    m_copyLink = new QPushButton(tr("复制链接"), this);

    m_bar = new QProgressBar(this);
    m_bar->setRange(0, 100);
    m_bar->setValue(0);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_status->setText(tr("推荐 12.3.1（或 10.3.1，均已真机验证）。下载约 200~300 MB，"
                         "解压后约 1 GB。装完 gcc 目录会自动回填到 P4。"));

    // v2.186：20 秒无进度就明说"该源可能不通"——加速镜像时好时坏，别让用户
    // 对着 0% 猜（目标机实测 ghproxy.net 不可达时的反馈）。
    m_stallTimer = new QTimer(this);
    m_stallTimer->setSingleShot(true);
    m_stallTimer->setInterval(20000);
    connect(m_stallTimer, &QTimer::timeout, this, [this] {
        m_status->setText(tr("⏳ 已 20 秒无进度：当前下载源可能不通（加速镜像时好时坏）。"
                             "点「取消」换一个下载源重试，或「复制链接」用浏览器下载。"));
        m_status->setStyleSheet(statusStyle(statusWarning()));
    });

    QFormLayout *form = new QFormLayout;
    form->addRow(tr("版本："), m_version);
    form->addRow(tr("下载源："), m_mirror);
    form->addRow(tr("URL："), m_url);
    form->addRow(tr("解压到："), m_destDir);
    form->addRow(QString(), m_bar);
    form->addRow(QString(), m_status);

    QHBoxLayout *btnRow = new QHBoxLayout;
    btnRow->addWidget(m_download);
    btnRow->addWidget(m_cancel);
    btnRow->addWidget(m_copyLink);
    btnRow->addStretch(1);
    btnRow->addWidget(browse);
    form->addRow(QString(), btnRow);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->addLayout(form);

    connect(m_version, &QComboBox::currentIndexChanged, this, [this] { rebuildUrl(); });
    connect(m_mirror, &QComboBox::currentIndexChanged, this, [this] { rebuildUrl(); });
    connect(m_copyLink, &QPushButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(m_url->text().trimmed());
        m_status->setText(tr("已复制到剪贴板：用浏览器/下载工具下载后，"
                             "把 tar.gz 解压到上面目录，再回 P4「浏览…」选目录即可。"));
    });
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(
            this, tr("选择解压目标（父目录）"), m_destDir->text().trimmed());
        if (!dir.isEmpty())
            m_destDir->setText(QDir::toNativeSeparators(dir));
    });
    connect(m_download, &QPushButton::clicked, this, &GccDownloadDialog::startDownload);
    connect(m_cancel, &QPushButton::clicked, this, &GccDownloadDialog::cancelDownload);

    rebuildUrl();
}

GccDownloadDialog::~GccDownloadDialog()
{
    if (m_aria2) {
        m_aria2->disconnect(this);
        m_aria2->deleteLater();
        m_aria2 = nullptr;
    }
    if (m_downloader) {
        m_downloader->disconnect(this);
        m_downloader->deleteLater();
        m_downloader = nullptr;
    }
    if (m_tar) {
        m_tar->disconnect(this);
        m_tar->kill();
        m_tar->deleteLater();
        m_tar = nullptr;
    }
    delete m_tmp;   // 临时目录连档案一起清
    m_tmp = nullptr;
}

QUrl GccDownloadDialog::officialUrl() const
{
    return QUrl(kGithubBase() + m_version->currentData().toString());
}

QString GccDownloadDialog::archiveName() const
{
    const QString tail = m_version->currentData().toString();
    return tail.mid(tail.lastIndexOf(QLatin1Char('/')) + 1);
}

void GccDownloadDialog::rebuildUrl()
{
    const QString mirror = m_mirror->currentData().toString();
    if (mirror == QLatin1String("custom"))   // 自定义档：不动用户手输
        return;
    m_url->setText(mirror + officialUrl().toString());
}

void GccDownloadDialog::startDownload()
{
    // v2.185 复用统一入口 chooseDownloadEngine（§6.8.6）：≥50MB 且 aria2c 在位
    // → aria2（250MB 级 tar.gz 明显更快），否则 Qt 原生降级链。镜像前缀：用户
    // 在下拉里指定了就用它（覆盖设置里的全局 mirrorPrefix），官方档用设置值。
    const App::NetworkOptions net = m_settings.network().read();
    const App::EnvironmentOptions env = m_settings.env().read();
    const QString mirror = m_mirror->currentData().toString();
    Infra::DownloadEngineChoice engine;
    if (mirror == QLatin1String("custom")) {
        engine.engine = Infra::DownloadEngine::QtDownloader;
        engine.urls = { QUrl(m_url->text().trimmed()) };
        if (!Infra::PackDownloader::isUrlAllowed(engine.urls.first())) {
            setStatusFail(tr("URL 不合法：只接受 https（官方与镜像都是 https）。"));
            return;
        }
    } else {
        engine = Infra::chooseDownloadEngine(officialUrl(), mirror, 60LL << 20,
                                             env.aria2Path, env.toolsRoot, net.offline);
    }
    if (m_destDir->text().trimmed().isEmpty()) {
        setStatusFail(tr("先选解压目标目录。"));
        return;
    }

    setBusy(true);
    m_status->setText(tr("下载中…（源失败会自动换下一源/官方兜底）"));
    m_status->setStyleSheet(QString());
    m_bar->setRange(0, 100);
    m_bar->setValue(0);
    if (m_stallTimer)
        m_stallTimer->start();

    m_tmp = new QTemporaryDir;
    if (!m_tmp->isValid()) {
        setStatusFail(tr("临时目录创建失败，无法缓存下载档案。"));
        setBusy(false);
        return;
    }
    m_archive = QDir(m_tmp->path()).filePath(archiveName());

    if (engine.engine == Infra::DownloadEngine::Aria2) {
        Infra::Aria2Downloader::Options aopts;
        aopts.aria2Path = engine.aria2Executable;
        aopts.toolsRoot = env.toolsRoot;
        aopts.proxyHost = net.proxyHost;
        aopts.proxyPort = net.proxyPort;
        m_aria2 = new Infra::Aria2Downloader(aopts, this);
        connect(m_aria2, &Infra::Aria2Downloader::progress,
                this, &GccDownloadDialog::onDownloadProgress);
        connect(m_aria2, &Infra::Aria2Downloader::finished,
                this, &GccDownloadDialog::onDownloadFinished);
        m_aria2->download(engine.urls, m_archive);
        return;
    }
    m_downloader = new Infra::PackDownloader(App::packDownloaderOptions(net), this);
    connect(m_downloader, &Infra::PackDownloader::progress,
            this, &GccDownloadDialog::onDownloadProgress);
    connect(m_downloader, &Infra::PackDownloader::finished,
            this, &GccDownloadDialog::onDownloadFinished);
    m_downloader->downloadUrls(engine.urls, m_archive);
}

// v2.186：取消当前动作。下载引擎走 cancel() → finished("已取消") 由
// onDownloadFinished 收尾复位；解压 tar 直接 kill，onExtractFinished 失败分支收尾。
void GccDownloadDialog::cancelDownload()
{
    if (m_stallTimer)
        m_stallTimer->stop();
    if (m_aria2) {
        m_aria2->cancel();
        return;
    }
    if (m_downloader) {
        m_downloader->cancel();
        return;
    }
    if (m_tar) {
        m_tar->kill();
        return;
    }
    setBusy(false);
    m_status->setText(tr("已取消。"));
    m_status->setStyleSheet(statusStyle(statusWarning()));
}

void GccDownloadDialog::onDownloadProgress(qint64 received, qint64 total)
{
    if (m_stallTimer)
        m_stallTimer->start();   // 有字节进账就重计停滞表
    if (total > 0) {
        m_bar->setRange(0, 100);
        m_bar->setValue(int(received * 100 / total));
        m_status->setText(tr("下载中… %1 / %2 MB（%3%）")
                              .arg(received / 1048576)
                              .arg(total / 1048576)
                              .arg(int(received * 100 / total)));
    } else {
        m_bar->setRange(0, 0);   // 服务器没报大小：转圈
        m_status->setText(tr("下载中… 已收 %1 MB（服务器未报总大小）").arg(received / 1048576));
    }
}

void GccDownloadDialog::onDownloadFinished(const QString &destPath, const QString &error)
{
    if (m_stallTimer)
        m_stallTimer->stop();
    if (m_aria2) {
        m_aria2->deleteLater();
        m_aria2 = nullptr;
    }
    if (m_downloader) {
        m_downloader->deleteLater();
        m_downloader = nullptr;
    }
    if (!error.isEmpty()) {
        setBusy(false);
        m_bar->setRange(0, 100);
        if (error.contains(QLatin1String("已取消"))) {
            m_status->setText(tr("已取消。可换一个下载源重试，或「复制链接」用浏览器下，"
                                 "解压到目标目录后回 P4 浏览选择。"));
            m_status->setStyleSheet(statusStyle(statusWarning()));
            return;
        }
        setStatusFail(tr("下载失败：%1（可换下载源或「复制链接」用浏览器下，"
                         "解压到目标目录后回 P4 浏览选择）。").arg(error));
        return;
    }
    Q_UNUSED(destPath);
    startExtract();
}

void GccDownloadDialog::startExtract()
{
    // Windows 10 1803+ 自带 bsdtar（<SystemRoot>\System32\tar.exe），支持 tar.gz；
    // 路径取自 SystemRoot 环境变量（与 pack_archive.cpp 同口径，O2 减硬编码）
    const QString tar = qEnvironmentVariable("SystemRoot", QStringLiteral("C:/Windows"))
                        + QStringLiteral("/System32/tar.exe");
    if (!QFileInfo::exists(tar)) {
        setBusy(false);
        setStatusFail(tr("系统里没有 tar.exe（Win10 1803 起才内置）。"
                         "请「复制链接」后用解压软件手工解压 tar.gz，再回 P4 浏览选择目录。"));
        return;
    }
    const QDir dest(m_destDir->text().trimmed());
    dest.mkpath(QStringLiteral("."));
    m_status->setText(tr("解压中…（约 1 GB，几秒到几十秒）"));
    m_bar->setRange(0, 0);
    if (m_stallTimer)
        m_stallTimer->stop();   // 解压是本地操作，停滞提示不适用
    if (m_tar)
        m_tar->deleteLater();
    m_tar = new QProcess(this);
    connect(m_tar, &QProcess::finished, this, &GccDownloadDialog::onExtractFinished);
    m_tar->start(tar, { QStringLiteral("-xzf"), m_archive, QStringLiteral("-C"), dest.absolutePath() });
}

void GccDownloadDialog::onExtractFinished(int exitCode, QProcess::ExitStatus status)
{
    if (m_tar) {
        m_tar->deleteLater();
        m_tar = nullptr;
    }
    if (status != QProcess::NormalExit || exitCode != 0) {
        setBusy(false);
        setStatusFail(tr("解压失败（tar 退出码 %1）。可手工解压 %2 到目标目录。")
                          .arg(exitCode).arg(QDir::toNativeSeparators(m_archive)));
        return;
    }
    const QString root = detectGccRoot();
    if (root.isEmpty()) {
        setBusy(false);
        setStatusFail(tr("解压完成，但没找到 bin/arm-none-eabi-gcc.exe（目录结构不符）。"
                         "请手工确认 %1 的内容。").arg(QDir::toNativeSeparators(m_destDir->text().trimmed())));
        return;
    }
    finishSuccess(root);
}

QString GccDownloadDialog::detectGccRoot() const
{
    const QDir dest(m_destDir->text().trimmed());
    // xpack 布局：dest/xpack-arm-none-eabi-gcc-<ver>/bin/arm-none-eabi-gcc.exe
    const auto roots = dest.entryInfoList({ QStringLiteral("xpack-arm-none-eabi-gcc-*") }, QDir::Dirs);
    for (const QFileInfo &fi : roots) {
        if (QFileInfo(QDir(fi.absoluteFilePath()).filePath(QStringLiteral("bin/arm-none-eabi-gcc.exe"))).isFile())
            return fi.absoluteFilePath();
    }
    // 兜底：目标目录本身就是 gcc 根（用户解压时剥了顶层目录）
    if (QFileInfo(QDir(dest.absolutePath()).filePath(QStringLiteral("bin/arm-none-eabi-gcc.exe"))).isFile())
        return dest.absolutePath();
    return QString();
}

void GccDownloadDialog::finishSuccess(const QString &dir)
{
    m_gccDir = QDir::toNativeSeparators(dir);
    m_bar->setRange(0, 100);
    m_bar->setValue(100);
    setBusy(false);
    m_status->setText(tr("🟢 完成：%1\n已回填到 P4 的 gcc 目录。").arg(m_gccDir));
    emit gccDirChosen(m_gccDir);
    accept();   // P4 的 gccDirChosen 槽已把目录写回输入框，直接收工
}

void GccDownloadDialog::setStatusFail(const QString &text)
{
    m_status->setText(text);
    m_status->setStyleSheet(statusStyle(statusError()));
}

void GccDownloadDialog::setBusy(bool busy)
{
    m_download->setText(busy ? tr("下载中…") : tr("开始下载"));
    m_download->setEnabled(!busy);
    m_cancel->setEnabled(busy);   // v2.186：忙时可取消
    m_version->setEnabled(!busy);
    m_mirror->setEnabled(!busy);
    m_url->setEnabled(!busy);
    m_destDir->setEnabled(!busy);
    m_copyLink->setEnabled(!busy);
}

} // namespace McuPack::Ui
