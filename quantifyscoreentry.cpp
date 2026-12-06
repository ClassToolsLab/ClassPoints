/**
 * @file quantifyscoreentry.cpp
 * @brief 量化可视化录入/编辑页实现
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
#include "quantifyscoreentry.h"

#include <algorithm>
#include <functional>

#include <QBrush>
#include <QApplication>
#include <QCalendarWidget>
#include <QColor>
#include <QComboBox>
#include <QDate>
#include <QDateEdit>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelection>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QEvent>
#include <QPoint>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QStringList>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextCharFormat>
#include <QTextStream>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "classrecord.h"
#include "encryptor.h"
#include "quantify.h"
#include "quantifyruleeditor.h"

using namespace Quantify;
using namespace Quantify::Consts;

namespace {

const QString kTypeDaily = QStringLiteral("daily");
const QString kTypeWeekly = QStringLiteral("weekly");
const QString kTypeTermly = QStringLiteral("termly");

QString typeDisplayName(const QString &type) {
    if (type == kTypeWeekly)
        return QStringLiteral("每周");
    if (type == kTypeTermly)
        return QStringLiteral("每学期");
    return QStringLiteral("每日");
}

QStringList typeKeys() {
    return {kTypeDaily, kTypeWeekly, kTypeTermly};
}

/// 周期与文件名后缀的固定对应：daily -> -1，weekly -> -2，termly -> -3
int periodSuffixOfType(const QString &type) {
    if (type == kTypeWeekly)
        return 2;
    if (type == kTypeTermly)
        return 3;
    return 1;
}

/// 由文件名后缀推断周期，无法识别时返回空。
QString typeFromBaseName(const QString &base) {
    const QString suffix = base.section(QLatin1Char('-'), -1);
    if (suffix == QStringLiteral("1"))
        return kTypeDaily;
    if (suffix == QStringLiteral("2"))
        return kTypeWeekly;
    if (suffix == QStringLiteral("3"))
        return kTypeTermly;
    return QString();
}

/// 去掉数字末尾多余的 0（用于生成 "+0.5" 这类紧凑写法）
QString compactNumber(double value) {
    QString text = QString::number(value, 'f', 2);
    while (text.endsWith('0'))
        text.chop(1);
    if (text.endsWith('.'))
        text.chop(1);
    return text;
}

QString studentLabel(const QString &abbr, const QString &ch) {
    return ch.isEmpty() ? abbr : QStringLiteral("%1 (%2)").arg(ch, abbr);
}

/// 是否为 "+1" / "-0.5" 这类带符号分数写法。
bool isScoreToken(const QString &token) {
    if (token.size() < 2)
        return false;
    if (!token.startsWith(QLatin1Char('+')) &&
        !token.startsWith(QLatin1Char('-')))
        return false;
    bool ok = false;
    token.mid(1).toDouble(&ok);
    return ok;
}

/// 从规则块附加信息中提取分数（如 [custom][ +1]），没有则返回空。
/// 附加信息会被追加到该块每一行，因此等价于在每个名字后写分数。
QString scoreInExtra(const QString &extra) {
    const QStringList tokens = extra.split(' ', Qt::SkipEmptyParts);
    for (const QString &token : tokens) {
        if (isScoreToken(token))
            return token;
    }
    return QString();
}

} // namespace

// =====================================================================
// 条目编辑侧栏
// =====================================================================
class QuantifyEntryEditor : public QWidget {
public:
    explicit QuantifyEntryEditor(QWidget *parent = nullptr)
        : QWidget(parent) {
        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(10, 8, 4, 8);

        m_title = new QLabel(QStringLiteral("条目编辑"), this);
        QFont titleFont = m_title->font();
        titleFont.setBold(true);
        titleFont.setPointSize(titleFont.pointSize() + 1);
        m_title->setFont(titleFont);
        root->addWidget(m_title);

        m_hint = new QLabel(
            QStringLiteral("在左侧点击「添加条目」或选中条目后点击「编辑」，"
                           "这里会显示可视化编辑表单。"), this);
        m_hint->setWordWrap(true);
        m_hint->setStyleSheet(QStringLiteral("color:#666;"));
        root->addWidget(m_hint);

        // 未编辑时用占位控件撑开剩余空间，
        // 避免提示文字被拉伸到面板底部、标题与提示错位。
        m_spacer = new QWidget(this);
        m_spacer->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
        root->addWidget(m_spacer, 1);

        m_body = new QWidget(this);
        auto *bodyLayout = new QVBoxLayout(m_body);
        bodyLayout->setContentsMargins(0, 0, 0, 0);

        m_form = new QFormLayout;
        m_form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);

        m_ruleCombo = new QComboBox(m_body);
        m_form->addRow(QStringLiteral("规则"), m_ruleCombo);

        m_noteEdit = new QLineEdit(m_body);
        m_noteEdit->setPlaceholderText(QStringLiteral("备注（可选）"));
        m_form->addRow(QStringLiteral("备注"), m_noteEdit);

        m_extraEdit = new QLineEdit(m_body);
        m_extraEdit->setPlaceholderText(QStringLiteral("整块附加信息（可选）"));
        m_extraEdit->setToolTip(
            QStringLiteral("写入规则块标题后的附加信息，会附加到该块每一行"));
        m_form->addRow(QStringLiteral("附加信息"), m_extraEdit);

        bodyLayout->addLayout(m_form);

        auto *targetLabel = new QLabel(
            QStringLiteral("对象（可多选；单击组标题可全选该组成员，"
                           "之后按住 Ctrl 单击成员即可增减）"),
            m_body);
        targetLabel->setWordWrap(true);
        bodyLayout->addWidget(targetLabel);
        m_targetTree = new QTreeWidget(m_body);
        m_targetTree->setColumnCount(2);
        m_targetTree->setHeaderLabels({QStringLiteral("对象"), QStringLiteral("次数")});
        // 次数列宽度在 buildTargetTree() 中按当前样式的实际开销计算；
        // 关闭“最后一列拉伸”，避免次数列被撑满导致对象名被挤压。
        m_targetTree->header()->setStretchLastSection(false);
        m_targetTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        m_targetTree->header()->setSectionResizeMode(1, QHeaderView::Fixed);
        m_targetTree->setSelectionMode(QAbstractItemView::SingleSelection);
        m_targetTree->setUniformRowHeights(true);
        bodyLayout->addWidget(m_targetTree, 1);

        // custom 专用区：整块分数与备注会写成块附加信息，
        // 例如 [custom][ +5 教室]，该块内每行只需写对象。
        m_customBox = new QGroupBox(QStringLiteral("自定义（custom）"), m_body);
        auto *customForm = new QFormLayout(m_customBox);
        auto *scoreRow = new QHBoxLayout;
        scoreRow->setContentsMargins(0, 0, 0, 0);
        m_scoreSign = new QComboBox(m_customBox);
        m_scoreSign->addItem(QStringLiteral("加分"));
        m_scoreSign->addItem(QStringLiteral("扣分"));
        scoreRow->addWidget(m_scoreSign);
        m_scoreSpin = new QDoubleSpinBox(m_customBox);
        m_scoreSpin->setRange(0.0, 10000.0);
        m_scoreSpin->setDecimals(2);
        m_scoreSpin->setSingleStep(0.5);
        m_scoreSpin->setValue(1.0);
        scoreRow->addWidget(m_scoreSpin, 1);
        customForm->addRow(QStringLiteral("分值"), scoreRow);
        m_customNoteEdit = new QLineEdit(m_customBox);
        m_customNoteEdit->setPlaceholderText(
            QStringLiteral("整块备注（可选，如 教室）"));
        customForm->addRow(QStringLiteral("备注"), m_customNoteEdit);
        bodyLayout->addWidget(m_customBox);

        auto *buttons = new QHBoxLayout;
        buttons->addStretch(1);
        m_cancelBtn = new QPushButton(QStringLiteral("取消"), m_body);
        m_applyBtn = new QPushButton(QStringLiteral("应用到记录"), m_body);
        m_applyBtn->setStyleSheet(QStringLiteral(
            "QPushButton{background:#0078d4;color:white;border:none;"
            "border-radius:6px;padding:7px 18px;font-weight:bold;}"
            "QPushButton:hover{background:#006cbe;}"));
        buttons->addWidget(m_cancelBtn);
        buttons->addWidget(m_applyBtn);
        bodyLayout->addLayout(buttons);

        root->addWidget(m_body, 1);

        connect(m_applyBtn, &QPushButton::clicked, this, [this]() {
            if (m_applyCb)
                m_applyCb();
        });
        connect(m_cancelBtn, &QPushButton::clicked, this, [this]() {
            if (m_cancelCb)
                m_cancelCb();
        });
        connect(m_ruleCombo, &QComboBox::currentIndexChanged, this, [this](int) {
            updateCustomVisibility();
            applyExistingChecks();
        });
        connect(m_targetTree, &QTreeWidget::itemClicked, this,
                [this](QTreeWidgetItem *item, int) { onTreeItemClicked(item); });
        connect(m_targetTree, &QTreeWidget::itemChanged, this,
                [this](QTreeWidgetItem *item, int column) {
                    if (column != 0)
                        return;
                    updateSpinEnabled(item);
                    QTreeWidgetItem *top = item->parent();
                    if (top && top->data(0, Qt::UserRole + 1).toString() ==
                                   QStringLiteral("group"))
                        refreshGroupSpin(top);
                });

        updateCustomVisibility();
        setEditorVisible(false);
    }

    void setApplyCallback(std::function<void()> cb) { m_applyCb = std::move(cb); }
    void setCancelCallback(std::function<void()> cb) { m_cancelCb = std::move(cb); }

    void beginNew(const QVector<QuantifyRuleInfo> &rules, ClassRecord *cr,
                  const QMap<QString, QStringList> *existing,
                  const QString &title) {
        configure(rules, cr);
        m_occurrences.clear();
        m_existing = existing ? *existing : QMap<QString, QStringList>();
        m_noteEdit->clear();
        m_extraEdit->clear();
        m_customNoteEdit->clear();
        m_scoreSign->setCurrentIndex(0);
        m_scoreSpin->setValue(1.0);
        if (m_ruleCombo->count() > 0)
            m_ruleCombo->setCurrentIndex(0);
        updateCustomVisibility();
        applyExistingChecks();
        m_baseline = entries();
        showSession(title);
    }

    void beginEdit(const QVector<QuantifyRuleInfo> &rules, ClassRecord *cr,
                   const QMap<QString, QStringList> *existing,
                   const QuantifyEntry &src, const QString &title,
                   const QMap<QString, int> *occurrences = nullptr) {
        configure(rules, cr);
        m_existing = existing ? *existing : QMap<QString, QStringList>();
        m_occurrences = occurrences ? *occurrences : QMap<QString, int>();
        loadFromEntry(src);
        applyExistingChecks();
        m_baseline = entries();
        showSession(title);
    }

    /// 当前编辑结果是否与打开会话时不同（用于“丢弃更改”提示）。
    bool isDirty() const { return m_active && entries() != m_baseline; }

    /// 返回空串表示可应用，否则为需要提示给用户的原因。
    QString validationMessage() const {
        if (m_ruleCombo->currentIndex() < 0 ||
            !m_ruleCombo->currentData().isValid()) {
            return QStringLiteral("规则目录中没有可用的 .rule 文件，"
                                  "请先在「规则编辑」页创建规则。");
        }
        if (entries().isEmpty())
            return QStringLiteral("请至少勾选一名学生或一个小组。");
        if (m_ruleCombo->currentData().toString() == QStringLiteral("custom") &&
            m_scoreSpin->value() <= 0) {
            return QStringLiteral("custom 规则的分值必须大于 0。");
        }
        return QString();
    }

    /// 结束编辑会话，回到“未编辑”提示状态。
    void reset() { endSession(); }

    /// 根据勾选状态生成一个或多个条目（支持批量应用）。
    QVector<QuantifyEntry> entries() const {
        QVector<QuantifyEntry> result;

        QString reason;
        if (m_ruleCombo->currentIndex() >= 0)
            reason = m_ruleCombo->currentData().toString();
        QString reasonCh;
        for (const auto &info : m_rules) {
            if (info.reason == reason) {
                reasonCh = info.reasonCh;
                break;
            }
        }
        const bool custom = (reason == QStringLiteral("custom"));
        // custom 单独处理：分数与备注写入块附加信息，行内只写对象；
        // 其他规则使用通用的备注 / 附加信息。
        QString extraText;
        QString note;
        QString score;
        if (custom) {
            score = (m_scoreSign->currentIndex() == 1 ? QStringLiteral("-")
                                                      : QStringLiteral("+")) +
                    compactNumber(m_scoreSpin->value());
            note = m_customNoteEdit->text().trimmed();
            extraText = score;
            if (!note.isEmpty())
                extraText += QLatin1Char(' ') + note;
            note.clear(); // 已并入附加信息
        } else {
            extraText = m_extraEdit->text().trimmed();
            note = m_noteEdit->text().trimmed();
        }

        QSet<QString> seen;
        const auto spinOf = [this](QTreeWidgetItem *item) {
            auto *spin =
                qobject_cast<QSpinBox *>(m_targetTree->itemWidget(item, 1));
            return spin ? qBound(1, spin->value(), 99) : 1;
        };
        const auto addEntry = [&](const QString &target, int times) {
            if (target.isEmpty() || times <= 0 || seen.contains(target))
                return;
            seen.insert(target);
            for (int n = 0; n < times; ++n) {
                QuantifyEntry e;
                e.reason = reason;
                e.reasonCh = reasonCh;
                e.custom = custom;
                e.extra = extraText.isEmpty() ? QString()
                                              : QStringLiteral(" ") + extraText;
                e.note = note;
                e.target = target;
                e.score = score;
                result.append(e);
            }
        };

        for (int i = 0; i < m_targetTree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *top = m_targetTree->topLevelItem(i);
            const QString kind = top->data(0, Qt::UserRole + 1).toString();
            if (kind == QStringLiteral("group")) {
                // 组次数 = 成员最大次数 N。按 1..N 逐次生成“整组 + 排除”行：
                // 第 k 次记录中，所有未勾选成员、以及次数不足 k 的成员都被排除，
                // 这样成员次数低于组次数时就自然“按次数减去”。
                const QString base = top->data(0, Qt::UserRole).toString();
                QStringList members;
                QMap<QString, int> counts;
                int maxCount = 0;
                for (int j = 0; j < top->childCount(); ++j) {
                    QTreeWidgetItem *child = top->child(j);
                    if (child->data(0, Qt::UserRole + 1).toString() !=
                        QStringLiteral("student"))
                        continue;
                    const QString abbr =
                        child->data(0, Qt::UserRole).toString();
                    members.append(abbr);
                    if (child->checkState(0) == Qt::Checked) {
                        const int times = spinOf(child);
                        counts.insert(abbr, times);
                        maxCount = std::max(maxCount, times);
                    }
                }
                if (maxCount > 0) {
                    QMap<QString, int> lineCounts; // 目标 -> 需要写的行数
                    for (int k = 1; k <= maxCount; ++k) {
                        QString target = base;
                        for (const QString &member : members) {
                            const int times = counts.value(member, 0);
                            if (times <= 0 || times < k)
                                target += QLatin1Char('-') + member;
                        }
                        ++lineCounts[target];
                    }
                    for (auto it = lineCounts.cbegin();
                         it != lineCounts.cend(); ++it)
                        addEntry(it.key(), it.value());
                }
            } else if (kind == QStringLiteral("all")) {
                for (int j = 0; j < top->childCount(); ++j) {
                    QTreeWidgetItem *child = top->child(j);
                    if (child->data(0, Qt::UserRole + 1).toString() ==
                            QStringLiteral("student") &&
                        child->checkState(0) == Qt::Checked) {
                        addEntry(child->data(0, Qt::UserRole).toString(),
                                 spinOf(child));
                    }
                }
            }
        }
        return result;
    }

private:
    void configure(const QVector<QuantifyRuleInfo> &rules, ClassRecord *cr) {
        m_rules = rules;
        m_cr = cr;
        const QSignalBlocker blocker(m_ruleCombo);
        m_ruleCombo->clear();
        for (const auto &info : m_rules) {
            m_ruleCombo->addItem(
                info.reasonCh.isEmpty()
                    ? info.reason
                    : QStringLiteral("%1 (%2)").arg(info.reasonCh, info.reason),
                info.reason);
        }
        buildTargetTree();
    }

    void showSession(const QString &title) {
        m_title->setText(title);
        // 进入会话时须同时隐藏占位控件，否则 stretched 的 spacer 会把表单压到底部。
        setEditorVisible(true);
        m_active = true;
    }

    void setEditorVisible(bool visible) {
        m_body->setVisible(visible);
        m_hint->setVisible(!visible);
        if (m_spacer)
            m_spacer->setVisible(!visible);
        if (m_title) {
            // 无会话时恢复默认标题。
            if (!visible)
                m_title->setText(QStringLiteral("条目编辑"));
        }
    }

    /// 结束编辑会话，回到“未编辑”提示状态。
    void endSession() {
        m_active = false;
        setEditorVisible(false);
    }

    bool hasActiveSession() const { return m_active; }

    void updateCustomVisibility() {
        const bool isCustom =
            m_ruleCombo->currentData().toString() == QStringLiteral("custom");
        m_customBox->setVisible(isCustom);
        // custom 用专用区填写分数与备注，不再显示通用的备注/附加信息。
        m_form->setRowVisible(m_noteEdit, !isCustom);
        m_form->setRowVisible(m_extraEdit, !isCustom);
    }

    void buildTargetTree() {
        m_targetTree->clear();
        if (!m_cr)
            return;
        QFont bold = font();
        bold.setBold(true);

        // 次数列宽度必须让内部编辑区恰好容纳两位数字。
        // 主题 QSS 会额外预留内边距和上下按钮区，sizeHint 被重复放大；
        // 这里用一个离屏探针 QSpinBox 真正完成布局，量出“总宽度 - 行编辑区宽度”
        // 的固定开销，再加上两位数字的文本宽度，既紧凑又不会隐藏内容。
        const int countWidth = [this]() {
            QSpinBox probe;
            probe.setFont(m_targetTree->font());
            probe.setAttribute(Qt::WA_DontShowOnScreen, true);
            probe.setRange(1, 99);
            probe.ensurePolished();
            probe.resize(200, 28);
            probe.show();
            int editWidth = 0;
            if (const QLineEdit *edit = probe.findChild<QLineEdit *>())
                editWidth = edit->width();
            probe.hide();
            if (editWidth <= 0 || editWidth >= probe.width())
                return 68; // 测量异常时的兜底宽度
            const int textWidth =
                probe.fontMetrics().horizontalAdvance(QStringLiteral("99"));
            return (probe.width() - editWidth) + textWidth + 4;
        }();
        m_targetTree->header()->setSectionResizeMode(1, QHeaderView::Fixed);
        m_targetTree->setColumnWidth(1, countWidth);

        const auto addStudentChild = [this, countWidth](QTreeWidgetItem *parent,
                                                        const QString &abbr) {
            QString ch;
            auto stu = m_cr->students.constFind(abbr);
            if (stu != m_cr->students.constEnd())
                ch = stu->name_ch;
            auto *child = new QTreeWidgetItem(parent);
            child->setText(0, studentLabel(abbr, ch));
            child->setData(0, Qt::UserRole, abbr);
            child->setData(0, Qt::UserRole + 1, QStringLiteral("student"));
            child->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
            child->setCheckState(0, Qt::Unchecked);
            auto *count = new QSpinBox(m_targetTree);
            count->setRange(1, 99);
            count->setValue(1);
            count->setAlignment(Qt::AlignCenter);
            count->setFixedWidth(countWidth);
            count->setEnabled(false);
            count->setToolTip(QStringLiteral(
                "该对象在本块内的记录条数；勾选后生效，写多行并按次数累加"));
            m_targetTree->setItemWidget(child, 1, count);
            // 成员次数变化时，把所在小组的次数刷新为成员最大值。
            connect(count, qOverload<int>(&QSpinBox::valueChanged), this,
                    [this, child](int) {
                        if (m_syncing)
                            return;
                        QTreeWidgetItem *top = child->parent();
                        if (top && top->data(0, Qt::UserRole + 1).toString() ==
                                       QStringLiteral("group"))
                            refreshGroupSpin(top);
                    });
        };

        // 列表统一按缩写（首字母）排序，忽略大小写。
        const auto sortedKeys = [](QStringList keys) {
            std::sort(keys.begin(), keys.end(),
                      [](const QString &a, const QString &b) {
                          return a.compare(b, Qt::CaseInsensitive) < 0;
                      });
            return keys;
        };

        // 每个小组一个“块”
        const QStringList groupKeys = sortedKeys(m_cr->groups.keys());
        for (const QString &key : groupKeys) {
            const GroupRecord &group = m_cr->groups[key];
            auto *top = new QTreeWidgetItem(m_targetTree);
            top->setText(0, group.name_ch.isEmpty()
                                ? QStringLiteral("小组 %1").arg(key)
                                : QStringLiteral("%1 (%2)")
                                      .arg(group.name_ch, key));
            top->setData(0, Qt::UserRole, key);
            top->setData(0, Qt::UserRole + 1, QStringLiteral("group"));
            top->setFlags(Qt::ItemIsEnabled);
            top->setFont(0, bold);
            top->setBackground(0, QBrush(QColor(0xE8F1FB)));
            top->setToolTip(0, QStringLiteral("单击标题可全选/取消该组成员"));

            auto *groupCount = new QSpinBox(m_targetTree);
            groupCount->setRange(1, 99);
            groupCount->setValue(1);
            groupCount->setAlignment(Qt::AlignCenter);
            groupCount->setFixedWidth(countWidth);
            groupCount->setToolTip(QStringLiteral(
                "本组次数 = 组内成员的最大次数；编辑时会询问是否同步到全部成员"));
            m_targetTree->setItemWidget(top, 1, groupCount);
            connect(groupCount, &QSpinBox::editingFinished, this,
                    [this, top]() {
                        if (m_syncing)
                            return;
                        onGroupSpinEdited(top);
                    });

            QStringList members;
            for (const QString &member : group.members)
                members.append(member);
            members = sortedKeys(members);
            for (const QString &member : members)
                addStudentChild(top, member);
        }

        // 全部学生块（便于跨组多选）
        auto *allTop = new QTreeWidgetItem(m_targetTree);
        allTop->setText(0, QStringLiteral("全部学生"));
        allTop->setData(0, Qt::UserRole, QString());
        allTop->setData(0, Qt::UserRole + 1, QStringLiteral("all"));
        allTop->setFlags(Qt::ItemIsEnabled);
        allTop->setFont(0, bold);
        allTop->setBackground(0, QBrush(QColor(0xF1F1F1)));
        allTop->setToolTip(0, QStringLiteral("单击标题可全选/取消全部学生"));
        const QStringList studentKeys = sortedKeys(m_cr->students.keys());
        for (const QString &key : studentKeys)
            addStudentChild(allTop, key);

        // 默认只展开“全部学生”，各小组保持折叠
        allTop->setExpanded(true);
        for (int i = 0; i < m_targetTree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *top = m_targetTree->topLevelItem(i);
            if (top != allTop)
                top->setExpanded(false);
        }
    }

    /// 单击“块标题”时全选/取消该块内的学生（不改变标题本身的选择）。
    void onTreeItemClicked(QTreeWidgetItem *item) {
        if (!item)
            return;
        const QString kind = item->data(0, Qt::UserRole + 1).toString();
        if (kind != QStringLiteral("group") && kind != QStringLiteral("all"))
            return;
        int studentCount = 0;
        bool anyUnchecked = false;
        for (int i = 0; i < item->childCount(); ++i) {
            QTreeWidgetItem *child = item->child(i);
            if (child->data(0, Qt::UserRole + 1).toString() !=
                QStringLiteral("student"))
                continue;
            ++studentCount;
            if (child->checkState(0) != Qt::Checked)
                anyUnchecked = true;
        }
        if (studentCount == 0)
            return;
        const Qt::CheckState target =
            anyUnchecked ? Qt::Checked : Qt::Unchecked;

        m_syncing = true;
        for (int i = 0; i < item->childCount(); ++i) {
            QTreeWidgetItem *child = item->child(i);
            if (child->data(0, Qt::UserRole + 1).toString() ==
                QStringLiteral("student"))
                child->setCheckState(0, target);
        }
        m_syncing = false;
        updateSpinEnabled(item);
    }

    void loadFromEntry(const QuantifyEntry &e) {
        const int ruleIndex = m_ruleCombo->findData(e.reason);
        if (ruleIndex >= 0)
            m_ruleCombo->setCurrentIndex(ruleIndex);

        m_noteEdit->setText(e.note);
        m_extraEdit->setText(e.extra.trimmed());
        if (e.custom) {
            // custom 的分数与备注都放在块附加信息中（如 "+5 教室"）。
            const QString extraText = e.extra.trimmed();
            const QString extraScore = scoreInExtra(extraText);
            QString customNote;
            for (const QString &token : extraText.split(' ', Qt::SkipEmptyParts)) {
                if (isScoreToken(token))
                    continue;
                if (!customNote.isEmpty())
                    customNote += QLatin1Char(' ');
                customNote += token;
            }
            const QString scoreText =
                e.score.isEmpty() ? extraScore : e.score;
            if (!scoreText.isEmpty()) {
                m_scoreSign->setCurrentIndex(scoreText.startsWith('-') ? 1 : 0);
                bool ok = false;
                const double value = scoreText.mid(1).toDouble(&ok);
                if (ok)
                    m_scoreSpin->setValue(value);
            }
            m_customNoteEdit->setText(
                e.note.isEmpty() ? customNote : e.note);
        } else {
            m_noteEdit->setText(e.note);
            m_extraEdit->setText(e.extra.trimmed());
        }
    }

    QSpinBox *spinWidget(QTreeWidgetItem *item) const {
        return qobject_cast<QSpinBox *>(m_targetTree->itemWidget(item, 1));
    }

    void setSpinValue(QTreeWidgetItem *item, int value) {
        if (!item)
            return;
        if (auto *spin = spinWidget(item))
            spin->setValue(qBound(1, value, 99));
    }

    void updateSpinEnabled(QTreeWidgetItem *item) {
        if (!item)
            return;
        auto *spin = spinWidget(item);
        if (!spin)
            return;
        const QString kind = item->data(0, Qt::UserRole + 1).toString();
        if (kind == QStringLiteral("student")) {
            spin->setEnabled(item->checkState(0) == Qt::Checked);
            return;
        }
        bool anyChecked = false;
        for (int i = 0; i < item->childCount(); ++i) {
            if (item->child(i)->data(0, Qt::UserRole + 1).toString() ==
                    QStringLiteral("student") &&
                item->child(i)->checkState(0) == Qt::Checked) {
                anyChecked = true;
                break;
            }
        }
        spin->setEnabled(anyChecked);
    }

    /// 组内已勾选成员次数的最大值（没有勾选成员时返回 0）。
    int maxCheckedSpin(QTreeWidgetItem *top) const {
        int maxValue = 0;
        if (!top)
            return maxValue;
        for (int i = 0; i < top->childCount(); ++i) {
            QTreeWidgetItem *child = top->child(i);
            if (child->data(0, Qt::UserRole + 1).toString() !=
                    QStringLiteral("student") ||
                child->checkState(0) != Qt::Checked)
                continue;
            maxValue = std::max(maxValue, spinWidget(child)
                                               ? spinWidget(child)->value()
                                               : 1);
        }
        return maxValue;
    }

    /// 本组次数 = 组内成员的最大次数。
    void refreshGroupSpin(QTreeWidgetItem *top) {
        auto *spin = spinWidget(top);
        if (!spin)
            return;
        const int maxValue = maxCheckedSpin(top);
        QSignalBlocker blocker(spin);
        spin->setValue(qBound(1, maxValue, 99));
    }

    /// 手动修改“组次数”后，询问是否把该值同步到本组全部已勾选成员。
    void onGroupSpinEdited(QTreeWidgetItem *top) {
        auto *spin = spinWidget(top);
        if (!spin)
            return;
        const int desired = spin->value();
        const int maxValue = maxCheckedSpin(top);
        if (desired == maxValue)
            return;
        if (maxValue <= 0) {
            // 没有任何勾选成员时组次数无意义，恢复为 1。
            refreshGroupSpin(top);
            return;
        }
        const auto answer = QMessageBox::question(
            this, QStringLiteral("小组次数"),
            QStringLiteral("是否将本组所有成员的次数改为 %1？").arg(desired),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        if (answer == QMessageBox::Yes) {
            m_syncing = true;
            for (int i = 0; i < top->childCount(); ++i) {
                QTreeWidgetItem *child = top->child(i);
                if (child->data(0, Qt::UserRole + 1).toString() !=
                        QStringLiteral("student") ||
                    child->checkState(0) != Qt::Checked)
                    continue;
                setSpinValue(child, desired);
                updateSpinEnabled(child);
            }
            m_syncing = false;
            QSignalBlocker blocker(spin);
            spin->setValue(qBound(1, desired, 99));
        } else {
            refreshGroupSpin(top);
        }
    }

    void clearChecks() {
        m_syncing = true;
        for (int i = 0; i < m_targetTree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *top = m_targetTree->topLevelItem(i);
            setSpinValue(top, 1);
            for (int j = 0; j < top->childCount(); ++j) {
                QTreeWidgetItem *child = top->child(j);
                if (child->data(0, Qt::UserRole + 1).toString() ==
                    QStringLiteral("student")) {
                    child->setCheckState(0, Qt::Unchecked);
                    setSpinValue(child, 1);
                    updateSpinEnabled(child);
                }
            }
            updateSpinEnabled(top);
        }
        m_syncing = false;
    }

    /// 自动勾选当前规则下记录中已存在的学生 / 小组。
    void applyExistingChecks() {
        if (!m_targetTree || !m_cr)
            return;
        const QString reason = m_ruleCombo->currentData().toString();
        clearChecks();
        const QStringList targets = m_existing.value(reason);
        if (targets.isEmpty())
            return;

        m_syncing = true;
        for (const QString &target : targets) {
            const int dash = target.indexOf('-');
            const QString base = dash >= 0 ? target.left(dash) : target;
            const QStringList excludes =
                dash >= 0 ? target.mid(dash + 1).split('-', Qt::SkipEmptyParts)
                          : QStringList();

            // 先按小组处理：整组勾选，排除名单中的成员不勾选
            QTreeWidgetItem *groupTop = nullptr;
            for (int i = 0; i < m_targetTree->topLevelItemCount(); ++i) {
                QTreeWidgetItem *top = m_targetTree->topLevelItem(i);
                if (top->data(0, Qt::UserRole + 1).toString() ==
                        QStringLiteral("group") &&
                    top->data(0, Qt::UserRole).toString() == base) {
                    groupTop = top;
                    break;
                }
            }
            if (groupTop) {
                for (int j = 0; j < groupTop->childCount(); ++j) {
                    QTreeWidgetItem *child = groupTop->child(j);
                    if (child->data(0, Qt::UserRole + 1).toString() !=
                        QStringLiteral("student"))
                        continue;
                    const QString abbr = child->data(0, Qt::UserRole).toString();
                    child->setCheckState(
                        0, excludes.contains(abbr) ? Qt::Unchecked : Qt::Checked);
                }
                continue;
            }

            // 其余视为学生：只在“全部学生”块中勾选，
            // 避免把已有的学生条目误并进小组排除写法。
            for (int i = 0; i < m_targetTree->topLevelItemCount(); ++i) {
                QTreeWidgetItem *top = m_targetTree->topLevelItem(i);
                if (top->data(0, Qt::UserRole + 1).toString() !=
                    QStringLiteral("all"))
                    continue;
                for (int j = 0; j < top->childCount(); ++j) {
                    QTreeWidgetItem *child = top->child(j);
                    if (child->data(0, Qt::UserRole + 1).toString() ==
                            QStringLiteral("student") &&
                        child->data(0, Qt::UserRole).toString() == target)
                        child->setCheckState(0, Qt::Checked);
                }
            }
        }

        // 次数：编辑规则块时沿用块内已有出现次数；其他情况下为 1。
        // 小组的成员次数从块内的“整组 + 排除”行反推：
        // 每条出现的组表达式会给所有未被排除的成员累加一次。
        for (int i = 0; i < m_targetTree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *top = m_targetTree->topLevelItem(i);
            const QString kind = top->data(0, Qt::UserRole + 1).toString();
            if (kind == QStringLiteral("group")) {
                const QString base = top->data(0, Qt::UserRole).toString();
                QMap<QString, int> effective; // 成员 -> 块内有效次数
                if (!m_occurrences.isEmpty()) {
                    for (auto it = m_occurrences.cbegin();
                         it != m_occurrences.cend(); ++it) {
                        const QString target = it.key();
                        const int count = it.value();
                        if (target == base ||
                            target.startsWith(base + QLatin1Char('-'))) {
                            const QStringList parts =
                                target.split('-', Qt::SkipEmptyParts);
                            if (!parts.isEmpty() && parts.first() == base) {
                                const QStringList excludes = parts.mid(1);
                                for (int j = 0; j < top->childCount(); ++j) {
                                    QTreeWidgetItem *child = top->child(j);
                                    if (child->data(0, Qt::UserRole + 1)
                                            .toString() !=
                                        QStringLiteral("student"))
                                        continue;
                                    const QString abbr =
                                        child->data(0, Qt::UserRole).toString();
                                    if (!excludes.contains(abbr))
                                        effective[abbr] += count;
                                }
                            }
                            continue;
                        }
                        // 单独的学生记录（逐人写法）也计入该成员次数。
                        for (int j = 0; j < top->childCount(); ++j) {
                            QTreeWidgetItem *child = top->child(j);
                            if (child->data(0, Qt::UserRole + 1).toString() ==
                                    QStringLiteral("student") &&
                                child->data(0, Qt::UserRole).toString() ==
                                    target)
                                effective[target] += count;
                        }
                    }
                    for (int j = 0; j < top->childCount(); ++j) {
                        QTreeWidgetItem *child = top->child(j);
                        if (child->data(0, Qt::UserRole + 1).toString() !=
                            QStringLiteral("student"))
                            continue;
                        const int times = effective.value(
                            child->data(0, Qt::UserRole).toString(), 0);
                        child->setCheckState(
                            0, times > 0 ? Qt::Checked : Qt::Unchecked);
                        setSpinValue(child, qMax(1, times));
                        updateSpinEnabled(child);
                    }
                }
                refreshGroupSpin(top);
            } else if (kind == QStringLiteral("all")) {
                for (int j = 0; j < top->childCount(); ++j) {
                    QTreeWidgetItem *child = top->child(j);
                    if (child->data(0, Qt::UserRole + 1).toString() ==
                        QStringLiteral("student")) {
                        setSpinValue(
                            child,
                            m_occurrences.value(
                                child->data(0, Qt::UserRole).toString(), 1));
                    }
                }
            }
            updateSpinEnabled(top);
            for (int j = 0; j < top->childCount(); ++j)
                updateSpinEnabled(top->child(j));
        }
        m_syncing = false;
    }

private:
    QVector<QuantifyRuleInfo> m_rules;
    ClassRecord *m_cr = nullptr;
    QWidget *m_body = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_hint = nullptr;
    QWidget *m_spacer = nullptr;
    QPushButton *m_applyBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;
    QComboBox *m_ruleCombo = nullptr;
    QTreeWidget *m_targetTree = nullptr;
    QFormLayout *m_form = nullptr;
    QLineEdit *m_noteEdit = nullptr;
    QLineEdit *m_extraEdit = nullptr;
    QGroupBox *m_customBox = nullptr;
    QLineEdit *m_customNoteEdit = nullptr;
    QComboBox *m_scoreSign = nullptr;
    QDoubleSpinBox *m_scoreSpin = nullptr;
    QMap<QString, QStringList> m_existing;
    /// 编辑规则块时块内每个对象的已有记录条数。
    QMap<QString, int> m_occurrences;
    bool m_syncing = false;
    bool m_active = false;
    /// 打开会话时的编辑结果快照，用于判断是否有未应用的更改。
    QVector<QuantifyEntry> m_baseline;
    std::function<void()> m_applyCb;
    std::function<void()> m_cancelCb;
};

// =====================================================================
// 页面
// =====================================================================
QuantifyScoreEntry::QuantifyScoreEntry(QWidget *parent) : QWidget(parent) {
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);

    auto *tabs = new QTabWidget(this);
    root->addWidget(tabs);

    auto *recordTab = new QWidget(tabs);
    buildRecordTab(recordTab);
    tabs->addTab(recordTab, QStringLiteral("记录录入"));

    auto *groupTab = new QWidget(tabs);
    buildGroupTab(groupTab);
    tabs->addTab(groupTab, QStringLiteral("小组管理"));

    auto *ruleTab = new QWidget(tabs);
    buildRuleTab(ruleTab);
    tabs->addTab(ruleTab, QStringLiteral("规则编辑"));

    // Colors come from the palette so the page follows a light/dark switch; see
    // applyPageStyle(), which runs again whenever the palette changes.
    applyPageStyle();

    // 单击块头延迟切换折叠，双击块头则取消折叠并进入编辑。
    m_blockClickTimer = new QTimer(this);
    m_blockClickTimer->setSingleShot(true);
    m_blockClickTimer->setInterval(220);
    connect(m_blockClickTimer, &QTimer::timeout, this,
            &QuantifyScoreEntry::onBlockClickTimeout);
}

QuantifyScoreEntry::~QuantifyScoreEntry() = default;

void QuantifyScoreEntry::applyPageStyle() {
    // The application palette is the theme's own palette. Reading this widget's
    // palette instead would return the colors a previous stylesheet installed,
    // so each apply would compute a different sheet and raise another event.
    const QPalette pal = QApplication::palette();
    const QString border = pal.color(QPalette::Mid).name();
    const QString grid = pal.color(QPalette::Midlight).name();
    const QString alternate = pal.color(QPalette::AlternateBase).name();
    const QString base = pal.color(QPalette::Base).name();
    const QString sheet =
        QStringLiteral("QTableWidget{border:1px solid %1;border-radius:6px;"
                       "gridline-color:%2;alternate-background-color:%3;}"
                       "QTableWidget::item{padding:4px;}"
                       "QPlainTextEdit{border:1px solid %1;border-radius:6px;"
                       "background:%4;}")
            .arg(border, grid, alternate, base);
    // setStyleSheet() raises a PaletteChange of its own; applying an identical
    // sheet again would feed that event back into changeEvent() forever.
    if (sheet != styleSheet())
        setStyleSheet(sheet);
}

void QuantifyScoreEntry::changeEvent(QEvent *event) {
    if (event->type() == QEvent::PaletteChange)
        applyPageStyle();
    QWidget::changeEvent(event);
}

void QuantifyScoreEntry::initialize(ClassRecord *cr, we::WMetaDocument *doc) {
    m_cr = cr;
    m_doc = doc;
    // 构造对话框时 ClassRecord 尚未加载，先加载以便下拉框能列出学生/小组。
    if (m_cr)
        m_cr->refresh();
    m_initialDateChosen = false;
    if (m_ruleEditor)
        m_ruleEditor->initialize(m_cr, m_doc);
    reloadAll();
}

void QuantifyScoreEntry::setClassRecord(ClassRecord *cr) {
    if (!confirmDiscardEditor())
        return;
    discardEntryEditor();
    m_cr = cr;
    if (m_cr)
        m_cr->refresh();
    // 数据源切换后重新定位到最后一个记录日期
    m_initialDateChosen = false;
    m_currentFile.clear();
    m_entries.clear();
    m_collapsed.clear();
    refreshTable();
    if (m_ruleEditor)
        m_ruleEditor->initialize(m_cr, m_doc);
    reloadAll();
}

void QuantifyScoreEntry::reloadAll() {
    refreshRuleCatalog();
    if (!m_initialDateChosen) {
        m_initialDateChosen = true;
        selectLatestDate();
    }
    refreshFileList();
    refreshGroupList(m_editingGroup);
    if (m_groupList->count() == 0)
        clearGroupEditor(true);
    if (m_ruleEditor)
        m_ruleEditor->reloadRules();
    updatePreview();
}

// =========================== 记录录入页 ===========================
void QuantifyScoreEntry::buildRecordTab(QWidget *tab) {
    auto *outer = new QVBoxLayout(tab);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *splitter = new QSplitter(Qt::Horizontal, tab);

    auto *left = new QWidget(splitter);
    auto *root = new QVBoxLayout(left);
    root->setContentsMargins(0, 8, 0, 0);

    auto *toolbar = new QHBoxLayout;
    toolbar->addWidget(new QLabel(QStringLiteral("日期"), this));
    m_dateEdit = new QDateEdit(QDate::currentDate(), this);
    m_dateEdit->setCalendarPopup(true);
    m_dateEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    toolbar->addWidget(m_dateEdit);

    toolbar->addSpacing(8);
    toolbar->addWidget(new QLabel(QStringLiteral("周期"), this));
    m_typeCombo = new QComboBox(this);
    for (const QString &key : typeKeys())
        m_typeCombo->addItem(typeDisplayName(key), key);
    toolbar->addWidget(m_typeCombo);

    toolbar->addSpacing(8);
    toolbar->addWidget(new QLabel(QStringLiteral("记录文件"), this));
    m_fileCombo = new QComboBox(this);
    toolbar->addWidget(m_fileCombo);

    auto *refreshBtn = new QPushButton(QStringLiteral("刷新列表"), this);
    toolbar->addWidget(refreshBtn);
    toolbar->addStretch(1);
    root->addLayout(toolbar);

    auto *entryBar = new QHBoxLayout;
    auto *addBtn = new QPushButton(QStringLiteral("添加条目"), this);
    addBtn->setDefault(true);
    entryBar->addWidget(addBtn);
    auto *editBtn = new QPushButton(QStringLiteral("编辑"), this);
    editBtn->setObjectName(QStringLiteral("btnEditEntry"));
    entryBar->addWidget(editBtn);
    auto *removeBtn = new QPushButton(QStringLiteral("删除"), this);
    removeBtn->setObjectName(QStringLiteral("btnRemoveEntry"));
    entryBar->addWidget(removeBtn);
    auto *upBtn = new QPushButton(QStringLiteral("上移"), this);
    upBtn->setObjectName(QStringLiteral("btnMoveUp"));
    entryBar->addWidget(upBtn);
    auto *downBtn = new QPushButton(QStringLiteral("下移"), this);
    downBtn->setObjectName(QStringLiteral("btnMoveDown"));
    entryBar->addWidget(downBtn);
    entryBar->addStretch(1);
    auto *saveBtn = new QPushButton(QStringLiteral("保存记录"), this);
    saveBtn->setStyleSheet(QStringLiteral(
        "QPushButton{background:#0078d4;color:white;border:none;border-radius:6px;"
        "padding:7px 18px;font-weight:bold;}QPushButton:hover{background:#006cbe;}"));
    entryBar->addWidget(saveBtn);
    root->addLayout(entryBar);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(3);
    m_table->setHorizontalHeaderLabels({QStringLiteral("对象"),
                                        QStringLiteral("分值"), QStringLiteral("备注")});
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setEditTriggers(QAbstractItemView::DoubleClicked |
                             QAbstractItemView::EditKeyPressed);
    m_table->setAlternatingRowColors(true);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    root->addWidget(m_table, 1);

    auto *previewLabel = new QLabel(QStringLiteral("文件预览（只读）"), this);
    previewLabel->setStyleSheet(QStringLiteral("color:#666;"));
    root->addWidget(previewLabel);
    m_preview = new QPlainTextEdit(this);
    m_preview->setReadOnly(true);
    m_preview->setMaximumHeight(120);
    m_preview->setFont(QFont(QStringLiteral("Consolas"), 9));
    root->addWidget(m_preview);

    m_recordStatus = new QLabel(this);
    m_recordStatus->setStyleSheet(QStringLiteral("color:#666;"));
    root->addWidget(m_recordStatus);

    connect(m_dateEdit, &QDateEdit::dateChanged, this,
            [this](const QDate &) { onDateChanged(); });
    connect(m_fileCombo, &QComboBox::currentIndexChanged, this,
            &QuantifyScoreEntry::onFileSelected);
    connect(m_typeCombo, &QComboBox::currentIndexChanged, this,
            [this](int) { updatePreview(); });
    connect(refreshBtn, &QPushButton::clicked, this,
            &QuantifyScoreEntry::onRefreshFiles);
    connect(addBtn, &QPushButton::clicked, this,
            &QuantifyScoreEntry::onAddEntry);
    connect(editBtn, &QPushButton::clicked, this,
            &QuantifyScoreEntry::onEditEntry);
    connect(removeBtn, &QPushButton::clicked, this,
            &QuantifyScoreEntry::onRemoveEntry);
    connect(upBtn, &QPushButton::clicked, this, &QuantifyScoreEntry::onMoveUp);
    connect(downBtn, &QPushButton::clicked, this,
            &QuantifyScoreEntry::onMoveDown);
    connect(saveBtn, &QPushButton::clicked, this,
            &QuantifyScoreEntry::onSaveRecord);
    connect(m_table, &QTableWidget::itemSelectionChanged, this,
            &QuantifyScoreEntry::updateEntryButtons);
    connect(m_table, &QTableWidget::cellClicked, this,
            &QuantifyScoreEntry::onHeaderClicked);
    connect(m_table, &QTableWidget::cellDoubleClicked, this,
            [this](int row, int) {
                if (m_blockClickTimer)
                    m_blockClickTimer->stop();
                if (isHeaderRow(row))
                    openBlockEditor(row);
                // 成员行的双击由表格内联编辑接管（对象 / 备注列）
            });
    connect(m_table, &QTableWidget::itemChanged, this,
            &QuantifyScoreEntry::onTableCellChanged);
    connect(m_table, &QTableWidget::customContextMenuRequested, this,
            &QuantifyScoreEntry::onTableContextMenu);

    // 右侧侧栏：记录条目的可视化编辑器（不再以对话框弹出）。
    m_entryEditor = new QuantifyEntryEditor(splitter);
    m_entryEditor->setApplyCallback([this]() { applyEntryEditor(); });
    m_entryEditor->setCancelCallback([this]() { cancelEntryEditor(); });

    splitter->addWidget(left);
    splitter->addWidget(m_entryEditor);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 0);
    splitter->setCollapsible(0, false);
    outer->addWidget(splitter, 1);

    updateEntryButtons();
    setRecordStatus(QStringLiteral("选择日期后可录入或编辑当天记录"), false);
}

// =========================== 规则编辑页 ===========================
void QuantifyScoreEntry::buildRuleTab(QWidget *tab) {
    auto *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(0, 0, 0, 0);
    m_ruleEditor = new QuantifyRuleEditor(tab);
    layout->addWidget(m_ruleEditor);
    connect(m_ruleEditor, &QuantifyRuleEditor::ruleSaved, this,
            &QuantifyScoreEntry::onRulesChanged);
}

void QuantifyScoreEntry::onRulesChanged() {
    refreshRuleCatalog();
    for (QuantifyEntry &entry : m_entries) {
        for (const auto &info : m_rules) {
            if (info.reason == entry.reason) {
                entry.reasonCh = info.reasonCh;
                break;
            }
        }
    }
    refreshTable();
    updatePreview();
    setRecordStatus(QStringLiteral("规则已更新，规则列表与显示名已同步"), false);
}

void QuantifyScoreEntry::refreshRuleCatalog() { m_rules = readRuleCatalog(); }

QVector<QuantifyRuleInfo>
QuantifyScoreEntry::readRuleCatalog() const {
    QVector<QuantifyRuleInfo> rules;
    if (!m_doc)
        return rules;

    const QDir dir(Quantify::getTermDir(m_doc).filePath(DirRule));
    const QStringList files =
        dir.entryList(QStringList() << QStringLiteral("*.rule"), QDir::Files,
                      QDir::Name);
    const bool isJs =
        m_doc->value(VarEngine).toString() == QStringLiteral("js");

    for (const QString &fileName : files) {
        QFile file(dir.absoluteFilePath(fileName));
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        QString content = QString::fromUtf8(file.readAll());
        file.close();
        content.remove(QChar(0xFEFF)); // BOM

        QuantifyRuleInfo info;
        if (isJs) {
            // JS 规则是代码，用正则从对象字面量里提取 reason / reason_ch。
            const QRegularExpression reasonRe(
                QStringLiteral("reason\\s*:\\s*['\"]([^'\"]*)['\"]"));
            const QRegularExpression reasonChRe(
                QStringLiteral("reason_ch\\s*:\\s*['\"]([^'\"]*)['\"]"));
            const auto m1 = reasonRe.match(content);
            if (m1.hasMatch())
                info.reason = m1.captured(1).trimmed();
            const auto m2 = reasonChRe.match(content);
            if (m2.hasMatch())
                info.reasonCh = m2.captured(1).trimmed();
        } else {
            const QString firstLine = content.section('\n', 0, 0).trimmed();
            const QStringList parts =
                firstLine.split(' ', Qt::SkipEmptyParts);
            if (!parts.isEmpty())
                info.reason = parts.value(0);
            info.reasonCh = parts.value(1, info.reason);
        }

        if (info.reason.isEmpty())
            info.reason = QFileInfo(fileName).baseName();
        if (info.reasonCh.isEmpty())
            info.reasonCh = info.reason;
        rules.append(info);
    }

    std::sort(rules.begin(), rules.end(),
              [](const QuantifyRuleInfo &a, const QuantifyRuleInfo &b) {
                  return a.reason < b.reason;
              });
    return rules;
}

QString QuantifyScoreEntry::recordDirPath() const {
    if (!m_doc)
        return QString();
    return Quantify::getTermDir(m_doc).filePath(DirRecord);
}

QString QuantifyScoreEntry::groupDirPath() const {
    if (!m_doc)
        return QString();
    return Quantify::getTermDir(m_doc).filePath(DirGroup);
}

void QuantifyScoreEntry::refreshFileList() {
    if (!m_fileCombo)
        return;
    m_loading = true;

    const QString keep = m_currentFile;
    m_fileCombo->clear();
    m_fileCombo->addItem(QStringLiteral("＋ 新建记录"), QString());

    const QDir dir(recordDirPath());
    const QString prefix = m_dateEdit->date().toString(QStringLiteral("yyyyMMdd")) +
                           QLatin1Char('-');
    const QStringList files =
        dir.entryList(QStringList() << QStringLiteral("*.record"), QDir::Files,
                      QDir::Name);
    for (const QString &fileName : files) {
        const QString base = QFileInfo(fileName).baseName();
        if (!base.startsWith(prefix))
            continue;
        const QString type = typeFromBaseName(base);
        const QString label =
            type.isEmpty()
                ? base
                : QStringLiteral("%1（%2）").arg(base, typeDisplayName(type));
        m_fileCombo->addItem(label, base);
    }

    int index = keep.isEmpty() ? 0 : m_fileCombo->findData(keep);
    if (index < 0)
        index = 0;
    m_fileCombo->setCurrentIndex(index);

    m_loading = false;
    updateCalendarColors();
}

/// 统计各日期下的 .record 文件数量（与编辑页一致）
QMap<QDate, int> QuantifyScoreEntry::countRecordFiles() const {
    QMap<QDate, int> counts;
    const QDir dir(recordDirPath());
    if (!dir.exists())
        return counts;

    const QStringList files =
        dir.entryList(QStringList() << QStringLiteral("*.record"), QDir::Files);
    for (const QString &fileName : files) {
        const QString base = QFileInfo(fileName).baseName(); // 例如 "20260314-1"
        if (base.size() < 8)
            continue;
        const QDate date =
            QDate::fromString(base.left(8), QStringLiteral("yyyyMMdd"));
        if (date.isValid())
            counts[date]++;
    }
    return counts;
}

/// 日历年历着色：1 份绿色、2 份黄色、3 份及以上红色
void QuantifyScoreEntry::updateCalendarColors() {
    if (!m_dateEdit)
        return;
    QCalendarWidget *calendar = m_dateEdit->calendarWidget();
    if (!calendar)
        return;

    QTextCharFormat defaultFormat;
    calendar->setDateTextFormat(QDate(), defaultFormat);

    const QMap<QDate, int> counts = countRecordFiles();
    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
        QTextCharFormat fmt;
        const int cnt = it.value();
        if (cnt >= 3)
            fmt.setBackground(Qt::red);
        else if (cnt == 2)
            fmt.setBackground(Qt::yellow);
        else
            fmt.setBackground(Qt::green);
        fmt.setForeground(Qt::black);
        calendar->setDateTextFormat(it.key(), fmt);
    }
}

/// 默认定位到最后一个有记录的日期（无记录时保持今天）
void QuantifyScoreEntry::selectLatestDate() {
    if (!m_dateEdit)
        return;
    const QMap<QDate, int> counts = countRecordFiles();
    if (counts.isEmpty())
        return;

    const QDate latest = counts.lastKey(); // QMap 按日期升序，lastKey 即最大日期
    if (!latest.isValid() || latest == m_dateEdit->date())
        return;

    const QSignalBlocker blocker(m_dateEdit);
    m_dateEdit->setDate(latest);
}

void QuantifyScoreEntry::onDateChanged() {
    if (m_loading)
        return;
    if (!confirmDiscardEditor()) {
        // 保持当前编辑：把日期还原到当前记录所属日期。
        QDate restore = QDate::currentDate();
        if (m_currentFile.size() >= 8) {
            const QDate parsed = QDate::fromString(
                m_currentFile.left(8), QStringLiteral("yyyyMMdd"));
            if (parsed.isValid())
                restore = parsed;
        }
        const QSignalBlocker blocker(m_dateEdit);
        m_dateEdit->setDate(restore);
        return;
    }
    discardEntryEditor();
    m_currentFile.clear();
    m_entries.clear();
    refreshTable();
    refreshFileList();
    updatePreview();
    setRecordStatus(QStringLiteral("已切换到 %1，可新建或选择当天记录")
                        .arg(m_dateEdit->date().toString(QStringLiteral("yyyy-MM-dd"))),
                    false);
}

void QuantifyScoreEntry::onRefreshFiles() {
    refreshFileList();
    setRecordStatus(QStringLiteral("文件列表已刷新"), false);
}

void QuantifyScoreEntry::onFileSelected(int index) {
    Q_UNUSED(index);
    if (m_loading || !m_fileCombo)
        return;

    if (!confirmDiscardEditor()) {
        // 继续编辑：把下拉框还原到当前记录文件。
        m_loading = true;
        int keep = m_currentFile.isEmpty()
                       ? 0
                       : m_fileCombo->findData(m_currentFile);
        if (keep < 0)
            keep = 0;
        m_fileCombo->setCurrentIndex(keep);
        m_loading = false;
        return;
    }
    discardEntryEditor();

    const QString base = m_fileCombo->currentData().toString();
    if (base.isEmpty()) {
        // 新建记录
        m_currentFile.clear();
        m_entries.clear();
        m_collapsed.clear();
        refreshTable();
        updatePreview();
        setRecordStatus(QStringLiteral("新建记录：保存时会自动生成文件名"), false);
        return;
    }
    loadRecordFile(base);
}

void QuantifyScoreEntry::loadRecordFile(const QString &baseName) {
    discardEntryEditor();
    QString content;
    QString error;
    if (!readRecordContent(baseName, &content, &error)) {
        setRecordStatus(error, true);
        return;
    }

    m_currentFile = baseName;
    m_typeCombo->blockSignals(true);
    const QString typeFromName = typeFromBaseName(baseName);
    if (!typeFromName.isEmpty())
        setRecordType(typeFromName);
    else
        setRecordType(content.section('\n', 0, 0).trimmed());
    m_typeCombo->blockSignals(false);

    loadEntries(content);
    m_collapsed.clear();
    refreshTable();
    updatePreview();
    setRecordStatus(QStringLiteral("已载入 %1.record").arg(baseName), false);
}

QString QuantifyScoreEntry::currentRecordType() const {
    const QString key = m_typeCombo->currentData().toString();
    return key.isEmpty() ? kTypeDaily : key;
}

void QuantifyScoreEntry::setRecordType(const QString &type) {
    const int index = m_typeCombo->findData(type);
    if (index >= 0)
        m_typeCombo->setCurrentIndex(index);
    else
        m_typeCombo->setCurrentIndex(0);
}

void QuantifyScoreEntry::loadEntries(const QString &content) {
    m_entries.clear();

    QStringList lines = content.split('\n', Qt::SkipEmptyParts);
    // 行内注释
    for (QString &line : lines)
        line = line.split(QStringLiteral("//")).first();

    QString currentReason;
    QString currentExtra;
    bool currentCustom = false;
    int currentBlockId = 0;
    int blockSeq = 0;

    for (int i = 1; i < lines.size(); ++i) {
        QString line = lines.at(i).trimmed();
        if (line.isEmpty())
            continue;

        if (line.startsWith('[')) {
            const QStringList parts = line.split(']');
            currentReason = parts.value(0).mid(1).trimmed();
            currentExtra = parts.value(1).mid(1); // 保留原始前导空格
            currentCustom =
                currentReason == QStringLiteral("custom");
            currentBlockId = ++blockSeq; // 每个块头都有独立标识
            continue;
        }
        if (currentReason.isEmpty())
            continue;

        const QStringList tokens = line.split(' ', Qt::SkipEmptyParts);
        if (tokens.isEmpty())
            continue;

        QuantifyEntry entry;
        entry.reason = currentReason;
        entry.extra = currentExtra;
        entry.custom = currentCustom;
        entry.blockId = currentBlockId;
        entry.target = tokens.value(0);
        if (currentCustom) {
            // custom 的分数有两种等价写法：写在名字后，或写到块附加信息中。
            const QString lineScore =
                (tokens.size() > 1 && isScoreToken(tokens.at(1))
                     ? tokens.at(1)
                     : QString());
            const QString extraScore = scoreInExtra(currentExtra);
            entry.score = lineScore.isEmpty() ? extraScore : lineScore;
            const int noteFrom =
                lineScore.isEmpty() ? 1 : 2;
            entry.note = tokens.mid(noteFrom).join(' ');
        } else {
            entry.note = tokens.mid(1).join(' ');
        }
        for (const auto &info : m_rules) {
            if (info.reason == entry.reason) {
                entry.reasonCh = info.reasonCh;
                break;
            }
        }
        if (entry.reasonCh.isEmpty()) {
            // 记录中引用了目录里未识别的规则（例如 JS 动态 reason），
            // 仍以文件名/原样补进列表，避免界面丢失条目。
            QuantifyRuleInfo info;
            info.reason = entry.reason;
            info.reasonCh = entry.reason;
            m_rules.append(info);
            entry.reasonCh = entry.reason;
        }
        m_entries.append(entry);
    }
    m_nextBlockId = blockSeq + 1;
}

QString QuantifyScoreEntry::composeRecordText() const {
    QStringList out;
    out.append(currentRecordType());

    QString lastReason;
    QString lastExtra;
    int lastBlockId = -1;
    bool firstBlock = true;

    for (const QuantifyEntry &entry : m_entries) {
        // custom 按块标识区分：即使附加信息相同，不同块也各写一个块头。
        const bool blockChanged =
            firstBlock || entry.reason != lastReason ||
            entry.extra != lastExtra ||
            (entry.custom && entry.blockId != lastBlockId);
        if (blockChanged) {
            QString header = QLatin1Char('[') + entry.reason + QLatin1Char(']');
            if (!entry.extra.isEmpty()) {
                QString extra = entry.extra;
                if (!extra.startsWith(QLatin1Char(' ')))
                    extra.prepend(QLatin1Char(' '));
                // 文件中的块标题形如 [custom][ 额外信息]
                header += QLatin1Char('[') + extra + QLatin1Char(']');
            }
            out.append(header);
            lastReason = entry.reason;
            lastExtra = entry.extra;
            lastBlockId = entry.blockId;
            firstBlock = false;
        }
        if (entry.custom) {
            QString line = entry.target;
            // 块附加信息中的分数作为默认值：成员分值与之不同时写在行内，
            // 这样每个成员可以单独设置分数。
            const QString extraScore = scoreInExtra(entry.extra);
            if (entry.score.isEmpty() || entry.score != extraScore) {
                if (!entry.score.isEmpty())
                    line += QLatin1Char(' ') + entry.score;
            }
            if (!entry.note.isEmpty())
                line += QLatin1Char(' ') + entry.note;
            out.append(line);
        } else {
            QString line = entry.target;
            if (!entry.note.isEmpty())
                line += QLatin1Char(' ') + entry.note;
            out.append(line);
        }
    }
    return out.join('\n');
}

QString QuantifyScoreEntry::blockKey(const QuantifyEntry &entry) const {
    if (entry.custom) {
        // custom 块使用独立标识，不同块不会因为附加信息相同而被合并。
        return entry.reason + QChar(0x1f) + entry.extra.trimmed() +
               QChar(0x1f) + QString::number(entry.blockId);
    }
    return entry.reason + QChar(0x1f) + entry.extra.trimmed();
}

bool QuantifyScoreEntry::isHeaderRow(int row) const {
    return row >= 0 && row < m_rowToEntry.size() && m_rowToEntry.at(row) < 0;
}

QVector<int> QuantifyScoreEntry::selectedEntryIndices() const {
    QVector<int> indices;
    if (!m_table || !m_table->selectionModel())
        return indices;
    const QModelIndexList rows = m_table->selectionModel()->selectedRows();
    for (const QModelIndex &index : rows) {
        const int entryIndex = m_rowToEntry.value(index.row(), -1);
        if (entryIndex >= 0 && !indices.contains(entryIndex))
            indices.append(entryIndex);
    }
    std::sort(indices.begin(), indices.end());
    return indices;
}

void QuantifyScoreEntry::selectEntry(int entryIndex) {
    for (int row = 0; row < m_rowToEntry.size(); ++row) {
        if (m_rowToEntry.at(row) == entryIndex) {
            m_table->setCurrentCell(row, 0);
            m_table->selectRow(row);
            return;
        }
    }
}

void QuantifyScoreEntry::selectBlock(int headerRow, bool additive) {
    if (!isHeaderRow(headerRow))
        return;
    QItemSelection selection;
    int row = headerRow + 1;
    while (row < m_rowToEntry.size() && !isHeaderRow(row)) {
        selection.select(m_table->model()->index(row, 0),
                         m_table->model()->index(row, m_table->columnCount() - 1));
        ++row;
    }
    if (selection.isEmpty()) {
        m_table->setCurrentCell(headerRow, 0);
        return;
    }
    const QItemSelectionModel::SelectionFlags flags =
        QItemSelectionModel::Rows |
        (additive ? QItemSelectionModel::Select
                  : QItemSelectionModel::ClearAndSelect);
    m_table->selectionModel()->select(selection, flags);
    m_table->setCurrentCell(headerRow + 1, 0);
}

void QuantifyScoreEntry::toggleBlockCollapsed(const QString &key) {
    if (m_collapsed.contains(key))
        m_collapsed.remove(key);
    else
        m_collapsed.insert(key);
    refreshTable();
}

void QuantifyScoreEntry::expandBlock(const QString &key) {
    if (!m_collapsed.contains(key))
        return;
    m_collapsed.remove(key);
    refreshTable();
}

int QuantifyScoreEntry::blockStart(int entryIndex) const {
    int start = entryIndex;
    while (start > 0 &&
           blockKey(m_entries.at(start - 1)) == blockKey(m_entries.at(entryIndex)))
        --start;
    return start;
}

int QuantifyScoreEntry::blockEnd(int entryIndex) const {
    int end = entryIndex + 1;
    while (end < m_entries.size() &&
           blockKey(m_entries.at(end)) == blockKey(m_entries.at(entryIndex)))
        ++end;
    return end;
}

void QuantifyScoreEntry::refreshTable() {
    if (!m_table)
        return;
    m_fillingTable = true;
    m_table->clearContents();
    m_table->clearSpans();
    m_table->setRowCount(0);
    m_rowToEntry.clear();

    const QFont boldFont = [this]() {
        QFont f = m_table->font();
        f.setBold(true);
        return f;
    }();

    int row = 0;
    int i = 0;
    while (i < m_entries.size()) {
        const QString key = blockKey(m_entries.at(i));
        int j = i;
        while (j < m_entries.size() && blockKey(m_entries.at(j)) == key)
            ++j;

        const bool collapsed = m_collapsed.contains(key);
        const QuantifyEntry &first = m_entries.at(i);
        QString headerText =
            QStringLiteral("%1 %2 (%3)   共 %4 条")
                .arg(collapsed ? QStringLiteral("▶") : QStringLiteral("▼"),
                     first.reasonCh.isEmpty() ? first.reason : first.reasonCh,
                     first.reason)
                .arg(j - i);
        if (!first.extra.trimmed().isEmpty())
            headerText += QStringLiteral("   [%1]").arg(first.extra.trimmed());

        m_table->insertRow(row);
        auto *headerItem = new QTableWidgetItem(headerText);
        headerItem->setFont(boldFont);
        headerItem->setBackground(QBrush(QColor(0xE8F1FB)));
        headerItem->setForeground(QBrush(QColor(0x1F3B57)));
        // 块头只用于折叠/打开块编辑，本身不可内联编辑。
        headerItem->setFlags(headerItem->flags() & ~Qt::ItemIsEditable);
        headerItem->setData(Qt::UserRole, key);
        headerItem->setData(Qt::UserRole + 1, 1); // 块头标记
        m_table->setItem(row, 0, headerItem);
        m_table->setSpan(row, 0, 1, m_table->columnCount());
        m_rowToEntry.append(-1);
        ++row;

        for (int k = i; k < j; ++k) {
            const QuantifyEntry &entry = m_entries.at(k);
            m_table->insertRow(row);

            auto *targetItem = new QTableWidgetItem(entry.target);
            if (entry.custom)
                targetItem->setForeground(QBrush(QColor(0x0078D4)));
            targetItem->setFlags(targetItem->flags() | Qt::ItemIsEditable);
            targetItem->setToolTip(QStringLiteral(
                "双击可直接修改：学生缩写/姓名，或 组名-排除成员；"
                "名称不存在时会被拒绝。"));
            m_table->setItem(row, 0, targetItem);

            auto *scoreItem = new QTableWidgetItem(
                entry.custom ? entry.score : QStringLiteral("按规则计算"));
            scoreItem->setTextAlignment(Qt::AlignCenter);
            if (entry.custom) {
                // custom 支持每个成员单独设置分值。
                scoreItem->setFlags(scoreItem->flags() | Qt::ItemIsEditable);
                scoreItem->setToolTip(
                    QStringLiteral("双击可单独修改该成员的分值，如 +2 / -0.5"));
            } else {
                scoreItem->setFlags(scoreItem->flags() & ~Qt::ItemIsEditable);
                scoreItem->setForeground(QBrush(QColor(0x999999)));
            }
            m_table->setItem(row, 1, scoreItem);

            auto *noteItem = new QTableWidgetItem(entry.note);
            noteItem->setToolTip(entry.note);
            noteItem->setFlags(noteItem->flags() | Qt::ItemIsEditable);
            m_table->setItem(row, 2, noteItem);

            m_rowToEntry.append(k);
            m_table->setRowHidden(row, collapsed);
            ++row;
        }
        i = j;
    }
    m_fillingTable = false;
    updateEntryButtons();
}

void QuantifyScoreEntry::updatePreview() {
    if (m_preview)
        m_preview->setPlainText(composeRecordText());
}

void QuantifyScoreEntry::updateEntryButtons() {
    const QVector<int> selected = selectedEntryIndices();
    const bool hasSelection = !selected.isEmpty();
    const bool single = selected.size() == 1;
    if (auto *btn = findChild<QPushButton *>(QStringLiteral("btnEditEntry")))
        btn->setEnabled(single);
    if (auto *btn = findChild<QPushButton *>(QStringLiteral("btnRemoveEntry")))
        btn->setEnabled(hasSelection);
    if (auto *btn = findChild<QPushButton *>(QStringLiteral("btnMoveUp"))) {
        const int idx = single ? selected.first() : -1;
        btn->setEnabled(single && idx >= 0 && idx > blockStart(idx));
    }
    if (auto *btn = findChild<QPushButton *>(QStringLiteral("btnMoveDown"))) {
        const int idx = single ? selected.first() : -1;
        btn->setEnabled(single && idx >= 0 && idx + 1 < blockEnd(idx));
    }
}

void QuantifyScoreEntry::onHeaderClicked(int row, int column) {
    Q_UNUSED(column);
    if (!isHeaderRow(row))
        return;
    auto *item = m_table->item(row, 0);
    if (!item)
        return;
    // 单击块头切换折叠/展开；延迟执行以便识别双击（双击为编辑块）。
    m_pendingBlockKey = item->data(Qt::UserRole).toString();
    if (m_blockClickTimer)
        m_blockClickTimer->start();
}

void QuantifyScoreEntry::onBlockClickTimeout() {
    if (m_pendingBlockKey.isEmpty())
        return;
    toggleBlockCollapsed(m_pendingBlockKey);
    m_pendingBlockKey.clear();
}

void QuantifyScoreEntry::openBlockEditor(int headerRow) {
    if (!m_table || !m_cr)
        return;
    auto *headerItem = m_table->item(headerRow, 0);
    if (!headerItem)
        return;
    QVector<int> indices;
    for (int r = headerRow + 1; r < m_rowToEntry.size(); ++r) {
        if (isHeaderRow(r))
            break;
        if (m_rowToEntry.at(r) >= 0)
            indices.append(m_rowToEntry.at(r));
    }
    if (indices.isEmpty())
        return;
    std::sort(indices.begin(), indices.end());

    // 以块内第一条为模板（规则、附加信息、备注、分值）
    const QuantifyEntry seed = m_entries.at(indices.first());
    QMap<QString, QStringList> existing;
    QMap<QString, int> occurrences;
    for (int idx : indices) {
        existing[m_entries.at(idx).reason].append(m_entries.at(idx).target);
        ++occurrences[m_entries.at(idx).target];
    }

    m_editorEntryIndex = -1;
    beginEntryEditor(EditorBlock, &seed, headerRow, &occurrences);
}

void QuantifyScoreEntry::onTableCellChanged(QTableWidgetItem *item) {
    if (m_fillingTable || !item || !m_cr)
        return;
    const int row = item->row();
    if (row < 0 || row >= m_rowToEntry.size())
        return;
    const int idx = m_rowToEntry.at(row);
    if (idx < 0 || idx >= m_entries.size())
        return;

    if (item->column() == 2) {
        m_entries[idx].note = item->text().trimmed();
        item->setToolTip(m_entries[idx].note);
        updatePreview();
        setRecordStatus(QStringLiteral("备注已修改（尚未保存）"), false);
        return;
    }
    if (item->column() == 1) {
        // custom 的成员分值：写回该条目自己的分数（行内可覆盖块默认分数）。
        if (!m_entries.at(idx).custom)
            return;
        const QString raw = item->text().trimmed();
        if (!isScoreToken(raw)) {
            QMessageBox::warning(
                this, QStringLiteral("分值格式无效"),
                QStringLiteral("分值需带符号，例如 +1、-0.5。"));
            m_fillingTable = true;
            item->setText(m_entries.at(idx).score);
            m_fillingTable = false;
            setRecordStatus(QStringLiteral("分值未修改"), true);
            return;
        }
        const QString normalized =
            (raw.startsWith('-') ? QStringLiteral("-") : QStringLiteral("+")) +
            compactNumber(qAbs(raw.mid(1).toDouble()));
        m_entries[idx].score = normalized;
        m_fillingTable = true;
        item->setText(normalized);
        m_fillingTable = false;
        updatePreview();
        setRecordStatus(
            QStringLiteral("已单独设置 %1 的分值为 %2（尚未保存）")
                .arg(m_entries.at(idx).target, normalized),
            false);
        return;
    }
    if (item->column() != 0)
        return;

    // 校验对象名：学生缩写/姓名，或 组名-排除成员
    const QString input = item->text().trimmed();
    QStringList parts = input.split(QLatin1Char('-'));
    QString base = parts.takeFirst().trimmed();

    QString groupKey;
    if (m_cr->groups.contains(base)) {
        groupKey = base;
    } else {
        for (auto it = m_cr->groups.cbegin(); it != m_cr->groups.cend(); ++it) {
            if (it.value().name_ch == base) {
                groupKey = it.key();
                break;
            }
        }
    }

    QString normalized;
    QString error;
    if (!groupKey.isEmpty()) {
        auto git = m_cr->groups.constFind(groupKey);
        normalized = groupKey;
        for (QString part : parts) {
            part = part.trimmed();
            if (part.isEmpty())
                continue;
            QString abbr;
            if (m_cr->students.contains(part)) {
                abbr = part;
            } else {
                for (auto it = m_cr->students.cbegin();
                     it != m_cr->students.cend(); ++it) {
                    if (it.value().name_ch == part) {
                        abbr = it.key();
                        break;
                    }
                }
            }
            if (abbr.isEmpty() || !git.value().members.contains(abbr)) {
                error = QStringLiteral("“%1”不是小组 %2 的成员")
                            .arg(part, groupKey);
                break;
            }
            normalized += QLatin1Char('-') + abbr;
        }
    } else {
        QString abbr;
        if (m_cr->students.contains(base)) {
            abbr = base;
        } else {
            for (auto it = m_cr->students.cbegin();
                 it != m_cr->students.cend(); ++it) {
                if (it.value().name_ch == base) {
                    abbr = it.key();
                    break;
                }
            }
        }
        if (abbr.isEmpty())
            error = QStringLiteral("找不到学生或小组“%1”").arg(base);
        else if (!parts.isEmpty())
            error = QStringLiteral("学生对象不能带排除成员");
        else
            normalized = abbr;
    }

    if (!error.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("对象名称无效"), error);
        m_fillingTable = true;
        item->setText(m_entries.at(idx).target);
        m_fillingTable = false;
        setRecordStatus(error, true);
        return;
    }

    m_entries[idx].target = normalized;
    m_fillingTable = true;
    item->setText(normalized);
    m_fillingTable = false;
    updatePreview();
    setRecordStatus(
        QStringLiteral("对象已修改为 %1（尚未保存）").arg(normalized), false);
}

void QuantifyScoreEntry::onTableContextMenu(const QPoint &pos) {
    const QModelIndex index = m_table->indexAt(pos);
    if (!index.isValid())
        return;
    const int row = index.row();
    if (row < 0 || row >= m_rowToEntry.size())
        return;

    QMenu menu(this);
    if (isHeaderRow(row)) {
        auto *item = m_table->item(row, 0);
        if (!item)
            return;
        const QString key = item->data(Qt::UserRole).toString();
        const bool collapsed = m_collapsed.contains(key);
        menu.addAction(collapsed ? QStringLiteral("展开本块")
                                 : QStringLiteral("折叠本块"),
                       [this, key]() { toggleBlockCollapsed(key); });
        menu.addAction(QStringLiteral("全选本块（Ctrl 单击块头可累加）"),
                       [this, row]() { selectBlock(row); });
    } else {
        int headerRow = row;
        while (headerRow > 0 && !isHeaderRow(headerRow))
            --headerRow;
        if (!isHeaderRow(headerRow))
            return;
        auto *item = m_table->item(headerRow, 0);
        if (!item)
            return;
        const QString key = item->data(Qt::UserRole).toString();
        const bool collapsed = m_collapsed.contains(key);
        menu.addAction(collapsed ? QStringLiteral("展开本块")
                                 : QStringLiteral("折叠本块"),
                       [this, key]() { toggleBlockCollapsed(key); });
        menu.addAction(QStringLiteral("全选本块"),
                       [this, headerRow]() { selectBlock(headerRow); });
        menu.addSeparator();
        const QVector<int> selected = selectedEntryIndices();
        auto *removeAction =
            menu.addAction(QStringLiteral("删除选中条目（%1）")
                               .arg(selected.size()),
                           [this]() { onRemoveEntry(); });
        removeAction->setEnabled(!selected.isEmpty());
    }
    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

void QuantifyScoreEntry::onAddEntry() {
    if (m_rules.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("无法添加条目"),
                             QStringLiteral("规则目录中没有 .rule 文件。\n"
                                            "请先在「规则编辑」页创建规则。"));
        return;
    }
    beginEntryEditor(EditorAdd);
}

void QuantifyScoreEntry::onEditEntry() {
    const QVector<int> selected = selectedEntryIndices();
    if (selected.size() != 1)
        return;
    const int row = selected.first();
    if (row < 0 || row >= m_entries.size())
        return;
    m_editorEntryIndex = row;

    // 同块出现次数：编辑单行时也让“次数”显示该对象在当前块内的总条数。
    QMap<QString, int> occurrences;
    const QString key = blockKey(m_entries.at(row));
    for (const QuantifyEntry &entry : m_entries) {
        if (blockKey(entry) == key)
            ++occurrences[entry.target];
    }
    beginEntryEditor(EditorEdit, &m_entries.at(row), -1, &occurrences);
}

void QuantifyScoreEntry::beginEntryEditor(EntryEditorMode mode,
                                          const QuantifyEntry *src,
                                          int headerRow,
                                          const QMap<QString, int> *occurrences) {
    if (!m_entryEditor)
        return;
    QMap<QString, QStringList> existing;
    for (const QuantifyEntry &e : m_entries)
        existing[e.reason].append(e.target);

    m_editorMode = mode;
    m_editorHeaderRow = headerRow;
    if (mode == EditorAdd) {
        m_editorEntryIndex = -1;
        m_entryEditor->beginNew(m_rules, m_cr, &existing,
                                QStringLiteral("添加条目"));
    } else if (src) {
        m_entryEditor->beginEdit(
            m_rules, m_cr, &existing, *src,
            mode == EditorBlock ? QStringLiteral("编辑规则块")
                                : QStringLiteral("编辑条目"),
            occurrences);
    }
    updateEntryButtons();
}

void QuantifyScoreEntry::cancelEntryEditor() {
    if (!confirmDiscardEditor())
        return;
    discardEntryEditor();
}

bool QuantifyScoreEntry::confirmDiscardEditor() {
    if (!m_entryEditor || m_editorMode == EditorNone ||
        !m_entryEditor->isDirty())
        return true;
    const auto answer = QMessageBox::question(
        this, QStringLiteral("放弃更改"),
        QStringLiteral("当前编辑内容尚未应用到记录，是否丢弃这些更改？"),
        QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel);
    return answer == QMessageBox::Discard;
}

void QuantifyScoreEntry::discardEntryEditor() {
    m_editorMode = EditorNone;
    m_editorEntryIndex = -1;
    m_editorHeaderRow = -1;
    if (m_entryEditor)
        m_entryEditor->reset();
    updateEntryButtons();
}

void QuantifyScoreEntry::applyEntryEditor() {
    if (!m_entryEditor || m_editorMode == EditorNone)
        return;
    const QString error = m_entryEditor->validationMessage();
    if (!error.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("无法应用"), error);
        return;
    }
    const QVector<QuantifyEntry> newEntries = m_entryEditor->entries();

    switch (m_editorMode) {
    case EditorAdd:
        addEntriesToTable(newEntries,
                          !newEntries.isEmpty() && newEntries.first().custom);
        break;
    case EditorEdit: {
        const int row = m_editorEntryIndex;
        if (row < 0 || row >= m_entries.size()) {
            discardEntryEditor();
            return;
        }
        const bool oldCustom = m_entries.at(row).custom;
        const int oldBlockId = m_entries.at(row).blockId;
        replaceEntryAt(row, newEntries, oldCustom, oldBlockId);
        break;
    }
    case EditorBlock: {
        const int headerRow = m_editorHeaderRow;
        if (!m_table || headerRow < 0 || headerRow >= m_rowToEntry.size() ||
            !isHeaderRow(headerRow)) {
            discardEntryEditor();
            return;
        }
        QVector<int> indices;
        for (int r = headerRow + 1; r < m_rowToEntry.size(); ++r) {
            if (isHeaderRow(r))
                break;
            if (m_rowToEntry.at(r) >= 0)
                indices.append(m_rowToEntry.at(r));
        }
        if (indices.isEmpty()) {
            discardEntryEditor();
            return;
        }
        std::sort(indices.begin(), indices.end());
        const QuantifyEntry seed = m_entries.at(indices.first());

        QVector<QuantifyEntry> toInsert;
        for (const QuantifyEntry &srcEntry : newEntries) {
            QuantifyEntry entry = srcEntry;
            if (entry.custom)
                entry.blockId = seed.blockId;
            toInsert.append(entry);
        }

        const int insertAt = indices.first();
        QVector<int> reversed = indices;
        std::sort(reversed.begin(), reversed.end(), std::greater<int>());
        for (int idx : reversed)
            m_entries.removeAt(idx);

        // 块内每个对象按“次数”恢复为多行；先统计块外剩余的同键记录，
        // 避免把其他块里的相同记录再复制一遍。
        auto entryKeyOf = [this](const QuantifyEntry &entry) {
            return blockKey(entry) + QChar(0x1f) + entry.target;
        };
        QMap<QString, int> existingCounts;
        for (const QuantifyEntry &old : m_entries)
            ++existingCounts[entryKeyOf(old)];
        QMap<QString, int> desiredCounts;
        for (const QuantifyEntry &entry : toInsert)
            ++desiredCounts[entryKeyOf(entry)];

        int at = insertAt;
        int added = 0;
        QSet<QString> processed;
        for (const QuantifyEntry &entry : toInsert) {
            const QString entryKey = entryKeyOf(entry);
            if (processed.contains(entryKey))
                continue;
            processed.insert(entryKey);
            const int count =
                desiredCounts.value(entryKey) - existingCounts.value(entryKey, 0);
            for (int n = 0; n < count; ++n) {
                const int pos = qMin(at, m_entries.size());
                m_entries.insert(pos, entry);
                expandBlock(blockKey(entry));
                ++at;
                ++added;
            }
        }
        refreshTable();
        updatePreview();
        setRecordStatus(QStringLiteral("规则块已更新为 %1 条条目（尚未保存）")
                            .arg(added),
                        false);
        break;
    }
    default:
        break;
    }
    discardEntryEditor();
}

void QuantifyScoreEntry::addEntriesToTable(
    const QVector<QuantifyEntry> &dialogEntries, bool custom) {
    // custom 每次添加都作为独立的新块，不与已有块合并。
    const int batchBlockId = custom ? m_nextBlockId++ : -1;
    QVector<QuantifyEntry> prepared;
    for (const QuantifyEntry &src : dialogEntries) {
        QuantifyEntry entry = src;
        if (entry.custom)
            entry.blockId = batchBlockId;
        prepared.append(entry);
    }
    if (prepared.isEmpty()) {
        setRecordStatus(QStringLiteral("未勾选任何对象"), false);
        return;
    }

    auto entryKeyOf = [this](const QuantifyEntry &entry) {
        return blockKey(entry) + QChar(0x1f) + entry.target;
    };
    // “次数”表示该对象在目标块中应有的总条数：已有几条就补几条，
    // 新对象则一次写入指定条数（同一块内可有多行）。
    QMap<QString, int> existingCounts;
    for (const QuantifyEntry &old : m_entries)
        ++existingCounts[entryKeyOf(old)];
    QMap<QString, int> desiredCounts;
    for (const QuantifyEntry &entry : prepared)
        ++desiredCounts[entryKeyOf(entry)];

    int lastIndex = -1;
    int added = 0;
    QSet<QString> processed;
    for (const QuantifyEntry &entry : prepared) {
        const QString entryKey = entryKeyOf(entry);
        if (processed.contains(entryKey))
            continue;
        processed.insert(entryKey);
        const int count =
            desiredCounts.value(entryKey) - existingCounts.value(entryKey, 0);
        for (int n = 0; n < count; ++n) {
            const QString key = blockKey(entry);
            int insertIndex = m_entries.size();
            for (int i = m_entries.size() - 1; i >= 0; --i) {
                if (blockKey(m_entries.at(i)) == key) {
                    insertIndex = i + 1;
                    break;
                }
            }
            m_entries.insert(insertIndex, entry);
            expandBlock(key);
            lastIndex = insertIndex;
            ++added;
        }
    }
    if (added == 0) {
        setRecordStatus(QStringLiteral("所选对象均已存在，未新增条目"), false);
        return;
    }
    refreshTable();
    updatePreview();
    if (lastIndex >= 0)
        selectEntry(lastIndex);
    setRecordStatus(QStringLiteral("已添加 %1 条条目（尚未保存）").arg(added),
                    false);
}

void QuantifyScoreEntry::replaceEntryAt(
    int row, const QVector<QuantifyEntry> &dialogEntries, bool oldCustom,
    int oldBlockId) {
    m_entries.removeAt(row);
    QVector<QuantifyEntry> prepared;
    for (const QuantifyEntry &src : dialogEntries) {
        QuantifyEntry entry = src;
        if (entry.custom && oldCustom)
            entry.blockId = oldBlockId;
        prepared.append(entry);
    }
    if (prepared.isEmpty()) {
        refreshTable();
        updatePreview();
        setRecordStatus(QStringLiteral("条目已删除（尚未保存）"), false);
        return;
    }

    auto entryKeyOf = [this](const QuantifyEntry &entry) {
        return blockKey(entry) + QChar(0x1f) + entry.target;
    };
    QMap<QString, int> existingCounts;
    for (const QuantifyEntry &old : m_entries)
        ++existingCounts[entryKeyOf(old)];
    QMap<QString, int> desiredCounts;
    for (const QuantifyEntry &entry : prepared)
        ++desiredCounts[entryKeyOf(entry)];

    int lastIndex = -1;
    int added = 0;
    QSet<QString> processed;
    for (const QuantifyEntry &entry : prepared) {
        const QString entryKey = entryKeyOf(entry);
        if (processed.contains(entryKey))
            continue;
        processed.insert(entryKey);
        const int count =
            desiredCounts.value(entryKey) - existingCounts.value(entryKey, 0);
        for (int n = 0; n < count; ++n) {
            const QString key = blockKey(entry);
            int insertIndex = m_entries.size();
            for (int i = m_entries.size() - 1; i >= 0; --i) {
                if (blockKey(m_entries.at(i)) == key) {
                    insertIndex = i + 1;
                    break;
                }
            }
            m_entries.insert(insertIndex, entry);
            expandBlock(key);
            lastIndex = insertIndex;
            ++added;
        }
    }
    refreshTable();
    updatePreview();
    if (lastIndex >= 0)
        selectEntry(lastIndex);
    setRecordStatus(
        added == 1
            ? QStringLiteral("条目已修改（尚未保存）")
            : QStringLiteral("条目已修改，写入 %1 条（尚未保存）").arg(added),
        false);
}

void QuantifyScoreEntry::onRemoveEntry() {
    const QVector<int> selected = selectedEntryIndices();
    if (selected.isEmpty())
        return;
    for (int i = selected.size() - 1; i >= 0; --i) {
        const int index = selected.at(i);
        if (index >= 0 && index < m_entries.size())
            m_entries.removeAt(index);
    }
    refreshTable();
    updatePreview();
    setRecordStatus(QStringLiteral("已删除 %1 条条目（尚未保存）")
                        .arg(selected.size()),
                    false);
}

void QuantifyScoreEntry::onMoveUp() {
    const QVector<int> selected = selectedEntryIndices();
    if (selected.size() != 1)
        return;
    const int row = selected.first();
    if (row <= blockStart(row) || row >= m_entries.size())
        return;
    m_entries.swapItemsAt(row, row - 1);
    refreshTable();
    updatePreview();
    selectEntry(row - 1);
}

void QuantifyScoreEntry::onMoveDown() {
    const QVector<int> selected = selectedEntryIndices();
    if (selected.size() != 1)
        return;
    const int row = selected.first();
    if (row < 0 || row + 1 >= blockEnd(row))
        return;
    m_entries.swapItemsAt(row, row + 1);
    refreshTable();
    updatePreview();
    selectEntry(row + 1);
}

void QuantifyScoreEntry::onSaveRecord() {
    if (!m_doc) {
        setRecordStatus(QStringLiteral("配置未加载，无法保存"), true);
        return;
    }

    const QString content = composeRecordText();
    for (const QuantifyEntry &entry : m_entries) {
        if (entry.custom && entry.score.trimmed().isEmpty()) {
            QMessageBox::warning(
                this, QStringLiteral("无法保存"),
                QStringLiteral("custom 规则的条目缺少分值：%1").arg(entry.target));
            setRecordStatus(QStringLiteral("custom 条目缺少分值，未保存"), true);
            return;
        }
    }
    if (m_cr) {
        const CheckResult check = m_cr->isRecordValid(content);
        if (!check.success) {
            QMessageBox::warning(
                this, QStringLiteral("记录校验失败"),
                check.info +
                    QStringLiteral("\n\n请检查条目中的规则与对象是否存在。"));
            setRecordStatus(QStringLiteral("记录校验失败，未保存"), true);
            return;
        }
    }

    QString baseName = m_currentFile;
    const QDir dir(recordDirPath());
    if (baseName.isEmpty()) {
        // 文件名后缀固定对应周期：-1 每日、-2 每周、-3 每学期
        baseName =
            QStringLiteral("%1-%2")
                .arg(m_dateEdit->date().toString(QStringLiteral("yyyyMMdd")))
                .arg(periodSuffixOfType(currentRecordType()));
    }

    QString error;
    if (!writeRecordContent(baseName, content, &error)) {
        setRecordStatus(error, true);
        return;
    }

    m_currentFile = baseName;
    refreshFileList();
    if (m_cr)
        m_cr->refresh();
    emit dataChanged();
    setRecordStatus(QStringLiteral("已保存 %1.record").arg(baseName), false);
}

bool QuantifyScoreEntry::readRecordContent(const QString &baseName,
                                           QString *content,
                                           QString *error) const {
    const QString path =
        QDir(recordDirPath()).absoluteFilePath(baseName + QStringLiteral(".record"));
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("无法读取 %1：%2").arg(path, file.errorString());
        return false;
    }
    const QByteArray raw = file.readAll();
    file.close();

    QByteArray plain = raw;
    if (Encryptor::isEncrypted(raw)) {
        plain = Encryptor::decryptData(raw);
        if (plain.isEmpty() && !raw.isEmpty()) {
            if (error)
                *error = QStringLiteral("记录文件已加密，但解密失败（请检查私钥）");
            return false;
        }
    }
    if (content)
        *content = QString::fromUtf8(plain);
    return true;
}

bool QuantifyScoreEntry::writeRecordContent(const QString &baseName,
                                            const QString &content,
                                            QString *error) {
    QDir dir(recordDirPath());
    if (!dir.exists() && !QDir().mkpath(dir.absolutePath())) {
        if (error)
            *error = QStringLiteral("无法创建记录目录：%1").arg(dir.absolutePath());
        return false;
    }

    QByteArray out = content.toUtf8();
    // 与编辑页保持一致：记录目录只要存在加密文件，新文件也加密保存。
    if (Encryptor::hasEncryptedRecords(dir.absolutePath())) {
        out = Encryptor::encryptData(out);
        if (out.isEmpty()) {
            if (error)
                *error = QStringLiteral("加密保存失败，请检查私钥是否可用");
            return false;
        }
    }

    const QString path =
        dir.absoluteFilePath(baseName + QStringLiteral(".record"));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = QStringLiteral("无法写入 %1：%2").arg(path, file.errorString());
        return false;
    }
    file.write(out);
    file.close();
    return true;
}

void QuantifyScoreEntry::setRecordStatus(const QString &text, bool error) {
    if (!m_recordStatus)
        return;
    m_recordStatus->setText(text);
    m_recordStatus->setStyleSheet(
        error ? QStringLiteral("color:#c0392b;") : QStringLiteral("color:#666;"));
}

// =========================== 小组管理页 ===========================
void QuantifyScoreEntry::buildGroupTab(QWidget *tab) {
    auto *root = new QHBoxLayout(tab);
    root->setContentsMargins(0, 8, 0, 0);
    root->setSpacing(12);

    auto *leftBox = new QGroupBox(QStringLiteral("小组列表"), tab);
    auto *leftLayout = new QVBoxLayout(leftBox);
    m_groupList = new QListWidget(leftBox);
    leftLayout->addWidget(m_groupList);
    auto *btnRow = new QHBoxLayout;
    auto *newBtn = new QPushButton(QStringLiteral("新建小组"), leftBox);
    auto *delBtn = new QPushButton(QStringLiteral("删除小组"), leftBox);
    btnRow->addWidget(newBtn);
    btnRow->addWidget(delBtn);
    leftLayout->addLayout(btnRow);
    root->addWidget(leftBox, 1);

    auto *rightBox = new QGroupBox(QStringLiteral("小组信息"), tab);
    auto *rightLayout = new QVBoxLayout(rightBox);
    auto *form = new QFormLayout;
    m_groupKeyEdit = new QLineEdit(rightBox);
    m_groupKeyEdit->setPlaceholderText(QStringLiteral("英文组名，不能含 '-'"));
    form->addRow(QStringLiteral("组名"), m_groupKeyEdit);
    m_groupNameEdit = new QLineEdit(rightBox);
    m_groupNameEdit->setPlaceholderText(QStringLiteral("中文名"));
    form->addRow(QStringLiteral("中文名"), m_groupNameEdit);
    rightLayout->addLayout(form);

    rightLayout->addWidget(new QLabel(QStringLiteral("成员"), rightBox));
    m_groupMemberList = new QListWidget(rightBox);
    m_groupMemberList->setAlternatingRowColors(true);
    rightLayout->addWidget(m_groupMemberList, 1);

    auto *saveRow = new QHBoxLayout;
    saveRow->addStretch(1);
    auto *saveBtn = new QPushButton(QStringLiteral("保存小组"), rightBox);
    saveBtn->setStyleSheet(QStringLiteral(
        "QPushButton{background:#0078d4;color:white;border:none;border-radius:6px;"
        "padding:7px 18px;font-weight:bold;}QPushButton:hover{background:#006cbe;}"));
    saveRow->addWidget(saveBtn);
    rightLayout->addLayout(saveRow);

    m_groupStatus = new QLabel(rightBox);
    m_groupStatus->setStyleSheet(QStringLiteral("color:#666;"));
    rightLayout->addWidget(m_groupStatus);

    root->addWidget(rightBox, 2);

    connect(m_groupList, &QListWidget::itemSelectionChanged, this,
            &QuantifyScoreEntry::onGroupSelected);
    connect(newBtn, &QPushButton::clicked, this, &QuantifyScoreEntry::onNewGroup);
    connect(delBtn, &QPushButton::clicked, this,
            &QuantifyScoreEntry::onDeleteGroup);
    connect(saveBtn, &QPushButton::clicked, this,
            &QuantifyScoreEntry::onSaveGroup);

    clearGroupEditor(true);
    setGroupStatus(QStringLiteral("新建小组或选择一个已有小组"), false);
}

void QuantifyScoreEntry::refreshGroupList(const QString &selectKey) {
    if (!m_groupList)
        return;
    m_loading = true;
    m_groupList->clear();

    const QDir dir(groupDirPath());
    const QStringList files =
        dir.entryList(QStringList() << QStringLiteral("*.group"), QDir::Files,
                      QDir::Name);
    // 组名匹配 group1、group2… 的小组参与「主小组」判定（与导出统一名单的规则一致）。
    const QRegularExpression mainGroupRe(
        QStringLiteral("^group(\\d+)$"),
        QRegularExpression::CaseInsensitiveOption);
    for (const QString &fileName : files) {
        const QString base = QFileInfo(fileName).baseName();
        QString display = base;
        QFile file(dir.absoluteFilePath(fileName));
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString firstLine =
                QString::fromUtf8(file.readLine()).trimmed();
            file.close();
            const QStringList parts =
                firstLine.split(' ', Qt::SkipEmptyParts);
            if (parts.size() >= 2)
                display = QStringLiteral("%1 (%2)").arg(parts.value(1), base);
        }
        const bool isMainGroup = mainGroupRe.match(base).hasMatch();
        if (isMainGroup)
            display += QStringLiteral("（主小组）");
        auto *item = new QListWidgetItem(display, m_groupList);
        item->setData(Qt::UserRole, base);
        if (isMainGroup)
            item->setToolTip(QStringLiteral(
                "主小组：导出到统一名单时，系统只把组名形如 group1、group2…"
                "（group*）的小组纳入主小组判定，并按编号从小到大取第一个包含"
                "该学生的小组。"));
    }
    m_loading = false;

    if (!selectKey.isEmpty()) {
        for (int i = 0; i < m_groupList->count(); ++i) {
            if (m_groupList->item(i)->data(Qt::UserRole).toString() ==
                selectKey) {
                m_groupList->setCurrentRow(i);
                break;
            }
        }
    } else if (m_groupList->count() > 0) {
        m_groupList->setCurrentRow(0);
    }
}

void QuantifyScoreEntry::onGroupSelected() {
    if (m_loading)
        return;
    auto *item = m_groupList->currentItem();
    if (!item)
        return;
    loadGroupEditor(item->data(Qt::UserRole).toString());
}

void QuantifyScoreEntry::loadGroupEditor(const QString &key) {
    const QString path =
        QDir(groupDirPath()).absoluteFilePath(key + QStringLiteral(".group"));
    QFile file(path);
    QStringList lines;
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        while (!file.atEnd())
            lines.append(QString::fromUtf8(file.readLine()).trimmed());
        file.close();
    }
    if (lines.isEmpty()) {
        clearGroupEditor(true);
        setGroupStatus(QStringLiteral("无法读取小组文件：%1").arg(path), true);
        return;
    }

    const QStringList parts = lines.first().split(' ', Qt::SkipEmptyParts);
    m_groupNew = false;
    m_editingGroup = key;
    m_groupKeyEdit->setText(parts.value(0, key));
    m_groupKeyEdit->setReadOnly(true);
    m_groupNameEdit->setText(parts.mid(1).join(' '));
    rebuildMemberList(lines.mid(1));
    setGroupStatus(QStringLiteral("正在编辑组 %1").arg(key), false);
}

void QuantifyScoreEntry::clearGroupEditor(bool isNew) {
    m_groupNew = isNew;
    m_editingGroup.clear();
    if (m_groupKeyEdit) {
        m_groupKeyEdit->clear();
        m_groupKeyEdit->setReadOnly(!isNew);
    }
    if (m_groupNameEdit)
        m_groupNameEdit->clear();
    rebuildMemberList({});
}

void QuantifyScoreEntry::rebuildMemberList(const QStringList &selected) {
    if (!m_groupMemberList)
        return;
    m_groupMemberList->clear();
    if (!m_cr)
        return;
    for (auto it = m_cr->students.cbegin(); it != m_cr->students.cend(); ++it) {
        auto *item = new QListWidgetItem(
            studentLabel(it.key(), it.value().name_ch), m_groupMemberList);
        item->setData(Qt::UserRole, it.key());
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(selected.contains(it.key()) ? Qt::Checked
                                                       : Qt::Unchecked);
    }
    // 保留名单中已不存在的旧成员，避免保存时静默丢失。
    for (const QString &member : selected) {
        if (m_cr->students.contains(member))
            continue;
        auto *item = new QListWidgetItem(member + QStringLiteral("（名单中不存在）"),
                                         m_groupMemberList);
        item->setData(Qt::UserRole, member);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
        item->setForeground(QBrush(QColor(0x999999)));
    }
}

QStringList QuantifyScoreEntry::checkedMembers() const {
    QStringList members;
    if (!m_groupMemberList)
        return members;
    for (int i = 0; i < m_groupMemberList->count(); ++i) {
        auto *item = m_groupMemberList->item(i);
        if (item->checkState() == Qt::Checked)
            members.append(item->data(Qt::UserRole).toString());
    }
    return members;
}

void QuantifyScoreEntry::onNewGroup() {
    m_groupList->clearSelection();
    clearGroupEditor(true);
    m_groupKeyEdit->setFocus();
    setGroupStatus(QStringLiteral("填写组名并勾选成员后保存"), false);
}

void QuantifyScoreEntry::onDeleteGroup() {
    if (m_groupNew || m_editingGroup.isEmpty())
        return;
    const QString path = QDir(groupDirPath())
                             .absoluteFilePath(m_editingGroup +
                                               QStringLiteral(".group"));
    if (QMessageBox::question(
            this, QStringLiteral("删除小组"),
            QStringLiteral("确定删除小组 %1 吗？").arg(m_editingGroup)) !=
        QMessageBox::Yes)
        return;

    if (!QFile::remove(path)) {
        setGroupStatus(QStringLiteral("删除失败：%1").arg(path), true);
        return;
    }
    clearGroupEditor(true);
    refreshGroupList();
    if (m_cr)
        m_cr->refresh();
    emit dataChanged();
    setGroupStatus(QStringLiteral("小组已删除"), false);
}

void QuantifyScoreEntry::onSaveGroup() {
    if (!m_doc) {
        setGroupStatus(QStringLiteral("配置未加载，无法保存"), true);
        return;
    }
    const QString key = m_groupKeyEdit->text().trimmed();
    const QString name = m_groupNameEdit->text().trimmed();

    if (key.isEmpty()) {
        setGroupStatus(QStringLiteral("组名不能为空"), true);
        return;
    }
    if (key.contains(QLatin1Char('-')) || key.contains(' ')) {
        setGroupStatus(QStringLiteral("组名不能包含 '-' 或空格"), true);
        return;
    }
    if (name.isEmpty()) {
        setGroupStatus(QStringLiteral("中文名不能为空（插件读取组文件时需要）"), true);
        return;
    }
    if (name.contains(' ')) {
        setGroupStatus(QStringLiteral("中文名不能包含空格（插件只读取第一个字段）"), true);
        return;
    }
    if (m_cr && m_cr->students.contains(key)) {
        setGroupStatus(QStringLiteral("组名与学缩写冲突：%1").arg(key), true);
        return;
    }

    QDir dir(groupDirPath());
    if (!dir.exists() && !QDir().mkpath(dir.absolutePath())) {
        setGroupStatus(QStringLiteral("无法创建小组目录"), true);
        return;
    }

    if (m_groupNew && QFile::exists(dir.absoluteFilePath(key + ".group"))) {
        setGroupStatus(QStringLiteral("小组 %1 已存在").arg(key), true);
        return;
    }

    QStringList lines;
    lines.append(QStringLiteral("%1 %2").arg(key, name));
    for (const QString &member : checkedMembers())
        lines.append(member);

    QFile file(dir.absoluteFilePath(key + QStringLiteral(".group")));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setGroupStatus(QStringLiteral("无法写入小组文件"), true);
        return;
    }
    file.write((lines.join('\n') + '\n').toUtf8());
    file.close();

    m_groupNew = false;
    m_editingGroup = key;
    m_groupKeyEdit->setReadOnly(true);
    refreshGroupList(key);
    if (m_cr)
        m_cr->refresh();
    emit dataChanged();
    setGroupStatus(QStringLiteral("小组 %1 已保存（%2 名成员）")
                       .arg(key)
                       .arg(checkedMembers().size()),
                   false);
}

void QuantifyScoreEntry::setGroupStatus(const QString &text, bool error) {
    if (!m_groupStatus)
        return;
    m_groupStatus->setText(text);
    m_groupStatus->setStyleSheet(
        error ? QStringLiteral("color:#c0392b;") : QStringLiteral("color:#666;"));
}
