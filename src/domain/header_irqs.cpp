// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "header_irqs.h"

#include <QRegularExpression>
#include <QSet>

namespace McuPack::Domain::HeaderIrqs {

namespace {

// 只求值 defined(X)、裸宏名、数字、!、&&、|| 与括号；其余（==、算术等）
// 一律按 false。ST 设备头的 IRQn 区域只用 #ifdef 分密度，够用。
class ConditionEval
{
public:
    ConditionEval(const QSet<QString> &defines, const QString &expr)
        : m_defines(defines), m_expr(expr)
    {
        skip();
    }

    bool value()
    {
        if (!m_valid)
            return false;
        const bool v = parseOr();
        skip();
        if (!atEnd())
            m_valid = false;   // 表达式没吃完（残余 token）按失败处理
        const bool ok = m_valid;
        m_valid = false;   // 只消费一次：非法表达式按 false，不抛错
        return ok ? v : false;
    }

private:
    void skip()
    {
        while (m_pos < m_expr.size() && m_expr.at(m_pos).isSpace())
            ++m_pos;
    }

    bool match(QLatin1String token)
    {
        if (m_expr.mid(m_pos, token.size()) != token)
            return false;
        m_pos += token.size();
        skip();
        return true;
    }

    bool atEnd() const { return m_pos >= m_expr.size(); }

    QString identifier()
    {
        const int start = m_pos;
        while (m_pos < m_expr.size()
               && (m_expr.at(m_pos).isLetterOrNumber() || m_expr.at(m_pos) == u'_'))
            ++m_pos;
        return m_expr.mid(start, m_pos - start);
    }

    bool parseOr();
    bool parseAnd();
    bool parseAtom();

