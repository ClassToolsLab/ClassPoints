/**
 * @file quantifyscoreentry.h
 * @brief 量化可视化录入/编辑页（记录录入 + 小组管理）
 *
 * 将原本需要手写 .record / .group 文本的流程改为表格、表单和勾选式操作，
 * 同时保留“文件预览”和“校验”能力，避免破坏既有文件格式。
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
#ifndef QUANTIFYSCOREENTRY_H
#define QUANTIFYSCOREENTRY_H

#include <QDate>
#include <QMap>
#include <QSet>
#include <QString>
#include <QVector>
#include <QWidget>

class ClassRecord;
class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPoint;
class QTableWidget;
class QTableWidgetItem;
class QTimer;
class QuantifyRuleEditor;
class QuantifyEntryEditor;

namespace we {
class WMetaDocument;
}

/// 规则目录中的一条规则（只读取展示用元信息）
struct QuantifyRuleInfo {
    QString reason;   // 英文名
    QString reasonCh; // 中文名
};

/// 记录文件中的一条可视条目
struct QuantifyEntry {
    QString reason;   // 规则英文名
    QString reasonCh; // 规则中文名（仅用于显示）
    QString extra;    // 规则块附加信息（原样保留，含前导空格）
    QString target;   // 学生缩写 / 组名 / 组+排除名单
    QString note;     // 备注
    bool custom = false; // 是否为 custom 规则
    QString score;       // custom 分数，如 "+0.5"
    int blockId = -1;    // custom 块标识：不同块即使附加信息相同也不合并

    bool operator==(const QuantifyEntry &other) const = default;
};

class QuantifyScoreEntry : public QWidget {
    Q_OBJECT
public:
    explicit QuantifyScoreEntry(QWidget *parent = nullptr);
    ~QuantifyScoreEntry() override;

    /// 注入数据源。cr/doc 不持有所有权。
    void initialize(ClassRecord *cr, we::WMetaDocument *doc);
    void setClassRecord(ClassRecord *cr);
    /// 重新读取规则目录、记录文件列表与小组列表（不覆盖正在编辑的内容）。
    void reloadAll();

    const QVector<QuantifyRuleInfo> &ruleCatalog() const { return m_rules; }

signals:
    /// 记录或小组保存成功，外部应刷新展示页。
    void dataChanged();

private slots:
    void onDateChanged();
    void onFileSelected(int index);
    void onRefreshFiles();
    void onAddEntry();
    void onEditEntry();
    void onRemoveEntry();
    void onMoveUp();
    void onMoveDown();
    void onSaveRecord();
    void applyEntryEditor();
    void cancelEntryEditor();
    void onGroupSelected();
    void onNewGroup();
    void onDeleteGroup();
    void onSaveGroup();
    void onRulesChanged();
    void onHeaderClicked(int row, int column);
    void onTableContextMenu(const QPoint &pos);
    void onTableCellChanged(QTableWidgetItem *item);
    void onBlockClickTimeout();
    void openBlockEditor(int headerRow);

protected:
    /// Re-applies the page stylesheet when the palette changes with the theme.
    void changeEvent(QEvent *event) override;

private:
    void buildRecordTab(QWidget *tab);
    void buildGroupTab(QWidget *tab);
    void buildRuleTab(QWidget *tab);
    /// Applies the page stylesheet built from the current palette.
    void applyPageStyle();
    void refreshRuleCatalog();
    QVector<QuantifyRuleInfo> readRuleCatalog() const;
    void refreshFileList();
    void updateCalendarColors();
    void selectLatestDate();
    QMap<QDate, int> countRecordFiles() const;
    void refreshTable();
    QString blockKey(const QuantifyEntry &entry) const;
    bool isHeaderRow(int row) const;
    QVector<int> selectedEntryIndices() const;
    void selectEntry(int entryIndex);
    void selectBlock(int headerRow, bool additive = false);
    void toggleBlockCollapsed(const QString &key);
    void expandBlock(const QString &key);
    int blockStart(int entryIndex) const;
    int blockEnd(int entryIndex) const;
    void updatePreview();
    void updateEntryButtons();
    void loadRecordFile(const QString &baseName);
    void loadEntries(const QString &content);
    QString composeRecordText() const;
    QString currentRecordType() const;
    void setRecordType(const QString &type);

    /// 记录条目可视化编辑器（右侧侧栏，不再以对话框弹出）。
    enum EntryEditorMode { EditorNone, EditorAdd, EditorEdit, EditorBlock };
    void beginEntryEditor(EntryEditorMode mode,
                          const QuantifyEntry *src = nullptr,
                          int headerRow = -1,
                          const QMap<QString, int> *occurrences = nullptr);
    /// 有未应用的更改时询问是否丢弃；返回 false 表示继续编辑。
    bool confirmDiscardEditor();
    /// 直接结束编辑会话（不询问）。
    void discardEntryEditor();
    void addEntriesToTable(const QVector<QuantifyEntry> &newEntries,
                           bool custom);
    void replaceEntryAt(int row, const QVector<QuantifyEntry> &newEntries,
                        bool oldCustom, int oldBlockId);

    QString recordDirPath() const;
    QString groupDirPath() const;
    bool readRecordContent(const QString &baseName, QString *content,
                           QString *error) const;
    bool writeRecordContent(const QString &baseName, const QString &content,
                            QString *error);

    void refreshGroupList(const QString &selectKey = QString());
    void loadGroupEditor(const QString &key);
    void rebuildMemberList(const QStringList &selected);
    QStringList checkedMembers() const;
    void clearGroupEditor(bool isNew);

    void setRecordStatus(const QString &text, bool error);
    void setGroupStatus(const QString &text, bool error);

    ClassRecord *m_cr = nullptr;
    we::WMetaDocument *m_doc = nullptr;
    QVector<QuantifyRuleInfo> m_rules;
    QVector<QuantifyEntry> m_entries;
    QString m_currentFile; // 空表示“新建记录”
    bool m_loading = false;
    bool m_initialDateChosen = false; // 首次进入时是否已定位到最后一个记录日期

    // 记录录入页
    QDateEdit *m_dateEdit = nullptr;
    QComboBox *m_typeCombo = nullptr;
    QComboBox *m_fileCombo = nullptr;
    QTableWidget *m_table = nullptr;
    QPlainTextEdit *m_preview = nullptr;
    QLabel *m_recordStatus = nullptr;
    QuantifyRuleEditor *m_ruleEditor = nullptr;
    QuantifyEntryEditor *m_entryEditor = nullptr;
    EntryEditorMode m_editorMode = EditorNone;
    int m_editorEntryIndex = -1;
    int m_editorHeaderRow = -1;
    QSet<QString> m_collapsed; // 已折叠的规则块（blockKey）
    QVector<int> m_rowToEntry; // 表格行 → m_entries 下标（-1 表示块头行）
    bool m_fillingTable = false; // 刷新表格期间忽略 itemChanged
    int m_nextBlockId = 1; // custom 块自增标识，避免不同块被合并
    QTimer *m_blockClickTimer = nullptr;
    QString m_pendingBlockKey; // 单击块头后待切换折叠状态的块

    // 小组管理页
    QListWidget *m_groupList = nullptr;
    QLineEdit *m_groupKeyEdit = nullptr;
    QLineEdit *m_groupNameEdit = nullptr;
    QListWidget *m_groupMemberList = nullptr;
    QLabel *m_groupStatus = nullptr;
    bool m_groupNew = true;
    QString m_editingGroup;
};

#endif // QUANTIFYSCOREENTRY_H
