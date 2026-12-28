// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 分层纪律的可执行版本（v2.32）。
//
// 为什么要有这个测试：§5.1 那条"ui 不得 include IDE"在规划里躺了三版，
// 每轮都写"仍未收"，因为它只靠人记得。现在 `mcupack_ui` 已经不链 QtCreator::Core，
// 但只要有人把 include 加回来、又恰好在别处重新链上，就没人会注意。
// 这个测试直接扫源码：任何一层 include 了不该 include 的东西，ctest 变红。
//
// 它断言的是"文件里没有那行字"，不是"编译能过"——两者互补：
// 编译能过只证明没用到那些符号，而这个测试证明连引用都没有。
//
// v2.33 追加 noGodClasses()：§5.4 第 1 条"一类 > 12 个公有方法必须先拆"也是同一种病 ——
// 它靠人记了三版，`SettingsStore` 从 40 个方法长到 76 个。现在也变成可执行断言。

#include <QtTest>

#include "repo_root.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QVector>

namespace {

struct Rule
{
    const char *layer;       // src/ 下的目录名
    QStringList forbidden;   // 禁止出现的 #include 目标前缀
    QString why;
};

QStringList scanLayer(const QString &repoRoot, const Rule &rule)
{
    QStringList hits;
    const QString dir = repoRoot + QStringLiteral("/src/") + QLatin1String(rule.layer);
    QDirIterator it(dir, {QStringLiteral("*.h"), QStringLiteral("*.cpp")}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        const QString rel = QDir(repoRoot).relativeFilePath(path);
        const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
        for (int i = 0; i < lines.size(); ++i) {
            const QString line = lines.at(i).trimmed();
            if (!line.startsWith(QLatin1String("#include")))
                continue;
            for (const QString &bad : rule.forbidden) {
                if (line.contains(QLatin1String("<") + bad) || line.contains(QLatin1Char('"') + bad)) {
                    hits << QStringLiteral("%1:%2  %3").arg(rel).arg(i + 1).arg(line);
                    break;
                }
            }
        }
    }
    return hits;
}


// ---------------------------------------------------------------- 上帝类体检（v2.33）

// 去掉注释与字符串字面量：注释里的 `{` 会把类体配平算错，字符串里的 `(` 会被当成函数。
QString stripCommentsAndStrings(const QString &in)
{
    QString out;
    out.reserve(in.size());
    int i = 0;
    const int n = in.size();
    while (i < n) {
        const QChar c = in.at(i);
        if (c == QLatin1Char('/') && i + 1 < n && in.at(i + 1) == QLatin1Char('/')) {
            const int nl = in.indexOf(QLatin1Char('\n'), i);
            if (nl < 0)
                break;
            i = nl;
        } else if (c == QLatin1Char('/') && i + 1 < n && in.at(i + 1) == QLatin1Char('*')) {
            const int end = in.indexOf(QStringLiteral("*/"), i + 2);
            if (end < 0)
                break;
            i = end + 2;
        } else if (c == QLatin1Char('"')) {
            int j = i + 1;
            while (j < n && in.at(j) != QLatin1Char('"')) {
                if (in.at(j) == QLatin1Char('\\'))
                    ++j;
                ++j;
            }
            out += QStringLiteral("\"\"");
            i = j + 1;
        } else if (c == QLatin1Char('\'')) {
            // 字符字面量里的 '{' / '}' 会让花括号配平跑飞（isSafeCMakeDir 曾因此虚增 2350 行）
            int j = i + 1;
            while (j < n && in.at(j) != QLatin1Char('\'')) {
                if (in.at(j) == QLatin1Char('\\'))
                    ++j;
                ++j;
            }
            out += QStringLiteral("''");
            i = j + 1;
        } else {
            out += c;
            ++i;
        }
    }
    return out;
}

struct ClassBody
{
    QString name;
    QString file;
    int publicMethods = 0;
};

// 统计"公有方法"的规则（写死在这里，免得下一个人各按各的口径数）：
//   * 只数 public: 段里的 `名字(`，signals: 段也算（信号同样是接口面）；
//   * 构造与析构不算（`PackArchive()` / `~PackArchive()`），它们不是"方法"；
//   * 参数默认值里的 `= Type()` 不算（前面是 `=`）；
//   * 关键字（if/for/return/connect…）不算。
QList<ClassBody> scanClassBodies(const QString &repoRoot)
{
    static const QRegularExpression classRe(
        QStringLiteral(R"(\b(class|struct)\s+(\w+)[^;{}]*?\{)"));
    static const QRegularExpression segRe(
        QStringLiteral(R"(\b(public|protected|private)\s*:)"));
    static const QRegularExpression callRe(QStringLiteral(R"((\w+)\s*\()"));

    QSet<QString> keywords{QStringLiteral("if"), QStringLiteral("for"), QStringLiteral("while"),
                           QStringLiteral("switch"), QStringLiteral("return"),
                           QStringLiteral("connect"), QStringLiteral("emit"),
                           QStringLiteral("sizeof"), QStringLiteral("decltype"),
                           QStringLiteral("alignof"), QStringLiteral("catch"),
                           QStringLiteral("static_assert"), QStringLiteral("Q_OBJECT")};

    QList<ClassBody> out;
    QDirIterator it(repoRoot + QStringLiteral("/src"),
                    {QStringLiteral("*.h")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        const QString code = stripCommentsAndStrings(QString::fromUtf8(f.readAll()));
        const QString rel = QDir(repoRoot).relativeFilePath(path);

        auto it2 = classRe.globalMatch(code);
        while (it2.hasNext()) {
            const auto m = it2.next();
            const QString name = m.captured(2);
            const int bodyStart = int(m.capturedEnd());
            int depth = 1;
            int i = bodyStart;
            while (i < code.size() && depth > 0) {
                if (code.at(i) == QLatin1Char('{'))
                    ++depth;
                else if (code.at(i) == QLatin1Char('}'))
                    --depth;
                ++i;
            }
            const QString body = code.mid(bodyStart, i - 1 - bodyStart);

            // 切出 public 段的并集
            QString pub;
            QVector<QPair<int, int>> ranges;
            auto it3 = segRe.globalMatch(body);
            int lastEnd = 0;
            QString current;
            while (it3.hasNext()) {
                const auto sm = it3.next();
                if (!current.isEmpty() && current != QLatin1String("private")
                    && current != QLatin1String("protected"))
                    ranges.append({lastEnd, int(sm.capturedStart())});
                current = sm.captured(1);
                lastEnd = int(sm.capturedEnd());
            }
            if (current == QLatin1String("public"))
                ranges.append({lastEnd, body.size()});
            if (ranges.isEmpty()) {
                // 没有访问说明符：struct 默认 public
                if (m.captured(1) == QLatin1String("struct"))
                    ranges.append({0, body.size()});
            }
            for (const auto &r : ranges)
                pub += body.mid(r.first, r.second - r.first);

            int count = 0;
            auto it4 = callRe.globalMatch(pub);
            while (it4.hasNext()) {
                const auto cm = it4.next();
                const QString fn = cm.captured(1);
                if (keywords.contains(fn))
                    continue;
                if (fn == name)                       // 构造
                    continue;
                const int at = int(cm.capturedStart());
                int k = at - 1;
                while (k >= 0 && pub.at(k).isSpace())
                    --k;
                if (k >= 0 && (pub.at(k) == QLatin1Char('~') || pub.at(k) == QLatin1Char('=')))
                    continue;                          // 析构 / 参数默认值里的 Type()
                ++count;
            }
            if (count > 0)
                out.append({name, rel, count});
        }
    }
    return out;
}

// ---------------------------------------------------------------- 长函数/长文件护栏（§4.3）

struct LongFunction
{
    QString file;    // 仓库相对路径
    QString name;
    int lines = 0;
};

// 扫"函数定义体的长度"。识别法：`名字(` + 配平的参数括号 + 可选 const/noexcept + `{`，
// 在去注释代码上做（否则注释里的 `{` 会把体配平算错）。构造初始化列表、lambda 这些
// 边角会有误报名，但护栏只关心"长度不再变长"，基线里躺着的名字和扫描器口径一致即可。
QList<LongFunction> scanLongFunctions(const QString &repoRoot)
{
    static const QRegularExpression fnRe(QStringLiteral(
        R"((\w+)\s*\(([^;{}()]*(?:\([^()]*\)[^;{}]*)*)\)\s*(?:const\s*)?(?:noexcept\s*)?\{)"));
    static const QSet<QString> keywords{
        QStringLiteral("if"),     QStringLiteral("for"),    QStringLiteral("while"),
        QStringLiteral("switch"), QStringLiteral("catch"),  QStringLiteral("sizeof"),
        QStringLiteral("return")};

    QList<LongFunction> out;
    QDirIterator it(repoRoot + QStringLiteral("/src"),
                    {QStringLiteral("*.h"), QStringLiteral("*.cpp")}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        const QString code = stripCommentsAndStrings(QString::fromUtf8(f.readAll()));
        const QString rel = QDir(repoRoot).relativeFilePath(path);

        auto it2 = fnRe.globalMatch(code);
        while (it2.hasNext()) {
            const auto m = it2.next();
            const QString name = m.captured(1);
            if (keywords.contains(name))
                continue;
            if (m.capturedStart() > 0) {
                const QChar pre = code.at(int(m.capturedStart()) - 1);
                if (pre == QLatin1Char(']') || pre == QLatin1Char('=')
                    || pre == QLatin1Char('~'))
                    continue;                       // lambda 尾返回 / 默认参数 Type() / 析构
            }
            int depth = 1;
            int i = int(m.capturedEnd());           // capturedEnd 已越过 `{`
            while (i < code.size() && depth > 0) {
                if (code.at(i) == QLatin1Char('{'))
                    ++depth;
                else if (code.at(i) == QLatin1Char('}'))
                    --depth;
                ++i;
            }
            const int sigLine = int(code.left(int(m.capturedStart())).count(QLatin1Char('\n'))) + 1;
            const int endLine = int(code.left(i).count(QLatin1Char('\n'))) + 1;
            const int lines = endLine - sigLine + 1;
            if (lines > 120)
                out.append({rel, name, lines});
        }
    }
    return out;
}

QJsonObject loadLayeringBaseline(const QString &repoRoot)
{
    QFile f(repoRoot + QStringLiteral("/tests/layering_baseline.json"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

int longestStringLiteral(const QString &line)
{
    int best = 0;
    int i = line.indexOf(QLatin1Char('"'));
    while (i >= 0) {
        int j = i + 1;
        while (j < line.size() && line.at(j) != QLatin1Char('"')) {
            if (line.at(j) == QLatin1Char('\\'))
                ++j;
            ++j;
        }
        best = qMax(best, j - i - 1);
        i = j + 1 < line.size() ? line.indexOf(QLatin1Char('"'), j + 1) : -1;
    }
    return best;
}

} // namespace

class TestLayering : public QObject
{
    Q_OBJECT

private slots:
    void domainStaysPure();
    void infraStaysOffUiAndIde();
    void appStaysOffUiAndIde();
    void uiStaysOffIde();
    void uiUsesNoRawSettingsApi();
    void sideLayersExist();
    void noGodClasses();
    void noGiantFunctions();           // §4.3 函数 ≤120 行
    void noGiantFiles();               // §4.3 文件 ≤800 行
    void generatedTestsStaySemantic(); // §4.3 生成测试语义断言占比（告警级）
    void pluginEntryStaysAssemblyOnly();
    void generatorStartsNoProcess();   // A9
    void kitSetupAdoptionIsBounded();  // A15/A16
    void aria2CliFallbackCutsRpcTraffic();   // D11
    void windowLogOpensPerAppendWithRotation();   // D9
    void ciSmokeRunsInsideBuildScript();   // D12
    void downloaderCancelQueuesToOwnThread();   // D13
    void p3SmallFixesGuardSourcePatterns();   // D31/D38/D60/D67
    void p3SecondBatchGuardSourcePatterns();  // D25/D27/D45/D48/D63
    void p3ThirdBatchGuardSourcePatterns();   // D22/D23/D26/D29
    void threadUiWrapUpGuardSourcePatterns(); // D24/D28 线程/UI 收尾批
    void f5ProbeFallbackGuardSourcePatterns(); // D30 F5 探针兜底只扫 pyOCD + 短超时
    void debugViewsAutonomyGuardSourcePatterns(); // D32/D33 寄存器清单自治 + 格式 setData 闸门
    void partitionAdjustGuardSourcePatterns();    // D20/D21 分区调整 CMake 证据与摘源边界
    void p3TailGuardSourcePatterns();            // D3/D5/D36 文件名白名单 + 单行块 fail-safe + 分片完整性
    void p3FinalGuardSourcePatterns();           // D34/D40 dock 不自动弹出 + 输出缓冲帽
    void p3LastGuardSourcePatterns();            // D16/D35/D41 F4 寄存器 + 串口重连时序
    void p3RemainingGuardSourcePatterns();       // D10/D44/D49 kit BC + vcvars 报错 + i18n 变体拒绝
    void p3LastTwoGuardSourcePatterns();         // D39/D43 supervisor 解耦 + pack 兜底有界
    void p4FirstBatchGuardSourcePatterns();      // D51/D56/D57/D58/D64/D77 P4 首批量
    void p4SecondBatchGuardSourcePatterns();     // D61/D71/D74/D75/D76/D82 P4 第二批
    void p4ThirdBatchGuardSourcePatterns();      // D53/D59/D62/D66 P4 第三批（B 组）
    void p4FourthBatchGuardSourcePatterns();     // D54/D55 P4 第四批（生成代码健壮性/可读性）
    void v274Air001GuardSourcePatterns();        // v2.74：CM0+/Air001 落地（REG 头重定向/startup 按内核出）
    void v275F7GuardSourcePatterns();            // v2.75：CM7/F7 落地（PWR CR1 VOS/新式 USART/cachel1）
    void v276H7GuardSourcePatterns();            // v2.76：CM7/H7 落地（PWR D3CR VOS0/PLL1 M-N-1 编码/D1-D2-D3CFGR/TXFE）
    void setupVersionSingleSource();             // v2.197：安装器 rc 版本必须从 manifest 单一真源派生
    void v277F0GuardSourcePatterns();            // v2.77：CM0/F0 落地（M0 无 VTOR/AHBENR/ISR-TDR/PLLMUL12/APB1FZ）
    void v278G0GuardSourcePatterns();            // v2.78：CM0+/G0 落地（PLL M-1-N直-R-1/DBG 外设/TXE_TXFNF/APBENR1-2/IOPENR）
    void v279Gd32e23GuardSourcePatterns();       // v2.79：CM23/GD32E23x 落地（GD 宏式/PLLMF=倍频-2/FMC_WS/GPIO_TG/TDATA/M23 布局）
    void v280L5GuardSourcePatterns();            // v2.80：CM33/L5 落地（PLL N直/R半-1/VOS0/两段式5WS/TZ-NS/AHB2ENR/裸TXE/SecureFault）
    void v281U5GuardSourcePatterns();            // v2.81：CM33/U5 落地（PLL1三输出M/N/R-1/VOSR SCALE1/AHB3ENR/LATENCY4+PRFTEN/CFGR1-2/AHB2ENR1）
    void v282H5GuardSourcePatterns();            // v2.82：CM33/H5 落地（M直接写/P输出/HSE3/VCOSEL/VOSCR SCALE0/无PWREN/LATENCY5/PPRE3/AHB2ENR/APB1LENR）
    void v283C0GuardSourcePatterns();            // v2.83：CM0+/C0 落地（无PLL/HSI48直达/SYSDIV-HSIDIV清零/LATENCY_1/IOPENR/APBENR/TXE_TXFNF/USART1 PB6-7 AF0）
    void v284L0GuardSourcePatterns();            // v2.84：CM0+/L0 落地（MSI复位/HSI16÷2×4 PLL查表/双APB PPRE1-2/DBGMCU/APB1ENR-2ENR/裸TXE/USART AF4）
    void v285Gd32f4GuardSourcePatterns();        // v2.85：CM4F/GD32F4 落地（第二份GD宏式/独立RCU_PLL+PMU升压三步/走PLLP/无FMC等待/RCU_AHB1EN/STAT0+共享DATA/AF7）
    void v169Hc32F460ProfileGuardSourcePatterns();  // v2.169：CM4F/HC32F460 落地（第三份HDSC位段式/PLLCFGR同寄存器+MPLLOFF关闭极性/CKSW=101/超高速模式DVS/FLWT/FCG=0供时钟/FSEL直写Func号/PCLK1S@4/BRR商−1）
    void v170Gd32f1x0GuardSourcePatterns();      // v2.170：CM3/GD32F1x0 落地（首个CM3+GD宏式/双主频按前缀分档48M×6-72M×9/APB1一律DIV2/FMC_WS无PFEN/无GPIO_TG走OCTL读改写/USART1=AF2）
    void v172Swm181GuardSourcePatterns();        // v2.172：CM0/SWM181 落地（SWM32首站/内部HRC48M双档/SYS->CLKEN门控/GPIO DATA/FUNMUX UART0/BAUD=clk/16/baud-1/单DATA寄存器）
    void v173Swm181StartupVectorGuard();         // v2.173：SWM181 启动向量专档（保留槽8/9/10 魔数/SRAM_SWITCH=0 匹配16K IRAM/其它M0零影响）
    void v174Swm190GuardSourcePatterns();        // v2.174：SWM190 第二站（CLKEN0/1/ODR/PA0 RX-PA1 TX/BAUD+FRAC/槽10 MEM_CONFIG=0）
    void v175Swm201GuardSourcePatterns();        // v2.175：SWM201 第三站（共用SWM2X1/60M HRC/ODR/func=2/无BAUDEN/槽4..10+12..13全0）
    void v176Swm211GuardSourcePatterns();        // v2.176：SWM211 第四站（共用SWM2X1/60M PLL+PLLLOCK/ROM IAP Flash适应/func=3/BACKUP[3]+PGACR/槽全0）
    void v177Swm260GuardSourcePatterns();        // v2.177：SWM260 M0收官站（CSL独立/48M HRC DBL/直写Flash适应/PORTD func=1/BAUDEN必须有/无FRAC/槽全0）
    void v178Swm320GuardSourcePatterns();        // v2.178：SWM320 首个soft M4（CSL独立/120M PLL+ROM IAP四档/FUNMUX映射/DATA读写合一/BAUDEN必须有）
    void v179Swm341GuardSourcePatterns();        // v2.179：SWM341 首个CM33站（HRC 20M同320分频/ROM IAP三参数五档/BAUD+FRAC无BAUDEN/ODR/启动槽7无SecureFault/CI 41组）
    void v286ErrorCodesGuardSourcePatterns();    // v2.86：M28 统一错误码（domain 唯一数据源/诊断包 error_codes.txt/依赖单向 ide→domain）
    void v287ErrorCodesWiredAtSites();           // v2.87：M28 第二步——5 条核心码挂进报错现场（E001 探针/E002 工具链/E003 pack/E004 资产/E005 超频 15 档案）
    void v288ErrorCodesExpandedSegments();       // v2.88：M28 二期扩段——码表 5→14 条（E010/E011 环境自检、E030-E033 调试服务器、E040-E042 串口挂码）
    void v289ErrorCodesUiOneLiners();            // v2.89：M28 UI 一行式挂码——向导探针/pack 器件/调试页 + OTA 检测槽（errorTag 前缀，tr 字面量不动）
    void v290ErrorCodesDownloadSegment();        // v2.90：M28 三期扩段——E050-E053 下载与资产获取（tool_center/pack_store 六站点挂码）
    void v291ErrorCodesFlashSegment();           // v2.91：M28 四期扩段——E060-E063 烧写与 Flash（mcupack_debug CLI 七站点挂码）
    void v2114AttachStartModeGuard();            // v2.114：M3 attach 三态——startMode 全链路 + F5 attach 不改目标状态接线
    void v2115SpeedKhzGuard();                   // v2.115：M3 适配器速率——speedKhz 五层接线 + 三后端方言
    void v2116FaultDecoderGuard();               // v2.116：M3 Fault 解码——纯解析 domain + CLI --decode-fault 接线
    void v2117CliConnectModeGuard();             // v2.117：CLI --connect 接线——--connect→ProbeOptions→DebugServerRequest→infra 归一化
    void v2118EnsureLoadedGuard();               // v2.118：修复 ensureLoaded 裸 return——幂等守卫 + 真读盘，disabledReason 不再恒报空 json
    void v2119WriteResultGuard();                // v2.119：write 返回值接线——两处 QSaveFile::write 短写检查 + writeDebugBack 接 error 可见
    void v2120AttachCliChainGuard();             // v2.120：attach CLI 链——--attach→ProbeOptions→GdbSessionOptions→截断判据→RC 命令行
    void v2123PeripheralsSessionIsolationGuard(); // v2.123：A13 外设面板多会话隔离——engine→panel 映射替代全局单例 + 排队存名
    void v2124RegenBackfillGuard();                // v2.124：M4-1 回填字段对称 + USER CODE 保护区接线
    void v2126ReleaseSizeVariantGuard();           // v2.126：M4-4 release-size 变体随 nano 探测出没
    void f71ReleaseOptimizationGuard();            // F7-1：优化等级由 MCU_OPT_LEVEL 唯一决定（release-size 的 -Os 不再被 -O3 覆盖）
    void f72CiGateDocGuard();                      // F7-2：CI 门禁注释口径与实际用例数一致（23/19 陈旧值不得复活）
    void f81HseFallbackFlagGuard();                // F8-1：五个 ST 家族 HSE 起振失败分支必须置降级标志（+ host_sim 场景 C）
    void v2151VersionSingleSourceGuard();          // 箱4：插件版本唯一真源=McuPack.json，kPluginVersion 必须消费注入宏（手写字面量双源漂移不得复活）
    void v2160TargetOrderingCodeGuard();          // v2.160：CLI --target 订购型号归一化须复用 App::DeviceResolver（M38 唯一事实源），接线不得拆
    void v2162OtaLogDecodeGuard();                // v2.162：OTA 对话框日志解码须用 decodeProcessOutput（UTF-8 优先），fromLocal8Bit 硬解不得复活
    void v2163F5RunAfterFlashWired();             // v2.163：F5 复位运行真接线（breakOnMain 关/OpenOCD 分派/方言尾追）+ freeze 复选框清零
    void v2164OpenOcdRunAfterFlashOpen();         // v2.164：OpenOCD F5 复位运行放开（分派删除/复位停住后缀）
    void v2165VendorIncludeSystem();             // v2.165：M51 include/vendor 进 SYSTEM 块（分类承接/往返回读）
    void v2166UiThemeSemanticColors();           // v2.166：M41-① UI 状态色走 uiTheme（禁硬编码 hex）
    void v2127BoardPresetGuard();                  // v2.127：M4-3 板级预设三件套（数据表/UI/CLI）
    void v2125RegenerateChainGuard();              // v2.125：再生成三段式 + diff + CLI + IDE 接线
    void c2AutoResumeSettingGuard();             // C2：autoResumeAfterArm 设置页接线（键统一/复选框/实时读）
    void c1InfraStringsI18n();                   // C1：infra 用户可见文案走 Tr::tr（中文 QStringLiteral 清零）
    void c1AppStringsI18n();                     // R-P2：app 层用户可见文案走 Tr::tr（豁免 renderer 落盘内容）
    void f9InfraAuditGuard();                    // F9 轮：进程回收/家族映射/信号顺序/可选出参/启动收尸
    void f10SvdDedupGuard();                     // F10 轮：SVD 截断补收分支与正常闭合共用去重
    void f11UsecasesAuditGuard();                // F11 轮：CMake 块扫描/layout 同步/几何与头校验
    void f12CliAuditGuard();                     // F12 轮：CLI 数值出参消费/缺值诊断
    void f13IdeAuditGuard();                     // F13 轮：RC 字段级写回/兄弟同步/SVD 判空

private:
    QString repoRoot() const;
    void expectClean(const Rule &rule);
};

QString TestLayering::repoRoot() const
{
    // v2.109 D2-L：统一走 tests/repo_root.h 的共享定位（此前写死 ../..，
    // exe 挪位置就失效；共享版以 tests/data 夹具为锚逐级上溯）
    return mcupackRepoRoot();
}

void TestLayering::expectClean(const Rule &rule)
{
    const QStringList hits = scanLayer(repoRoot(), rule);
    if (!hits.isEmpty()) {
        qWarning().noquote() << QStringLiteral("%1 层出现了不该有的 include：").arg(rule.layer);
        for (const QString &h : hits)
            qWarning().noquote() << "  " << h;
        qWarning().noquote() << "  原因：" << rule.why;
    }
    QVERIFY2(hits.isEmpty(), qPrintable(QStringLiteral("%1 违反分层：%2 处")
                                           .arg(rule.layer).arg(hits.size())));
}

void TestLayering::domainStaysPure()
{
    // 领域层：只认 CMSIS/PDSC 与 Qt Core 的值类型，不认界面也不认 IDE
    expectClean({ "domain", {"QtWidgets/", "coreplugin/", "projectexplorer/"},
                  "领域层要能脱离 UI 单测，所以不能碰任何界面类型" });
}

void TestLayering::infraStaysOffUiAndIde()
{
    expectClean({ "infra", {"QtWidgets/", "coreplugin/", "projectexplorer/"},
                  "infra 是进程/文件/网络这一档，不该知道怎么画窗口" });
}

void TestLayering::appStaysOffUiAndIde()
{
    expectClean({ "app", {"QtWidgets/", "coreplugin/", "projectexplorer/"},
                  "用例层不该认识 IDE 类型，否则同一段编排没法脱离 IDE 复跑" });
}

void TestLayering::uiStaysOffIde()
{
    // 曾经有 3 处：设置页 IOptionsPage、向导工厂 BaseFileWizardFactory
    // 它们现在都在 ide/ 里，ui 只剩纯 Qt Widgets
    expectClean({ "ui", {"coreplugin/", "projectexplorer/", "extensionsystem/"},
                  "§5.1：IDE 类型只许出现在 ide/；ui 不得反向依赖" });
}

void TestLayering::uiUsesNoRawSettingsApi()
{
    // 页面里出现 QSettings 的键名，就意味着绕过 SettingsStore——这条纪律一直写在注释里
    expectClean({ "ui", {"QSettings"}, "设置只经 App::SettingsStore，页面里不该出现键名" });
}

void TestLayering::sideLayersExist()
{
    // 防止"目录被清空所以扫描 0 违规"这种假绿
    const QString root = repoRoot();
    for (const QString &sub : {QStringLiteral("src/domain"), QStringLiteral("src/infra"),
                               QStringLiteral("src/app"), QStringLiteral("src/ui"),
                               QStringLiteral("src/ide")}) {
        QVERIFY2(QDir(root + QLatin1Char('/') + sub).exists(), qPrintable(sub));
    }
    // ui 下至少要扫到设置页与向导页，否则上面的"零违规"没有意义
    QStringList found;
    QDirIterator it(root + QStringLiteral("/src/ui"), {QStringLiteral("*.cpp")}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext())
        found << it.next();
    QVERIFY2(found.size() >= 5, qPrintable(QStringLiteral("ui 只扫到 %1 个 cpp").arg(found.size())));
}


void TestLayering::noGodClasses()
{
    // §5.4 第 1 条：一个类 > 12 个公有方法必须先拆再合。
    // 白名单故意留空。真需要例外时，加进这个 map 并写清"为什么它是聚合根"——
    // 而不是像 SettingsStore 那样先长到 76 个、再回头讨论要不要算。
    static const QHash<QString, QString> allowed;
    constexpr int kMaxPublicMethods = 12;

    QList<ClassBody> offenders;
    for (const ClassBody &c : scanClassBodies(repoRoot())) {
        if (c.publicMethods > kMaxPublicMethods && !allowed.contains(c.name))
            offenders << c;
    }
    if (!offenders.isEmpty()) {
        qWarning().noquote() << QStringLiteral("以下类的公有方法超过 %1 个：").arg(kMaxPublicMethods);
        for (const ClassBody &c : offenders)
            qWarning().noquote()
                << QStringLiteral("  %1  %2  %3 个").arg(c.file, c.name).arg(c.publicMethods);
        qWarning().noquote() << QStringLiteral(
            "  拆法参考 v2.33 的 SettingsStore：一组字段一个值对象 + read/write 两个入口。");
    }
    QVERIFY2(offenders.isEmpty(),
             qPrintable(QStringLiteral("有 %1 个类的公有方法超过 %2 个")
                            .arg(offenders.size()).arg(kMaxPublicMethods)));
}

void TestLayering::noGiantFunctions()
{
    // §4.3：函数体 ≤ 120 行。白名单双向校验——违规集 ⊆ 基线（不许新增），
    // 基线 ⊆ 违规集（拆好了必须把条目删掉）：只许减不许增。
    constexpr int kMaxFunctionLines = 120;
    const QString root = repoRoot();

    QHash<QString, int> offenders;      // key = 文件::名字，重载取最大值
    for (const LongFunction &fn : scanLongFunctions(root)) {
        const QString key = fn.file + QStringLiteral("::") + fn.name;
        offenders.insert(key, qMax(offenders.value(key), fn.lines));
    }

    const QJsonObject allowed = loadLayeringBaseline(root)
                                    .value(QStringLiteral("functions")).toObject();
    QSet<QString> allowedKeys;
    for (auto it = allowed.begin(); it != allowed.end(); ++it)
        allowedKeys.insert(it.key());

    QStringList novel, stale;
    for (auto it = offenders.cbegin(); it != offenders.cend(); ++it)
        if (!allowedKeys.contains(it.key()))
            novel << QStringLiteral("  %1（%2 行）").arg(it.key()).arg(it.value());
    for (const QString &k : allowedKeys)
        if (!offenders.contains(k))
            stale << QStringLiteral("  %1").arg(k);

    if (!novel.isEmpty()) {
        qWarning().noquote() << QStringLiteral("以下函数超过 %1 行且不在基线（不许新增，先拆再合）：")
                                    .arg(kMaxFunctionLines);
        for (const QString &s : novel)
            qWarning().noquote() << s;
    }
    if (!stale.isEmpty()) {
        qWarning().noquote() << QStringLiteral("基线里这些条目已过期（函数已拆好，请从 layering_baseline.json 删除）：");
        for (const QString &s : stale)
            qWarning().noquote() << s;
    }
    QVERIFY2(novel.isEmpty() && stale.isEmpty(),
             qPrintable(QStringLiteral("函数长度护栏不同步：%1 个新增、%2 条过期")
                            .arg(novel.size()).arg(stale.size())));
}

void TestLayering::noGiantFiles()
{
    // §4.3：文件 ≤ 800 行。同一条双向纪律：基线只许减不许增。
    constexpr int kMaxFileLines = 800;
    const QString root = repoRoot();

    QHash<QString, int> offenders;
    QDirIterator it(root + QStringLiteral("/src"),
                    {QStringLiteral("*.h"), QStringLiteral("*.cpp")}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        QFile f(it.next());
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        const int lines = int(QString::fromUtf8(f.readAll()).count(QLatin1Char('\n'))) + 1;
        offenders.insert(QDir(root).relativeFilePath(it.filePath()), lines);
    }

    const QJsonObject allowed = loadLayeringBaseline(root)
                                    .value(QStringLiteral("files")).toObject();
    QSet<QString> allowedKeys;
    for (auto it = allowed.begin(); it != allowed.end(); ++it)
        allowedKeys.insert(it.key());

    QStringList novel, stale;
    for (auto it = offenders.cbegin(); it != offenders.cend(); ++it)
        if (it.value() > kMaxFileLines && !allowedKeys.contains(it.key()))
            novel << QStringLiteral("  %1（%2 行）").arg(it.key()).arg(it.value());
    for (const QString &k : allowedKeys)
        if (!offenders.contains(k) || offenders.value(k) <= kMaxFileLines)
            stale << QStringLiteral("  %1").arg(k);

    if (!novel.isEmpty()) {
        qWarning().noquote() << QStringLiteral("以下文件超过 %1 行且不在基线（不许新增，先拆再合）：")
                                    .arg(kMaxFileLines);
        for (const QString &s : novel)
            qWarning().noquote() << s;
    }
    if (!stale.isEmpty()) {
        qWarning().noquote() << QStringLiteral("基线里这些条目已过期（文件已拆好，请从 layering_baseline.json 删除）：");
        for (const QString &s : stale)
            qWarning().noquote() << s;
    }
    QVERIFY2(novel.isEmpty() && stale.isEmpty(),
             qPrintable(QStringLiteral("文件长度护栏不同步：%1 个新增、%2 条过期")
                            .arg(novel.size()).arg(stale.size())));
}

void TestLayering::generatedTestsStaySemantic()
{
    // §4.3：生成文本测试的"语义断言"占比 ≥ 80%（分阶段提升）。
    // 只告警不阻塞：先锁趋势。逐字节全等的 golden 断言会让任何模板重构大面积变红，
    // 语义断言（contains/count/字段级取值）才是模板演进的安全网。
    // 口径：断言行 = 含 QCOMPARE(/QVERIFY(/QVERIFY2( 的行；
    // golden 候选 = 断言行里出现 ≥ 60 字符的连续字符串字面量（整文件 golden 的形状）。
    constexpr int kMinRatio = 80;           // 百分比
    constexpr int kGoldenLiteralLen = 60;
    constexpr int kMinSample = 200;         // 样本量下限，防止文件改名后静默归零

    int assertionLines = 0;
    int goldenCandidates = 0;
    const QStringList files{QStringLiteral("tests/test_generator.cpp"),
                            QStringLiteral("tests/test_renderer.cpp")};
    for (const QString &rel : files) {
        QFile f(repoRoot() + QLatin1Char('/') + rel);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), qPrintable(rel));
        const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
        for (const QString &line : lines) {
            if (!line.contains(QStringLiteral("QCOMPARE("))
                && !line.contains(QStringLiteral("QVERIFY2("))
                && !line.contains(QStringLiteral("QVERIFY(")))
                continue;
            ++assertionLines;
            if (longestStringLiteral(line) >= kGoldenLiteralLen)
                ++goldenCandidates;
        }
    }

    QVERIFY2(assertionLines >= kMinSample,
             qPrintable(QStringLiteral("生成测试断言样本只有 %1 行（< %2），护栏失效")
                            .arg(assertionLines).arg(kMinSample)));

    const int semantic = assertionLines - goldenCandidates;
    const int ratio = assertionLines > 0 ? semantic * 100 / assertionLines : 0;
    qWarning().noquote() << QStringLiteral(
        "生成测试语义断言占比：%1/%2 = %3%%（目标 ≥%4%%，golden 候选 %5 条）")
        .arg(semantic).arg(assertionLines).arg(ratio).arg(kMinRatio).arg(goldenCandidates);
    if (ratio < kMinRatio) {
        qWarning().noquote() << QStringLiteral(
            "语义断言占比低于 %1%%——新增断言请优先 contains/count/字段级取值，"
            "别整文件逐字节比对（golden 改名 tests/test_generator.cpp 也要跟上）。").arg(kMinRatio);
    }
}

void TestLayering::pluginEntryStaysAssemblyOnly()
{
    // §5.4 规则 5。这条以前只写在注释里，于是 mcupackplugin.cpp 一路长到 271 行：
    // 里面有结果文案拼接、QMessageBox 图标分支、QFileDialog，还有两个 worker 线程的编排。
    // 现在这些都在 ide/menu_actions + app/pack_report + app/use_cases/run_selfcheck，
    // 入口只 new + register；谁把它们写回来，这条会红。
    static const QStringList forbidden{
        QStringLiteral("QMessageBox"), QStringLiteral("QFileDialog"),
        QStringLiteral("EnvironmentCheckTask"), QStringLiteral("PackParseTask"),
        QStringLiteral("setOverrideCursor"), QStringLiteral("QFileDialog::")};

    QFile f(repoRoot() + QStringLiteral("/src/mcupackplugin.cpp"));
    QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到插件入口文件");
    const QStringList raw = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));

    QStringList hits;
    for (int i = 0; i < raw.size(); ++i) {
        const QString line = stripCommentsAndStrings(raw.at(i));
        for (const QString &bad : forbidden) {
            if (line.contains(bad)) {
                hits << QStringLiteral("src/mcupackplugin.cpp:%1  %2").arg(i + 1).arg(raw.at(i).trimmed());
                break;
            }
        }
    }
    if (!hits.isEmpty()) {
        qWarning().noquote() << "插件入口出现了业务/呈现代码：";
        for (const QString &h : hits)
            qWarning().noquote() << "  " << h;
        qWarning().noquote() << "  规则 5：入口只组装。菜单动作放 ide/menu_actions，文案放 app 的纯函数。";
    }
    QVERIFY2(hits.isEmpty(), qPrintable(QStringLiteral("入口越界 %1 处").arg(hits.size())));

    // 另一头：入口不该自己起线程（两个 worker 的编排在 MenuActions 里）
    QVERIFY2(!stripCommentsAndStrings(raw.join(QLatin1Char('\n')))
                  .contains(QStringLiteral("new QThread")),
             "插件入口不该自己起 QThread");
}

void TestLayering::generatorStartsNoProcess()
{
    // A9（2026-11-18）：生成器只消费调用方给的工具链报告。谁把同步探测 / 进程
    // 调用写回 render 路径，这里立刻红——避免"向导卡死数十秒"回归。
    static const QStringList forbidden{
        QStringLiteral("QProcess"), QStringLiteral("ToolchainProbe::probe"),
        QStringLiteral("waitForFinished"), QStringLiteral("waitForStarted")};

    // v2.112：生成器拆三 TU，负向断言必须联合扫描，漏一个文件就形同虚设
    QString allCode;
    for (const QString &rel : {QStringLiteral("/src/app/project_generator.cpp"),
                               QStringLiteral("/src/app/project_generator_assets.cpp"),
                               QStringLiteral("/src/app/project_generator_plan.cpp")}) {
        QFile f(repoRoot() + rel);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到生成器源码");
        allCode += QString::fromUtf8(f.readAll());
    }
    const QString code = stripCommentsAndStrings(
        allCode.replace(QStringLiteral("\r\n"), QStringLiteral("\n")));
    QStringList hits;
    for (const QString &bad : forbidden) {
        if (code.contains(bad))
            hits << bad;
    }
    QVERIFY2(hits.isEmpty(), qPrintable(QStringLiteral(
                                 "生成器不该起进程/同步探测，命中：%1")
                                            .arg(hits.join(QStringLiteral(", ")))));
}

