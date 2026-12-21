/*
   Copyright (C) 2018 Arto Hyvättinen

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

#include "laskusivu.h"

#include "db/kirjanpito.h"
#include "lisaikkuna.h"
#include "naytin/naytinikkuna.h"

#include "model/laskutaulumodel.h"

#include "kumppanituotewidget.h"
#include "laskulistawidget.h"

#include "viitenumero.h"
#include "pilvi/pilvimodel.h"

#include <QTabBar>
#include <QSplitter>
#include <QTableView>
#include <QPushButton>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLineEdit>
#include <QDateEdit>
#include <QLabel>
#include <QSqlQuery>

#include <QHeaderView>
#include <QSortFilterProxyModel>

LaskuSivu::LaskuSivu(QWidget * parent) :
    KitupiikkiSivu (parent) ,
    ryhmaWidget_( new KumppaniTuoteWidget()),
    kumppaniTuoteWidget_( new KumppaniTuoteWidget()),
    laskuWidget_( new LaskulistaWidget())

{
    luoUi();
    paaTab_->setCurrentIndex(MYYNTI);

    connect( paaTab_, &QTabBar::currentChanged, this, &LaskuSivu::paaTab );

    connect( asiakasSuodatusEdit_, &QLineEdit::textEdited, kumppaniTuoteWidget_, &KumppaniTuoteWidget::suodata);
    connect( asiakasSuodatusEdit_, &QLineEdit::textEdited, this, [this] (const QString& teksti) {this->laskuWidget_->suodataAsiakas(teksti,0);});
    connect( kumppaniTuoteWidget_, &KumppaniTuoteWidget::kumppaniValittu, laskuWidget_, &LaskulistaWidget::suodataAsiakas);
    connect( kumppaniTuoteWidget_, &KumppaniTuoteWidget::viiteValittu, laskuWidget_, &LaskulistaWidget::suodataViite);
    connect( ryhmaWidget_, &KumppaniTuoteWidget::ryhmaValittu, kumppaniTuoteWidget_, &KumppaniTuoteWidget::suodataRyhma);

}

void LaskuSivu::changeEvent(QEvent *event)
{
    KitupiikkiSivu::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        paivitaPaaTabTekstit();
        asiakasSuodatusEdit_->setPlaceholderText( tr("Etsi asiakkaan nimellä") );
    }
}

void LaskuSivu::paivitaPaaTabTekstit()
{
    // paaTab_ (a plain QTabBar, built in luoUi() with no .ui file behind it)
    // never retranslates on its own -- each tab's text has to be reapplied
    // here explicitly, in the same MYYNTI..HUONEISTOT order luoUi() added them.
    paaTab_->setTabText(MYYNTI, tr("&Myynnit"));
    paaTab_->setTabText(OSTO, tr("&Ostot"));
    paaTab_->setTabText(REKISTERI, tr("&Rekisteri"));
    paaTab_->setTabText(ASIAKAS, tr("&Asiakkaat"));
    paaTab_->setTabText(TOIMITTAJA, tr("&Toimittajat"));
    paaTab_->setTabText(TUOTTEET, tr("T&uotteet"));
    paaTab_->setTabText(VAKIOVIITTEET, tr("&Vakioviitteet"));
    paaTab_->setTabText(HUONEISTOT, tr("&Huoneistot"));
}

LaskuSivu::~LaskuSivu()
{
    delete ryhmaWidget_;
    delete kumppaniTuoteWidget_;
    delete laskuWidget_;
}

void LaskuSivu::siirrySivulle()
{
    // Huoneistot koskevat vain asunto-osakeyhtiöitä (pilvessä): muilta piilotetaan
    const bool huoneistot = qobject_cast<PilviModel*>(kp()->yhteysModel()) &&
            kp()->asetukset()->asetus(AsetusModel::Tilikartta) == QLatin1String("Asunto-osakeyhtiö");
    paaTab_->setTabVisible( HUONEISTOT, huoneistot );
    if( !huoneistot && paaTab_->currentIndex() == HUONEISTOT )
        paaTab_->setCurrentIndex(MYYNTI);

    paaTab( paaTab_->currentIndex() );
}

QString LaskuSivu::ohjeSivunNimi()
{
    switch (paaTab_->currentIndex()) {
        // Samat sivut kuin alarivin Ohje-painikkeella (KumppaniTuoteWidget::naytaOhje)
        case OSTO:
            return "laskutus/ostot";
        case TOIMITTAJA:
            return "laskutus/toimittajat";
        case ASIAKAS:
            return "laskutus/asiakkaat";
        case REKISTERI:
            return "laskutus/ryhmat";
        case TUOTTEET:
            return "laskutus/tuotteet";
        case VAKIOVIITTEET:
            return "laskutus/vakioviitteet";
        case HUONEISTOT:
            return "laskutus/huoneistot";
        default:
            return "laskutus";
    }

}

void LaskuSivu::outbox()
{
    paaTab_->setCurrentIndex(MYYNTI);
    kumppaniTuoteWidget_->setVisible(false);
    laskuWidget_->setVisible(true);
    ryhmaWidget_->setVisible(false);
    laskuWidget_->alalehti(LaskuSivu::LAHETETTAVAT);
}

void LaskuSivu::paaTab(int indeksi)
{

    if( indeksi == REKISTERI) {
        if(splitter_->widget(0) != ryhmaWidget_) {
            splitter_->replaceWidget(0, ryhmaWidget_);
        }
        if(splitter_->widget(1) != kumppaniTuoteWidget_) {
            splitter_->replaceWidget(1, kumppaniTuoteWidget_);
        }
        ryhmaWidget_->nayta(KumppaniTuoteWidget::RYHMAT);
        kumppaniTuoteWidget_->nayta(KumppaniTuoteWidget::REKISTERI);
    } else {
        if( splitter_->widget(1) != laskuWidget_)
            splitter_->replaceWidget(1, laskuWidget_);
        if( splitter_->widget(0) != kumppaniTuoteWidget_)
            splitter_->replaceWidget(0, kumppaniTuoteWidget_);
    }

    kumppaniTuoteWidget_->setVisible( indeksi >= REKISTERI);
    laskuWidget_->setVisible( indeksi != TUOTTEET && indeksi != REKISTERI );
    ryhmaWidget_->setVisible( indeksi == REKISTERI );


    if( indeksi >= REKISTERI )
        kumppaniTuoteWidget_->nayta( indeksi - 2);    
    else if( indeksi < REKISTERI)
        kumppaniTuoteWidget_->nayta( indeksi);



    if( indeksi!=REKISTERI && indeksi != TUOTTEET)
    {                
        laskuWidget_->nayta( indeksi );
        laskuWidget_->suodataAsiakas( asiakasSuodatusEdit_->text() );
        laskuWidget_->paivita();
    }

    if( indeksi == ASIAKAS || indeksi == MYYNTI)
        asiakasSuodatusEdit_->setPlaceholderText(tr("Suodata asiakkaan nimellä"));
    else if( indeksi == TOIMITTAJA || indeksi == OSTO)
        asiakasSuodatusEdit_->setPlaceholderText(tr("Suodata toimittajan nimellä"));
    else if( indeksi == REKISTERI )
        asiakasSuodatusEdit_->setPlaceholderText(tr("Suodata nimellä"));
    else if( indeksi == VAKIOVIITTEET) {
        asiakasSuodatusEdit_->setPlaceholderText(tr("Suodata otsikolla"));        
    } else if( indeksi == HUONEISTOT) {
        asiakasSuodatusEdit_->setPlaceholderText(tr("Suodata huoneistotunnuksella"));        
    } else
        asiakasSuodatusEdit_->setPlaceholderText(tr("Suodata tuotteen nimellä"));


}

void LaskuSivu::luoUi()
{
    paaTab_ = new QTabBar();

    paaTab_->addTab(QIcon(":/pic/lucide/plus.svg"),tr("&Myynnit"));
    paaTab_->addTab(QIcon(":/pic/lucide/trash-2-red.svg"),tr("&Ostot") );
    paaTab_->addTab(QIcon(":/pic/lucide/users.svg"),tr("&Rekisteri"));
    paaTab_->addTab(QIcon(":/pic/lucide/user.svg"),tr("&Asiakkaat"));
    paaTab_->addTab(QIcon(":/pic/lucide/briefcase.svg"),tr("&Toimittajat"));
    paaTab_->addTab(QIcon(":/pic/lucide/mailbox.svg"),tr("T&uotteet"));
    paaTab_->addTab(QIcon(":/pic/lucide/barcode.svg"), tr("&Vakioviitteet"));
    paaTab_->addTab(QIcon(":/pic/lucide/building-2.svg"), tr("&Huoneistot"));
    // NB: paivitaPaaTabTekstit() below must list these same eight labels, in
    // this same order, for LanguageChange to keep re-applying correctly.

    asiakasSuodatusEdit_ = new QLineEdit();
    asiakasSuodatusEdit_->setPlaceholderText( tr("Etsi asiakkaan nimellä") );

    QHBoxLayout *ylarivi = new QHBoxLayout;
    ylarivi->addWidget(paaTab_);
    ylarivi->addWidget(asiakasSuodatusEdit_);

    splitter_ = new QSplitter(Qt::Vertical);

    splitter_->addWidget( kumppaniTuoteWidget_ );
    splitter_->addWidget(laskuWidget_);

    QVBoxLayout *paaLeiska = new QVBoxLayout;
    paaLeiska->addLayout(ylarivi);
    paaLeiska->addWidget(splitter_);

    setLayout(paaLeiska);

}
