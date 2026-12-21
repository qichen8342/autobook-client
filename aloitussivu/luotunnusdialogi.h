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
#ifndef LUOTUNNUSDIALOGI_H
#define LUOTUNNUSDIALOGI_H

#include <QDialog>
#include <QNetworkReply>
#include <QEvent>   // 为 changeEvent 所需

namespace Ui {
class LuoTunnusDialogi;
}

class LuoTunnusDialogi : public QDialog
{
    Q_OBJECT

public:
    explicit LuoTunnusDialogi(QWidget *parent = nullptr);
    ~LuoTunnusDialogi() override;

    void accept() override;

protected:
    // 语言切换时刷新 .ui 文本
    void changeEvent(QEvent *e) override;

private:
    enum { EHDOT, OSOITE, ODOTA, VALMIS };

    void tarkastaEmail();
    void rekisterointiLahti();

private:
    Ui::LuoTunnusDialogi *ui;
};

#endif // LUOTUNNUSDIALOGI_H