void TestLayering::kitSetupAdoptionIsBounded()
{
    // A15/A16（2026-11-18）：IDE 接管的两个无边界行为要有源码级护栏——
    // 不能退回「删光所有 BC」，也不能退回「解析中无限 200 ms 重投」。
    QFile f(repoRoot() + QStringLiteral("/src/ide/kit_setup/mcu_kit_setup.cpp"));
    QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 kit 接管源码");
    const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));

    QVERIFY2(!code.contains(QStringLiteral(
                 "const QList<BuildConfiguration *> stale = target->buildConfigurations();")),
             "A15：不能无差别清空 target 的全部构建配置（用户自定义 BC 会丢）");
    QVERIFY2(code.contains(QStringLiteral("id.endsWith(QStringLiteral(\".\") + name)")),
             "A15：只应移除 id 带 preset 后缀的插件生成物");

    QVERIFY2(code.contains(QStringLiteral("waitedMs >= kMaxWaitMs")),
             "A16：解析等待必须有上限判断");
    QVERIFY2(code.contains(QStringLiteral("kMaxWaitMs = 15000")),
             "A16：解析等待上限应明确写在源码里");
}

void TestLayering::aria2CliFallbackCutsRpcTraffic()
{
    // D11（2026-11-18）：RPC→CLI 降级后，RPC 侧一切残留（500ms tellStatus 轮询
    // 定时器、gid、addUri 300ms 重试链）必须被斩断——否则残留轮询对已死的 RPC
    // 端点继续打，~5s 后 m_pollTries>10 触发 rpcFailed → stopProcess() 杀死
    // 刚起步的健康 CLI 下载，调用方再回退 QtDownloader 重下。
    QFile f(repoRoot() + QStringLiteral("/src/infra/net/aria2_downloader.cpp"));
    QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 aria2 下载器源码");
    const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));

    // ① 转 CLI 时停轮询定时器、清 gid（pollStatus 的 gid 空守卫随之生效）
    QVERIFY2(code.contains(QStringLiteral("m_pollTimer->stop()")),
             "D11：startCli 必须停掉 tellStatus 轮询定时器");
    QVERIFY2(code.contains(QStringLiteral("m_pollTimer->deleteLater()")),
             "D11：轮询定时器要释放，防复用泄漏");
    QVERIFY2(code.contains(QStringLiteral("m_gid.clear()")),
             "D11：转 CLI 必须清 gid（残留轮询的守卫与在途回复都靠它）");

    // ② rpcCall 入口与在途回复都要有 m_cliMode 闸门（addUri 重试链 / 残留轮询静默）
    QVERIFY2(code.contains(QStringLiteral("if (m_done || !m_running || m_cliMode)")),
             "D11：rpcCall 入口必须拒掉 CLI 模式下的 RPC 流量");
    // R14：锚代码语句而不是锚注释——注释会漂移/被改写，语句不会。
    // 在途回复的丢弃点 = finished 槽里 deleteLater 之后紧跟同一闸门
    QVERIFY2(code.contains(QStringLiteral(
                 "reply->deleteLater();\n"
                 "        if (m_done || !m_running || m_cliMode)")),
             "D11：在途回复也要丢弃（CLI 模式下 RPC 响应不得再驱动状态机）");

    // ③ download() 复位要清旧轮询定时器，避免上一轮残留与新定时器双轮询
    QVERIFY2(code.contains(QStringLiteral("m_pollTimer = nullptr")),
             "D11：轮询定时器句柄必须复位");
}

void TestLayering::windowLogOpensPerAppendWithRotation()
{
    // D9（2026-11-18）：appendWindowLog 不能再持有函数级 static QFile 写句柄——
    // 诊断导出因共享冲突永远缺这份日志、双开 QtC 第二实例写不进、无轮转。
    // v2.110 M2：appendWindowLog 拆到 peripherals_window_log.cpp，断言随内容搬家
    QFile f(repoRoot() + QStringLiteral("/src/ide/peripherals_window_log.cpp"));
    QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到窗口日志源码");
    const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));

    QVERIFY2(!code.contains(QStringLiteral("static QFile logFile")),
             "D9：appendWindowLog 不得持有 static QFile 长期写句柄");
    QVERIFY2(code.contains(QStringLiteral("QIODevice::Append")),
             "D9：日志写入须走 open-append-close");
    QVERIFY2(code.contains(QStringLiteral("kWindowLogMaxBytes")),
             "D9：日志须有轮转上限");
}

void TestLayering::ciSmokeRunsInsideBuildScript()
{
    // D12（2026-11-18）：CI 冒烟（mcupack_packs 列夹具 pack）必须在 build.ps1
    // 进程内跑——Qt DLL 的 PATH 只注入在该进程，脚本退出即消失；放回 yml 父
    // shell 直接跑会因加载不到 Qt6.dll 0xC0000135 恒红。
    // D2-M6：.workflow/ 是隐藏的辅助目录（打包分发/只拷 src 时可能不存在），
    // 缺席时跳过对 yml 的检查——build.ps1 在仓库根必在，仍照常守
    QFile yml(repoRoot() + QStringLiteral("/.workflow/MasterPipeline.yml"));
    if (yml.exists()) {
        QVERIFY2(yml.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 MasterPipeline.yml");
        const QString pipeline = QString::fromUtf8(yml.readAll());
        QVERIFY2(!pipeline.contains(QStringLiteral("mcupack_packs.exe")),
                 "D12：MasterPipeline.yml 父 shell 不得直接跑 mcupack_packs.exe（Qt PATH 不在）");
    }

    QFile ps1(repoRoot() + QStringLiteral("/build.ps1"));
    QVERIFY2(ps1.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 build.ps1");
    const QString script = QString::fromUtf8(ps1.readAll());
    QVERIFY2(script.contains(QStringLiteral("mcupack_packs")),
             "D12：冒烟必须并入 build.ps1 -Test（该进程内 PATH 已注入 Qt bin）");
}

void TestLayering::downloaderCancelQueuesToOwnThread()
{
    // D13（2026-11-18）：两个下载器的头文件都宣称「cancel() 可从其它线程调用」，
    // 实现却直接在调用线程 abort()/terminate()/kill()——QObject 方法不许异线程
    // 直接调。契约要兑现：标志原子写 + invokeMethod(QueuedConnection) 回所属线程。
    for (const QString &rel : { QStringLiteral("/src/infra/net/pack_downloader.h"),
                                QStringLiteral("/src/infra/net/aria2_downloader.h") }) {
        QFile f(repoRoot() + rel);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), qPrintable(QStringLiteral("读不到 ") + rel));
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("std::atomic_bool m_cancelRequested")),
                 "D13：取消标志必须原子化（跨线程写、所属线程读）");
    }
    for (const QString &rel : { QStringLiteral("/src/infra/net/pack_downloader.cpp"),
                                QStringLiteral("/src/infra/net/aria2_downloader.cpp") }) {
        QFile f(repoRoot() + rel);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), qPrintable(QStringLiteral("读不到 ") + rel));
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("QMetaObject::invokeMethod(this,")),
                 "D13：cancel() 必须把 QObject 操作排队回所属线程");
        QVERIFY2(code.contains(QStringLiteral("void ") + (rel.contains(QStringLiteral("pack"))
                                                               ? QStringLiteral("PackDownloader")
                                                               : QStringLiteral("Aria2Downloader"))
                                + QStringLiteral("::cancelNow()")),
                 "D13：真正执行取消的 cancelNow 必须在所属线程跑");
    }
}

void TestLayering::p3SmallFixesGuardSourcePatterns()
{
    // D31：DebugViewWidget::bind 换 model 必须显式断开旧挂钩（防旧引擎未销毁
    // 就切会话时 stale 连接把 expandSaved 作用到新 model 上）
    {
        QFile f(repoRoot() + QStringLiteral("/src/ide/debug_views.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 debug_views.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("QObject::disconnect(c);")),
                 "D31：bind 换 model 时必须显式断开旧连接句柄");
        QVERIFY2(!code.contains(QStringLiteral("auto *ticks = new int(0);")),
                 "D67：hideTimer 计数不得用裸 new int（无人释放，每次 F5 泄漏）");
        QVERIFY2(code.contains(QStringLiteral("setProperty(\"hideTicks\"")),
                 "D67：计数必须挂在有父对象的 hideTimer 上（随会话销毁）");
    }
    // D60：单连接累计随新 attempt 复位（陈旧值会误触 sizeCap 提前 abort）
    {
        QFile f(repoRoot() + QStringLiteral("/src/infra/net/pack_downloader.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 pack_downloader.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("m_received = 0;\n    discardSingleFile();\n    singleAttempt();")),
                 "D60：startAttempt 必须复位 m_received");
        QVERIFY2(code.contains(QStringLiteral("void PackDownloader::retrySingleAfterDual")),
                 "D60：回退单连接路径存在（其 m_received 复位已核）");
    }
    // D38：aria2 CLI 成功分支必须有 maxBytes 复核（与 RPC complete 分支同款）
    {
        QFile f(repoRoot() + QStringLiteral("/src/infra/net/aria2_downloader.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 aria2_downloader.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("D38：CLI 成功分支补 maxBytes 复核")),
                 "D38：CLI finished 分支必须补 maxBytes 复核");
    }
}

void TestLayering::p3SecondBatchGuardSourcePatterns()
{
    // D25：升级前提证据（partitions.c）读失败/解析失败必须拦停，不得吞错走错升级路径
    {
        QFile f(repoRoot()
                + QStringLiteral("/src/app/use_cases/upgrade_project_structure.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 upgrade_project_structure.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("D25：读失败/解析失败不再吞错")),
                 "D25：partitions.c 证据失败必须 fail-safe 拦停");
    }
    // D27：tool_center 查询的嵌套 EventLoop 必须 QueuedConnection（finished 可能
    // 同步发出，直接连接 quit 在 exec() 前调用而失效 → 永不退出）
    {
        QFile f(repoRoot() + QStringLiteral("/src/ui/tool_center_dialog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 tool_center_dialog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("D27：finished 可能同步发出")),
                 "D27：queryLatest 的 finished 必须带 QueuedConnection（防同步发出致挂死）");
    }
    // D45/D48：测试基建——PATH 改动必须 scope-guard 兜底恢复；源码不得残留
    // 开发机盘符硬编码
    {
        QFile f(repoRoot() + QStringLiteral("/tests/test_generator.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 test_generator.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("qScopeGuard([savedPath]")),
                 "D45：PATH 清空必须用 qScopeGuard 兜底恢复（QVERIFY 提前 return 不漏）");
    }
    {
        static const char *kTestFiles[] = {"/tests/test_usecases.cpp",
                                           "/tests/test_generator.cpp",
                                           "/tests/test_pack_locator.cpp",
                                           "/tests/test_packstore.cpp",
                                           "/tests/test_upgrade_dialog.cpp",
                                           "/tests/test_ota_dialog.cpp"};
        for (const char *rel : kTestFiles) {
            QFile f(repoRoot() + QLatin1String(rel));
            QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                     qPrintable(QStringLiteral("读不到 ") + QLatin1String(rel)));
            const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
            QVERIFY2(!code.contains(QStringLiteral("E:/work/mcuPlugin")),
                     qPrintable(QStringLiteral("D48：") + QLatin1String(rel)
                                + QStringLiteral(" 不得残留开发机盘符硬编码")));
        }
    }
    // D63：KB 粒度页面载入非整 KB 存档必须明示缩界（不得静默截断）
    {
        QFile f(repoRoot() + QStringLiteral("/src/ui/wizard/partition_page.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 partition_page.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("D63：历史存档可能")),
                 "D63：loadLayout 必须记录非整 KB 分区并在状态行明示缩界");
    }
}

void TestLayering::p3ThirdBatchGuardSourcePatterns()
{
    // D22：SVD 数值解码必须支持 0b/# 与 k/m 缩放（旧实现静默返 0 无提示）
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/numeric_decode.h"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 numeric_decode.h");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("decodeSvdNumber")),
                 "D22：SVD 数值解码器必须下沉 domain（可直测）");
        QVERIFY2(code.contains(QStringLiteral("endsWith(QLatin1Char('k')")),
                 "D22：必须支持 k/m 缩放后缀");
        QVERIFY2(code.contains(QStringLiteral("startsWith(QLatin1String(\"0b\")")),
                 "D22：必须支持二进制 0b/# 形态");
    }
    // D23：PackStoreTask 必须响应 requestInterruption（下载轮询打断 + 前后出口），
    // 析构停线程不再依赖 terminate 强杀 QEventLoop 线程
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/pack_store_task.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 pack_store_task.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        const int count = code.count(QStringLiteral("isInterruptionRequested"));
        QVERIFY2(count >= 4,
                 qPrintable(QStringLiteral("D23：run() 至少 4 处响应中断（轮询+三个出口），当前 %1").arg(count)));
        QVERIFY2(code.contains(QStringLiteral("stopPoll")),
                 "D23：下载等待必须由 worker 事件循环内轮询打断");
    }
    // D26：OTA 开始更新必须校验工程目录时效（防跨工程错地址烧写）
    {
        QFile f(repoRoot() + QStringLiteral("/src/ui/ota_update_dialog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 ota_update_dialog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("m_detectedDir")),
                 "D26：必须快照检测时工程目录并在 startUpdate 比对");
    }
    // D29：启动镜像下拉改/删行后必须回退首项，不得留 -1 空键写进布局
    {
        QFile f(repoRoot() + QStringLiteral("/src/ui/wizard/partition_page.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 partition_page.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("D29：改过名/删过行后旧名找不回")),
                 "D29：refreshActiveCombo 必须有回退首项兜底");
    }
}

void TestLayering::threadUiWrapUpGuardSourcePatterns()
{
    // D28：安装运行中关闭必须走「确认取消 → requestInterruption → 任务体面退出
    // → onTaskFinished 收尾后关闭」，不得直接 reject 析构强停（finished 收尾
    // 丢失、packsChanged 不发），且用户取消 ≠ 安装失败（cancelled 区分）
    {
        QFile f(repoRoot() + QStringLiteral("/src/ui/pack_store_dialog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 pack_store_dialog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("PackStoreDialog::reject()")),
                 "D28：必须重写 reject()（关闭按钮/Esc/X 全走这里）");
        QVERIFY2(code.contains(QStringLiteral("requestInterruption")),
                 "D28：任务运行中关闭必须 requestInterruption 体面取消，不得析构强停");
        QVERIFY2(code.contains(QStringLiteral("m_closePending")),
                 "D28：取消后关闭必须挂起（m_closePending），收尾在 onTaskFinished");
        QVERIFY2(code.contains(QStringLiteral("PackStoreDialog::onTaskFinished")),
                 "D28：finished 收尾必须独立成 onTaskFinished（含取消路径）");
    }
    {
        QFile f(repoRoot() + QStringLiteral("/src/ui/pack_store_dialog.h"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 pack_store_dialog.h");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("void reject() override")),
                 "D28：reject 必须以 override 声明（覆盖 Esc/X 等所有关闭路径）");
    }
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/pack_store_task.h"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 pack_store_task.h");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("bool cancelled() const")),
                 "D28：任务必须暴露 cancelled()，对话框据此不把取消当失败弹框");
    }
    // D24：并发安装不得互踩——登记读改写全程持锁；缓存文件名唯一化防同名
    // 两个任务写同一路径（sha256 对半截文件计算）
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/installed_packs.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 installed_packs.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("QLockFile")),
                 "D24：upsert 读改写必须持 QLockFile，防并发后写覆盖前写");
    }
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/pack_store_task.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 pack_store_task.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("QUuid::createUuid")),
                 "D24：下载缓存文件名必须 UUID 唯一化，防并发同名互踩");
        QVERIFY2(code.contains(QStringLiteral("m_cancelled = true")),
                 "D28：run() 取消出口必须置位 m_cancelled（三处出口同步）");
    }
}

void TestLayering::f5ProbeFallbackGuardSourcePatterns()
{
    // D30：pyOCD 全芯片擦除的探针兜底在 F5 调用栈（UI 线程）同步跑——
    // 不得用 scanAll()（pyocd+J-Link 两后端 × 20s = 最坏冻 UI 40s），
    // 必须过滤成只扫 pyOCD，且该后端超时必须短于默认 20000
    {
        // B1-3（v2.149）：F5 探针兜底逻辑已拆到 mcurundebugrecipe.cpp，两文件拼接检查
        QString code;
        for (const QString &rel : {QStringLiteral("/src/ide/mcurunconfigurationfactory.cpp"),
                                   QStringLiteral("/src/ide/mcurundebugrecipe.cpp")}) {
            QFile f(repoRoot() + rel);
            QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                     qPrintable(QStringLiteral("读不到 %1").arg(rel)));
            code += QString::fromUtf8(f.readAll())
                        .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        }
        QVERIFY2(!code.contains(QStringLiteral("detector.scanAll()")),
                 "D30：F5 调用栈禁止 scanAll() 全后端同步扫描（J-Link 与 uid 兜底无关）");
        QVERIFY2(code.contains(QStringLiteral("b.kind != Infra::ProbeKind::PyOcd")),
                 "D30：探针兜底必须过滤成只扫 pyOCD 后端");
        QVERIFY2(code.contains(QStringLiteral("timeoutMs = 8000")),
                 "D30：F5 探针兜底超时必须收到 8s（默认 20s 是给设置页显式诊断的）");
    }
}

void TestLayering::debugViewsAutonomyGuardSourcePatterns()
{
    // D32：寄存器视图的清单必须跟当前工程 -mcpu 自治——dock 跨会话常驻，
    // 已有 widget 不得直接跳过，cpu 变了要就地重建（updateCpu）
    {
        QFile f(repoRoot() + QStringLiteral("/src/ide/debug_views.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 debug_views.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("void updateCpu(const QString &cpu)")),
                 "D32：RegistersViewWidget 必须有 updateCpu（跨会话 cpu 自治）");
        QVERIFY2(code.contains(QStringLiteral("regs->updateCpu(cpu)")),
                 "D32：createDebugViews 复用 dock 时必须调 updateCpu");
        QVERIFY2(code.contains(QStringLiteral("qobject_cast<RegistersViewWidget *>(existing)")),
                 "D32：复用分支必须 qobject_cast 判别寄存器视图，其它已有内容照常跳过");
    }
    // D33：hex/dec 全局切换不得对格式已一致的行 setData（每行 setData = 一次
    // gdb updateLocals 往返）
    {
        QFile f(repoRoot() + QStringLiteral("/src/ide/peripherals_panel.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 peripherals_panel.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("current.toInt() == format")),
                 "D33：applyGlobalValueFormat 必须先比对现有格式再 setData");
    }
}

void TestLayering::partitionAdjustGuardSourcePatterns()
{
    // D20：CMakeLists 读取失败必须 fail-safe 拦停（空串 ≠ "没有"），不得让
    // cmakeMissingRt/cmakeStaleRt 以静默 false 跳过参数区跃迁补丁
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/use_cases/adjust_partitions.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 adjust_partitions.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(
                     QStringLiteral("readTextFile(projectDir + QStringLiteral(\"/CMakeLists.txt\"), &cmakeReadError)")),
                 "D20：CMakeLists.txt 读取必须带 err 出参");
        QVERIFY2(!code.contains(
                     QStringLiteral("readTextFile(projectDir + QStringLiteral(\"/CMakeLists.txt\"), nullptr)")),
                 "D20：CMakeLists.txt 读取禁止传 nullptr 吞错");
        // D21：摘源行必须限定在 add_executable(${PROJECT_NAME} 块内，块外行不碰
        QVERIFY2(code.contains(QStringLiteral("removeSourcesFromSingleCMake")),
                 "D21：removeSourcesFromSingleCMake 必须存在");
        const int fnAt = code.indexOf(QStringLiteral(
            "QString removeSourcesFromSingleCMake(const QString &cmakeText"));
        QVERIFY2(fnAt >= 0, "D21：找不到 removeSourcesFromSingleCMake 定义");
        const QString fn = code.mid(fnAt);
        QVERIFY2(fn.contains(QStringLiteral("add_executable(${PROJECT_NAME}")),
                 "D21：摘源必须先定位 add_executable(${PROJECT_NAME} 块");
    }
    // D2：外设尾注必须按模板类型选分支（F1 三字段全非空，按字段空否选永远
    // 命中 SPL——LL/HAL 工程尾注指向不存在的 src/spl/）
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/project_generator.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 project_generator.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(
                     QStringLiteral("peripheralExamplesComment(req.selectedPeripherals, family, req.kind)")),
                 "D2：peripheralExamplesComment 必须接收模板类型");
    }
    // D4：pack 解压失败的残目录必须清理（重装判重自愈）
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/use_cases/install_pack.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 install_pack.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("removeRecursively()")),
                 "D4：解压失败路径必须 removeRecursively 清残目录");
    }
    // D8：SettingsTab 非 QObject，主 widget 析构必须逐个 delete
    {
        QFile f(repoRoot()
                + QStringLiteral("/src/ui/settings_page/mcupack_settings_widget.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 mcupack_settings_widget.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("McuPackSettingsWidget::~McuPackSettingsWidget")),
                 "D8：设置页必须有析构（每开一次选项框泄 5 个 tab 对象）");
        QVERIFY2(code.contains(QStringLiteral("delete m_pathsTab")),
                 "D8：析构必须逐个 delete 五个 tab");
    }
}

void TestLayering::p3TailGuardSourcePatterns()
{
    // D3：pack 条目名白名单必须存在且调用点在拼进 add_executable 之前
    {
        QFile h(repoRoot() + QStringLiteral("/src/app/project_renderer.h"));
        QVERIFY2(h.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer.h");
        QVERIFY2(QString::fromUtf8(h.readAll()).contains(
                     QStringLiteral("bool isSafeVendorFileName(const QString &raw);")),
                 "D3：必须声明 isSafeVendorFileName 文件名白名单");
        QFile f(repoRoot() + QStringLiteral("/src/app/project_generator_assets.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_generator_assets.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("ProjectRenderer::isSafeVendorFileName(name)")),
                 "D3：pack 条目名拼进生成物前必须过白名单");
    }
    // D5：单行 defines/include 块必须 fail-safe（build_upgrade_artifacts 单 target 场景）
    {
        QFile f(repoRoot()
                + QStringLiteral("/src/app/use_cases/build_upgrade_artifacts.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 build_upgrade_artifacts.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("hasSingleLineBlock")),
                 "D5：必须有单行块探测函数");
        QVERIFY2(code.contains(QStringLiteral("本次升级放弃")),
                 "D5：单行 include/defines 块必须 fail-safe 报错放弃");
    }
    // D36：分片写入必须判齐全长 + mergeParts 核验每片大小与合并总长
    {
        QFile f(repoRoot() + QStringLiteral("/src/infra/net/pack_downloader.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 pack_downloader.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("part.file->write(chunk) != chunk.size()")),
                 "D36：分片写入必须判 write 返回值 == 字节数（部分写也要拦）");
        const int mergeAt = code.indexOf(QStringLiteral("bool PackDownloader::mergeParts()"));
        QVERIFY2(mergeAt >= 0, "D36：找不到 mergeParts 定义");
        const QString merge = code.mid(mergeAt);
        QVERIFY2(merge.contains(QStringLiteral("in.size() != m_parts[i].expected")),
                 "D36：mergeParts 必须核验每片落盘大小 == 声明长度");
        QVERIFY2(merge.contains(QStringLiteral("mergedTotal != m_dualTotal")),
                 "D36：mergeParts 必须核验合并总长 == 全文件长度");
    }
}

void TestLayering::p3FinalGuardSourcePatterns()
{
    // D34：createPeripheralsPanel 不得 show/raise（头文件 :19 明示「不自动弹出」）
    {
        QFile f(repoRoot() + QStringLiteral("/src/ide/peripherals_panel.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 peripherals_panel.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        const int at = code.indexOf(QStringLiteral("bool createPeripheralsPanel("));
        QVERIFY2(at >= 0, "D34：找不到 createPeripheralsPanel 定义");
        const QString fn = code.mid(at, code.indexOf(QLatin1String("} // namespace"), at) - at);
        QVERIFY2(!fn.contains(QStringLiteral("dock->show()"))
                 && !fn.contains(QStringLiteral("dock->raise()")),
                 "D34：createPeripheralsPanel 不得强弹 dock（显隐全交 action）");
    }
    // D40：pumpOutput 必须给字节尾巴加帽（无换行流不能无限攒）
    {
        QFile f(repoRoot() + QStringLiteral("/src/infra/debugserver/debug_server_supervisor.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 debug_server_supervisor.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("capPendingOutputBytes(m_outBytes")),
                 "D40：pumpOutput 必须调用 capPendingOutputBytes 给尾巴加帽");
        QVERIFY2(code.contains(QStringLiteral("buffer = buffer.last(maxBytes)")),
                 "D40：capPendingOutputBytes 必须保留尾部而非前缀");
    }
}

void TestLayering::p3LastGuardSourcePatterns()
{
    // D35/D41：错误恢复重连必须排到下一 tick（不在 errorOccurred 槽内同步
    // close→open），且成功重连后保持"已试过"标志，坏线不无限循环
    {
        QFile f(repoRoot() + QStringLiteral("/src/infra/serial/serial_link.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 serial_link.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("QTimer::singleShot(0, this")),
                 "D35：读写出错重连必须排到下一事件循环 tick");
        QVERIFY2(code.contains(QStringLiteral(
                     "if (open(port, baud)) {\n                    m_reconnectTried = true;")),
                 "D41：重连成功必须保持已试过标志（open 会复位它）");
        QVERIFY2(code.contains(QStringLiteral(
                     "void QSerialPortLink::close()\n{\n    m_reconnecting = false;")),
                 "D35：用户显式 open/close 必须撤销挂起的重连");
    }
    // D16：boot_deinit 寄存器必须按家族条件化（F4 无 AHBENR）
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/project_renderer_partitions.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer_partitions.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("familyKey == QLatin1String(\"f4\")")),
                 "D16：boot_deinit 必须按家族条件化");
        // A36：boot_deinit ENR 列表拆到独立 TU（800 行护栏），断言随实现迁移。
        QFile d(repoRoot() + QStringLiteral("/src/app/project_renderer_partitions_deinit.cpp"));
        QVERIFY2(d.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer_partitions_deinit.cpp");
        const QString dcode = QString::fromUtf8(d.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(dcode.contains(QStringLiteral("QStringLiteral(\"AHB1ENR\")")),
                 "D16+A31：F4 分支参数化 ENR 列表必须含 AHB1ENR（F4 无 AHBENR）");
    }
}

void TestLayering::p3RemainingGuardSourcePatterns()
{
    // D10：kit 接管只激活本次新建的 BC
    {
        QFile f(repoRoot() + QStringLiteral("/src/ide/kit_setup/mcu_kit_setup.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 mcu_kit_setup.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("created << bc")),
                 "D10：接管时必须收集本次新建的 BC");
        QVERIFY2(code.contains(QStringLiteral("setActiveBuildConfiguration(created.first()")),
                 "D10：活动配置必须取本次新建的首条，不能用 buildConfigurations().first()");
        QVERIFY2(!code.contains(QStringLiteral("setActiveBuildConfiguration(target->buildConfigurations().first()")),
                 "D10：不得再钉到接管前残留的旧 BC");
    }
    // D44：vcvars 三层静默吞改成显式失败（build.ps1 + run-sim.ps1 同款）
    for (const QString &rel : {QStringLiteral("/build.ps1"),
                               QStringLiteral("/tests/host_sim/run-sim.ps1")}) {
        QFile f(repoRoot() + rel);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), qPrintable("读不到 " + rel));
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("if ($LASTEXITCODE -ne 0)")),
                 "D44：vcvars 退出码必须显式检查");
        QVERIFY2(code.contains(QStringLiteral("if (-not $seenInclude -or -not $seenLib)")),
                 "D44：必须校验 vcvars 导出了 INCLUDE/LIB");
        QVERIFY2(!code.contains(QStringLiteral("ErrorAction Stop } catch { }")),
                 "D44：catch 不得再空吞");
    }
    // D49（2026-11-20 随 C1 更新）：多 translation 变体必须拒绝归一化；
    // vanished 不再拒绝（lupdate 每轮把上轮 normalize 的 QtC::McuPack 条目标
    // vanished，拒绝 = 管线死锁），改为单 translation 的 vanished 当 finished
    // 消费、多余丢弃（等同 lupdate -no-obsolete）。
    {
        QFile f(repoRoot() + QStringLiteral("/tools/i18n_update.py"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 i18n_update.py");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("def translation_variant_issues")),
                 "D49：必须有变体检测纯函数");
        QVERIFY2(code.contains(QStringLiteral("len(translations) > 1")),
                 "D49：多条 translation 变体必须检出");
        QVERIFY2(code.contains(QStringLiteral("raise SystemExit(2)")),
                 "D49：检出变体必须拒绝归一化，不能静默剥 type");
        QVERIFY2(code.contains(QStringLiteral("vanished_pool")),
                 "D49/C1：vanished 必须进回退池消化，不再整体拒绝归一化");
    }
}

void TestLayering::p3LastTwoGuardSourcePatterns()
{
    // D39：stop() / finishFailure() 摘除 proc 时必须 disconnect 迟到信号
    {
        QFile f(repoRoot() + QStringLiteral("/src/infra/debugserver/debug_server_supervisor.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 debug_server_supervisor.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        const int discCount = code.count(QStringLiteral("disconnect(proc, nullptr, this, nullptr)"));
        QVERIFY2(discCount >= 2,
                 "D39：stop 与 finishFailure 两条摘除路径都必须 disconnect 旧进程信号");
    }
    // D43：外部工具兜底必须有总预算 + 单候选短超时，不能 5×60s 冻分钟级
    {
        QFile f(repoRoot() + QStringLiteral("/src/infra/pack/pack_archive.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 pack_archive.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("kPerCandidateMs = 8000")),
                 "D43：单候选超时必须收到 8s");
        QVERIFY2(code.contains(QStringLiteral("kTotalBudgetMs = 20000")),
                 "D43：跨候选必须有总预算（20s）");
        QVERIFY2(code.contains(QStringLiteral("budget.hasExpired(kTotalBudgetMs)")),
                 "D43：循环开头必须检查总预算到点即放弃");
        QVERIFY2(!code.contains(QStringLiteral("waitForFinished(60000)")),
                 "D43：不得再保留 60s 单候选超时");
    }
}

void TestLayering::p4FirstBatchGuardSourcePatterns()
{
    // D51：_sbrk 必须同时挡负 incr 下界
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/project_renderer.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("if (incr < 0)")),
                 "D51：_sbrk 必须有负 incr 分支");
        QVERIFY2(code.contains(QStringLiteral("(uintptr_t)(-incr) > (uintptr_t)(brk - &__end__)")),
                 "D51：负 incr 必须校验下界（无符号差值防 -INT_MIN 溢出）");
    }
    // D56：缺键默认值绕过 min 是有意契约，注释须在位（防未来有人"顺手修"误伤旧工程）
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/mcu_project_file.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 mcu_project_file.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("D56 澄清")),
                 "D56：缺键 default=0 是有意兼容语义，须留注释说明");
    }
    // D57：optionalTool 空目录守卫须在（相对 cwd 误报防护）
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/environment_check.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 environment_check.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("!dir.isEmpty() && QFileInfo(candidate).isFile()")),
                 "D57：空目录必须跳过 QDir(dir).filePath 检查");
    }
    // D58：extractVersion 必须排除日期样式候选
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/tool_catalog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 tool_catalog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("rx.globalMatch(text)")),
                 "D58：extractVersion 必须逐候选扫描而非只取首个匹配");
        QVERIFY2(code.contains(QStringLiteral("major.size() == 4")),
                 "D58：必须排除 4 位年份开头的日期样式");
    }
    // D64：完成计数分母按实际 API 候选数
    {
        QFile f(repoRoot() + QStringLiteral("/src/ui/tool_center_dialog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 tool_center_dialog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("++apiCandidates")),
                 "D64：必须按实际查询的工具计数");
        QVERIFY2(code.contains(QStringLiteral(".arg(apiCandidates)")),
                 "D64：完成文案分母必须用 apiCandidates");
        QVERIFY2(!code.contains(QStringLiteral("tools.size() - 1")),
                 "D64：不得再硬编码 size-1");
    }
    // D77：0 字节条目不得走外部工具兜底
    {
        QFile f(repoRoot() + QStringLiteral("/src/infra/pack/pack_archive.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 pack_archive.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("declared == 0")),
                 "D77：声明 0 字节的合法条目必须直接返回空数组");
    }
}

void TestLayering::p4SecondBatchGuardSourcePatterns()
{
    // D75：诊断包路径白名单须拒绝盘符绝对路径 + 重复条目名
    {
        QFile f(repoRoot() + QStringLiteral("/src/infra/diagnostic_bundle.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 diagnostic_bundle.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("s.at(1) == QLatin1Char(':')")),
                 "D75：必须拒绝盘符绝对路径（C:/foo、d:evil）");
        QVERIFY2(code.contains(QStringLiteral("seen.contains(f.archivePath)")),
                 "D75：必须拒绝重复条目名");
    }
    // D61：HSE 未命中预设档须落“自定义”，不是留在 8MHz
    {
        QFile f(repoRoot() + QStringLiteral("/src/ui/wizard/template_page.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_page.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("bool hseFound = false")),
                 "D61：必须记录是否命中预设档");
        QVERIFY2(code.contains(QStringLiteral("if (!hseFound && m_defaultHse != 0)")),
                 "D61：未命中且非 0 必须落自定义档");
    }
    // D71：HEX 模式攒批缓冲必须保尾，不得无界增长
    {
        QFile f(repoRoot() + QStringLiteral("/src/ide/serial_pane/serial_pane.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 serial_pane.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("m_pending.size() > kMaxPending")),
                 "D71：HEX 攒批必须按 kMaxPending 保尾");
    }
    // D74：J-Link 临时脚本两条早退路径须清理
    {
        QFile f(repoRoot() + QStringLiteral("/src/infra/probe/probe_detector.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 probe_detector.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        // 早退路径至少两处 remove（exe 空 / exe 不存在）+ 正常路径一处 = 3
        QVERIFY2(code.count(QStringLiteral("QFile::remove(scriptPath)")) >= 3,
                 "D74：两条早退 + 正常路径都须清理脚本");
    }
    // D82：固定 qWait(400) 须改轮询
    {
        QFile f(repoRoot() + QStringLiteral("/tests/test_upgrade_dialog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 test_upgrade_dialog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("QTRY_VERIFY_WITH_TIMEOUT")),
                 "D82：预览自动刷新须改轮询而非固定等待");
        QVERIFY2(!code.contains(QStringLiteral("QTest::qWait(400)")),
                 "D82：不得再留 qWait(400) 固定等待调用");
    }
    // D76：rt_table 注释须与实现一致（≥48），不再说 ≥40
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/rt_table.h"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 rt_table.h");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("完整 48 字节")),
                 "D76：注释须写明完整 48 字节");
        QVERIFY2(code.contains(QStringLiteral("D76")),
                 "D76：须就地留注释说明按 40B 传会被误判");
    }
}

void TestLayering::p4ThirdBatchGuardSourcePatterns()
{
    // D53：resolveNinja 兜底须有非 Windows（无 .exe）候选
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/generation_defaults.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 generation_defaults.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("bin/ninja")),
                 "D53：须有无 .exe 的 ninja 兜底候选");
        QVERIFY2(code.contains(QStringLiteral("D53")), "D53：须就地留说明注释");
    }
    // D59：删除兜底失败时须保留原文件，不得硬删
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/use_cases/adjust_partitions.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 adjust_partitions.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("rename 失败则保留原文件")),
                 "D59：rename 失败须保留原文件而非硬删");
        QVERIFY2(!code.contains(QStringLiteral("QFile::remove(abs)")),
                 "D59：不得再退化到硬删原文件");
    }
    // D62：分区首行上移/末行下移须有提示
    {
        QFile f(repoRoot() + QStringLiteral("/src/ui/wizard/partition_page.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 partition_page.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("已是第一个分区，无法再上移")),
                 "D62：首行上移须提示");
        QVERIFY2(code.contains(QStringLiteral("已是最后一个分区，无法再下移")),
                 "D62：末行下移须提示");
    }
    // D66：widget 须提供 detachLink 且 SerialPane 析构调用
    {
        QFile h(repoRoot() + QStringLiteral("/src/ide/serial_pane/serial_pane.h"));
        QVERIFY2(h.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 serial_pane.h");
        const QString head = QString::fromUtf8(h.readAll());
        QVERIFY2(head.contains(QStringLiteral("void detachLink()")),
                 "D66：widget 须提供 detachLink 断开 link 借用");
        QFile cpp(repoRoot() + QStringLiteral("/src/ide/serial_pane/serial_pane.cpp"));
        QVERIFY2(cpp.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 serial_pane.cpp");
        const QString code = QString::fromUtf8(cpp.readAll());
        QVERIFY2(code.contains(QStringLiteral("SerialPane::~SerialPane()")),
                 "D66：SerialPane 析构须 detach widget 的 link");
        QVERIFY2(code.contains(QStringLiteral("m_widget->detachLink()")),
                 "D66：析构须实际调用 detachLink");
    }
}

void TestLayering::p4FourthBatchGuardSourcePatterns()
{
    // D54：生成的 HAL_UART_Init 必须接返回值并停机，不得裸调用
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/project_renderer_mains.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer_mains.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("HAL_UART_Init(&huart) != HAL_OK")),
                 "D54：生成示例须接 HAL_UART_Init 返回值");
    }
    // D55：注释掉的模块行须带回行尾注释（%3 = tail）
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/project_renderer.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("/* #define %2 */%3")),
                 "D55：注释行须拼回 tail 保留原行尾注释");
    }
}

