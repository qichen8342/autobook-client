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
#include <QLabel>
#include "laskumaaritys.h"
#include "ui_laskumaaritys.h"
#include "laskutus/laskudlg/rivillinenlaskudialogi.h"
#include "db/kirjanpito.h"

LaskuMaaritys::LaskuMaaritys() :
    TallentavaMaaritysWidget(nullptr),
    ui(new Ui::LaskuValinnat)
{
    ui->setupUi(this);
    // Pitkät tilien nimet (muut kielet kuin suomi) rivitetään eikä katkaista
    for( QLabel* label : findChildren<QLabel*>())
        label->setWordWrap(true);
    RivillinenLaskuDialogi::alustaRivityyppiCombo( ui->riviCombo );

    // Laskun ulkoasu on yhtenäinen eikä käyttäjä voi muuttaa sitä
    // (AsetusModel ohittaa tallennetut arvot): piilotetaan rivityyppi,
    // yksikköhinnan desimaalit, tulostusvalinnat ja ikkunakuori.
    // Jäljelle jäävät numerointi, maksuaika ja huomautusaika.
    ui->laskuriviLabel->setVisible(false);
    ui->riviCombo->setVisible(false);
    ui->label_22->setVisible(false);
    ui->spinBox_2->setVisible(false);
    ui->groupBox_3->setVisible(false);
    ui->ikkunaKuori->setVisible(false);
}

void LaskuMaaritys::changeEvent(QEvent *event)
{
    TallentavaMaaritysWidget::changeEvent(event);
    if( event->type() == QEvent::LanguageChange )
        ui->retranslateUi(this);
}
