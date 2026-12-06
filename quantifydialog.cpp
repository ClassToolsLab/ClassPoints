/**
 * @file quantifydialog.cpp
 * @brief 主对话框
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
#include <QCloseEvent>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileInfoList>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <mutex>

#include "WECore/def/wedef.h"
#include "WECore/utils/wpath.h"
#include "WECore/metadata/wmetadocument.h"
#include "WECore/plugin/wplugin.h"
#include "WECore/plugin/wplugindata.h"

#include "encryptor.h"
#include "logger.h"
#include "quantify.h"
#include "quantifyconfigpage.h"
#include "quantifydisplaywindow.h"
#include "quantifyeditwindow.h"
#include "quantifyhelpdialog.h"
#include "quantifyplugin.h"
#include "quantifyscoreentry.h"
#include "quantifysettingwindow.h"
#include "quantifyrosterpage.h"

#include "quantifydialog.h"
#include "ui_quantifydialog.h"
using namespace we;
using namespace we::Consts;
using namespace Quantify;
using namespace Quantify::Consts;
static std::once_flag opensslInitFlag;

class QuantifyDialogPrivate {
public:
    QuantifyDialogPrivate() = default;

    Ui::QuantifyDialog *ui = nullptr;
    QuantifyPlugin *plugin = nullptr;
    Quantify::QuantifyComponents *m_components = nullptr;
    Quantify::QuantifyUI *m_ui = nullptr;
    QuantifyConfigPage *configPage = nullptr;
    QuantifyScoreEntry *scorePage = nullptr;
    QuantifyRosterPage *rosterPage = nullptr;
};

QuantifyDialog::QuantifyDialog(QWidget *parent)
    : QWidget(parent), d_ptr(new QuantifyDialogPrivate) {
    Q_D(QuantifyDialog);
    d->ui = new Ui::QuantifyDialog;
    d->ui->setupUi(this);
    // 侧边栏固定 72px，内容区占据剩余宽度。
    d->ui->gridLayout->setColumnStretch(0, 0);
    d->ui->gridLayout->setColumnStretch(1, 1);
    // 日志目录：统一存储根 <root>/logs；未分配实例 UUID 时退回插件目录。
    QString logDir = PPlugin->logsDir().absolutePath();
    if (logDir.isEmpty()) {
        QDir pluginDir = PPlugin->path();
        pluginDir.cdUp();
        logDir = pluginDir.filePath("Quantify/logs");
    }
    Logger::instance().setLogPath(logDir);
    Logger::instance().clear();
    d->m_components = new QuantifyComponents;
    d->m_ui = new QuantifyUI;
    d->m_components->config = new WMetaDocument;
    readConfig();
    auto &config = d->m_components->config;
    // 首次初始化：custom 规则固定为空白合法文件（未配置学期目录时不做处理）。
    if (QDir(getTermDir(config)).exists())
        writeBlankCustomRule(getTermDir(config),
                             config->value(VarEngine).toString(), true);
    d->m_components->classRecord = new ClassRecord(
        getTermDir(config).absolutePath(),
        config->value(VarEngine).toString() == EngineJS ? RuleEngine::JS
                                                      : RuleEngine::Native);

    d->m_ui->displayWindow = new QuantifyDisplayWindow(this);
    d->m_ui->editWindow = new QuantifyEditWindow(this);
    d->m_ui->settingWindow = new QuantifySettingWindow(this);
    d->m_ui->helpDialog = new QuantifyHelpDialog(d->m_components->config, this);
    // 可视化录入/编辑页：表格化录入记录、勾选式管理小组。
    d->scorePage = new QuantifyScoreEntry(this);
    // 名单页：只管理学生名单本身（小组仍在录入页管理）
    d->rosterPage =
        new QuantifyRosterPage(d->m_components->classRecord, this);

    d->m_ui->displayWindow->initialize(*d->m_components, *d->m_ui);
    d->m_ui->editWindow->initialize(*d->m_components, *d->m_ui);
    d->m_ui->settingWindow->initialize(*d->m_components, *d->m_ui);
    d->scorePage->initialize(d->m_components->classRecord,
                             d->m_components->config);
    // 该窗口仅作为动作后端复用，不再作为页面显示；必须显式隐藏，
    // 否则父窗口显示时 Qt 会自动把它显示出来并盖住内容区。
    d->m_ui->settingWindow->hide();

    // 设置页：改用基于 WECore WConfig 的页面（值项 + 动作项）。
    // 原 QuantifySettingWindow 仍保留为「动作后端」（隐藏），其密钥/备份/
    // 日志/迁移等既有逻辑被新页面的动作项复用，无需改动。
    d->configPage =
        new QuantifyConfigPage(d->m_components->config, d->m_ui->settingWindow, this);

    d->ui->stackedWidget->addWidget(d->m_ui->displayWindow); // 0 查看
    d->ui->stackedWidget->addWidget(d->scorePage);           // 1 录入（可视化）
    d->ui->stackedWidget->addWidget(d->rosterPage);          // 2 名单
    d->ui->stackedWidget->addWidget(d->m_ui->editWindow);    // 3 编辑
    d->ui->stackedWidget->addWidget(d->m_ui->helpDialog);    // 4 帮助
    d->ui->stackedWidget->addWidget(d->configPage);          // 5 设置（侧栏底部）

    // 侧边栏统一为 Sortition 风格的 72px 图标导航栏：主项=查看/录入/名单/编辑，
    // 帮助与设置放到 底部 footer。索引顺序与 stackedWidget 的页面顺序一一对应。
    d->ui->sideBar->setExpandable(true);
    d->ui->sideBar->setLogoText(QStringLiteral("量"));
    d->ui->sideBar->addNavItem(QStringLiteral(":/quantify/icons/view.svg"),
                               QStringLiteral("查看"));
    d->ui->sideBar->addNavItem(QStringLiteral(":/quantify/icons/entry.svg"),
                               QStringLiteral("录入"));
    d->ui->sideBar->addNavItem(QStringLiteral(":/quantify/icons/roster.svg"),
                               QStringLiteral("名单"));
    d->ui->sideBar->addNavItem(QStringLiteral(":/quantify/icons/edit.svg"),
                               QStringLiteral("编辑"));
    d->ui->sideBar->addFooterItem(QStringLiteral(":/quantify/icons/help.svg"),
                                  QStringLiteral("帮助"));
    d->ui->sideBar->addFooterItem(QStringLiteral(":/quantify/icons/settings.svg"),
                                  QStringLiteral("设置"));
    d->ui->sideBar->connectStack(d->ui->stackedWidget);

    d->ui->stackedWidget->setCurrentIndex(0);

    connect(d->m_ui->settingWindow, &QuantifySettingWindow::requestDialogRestart,
            this, &QuantifyDialog::onRequestDialogRestart);
    connect(d->m_ui->settingWindow, &QuantifySettingWindow::settingsChanged, this,
            &QuantifyDialog::onSettingsChanged);
    connect(d->m_ui->settingWindow, &QuantifySettingWindow::unsavedChangesChanged,
            this, &QuantifyDialog::onSettingUnsavedChanged);
    // 新设置页的信号接到同一组槽上，行为与原设置窗口一致
    connect(d->configPage, &QuantifyConfigPage::requestDialogRestart, this,
            &QuantifyDialog::onRequestDialogRestart);
    connect(d->configPage, &QuantifyConfigPage::settingsChanged, this,
            &QuantifyDialog::onSettingsChanged);
    connect(d->configPage, &QuantifyConfigPage::unsavedChangesChanged, this,
            &QuantifyDialog::onSettingUnsavedChanged);
    // 可视化页保存记录/小组后，刷新展示页与编辑页的日历状态。
    connect(d->scorePage, &QuantifyScoreEntry::dataChanged, this, [this]() {
        Q_D(QuantifyDialog);
        d->m_ui->displayWindow->refresh();
        d->m_ui->editWindow->setClassRecord(d->m_components->classRecord);
    });
    // 名单页改动学生名单后，同样刷新展示页与编辑页。
    connect(d->rosterPage, &QuantifyRosterPage::dataChanged, this, [this]() {
        Q_D(QuantifyDialog);
        d->m_ui->displayWindow->refresh();
        d->m_ui->editWindow->setClassRecord(d->m_components->classRecord);
        d->scorePage->setClassRecord(d->m_components->classRecord);
    });
    d->ui->sideBar->setEnabled(true);
}

QuantifyDialog::~QuantifyDialog() {
    Q_D(QuantifyDialog);
    delete d->ui;
}

bool QuantifyDialog::readConfig() {
    Q_D(QuantifyDialog);
    d_func();
    if (!d->m_components->config)
        d->m_components->config = new WMetaDocument;

    // 插件数据根为框架分配的库目录 <模块目录>/data/<local-uuid>/data：
    // 配置位于其 config/ 子目录，业务数据位于其 data/ 子目录。
    QString packageRoot;
    QString configFilePath;
    if (PPlugin && !PPlugin->localUuid().isNull()) {
        packageRoot = PPlugin->libraryDir().absolutePath();
        configFilePath =
            PPlugin->configDir().filePath(QString::fromLatin1(Package::ConfigFile));
    } else {
        // 未分配实例 UUID 时退回旧的插件目录布局。
        QDir pluginDir = PPlugin->path();
        pluginDir.cdUp();
        packageRoot = pluginDir.filePath("Quantify");
        configFilePath = QDir(packageRoot).filePath("config/config.json");
    }
    // config.json 由框架在注册插件时创建，因此文件存在不等于首次使用配置；
    // 以业务键 path 是否存在判断是否已初始化。
    if (!d->m_components->config->load(configFilePath, true) ||
        !d->m_components->config->contains(DirPath)) {
        QMessageBox::information(this, "首次使用",
                                 "前往 设置>新建配置-新建 创建初始数据后开始使用");
    };

    // 包根目录不再持久化（由 PPlugin 运行时推导）；此处清除旧版本写入的绝对路径。
    setConfigDir(d->m_components->config, packageRoot);

    QString path = getTermDir(d->m_components->config).path();
    QString addon = resolvePathWithKey(d->m_components->config, DirAddon).path();
    QString temp = resolvePathWithKey(d->m_components->config, DirTemplate).path();

    auto findPrivateKey = []() -> QString {
        QFileInfoList drives = QDir::drives();
        for (const QFileInfo &drive : std::as_const(drives)) {
            QString keyPath = drive.absolutePath() + "Quantify.pem";
            if (QFile::exists(keyPath))
                return keyPath;
        }
        return QString();
    };

    std::call_once(opensslInitFlag, []() { Encryptor::init(); });

    // 加载公钥（优先业务数据目录 <root>/data/data，否则内置）
    if (!Encryptor::loadPublicKeyWithFallback(
            getDataDir(d->m_components->config).absolutePath())) {
        Logger::instance().warn("公钥加载失败，解密功能将不可用");
    }

    // 查找私钥
    QString privateKeyPath = findPrivateKey();
    if (!privateKeyPath.isEmpty()) {
        if (!Encryptor::loadPrivateKey(privateKeyPath)) {
            Logger::instance().error("私钥加载失败: " + privateKeyPath);
        } else if (!Encryptor::keysMatch()) {
            Encryptor::clearPrivateKey(); // 清除不匹配的密钥
            m_keyMismatchError = "公私钥不匹配：" + privateKeyPath;
            Logger::instance().error(m_keyMismatchError);
        }
    }

    if (path.isEmpty()) {
        QMessageBox::information(this, "提示", "无路径！将使用默认路径");
        path = "./term1";
        d->m_components->config->setValue(DirPath, path);
    }
    if (addon.isEmpty()) {
        addon = "./addon";
        d->m_components->config->setValue(DirAddon, addon);
    }
    if (temp.isEmpty()) {
        temp = "./template";
        d->m_components->config->setValue(DirTemplate, temp);
    }
    if (d->m_components->config->value(VarEngine).toString() != EngineJS)
        d->m_components->config->setValue(VarEngine, EngineNative);

    return true;
}

void QuantifyDialog::setPlugin(QuantifyPlugin *plugin) {
    Q_D(QuantifyDialog);
    d->plugin = plugin;
}

void QuantifyDialog::onSettingsChanged() { rebuildClassRecord(); }

void QuantifyDialog::onSettingUnsavedChanged(bool hasUnsaved) {
    Q_D(QuantifyDialog);
    if (d->ui && d->ui->sideBar) {
        d->ui->sideBar->setEnabled(!hasUnsaved);
    }
}

void QuantifyDialog::rebuildClassRecord() {
    Q_D(QuantifyDialog);
    // 1. 删除旧的 ClassRecord
    delete d->m_components->classRecord;
    QString dataPath = getTermDir(d->m_components->config).absolutePath();
    RuleEngine engine =
        (d->m_components->config->value(VarEngine).toString() == EngineJS)
                            ? RuleEngine::JS
                            : RuleEngine::Native;
    // custom 规则禁止在可视化界面中编辑，每次初始化时统一覆盖为空白合法文件。
    const QString engineStr = d->m_components->config->value(VarEngine).toString();
    writeBlankCustomRule(QDir(dataPath), engineStr, true);

    // 3. 创建新的 ClassRecord
    d->m_components->classRecord = new ClassRecord(dataPath, engine);
    // 4. 通知所有依赖的子窗口更新指针
    d->m_ui->displayWindow->setClassRecord(d->m_components->classRecord);
    d->m_ui->editWindow->setClassRecord(d->m_components->classRecord);
    d->scorePage->setClassRecord(d->m_components->classRecord);
    d->rosterPage->setClassRecord(d->m_components->classRecord);
    // 5. 强制刷新显示窗口（重新加载并绘制表格）
    d->m_ui->displayWindow->refresh();
}

void QuantifyDialog::onRequestDialogRestart() {
    // 获取插件指针
    Q_D(QuantifyDialog);
    if (d->plugin) {
        // 先隐藏并删除当前对话框
        this->hide();
        // 调用插件的重启方法
        d->plugin->restartDialog();
        // 延迟删除当前对话框，避免在插件的 restartDialog 中立即销毁导致问题
        this->deleteLater();
    } else {
        // 没有插件指针，简单关闭
        close();
    }
}

void QuantifyDialog::closeEvent(QCloseEvent *event) {
    Q_D(QuantifyDialog);
    if (d->plugin)
        d->plugin->setWidget(nullptr);
    event->accept();
    deleteLater();
}

void QuantifyDialog::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    // 延迟显示密钥不匹配错误（确保窗口已经完全显示，避免构造时弹窗崩溃）
    if (!m_keyMismatchError.isEmpty()) {
        QMessageBox::critical(this, "错误", m_keyMismatchError);
        m_keyMismatchError.clear(); // 只显示一次
    }
}