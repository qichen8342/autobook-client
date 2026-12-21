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
#include "alvraporttiwidget.h"
#include "alv/alvlaskelma.h"
#include "kieli/kielet.h"

AlvRaporttiWidget::AlvRaporttiWidget() :
    RaporttiWidget(nullptr),
    ui( new Ui::PvmVali)
{
    ui->setupUi(raporttiWidget);    

    lataa();
}

AlvRaporttiWidget::~AlvRaporttiWidget()
{
    delete ui;
}

void AlvRaporttiWidget::lataa()
{
    ui->alkaa->setDate( arvo(RaporttiValinnat::AlvAlkuPvm).toDate() );
    ui->paattyy->setDate( arvo(RaporttiValinnat::AlvLoppuPvm).toDate());
    sidoPvmVali(ui->alkaa, ui->paattyy);
    // 和其它报表一致：语言下拉只影响本报表，不切全局 UI
    if (ui->kieliCombo) ui->kieliCombo->setProperty("affectUi", false);
    // 始终默认当前界面语言，而不是上次保存的值——否则这个下拉框（以及生成的报表）
    // 会一直卡在旧语言上，不会跟着后续界面语言切换更新。跟
    // TaseTulosRaportti::paivitaKielet() 用的是同一个修法；用户在生成前仍然可以
    // 自己在这里改选别的语言。
    if (ui->kieliCombo) {
        QString kieli = Kielet::instanssi() ? Kielet::normalizeLang2(Kielet::instanssi()->nykyinen()) : QString();
        if (kieli.isEmpty())
            kieli = Kielet::normalizeLang2(arvo(RaporttiValinnat::Kieli).toString());
        ui->kieliCombo->valitse(kieli);
    }


}

void AlvRaporttiWidget::tallenna()
{
    aseta( RaporttiValinnat::Tyyppi, "alv");
    aseta( RaporttiValinnat::AlvAlkuPvm, ui->alkaa->date());
    aseta( RaporttiValinnat::AlvLoppuPvm, ui->paattyy->date());
    // ★关键：把“选中的报表语言”写入 Valinnat，后续生成/打印才会按该语言翻译
    aseta(RaporttiValinnat::Kieli, Kielet::normalizeLang2(ui->kieliCombo->currentData().toString()));
	
}


