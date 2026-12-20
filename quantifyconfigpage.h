/**
 * @file quantifyconfigpage.h
 * @brief 量化插件设置页（基于 WECore WConfig）
 *
 * 把原 QuantifySettingWindow 的可见设置与动作按钮迁移到 WConfig：
 * 值项（路径/工具/模板/规则引擎）用 WConfig 值项表达，加密/私钥状态用只读
 * label 项展示，全部操作按钮用 WConfig 的 Action 项表达，由内嵌的
 * WConfigWidget 统一渲染。
 *
 * 为了尽量不改动原有代码：
 *  - 数据源仍为 WMetaDocument（统一存储根下的 config.json），本页在保存时同步回它；
 *  - 动作项复用原 QuantifySettingWindow 的私有槽（经 QMetaObject 调用），
 *    因此密钥/备份/日志/迁移等既有逻辑一行未改。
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
#ifndef QUANTIFYCONFIGPAGE_H
#define QUANTIFYCONFIGPAGE_H

#include <QStringList>
#include <QWidget>

#include "WECore/metadata/wmetadocument.h"

class QLabel;
class QuantifySettingWindow;

namespace we::config {
class WConfig;
class WConfigTemplate;
class WConfigWidget;
} // namespace we::config

class QuantifyConfigPage : public QWidget {
    Q_OBJECT
public:
    QuantifyConfigPage(we::WMetaDocument *doc, QuantifySettingWindow *backend,
                       QWidget *parent = nullptr);
    ~QuantifyConfigPage() override;

    // 供外部（QuantifyDialog）在需要时重新对齐数据
    void reloadFromDoc();

signals:
    void settingsChanged();                // 值已保存（需要重建 ClassRecord 等）
    void requestDialogRestart();           // 动作项请求重启插件
    void unsavedChangesChanged(bool hasUnsaved);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void buildTemplate();
    void buildGroups();       // 在 initialize 之后把各项按区块分组（复刻原网格布局）
    QStringList refreshTermOptions(); // 刷新操行路径下拉选项，返回当前选项列表
    void seedFromDoc();       // WMetaDocument -> WConfig（临时值）
    void writeBackToDoc();    // WConfig -> WMetaDocument 并落盘
    void syncToBackend();     // WConfig -> 原设置窗口控件（供动作槽读取）
    void syncFromBackend();   // 原设置窗口控件 -> WConfig 临时值（仅动作改动项）
    void updateKeyStatus();   // 刷新只读的「私钥状态」
    void updateEncryptionStatus(); // 刷新只读的「加密状态」（程序自动判定）
    void invokeBackend(const char *slot);
    void onTemporaryChanged();
    void onAccepted();
    void onRejected();

    we::WMetaDocument *m_doc = nullptr;
    QuantifySettingWindow *m_backend = nullptr;
    we::config::WConfigTemplate *m_template = nullptr;
    we::config::WConfig *m_config = nullptr;
    we::config::WConfigWidget *m_widget = nullptr;
    QLabel *m_unsavedHint = nullptr;   // 有未保存修改时的底部提示
    bool m_loading = false;
};

#endif // QUANTIFYCONFIGPAGE_H