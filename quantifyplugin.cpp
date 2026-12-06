/**
 * @file quantifyplugin.cpp
 * @brief 插件类
 *
 * @author ClassToolsLab
 * @date 2026-05-04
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
#include "WECore/metadata/WEvent.h"
#include "WECore/plugin/wplugin.h"
#include "WECore/plugin/wplugindata.h"
#include "WECore/plugin/wpluginmessage.h"
#include "WECore/service/wserviceregistry.h"
#include "WECore/service/wuipageservice.h"
#include "WECore/widget/wwidgetmanager.h"

#include "quantifypagehost.h"
#include "quantifyplugin.h"

#include <QFileInfo>
#include <QIcon>
#include <QLayout>
#include <QVariantMap>
#include <QUuid>

using namespace we;
using namespace we::Consts;
namespace {
// 「班级软件集合」外壳中的标签页注册 ID（全局控件目录内唯一）
constexpr auto kSuitePageId = "0f9f2c11-6d3a-4b57-9a10-5c7e2b8d4402";
} // namespace
///
/// \brief QuantifyPlugin::QuantifyPlugin
///
QuantifyPlugin::QuantifyPlugin() {}
///
/// \brief QuantifyPlugin::~QuantifyPlugin
///
QuantifyPlugin::~QuantifyPlugin() {}
///
/// \brief QuantifyPlugin::init
/// \param msg
/// \return
///
bool QuantifyPlugin::init(WMessage &msg) {
    if (m_inited)
        return false;
    m_inited = true;

    // 统一上下文：记录宿主 WEBase / 本插件 / 框架登记的占位控件，之后用 PClass、
    // PPlugin 访问，避免各处重复从消息里取值。
    PluginData::setData(qvariant_cast<WEBase *>(msg.map[Data::WEBase]));
    PluginData::setPlugin(qvariant_cast<WPlugin *>(msg.map[Data::Plugin]));
    PluginData::setWidget(msg.object);

    if (auto plugin = PPlugin) {
        if (plugin->initArg() == "start") {
            showDialog();
        }
    }

    auto widgetManager = PClass->widgetManager();
    auto serviceRegistry = PClass->serviceRegistry();
    auto self = PPlugin;

    // 订阅页面收集请求：收到后创建一个轻量宿主控件并发布为页面服务，
    // 真正的重量级界面等用户切到该标签页时再惰性创建（见 QuantifyPageHost）。
    if (widgetManager && serviceRegistry) {
        const QString serviceName =
            QString::fromLatin1(uipages::kServiceNamePrefix) +
            (self ? self->localUuid().toString()
                  : QString::fromLatin1(kSuitePageId));
        const QString topic =
            QString::fromLatin1(uipages::kTopicPrefix) + serviceName;

        // 插件只负责提供 README 来源：GitHub 仓库地址，由外壳拉取并缓存。
        const QString readmePath =
            QStringLiteral("https://github.com/ClassToolsLab/ClassPoints");

        widgetManager->subscribe(
            QString::fromLatin1(uipages::kTopicCollect), this,
            (SubscribeFunc)[this, serviceRegistry, serviceName,
                            topic, readmePath](const WEvent &) {
                if (m_pageHost)
                    return;
                m_pageHost = new QuantifyPageHost(this);
                QVariantMap metadata;
                metadata.insert(QString::fromLatin1(uipages::kMetaTitle),
                                QStringLiteral("量化"));
                QIcon appIcon;
                appIcon.addFile(QStringLiteral(":/quantify/icons/app_24.png"),
                                QSize(24, 24));
                appIcon.addFile(QStringLiteral(":/quantify/icons/app_48.png"),
                                QSize(48, 48));
                appIcon.addFile(QStringLiteral(":/quantify/icons/app_96.png"),
                                QSize(96, 96));
                appIcon.addFile(QStringLiteral(":/quantify/icons/app_512.png"),
                                QSize(512, 512));
                appIcon.addFile(QStringLiteral(":/quantify/icons/app.png"),
                                QSize(1024, 1024));
                metadata.insert(QString::fromLatin1(uipages::kMetaIcon), appIcon);
                metadata.insert(QString::fromLatin1(uipages::kMetaDesc),
                                QStringLiteral("成绩与数据量化统计"));
                metadata.insert(QString::fromLatin1(uipages::kMetaReadme),
                                readmePath);
                serviceRegistry->registerService(
                    serviceName, topic, m_pageHost, QStringLiteral("1.0"),
                    QString::fromLatin1(uipages::kIfaceId), metadata);
            });
    }

    // There may be changes in the future.
    widgetManager->subscribe(
        "Quantify.start", msg.object,
        (SubscribeFunc)[this](const WEvent &) { showDialog(); });

    return true;
}
///
/// \brief QuantifyPlugin::recMsg
/// \param msg
///
void QuantifyPlugin::recMsg(WMessage &msg) { Q_UNUSED(msg); }
///
/// \brief QuantifyPlugin::deinit
/// \param msg
/// \return
///
bool QuantifyPlugin::deinit(WMessage &msg) {
    Q_UNUSED(msg);
    // 页面服务随 provider 销毁自动注销。
    if (m_pageHost) {
        delete m_pageHost;
        m_pageHost = nullptr;
    }
    return true;
}

QuantifyDialog *QuantifyPlugin::embeddedDialog(QWidget *parent) {
    if (!widget) {
        widget = new QuantifyDialog(parent);
        widget->setPlugin(this);
    }
    return widget;
}

void QuantifyPlugin::showDialog() {
    embeddedDialog(nullptr);
    widget->show();
    widget->activateWindow();
}

void QuantifyPlugin::restartDialog() {
    // 记录旧对话框的宿主（外壳标签页 QuantifyPageHost）。重建时必须嵌回原宿主，
    // 否则以 nullptr 为父创建会变成独立顶层窗口，跑到 Tab 之外。
    QWidget *host = widget ? widget->parentWidget() : nullptr;
    if (widget) {
        widget->close();
        widget = nullptr;
    }
    if (host) {
        widget = new QuantifyDialog(host);
        widget->setPlugin(this);
        if (QLayout *lay = host->layout())
            lay->addWidget(widget);
        widget->show();
    } else {
        showDialog();
    }
}