/**
 * @file quantifyruleeditor.h
 * @brief 规则文件可视化编辑页（仅 native 规则）
 *
 * 把 .rule 文件按“每日 / 每周 / 每学期”三个规则块展示为规则行列表，
 * 每行解析为“条件 ⇒ 动作”结构，通过对话框以变量/运算符/数值控件编辑，
 * 保存时再拼装回标准文件格式。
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
#ifndef QUANTIFYRULEEDITOR_H
#define QUANTIFYRULEEDITOR_H

#include <QString>
#include <QStringList>
#include <QWidget>

class ClassRecord;
class QLabel;
class QLineEdit;
class QListWidget;

namespace we {
class WMetaDocument;
}

class QuantifyRuleEditor : public QWidget {
    Q_OBJECT
public:
    explicit QuantifyRuleEditor(QWidget *parent = nullptr);

    /// 注入数据源（不持有所有权）。
    void initialize(ClassRecord *cr, we::WMetaDocument *doc);
    /// 重新读取规则目录。
    void reloadRules();

signals:
    /// 规则文件被创建 / 修改 / 删除，外部应刷新规则目录与记录页。
    void ruleSaved();

private slots:
    void onRuleSelected();
    void onNewRule();
    void onDeleteRule();
    void onCopyRule();
    void onSaveRule();

private:
    QWidget *buildPeriodBox(const QString &title, QListWidget **list);
    QString ruleDirPath() const;
    bool isEngineNative() const;
    /// custom 为保留规则，禁止在可视化界面中编辑。
    bool isCustomLocked() const;
    void refreshRuleList(const QString &selectReason = QString());
    void loadRuleFile(const QString &reason);
    void clearEditor(bool isNew);
    void setStatus(const QString &text, bool error);
    void updateButtons();
    void updateEngineState();
    QString composeRuleText() const;

    /// 读取 / 写入某个规则块的行内容（行原文存于 Qt::UserRole）。
    static QStringList listLines(const QListWidget *list);
    void setListLines(QListWidget *list, const QStringList &lines);
    /// 按行数调整三个周期列表的高度，保证规则一次全部可见。
    void refreshListHeights();
    /// 通过可视化对话框添加 / 编辑规则行。
    void addLinesToList(QListWidget *list);
    void editRuleLine(QListWidget *list);
    void removeSelectedLines(QListWidget *list);
    /// 把整个周期的规则块复制到另一个周期（每日 / 每周 / 每学期）。
    void copyLinesToOtherPeriod(QListWidget *source);
    QListWidget *periodListAt(int index) const;
    int periodIndexOf(const QListWidget *list) const;

    ClassRecord *m_cr = nullptr;
    we::WMetaDocument *m_doc = nullptr;
    bool m_loading = false;
    bool m_newRule = true;
    QString m_originalReason; // 当前正在编辑的文件名（不含扩展名）

    QListWidget *m_ruleList = nullptr;
    QLineEdit *m_reasonEdit = nullptr;
    QLineEdit *m_reasonChEdit = nullptr;
    QListWidget *m_dailyList = nullptr;
    QListWidget *m_weeklyList = nullptr;
    QListWidget *m_termlyList = nullptr;
    QLabel *m_engineLabel = nullptr;
    QLabel *m_status = nullptr;
};

#endif // QUANTIFYRULEEDITOR_H