void TestLayering::v274Air001GuardSourcePatterns()
{
    // v2.74：Air001（M0+）落地三处结构性护栏——全肯定断言（避免注释误伤，D43/D76/D82 旧坑）
    // 1) REG 设备头重定向：pdsc 头是分发头但 include 缺失部件时，统一换真 CMSIS 设备头
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/template_catalog.h"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.h");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("QString regDeviceHeader;")),
                 "v2.74：FamilyTraits 须带 REG 设备头重定向字段");
    }
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("air001_dev.h")),
                 "v2.74：familyTraitsFor 须给 Air001 重定向到 air001_dev.h");
    }
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/project_generator.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_generator.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(
                     QStringLiteral("mainSrc = ProjectRenderer::mainSource(*coreProfile, regDeviceHeader, dev->name, req);")),
                 "v2.74：REG main include 须用重定向后的设备头");
    }
    // 2) startup 核心异常段按内核出（M0+ 16 项布局与 M3/M4 不同，硬套错位 3 向量）
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/project_renderer.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("coreVectorLayoutFor")),
                 "v2.74：startup 核心异常段须按 processor().cpu 走布局表");
        QVERIFY2(code.contains(QStringLiteral("保留 4..10")),
                 "v2.74：M0+ 布局须在 HardFault 与 SVC 之间放 7 个保留槽");
    }
    // 3) Air001 时钟树：TRIM 按官方 SystemInit 模式从厂校区读入（参考工程真机验证）
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/cm0_air001_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_air001_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("*(uint32_t *)0x1fff0f04u")),
                 "v2.74：HSI TRIM 须从 0x1fff0f04 厂校区读入（官方模式）");
        QVERIFY2(code.contains(QStringLiteral("RCC_ICSCR_HSI_FS_Pos")),
                 "v2.74：24 MHz 档须显式写 HSI_FS");
    }
    // 4) 档案注册：CoreProfileCatalog 须含 cm0-air001
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("CM0Air001Profile")),
                 "v2.74：CoreProfileCatalog 须注册 CM0Air001Profile");
    }
}

void TestLayering::v275F7GuardSourcePatterns()
{
    // 1) 时钟树：216 MHz 必须 VOS Scale 1 升压（PWR CR1，非 F4 的 CR）+ 6WS
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/cm7_f7_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm7_f7_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("RCC->APB1ENR |= RCC_APB1ENR_PWREN;")),
                 "v2.75：写 PWR CR1 前须先开 APB1 的 PWR 时钟");
        QVERIFY2(code.contains(QStringLiteral("PWR->CR1 = (PWR->CR1 & ~PWR_CR1_VOS) | PWR_CR1_VOS_1;")),
                 "v2.75：216 MHz 必须 PWR Scale 1 升压（CR1 VOS_1）");
        QVERIFY2(code.contains(QStringLiteral("FLASH_ACR_LATENCY_6WS")),
                 "v2.75：216 MHz @3.3V 档须 6 等待周期");
        QVERIFY2(code.contains(QStringLiteral("FLASH_ACR_PRFTEN | FLASH_ACR_ARTEN")),
                 "v2.75：F7 无 ICEN/DCEN 位名，FLASH ACR 用 PRFTEN+ARTEN");
        QVERIFY2(code.contains(QStringLiteral("vcoOutMhz = 432u")),
                 "v2.75：PLL 目标 VCO 432 MHz（P=2 → 216）");
    }
    // 2) 串口：F7 新式寄存器 ISR/TDR（非 F4 的 SR/DR）
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/cm7_f7_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm7_f7_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("%1->ISR & USART_ISR_TXE")),
                 "v2.75：F7 USART 状态在 ISR（新式），不能沿用 F4 的 SR");
        QVERIFY2(code.contains(QStringLiteral("%1->TDR = (uint8_t)ptr[i];")),
                 "v2.75：F7 发送写 TDR（新式），不能沿用 F4 的 DR");
        QVERIFY2(!code.contains(QStringLiteral("->SR & USART_SR_TXE")),
                 "v2.75：F7 不得出现 F4 老式 SR/DR 写法");
    }
    // 3) 生成器：M7 的 core_cm7.h 无条件 include cachel1_armv7.h，须进 CMSIS Core 拷贝清单
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/project_generator_assets.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_generator_assets.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("cachel1_armv7.h")),
                 "v2.75：CMSIS Core 拷贝清单须含 cachel1_armv7.h（M7 必需）");
    }
    // 4) 档案注册与家族分支
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("CM7F7Profile")),
                 "v2.75：CoreProfileCatalog 须注册 CM7F7Profile");
    }
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("captured(1) == QLatin1String(\"7\")")),
                 "v2.75：familyTraitsFor 须把 STM32F7 归 f7 分支（防落回 F1 默认）");
    }
}

void TestLayering::v276H7GuardSourcePatterns()
{
    // 1) 时钟树：480 MHz 必须 PWR VOS0（CR3 SCUEN 解锁 + D3CR.VOS=00b，非 F7 的 CR1 VOS_1）
    //    + PLL1 家族 M-1/N-1 编码 + ACLK 240 4WS
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/cm7_h7_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm7_h7_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("PWR->CR3 |= PWR_CR3_SCUEN;")),
                 "v2.76：H7 写 D3CR 前须 SCUEN 解锁供电配置");
        QVERIFY2(code.contains(QStringLiteral("PWR->D3CR = (PWR->D3CR & ~PWR_D3CR_VOS);")),
                 "v2.76：480 MHz 必须 VOS0（D3CR.VOS=00b）");
        QVERIFY2(code.contains(QStringLiteral("FLASH_ACR_LATENCY_4WS | FLASH_ACR_WRHIGHFREQ_1")),
                 "v2.76：ACLK 240 @VOS0 = 4WS + 写延迟 10b（RM0433 表 17）");
        QVERIFY2(code.contains(QStringLiteral("(%1u << 4) | RCC_PLLCKSELR_PLLSRC_HSE"))
                     && code.contains(QStringLiteral(".arg(m - 1u)")),
                 "v2.76：H7 的 PLL DIVM1 是 M-1 编码（HAL 读回 +1U 实锤）");
        QVERIFY2(code.contains(QStringLiteral("RCC->PLL1DIVR = (%1u) | (1u << 9)"))
                     && code.contains(QStringLiteral(".arg(n - 1u)")),
                 "v2.76：H7 的 PLL DIVN1 是 N-1 编码");
        QVERIFY2(code.contains(QStringLiteral("960u % in")),
                 "v2.76：VCO 目标 960 MHz（P=2 → 480），输入 2~16MHz 整数解");
        QVERIFY2(!code.contains(QStringLiteral("RCC->APB1ENR |= RCC_APB1ENR_PWREN")),
                 "v2.76：H7 的 PWR 无时钟使能位，不得沿用 F7 的 APB1ENR.PWREN");
    }
    // 2) 串口：H7 无 USART_ISR_TXE（FIFO 版叫 TXFE）；BRR 按 D1CFGR/D2CFGR 换算
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/cm7_h7_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm7_h7_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("%1->ISR & USART_ISR_TXFE")),
                 "v2.76：H7 USART 无 TXE，发送轮询须用 FIFO 版 TXFE");
        QVERIFY2(code.contains(QStringLiteral("(RCC->D1CFGR >> 0) & 0xFu")),
                 "v2.76：HCLK 分频在 D1CFGR.HPRE（CFGR 里没有 HPRE）");
        QVERIFY2(code.contains(QStringLiteral("(RCC->D2CFGR >> 10) & 0x7u")),
                 "v2.76：APB2 分频在 D2CFGR.D2PPRE2（CFGR 里没有 PPRE）");
    }
    // 3) 档案注册与家族分支
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("CM7H7Profile")),
                 "v2.76：CoreProfileCatalog 须注册 CM7H7Profile");
    }
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("startsWith(QLatin1String(\"STM32H7\"), Qt::CaseInsensitive)")),
                 "v2.76：familyTraitsFor 须把 STM32H7 归 h7 分支（防落回 F1 默认）");
        QVERIFY2(code.contains(QStringLiteral("STM32H743ZGTx")),
                 "v2.76：家族 key 反推须映射 h7 → STM32H743ZGTx 代表器件");
    }
}

void TestLayering::v277F0GuardSourcePatterns()
{
    // 1) 时钟树：HSI 8M ÷2 ×12 = 48M（CFGR 老结构 PLLMUL12）；M0 无 VTOR 不得写 SCB->VTOR
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/cm0_f0_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_f0_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_PLLSRC | RCC_CFGR_PLLMUL)) | RCC_CFGR_PLLMUL12;")),
                 "v2.77：F0 的 PLL 是 CFGR 老结构（PLLSRC=0 HSI/2 + PLLMUL12 ×12 = 48M）");
        QVERIFY2(code.contains(QStringLiteral("FLASH->ACR = FLASH_ACR_PRFTBE | FLASH_ACR_LATENCY;")),
                 "v2.77：F0 的 ACR 只有 1 位 LATENCY（48M=1WS）+ PRFTBE，无 ICEN/DCEN/WRHIGHFREQ");
        QVERIFY2(code.contains(QStringLiteral("RCC->CR |= RCC_CR_PLLON;"))
                     && code.contains(QStringLiteral("(RCC->CR & RCC_CR_PLLRDY) == 0u")),
                 "v2.77：F0 的 PLL 使能/就绪位是 CR.PLLON/PLLRDY");
        QVERIFY2(!code.contains(QStringLiteral("SCB->VTOR =")),
                 "v2.77：Cortex-M0 没有 VTOR（core_cm0.h 无该字段），SystemInit 不得写");
        QVERIFY2(code.contains(QStringLiteral("DBGMCU->APB1FZ |= DBGMCU_APB1_FZ_DBG_WWDG_STOP | DBGMCU_APB1_FZ_DBG_IWDG_STOP;")),
                 "v2.77：F0 冻结成员 APB1FZ（无下划线）+ 位宏 APB1_FZ_*（带下划线）");
    }
    // 2) 串口：F0 新式 USART（ISR/TDR，与 F7 同代）；端口时钟 AHBENR；单组 PPRE@8
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/cm0_f0_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_f0_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("%1->ISR & USART_ISR_TXE"))
                     && code.contains(QStringLiteral("%1->TDR = (uint8_t)ptr[i];")),
                 "v2.77：F0 USART 是新式 ISR/TDR（不是 Air001/F1 的 SR/DR）");
        QVERIFY2(code.contains(QStringLiteral("RCC->AHBENR |= %1;")),
                 "v2.77：F0 端口时钟在 AHBENR（非 Air001 的 IOPENR）");
        QVERIFY2(code.contains(QStringLiteral("const uint32_t ppre = (RCC->CFGR >> 8) & 0x7u;")),
                 "v2.77：F0 单组 PPRE 在 CFGR 位 8..10（Air001 是 12..14）");
    }
    // 3) 档案注册与家族分支
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("CM0F0Profile")),
                 "v2.77：CoreProfileCatalog 须注册 CM0F0Profile");
    }
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("startsWith(QLatin1String(\"STM32F0\"), Qt::CaseInsensitive)")),
                 "v2.77：familyTraitsFor 须把 STM32F0 归 f0 分支（防落回 F1 默认）");
        QVERIFY2(code.contains(QStringLiteral("STM32F030R8Tx")),
                 "v2.77：家族 key 反推须映射 f0 → STM32F030R8Tx 代表器件");
    }
}

void TestLayering::v278G0GuardSourcePatterns()
{
    // 1) 时钟树：HSI 16 ÷1 ×8 ÷2 = 64M；PLL 编码三方向（M-1/N 直接值/R-1）；M0+ 写 VTOR
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/cm0_g0_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_g0_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_HSI")),
                 "v2.78：G0 的 PLL 在 RCC_PLLCFGR（不是 F0 的 CFGR 一把梭、不是 H7 的 PLLCKSELR/PLL1DIVR）");
        QVERIFY2(code.contains(QStringLiteral("(8u << RCC_PLLCFGR_PLLN_Pos)   /* N=8 → 写直接值 */")),
                 "v2.78：G0 的 PLLN 写直接值（HAL 读回原值不 +1，与 H7 的 N-1 相反）");
        QVERIFY2(code.contains(QStringLiteral("(0u << RCC_PLLCFGR_PLLM_Pos)"))
                     && code.contains(QStringLiteral("(1u << RCC_PLLCFGR_PLLR_Pos)")),
                 "v2.78：G0 的 PLLM/PLLR 是值-1 编码（HAL 读回 +1U）");
        QVERIFY2(code.contains(QStringLiteral("FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_2;")),
                 "v2.78：G0 的 64MHz = 2WS（LATENCY 3 位）+ PRFTEN");
        QVERIFY2(code.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")),
                 "v2.78：G0 是 M0+（core_cm0plus.h 有 VTOR 字段）——SystemInit 写 VTOR，与 F0 的 M0 相反");
        QVERIFY2(code.contains(QStringLiteral("DBG->APBFZ1 |= DBG_APB_FZ1_DBG_WWDG_STOP | DBG_APB_FZ1_DBG_IWDG_STOP;")),
                 "v2.78：G0 的调试外设叫 DBG（器件头里 DBGMCU_TypeDef 不存在），成员 APBFZ1 + 位宏带下划线");
        QVERIFY2(!code.contains(QStringLiteral("DBGMCU->")),
                 "v2.78：G0 不得写 DBGMCU->（器件头里根本没有该外设名）");
    }
    // 2) 串口：TXE_TXFNF 合并位 + APBENR1/2 + IOPENR + PPRE@12
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/cm0_g0_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_g0_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("%1->ISR & USART_ISR_TXE_TXFNF")),
                 "v2.78：G0 无裸 TXE 位宏——发送轮询位是合并位 TXE_TXFNF");
        QVERIFY2(code.contains(QStringLiteral("RCC->%1 |= %2;"))
                     && code.contains(QStringLiteral("%1->ISR & USART_ISR_TXE_TXFNF")),
                 "v2.78：G0 的外设时钟行走 RCC->APBENR1/2（寄存器改名，位名在 uartPlans 方案行参数化）");
        QVERIFY2(code.contains(QStringLiteral("RCC->IOPENR |= %1;")),
                 "v2.78：G0 端口时钟在 IOPENR（Air001 同款，非 F0 的 AHBENR）");
        QVERIFY2(code.contains(QStringLiteral("const uint32_t ppre = (RCC->CFGR >> 12) & 0x7u;")),
                 "v2.78：G0 的 PPRE 在 CFGR 位 12..14（F0 是位 8..10）");
    }
    // 3) 档案注册与家族分支
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("CM0G0Profile")),
                 "v2.78：CoreProfileCatalog 须注册 CM0G0Profile");
    }
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("startsWith(QLatin1String(\"STM32G0\"), Qt::CaseInsensitive)")),
                 "v2.78：familyTraitsFor 须把 STM32G0 归 g0 分支（防落回 F1 默认）");
        QVERIFY2(code.contains(QStringLiteral("STM32G071RBTx")),
                 "v2.78：家族 key 反推须映射 g0 → STM32G071RBTx 代表器件");
    }
}

void TestLayering::v279Gd32e23GuardSourcePatterns()
{
    // 1) 时钟树：GD 宏式（无 RCC-> 结构体写法）；PLLMF 编码 = 倍频-2；FMC_WS 等待；
    //    M23 有 VTOR；DBG_CTL0 宏式位宏
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/cm23_gd32e23_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm23_gd32e23_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("RCU_CFG0 |= RCU_PLLSRC_HXTAL | RCU_PLL_MUL9;")),
                 "v2.79：GD32E23x 的 PLL 在 RCU_CFG0（PLLMF 编码 = 倍频-2，MUL9=7 = 8M×9=72M）");
        QVERIFY2(code.contains(QStringLiteral("FMC_WS = (FMC_WS & (~FMC_WS_WSCNT)) | FMC_WS_PFEN | 0x2u;")),
                 "v2.79：GD32E23x 的 FLASH 等待寄存器叫 FMC_WS（WSCNT=2 + PFEN 预取，非 ST 的 FLASH_ACR）");
        QVERIFY2(code.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")),
                 "v2.79：M23 有 VTOR（core_cm23.h 有该字段）——SystemInit 写 VTOR，与 F0 的 M0 相反");
        QVERIFY2(code.contains(QStringLiteral("DBG_CTL0 |= DBG_CTL0_WWDGT_HOLD | DBG_CTL0_FWDGT_HOLD;")),
                 "v2.79：GD32E23x 调试外设是宏式 DBG_CTL0（位宏带下划线 _HOLD，无结构体）");
        QVERIFY2(code.contains(QStringLiteral("RCU_AHB_CKSYS_DIV2;"))
                     && code.contains(QStringLiteral("RCU_AHB_CKSYS_DIV1;")),
                 "v2.79：官方 RCU_MODIFY_UP_2 展开——切 PLL 后 AHB 逐步 DIV2→DIV1 提速");
        QVERIFY2(!code.contains(QStringLiteral("RCC->")),
                 "v2.79：GD32E23x 是 GD 宏式寄存器（REG32 函数宏）——不得出现 ST 的 RCC-> 结构体写法");
    }
    // 2) 串口：GD 宏式（STAT_TBE/TDATA/CTL0 位名）；GPIO 宏式 CTL/PUD/AFSEL0/1
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/cm23_gd32e23_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm23_gd32e23_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("USART_STAT(%1) & USART_STAT_TBE")),
                 "v2.79：GD32E23x 发送轮询位是 USART_STAT_TBE@7（经典 SR 风格，非 F0/G0 的 ISR/TXE_TXFNF）");
        QVERIFY2(code.contains(QStringLiteral("USART_TDATA(%1) = (uint8_t)ptr[i];")),
                 "v2.79：GD32E23x 数据口是 TDATA/RDATA 分离寄存器（非 F1 的共享 DR）");
        QVERIFY2(code.contains(QStringLiteral("USART_CTL0_UEN | USART_CTL0_TEN | USART_CTL0_REN")),
                 "v2.79：GD32E23x CR1 位名是 UEN/TEN/REN（非 ST 的 UE/TE/RE）");
        QVERIFY2(code.contains(QStringLiteral("GPIO_AFSEL0(")),
                 "v2.79：GD32E23x 的 AF 编号在 GPIO_AFSEL0/1（4bit/pin，分半寄存器）");
        QVERIFY2(code.contains(QStringLiteral("USART_BAUD(%1) = (pclk + baud / 2u) / baud;")),
                 "v2.79：GD32E23x 波特率 16 过采样公式（官方 usart_baudrate_set 实锤）");
        QVERIFY2(!code.contains(QStringLiteral("GPIOA->")),
                 "v2.79：GD32E23x 是 GD 宏式寄存器——不得出现 ST 的 GPIOA-> 结构体写法");
    }
    // 3) 档案注册与家族分支（GD32E23 归自己 + extraHeaderDirs 补拷）
    {
        QFile f(repoRoot() + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("CM23Gd32e23Profile")),
                 "v2.79：CoreProfileCatalog 须注册 CM23Gd32e23Profile");
    }
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("startsWith(QLatin1String(\"GD32E23\"), Qt::CaseInsensitive)")),
                 "v2.79：familyTraitsFor 须把 GD32E23 归 gd32e23 分支（防落回 F1 默认）");
        QVERIFY2(code.contains(QStringLiteral("GD32E230C8T6")),
                 "v2.79：家族 key 反推须映射 gd32e23 → GD32E230C8T6 代表器件");
        QVERIFY2(code.contains(QStringLiteral("extraHeaderDirs")),
                 "v2.79：FamilyTraits 须带 extraHeaderDirs（gd32e23x.h 的 libopt 全家桶在 Device/Template）");
    }
    // 4) 渲染器：M23 核心异常布局并入 M0+ 分支（硬套 v7-M 会错位 3 向量）；
    //    LED 行按 GD 宏式家族分支（GPIO_TG 翻转）
    {
        QFile f(repoRoot() + QStringLiteral("/src/app/project_renderer.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("cpu == QStringLiteral(\"cortex-m23\")")),
                 "v2.79：coreVectorLayoutFor 须把 cortex-m23 并入 m0Like 16 项布局（M23 布局与 M0+ 相同）");
        QFile fm(repoRoot() + QStringLiteral("/src/app/project_renderer_mains.cpp"));
        QVERIFY2(fm.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer_mains.cpp");
        const QString mainCode = QString::fromUtf8(fm.readAll())
                                        .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(mainCode.contains(QStringLiteral("GPIO_TG(LED_PORT) = (1u << LED_PIN);")),
                 "v2.79：GD 宏式家族的 LED 翻转走 GPIO_TG（寄存器式翻转，非 ODR 异或）");
        QVERIFY2(mainCode.contains(QStringLiteral("GPIO_OCTL(LED_PORT) = (GPIO_OCTL(LED_PORT) & ~(1u << LED_PIN)) | (LED_OFF << LED_PIN);")),
                 "v2.79：GD 宏式家族的 LED 电平走 GPIO_OCTL（非 ST 的 ODR）");
    }
}

