// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.107 M2：从 project_renderer.cpp 拆出的构建系统渲染（纯函数）。
// CMakeLists（单/多 target）、RWX 静音、presets、README 与注入防护（A10/D3 白名单）。
// 其余渲染见 project_renderer.cpp / _mains.cpp / _partitions.cpp。


#include "project_renderer.h"

#include "partitions.h"
#include "project_document.h"   // v2.124：USER CODE BEGIN/END 标记字面量同源

#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>

#include <algorithm>

namespace McuPack::App::ProjectRenderer {

const QString kCrLf = QStringLiteral("\r\n");

QString toSlash(QString p)
{
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return p;
}

// A10：用户宏进 target_compile_definitions 前的安全检查。宏名必须是 C 标识符，
// 宏值只允许常见字面量字符；引号 / 括号 / 分号 / $ / 反斜杠 / 空白 / 换行一律拒绝，
// 因为它们能闭合 CMake 参数或注入命令。空值（NAME=）合法。
bool isSafeCMakeDefine(const QString &raw)
{
    if (raw.isEmpty() || raw.size() > 128)
        return false;
    const qsizetype eq = raw.indexOf(QLatin1Char('='));
    const QString name = eq < 0 ? raw : raw.left(eq);
    const QString value = eq < 0 ? QString() : raw.mid(eq + 1);
    if (name.isEmpty())
        return false;
    // D15：必须 ASCII 白名单——QChar::isLetterOrNumber 是 Unicode 感知的，
    // CJK 全角字符也算 letter，中文宏名/宏值能过这里，错误推迟到用户构建期
    // （CMake/编译器才报）。C 宏语义就是 ASCII，这里就拦死。
    auto asciiIdent = [](QChar c) {
        const ushort u = c.unicode();
        return (u >= QLatin1Char('0').unicode() && u <= QLatin1Char('9').unicode())
               || (u >= QLatin1Char('a').unicode() && u <= QLatin1Char('z').unicode())
               || (u >= QLatin1Char('A').unicode() && u <= QLatin1Char('Z').unicode())
               || u == QLatin1Char('_').unicode();
    };
    const ushort first = name.at(0).unicode();
    const bool firstOk = (first >= QLatin1Char('a').unicode()
                          && first <= QLatin1Char('z').unicode())
                         || (first >= QLatin1Char('A').unicode()
                             && first <= QLatin1Char('Z').unicode())
                         || first == QLatin1Char('_').unicode();
    if (!firstOk)
        return false;
    for (const QChar c : name)
        if (!asciiIdent(c))
            return false;
    for (const QChar c : value) {
        if (asciiIdent(c))
            continue;
        switch (c.unicode()) {
        case '.': case '+': case '-': case '/': case ':':
            break;
        default:
            return false;
        }
    }
    return true;
}

bool isSafeVendorFileName(const QString &raw)
{
    // 文件名（basename）会被拼进 CMakeLists 源清单与生成物落盘路径。恶意 pack
    // 可用含引号 / 括号 / $ / 分号 / 换行 / 路径分隔符的名字断句注入 CMake，
    // 或用 ../ 穿越目录。这里统一按 ASCII 文件名白名单拦死，与 D15 同口径。
    if (raw.isEmpty() || raw.size() > 255)
        return false;
    if (raw == QLatin1String(".") || raw == QLatin1String(".."))
        return false;
    auto asciiChar = [](QChar c) {
        const ushort u = c.unicode();
        return (u >= QLatin1Char('0').unicode() && u <= QLatin1Char('9').unicode())
               || (u >= QLatin1Char('a').unicode() && u <= QLatin1Char('z').unicode())
               || (u >= QLatin1Char('A').unicode() && u <= QLatin1Char('Z').unicode())
               || u == QLatin1Char('_').unicode() || u == QLatin1Char('.').unicode()
               || u == QLatin1Char('+').unicode() || u == QLatin1Char('-').unicode();
    };
    for (const QChar c : raw)
        if (!asciiChar(c))
            return false;
    return true;
}

bool isSafeCMakeDir(const QString &raw)
{
    if (raw.isEmpty() || raw.size() > 1024)
        return false;
    for (const QChar c : raw) {
        if (c.isLetterOrNumber() || c.isMark() || c.unicode() > 127)
            continue;  // 中文 / 全角路径合法
        switch (c.unicode()) {
        case '_': case '.': case '/': case '\\': case ':':
        case '-': case '+': case ' ': case '@': case '~': case ',':
            break;
        case '"': case '$': case ';': case '\'': case '\n': case '\r': case '\t':
            return false;  // 能断句 / 展开 / 注入的元字符
        default:
            break;
        }
    }
    return true;
}

QString cmakeQuotedString(const QString &raw, bool escapeDollar)
{
    QString s = raw;
    s.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    s.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    if (escapeDollar)
        s.replace(QLatin1Char('$'), QStringLiteral("\\$"));  // 工程内变量前缀要保留展开
    s.replace(QLatin1Char(';'), QStringLiteral("\\;"));
    return QStringLiteral("\"%1\"").arg(s);
}

// 审核问题 10：写进 CMakePresets.json 的字符串值做 JSON 转义（项目名来自用户输入）。
QString jsonEscape(const QString &raw)
{
    QString out;
    out.reserve(raw.size() + 2);
    for (const QChar ch : raw) {
        const ushort u = ch.unicode();
        if (ch == QLatin1Char('\\'))
            out += QStringLiteral("\\\\");
        else if (ch == QLatin1Char('"'))
            out += QStringLiteral("\\\"");
        else if (u == '\b')
            out += QStringLiteral("\\b");
        else if (u == '\f')
            out += QStringLiteral("\\f");
        else if (u == '\n')
            out += QStringLiteral("\\n");
        else if (u == '\r')
            out += QStringLiteral("\\r");
        else if (u == '\t')
            out += QStringLiteral("\\t");
        else if (u < 0x20)
            out += QStringLiteral("\\u%1").arg(u, 4, 16, QLatin1Char('0'));
        else
            out.append(ch);
    }
    return out;
}

// M51（v2.165）：include 目录行（相对拼工程根、绝对原样、cmakeQuotedString 转义），
// PRIVATE 与 SYSTEM 两个块共用同一份逻辑，防两处漂移。
void appendIncludeDirLines(QStringList &out, const QStringList &dirs, const QString &indent)
{
    const QString prefix = QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/");
    for (const QString &dir : dirs) {
        if (!isSafeCMakeDir(dir))
            continue;  // A10：注入值丢弃（生成器侧已记 warning）
        const bool absolute = dir.startsWith(QLatin1Char('/'))
                              || (dir.size() > 1 && dir.at(1) == QLatin1Char(':'));
        out << QStringLiteral("%1%2").arg(
            indent,
            absolute ? cmakeQuotedString(dir)
                     : cmakeQuotedString(prefix + dir, false));
    }
}

QString cmakeListsSource(const QString &projectName, const QStringList &defines,
                         const QStringList &extraSources, const QStringList &extraIncludeDirs,
                         const QString &slotName, bool cpp, const QString &gccDir,
                         const QStringList &vendorIncludeDirs, Domain::CompilerDialect dialect)
{
    const bool ac6 = dialect == Domain::CompilerDialect::ArmClang
                     || dialect == Domain::CompilerDialect::Clang;
    QStringList out;
    out << QStringLiteral("# 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral("cmake_minimum_required(VERSION 3.20)");
    // L4 实测：QtC kit 默认构建配置不带 CMAKE_TOOLCHAIN_FILE / MCU_GCC_DIR
    // （都是工程内/生成时路径，kit 不可知），而工具链文件必须在 project() 编译器
    // 探测之前生效——否则平台被误判 Windows-GNU，链接规则给 arm-none-eabi-ld
    // 传 PE 专用选项（--major-image-version）导致 CMAKE_C_COMPILER_WORKS 试编译
    // 失败。所以在 project() 之前兜底到生成时写入的工具链路径。
    out << QStringLiteral("if (NOT CMAKE_TOOLCHAIN_FILE)");
    out << QStringLiteral("    if (EXISTS \"${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi.cmake\")");
    out << QStringLiteral("        set(CMAKE_TOOLCHAIN_FILE \"${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi.cmake\"");
    out << QStringLiteral("            CACHE FILEPATH \"McuPack 交叉工具链（工程内自带）\" FORCE)");
    if (!gccDir.isEmpty()) {
        out << QStringLiteral("        if (NOT MCU_GCC_DIR)");
        out << QStringLiteral("            set(MCU_GCC_DIR %1")
                    .arg(cmakeQuotedString(toSlash(gccDir)));
        out << QStringLiteral("                CACHE PATH \"arm-none-eabi 工具链根目录（生成时默认）\" FORCE)");
        out << QStringLiteral("        endif ()");
    }
    out << QStringLiteral("    else ()");
    out << QStringLiteral("        message(FATAL_ERROR \"找不到 cmake/arm-none-eabi.cmake；请用 cmake --preset debug 构建\")");
    out << QStringLiteral("    endif ()");
    out << QStringLiteral("endif ()");
    // M49：C++ 变体开 CXX 语言——startup/syscalls 等生成物仍是 .c（C 编），用户区
    // .cpp 由 g++ 编，链接期 __libc_init_array 跑静态构造（工具链文件已带 C++ 开关）。
    out << QStringLiteral("project(%1 LANGUAGES %2 ASM)")
               .arg(projectName, cpp ? QStringLiteral("C CXX") : QStringLiteral("C"));
    out << QString();
    for (const QString &line : linkerFlagsSelfHealLines())
        out << line;
    out << QString();
    // 用户代码区：右键往 src/user/ 加 .c/.cpp 即自动进编译，不需要手改本文件。
    // CONFIGURE_DEPENDS 让 Ninja 在重跑时重新 glob（新增/删除文件都会被看见）。
    // 生成物（startup/system_clock/syscalls）与 vendor 库仍走显式列表——它们归
    // 生成器管，不归用户管。
    out << QStringLiteral("file(GLOB MCU_USER_SOURCES CONFIGURE_DEPENDS");
    out << QStringLiteral("    ${CMAKE_CURRENT_SOURCE_DIR}/src/user/*.c)");
    if (cpp) {
        out << QStringLiteral("file(GLOB MCU_USER_CPP_SOURCES CONFIGURE_DEPENDS");
        out << QStringLiteral("    ${CMAKE_CURRENT_SOURCE_DIR}/src/user/*.cpp)");
    }
    out << QStringLiteral("add_executable(${PROJECT_NAME}");
    out << QStringLiteral("    src/user/%1").arg(cpp ? QStringLiteral("main.cpp")
                                                     : QStringLiteral("main.c"));
    out << QStringLiteral("    src/startup.c");
    out << QStringLiteral("    src/system_clock.c");
    out << QStringLiteral("    src/syscalls.c");
    for (const QString &src : extraSources)
        out << QStringLiteral("    %1").arg(src);
    out << QStringLiteral("    ${MCU_USER_SOURCES}");
    if (cpp)
        out << QStringLiteral("    ${MCU_USER_CPP_SOURCES}");
    out << QStringLiteral(")");
    out << QString();
    // 产物后缀钉成 .elf（ARM 生态惯例，objcopy / gdb / Qt Creator 的
    // BuildTargetInfo 都按它走）。注意：工具链文件里写 CMAKE_EXECUTABLE_SUFFIX
    // 会被 CMake 在 project() 之后清掉（实测），只有 target 属性才作数 ——
    // 这条是 v2.27 审计抓出来的死代码，改成属性后才有真后缀。
    out << QStringLiteral("set_target_properties(${PROJECT_NAME} PROPERTIES SUFFIX \".elf\")");
    out << QString();
    out << QStringLiteral("target_include_directories(${PROJECT_NAME} PRIVATE");
    out << QStringLiteral("    ${CMAKE_CURRENT_SOURCE_DIR}/include");
    // M64-②：相对路径拼工程根；绝对路径（盘符或 / 开头）原样透传。
    appendIncludeDirLines(out, extraIncludeDirs, QStringLiteral("    "));
    out << QStringLiteral(")");
    // M51（v2.165）：第三方头进 SYSTEM（-isystem）——厂商头内部的推演警告
    // 不再淹没用户代码的警告。块紧跟 PRIVATE 之后，空则不出块。
    if (!vendorIncludeDirs.isEmpty()) {
        out << QStringLiteral("target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE");
        appendIncludeDirLines(out, vendorIncludeDirs, QStringLiteral("    "));
        out << QStringLiteral(")");
    }
    // 器件头靠宏分派（stm32f10x.h 的 STM32F10X_HD）：宏必须来自 pdsc 的 compile@define，
    // 漏了就会报 "Please select first the target STM32F10x device"（实测）
    // v2.61 ⑥：分区工程再带上启动镜像槽名（main.c 的 tick 打印用，#ifdef 兜底）
    // A10：槽名来自分区表（regionName 已归一为标识符），单独校验后走带引号宏；
    // 带引号宏本身含 \"，不能跟用户宏一起过白名单。
    QString slotDefine;
    if (!slotName.isEmpty() && isSafeCMakeDefine(slotName))
        slotDefine = QStringLiteral("MCUPACK_SLOT_NAME=\\\"%1\\\"").arg(slotName);
    if (!defines.isEmpty() || !slotDefine.isEmpty()) {
        out << QString();
        out << QStringLiteral("target_compile_definitions(${PROJECT_NAME} PRIVATE");
        for (const QString &d : defines) {
            if (!isSafeCMakeDefine(d))
                continue;  // A10：只接受安全宏 token
            out << QStringLiteral("    %1").arg(d);
        }
        if (!slotDefine.isEmpty())
            out << QStringLiteral("    %1").arg(slotDefine);
        out << QStringLiteral(")");
    }
    out << QString();
    out << QStringLiteral("# 产物：elf / hex / bin + size（M43 的后处理最小版）");
    const bool iar = dialect == Domain::CompilerDialect::Iar;
    if (iar) {
        out << iarPostBuildLines(QString(), QStringLiteral("${PROJECT_NAME}"),
                                 QStringLiteral("${PROJECT_NAME}"));
    } else if (ac6) {
        // AC6：armclang 无 objcopy，用 fromelf 产 hex/bin（--i32 / --bin）。
        out << QStringLiteral("add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD");
        out << QStringLiteral("    COMMAND ${MCU_FROMELF} --i32 $<TARGET_FILE:${PROJECT_NAME}>");
        out << QStringLiteral("            --output ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.hex");
        out << QStringLiteral("    COMMAND ${MCU_FROMELF} --bin $<TARGET_FILE:${PROJECT_NAME}>");
        out << QStringLiteral("            --output ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.bin");
        out << QStringLiteral("    COMMENT \"AC6 fromelf 生成 hex/bin\")");
    } else {
        out << QStringLiteral("add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD");
        out << QStringLiteral("    COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${PROJECT_NAME}>");
        out << QStringLiteral("            ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.hex");
        out << QStringLiteral("    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${PROJECT_NAME}>");
        out << QStringLiteral("            ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.bin");
        out << QStringLiteral("    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${PROJECT_NAME}>");
        out << QStringLiteral("    COMMENT \"生成 hex/bin 并打印 size\")");
    }
    // v2.124（M4-1）：用户 CMake 保护区——再生成时 mergePreservedRegions 会保留
    // 这两行之间的内容（如自定义 target / flag），区外内容由生成器权威覆盖。
    out << QString();
    out << userCodeBeginLine(QStringLiteral("#"), QStringLiteral("UserCMake"));
    out << userCodeEndLine(QStringLiteral("#"), QStringLiteral("UserCMake"));
    return out.join(kCrLf) + kCrLf;
}

// v2.70 L4：构建缓存自愈段 + 链接期静音段——两个 CMakeLists 模板共用，插在
// project() 之后。
// QtC 把 BC 初始 CMake 参数固化在 .qtcreator/CMakeLists.txt.user 里，升级删掉
// preset 的 MCU_LD_SCRIPT 后旧值仍会每次 configure 注回 CMakeCache（sticky），
// toolchain 再把 -T 旧脚本拼进全局链接参数，而旧 ld 已不存在 → ld 报
// "cannot open linker script file ... Invalid argument"。删 CMakeCache 只好
// 一次（重新 configure 又被注回，实测）。根治 = 每次 configure 都把指向
// 不存在文件的 -T 剔除并写回 cache。必须放 project() 之后：toolchain 在
// project() 里加载，MCU_LD_SCRIPT 注入发生在那时。
QStringList ProjectRenderer::rwxSilenceLines()
{
    // L4 实测（删分区验收）：binutils 2.39+ 对裸机固件的 LOAD segment RWX
    // 提示是噪音（startup/向量表段天然读+写+执行），每 target 三条刷屏。
    // GNU ld 2.39 起认识 --no-warn-rwx-segments，按 GCC 版本闸（插件自带
    // gcc-12.3 的 binutils ≥2.39；老 GCC 的 ld 不认识这选项会直接报错）。
    return {
        QStringLiteral("# ---- binutils 2.39+ 的 RWX 段提示对裸机固件是噪音，统一静默 ----"),
        QStringLiteral("if(CMAKE_C_COMPILER_ID STREQUAL \"GNU\" AND CMAKE_C_COMPILER_VERSION "
                       "VERSION_GREATER_EQUAL 12.2)"),
        QStringLiteral("    add_link_options(-Wl,--no-warn-rwx-segments)"),
        QStringLiteral("endif()"),
    };
}

QStringList ProjectRenderer::linkerFlagsSelfHealLines()
{
    QStringList out = {
        QStringLiteral("# ---- McuPack 构建缓存自愈：剔除指向已不存在文件的 -T 链接参数 ----"),
        QStringLiteral("set(_mcupack_flags \"${CMAKE_EXE_LINKER_FLAGS}\")"),
        QStringLiteral("string(REGEX MATCHALL \"-Wl,-T\\\"[^\\\"]+\\\"\" "
                       "_mcupack_ts \"${_mcupack_flags}\")"),
        QStringLiteral("foreach(_t IN LISTS _mcupack_ts)"),
        QStringLiteral("    string(REGEX REPLACE \"^-Wl,-T\\\"|\\\"$\" \"\" _p \"${_t}\")"),
        QStringLiteral("    if(NOT EXISTS \"${_p}\")"),
        QStringLiteral("        string(REPLACE \"${_t}\" \"\" _mcupack_flags "
                       "\"${_mcupack_flags}\")"),
        QStringLiteral("        message(STATUS \"McuPack: 剔除失效链接脚本参数 ${_p}\")"),
        QStringLiteral("    endif()"),
        QStringLiteral("endforeach()"),
        QStringLiteral("if(NOT _mcupack_flags STREQUAL \"${CMAKE_EXE_LINKER_FLAGS}\")"),
        QStringLiteral("    set(CMAKE_EXE_LINKER_FLAGS \"${_mcupack_flags}\" CACHE STRING "
                       "\"\" FORCE)"),
        QStringLiteral("endif()"),
        QStringLiteral("unset(_mcupack_flags)"),
        QStringLiteral("unset(_mcupack_ts)"),
    };
    out << rwxSilenceLines();
    return out;
}

QString ProjectRenderer::ensureRwxSilenceInCMake(const QString &cmakeText, bool *changed)
{
    if (changed)
        *changed = false;
    if (cmakeText.isEmpty()
        || cmakeText.contains(QStringLiteral("--no-warn-rwx-segments")))
        return {};

    // readTextFile 走 QIODevice::Text，盘上 CRLF 读进来已是 LF；出 CRLF 与
    // 生成器惯例一致（同 insertMissingSourcesIntoSingleCMake）。防御式剥掉
    // 行尾 '\r'（上游直接传盘上原文时 split 会留 '\r'，不剥 join 出 \r\r\n）
    QStringList lines;
    for (const QString &raw : cmakeText.split(QLatin1Char('\n')))
        lines << (raw.endsWith(QLatin1Char('\r')) ? raw.left(raw.size() - 1) : raw);
    int anchor = -1;
    bool afterSelfHeal = false;
    for (int i = 0; i < lines.size(); ++i) {
        if (lines.at(i).trimmed() == QLatin1String("unset(_mcupack_ts)")) {
            anchor = i;
            afterSelfHeal = true;
            break;
        }
    }
    if (anchor < 0) {
        for (int i = 0; i < lines.size(); ++i) {
            if (lines.at(i).startsWith(QLatin1String("project("))) {
                anchor = i;
                break;
            }
        }
    }
    if (anchor < 0)   // 非 McuPack 生成物，不动
        return {};

    QStringList out;
    for (int i = 0; i <= anchor; ++i)
        out << lines.at(i);
    if (!afterSelfHeal)
        out << QString();
    out << rwxSilenceLines();
    if (!afterSelfHeal)
        out << QString();
    for (int i = anchor + 1; i < lines.size(); ++i)
        out << lines.at(i);
    if (changed)
        *changed = true;
    return out.join(kCrLf);
}

// M70-④ / v2.66 泛化：多 target 顶层 CMakeLists——N boot + M app 个可执行目标。
// 结构与单 target 版同源：生成物显式列表、用户区 glob（CONFIGURE_DEPENDS）、
// 后缀钉 .elf（target 属性才作数，见单 target 版注释）、objcopy 后处理。
// 链接脚本不走 preset 的 MCU_LD_SCRIPT（那会把一份 ld 挂到全局链接参数），
// 每个 target 用 target_link_options 挂自己的 ld/<target>.ld。
QVector<MultiTargetSpec> multiTargetSpecs(const Domain::PartitionLayout &layout)
{
    // BOOT/App 分组，各自按起始地址排序（行序/地址序约定，与 UI 一致）
    QVector<QPair<quint32, const Domain::MemoryPartition *>> boots;
    QVector<QPair<quint32, const Domain::MemoryPartition *>> apps;
    for (const Domain::MemoryPartition &p : layout.partitions) {
        if (p.kind == Domain::PartitionKind::Boot)
            boots << qMakePair(p.start, &p);
        else if (p.kind == Domain::PartitionKind::App)
            apps << qMakePair(p.start, &p);
    }
    auto byStart = [](const auto &a, const auto &b) { return a.first < b.first; };
    std::stable_sort(boots.begin(), boots.end(), byStart);
    std::stable_sort(apps.begin(), apps.end(), byStart);

    QVector<MultiTargetSpec> specs;
    for (int i = 0; i < boots.size(); ++i) {
        MultiTargetSpec s;
        s.isBoot = true;
        s.partitionName = boots.at(i).second->name;
        s.slotName = Domain::PartitionLayoutValidator::regionName(s.partitionName);
        s.target = boots.size() == 1 ? QStringLiteral("boot")
                                     : QStringLiteral("boot_%1")
                                           .arg(QLatin1Char('a' + i));
        specs << s;
    }
    for (int i = 0; i < apps.size(); ++i) {
        MultiTargetSpec s;
        s.isBoot = false;
        s.partitionName = apps.at(i).second->name;
        s.slotName = Domain::PartitionLayoutValidator::regionName(s.partitionName);
        s.target = QStringLiteral("app_%1").arg(QLatin1Char('a' + i));
        specs << s;
    }
    return specs;
}

QString cmakeListsMultiTargetSource(const QString &projectName, const QStringList &defines,
                                    const QStringList &extraIncludeDirs,
                                    const QStringList &bootExtraSources,
                                    const QStringList &appExtraSources,
                                    const QVector<MultiTargetSpec> &targets, bool cpp,
                                    const QString &gccDir,
                                    const QStringList &vendorIncludeDirs,
                                    Domain::CompilerDialect dialect)
{
    const bool ac6 = dialect == Domain::CompilerDialect::ArmClang
                     || dialect == Domain::CompilerDialect::Clang;
    const bool iar = dialect == Domain::CompilerDialect::Iar;
    QStringList out;
    out << QStringLiteral("# 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral("# M70-④ 多 target：boot* = 引导（跳转样板 + 运行期表），");
    out << QStringLiteral("# app_* = 同一份应用源码各链一次（分别落在各自 App 槽基址）");
    out << QStringLiteral("cmake_minimum_required(VERSION 3.20)");
    // 与单 target 版同理：工具链 + MCU_GCC_DIR 兜底必须在 project() 之前
    // （kit 默认构建配置两者都不带，探测期平台误判 Windows-GNU 会挂）。
    out << QStringLiteral("if (NOT CMAKE_TOOLCHAIN_FILE)");
    out << QStringLiteral("    if (EXISTS \"${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi.cmake\")");
    out << QStringLiteral("        set(CMAKE_TOOLCHAIN_FILE \"${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi.cmake\"");
    out << QStringLiteral("            CACHE FILEPATH \"McuPack 交叉工具链（工程内自带）\" FORCE)");
    if (!gccDir.isEmpty()) {
        out << QStringLiteral("        if (NOT MCU_GCC_DIR)");
        out << QStringLiteral("            set(MCU_GCC_DIR %1")
                    .arg(cmakeQuotedString(toSlash(gccDir)));
        out << QStringLiteral("                CACHE PATH \"arm-none-eabi 工具链根目录（生成时默认）\" FORCE)");
        out << QStringLiteral("        endif ()");
    }
    out << QStringLiteral("    else ()");
    out << QStringLiteral("        message(FATAL_ERROR \"找不到 cmake/arm-none-eabi.cmake；请用 cmake --preset debug 构建\")");
    out << QStringLiteral("    endif ()");
    out << QStringLiteral("endif ()");
    out << QStringLiteral("project(%1 LANGUAGES %2 ASM)")
               .arg(projectName, cpp ? QStringLiteral("C CXX") : QStringLiteral("C"));
    out << QString();
    for (const QString &line : linkerFlagsSelfHealLines())
        out << line;
    out << QString();
    // 用户代码区：boot 只收 src/boot/*.c，app 收 src/app/*.c（a/b 两个目标共用同一份源码，
    // CMake 会各自编译成各自的 .o——改一处代码，两个槽的镜像同步更新）
    out << QStringLiteral("file(GLOB MCU_BOOT_SOURCES CONFIGURE_DEPENDS");
    out << QStringLiteral("    ${CMAKE_CURRENT_SOURCE_DIR}/src/boot/*.c)");
    out << QStringLiteral("file(GLOB MCU_APP_SOURCES CONFIGURE_DEPENDS");
    out << QStringLiteral("    ${CMAKE_CURRENT_SOURCE_DIR}/src/app/*.c)");
    if (cpp) {
        out << QStringLiteral("file(GLOB MCU_BOOT_CPP_SOURCES CONFIGURE_DEPENDS");
        out << QStringLiteral("    ${CMAKE_CURRENT_SOURCE_DIR}/src/boot/*.cpp)");
        out << QStringLiteral("file(GLOB MCU_APP_CPP_SOURCES CONFIGURE_DEPENDS");
        out << QStringLiteral("    ${CMAKE_CURRENT_SOURCE_DIR}/src/app/*.cpp)");
    }
    out << QString();
    out << QStringLiteral("set(MCU_SHARED_SOURCES");
    out << QStringLiteral("    src/startup.c");
    out << QStringLiteral("    src/system_clock.c");
    out << QStringLiteral("    src/syscalls.c");
    out << QStringLiteral(")");
    // 主应用 = 第一个 app 目标：输出名 = 工程名（A1：IDE 侧 Run/Debug 的
    // buildKey/产物定位按 <projectName>.elf 找，F5 零适配）；其余保持自己的名字
    QString mainAppTarget;
    for (const MultiTargetSpec &s : targets) {
        if (!s.isBoot) {
            mainAppTarget = s.target;
            break;
        }
    }
    QStringList targetNames;
    for (const MultiTargetSpec &s : targets)
        targetNames << s.target;
    for (const MultiTargetSpec &spec : targets) {
        const QString &t = spec.target;
        const bool isBoot = spec.isBoot;
        // v2.61 ⑥：每 target 一条槽名编译定义（各指各的分区名）——同一份
        // src/app/main.c 编进多个槽，tick 打印带槽名才分得清
        out << QStringLiteral("add_executable(%1").arg(t);
        if (isBoot) {
            out << QStringLiteral("    src/boot/main.%1").arg(cpp ? QStringLiteral("cpp")
                                                                  : QStringLiteral("c"));
            for (const QString &src : bootExtraSources)
                out << QStringLiteral("    %1").arg(src);
            out << QStringLiteral("    ${MCU_BOOT_SOURCES}");
            if (cpp)
                out << QStringLiteral("    ${MCU_BOOT_CPP_SOURCES}");
        } else {
            out << QStringLiteral("    src/app/main.%1").arg(cpp ? QStringLiteral("cpp")
                                                                 : QStringLiteral("c"));
            for (const QString &src : appExtraSources)
                out << QStringLiteral("    %1").arg(src);
            out << QStringLiteral("    ${MCU_APP_SOURCES}");
            if (cpp)
                out << QStringLiteral("    ${MCU_APP_CPP_SOURCES}");
        }
        out << QStringLiteral("    ${MCU_SHARED_SOURCES}");
        out << QStringLiteral(")");
        if (t == mainAppTarget)
            out << QStringLiteral("set_target_properties(%1 PROPERTIES SUFFIX \".elf\" OUTPUT_NAME \"%2\")")
                    .arg(t, projectName);
        else
            out << QStringLiteral("set_target_properties(%1 PROPERTIES SUFFIX \".elf\")").arg(t);
        if (ac6)
            out << QStringLiteral("target_link_options(%1 PRIVATE --scatter \"${CMAKE_CURRENT_SOURCE_DIR}/ld/%1.sct\")")
                    .arg(t);
        else if (iar)
            out << QStringLiteral("target_link_options(%1 PRIVATE --config \"${CMAKE_CURRENT_SOURCE_DIR}/ld/%1.icf\")")
                    .arg(t);
        else
            // A29：per-target map——默认 output.map 在多 target 并发链接时同名冲突（实测 Permission denied）
            out << QStringLiteral("target_link_options(%1 PRIVATE -T \"${CMAKE_CURRENT_SOURCE_DIR}/ld/%1.ld\" -Wl,-Map=%1.map)")
                    .arg(t);
        if (!spec.slotName.isEmpty() && isSafeCMakeDefine(spec.slotName)) {
            // CMake 的带引号宏惯用法（\\\" 进 CMake 字面量）：gcc 收到 -DNAME="值"，
            // 宏值带引号，main.c 里 "[" MCUPACK_SLOT_NAME "]" 才是合法字符串拼接
            out << QStringLiteral("target_compile_definitions(%1 PRIVATE MCUPACK_SLOT_NAME=\\\"%2\\\")")
                    .arg(t, spec.slotName);
        }
        out << QString();
    }
    out << QStringLiteral("set(MCU_TARGETS %1)").arg(targetNames.join(QLatin1Char(' ')));
    out << QStringLiteral("foreach(t ${MCU_TARGETS})");
    out << QStringLiteral("    target_include_directories(${t} PRIVATE");
    out << QStringLiteral("        ${CMAKE_CURRENT_SOURCE_DIR}/include");
    appendIncludeDirLines(out, extraIncludeDirs, QStringLiteral("        "));
    out << QStringLiteral("    )");
    // M51（v2.165）：多 target 同款 SYSTEM 块（-isystem 静音厂商头警告）
    if (!vendorIncludeDirs.isEmpty()) {
        out << QStringLiteral("    target_include_directories(${t} SYSTEM PRIVATE");
        appendIncludeDirLines(out, vendorIncludeDirs, QStringLiteral("        "));
        out << QStringLiteral("    )");
    }
    if (!defines.isEmpty()) {
        out << QStringLiteral("    target_compile_definitions(${t} PRIVATE");
        for (const QString &d : defines) {
            if (!isSafeCMakeDefine(d))
                continue;  // A10：只接受安全宏 token
            out << QStringLiteral("        %1").arg(d);
        }
        out << QStringLiteral("    )");
    }
    // 基名用 TARGET_FILE_BASE_NAME（跟随 OUTPUT_NAME）：app_a 输出名=工程名（A1），
    // hex/bin 与 elf 同名；boot/app_b 保持自己的名字
    if (iar) {
        out << iarPostBuildLines(QStringLiteral("    "), QStringLiteral("${t}"),
                                 QStringLiteral("$<TARGET_FILE_BASE_NAME:${t}>"));
    } else if (ac6) {
        out << QStringLiteral("    add_custom_command(TARGET ${t} POST_BUILD");
        out << QStringLiteral("        COMMAND ${MCU_FROMELF} --i32 $<TARGET_FILE:${t}>");
        out << QStringLiteral("                --output ${CMAKE_CURRENT_BINARY_DIR}/$<TARGET_FILE_BASE_NAME:${t}>.hex");
        out << QStringLiteral("        COMMAND ${MCU_FROMELF} --bin $<TARGET_FILE:${t}>");
        out << QStringLiteral("                --output ${CMAKE_CURRENT_BINARY_DIR}/$<TARGET_FILE_BASE_NAME:${t}>.bin");
        out << QStringLiteral("        COMMENT \"AC6 fromelf 生成 ${t} 的 hex/bin\")");
    } else {
        out << QStringLiteral("    add_custom_command(TARGET ${t} POST_BUILD");
        out << QStringLiteral("        COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${t}>");
        out << QStringLiteral("                ${CMAKE_CURRENT_BINARY_DIR}/$<TARGET_FILE_BASE_NAME:${t}>.hex");
        out << QStringLiteral("        COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${t}>");
        out << QStringLiteral("                ${CMAKE_CURRENT_BINARY_DIR}/$<TARGET_FILE_BASE_NAME:${t}>.bin");
        out << QStringLiteral("        COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${t}>");
        out << QStringLiteral("        COMMENT \"生成 ${t} 的 hex/bin 并打印 size\")");
    }
    out << QStringLiteral("endforeach()");
    // v2.124（M4-1）：与单 target 同款用户 CMake 保护区
    out << QString();
    out << userCodeBeginLine(QStringLiteral("#"), QStringLiteral("UserCMake"));
    out << userCodeEndLine(QStringLiteral("#"), QStringLiteral("UserCMake"));
    return out.join(kCrLf) + kCrLf;
}

QString presetsSource(const QString &projectName, const GenerationRequest &req,
                      const QString &cpu, const Domain::ProcessorProfile &proc,
                      bool useNano, bool useNosys, const QString &ldScriptName,
                      const Domain::PresetDialectFlags &dialect)
{
    // 审核问题 10：preset 是严格 JSON——用户输入（工程名、路径、cStd、优化档）先转义再拼。
    const QString gcc = jsonEscape(toSlash(req.gccDir));
    const QString name = jsonEscape(projectName);

    // M58 / D27：内核开关来自档案的 ProcessorProfile（-mcpu/-mfpu/-mfloat-abi/-mthumb），
    // newlib 开关来自 ToolchainProbe 的探测结果 —— 换内核/换工具链只改数据，不改这里。
    // M64-③ 警告等级 / M64-⑥ 附加链接参数（空格连接成一个串，进工具链文件展开）。
    const QString warnLine = QStringLiteral("        \"MCU_WARN_LEVEL\": \"%1\",")
                                 .arg(jsonEscape(req.warnLevel.isEmpty() ? QStringLiteral("all")
                                                                         : req.warnLevel));
    const QString extraLinkLine = req.extraLinkFlags.isEmpty()
        ? QString()
        : QStringLiteral("        \"MCU_EXTRA_LINK_FLAGS\": \"%1\",")
              .arg(jsonEscape(req.extraLinkFlags.join(QLatin1Char(' '))));
    // Ninja 路径只在用户显式给了才写死进 preset；否则交给 CMake 从 PATH 找（换机器不会崩）
    const QString ninjaLine = req.ninjaPath.isEmpty()
        ? QString()
        : QStringLiteral("        \"CMAKE_MAKE_PROGRAM\": \"%1\",").arg(jsonEscape(toSlash(req.ninjaPath)));

    QStringList out;
    // 一个 preset 块 = 公共头 + cacheVariables（arch 段按 nano 值现拼，尾逗号在无 LD_SCRIPT
    // 时吃掉）。debug/release/release-size 三块共用，避免复制粘贴漂移。
    const auto emitPreset = [&](const QString &name_, const QString &displaySuffix,
                                const QString &buildType, const QString &optLevel,
                                bool last)
    {
        QStringList arch;
        arch << QStringLiteral("        \"MCU_CPU\": \"%1\",").arg(jsonEscape(cpu));
        arch << QStringLiteral("        \"MCU_FPU\": \"%1\",").arg(jsonEscape(proc.fpu));
        arch << QStringLiteral("        \"MCU_FLOAT_ABI\": \"%1\",")
                    .arg(jsonEscape(proc.floatAbi.isEmpty() ? QStringLiteral("soft")
                                                            : proc.floatAbi));
        arch << QStringLiteral("        \"MCU_THUMB\": \"%1\",").arg(proc.thumb ? QStringLiteral("ON")
                                                                                : QStringLiteral("OFF"));
        arch << QStringLiteral("        \"MCU_USE_NANO\": \"%1\",").arg(useNano ? QStringLiteral("ON")
                                                                                : QStringLiteral("OFF"));
        arch << QStringLiteral("        \"MCU_USE_NOSYS\": \"%1\",").arg(useNosys ? QStringLiteral("ON")
                                                                                  : QStringLiteral("OFF"));
        // 阶段四 T4.4：非 Gcc 方言写开关串字段（工具链文件据此配置真编译器）。
        // 追加进 arch 让尾逗号由既有 ldScriptName 分支统一处理；Gcc（active=false）
        // 一个字段都不写，逐字节零回归。
        if (dialect.active) {
            arch << QStringLiteral("        \"MCU_DIALECT\": \"%1\",").arg(jsonEscape(dialect.dialectId));
            arch << QStringLiteral("        \"MCU_C_FLAGS\": \"%1\",").arg(jsonEscape(dialect.cFlags));
            arch << QStringLiteral("        \"MCU_CXX_FLAGS\": \"%1\",").arg(jsonEscape(dialect.cxxFlags));
            arch << QStringLiteral("        \"MCU_LINK_FLAGS\": \"%1\",").arg(jsonEscape(dialect.linkFlags));
            if (!dialect.systemProcessor.isEmpty())
                arch << QStringLiteral("        \"MCU_SYSTEM_PROCESSOR\": \"%1\",").arg(jsonEscape(dialect.systemProcessor));
            if (!dialect.ccProgram.isEmpty())
                arch << QStringLiteral("        \"MCU_CC_PROGRAM\": \"%1\",").arg(jsonEscape(dialect.ccProgram));
            // 阶段五 T5.2：IAR 读 MCU_IAR_DIR（复用 --gcc 传的 EWARM arm 根，开箱即用）。
            if (!dialect.toolchainDirVar.isEmpty() && !req.gccDir.isEmpty())
                arch << QStringLiteral("        \"%1\": \"%2\",").arg(dialect.toolchainDirVar, gcc);
        }
        const QString archCache = arch.join(kCrLf);

        out << QStringLiteral("    {");
        out << QStringLiteral("      \"name\": \"%1\",").arg(name_);
        out << QStringLiteral("      \"displayName\": \"%1 (%2)\",").arg(name, displaySuffix);
        out << QStringLiteral("      \"binaryDir\": \"${sourceDir}/build/%1\",").arg(name_);
        out << QStringLiteral("      \"generator\": \"Ninja\",");
        out << QStringLiteral("      \"cacheVariables\": {");
        out << QStringLiteral("        \"CMAKE_BUILD_TYPE\": \"%1\",").arg(buildType);
        out << QStringLiteral("        \"CMAKE_TOOLCHAIN_FILE\": \"${sourceDir}/cmake/arm-none-eabi.cmake\",");
        if (!ninjaLine.isEmpty())
            out << ninjaLine;
        out << QStringLiteral("        \"MCU_GCC_DIR\": \"%1\",").arg(gcc);
        out << QStringLiteral("        \"MCU_C_STD\": \"%1\",").arg(jsonEscape(req.cStd));
        out << QStringLiteral("        \"MCU_OPT_LEVEL\": \"%1\",").arg(jsonEscape(optLevel));
        out << warnLine;
        if (!extraLinkLine.isEmpty())
            out << extraLinkLine;
        // 多 target（M70-④）不挂全局 MCU_LD_SCRIPT：三个目标各挂各的 ld（CMakeLists 里
        // target_link_options），preset 挂一份会把 boot.ld 串到 app 的链接参数上。
        if (ldScriptName.isEmpty()) {
            out << archCache.left(archCache.lastIndexOf(QLatin1Char(',')));
            out << QStringLiteral("      }");
        } else {
            out << archCache;
            out << QStringLiteral("        \"MCU_LD_SCRIPT\": \"${sourceDir}/ld/%1\"")
                    .arg(jsonEscape(ldScriptName));
            out << QStringLiteral("      }");
        }
        out << (last ? QStringLiteral("    }") : QStringLiteral("    },"));
    };

    out << QStringLiteral("{");
    out << QStringLiteral("  \"version\": 3,");
    out << QStringLiteral("  \"cmakeMinimumRequired\": { \"major\": 3, \"minor\": 20, \"patch\": 0 },");
    out << QStringLiteral("  \"configurePresets\": [");
    emitPreset(QStringLiteral("debug"), QStringLiteral("Debug"), QStringLiteral("Debug"),
               req.optLevelDebug, false);
    // release 是否最后一个 preset 取决于有没有 release-size——useNano=false 时
    // release 收尾不能带逗号，否则 cacheVariables 之后是非法 JSON（m68-rt 门同款坑）
    emitPreset(QStringLiteral("release"), QStringLiteral("Release"), QStringLiteral("Release"),
               req.optLevelRelease, !useNano);
    // v2.126（M4-4）：release-size 变体 —— -Os 固定 + nano.specs（MCU_USE_NANO 沿用
    // 探测结果）。只在工具链探测支持 newlib-nano 时生成：探测说没有却硬给 preset，
    // 用户一切到该变体就链接失败——宁缺毋错。MCU_OPT_LEVEL 固定 -Os 不随
    // optLevelRelease 用户调档漂移（这正是"尺寸变体"的语义）。
    if (useNano)
        emitPreset(QStringLiteral("release-size"), QStringLiteral("Release (Size)"),
                   QStringLiteral("Release"), QStringLiteral("-Os"), true);
    out << QStringLiteral("  ],");
    out << QStringLiteral("  \"buildPresets\": [");
    out << QStringLiteral("    { \"name\": \"debug\", \"configurePreset\": \"debug\" },");
    if (useNano) {
        out << QStringLiteral("    { \"name\": \"release\", \"configurePreset\": \"release\" },");
        out << QStringLiteral("    { \"name\": \"release-size\", \"configurePreset\": \"release-size\" }");
    } else {
        out << QStringLiteral("    { \"name\": \"release\", \"configurePreset\": \"release\" }");
    }
    out << QStringLiteral("  ]");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

QString readmeSource(const QString &projectName, const QString &device, const QString &pack,
                     const QString &templateName, int interrupts, bool ledDirectRegister,
                     bool cpp, bool sizeVariant)
{
    QStringList out;
    out << QStringLiteral("# %1").arg(projectName);
    out << QString();
    out << QStringLiteral("由 McuPack 生成：器件 `%1`，pack `%2`，%3 模板，%4 个外设中断。")
               .arg(device, pack, templateName).arg(interrupts);
    out << QString();
    out << QStringLiteral("## 构建");
    out << QString();
    out << QStringLiteral("```powershell");
    out << QStringLiteral("cmake --preset debug");
    out << QStringLiteral("cmake --build --preset debug");
    out << QStringLiteral("```");
    out << QString();
    out << QStringLiteral("产物在 `build/debug/`：`.elf`、`.hex`、`.bin`。");
    if (sizeVariant) {
        // v2.126（M4-4）：release-size 变体只在工具链探测支持 newlib-nano 时生成，
        // README 与 CMakePresets.json 的实际清单保持一致，不给用户不存在的 preset。
        out << QString();
        out << QStringLiteral("## 尺寸优化构建");
        out << QString();
        out << QStringLiteral("```powershell");
        out << QStringLiteral("cmake --preset release-size");
        out << QStringLiteral("cmake --build --preset release-size");
        out << QStringLiteral("```");
        out << QString();
        out << QStringLiteral("`-Os` + newlib-nano（`nano.specs`），产物在 `build/release-size/`，适合 Flash 紧张时用。");
    }
    out << QString();
    out << QStringLiteral("> 换机器构建：把 `CMakePresets.json` 里的 `MCU_GCC_DIR` 指到本机的 arm-none-eabi 根目录，");
    out << QStringLiteral("> 或设置环境变量 `MCU_GCC_DIR`（工具链文件会回退到它）。");
    out << QString();
    out << QStringLiteral("## 不要手改");
    out << QString();
    out << QStringLiteral("`startup.c` / `system_clock.c` / `syscalls.c` / `ld/*.ld` / `cmake/*.cmake` 都是生成物，");
    out << QStringLiteral("改器件或参数请重新生成。可以随意改的是 `src/user/` 下的文件（含 `main.%1`）：")
               .arg(cpp ? QStringLiteral("cpp") : QStringLiteral("c"));
    out << QStringLiteral("在 IDE 里右键往 `src/user/` 添加新的 `.c`/`.cpp` 文件即可自动参与编译，无需改 CMakeLists。");
    if (ledDirectRegister) {
        // v2.46-D：reg 模板没有外设库，LED 闪烁是裸寄存器写 —— 说明这是设计使然，
        // 不是生成器忘拷库；想要库风格请换 SPL/LL/HAL 模板。
        out << QString();
        out << QStringLiteral("## 关于点灯");
        out << QString();
        out << QStringLiteral("`main.%1` 的 LED 闪烁直接写 GPIO 寄存器（`ODR`），不依赖任何外设库 ——")
                   .arg(cpp ? QStringLiteral("cpp") : QStringLiteral("c"));
        out << QStringLiteral("这是寄存器（REG）模板的设计使然：零库开销、零隐藏依赖。");
        out << QStringLiteral("想要库风格（GPIO_Init / LL_GPIO / HAL_GPIO）请在向导里改选对应模板重新生成。");
    }
    return out.join(kCrLf) + kCrLf;
}


QString crlf()
{
    return kCrLf;
}

} // namespace McuPack::App::ProjectRenderer
