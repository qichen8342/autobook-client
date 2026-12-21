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
#ifndef TUOTETUONTIDELEGAATTI_H
#define TUOTETUONTIDELEGAATTI_H

#include "rekisteri/rekisterituontidelegaatti.h"
#include <QComboBox>
#include <QEvent>

/**
 * @brief TuoteTuontiDelegaatti
 * 用于“产品导入”表格中的下拉选择框。
 * 增强版：支持语言切换后自动刷新下拉列表。
 */
class TuoteTuontiDelegaatti : public RekisteriTuontiDelegaatti
{
    Q_OBJECT
public:
    explicit TuoteTuontiDelegaatti(QObject *parent = nullptr);

    QWidget* createEditor(QWidget *parent,
                          const QStyleOptionViewItem &option,
                          const QModelIndex &index) const override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;  // 监听语言切换
    void fillCombo(QComboBox *combo) const;                      // 填充下拉选项
};

#endif // TUOTETUONTIDELEGAATTI_H
