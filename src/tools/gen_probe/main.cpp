// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 生成器 CLI（M1）：不依赖 IDE，直接由 pack 产出可构建工程。
// 用途：① 回归（ctest 之外的真编译验证）② 用户机器上“手工救砖”。
//
// 用法：
//   mcupack_gen <pack> --device STM32F103ZE --out D:/tmp/f103 [--template reg]
//               [--gcc <工具链根>] [--toolchain <arm-none-eabi.cmake>]
//               [--cmsis <Include 目录>] [--cube <STM32Cube 根>] [--cpu cortex-m3]
//               [--hse 8000000] [--stack 0x400] [--heap 0xC00] [--force]

#include "board_presets.h"
#include "project_generator.h"
#include "template_catalog.h"
#include "toolchain_profile.h"
#include "use_cases/regenerate_project.h"   // v2.125：--regenerate/--diff

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStringList>

#include <algorithm>
#include <cstdio>

using namespace McuPack;

static quint32 parseSize(const QString &s, bool *ok)
{
    QString t = s;
    bool hex = t.startsWith(QLatin1String("0x"), Qt::CaseInsensitive);
    if (hex)
        t = t.mid(2);
    const auto v = t.toUInt(ok, hex ? 16 : 10);
    return *ok ? v : 0;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();

    QString pack;
    QString device;
    QString out;
    QString tmpl = QStringLiteral("reg");
    // D2-L：缺省值不再写死开发机盘符——从 MCUPACK_TOOLS_ROOT 推导（与设置页
    // guessToolsRoot 同一环境变量）；未设时留空，用户必须显式传参
    const QString toolsRoot = qEnvironmentVariable("MCUPACK_TOOLS_ROOT");
    const QString cmakeDir = QDir(QCoreApplication::applicationDirPath())
                                 .filePath(QStringLiteral("../../cmake/arm-none-eabi.cmake"));
    QString gcc = QDir(toolsRoot).filePath(QStringLiteral("sdk/gcc-12.3"));
    bool gccExplicit = false;
    QString toolchain = QFileInfo(cmakeDir).isFile()
                            ? cmakeDir
                            : QDir(toolsRoot).filePath(QStringLiteral("cmake/arm-none-eabi.cmake"));
    QString cmsis = QDir(toolsRoot).filePath(QStringLiteral("sdk/cmsis/Include"));
    QString cube = QDir(toolsRoot).filePath(QStringLiteral("sdk/cube"));   // LL/HAL 模板的 Cube 根
    QString cpu = QStringLiteral("cortex-m3");
    // 阶段五 T5.1：--profile <gcc-arm|ac6|iar> 选工具链方言（空 = gcc-arm）。
    QString profileId;
    quint32 stack = 0x400;
    quint32 heap = 0xC00;
    quint32 hse = 8000000;
    bool force = false;
    // v2.125（M4-1）：--regenerate 再生成已有工程（--out 指向工程根，不需要 pack/device）；
    // --diff 只预览不落盘。--force 旧语义（全量覆盖）完全不动。
    bool regenerate = false;
    bool diffOnly = false;
    QString led = QStringLiteral("A5");   // <端口><引脚>，- 表示不生成点灯代码
    bool ledActiveLow = false;
    QString printfUart = QStringLiteral("USART1");
    // v2.127（M4-3）：--board <key> 取板级预设；显式旗标（--led/--printf-uart/--hse/
    // --led-active-low）无论先后都覆盖预设——用 seen* 记账，不让参数顺序左右语义
    QString boardKey;
    bool seenLed = false;
    bool seenActiveLow = false;
    bool seenUart = false;
    bool seenHse = false;
    QString cStd = QStringLiteral("gnu11");
    bool cpp = false;   // M49：C++ 工程变体
    QString optDebug = QStringLiteral("-O0");
    QString optRelease = QStringLiteral("-Os");
    QString ninja;
    // 分区布局：--partition <名>:<boot|app|param>:<start>:<size>（可重复），
    // --active-image <名> 指定启动镜像分区。start/size 支持 0x 前缀十六进制。
    QList<McuPack::Domain::MemoryPartition> partitions;
    QString activeImage;
    QStringList peripherals;   // v2.46-B：勾选的外设 key（逗号分隔）
    // v2.48 M64：用户宏/头目录/警告等级/RAM 覆写/IRAM2/附加链接参数
    QStringList userDefines;
    QStringList userIncludeDirs;
    QString warnLevel = QStringLiteral("all");
    quint32 ramSizeOverride = 0;
    bool useRam2 = false;
    QStringList extraLinkFlags;
    // FreeRTOS 集成（阶段三）：--freertos <core>:<heap>:<cpuClockHz>:<heapSize>[:<tickRateHz>:<maxPrio>:<stackWords>]
    // core=CM0|CM3|CM4F，heap=Heap1..Heap5；后三项可选（默认 1000/32/128）。
    // 资产根用 --freertos-dir（默认 tools/sdk/freertos，从仓库根推）。
    bool freertosEnabled = false;
    QString freertosCore = QStringLiteral("CM3");
    QString freertosHeap = QStringLiteral("Heap4");
    quint32 freertosClock = 0;
    quint32 freertosHeapSize = 0;
    quint32 freertosTick = 1000;
    quint32 freertosPrio = 32;
    quint32 freertosStack = 128;
    bool freertosStartScheduler = false;
    QString freertosDir;
    // LVGL 全链路：--lvgl <version>:<horRes>:<verRes>:<colorDepth>[:0|1 主题]
    // 资产根用 --lvgl-dir（默认 tools/sdk/lvgl，从仓库根推）。
    bool lvglEnabled = false;
    QString lvglVersion = QStringLiteral("8.3.11");
    quint32 lvglHorRes = 64;
    quint32 lvglVerRes = 64;
    quint32 lvglColorDepth = 16;
    bool lvglTheme = true;
    QString lvglDir;

    for (int i = 1; i < args.size(); ++i) {
        const QString a = args.at(i);
        auto next = [&]() -> QString { return (i + 1 < args.size()) ? args.at(++i) : QString(); };
        bool ok = true;
        if (a == QLatin1String("--device"))
            device = next();
        else if (a == QLatin1String("--out"))
            out = next();
        else if (a == QLatin1String("--template"))
            tmpl = next();
        else if (a == QLatin1String("--gcc")) {
            gcc = next();
            gccExplicit = true;
        }
        else if (a == QLatin1String("--toolchain"))
            toolchain = next();
        else if (a == QLatin1String("--profile"))
            profileId = next();
        else if (a == QLatin1String("--cmsis"))
            cmsis = next();
        else if (a == QLatin1String("--cube"))
            cube = next();
        else if (a == QLatin1String("--peripherals"))
            peripherals = next().split(QLatin1Char(','), Qt::SkipEmptyParts);
        // v2.48 M64：Keil 对标的目标配置口（可多次出现，逐个追加）
        else if (a == QLatin1String("--define"))
            userDefines << next();
        else if (a == QLatin1String("--include-dir"))
            userIncludeDirs << next();
        else if (a == QLatin1String("--warn-level"))
            warnLevel = next();
        else if (a == QLatin1String("--ram-size")) {
            ramSizeOverride = parseSize(next(), &ok);
            if (!ok) {
                std::fprintf(stderr, "[ERR] --ram-size 需要十进制或 0x 十六进制数值\n");
                return 2;
            }
        }
        else if (a == QLatin1String("--ram2"))
            useRam2 = true;
        else if (a == QLatin1String("--link-flag"))
            extraLinkFlags << next();
        else if (a == QLatin1String("--cpu"))
            cpu = next();
        // F12-1（v2.144）：parseSize 的 ok 出参必须消费——非法值/缺值（next() 返空串）
        // 一律立即报错退出，与 --partition 的口径一致，不再静默变 0
        else if (a == QLatin1String("--stack")) {
            stack = parseSize(next(), &ok);
            if (!ok) {
                std::fprintf(stderr, "[ERR] --stack 需要十进制或 0x 十六进制数值\n");
                return 2;
            }
        } else if (a == QLatin1String("--heap")) {
            heap = parseSize(next(), &ok);
            if (!ok) {
                std::fprintf(stderr, "[ERR] --heap 需要十进制或 0x 十六进制数值\n");
                return 2;
            }
        } else if (a == QLatin1String("--hse")) {
            hse = parseSize(next(), &ok);
            if (!ok) {
                std::fprintf(stderr, "[ERR] --hse 需要十进制或 0x 十六进制数值\n");
                return 2;
            }
            seenHse = true;
        } else if (a == QLatin1String("--led")) {
            led = next();
            seenLed = true;
        } else if (a == QLatin1String("--printf-uart")) {
            printfUart = next();
            seenUart = true;
        } else if (a == QLatin1String("--board")) {
            boardKey = next();
        } else if (a == QLatin1String("--cstd"))
            cStd = next();
        else if (a == QLatin1String("--cpp"))
            cpp = true;
        else if (a == QLatin1String("--opt-debug"))
            optDebug = next();
        else if (a == QLatin1String("--opt-release"))
            optRelease = next();
        else if (a == QLatin1String("--ninja"))
            ninja = next();
        else if (a == QLatin1String("--partition")) {
            // <名>:<boot|app|param>:<start>:<size>
            const QStringList f = next().split(QLatin1Char(':'));
            if (f.size() != 4) {
                std::fprintf(stderr, "[ERR] --partition 需要 名:kind:start:size 四段（如 "
                                     "BOOT:boot:0x08000000:0x4000）\n");
                return 2;
            }
            McuPack::Domain::MemoryPartition p;
            p.name = f.at(0);
            const QString kind = f.at(1).toLower();
            if (kind == QLatin1String("boot"))
                p.kind = McuPack::Domain::PartitionKind::Boot;
            else if (kind == QLatin1String("param"))
                p.kind = McuPack::Domain::PartitionKind::Param;
            else if (kind == QLatin1String("app"))
                p.kind = McuPack::Domain::PartitionKind::App;
            else {
                std::fprintf(stderr, "[ERR] --partition kind 只支持 boot|app|param：%s\n",
                             qPrintable(f.at(1)));
                return 2;
            }
            bool okStart = false, okSize = false;
            p.start = parseSize(f.at(2), &okStart);
            const quint32 sz = parseSize(f.at(3), &okSize);
            if (!okStart || !okSize) {
                std::fprintf(stderr, "[ERR] --partition start/size 解析失败：%s\n",
                             qPrintable(f.join(QLatin1Char(':'))));
                return 2;
            }
            p.size = sz;
            partitions << p;
        } else if (a == QLatin1String("--active-image"))
            activeImage = next();
        else if (a == QLatin1String("--freertos")) {
            // <core>:<heap>:<cpuClockHz>:<heapSize>[:<tick>:<prio>:<stack>]
            const QStringList f = next().split(QLatin1Char(':'), Qt::KeepEmptyParts);
            if (f.size() < 4 || f.size() > 7) {
                std::fprintf(stderr, "[ERR] --freertos 需要 core:heap:clock:heapSize[:tick:prio:stack]（4~7 段）\n");
                return 2;
            }
            bool cok = true, hok = true, tok = true, sok = true;
            freertosCore = f.at(0);
            freertosHeap = f.at(1);
            freertosClock = parseSize(f.at(2), &cok);
            freertosHeapSize = parseSize(f.at(3), &hok);
            if (f.size() >= 5) freertosTick = parseSize(f.at(4), &tok);
            if (f.size() >= 6) freertosPrio = parseSize(f.at(5), &tok);
            if (f.size() >= 7) freertosStack = parseSize(f.at(6), &sok);
            if (!cok || !hok || !tok || !sok || freertosClock == 0 || freertosHeapSize == 0) {
                std::fprintf(stderr, "[ERR] --freertos 字段非法（clock/heapSize 须 >0，tick/prio/stack 须合法）\n");
                return 2;
            }
            McuPack::Domain::FreeRtosCore coreEnum;
            McuPack::Domain::FreeRtosHeap heapEnum;
            if (!McuPack::Domain::freertosCoreFromString(freertosCore, coreEnum)
                || !McuPack::Domain::freertosHeapFromString(freertosHeap, heapEnum)) {
                std::fprintf(stderr, "[ERR] --freertos core 仅 CM0/CM3/CM4F，heap 仅 Heap1..Heap5\n");
                return 2;
            }
            freertosEnabled = true;
        } else if (a == QLatin1String("--freertos-dir"))
            freertosDir = next();
        else if (a == QLatin1String("--freertos-start-scheduler"))
            freertosStartScheduler = true;
        else if (a == QLatin1String("--lvgl")) {
            // <version>:<horRes>:<verRes>:<colorDepth>[:theme01]
            const QStringList f = next().split(QLatin1Char(':'), Qt::KeepEmptyParts);
            if (f.size() < 4 || f.size() > 5) {
                std::fprintf(stderr, "[ERR] --lvgl 需要 version:horRes:verRes:colorDepth[:theme01]（4~5 段）\n");
                return 2;
            }
            bool rok = true, hok = true, cok = true, tok = true;
            lvglVersion = f.at(0);
            lvglHorRes = parseSize(f.at(1), &rok);
            lvglVerRes = parseSize(f.at(2), &hok);
            lvglColorDepth = parseSize(f.at(3), &cok);
            if (f.size() >= 5) {
                if (f.at(4) == QLatin1String("0")) lvglTheme = false;
                else if (f.at(4) == QLatin1String("1")) lvglTheme = true;
                else tok = false;
            }
            if (!rok || !hok || !cok || !tok || lvglHorRes == 0 || lvglVerRes == 0
                || (lvglColorDepth != 1 && lvglColorDepth != 8
                    && lvglColorDepth != 16 && lvglColorDepth != 32)) {
                std::fprintf(stderr, "[ERR] --lvgl 字段非法（分辨率须 >0，色深须 1/8/16/32，theme 须 0/1）\n");
                return 2;
            }
            if (!McuPack::Domain::lvglKnownVersions().contains(lvglVersion)) {
                std::fprintf(stderr, "[ERR] --lvgl 版本非法（已知：%s）\n",
                             qPrintable(McuPack::Domain::lvglKnownVersions().join(QLatin1String(","))));
                return 2;
            }
            lvglEnabled = true;
        } else if (a == QLatin1String("--lvgl-dir"))
            lvglDir = next();
        else if (a == QLatin1String("--led-active-low")) {
            ledActiveLow = true;
            seenActiveLow = true;
        } else if (a == QLatin1String("--force"))
            force = true;
        else if (a == QLatin1String("--regenerate"))
            regenerate = true;
        else if (a == QLatin1String("--diff"))
            diffOnly = true;
        else if (a == QLatin1String("--list-templates")) {
            for (const auto &t : App::TemplateCatalog::all()) {
                std::printf("[%s] %-10s implemented=%s %s\n", qPrintable(t.id),
                            qPrintable(t.displayName), t.implemented ? "yes" : "no",
                            qPrintable(t.implementedNote));
            }
            return 0;
        } else if (!a.startsWith(QLatin1String("--"))) {
            pack = a;
        } else {
            std::fprintf(stderr, "[ERR] 未知参数：%s\n", qPrintable(a));
            return 2;
        }
    }

    // v2.125：--regenerate 分支——读已有工程元数据回填、算计划、按 --diff 决定落盘与否
    if (regenerate) {
        if (out.isEmpty()) {
            std::fprintf(stderr, "[ERR] --regenerate 需要 --out <已有工程目录>\n");
            return 2;
        }
        App::RegenerationEnvironment env;
        env.toolchainFile = toolchain;
        env.cmsisIncludeDir = cmsis;
        env.cubeDir = cube;
        env.freertosDir = freertosDir.isEmpty()
                              ? QDir(toolsRoot).filePath(QStringLiteral("sdk/freertos"))
                              : freertosDir;
        env.lvglDir = lvglDir.isEmpty()
                          ? QDir(toolsRoot).filePath(QStringLiteral("sdk/lvgl"))
                          : lvglDir;
        env.ninjaPath = ninja;
        const App::RegenerationFacts facts = App::readRegenerationFacts(out, env);
        if (!facts.ok) {
            std::fprintf(stderr, "[ERR] %s\n", qPrintable(facts.error));
            return 3;
        }
        const App::RegenerationPlan plan = App::planRegeneration(facts, diffOnly);
        if (!plan.ok) {
            std::fprintf(stderr, "[ERR] %s\n", qPrintable(plan.error));
            return 3;
        }
        if (diffOnly) {
            for (const App::RegenerationChange &ch : plan.changes) {
                if (ch.userCodeSkipped) {
                    std::printf("[skip 用户代码] %s\n", qPrintable(ch.relativePath));
                } else if (!ch.diffPreview.isEmpty()) {
                    std::printf("=== %s ===\n%s\n", qPrintable(ch.relativePath),
                                qPrintable(ch.diffPreview));
                }
            }
            std::printf("[diff] %d 个文件待写，%d 个保护区已回填（未落盘）\n",
                        plan.writes.size(), plan.preserved.size());
            return 0;
        }
        QString err;
        if (!App::applyRegeneration(out, plan, &err)) {
            std::fprintf(stderr, "[ERR] 再生成落盘失败：%s\n", qPrintable(err));
            return 4;
        }
        std::printf("[ok] 已再生成 %s：%d 文件，%d 个保护区回填，%d 条用户代码跳过\n",
                    qPrintable(facts.project.projectName), plan.writes.size(),
                    plan.preserved.size(),
                    static_cast<int>(std::count_if(plan.changes.cbegin(), plan.changes.cend(),
                                                   [](const App::RegenerationChange &c) {
                                                       return c.userCodeSkipped;
                                                   })));
        for (const QString &w : plan.warnings)
            std::printf("[warn] %s\n", qPrintable(w));
        return 0;
    }

    if (pack.isEmpty() || device.isEmpty() || out.isEmpty()) {
        std::fprintf(stderr,
                     "用法：mcupack_gen <pack> --device <器件名|订购型号> --out <目录> "
                     "[--template reg|spl|ll|hal] [--gcc <dir>] [--toolchain <file>] "
                     "[--profile gcc-arm|ac6|iar]（工具链方言，T5.1）"
                     "[--peripherals adc,can,spi,…] [--define M[=V]] [--include-dir DIR]\n"
                     "       [--warn-level none|normal|all|werror] [--ram-size SIZE] [--ram2]\n"
                     "       [--link-flag FLAG] "
                     "[--cmsis <Include>] [--cpu cortex-m3] [--hse N] [--stack N] [--heap N]\n"
                     "                     [--cube <STM32Cube 根>（ll/hal 模板必填）]\n"
                     "                     [--led E5] [--led-active-low] [--force]\n"
                     "                     [--board <预设key>]（LED/串口/HSE 一组取预设；"
                     "显式旗标覆盖，v2.127）\n"
                     "                     [--printf-uart USART1|USART2|USART3|-] [--cstd gnu11]\n"
                     "                     [--cpp]（C++ 工程变体：main.cpp + 静态构造，M49）\n"
                     "                     [--opt-debug -O0] [--opt-release -Os] [--ninja <exe>]\n"
                     "                     [--partition 名:boot|app|param:start:size ...]\n"
                     "                     [--active-image 名]（分区时必填，须为 boot/app 分区）\n"
                     "                     [--freertos CM0|CM3|CM4F:Heap1..5:clock:heapSize"
                     "[:tick:prio:stack]] [--freertos-dir <资产根>] [--freertos-start-scheduler]\n"
                     "                     [--lvgl 8.3.11|9.5.0:horRes:verRes:colorDepth[:theme01]]"
                     " [--lvgl-dir <资产根>]\n"
                     "      mcupack_gen --regenerate --out <已有工程目录> [--diff] "
                     "（--diff 只预览不落盘；--force 旧语义不变）\n"
                     "      mcupack_gen --list-templates\n");
        return 2;
    }

    // AC6/IAR 方言下 --gcc 的缺省值指向 GCC 工具链，会污染 preset 注入的
    // MCU_AC6_DIR / MCU_IAR_DIR，使生成工程开箱 configure 失败。仅当未显式
    // 传 --gcc 时按方言切到对应工具链根（环境变量优先）；GCC 方言零回归。
    if (!gccExplicit && !profileId.isEmpty()) {
        if (profileId == QLatin1String("ac6") || profileId == QLatin1String("clang")) {
            const QByteArray envDir = qgetenv("MCU_AC6_DIR");
            gcc = envDir.isEmpty() ? QStringLiteral("C:/Keil_v5/ARM/ARMCLANG")
                                   : QString::fromLocal8Bit(envDir);
        } else if (profileId == QLatin1String("iar")) {
            const QByteArray envDir = qgetenv("MCU_IAR_DIR");
            gcc = envDir.isEmpty()
                      ? QStringLiteral("C:/Program Files (x86)/IAR Systems/Embedded Workbench 8.2/arm")
                      : QString::fromLocal8Bit(envDir);
        }
    }

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = device;
    req.outputDir = out;
    req.projectName = QString();
    req.gccDir = gcc;
    req.toolchainFile = toolchain;
    req.toolchainProfileId = profileId;
    req.cmsisIncludeDir = cmsis;
    req.cubeDir = cube;
    req.cpu = cpu;
    req.stackSize = stack;
    // v2.127（M4-3）：--board 板级预设 —— 在旗标消费前回填"未被显式给出"的字段，
    // 显式旗标（--led/--printf-uart/--hse/--led-active-low）无论先后都覆盖预设。
    if (!boardKey.isEmpty()) {
        const App::BoardPreset *bp = App::boardPresetFor(boardKey);
        if (!bp) {
            std::fprintf(stderr, "[ERR] 未知板级预设：%s（可用：", qPrintable(boardKey));
            for (const App::BoardPreset &p : App::allBoardPresets())
                std::fprintf(stderr, "%s ", qPrintable(p.key));
            std::fprintf(stderr, ")\n");
            return 2;
        }
        if (!seenLed) {
            led = bp->ledPort.isEmpty()
                      ? QStringLiteral("-")
                      : bp->ledPort + QString::number(bp->ledPin);
        }
        if (!seenActiveLow)
            ledActiveLow = bp->ledActiveLow;
        if (!seenUart)
            printfUart = bp->printfUart;
        if (!seenHse)
            hse = bp->hseHz;
    }

    req.heapSize = heap;
    req.hseHz = hse;
    req.force = force;
    // --led E5 / --led A5 / --led -（不点灯）
    if (led == QLatin1String("-") || led.isEmpty()) {
        req.ledPort.clear();
    } else {
        QString port = led.left(1).toUpper();
        bool pinOk = false;
        const int pin = led.mid(1).toInt(&pinOk);
        if (!pinOk || pin < 0 || pin > 15 || port < QLatin1String("A") || port > QLatin1String("G")) {
            std::fprintf(stderr, "[ERR] --led 需要形如 E5 / A5（端口 A~G，引脚 0~15）\n");
            return 2;
        }
        req.ledPort = port;
        req.ledPin = pin;
    }
    req.ledActiveLow = ledActiveLow;
    req.printfUart = printfUart;
    req.cStd = cStd;
    req.cpp = cpp;   // M49
    req.optLevelDebug = optDebug;
    req.optLevelRelease = optRelease;
    req.ninjaPath = ninja;
    // --partition 给了但没指定 --active-image：交给生成器的校验给出明确报错
    if (!partitions.isEmpty()) {
        req.partitions.partitions = partitions;
        req.partitions.activeImage = activeImage;
    }
    App::TemplateSpec spec;
    if (!App::TemplateCatalog::findById(tmpl, &spec)) {
        std::fprintf(stderr, "[ERR] 未知模板：%s\n", qPrintable(tmpl));
        return 2;
    }
    req.kind = spec.kind;
    req.selectedPeripherals = peripherals;   // v2.46-B
    // v2.48 M64
    req.userDefines = userDefines;
    req.userIncludeDirs = userIncludeDirs;
    req.warnLevel = warnLevel;
    req.ramSizeOverride = ramSizeOverride;
    req.useRam2 = useRam2;
    req.extraLinkFlags = extraLinkFlags;

    // FreeRTOS 集成（阶段三）：--freertos 启用时组装 spec；资产根缺省从仓库根推。
    req.freertosEnabled = freertosEnabled;
    if (freertosEnabled) {
        McuPack::Domain::freertosCoreFromString(freertosCore, req.freertosSpec.core);
        McuPack::Domain::freertosHeapFromString(freertosHeap, req.freertosSpec.heap);
        req.freertosSpec.cpuClockHz = freertosClock;
        req.freertosSpec.totalHeapSize = freertosHeapSize;
        req.freertosSpec.tickRateHz = freertosTick;
        req.freertosSpec.maxPriorities = freertosPrio;
        req.freertosSpec.minimalStackSize = freertosStack;
        req.freertosSpec.startScheduler = freertosStartScheduler;
        req.freertosDir = freertosDir.isEmpty()
                              ? QDir(toolsRoot).filePath(QStringLiteral("sdk/freertos"))
                              : freertosDir;
    }
    // LVGL 全链路：--lvgl 启用时组装 spec；资产根缺省从仓库根推。
    req.lvglEnabled = lvglEnabled;
    if (lvglEnabled) {
        req.lvglSpec.version = lvglVersion;
        req.lvglSpec.horRes = quint16(lvglHorRes);
        req.lvglSpec.verRes = quint16(lvglVerRes);
        req.lvglSpec.colorDepth = lvglColorDepth;
        req.lvglSpec.useDefaultTheme = lvglTheme;
        req.lvglDir = lvglDir.isEmpty()
                          ? QDir(toolsRoot).filePath(QStringLiteral("sdk/lvgl"))
                          : lvglDir;
    }

    // A9：CLI 允许同步探测（命令行本来就在等），但必须显式做——生成器已变成纯消费者。
    // 阶段五 T5.1：非 Gcc 方言跳过 GCC specs 探测（nano/nosys 是 newlib 概念，AC6 不用），
    // 让 dialect 完全由 --profile 决定，不被 report.profileId=gcc-arm 干扰。
    if (!req.gccDir.isEmpty() && profileId.isEmpty()) {
        req.toolchainReport = Infra::ToolchainProbe::probe(
            req.gccDir, Domain::ToolchainProfile::gccArm(), 10000);
        req.toolchainProbed = true;
    }

    const App::GenerationResult res = App::ProjectGenerator::generate(req);
    if (!res.ok) {
        std::fprintf(stderr, "[ERR] %s\n", qPrintable(res.message));
        return 3;
    }
    std::printf("[OK] %s\n", qPrintable(res.message));
    std::printf("     device=%s core=%s interrupts=%d\n", qPrintable(res.device),
                qPrintable(res.coreHeader), res.interruptCount);
    for (const QString &w : res.warnings)
        std::printf("[WARN] %s\n", qPrintable(w));
    std::printf("     files=%d\n", static_cast<int>(res.files.size()));
    for (const QString &f : res.files)
        std::printf("     %s\n", qPrintable(f));
    return 0;
}
