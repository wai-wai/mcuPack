#include "mcupackplugin.h"

#include "mcupacktr.h"

#include "devicedescriptor.h"
#include "pack_archive.h"
#include "pdsc_reader.h"

#include <coreplugin/actionmanager/actioncontainer.h>
#include <coreplugin/actionmanager/actionmanager.h>
#include <coreplugin/coreconstants.h>

#include <utils/id.h>

#include <QDebug>
#include <QFileDialog>
#include <QMenu>
#include <QMessageBox>

namespace McuPack::Internal {

McuPackPlugin::McuPackPlugin() = default;
McuPackPlugin::~McuPackPlugin() = default;

void McuPackPlugin::initialize()
{
    // P-1 目标：证明“能编译、能加载、能挂菜单”。
    // P0-1 追加：菜单里能真的打开一个 .pack 并解析出器件（读包用 QZipReader，
    // 不依赖外部解压工具，见 infra/pack_archive.h）。
    const Utils::Id menuId = "McuPack.Menu";

    Core::ActionContainer *menu = Core::ActionManager::createMenu(menuId);
    menu->menu()->setTitle(Tr::tr("&MCU Pack"));
    Core::ActionManager::actionContainer(Core::Constants::M_TOOLS)->addMenu(menu);

    // 必须用全局 context：绑到自定义 context（如 "McuPack.MainView"）而该 context
    // 从未 activate()，动作会永久处于 disabled，连父菜单都会显示成灰色。
    Core::ActionBuilder selfCheck(this, "McuPack.SelfCheck");
    selfCheck.setText(Tr::tr("环境自检（P-1 骨架）"));
    selfCheck.setContext(Core::Context(Core::Constants::C_GLOBAL));
    selfCheck.addToContainer(menuId);
    selfCheck.addOnTriggered(this, [] {
        QMessageBox::information(
            nullptr,
            Tr::tr("MCU Pack"),
            Tr::tr("插件骨架已加载。\n下一步：Pack 解析 → 新建工程向导 → 工程生成 → 一键调试。"));
    });

    Core::ActionBuilder parsePack(this, "McuPack.ParsePack");
    parsePack.setText(Tr::tr("解析 Pack（P0-1 实测）"));
    parsePack.setContext(Core::Context(Core::Constants::C_GLOBAL));
    parsePack.addToContainer(menuId);
    parsePack.addOnTriggered(this, [] {
        const QString path = QFileDialog::getOpenFileName(
            nullptr, Tr::tr("选择 CMSIS-Pack"), QString(),
            Tr::tr("CMSIS-Pack (*.pack);;所有文件 (*)"));
        if (path.isEmpty())
            return;

        // 1) 按需读包（不整包解压）
        Infra::PackArchive pack(path);
        if (!pack.isOpen()) {
            QMessageBox::warning(nullptr, Tr::tr("MCU Pack"), pack.errorString());
            return;
        }
        const QString pdsc = pack.findPdsc();
        if (pdsc.isEmpty()) {
            QMessageBox::warning(nullptr, Tr::tr("MCU Pack"),
                                 Tr::tr("包内找不到 .pdsc 文件。"));
            return;
        }

        // 2) 解析 pdsc
        QString error;
        const Domain::DeviceIndex index = Domain::PdscReader::parse(pack.read(pdsc), &error);
        if (!error.isEmpty()) {
            QMessageBox::warning(nullptr, Tr::tr("MCU Pack"), error);
            return;
        }

        // 3) 结果摘要（暂时用弹窗，P1 换成器件列表 UI）
        QStringList lines;
        lines << Tr::tr("pack：%1 %2（vendor=%3）")
                     .arg(index.packName, index.packVersion, index.vendor)
              << Tr::tr("pdsc：%1（%2 字节）").arg(pdsc).arg(pack.read(pdsc).size())
              << Tr::tr("文件条目：%1").arg(pack.filePaths().size())
              << Tr::tr("器件数：%1").arg(index.count())
              << QString();
        for (const QString &name : {QStringLiteral("STM32F103ZE"), QStringLiteral("STM32F103VC")}) {
            if (const Domain::DeviceDescriptor *d = index.find(name))
                lines << d->summary();
        }

        QMessageBox::information(nullptr, Tr::tr("MCU Pack"), lines.join(QLatin1Char('\n')));
        qDebug().noquote() << "[McuPack] parsed" << index.packName << index.packVersion
                           << "devices =" << index.count();
    });

    qDebug() << "[McuPack] plugin initialized (P-1 skeleton)";
}

void McuPackPlugin::extensionsInitialized()
{
    qDebug() << "[McuPack] extensionsInitialized";
}

} // namespace McuPack::Internal
