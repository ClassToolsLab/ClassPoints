/**
 * @file quantifyhelptwindow.h
 * @brief 帮助对话框
 *
 * @author ClassToolsLab
 * @date 2026-05-16
 * @version 2.0.0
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
#ifndef QUANTIFYHELPDIALOG_H
#define QUANTIFYHELPDIALOG_H
#include <QDialog>
#include <QDir>
#include <QString>

#include "WECore/def/wedef.h"

QT_BEGIN_NAMESPACE
namespace Ui {
class QuantifyHelpDialog;
}
QT_END_NAMESPACE

class QuantifyHelpDialog : public QDialog {
    Q_OBJECT

public:
    explicit QuantifyHelpDialog(we::WMetaDocument *doc,
                                QWidget *parent = nullptr);
    ~QuantifyHelpDialog();

protected:
    /// Re-renders the pages with the palette of the new theme.
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    // 初始化各个标签页
    void setupIntroTab();
    void setupQuickStartTab();
    void setupQuantifyTab();
    void setupRecordTab();
    void setupRuleTab();
    void setupGroupTab();
    void setupConfigTab();
    void setupNamelistTab();
    void setupSecurityTab();
    void setupAboutTab();

    Ui::QuantifyHelpDialog *ui;
    we::WMetaDocument *m_doc;
    /// Set while a deferred theme re-render is queued.
    bool m_themeRefreshPending = false;
    /// Palette signature the pages were last rendered with.
    QString m_renderedSignature;
};

#endif // QUANTIFYHELPDIALOG_H
