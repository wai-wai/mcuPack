// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.124（M4-1 再生成地基）：把磁盘上的工程元数据（mcupack/mcu_project.json）
// 回填成 GenerationRequest，供"再生成"复用同一份事实来源。
//
// 分层：纯 app 层，只依赖 McuProject（读端）与 GenerationRequest（生成输入），
// 不碰 IO、不碰 QWidget、不认识具体器件 —— 可离线断言。
//
// 诚实边界：JSON 只落了"工程参数"，没落"本机环境"（工具链报告、cmsis/cube 路径、
// ninja 路径、outputDir）。这些字段回填函数不猜，交给调用方用 EnvironmentOverrides
// 显式给；probeKind 是 Run 页写回的调试选型、不属于生成输入，也不回填。
// 于是 round-trip 的口径是：同一 env 下，生成 → 解析 → 再生成，产物逐字节一致
// （mcu_project.json 自身除 generatedAt 时间戳外一致）。

#pragma once

#include "mcu_project_file.h"
#include "project_generator.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::App {

// 本机环境字段：JSON 里没有，必须由调用方提供（通常与首次生成的环境相同）。
struct RegenerationEnvironment
{
    QString toolchainFile;   // cmake/arm-none-eabi.cmake 路径
    QString cmsisIncludeDir; // CMSIS 头目录
    QString cubeDir;         // Cube 资产根（LL/HAL 用，空 = 缺失）
    QString freertosDir;     // FreeRTOS 受控资产根（启用时必填，空 = 缺失）
    QString lvglDir;         // LVGL 受控资产根（启用时必填，空 = 缺失）
    QString ninjaPath;       // 空 = 让 CMake 从 PATH 找
    Infra::ToolchainReport toolchainReport;
    bool toolchainProbed = false;
};

struct BackfillOutcome
{
    bool ok = false;
    QString error;               // 人话：McuProject 无效或模板 id 不认识
    GenerationRequest request;   // ok 时可用
    QStringList warnings;        // 无法从 JSON 还原、已用 env/默认补的字段说明
};

// 把磁盘工程元数据回填成生成请求。project 必须是 McuProject::read() 的有效结果；
// env 补本机环境字段。函数名对应评审规划 §7 的 ProjectDocument.applyTo(request)。
BackfillOutcome backfillRequestFromProject(const McuProject &project,
                                           const RegenerationEnvironment &env);

// ---- v2.124（M4-1）USER CODE 保护区合并 ----
// v2.137（F6-2）：旧有新区无的区，除名字外还要带出原始用户行，供 plan 层抢救备份。
struct DroppedRegion
{
    QString name;
    QStringList lines;   // 旧文本该区内部行（不含 BEGIN/END 标记行）
};

// 生成文件里成对出现 `USER CODE BEGIN <name>` / `USER CODE END <name>` 注释行。
// 再生成时用本函数把"旧文本里保护区之间的用户行"搬回"新文本"的对应保护区，
// 保护区之外一律采用新文本（生成器权威）。纯字符串处理，不认识语言/编译器。
struct MergePreservedOutcome
{
    bool ok = false;
    QString text;                 // 合并后的文本
    QStringList restored;         // 成功回填的保护区 name
    QStringList missingInNew;     // v2.135 校正注释：新文本有、旧文本无的区（新模板新增，
                                  // 没有旧用户代码可回填，保留新默认内部即可，非缺陷）
    QStringList droppedFromNew;   // v2.135（F5-3）：旧文本有、新文本无的区（模板升级删了
                                  // 保护区）——这些用户行无处回填，必须告警让人检查
    QVector<DroppedRegion> droppedRegions;  // v2.137（F6-2）：同上但附原始行，供备份抢救
    QString error;                // 畸形标记（BEGIN/END 不配对、顺序颠倒）时给人话
};

// commentPrefix 是该文件的注释前缀（CMake "# " / C " * " 等），只用于生成新标记，
// 识别时忽略行首空白与注释符号，靠 USER CODE BEGIN/END 关键字定位。
MergePreservedOutcome mergePreservedRegions(const QString &newText, const QString &oldText);

// 供模板拼接使用的标记行（带注释前缀），保证生成端与合并端标记字面量同源。
QString userCodeBeginLine(const QString &commentPrefix, const QString &name);
QString userCodeEndLine(const QString &commentPrefix, const QString &name);

} // namespace McuPack::App
