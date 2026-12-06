/**
 * @file quantifyrulelineeditor.h
 * @brief native 规则单行解析与可视化编辑对话框
 *
 * native 规则一行形如 “条件:动作”（如 t1>3:s1+1），
 * 本模块把条件与动作解析为结构化数据，并以变量/运算符/数值控件编辑。
 *
 * @author ClassToolsLab
 *
 * Copyright 2025-2026 ClassToolsLab
 *
 * This file is part of ClassSuite.
 *
 * ClassSuite is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * ClassSuite is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with ClassSuite. If not, see <https://www.gnu.org/licenses/>.
 */
#ifndef QUANTIFYRULELINEEDITOR_H
#define QUANTIFYRULELINEEDITOR_H

#include <QChar>
#include <QDialog>
#include <QString>
#include <QVector>

class QLabel;
class QTableWidget;

/// 条件项：t1>3 之类
struct QuantifyRuleCondition {
    QString var; // t1/t2/t3/s1/s2/s3
    QChar op;    // > = <
    double value = 0;
    QChar join;  // '&' 或 '|'，与下一个条件之间的连接
};

/// 动作项：s1+1 / t1-0.5s2 / s2=3 之类
struct QuantifyRuleAction {
    QString var;
    QChar op; // + - =
    double value = 0;
    QString multiplier; // 可选乘数变量（如 s2），空表示 1
};

struct QuantifyRuleLine {
    QVector<QuantifyRuleCondition> conditions;
    QVector<QuantifyRuleAction> actions;
};

class QuantifyRuleLineDialog : public QDialog {
    Q_OBJECT
public:
    explicit QuantifyRuleLineDialog(const QString &line,
                                    QWidget *parent = nullptr);

    /// 生成最终规则行文本
    QString line() const;

    static bool isVariableName(const QString &var);
    static bool parse(const QString &text, QuantifyRuleLine *out);
    static QString serialize(const QuantifyRuleLine &line);
    /// 面向用户的友好展示（把 & | : 换成 且/或/⇒）
    static QString prettyText(const QString &text);

private slots:
    void onAccept();

private:
    void addConditionRow(const QuantifyRuleCondition &cond, int row);
    void addActionRow(const QuantifyRuleAction &act, int row);
    void removeSelectedRow(QTableWidget *table);
    void updatePreview();
    QuantifyRuleLine currentLine() const;

    QTableWidget *m_condTable = nullptr;
    QTableWidget *m_actTable = nullptr;
    QLabel *m_preview = nullptr;
};

#endif // QUANTIFYRULELINEEDITOR_H