    const QSet<QString> &m_defines;
    const QString m_expr;
    qsizetype m_pos = 0;
    bool m_valid = true;
};

bool ConditionEval::parseOr()
{
    bool v = parseAnd();
    while (m_valid && match(QLatin1String("||")))
        v = parseAnd() || v;
    return v;
}

bool ConditionEval::parseAnd()
{
    bool v = parseAtom();
    while (m_valid && match(QLatin1String("&&")))
        v = parseAnd() && v;
    return v;
}

bool ConditionEval::parseAtom()
{
    if (m_valid && match(QLatin1String("!")))
        return !parseAtom();
    if (m_valid && match(QLatin1String("("))) {
        const bool v = parseOr();
        if (m_valid)
            match(QLatin1String(")"));
        return v;
    }
    const QString word = identifier();
    skip();
    if (m_valid && word.compare(QLatin1String("defined"), Qt::CaseInsensitive) == 0) {
        if (!match(QLatin1String("("))) {
            m_valid = false;
            return false;
        }
        const QString name = identifier();
        skip();
        if (!match(QLatin1String(")"))) {
            m_valid = false;
            return false;
        }
        return m_defines.contains(name);
    }
    if (m_valid && !word.isEmpty() && word.at(0).isDigit())
        return word.toULongLong() != 0;   // "#if 1" 这类数字分支按真值
    if (m_valid && !atEnd()) {
        // && / || 交给上层继续吃；其余运算符（==、+、单目 & 等）不支持，按 false
        const QChar c = m_expr.at(m_pos);
        const bool logical = (c == u'&' || c == u'|') && m_pos + 1 < m_expr.size()
                                 && m_expr.at(m_pos + 1) == c;
        if (!logical) {
            m_valid = false;   // 比较/算术表达式（如 "#if (FOO == 1)"）不支持，按 false
            return false;
        }
    }
    if (m_valid && word.isEmpty()) {
        m_valid = false;   // 认不出的原子（#error 文本、空表达式等）按 false
        return false;
    }
    return m_defines.contains(word);
}

struct CondState
{
    bool active;   // 父链激活 && 本分支尚未被更高优先级分支占用
    bool taken;    // 已有分支被激活过（含 else）
};

} // namespace

QStringList externalNames(const QByteArray &header, const QStringList &defines,
                          QString *error)
{
    QSet<QString> defined;
    for (const QString &d : defines) {
        // pdsc 的 define 可能写成 "-DX=1"；设备头比较的是宏名
        QString name = d;
        if (name.startsWith(QLatin1String("-D")))
            name.remove(0, 2);
        else if (name.startsWith(QLatin1Char('-')))
            name.remove(0, 1);
        if (const int eq = name.indexOf(QLatin1Char('=')); eq >= 0)
            name.truncate(eq);
        name = name.trimmed();
        if (!name.isEmpty())
            defined.insert(name);
    }

    // 枚举条目：标识符 = 十进制数（IRQn 枚举里的系统异常是负数，自然被跳过）。
    // 不锚定行首、尾逗号可省：单行枚举（"typedef enum { X_IRQn = 0, … } T;"）也能取到
    static const QRegularExpression entry(
        QStringLiteral("([A-Za-z_]\\w*)\\s*=\\s*(\\d+)"));

    QStringList found;
    QVector<CondState> conds;
    bool inEnum = false;
    const auto isActive = [&conds] {
        for (const CondState &c : conds) {
            if (!c.active)
                return false;
        }
        return true;
    };

    for (const auto &lineBytes : header.split('\n')) {
        QString line = QString::fromLatin1(lineBytes);
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);

        const int hash = line.indexOf(QLatin1Char('#'));
        const bool directive = hash >= 0 && line.left(hash).trimmed().isEmpty();
        if (directive) {
            const QRegularExpressionMatch m =
                QRegularExpression(QStringLiteral("^#\\s*(\\w+)\\s*(.*)$"))
                    .match(line.mid(hash));
            if (m.hasMatch()) {
                const QString word = m.captured(1);
                QString rest = m.captured(2);
                // 行尾注释不参与表达式（"#ifdef FOO // xxx" 的注释别并进宏名）
                if (const int lc = rest.indexOf(QLatin1String("//")); lc >= 0)
                    rest.truncate(lc);
                if (const int bc = rest.indexOf(QLatin1String("/*")); bc >= 0)
                    rest.truncate(bc);
                rest = rest.trimmed();
                if (word == QLatin1String("ifdef") || word == QLatin1String("ifndef")
                    || word == QLatin1String("if") || word == QLatin1String("elif")) {
                    const bool isElif = word == QLatin1String("elif");
                    if (isElif && conds.isEmpty())
                        continue;
                    // 父链：elif 的父链是它所在外层块的激活状态。顶层 #if/#elif 组
                    // （conds 里只有本组自己）父链视为激活；早先写 conds.size() > 1
                    // && …active 会把顶层 #elif 永远压灭（实测 #if 不成立时 #elif 轮不到）
                    const bool parentActive = isElif
                        ? (conds.size() > 1 ? conds.at(conds.size() - 2).active : true)
                        : conds.isEmpty() || conds.last().active;
                    const bool truth = isElif
                        ? ConditionEval(defined, rest).value()
                        : (word == QLatin1String("ifndef")
                               ? !defined.contains(rest)
                               : (word == QLatin1String("ifdef")
                                      ? defined.contains(rest)
                                      : ConditionEval(defined, rest).value()));
                    if (isElif) {
                        CondState &top = conds.last();
                        top.active = parentActive && !top.taken && truth;
                        top.taken = top.taken || top.active;
                    } else {
                        conds.append({parentActive && truth, truth});
                    }
                } else if (word == QLatin1String("else")) {
                    if (!conds.isEmpty()) {
                        // #else 的激活还要看父链：嵌套在未激活块里的 #else 不能翻正
                        const bool parentActive =
                            conds.size() > 1 ? conds.at(conds.size() - 2).active : true;
                        CondState &top = conds.last();
                        top.active = parentActive && !top.taken;
                        top.taken = true;
                    }
                } else if (word == QLatin1String("define")) {
                    // 只跟踪活动区的简单对象宏（IRQn 区域外的 "#define HAS_HD 1" 这类）；
                    // 函数宏与带值的宏只记名字 —— 设备头的分派宏都按名字比对
                    if (isActive()) {
                        const QRegularExpressionMatch dm =
                            QRegularExpression(QStringLiteral("^\\s*([A-Za-z_]\\w*)\\s*\\("))
                                .match(rest);
                        if (!dm.hasMatch()) {
                            const QRegularExpressionMatch nm =
                                QRegularExpression(QStringLiteral("^\\s*([A-Za-z_]\\w*)"))
                                    .match(rest);
                            if (nm.hasMatch())
                                defined.insert(nm.captured(1));
                        }
                    }
                } else if (word == QLatin1String("error")) {
                    // 活动区的 #error 意味着这份头在该 defines 组合下编译不过 ——
                    // 枚举根本不存在，直接终止（ST 头的 "请先选密度" 保护块）
                    if (isActive()) {
                        if (error)
                            *error = QStringLiteral("设备头在此 defines 组合下不成立（#error：%1）")
                                         .arg(rest);
                        return {};
                    }
                } else if (word == QLatin1String("endif")) {
                    if (!conds.isEmpty())
                        conds.removeLast();
                }
                continue;
            }
        }

        // typedef enum 开启枚举体，'}' 结束；单行枚举两者同行，条目只认 '}' 之前的
        if (line.contains(QLatin1String("typedef enum")))
            inEnum = true;
        if (!inEnum)
            continue;

        const int brace = line.indexOf(QLatin1Char('}'));
        const QString body = brace >= 0 ? line.left(brace) : line;

        if (isActive()) {
            auto it = entry.globalMatch(body);
            while (it.hasNext()) {
                const QRegularExpressionMatch m = it.next();
                QString name = m.captured(1);
                const qsizetype number = m.captured(2).toLongLong();
                if (!name.endsWith(QLatin1String("_IRQn")))
                    continue;
                name.chop(5);   // "_IRQn" 是 5 个字符，chop(4) 会留尾巴
                if (number < 0 || number >= 1024)
                    continue;   // 超出合理范围的中断号不采信
                if (number >= found.size())
                    found.resize(int(number) + 1);
                if (found.at(int(number)).isEmpty())
                    found[int(number)] = name;
            }
        }

        if (brace >= 0) {
            inEnum = false;
            if (!found.isEmpty())
                break;   // 第一个非空 IRQn 枚举就是我们要的
        }
    }

    if (found.isEmpty()) {
        if (error)
            *error = QStringLiteral("设备头里没有找到 IRQn_Type 枚举（或 defines 没选中任何分支）");
        return {};
    }
    return found;
}

} // namespace McuPack::Domain::HeaderIrqs
