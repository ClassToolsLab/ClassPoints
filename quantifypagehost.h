/**
 * @file quantifypagehost.h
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
#ifndef QUANTIFYPAGEHOST_H
#define QUANTIFYPAGEHOST_H

#include <QWidget>

class QuantifyPlugin;
class QVBoxLayout;

// 「班级软件集合」外壳中的量化页宿主。
//
// 之所以不直接把 QuantifyDialog 注册给外壳：QuantifyDialog 构造时会读取配置，
// 配置缺失时弹出模态「首次使用」对话框。若在启动阶段同步创建就会卡住整个启动，
// 因此这里先注册一个轻量宿主，等用户真正切到本标签页（首次 showEvent）时再
// 惰性创建真正的 QuantifyDialog。
class QuantifyPageHost : public QWidget {
    Q_OBJECT
public:
    explicit QuantifyPageHost(QuantifyPlugin *plugin, QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *event) override;

private:
    QuantifyPlugin *m_plugin = nullptr;
    QVBoxLayout *m_layout = nullptr;
};

#endif // QUANTIFYPAGEHOST_H
