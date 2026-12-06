/**
 * @file quantifypagehost.cpp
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
#include "quantifypagehost.h"

#include "quantifydialog.h"
#include "quantifyplugin.h"

#include <QVBoxLayout>

QuantifyPageHost::QuantifyPageHost(QuantifyPlugin *plugin, QWidget *parent)
    : QWidget(parent), m_plugin(plugin) {
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
}

void QuantifyPageHost::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);

    // 已创建过就不再重复创建。
    if (m_layout->count() > 0 || !m_plugin)
        return;

    if (QuantifyDialog *dialog = m_plugin->embeddedDialog(this))
        m_layout->addWidget(dialog);
}
