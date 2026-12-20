/**
 * @file quantifyconfigpage.cpp
 * @brief 量化插件设置页（基于 WECore WConfig）实现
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
#include "quantifyconfigpage.h"

#include "encryptor.h"
#include "quantify.h"
#include "quantifysettingwindow.h"

#include "WECore/config/WConfig.h"
#include "WECore/config/WConfigDocument.h"
#include "WECore/config/WConfigGroupWidget.h"
#include "WECore/config/WConfigItemInfo.h"
#include "WECore/config/WConfigItemWidget.h"
#include "WECore/config/WConfigTemplate.h"
#include "WECore/config/WConfigViewer.h"
#include "WECore/config/WConfigWidget.h"
#include "WECore/plugin/wplugin.h"
#include "WECore/plugin/wplugindata.h"
#include "WECore/config/WCoreSettings.h"
#include "WECore/style/wstyle.h"
#include "WECore/we/we.h"
#include "WECore/we/weclass.h"

#include "WECore/config/WConfigDataBase.h"
#include "WECore/config/WConfigDataSelect.h"

#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileInfoList>
#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QRegularExpression>
#include <QShowEvent>
#include <QVBoxLayout>

#include <algorithm>

using namespace we;
using namespace we::config;
using namespace Quantify;
using namespace Quantify::Consts;

namespace {
// 值项 key（与 WMetaDocument 的键一一对应）
const QString kPath = QStringLiteral("path");
const QString kAddon = QStringLiteral("addon");
const QString kTemplate = QStringLiteral("template");
const QString kEngine = QStringLiteral("engine");
const QString kEncryption = QStringLiteral("encryption");
const QString kKeyStatus = QStringLiteral("keyStatus");
const QString kDefaultTermName = QStringLiteral("term1");

bool isTermDirectory(const QDir &dir) {
    if (!dir.exists())
        return false;
    return dir.exists(DirRule) || dir.exists(DirRecord) || dir.exists(DirGroup) ||
           QFile::exists(dir.filePath(QStringLiteral("namelist.json")));
}

// 列出可选学期目录：扫描 <data> 下看起来是学期目录的子目录，并补充默认
// term1 与当前值。返回值即下拉框存储值（统一为 "./termN" 形式，自定义/绝对
// 路径保留原值）。
QStringList termSelectOptions(we::WMetaDocument *doc, const QString &currentValue) {
    QStringList names;
    const QDir dataDir = getDataDir(doc);
    if (dataDir.exists()) {
        const QFileInfoList entries =
            dataDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo &fi : entries) {
            const QString name = fi.fileName();
            if (name.compare(DirAddon, Qt::CaseInsensitive) == 0 ||
                name.compare(DirTemplate, Qt::CaseInsensitive) == 0)
                continue;
            if (isTermDirectory(QDir(fi.absoluteFilePath())))
                names.append(name);
        }
    }
    names.append(kDefaultTermName);

    const QString current = currentValue.trimmed();
    if (!current.isEmpty()) {
        const QString cleaned = QDir::cleanPath(current);
        if (!QDir::isAbsolutePath(current) &&
            !cleaned.startsWith(QStringLiteral(".."))) {
            QString bare = cleaned;
            if (bare.startsWith(QStringLiteral("./")))
                bare = bare.mid(2);
            if (!bare.isEmpty() && !bare.contains(QLatin1Char('/')) &&
                !bare.contains(QLatin1Char('\\')))
                names.append(bare);
        }
    }
    names.removeDuplicates();
    std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) {
        static const QRegularExpression re(QStringLiteral("^(.*?)(\\d+)$"));
        const QRegularExpressionMatch ma = re.match(a);
        const QRegularExpressionMatch mb = re.match(b);
        if (ma.hasMatch() && mb.hasMatch() &&
            ma.captured(1) == mb.captured(1))
            return ma.captured(2).toInt() < mb.captured(2).toInt();
        return a < b;
    });

    QStringList options;
    for (const QString &name : names)
        options.append(QStringLiteral("./") + name);

    // 兼容绝对路径或其它自定义相对路径：作为选项保留，避免打开设置页时被吞掉。
    if (!current.isEmpty()) {
        bool mappedToTermOption = false;
        if (!current.contains(QLatin1Char('/')) &&
            !current.contains(QLatin1Char('\\')) &&
            !QDir::isAbsolutePath(current)) {
            mappedToTermOption = true; // 裸目录名已映射为 "./<name>"
        } else if (current.startsWith(QStringLiteral("./")) ||
                   current.startsWith(QStringLiteral(".\\"))) {
            QString bare = QDir::cleanPath(current);
            if (bare.startsWith(QStringLiteral("./")))
                bare = bare.mid(2);
            mappedToTermOption =
                !bare.contains(QLatin1Char('/')) && names.contains(bare);
        }
        if (!mappedToTermOption && !options.contains(current))
            options.append(current);
    }
    return options;
}

// 把当前值规范成下拉框里的选项值：裸目录名映射为 "./termN"。
QString normalizeTermSelection(const QString &value,
                               const QStringList &options) {
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty())
        return defaultConfigValue(DirPath);
    if (options.contains(trimmed))
        return trimmed;
    const QString cleaned = QDir::cleanPath(trimmed);
    if (options.contains(cleaned))
        return cleaned;
    if (!cleaned.contains(QLatin1Char('/')) &&
        !cleaned.contains(QLatin1Char('\\')) &&
        !QDir::isAbsolutePath(cleaned)) {
        const QString canonical = QStringLiteral("./") + cleaned;
        if (options.contains(canonical))
            return canonical;
    }
    return trimmed;
}

// 「关于」页内容：由设置模板中的容器型 display 项承载。
QWidget *buildAboutPanel(QWidget *parent) {
    auto *panel = new QWidget(parent);
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    QString name = QStringLiteral("ClassPoints");
    QString desc = QStringLiteral("班级量化评分工具");
    QString version;
    QString author;
    QString homepage;
    if (PPlugin) {
        if (!PPlugin->name().isEmpty())
            name = PPlugin->name();
        if (!PPlugin->desc().isEmpty())
            desc = PPlugin->desc();
        version = PPlugin->version();
        author = PPlugin->author();
        homepage = PPlugin->getMetaData(
                       QString::fromLatin1(we::Consts::Plugin::Homepage))
                       .toString();
    }

    auto *title = new QLabel(name, panel);
    QFont titleFont = title->font();
    titleFont.setPointSize(titleFont.pointSize() + 4);
    titleFont.setBold(true);
    title->setFont(titleFont);

    auto *descLabel = new QLabel(desc, panel);
    descLabel->setWordWrap(true);
    descLabel->setVisible(!desc.isEmpty());

    QString meta = QStringLiteral("版本：%1")
                       .arg(version.isEmpty() ? QStringLiteral("-") : version);
    if (!author.isEmpty())
        meta += QStringLiteral("<br/>作者：%1").arg(author);
    if (!homepage.isEmpty())
        meta += QStringLiteral("<br/>主页：<a href=\"%1\">%1</a>").arg(homepage);
    auto *metaLabel = new QLabel(meta, panel);
    metaLabel->setWordWrap(true);
    metaLabel->setOpenExternalLinks(true);
    metaLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);

    auto *license = new QLabel(
        QStringLiteral("本程序使用 GNU Lesser General Public License v3.0 发布。"),
        panel);
    license->setWordWrap(true);
    QFont licenseFont = license->font();
    licenseFont.setPointSize(licenseFont.pointSize() - 1);
    license->setFont(licenseFont);

    layout->addWidget(title);
    layout->addWidget(descLabel);
    layout->addWidget(metaLabel);
    layout->addWidget(license);
    layout->addStretch();
    return panel;
}
} // namespace

QuantifyConfigPage::QuantifyConfigPage(WMetaDocument *doc,
                                       QuantifySettingWindow *backend,
                                       QWidget *parent)
    : QWidget(parent), m_doc(doc), m_backend(backend) {
    buildTemplate();

    // 作为 Active main widget（独立应用）时，由本插件把 WECore 基础设置与样式
    // 模板一并构建进自己的设置模板（与 WStyle 的做法一致），设置页因此同时显示
    // 基础设置、样式和本插件设置；在 ClassSuite 中只显示本插件设置。
    if (PPlugin &&
        (PPlugin->isActiveMainWidget() ||
         PPlugin->initArg() == QStringLiteral("start"))) {
        we::config::WCoreSettings::buildTemplate(*m_template);
        we::style::WStyle::buildTemplate(
            *m_template, QString::fromLatin1(we::Consts::Config::Style));
    }

    // 镜像子配置：独立保存在 <root>/settings.json。
    QDir configDir = PPlugin->configDir();
    QDir().mkpath(configDir.absolutePath());
    const QString subConfigPath =
        configDir.filePath(QStringLiteral("settings.json"));

    m_config = new WConfig(this);
    m_config->initialize(subConfigPath, m_template);
    buildGroups(); // 模板不会拷贝分组，需在 initialize 之后挂到文档根上

    // 用当前 WMetaDocument 播种镜像，使首次打开设置页时显示插件的真实配置；
    // 缺失或为空的路径项回退到默认值（path -> ./term1、addon -> ./addon、
    // template -> ./template），不覆盖已有的用户值。
    if (m_doc) {
        const QStringList options = refreshTermOptions();
        const QString pathValue = normalizeTermSelection(
            configValue(m_doc, DirPath), options);
        m_config->setValue(kPath, pathValue);
        m_config->setValue(kAddon, configValue(m_doc, DirAddon));
        m_config->setValue(kTemplate, configValue(m_doc, DirTemplate));
        m_config->setValue(kEngine, m_doc->value(VarEngine));
        m_config->save();
    }

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);

    m_widget = new WConfigWidget(m_config, this);
    m_widget->setWindowFlags(Qt::Widget);
    m_widget->setItemAdjuster(
        QStringLiteral("About"), QStringLiteral("Content"),
        [](WConfigItemWidget *item) {
            QWidget *host = item ? item->editorWidget() : nullptr;
            if (!host || !host->layout() || host->layout()->count() > 0)
                return;
            host->layout()->addWidget(buildAboutPanel(host));
        });
    lay->addWidget(m_widget);

    // 底部提示：存在未保存修改时，侧边栏被禁用，必须保存或取消后才能切换。
    m_unsavedHint =
        new QLabel(tr("有未保存的修改，需保存或取消后才能继续切换侧边栏"), this);
    m_unsavedHint->setObjectName(QStringLiteral("UnsavedHint"));
    m_unsavedHint->setStyleSheet(QStringLiteral("color: #e67e22;"));
    m_unsavedHint->setFixedHeight(20);
    m_unsavedHint->setVisible(false);
    m_unsavedHint->setSizePolicy( QSizePolicy::Minimum,QSizePolicy::Fixed);
    lay->addWidget(m_unsavedHint);

    connect(m_widget, &QDialog::accepted, this, &QuantifyConfigPage::onAccepted);
    connect(m_widget, &QDialog::rejected, this, &QuantifyConfigPage::onRejected);
    m_widget->setTemporaryChangeCallback(
        [this](WConfigDataBase *) { onTemporaryChanged(); });

    reloadFromDoc();
}

QuantifyConfigPage::~QuantifyConfigPage() = default;

// =========================== 模板构建 ===========================
void QuantifyConfigPage::buildTemplate() {
    auto *tpl = new WConfigTemplate;

    // ---- 可见设置（值项）----
    // 操行路径（学期目录）改为下拉框：选项来自 <data> 下已有学期目录、默认
    // term1 以及当前值（兼容旧的自定义/绝对路径），存储值统一为 "./termN"。
    const QString currentPath = configValue(m_doc, DirPath);
    const QStringList pathOptions = termSelectOptions(m_doc, currentPath);
    tpl->addSelect(
        QString(), kPath,
        WConfigItemInfo()
            .defaultValue(defaultConfigValue(DirPath))
            .displayName(QStringLiteral("操行路径"))
            .description(QStringLiteral("学期目录（记录/规则/名单所在目录，相对插件根目录）"))
            .options(pathOptions));
    // 工具目录与模板目录仍使用内置自定义类型 "path"。
    tpl->addCustom(QString(), kAddon,
                   WConfigItemInfo()
                       .defaultValue(defaultConfigValue(DirAddon))
                       .defaultItem(QStringLiteral("path"))
                       .displayName(QStringLiteral("工具目录")));
    tpl->addCustom(QString(), kTemplate,
                   WConfigItemInfo()
                       .defaultValue(defaultConfigValue(DirTemplate))
                       .defaultItem(QStringLiteral("path"))
                       .displayName(QStringLiteral("模板目录")));
    tpl->addSelect(
        QString(), kEngine,
        WConfigItemInfo()
            .defaultValue(EngineNative)
            .displayName(QStringLiteral("规则引擎"))
            .options(QStringList() << EngineNative << EngineJS));
    // 加密状态由程序根据记录文件是否已加密自动判定，因此用只读 label 展示，
    // 不提供可编辑的开关项。
    tpl->addCustom(
        QString(), kEncryption,
        WConfigItemInfo()
            .defaultValue(QString())
            .defaultItem(QStringLiteral("label"))
            .displayName(QStringLiteral("加密状态"))
            .description(QStringLiteral("由记录文件是否已加密自动判断，无需手动设置")));
    // 私钥状态改用内置自定义类型 "label"：渲染为纯文本只读提示，不带
    // 回退/默认值按钮（该条目只是状态展示，没有可编辑内容）。
    tpl->addCustom(
        QString(), kKeyStatus,
        WConfigItemInfo()
            .defaultValue(QString())
            .defaultItem(QStringLiteral("label"))
            .displayName(QStringLiteral("私钥状态"))
            .description(QStringLiteral(
                "私钥缺失时无法加密保存，请插入U盘或生成密钥对")));

    // ---- 动作项（按钮）----
    auto act = [this, tpl](const char *key, const QString &label,
                           const char *slot) {
        tpl->addAction(QString(), QString::fromLatin1(key),
                       WConfigItemInfo().displayName(label).callback(
                           [this, slot]() { invokeBackend(slot); }));
    };

    act("openPluginDir", QStringLiteral("打开插件目录"), "on_btnOpenDir_clicked");
    act("openDataDir", QStringLiteral("打开操行路径"), "on_btnPath_clicked");
    act("createConfig", QStringLiteral("新建配置"), "on_btnChangeConfig_clicked");
    act("genKeyPair", QStringLiteral("生成密钥对"), "on_btnGenKeyPair_clicked");
    act("migrateRecords", QStringLiteral("迁移记录"),
        "on_btnMigrateRecords_clicked");
    act("importPublicKey", QStringLiteral("导入公钥"),
        "on_btnImportPublicKey_clicked");
    act("refreshKeys", QStringLiteral("刷新密钥状态"),
        "on_btnRefreshKeys_clicked");
    act("logOpen", QStringLiteral("打开日志"), "on_btnLogOpen_clicked");
    act("logClear", QStringLiteral("清空日志"), "on_btnLogClear_clicked");
    act("openNamelist", QStringLiteral("打开名单"), "on_btnOpenNamelist_clicked");
    act("backup", QStringLiteral("备份数据"), "on_btnBackup_clicked");
    act("restore", QStringLiteral("还原数据"), "on_btnRestore_clicked");
    act("copySemester", QStringLiteral("复制学期到新目录"),
        "on_btnCopySemester_clicked");
    act("restart", QStringLiteral("重启插件"), "on_btnRestart_clicked");

    tpl->setViewerMeta(QString(), QStringLiteral("ClassPoints"),
                       QStringLiteral("量化设置"));
    // 「关于」页：容器型 display 项，具体内容由设置控件填装。
    tpl->addCustom(QStringLiteral("About"), QStringLiteral("Content"),
                   QStringLiteral("display"));
    tpl->setViewerMeta(QStringLiteral("About"), QStringLiteral("关于"),
                       QStringLiteral("版本、作者与项目主页"));

    m_template = tpl;
}

// =========================== 分组 ===========================
namespace {
// 一列纵向排列（用于值项：标题 + 编辑器逐行显示）
WConfigGroupLayoutBuilder columnItems() {
    return [](WConfigGroupWidget *group) -> QLayout * {
        auto *grid = new QGridLayout;
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(6);
        int row = 0;
        for (const auto &member : std::as_const(group->groupSpec()->members)) {
            if (WConfigItemWidget *item = group->memberWidget(member.first))
                grid->addWidget(item, row++, 0);
        }
        grid->setColumnStretch(0, 1);
        return grid;
    };
}

// 所有成员（按钮）并排为一行并整体靠右：左侧 spacer 独占全部余量，
// 按钮按自然宽度排列，最后一个按钮贴住右边缘。
WConfigGroupLayoutBuilder rowButtons() {
    return [](WConfigGroupWidget *group) -> QLayout * {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(6);
        row->addStretch(1); // 左侧 spacer：吸收全部余量，把按钮挤到最右
        for (const auto &member : std::as_const(group->groupSpec()->members)) {
            if (WConfigItemWidget *item = group->memberWidget(member.first))
                row->addWidget(item); // 不给 stretch，保持自然宽度
        }
        return row;
    };
}
} // namespace

// 模板不会拷贝 WConfigGroupSpec，分组需在 initialize() 之后挂到文档根视图上。
void QuantifyConfigPage::buildGroups() {
    WConfigViewer *root = m_config ? m_config->document()->root() : nullptr;
    if (!root)
        return;

    // 基本设置：操行路径 / 工具 / 模板 / 规则引擎 / 加密
    WConfigGroupSpec basic;
    basic.groupId = QStringLiteral("basic");
    basic.displayName = QStringLiteral("基本设置");
    basic.description = QStringLiteral("目录、规则引擎与加密状态");
    basic.members = {{kPath, WConfigItemMode::Inline},
                     {kAddon, WConfigItemMode::Inline},
                     {kTemplate, WConfigItemMode::Inline},
                     {kEngine, WConfigItemMode::Inline},
                     {kEncryption, WConfigItemMode::Inline}};
    basic.layoutBuilder = columnItems();
    root->addGroup(basic);

    // 目录
    WConfigGroupSpec dir;
    dir.groupId = QStringLiteral("dir");
    dir.displayName = QStringLiteral("目录");
    dir.members = {{QStringLiteral("openPluginDir"), WConfigItemMode::ButtonOnly},
                   {QStringLiteral("openDataDir"), WConfigItemMode::ButtonOnly}};
    dir.layoutBuilder = rowButtons();
    root->addGroup(dir);

    // 密钥：私钥状态 + 密钥管理
    WConfigGroupSpec key;
    key.groupId = QStringLiteral("key");
    key.displayName = QStringLiteral("密钥");
    key.description = QStringLiteral("私钥状态与密钥管理");
    key.members = {{kKeyStatus, WConfigItemMode::Inline},
                   {QStringLiteral("genKeyPair"), WConfigItemMode::ButtonOnly},
                   {QStringLiteral("migrateRecords"), WConfigItemMode::ButtonOnly},
                   {QStringLiteral("importPublicKey"), WConfigItemMode::ButtonOnly},
                   {QStringLiteral("refreshKeys"), WConfigItemMode::ButtonOnly}};
    // 私钥状态占首行，4 个按钮在第 1 行、从左起第 1 列开始（第 0 列是右侧对齐
    // 用的弹性 spacer 列）。
    key.layoutBuilder = [](WConfigGroupWidget *group) -> QLayout * {
        auto *grid = new QGridLayout;
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(6);
        // 第 0 列仅作左侧 spacer：放一个伸缩 spacer item 占位，按钮从第 1 列起排
        grid->addItem(new QSpacerItem(0, 0, QSizePolicy::Minimum,
                                      QSizePolicy::Minimum),
                      1, 0);
        grid->setColumnStretch(0, 1); // 左侧 spacer 列，把按钮挤到右侧
        if (auto *status = group->memberWidget(kKeyStatus))
            grid->addWidget(status, 0, 0, 1, 5); // 私钥状态占满首行
        const QStringList buttons = {QStringLiteral("genKeyPair"),
                                     QStringLiteral("migrateRecords"),
                                     QStringLiteral("importPublicKey"),
                                     QStringLiteral("refreshKeys")};
        int col = 1;
        for (const QString &k : buttons) {
            if (auto *item = group->memberWidget(k))
                grid->addWidget(item, 1, col++); // 自然宽度
        }
        // 仅第 0 列(左侧 spacer)有伸缩，其余列按自然宽度 → 按钮整体贴右
        return grid;
    };
    root->addGroup(key);

    // 日志与名单
    WConfigGroupSpec log;
    log.groupId = QStringLiteral("log");
    log.displayName = QStringLiteral("日志与名单");
    log.members = {{QStringLiteral("logOpen"), WConfigItemMode::ButtonOnly},
                   {QStringLiteral("logClear"), WConfigItemMode::ButtonOnly},
                   {QStringLiteral("openNamelist"), WConfigItemMode::ButtonOnly}};
    log.layoutBuilder = rowButtons();
    root->addGroup(log);

    // 备份与维护
    WConfigGroupSpec maintenance;
    maintenance.groupId = QStringLiteral("maintenance");
    maintenance.displayName = QStringLiteral("备份与维护");
    maintenance.members = {{QStringLiteral("backup"), WConfigItemMode::ButtonOnly},
                           {QStringLiteral("restore"), WConfigItemMode::ButtonOnly},
                           {QStringLiteral("createConfig"), WConfigItemMode::ButtonOnly},
                           {QStringLiteral("copySemester"), WConfigItemMode::ButtonOnly},
                           {QStringLiteral("restart"), WConfigItemMode::ButtonOnly}};
    maintenance.layoutBuilder = rowButtons();
    root->addGroup(maintenance);
}

// =========================== 同步 ===========================
void QuantifyConfigPage::reloadFromDoc() {
    seedFromDoc();
    updateKeyStatus();
    updateEncryptionStatus();
    if (m_widget)
        m_widget->refreshDisplay();
}

QStringList QuantifyConfigPage::refreshTermOptions() {
    QStringList options = termSelectOptions(m_doc, configValue(m_doc, DirPath));
    if (!m_config || !m_config->document() || !m_config->document()->root())
        return options;
    WConfigDataBase *data = m_config->document()->root()->findConfigData(kPath);
    if (!data)
        return options;
    WConfigItemInfo info = data->info();
    if (info.options() != options) {
        info.options(options);
        data->setInfoRuntime(info);
    }
    return options;
}

void QuantifyConfigPage::seedFromDoc() {
    if (!m_doc || !m_config)
        return;

    const QStringList options = refreshTermOptions();
    m_loading = true;
    m_config->setTemporaryValue(
        kPath, normalizeTermSelection(configValue(m_doc, DirPath), options));
    m_config->setTemporaryValue(kAddon, configValue(m_doc, DirAddon));
    m_config->setTemporaryValue(kTemplate, configValue(m_doc, DirTemplate));
    m_config->setTemporaryValue(kEngine, m_doc->value(VarEngine));
    m_loading = false;
}

void QuantifyConfigPage::writeBackToDoc() {
    if (!m_doc || !m_config)
        return;

    QString path = m_config->getValue(kPath).toString().trimmed();
    if (path.isEmpty())
        path = defaultConfigValue(DirPath);
    QString addon = m_config->getValue(kAddon).toString().trimmed();
    if (addon.isEmpty())
        addon = defaultConfigValue(DirAddon);
    QString tmpl = m_config->getValue(kTemplate).toString().trimmed();
    if (tmpl.isEmpty())
        tmpl = defaultConfigValue(DirTemplate);

    m_doc->setValue(DirPath, path);
    m_doc->setValue(DirAddon, addon);
    m_doc->setValue(DirTemplate, tmpl);
    m_doc->setValue(VarEngine, m_config->getValue(kEngine).toString());
    // 加密状态是程序自动判定的只读信息，不回写 VarEncryption。

    const QString configPath =
        getSubConfigDir(m_doc).filePath(QStringLiteral("config.json"));
    m_doc->save(configPath);
}

// WConfig -> 原设置窗口控件：动作槽（浏览/生成/迁移等）会直接读取这些控件。
void QuantifyConfigPage::syncToBackend() {
    if (!m_backend || !m_config)
        return;

    auto setText = [this](const char *name, const QVariant &value) {
        if (auto *edit = m_backend->findChild<QLineEdit *>(
                QString::fromLatin1(name))) {
            const bool blocked = edit->blockSignals(true);
            edit->setText(value.toString());
            edit->blockSignals(blocked);
        }
    };
    setText("editPath", m_config->getTemporaryValue(kPath));
    setText("editAddon", m_config->getTemporaryValue(kAddon));
    setText("editTemplate", m_config->getTemporaryValue(kTemplate));

    if (auto *combo = m_backend->findChild<QComboBox *>(
            QStringLiteral("comboEngine"))) {
        const bool blocked = combo->blockSignals(true);
        combo->setCurrentText(m_config->getTemporaryValue(kEngine).toString());
        combo->blockSignals(blocked);
    }
}

// 原设置窗口控件 -> WConfig 临时值：只回读动作槽自身可能改动的路径框
// （加密状态改为自动判定，不再从旧勾选框回读）。
void QuantifyConfigPage::syncFromBackend() {
    if (!m_backend || !m_config)
        return;

    m_loading = true;
    if (auto *edit =
            m_backend->findChild<QLineEdit *>(QStringLiteral("editPath")))
        m_config->setTemporaryValue(kPath, edit->text());
    if (auto *edit =
            m_backend->findChild<QLineEdit *>(QStringLiteral("editAddon")))
        m_config->setTemporaryValue(kAddon, edit->text());
    if (auto *edit =
            m_backend->findChild<QLineEdit *>(QStringLiteral("editTemplate")))
        m_config->setTemporaryValue(kTemplate, edit->text());
    m_loading = false;
}

void QuantifyConfigPage::updateKeyStatus() {
    if (!m_config)
        return;

    const bool hasKey = Encryptor::hasPrivateKey();
    const QString text =
        hasKey ? tr("已找到私钥 (%1)").arg(Encryptor::getPrivateKeyPath())
               : tr("未找到私钥（无法加密保存）");
    m_loading = true;
    m_config->setTemporaryValue(kKeyStatus, text);
    m_loading = false;
}

// 加密状态：由当前操行目录中是否存在加密记录文件自动判定（只读展示）。
void QuantifyConfigPage::updateEncryptionStatus() {
    if (!m_config || !m_doc)
        return;

    const bool encrypted = Encryptor::hasEncryptedRecords(
        getTermDir(m_doc).absolutePath());
    QString text = encrypted
                       ? tr("加密模式（记录文件已加密，修改需私钥）")
                       : tr("明文模式（记录文件未加密）");
    if (!Encryptor::hasPrivateKey())
        text += tr("；未找到私钥");

    m_loading = true;
    m_config->setTemporaryValue(kEncryption, text);
    m_loading = false;
}

void QuantifyConfigPage::invokeBackend(const char *slot) {
    if (!m_backend)
        return;

    syncToBackend();
    QMetaObject::invokeMethod(m_backend, slot, Qt::DirectConnection);
    syncFromBackend();
    updateKeyStatus();
    updateEncryptionStatus();
    if (m_widget)
        m_widget->refreshDisplay();
}

void QuantifyConfigPage::onTemporaryChanged() {
    if (m_loading)
        return;
    if (m_unsavedHint)
        m_unsavedHint->setVisible(true);
    emit unsavedChangesChanged(true);
}

void QuantifyConfigPage::onAccepted() {
    writeBackToDoc();
    // 独立运行时设置页包含基础设置与样式，保存后同步到宿主配置并立即应用，
    // 这样下次启动也能读到新的语言/缩放/样式。
    if (PPlugin && PPlugin->isActiveMainWidget())
        we::config::WCoreSettings::syncToHost(m_config);
    if (m_unsavedHint)
        m_unsavedHint->setVisible(false);
    emit settingsChanged();
    emit unsavedChangesChanged(false);
}

void QuantifyConfigPage::onRejected() {
    reloadFromDoc();
    if (m_unsavedHint)
        m_unsavedHint->setVisible(false);
    emit unsavedChangesChanged(false);
}

void QuantifyConfigPage::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    reloadFromDoc();
}