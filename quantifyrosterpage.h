/**
 * @file quantifyrosterpage.h
 * @brief ClassPoints 名单页：编辑本班学生名单，并与统一名单双向同步。
 *
 * 名单保存在学期目录下的 namelist.json，不再依赖 Excel 文件；
 * 小组仍由「录入」页管理，本页只负责名单本身。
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
#ifndef QUANTIFYROSTERPAGE_H
#define QUANTIFYROSTERPAGE_H

#include <QWidget>

class ClassRecord;
class QLabel;
class QShowEvent;
class QTableWidget;
class QTimer;

class QuantifyRosterPage : public QWidget {
    Q_OBJECT
public:
    explicit QuantifyRosterPage(ClassRecord *cr, QWidget *parent = nullptr);
    ~QuantifyRosterPage() override;

    void setClassRecord(ClassRecord *cr);
    /// 从 ClassRecord 重新加载名单到表格
    void refresh();

signals:
    /// 名单已变更并写入文件（供查看 / 编辑页刷新）
    void dataChanged();

private slots:
    void onImportSharedRoster();
    void onExportSharedRoster();
    void onAddRow();
    void onRemoveSelected();
    void onSave();
    void onTableEdited();

protected:
    /// 页面显示时重新加载名单（ClassRecord 可能在看页刷新后才加载）。
    void showEvent(QShowEvent *event) override;

private:
    void rebuildTable();
    void commitFromTable();
    void persist();
    void scheduleSave();
    void setStatus(const QString &text);

    ClassRecord *m_cr = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_status = nullptr;
    QTimer *m_saveTimer = nullptr;
    bool m_loading = false;
};

#endif // QUANTIFYROSTERPAGE_H
