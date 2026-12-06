/**
 * @file quantify.cpp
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
#include "quantify.h"
#include "WECore/metadata/wmetadocument.h"
#include "WECore/plugin/wplugin.h"
#include "WECore/plugin/wplugindata.h"
#include <QDir>
#include <QFile>
using namespace we;
using namespace we::Consts;
using namespace Quantify::Consts;
///
/// \brief Quantify::resolvePath
/// \param doc
/// \param relativePath
/// \return
///
/// 返回 <root>/<sub>；当插件库根目录未设置时返回空 QDir。
static QDir packageSubDir(WMetaDocument *doc, const QString &sub) {
    // 根目录优先由插件实例运行时推导，旧 DirRoot 仅在无实例上下文时兜底。
    const QString root = Quantify::getConfigDir(doc).path();
    if (root.isEmpty())
        return QDir();
    return QDir(QDir(root).filePath(sub));
}

QString Quantify::resolvePath(WMetaDocument *doc, const QString &relativePath) {
    if (!doc)
        return relativePath;
    // 业务路径（学期目录/附加程序/模板等）相对于包的数据目录 <root>/data。
    QDir baseDir = getDataDir(doc);
    if (baseDir.path().isEmpty())
        return relativePath;
    return QDir::cleanPath(baseDir.filePath(relativePath));
}
///
/// \brief Quantify::resolvePathWithKey
/// \param doc
/// \param key
/// \return
///
QDir Quantify::resolvePathWithKey(WMetaDocument *doc, const QString &key) {
    return resolvePath(doc, doc->value(key).toString());
}

QDir Quantify::getConfigDir(WMetaDocument *doc) {
    // 包存储根由框架在运行时推导（<模块目录>/data/<local-uuid>/data），不再持久化
    // 绝对路径，避免移动目录后失效。仅在无实例上下文时回退旧的兼容键。
    if (PPlugin && !PPlugin->localUuid().isNull())
        return PPlugin->libraryDir();
    return QDir(doc ? doc->value(DirRoot).toString() : QString());
}

bool Quantify::setConfigDir(we::WMetaDocument *doc, QString path) {
    Q_UNUSED(path);
    // 旧版本把绝对路径写进了业务配置；这里主动清除，不再写入任何路径。
    return doc && doc->remove(DirRoot);
}

QDir Quantify::getTermDir(we::WMetaDocument *doc)
{
    return resolvePath(doc, doc->value(DirPath).toString());
}

QDir Quantify::getDataDir(we::WMetaDocument *doc) {
    // 业务数据位于插件库的 data 子目录：<root>/data
    return packageSubDir(doc, SubData);
}
QDir Quantify::getSubConfigDir(we::WMetaDocument *doc) {
    // 配置位于插件库的 config 子目录：<root>/config
    return packageSubDir(doc, SubConfig);
}
QDir Quantify::getLogsDir(we::WMetaDocument *doc) {
    // 日志位于插件库的 logs 子目录：<root>/logs
    return packageSubDir(doc, SubLogs);
}
QDir Quantify::getTempDir(we::WMetaDocument *doc) {
    // 临时文件位于插件库的 temp 子目录：<root>/temp
    return packageSubDir(doc, SubTemp);
}

QString Quantify::blankCustomRuleContent(const QString &engine) {
    if (engine == EngineJS) {
        return QStringLiteral(
            "({\n"
            "    reason: 'custom',\n"
            "    reason_ch: '自定义',\n"
            "    daily: function(ctx) {\n"
            "        // 无规则\n"
            "        return ctx;\n"
            "    },\n"
            "    weekly: function(ctx) {\n"
            "        // 无规则\n"
            "        return ctx;\n"
            "    },\n"
            "    termly: function(ctx) {\n"
            "        // 无规则\n"
            "        return ctx;\n"
            "    },\n"
            "})\n");
    }
    return QStringLiteral("custom 自定义\n-\n-\n-\n-\n");
}

bool Quantify::writeBlankCustomRule(const QDir &termDir, const QString &engine,
                                    bool overwrite) {
    if (termDir.path().isEmpty())
        return false;
    const QDir ruleDir(termDir.filePath(DirRule));
    if (!ruleDir.exists() && !QDir().mkpath(ruleDir.absolutePath()))
        return false;
    const QString path = ruleDir.filePath(QStringLiteral("custom.rule"));
    if (!overwrite && QFile::exists(path))
        return true;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return false;
    file.write(blankCustomRuleContent(engine).toUtf8());
    file.close();
    return true;
}
