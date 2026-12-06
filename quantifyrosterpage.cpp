/**
 * @file quantifyrosterpage.cpp
 * @brief ClassPoints 名单页实现。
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
#include "quantifyrosterpage.h"

#include "RosterCore/RosterStore.h"
#include "classrecord.h"

#include <algorithm>

#include <QAbstractItemView>
#include <QApplication>
#include <QDir>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QShowEvent>
#include <QStringList>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVBoxLayout>

namespace {

// ClassPoints 自己的小组归一化实现（导出统一名单时使用）。
// 把「第一组」「第1组」「1」「第 1 组」「group1」等统一为 "1"，
// 无法识别的自定义组名原样返回。其它插件各自保留一份，不做共享。
int cpChineseNum(const QString &zh) {
    static const QString digits = QStringLiteral("零一二三四五六七八九");
    if (zh.isEmpty())
        return -1;
    const int tenPos = zh.indexOf(QChar(u'十'));
    if (tenPos >= 0) {
        const QString left = zh.left(tenPos);
        const QString right = zh.mid(tenPos + 1);
        const int tens = left.isEmpty() ? 1 : digits.indexOf(left.at(0));
        const int ones = right.isEmpty() ? 0 : digits.indexOf(right.at(0));
        if (tens < 0 || ones < 0)
            return -1;
        return tens * 10 + ones;
    }
    return digits.indexOf(zh.at(0));
}

QString normalizeGroupKey(const QString &raw) {
    const QString s = raw.trimmed();
    if (s.isEmpty())
        return QString();
    static const QRegularExpression reNumber(QStringLiteral("^[0-9]+$"));
    if (reNumber.match(s).hasMatch())
        return QString::number(s.toLongLong());
    static const QRegularExpression rePrefixed(
        QStringLiteral("^(?:第\\s*|group\\s*|grp\\s*|组\\s*)([0-9]+)\\s*(?:组)?$"),
        QRegularExpression::CaseInsensitiveOption);
    QRegularExpressionMatch m = rePrefixed.match(s);
    if (m.hasMatch())
        return QString::number(m.captured(1).toLongLong());
    static const QRegularExpression reZh(
        QStringLiteral("^第\\s*([零一二三四五六七八九十]+)\\s*组?$"));
    m = reZh.match(s);
    if (m.hasMatch()) {
        const int n = cpChineseNum(m.captured(1));
        if (n > 0)
            return QString::number(n);
    }
    return s;
}

} // namespace

QuantifyRosterPage::QuantifyRosterPage(ClassRecord *cr, QWidget *parent)
    : QWidget(parent), m_cr(cr) {
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(8);

    auto *title = new QLabel(QStringLiteral("学生名单"), this);
    title->setStyleSheet(QStringLiteral("font-weight:600;"));
    root->addWidget(title);

    auto *hint = new QLabel(
        QStringLiteral("英文简写用于记录与分组，中文名仅用于显示；"
                       "小组仍在「录入」页管理。名单保存在 namelist.json。"),
        this);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#666666;"));
    root->addWidget(hint);

    m_table = new QTableWidget(0, 2, this);
    m_table->setHorizontalHeaderLabels(
        {QStringLiteral("英文简写"), QStringLiteral("中文名")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->verticalHeader()->setVisible(false);
    // 双击、选中后单击或直接按键都可进入编辑，避免只能用一种方式修改。
    m_table->setEditTriggers(QAbstractItemView::DoubleClicked |
                             QAbstractItemView::SelectedClicked |
                             QAbstractItemView::EditKeyPressed |
                             QAbstractItemView::AnyKeyPressed);
    root->addWidget(m_table, 1);

    auto *btns = new QHBoxLayout();
    auto *addRowBtn = new QPushButton(QStringLiteral("添加学生"), this);
    auto *delRowBtn = new QPushButton(QStringLiteral("删除选中"), this);
    auto *importBtn = new QPushButton(QStringLiteral("从统一名单导入"), this);
    auto *exportBtn = new QPushButton(QStringLiteral("导出到统一名单"), this);
    auto *saveBtn = new QPushButton(QStringLiteral("保存名单"), this);
    btns->addWidget(addRowBtn);
    btns->addWidget(delRowBtn);
    btns->addStretch(1);
    btns->addWidget(importBtn);
    btns->addWidget(exportBtn);
    btns->addWidget(saveBtn);
    root->addLayout(btns);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_status->setStyleSheet(QStringLiteral("color:#666666;"));
    root->addWidget(m_status);

    connect(addRowBtn, &QPushButton::clicked, this, &QuantifyRosterPage::onAddRow);
    connect(delRowBtn, &QPushButton::clicked, this,
            &QuantifyRosterPage::onRemoveSelected);
    connect(importBtn, &QPushButton::clicked, this,
            &QuantifyRosterPage::onImportSharedRoster);
    connect(exportBtn, &QPushButton::clicked, this,
            &QuantifyRosterPage::onExportSharedRoster);
    connect(saveBtn, &QPushButton::clicked, this, &QuantifyRosterPage::onSave);
    connect(m_table, &QTableWidget::itemChanged, this,
            [this]() { onTableEdited(); });

    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(400);
    connect(m_saveTimer, &QTimer::timeout, this, &QuantifyRosterPage::persist);

    rebuildTable();
}

QuantifyRosterPage::~QuantifyRosterPage() = default;

void QuantifyRosterPage::setClassRecord(ClassRecord *cr) {
    m_cr = cr;
    refresh();
}

void QuantifyRosterPage::refresh() { rebuildTable(); }

void QuantifyRosterPage::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    // 有尚未落盘的改动时先提交，避免重新加载名单时把刚输入的内容覆盖掉。
    if (m_saveTimer && m_saveTimer->isActive())
        persist();
    else
        refresh();
}

void QuantifyRosterPage::rebuildTable() {
    m_loading = true;
    m_table->clearContents();
    m_table->setRowCount(0);
    if (m_cr) {
        for (auto it = m_cr->students.constBegin();
             it != m_cr->students.constEnd(); ++it) {
            const int row = m_table->rowCount();
            m_table->insertRow(row);
            m_table->setItem(row, 0, new QTableWidgetItem(it.key()));
            m_table->setItem(row, 1,
                             new QTableWidgetItem(it.value().name_ch));
        }
    }
    m_loading = false;
    setStatus(m_cr ? QStringLiteral("名单文件：%1")
                         .arg(QDir(m_cr->dataFolder())
                                  .filePath(QStringLiteral("namelist.json")))
                   : QStringLiteral("未加载班级数据"));
}

void QuantifyRosterPage::onTableEdited() {
    if (m_loading)
        return;
    scheduleSave();
}

void QuantifyRosterPage::scheduleSave() {
    if (m_saveTimer)
        m_saveTimer->start();
}

void QuantifyRosterPage::onAddRow() {
    const int row = m_table->rowCount();
    m_table->insertRow(row);
    m_table->setItem(row, 0, new QTableWidgetItem());
    m_table->setItem(row, 1, new QTableWidgetItem());
    m_table->setCurrentCell(row, 0);
    m_table->editItem(m_table->item(row, 0));
}

void QuantifyRosterPage::onRemoveSelected() {
    const int row = m_table->currentRow();
    if (row < 0) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先选中一行。"));
        return;
    }
    m_table->removeRow(row);
    scheduleSave();
}

void QuantifyRosterPage::onSave() { persist(); }

void QuantifyRosterPage::commitFromTable() {
    if (!m_cr)
        return;

    QMap<QString, StudentRecord> students;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QString en =
            m_table->item(row, 0) ? m_table->item(row, 0)->text().trimmed()
                                  : QString();
        if (en.isEmpty())
            continue;
        const QString zh =
            m_table->item(row, 1) ? m_table->item(row, 1)->text().trimmed()
                                  : QString();
        StudentRecord sr;
        sr.name_ch = zh;
        students.insert(en, sr);
    }
    m_cr->students = students;
}

void QuantifyRosterPage::persist() {
    if (!m_cr)
        return;
    // 单元格仍在编辑时不要保存：保存会重载数据，销毁正在使用的编辑器并
    // 导致焦点丢失。等编辑结束后 itemChanged 会再次触发保存。
    // 单元格编辑器是表格 viewport 的子控件，取得焦点即表示仍在编辑。
    const QWidget *focus = QApplication::focusWidget();
    if (m_table && focus && m_table->viewport()->isAncestorOf(focus)) {
        scheduleSave();
        return;
    }
    if (m_saveTimer)
        m_saveTimer->stop();

    commitFromTable();
    if (!m_cr->writeStudentFile()) {
        QMessageBox::warning(this, QStringLiteral("保存失败"),
                             QStringLiteral("无法写入 namelist.json。"));
        return;
    }
    // 保存后不重建表格：重建会让当前选中的单元格失去焦点，打断继续录入。
    setStatus(QStringLiteral("已保存：%1（共 %2 人）")
                  .arg(QDir(m_cr->dataFolder())
                           .filePath(QStringLiteral("namelist.json")))
                  .arg(m_cr->students.size()));
    emit dataChanged();
}

// 从统一名单导入：以英文简写为主键，按英文简写新增或更新中文名
void QuantifyRosterPage::onImportSharedRoster() {
    if (!m_cr) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("未加载班级数据。"));
        return;
    }
    QList<rt::Roster> rosters;
    if (!rt::RosterStore::loadAll(rosters) || rosters.isEmpty()) {
        QMessageBox::information(
            this, QStringLiteral("提示"),
            QStringLiteral("统一名单为空或尚未创建，请先在「名单」插件中维护。"));
        return;
    }
    QStringList names;
    for (const rt::Roster &r : rosters)
        names.append(r.name.trimmed().isEmpty() ? r.id : r.name);
    bool ok = false;
    const QString choice = QInputDialog::getItem(
        this, QStringLiteral("选择统一名单"), QStringLiteral("名单："), names, 0,
        false, &ok);
    if (!ok)
        return;
    const rt::Roster roster = rosters.at(names.indexOf(choice));
    if (roster.members.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("该名单没有成员。"));
        return;
    }

    int added = 0, updated = 0, skipped = 0;
    QStringList skippedNames;
    for (const rt::RosterMember &rm : roster.members) {
        const QString en = rm.enName.trimmed();
        if (en.isEmpty()) {
            if (!rm.zhName.trimmed().isEmpty()) {
                ++skipped;
                skippedNames.append(rm.zhName.trimmed());
            }
            continue;
        }
        const QString zh = rm.zhName.trimmed();
        if (m_cr->students.contains(en)) {
            if (!zh.isEmpty())
                m_cr->students[en].name_ch = zh;
            ++updated;
        } else {
            StudentRecord sr;
            sr.name_ch = zh;
            m_cr->students.insert(en, sr);
            ++added;
        }
    }

    if (added == 0 && updated == 0) {
        QMessageBox::information(
            this, QStringLiteral("提示"),
            QStringLiteral("统一名单中没有可导入的学生（需要填写英文简写）。"));
        return;
    }
    if (!m_cr->writeStudentFile()) {
        m_cr->refresh();
        rebuildTable();
        QMessageBox::warning(this, QStringLiteral("导入失败"),
                             QStringLiteral("无法写入 namelist.json。"));
        return;
    }
    m_cr->refresh();
    rebuildTable();
    emit dataChanged();

    QString message =
        QStringLiteral("新增 %1 人，更新 %2 人。").arg(added).arg(updated);
    if (skipped > 0) {
        message += QStringLiteral("\n另有 %1 人缺少英文简写被跳过：%2")
                       .arg(skipped)
                       .arg(skippedNames.join(QStringLiteral("、")));
    }
    setStatus(message);
    QMessageBox::information(this, QStringLiteral("导入完成"), message);
}

// 导出到统一名单：按英文简写匹配已有成员，缺失时新建
void QuantifyRosterPage::onExportSharedRoster() {
    if (!m_cr) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("未加载班级数据。"));
        return;
    }
    commitFromTable();

    rt::Roster roster;
    QList<rt::Roster> rosters;
    rt::RosterStore::loadAll(rosters);

    QString defaultName = rosters.isEmpty() ? QStringLiteral("统一名单")
                                            : rosters.first().name;
    QStringList names;
    for (const rt::Roster &r : rosters)
        names.append(r.name);
    if (names.isEmpty())
        names.append(defaultName);
    int defaultIndex = names.indexOf(defaultName);
    if (defaultIndex < 0) {
        names.prepend(defaultName);
        defaultIndex = 0;
    }
    bool ok = false;
    const QString target =
        QInputDialog::getItem(this, QStringLiteral("导出到统一名单"),
                              QStringLiteral("目标名单（可选已有或输入新名称）："),
                              names, defaultIndex, true, &ok)
            .trimmed();
    if (!ok || target.isEmpty())
        return;

    const bool exists = rt::findRosterByName(rosters, target) != nullptr;
    if (exists)
        roster = *rt::findRosterByName(rosters, target);
    else {
        roster.id = rt::RosterStore::newRosterId(rosters);
        roster.name = target;
    }

    // 一人可属于多个小组；导出时只取「主小组」= 组名必须为 group*（group1、group2…），
    // 按编号顺序第一个包含该学生的小组，保证每次导出结果一致。
    QStringList groupKeys;
    {
        QRegularExpression re(QStringLiteral("^group(\\d+)$"),
                              QRegularExpression::CaseInsensitiveOption);
        QList<QPair<int, QString>> ordered;
        for (const QString &key : m_cr->groups.keys()) {
            const QRegularExpressionMatch m = re.match(key);
            if (m.hasMatch())
                ordered.append({m.captured(1).toInt(), key});
        }
        std::sort(ordered.begin(), ordered.end(),
                  [](const QPair<int, QString> &a,
                     const QPair<int, QString> &b) {
                      return a.first != b.first ? a.first < b.first
                                                : a.second < b.second;
                  });
        for (const auto &pair : ordered)
            groupKeys.append(pair.second);
        // 没有符合 group* 命名的分组时，退回所有分组（仅排除「全部」）
        if (groupKeys.isEmpty()) {
            groupKeys = m_cr->groups.keys();
            groupKeys.removeAll(QStringLiteral("ALL"));
            groupKeys.sort();
        }
    }
    QHash<QString, QString> groupByStudent;
    for (const QString &key : groupKeys) {
        const auto git = m_cr->groups.constFind(key);
        if (git == m_cr->groups.constEnd())
            continue;
        const GroupRecord &gr = git.value();
        // 规范小组编号：优先取 groupN 的 N，否则对显示名归一化。
        static const QRegularExpression reGroupNum(
            QStringLiteral("^group(\\d+)$"),
            QRegularExpression::CaseInsensitiveOption);
        const QRegularExpressionMatch gm = reGroupNum.match(key);
        const QString groupKey =
            gm.hasMatch()
                ? QString::number(gm.captured(1).toLongLong())
                : normalizeGroupKey(gr.name_ch.trimmed().isEmpty() ? key
                                                                   : gr.name_ch);
        for (const QString &member : gr.members) {
            const QString en = member.trimmed();
            // 先到先得：已有主小组的不再覆盖
            if (!en.isEmpty() && !groupByStudent.contains(en))
                groupByStudent.insert(en, groupKey);
        }
    }

    int exported = 0;
    for (auto it = m_cr->students.constBegin();
         it != m_cr->students.constEnd(); ++it) {
        const QString en = it.key().trimmed();
        const QString zh = it.value().name_ch.trimmed();
        if (en.isEmpty() && zh.isEmpty())
            continue;

        rt::RosterMember *member = nullptr;
        if (!en.isEmpty()) {
            for (rt::RosterMember &m : roster.members)
                if (m.enName == en) {
                    member = &m;
                    break;
                }
        }
        if (!member) {
            rt::RosterMember m;
            m.id = rt::RosterStore::newMemberId(roster);
            m.enName = en;
            roster.members.append(m);
            member = &roster.members.last();
        }
        if (!en.isEmpty())
            member->enName = en;
        if (!zh.isEmpty())
            member->zhName = zh;
        // 携带小组信息（ClassPoints 中该学生所属组的显示名）
        const QString group = groupByStudent.value(en);
        if (!group.isEmpty())
            member->group = group;
        ++exported;
    }

    if (exists) {
        if (rt::Roster *dst = rt::findRosterByName(rosters, target))
            *dst = roster;
    } else {
        rosters.append(roster);
    }

    if (!rt::RosterStore::saveAll(rosters)) {
        QMessageBox::warning(this, QStringLiteral("导出失败"),
                             QStringLiteral("无法写入统一名单文件：%1")
                                 .arg(rt::RosterStore::sharedRostersFilePath()));
        return;
    }
    setStatus(QStringLiteral("已导出 %1 人到名单“%2”").arg(exported).arg(target));
    QMessageBox::information(
        this, QStringLiteral("导出完成"),
        QStringLiteral("已导出 %1 人到名单“%2”。").arg(exported).arg(target));
}

void QuantifyRosterPage::setStatus(const QString &text) {
    m_status->setText(text);
}
