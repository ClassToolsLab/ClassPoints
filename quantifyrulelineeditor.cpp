/**
 * @file quantifyrulelineeditor.cpp
 * @brief native 规则单行解析与可视化编辑对话框实现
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
#include "quantifyrulelineeditor.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {

const QStringList kConditionVars = {QStringLiteral("t1"), QStringLiteral("t2"),
                                    QStringLiteral("t3"), QStringLiteral("s1"),
                                    QStringLiteral("s2"), QStringLiteral("s3")};

const QStringList kActionVars = {QStringLiteral("t"),  QStringLiteral("s"),
                                 QStringLiteral("t1"), QStringLiteral("t2"),
                                 QStringLiteral("t3"), QStringLiteral("s1"),
                                 QStringLiteral("s2"), QStringLiteral("s3")};

QString varLabel(const QString &var) {
    if (var == QStringLiteral("t"))
        return QStringLiteral("t 全部次数(t1+t2+t3)");
    if (var == QStringLiteral("s"))
        return QStringLiteral("s 全部分数(s1+s2+s3)");
    if (var == QStringLiteral("t1"))
        return QStringLiteral("t1 当日次数");
    if (var == QStringLiteral("t2"))
        return QStringLiteral("t2 本周次数");
    if (var == QStringLiteral("t3"))
        return QStringLiteral("t3 学期次数");
    if (var == QStringLiteral("s1"))
        return QStringLiteral("s1 当日分数");
    if (var == QStringLiteral("s2"))
        return QStringLiteral("s2 本周分数");
    if (var == QStringLiteral("s3"))
        return QStringLiteral("s3 学期分数");
    return var;
}

void addVarItems(QComboBox *combo, const QStringList &vars) {
    for (const QString &var : vars)
        combo->addItem(varLabel(var), var);
}

void selectVar(QComboBox *combo, const QString &var) {
    const int index = combo->findData(var);
    combo->setCurrentIndex(index >= 0 ? index : 0);
}

QString compactNumber(double value) {
    QString text = QString::number(value, 'f', 2);
    while (text.endsWith('0'))
        text.chop(1);
    if (text.endsWith('.'))
        text.chop(1);
    return text;
}

} // namespace

bool QuantifyRuleLineDialog::isVariableName(const QString &var) {
    if (var.length() == 1)
        return var[0] == QLatin1Char('t') || var[0] == QLatin1Char('s');
    if (var.length() != 2)
        return false;
    return (var[0] == QLatin1Char('t') || var[0] == QLatin1Char('s')) &&
           (var[1] == QLatin1Char('1') || var[1] == QLatin1Char('2') ||
            var[1] == QLatin1Char('3'));
}

bool QuantifyRuleLineDialog::parse(const QString &text, QuantifyRuleLine *out) {
    if (!out)
        return false;
    QuantifyRuleLine line;
    const QString src = text.trimmed();
    const int colon = src.indexOf(QLatin1Char(':'));
    if (colon < 0)
        return false;

    const QString condPart = src.left(colon).trimmed();
    const QString actPart = src.mid(colon + 1).trimmed();

    // ---- 条件：按 & / | 切分，并记录连接符 ----
    if (!condPart.isEmpty()) {
        QStringList tokens;
        QVector<QChar> joins;
        int start = 0;
        for (int i = 0; i <= condPart.size(); ++i) {
            const bool sep = (i == condPart.size()) ||
                             condPart[i] == QLatin1Char('&') ||
                             condPart[i] == QLatin1Char('|');
            if (!sep)
                continue;
            const QString token = condPart.mid(start, i - start).trimmed();
            if (!token.isEmpty())
                tokens.append(token);
            if (i < condPart.size())
                joins.append(condPart[i]);
            start = i + 1;
        }
        for (int k = 0; k < tokens.size(); ++k) {
            const QString &token = tokens.at(k);
            // 引擎读取条件时固定使用前 2 个字符作为变量名
            if (token.size() < 4)
                return false;
            const QString var = token.left(2);
            if (!isVariableName(var) || var.size() != 2)
                return false;
            const QChar op = token[2];
            if (op != QLatin1Char('>') && op != QLatin1Char('=') &&
                op != QLatin1Char('<'))
                return false;
            bool ok = false;
            const double value = token.mid(3).toDouble(&ok);
            if (!ok)
                return false;
            QuantifyRuleCondition cond;
            cond.var = var;
            cond.op = op;
            cond.value = value;
            cond.join = (k < joins.size()) ? joins.at(k) : QChar('&');
            line.conditions.append(cond);
        }
    }

    // ---- 动作：按 : 切分 ----
    if (!actPart.isEmpty()) {
        const QStringList tokens = actPart.split(QLatin1Char(':'));
        for (const QString &rawToken : tokens) {
            const QString token = rawToken.trimmed();
            if (token.isEmpty())
                continue;
            const int vpos = (token.size() > 1 && token[1].isDigit()) ? 2 : 1;
            const QString var = token.left(vpos);
            if (!isVariableName(var) || token.size() <= vpos)
                return false;
            const QChar op = token[vpos];
            if (op != QLatin1Char('+') && op != QLatin1Char('-') &&
                op != QLatin1Char('='))
                return false;
            int i = vpos + 1;
            while (i < token.size() &&
                   (token[i].isDigit() || token[i] == QLatin1Char('.')))
                ++i;
            bool ok = false;
            const double value = token.mid(vpos + 1, i - vpos - 1).toDouble(&ok);
            if (!ok)
                return false;
            QuantifyRuleAction act;
            act.var = var;
            act.op = op;
            act.value = value;
            const QString rest = token.mid(i);
            if (!rest.isEmpty()) {
                if (!isVariableName(rest))
                    return false;
                act.multiplier = rest;
            }
            line.actions.append(act);
        }
    }

    *out = line;
    return true;
}

QString QuantifyRuleLineDialog::serialize(const QuantifyRuleLine &line) {
    QString cond;
    for (int i = 0; i < line.conditions.size(); ++i) {
        const QuantifyRuleCondition &c = line.conditions.at(i);
        if (i > 0)
            cond += (line.conditions.at(i - 1).join == QLatin1Char('|'))
                        ? QLatin1Char('|')
                        : QLatin1Char('&');
        cond += c.var + QString(c.op) + compactNumber(c.value);
    }
    QString acts;
    for (int i = 0; i < line.actions.size(); ++i) {
        const QuantifyRuleAction &a = line.actions.at(i);
        if (i > 0)
            acts += QLatin1Char(':');
        acts += a.var + QString(a.op) + compactNumber(a.value) + a.multiplier;
    }
    return cond + QStringLiteral(":") + acts;
}

QString QuantifyRuleLineDialog::prettyText(const QString &text) {
    QuantifyRuleLine line;
    if (!parse(text, &line))
        return text;
    QString cond;
    for (int i = 0; i < line.conditions.size(); ++i) {
        if (i > 0)
            cond += (line.conditions.at(i - 1).join == QLatin1Char('|'))
                        ? QStringLiteral(" 或 ")
                        : QStringLiteral(" 且 ");
        const QuantifyRuleCondition &c = line.conditions.at(i);
        cond += c.var + QString(c.op) + compactNumber(c.value);
    }
    QString acts;
    for (int i = 0; i < line.actions.size(); ++i) {
        if (i > 0)
            acts += QStringLiteral("，");
        const QuantifyRuleAction &a = line.actions.at(i);
        acts += a.var + QString(a.op) + compactNumber(a.value) + a.multiplier;
    }
    if (cond.isEmpty())
        return acts.isEmpty() ? QStringLiteral("（空规则）")
                              : QStringLiteral("无条件 ⇒ %1").arg(acts);
    return QStringLiteral("%1 ⇒ %2")
        .arg(cond, acts.isEmpty() ? QStringLiteral("（无动作）") : acts);
}

QuantifyRuleLineDialog::QuantifyRuleLineDialog(const QString &line,
                                               QWidget *parent)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("规则行编辑"));
    resize(620, 480);

    auto *root = new QVBoxLayout(this);

    QuantifyRuleLine parsed;
    const bool ok = parse(line, &parsed) || line.trimmed().isEmpty();

    // ---------- 条件 ----------
    auto *condTitle = new QLabel(
        QStringLiteral("条件（满足时执行右侧动作；按下方连接符逐条计算）"), this);
    root->addWidget(condTitle);

    m_condTable = new QTableWidget(this);
    m_condTable->setColumnCount(4);
    m_condTable->setHorizontalHeaderLabels({QStringLiteral("变量"),
                                             QStringLiteral("比较"),
                                             QStringLiteral("数值"),
                                             QStringLiteral("与下一条件")});
    m_condTable->verticalHeader()->setVisible(false);
    m_condTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_condTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    root->addWidget(m_condTable, 1);

    auto *condBtnRow = new QHBoxLayout;
    auto *addCondBtn = new QPushButton(QStringLiteral("添加条件"), this);
    auto *delCondBtn = new QPushButton(QStringLiteral("删除选中条件"), this);
    condBtnRow->addWidget(addCondBtn);
    condBtnRow->addWidget(delCondBtn);
    condBtnRow->addStretch(1);
    root->addLayout(condBtnRow);

    // ---------- 动作 ----------
    root->addWidget(new QLabel(QStringLiteral("动作（分值/计数变化）"), this));

    m_actTable = new QTableWidget(this);
    m_actTable->setColumnCount(4);
    m_actTable->setHorizontalHeaderLabels({QStringLiteral("变量"),
                                             QStringLiteral("运算"),
                                             QStringLiteral("数值"),
                                             QStringLiteral("乘数")});
    m_actTable->verticalHeader()->setVisible(false);
    m_actTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_actTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    root->addWidget(m_actTable, 1);

    auto *actBtnRow = new QHBoxLayout;
    auto *addActBtn = new QPushButton(QStringLiteral("添加动作"), this);
    auto *delActBtn = new QPushButton(QStringLiteral("删除选中动作"), this);
    actBtnRow->addWidget(addActBtn);
    actBtnRow->addWidget(delActBtn);
    actBtnRow->addStretch(1);
    root->addLayout(actBtnRow);

    // ---------- 预览 ----------
    root->addWidget(new QLabel(QStringLiteral("生成结果"), this));
    m_preview = new QLabel(this);
    m_preview->setWordWrap(true);
    m_preview->setStyleSheet(
        QStringLiteral("background:#f5f5f5;border:1px solid #e1e1e1;"
                       "border-radius:4px;padding:6px;"));
    root->addWidget(m_preview);

    auto *buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    root->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this,
            &QuantifyRuleLineDialog::onAccept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    connect(addCondBtn, &QPushButton::clicked, this, [this]() {
        QuantifyRuleCondition cond;
        cond.var = QStringLiteral("t1");
        cond.op = QLatin1Char('>');
        cond.value = 0;
        cond.join = QLatin1Char('&');
        addConditionRow(cond, m_condTable->rowCount());
        updatePreview();
    });
    connect(delCondBtn, &QPushButton::clicked, this,
            [this]() { removeSelectedRow(m_condTable); });
    connect(addActBtn, &QPushButton::clicked, this, [this]() {
        QuantifyRuleAction act;
        act.var = QStringLiteral("s1");
        act.op = QLatin1Char('+');
        act.value = 1;
        addActionRow(act, m_actTable->rowCount());
        updatePreview();
    });
    connect(delActBtn, &QPushButton::clicked, this,
            [this]() { removeSelectedRow(m_actTable); });

    if (ok) {
        for (int i = 0; i < parsed.conditions.size(); ++i)
            addConditionRow(parsed.conditions.at(i), i);
        for (int i = 0; i < parsed.actions.size(); ++i)
            addActionRow(parsed.actions.at(i), i);
    }
    updatePreview();
}

void QuantifyRuleLineDialog::addConditionRow(const QuantifyRuleCondition &cond,
                                             int row) {
    m_condTable->insertRow(row);

    auto *varCombo = new QComboBox(m_condTable);
    addVarItems(varCombo, kConditionVars);
    selectVar(varCombo, cond.var);
    m_condTable->setCellWidget(row, 0, varCombo);

    auto *opCombo = new QComboBox(m_condTable);
    opCombo->addItem(QStringLiteral("> 大于"), QStringLiteral(">"));
    opCombo->addItem(QStringLiteral("= 等于"), QStringLiteral("="));
    opCombo->addItem(QStringLiteral("< 小于"), QStringLiteral("<"));
    opCombo->setCurrentIndex(opCombo->findData(QString(cond.op)));
    m_condTable->setCellWidget(row, 1, opCombo);

    auto *valueSpin = new QDoubleSpinBox(m_condTable);
    valueSpin->setRange(-100000.0, 100000.0);
    valueSpin->setDecimals(2);
    valueSpin->setValue(cond.value);
    m_condTable->setCellWidget(row, 2, valueSpin);

    auto *joinCombo = new QComboBox(m_condTable);
    joinCombo->addItem(QStringLiteral("且（&）"), QStringLiteral("&"));
    joinCombo->addItem(QStringLiteral("或（|）"), QStringLiteral("|"));
    joinCombo->setCurrentIndex(joinCombo->findData(QString(cond.join)));
    m_condTable->setCellWidget(row, 3, joinCombo);

    connect(varCombo, &QComboBox::currentIndexChanged, this,
            [this](int) { updatePreview(); });
    connect(opCombo, &QComboBox::currentIndexChanged, this,
            [this](int) { updatePreview(); });
    connect(valueSpin, &QDoubleSpinBox::valueChanged, this,
            [this](double) { updatePreview(); });
    connect(joinCombo, &QComboBox::currentIndexChanged, this,
            [this](int) { updatePreview(); });
}

void QuantifyRuleLineDialog::addActionRow(const QuantifyRuleAction &act,
                                          int row) {
    m_actTable->insertRow(row);

    auto *varCombo = new QComboBox(m_actTable);
    addVarItems(varCombo, kActionVars);
    selectVar(varCombo, act.var);
    m_actTable->setCellWidget(row, 0, varCombo);

    auto *opCombo = new QComboBox(m_actTable);
    opCombo->addItem(QStringLiteral("+ 增加"), QStringLiteral("+"));
    opCombo->addItem(QStringLiteral("- 扣减"), QStringLiteral("-"));
    opCombo->addItem(QStringLiteral("= 设为"), QStringLiteral("="));
    opCombo->setCurrentIndex(opCombo->findData(QString(act.op)));
    m_actTable->setCellWidget(row, 1, opCombo);

    auto *valueSpin = new QDoubleSpinBox(m_actTable);
    valueSpin->setRange(0.0, 100000.0);
    valueSpin->setDecimals(2);
    valueSpin->setSingleStep(0.5);
    valueSpin->setValue(act.value);
    m_actTable->setCellWidget(row, 2, valueSpin);

    auto *mulCombo = new QComboBox(m_actTable);
    mulCombo->addItem(QStringLiteral("不乘"), QString());
    for (const QString &var : kActionVars)
        mulCombo->addItem(QStringLiteral("× %1").arg(varLabel(var)), var);
    const int idx = mulCombo->findData(act.multiplier);
    mulCombo->setCurrentIndex(idx >= 0 ? idx : 0);
    m_actTable->setCellWidget(row, 3, mulCombo);

    connect(varCombo, &QComboBox::currentIndexChanged, this,
            [this](int) { updatePreview(); });
    connect(opCombo, &QComboBox::currentIndexChanged, this,
            [this](int) { updatePreview(); });
    connect(valueSpin, &QDoubleSpinBox::valueChanged, this,
            [this](double) { updatePreview(); });
    connect(mulCombo, &QComboBox::currentIndexChanged, this,
            [this](int) { updatePreview(); });
}

void QuantifyRuleLineDialog::removeSelectedRow(QTableWidget *table) {
    const int row = table->currentRow();
    if (row < 0)
        return;
    table->removeRow(row);
    updatePreview();
}

QuantifyRuleLine QuantifyRuleLineDialog::currentLine() const {
    QuantifyRuleLine line;

    const int condCount = m_condTable->rowCount();
    for (int i = 0; i < condCount; ++i) {
        auto *varCombo = qobject_cast<QComboBox *>(m_condTable->cellWidget(i, 0));
        auto *opCombo = qobject_cast<QComboBox *>(m_condTable->cellWidget(i, 1));
        auto *valueSpin = qobject_cast<QDoubleSpinBox *>(m_condTable->cellWidget(i, 2));
        auto *joinCombo = qobject_cast<QComboBox *>(m_condTable->cellWidget(i, 3));
        QuantifyRuleCondition cond;
        cond.var = varCombo ? varCombo->currentData().toString()
                            : QStringLiteral("t1");
        if (cond.var.isEmpty())
            cond.var = QStringLiteral("t1");
        cond.op = opCombo ? QChar(opCombo->currentData().toString().at(0))
                          : QLatin1Char('>');
        cond.value = valueSpin ? valueSpin->value() : 0;
        cond.join = (joinCombo && joinCombo->currentData().toString() == QStringLiteral("|"))
                        ? QLatin1Char('|')
                        : QLatin1Char('&');
        line.conditions.append(cond);
    }

    const int actCount = m_actTable->rowCount();
    for (int i = 0; i < actCount; ++i) {
        auto *varCombo = qobject_cast<QComboBox *>(m_actTable->cellWidget(i, 0));
        auto *opCombo = qobject_cast<QComboBox *>(m_actTable->cellWidget(i, 1));
        auto *valueSpin = qobject_cast<QDoubleSpinBox *>(m_actTable->cellWidget(i, 2));
        auto *mulCombo = qobject_cast<QComboBox *>(m_actTable->cellWidget(i, 3));
        QuantifyRuleAction act;
        act.var = varCombo ? varCombo->currentData().toString()
                           : QStringLiteral("s1");
        if (act.var.isEmpty())
            act.var = QStringLiteral("s1");
        act.op = opCombo ? QChar(opCombo->currentData().toString().at(0))
                         : QLatin1Char('+');
        act.value = valueSpin ? valueSpin->value() : 0;
        act.multiplier = mulCombo ? mulCombo->currentData().toString() : QString();
        line.actions.append(act);
    }
    return line;
}

QString QuantifyRuleLineDialog::line() const {
    return serialize(currentLine());
}

void QuantifyRuleLineDialog::updatePreview() {
    if (!m_preview)
        return;
    const QString text = line();
    m_preview->setText(prettyText(text) + QStringLiteral("    [文件写法: ")
                       + text + QLatin1Char(']'));
}

void QuantifyRuleLineDialog::onAccept() {
    const QString text = line();
    QuantifyRuleLine check;
    if (!parse(text, &check)) {
        QMessageBox::warning(this, QStringLiteral("规则无效"),
                             QStringLiteral("条件或动作格式不完整，请检查后重试。"));
        return;
    }
    accept();
}