void TestLayering::v280L5GuardSourcePatterns()
{
    // v2.80：CM33/L5 落地。护栏钉住 L5 与 G0/F4/H7 的关键差异——
    // PLL 三方向编码（N 直接值 / R 半值-1，非 G0 的 R-1）、VOS0 + 两段式 5WS、
    // TrustZone 关闭态 _NS 别名、AHB2ENR 端口时钟、裸 TXE、SecureFault 向量。
    const QString repo = repoRoot();
    // 1) 时钟：PLL 编码 / VOS0 / 两段式 / FPU / VTOR
    {
        QFile f(repo + QStringLiteral("/src/domain/cm33_l5_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm33_l5_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("(55u << RCC_PLLCFGR_PLLN_Pos)")),
                 "v2.80：L5 的 PLLN 写直接值（与 H7 的 N-1 相反，与 G0 同）");
        QVERIFY2(code.contains(QStringLiteral("(0u << RCC_PLLCFGR_PLLR_Pos)")),
                 "v2.80：L5 的 PLLR 写 (R/2)-1=0（非 G0 的 R-1，L5 R=2 是 2 倍编码）");
        QVERIFY2(code.contains(QStringLiteral("PWR->CR1 &= ~PWR_CR1_VOS;")),
                 "v2.80：L5 超 80 MHz 必需 VOS Range 0（VOS=0U，清 PWR_CR1_VOS）");
        QVERIFY2(code.contains(QStringLiteral("PWR_SR2_VOSF")),
                 "v2.80：VOS 切换后等 VOSF 清零（L5 的标志在 PWR_SR2，非 SR1）");
        QVERIFY2(code.contains(QStringLiteral("FLASH_ACR_LATENCY_3WS"))
                 && code.contains(QStringLiteral("FLASH_ACR_LATENCY_5WS")),
                 "v2.80：L5 官方两段式提速 3WS→5WS（AHB DIV2→DIV1）");
        QVERIFY2(!code.contains(QStringLiteral("FLASH_ACR_PRFTEN")),
                 "v2.80：L5 的 FLASH_ACR 无 PRFTEN（与 F0/G0/F4 都不同）");
        QVERIFY2(code.contains(QStringLiteral("SCB->CPACR |= ((3UL << 20U) | (3UL << 22U));")),
                 "v2.80：M33 FPU 须在 SystemInit 开 CP10/CP11（官方 system 同款）");
        QVERIFY2(code.contains(QStringLiteral("非安全区")),
                 "v2.80：TrustZone 关闭态——device header 外设别名到 _NS");
    }
    // 2) UART：AHB2ENR + 裸 TXE + 双 APB 分频
    {
        QFile f(repo + QStringLiteral("/src/domain/cm33_l5_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm33_l5_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("RCC->AHB2ENR |= %1;")),
                 "v2.80：L5 端口时钟在 AHB2ENR（非 F4 的 AHB1ENR / G0 的 IOPENR）");
        QVERIFY2(code.contains(QStringLiteral("USART_ISR_TXE")),
                 "v2.80：L5 发送轮询是裸 TXE@7（G0 是 TXE_TXFNF 合并位）");
        QVERIFY2(code.contains(QStringLiteral("PPRE1@8")),
                 "v2.80：L5 双 APB——USART2 按 PPRE1@8 换算 PCLK");
    }
    // 3) 档案注册 + 家族分支
    {
        QFile f(repo + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("CM33L5Profile")),
                 "v2.80：CoreProfileCatalog 须注册 CM33L5Profile");
    }
    {
        QFile f(repo + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("startsWith(QLatin1String(\"STM32L5\"), Qt::CaseInsensitive)")),
                 "v2.80：familyTraitsFor 须把 STM32L5 归 l5 分支");
        QVERIFY2(code.contains(QStringLiteral("STM32L552ZETxQ")),
                 "v2.80：家族 key 反推须映射 l5 → STM32L552ZETxQ 代表器件");
    }
    // 4) CMSIS 核心依赖头：M33 的 core_cm33.h 无条件 include mpu_armv8.h
    {
        QFile f(repo + QStringLiteral("/src/app/project_generator_assets.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_generator_assets.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("mpu_armv8.h")),
                 "v2.80：CMSIS 核心头拷贝列表须含 mpu_armv8.h（core_cm33.h 无条件 include）");
    }
    // 5) 渲染器：M33 SecureFault 向量布局
    {
        QFile f(repo + QStringLiteral("/src/app/project_renderer.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("cpu == QStringLiteral(\"cortex-m33\")")),
                 "v2.80：coreVectorLayoutFor 须给 M33 专属分支（SecureFault@槽7）");
        QVERIFY2(code.contains(QStringLiteral("SecureFault_Handler,          /* M33 专有：槽7 */")),
                 "v2.80：M33 核心异常槽7 = SecureFault_Handler（v7-M 此处是保留）");
    }
}

void TestLayering::v281U5GuardSourcePatterns()
{
    // v2.81：CM33/U5 落地。护栏钉住 U5 与 L5/F4/G0 的关键差异——
    // H7 家族式三输出 PLL1（M/N/R 全 -1）、VOSR SCALE1、AHB3ENR PWR 时钟、
    // LATENCY_4WS + PRFTEN、CFGR1/CFGR2 分离、AHB2ENR1 端口时钟、CFGR2 分频。
    const QString repo = repoRoot();
    // 1) 时钟：PLL1 三输出编码 / VOSR SCALE1 / AHB3ENR / FLASH PRFTEN / CFGR1-2
    {
        QFile f(repo + QStringLiteral("/src/domain/cm33_u5_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm33_u5_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("(0u << RCC_PLL1CFGR_PLL1M_Pos)")),
                 "v2.81：U5 的 PLL1M 写 M-1=0（H7 家族式；非 L5 的单 PLLCFGR）");
        QVERIFY2(code.contains(QStringLiteral("(9u << RCC_PLL1DIVR_PLL1N_Pos)")),
                 "v2.81：U5 的 PLL1N 写 N-1=9（非 L5 的 N 直接值）");
        QVERIFY2(code.contains(QStringLiteral("(0u << RCC_PLL1DIVR_PLL1R_Pos)")),
                 "v2.81：U5 的 PLL1R 写 R-1=0（非 L5 的 (R/2)-1）");
        QVERIFY2(code.contains(QStringLiteral("RCC_PLL1CFGR_PLL1MBOOST_1")),
                 "v2.81：U5 160MHz 必需 MBOOST=DIV4（L5 无此字段）");
        QVERIFY2(code.contains(QStringLiteral("RCC->AHB3ENR |= RCC_AHB3ENR_PWREN;")),
                 "v2.81：U5 的 PWR 时钟在 AHB3ENR（非 L5 的 APB1ENR1）");
        QVERIFY2(code.contains(QStringLiteral("PWR->VOSR = (PWR->VOSR & ~PWR_VOSR_VOS)")),
                 "v2.81：U5 电压档在 PWR->VOSR（非 L5 的 PWR_CR1.VOS）");
        QVERIFY2(code.contains(QStringLiteral("PWR->SVMSR & PWR_SVMSR_ACTVOSRDY")),
                 "v2.81：U5 等 VOSRDY 在 PWR_SVMSR（非 L5 的 SR2_VOSF）");
        QVERIFY2(code.contains(QStringLiteral("FLASH_ACR_LATENCY_4WS"))
                 && code.contains(QStringLiteral("FLASH_ACR_PRFTEN")),
                 "v2.81：U5 单段 LATENCY_4WS + PRFTEN（L5 两段式且无 PRFTEN）");
        QVERIFY2(code.contains(QStringLiteral("RCC->CFGR2 = (RCC->CFGR2 &")),
                 "v2.81：U5 分频在 CFGR2（非 L5 的单 CFGR）");
        QVERIFY2(code.contains(QStringLiteral("RCC->CFGR1 = (RCC->CFGR1 & ~RCC_CFGR1_SW_Msk)")),
                 "v2.81：U5 的 SW 在 CFGR1（非 L5 的 CFGR）");
        QVERIFY2(code.contains(QStringLiteral("非安全区")),
                 "v2.81：TrustZone 关闭态——device header 外设别名到 _NS");
    }
    // 2) UART：AHB2ENR1 + 裸 TXE + CFGR2 分频
    {
        QFile f(repo + QStringLiteral("/src/domain/cm33_u5_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm33_u5_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("RCC->AHB2ENR1 |= %1;")),
                 "v2.81：U5 端口时钟在 AHB2ENR1（非 L5 的 AHB2ENR）");
        QVERIFY2(code.contains(QStringLiteral("USART_ISR_TXE")),
                 "v2.81：U5 发送轮询是裸 TXE@7（G0 是 TXE_TXFNF 合并位）");
        QVERIFY2(code.contains(QStringLiteral("RCC->CFGR2 >> 4")),
                 "v2.81：U5 双 APB——USART2 按 CFGR2.PPRE1@4 换算 PCLK（L5 是 CFGR@8）");
    }
    // 3) 档案注册 + 家族分支
    {
        QFile f(repo + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("CM33U5Profile")),
                 "v2.81：CoreProfileCatalog 须注册 CM33U5Profile");
    }
    {
        QFile f(repo + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("startsWith(QLatin1String(\"STM32U5\"), Qt::CaseInsensitive)")),
                 "v2.81：familyTraitsFor 须把 STM32U5 归 u5 分支");
        QVERIFY2(code.contains(QStringLiteral("STM32U575ZITxQ")),
                 "v2.81：家族 key 反推须映射 u5 → STM32U575ZITxQ 代表器件");
    }
    // 4) 真编译门：reg-u5 组合 + DFP 2.2.1（3.0.0+ 移除设备头）
    {
        QFile f(repo + QStringLiteral("/build.ps1"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 build.ps1");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("Keil.STM32U5xx_DFP.2.2.1.pack")),
                 "v2.81：真编译门须用 DFP 2.2.1（3.0.0+ 移除 compile device header）");
        QVERIFY2(code.contains(QStringLiteral("id = 'reg-u5'")),
                 "v2.81：真编译门须含 reg-u5 组合");
    }
}

void TestLayering::v282H5GuardSourcePatterns()
{
    // v2.82：CM33/H5 落地。护栏钉住 H5 相对 U5 的关键差异——
    // M 直接写值（非 M-1）、SYSCLK 走 P 输出（非 R）、HSE=11b（非 HSI）、
    // VCOSEL 位、VOSCR SCALE0（非 VOSR）、无 PWR 时钟使能、LATENCY_5WS、
    // PPRE3 位宏、AHB2ENR 端口时钟（非 AHB2ENR1）、USART2 APB1LENR（非 APB1ENR1）。
    const QString repo = repoRoot();
    // 1) 时钟：M 直接 / P 输出 / HSE / VCOSEL / VOSCR / 无 PWREN / LATENCY5 / PPRE3
    {
        QFile f(repo + QStringLiteral("/src/domain/cm33_h5_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm33_h5_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("(5u << RCC_PLL1CFGR_PLL1M_Pos)")),
                 "v2.82：H5 的 PLL1M 直接写 5（非 U5 的 M-1=0）");
        QVERIFY2(code.contains(QStringLiteral("(99u << RCC_PLL1DIVR_PLL1N_Pos)")),
                 "v2.82：H5 的 PLL1N 写 N-1=99");
        QVERIFY2(code.contains(QStringLiteral("(1u << RCC_PLL1DIVR_PLL1P_Pos)")),
                 "v2.82：H5 SYSCLK 走 P 输出=P-1=1（非 U5 的 R 输出）");
        QVERIFY2(code.contains(QStringLiteral("RCC_PLL1CFGR_PLL1SRC_0 | RCC_PLL1CFGR_PLL1SRC_1")),
                 "v2.82：H5 PLL1SRC=HSE(11b)，非 U5 的 HSI(10b)");
        QVERIFY2(code.contains(QStringLiteral("RCC_PLL1CFGR_PLL1VCOSEL_Pos")),
                 "v2.82：H5 有 VCOSEL 位（WIDE=0），U5 无此字段");
        QVERIFY2(code.contains(QStringLiteral("RCC_PLL1CFGR_PLL1PEN"))
                 && !code.contains(QStringLiteral("RCC_PLL1CFGR_PLL1REN;")),
                 "v2.82：H5 开 PEN 而非 REN（U5 开 REN）");
        QVERIFY2(code.contains(QStringLiteral("PWR->VOSCR = (PWR->VOSCR & ~PWR_VOSCR_VOS)")),
                 "v2.82：H5 电压档在 PWR->VOSCR（非 U5 的 VOSR）");
        QVERIFY2(code.contains(QStringLiteral("PWR->VOSSR & PWR_VOSSR_ACTVOSRDY")),
                 "v2.82：H5 等 VOSRDY 在 PWR->VOSSR（非 U5 的 SVMSR）");
        QVERIFY2(!code.contains(QStringLiteral("RCC->AHB3ENR |= RCC_AHB3ENR_PWREN;")),
                 "v2.82：H5 无 PWR 时钟使能位（U5 是 AHB3ENR.PWREN）");
        QVERIFY2(code.contains(QStringLiteral("FLASH_ACR_LATENCY_5WS"))
                 && code.contains(QStringLiteral("FLASH_ACR_PRFTEN")),
                 "v2.82：H5 单段 LATENCY_5WS + PRFTEN（U5 是 LATENCY_4WS）");
        QVERIFY2(code.contains(QStringLiteral("RCC_CFGR2_PPRE3_Msk")),
                 "v2.82：H5 CFGR2 有 PPRE3@12（U5 无 PPRE3 位宏）");
        QVERIFY2(code.contains(QStringLiteral("RCC_CR_HSEON")),
                 "v2.82：H5 PLL 源用 HSE（复位需开 HSEON），非 U5 的 HSION");
        QVERIFY2(code.contains(QStringLiteral("SystemCoreClock = 64000000u;")),
                 "v2.82：H5 降级回退 HSI 64MHz（U5 是 MSI 4MHz）");
        QVERIFY2(code.contains(QStringLiteral("非安全区")),
                 "v2.82：TrustZone 关闭态——device header 外设别名到 _NS");
    }
    // 2) UART：AHB2ENR + APB1LENR + AF7 + 裸 TXE + CFGR2 分频
    {
        QFile f(repo + QStringLiteral("/src/domain/cm33_h5_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm33_h5_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("RCC->AHB2ENR |= %1;")),
                 "v2.82：H5 端口时钟在 AHB2ENR（非 U5 的 AHB2ENR1）");
        QVERIFY2(code.contains(QStringLiteral("USART_ISR_TXE")),
                 "v2.82：H5 发送轮询是裸 TXE@7");
        QVERIFY2(code.contains(QStringLiteral("(RCC->CFGR2 >> 4) & 0x7u")),
                 "v2.82：H5 双 APB——USART2 按 CFGR2.PPRE1@4 换算 PCLK");
    }
    {
        QFile f(repo + QStringLiteral("/src/domain/cm33_h5_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm33_h5_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("APB1LENR_USART2EN")),
                 "v2.82：H5 USART2 时钟在 APB1LENR（非 U5 的 APB1ENR1）");
        QVERIFY2(code.contains(QStringLiteral("250000000u")),
                 "v2.82：H5 上限 250MHz（非 U5 的 160MHz）");
    }
    // 3) 注册 + 家族分支
    {
        QFile f(repo + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("CM33H5Profile")),
                 "v2.82：CoreProfileCatalog 须注册 CM33H5Profile");
    }
    {
        QFile f(repo + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("startsWith(QLatin1String(\"STM32H5\"), Qt::CaseInsensitive)")),
                 "v2.82：familyTraitsFor 须把 STM32H5 归 h5 分支");
        QVERIFY2(code.contains(QStringLiteral("STM32H563ZITxQ")),
                 "v2.82：家族 key 反推须映射 h5 → STM32H563ZITxQ 代表器件");
    }
    // 4) 真编译门：reg-h5 组合 + DFP 1.3.0（2.0.0+ 移除设备头）
    {
        QFile f(repo + QStringLiteral("/build.ps1"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 build.ps1");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("Keil.STM32H5xx_DFP.1.3.0.pack")),
                 "v2.82：真编译门须用 DFP 1.3.0（2.0.0+ 移除 compile device header）");
        QVERIFY2(code.contains(QStringLiteral("id = 'reg-h5'")),
                 "v2.82：真编译门须含 reg-h5 组合");
    }
}

void TestLayering::v283C0GuardSourcePatterns()
{
    // v2.83：CM0+/C0 落地。护栏钉住 C0 相对 G0/F0 的关键差异——
    // 无 PLL、HSI 48M 直达、清 SYSDIV/HSIDIV、FLASH LATENCY_1（非 G0 的 2WS）、
    // IOPENR 端口时钟、APBENR1/2、TXE_TXFNF、USART1=PB6/PB7 AF0（非 PA9/PA10）。
    const QString repo = repoRoot();
    // 1) 时钟：无 PLL / SYSDIV+HSIDIV 清零 / LATENCY_0 / HSI / VTOR / DBG
    {
        QFile f(repo + QStringLiteral("/src/domain/cm0_c0_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_c0_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(!code.contains(QStringLiteral("RCC->PLLCFGR")),
                 "v2.83：C0 无 PLL，不得出现 PLLCFGR（G0 才有）");
        QVERIFY2(!code.contains(QStringLiteral("RCC_CR_PLLON")),
                 "v2.83：C0 无 PLL，不得开 PLLON");
        QVERIFY2(code.contains(QStringLiteral("RCC->CR &= ~(RCC_CR_SYSDIV_Msk | RCC_CR_HSIDIV_Msk);")),
                 "v2.83：C0 时钟须清 SYSDIV@2 + HSIDIV@11 两级分频 = ÷1");
        QVERIFY2(code.contains(QStringLiteral("FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_0;")),
                 "v2.83：C0 48MHz = LATENCY_1 = FLASH_ACR_LATENCY_0（G0 是 LATENCY_2）");
        QVERIFY2(code.contains(QStringLiteral("RCC->CR |= RCC_CR_HSION;")),
                 "v2.83：C0 时钟源 HSI 48MHz（非 HSE）");
        QVERIFY2(!code.contains(QStringLiteral("RCC_CR_HSEON")),
                 "v2.83：C0 REG 固定档不碰 HSE");
        QVERIFY2(code.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")),
                 "v2.83：C0 是 M0+ 有 VTOR（F0 的 M0 无该字段不能写）");
        QVERIFY2(code.contains(QStringLiteral("DBG->APBFZ1 |= DBG_APB_FZ1_DBG_WWDG_STOP")),
                 "v2.83：C0 调试外设叫 DBG，冻结看门狗走 APBFZ1");
    }
    // 2) profile：门槛 STM32C0 / 48MHz 上限 / M0+ soft-fp / USART1 PB6-7 AF0
    {
        QFile f(repo + QStringLiteral("/src/domain/cm0_c0_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_c0_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("QStringLiteral(\"cm0-c0\")")),
                 "v2.83：档案 id 须为 cm0-c0");
        QVERIFY2(code.contains(QStringLiteral("STM32C0"), Qt::CaseInsensitive),
                 "v2.83：门槛须认 STM32C0 前缀");
        QVERIFY2(code.contains(QStringLiteral("return 48000000u;")),
                 "v2.83：C0 上限 48MHz");
        QVERIFY2(code.contains(QStringLiteral("thumb/v6-m/nofp")),
                 "v2.83：M0+ multilib 目录 thumb/v6-m/nofp");
        // USART1=PB6/PB7 AF0（不是 G0/F0 的 PA9/PA10 AF1）——方案行末位 0u = AF0
        QVERIFY2(code.contains(QStringLiteral("QStringLiteral(\"GPIOB\"), 6, 7")),
                 "v2.83：USART1 引脚须 PB6/PB7（C0316-DK 实盘）");
    }
    // 3) uart：AF0 原样输出 / IOPENR / APBENR / TXE_TXFNF / PPRE@12
    {
        QFile f(repo + QStringLiteral("/src/domain/cm0_c0_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_c0_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("const unsigned af = plan.af;")),
                 "v2.83：C0 须直接用 plan.af（AF0 合法），不能像 G0 用 !=0 兜底");
        QVERIFY2(!code.contains(QStringLiteral("plan.af != 0u")),
                 "v2.83：不得有 AF0 兜底（会把 USART1 的 AF0 误改成 AF1）");
        QVERIFY2(code.contains(QStringLiteral("RCC->IOPENR |= %1;")),
                 "v2.83：端口时钟在 IOPENR");
        QVERIFY2(code.contains(QStringLiteral("USART_ISR_TXE_TXFNF")),
                 "v2.83：轮询位用 TXE_TXFNF（C0 无裸 TXE）");
        QVERIFY2(code.contains(QStringLiteral("(RCC->CFGR >> 12) & 0x7u")),
                 "v2.83：APB 分频读 CFGR PPRE@12");
    }
    // 4) 注册链路：core_profile / CMakeLists / template_catalog / build.ps1
    {
        QFile f(repo + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("CM0C0Profile cm0c0;")),
                 "v2.83：core_profile 须构造 cm0c0 档案");
        QVERIFY2(code.contains(QStringLiteral("&cm0c0,")),
                 "v2.83：cm0c0 须进档案目录（十三档案）");
    }
    {
        QFile f(repo + QStringLiteral("/src/CMakeLists.txt"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 src/CMakeLists.txt");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("domain/cm0_c0_clock.cpp")),
                 "v2.83：CMakeLists 须含 C0 三件套（首跑漏加致链接未定义符号）");
    }
    {
        QFile f(repo + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("STM32C0"), Qt::CaseInsensitive),
                 "v2.83：FamilyTraits 须认 STM32C0");
        QVERIFY2(code.contains(QStringLiteral("STM32C031C6Tx")),
                 "v2.83：三处 probe 反推须指向 STM32C031C6Tx");
    }
    {
        QFile f(repo + QStringLiteral("/build.ps1"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 build.ps1");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("Keil.STM32C0xx_DFP.1.0.0.pack")),
                 "v2.83：真编译门须用 DFP 1.0.0（2.0.0+ 移除 compile device header）");
        QVERIFY2(code.contains(QStringLiteral("id = 'reg-c0'")),
                 "v2.83：真编译门须含 reg-c0 组合");
    }
    // 5) 生成器零改动：渲染器 M0+ 前缀分支覆盖 cortex-m0plus（C0 不新增专属分支）
}

void TestLayering::v284L0GuardSourcePatterns()
{
    // v2.84：CM0+/L0 落地。护栏钉住 L0 相对 G0/C0 的关键差异——
    // 复位 MSI 2MHz、HSI16 ÷PLLDIV2 ×PLLMUL4（PLLMUL 查表 index / PLLDIV 写值+1）、
    // FLASH LATENCY 单 bit、双 APB PPRE1@8/PPRE2@11、DBGMCU（非 DBG）、
    // 外设时钟 APB1ENR/APB2ENR（非 APBENR1/2）、裸 TXE@7（非 TXE_TXFNF）、
    // USART1=PA9/PA10 + USART2=PA2/PA3 均 AF4（非 G0/C0 的 AF1）。
    const QString repo = repoRoot();
    // 1) 时钟
    {
        QFile f(repo + QStringLiteral("/src/domain/cm0_l0_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_l0_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("uint32_t SystemCoreClock = 2097152u;")),
                 "v2.84：L0 复位默认 MSI 2.097MHz（不是 G0/C0 的 HSI）");
        QVERIFY2(code.contains(QStringLiteral("(1u << RCC_CFGR_PLLMUL_Pos)")),
                 "v2.84：PLLMUL 写 1=×4（查表 index，非直接倍频值）");
        QVERIFY2(code.contains(QStringLiteral("(1u << RCC_CFGR_PLLDIV_Pos)")),
                 "v2.84：PLLDIV 写 1=÷2（写值+1=除数）");
        QVERIFY2(code.contains(QStringLiteral("RCC->CR |= RCC_CR_PLLON;")),
                 "v2.84：L0 32MHz 走 PLL（C0 无 PLL，此句不该出现在 C0）");
        QVERIFY2(code.contains(QStringLiteral("FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY;")),
                 "v2.84：L0 FLASH LATENCY 单 bit=1WS（非 G0 的 LATENCY_2/C0 的 LATENCY_0）");
        QVERIFY2(code.contains(QStringLiteral("RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2")),
                 "v2.84：L0 双 APB PPRE1@8/PPRE2@11（非 G0/C0 单 PPRE@12）");
        QVERIFY2(!code.contains(QStringLiteral("RCC_CR_HSEON")),
                 "v2.84：L0 REG 固定档走内部 HSI，不碰 HSE");
        QVERIFY2(code.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")),
                 "v2.84：L0 是 M0+ 有 VTOR");
        QVERIFY2(code.contains(QStringLiteral("DBGMCU->APB1FZ |= DBGMCU_APB1_FZ_DBG_WWDG_STOP")),
                 "v2.84：L0 调试外设叫 DBGMCU（非 G0/C0 的 DBG）");
    }
    // 2) profile：门槛 STM32L0 / 32MHz 上限 / M0+ soft-fp / USART1 PA9-10 AF4
    {
        QFile f(repo + QStringLiteral("/src/domain/cm0_l0_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_l0_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("QStringLiteral(\"cm0-l0\")")),
                 "v2.84：档案 id 须为 cm0-l0");
        QVERIFY2(code.contains(QStringLiteral("STM32L0"), Qt::CaseInsensitive),
                 "v2.84：门槛须认 STM32L0 前缀");
        QVERIFY2(code.contains(QStringLiteral("return 32000000u;")),
                 "v2.84：L0 上限 32MHz");
        QVERIFY2(code.contains(QStringLiteral("thumb/v6-m/nofp")),
                 "v2.84：M0+ multilib 目录 thumb/v6-m/nofp");
        QVERIFY2(code.contains(QStringLiteral("QStringLiteral(\"GPIOA\"), 9, 10")),
                 "v2.84：USART1 引脚须 PA9/PA10（L072 AF 表实盘）");
    }
    // 3) uart：APB1ENR/APB2ENR / 裸 TXE / 双 APB 读 CFGR / AF4
    {
        QFile f(repo + QStringLiteral("/src/domain/cm0_l0_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_l0_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("RCC->%1 |= %2;")),
                 "v2.84：外设时钟寄存器由方案行给（APB1ENR/APB2ENR）");
        QVERIFY2(code.contains(QStringLiteral("USART_ISR_TXE)")),
                 "v2.84：轮询位用裸 TXE@7（L0 有裸 TXE，非 G0/C0 的 TXE_TXFNF）");
        QVERIFY2(!code.contains(QStringLiteral("USART_ISR_TXE_TXFNF")),
                 "v2.84：不得用 TXE_TXFNF（L0 没有该合并位）");
        QVERIFY2(code.contains(QStringLiteral("(RCC->CFGR >> 8) & 0x7u")),
                 "v2.84：APB1 分频读 CFGR PPRE1@8");
        QVERIFY2(code.contains(QStringLiteral("(RCC->CFGR >> 11) & 0x7u")),
                 "v2.84：APB2 分频读 CFGR PPRE2@11");
    }
    // 4) 注册链路
    {
        QFile f(repo + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("CM0L0Profile cm0l0;")),
                 "v2.84：core_profile 须构造 cm0l0 档案");
        QVERIFY2(code.contains(QStringLiteral("&cm0l0,")),
                 "v2.84：cm0l0 须进档案目录（十四档案）");
    }
    {
        QFile f(repo + QStringLiteral("/src/CMakeLists.txt"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 src/CMakeLists.txt");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("domain/cm0_l0_clock.cpp")),
                 "v2.84：CMakeLists 须含 L0 三件套");
    }
    {
        QFile f(repo + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("STM32L0"), Qt::CaseInsensitive),
                 "v2.84：FamilyTraits 须认 STM32L0");
        QVERIFY2(code.contains(QStringLiteral("STM32L072CZTx")),
                 "v2.84：三处 probe 反推须指向 STM32L072CZTx");
    }
    {
        QFile f(repo + QStringLiteral("/build.ps1"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 build.ps1");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("Keil.STM32L0xx_DFP.2.3.0.pack")),
                 "v2.84：真编译门须用 DFP 2.3.0（3.0.0+ 移除 compile device header）");
        QVERIFY2(code.contains(QStringLiteral("id = 'reg-l0'")),
                 "v2.84：真编译门须含 reg-l0 组合");
    }
    // 5) 生成器零改动：渲染器 M0+ 前缀分支覆盖 cortex-m0plus（L0 不新增专属分支）
}

void TestLayering::v285Gd32f4GuardSourcePatterns()
{
    // v2.85：CM4F/GD32F4 落地。护栏钉住第二份 GD 宏式档案相对 GD32E23x 的关键差异——
    // 独立 RCU_PLL 寄存器 + PMU 升压三步 + SYSCLK 走 PLLP、FMC 不配等待、
    // RCU_AHB1EN 端口时钟、USART_STAT0 + 共享 USART_DATA、APB 位域 @10/@13、AF7。
    const QString repo = repoRoot();
    // 1) 时钟：RCU_PLL 独立寄存器 + PMU 升压 + 走 PLLP + 无 FMC 等待
    {
        QFile f(repo + QStringLiteral("/src/domain/cm4_gd32f4_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm4_gd32f4_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("uint32_t SystemCoreClock = 16000000u;")),
                 "v2.85：GD32F4 复位默认 IRC16M 16MHz");
        QVERIFY2(code.contains(QStringLiteral("RCU_PLL = (25u | (400u << 6u)")),
                 "v2.85：独立 RCU_PLL 寄存器（PSC25/N400，非 E23x 的 CFG0 PLLMF 查表）");
        QVERIFY2(code.contains(QStringLiteral("PMU_CTL |= PMU_CTL_HDEN;")),
                 "v2.85：PMU 升压三步 HDEN/HDRF（GD32F4 独有，E23x 无）");
        QVERIFY2(code.contains(QStringLiteral("PMU_CTL |= PMU_CTL_HDS;")),
                 "v2.85：PMU 升压三步 HDS/HDSRF");
        QVERIFY2(code.contains(QStringLiteral("RCU_CKSYSSRC_PLLP")),
                 "v2.85：SYSCLK 走 PLLP（非 E23x 的 RCU_CKSYSSRC_PLL）");
        QVERIFY2(code.contains(QStringLiteral("const quint32 kTargetHz = 200000000u;")),
                 "v2.85：200MHz 达标档（源码常量 kTargetHz）");
        QVERIFY2(code.contains(QStringLiteral("RCU_APB1_CKAHB_DIV4")),
                 "v2.85：APB1=DIV4（168M 档）");
        QVERIFY2(!code.contains(QStringLiteral("FMC_WS =")),
                 "v2.85：GD32F4 官方 system 不配 FMC 等待（E23x 有 FMC_WS= 赋值）");
        QVERIFY2(!code.contains(QStringLiteral("FMC_WS_PFEN")),
                 "v2.85：GD32F4 FMC 无 PFEN 预取位宏");
        QVERIFY2(code.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")),
                 "v2.85：M4 有 VTOR");
        QVERIFY2(code.contains(QStringLiteral("DBG_CTL1 |= DBG_CTL1_WWDGT_HOLD | DBG_CTL1_FWDGT_HOLD")),
                 "v2.85：看门狗冻结在 DBG_CTL1（E23x 在 CTL0，冻结位分裂）");
    }
    // 2) profile：门槛 GD32F4 / 200MHz 上限 / M4F hard-fp / ABCDEFGHI 端口
    {
        QFile f(repo + QStringLiteral("/src/domain/cm4_gd32f4_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm4_gd32f4_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("QStringLiteral(\"cm4-gd32f4\")")),
                 "v2.85：档案 id 须为 cm4-gd32f4");
        QVERIFY2(code.contains(QStringLiteral("GD32F4"), Qt::CaseInsensitive),
                 "v2.85：门槛须认 GD32F4 前缀");
        QVERIFY2(code.contains(QStringLiteral("200000000u")),
                 "v2.85：上限 200MHz");
        QVERIFY2(code.contains(QStringLiteral("thumb/v7e-m+fp/hard")),
                 "v2.85：M4F hard-float multilib");
        QVERIFY2(code.contains(QStringLiteral("ABCDEFGHI")),
                 "v2.85：GD32F407 端口 A~I（RCU_AHB1EN）");
        QVERIFY2(code.contains(QStringLiteral("RCU_AHB1EN_P%1EN")),
                 "v2.85：端口时钟 RCU_AHB1EN（非 E23x 的 RCU_AHBEN）");
    }
    // 3) uart：USART_STAT0 + 共享 USART_DATA + APB 位域 @13/@10
    {
        QFile f(repo + QStringLiteral("/src/domain/cm4_gd32f4_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm4_gd32f4_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("USART_STAT0(%1) & USART_STAT0_TBE")),
                 "v2.85：状态寄存器 USART_STAT0（非 E23x 的 USART_STAT）");
        QVERIFY2(code.contains(QStringLiteral("USART_DATA(%1) = (uint8_t)ptr[i];")),
                 "v2.85：共享 USART_DATA（非 E23x 的 TDATA 分离）");
        QVERIFY2(code.contains(QStringLiteral("plan.onApb1 ? 10 : 13")),
                 "v2.85：APB1PSC@10 / APB2PSC@13（E23x 是 @8/@11）");
        QVERIFY2(code.contains(QStringLiteral("0x7u"), Qt::CaseInsensitive),
                 "v2.85：AF7 兜底（USART0/1 均 AF7）");
    }
    // 4) 注册链路：CMakeLists / template_catalog / build.ps1
    {
        QFile f(repo + QStringLiteral("/src/CMakeLists.txt"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 CMakeLists.txt");
        QVERIFY2(QString::fromUtf8(f.readAll()).contains(QStringLiteral("domain/cm4_gd32f4_clock.cpp")),
                 "v2.85：CMakeLists 须含 GD32F4 三件套");
    }
    {
        QFile f(repo + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("GD32F4"), Qt::CaseInsensitive),
                 "v2.85：FamilyTraits 须认 GD32F4");
        QVERIFY2(code.contains(QStringLiteral("GD32F407ZG")),
                 "v2.85：三处 probe 反推须指向 GD32F407ZG");
    }
    {
        QFile f(repo + QStringLiteral("/build.ps1"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 build.ps1");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("GigaDevice.GD32F4xx_DFP.3.5.0.pack")),
                 "v2.85：真编译门须用 DFP 3.5.0");
        QVERIFY2(code.contains(QStringLiteral("id = 'reg-gd32f4'")),
                 "v2.85：真编译门须含 reg-gd32f4 组合");
    }
    {
        QFile f(repo + QStringLiteral("/src/app/project_renderer_mains.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer_mains.cpp");
        QVERIFY2(QString::fromUtf8(f.readAll()).contains(QStringLiteral("gdMacroStyle = profile.id().contains(QStringLiteral(\"gd32\"))")),
                 "v2.85：LED 宏式分支须按 id 含 gd32 判定（覆盖 cm4-gd32f4，非仅 cm23- 前缀）");
    }
    // 5) 生成器零改动：内核向量布局 M4 已由 F4 覆盖（GD32F4 不新增向量分支）
}

// v2.169：HC32F460 REG 档案站（M67 家族第十五站）——门禁形态同 gd32f4 段：
// 时钟/uart/profile 三源的关键寄存器实锤 + 四处接线（CMakeLists/template_catalog/
// build.ps1/renderer）。
void TestLayering::v169Hc32F460ProfileGuardSourcePatterns()
{
    const QString repo = repoRoot();
    // 1) clock：HDSC 自有 API 的 200M 达标解（XTAL8 ÷1 ×50 ÷2，VCO 400M）
    {
        QFile f(repo + QStringLiteral("/src/domain/cm4_hc32f460_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm4_hc32f460_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("M4_SYSREG->CMU_PLLCFGR")),
                 "v2.169：PLL 配置寄存器 CMU_PLLCFGR（M/N/P/Q/R 同寄存器，非 GD 的 RCU_PLL）");
        QVERIFY2(code.contains(QStringLiteral("M4_SYSREG->CMU_PLLCR_f.MPLLOFF = 0u;")),
                 "v2.169：使能位是关闭极性（MPLLOFF=0 动作开始，复位 0x01=停止）");
        QVERIFY2(code.contains(QStringLiteral("M4_SYSREG->CMU_CKSWR_f.CKSW = 5u;")),
                 "v2.169：SYSCLK 走 CKSW=101（MPLL；复位默认 MRC=CKSW 1）");
        QVERIFY2(code.contains(QStringLiteral("M4_SYSREG->PWR_MDSWCR = 0x10u;")),
                 "v2.169：200MHz 属超高速模式（DVS=00+DDAS=1111+MDSWCR=0x10，RM §5.4.1）");
        QVERIFY2(code.contains(QStringLiteral("M4_EFM->FRMC_f.FLWT = 5u;")),
                 "v2.169：FLASH 等待 FRMC.FLWT=5（≤200MHz 档，提速前先配）");
        QVERIFY2(code.contains(QStringLiteral("(49u << 8)")),
                 "v2.169：MPLLN=49（寄存值=系数−1，×50）；VCO=400MHz ∈ 240~480");
        QVERIFY2(code.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")),
                 "v2.169：M4 有 VTOR");
        QVERIFY2(code.contains(QStringLiteral("M4_DBGC->MCUSTPCTL_f.SWDTSTP = 1u;")),
                 "v2.169：看门狗冻结在 MCUSTPCTL（HDSC 无 ST 的 DBGMCU 位名族）");
    }
    // 2) profile：门槛 HC32F460 / 200MHz 上限 / M4F hard-fp / AB 端口（pack 头结构体只有 A/B 全口）
    {
        QFile f(repo + QStringLiteral("/src/domain/cm4_hc32f460_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm4_hc32f460_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("QStringLiteral(\"cm4-hc32f460\")")),
                 "v2.169：档案 id 须为 cm4-hc32f460");
        QVERIFY2(code.contains(QStringLiteral("HC32F460"), Qt::CaseInsensitive),
                 "v2.169：门槛须认 HC32F460 前缀");
        QVERIFY2(code.contains(QStringLiteral("200000000u")),
                 "v2.169：上限 200MHz（超高速运行模式）");
        QVERIFY2(code.contains(QStringLiteral("thumb/v7e-m+fp/hard")),
                 "v2.169：M4F hard-float multilib");
        QVERIFY2(code.contains(QStringLiteral("M4_PORT->%1.POUTE = 1u;")),
                 "v2.169：GPIO 推挽只差 POUTE（复位默认 FSEL=0 GPO + 高阻，无时钟门控行）");
    }
    // 3) uart：FCG 位=0 供时钟 / FSEL 直接写 Func 号 / PCLK1S@4 / BRR 商−1 / SR_f.TXE
    {
        QFile f(repo + QStringLiteral("/src/domain/cm4_hc32f460_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm4_hc32f460_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("M4_MSTP->%1_f.%2 = 0u;")),
                 "v2.169：外设时钟 FCG 位=0 供时钟（与 ST/GD 的 |= 使能极性相反）");
        QVERIFY2(code.contains(QStringLiteral("M4_PORT->%1.FSEL = %2u;")),
                 "v2.169：引脚复用 PFSRxy.FSEL（通信功能任意映射，Func 号直写）");
        QVERIFY2(code.contains(QStringLiteral("(M4_SYSREG->CMU_SCFGR >> 4) & 0x7u")),
                 "v2.169：PCLK1S@4..6（USART 挂 PCLK1；GD32F4 的 APB1PSC@10）");
        QVERIFY2(code.contains(QStringLiteral("(16u * baud)) - 1u")),
                 "v2.169：B = C/(16×(DIV_INTEGER+1))，寄存值=商−1（RM 表 25-9）");
        QVERIFY2(code.contains(QStringLiteral("M4_%1->SR_f.TXE")),
                 "v2.169：状态位 SR.TXE@7（位段族，无 GD 的 STAT0 宏名）");
        QVERIFY2(code.contains(QStringLiteral("M4_%1->DR_f.TDR = (uint8_t)ptr[i];")),
                 "v2.169：TDR/RDR 同址共享，写 DR_f.TDR");
    }
    // 4) 注册链路：CMakeLists / template_catalog / build.ps1 / renderer
    {
        QFile f(repo + QStringLiteral("/src/CMakeLists.txt"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 CMakeLists.txt");
        QVERIFY2(QString::fromUtf8(f.readAll()).contains(QStringLiteral("domain/cm4_hc32f460_clock.cpp")),
                 "v2.169：CMakeLists 须含 HC32F460 三件套");
    }
    {
        QFile f(repo + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("HC32F460"), Qt::CaseInsensitive),
                 "v2.169：FamilyTraits 须认 HC32F460");
        QVERIFY2(code.contains(QStringLiteral("HC32F460JETA")),
                 "v2.169：三处 probe 反推须指向 HC32F460JETA");
    }
    {
        QFile f(repo + QStringLiteral("/build.ps1"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 build.ps1");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("HDSC.HC32F460.1.0.7.pack")),
                 "v2.169：真编译门须用 HDSC 1.0.7");
        QVERIFY2(code.contains(QStringLiteral("id = 'reg-hc32f460'")),
                 "v2.169：真编译门须含 reg-hc32f460 组合");
    }
    {
        QFile f(repo + QStringLiteral("/src/app/project_renderer_mains.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer_mains.cpp");
        QVERIFY2(QString::fromUtf8(f.readAll()).contains(QStringLiteral("hc32Style = profile.id().contains(QStringLiteral(\"hc32\"))")),
                 "v2.169：LED 位段式分支须按 id 含 hc32 判定（第三种寄存器形态：PODR/POTR + 端口字母拼名）");
    }
    // 5) 生成器零改动：内核向量布局 M4 已由 F4 覆盖（HC32F460 不新增向量分支；
    //    pack 的 SVD 无 <interrupt> 条目，向量走设备头 IRQn_Type 路径——HeaderIrqs 既有）
}

void TestLayering::v170Gd32f1x0GuardSourcePatterns()
{
    // v2.170：CM3/GD32F1x0 落地。护栏钉住 F1x0 与 E23 站的关键差异——
    // 双主频按器件名前缀分档（F130=48M×6/F150=72M×9）、APB1 一律 DIV2（36M 上限）、
    // FMC_WS 只有 WSCNT 无 PFEN、无 GPIO_TG（LED 翻转走 OCTL 读改写）、
    // USART1 PA2/PA3=AF2（Table 2-9 实锤，与 E23 的 AF4 不同）。
    const QString repo = repoRoot();
    // 1) 时钟：双主频分档 + APB1 DIV2 + 无 PFEN + M3 有 VTOR
    {
        QFile f(repo + QStringLiteral("/src/domain/cm3_gd32f1x0_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm3_gd32f1x0_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("startsWith(QLatin1String(\"GD32F15\"), Qt::CaseInsensitive)")),
                 "v2.170：双主频分档按器件名前缀（GD32F15x→72M，其余→48M）——pdsc 两子族 Dclock 都乐观标 72M");
        QVERIFY2(code.contains(QStringLiteral("RCU_AHB_CKSYS_DIV4 | RCU_APB1_CKAHB_DIV2 | RCU_APB2_CKAHB_DIV1;")),
                 "v2.170：APB1 一律 DIV2（36M 上限，F1x0 特有——E23 两口 APB 都 DIV1）");
        QVERIFY2(code.contains(QStringLiteral("FMC_WS = (FMC_WS & (~FMC_WS_WSCNT))")),
                 "v2.170：FLASH 等待寄存器叫 FMC_WS（WSCNT BITS(0,2)）");
        QVERIFY2(!code.contains(QStringLiteral("FMC_WS_PFEN")),
                 "v2.170：F1x0 的 FMC_WS 无 PFEN 预取位（E23 有——照抄会编译失败）");
        QVERIFY2(code.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")),
                 "v2.170：M3 有 VTOR（core_cm3.h 有该字段）——SystemInit 写 VTOR");
        QVERIFY2(code.contains(QStringLiteral("DBG_CTL0 |= DBG_CTL0_WWDGT_HOLD | DBG_CTL0_FWDGT_HOLD;")),
                 "v2.170：GD32F1x0 调试外设是宏式 DBG_CTL0（位宏带下划线 _HOLD，同 E23）");
        QVERIFY2(code.contains(QStringLiteral("RCU_CFG0_USBDPSC);")),
                 "v2.170：软复位清场含 GD32F130_150 特有的 ADCPSC/USBDPSC（官方 SystemInit 同款）");
        QVERIFY2(!code.contains(QStringLiteral("RCC->")),
                 "v2.170：GD32F1x0 是 GD 宏式寄存器（REG32 函数宏）——不得出现 ST 的 RCC-> 结构体写法");
    }
    // 2) 串口：GD 宏式（STAT_TBE/TDATA/CTL0 位名）+ AF 表铁实锤（USART1=AF2）
    {
        QFile f(repo + QStringLiteral("/src/domain/cm3_gd32f1x0_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm3_gd32f1x0_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("USART_STAT(%1) & USART_STAT_TBE")),
                 "v2.170：GD32F1x0 发送轮询位是 USART_STAT_TBE@7（经典 SR 风格，非 F0/G0 的 ISR/TXE_TXFNF）");
        QVERIFY2(code.contains(QStringLiteral("USART_TDATA(%1) = (uint8_t)ptr[i];")),
                 "v2.170：GD32F1x0 数据口是 TDATA/RDATA 分离寄存器（非 F1 的共享 DR）");
        QVERIFY2(code.contains(QStringLiteral("USART_CTL0_UEN | USART_CTL0_TEN | USART_CTL0_REN")),
                 "v2.170：GD32F1x0 CR1 位名是 UEN/TEN/REN（非 ST 的 UE/TE/RE）");
        QVERIFY2(code.contains(QStringLiteral("GPIO_AFSEL0(")),
                 "v2.170：GD32F1x0 的 AF 编号在 GPIO_AFSEL0/1（4bit/pin，分半寄存器）");
        QVERIFY2(!code.contains(QStringLiteral("GPIOA->")),
                 "v2.170：GD32F1x0 是 GD 宏式寄存器——不得出现 ST 的 GPIOA-> 结构体写法");
    }
    // 3) 档案注册与家族分支（GD32F1 归自己 + extraHeaderDirs 补拷两目录）
    {
        QFile f(repo + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("CM3Gd32f1x0Profile")),
                 "v2.170：CoreProfileCatalog 须注册 CM3Gd32f1x0Profile");
    }
    {
        QFile f(repo + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("startsWith(QLatin1String(\"GD32F1\"), Qt::CaseInsensitive)")),
                 "v2.170：familyTraitsFor 须把 GD32F1x0 归 gd32f1x0 分支（防落回 F1 默认）");
        QVERIFY2(code.contains(QStringLiteral("GD32F130C8")),
                 "v2.170：家族 key 反推须映射 gd32f1x0 → GD32F130C8 代表器件");
        QVERIFY2(code.contains(QStringLiteral("Device/Firmware/Peripherals/inc/")),
                 "v2.170：FamilyTraits 须带 extraHeaderDirs（libopt 全家桶链：Device/Include + Peripherals/inc）");
    }
    // 4) 渲染器：LED 翻转按 id 细分 gd32f1x0（无 GPIO_TG——OCTL 读改写）
    {
        QFile fm(repo + QStringLiteral("/src/app/project_renderer_mains.cpp"));
        QVERIFY2(fm.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer_mains.cpp");
        const QString mainCode = QString::fromUtf8(fm.readAll())
                                        .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(mainCode.contains(QStringLiteral("GPIO_OCTL(LED_PORT) ^= (1u << LED_PIN);")),
                 "v2.170：GD32F1x0 无 GPIO_TG 翻转寄存器——LED 翻转走 GPIO_OCTL 读改写（E23/F4 有 TG）");
        QVERIFY2(mainCode.contains(QStringLiteral("profile.id().contains(QStringLiteral(\"gd32f1x0\"))")),
                 "v2.170：gdMacroStyle 分支须按 id 含 gd32f1x0 细分翻转行（不破坏 E23/F4 的 GPIO_TG）");
    }
}

void TestLayering::v172Swm181GuardSourcePatterns()
{
    // v2.172：CM0/SWM181 落地。护栏钉住 SWM 与 ST/GD/HDSC 的关键差异——
    // 内部 HRC 48M 双档（EN@0/DBL@1 + CLKSEL HFCK/SYS）、M0 无 VTOR、
    // SYS->CLKEN 统一门控、GPIOx->DATA 读写合一、FUNMUX 任意引脚映射、
    // BAUD=SystemCoreClock/16/baud-1、UART0->DATA 单寄存器 + TXIDLE@0。
    const QString repo = repoRoot();
    // 1) 时钟：双档 + 无 VTOR + 无 ST/GD 宏串
    {
        QFile f(repo + QStringLiteral("/src/domain/cm0_swm181_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_swm181_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("void switchToRC24MHz(void)")),
                 "v2.172：SWM181 时钟树须给 RC24M 档（官方 system_SWM181.c 同款）");
        QVERIFY2(code.contains(QStringLiteral("void switchToRC48MHz(void)")),
                 "v2.172：SWM181 时钟树须给 RC48M 档（pdsc Dclock=48M）");
        QVERIFY2(code.contains(QStringLiteral("(1u << SYS_HRCCR_DBL_Pos)")),
                 "v2.172：48M = HRC 24M ×2（SYS_HRCCR.DB L@1），HSE 参数忽略");
        QVERIFY2(code.contains(QStringLiteral("SYS->LRCCR = (1u << SYS_LRCCR_EN_Pos);")),
                 "v2.172：改 HRC 频率前官方要求先切到稳定 LRC 32K");
        QVERIFY2(!code.contains(QStringLiteral("SCB->VTOR")),
                 "v2.172：M0 无 VTOR——不得照抄 M3/M4 的 SCB->VTOR 锚点");
        QVERIFY2(!code.contains(QStringLiteral("RCC->")) && !code.contains(QStringLiteral("RCU_")),
                 "v2.172：SWM181 是 SYS->CLKEN/HRCCR 结构体式，不得出现 ST/GD 寄存器宏串");
    }
    // 2) 串口：FUNMUX + BAUD 公式 + DATA 单寄存器
    {
        QFile f(repo + QStringLiteral("/src/domain/cm0_swm181_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_swm181_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("FUNMUX_UART0_TXD - 100u")),
                 "v2.172：SWM 的 UART 引脚是 FUNMUX 任意映射（TXD=101/RXD=100）");
        QVERIFY2(code.contains(QStringLiteral("UART_CTRL_BAUDEN_Msk")),
                 "v2.172：UART_CTRL.BAUDEN@13 必须写 1（官方 UART_Init 实锤）");
        QVERIFY2(code.contains(QStringLiteral("SystemCoreClock / 16u / baud")),
                 "v2.172：官方波特率公式 = clk/16/baud - 1（非 ST/GD 的半整数除法）");
        QVERIFY2(code.contains(QStringLiteral("->DATA = (uint8_t)ptr[i];")),
                 "v2.172：SWM 收发同一 DATA 寄存器（非 TDR/RDR，非 TDATA/RDATA）");
        QVERIFY2(code.contains(QStringLiteral("UART_CTRL_TXIDLE_Msk")),
                 "v2.172：发送轮询 TXIDLE@0（官方 UART_IsTXBusy 同款）");
        QVERIFY2(!code.contains(QStringLiteral("USART_TDATA")) && !code.contains(QStringLiteral("GPIOA->MODER")),
                 "v2.172：不得出现 GD/ST 的寄存器写法");
    }
    // 3) 档案注册与家族分支（SWM181 归自己 + 两目录补拷）
    {
        QFile f(repo + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        const QString code = QString::fromUtf8(f.readAll());
        QVERIFY2(code.contains(QStringLiteral("cm0_swm181_profile.h")) && code.contains(QStringLiteral("&cm0swm181")),
                 "v2.172：第十八份档案须在 CoreProfileCatalog::all() 注册");
        QFile t(repo + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(t.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString tc = QString::fromUtf8(t.readAll());
        QVERIFY2(tc.contains(QStringLiteral("startsWith(QLatin1String(\"SWM181\"), Qt::CaseInsensitive)")),
                 "v2.172：familyTraitsFor 须把 SWM181 归 swm181 分支（防落回 F1 默认）");
        QVERIFY2(tc.contains(QStringLiteral("CSL/SWM181/CMSIS/DeviceSupport/"))
                 && tc.contains(QStringLiteral("CSL/SWM181/SWM181_StdPeriph_Driver/")),
                 "v2.172：extraHeaderDirs 须补拷 DeviceSupport + StdPeriph 两目录（SWM181.h 壳 + 全家桶）");
        QVERIFY2(tc.contains(QStringLiteral("SWM181xC")),
                 "v2.172：家族 key 反推须映射 swm181 → SWM181xC 代表器件");
        QVERIFY2(tc.contains(QStringLiteral("replace(QLatin1Char('\\\\'), QLatin1Char('/'))")),
                 "v2.172：compile@header 反斜杠路径须归一化（Synwit DFP 实锤，否则误报 MCU-E004）");
    }
    // 4) 渲染器：LED 电平/翻转按 id 走 swm 分支（GPIOx->DATA）
    {
        QFile fm(repo + QStringLiteral("/src/app/project_renderer_mains.cpp"));
        QVERIFY2(fm.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer_mains.cpp");
        const QString mainCode = QString::fromUtf8(fm.readAll())
                                        .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(mainCode.contains(QStringLiteral("LED_PORT->DATA ^= (1u << LED_PIN);")),
                 "v2.172：SWM181 无 ODR/TG/OCTL——LED 翻转走 GPIOx->DATA 读改写");
        QVERIFY2(mainCode.contains(QStringLiteral("swmStyle")),
                 "v2.172：mainSource 须按档案 id 出 swm 分支（不破坏 ST/GD/HDSC）");
    }
    // 5) 真编译门：reg-swm181 + pack 在位
    {
        QFile ps(repo + QStringLiteral("/build.ps1"));
        QVERIFY2(ps.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 build.ps1");
        const QString code = QString::fromUtf8(ps.readAll());
        QVERIFY2(code.contains(QStringLiteral("reg-swm181")),
                 "v2.172：build.ps1 真编译门须含 reg-swm181 组合");
        QVERIFY2(code.contains(QStringLiteral("Synwit.SWM32_DFP.2.0.0.pack")),
                 "v2.172：SWM32 DFP 2.0.0 pack 须在位");
    }
}

void TestLayering::v173Swm181StartupVectorGuard()
{
    // v2.173：启动向量专档必须留在渲染器的布局映射里，靠 device 维度分派，
    // 不得散落到档案或生成器其它位置；槽8/9/10 的魔数与 SRAM_SWITCH 取值钉死。
    const QString repo = repoRoot();
    {
        QFile f(repo + QStringLiteral("/src/app/project_renderer.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer.cpp");
        const QString code = QString::fromUtf8(f.readAll());
        QVERIFY2(code.contains(QStringLiteral("coreVectorLayoutFor(const QString &cpu, const QString &device)")),
                 "v2.173：核心向量布局须带 device 维度，按器件分派而非只按内核");
        QVERIFY2(code.contains(QStringLiteral("coreVectorLayoutFor(coreCpu, device)")),
                 "v2.173：startupSources 须把 device 传进布局函数");
        QVERIFY2(code.contains(QStringLiteral("startsWith(QLatin1String(\"SWM181\"), Qt::CaseInsensitive)")),
                 "v2.173：魔数覆盖须限定 SWM181 系列，不得污染其它 M0 档案");
        QVERIFY2(code.contains(QStringLiteral("layout.table[6]"))
                 && code.contains(QStringLiteral("layout.table[7]"))
                 && code.contains(QStringLiteral("layout.table[8]")),
                 "v2.173：须只覆盖槽8/9/10（table[6..8]），外部中断槽不得被顶掉");
        QVERIFY2(code.contains(QStringLiteral("0x0B11FFACu"))
                 && code.contains(QStringLiteral("0x6000u"))
                 && code.contains(QStringLiteral("(vector_t)0u")),
                 "v2.173：三槽魔数须与官方 startup_SWM181.s 对齐，槽10=SRAM_SWITCH 0");
        QVERIFY2(code.contains(QStringLiteral("IRAM1=0x4000")),
                 "v2.173：须留 SRAM_SWITCH 取 0 而非 GCC/IAR 默认 3 的理由（16K IRAM）");
    }
    {
        QFile t(repo + QStringLiteral("/tests/test_renderer.cpp"));
        QVERIFY2(t.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 test_renderer.cpp");
        QVERIFY2(QString::fromUtf8(t.readAll()).contains(QStringLiteral("swm181StartupVectorMagic")),
                 "v2.173：渲染器单测须钉住槽序与 AIR001 零影响回归锚");
    }
}

void TestLayering::v174Swm190GuardSourcePatterns()
{
    // v2.174：SWM190 是 SWM32 家族第二站，与 181 是另一代寄存器布局——
    // CLKEN0/1 双门控、GPIOx->ODR（非 DATA）、PA0=RX/PA1=TX、BAUD+FRAC 双段、
    // 启动槽10 MEM_CONFIG=0。守卫钉住这些差异，防被 181 口径回灌。
    const QString repo = repoRoot();
    // 1) 时钟档案：双门控 + HRC 48M + DIVx 保留 + ANAC
    {
        QFile f(repo + QStringLiteral("/src/domain/cm0_swm190_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_swm190_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                     .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("void switchTo24MHz(void)"))
                 && code.contains(QStringLiteral("void switchTo48MHz(void)")),
                 "v2.174：SWM190 时钟树须给 RC24/48M 双档（官方 system_SWM190.c 同款 API 名）");
        QVERIFY2(code.contains(QStringLiteral("(1u << SYS_HRCCR_DBL_Pos)")),
                 "v2.174：48M = HRC 24M ×2（SYS_HRCCR.DB L@1）");
        QVERIFY2(code.contains(QStringLiteral("SYS->CLKEN0 |= (1u << SYS_CLKEN0_ANAC_Pos);")),
                 "v2.174：SWM190 SystemInit 只做 CLKEN0 的 ANAC@25，不是 181 的 EN/OSC");
        QVERIFY2(code.contains(QStringLiteral("SYS_CLKSEL_CLK_DIVx_Msk"))
                 && code.contains(QStringLiteral("SYS_CLKSEL_CLK_Pos")),
                 "v2.174：回读须覆盖 CLK_DIVx@1 与 CLK@2（官方分支表）");
        QVERIFY2(!code.contains(QStringLiteral("SCB->VTOR")),
                 "v2.174：M0 无重定位寄存器——不得照抄 M3/M4 锚点");
        QVERIFY2(!code.contains(QStringLiteral("SYS->CLKEN |=")),
                 "v2.174：SWM190 是 CLKEN0/1 双门控，不得出现 181 的单一 CLKEN 写法");
        QVERIFY2(!code.contains(QStringLiteral("RCC->")) && !code.contains(QStringLiteral("RCU_")),
                 "v2.174：不得出现 ST/GD 寄存器宏串");
    }
    // 2) 串口：CLKEN0 + FUNC + BAUD/FRAC 双段 + DATA 单寄存器
    {
        QFile f(repo + QStringLiteral("/src/domain/cm0_swm190_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_swm190_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                     .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("SYS->CLKEN0 |= %1;   /* 端口时钟（A-D 在 CLKEN0） */")),
                 "v2.174：端口时钟须走 CLKEN0（A-D），不是 181 的 CLKEN");
        QVERIFY2(code.contains(QStringLiteral("%1->FUNC%2 = (%1->FUNC%2 & ~(0x0Fu << %3)) | (1u << %3);"))
                 && code.contains(QStringLiteral("%1->INEN &= ~(1u << %2);"))
                 && code.contains(QStringLiteral("%1->INEN |= (1u << %2);")),
                 "v2.174：引脚功能须内联展开官方 PORT_Init 的 4bit FUNC + INEN（链不到 CSL 库），不是 181 的 5bit FUNMUX");
        QVERIFY2(code.contains(QStringLiteral("UART_BAUD_BAUD_Pos"))
                 && code.contains(QStringLiteral("UART_BAUD_FRAC_Pos"))
                 && code.contains(QStringLiteral("UART_CTRL_BAUDEN_Msk")),
                 "v2.174：波特率须 BAUD+FRAC 双段 + BAUDEN@13");
        QVERIFY2(code.contains(QStringLiteral("%1->DATA = (uint8_t)ptr[i];"))
                 && code.contains(QStringLiteral("UART_CTRL_TXIDLE_Msk")),
                 "v2.174：收发同一 DATA + TXIDLE@0 轮询");
        QVERIFY2(!code.contains(QStringLiteral("FUNMUX_UART0_")) && !code.contains(QStringLiteral("TDR")),
                 "v2.174：不得回灌 181 的 FUNMUX 或 ST 的 TDR/RDR");
    }
    // 3) 家族与注册（SWM190 归自己 + 两目录补拷 + 代表器件）
    {
        QFile t(repo + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(t.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString tc = QString::fromUtf8(t.readAll());
        QVERIFY2(tc.contains(QStringLiteral("startsWith(QLatin1String(\"SWM190\"), Qt::CaseInsensitive)")),
                 "v2.174：familyTraitsFor 须把 SWM190 归 swm190 分支（防落回 SWM181）");
        QVERIFY2(tc.contains(QStringLiteral("CSL/SWM190/CMSIS/DeviceSupport/"))
                 && tc.contains(QStringLiteral("CSL/SWM190/SWM190_StdPeriph_Driver/")),
                 "v2.174：extraHeaderDirs 须补拷 DeviceSupport + StdPeriph 两目录");
        QVERIFY2(tc.contains(QStringLiteral("SWM190xB")),
                 "v2.174：家族 key 反推须映射 swm190 → SWM190xB 代表器件（仅 x9/xB 无 xC）");
        QFile c(repo + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(c.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        QVERIFY2(QString::fromUtf8(c.readAll()).contains(QStringLiteral("cm0_swm190_profile.h")),
                 "v2.174：core_profile 须注册第 19 档案");
    }
    // 4) 渲染器：LED 走 ODR（SWM181 的 DATA 分支不得吞掉 190）
    {
        QFile fm(repo + QStringLiteral("/src/app/project_renderer_mains.cpp"));
        QVERIFY2(fm.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer_mains.cpp");
        const QString mainCode = QString::fromUtf8(fm.readAll())
                                        .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(mainCode.contains(QStringLiteral("swm190Style")),
                 "v2.174：mainSource 须按档案 id 出 swm190 分支（与 181 的 swmStyle 分开）");
        QVERIFY2(mainCode.contains(QStringLiteral("LED_PORT->ODR ^= (1u << LED_PIN);")),
                 "v2.174：SWM190 LED 翻转走 ODR（不是 181 的 DATA）");
    }
    // 5) 启动槽10 + 真编译门
    {
        QFile r(repo + QStringLiteral("/src/app/project_renderer.cpp"));
        QVERIFY2(r.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer.cpp");
        const QString code = QString::fromUtf8(r.readAll());
        QVERIFY2(code.contains(QStringLiteral("startsWith(QLatin1String(\"SWM190\"), Qt::CaseInsensitive)")),
                 "v2.174：启动向量须按 device 分派 SWM190");
        QVERIFY2(code.contains(QStringLiteral("MEM_CONFIG=0"))
                 && code.contains(QStringLiteral("layout.table[8]")),
                 "v2.174：仅槽10 覆盖为 MEM_CONFIG=0，槽8/9 保持官方 0");
        QFile ps(repo + QStringLiteral("/build.ps1"));
        QVERIFY2(ps.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 build.ps1");
        QVERIFY2(QString::fromUtf8(ps.readAll()).contains(QStringLiteral("reg-swm190")),
                 "v2.174：build.ps1 真编译门须含 reg-swm190 组合");
    }
}

// v2.175：SWM201 家族第三站。与 SWM190 共用 CSL/SWM2X1 但时钟不同，守卫钉住
// "不误吞 SWM211 / 60M Flash 适应位 / func=2 且无 BAUDEN / 启动保留槽全 0"。
void TestLayering::v175Swm201GuardSourcePatterns()
{
    const QString repo = repoRoot();
    // 1) 时钟：30/60M 双档 + >48M Flash 适应位 + 无 PLL/VTOR
    {
        QFile f(repo + QStringLiteral("/src/domain/cm0_swm201_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_swm201_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                     .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("void switchTo30MHz(void)"))
                 && code.contains(QStringLiteral("void switchTo60MHz(void)")),
                 "v2.175：SWM201 须给官方 RC30/60M 双档 API");
        QVERIFY2(code.contains(QStringLiteral("0x4004A010u"))
                 && code.contains(QStringLiteral("SystemCoreClock > 48000000u")),
                 "v2.175：>48M 必须写官方 Flash 适应位 0x4004A010（60M 档必需）");
        QVERIFY2(code.contains(QStringLiteral("SYS->CLKEN0 |= (1u << SYS_CLKEN0_ANAC_Pos);")),
                 "v2.175：SWM201 SystemInit 只做 CLKEN0 的 ANAC@25");
        QVERIFY2(!code.contains(QStringLiteral("SCB->VTOR"))
                 && !code.contains(QStringLiteral("PLL_LOCK"))
                 && !code.contains(QStringLiteral("RCC->")),
                 "v2.175：M0 无重定位寄存器、SWM201 无 PLL、不得出现 ST 寄存器");
    }
    // 2) 串口：func=2 + BAUD/FRAC 双段但**无 BAUDEN** + DATA 单寄存器
    {
        QFile f(repo + QStringLiteral("/src/domain/cm0_swm201_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_swm201_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                     .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("| (2u << %3);")),
                 "v2.175：SWM201 PA0=RX/PA1=TX 的 func=2（190 是 func=1）");
        QVERIFY2(code.contains(QStringLiteral("UART_BAUD_BAUD_Pos"))
                 && code.contains(QStringLiteral("UART_BAUD_FRAC_Pos")),
                 "v2.175：波特率须 BAUD+FRAC 双段");
        QVERIFY2(!code.contains(QStringLiteral("BAUDEN")),
                 "v2.175：**SWM201 无 BAUDEN 位**，不得照抄 190 的 BAUDEN@13");
        QVERIFY2(code.contains(QStringLiteral("%1->DATA = (uint8_t)ptr[i];"))
                 && code.contains(QStringLiteral("UART_CTRL_TXIDLE_Msk")),
                 "v2.175：收发同一 DATA + TXIDLE@0 轮询");
    }
    // 3) 家族：共用 CSL/SWM2X1 两目录补拷 + 代表器件 + 第 20 档案
    {
        QFile t(repo + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(t.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString tc = QString::fromUtf8(t.readAll());
        QVERIFY2(tc.contains(QStringLiteral("startsWith(QLatin1String(\"SWM201\"), Qt::CaseInsensitive)")),
                 "v2.175：familyTraitsFor 须把 SWM201 归 swm201 分支");
        QVERIFY2(tc.contains(QStringLiteral("CSL/SWM2X1/CMSIS/DeviceSupport/"))
                 && tc.contains(QStringLiteral("CSL/SWM2X1/SWM2X1_StdPeriph_Driver/")),
                 "v2.175：extraHeaderDirs 须补拷共用的 SWM2X1 两目录");
        QVERIFY2(tc.contains(QStringLiteral("SWM201x6")),
                 "v2.175：家族 key 反推须映射 swm201 → SWM201x6 代表器件");
        QVERIFY2(tc.contains(QStringLiteral("f.regDeviceHeader = QStringLiteral(\"SWM201.h\")")),
                 "v2.175：SWM2X1.h 是 #error 宏分派壳且 pdsc 无 define——必须重定向到自足的 SWM201.h，否则真编译报位宏未声明");
        QFile c(repo + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(c.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        QVERIFY2(QString::fromUtf8(c.readAll()).contains(QStringLiteral("cm0_swm201_profile.h")),
                 "v2.175：core_profile 须注册第 20 档案");
    }
    // 4) 渲染器 LED ODR + 启动向量全 0 + 真编译门
    {
        QFile fm(repo + QStringLiteral("/src/app/project_renderer_mains.cpp"));
        QVERIFY2(fm.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer_mains.cpp");
        QVERIFY2(QString::fromUtf8(fm.readAll()).contains(QStringLiteral("swm201Style")),
                 "v2.175：mainSource 须按档案 id 出 swm201 分支（与 181 的 swmStyle 分开）");
        QFile r(repo + QStringLiteral("/src/app/project_renderer.cpp"));
        QVERIFY2(r.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer.cpp");
        const QString rv = QString::fromUtf8(r.readAll());
        QVERIFY2(rv.contains(QStringLiteral("startsWith(QLatin1String(\"SWM201\"), Qt::CaseInsensitive)")),
                 "v2.175：启动向量须按 device 分派 SWM201");
        QVERIFY2(rv.contains(QStringLiteral("SWM201 官方 startup：保留槽填 0")),
                 "v2.175：保留槽 4..10/12..13 须置 0，照抄官方 startup");
        QFile ps(repo + QStringLiteral("/build.ps1"));
        QVERIFY2(ps.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 build.ps1");
        QVERIFY2(QString::fromUtf8(ps.readAll()).contains(QStringLiteral("reg-swm201")),
                 "v2.175：build.ps1 真编译门须含 reg-swm201 组合");
        QFile tr(repo + QStringLiteral("/tests/test_renderer.cpp"));
        QVERIFY2(tr.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 test_renderer.cpp");
        QVERIFY2(QString::fromUtf8(tr.readAll()).contains(QStringLiteral("swm201StartupVectorZeros")),
                 "v2.175：渲染器单测须钉住槽序与 181/190 零污染回归锚");
    }
}

// v2.176：SWM211 家族第四站。与 SWM201 共用 CSL/SWM2X1，守卫钉住
// "regDeviceHeader 重定向 / 60M PLL + PLLLOCK / ROM IAP Flash 适应（0x110004C1，
// 非 201 的 0x4004A010）/ func=3 且无 BAUDEN / BACKUP[3]+PGACR / 启动保留槽全 0 / CI 38"。
void TestLayering::v176Swm211GuardSourcePatterns()
{
    const QString repo = repoRoot();
    // 1) 时钟：HRC 12M → PLL 60M + ROM IAP Flash 适应 + BACKUP[3]/PGACR + 无 VTOR/ST 寄存器
    {
        QFile f(repo + QStringLiteral("/src/domain/cm0_swm211_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_swm211_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                     .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("void switchTo12MHz(void)"))
                 && code.contains(QStringLiteral("void PLLInit(void)")),
                 "v2.176：SWM211 须给官方 switchTo12MHz/PLLInit API（HRC 12M 固定档）");
        QVERIFY2(code.contains(QStringLiteral("SYS_PLLDIV_INDIV_Pos"))
                 && code.contains(QStringLiteral("SYS->PLLLOCK")),
                 "v2.176：须写 PLLDIV 分频并等 PLLLOCK（SWM 家族首个 PLL 档；PLLLOCK 是 SYS 结构体成员，非独立位宏）");
        QVERIFY2(code.contains(QStringLiteral("0x110004C1u"))
                 && code.contains(QStringLiteral("0x0B11FFACu")),
                 "v2.176：Flash 适应必须走 ROM IAP（函数指针 0x110004C1 + flag 0x0B11FFAC）");
        QVERIFY2(!code.contains(QStringLiteral("0x4004A010u")),
                 "v2.176：**不得照抄 201 的直写 0x4004A010**——211 官方走 ROM IAP，直写是未定义行为");
        QVERIFY2(code.contains(QStringLiteral("SYS->BACKUP[3]"))
                 && code.contains(QStringLiteral("SYS->PGACR"))
                 && code.contains(QStringLiteral("SYS->CHIPID[3]")),
                 "v2.176：官方 SystemInit 的 BACKUP[3] HRC trim 恢复与 PGACR CHIPID trim 不得省略");
        QVERIFY2(code.contains(QStringLiteral("SYS->CLKEN0 |= (1u << SYS_CLKEN0_ANAC_Pos);")),
                 "v2.176：SWM211 SystemInit 前半只做 CLKEN0 的 ANAC@25");
        QVERIFY2(!code.contains(QStringLiteral("SCB->VTOR")) && !code.contains(QStringLiteral("RCC->")),
                 "v2.176：M0 无重定位寄存器、不得出现 ST 寄存器");
    }
    // 2) 串口：func=3 + BAUD/FRAC 双段但**无 BAUDEN** + DATA 单寄存器
    {
        QFile f(repo + QStringLiteral("/src/domain/cm0_swm211_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_swm211_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                     .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("| (3u << %3);")),
                 "v2.176：SWM211 PA0=RX/PA1=TX 的 func=3（190 是 1、201 是 2，三代各不同）");
        QVERIFY2(code.contains(QStringLiteral("UART_BAUD_BAUD_Pos"))
                 && code.contains(QStringLiteral("UART_BAUD_FRAC_Pos")),
                 "v2.176：波特率须 BAUD+FRAC 双段");
        QVERIFY2(!code.contains(QStringLiteral("BAUDEN")),
                 "v2.176：**SWM211 无 BAUDEN 位**，不得照抄 190 的 BAUDEN@13（v2.170/175 同款注释坑）");
        QVERIFY2(code.contains(QStringLiteral("%1->DATA = (uint8_t)ptr[i];"))
                 && code.contains(QStringLiteral("UART_CTRL_TXIDLE_Msk")),
                 "v2.176：收发同一 DATA + TXIDLE@0 轮询");
    }
    // 3) 家族：共用 CSL/SWM2X1 两目录补拷 + regDeviceHeader 重定向 + 代表器件 + 第 21 档案
    {
        QFile t(repo + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(t.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString tc = QString::fromUtf8(t.readAll());
        QVERIFY2(tc.contains(QStringLiteral("startsWith(QLatin1String(\"SWM211\"), Qt::CaseInsensitive)")),
                 "v2.176：familyTraitsFor 须把 SWM211 归 swm211 分支");
        QVERIFY2(tc.contains(QStringLiteral("SWM211x8")),
                 "v2.176：家族 key 反推须映射 swm211 → SWM211x8 代表器件（唯一型号）");
        QVERIFY2(tc.contains(QStringLiteral("f.regDeviceHeader = QStringLiteral(\"SWM211.h\")")),
                 "v2.176：SWM2X1.h 是 #error 宏分派壳且 pdsc 无 define——必须重定向到自足的 SWM211.h（201 同款坑）");
        QFile c(repo + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(c.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        QVERIFY2(QString::fromUtf8(c.readAll()).contains(QStringLiteral("cm0_swm211_profile.h")),
                 "v2.176：core_profile 须注册第 21 档案");
    }
    // 4) 渲染器 LED ODR + 启动向量全 0 + 真编译门
    {
        QFile fm(repo + QStringLiteral("/src/app/project_renderer_mains.cpp"));
        QVERIFY2(fm.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer_mains.cpp");
        QVERIFY2(QString::fromUtf8(fm.readAll()).contains(QStringLiteral("swm211Style")),
                 "v2.176：mainSource 须按档案 id 出 swm211 分支（与 190/201 并列钉住）");
        QFile r(repo + QStringLiteral("/src/app/project_renderer.cpp"));
        QVERIFY2(r.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer.cpp");
        const QString rv = QString::fromUtf8(r.readAll());
        QVERIFY2(rv.contains(QStringLiteral("startsWith(QLatin1String(\"SWM211\"), Qt::CaseInsensitive)")),
                 "v2.176：启动向量须按 device 分派 SWM211");
        QVERIFY2(rv.contains(QStringLiteral("SWM211 官方 startup：保留槽填 0")),
                 "v2.176：保留槽 4..10/12..13 须置 0，照抄官方 startup（arm/gcc，IAR 无）");
        QFile ps(repo + QStringLiteral("/build.ps1"));
        QVERIFY2(ps.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 build.ps1");
        QVERIFY2(QString::fromUtf8(ps.readAll()).contains(QStringLiteral("reg-swm211")),
                 "v2.176：build.ps1 真编译门须含 reg-swm211 组合");
        QFile tr(repo + QStringLiteral("/tests/test_renderer.cpp"));
        QVERIFY2(tr.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 test_renderer.cpp");
        QVERIFY2(QString::fromUtf8(tr.readAll()).contains(QStringLiteral("swm211StartupVectorZeros")),
                 "v2.176：渲染器单测须钉住槽序与既有家族零污染回归锚");
    }
}

// v2.177：SWM260 M0 收官站守卫——CSL 独立（SWM260.h 自足）、48M HRC DBL 档、
// 直写 Flash 适应（非 211 ROM IAP）、UART0 PORTD func=1 + BAUDEN 必须有 +
// 无 FRAC 纯整数分频、槽 4..10/12..13 全 0、CI 39 组。
// v2.178：SWM320 首个 soft M4 守卫——CSL 独立（SWM320.h 自足）、120M PLL 档 +
// ROM IAP 四档（0x11000681 每档独立参数对）、FUNMUX 通用映射（PORT 单例 + SEL/
// MUX0）、GPIO DATA 读写合一（同 181，无 ODR）、BAUDEN 必须有 + 无 FRAC、
// M4 有 VTOR 锚点、CI 40 组。
void TestLayering::v178Swm320GuardSourcePatterns()
{
    const QString repo = repoRoot();
    // 1) 时钟：120M PLL 固定档 + ROM IAP 四档 + VTOR 锚点（M4）
    {
        QFile f(repo + QStringLiteral("/src/domain/cm4_swm320_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm4_swm320_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                     .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("void switchCLK_PLL(void)"))
                 && code.contains(QStringLiteral("void PLLInit(void)")),
                 "v2.178：SWM320 须给官方 switchCLK_PLL/PLLInit API（120M PLL 固定档）");
        QVERIFY2(code.contains(QStringLiteral("(5u << SYS_PLLDIV_INDIV_Pos)"))
                 && code.contains(QStringLiteral("(60u << SYS_PLLDIV_FBDIV_Pos)"))
                 && code.contains(QStringLiteral("SYS->PLLLOCK")),
                 "v2.178：须写官方 PLL 实参（INDIV=5/FB=60/OUT=÷8 → 120M）并等 PLLLOCK");
        QVERIFY2(code.contains(QStringLiteral("0x11000681u"))
                 && code.contains(QStringLiteral("0xabfc7a6eu")),
                 "v2.178：Flash 适应必须走 ROM IAP 四档（320 专属 0x11000681，120 档 0xabfc7a6e）");
        QVERIFY2(!code.contains(QStringLiteral("0x110004C1u")) && !code.contains(QStringLiteral("0x4004A010u")),
                 "v2.178：**不得回灌 211 的 IAP 地址或 201/260 的直写**——320 是独立 ROM IAP 四档");
        QVERIFY2(code.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;")),
                 "v2.178：M4 有重定位寄存器——SystemInit 须写 VTOR 锚点（与 M0 档案的关键差异）");
        QVERIFY2(code.contains(QStringLiteral("SYS->CLKEN |= (1u << SYS_CLKEN_ANAC_Pos);")),
                 "v2.178：SWM320 SystemInit 做 CLKEN 的 ANAC@22 + 官方保守 120 档");
        QVERIFY2(!code.contains(QStringLiteral("RCC->")) && !code.contains(QStringLiteral("RCU_")),
                 "v2.178：不得出现 ST/GD 寄存器");
    }
    // 2) 串口：FUNMUX 通用映射 + BAUDEN 必须有 + 无 FRAC 纯整数分频 + DATA 单寄存器
    {
        QFile f(repo + QStringLiteral("/src/domain/cm4_swm320_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm4_swm320_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                     .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("PORT->PORTA_SEL")) && code.contains(QStringLiteral("PORT->PORTA_MUX0")),
                 "v2.178：SWM320 的 PORT 复用是 **FUNMUX 通用映射**（PORT 单例 + SEL 2bit/pin + MUX0 5bit/pin），非 M0 家族 FUNC0/1");
        QVERIFY2(!code.contains(QStringLiteral("FUNC0")),
                 "v2.178：**不得出现 M0 家族的 FUNC0/1 4bit/pin 机制**——320 是 SEL/MUX 代际");
        QVERIFY2(code.contains(QStringLiteral("UART_CTRL_BAUDEN_Msk")),
                 "v2.178：**SWM320 的波特率使能位 @13 必须写 1**（同 190/260；201/211 无此位宏）");
        QVERIFY2(!code.contains(QStringLiteral("UART_BAUD_FRAC")),
                 "v2.178：**SWM320 BAUD 无 FRAC**——纯整数分频，不得照抄 201 的 FRAC 行");
        QVERIFY2(code.contains(QStringLiteral("SystemCoreClock / 16u / baud - 1u")),
                 "v2.178：BAUD 公式须官方 SystemCoreClock/16/baud - 1 逐句等价");
        QVERIFY2(code.contains(QStringLiteral("%1->DATA = (uint8_t)ptr[i];"))
                 && code.contains(QStringLiteral("UART_CTRL_TXIDLE_Msk")),
                 "v2.178：收发同一 DATA + TXIDLE@0 轮询");
    }
    // 3) 家族：CSL/SWM320 两目录补拷 + SWM320.h + 代表器件 + 第 23 档案
    {
        QFile t(repo + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(t.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString tc = QString::fromUtf8(t.readAll());
        QVERIFY2(tc.contains(QStringLiteral("startsWith(QLatin1String(\"SWM320\"), Qt::CaseInsensitive)")),
                 "v2.178：familyTraitsFor 须把 SWM320 归 swm320 分支");
        QVERIFY2(tc.contains(QStringLiteral("SWM320xC")),
                 "v2.178：家族 key 反推须映射 swm320 → SWM320xC 代表器件");
        QVERIFY2(tc.contains(QStringLiteral("CSL/SWM320/SWM320_StdPeriph_Driver/")),
                 "v2.178：须补拷 CSL/SWM320 两目录（CSL 独立）");
        QFile c(repo + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(c.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        QVERIFY2(QString::fromUtf8(c.readAll()).contains(QStringLiteral("cm4_swm320_profile.h")),
                 "v2.178：core_profile 须注册第 23 档案");
    }
    // 4) 渲染器 LED DATA 分支（同 181，无 ODR）+ 真编译门
    {
        QFile fm(repo + QStringLiteral("/src/app/project_renderer_mains.cpp"));
        QVERIFY2(fm.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer_mains.cpp");
        const QString mv = QString::fromUtf8(fm.readAll());
        QVERIFY2(mv.contains(QStringLiteral("swm320Style")),
                 "v2.178：mainSource 须按档案 id 出 swm320 分支（GPIO DATA 读写合一，同 181）");
        QVERIFY2(!mv.contains(QStringLiteral("swm320Style || swm190Style")),
                 "v2.178：swm320 **不得并入 ODR 分支**——320 无 ODR，DATA 与 ODR 是两代 GPIO");
        QFile ps(repo + QStringLiteral("/build.ps1"));
        QVERIFY2(ps.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 build.ps1");
        QVERIFY2(QString::fromUtf8(ps.readAll()).contains(QStringLiteral("reg-swm320")),
                 "v2.178：build.ps1 真编译门须含 reg-swm320 组合");
        QFile c2(repo + QStringLiteral("/tests/test_core_profile.cpp"));
        QVERIFY2(c2.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 test_core_profile.cpp");
        QVERIFY2(QString::fromUtf8(c2.readAll()).contains(QStringLiteral("cm4swm320ClockPll120M")),
                 "v2.178：core_profile 单测须钉住 120M PLL/ROM IAP 四档/FUNMUX 串口");
    }
}

// v2.179：SWM341 首个 CM33 SWM 站——CM33+DSP+SP_FPU（hard，thumb/v8-m.main+fp/hard
// 同 cm33 站）、120M PLL（官方 XTAL 档改 HRC 20M 同分频比）、ROM IAP 三参数五档
// （0x11000431）、UART BAUD/FRAC 无 BAUDEN、GPIO ODR（混合代际）、启动槽7无
// SecureFault、CI 41 组。
void TestLayering::v179Swm341GuardSourcePatterns()
{
    const QString repo = repoRoot();
    // 1) 时钟：120M PLL（HRC 源同 320 分频比）+ ROM IAP 三参数五档 + VTOR/CPACR
    {
        QFile f(repo + QStringLiteral("/src/domain/cm33_swm341_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm33_swm341_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                     .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("void switchToPLL(uint32_t div8)"))
                 && code.contains(QStringLiteral("void PLLInit(void)")),
                 "v2.179：SWM341 须给官方 switchToPLL/PLLInit API（120M PLL 固定档）");
        QVERIFY2(code.contains(QStringLiteral("(5u << SYS_PLLDIV_INDIV_Pos)"))
                 && code.contains(QStringLiteral("(60u << SYS_PLLDIV_FBDIV_Pos)"))
                 && code.contains(QStringLiteral("SYS->PLLLOCK")),
                 "v2.179：须写 PLL 实参（HRC 20M IN5/FB60/OUT÷8 → 120M）并等 PLLLOCK");
        QVERIFY2(code.contains(QStringLiteral("0x11000431u"))
                 && code.contains(QStringLiteral("0x0B11FFACu"))
                 && code.contains(QStringLiteral("0x11C89u")),
                 "v2.179：Flash 适应必须走 ROM IAP 三参数五档（341 专属 0x11000431，120 档 0x11C89）");
        QVERIFY2(!code.contains(QStringLiteral("0x11000681u")) && !code.contains(QStringLiteral("0x4004A010u")),
                 "v2.179：**不得回灌 320 的四档 IAP 地址或 201/260 的直写**——341 是独立三参数五档");
        QVERIFY2(code.contains(QStringLiteral("SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;"))
                 && code.contains(QStringLiteral("SCB->CPACR")),
                 "v2.179：CM33 有 VTOR + FPU——SystemInit 须写 VTOR 锚点与 CPACR 开 CP10/CP11");
        QVERIFY2(code.contains(QStringLiteral("SYS_CLKEN0_ANAC_Pos")),
                 "v2.179：SWM341 SystemInit 做 CLKEN0 的 ANAC 模拟供电 + 官方保守 150 档");
        QVERIFY2(!code.contains(QStringLiteral("RCC->")) && !code.contains(QStringLiteral("RCU_")),
                 "v2.179：不得出现 ST/GD 寄存器");
    }
    // 2) 串口：FUNC0/1 4bit 固定复用（PA12/13 func=1）+ BAUD/FRAC 双段 + 无 BAUDEN
    {
        QFile f(repo + QStringLiteral("/src/domain/cm33_swm341_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm33_swm341_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                     .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("%1->FUNC%2 = (%1->FUNC%2 & ~(0x0Fu << %3)) | (1u << %3);")),
                 "v2.179：SWM341 的 PORT 复用是 FUNC0/1 4bit/pin 固定复用（PA12=RX/PA13=TX func=1），非 320 FUNMUX");
        QVERIFY2(!code.contains(QStringLiteral("PORT->PORTA_SEL")),
                 "v2.179：**不得出现 320 的 FUNMUX 通用映射**——341 是固定复用代际");
        QVERIFY2(!code.contains(QStringLiteral("UART_CTRL_BAUDEN_Msk")),
                 "v2.179：**SWM341 无波特率使能位**（同 201/211，异于 190/260/320）");
        QVERIFY2(code.contains(QStringLiteral("UART_BAUD_FRAC_Msk")),
                 "v2.179：**SWM341 BAUD 有 FRAC**——((clk/baud)-1)/16 与 %16 双段（官方 UART_Init）");
        QVERIFY2(code.contains(QStringLiteral("%1->DATA = (uint8_t)ptr[i];"))
                 && code.contains(QStringLiteral("UART_CTRL_TXIDLE_Msk")),
                 "v2.179：收发同一 DATA + TXIDLE@0 轮询");
    }
    // 3) 家族：CSL/SWM341 两目录补拷 + SWM341.h + 代表器件 + 第 24 档案
    {
        QFile t(repo + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(t.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString tc = QString::fromUtf8(t.readAll());
        QVERIFY2(tc.contains(QStringLiteral("startsWith(QLatin1String(\"SWM341\"), Qt::CaseInsensitive)")),
                 "v2.179：familyTraitsFor 须把 SWM341 归 swm341 分支");
        QVERIFY2(tc.contains(QStringLiteral("SWM341xE")),
                 "v2.179：家族 key 反推须映射 swm341 → SWM341xE 代表器件");
        QVERIFY2(tc.contains(QStringLiteral("CSL/SWM341/SWM341_StdPeriph_Driver/")),
                 "v2.179：须补拷 CSL/SWM341 两目录（CSL 独立）");
        QFile c(repo + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(c.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        QVERIFY2(QString::fromUtf8(c.readAll()).contains(QStringLiteral("cm33_swm341_profile.h")),
                 "v2.179：core_profile 须注册第 24 档案");
    }
    // 4) 渲染器：LED ODR 分支（同 190/201/211/260）+ 启动槽7无 SecureFault + 真编译门
    {
        QFile fm(repo + QStringLiteral("/src/app/project_renderer_mains.cpp"));
        QVERIFY2(fm.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer_mains.cpp");
        const QString mv = QString::fromUtf8(fm.readAll());
        QVERIFY2(mv.contains(QStringLiteral("swm341Style")),
                 "v2.179：mainSource 须按档案 id 出 swm341 分支（GPIO ODR，同 190/201/211/260）");
        QVERIFY2(!mv.contains(QStringLiteral("swm341Style || swm320Style")),
                 "v2.179：swm341 **不得并入 DATA 分支**——341 有 ODR，与 320 两代 GPIO");
        QFile pr(repo + QStringLiteral("/src/app/project_renderer.cpp"));
        QVERIFY2(pr.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer.cpp");
        const QString pv = QString::fromUtf8(pr.readAll());
        QVERIFY2(pv.contains(QStringLiteral("SWM341")) && pv.contains(QStringLiteral("无 SecureFault")),
                 "v2.179：启动向量须按 device 给 SWM341 专档——槽7/8/9/10/13 官方填 0（无 TrustZone）");
        QFile ps(repo + QStringLiteral("/build.ps1"));
        QVERIFY2(ps.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 build.ps1");
        QVERIFY2(QString::fromUtf8(ps.readAll()).contains(QStringLiteral("reg-swm341")),
                 "v2.179：build.ps1 真编译门须含 reg-swm341 组合");
        QFile c2(repo + QStringLiteral("/tests/test_core_profile.cpp"));
        QVERIFY2(c2.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 test_core_profile.cpp");
        QVERIFY2(QString::fromUtf8(c2.readAll()).contains(QStringLiteral("cm33swm341ClockPll120M")),
                 "v2.179：core_profile 单测须钉住 120M PLL/ROM IAP 五档/BAUD+FRAC 串口");
    }
}
void TestLayering::v177Swm260GuardSourcePatterns()
{
    const QString repo = repoRoot();
    // 1) 时钟：48M HRC DBL 固定档 + 直写 Flash 适应 + 无 211 全套
    {
        QFile f(repo + QStringLiteral("/src/domain/cm0_swm260_clock.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_swm260_clock.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                     .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("void switchTo24MHz(void)"))
                 && code.contains(QStringLiteral("void switchTo48MHz(void)")),
                 "v2.177：SWM260 须给官方 switchTo24/48MHz 双档（HRC DBL 固定档）");
        QVERIFY2(code.contains(QStringLiteral("SYS_HRCCR_DBL_Pos")),
                 "v2.177：须写 HRCCR DBL 位（0=24M/1=48M，官方默认档 48M）");
        QVERIFY2(code.contains(QStringLiteral("0x4004A010u")) && code.contains(QStringLiteral("(2u << 16)")),
                 "v2.177：Flash 适应须直写 0x4004A010 |= 2<<16（同 201 直写风格）");
        QVERIFY2(!code.contains(QStringLiteral("0x110004C1u")),
                 "v2.177：**不得照抄 211 的 ROM IAP 0x110004C1**——260 官方是直写");
        QVERIFY2(!code.contains(QStringLiteral("void PLLInit(void)"))
                 && !code.contains(QStringLiteral("SYS->BACKUP"))
                 && !code.contains(QStringLiteral("SYS->PGACR")),
                 "v2.177：官方默认档不走 PLL/BACKUP/PGACR——260 的 SystemInit 极简（只 ANAC）");
        QVERIFY2(code.contains(QStringLiteral("SYS->CLKEN0 |= (1u << SYS_CLKEN0_ANAC_Pos);")),
                 "v2.177：SWM260 SystemInit 只做 CLKEN0 的 ANAC");
        QVERIFY2(!code.contains(QStringLiteral("SCB->VTOR")) && !code.contains(QStringLiteral("RCC->")),
                 "v2.177：M0 无重定位寄存器、不得出现 ST 寄存器");
    }
    // 2) 串口：PORTD func=1 + BAUDEN 必须有 + 无 FRAC 纯整数分频 + DATA 单寄存器
    {
        QFile f(repo + QStringLiteral("/src/domain/cm0_swm260_uart.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 cm0_swm260_uart.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                     .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("PORTD PIN4=TX/PIN5=RX func=1"))
                 && code.contains(QStringLiteral("| (1u << %3);")),
                 "v2.177：SWM260 UART0 引脚在 PORTD PIN4=TX/PIN5=RX 且 func=1（**不在 PA0/PA1**）");
        QVERIFY2(code.contains(QStringLiteral("UART_CTRL_BAUDEN_Msk")),
                 "v2.177：**SWM260 的波特率使能位 @13 必须写 1**（同 190；201/211 无此位，260 官方 UART_Init 实锤）");
        QVERIFY2(!code.contains(QStringLiteral("UART_BAUD_FRAC")),
                 "v2.177：**SWM260 BAUD 无 FRAC**——纯整数分频（TXD/RXD 读位占 14/15），不得照抄 201 的 FRAC 行");
        QVERIFY2(code.contains(QStringLiteral("SystemCoreClock / 16u / baud - 1u")),
                 "v2.177：BAUD 公式须官方 SystemCoreClock/16/baud - 1 逐句等价");
        QVERIFY2(code.contains(QStringLiteral("%1->DATA = (uint8_t)ptr[i];"))
                 && code.contains(QStringLiteral("UART_CTRL_TXIDLE_Msk")),
                 "v2.177：收发同一 DATA + TXIDLE@0 轮询");
    }
    // 3) 家族：CSL/SWM260 两目录补拷 + SWM260.h + 代表器件 + 第 22 档案
    {
        QFile t(repo + QStringLiteral("/src/app/template_catalog.cpp"));
        QVERIFY2(t.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 template_catalog.cpp");
        const QString tc = QString::fromUtf8(t.readAll());
        QVERIFY2(tc.contains(QStringLiteral("startsWith(QLatin1String(\"SWM260\"), Qt::CaseInsensitive)")),
                 "v2.177：familyTraitsFor 须把 SWM260 归 swm260 分支");
        QVERIFY2(tc.contains(QStringLiteral("SWM260xB")),
                 "v2.177：家族 key 反推须映射 swm260 → SWM260xB 代表器件（唯一型号）");
        QVERIFY2(tc.contains(QStringLiteral("CSL/SWM260/SWM260_StdPeriph_Driver/")),
                 "v2.177：须补拷 CSL/SWM260 两目录（CSL 独立，非 SWM2X1 共用）");
        QFile c(repo + QStringLiteral("/src/domain/core_profile.cpp"));
        QVERIFY2(c.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 core_profile.cpp");
        QVERIFY2(QString::fromUtf8(c.readAll()).contains(QStringLiteral("cm0_swm260_profile.h")),
                 "v2.177：core_profile 须注册第 22 档案");
    }
    // 4) 渲染器 LED ODR + 启动向量全 0 + 真编译门
    {
        QFile fm(repo + QStringLiteral("/src/app/project_renderer_mains.cpp"));
        QVERIFY2(fm.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer_mains.cpp");
        QVERIFY2(QString::fromUtf8(fm.readAll()).contains(QStringLiteral("swm260Style")),
                 "v2.177：mainSource 须按档案 id 出 swm260 分支（与 190/201/211 并列钉住）");
        QFile r(repo + QStringLiteral("/src/app/project_renderer.cpp"));
        QVERIFY2(r.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 project_renderer.cpp");
        const QString rv = QString::fromUtf8(r.readAll());
        QVERIFY2(rv.contains(QStringLiteral("startsWith(QLatin1String(\"SWM260\"), Qt::CaseInsensitive)")),
                 "v2.177：启动向量须按 device 分派 SWM260");
        QVERIFY2(rv.contains(QStringLiteral("SWM260 官方 startup：保留槽填 0")),
                 "v2.177：保留槽 4..10/12..13 须置 0，照抄官方 startup（arm/gcc 一致）");
        QFile ps(repo + QStringLiteral("/build.ps1"));
        QVERIFY2(ps.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 build.ps1");
        QVERIFY2(QString::fromUtf8(ps.readAll()).contains(QStringLiteral("reg-swm260")),
                 "v2.177：build.ps1 真编译门须含 reg-swm260 组合");
        QFile tr(repo + QStringLiteral("/tests/test_renderer.cpp"));
        QVERIFY2(tr.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 test_renderer.cpp");
        QVERIFY2(QString::fromUtf8(tr.readAll()).contains(QStringLiteral("swm260StartupVectorZeros")),
                 "v2.177：渲染器单测须钉住槽序与既有家族零污染回归锚");
    }
}

// v2.86：M28 统一错误码与诊断 ID。钉住三处口径同一数据源——domain/error_codes.h
// 是唯一码表；诊断包恒导出 diagnostics/error_codes.txt；依赖单向（ide → domain，
// domain 头不得反向 include ide/infra/app）。
void TestLayering::v286ErrorCodesGuardSourcePatterns()
{
    const QString repo = repoRoot();
    // 1) domain 字典：纯数据 + 纯函数，无 QObject/QSettings 依赖
    {
        QFile f(repo + QStringLiteral("/src/domain/error_codes.h"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 domain/error_codes.h");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("inline QVector<ErrorEntry> allErrorEntries()")),
                 "v2.86：码表入口 allErrorEntries（header-only 同 D18/D22 先例）");
        QVERIFY2(code.contains(QStringLiteral("MCU-E001")),
                 "v2.86：ID 口径 MCU-E0xx");
        QVERIFY2(code.contains(QStringLiteral("inline QString errorCodesDocument()")),
                 "v2.86：文档/诊断包共用导出口");
        QVERIFY2(!code.contains(QStringLiteral("#include \"../")),
                 "v2.86：domain 头不得跨层 include（依赖单向）");
        QVERIFY2(!code.contains(QStringLiteral("Q_OBJECT")) &&
                     !code.contains(QStringLiteral("#include <QSettings")),
                 "v2.86：错误码字典保持纯函数（无 Q_OBJECT 宏、不引 QSettings）");
        // 五条核心码都在表内（E001 探针 / E002 工具链 / E003 pack / E004 资产 / E005 超频）
        for (const char *id : {"MCU-E001", "MCU-E002", "MCU-E003", "MCU-E004", "MCU-E005"})
            QVERIFY2(code.contains(QLatin1String(id)), qPrintable(QStringLiteral("缺 %1").arg(id)));
    }
    // 2) 诊断包接入：error_codes.txt 恒导出（无 if 条件，报障必带码表）
    {
        QFile f(repo + QStringLiteral("/src/ide/menu_actions.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 menu_actions.cpp");
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QVERIFY2(code.contains(QStringLiteral("diagnostics/error_codes.txt")),
                 "v2.86：诊断包须恒导出 error_codes.txt");
        QVERIFY2(code.contains(QStringLiteral("McuPack::Domain::errorCodesDocument()")),
                 "v2.86：导出内容须来自 domain 唯一数据源");
    }
    // 3) CMake 登记：domain/error_codes.h 进构建清单（漏注册会在链接期才炸）
    {
        QFile f(repo + QStringLiteral("/src/CMakeLists.txt"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 src/CMakeLists.txt");
        QVERIFY2(QString::fromUtf8(f.readAll()).contains(QStringLiteral("domain/error_codes.h")),
                 "v2.86：error_codes.h 须登记进 src/CMakeLists.txt");
    }
}

// v2.87：M28 第二步——5 条核心码挂进报错现场（errorTag 前缀化，不改原人话文本）。
// 钉住六类现场：E001 探针（debug supervisor）/ E002 工具链（env 自检 + 生成器）/
// E003 pack（装包 + 扫描两路径）/ E004 资产（模板 + CMSIS 两处）/ E005 超频
// （15 个档案的 evaluate 文案统一挂码）。漏一处 = 用户报障回到「无 ID 可引用」。
void TestLayering::v287ErrorCodesWiredAtSites()
{
    const QString repo = repoRoot();
    const auto readSrc = [](const QString &relPath, QString *out) {
        QFile f(relPath);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(relPath)));
        *out = QString::fromUtf8(f.readAll());
    };

    // 1) E005 超频：15 个档案的 evaluate 拒绝文案统一带 [MCU-E005] 前缀
    {
        int wired = 0;
        QDir dom(repo + QStringLiteral("/src/domain"));
        const QStringList profiles = dom.entryList(QStringList{QStringLiteral("cm*_profile.cpp")},
                                                   QDir::Files);
        QVERIFY2(profiles.size() >= 15, "内核档案 .cpp 数量异常");
        for (const QString &name : profiles) {
            QString code;
            readSrc(dom.filePath(name), &code);
            if (code.contains(QStringLiteral("[MCU-E005] 器件时钟")))
                ++wired;
        }
        QCOMPARE(wired, profiles.size());
    }
    // 2) E004 资产：生成器两处必需资产拒绝（模板资产 + CMSIS 头）
    {
        QString code;
        readSrc(repo + QStringLiteral("/src/app/project_generator.cpp"), &code);
        QVERIFY2(code.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E004\"))")),
                 "v2.87：生成器资产缺失须挂 MCU-E004");
    }
    // 3) E002 工具链：生成器工具链文件缺失 + 环境自检 gcc 两分支
    {
        QString gen, env;
        readSrc(repo + QStringLiteral("/src/app/project_generator_assets.cpp"), &gen);
        // T5.1：copyToolchainFile 拆到独立 TU（assets.cpp 越过 800 行护栏），
        // 两个 TU 合并检查，E002 挂点语义不变。
        QString genTail;
        readSrc(repo + QStringLiteral("/src/app/project_generator_assets_toolchain.cpp"), &genTail);
        gen += genTail;
        QVERIFY2(gen.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E002\"))")),
                 "v2.87：生成器工具链文件缺失须挂 MCU-E002");
        readSrc(repo + QStringLiteral("/src/app/environment_check.cpp"), &env);
        QVERIFY2(env.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E002\"))")),
                 "v2.87：环境自检 gcc 缺失须挂 MCU-E002");
    }
    // 4) E003 pack：装包（install_pack）与扫描（scan_devices）两路径的损坏/缺 pdsc
    {
        QString inst, scan;
        readSrc(repo + QStringLiteral("/src/app/use_cases/install_pack.cpp"), &inst);
        QVERIFY2(inst.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E003\"))")),
                 "v2.87：装包损坏/缺 pdsc 须挂 MCU-E003");
        readSrc(repo + QStringLiteral("/src/app/use_cases/scan_devices.cpp"), &scan);
        QVERIFY2(scan.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E003\"))")),
                 "v2.87：扫描路径 pack 损坏须挂 MCU-E003");
    }
    // 5) E001 探针：调试服务器前置校验（OpenOCD 探针类型不被认）
    {
        QString sup;
        readSrc(repo + QStringLiteral("/src/infra/debugserver/debug_server_supervisor.cpp"), &sup);
        QVERIFY2(sup.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E001\"))")),
                 "v2.87：探针类报错须挂 MCU-E001");
    }
}

// v2.88：M28 二期扩段——码表 5 → 14 条，新段挂码现场钉住：
//   E010 工具根目录 / E011 pack 根目录（environment_check 三处 Error）
//   E030 服务器 exe 缺失 / E031 配置映射缺失 / E032 端口占用 / E033 未能就绪
//   （debug_server_supervisor 九处）
//   E040 打开失败 / E041 设备消失 / E042 超时（serial_link 六处）
// 口径同 v287：漏一处 = 该类报错回到「无 ID 可引用」。
void TestLayering::v288ErrorCodesExpandedSegments()
{
    const QString repo = repoRoot();
    const auto readSrc = [](const QString &relPath, QString *out) {
        QFile f(relPath);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(relPath)));
        *out = QString::fromUtf8(f.readAll());
    };

    // 1) 码表本体：9 条新 ID 全在 domain/error_codes.h 内（防只改测试漏改表）
    {
        QString code;
        readSrc(repo + QStringLiteral("/src/domain/error_codes.h"), &code);
        for (const char *id : {"MCU-E010", "MCU-E011", "MCU-E030", "MCU-E031", "MCU-E032",
                               "MCU-E033", "MCU-E040", "MCU-E041", "MCU-E042"})
            QVERIFY2(code.contains(QLatin1String(id)), qPrintable(QStringLiteral("缺 %1").arg(id)));
    }
    // 2) E010/E011：环境自检三处 Error（toolsRoot 目录不存在 + packRoots 两路径）
    {
        QString env;
        readSrc(repo + QStringLiteral("/src/app/environment_check.cpp"), &env);
        QVERIFY2(env.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E010\"))")),
                 "v2.88：环境自检工具根目录缺失须挂 MCU-E010");
        QVERIFY2(env.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E011\"))")),
                 "v2.88：环境自检 pack 根目录不可用须挂 MCU-E011");
    }
    // 3) E030-E033：调试服务器九处（exe 缺失/映射缺失×3/端口占用/就绪失败×5）
    {
        QString sup;
        readSrc(repo + QStringLiteral("/src/infra/debugserver/debug_server_supervisor.cpp"), &sup);
        QVERIFY2(sup.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E030\"))")),
                 "v2.88：调试服务器 exe 缺失须挂 MCU-E030");
        QVERIFY2(sup.count(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E031\"))")) >= 3,
                 "v2.88：OpenOCD 映射缺失三处（flash 参数/plan 前置/器件家族）须挂 MCU-E031");
        QVERIFY2(sup.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E032\"))")),
                 "v2.88：自定义命令行端口占用须挂 MCU-E032");
        QVERIFY2(sup.count(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E033\"))")) >= 5,
                 "v2.88：就绪失败五处（启动失败/异常退出/退出/没能启动/超时未 listening）须挂 MCU-E033");
    }
    // 4) E040-E042：串口六处（打开×2 + 拔出×3 + 超时）
    {
        QString link;
        readSrc(repo + QStringLiteral("/src/infra/serial/serial_link.cpp"), &link);
        QVERIFY2(link.count(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E040\"))")) >= 2,
                 "v2.88：串口打开失败两处（权限被拒/已被打开）须挂 MCU-E040");
        QVERIFY2(link.count(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E041\"))")) >= 3,
                 "v2.88：串口设备消失三处（不存在/资源错误/已消失）须挂 MCU-E041");
        QVERIFY2(link.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E042\"))")),
                 "v2.88：串口超时须挂 MCU-E042");
    }
}

// v2.89：M28 UI 一行式挂码——向导三页 + OTA 对话框六个高频提示带 [MCU-E0xx]
// 前缀。口径：errorTag 前缀拼接，Tr::tr 字面量零改动（i18n .ts 完备性门禁
// 与既有翻译不受影响）；码表本体不扩（v2.88 的 14 条够用）。漏一处 = 该页
// 报障仍无 ID 可引用。
void TestLayering::v289ErrorCodesUiOneLiners()
{
    const QString repo = repoRoot();
    const auto readSrc = [](const QString &relPath, QString *out) {
        QFile f(relPath);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(relPath)));
        *out = QString::fromUtf8(f.readAll());
    };

    // 1) 向导调试页：exe 未找到挂 E030、探针扫描失败挂 E001
    {
        QString code;
        readSrc(repo + QStringLiteral("/src/ui/wizard/debug_page.cpp"), &code);
        QVERIFY2(code.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E030\"))")),
                 "v2.89：向导调试页 exe 缺失须挂 MCU-E030");
        QVERIFY2(code.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E001\"))")),
                 "v2.89：向导探针扫描失败须挂 MCU-E001");
    }
    // 2) 向导 pack/器件页：无 pack 根目录挂 E011、pack 全解析失败/目录空挂 E003（两处）
    {
        QString code;
        readSrc(repo + QStringLiteral("/src/ui/wizard/pack_device_page.cpp"), &code);
        QVERIFY2(code.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E011\"))")),
                 "v2.89：向导无 pack 根目录须挂 MCU-E011");
        QVERIFY2(code.count(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E003\"))")) >= 2,
                 "v2.89：向导 pack 解析失败与芯片目录空两处须挂 MCU-E003");
    }
    // 3) OTA 对话框：检测槽失败挂 E001（QMessageBox 富文本不挂，只挂 summary 一行式）
    {
        QString code;
        readSrc(repo + QStringLiteral("/src/ui/ota_update_dialog.cpp"), &code);
        QVERIFY2(code.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E001\"))")),
                 "v2.89：OTA 检测槽失败须挂 MCU-E001");
    }
}

// v2.90：M28 三期扩段——码表 14 → 18 条，E050-E053 下载与资产获取段：
//   E050 网络不可达/离线 / E051 下载失败 / E052 解压失败 / E053 索引解析失败。
// 挂码六站点：tool_center（GitHub 不可达/下载失败/解压失败×2）+
// pack_store（离线模式/索引下载失败/索引解析失败）。口径同 v289：
// errorTag 前缀拼接，Tr::tr 字面量零改动。
void TestLayering::v290ErrorCodesDownloadSegment()
{
    const QString repo = repoRoot();
    const auto readSrc = [](const QString &relPath, QString *out) {
        QFile f(relPath);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(relPath)));
        *out = QString::fromUtf8(f.readAll());
    };

    // 1) 码表本体：4 条新 ID 全在 domain/error_codes.h 内
    {
        QString code;
        readSrc(repo + QStringLiteral("/src/domain/error_codes.h"), &code);
        for (const char *id : {"MCU-E050", "MCU-E051", "MCU-E052", "MCU-E053"})
            QVERIFY2(code.contains(QLatin1String(id)), qPrintable(QStringLiteral("缺 %1").arg(id)));
    }
    // 2) 工具中心：GitHub 不可达挂 E050、下载失败挂 E051、解压失败两路径挂 E052
    {
        QString code;
        readSrc(repo + QStringLiteral("/src/ui/tool_center_dialog.cpp"), &code);
        QVERIFY2(code.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E050\"))")),
                 "v2.90：工具中心 GitHub 不可达须挂 MCU-E050");
        QVERIFY2(code.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E051\"))")),
                 "v2.90：工具中心下载失败须挂 MCU-E051");
        QVERIFY2(code.count(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E052\"))")) >= 2,
                 "v2.90：工具中心解压失败（在线下载/本地安装两路径）须挂 MCU-E052");
    }
    // 3) pack 商店：离线模式挂 E050、索引下载失败挂 E051、索引解析失败挂 E053
    {
        QString code;
        readSrc(repo + QStringLiteral("/src/ui/pack_store_dialog.cpp"), &code);
        QVERIFY2(code.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E050\"))")),
                 "v2.90：pack 商店离线模式须挂 MCU-E050");
        QVERIFY2(code.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E051\"))")),
                 "v2.90：pack 商店索引下载失败须挂 MCU-E051");
        QVERIFY2(code.contains(QStringLiteral("Domain::errorTag(QStringLiteral(\"MCU-E053\"))")),
                 "v2.90：pack 商店索引解析失败须挂 MCU-E053");
    }
}

// v2.91：M28 四期扩段——码表 18 → 22 条，E060-E069 烧写与 Flash 段：
//   E060 烧写失败 / E061 探针进程起不来或超时 / E062 未停在预期断点 /
//   E063 烧写结果无法确认（NoEvidence）。挂码站点在 mcupack_debug CLI
// （输出透传到 IDE 应用程序输出/OTA 日志，是烧写失败的用户可见主体）；
// server 未就绪复用已登记的 E033 不新开码。CLI 在 McuPack 命名空间外，
// 调用形态是 McuPack::Domain::errorTag（与 UI 层裸 Domain:: 不同）。
void TestLayering::v291ErrorCodesFlashSegment()
{
    const QString repo = repoRoot();
    QFile f(repo + QStringLiteral("/src/tools/debug_probe/main.cpp"));
    QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 tools/debug_probe/main.cpp");
    const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));

    // 码表本体：4 条新 ID 全在 domain/error_codes.h 内
    {
        QFile t(repo + QStringLiteral("/src/domain/error_codes.h"));
        QVERIFY2(t.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 domain/error_codes.h");
        const QString table = QString::fromUtf8(t.readAll());
        for (const char *id : {"MCU-E060", "MCU-E061", "MCU-E062", "MCU-E063"})
            QVERIFY2(table.contains(QLatin1String(id)), qPrintable(QStringLiteral("缺 %1").arg(id)));
    }
    // E060：探针进程退出码非 0（OTA 烧镜像路径）+ 复位运行 Failed 分支
    QVERIFY2(code.count(QStringLiteral("McuPack::Domain::errorTag(QStringLiteral(\"MCU-E060\"))")) >= 2,
             "v2.91：烧写失败两处（探针退出码/复位运行 Failed）须挂 MCU-E060");
    // E061：探针起不来 + 超时两分支
    QVERIFY2(code.count(QStringLiteral("McuPack::Domain::errorTag(QStringLiteral(\"MCU-E061\"))")) >= 2,
             "v2.91：探针起不来与超时须挂 MCU-E061");
    // E062：continue 超时 + 断点未命中两处
    QVERIFY2(code.count(QStringLiteral("McuPack::Domain::errorTag(QStringLiteral(\"MCU-E062\"))")) >= 2,
             "v2.91：continue 超时与断点未命中须挂 MCU-E062");
    // E063：NoEvidence 分支（与 E060 在同一三元里分语义）
    QVERIFY2(code.contains(QStringLiteral("McuPack::Domain::errorTag(QStringLiteral(\"MCU-E063\"))")),
             "v2.91：烧写结果无法确认（NoEvidence）须挂 MCU-E063");
    // E033 复用：server 未就绪（CLI 自有 server 启动路径）
    QVERIFY2(code.contains(QStringLiteral("McuPack::Domain::errorTag(QStringLiteral(\"MCU-E033\"))")),
             "v2.91：CLI server 未就绪须复用 MCU-E033");
}


// v2.114（M3 能力对齐第一步）：attach「仅连接」三态全链路护栏。行为改动用
// 源码级断言钉住关键接线，防后续误删——比运行时测试更早发现断线。
void TestLayering::v2114AttachStartModeGuard()
{
    const QString repo = repoRoot();
    const auto readSrc = [&repo](const QString &rel, QString *out) {
        QFile f(repo + rel);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(rel)));
        *out = QString::fromUtf8(f.readAll())
                   .replace(QLatin1String("\r\n"), QLatin1String("\n"));
    };

    // 1) 数据层：McuProjectDebug 有 startMode 且 operator== 纳入；JSON 读写双向
    {
        QString h; readSrc(QStringLiteral("/src/app/mcu_project_file.h"), &h);
        QVERIFY2(h.contains(QStringLiteral("QString startMode;")),
                 "v2.114：McuProjectDebug 须有 startMode 三态字段");
        QVERIFY2(h.contains(QStringLiteral("startMode == other.startMode")),
                 "v2.114：operator== 须纳入 startMode（否则改三态不落盘）");
        QString cpp; readSrc(QStringLiteral("/src/app/mcu_project_file.cpp"), &cpp);
        QVERIFY2(cpp.contains(QStringLiteral("QStringLiteral(\"startMode\")")),
                 "v2.114：JSON 读写须含 startMode 键");
        QVERIFY2(cpp.contains(QStringLiteral("runAfterFlash ? QStringLiteral(\"run\")")),
                 "v2.114：老工程无 startMode 须从 runAfterFlash 推导 run/halt");
    }
    // 2) infra：命令层 attachOnly 分支存在，且截断 load/复位
    {
        QString h; readSrc(QStringLiteral("/src/infra/debugserver/debug_server_supervisor.h"), &h);
        QVERIFY2(h.contains(QStringLiteral("bool attachOnly = false;")),
                 "v2.114：F5ConnectOptions 须有 attachOnly");
        QString cpp; readSrc(QStringLiteral("/src/infra/debugserver/debug_server_supervisor.cpp"), &cpp);
        QVERIFY2(cpp.contains(QStringLiteral("if (o.attachOnly)"))
                     && cpp.contains(QStringLiteral("return cmds;")),
                 "v2.114：buildF5ConnectCommands attach 分支须截断状态变更命令");
    }
    // 3) RC UI：ComboBox 有第三项 attach，且 apply/sync 双向走 startMode
    {
        QString rc; readSrc(QStringLiteral("/src/ide/mcurunconfiguration.cpp"), &rc);
        QVERIFY2(rc.contains(QStringLiteral("QStringLiteral(\"attach\")")),
                 "v2.114：Run 页须有 attach 选项 key");
        QVERIFY2(rc.contains(QStringLiteral("next.startMode = modeKey;")),
                 "v2.114：sync 须把三态写进 startMode");
    }
    // 4) factory：attach 不改目标（无 load/软启动/DWT），breakOnMain 关闭
    {
        // B1-3（v2.149）：attach 语义散在 factory（三态识别/breakOnMain）与
        // mcurundebugrecipe.cpp（命令串/软启动/DWT/bp_watch），两文件拼接检查
        QString f; readSrc(QStringLiteral("/src/ide/mcurunconfigurationfactory.cpp"), &f);
        QString r; readSrc(QStringLiteral("/src/ide/mcurundebugrecipe.cpp"), &r);
        f += r;
        QVERIFY2(f.contains(QStringLiteral("const bool attachOnly =")),
                 "v2.114：factory 须识别 attach 三态");
        QVERIFY2(f.contains(QStringLiteral("connectOpts.attachOnly = attachOnly;")),
                 "v2.114：attach 须传到 infra 命令层");
        // v2.163：复位运行也须关 breakOnMain，锚随定盘更新（attach ⊆ !attachOnly && !runMode）
        QVERIFY2(f.contains(QStringLiteral("rp.setBreakOnMain(!attachOnly && !runMode);")),
                 "v2.114/2.163：attach 与复位运行都须关闭 breakOnMain");
        QVERIFY2(f.contains(QStringLiteral("if (!attachOnly)\n        afterConnect += QStringLiteral")),
                 "v2.114：attach 须跳过 DWT 寄存器初始化（不改目标状态）");
        QVERIFY2(f.contains(QStringLiteral("if (!attachOnly && backend ==")),
                 "v2.114：attach 须跳过断点看门脚本注入");
    }
    // 5) 生成器：startMode 从 request 传到 debug 元数据
    {
        QString gen; readSrc(QStringLiteral("/src/app/project_generator_plan.cpp"), &gen);
        QVERIFY2(gen.contains(QStringLiteral("dbgData.startMode =")),
                 "v2.114：生成器须把 startMode 写进 mcu_project.json");
    }
}

// v2.115（M3 适配器速率）：五层接线——数据/JSON、infra 三后端方言、RC UI、
// factory server 请求、CLI 参数。任一层漏接，显式配置的速率就到不了后端。
void TestLayering::v2115SpeedKhzGuard()
{
    const QString repo = repoRoot();
    const auto readSrc = [&repo](const QString &rel, QString *out) {
        QFile f(repo + rel);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(rel)));
        *out = QString::fromUtf8(f.readAll())
                   .replace(QLatin1String("\r\n"), QLatin1String("\n"));
    };

    // 1) 数据层：McuProjectDebug 有 speedKhz 且 operator== 纳入；JSON 写键
    {
        QString h; readSrc(QStringLiteral("/src/app/mcu_project_file.h"), &h);
        QVERIFY2(h.contains(QStringLiteral("int speedKhz = 0;")),
                 "v2.115：McuProjectDebug 须有 speedKhz 字段");
        QVERIFY2(h.contains(QStringLiteral("speedKhz == other.speedKhz")),
                 "v2.115：operator== 须纳入 speedKhz（否则改速率不落盘）");
        QString cpp; readSrc(QStringLiteral("/src/app/mcu_project_file.cpp"), &cpp);
        QVERIFY2(cpp.contains(QStringLiteral("QStringLiteral(\"speedKhz\")")),
                 "v2.115：JSON 读写须含 speedKhz 键");
    }
    // 2) infra：DebugServerRequest 有 speedKhz，三后端方言都拼，零值不覆盖
    {
        QString h; readSrc(QStringLiteral("/src/infra/debugserver/debug_server_supervisor.h"), &h);
        QVERIFY2(h.contains(QStringLiteral("int speedKhz = 0;")),
                 "v2.115：DebugServerRequest 须有 speedKhz");
        QVERIFY2(h.contains(QStringLiteral("int clampSpeedKhz(int speedKhz);")),
                 "v2.115：须有钳位纯函数供离线断言");
        QString cpp; readSrc(QStringLiteral("/src/infra/debugserver/debug_server_supervisor.cpp"), &cpp);
        QVERIFY2(cpp.contains(QStringLiteral("QStringLiteral(\"--frequency\")")),
                 "v2.115：pyOCD 方言须有 --frequency");
        QVERIFY2(cpp.contains(QStringLiteral("speedKhz > 0 ? speedKhz : 4000")),
                 "v2.115：J-Link -speed 零值须沿用 4000 基线");
        QVERIFY2(cpp.contains(QStringLiteral("QStringLiteral(\"adapter speed %1\")")),
                 "v2.115：OpenOCD 方言须有 adapter speed");
    }
    // 3) RC UI：有 IntegerAspect 且 apply/sync 双向走 speedKhz
    {
        QString rc; readSrc(QStringLiteral("/src/ide/mcurunconfiguration.cpp"), &rc);
        QVERIFY2(rc.contains(QStringLiteral("Utils::IntegerAspect")),
                 "v2.115：Run 页须有速率整数控件");
        QVERIFY2(rc.contains(QStringLiteral("m_speedKhz->setValue(m_data.debug.speedKhz)")),
                 "v2.115：apply 须把 speedKhz 灌进控件");
        QVERIFY2(rc.contains(QStringLiteral("next.speedKhz = static_cast<int>(m_speedKhz->value())")),
                 "v2.115：sync 须把控件值写回 speedKhz");
        QVERIFY2(rc.contains(QStringLiteral("QStringLiteral(\"--speed\")")),
                 "v2.115：CLI 命令行须传 --speed");
    }
    // 4) factory：速率接到 server 请求
    {
        // B1-3（v2.149）：request 组装已拆到 mcurundebugrecipe.cpp
        QString f; readSrc(QStringLiteral("/src/ide/mcurundebugrecipe.cpp"), &f);
        QVERIFY2(f.contains(QStringLiteral("request.speedKhz = data.debug.speedKhz;")),
                 "v2.115：factory 须把 speedKhz 接到 infra server 请求");
    }
    // 5) CLI + 生成器：参数层解析 --speed；生成器从 request 传到 debug 元数据
    {
        QString args; readSrc(QStringLiteral("/src/tools/debug_probe/debug_probe_args.cpp"), &args);
        QVERIFY2(args.contains(QStringLiteral("QLatin1String(\"--speed\")")),
                 "v2.115：CLI 参数层须解析 --speed");
        QString gen; readSrc(QStringLiteral("/src/app/project_generator_plan.cpp"), &gen);
        QVERIFY2(gen.contains(QStringLiteral("dbgData.speedKhz = req.debugSpeedKhz;")),
                 "v2.115：生成器须把 debugSpeedKhz 写进 mcu_project.json");
    }
}

// v2.116（M3 Fault 解码）：domain 纯解析 header + CLI --decode-fault 接线。
// 防回归：(1) 解析逻辑留在 domain（可被 test_domain 离线测），CLI 只取数；
// (2) SCB 基址/块长常量单一来源；(3) --decode-fault 真进模式分诊与报告输出。
void TestLayering::v2116FaultDecoderGuard()
{
    const QString repo = repoRoot();
    const auto readSrc = [&repo](const QString &rel, QString *out) {
        QFile f(repo + rel);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(rel)));
        *out = QString::fromUtf8(f.readAll())
                   .replace(QLatin1String("\r\n"), QLatin1String("\n"));
    };

    // 1) domain：header-only 纯解析，含 SCB 常量与三族位域定义
    {
        QString h; readSrc(QStringLiteral("/src/domain/fault_decoder.h"), &h);
        QVERIFY2(h.contains(QStringLiteral("decodeFaultRegisters")),
                 "v2.116：domain 须有纯解析入口 decodeFaultRegisters");
        QVERIFY2(h.contains(QStringLiteral("kScbFaultBase"))
                     && h.contains(QStringLiteral("kScbFaultBlockBytes")),
                 "v2.116：SCB 基址与块长须收为常量");
        QVERIFY2(h.contains(QStringLiteral("kMfsrDaccViol"))
                     && h.contains(QStringLiteral("kBfsrPrecisErr"))
                     && h.contains(QStringLiteral("kUfsrUndefInstr")),
                 "v2.116：MFSR/BFSR/UFSR 位定义须在 domain 单一来源");
        QVERIFY2(h.contains(QStringLiteral("decodeScbFaultBlock")),
                 "v2.116：须有 SCB 块小端切片函数");
    }
    // 2) CLI：--decode-fault 参数解析 + 模式分诊 + 调 domain 解析
    {
        QString args; readSrc(QStringLiteral("/src/tools/debug_probe/debug_probe_args.cpp"), &args);
        QVERIFY2(args.contains(QStringLiteral("QLatin1String(\"--decode-fault\")")),
                 "v2.116：参数层须解析 --decode-fault");
        QString mainCpp; readSrc(QStringLiteral("/src/tools/debug_probe/main.cpp"), &mainCpp);
        QVERIFY2(mainCpp.contains(QStringLiteral("runDecodeFaultFlow")),
                 "v2.116：CLI 须有 decode-fault 流程函数");
        QVERIFY2(mainCpp.contains(QStringLiteral("const bool faultMode = opts.decodeFault;")),
                 "v2.116：模式分诊须识别 decode-fault");
        QVERIFY2(mainCpp.contains(QStringLiteral("runDecodeFaultFlow(sup, plan, opts)")),
                 "v2.116：decode-fault 须走独立流程（接管 sup，回收由 main 统一收敛）");
        QVERIFY2(mainCpp.contains(QStringLiteral("dumpAndDecodeFault(sup, o.gdbPath, readyPort")),
                 "v2.116：main 须把 readyPort 转给 fault TU（守住 800 行基线）");
        QString faultTu; readSrc(QStringLiteral("/src/tools/debug_probe/debug_probe_fault.cpp"), &faultTu);
        QVERIFY2(faultTu.contains(QStringLiteral("decodeFaultRegisters(regs)")),
                 "v2.116：CLI 须调用 domain 纯解析（不在 CLI 重写位域逻辑）");
    }
    // 3) 测试真值表在 test_domain（不是靠 layering 自证）：至少断言用例存在
    {
        QString td; readSrc(QStringLiteral("/tests/test_domain.cpp"), &td);
        QVERIFY2(td.contains(QStringLiteral("faultDecoderDecodesMfsrBfsrUfsr")),
                 "v2.116：位字段真值表须在 test_domain 离线断言");
        QVERIFY2(td.contains(QStringLiteral("faultDecoderScbBlockLittleEndianAndShort")),
                 "v2.116：SCB 块字节序/边界须离线断言");
    }
}

// v2.117（M3 真机验收暴露）：CLI 此前无法传连接模式，固件关 SWD 的板只能用
// under-reset 连——decode-fault 因此连不上。补 --connect 后走工程 JSON 同款
// normalizeConnectMode 收口，不在 CLI 另写模式解析。
void TestLayering::v2117CliConnectModeGuard()
{
    const QString repo = repoRoot();
    const auto readSrc = [&repo](const QString &rel, QString *out) {
        QFile f(repo + rel);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(rel)));
        *out = QString::fromUtf8(f.readAll())
                   .replace(QLatin1String("\r\n"), QLatin1String("\n"));
    };

    // 1) 参数层：--connect 解析进 ProbeOptions.connectMode
    {
        QString args; readSrc(QStringLiteral("/src/tools/debug_probe/debug_probe_args.cpp"), &args);
        QVERIFY2(args.contains(QStringLiteral("a == QLatin1String(\"--connect\")")),
                 "v2.117：参数层须解析 --connect");
        QVERIFY2(args.contains(QStringLiteral("o->connectMode = next(false)")),
                 "v2.117：--connect 的值须进 connectMode");
        QString hdr; readSrc(QStringLiteral("/src/tools/debug_probe/debug_probe_internal.h"), &hdr);
        QVERIFY2(hdr.contains(QStringLiteral("QString connectMode;")),
                 "v2.117：ProbeOptions 须有 connectMode 字段");
    }
    // 2) 计划层：CLI 唯一请求构造点把 connectMode 交给 infra（不自己拼 --connect）
    {
        QString main; readSrc(QStringLiteral("/src/tools/debug_probe/main.cpp"), &main);
        QVERIFY2(main.contains(QStringLiteral("req.connectMode = connectMode;")),
                 "v2.117：buildServerPlan 须把 connectMode 交给 DebugServerRequest");
        QVERIFY2(!main.contains(QStringLiteral("\"--connect\"")),
                 "v2.117：CLI 不得自己拼 --connect 参数（infra 按后端方言拼）");
        // v2.117 真机：SCB/外设区读回必须开 mem inaccessible off，否则 gdb 拒访问
        QVERIFY2(main.contains(QStringLiteral("set mem inaccessible-by-default off")),
                 "v2.117：read-memory 须开 mem inaccessible-by-default off（真机 SCB 读回）");
        QString faultTu; readSrc(QStringLiteral("/src/tools/debug_probe/debug_probe_fault.cpp"), &faultTu);
        QVERIFY2(faultTu.contains(QStringLiteral("set mem inaccessible-by-default off")),
                 "v2.117：decode-fault 须开 mem inaccessible-by-default off（真机验证）");
    }
    // 3) RC 命令行 getter 透传（空/auto 不传，与 --speed 同款）
    {
        QString rc; readSrc(QStringLiteral("/src/ide/mcurunconfiguration.cpp"), &rc);
        QVERIFY2(rc.contains(QStringLiteral("args << QStringLiteral(\"--connect\") << m_data.debug.connectMode")),
                 "v2.117：Run 配置复制命令行须透传 --connect");
    }
    // 4) infra 收口仍在（别名/非法值归一化 + 三后端方言）
    {
        QString infra; readSrc(QStringLiteral("/src/infra/debugserver/debug_server_supervisor.cpp"), &infra);
        QVERIFY2(infra.contains(QStringLiteral("QLatin1String(\"under-reset\")")),
                 "v2.117：infra 须保留 under-reset 归一化");
        QVERIFY2(infra.contains(QStringLiteral("plan.arguments << QStringLiteral(\"--connect\") << connectMode")),
                 "v2.117：pyOCD 方言须保留 --connect 拼装");
    }
}

// v2.118（2026-11-25）：ensureLoaded 裸 return 回归护栏。
// 根因：ensureLoaded 首行是裸 return（f673b283 遗留），m_data 永远默认构造、
// disabledReason 恒报「读不到 mcupack/mcu_project.json：」且冒号后为空，任何
// 工程（含新建）都中招；ctest 因无 RC 实例化用例而全绿漏检。此处用源码文本
// 断言守住：函数体内必须有 m_loaded 幂等守卫，函数开头不得再出现无条件 return。
void TestLayering::v2118EnsureLoadedGuard()
{
    const QString repo = repoRoot();
    QFile f(repo + QStringLiteral("/src/ide/mcurunconfiguration.cpp"));
    QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
             "读不到 mcurunconfiguration.cpp");
    const QString rc = QString::fromUtf8(f.readAll())
                           .replace(QLatin1String("\r\n"), QLatin1String("\n"));

    const int fn = rc.indexOf(QStringLiteral("void McuRunConfiguration::ensureLoaded() const"));
    QVERIFY2(fn >= 0, "v2.118：须存在 ensureLoaded 定义");
    const int body = rc.indexOf(QLatin1Char('{'), fn);
    QVERIFY2(body > fn, "v2.118：ensureLoaded 须有函数体");
    const int end = rc.indexOf(QLatin1String("\n}"), body);
    QVERIFY2(end > body, "v2.118：ensureLoaded 函数体须闭合");
    const QString fnBody = rc.mid(body, end - body);

    const int guardPos = fnBody.indexOf(QStringLiteral("if (m_loaded)"));
    QVERIFY2(guardPos >= 0, "v2.118：ensureLoaded 须有 m_loaded 幂等守卫（禁裸 return）");
    QVERIFY2(fnBody.contains(QStringLiteral("m_data = App::McuProject::read(")),
             "v2.118：ensureLoaded 须真正从磁盘读 mcu_project.json");
    // 第一个 return 必须落在守卫之内；若函数开头重现裸 return，它会早于守卫被抓到
    const int firstReturn = fnBody.indexOf(QLatin1String("return;"));
    QVERIFY2(firstReturn > guardPos,
             "v2.118：ensureLoaded 首个 return 必须在 m_loaded 守卫之后（禁函数开头裸 return）");
}

// v2.119（2026-11-26）：源码审核修复——QSaveFile::write 返回值漏检（静默失效）。
// 防回归点：(1) mcu_project_file.cpp 的 updateDebug 写盘检查 write 字节数；
// (2) installed_packs.cpp 的 save 同款；(3) writeDebugBack 接 updateDebug 的
// 返回值与 error 并经 MessageManager 可见，不再裸调用吞掉写回失败。
void TestLayering::v2119WriteResultGuard()
{
    const QString repo = repoRoot();
    const auto readSrc = [&repo](const QString &rel, QString *out) {
        QFile f(repo + rel);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(rel)));
        *out = QString::fromUtf8(f.readAll())
                   .replace(QLatin1String("\r\n"), QLatin1String("\n"));
    };

    // 1) mcu_project_file.cpp：updateDebug 的 write 必须查字节数
    {
        QString cpp; readSrc(QStringLiteral("/src/app/mcu_project_file.cpp"), &cpp);
        const int fn = cpp.indexOf(QStringLiteral("bool McuProject::updateDebug("));
        QVERIFY2(fn >= 0, "v2.119：须存在 updateDebug 定义");
        const int end = cpp.indexOf(QLatin1String("\n}"), fn);
        const QString body = cpp.mid(fn, end - fn);
        QVERIFY2(body.contains(QStringLiteral("out.write(bytes) != qint64(bytes.size())")),
                 "v2.119：updateDebug 须检查 write 返回值（短写/磁盘满）");
    }
    // 2) installed_packs.cpp：save 的 write 必须查字节数
    {
        QString cpp; readSrc(QStringLiteral("/src/app/installed_packs.cpp"), &cpp);
        const int fn = cpp.indexOf(QStringLiteral("bool InstalledPacks::save("));
        QVERIFY2(fn >= 0, "v2.119：须存在 InstalledPacks::save 定义");
        const int end = cpp.indexOf(QLatin1String("\n}"), fn);
        const QString body = cpp.mid(fn, end - fn);
        QVERIFY2(body.contains(QStringLiteral("f.write(bytes) != qint64(bytes.size())")),
                 "v2.119：InstalledPacks::save 须检查 write 返回值");
    }
    // 3) writeDebugBack 必须接 error 并经消息面板可见，不得再裸调用
    {
        QString rc; readSrc(QStringLiteral("/src/ide/mcurunconfiguration.cpp"), &rc);
        // F13-1（v2.145）签名加 notifySiblings 形参，锚定义前缀不锚全签名
        const int fn = rc.indexOf(QStringLiteral("void McuRunConfiguration::writeDebugBack("));
        QVERIFY2(fn >= 0, "v2.119：须存在 writeDebugBack 定义");
        const int end = rc.indexOf(QLatin1String("\n}"), fn);
        const QString body = rc.mid(fn, end - fn);
        QVERIFY2(body.contains(QStringLiteral("QString error;")),
                 "v2.119：writeDebugBack 须接 error 输出参数");
        QVERIFY2(body.contains(QStringLiteral("&error,")) || body.contains(QStringLiteral("&error)")),
                 "v2.119：writeDebugBack 须把 error 传给 updateDebug");
        QVERIFY2(body.contains(QStringLiteral("Core::MessageManager::writeFlashing")),
                 "v2.119：写回失败须经 General Messages 面板可见（禁静默吞）");
    }
}

// v2.120（2026-11-26）：attach 的 CLI 执行链接线护栏。
// 背景：startMode=attach 在 F5 路径正确，但 CLI/Run 配置命令行路径漏接——
// 会按 halt 语义发 load/复位/break main。本护栏守住五层不断链：
// 参数层 --attach → ProbeOptions → GdbSessionOptions.attachOnly → infra 截断
// → prepareGdbOptions 短路进程级 erase → 成功判据共用 → RC 命令行发 --attach。
void TestLayering::v2120AttachCliChainGuard()
{
    const QString repo = repoRoot();
    const auto readSrc = [&repo](const QString &rel, QString *out) {
        QFile f(repo + rel);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(rel)));
        *out = QString::fromUtf8(f.readAll())
                   .replace(QLatin1String("\r\n"), QLatin1String("\n"));
    };

    // 1) 参数层：--attach → ProbeOptions::attachOnly
    {
        QString args; readSrc(QStringLiteral("/src/tools/debug_probe/debug_probe_args.cpp"), &args);
        QVERIFY2(args.contains(QStringLiteral("a == QLatin1String(\"--attach\")")),
                 "v2.120：参数层须解析 --attach");
        QVERIFY2(args.contains(QStringLiteral("attachOnly = true")),
                 "v2.120：--attach 须置 ProbeOptions::attachOnly");
        QString hdr; readSrc(QStringLiteral("/src/tools/debug_probe/debug_probe_internal.h"), &hdr);
        QVERIFY2(hdr.contains(QStringLiteral("bool attachOnly = false;")),
                 "v2.120：ProbeOptions 须有 attachOnly 字段");
    }
    // 2) infra：GdbSessionOptions::attachOnly + buildGdbArguments 截断（与 F5 对称）
    {
        QString h; readSrc(QStringLiteral("/src/infra/debugserver/debug_server_supervisor.h"), &h);
        QVERIFY2(h.contains(QStringLiteral("bool attachOnly = false;")),
                 "v2.120：GdbSessionOptions 须有 attachOnly 字段");
        QString cpp; readSrc(QStringLiteral("/src/infra/debugserver/debug_server_supervisor.cpp"), &cpp);
        const int fn = cpp.indexOf(QStringLiteral("QStringList buildGdbArguments("));
        QVERIFY2(fn >= 0, "v2.120：须存在 buildGdbArguments");
        const int body = cpp.indexOf(QLatin1Char('{'), fn);
        const int end = cpp.indexOf(QLatin1String("\n}"), body);
        const QString bodyText = cpp.mid(body, end - body);
        QVERIFY2(bodyText.contains(QStringLiteral("if (options.attachOnly)")),
                 "v2.120：buildGdbArguments 须有 attachOnly 截断分支");
    }
    // 3) CLI 编排：prepareGdbOptions 短路进程级 erase + 成功判据共用
    {
        QString main; readSrc(QStringLiteral("/src/tools/debug_probe/main.cpp"), &main);
        QVERIFY2(main.contains(QStringLiteral("gdbOptions.attachOnly = attachOnly")),
                 "v2.120：prepareGdbOptions 须把 attachOnly 交给 infra");
        QVERIFY2(main.contains(QStringLiteral("!attachOnly && eraseChip && backend == DebugBackend::PyOcd")),
                 "v2.120：进程级 pyocd erase 须被 attach 守卫短路（不在 gdb 截断范围）");
        QVERIFY2(main.contains(QStringLiteral("runAfterFlash || attachOnly")),
                 "v2.120：attach 须与 runAfterFlash 共用 evaluateFlashRun 证据判据");
        // v2.121：prepareGdbOptions 的 [run] 日志须用归一值，attach 下不得误报复位运行
        const int runLog = main.indexOf(QStringLiteral("out() << \"[run] 烧录完成后复位运行"));
        QVERIFY2(runLog >= 0, "v2.121：须存在 [run] 复位运行日志");
        QVERIFY2(main.mid(runLog - 80, 80).contains(QStringLiteral("if (gdbOptions.runAfterFlash)")),
                 "v2.121：[run] 日志须判断归一后的 gdbOptions.runAfterFlash，而非原始 --run 开关");
    }
    // v2.122：evaluateFlashRun 连接证据须含 Remote target（真机 detach 行），
    // 不能只认 Remote debugging using banner
    {
        QString cpp; readSrc(QStringLiteral("/src/infra/debugserver/debug_server_supervisor.cpp"), &cpp);
        const int fn = cpp.indexOf(QStringLiteral("FlashRunEvidence evaluateFlashRun("));
        QVERIFY2(fn >= 0, "v2.122：须存在 evaluateFlashRun");
        const int body = cpp.indexOf(QLatin1Char('{'), fn);
        const int end = cpp.indexOf(QLatin1String("\n}"), body);
        const QString bodyText = cpp.mid(body, end - body);
        QVERIFY2(bodyText.contains(QStringLiteral("remote debugging using")),
                 "v2.122：连接证据须保留传统 banner");
        QVERIFY2(bodyText.contains(QStringLiteral("remote target")),
                 "v2.122：连接证据须含 Remote target（真机 detach 行）");
    }
    // 4) RC 命令行：startMode=attach → --attach，且抑制冲突开关
    {
        QString rc; readSrc(QStringLiteral("/src/ide/mcurunconfiguration.cpp"), &rc);
        const int fn = rc.indexOf(QStringLiteral("Utils::CommandLine McuRunConfiguration::debugCommandLine()"));
        QVERIFY2(fn >= 0, "v2.120：须存在 debugCommandLine");
        const int body = rc.indexOf(QLatin1Char('{'), fn);
        const int end = rc.indexOf(QLatin1String("\n}"), body);
        const QString bodyText = rc.mid(body, end - body);
        QVERIFY2(bodyText.contains(QStringLiteral("args << QStringLiteral(\"--attach\")")),
                 "v2.120：RC 命令行须在 attach 时发 --attach");
        QVERIFY2(bodyText.contains(QStringLiteral("!attachOnly && m_data.debug.flashVerify")),
                 "v2.120：attach 时须抑制 --verify");
        QVERIFY2(bodyText.contains(QStringLiteral("!attachOnly && m_data.debug.runAfterFlash")),
                 "v2.120：attach 时须抑制 --run（与 attach 互斥）");
    }
}

void TestLayering::v2123PeripheralsSessionIsolationGuard()
{
    // A13：外设面板全局单例 s_currentPanel 会误伤多会话，改用 engine→panel 映射
    const QString repo = repoRoot();
    QFile f(repo + QStringLiteral("/src/ide/peripherals_panel.cpp"));
    QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "v2.123：读不到 peripherals_panel.cpp");
    QString src = QString::fromUtf8(f.readAll())
                      .replace(QLatin1String("\r\n"), QLatin1String("\n"));

    // 1) 全局单例已移除（注释里允许出现历史说明，代码引用不许）
    int pos = 0;
    while ((pos = src.indexOf(QStringLiteral("s_currentPanel"), pos)) != -1) {
        const int lineStart = src.lastIndexOf(QLatin1Char('\n'), pos) + 1;
        const QString line = src.mid(lineStart, src.indexOf(QLatin1Char('\n'), pos) - lineStart);
        QVERIFY2(line.trimmed().startsWith(QLatin1String("//")),
                 "v2.123：不得有 s_currentPanel 代码引用（注释说明除外）");
        pos += 14;
    }
    QVERIFY2(src.contains(QStringLiteral("s_panelByEngine")),
             "v2.123：须有 engine→panel 映射表");
    QVERIFY2(src.contains(QStringLiteral("QHash<Debugger::Internal::DebuggerEngine *, QPointer<PeripheralsPanel>>")),
             "v2.123：映射表 value 须是 QPointer 防悬空");

    // 2) 映射表三处接线：换引擎摘旧、连新登记、析构移除
    QVERIFY2(src.contains(QStringLiteral("s_panelByEngine.insert(engine, this)")),
             "v2.123：connectModelOnce 须把当前引擎→本面板登记");
    QVERIFY2(src.contains(QStringLiteral("s_panelByEngine.remove(m_boundEngine)")),
             "v2.123：换引擎/析构须从映射表摘除旧键");

    // 3) 格式切换按当前引擎查表取 skip，而非全局单例
    const int fmt = src.indexOf(QStringLiteral("void applyGlobalValueFormat(bool hex)\n{"));
    QVERIFY2(fmt >= 0, "v2.123：须存在 applyGlobalValueFormat 定义（非前置声明）");
    const int fmtEnd = src.indexOf(QLatin1String("\n}"), fmt);
    const QString fmtBody = src.mid(fmt, fmtEnd - fmt);
    QVERIFY2(fmtBody.contains(QStringLiteral("s_panelByEngine.value(engine)")),
             "v2.123：skip 集合须从当前引擎对应的面板取");

    // 4) 排队队列存外设名（字符串），不再存裸指针；出队按名从当前树重查
    QVERIFY2(src.contains(QStringLiteral("QSet<QString> m_pendingWatch")),
             "v2.123：排队队列须存 QString（外设名），不存裸 QTreeWidgetItem*");
    QVERIFY2(src.contains(QStringLiteral("m_pendingWatch.insert(periphItem->text(0))")),
             "v2.123：入队须存外设名");
    QVERIFY2(src.contains(QStringLiteral("m_peripheralItems.value(name)")),
             "v2.123：出队须按名从当前树重查 item（面板重建后不悬空）");
}

// v2.124（M4-1）：再生成地基护栏——写端落盘的五个字段能对称读回 + 回填函数存在
// + USER CODE BEGIN/END 保护区接进 CMakeLists/main 模板 + 合并纯函数接线。
void TestLayering::v2124RegenBackfillGuard()
{
    const QString repo = repoRoot();
    const auto readSrc = [](const QString &relPath, QString *out) {
        QFile f(relPath);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(relPath)));
        *out = QString::fromUtf8(f.readAll());
    };

    // 1) 写端五个字段都能在 parse 端读回（字段名对称性）
    {
        QString cpp;
        readSrc(repo + QStringLiteral("/src/app/mcu_project_file.cpp"), &cpp);
        for (const QString &key : {QStringLiteral("peripherals"), QStringLiteral("userDefines"),
                                   QStringLiteral("userIncludeDirs"),
                                   QStringLiteral("extraLinkFlags"), QStringLiteral("warnLevel")}) {
            QVERIFY2(cpp.contains(QStringLiteral("QStringLiteral(\"%1\")").arg(key)),
                     qPrintable(QStringLiteral("v2.124：parse 须回读写端字段 %1").arg(key)));
        }
        QVERIFY2(cpp.contains(QStringLiteral("readStringListField(")),
                 "v2.124：字符串数组回读须走统一纯函数（缺键/畸形 → 空）");
    }

    // 2) 回填函数存在且登记进 CMake
    {
        QString h, cpp, cmake;
        readSrc(repo + QStringLiteral("/src/app/project_document.h"), &h);
        readSrc(repo + QStringLiteral("/src/app/project_document.cpp"), &cpp);
        readSrc(repo + QStringLiteral("/src/CMakeLists.txt"), &cmake);
        QVERIFY2(h.contains(QStringLiteral("backfillRequestFromProject")),
                 "v2.124：须有 ProjectDocument.applyTo 对应的回填函数声明");
        QVERIFY2(cpp.contains(QStringLiteral("templateKindFromId")),
                 "v2.124：模板 id 须严格反查，不认识的拒绝而非降级 REG");
        QVERIFY2(cmake.contains(QStringLiteral("app/project_document.cpp")),
                 "v2.124：新模块须登记进构建");
    }

    // 3) USER CODE BEGIN/END 保护区接进两份 CMakeLists 与 main 模板，标记字面量同源
    {
        QString cmakeRenderer, mainRenderer;
        readSrc(repo + QStringLiteral("/src/app/project_renderer_cmake.cpp"), &cmakeRenderer);
        readSrc(repo + QStringLiteral("/src/app/project_renderer_mains.cpp"), &mainRenderer);
        QVERIFY2(cmakeRenderer.contains(QStringLiteral("userCodeBeginLine(")),
                 "v2.124：CMakeLists 模板须生成 USER CODE BEGIN 标记");
        QVERIFY2(mainRenderer.contains(QStringLiteral("userCodeBeginLine("))
                     && mainRenderer.contains(QStringLiteral("UserLoop")),
                 "v2.124：main 模板须生成 UserGlobals/UserLoop 保护区");
    }
}

// v2.125（M4-1）：再生成完整链护栏——三段式 use case + diff 纯函数 + CLI --regenerate
// + IDE 菜单/预览对话框接线。--force 旧语义不得被改动。
void TestLayering::v2125RegenerateChainGuard()
{
    const QString repo = repoRoot();
    const auto readSrc = [](const QString &relPath, QString *out) {
        QFile f(relPath);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(relPath)));
        *out = QString::fromUtf8(f.readAll());
    };

    // 1) use case 三段式 + 用户代码硬保护 + diff 纯函数
    {
        QString uc, diff;
        readSrc(repo + QStringLiteral("/src/app/use_cases/regenerate_project.cpp"), &uc);
        readSrc(repo + QStringLiteral("/src/app/project_diff.cpp"), &diff);
        QVERIFY2(uc.contains(QStringLiteral("readRegenerationFacts"))
                     && uc.contains(QStringLiteral("planRegeneration"))
                     && uc.contains(QStringLiteral("applyRegeneration")),
                 "v2.125：须有读事实/算计划/落盘三段式");
        QVERIFY2(uc.contains(QStringLiteral("isUserCodePath"))
                     && uc.contains(QStringLiteral("src/user/")),
                 "v2.125：用户代码目录须硬保护，绝不进 writes");
        QVERIFY2(uc.contains(QStringLiteral("mergePreservedRegions")),
                 "v2.125：再生成须逐文件合并 USER CODE 保护区");
        QVERIFY2(diff.contains(QStringLiteral("@@ -"))
                     && diff.contains(QStringLiteral("diffLines")),
                 "v2.125：diff 须是 LCS + @@ hunk 的 unified 格式，不是摘要");
    }

    // 2) CLI --regenerate/--diff，且不改 --force 旧语义
    {
        QString cli;
        readSrc(repo + QStringLiteral("/src/tools/gen_probe/main.cpp"), &cli);
        QVERIFY2(cli.contains(QStringLiteral("--regenerate"))
                     && cli.contains(QStringLiteral("--diff")),
                 "v2.125：CLI 须有 --regenerate/--diff");
        QVERIFY2(cli.contains(QStringLiteral("planRegeneration(facts, diffOnly)")),
                 "v2.125：--diff 才逐文件算 diff，落盘路径不算（省成本）");
        QVERIFY2(cli.contains(QStringLiteral("else if (a == QLatin1String(\"--force\"))\n            force = true;")),
                 "v2.125：--force 旧语义（force=true）不得改动");
    }

    // 3) IDE 菜单 + 预览对话框接线
    {
        QString menu, dlg;
        readSrc(repo + QStringLiteral("/src/ide/menu_actions.cpp"), &menu);
        readSrc(repo + QStringLiteral("/src/ui/regenerate_preview_dialog.cpp"), &dlg);
        QVERIFY2(menu.contains(QStringLiteral("McuPack.RegenerateProject")),
                 "v2.125：IDE 菜单须注册再生成动作");
        QVERIFY2(menu.contains(QStringLiteral("env.ninjaPath = App::GenerationDefaults::resolveNinja")),
                 "v2.135 / F5-2：IDE 再生成须回填 ninjaPath，否则抹掉 CMAKE_MAKE_PROGRAM");
        QVERIFY2(menu.contains(QStringLiteral("RegeneratePreviewDialog"))
                     && menu.contains(QStringLiteral("applyRegeneration")),
                 "v2.125：菜单须经预览对话框确认后才落盘");
        QVERIFY2(dlg.contains(QStringLiteral("setReadOnly(true)")),
                 "v2.125：预览对话框 diff 须只读");
    }
}

// v2.126（M4-4）：release-size 构建变体——preset 三块共用 helper，变体随 nano 探测出没
void TestLayering::v2126ReleaseSizeVariantGuard()
{
    const QString repo = repoRoot();
    const auto readSrc = [](const QString &relPath, QString *out) {
        QFile f(relPath);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(relPath)));
        *out = QString::fromUtf8(f.readAll());
    };

    // 1) preset 生成端：release-size 走 emitPreset 共用块，且只在探测支持 nano 时生成
    {
        QString cpp;
        readSrc(repo + QStringLiteral("/src/app/project_renderer_cmake.cpp"), &cpp);
        QVERIFY2(cpp.contains(QStringLiteral("release-size")),
                 "v2.126：CMakePresets 须有 release-size 变体");
        QVERIFY2(cpp.contains(QStringLiteral("emitPreset(")),
                 "v2.126：三个 preset 块须走共用 helper，避免复制粘贴漂移");
        QVERIFY2(cpp.contains(QStringLiteral("if (useNano)\n        emitPreset(")),
                 "v2.126：探测不支持 newlib-nano 时不得生成 release-size（链接必败，宁缺毋错）");
        QVERIFY2(cpp.contains(QStringLiteral("QStringLiteral(\"-Os\"), true")),
                 "v2.126：尺寸变体优化档固定 -Os，不随 optLevelRelease 调档漂移");
    }

    // 2) README 与 preset 清单一致：sizeVariant 参数贯通调用点
    {
        QString plan, h;
        readSrc(repo + QStringLiteral("/src/app/project_generator_plan.cpp"), &plan);
        readSrc(repo + QStringLiteral("/src/app/project_renderer.h"), &h);
        QVERIFY2(h.contains(QStringLiteral("bool sizeVariant")),
                 "v2.126：readmeSource 须有 sizeVariant 参数");
        // 生成清单把 nano 探测结果传给 README（readmeSource 尾参 = useNano）；
        // 用 lastIndexOf 锚定最后一处调用（req.cpp, 在本文件更早处还有别的调用点）
        const int cppArg = plan.lastIndexOf(QStringLiteral("req.cpp,"));
        const int nanoArg = plan.indexOf(QStringLiteral("useNano)"), cppArg);
        QVERIFY2(cppArg >= 0 && nanoArg > cppArg && nanoArg - cppArg < 200,
                 "v2.126：生成清单须把 nano 探测结果传给 README（清单一致性）");
    }
}

// F7-1：release-size 变体的 -Os 曾被 CMake 默认 CMAKE_*_FLAGS_RELEASE="-O3 -DNDEBUG"
// 覆盖（gcc 取最后一个 -O），实测 C/CXX 最终都是 -O3；CXX_FLAGS_INIT 还漏了
// MCU_OPT_LEVEL。修法是工具链文件显式重设各 build type 剥掉 -O，并让 CXX 也接
// 优化档；build.ps1 加 release-size 真编译 + FLAGS 断言（老用例只验 preset JSON）。
void TestLayering::f71ReleaseOptimizationGuard()
{
    const QString repo = repoRoot();
    const auto read = [&repo](const QString &rel, QString *out) {
        QFile f(repo + rel);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(rel)));
        *out = QString::fromUtf8(f.readAll());
    };

    QString tc;
    read(QStringLiteral("/cmake/arm-none-eabi.cmake"), &tc);
    // CXX 必须和 C 一样吃 MCU_OPT_LEVEL
    const int cxxInit = tc.indexOf(QStringLiteral("CMAKE_CXX_FLAGS_INIT"));
    const int cxxEnd = tc.indexOf(QStringLiteral("set(_mcu_specs"), cxxInit);
    QVERIFY2(cxxInit >= 0 && cxxEnd > cxxInit, "F7-1：缺 CMAKE_CXX_FLAGS_INIT 块");
    QVERIFY2(tc.mid(cxxInit, cxxEnd - cxxInit).contains(QStringLiteral("${MCU_OPT_LEVEL}")),
             "F7-1：CXX_FLAGS_INIT 必须接 MCU_OPT_LEVEL，否则 C++ 变体无优化档");
    // 各 build type 的 -O 必须被剥掉（保留 -DNDEBUG / -g）
    for (const char *v : { "CMAKE_C_FLAGS_RELEASE", "CMAKE_CXX_FLAGS_RELEASE",
                           "CMAKE_C_FLAGS_RELWITHDEBINFO", "CMAKE_CXX_FLAGS_RELWITHDEBINFO",
                           "CMAKE_C_FLAGS_MINSIZEREL", "CMAKE_CXX_FLAGS_MINSIZEREL" }) {
        int pos = tc.indexOf(QLatin1String(v));
        // 跳过注释里的提及，锚定 set(...) 那一行
        while (pos >= 0 && tc.lastIndexOf(QLatin1Char('\n'), pos - 1) >= 0
               && tc.mid(tc.lastIndexOf(QLatin1Char('\n'), pos - 1) + 1, pos - tc.lastIndexOf(QLatin1Char('\n'), pos - 1) - 1).trimmed().startsWith(QLatin1Char('#')))
            pos = tc.indexOf(QLatin1String(v), pos + 1);
        QVERIFY2(pos >= 0, qPrintable(QStringLiteral("F7-1：工具链未显式重设 %1").arg(v)));
        const int eol = tc.indexOf(QLatin1Char('\n'), pos);
        const QString line = tc.mid(pos, eol - pos);
        QVERIFY2(!line.contains(QStringLiteral("-O3")) && !line.contains(QStringLiteral("-O2"))
                 && !line.contains(QStringLiteral("-Os")),
                 qPrintable(QStringLiteral("F7-1：%1 仍带默认 -O，会覆盖 MCU_OPT_LEVEL：%2").arg(v, line)));
    }
    // build.ps1 必须有 release-size 真编译门与 FLAGS 断言（不能只验 preset JSON）
    QString ps;
    read(QStringLiteral("/build.ps1"), &ps);
    QVERIFY2(ps.contains(QStringLiteral("--preset release-size")),
             "F7-1：build.ps1 缺 release-size 真编译门");
    QVERIFY2(ps.contains(QStringLiteral("-Os")) && ps.contains(QStringLiteral("F7-1")),
             "F7-1：build.ps1 缺 release-size 的 -Os FLAGS 断言");
}

// F7-2：CI 门禁注释曾写 ctest 23 组 / 19 项真编译（实际 27/26），且默认
// -NoCompile -NoSim 让 CI 永远跳过真编译与 host_sim——两条 --cmsis 漏检
// （F6-3、v2.138）都是这么溜过去的。断言注释口径与源码实际数量同步，
// 并保留"本地交付必须全量门"的警告。
void TestLayering::f72CiGateDocGuard()
{
    const QString repo = repoRoot();
    QString yml, ps;
    const auto read = [&repo](const QString &rel, QString *out) {
        QFile f(repo + rel);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(rel)));
        *out = QString::fromUtf8(f.readAll());
    };
    read(QStringLiteral("/.workflow/MasterPipeline.yml"), &yml);
    read(QStringLiteral("/build.ps1"), &ps);

    // D79（2026-12-04）：顶层下限必须 ≥3.22——tests 的 ENVIRONMENT_MODIFICATION
    // 测试属性 3.22 才生效，低版本 cmake 会静默忽略（PATH 不展开 → 测试全红），
    // 不许下限与实际用法脱节。
    {
        QFile f(repo + QStringLiteral("/CMakeLists.txt"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到顶层 CMakeLists.txt");
        const QString top = QString::fromUtf8(f.readAll());
        QVERIFY2(top.contains(QStringLiteral("cmake_minimum_required(VERSION 3.22)")),
                 "D79：顶层 CMake 下限须 ≥3.22（tests 用了 ENVIRONMENT_MODIFICATION）");
    }
    // D81（2026-12-04）：shell@agent 的 runner 默认 shell 无官方定论，script
    // 段不得残留 cmd 专属语法（setlocal/%VAR%/errorlevel/rem）——PowerShell 下
    // 整段失效；跨 shell 稳定形式是一行 powershell -File 调用仓库内 ci_gate.ps1。
    QVERIFY2(!yml.contains(QStringLiteral("setlocal")) && !yml.contains(QStringLiteral("errorlevel"))
                 && !yml.contains(QStringLiteral("rem ")) && !yml.contains(QStringLiteral("%MCUPACK_")),
             "D81：CI script 残留 cmd 专属语法（runner shell 未钉死，整段会失效）");
    QVERIFY2(yml.contains(QStringLiteral("scripts\\ci_gate.ps1")),
             "D81：script 须收敛为跨 shell 单行调用 scripts/ci_gate.ps1");
    QVERIFY2(yml.contains(QStringLiteral("cd / EXTRA_ARGS")) && yml.contains(QStringLiteral("EXTRA_ARGS 拆参")),
             "D81：ci_gate.ps1 职责注释须保留（防止回填 cmd 语法时丢上下文）");

    QVERIFY2(yml.contains(QStringLiteral("27 组")), "F7-2：CI 注释须写 ctest 27 组");
    QVERIFY2(yml.contains(QStringLiteral("41 组")), "F7-2：CI 注释须写 41 组真编译");
    QVERIFY2(!yml.contains(QStringLiteral("23 组")) && !yml.contains(QStringLiteral("19 组")),
             "F7-2：CI 注释出现陈旧的 23/19 组口径");
    QVERIFY2(yml.contains(QStringLiteral("build.ps1 -Test")),
             "F7-2：CI 注释须保留本地全量门提醒");
    // 注释口径必须与源码实际吻合：build.ps1 的 $Templates 数组里 26 个 @{ id = ... }
    const int tplStart = ps.indexOf(QStringLiteral("$Templates = @("));
    const int tplEnd = ps.indexOf(QStringLiteral("            )"), tplStart);
    QVERIFY2(tplStart >= 0 && tplEnd > tplStart, "F7-2：build.ps1 找不到 $Templates 数组");
    const int count = ps.mid(tplStart, tplEnd - tplStart).count(QStringLiteral("@{ id = "));
    QVERIFY2(count == 41, qPrintable(QStringLiteral("F7-2：真编译模板数变成 %1（CI 注释需同步）").arg(count)));
}

// 箱 4（2026-12-04，v2.151）：插件版本双源漂移——v2.109 D2-M2 只把 McuPack.json
// 升到 2.108.0，kPluginVersion 手写常量停 2.70.0，v2.71~151 的 IDE 日志/关于页
// 版本全部失真。根治：kPluginVersion 改消费 CMake 注入宏（真源=manifest），
// 三个含消费方的 target 都注入。护栏钉机制不钉具体值（值随 manifest 演进）。
void TestLayering::v2151VersionSingleSourceGuard()
{
    const QString repo = repoRoot();
    QString ver, cmake;
    {
        QFile f(repo + QStringLiteral("/src/mcupack_version.h"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 mcupack_version.h");
        ver = QString::fromUtf8(f.readAll());
    }
    {
        QFile f(repo + QStringLiteral("/src/CMakeLists.txt"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 src/CMakeLists.txt");
        cmake = QString::fromUtf8(f.readAll());
    }
    QVERIFY2(ver.contains(QStringLiteral("kPluginVersion[] = MCUPACK_PLUGIN_VERSION;")),
             "v2.151：kPluginVersion 须消费 CMake 注入宏（真源=McuPack.json Version）");
    QVERIFY2(ver.contains(QStringLiteral("#error \"MCUPACK_PLUGIN_VERSION 未注入")),
             "v2.151：宏缺失须编译期即红，不许静默 fallback 字面量");
    QVERIFY2(!ver.contains(QStringLiteral("kPluginVersion[] = \"")),
             "v2.151：不得复活手写字面量版本号（v2.71~151 全失真的根因）");
    for (const QLatin1String t : {QLatin1String("mcupack_app"), QLatin1String("mcupack_ide"),
                                  QLatin1String("McuPack")}) {
        QVERIFY2(cmake.contains(QStringLiteral("target_compile_definitions(%1 PRIVATE ${MCUPACK_VERSION_DEF})")
                                    .arg(QLatin1String(t))),
                 qPrintable(QStringLiteral("v2.151：%1 须注入 MCUPACK_PLUGIN_VERSION（缺一处=该 target 版本显示失真）")
                                .arg(QLatin1String(t))));
    }
}

// v2.160（§6.6.19，2026-12-05）：CLI --target 订购型号归一化接线护栏。
// pyOCD --target 只认 pack 器件名，订购型号（STM32F103ZET6）直接不识别
// （§6.6.17 第 1 条使用约束）。修复 = main() 里复用 App::DeviceResolver 三级
// 匹配归一，不许复制第二份前缀推导规则（B1 精神），也不许拆掉接线。
void TestLayering::v2160TargetOrderingCodeGuard()
{
    const QString repo = repoRoot();
    QString argsCpp, cmake;
    {
        QFile f(repo + QStringLiteral("/src/tools/debug_probe/debug_probe_args.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 tools/debug_probe/debug_probe_args.cpp");
        argsCpp = QString::fromUtf8(f.readAll());
    }
    {
        QFile f(repo + QStringLiteral("/src/CMakeLists.txt"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 "读不到 src/CMakeLists.txt");
        cmake = QString::fromUtf8(f.readAll());
    }
    QVERIFY2(argsCpp.contains(QStringLiteral("#include \"device_resolver.h\"")),
             "v2.160：args TU 须 include device_resolver.h（M38 三级匹配唯一事实源）");
    QVERIFY2(argsCpp.contains(QStringLiteral("App::DeviceResolver::resolve(*idx, o.targetName)")),
             "v2.160：--target 归一化须复用 App::DeviceResolver，不得自造前缀推导");
    QVERIFY2(argsCpp.contains(QStringLiteral("按前缀匹配到器件")),
             "v2.160：order-code-prefix 改写须打 [target] 人话行");
    QVERIFY2(cmake.contains(QStringLiteral("target_link_libraries(mcupack_debug PRIVATE mcupack_infra mcupack_app)")),
             "v2.160：mcupack_debug 须链 mcupack_app（DeviceResolver 所在层）");
}

// v2.162（2026-12-06）：OTA 对话框日志区中文乱码——onProcessFinished 用
// fromLocal8Bit 硬解 UTF-8 输出（mcupack_debug / pyocd 子进程），是 v2.69 A4
// 「同类残留」治理的最后一处。解码必须走 infra 的 decodeProcessOutput
//（严格 UTF-8 往返校验、非法回退本地代码页），fromLocal8Bit 硬解不得复活。
void TestLayering::v2162OtaLogDecodeGuard()
{
    QFile f(repoRoot() + QStringLiteral("/src/ui/ota_update_dialog.cpp"));
    QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
             "读不到 ui/ota_update_dialog.cpp");
    const QString cpp = QString::fromUtf8(f.readAll());
    QVERIFY2(cpp.contains(QStringLiteral("Infra::decodeProcessOutput(m_proc.readAllStandardOutput())"))
                 && cpp.contains(QStringLiteral("Infra::decodeProcessOutput(m_proc.readAllStandardError())")),
             "v2.162：OTA 日志解码须用 Infra::decodeProcessOutput（UTF-8 优先/GBK 回退）");
    QVERIFY2(!cpp.contains(QStringLiteral("fromLocal8Bit")),
             "v2.162：ota_update_dialog.cpp 不得残留 fromLocal8Bit 硬解（乱码根因）");
}

// v2.163（§6.6.14 留项收口 / §6.6.22 定盘）：F5「复位运行（纯烧录）」真接线 +
// freezeWatchdog 复选框清理的源码级护栏——
//  · factory：runMode 不再无条件 errorTask，只 OpenOCD 分派维持指引；breakOnMain 关闭链；
//  · recipe：前缀 runAfterFlash 接线 + 方言序列尾追（continue 必须最后一条）；
//  · UI：settings_tabs / debug_page 的 freeze 复选框成员必须清零（防回潮）。
void TestLayering::v2163F5RunAfterFlashWired()
{
    const QString repo = repoRoot();
    const auto readSrc = [&repo](const QString &relPath, QString *out) {
        QFile f(repo + relPath);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(relPath)));
        *out = QString::fromUtf8(f.readAll());
    };

    {
        QString code;
        readSrc(QStringLiteral("/src/ide/mcurunconfigurationfactory.cpp"), &code);
        QVERIFY2(code.contains(QStringLiteral("setBreakOnMain(!attachOnly && !runMode)")),
                 "v2.163：F5 复位运行必须关 breakOnMain（§6.6.14 原堵点）");
        QVERIFY2(code.contains(QStringLiteral("rp.setContinueAfterAttach(true)")),
                 "v2.163：复位运行须开 continueAfterAttach（引擎 attach 装配会打断目标，真机 COM8 零字节教训）");
        QVERIFY2(code.contains(QStringLiteral("rp.setCloseMode(Debugger::DetachAtClose)")),
                 "v2.163：复位运行停止会话须 detach（kill 留目标在 halt，真机停止后 COM8 零字节教训）");
        QVERIFY2(code.contains(QStringLiteral("attachOnly, runMode, launch.exe.path")),
                 "v2.163：runMode 必须传进 buildAfterConnectCommands");
    }
    {
        QString code;
        readSrc(QStringLiteral("/src/ide/mcurundebugrecipe.cpp"), &code);
        QVERIFY2(code.contains(QStringLiteral("connectOpts.runAfterFlash = runMode")),
                 "v2.163：F5 前缀须接 runAfterFlash（尾部不发复位停住）");
        QVERIFY2(code.contains(QStringLiteral("attachOnly || runMode")),
                 "v2.163：复位运行须跳过软启动（与 CLI --run 同语义）");
        QVERIFY2(code.contains(QStringLiteral("debugResetRunCommands(backend)")),
                 "v2.163：复位运行方言序列必须尾追");
        QVERIFY2(code.contains(QStringLiteral("cmd != QLatin1String(\"continue\")")),
                 "v2.163：F5 只发方言复位段——console continue 与引擎运行态失配（真机 40s 无响应），续跑归 continueAfterAttach");
    }
    {
        QString settingsCode;
        readSrc(QStringLiteral("/src/ui/settings_page/settings_tabs.cpp"), &settingsCode);
        QVERIFY2(!settingsCode.contains(QStringLiteral("m_freezeWatchdog")),
                 "v2.163：Settings 置灰复选框须删除（M48 后固件侧无条件冻结，开关 obsolete）");
        QString wizardCode;
        readSrc(QStringLiteral("/src/ui/wizard/debug_page.cpp"), &wizardCode);
        QVERIFY2(!wizardCode.contains(QStringLiteral("m_freeze")),
                 "v2.163：向导「冻结 IWDG」复选框须删除（§6.6.22 定盘 3）");
    }
}

// v2.164（§6.6.23）：OpenOCD F5 复位运行放开——CLI 真机探针验得 gdbserver 断连即
// resume（EXIT=0 + COM8 tick 连续），判定表「断连即 resume」分支命中。锚住三件事：
// factory 的 errorTask 分派删除、recipe 对 OpenOCD 尾追复位停住（不复用 CLI 的
// monitor reset run——目标先跑、引擎再 continue 失配）、Run 页 tooltip 同步。
void TestLayering::v2164OpenOcdRunAfterFlashOpen()
{
    const QString repo = repoRoot();
    const auto readSrc = [&repo](const QString &relPath, QString *out) {
        QFile f(repo + relPath);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(relPath)));
        *out = QString::fromUtf8(f.readAll());
    };

    {
        QString code;
        readSrc(QStringLiteral("/src/ide/mcurunconfigurationfactory.cpp"), &code);
        QVERIFY2(!code.contains(QStringLiteral("OpenOCD 后端暂不支持")),
                 "v2.164：OpenOCD errorTask 分派须删除（resume 语义已真机验收）");
        QVERIFY2(!code.contains(QStringLiteral("runMode && backend == Infra::DebugBackend::OpenOcd")),
                 "v2.164：复位运行不再按后端拦截");
    }
    {
        QString code;
        readSrc(QStringLiteral("/src/ide/mcurundebugrecipe.cpp"), &code);
        QVERIFY2(code.contains(QStringLiteral("backend == Infra::DebugBackend::OpenOcd")),
                 "v2.164：recipe 须对 OpenOCD 单独给复位段");
        QVERIFY2(code.contains(QStringLiteral("Infra::debugMonitorResetCommand(backend)")),
                 "v2.164：OpenOCD F5 复位段 = 复位停住（续跑归引擎 -exec-continue）");
    }
    {
        QString rcCode;
        readSrc(QStringLiteral("/src/ide/mcurunconfiguration.cpp"), &rcCode);
        QVERIFY2(!rcCode.contains(QStringLiteral("OpenOCD 后端暂不支持")),
                 "v2.164：Run 页 tooltip 不再说 OpenOCD 除外");
    }
}

// v2.165（M51，§6.6.24）：第三方头警告隔离——include/vendor 进 SYSTEM PRIVATE
// 块（-isystem 静音厂商头警告）。分类承接（渲染层 vendorIncludeDirs）与两条
// 往返链路（分区调整/存量升级）的按类回读不得拆；vendor 头目录不得再混进
// 用户目录的 PRIVATE 块。
void TestLayering::v2165VendorIncludeSystem()
{
    // moc 对宏参数里的括号敏感——含 ( ) 的 needle 全部先落局部常量再进断言
    const QString kVendorAdd =
        QStringLiteral("vendorIncludeDirs << QStringLiteral(\"include/vendor\")");
    const QString kLegacyAdd =
        QStringLiteral("extraIncludeDirs << QStringLiteral(\"include/vendor\")");
    const QString kSystemMulti =
        QStringLiteral("target_include_directories(${t} SYSTEM PRIVATE");
    const QString kSystemSingle =
        QStringLiteral("target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE");
    const QString kHelperUse = QStringLiteral("appendIncludeDirLines(out");

    const QString repo = repoRoot();
    const auto readSrc = [&repo](const QString &relPath, QString *out) {
        QFile f(repo + relPath);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(relPath)));
        *out = QString::fromUtf8(f.readAll());
    };

    {
        QString code;
        readSrc(QStringLiteral("/src/app/project_generator_assets.cpp"), &code);
        QVERIFY2(code.contains(kVendorAdd),
                 "v2.165：include/vendor 须进 vendorIncludeDirs（SYSTEM 分类承接）");
        QVERIFY2(!code.contains(kLegacyAdd),
                 "v2.165：include/vendor 不得再混进用户目录的 PRIVATE 块");
    }
    {
        QString code;
        readSrc(QStringLiteral("/src/app/project_renderer_cmake.cpp"), &code);
        QVERIFY2(code.contains(QStringLiteral("SYSTEM PRIVATE")),
                 "v2.165：渲染层须有 SYSTEM PRIVATE 块（-isystem 静音厂商头）");
        QVERIFY2(code.count(kHelperUse) >= 4,
                 "v2.165：PRIVATE/SYSTEM 两块 × 单/多 target 须共用同一目录行 helper");
    }
    {
        QString code;
        readSrc(QStringLiteral("/src/app/use_cases/adjust_partitions.cpp"), &code);
        QVERIFY2(code.contains(kSystemMulti),
                 "v2.165：分区调整须按类回读 SYSTEM 块");
        QVERIFY2(code.contains(QStringLiteral("vendorIncludeDirs")),
                 "v2.165：分区调整须把 vendor 目录传回渲染层");
    }
    {
        QString code;
        readSrc(QStringLiteral("/src/app/use_cases/build_upgrade_artifacts.cpp"), &code);
        QVERIFY2(code.contains(kSystemSingle),
                 "v2.165：存量升级须按类回读 SYSTEM 块");
        QVERIFY2(code.contains(kSystemSingle) && code.contains(QStringLiteral("hasSingleLineBlock")),
                 "v2.165：SYSTEM 块的单行写法守卫不得缺席");
    }
}

// v2.166（M41-①，§6.6.25）：UI 状态色主题一致性——src/ui 的语义色全部走
// uiTheme()（亮/暗自适应），不再散落硬编码 hex。白名单只有 theme_palette.cpp（常量
// 唯一归属点）与 partition_bar.cpp（自绘内容语义配色，双主题可读，本版留项）。
void TestLayering::v2166UiThemeSemanticColors()
{
    const QString repo = repoRoot();
    // src/ui 下所有 .cpp（含子目录）递归收集
    QStringList files;
    QStringList pending;
    const QDir root(repo + QStringLiteral("/src/ui"));
    const QFileInfoList entries =
        root.entryInfoList(QDir::Files | QDir::AllDirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &e : entries) {
        if (e.isDir())
            pending << e.absoluteFilePath();
        else if (e.fileName().endsWith(QLatin1String(".cpp")))
            files << e.absoluteFilePath();
    }
    while (!pending.isEmpty()) {
        const QDir d(pending.takeFirst());
        const QFileInfoList sub =
            d.entryInfoList(QDir::Files | QDir::AllDirs | QDir::NoDotAndDotDot);
        for (const QFileInfo &e : sub) {
            if (e.isDir())
                pending << e.absoluteFilePath();
            else if (e.fileName().endsWith(QLatin1String(".cpp")))
                files << e.absoluteFilePath();
        }
    }
    QVERIFY2(files.size() >= 10, "src/ui 源码收集异常，递归扫描没生效");

    // ① 禁 hex 状态色字面量（theme_palette.cpp 常量白名单；partition_bar.cpp 留项白名单）
    for (const QString &path : std::as_const(files)) {
        const QString name = QFileInfo(path).fileName();
        if (name == QLatin1String("theme_palette.cpp")
            || name == QLatin1String("partition_bar.cpp"))
            continue;
        QFile f(path);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(name)));
        const QString code = QString::fromUtf8(f.readAll());
        QVERIFY2(!code.contains(QStringLiteral("color:#")),
                 qPrintable(QStringLiteral(
                                "v2.166：%1 还有硬编码状态色，应改走 uiTheme()").arg(name)));
    }

    // ② theme_palette 常量点存在且亮/暗双档齐备
    {
        QFile f(repo + QStringLiteral("/src/ui/theme_palette.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 theme_palette.cpp");
        const QString code = QString::fromUtf8(f.readAll());
        QVERIFY2(code.contains(QStringLiteral("lightness() < 128")),
                 "v2.166：theme_palette 须按窗口色亮度判亮/暗主题");
        QVERIFY2(code.contains(QStringLiteral("darkError"))
                     && code.contains(QStringLiteral("lightError")),
                 "v2.166：亮/暗双档常量必须成对存在（亮档=历史值防漂移基线）");
    }

    // ③ settings_tabs 的可翻译源串不得内嵌 hex 样式（颜色由调用点按 uiTheme 包）
    {
        QFile f(repo + QStringLiteral("/src/ui/settings_page/settings_tabs.cpp"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 settings_tabs.cpp");
        const QString code = QString::fromUtf8(f.readAll());
        QVERIFY2(!code.contains(QStringLiteral("color:#")),
                 "v2.166：settings_tabs 不得硬编码色值（Tr::tr 源串只留纯文本）");
        QVERIFY2(code.contains(QStringLiteral("statusWarning")),
                 "v2.166：工具根警告 span 须走 statusWarning()");
    }
}
// 导致 SystemCoreClockUpdate() 把 HSI 主频报回目标频率（串口差 9 倍 + 降级提示不打印）。
// 源码级断言守住五个档案，host_sim 场景 C 守住运行时行为，两层缺一不可。
void TestLayering::f81HseFallbackFlagGuard()
{
    const QString repo = repoRoot();
    const auto read = [&repo](const QString &rel) -> QString {
        QFile f(repo + rel);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            return QString();
        return QString::fromUtf8(f.readAll());
    };

    // 五个 ST 家族：每个 HSE 失败早退块（HSERDY==0 到 return）都必须置标志
    const QStringList families = {
        QStringLiteral("cm3_f1_clock"), QStringLiteral("cm3_f2_clock"),
        QStringLiteral("cm4_f4_clock"), QStringLiteral("cm7_f7_clock"),
        QStringLiteral("cm7_h7_clock")
    };
    for (const QString &name : families) {
        const QString src = read(QStringLiteral("/src/domain/%1.cpp").arg(name));
        const int pos = src.indexOf(QStringLiteral("HSERDY) == 0u) {"));
        QVERIFY2(pos >= 0, qPrintable(QStringLiteral("F8-1：%1 找不到 HSE 失败分支").arg(name)));
        const int end = src.indexOf(QStringLiteral("return;"), pos);
        QVERIFY2(end > pos, qPrintable(QStringLiteral("F8-1：%1 HSE 分支无 return").arg(name)));
        const QString block = src.mid(pos, end - pos);
        QVERIFY2(block.contains(QStringLiteral("g_mcupack_clock_failed = 1u")),
                 qPrintable(QStringLiteral("F8-1：%1 HSE 失败分支未置降级标志").arg(name)));
    }

    // host_sim 场景 C：CR=0（HSE 不起振）+ Update 后保持 HSI 的断言都必须在
    const QString sim = read(QStringLiteral("/tests/host_sim/sim_clock.c"));
    QVERIFY2(sim.contains(QStringLiteral("sim_rcc.CR = 0u")), "F8-1：host_sim 缺 HSE 不起振场景");
    QVERIFY2(sim.contains(QStringLiteral("SystemCoreClockUpdate()")), "F8-1：host_sim 未断言 Update 后保持 HSI");
    QVERIFY2(sim.contains(QStringLiteral("hse-never-ready")), "F8-1：host_sim 缺场景 C 断言标签");
}

// v2.127（M4-3）：板级预设——纯数据 TU + 家族感知 UI + CLI --board，预设只做填表器
void TestLayering::v2127BoardPresetGuard()
{
    const QString repo = repoRoot();
    const auto readSrc = [](const QString &relPath, QString *out) {
        QFile f(relPath);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(relPath)));
        *out = QString::fromUtf8(f.readAll());
    };

    // 1) 数据表登记 + 三访问函数（static 表、familyKey 过滤）
    {
        QString h, cpp, cmake;
        readSrc(repo + QStringLiteral("/src/app/board_presets.h"), &h);
        readSrc(repo + QStringLiteral("/src/app/board_presets.cpp"), &cpp);
        readSrc(repo + QStringLiteral("/src/CMakeLists.txt"), &cmake);
        QVERIFY2(h.contains(QStringLiteral("boardPresetsForFamily"))
                     && h.contains(QStringLiteral("boardPresetFor"))
                     && h.contains(QStringLiteral("allBoardPresets")),
                 "v2.127：board_presets 须有全量/精确查/按家族过滤三访问函数");
        QVERIFY2(cpp.contains(QStringLiteral("ledActiveLow = true"))
                     && cpp.contains(QStringLiteral("bluepill-f103")),
                 "v2.127：BluePill 预设须钉住低电平点亮口径（阳极接 3.3V）");
        QVERIFY2(cmake.contains(QStringLiteral("app/board_presets.cpp")),
                 "v2.127：数据表须登记进构建");
    }

    // 2) UI：P3 下拉按家族重建 + activated 语义（程序性改动不回环填表）
    {
        QString page;
        readSrc(repo + QStringLiteral("/src/ui/wizard/template_page.cpp"), &page);
        QVERIFY2(page.contains(QStringLiteral("rebuildBoardPresets"))
                     && page.contains(QStringLiteral("applyBoardPreset")),
                 "v2.127：模板页须有预设重建与填表两步");
        QVERIFY2(page.contains(QStringLiteral("QComboBox::activated")),
                 "v2.127：预设必须走 activated（用户选定），currentIndexChanged 会回环");
        QVERIFY2(page.contains(QStringLiteral("boardPresetsForFamily")),
                 "v2.127：下拉清单须按器件家族过滤");
        QVERIFY2(page.contains(QStringLiteral("mcupackBoardPresetCombo")),
                 "v2.127：objectName 须钉住（offscreen 测试靠它找控件）");
    }

    // 3) CLI --board：显式旗标覆盖预设（seen* 记账），未知 key 明确报错
    {
        QString cli;
        readSrc(repo + QStringLiteral("/src/tools/gen_probe/main.cpp"), &cli);
        QVERIFY2(cli.contains(QStringLiteral("QLatin1String(\"--board\")"))
                     && cli.contains(QStringLiteral("boardPresetFor")),
                 "v2.127：CLI 须有 --board 且查预设表");
        QVERIFY2(cli.contains(QStringLiteral("seenLed")) && cli.contains(QStringLiteral("seenHse")),
                 "v2.127：显式旗标须覆盖预设（seen* 记账），参数顺序不影响语义");
        QVERIFY2(cli.contains(QStringLiteral("未知板级预设")),
                 "v2.127：未知 key 须报错并列出可用项，不静默回退默认");
    }
}

// C2（2026-11-20）：autoResumeAfterArm 接入 SettingsStore 调试组 + 设置页。
// 防回归点：(1) 键统一为小写 debug/autoResumeAfterArm（旧大写 D 键作废，
// 源码里不得再出现）；(2) 设置页有可见复选框；(3) armer 事件触发时实时读
// （删掉了快照式 setAutoResume）——改设置即生效不必重启。
void TestLayering::c2AutoResumeSettingGuard()
{
    const QString repo = repoRoot();
    const auto readSrc = [](const QString &relPath, QString *out) {
        QFile f(relPath);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(relPath)));
        *out = QString::fromUtf8(f.readAll());
    };

    {
        QString code;
        readSrc(repo + QStringLiteral("/src/app/settings_groups.cpp"), &code);
        QVERIFY2(code.contains(QStringLiteral("\"debug/autoResumeAfterArm\"")),
                 "C2：DebugSettings 键必须是小写 debug/autoResumeAfterArm");
        QVERIFY2(code.contains(QStringLiteral("flag(kAutoResume, false)"))
                     && code.contains(QStringLiteral("putIfNotDefault(kAutoResume,")),
                 "C2：DebugSettings read/write 必须覆盖 autoResumeAfterArm");
    }
    {
        QString code;
        readSrc(repo + QStringLiteral("/src/ui/settings_page/settings_tabs.cpp"), &code);
        QVERIFY2(code.contains(QStringLiteral("nameWidget(m_autoResume, \"autoResumeAfterArm\")")),
                 "C2：设置页调试子页必须暴露 autoResumeAfterArm 复选框");
    }
    {
        QString code;
        readSrc(repo + QStringLiteral("/src/ide/breakpoint_armer.cpp"), &code);
        QVERIFY2(code.contains(QStringLiteral("McuPack/debug/autoResumeAfterArm")),
                 "C2：armer 必须实时读 McuPack/debug/autoResumeAfterArm");
        QVERIFY2(!code.contains(QStringLiteral("m_autoResume")),
                 "C2：armer 不再保留快照式成员（改设置须即生效）");
    }
    // 旧大写 D 键全仓清零（防两套键并存）
    {
        QString code;
        readSrc(repo + QStringLiteral("/src/ide/mcurunconfigurationfactory.cpp"), &code);
        QVERIFY2(!code.contains(QStringLiteral("McuPack/Debug/autoResumeAfterArm")),
                 "C2：旧大写 D 键 McuPack/Debug/autoResumeAfterArm 已作废，不得回潮");
    }
}

// C1（2026-11-20）：infra 层 192 处用户可见中文文案转 Tr::tr 后的护栏。
//  · i18n_update.py 的 SCAN_ROOTS 必须含 src/infra（漏掉 = 新串永远不入 .ts）；
//  · mcupack_infra 必须保留 src 根 include（mcupacktr.h 可达）；
//  · infra 的 .cpp 代码区（剥掉 // 注释）不得再出现 QStringLiteral 包中文 ——
//    用户可见诊断一律 Tr::tr；日志/内部串也不该用中文 QStringLiteral 新增。
void TestLayering::c1InfraStringsI18n()
{
    const QString repo = repoRoot();

    {
        QFile f(repo + QStringLiteral("/tools/i18n_update.py"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 tools/i18n_update.py");
        const QString py = QString::fromUtf8(f.readAll());
        QVERIFY2(py.contains(QStringLiteral("SCAN_ROOTS = [\"src/ui\", \"src/ide\", \"src/app\", \"src/infra\"]")),
                 "C1：SCAN_ROOTS 必须含 src/infra，否则 infra 新串不入 .ts");
    }
    {
        QFile f(repo + QStringLiteral("/src/CMakeLists.txt"));
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "读不到 src/CMakeLists.txt");
        const QString cmake = QString::fromUtf8(f.readAll());
        QVERIFY2(cmake.contains(QStringLiteral("target_include_directories(mcupack_infra PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})")),
                 "C1：mcupack_infra 需要根目录 include 才能 #include \"mcupacktr.h\"");
    }

    // 剥 // 注释后扫描中文 QStringLiteral 残留
    const QDir infraDir(repo + QStringLiteral("/src/infra"));
    QFileInfoList entries;
    for (const QFileInfo &fi : infraDir.entryInfoList(QDir::AllDirs | QDir::NoDotAndDotDot))
        entries << QDir(fi.absoluteFilePath()).entryInfoList({QStringLiteral("*.cpp")}, QDir::Files);
    entries << QDir(repo + QStringLiteral("/src/infra")).entryInfoList({QStringLiteral("*.cpp")}, QDir::Files);

    QVERIFY2(!entries.isEmpty(), "C1：src/infra 下没扫到任何 .cpp（目录约定变了？）");
    for (const QFileInfo &fi : entries) {
        QFile f(fi.absoluteFilePath());
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(fi.fileName())));
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QString stripped;
        stripped.reserve(code.size());
        for (const QString &line : code.split(QLatin1Char('\n'))) {
            bool inStr = false;
            int cut = line.size();
            for (int i = 0; i < line.size(); ++i) {
                const QChar c = line.at(i);
                if (c == QLatin1Char('"') && (i == 0 || line.at(i - 1) != QLatin1Char('\\')))
                    inStr = !inStr;
                if (!inStr && c == QLatin1Char('/') && i + 1 < line.size()
                    && line.at(i + 1) == QLatin1Char('/')) {
                    cut = i;
                    break;
                }
            }
            stripped += line.left(cut) + QLatin1Char('\n');
        }
        const QRegularExpression re(QStringLiteral(
            "QStringLiteral\\(\"[^\"]*[\\x{4e00}-\\x{9fff}][^\"]*\"\\)"));
        const QRegularExpressionMatch hit = re.match(stripped);
        QVERIFY2(!hit.hasMatch(),
                 qPrintable(QStringLiteral("C1：%1 代码区仍有中文 QStringLiteral（用户可见文案应走 Tr::tr）→ 命中：%2")
                                .arg(fi.fileName(), hit.captured(0).left(120))));
    }
}

// R-P2（2026-11-21）：app 层用户可见中文文案转 Tr::tr 后的护栏（C1 同口径，扫 src/app 递归）。
// 豁免两类落盘内容：project_renderer.cpp（生成的固件/工程文件里的中文注释，翻译会破坏生成物）
// 与 QStringLiteral 字面量内含 C 注释标记（/* 或 * ）的行（project_generator.cpp 写进 main.c
// 的示例注释块）——用户可见诊断一律 Tr::tr。
void TestLayering::c1AppStringsI18n()
{
    const QString repo = repoRoot();
    const QDir appDir(repo + QStringLiteral("/src/app"));
    QFileInfoList entries;
    for (const QFileInfo &fi : appDir.entryInfoList(QDir::AllDirs | QDir::NoDotAndDotDot))
        entries << QDir(fi.absoluteFilePath()).entryInfoList({QStringLiteral("*.cpp")}, QDir::Files);
    entries << appDir.entryInfoList({QStringLiteral("*.cpp")}, QDir::Files);

    QVERIFY2(!entries.isEmpty(), "R-P2：src/app 下没扫到任何 .cpp（目录约定变了？）");
    for (const QFileInfo &fi : entries) {
        if (fi.fileName().startsWith(QLatin1String("project_renderer")))
            continue;   // 生成器输出本体（v2.107 起按产物拆成 4 个文件）：固件/工程文件内的中文注释是落盘内容
        QFile f(fi.absoluteFilePath());
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text),
                 qPrintable(QStringLiteral("读不到 %1").arg(fi.fileName())));
        const QString code = QString::fromUtf8(f.readAll())
                                    .replace(QLatin1String("\r\n"), QLatin1String("\n"));
        QString stripped;
        stripped.reserve(code.size());
        for (const QString &line : code.split(QLatin1Char('\n'))) {
            bool inStr = false;
            int cut = line.size();
            for (int i = 0; i < line.size(); ++i) {
                const QChar c = line.at(i);
                if (c == QLatin1Char('"') && (i == 0 || line.at(i - 1) != QLatin1Char('\\')))
                    inStr = !inStr;
                if (!inStr && c == QLatin1Char('/') && i + 1 < line.size()
                    && line.at(i + 1) == QLatin1Char('/')) {
                    cut = i;
                    break;
                }
            }
            stripped += line.left(cut) + QLatin1Char('\n');
        }
        const QRegularExpression re(QStringLiteral(
            "QStringLiteral\\(\"[^\"]*[\\x{4e00}-\\x{9fff}][^\"]*\"\\)"));
        QRegularExpressionMatchIterator it = re.globalMatch(stripped);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            // 字面量本身是 C 注释（写进生成文件的注释内容）→ 豁免
            if (m.captured(0).contains(QLatin1String("/*")) || m.captured(0).contains(QLatin1String(" * ")))
                continue;
            QVERIFY2(false, qPrintable(QStringLiteral("R-P2：%1 代码区仍有中文 QStringLiteral（用户可见文案应走 Tr::tr）→ 命中：%2")
                                           .arg(fi.fileName(), m.captured(0).left(120))));
        }
    }
}

void TestLayering::f9InfraAuditGuard()
{
    auto source = [this](const QString &rel) {
        QFile f(repoRoot() + rel);
        return f.open(QIODevice::ReadOnly | QIODevice::Text)
            ? QString::fromUtf8(f.readAll()).replace(QLatin1String("\r\n"), QLatin1String("\n"))
            : QString();
    };
    const QString supervisor = source(QStringLiteral("/src/infra/debugserver/debug_server_supervisor.cpp"));

    // F9-1：stop()/finishFailure() 必须共用同一份三段有界回收，失败路径不得退化
    {
        QVERIFY2(!supervisor.isEmpty(), "F9-1：读不到 debug_server_supervisor.cpp");
        QVERIFY2(supervisor.count(QStringLiteral("void reapDebugServerProcess(QProcess *proc)")) == 1,
                 "F9-1：共用回收函数必须有且仅有一份");
        QVERIFY2(supervisor.count(QStringLiteral("reapDebugServerProcess(proc);")) >= 2,
                 "F9-1：stop 与 finishFailure 两条路径都必须调用共用回收");
        const int start = supervisor.indexOf(QStringLiteral("void reapDebugServerProcess"));
        const int end = supervisor.indexOf(QStringLiteral("\n}"), start);
        QVERIFY2(start > 0 && end > start, "F9-1：找不到共用回收函数体");
        const QString body = supervisor.mid(start, end - start);
        QVERIFY2(body.contains(QStringLiteral("killProcessTreeBounded")),
                 "F9-1：回收第一步必须 taskkill /T 整棵树");
        QVERIFY2(body.contains(QStringLiteral("proc->terminate()"))
                 && body.contains(QStringLiteral("proc->kill()"))
                 && body.contains(QStringLiteral("waitForFinished(300)")),
                 "F9-1：三段窗口 taskkill→terminate→kill 缺一不可");
    }

    // F9-3：WBA 家族必须有独立 flash driver（否则 --erase chip 降级为区域擦除）
    {
        QVERIFY2(supervisor.contains(QStringLiteral("series == QLatin1String(\"WBA\")")),
                 "F9-3：openocdFlashDriver 必须显式识别 WBA 系列");
        QVERIFY2(supervisor.contains(QStringLiteral("stm32wbax")),
                 "F9-3：WBA 的 mass_erase 驱动名须与自带 stm32wbax.cfg 一致");
    }

    // F9-2：aria2 两条路径都必须先挂槽再 start（FailedToStart 在 start() 内同步发）
    {
        const QString aria2 = source(QStringLiteral("/src/infra/net/aria2_downloader.cpp"));
        QVERIFY2(!aria2.isEmpty(), "F9-2：读不到 aria2_downloader.cpp");
        const int rpcConnect = aria2.indexOf(QStringLiteral("connect(m_proc, &QProcess::errorOccurred"));
        const int rpcStart = aria2.indexOf(QStringLiteral("m_proc->start(exe, args);"), rpcConnect);
        QVERIFY2(rpcConnect > 0 && rpcStart > rpcConnect,
                 "F9-2：RPC 路径 errorOccurred 槽必须在 start 之前连接");
        const int cliConnect = aria2.indexOf(QStringLiteral("connect(m_proc, &QProcess::readyReadStandardOutput"));
        const int cliStart = aria2.indexOf(QStringLiteral("m_proc->start(exe, args);"), cliConnect);
        QVERIFY2(cliConnect > 0 && cliStart > cliConnect,
                 "F9-2：CLI 路径输出槽必须在 start 之前连接");
    }

    // F9-4：可选出参不得裸解引用（锚语句而非注释）
    {
        QVERIFY2(!supervisor.contains(QStringLiteral("return fail(*error);")),
                 "F9-4：buildOpenocdFlashArguments 不得裸解引用 error 出参");
        const QString selector = source(QStringLiteral("/src/infra/probe/probe_selector.cpp"));
        // 锚失败分支的具体文案：正常成功分支的 *reason 都有 if (reason) 保护，不能一刀切。
        QVERIFY2(selector.contains(QStringLiteral("why = Tr::tr(\"探针扫描失败")),
                 "F9-4：selectProbe 失败原因必须先算局部串");
        QVERIFY2(!selector.contains(QStringLiteral("reason = Tr::tr(\"探针扫描失败")),
                 "F9-4：selectProbe 失败分支不得裸解引用 reason 出参");
    }

    // F9-5：两处 runCapture 的启动超时分支都要 kill + 收尸（waitFinishedInterruptible 已有一处）
    {
        const QString toolchain = source(QStringLiteral("/src/infra/toolchain_probe.cpp"));
        const QString detector = source(QStringLiteral("/src/infra/probe/probe_detector.cpp"));
        QVERIFY2(toolchain.count(QStringLiteral("p.kill();")) >= 2,
                 "F9-5：toolchain_probe.runCapture 启动超时也要 kill 收尸");
        QVERIFY2(detector.count(QStringLiteral("p.kill();")) >= 2,
                 "F9-5：probe_detector.runCapture 启动超时也要 kill 收尸");
    }
}

void TestLayering::f10SvdDedupGuard()
{
    QFile f(repoRoot() + QStringLiteral("/src/domain/svd_interrupts.cpp"));
    QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), "F10-1：读不到 svd_interrupts.cpp");
    const QString svd = QString::fromUtf8(f.readAll()).replace(QLatin1String("\r\n"), QLatin1String("\n"));

    QVERIFY2(svd.count(QStringLiteral("auto appendIfUnique = [&out]")) == 1,
             "F10-1：同号去重必须有且仅有一份共用实现");
    QVERIFY2(svd.count(QStringLiteral("appendIfUnique(pendingName, pendingNumber);")) == 2,
             "F10-1：正常闭合与截断补收两条路径都必须走共用去重");
    QVERIFY2(!svd.contains(QStringLiteral("out.push_back({pendingName, pendingNumber});")),
             "F10-1：任何收条目分支不得绕过共用去重直接 push_back");
}

void TestLayering::f11UsecasesAuditGuard()
{
    auto source = [this](const QString &rel) {
        QFile f(repoRoot() + rel);
        return f.open(QIODevice::ReadOnly | QIODevice::Text)
            ? QString::fromUtf8(f.readAll()).replace(QLatin1String("\r\n"), QLatin1String("\n"))
            : QString();
    };

    // F11-1：块起点必须行首匹配且排除注释行（两处探测同口径）
    {
        const QString scan = source(QStringLiteral("/src/app/use_cases/cmake_block_scan.h"));
        QVERIFY2(scan.count(QStringLiteral("trimmed.startsWith(QLatin1Char('#'))")) == 2,
                 "F11-1：blockLines 与 hasSingleLineBlock 都必须排除注释行");
        QVERIFY2(scan.contains(QStringLiteral("!trimmed.startsWith(marker)")),
                 "F11-1：marker 必须行首匹配，不能用 contains 误命中相似命令/注释");
    }

    // F11-2：layout 段同步独立于 target 集变化分支，且内容未变则不写
    {
        const QString adjust = source(QStringLiteral("/src/app/use_cases/adjust_partitions.cpp"));
        QVERIFY2(adjust.contains(QStringLiteral("bool jsonChanged = false")),
                 "F11-2：JSON 写入必须按实际变化决定，不能无条件 touch");
        QVERIFY2(adjust.contains(QStringLiteral("const QJsonObject freshLayout = layoutSectionToJson(layout, true)")),
                 "F11-2：只改几何时也要按新布局刷新 layout 段");
        QVERIFY2(adjust.contains(QStringLiteral("jsonRoot.value(QStringLiteral(\"layout\")) != QJsonValue(freshLayout)")),
                 "F11-2：layout 段内容比较后才能决定是否写入");
        QVERIFY2(adjust.contains(QStringLiteral("headerName.isEmpty()")),
                 "F11-4：F1 生成 Flash 驱动前必须校验器件头非空");
    }

    // F11-3：数值溢出显式拒收 + OTA 几何校验
    {
        const QString ota = source(QStringLiteral("/src/app/use_cases/ota_slots.cpp"));
        QVERIFY2(ota.contains(QStringLiteral("m.captured(3).toUInt(&startOk, 16)"))
                 && ota.contains(QStringLiteral("m.captured(4).toUInt(&sizeOk, 16)")),
                 "F11-3：分区地址/容量必须检查 toUInt 溢出标志");
        QVERIFY2(ota.contains(QStringLiteral("param->size < 2u * slotSize")),
                 "F11-3：参数区容量必须容得下双槽记录");
        QVERIFY2(ota.contains(QStringLiteral("app->start == 0 || app->size == 0")),
                 "F11-3：App 分区几何非法必须拒绝");
    }
}

void TestLayering::f12CliAuditGuard()
{
    auto source = [this](const QString &rel) {
        QFile f(repoRoot() + rel);
        return f.open(QIODevice::ReadOnly | QIODevice::Text)
            ? QString::fromUtf8(f.readAll()).replace(QLatin1String("\r\n"), QLatin1String("\n"))
            : QString();
    };

    // F12-1：gen_probe 四个数值参数的 parseSize ok 出参必须消费（报错退出，不许静默变 0）
    {
        const QString gen = source(QStringLiteral("/src/tools/gen_probe/main.cpp"));
        QVERIFY2(gen.contains(QStringLiteral("[ERR] --ram-size"))
                     && gen.contains(QStringLiteral("[ERR] --stack"))
                     && gen.contains(QStringLiteral("[ERR] --heap"))
                     && gen.contains(QStringLiteral("[ERR] --hse")),
                 "F12-1：--ram-size/--stack/--heap/--hse 解析失败必须报错退出");
    }

    // F12-4：debug_probe 数值参数统一走 next(true) + toInt(&ok)，末尾缺取值统一报错
    {
        const QString args = source(QStringLiteral("/src/tools/debug_probe/debug_probe_args.cpp"));
        QVERIFY2(args.contains(QStringLiteral("const auto next = [&](bool numOnly)")),
                 "F12-4：取值获取必须带 numOnly——数值旗标拒绝把下一个旗标吞成取值");
        QVERIFY2(args.contains(QStringLiteral("args.at(i + 1).startsWith(QLatin1String(\"--\"))")),
                 "F12-4：数值旗标的取值若是另一个旗标必须按缺值处理");
        QVERIFY2(args.contains(QStringLiteral(".toInt(&ok)"))
                     && args.contains(QStringLiteral("applyNumericFlag(a, v, o)")),
                 "F12-4：数值旗标解析必须检查 ok 且经 applyNumericFlag 赋值");
        QVERIFY2(args.contains(QStringLiteral("missingValueFlag.isEmpty()")),
                 "F12-4：循环结束后必须检查缺取值旗标");
    }

    // F12-2/F12-3：缺取值的人话诊断
    {
        const QString packs = source(QStringLiteral("/src/tools/packs_probe/main.cpp"));
        QVERIFY2(packs.contains(QStringLiteral("缺少取值")),
                 "F12-2：--find/--devices 缺取值必须报错，不许落进 roots");
        const QString tc = source(QStringLiteral("/src/tools/toolchain_probe/main.cpp"));
        QVERIFY2(tc.contains(QStringLiteral("-profile 缺少取值")),
                 "F12-3：-profile 缺值要报\"缺路径\"，不许被当 gccRoot 误读");
    }
}

void TestLayering::f13IdeAuditGuard()
{
    auto source = [this](const QString &rel) {
        QFile f(repoRoot() + rel);
        return f.open(QIODevice::ReadOnly | QIODevice::Text)
            ? QString::fromUtf8(f.readAll()).replace(QLatin1String("\r\n"), QLatin1String("\n"))
            : QString();
    };

    // F13-1：app 层 updateDebug 必须支持 dirtyKeys 字段级合并
    {
        const QString app = source(QStringLiteral("/src/app/mcu_project_file.cpp"));
        QVERIFY2(app.contains(QStringLiteral("const QSet<QString> &dirtyKeys")),
                 "F13-1：updateDebug 必须接受 dirtyKeys 出参");
        QVERIFY2(app.contains(QStringLiteral("dirtyKeys.isEmpty()")),
                 "F13-1：dirtyKeys 非空必须走盘上为底的合并分支，不许整段覆盖");
        QVERIFY2(app.contains(QStringLiteral("merged.insert(key, fresh.value(key))")),
                 "F13-1：合并分支必须逐键覆盖，键名不得偏离 debugSectionToJson");
    }

    // F13-1：ide 层 RC 必须追踪 dirty 键 + 广播兄弟同步；析构路径不广播
    {
        const QString rc = source(QStringLiteral("/src/ide/mcurunconfiguration.cpp"));
        QVERIFY2(rc.contains(QStringLiteral("m_debugDirty.insert(QStringLiteral(\"backend\"))")),
                 "F13-1：syncDebugFromAspects 必须累积 dirty 键（backend 首键）");
        QVERIFY2(rc.contains(QStringLiteral("&error, m_debugDirty")),
                 "F13-1：writeDebugBack 必须把 dirty 键传给 updateDebug");
        QVERIFY2(rc.contains(QStringLiteral("absorbSiblingWrite")),
                 "F13-1：写回成功后必须广播兄弟 RC 同步");
        QVERIFY2(rc.contains(QStringLiteral("flushPendingWrite(false)")),
                 "F13-1：析构路径不得广播（兄弟可能正在析构）");
        QVERIFY2(rc.contains(QStringLiteral("m_debugDirty.clear()")),
                 "F13-1：写回成功/refresh 后必须清 dirty，防陈旧键重放");
    }

    // F13-2：factory 的 SVD 段与软启动/bp_watch 同口径判空 project()
    {
        // B1-3（v2.149）：三处消费已拆到 mcurundebugrecipe.cpp，两文件拼接检查
        QString f = source(QStringLiteral("/src/ide/mcurunconfigurationfactory.cpp"));
        f += source(QStringLiteral("/src/ide/mcurundebugrecipe.cpp"));
        QVERIFY2(f.count(QStringLiteral("rc->target() && rc->target()->project()")) >= 3,
                 "F13-2：target()->project() 的三处消费（软启动/bp_watch/SVD）都必须判空");
        QVERIFY2(!f.contains(QStringLiteral("rc->target()->project()->projectDirectory().toFSPathString();")),
                 "F13-2：不得残留裸解引用链");
        QVERIFY2(f.contains(QStringLiteral("拿不到工程目录")),
                 "F13-2：SVD 段拿不到目录必须只提示跳过，不挡调试主线");
    }
}

void TestLayering::setupVersionSingleSource()
{
    // v2.197：安装器 setup.exe 的 VERSIONINFO 曾有 P1 缺陷——数值字段随升版更新，
    // 字符串块 FileVersion/ProductVersion 却漏改（v2.196 修过一次，v2.197 又漂移）。
    // 根治：版本四处全部从 manifest 单一真源派生，静态 rc 不得复活。
    const QString repo = mcupackRepoRoot();
    auto source = [&repo](const QString &rel) {
        QFile f(repo + rel);
        return f.open(QIODevice::ReadOnly | QIODevice::Text)
                   ? QString::fromUtf8(f.readAll())
                   : QString();
    };
    const QString manifest = source(QStringLiteral("/src/McuPack.json"));
    QVERIFY2(manifest.contains(QStringLiteral("\"Version\"")), "manifest 必须有 Version 字段");

    const QString rcIn = source(QStringLiteral("/src/tools/mcupack_setup/mcupack_setup.rc.in"));
    QVERIFY2(!rcIn.isEmpty(), "必须存在 mcupack_setup.rc.in 模板");
    // 四个版本字段全部是 CMake 占位符，不得有硬编码版本号（防字符串块再次漏改）
    QVERIFY2(rcIn.contains(QStringLiteral("#define VER_FILEVERSION             @MCUPACK_RC_VERSION_COMMA@")),
             "数值字段必须由 CMake 占位符生成");
    QVERIFY2(rcIn.count(QStringLiteral("@MCUPACK_VERSION_DOT@")) == 2,
             "FileVersion 与 ProductVersion 字符串块都必须用同一占位符（防单点漏改）");
    QRegularExpression hardVersion(QStringLiteral("\"[0-9]+\\.[0-9]+\\.[0-9]+\""));
    QVERIFY2(!hardVersion.match(rcIn).hasMatch(),
             "rc.in 里不得残留硬编码版本字符串（必须从 manifest 派生）");

    const QString cmake = source(QStringLiteral("/src/CMakeLists.txt"));
    QVERIFY2(cmake.contains(QStringLiteral("configure_file(")), "CMake 必须用 configure_file 生成 rc");
    QVERIFY2(cmake.contains(QStringLiteral("mcupack_setup.rc.in")), "CMake 必须以 .rc.in 为模板");
    QVERIFY2(cmake.contains(QStringLiteral("string(REPLACE \".\" \",\" MCUPACK_RC_VERSION_COMMA")),
             "CMake 必须从 manifest 版本派生数值字段（逗号分隔）");
    // 静态 rc 已删除，若复活会造成双源漂移
    QVERIFY2(!QFile::exists(repo + QStringLiteral("/src/tools/mcupack_setup/mcupack_setup.rc")),
             "静态 mcupack_setup.rc 不得复活（版本真源只能有 manifest 一处）");
}

QTEST_GUILESS_MAIN(TestLayering)
#include "test_layering.moc"
