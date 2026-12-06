/**
 * @file quantifyruleeditor.cpp
 * @brief 规则文件可视化编辑页实现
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
#include "quantifyruleeditor.h"

#include <QAction>
#include <QBrush>
#include <QColor>
#include <QCursor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QStringList>
#include <QVBoxLayout>

#include "classrecord.h"
#include "nativerule.h"
#include "quantify.h"
#include "quantifyrulelineeditor.h"

using namespace Quantify;
using namespace Quantify::Consts;

QuantifyRuleEditor::QuantifyRuleEditor(QWidget *parent) : QWidget(parent) {
    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(0, 8, 0, 0);
    root->setSpacing(12);

    // ---------- 左侧：规则文件列表 ----------
    auto *leftBox = new QGroupBox(QStringLiteral("规则文件"), this);
    auto *leftLayout = new QVBoxLayout(leftBox);
    m_ruleList = new QListWidget(leftBox);
    leftLayout->addWidget(m_ruleList);
    auto *btnRow = new QHBoxLayout;
    auto *newBtn = new QPushButton(QStringLiteral("新建规则"), leftBox);
    newBtn->setObjectName(QStringLiteral("btnNewRule"));
    auto *copyRuleBtn = new QPushButton(QStringLiteral("复制规则"), leftBox);
    copyRuleBtn->setObjectName(QStringLiteral("btnCopyRule"));
    auto *delBtn = new QPushButton(QStringLiteral("删除规则"), leftBox);
    delBtn->setObjectName(QStringLiteral("btnDeleteRule"));
    auto *reloadBtn = new QPushButton(QStringLiteral("重新加载"), leftBox);
    btnRow->addWidget(newBtn);
    btnRow->addWidget(copyRuleBtn);
    btnRow->addWidget(delBtn);
    btnRow->addWidget(reloadBtn);
    leftLayout->addLayout(btnRow);
    root->addWidget(leftBox, 1);

    // ---------- 右侧：规则编辑区 ----------
    auto *rightBox = new QGroupBox(QStringLiteral("规则内容"), this);
    auto *rightOuter = new QVBoxLayout(rightBox);
    rightOuter->setContentsMargins(0, 0, 0, 0);
    // 编辑区内容可能高于窗口，用滚动区域承载，避免列表被压到只能显示几行。
    auto *scroll = new QScrollArea(rightBox);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget(scroll);
    auto *rightLayout = new QVBoxLayout(content);
    rightLayout->setContentsMargins(9, 9, 9, 9);
    scroll->setWidget(content);
    rightOuter->addWidget(scroll);

    m_engineLabel = new QLabel(rightBox);
    m_engineLabel->setWordWrap(true);
    m_engineLabel->setStyleSheet(QStringLiteral("color:#c0392b;"));
    m_engineLabel->hide();
    rightLayout->addWidget(m_engineLabel);

    auto *form = new QFormLayout;
    m_reasonEdit = new QLineEdit(rightBox);
    m_reasonEdit->setPlaceholderText(
        QStringLiteral("英文名（不能含空格，文件名即为此名）"));
    form->addRow(QStringLiteral("英文名"), m_reasonEdit);
    m_reasonChEdit = new QLineEdit(rightBox);
    m_reasonChEdit->setPlaceholderText(QStringLiteral("中文名（不能含空格）"));
    form->addRow(QStringLiteral("中文名"), m_reasonChEdit);
    rightLayout->addLayout(form);

    auto *hint = new QLabel(
        QStringLiteral("每条规则解析为「条件 ⇒ 动作」；点击“添加规则”可视化编辑，"
                       "双击已有规则可修改。留空表示该周期不执行任何规则。"),
        rightBox);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#666;"));
    rightLayout->addWidget(hint);

    rightLayout->addWidget(buildPeriodBox(QStringLiteral("每日规则"), &m_dailyList));
    rightLayout->addWidget(buildPeriodBox(QStringLiteral("每周规则"), &m_weeklyList));
    rightLayout->addWidget(buildPeriodBox(QStringLiteral("每学期规则"), &m_termlyList));
    rightLayout->addStretch(1);

    auto *saveRow = new QHBoxLayout;
    saveRow->addStretch(1);
    auto *saveBtn = new QPushButton(QStringLiteral("保存规则"), rightBox);
    saveBtn->setObjectName(QStringLiteral("btnSaveRule"));
    saveBtn->setStyleSheet(QStringLiteral(
        "QPushButton{background:#0078d4;color:white;border:none;border-radius:6px;"
        "padding:7px 18px;font-weight:bold;}QPushButton:hover{background:#006cbe;}"));
    saveRow->addWidget(saveBtn);
    rightLayout->addLayout(saveRow);

    m_status = new QLabel(rightBox);
    m_status->setStyleSheet(QStringLiteral("color:#666;"));
    rightLayout->addWidget(m_status);

    root->addWidget(rightBox, 2);

    connect(m_ruleList, &QListWidget::itemSelectionChanged, this,
            &QuantifyRuleEditor::onRuleSelected);
    connect(newBtn, &QPushButton::clicked, this, &QuantifyRuleEditor::onNewRule);
    connect(copyRuleBtn, &QPushButton::clicked, this,
            &QuantifyRuleEditor::onCopyRule);
    connect(delBtn, &QPushButton::clicked, this,
            &QuantifyRuleEditor::onDeleteRule);
    connect(reloadBtn, &QPushButton::clicked, this, [this]() {
        reloadRules();
        setStatus(QStringLiteral("规则列表已刷新"), false);
    });
    connect(saveBtn, &QPushButton::clicked, this,
            &QuantifyRuleEditor::onSaveRule);

    clearEditor(true);
    setStatus(QStringLiteral("新建规则或选择左侧已有规则"), false);
}

QWidget *QuantifyRuleEditor::buildPeriodBox(const QString &title,
                                            QListWidget **list) {
    auto *box = new QGroupBox(title, this);
    auto *layout = new QVBoxLayout(box);

    auto *ruleList = new QListWidget(box);
    ruleList->setAlternatingRowColors(true);
    ruleList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    ruleList->setToolTip(QStringLiteral("双击规则行可编辑"));
    layout->addWidget(ruleList);

    auto *btnRow = new QHBoxLayout;
    auto *addBtn = new QPushButton(QStringLiteral("添加规则"), box);
    auto *editBtn = new QPushButton(QStringLiteral("编辑"), box);
    auto *copyBtn = new QPushButton(QStringLiteral("复制整块到…"), box);
    copyBtn->setToolTip(QStringLiteral(
        "把本周期内的全部规则作为一个整体复制到另一个周期"));
    auto *delBtn = new QPushButton(QStringLiteral("删除"), box);
    for (QPushButton *btn : {addBtn, editBtn, copyBtn, delBtn}) {
        btn->setProperty("ruleOp", true);
        btnRow->addWidget(btn);
    }
    // 保证按钮宽度足以完整显示文案。
    for (QPushButton *btn : {addBtn, editBtn, copyBtn, delBtn})
        btn->setMinimumWidth(btn->sizeHint().width());
    btnRow->addStretch(1);
    layout->addLayout(btnRow);

    connect(addBtn, &QPushButton::clicked, this,
            [this, ruleList]() { addLinesToList(ruleList); });
    connect(editBtn, &QPushButton::clicked, this,
            [this, ruleList]() { editRuleLine(ruleList); });
    connect(copyBtn, &QPushButton::clicked, this,
            [this, ruleList]() { copyLinesToOtherPeriod(ruleList); });
    connect(delBtn, &QPushButton::clicked, this,
            [this, ruleList]() { removeSelectedLines(ruleList); });
    connect(ruleList, &QListWidget::itemDoubleClicked, this,
            [this, ruleList](QListWidgetItem *) { editRuleLine(ruleList); });

    *list = ruleList;
    return box;
}

void QuantifyRuleEditor::initialize(ClassRecord *cr, we::WMetaDocument *doc) {
    m_cr = cr;
    m_doc = doc;
    reloadRules();
}

QString QuantifyRuleEditor::ruleDirPath() const {
    if (!m_doc)
        return QString();
    return Quantify::getTermDir(m_doc).filePath(DirRule);
}

bool QuantifyRuleEditor::isEngineNative() const {
    if (!m_doc)
        return false;
    return m_doc->value(VarEngine).toString() != QStringLiteral("js");
}

bool QuantifyRuleEditor::isCustomLocked() const {
    return !m_newRule && m_originalReason == QStringLiteral("custom");
}

void QuantifyRuleEditor::reloadRules() {
    updateEngineState();
    const QString keep = m_originalReason;
    refreshRuleList(m_newRule ? QString() : keep);
}

void QuantifyRuleEditor::updateEngineState() {
    if (!m_engineLabel)
        return;
    const bool editable = isEngineNative();
    const bool ruleEditable = editable && !isCustomLocked();
    m_engineLabel->setVisible(!editable);
    if (!editable) {
        m_engineLabel->setText(QStringLiteral(
            "当前规则引擎为 js，规则文件是脚本代码，无法在界面中按块编辑。"));
    }
    if (auto *btn = findChild<QPushButton *>(QStringLiteral("btnSaveRule")))
        btn->setEnabled(ruleEditable);
    if (auto *btn = findChild<QPushButton *>(QStringLiteral("btnNewRule")))
        btn->setEnabled(editable);
    if (auto *btn = findChild<QPushButton *>(QStringLiteral("btnCopyRule")))
        btn->setEnabled(editable && !m_newRule && !m_originalReason.isEmpty());
    if (auto *btn = findChild<QPushButton *>(QStringLiteral("btnDeleteRule")))
        btn->setEnabled(editable && !m_newRule && !m_originalReason.isEmpty() &&
                        !isCustomLocked());
    m_reasonEdit->setEnabled(ruleEditable);
    m_reasonChEdit->setEnabled(ruleEditable);
    const QList<QPushButton *> ops = findChildren<QPushButton *>();
    for (QPushButton *btn : ops) {
        if (btn->property("ruleOp").toBool())
            btn->setEnabled(ruleEditable);
    }
}

void QuantifyRuleEditor::refreshRuleList(const QString &selectReason) {
    if (!m_ruleList)
        return;
    m_loading = true;
    m_ruleList->clear();

    const QDir dir(ruleDirPath());
    const QStringList files =
        dir.entryList(QStringList() << QStringLiteral("*.rule"), QDir::Files,
                      QDir::Name);
    for (const QString &fileName : files) {
        const QString base = QFileInfo(fileName).baseName();
        QString display = base;
        QFile file(dir.absoluteFilePath(fileName));
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QString firstLine = QString::fromUtf8(file.readLine());
            firstLine.remove(QChar(0xFEFF));
            file.close();
            const QStringList parts = firstLine.trimmed().split(' ', Qt::SkipEmptyParts);
            if (parts.size() >= 2)
                display = QStringLiteral("%1 (%2)").arg(parts.value(1), base);
        }
        auto *item = new QListWidgetItem(display, m_ruleList);
        item->setData(Qt::UserRole, base);
    }
    m_loading = false;

    if (!selectReason.isEmpty()) {
        for (int i = 0; i < m_ruleList->count(); ++i) {
            if (m_ruleList->item(i)->data(Qt::UserRole).toString() ==
                selectReason) {
                m_ruleList->setCurrentRow(i);
                return;
            }
        }
    }

    if (selectReason.isEmpty())
        m_ruleList->clearSelection();
    updateButtons();
}

void QuantifyRuleEditor::onRuleSelected() {
    if (m_loading)
        return;
    auto *item = m_ruleList->currentItem();
    if (!item)
        return;
    loadRuleFile(item->data(Qt::UserRole).toString());
}

void QuantifyRuleEditor::loadRuleFile(const QString &reason) {
    const QString path =
        QDir(ruleDirPath()).absoluteFilePath(reason + QStringLiteral(".rule"));
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        setStatus(QStringLiteral("无法读取规则文件：%1").arg(path), true);
        return;
    }
    QString content = QString::fromUtf8(file.readAll());
    file.close();
    content.remove(QChar(0xFEFF));

    const QStringList lines = content.split('\n', Qt::SkipEmptyParts);
    QString firstLine = lines.value(0).trimmed();
    const QStringList parts = firstLine.split(' ', Qt::SkipEmptyParts);

    QString reasonKey = parts.value(0, reason);
    QString reasonCh = parts.value(1, reasonKey);

    QStringList groups[3];
    int idx = 1;
    if (idx < lines.size() && lines.at(idx).trimmed() == QStringLiteral("-"))
        ++idx;
    int group = 0;
    while (idx < lines.size() && group < 3) {
        const QString line = lines.at(idx).trimmed();
        if (line == QStringLiteral("-")) {
            ++group;
        } else if (!line.isEmpty()) {
            groups[group].append(line);
        }
        ++idx;
    }

    m_loading = true;
    m_newRule = false;
    m_originalReason = reason;
    m_reasonEdit->setText(reasonKey);
    m_reasonChEdit->setText(reasonCh);
    setListLines(m_dailyList, groups[0]);
    setListLines(m_weeklyList, groups[1]);
    setListLines(m_termlyList, groups[2]);
    // custom 为记录格式中的保留名，禁止改名，且整个规则不允许在界面中编辑。
    const bool lockName = (reasonKey == QStringLiteral("custom"));
    m_reasonEdit->setReadOnly(lockName);
    m_reasonChEdit->setReadOnly(lockName);
    m_loading = false;

    updateButtons();
    setStatus(lockName
                  ? QStringLiteral("custom 为内置保留规则，内容固定，不可在界面中编辑")
                  : QStringLiteral("正在编辑规则 %1").arg(reason),
              false);
}

void QuantifyRuleEditor::clearEditor(bool isNew) {
    m_loading = true;
    m_newRule = isNew;
    m_originalReason.clear();
    m_reasonEdit->clear();
    m_reasonEdit->setReadOnly(false);
    m_reasonChEdit->clear();
    m_reasonChEdit->setReadOnly(false);
    setListLines(m_dailyList, {});
    setListLines(m_weeklyList, {});
    setListLines(m_termlyList, {});
    m_loading = false;
    updateButtons();
}

void QuantifyRuleEditor::updateButtons() {
    const bool editable = isEngineNative();
    const bool ruleEditable = editable && !isCustomLocked();
    if (auto *btn = findChild<QPushButton *>(QStringLiteral("btnSaveRule")))
        btn->setEnabled(ruleEditable);
    if (auto *btn = findChild<QPushButton *>(QStringLiteral("btnCopyRule")))
        btn->setEnabled(editable && !m_newRule && !m_originalReason.isEmpty());
    if (auto *btn = findChild<QPushButton *>(QStringLiteral("btnDeleteRule")))
        btn->setEnabled(editable && !m_newRule && !m_originalReason.isEmpty() &&
                        !isCustomLocked());
    if (m_reasonEdit)
        m_reasonEdit->setEnabled(ruleEditable);
    if (m_reasonChEdit)
        m_reasonChEdit->setEnabled(ruleEditable);
    const QList<QPushButton *> ops = findChildren<QPushButton *>();
    for (QPushButton *btn : ops) {
        if (btn->property("ruleOp").toBool())
            btn->setEnabled(ruleEditable);
    }
}

void QuantifyRuleEditor::onNewRule() {
    m_ruleList->clearSelection();
    clearEditor(true);
    m_reasonEdit->setFocus();
    setStatus(QStringLiteral("填写英文名与中文名，再添加各周期规则后保存"), false);
}

void QuantifyRuleEditor::onDeleteRule() {
    if (isCustomLocked()) {
        setStatus(QStringLiteral("custom 为内置保留规则，不能删除"), true);
        return;
    }
    if (m_newRule || m_originalReason.isEmpty())
        return;
    if (QMessageBox::question(
            this, QStringLiteral("删除规则"),
            QStringLiteral("确定删除规则 %1 吗？\n引用该规则的记录将无法计算。")
                .arg(m_originalReason)) != QMessageBox::Yes)
        return;

    const QString path = QDir(ruleDirPath())
                             .absoluteFilePath(m_originalReason +
                                               QStringLiteral(".rule"));
    if (!QFile::remove(path)) {
        setStatus(QStringLiteral("删除失败：%1").arg(path), true);
        return;
    }
    clearEditor(true);
    refreshRuleList();
    if (m_cr)
        m_cr->refresh();
    emit ruleSaved();
    setStatus(QStringLiteral("规则已删除"), false);
}

QStringList QuantifyRuleEditor::listLines(const QListWidget *list) {
    QStringList out;
    if (!list)
        return out;
    for (int i = 0; i < list->count(); ++i)
        out.append(list->item(i)->data(Qt::UserRole).toString().trimmed());
    return out;
}

void QuantifyRuleEditor::setListLines(QListWidget *list,
                                      const QStringList &lines) {
    if (!list)
        return;
    list->clear();
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty())
            continue;
        QuantifyRuleLine parsed;
        const bool ok = QuantifyRuleLineDialog::parse(line, &parsed);
        auto *item = new QListWidgetItem(
            ok ? QuantifyRuleLineDialog::prettyText(line)
               : QStringLiteral("⚠ 无法解析：%1").arg(line),
            list);
        if (!ok)
            item->setForeground(QBrush(QColor(0xC0392B)));
        item->setToolTip(QStringLiteral("文件写法：%1").arg(line));
        item->setData(Qt::UserRole, line);
    }
    refreshListHeights();
}

void QuantifyRuleEditor::refreshListHeights() {
    for (QListWidget *list : {m_dailyList, m_weeklyList, m_termlyList}) {
        if (!list)
            continue;
        int rowHeight = list->count() > 0 ? list->sizeHintForRow(0) : 0;
        if (rowHeight <= 0)
            rowHeight = list->fontMetrics().height() + 6;
        const int rows = qMax(1, list->count());
        list->setFixedHeight(rowHeight * rows + 2 * list->frameWidth() + 4);
    }
}

void QuantifyRuleEditor::addLinesToList(QListWidget *list) {
    if (!list || !isEngineNative())
        return;
    QuantifyRuleLineDialog dialog(QStringLiteral("t1>0:s1+1"), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString line = dialog.line().trimmed();
    if (line.isEmpty())
        return;
    auto *item = new QListWidgetItem(QuantifyRuleLineDialog::prettyText(line), list);
    item->setToolTip(QStringLiteral("文件写法：%1").arg(line));
    item->setData(Qt::UserRole, line);
    list->setCurrentItem(item);
    refreshListHeights();
    setStatus(QStringLiteral("已添加 1 条规则（尚未保存）"), false);
}

void QuantifyRuleEditor::editRuleLine(QListWidget *list) {
    if (!list || !isEngineNative())
        return;
    auto *item = list->currentItem();
    if (!item)
        return;
    const QString raw = item->data(Qt::UserRole).toString();

    QuantifyRuleLine parsed;
    if (!QuantifyRuleLineDialog::parse(raw, &parsed)) {
        // 无法结构化解析的行退化为原文编辑，避免信息丢失。
        bool ok = false;
        const QString text = QInputDialog::getMultiLineText(
            this, QStringLiteral("编辑原始规则行"),
            QStringLiteral("该行无法按「条件:动作」解析，可直接修改原文："), raw,
            &ok);
        if (!ok)
            return;
        const QString line = text.trimmed();
        if (line.isEmpty())
            return;
        item->setText(QuantifyRuleLineDialog::prettyText(line));
        item->setToolTip(QStringLiteral("文件写法：%1").arg(line));
        item->setData(Qt::UserRole, line);
        setStatus(QStringLiteral("规则行已修改（尚未保存）"), false);
        return;
    }

    QuantifyRuleLineDialog dialog(raw, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString line = dialog.line().trimmed();
    item->setText(QuantifyRuleLineDialog::prettyText(line));
    item->setToolTip(QStringLiteral("文件写法：%1").arg(line));
    item->setData(Qt::UserRole, line);
    setStatus(QStringLiteral("规则行已修改（尚未保存）"), false);
}

void QuantifyRuleEditor::removeSelectedLines(QListWidget *list) {
    if (!list || !isEngineNative())
        return;
    const QList<QListWidgetItem *> selected = list->selectedItems();
    if (selected.isEmpty())
        return;
    if (QMessageBox::question(
            this, QStringLiteral("删除规则行"),
            QStringLiteral("确定删除选中的 %1 条规则吗？").arg(selected.size())) !=
        QMessageBox::Yes)
        return;
    for (QListWidgetItem *item : selected)
        delete list->takeItem(list->row(item));
    refreshListHeights();
    setStatus(QStringLiteral("已删除 %1 条规则（尚未保存）").arg(selected.size()),
              false);
}

QString QuantifyRuleEditor::composeRuleText() const {
    auto section = [](QListWidget *list) {
        QStringList lines;
        const QStringList raw = listLines(list);
        for (const QString &line : raw) {
            if (!line.isEmpty())
                lines.append(line);
        }
        return lines;
    };

    QStringList out;
    out.append(QStringLiteral("%1 %2")
                   .arg(m_reasonEdit->text().trimmed(),
                        m_reasonChEdit->text().trimmed()));
    out.append(QStringLiteral("-"));
    out.append(section(m_dailyList));
    out.append(QStringLiteral("-"));
    out.append(section(m_weeklyList));
    out.append(QStringLiteral("-"));
    out.append(section(m_termlyList));
    return out.join('\n') + '\n';
}

void QuantifyRuleEditor::onCopyRule() {
    if (!isEngineNative() || m_newRule || m_originalReason.isEmpty())
        return;

    QDir dir(ruleDirPath());
    const auto fileExists = [&dir](const QString &name) {
        return QFile::exists(dir.absoluteFilePath(name + QStringLiteral(".rule")));
    };

    const QString baseReason = m_reasonEdit->text().trimmed().isEmpty()
                                   ? m_originalReason
                                   : m_reasonEdit->text().trimmed();
    QString suggestedReason = baseReason + QStringLiteral("_copy");
    int suffix = 1;
    while (fileExists(suggestedReason))
        suggestedReason = baseReason + QStringLiteral("_copy%1").arg(++suffix);

    bool ok = false;
    QString newReason = QInputDialog::getText(
        this, QStringLiteral("复制规则"),
        QStringLiteral("新规则的英文名（字母/数字/短横线/下划线）："),
        QLineEdit::Normal, suggestedReason, &ok);
    newReason = newReason.trimmed();
    if (!ok)
        return;
    if (newReason.isEmpty()) {
        setStatus(QStringLiteral("英文名不能为空"), true);
        return;
    }
    if (!QRegularExpression(QStringLiteral("^[A-Za-z0-9_-]+$"))
             .match(newReason)
             .hasMatch()) {
        setStatus(QStringLiteral("英文名只能包含字母、数字和短横线、下划线"),
                  true);
        return;
    }
    if (newReason == QStringLiteral("custom")) {
        setStatus(QStringLiteral("custom 为保留规则名，不能用于副本"), true);
        return;
    }
    if (fileExists(newReason)) {
        setStatus(QStringLiteral("规则 %1 已存在").arg(newReason), true);
        return;
    }

    const QString baseCh = m_reasonChEdit->text().trimmed();
    QString newCh = QInputDialog::getText(
        this, QStringLiteral("复制规则"),
        QStringLiteral("新规则的中文名（不能含空格）："), QLineEdit::Normal,
        (baseCh.isEmpty() ? newReason : baseCh) + QStringLiteral("副本"), &ok);
    newCh = newCh.trimmed();
    if (!ok)
        return;
    if (newCh.isEmpty()) {
        setStatus(QStringLiteral("中文名不能为空（插件读取规则时需要）"), true);
        return;
    }
    if (newCh.contains(' ')) {
        setStatus(QStringLiteral("中文名不能包含空格（插件只读取第一个字段）"),
                  true);
        return;
    }

    // 复制当前编辑区内容（含尚未保存的改动），只替换首行名称。
    QStringList perLine[3];
    perLine[0] = listLines(m_dailyList);
    perLine[1] = listLines(m_weeklyList);
    perLine[2] = listLines(m_termlyList);
    QStringList out;
    out.append(QStringLiteral("%1 %2").arg(newReason, newCh));
    out.append(QStringLiteral("-"));
    for (int i = 0; i < 3; ++i) {
        if (i > 0)
            out.append(QStringLiteral("-"));
        const QStringList lines = perLine[i];
        for (const QString &line : lines) {
            if (!line.isEmpty())
                out.append(line);
        }
    }
    const QString content = out.join('\n') + '\n';

    const CheckResult check = NativeRule::isRuleValid(content);
    if (!check.success) {
        setStatus(check.info, true);
        return;
    }

    if (!dir.exists() && !QDir().mkpath(dir.absolutePath())) {
        setStatus(QStringLiteral("无法创建规则目录"), true);
        return;
    }
    const QString path =
        dir.absoluteFilePath(newReason + QStringLiteral(".rule"));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setStatus(QStringLiteral("无法写入规则文件：%1").arg(path), true);
        return;
    }
    file.write(content.toUtf8());
    file.close();

    refreshRuleList(newReason);
    if (m_cr)
        m_cr->refresh();
    emit ruleSaved();
    setStatus(QStringLiteral("已复制为规则 %1").arg(newReason), false);
}

int QuantifyRuleEditor::periodIndexOf(const QListWidget *list) const {
    if (list == m_dailyList)
        return 0;
    if (list == m_weeklyList)
        return 1;
    if (list == m_termlyList)
        return 2;
    return -1;
}

QListWidget *QuantifyRuleEditor::periodListAt(int index) const {
    switch (index) {
    case 0:
        return m_dailyList;
    case 1:
        return m_weeklyList;
    case 2:
        return m_termlyList;
    default:
        return nullptr;
    }
}

void QuantifyRuleEditor::copyLinesToOtherPeriod(QListWidget *source) {
    if (!source || !isEngineNative())
        return;
    const int srcIndex = periodIndexOf(source);
    if (srcIndex < 0)
        return;
    // 「复制到」针对整个周期块，不依赖选中项。
    const QStringList sourceLines = listLines(source);
    if (sourceLines.isEmpty()) {
        setStatus(QStringLiteral("当前周期没有可复制的规则"), true);
        return;
    }

    const QStringList periodNames = {QStringLiteral("每日规则"),
                                     QStringLiteral("每周规则"),
                                     QStringLiteral("每学期规则")};
    QMenu menu(this);
    QAction *actions[3] = {nullptr, nullptr, nullptr};
    for (int i = 0; i < 3; ++i) {
        actions[i] = menu.addAction(QStringLiteral("复制到 %1").arg(periodNames.at(i)));
        actions[i]->setEnabled(i != srcIndex);
    }
    QAction *chosen = menu.exec(QCursor::pos());
    if (!chosen)
        return;
    int dstIndex = -1;
    for (int i = 0; i < 3; ++i) {
        if (actions[i] == chosen)
            dstIndex = i;
    }
    if (dstIndex < 0 || dstIndex == srcIndex)
        return;
    QListWidget *target = periodListAt(dstIndex);
    if (!target)
        return;

    // 整块复制会覆盖目标周期的现有规则，先确认避免误丢内容。
    const QStringList existing = listLines(target);
    if (!existing.isEmpty()) {
        if (QMessageBox::question(
                this, QStringLiteral("复制整块规则"),
                QStringLiteral("「%1」已有 %2 条规则，复制将用「%3」的 %4 条规则"
                               "覆盖，是否继续？")
                    .arg(periodNames.at(dstIndex))
                    .arg(existing.size())
                    .arg(periodNames.at(srcIndex))
                    .arg(sourceLines.size())) != QMessageBox::Yes)
            return;
    }

    setListLines(target, sourceLines);
    setStatus(QStringLiteral("已将「%1」的 %2 条规则整块复制到「%3」（尚未保存）")
                  .arg(periodNames.at(srcIndex))
                  .arg(sourceLines.size())
                  .arg(periodNames.at(dstIndex)),
              false);
}

void QuantifyRuleEditor::onSaveRule() {
    if (!m_doc) {
        setStatus(QStringLiteral("配置未加载，无法保存"), true);
        return;
    }
    if (!isEngineNative()) {
        setStatus(QStringLiteral("js 引擎的规则不能在界面中编辑"), true);
        return;
    }
    if (isCustomLocked()) {
        setStatus(QStringLiteral("custom 为内置保留规则，不能在界面中编辑"),
                  true);
        return;
    }

    const QString reason = m_reasonEdit->text().trimmed();
    const QString reasonCh = m_reasonChEdit->text().trimmed();

    if (reason.isEmpty()) {
        setStatus(QStringLiteral("英文名不能为空"), true);
        return;
    }
    if (!QRegularExpression(QStringLiteral("^[A-Za-z0-9_-]+$")).match(reason).hasMatch()) {
        setStatus(QStringLiteral("英文名只能包含字母、数字和短横线、下划线"), true);   
        return;
    }
    if (reason == QStringLiteral("custom")) {
        setStatus(QStringLiteral("custom 为记录格式中的保留名，不能用于新规则"), true);
        return;
    }
    if (reasonCh.isEmpty()) {
        setStatus(QStringLiteral("中文名不能为空（插件读取规则时需要）"), true);
        return;
    }
    if (reasonCh.contains(' ')) {
        setStatus(QStringLiteral("中文名不能包含空格（插件只读取第一个字段）"), true);
        return;
    }

    // 保存前逐行校验，避免不可解析的规则被写入文件。
    const QListWidget *lists[3] = {m_dailyList, m_weeklyList, m_termlyList};
    for (const QListWidget *list : lists) {
        for (const QString &line : listLines(list)) {
            QuantifyRuleLine parsed;
            if (!QuantifyRuleLineDialog::parse(line, &parsed)) {
                setStatus(QStringLiteral("规则行格式错误：%1").arg(line), true);
                return;
            }
        }
    }

    const QString content = composeRuleText();
    const CheckResult check = NativeRule::isRuleValid(content);
    if (!check.success) {
        setStatus(check.info, true);
        return;
    }

    QDir dir(ruleDirPath());
    if (!dir.exists() && !QDir().mkpath(dir.absolutePath())) {
        setStatus(QStringLiteral("无法创建规则目录"), true);
        return;
    }

    const QString path = dir.absoluteFilePath(reason + QStringLiteral(".rule"));
    if (reason != m_originalReason && QFile::exists(path)) {
        setStatus(QStringLiteral("规则 %1 已存在").arg(reason), true);
        return;
    }

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setStatus(QStringLiteral("无法写入规则文件：%1").arg(path), true);
        return;
    }
    file.write(content.toUtf8());
    file.close();

    // 改名时删除旧文件
    if (!m_originalReason.isEmpty() && m_originalReason != reason) {
        QFile::remove(dir.absoluteFilePath(m_originalReason +
                                           QStringLiteral(".rule")));
    }

    m_newRule = false;
    m_originalReason = reason;
    m_reasonEdit->setReadOnly(false);
    refreshRuleList(reason);
    if (m_cr)
        m_cr->refresh();
    emit ruleSaved();
    setStatus(QStringLiteral("规则 %1 已保存").arg(reason), false);
}

void QuantifyRuleEditor::setStatus(const QString &text, bool error) {
    if (!m_status)
        return;
    m_status->setText(text);
    m_status->setStyleSheet(
        error ? QStringLiteral("color:#c0392b;") : QStringLiteral("color:#666;"));
}
