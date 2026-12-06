/**
 * @file quantifyeditwindow.h
 * @brief 考勤记录/规则/组文件编辑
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
#ifndef QUANTIFYEDITWINDOW_H
#define QUANTIFYEDITWINDOW_H
#include <QDesktopServices>
#include <QFileDialog>
#include <QStandardPaths>
#include <QWidget>

#include "WECore/metadata/wmetadocument.h"
#include "classrecord.h"
#include "qcalendarwidget.h"
#include "qpainter.h"
#include "qstyleditemdelegate.h"
#include "quantify.h"

class CalendarDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    explicit CalendarDelegate(QObject *parent = nullptr) : QStyledItemDelegate(parent) {}
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};

enum InputType { TYPE_RULE, TYPE_RECORD };
namespace Ui {
class QuantifyEditWindow;
}

class QuantifyDisplayWindow;
class QuantifyEditWindow : public QWidget {
    Q_OBJECT

public:
    explicit QuantifyEditWindow(QWidget *parent = nullptr);
    ~QuantifyEditWindow();
    void initialize(const Quantify::QuantifyComponents &components,
                    const Quantify::QuantifyUI &ui);
    void setClassRecord(ClassRecord *cr);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    // 主题/调色板切换时重新生成日历样式，避免 Fluent 等风格下前景色丢失。
    void changeEvent(QEvent *event) override;

private slots:
    void on_comboBox_editTextChanged(const QString &arg1);
    void on_btnTemplate_clicked();
    void on_btnCheck_clicked();
    void on_textEdit_textChanged();
    void on_btnSave_clicked();
    void on_btnOpen_clicked();
    void on_btnClear_clicked();
    void on_addonButton_clicked();
    void on_keyboardButton_clicked();
    void on_calendarWidget_clicked(const QDate &date);
    void on_tabWidget_currentChanged(int index);
    void onNamelistButtonClicked();
    void on_calendarWidget_activated(const QDate &date); // 双击/回车触发
    void on_btnFile1_clicked();
    void on_btnFile2_clicked();
    void on_btnFile3_clicked();






public slots:
    void onUpdateSecurityInfo();

private:
    void navigateToLatestRecord();
    void replaceTextEditContent(const QString &text);
    QString getCurrentFileExtension() const;
    QString getCurrentFileFilter() const;
    QDir getCurrentDirectoryPath() const;
    QString readFileWithDecryption(const QString &filePath, bool isRecord) const;
    bool writeFileWithEncryption(const QString &filePath, const QString &content,
                                 bool isRecord) const;
    void loadRecordFileByIndex(int index);
    void loadNamelistButtons();          // 从 cr 加载姓名按钮
    void updateCalendarColors();         // 更新日历颜色
    void applyCalendarStyle();           // 按当前主题重建日历样式
    QMap<QDate, int> countRecordFiles(); // 统计规则文件数量
    void updateSecurityInfo();
    InputType inType = TYPE_RULE;
    bool isChecked = false;

    ClassRecord *cr = nullptr;
    we::WMetaDocument *doc = nullptr;
    QuantifyDisplayWindow *displayWnd = nullptr;
    Ui::QuantifyEditWindow *ui;
};

#endif // QUANTIFYEDITWINDOW_H
