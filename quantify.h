/**
 * @file quantify.h
 * @brief 辅助函数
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
#ifndef QUANTIFY_H
#define QUANTIFY_H
#include "WECore/metadata/wmetadocument.h"

#include <QDir>

class ClassRecord;
class Encryptor;
class Logger;

class QuantifyDialog;
class QuantifyDisplayWindow;
class QuantifyEditWindow;
class QuantifySettingWindow;
class QuantifyHelpDialog;
class QuantifyDisplayViewDialog;

namespace Quantify {
namespace Consts {
const QString DirRecord = "record";         // <root>/data/<term>/record/
const QString DirRule = "rule";             // <root>/data/<term>/rule/
const QString DirGroup = "group";           // <root>/data/<term>/group/
const QString DirAddon = "addon";          // <root>/data/addon/
const QString DirTemplate = "template";     // <root>/data/template/
const QString DirPath = "path";             // <root>/data/<term>/
const QString VarEngine = "engine";         // js/native
const QString VarEncryption = "encryption"; // bool
const QString EngineNative = "native";
const QString EngineJS = "js";

// 插件库 <root> 下的标准子目录（由框架创建）。
const QString SubConfig = "config"; // <root>/config
const QString SubTemp = "temp";     // <root>/temp
const QString SubLogs = "logs";     // <root>/logs
const QString SubData = "data";     // <root>/data（业务数据）
}; // namespace Consts

class QuantifyComponents {
public:
    we::WMetaDocument *config = nullptr;
    ClassRecord *classRecord = nullptr;
    Encryptor *encryptor = nullptr;
    Logger *logger = nullptr;
};

class QuantifyUI {
public:
    QuantifyDialog *mainDialog = nullptr;
    QuantifyDisplayWindow *displayWindow = nullptr;
    QuantifyEditWindow *editWindow = nullptr;
    QuantifySettingWindow *settingWindow = nullptr;
    QuantifyHelpDialog *helpDialog = nullptr;
};

/// 配置项（path/addon/template）缺失或为空时使用的默认值。
QString defaultConfigValue(const QString &key);
/// 读取配置项；为空时返回默认值（仅 path/addon/template 有默认值）。
QString configValue(we::WMetaDocument *doc, const QString &key);
/// 将 path/addon/template 的空值补为默认值并写入文档，返回是否有改动。
bool fillDefaultConfigValues(we::WMetaDocument *doc);

QString resolvePath(we::WMetaDocument *doc, const QString &relativePath);
/// 包存储根 <root>（插件库目录 <local-uuid>/data）。
QDir getConfigDir(we::WMetaDocument *doc);
QDir getTermDir(we::WMetaDocument *doc);
QDir resolvePathWithKey(we::WMetaDocument *doc, const QString &key);

/// 包存储根下的标准子目录：<root>/data、<root>/config、<root>/logs、<root>/temp。
QDir getDataDir(we::WMetaDocument *doc);
QDir getSubConfigDir(we::WMetaDocument *doc);
QDir getLogsDir(we::WMetaDocument *doc);
QDir getTempDir(we::WMetaDocument *doc);

/// custom 规则不允许在可视化界面中编辑，统一使用空白且合法的规则文件。
/// engine 为 "js" 时写入 JS 规则，否则写入 native 规则。
QString blankCustomRuleContent(const QString &engine);
/// 在学期目录的 rule/ 下创建/覆盖 custom.rule；overwrite 为 false 时仅在缺失时创建。
bool writeBlankCustomRule(const QDir &termDir, const QString &engine,
                          bool overwrite = true);

} // namespace Quantify

#endif // QUANTIFY_H