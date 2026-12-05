// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ota_update_dialog.h"

#include "debugserver/debug_server_supervisor.h"
#include "executable_locator.h"
#include "error_codes.h"
#include "rt_table.h"

#include <algorithm>

#include "mcu_project_file.h"

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QVBoxLayout>

namespace McuPack::Internal {

using App::OtaPartitionKindApp;
using App::OtaPartitionKindParam;
using Domain::assembleRtRecord;
using Domain::rtSlotSize;

OtaUpdateDialog::OtaUpdateDialog(const QString &initialProjectDir, QWidget *parent)
    : QDialog(parent)
    , m_temp(new QTemporaryDir)
{
    setWindowTitle(tr("OTA：更新备用槽"));
    resize(640, 460);

    auto *tip = new QLabel(tr("把新镜像烧进备用 App 槽，并把运行期表切到它——复位后生效，"
                              "旧槽仍在，异常可回切（回滚 = 槽互换再执行一次）。"),
                           this);
    tip->setWordWrap(true);

    auto *projectRow = new QHBoxLayout;
    m_projectDir = new QLineEdit(this);
    m_projectDir->setPlaceholderText(tr("McuPack 生成的工程目录（含 mcupack/mcu_project.json）"));
    auto *projectBtn = new QPushButton(tr("浏览…"), this);
    projectRow->addWidget(new QLabel(tr("工程目录："), this));
    projectRow->addWidget(m_projectDir, 1);
    projectRow->addWidget(projectBtn);

    auto *imageRow = new QHBoxLayout;
    m_imagePath = new QLineEdit(this);
    m_imagePath->setPlaceholderText(tr("新固件 .bin（按槽基址落位，不含地址信息）"));
    auto *imageBtn = new QPushButton(tr("浏览…"), this);
    imageRow->addWidget(new QLabel(tr("镜像文件："), this));
    imageRow->addWidget(m_imagePath, 1);
    imageRow->addWidget(imageBtn);

    m_summary = new QLabel(tr("先点「检测槽」——读取参数区运行期表，确定活动/备用槽。"), this);
    m_summary->setWordWrap(true);

    m_detectBtn = new QPushButton(tr("检测槽"), this);
    m_updateBtn = new QPushButton(tr("开始更新"), this);
    m_updateBtn->setEnabled(false);
    auto *closeBtn = new QPushButton(tr("关闭"), this);

    m_log = new QPlainTextEdit(this);
    m_log->setReadOnly(true);

    auto *btnRow = new QHBoxLayout;
    btnRow->addWidget(m_detectBtn);
    btnRow->addWidget(m_updateBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(closeBtn);

    auto *root = new QVBoxLayout(this);
    root->addWidget(tip);
    root->addLayout(projectRow);
    root->addLayout(imageRow);
    root->addWidget(m_summary);
    root->addLayout(btnRow);
    root->addWidget(m_log, 1);

    connect(projectBtn, &QPushButton::clicked, this, &OtaUpdateDialog::browseProjectDir);
    connect(imageBtn, &QPushButton::clicked, this, &OtaUpdateDialog::browseImage);
    connect(m_detectBtn, &QPushButton::clicked, this, &OtaUpdateDialog::startDetect);
    connect(m_updateBtn, &QPushButton::clicked, this, &OtaUpdateDialog::startUpdate);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(&m_proc, &QProcess::finished, this, &OtaUpdateDialog::onProcessFinished);
    // D7：QProcess::FailedToStart 不发 finished——runDebugTool 已把两个按钮禁用，
    // 只等 finished 归位，启动失败会让 UI 永久卡死。Crashed 会随后发
    // finished（failed=true），交给 onProcessFinished 走正常失败路径，这里不重复处理。
    connect(&m_proc, &QProcess::errorOccurred, this, &OtaUpdateDialog::onProcessError);

    m_projectDir->setText(initialProjectDir);
}

OtaUpdateDialog::~OtaUpdateDialog()
{
    if (m_proc.state() != QProcess::NotRunning) {
        m_proc.kill();
        // 只 kill 不等：后台进程还握着 m_temp 里的 rt_table/rt_record 输出文件，
        // 紧接着删临时目录是句柄/目录竞态。有限等待，超时交给 QProcess 析构兜底。
        m_proc.waitForFinished(2000);
    }
    delete m_temp;
}

void OtaUpdateDialog::browseProjectDir()
{
    const QString dir = QFileDialog::getExistingDirectory(this, tr("选择工程目录"),
                                                          m_projectDir->text());
    if (!dir.isEmpty())
        m_projectDir->setText(dir);
}

void OtaUpdateDialog::browseImage()
{
    const QString file = QFileDialog::getOpenFileName(this, tr("选择固件镜像"),
                                                      m_imagePath->text(),
                                                      tr("二进制镜像 (*.bin);;所有文件 (*)"));
    if (!file.isEmpty())
        m_imagePath->setText(file);
}

void OtaUpdateDialog::log(const QString &line)
{
    m_log->appendPlainText(line);
}

bool OtaUpdateDialog::collectInputs(QString *error)
{
    const auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return false;
    };

    const QString dir = m_projectDir->text().trimmed();
    if (dir.isEmpty())
        return fail(tr("先选工程目录（McuPack 生成的那个，里面有 mcupack/mcu_project.json）"));
    const QString jsonPath = QDir(dir).filePath(QLatin1String(McuPack::App::kMcuProjectJsonRelPath));
    if (!QFileInfo::exists(jsonPath))
        return fail(tr("%1 不存在——这里要选 McuPack 生成的工程目录").arg(jsonPath));
    m_project = App::McuProject::read(jsonPath);
    if (!m_project.valid)
        return fail(m_project.error);

    const QString partsPath = QDir(dir).filePath(QStringLiteral("src/partitions.c"));
    if (!QFileInfo::exists(partsPath))
        return fail(tr("%1 不存在——该工程不是带分区的 McuPack 工程").arg(partsPath));
    QFile partsFile(partsPath);
    if (!partsFile.open(QIODevice::ReadOnly | QIODevice::Text))
        return fail(tr("读不开 %1：%2").arg(partsPath, partsFile.errorString()));
    QString parseError;
    m_partitions = App::parseGeneratedPartitionTable(
        QString::fromUtf8(partsFile.readAll()), &parseError);
    if (m_partitions.isEmpty())
        return fail(parseError);

    const bool hasParam = std::any_of(m_partitions.cbegin(), m_partitions.cend(),
                                      [](const App::OtaPartition &p) {
                                          return p.kind == OtaPartitionKindParam;
                                      });
    if (!hasParam)
        return fail(tr("该工程没有参数分区（PARAM），无处保存运行期表——"
                       "请在向导分区页加一个 PARAM 分区后重新生成"));
    const int appCount = std::count_if(m_partitions.cbegin(), m_partitions.cend(),
                                       [](const App::OtaPartition &p) {
                                           return p.kind == OtaPartitionKindApp;
                                       });
    if (appCount < 2)
        return fail(tr("该工程未启用双分区，无备用槽可更新（分区表里 App 分区不足两个）"));

    if (m_imagePath->text().trimmed().isEmpty())
        return fail(tr("先选固件镜像 .bin"));
    if (!QFileInfo::exists(m_imagePath->text().trimmed()))
        return fail(tr("镜像不存在：%1").arg(m_imagePath->text().trimmed()));

    m_debugTool = App::locateDebugTool();
    if (m_debugTool.isEmpty())
        return fail(tr("没找到 mcupack_debug（装插件时它会挨着 IDE，或用环境变量 "
                       "MCUPACK_DEBUG_TOOL 指定）"));
    m_gdbPath = App::resolveArmGdbExecutable(m_project.gccDir);
    if (!QFileInfo::exists(m_gdbPath))
        return fail(tr("没找到 arm-none-eabi-gdb（%1）——在设置里选好 GCC 工具链目录")
                        .arg(m_gdbPath));
    return true;
}

QStringList OtaUpdateDialog::debugBaseArguments() const
{
    QStringList args{QStringLiteral("--target"), m_project.deviceName,
                     QStringLiteral("--backend"), m_project.debug.backend};
    if (m_project.debug.backend == QLatin1String("pyocd")
        && !m_project.devicePackPath.isEmpty()) {
        args << QStringLiteral("--pack") << m_project.devicePackPath;
    }
    if (!m_project.debug.probeSerial.isEmpty())
        args << QStringLiteral("--uid") << m_project.debug.probeSerial;
    if (!m_project.debug.probeKind.isEmpty())
        args << QStringLiteral("--probe-kind") << m_project.debug.probeKind;
    // v2.161：--gdb 只在这一处来源——FlashImage / FlashRecord 两阶段经
    // debugBaseArguments() 自动带上（此前只有 startDetect 手工追加，
    // --flash-image 模式 toolRootForGdb("") 空 → pyocd 解析只剩 PATH → E061）。
    // collectInputs() 已保证 m_gdbPath 存在且可执行。
    args << QStringLiteral("--gdb") << m_gdbPath;
    return args;
}

bool OtaUpdateDialog::runDebugTool(const QStringList &args, const QString &phase)
{
    log(QStringLiteral("[%1] %2 %3").arg(phase, m_debugTool, args.join(QLatin1Char(' '))));
    m_detectBtn->setEnabled(false);
    m_updateBtn->setEnabled(false);
    m_proc.start(m_debugTool, args);
    return true;
}

void OtaUpdateDialog::startDetect()
{
    QString error;
    if (!collectInputs(&error)) {
        QMessageBox::warning(this, tr("OTA：更新备用槽"), error);
        return;
    }
    const App::OtaPartition *param = nullptr;
    for (const App::OtaPartition &p : m_partitions) {
        if (p.kind == OtaPartitionKindParam) {
            param = &p;
            break;
        }
    }
    const quint32 slotSize = rtSlotSize(m_project.deviceName);
    const QString outPath = QDir(m_temp->path()).filePath(QStringLiteral("rt_table.bin"));

    QStringList args = debugBaseArguments();
    args << QStringLiteral("--read-memory")
         << QStringLiteral("0x%1").arg(param->start, 8, 16, QLatin1Char('0'))
         << QStringLiteral("--length") << QString::number(int(slotSize) * 2)
         << QStringLiteral("--out") << outPath
         << QStringLiteral("--port") << QString::number(m_project.debug.portBase);
    m_step = Step::Detect;
    log(tr("读参数区运行期表（%1 字节）…").arg(int(slotSize) * 2));
    runDebugTool(args, QStringLiteral("detect"));
}

void OtaUpdateDialog::onProcessFinished(int exitCode, QProcess::ExitStatus status)
{
    // D2-M12：stderr 也进日志——mcupack_debug 的排障信息（探针未接/权限）走 stderr，
    // 只读 stdout 时失败原因全丢。
    // v2.162：解码换 infra 的 decodeProcessOutput（v2.69 A4 成果）——mcupack_debug
    // 与 pyocd 子进程输出为 UTF-8，按本地代码页硬解必乱码；这里 stdout /
    // stderr 分别解码再拼（两路各自保住行界与编码判定）。
    const QString output = Infra::decodeProcessOutput(m_proc.readAllStandardOutput())
                           + QLatin1Char('\n')
                           + Infra::decodeProcessOutput(m_proc.readAllStandardError());
    for (const QString &line : output.split(QLatin1Char('\n'))) {
        if (!line.trimmed().isEmpty())
            log(QStringLiteral("  | %1").arg(line));
    }
    const bool failed = status != QProcess::NormalExit || exitCode != 0;
    m_detectBtn->setEnabled(true);

    if (m_step == Step::Detect) {
        if (failed) {
            m_step = Step::Idle;
            // v2.89 M28：槽检测失败主因是探针链路，一行式挂 MCU-E001
            // （QMessageBox 的退出码细节原文保留，挂码只加前缀）
            m_summary->setText(Domain::errorTag(QStringLiteral("MCU-E001"))
                               + tr("检测槽失败——探针没连上？看下面的输出。"));
            QMessageBox::warning(this, tr("OTA：更新备用槽"),
                                 tr("读运行期表失败（退出码 %1）。确认探针已接、器件已上电，"
                                    "或先用「烧录调试」验证链路。").arg(exitCode));
            return;
        }
        const App::OtaPartition *param = nullptr;
        for (const App::OtaPartition &p : m_partitions) {
            if (p.kind == OtaPartitionKindParam) {
                param = &p;
                break;
            }
        }
        const quint32 slotSize = rtSlotSize(m_project.deviceName);
        QFile dumped(QDir(m_temp->path()).filePath(QStringLiteral("rt_table.bin")));
        if (!dumped.open(QIODevice::ReadOnly) || dumped.size() < qint64(slotSize * 2)) {
            m_step = Step::Idle;
            QMessageBox::warning(this, tr("OTA：更新备用槽"),
                                 tr("读回的数据不完整，重试一次。"));
            return;
        }
        const QByteArray all = dumped.readAll();
        QString error;
        m_plan = App::resolveOtaSlots(m_partitions, m_project.deviceName,
                                      all.left(int(slotSize)),
                                      all.mid(int(slotSize), int(slotSize)), &error);
        if (!m_plan) {
            m_step = Step::Idle;
            m_summary->setText(error);
            QMessageBox::warning(this, tr("OTA：更新备用槽"), error);
            return;
        }
        m_step = Step::Idle;
        m_updateBtn->setEnabled(true);
        // D26：检测成功即快照工程目录——startUpdate 据此校验输入时效
        m_detectedDir = m_projectDir->text().trimmed();
        // M70-④：多 target 工程（boot/app_a/app_b）的镜像按槽名预填——
        // 生成器把 app_b.bin / app_a.bin 落在 build/debug/，这里能猜中就少敲一步；
        // 猜不中留空让用户手选（单 target 工程本来就要手选）。
        if (m_imagePath->text().trimmed().isEmpty()) {
            const QString base = QDir(m_projectDir->text().trimmed())
                                     .filePath(QStringLiteral("build/debug"));
            // 备用槽分区名（如 OTA_B）尾字母 ↔ 镜像名配对：A1 后主应用（app_a）
            // 输出名=工程名，app_b 固定名——两个候选都探，对不上就退而取第一个
            // 存在的（让用户核对，别悄悄不填）
            const QChar slot = m_plan->backupName.right(1).toLower().at(0);
            const QString projBin = QDir(base).filePath(m_project.projectName
                                                            + QStringLiteral(".bin"));
            QString guessed;
            for (const QString &cand : { projBin,
                                         QDir(base).filePath(QStringLiteral("app_b.bin")) }) {
                if (!QFileInfo::exists(cand))
                    continue;
                if (cand.endsWith(QStringLiteral("app_b.bin")) == (slot == QLatin1Char('b'))) {
                    guessed = cand;
                    break;
                }
                if (guessed.isEmpty())
                    guessed = cand;
            }
            if (!guessed.isEmpty())
                m_imagePath->setText(QDir(base).filePath(guessed));
        }
        const QString tableState = m_plan->fromTable
            ? tr("运行期表有效（seq=%1）").arg(m_plan->nextSeq - 1)
            : tr("无有效运行期表（首次更新，boot 回落第一个 App）");
        m_summary->setText(tr("活动：%1 @ 0x%2　→　备用：%3 @ 0x%4　（%5；表记录将写入 0x%6）")
                               .arg(m_plan->activeName)
                               .arg(m_plan->activeBase, 8, 16, QLatin1Char('0'))
                               .arg(m_plan->backupName)
                               .arg(m_plan->backupBase, 8, 16, QLatin1Char('0'))
                               .arg(tableState)
                               .arg(m_plan->writeAddress, 8, 16, QLatin1Char('0')));
        return;
    }

    if (m_step == Step::FlashImage) {
        if (failed) {
            m_step = Step::Idle;
            QMessageBox::warning(this, tr("OTA：更新备用槽"),
                                 tr("烧备用槽失败（退出码 %1）——运行期表没有动，"
                                    "当前固件不受影响。").arg(exitCode));
            return;
        }
        // ② 写运行期表：拼 40 字节记录，烧进最旧槽（domain/rt_table 防断电不变量）
        const QByteArray record = assembleRtRecord(m_plan->nextSeq, m_plan->backupName);
        // 空记录只可能是非 Latin1 槽名被拒（encode 失败语义），烧 0 字节镜像会清空槽
        if (record.isEmpty()) {
            m_step = Step::Idle;
            QMessageBox::warning(this, tr("OTA：更新备用槽"),
                                 tr("备用槽名「%1」不是 Latin1 字符，写不进运行期表。"
                                    "分区名只允许英文字母、数字、下划线。")
                                     .arg(m_plan->backupName));
            return;
        }
        const QString recPath = QDir(m_temp->path()).filePath(QStringLiteral("rt_record.bin"));
        QFile recFile(recPath);
        if (!recFile.open(QIODevice::WriteOnly | QIODevice::Truncate)
            || recFile.write(record) != record.size()) {
            m_step = Step::Idle;
            QMessageBox::warning(this, tr("OTA：更新备用槽"),
                                 tr("落临时记录文件失败：%1").arg(recFile.errorString()));
            return;
        }
        recFile.close();
        QStringList args = debugBaseArguments();
        args << QStringLiteral("--flash-image") << recPath
             << QStringLiteral("--address")
             << QStringLiteral("0x%1").arg(m_plan->writeAddress, 8, 16, QLatin1Char('0'));
        m_step = Step::FlashRecord;
        log(tr("写运行期表（seq=%1，active=%2，槽 0x%3）…")
                .arg(m_plan->nextSeq)
                .arg(m_plan->backupName)
                .arg(m_plan->writeAddress, 8, 16, QLatin1Char('0')));
        runDebugTool(args, QStringLiteral("table"));
        return;
    }

    if (m_step == Step::FlashRecord) {
        m_step = Step::Idle;
        if (failed) {
            QMessageBox::warning(this, tr("OTA：更新备用槽"),
                                 tr("镜像已烧进备用槽，但运行期表写入失败（退出码 %1）——"
                                    "复位后仍启动旧槽，可重试写表。").arg(exitCode));
            return;
        }
        m_summary->setText(tr("完成：%1 已就绪，复位后生效。旧槽（%2）仍在，"
                              "异常可回切（回滚 = 槽互换再执行一次）。")
                               .arg(m_plan->backupName, m_plan->activeName));
        QMessageBox::information(this, tr("OTA：更新备用槽"),
                                 tr("更新完成：新镜像已在备用槽、运行期表已切换。"
                                    "复位（重新上电或按复位键）后生效，旧槽仍在，"
                                    "异常可回切。"));
        return;
    }
    m_step = Step::Idle;
}

void OtaUpdateDialog::startUpdate()
{
    if (!m_plan) {
        QMessageBox::information(this, tr("OTA：更新备用槽"), tr("先点「检测槽」。"));
        return;
    }
    // D26：检测后改过工程目录 → m_plan 里的基址是旧工程的，烧写即跨工程错地址
    // （硬件安全隐患）。拦下要求重新检测，绝不用旧证据烧新目标。
    if (m_projectDir->text().trimmed() != m_detectedDir) {
        m_plan.reset();
        m_updateBtn->setEnabled(false);
        const QString what = tr("检测后工程目录已改动——槽基址可能已失效，请重新点「检测槽」。");
        m_summary->setText(what);
        log(tr("[warn] %1").arg(what));
        QMessageBox::warning(this, tr("OTA：更新备用槽"), what);
        return;
    }
    // ① 烧备用槽：bin 一律按槽基址落位（mcupack_debug --flash-image --address）
    QStringList args = debugBaseArguments();
    args << QStringLiteral("--flash-image") << m_imagePath->text().trimmed()
         << QStringLiteral("--address")
         << QStringLiteral("0x%1").arg(m_plan->backupBase, 8, 16, QLatin1Char('0'));
    m_step = Step::FlashImage;
    log(tr("烧备用槽 %1 @ 0x%2 …")
            .arg(m_plan->backupName)
            .arg(m_plan->backupBase, 8, 16, QLatin1Char('0')));
    runDebugTool(args, QStringLiteral("flash"));
}

// D7：QProcess::FailedToStart 不发 finished（Crashed/Timedout 会随后发
// finished，交给 onProcessFinished 走正常失败路径）。runDebugTool 已把
// 双按钮禁用、只等 finished 归位，启动失败若不在此归位，UI 永久卡死。
void OtaUpdateDialog::onProcessError(QProcess::ProcessError error)
{
    if (error != QProcess::FailedToStart)
        return;
    m_step = Step::Idle;
    m_detectBtn->setEnabled(true);
    m_updateBtn->setEnabled(false);
    const QString what = tr("工具启动失败：%1 打不开（文件不存在或无执行权限）")
                             .arg(m_debugTool);
    m_summary->setText(what);
    log(tr("[error] %1").arg(what));
    QMessageBox::warning(this, tr("OTA：更新备用槽"), what);
}

} // namespace McuPack::Internal
