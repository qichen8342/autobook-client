/*
   Copyright (C) 2019 Arto Hyvättinen

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program. If not, see <http://www.gnu.org/licenses/>.
*/

#include "tuotetuontidelegaatti.h"
#include "tuotetuontimodel.h"

#include <QComboBox>
#include <QEvent>

TuoteTuontiDelegaatti::TuoteTuontiDelegaatti(QObject *parent)
    : RekisteriTuontiDelegaatti(parent)
{
}

/**
 * @brief 创建编辑器（下拉框）
 * 每次进入单元格编辑时调用，用于选择字段。
 */
QWidget *TuoteTuontiDelegaatti::createEditor(QWidget *parent,
                                             const QStyleOptionViewItem &/*option*/,
                                             const QModelIndex &/*index*/) const
{
    QComboBox *combo = new QComboBox(parent);
    fillCombo(combo);                                   // 初次填充
    combo->installEventFilter(const_cast<TuoteTuontiDelegaatti*>(this)); // 安装语言切换监听器
    return combo;
}

/**
 * @brief 填充下拉内容
 * 封装成独立方法，便于在语言切换时调用刷新。
 */
void TuoteTuontiDelegaatti::fillCombo(QComboBox *combo) const
{
    if (!combo) return;

    combo->clear();
    for (int i = 0; i <= TuoteTuontiModel::ALVPROSENTTI; ++i) {
        combo->addItem(TuoteTuontiModel::otsikkoTeksti(i), i);
    }
}

/**
 * @brief 事件过滤器：监听语言切换事件
 * 当 UI 语言变化时（QEvent::LanguageChange），重新刷新下拉项。
 */
bool TuoteTuontiDelegaatti::eventFilter(QObject *watched, QEvent *event)
{
    if (auto combo = qobject_cast<QComboBox*>(watched)) {
        if (event->type() == QEvent::LanguageChange) {
            fillCombo(combo);
            return true;
        }
    }
    return RekisteriTuontiDelegaatti::eventFilter(watched, event);
}
