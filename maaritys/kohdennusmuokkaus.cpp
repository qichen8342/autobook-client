/*
   Copyright (C) 2017 Arto Hyvättinen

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

#include "kohdennusmuokkaus.h"
#include "db/kirjanpito.h"
#include "kohdennusdialog.h"
#include "testing/integrationtesthooks.h"

#include <QDebug>
#include <QLabel>

KohdennusMuokkaus::KohdennusMuokkaus(QWidget *parent) :
    MaaritysWidget(parent)
{
    ui = new Ui::Kohdennukset;
    ui->setupUi(this);

    // Käyttöohje: mihin kustannuspaikkoja käytetään (käyttöliittymän kielellä)
    ohje_ = new QLabel(this);
    ohje_->setWordWrap(true);
    ohje_->setTextFormat(Qt::RichText);
    ohje_->setStyleSheet(QStringLiteral("QLabel { background: palette(alternate-base); border: 1px solid palette(mid); border-radius: 4px; padding: 8px; }"));
    ui->verticalLayout->insertWidget(1, ohje_);
    paivitaOhje();

    proxy = new QSortFilterProxyModel(this);
    proxy->setSourceModel( kp()->kohdennukset() );
    proxy->setSortRole(KohdennusModel::NimiRooli);
    proxy->sort(0);

    proxy->setFilterRole(KohdennusModel::TyyppiRooli);
    proxy->setFilterRegularExpression(QRegularExpression("[123]"));
    // Ei näytetä tässä luettelossa Yleistä ei id 0

    ui->view->setModel(proxy);

    connect( ui->view->selectionModel(), SIGNAL(currentRowChanged(QModelIndex,QModelIndex)),
             this, SLOT(riviValittu(QModelIndex)));
    connect( ui->lisaaNappi, SIGNAL(clicked(bool)), this, SLOT(uusi()));
    connect( ui->muokkaaNappi, SIGNAL(clicked(bool)), this, SLOT(muokkaa()));
    connect(ui->poistaNappi, SIGNAL(clicked(bool)), this, SLOT(poista()));

}

KohdennusMuokkaus::~KohdennusMuokkaus()
{
    delete ui;
}

void KohdennusMuokkaus::changeEvent(QEvent *event)
{
    MaaritysWidget::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        ui->retranslateUi(this);
        paivitaOhje();
    }
}

void KohdennusMuokkaus::paivitaOhje()
{
    QStringList kohdat = {
        tr("Kustannuspaikalla tai projektilla erotellaan saman yrityksen eri toimintoja, esim. myymälät, osastot tai projektit."),
        tr("Kun kirjaukselle valitaan kustannuspaikka tai projekti, raporteista näet sen tuotot, kulut ja tuloksen erikseen, ja sille voi tehdä oman budjetin."),
        tr("Tyypit: kustannuspaikka (pysyvä osa toimintaa), projekti (rajattu aika, kuuluu kustannuspaikkaan) ja merkkaus (pelkkä tunniste tositteiden hakuun, ei omaa tulosta)."),
        tr("CSV-tuonnissa sarake, jonka otsikko on \"CostCenter\", tunnistetaan kustannuspaikaksi."),
        tr("Jos yrityksellä on vain yksi toiminta, kustannuspaikkoja ei tarvita.") };
    for( QString& k : kohdat) k = k.toHtmlEscaped();
    ohje_->setText(QStringLiteral("<b>%1</b><ul style=\"margin-left:-20px\"><li>").arg(tr("Mihin kustannuspaikkoja käytetään?").toHtmlEscaped())
                   + kohdat.join(QStringLiteral("</li><li>")) + QStringLiteral("</li></ul>"));
}

bool KohdennusMuokkaus::nollaa()
{
    if( !IntegrationTestHooks::mode() || kp()->yhteysModel() ) {
        kp()->kohdennukset()->paivita();
    }

    // Sarakkeiden leveydet
    ui->view->setColumnWidth(0, (ui->view->width()-10)/2 );
    ui->view->setColumnWidth(1, (ui->view->width()-10)/4 );
    ui->view->setColumnWidth(2, (ui->view->width()-10)/4 );
    ui->view->horizontalHeader()->setStretchLastSection(true);

    if( proxy->rowCount() > 0 ) {
        ui->view->selectRow(0);
    } else if( ui->view->selectionModel() ) {
        ui->view->selectionModel()->clearSelection();
        ui->view->setCurrentIndex(QModelIndex());
        riviValittu(QModelIndex());
    }

    return true;
}


void KohdennusMuokkaus::uusi()
{
    KohdennusDialog dlg(-1, this);
    dlg.exec();
}

void KohdennusMuokkaus::muokkaa()
{
    KohdennusDialog dlg( proxy->mapToSource( ui->view->currentIndex()).row(), this);
    dlg.exec();
}

void KohdennusMuokkaus::poista()
{
   kp()->kohdennukset()->poistaRivi( proxy->mapToSource( ui->view->currentIndex()).row());
}



void KohdennusMuokkaus::riviValittu(const QModelIndex &index)
{
    ui->muokkaaNappi->setEnabled( index.isValid());
    ui->poistaNappi->setEnabled( index.isValid() &&
                                 index.data(KohdennusModel::VientejaRooli).toInt() == 0);
    // Saa poistaa, jos ei ole vientejä tai id=-1 eli ei vielä tallennettu
    // Kohdentamattomiin käytetään id:tä 0
}
