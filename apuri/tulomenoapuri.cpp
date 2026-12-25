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
#include "debugtrace.h"
#include "tulomenoapuri.h"
#include "kieli/kielet.h"
#include "ui_tulomenoapuri.h"
#include "tools/ohjeikkuna.h"
#include "apuririvit.h"

#include "db/kirjanpito.h"
#include "model/tosite.h"
#include "model/tositeviennit.h"
#include "db/tositetyyppimodel.h"
#include "rekisteri/asiakastoimittajadlg.h"
#include "model/maksutapamodel.h"
#include "alv/alvilmoitustenmodel.h"

#include <QSortFilterProxyModel>
#include <QDebug>
#include <QJsonDocument>
#include <QMessageBox>
#include <QKeyEvent>
#include <QSettings>
#include <QTimer>
#include <utility>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include "kirjaus/viennitview.h"
#include <QLineEdit>
#include <QHBoxLayout>
#include <QUrl>
#include <QUrlQuery>
#include <QRegularExpression>
#include <QSet>
#include <QLocale>
#include <algorithm>
#include "pilvi/pilvimodel.h"
#include "pilvi/pilvikysely.h"

TuloMenoApuri::TuloMenoApuri(QWidget *parent, Tosite *tosite) :
    ApuriWidget (parent, tosite),
    ui(new Ui::TuloMenoApuri),
    rivit_(new ApuriRivit(this)),
    maksutapaModel_(new MaksutapaModel(this))
{
    ui->setupUi(this);

    // Viimeisin maksutapa säilyy jotta maksuperusteinen elämä on helpompaa
    viimeMaksutapa_ = kp()->settings()->value( kp()->asetukset()->asetus(AsetusModel::UID) + "/ViimeMaksutapa" ).toString();

    veroFiltteri_ = new QSortFilterProxyModel(this);
    veroFiltteri_->setFilterRole( VerotyyppiModel::KoodiTekstiRooli);
    veroFiltteri_->setSourceModel( kp()->alvTyypit());
    ui->alvCombo->setModel(veroFiltteri_);
    VerotyyppiModel::sovitaCombo(ui->alvCombo, 26);

    // Ohjeet vaikeimmille valinnoille (sisältö palvelimella, käyttöliittymän kielellä)
    OhjeIkkuna::lisaaOhjeNappi( ui->alvCombo, QStringLiteral("kirjaus/alv"));
    OhjeIkkuna::lisaaOhjeNappi( ui->loppuEdit, QStringLiteral("kirjaus/jaksotus"));

    ui->alkuEdit->setNull();
    ui->loppuEdit->setNull();
    paivitaJaksotusNakyvyys();
    ui->erapaivaEdit->setNull();

    ui->maksutapaCombo->setModel( maksutapaModel_ );
    ui->kohdennusCombo->valitseNaytettavat(KohdennusProxyModel::KOHDENNUKSET_PROJEKTIT);

    ui->tilellaView->setModel( rivit_);
    // Kiinteä leveyssuhde vasen : rivi : rivitaulukko, ettei pitkä selite/tuoteteksti
    // purista rivitaulukkoa kapeaksi (päätös 2026-12-22)
    ui->horizontalLayout_4->setStretch(0, 3);
    ui->horizontalLayout_4->setStretch(1, 4);
    ui->horizontalLayout_4->setStretch(2, 3);
    ui->tilellaView->setMinimumWidth(320);
    ui->tilellaView->horizontalHeader()->setSectionResizeMode(ApuriRivit::TILI, QHeaderView::Stretch);
    if( !kp()->asetukset()->onko(AsetusModel::AlvVelvollinen))
        ui->tilellaView->hideColumn(ApuriRivit::ALV);


    connect( ui->tiliEdit, &TilinvalintaLine::textChanged, this, &TuloMenoApuri::tiliMuuttui );

    connect( ui->maaraEdit, &KpEuroEdit::textEdited, this, &TuloMenoApuri::maaraMuuttui);
    connect( ui->verotonEdit, &KpEuroEdit::textEdited, this, &TuloMenoApuri::verotonMuuttui);

    asetaAlvKannat(ui->alvProssa, tosite->pvm());
    ui->alvProssa->setValidator(new QRegularExpressionValidator(QRegularExpression("\\d{1,2}(,\\d{1,2})\\s?%?"),this));
    connect( ui->alvProssa, &QComboBox::currentTextChanged, this, &TuloMenoApuri::veroprossaMuuttui);

    connect( ui->lisaaRiviNappi, &QPushButton::clicked, this, &TuloMenoApuri::lisaaRivi);
    connect( ui->poistaRiviNappi, &QPushButton::clicked, this, &TuloMenoApuri::poistaRivi);

    connect( ui->tilellaView->selectionModel(), &QItemSelectionModel::currentRowChanged , this, &TuloMenoApuri::haeRivi);

    riviLabel_ = new QLabel(this);
    riviLabel_->setStyleSheet("color: palette(mid);");
    riviLabel_->hide();
    ui->verticalLayout->insertWidget(0, riviLabel_);
    connect( ui->tilellaView->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &TuloMenoApuri::paivitaRiviLabel);
    connect( rivit_, &QAbstractItemModel::rowsInserted, this, &TuloMenoApuri::paivitaRiviLabel);
    connect( rivit_, &QAbstractItemModel::rowsRemoved, this, &TuloMenoApuri::paivitaRiviLabel);
    connect( rivit_, &QAbstractItemModel::modelReset, this, &TuloMenoApuri::paivitaRiviLabel);
    connect( ui->seliteEdit, &QLineEdit::textChanged, this, &TuloMenoApuri::seliteMuuttui);
    connect( ui->alvCombo, &QComboBox::currentTextChanged, this, &TuloMenoApuri::verolajiMuuttui);
    connect( ui->vahennysCheck, &QCheckBox::stateChanged, this, &TuloMenoApuri::alvVahennettavaMuuttui);

    connect( ui->kohdennusCombo, &KohdennusCombo::kohdennusVaihtui, this, &TuloMenoApuri::kohdennusMuuttui);
    connect( ui->merkkauksetCC, &CheckCombo::currentTextChanged, this, &TuloMenoApuri::merkkausMuuttui );

    connect( ui->alkuEdit, &KpDateEdit::dateChanged, this, &TuloMenoApuri::jaksoAlkaaMuuttui);
    connect( ui->loppuEdit, &KpDateEdit::dateChanged, this, &TuloMenoApuri::jaksoLoppuuMuuttui);
    connect( ui->poistoSpin, SIGNAL(valueChanged(int)), this, SLOT(poistoAikaMuuttuu()));

    connect( ui->maksutapaCombo, &QComboBox::currentTextChanged, this, &TuloMenoApuri::maksutapaMuuttui);
    connect( ui->eraCombo, &EraCombo::valittu, this, &TuloMenoApuri::vastatiliMuuttui);
    connect( ui->vastatiliLine, &TilinvalintaLine::textChanged, this, &TuloMenoApuri::vastatiliMuuttui);

    connect( ui->viiteEdit, &QLineEdit::textEdited, this, &TuloMenoApuri::tositteelle);
    connect( ui->laskuPvm, &KpDateEdit::dateChanged, this, &TuloMenoApuri::tositteelle);
    connect( ui->erapaivaEdit, &KpDateEdit::dateChanged, this, &TuloMenoApuri::tositteelle);

    connect( ui->asiakasToimittaja, &AsiakasToimittajaValinta::muuttui, this, &TuloMenoApuri::tositteelle);
    connect( ui->asiakasToimittaja, &AsiakasToimittajaValinta::muuttui, this, &TuloMenoApuri::kumppaniValittu);

    connect( ui->vastatiliLine, &TilinvalintaLine::textChanged, this, &TuloMenoApuri::vastatiliMuuttui);
    connect( ui->laskuNumeroEdit, &QLineEdit::textChanged, tosite, &Tosite::asetaLaskuNumero);

    connect( tosite, &Tosite::otsikkoMuuttui, this, &TuloMenoApuri::tositteelle);
    connect( tosite, &Tosite::pvmMuuttui, this, &TuloMenoApuri::pvmMuuttui);
    connect( tosite, &Tosite::eraPvmMuuttui, ui->erapaivaEdit,[this] (const QDate& erapvm) { if(erapvm != ui->erapaivaEdit->date() && ui->erapaivaEdit->isVisible()) ui->erapaivaEdit->setDate(erapvm); } );
    connect( ui->eraCombo, &EraCombo::currentTextChanged, this, &TuloMenoApuri::tositteelle);
    connect( ui->eraCombo, &EraCombo::valittu, this, &TuloMenoApuri::eraValittu);

    // Kululaskun korvauksen saaja: palkanlaskennan työntekijät (muokattava,
    // jotta myös palkattoman henkilön, esim. hallituksen jäsenen, voi kirjoittaa)
    tyontekijaCombo_ = new QComboBox(this);
    tyontekijaCombo_->setEditable(true);
    tyontekijaCombo_->setInsertPolicy(QComboBox::NoInsert);
    tyontekijaCombo_->lineEdit()->setPlaceholderText(tr("Kulujen korvauksen saajan nimi"));
    tyontekijaCombo_->setVisible(false);
    {
        ui->formLayout_2->removeWidget(ui->asiakasToimittaja);
        QWidget* kentta = new QWidget(this);
        QHBoxLayout* hl = new QHBoxLayout(kentta);
        hl->setContentsMargins(0,0,0,0);
        hl->addWidget(ui->asiakasToimittaja);
        hl->addWidget(tyontekijaCombo_);
        kululaskuTila_ = new QLabel(this);
        kululaskuTila_->setVisible(false);
        hl->addWidget(kululaskuTila_);
        ui->formLayout_2->setWidget(2, QFormLayout::FieldRole, kentta);
    }
    connect( tyontekijaCombo_, &QComboBox::currentTextChanged, this, &TuloMenoApuri::tyontekijaValittu);

    // Products of the selected row, between the description and the route
    tuotteetLabel_ = new QLabel(tr("Tuotteet"), this);
    tuotteetNappi_ = new QPushButton(this);
    tuotteetNappi_->setFlat(true);
    tuotteetNappi_->setCursor(Qt::PointingHandCursor);
    tuotteetNappi_->setStyleSheet(QStringLiteral("text-align: left; padding: 2px 4px;"));
    tuotteetNappi_->setToolTip(tr("Näytä tuotteet"));
    ui->formLayout->addRow(tuotteetLabel_, tuotteetNappi_);
    tuotteetLabel_->setVisible(false);
    tuotteetNappi_->setVisible(false);
    connect( tuotteetNappi_, &QPushButton::clicked, this, [this] {
        if( rivit_->rowCount())
            ViennitView::naytaTuotteet(this, rivi()->items());
    });

    // Receipt route picker below the line fields (cloud books only)
    reittiCombo_ = new QComboBox(this);
    reittiCombo_->setVisible(false);
    {
        QLabel* reittiLabel = new QLabel(tr("Kuittireitti"), this);
        reittiLabel->setVisible(false);
        ui->formLayout->addRow(reittiLabel, reittiCombo_);
        connect( reittiCombo_, &QObject::destroyed, reittiLabel, &QObject::deleteLater);
        reittiCombo_->setProperty("otsikko", QVariant::fromValue<QObject*>(reittiLabel));
    }
    connect( reittiCombo_, &QComboBox::activated, this, &TuloMenoApuri::kuittireittiValittu);
    haeKuittireitit();

    // Kululaskun menotilit tunnistetaan automaattisesti (sama palvelu kuin
    // ostolaskuilla); käyttäjä voi korjata tilin, jolloin sitä ei korvata
    tunnistusAjastin_ = new QTimer(this);
    tunnistusAjastin_->setSingleShot(true);
    tunnistusAjastin_->setInterval(900);
    connect( tunnistusAjastin_, &QTimer::timeout, this, &TuloMenoApuri::tunnistaKululaskunTilit);
    connect( ui->seliteEdit, &QLineEdit::textEdited, this, [this] { if( onKululasku()) tunnistusAjastin_->start(); });
    connect( ui->maaraEdit, &KpEuroEdit::textEdited, this, [this] { if( onKululasku()) tunnistusAjastin_->start(); });
    connect( tosite, &Tosite::talletettu, this, [this](int id, int, const QDate&, const QString&, int tila) {
        if( onKululasku() && tila >= Tosite::KIRJANPIDOSSA )
            rekisteroiKululasku(id, kululaskuTyontekijaId_);
    });
    connect( tosite, &Tosite::ladattu, this, [this] {
        kululaskuTyontekijaId_.clear();
        kululaskuTila_->setVisible(false);
        if( onKululasku() )
            haeKululaskunTyontekija(this->tosite()->id());
    });

    ui->seliteEdit->installEventFilter(this);
    ui->maksutapaCombo->installEventFilter(this);
    ui->laskuNumeroEdit->installEventFilter(this);
    ui->laskuPvm->installEventFilter(this);
    ui->viiteEdit->installEventFilter(this);
    ui->erapaivaEdit->installEventFilter(this);
}

TuloMenoApuri::~TuloMenoApuri()
{
    kp()->settings()->setValue(kp()->asetukset()->asetus(AsetusModel::UID) + "/ViimeMaksutapa", viimeMaksutapa_);
    delete ui;
}

void TuloMenoApuri::otaFokus()
{
    ui->maksutapaCombo->setFocus();
}

void TuloMenoApuri::tuo(QVariantMap map)
{
    tuonnissa_ = true;

    // Sähköisen laskun aineistossa on aina lasku-osio; pelkkä tyyppiarvo ei riitä
    if( map.value("tyyppi").toInt() == TositeTyyppi::SAAPUNUTVERKKOLASKU && map.contains("lasku")) {

        QVariantMap lasku = map.value("lasku").toMap();
        ui->asiakasToimittaja->tuonti( map.value("toimittaja").toMap() );
        ui->laskuPvm->setDate( lasku.value("pvm").toDate() );
        ui->erapaivaEdit->setDate( lasku.value("erapvm").toDate());
        ui->laskuNumeroEdit->setText( lasku.value("numero").toString());
        ui->viiteEdit->setText( lasku.value("viite").toString().remove(QRegularExpression("^0+")));

        QVariantList alvit = map.value("alv").toList();
        for(int i=0; i < alvit.count(); i++) {
            QVariantMap alvi = alvit.value(i).toMap();
            TositeVienti vienti;

            // Valinnainen ryhmäkohtainen tili ensin: sen vaihtuminen valitsee
            // oletusverolajin, ehdotettu alvkoodi asetetaan vasta sen jälkeen
            if( alvi.value("tili").toInt() > 0)
                ui->tiliEdit->valitseTiliNumerolla( alvi.value("tili").toInt() );

            ui->alvCombo->setCurrentIndex(
                        ui->alvCombo->findData(alvi.value("alvkoodi")));            
            setAlvProssa(alvi.value("alvprosentti").toDouble());

            Euro netto( alvi.value("netto").toString());
            Euro vero( alvi.value("vero").toString());
            Euro brutto = netto + vero;

            ui->maaraEdit->setEuro(brutto);
            emit ui->maaraEdit->textEdited( ui->maaraEdit->text());

            if( i < alvit.count() - 1)
                lisaaRivi();
        }

    } else {
        // Pilven tunnistus voi palauttaa useita verokantaryhmiä (alv[]: alvkoodi,
        // alvprosentti, netto, vero, tili): silloin täytetään yksi rivi per ryhmä.
        // Käytössä vain kun ryhmiä on vähintään kaksi ja niiden summa täsmää
        // kokonaissummaan (summa, ero enintään 2 snt, sama raja kuin palvelimella); muuten käytetään vanhaa
        // yhden rivin tapaa. Jo täytettyä tositetta ei ylikirjoiteta.
        const QVariantList alvRyhmat = map.value("alv").toList();
        bool moniRivi = false;
        if( alvRyhmat.count() >= 2 && map.contains("summa") && !ui->maaraEdit->euro() && rivit_->rowCount() <= 1 ) {
            Euro ryhmienSumma;
            for( const QVariant& ryhma : alvRyhmat) {
                const QVariantMap r = ryhma.toMap();
                ryhmienSumma += Euro(r.value("netto").toString()) + Euro(r.value("vero").toString());
            }
            const Euro kokonaissumma( map.value("summa").toString());
            const qlonglong ero = qAbs( static_cast<qlonglong>(ryhmienSumma) - static_cast<qlonglong>(kokonaissumma) );
            moniRivi = ero <= 2;
        }

        Euro summa( map.value("summa").toString());
        if( moniRivi ) {
            for( int i = 0; i < alvRyhmat.count(); i++) {
                const QVariantMap r = alvRyhmat.at(i).toMap();
                // Tili ensin: sen vaihtuminen valitsee tilin oletusverolajin,
                // ehdotettu alvkoodi asetetaan vasta sen jälkeen
                if( r.value("tili").toInt() > 0)
                    ui->tiliEdit->valitseTiliNumerolla( r.value("tili").toInt() );
                const int alvIndeksi = ui->alvCombo->findData( r.value("alvkoodi") );
                if( alvIndeksi >= 0)
                    ui->alvCombo->setCurrentIndex(alvIndeksi);
                if( r.contains("alvprosentti") )
                    setAlvProssa( r.value("alvprosentti").toDouble());

                const Euro brutto = Euro(r.value("netto").toString()) + Euro(r.value("vero").toString());
                ui->maaraEdit->setEuro(brutto);
                emit ui->maaraEdit->textEdited( ui->maaraEdit->text());

                if( i < alvRyhmat.count() - 1)
                    lisaaRivi();
            }
        } else if( summa && !ui->maaraEdit->euro()) {
            ui->maaraEdit->setEuro(summa);
            emit ui->maaraEdit->textEdited( ui->maaraEdit->text() );
        }
        if( !map.value("laskunnumero").toString().isEmpty() && ui->laskuNumeroEdit->text().isEmpty())
            ui->laskuNumeroEdit->setText(map.value("laskunnumero").toString());

        if( !map.value("viite").toString().isEmpty() && ui->viiteEdit->text().isEmpty())
            ui->viiteEdit->setText( map.value("viite").toString() );

        if(( !map.value("kumppaninimi").toString().isEmpty() || !map.value("kumppaniytunnus").toString().isEmpty())
                && !ui->asiakasToimittaja->id())
            ui->asiakasToimittaja->tuonti( map );

        if( map.value("erapvm").isValid() && !ui->erapaivaEdit->date().isValid())
            ui->erapaivaEdit->setDate( map.value("erapvm").toDate());

        if( map.value("maksutapa").toString() == "kateinen") {
            int maksutapaind = ui->maksutapaCombo->findData(kp()->tilit()->tiliTyypilla(TiliLaji::KATEINEN).numero(), MaksutapaModel::TiliRooli);
            if( maksutapaind >= 0)
                ui->maksutapaCombo->setCurrentIndex(maksutapaind);
        }

        // Pilven kuittitunnistus (POST /liitteet?ocr=json) voi ehdottaa myös
        // tiliä ja alv-koodia (samat avaimet "tili"/"alvkoodi"/"alvprosentti"
        // kuin TositeVienti käyttää omassa sarjallistuksessaan, ks.
        // model/tositevienti.cpp). Tili asetetaan ensin, koska sen
        // vaihtuminen (tiliMuuttui()) valitsee alv-lajin tilin oletuksen
        // mukaan -- ehdotettu alvkoodi asetetaan vasta sen jälkeen, jotta se
        // saa voittaa pelkän tilikohtaisen oletuksen.
        if( !moniRivi && map.value("tili").toInt() > 0 && ui->tiliEdit->text().isEmpty())
            ui->tiliEdit->valitseTiliNumerolla( map.value("tili").toInt() );

        if( !moniRivi && map.contains("alvkoodi") ) {
            const int alvIndeksi = ui->alvCombo->findData( map.value("alvkoodi") );
            if( alvIndeksi >= 0)
                ui->alvCombo->setCurrentIndex(alvIndeksi);
            if( map.value("alvprosentti").isValid())
                setAlvProssa( map.value("alvprosentti").toDouble());
        }
    }
    QTimer::singleShot(0, this, [this] {this->tositteelle();});
}

void TuloMenoApuri::salliMuokkaus(bool sallitaanko)
{
    for( QObject* object : children()) {
        QWidget* widget = qobject_cast<QWidget*>(object);
        if(!widget)
            continue;
        if(widget->objectName() == "loppuEdit")
            widget->setEnabled(ui->alkuEdit->date().isValid() && sallitaanko);
        else if(widget->objectName() == "tilellaView")
            widget->setEnabled(true);
        else
            widget->setEnabled(sallitaanko);
    }
        ui->poistaRiviNappi->setEnabled( sallitaanko && rivit_->rowCount() > 1 );
}

void TuloMenoApuri::teeReset()
{

    // Haetaan tietoja mallista ;)
    bool menoa = tosite()->tyyppi() < TositeTyyppi::TULO;
    tuonnissa_ = false;

    // Aiemmin "Ei kirjausta" -merkitty tosite (kaikki viennit 9999) pysyy sellaisena
    {
        TositeViennit* tv = tosite()->viennit();
        bool kaikki9999 = tv->rowCount() > 0;
        for( int i = 0; i < tv->rowCount() && kaikki9999; ++i )
            kaikki9999 = tv->vienti(i).tili() && tv->vienti(i).tili() == kp()->tilit()->eiKirjaustaTili();
        eiKirjausta_ = kaikki9999;
    }
    // Ostovelka jaettu "maksettava" + "aiemmin maksettu" -riveihin (abkPriorPaid):
    // apuri kokoaa vastakirjauksen yhdelle riville, joten varoitetaan ensimmäisestä muutoksesta
    {
        aiempiMaksu_ = false;
        aiempiMaksuVaroitettu_ = false;
        for( const auto& v : tosite()->viennit()->viennit() )
            if( v.value("abkPriorPaid").toBool() ) { aiempiMaksu_ = true; break; }
    }
    rivit_->asetaTyyppi(menoa ? TositeVienti::VientiTyyppi::OSTO : TositeVienti::VientiTyyppi::MYYNTI, !menoa);

    alusta( menoa );

    rivit_->clear();
    ui->viiteEdit->clear();
    ui->erapaivaEdit->setNull();

    ui->viiteEdit->setText( tosite()->viite());
    ui->laskuPvm->setDate( tosite()->laskupvm().isValid() ? tosite()->laskupvm() : tosite()->pvm());
    ui->erapaivaEdit->setDate( tosite()->erapvm());    
    ui->laskuNumeroEdit->setText( tosite()->laskuNumero());

    if( tosite()->kumppani() || !tosite()->kumppaninimi().isEmpty())
        ui->asiakasToimittaja->valitse(tosite()->kumppanimap());
    else
        ui->asiakasToimittaja->clear();


    for( auto vienti : tosite()->viennit()->viennit() ) {

        // Jos vastakirjaus käsitellään itse
        // Muuten riveille


        if( vienti.tyyppi() % 100 == TositeVienti::VASTAKIRJAUS) {
            if(vienti.eraId()) {
                valitutErat_.insert(vienti.tili(), vienti.era());
            }

            Tili* vastatili = kp()->tilit()->tili( vienti.tili());                        
            if( vastatili ) {
                int maksutapaindeksi = ui->maksutapaCombo->count() - 1;
                bool uusiEra = vienti.eraId() && vienti.eraId() == vienti.id(); // Tämä vienti aloittaa uuden erän

                for(int i=0; i < ui->maksutapaCombo->count()-1; i++) {
                    const int maksutavanTili = ui->maksutapaCombo->itemData(i, MaksutapaModel::TiliRooli).toInt();
                    const bool uusiEraMaksutavassa = ui->maksutapaCombo->itemData(i, MaksutapaModel::UusiEraRooli).toBool();

                    if( maksutavanTili == vastatili->numero() && uusiEra == uusiEraMaksutavassa) {
                        maksutapaindeksi = i;
                        break;
                    }
                }
                ui->maksutapaCombo->setCurrentIndex( maksutapaindeksi );
                ui->vastatiliLine->valitseTiliNumerolla( vastatili->numero() );

                if( vastatili->eritellaankoTase()) {
                    if(uusiEra)
                        ui->eraCombo->valitseUusiEra();
                    else
                        ui->eraCombo->valitse( vienti.era() );
                }
                maksutapaMuuttui();

                if( !vienti.arkistotunnus().isEmpty())
                    arkistotunnus_ = vienti.arkistotunnus();
            }

        } else {
            if(vienti.selite() == tosite()->otsikko())
                vienti.setSelite(QString());
            rivit_->lisaa(vienti);
        }

    }
    if( !rivit_->rowCount())
        rivit_->lisaaRivi(menoa_ ? kp()->asetukset()->luku("OletusMenotili") : kp()->asetukset()->luku("OletusMyyntitili"));

    ui->tilellaView->setVisible( rivit_->rowCount() > 1 );
    ui->poistaRiviNappi->setEnabled( rivit_->rowCount() > 1 );

    if( rivit_->rowCount())
        ui->tilellaView->selectRow(0);


    tiliMuuttui();    


}

bool TuloMenoApuri::teeTositteelle()
{        
    if( resetoidaanko())
        return false;

    if( aiempiMaksu_ && !aiempiMaksuVaroitettu_ ) {
        aiempiMaksuVaroitettu_ = true;
        // Ei keskeytetä kirjoittamista: ilmoitus näytetään tapahtumasilmukasta
        QTimer::singleShot(0, this, [this] {
            QMessageBox::warning(this, tr("Aiemmin maksettu osuus"),
                tr("Tämän laskun ostovelka on jaettu kahdelle riville: nyt maksettava osuus ja aiemmin maksettu osuus. "
                   "Tällä lomakkeella tehty muutos yhdistää ne yhdeksi riviksi.\n\n"
                   "Jos haluat säilyttää jaon, sulje tosite tallentamatta ja tee muutos suoraan vientiriveille."));
        });
    }

    qlonglong summa = 0l;

    QVariantList viennit = rivit_->viennit( tosite() );

    for( const auto& vienti : std::as_const(viennit)) {
        QVariantMap map = vienti.toMap();
        summa += qRound64( map.value("kredit",0).toDouble() * 100.0 );
        summa -= qRound64( map.value("debet",0).toDouble() * 100.0 );
    }

    bool menoa = tosite()->tyyppi() == TositeTyyppi::MENO ||
                 tosite()->tyyppi() == TositeTyyppi::KULULASKU ||
                 tosite()->tyyppi() == TositeTyyppi::SAAPUNUTVERKKOLASKU;

    QString otsikko = tosite()->otsikko();
    if( otsikko.isEmpty()) {
        otsikko = ui->asiakasToimittaja->nimi();
    }

    TositeVienti vasta;
    if( tosite()->viennit()->rowCount() && tosite()->viennit()->vienti(0).tyyppi() % 100 == TositeVienti::VASTAKIRJAUS)
        vasta.setId( tosite()->viennit()->vienti(0).id() );

    vasta.setTyyppi( (menoa ? TositeVienti::OSTO : TositeVienti::MYYNTI) + TositeVienti::VASTAKIRJAUS );
    vasta.setPvm( tosite()->pvm());
    Tili vastatili = kp()->tilit()->tiliNumerolla( ui->vastatiliLine->valittuTilinumero() );
    vasta.insert("tili", vastatili.numero() );

    if( vastatili.eritellaankoTase() && !onKululasku())
        vasta.setEra(ui->eraCombo->valittuEra() ) ;

    if( summa > 0)
        vasta.setDebet( summa );
    else
        vasta.setKredit( 0 - summa );

    vasta.setSelite(otsikko);
    if( !arkistotunnus_.isEmpty())
        vasta.setArkistotunnus(arkistotunnus_);

    // Asiakas tai toimittaja (kululaskussa korvauksen saaja)
    QVariantMap kumppaniMap;
    if( onKululasku() ) {
        const QString nimi = tyontekijaCombo_->currentText().trimmed();
        if( !nimi.isEmpty())
            kumppaniMap.insert("nimi", nimi);
        if( otsikko.isEmpty())
            otsikko = nimi;
    } else {
    if( ui->asiakasToimittaja->id() > 0)
        kumppaniMap.insert("id", ui->asiakasToimittaja->id());
    if( !ui->asiakasToimittaja->nimi().isEmpty())
        kumppaniMap.insert("nimi", ui->asiakasToimittaja->nimi());
    if( !ui->asiakasToimittaja->ibanit().isEmpty())
        kumppaniMap.insert("iban", ui->asiakasToimittaja->ibanit());
    }

    tosite()->asetaKumppani(kumppaniMap);
    vasta.setKumppani(kumppaniMap);


    if( summa || tosite()->data(Tosite::TILA).toInt() == Tosite::MALLIPOHJA) {
        viennit.insert(0, vasta);
    }

    bool laskulle = (vastatili.onko(TiliLaji::OSTOVELKA) || vastatili.onko(TiliLaji::MYYNTISAATAVA))
            && vastatili.eritellaankoTase()
            && ui->maksutapaCombo->currentData(MaksutapaModel::UusiEraRooli).toBool()
            && !onKululasku();

    if( laskulle ) {
        tosite()->asetaLaskupvm( ui->laskuPvm->date());
        tosite()->asetaErapvm( ui->erapaivaEdit->date());
        tosite()->asetaViite( ui->viiteEdit->text());
    } else {
        tosite()->asetaLaskupvm(QDate());
        tosite()->asetaErapvm(QDate());
        tosite()->asetaViite(QString());
    }

    // Products of income/expense rows: the row description as an untranslated
    // item. Items from an import (finvoice/CSV, with translations) are kept as
    // they were; items this wizard derived from the old description follow
    // the new description.
    {
        // Each row carries its own items (ApuriRivi), so removed or reordered
        // rows and unsaved entries keep the right products.
        for( int i = 0; i < viennit.count(); i++) {
            QVariantMap v = viennit.at(i).toMap();
            if( v.value("tyyppi").toInt() % 100 != TositeVienti::KIRJAUS)
                continue;
            // A received e-invoice's items come only from the invoice itself:
            // kept as they are (also none), never derived from the description
            if( tosite()->tyyppi() == TositeTyyppi::SAAPUNUTVERKKOLASKU)
                continue;
            if( v.value("items").toList().isEmpty()) {
                const QString selite = v.value("selite").toString().section(QStringLiteral(" | items:"), 0, 0).trimmed();
                if( selite.isEmpty())
                    v.remove("items");
                else
                    v.insert("items", QVariantList{QVariantMap{{"orig", selite}, {"tr", QVariantMap()}}});
            }
            viennit[i] = v;
        }
    }

    if( onKululasku() ) {
        // Rivin selite muodossa "<teksti> | items:<teksti>", jotta palvelin
        // oppii käyttäjän tilikorjaukset (classification_corrections)
        QSet<int> menotilit;
        for(const auto& r : rivit_->rivit())
            menotilit.insert(r.tilinumero());
        for(int i = 0; i < viennit.count(); i++) {
            QVariantMap v = viennit.at(i).toMap();
            if( i == 0 && v.value("tyyppi").toInt() % 100 == TositeVienti::VASTAKIRJAUS) continue;
            if( !menotilit.contains(v.value("tili").toInt())) continue;
            v.insert("selite", kululaskuSelite(v.value("selite").toString()));
            viennit[i] = v;
        }
    }

    // Rebuilding the entries must keep the import origin (abkKind, abkRoute,
    // abkDoc, abk* dates): the cloud learns classification memory per
    // document kind and route, and a lost key would make the row look like a
    // plain purchase. Copied as-is, never inferred: same row index when the
    // old entry exists, otherwise the first old entry.
    {
        static const QStringList abkAvaimet = {"specialMarker1", "abkKind", "abkRoute", "abkDoc", "abkErapvm", "abkLaskupvm", "abkInvDoc", "abkPayKind", "abkPayRef"};
        const QVariantList vanhat = tosite()->viennit()->tallennettavat();
        if( !vanhat.isEmpty()) {
            for( int i = 0; i < viennit.count(); i++) {
                const QVariantMap lahde = vanhat.value(i < vanhat.count() ? i : 0).toMap();
                QVariantMap uusi = viennit.at(i).toMap();
                bool muuttui = false;
                for( const QString& avain : abkAvaimet)
                    if( lahde.contains(avain) && !uusi.contains(avain)) {
                        uusi.insert(avain, lahde.value(avain));
                        muuttui = true;
                    }
                if( muuttui )
                    viennit[i] = uusi;
            }
        }
    }

    if( eiKirjausta_ ) {
        for( int i = 0; i < viennit.count(); ++i ) {
            QVariantMap map = viennit.at(i).toMap();
            map.insert("tili", kp()->tilit()->eiKirjaustaTili());
            viennit[i] = map;
        }
    }

    tosite()->viennit()->asetaViennit(viennit);

    if(summa)
        viimeMaksutapa_ = ui->maksutapaCombo->currentText();

    return true;
}

void TuloMenoApuri::lisaaRivi()
{
    int tili = menoa_ ? kp()->asetukset()->luku("OletusMenotili") : kp()->asetukset()->luku("OletusMyyntitili");

    ui->tilellaView->setVisible(true);
    ui->tilellaView->selectRow( rivit_->lisaaRivi(tili, tosite()->pvm()) );
    ui->poistaRiviNappi->setEnabled( true );    // Rivejä vähintään kaksi kun juuri lisätty
}

void TuloMenoApuri::poistaRivi()
{
    const int poistettava = rivilla();
    rivit_->poistaRivi( poistettava );

    ui->poistaRiviNappi->setEnabled( rivit_->rowCount() > 1 );
    // Keep a row selected so the fields always show which row they edit
    if( rivit_->rowCount())
        ui->tilellaView->selectRow( qMin(poistettava, rivit_->rowCount() - 1) );
    paivitaRiviLabel();
}

void TuloMenoApuri::paivitaRiviLabel()
{
    if( !riviLabel_) return;
    const int maara = rivit_->rowCount();
    const int nyt = ui->tilellaView->currentIndex().row();
    if( maara > 1 && nyt >= 0) {
        riviLabel_->setText(tr("Rivi %1 / %2").arg(nyt + 1).arg(maara));
        riviLabel_->show();
    } else {
        riviLabel_->hide();
    }
}

void TuloMenoApuri::eiKirjausta()
{
    const int eiKirjaustaTili = kp()->tilit()->eiKirjaustaTili();
    if( !eiKirjaustaTili ) {
        QMessageBox::warning(this, tr("Ei kirjausta"),
            tr("Tilikartasta puuttuu Muualla kirjattu -tili. Lisää se tilikarttaan (tyyppi Kirjattu muualla)."));
        return;
    }
    if( QMessageBox::question(this, tr("Ei kirjausta"),
            tr("Merkitäänkö kaikki tositteen rivit tilille %1 (ei kirjausta)?").arg(eiKirjaustaTili),
            QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes )
        return;

    eiKirjausta_ = true;
    tositteelle();
}

void TuloMenoApuri::tiliMuuttui()
{
    if( !rivit_->rowCount())
        return;

    Tili tili = ui->tiliEdit->valittuTili();
    if( onKululasku() && !resetoidaanko() && !tunnistusAsettaa_ && tili.numero() != rivi()->tilinumero())
        rivi()->setTiliKasin(true);
    rivi()->setTili(tili.numero());

    bool tasapoisto = tili.onko(TiliLaji::TASAERAPOISTO);
    ui->poistoLabel->setVisible(tasapoisto);
    ui->poistoSpin->setVisible(tasapoisto);

    if( !resetoidaanko() || ( !tosite()->id() && tosite()->viennit()->vienti(0).arkistotunnus().isEmpty() ) ) {
        // Vastaviennillä arkistotunnus kun tehdään tiliotteelta uutta riviä

        if( tasapoisto ) {
            ui->poistoSpin->setValue( tili.luku("tasaerapoisto") / 12 );
            poistoAikaMuuttuu();
        }

        if( !kp()->alvIlmoitukset()->onkoIlmoitettu(tosite()->pvm())) {
            if( kp()->onkoAlvVelvollinen(tosite()->pvm()) )
            {
                int verotyyppi = tili.luku("alvlaji");
                bool maksuperuste = kp()->onkoMaksuperusteinenAlv(tosite()->pvm()) && ( ui->vastatiliLine->valittuTili().onko(TiliLaji::OSTOVELKA)
                                                                    || ui->vastatiliLine->valittuTili().onko(TiliLaji::MYYNTISAATAVA));

                if( verotyyppi == AlvKoodi::OSTOT_NETTO && tosite()->tyyppi() == TositeTyyppi::TULO && tili.onko(TiliLaji::TASE))
                    verotyyppi = AlvKoodi::MYYNNIT_NETTO;
                if( verotyyppi == AlvKoodi::OSTOT_NETTO && maksuperuste)
                    verotyyppi = AlvKoodi::MAKSUPERUSTEINEN_OSTO;
                if( verotyyppi == AlvKoodi::MYYNNIT_NETTO && maksuperuste)
                    verotyyppi = AlvKoodi::MAKSUPERUSTEINEN_MYYNTI;                

                // Varmistetaan, että verotyyppi säilyy
                QString filtteri = veroFiltteri_->filterRegularExpression().pattern();
                const QRegularExpression uusifiltteri = QRegularExpression(filtteri.left( filtteri.length() - 1 ) + "|" + QString::number(verotyyppi) + ")");
                veroFiltteri_->setFilterRegularExpression( uusifiltteri );

                ui->alvCombo->setCurrentIndex( ui->alvCombo->findData( verotyyppi, VerotyyppiModel::KoodiRooli ) );
                double pohjaAlv = tili.alvprosentti();
                // Automaattinen alv-muutos
                double alv = vakioAlv(pohjaAlv, tosite()->pvm());
                setAlvProssa( alv );
            } else {
                ui->alvCombo->setCurrentIndex( ui->alvCombo->findData( AlvKoodi::EIALV, VerotyyppiModel::KoodiRooli) );
            }
        }

        if( tili.luku("vastatili") && rivit_->rowCount()<2) {
            int vastatili = tili.luku("vastatili");
            ui->vastatiliLine->valitseTiliNumerolla(vastatili);
            int maksutapaind = ui->maksutapaCombo->findData(vastatili, MaksutapaModel::TiliRooli);
            if( maksutapaind >= 0)
                ui->maksutapaCombo->setCurrentIndex(maksutapaind);
            else
                ui->maksutapaCombo->setCurrentIndex(ui->maksutapaCombo->count()-1);
        }

        if(tili.luku("kohdennus"))
            ui->kohdennusCombo->valitseKohdennus( tili.luku("kohdennus") );
        
        emit rivit_->dataChanged( rivit_->index(rivilla(),  ApuriRivit::TILI),
                                 rivit_->index(rivilla(), ApuriRivit::TILI));

        tositteelle();
    }

}

void TuloMenoApuri::verolajiMuuttui()
{    

    int alvkoodi = ui->alvCombo->currentData( VerotyyppiModel::KoodiRooli ).toInt();
    rivi()->setAlvkoodi(  alvkoodi );
    emit rivit_->dataChanged(rivit_->index(rivilla(), ApuriRivit::ALV),rivit_->index(rivilla(), ApuriRivit::EUROA));

    bool naytaMaara = rivi()->naytaBrutto();
    bool naytaVeroton =  rivi()->naytaNetto();

    ui->maaraLabel->setVisible(naytaMaara);
    ui->maaraEdit->setVisible(naytaMaara);

    ui->verotonLabel->setVisible(naytaVeroton);
    ui->verotonEdit->setVisible(naytaVeroton);

    if( !naytaMaara && !rivi()->nettoSyotetty() && !resetoidaanko()) {
        qlonglong maara = rivi()->brutto();
        ui->verotonEdit->setCents(maara);
        rivi()->setNetto(maara);
        emit rivit_->dataChanged(rivit_->index(rivilla(), ApuriRivit::EUROA),rivit_->index(rivilla(), ApuriRivit::EUROA));
    }


    ui->alvProssa->setVisible( !ui->alvCombo->currentData(VerotyyppiModel::NollaLajiRooli).toBool() );
    ui->vahennysCheck->setVisible( rivi()->naytaVahennysvalinta());
    ui->vahennysCheck->setChecked( false );

    if( !resetoidaanko()) {
        veroprossaMuuttui();

        if( !ui->alvCombo->currentData(VerotyyppiModel::NollaLajiRooli).toBool() && alvProssa() < 1e-5) {
            setAlvProssa(yleinenAlv(tosite()->pvm()) / 100.0);
        }
    }


    tositteelle();
}

void TuloMenoApuri::pvmMuuttui(const QDate &pvm)
{    
    if(!resetoidaanko())
        ui->laskuPvm->setDate(pvm);
    haeKohdennukset();
    paivitaVeroFiltterit(pvm, ui->alvCombo->currentData().toInt());
    tositteelle();
}

void TuloMenoApuri::maaraMuuttui()
{
    qlonglong maara = ui->maaraEdit->asCents();
    rivi()->setBrutto( maara );
    ui->verotonEdit->setCents( rivi()->netto() );
    
    emit rivit_->dataChanged( rivit_->index(ApuriRivit::EUROA, rivilla()),
                             rivit_->index(ApuriRivit::EUROA, rivilla()));

    tositteelle();
}

void TuloMenoApuri::verotonMuuttui()
{
    qlonglong veroton = ui->verotonEdit->asCents();

    rivi()->setNetto( veroton );
    ui->maaraEdit->setCents( rivi()->brutto());
    
    emit rivit_->dataChanged( rivit_->index(ApuriRivit::EUROA, rivilla()),
                             rivit_->index(ApuriRivit::EUROA, rivilla()));


    tositteelle();
}

void TuloMenoApuri::veroprossaMuuttui()
{
    double verokanta = alvProssa();
    rivi()->setAlvprosentti( verokanta  );
    ui->maaraEdit->setCents( rivi()->brutto());
    ui->verotonEdit->setCents( rivi()->netto() );
    tositteelle();
    
    emit rivit_->dataChanged( rivit_->index(ApuriRivit::ALV, rivilla()),
                             rivit_->index(ApuriRivit::ALV, rivilla()));
}

void TuloMenoApuri::alvVahennettavaMuuttui()
{
    rivi()->setAlvvahennys( !ui->vahennysCheck->isChecked() );
    tositteelle();
}

void TuloMenoApuri::seliteMuuttui()
{
    rivi()->setSelite(  ui->seliteEdit->text());
    tositteelle();
}

void TuloMenoApuri::maksutapaMuuttui()
{
    int maksutapatili = ui->maksutapaCombo->currentData(MaksutapaModel::TiliRooli).toInt();
    if( onKululasku() && kululaskuVelkaTili() ) {
        // Tallennettu kululasku pitää oman vastatilinsä (esim. vanha 2940):
        // haetaan tositteen omista vienneistä (velkatilin kredit), ei
        // edellisen tositteen valinnasta jääneestä kentästä
        int oma = 0;
        if( tosite()->id() ) {
            // Vastakirjausrivi (tyyppi xx2), ei alv-velkaa; myös pankki-
            // tai muu tili kelpaa, jos tosite on alun perin kirjattu niin
            for( const TositeVienti& v : tosite()->viennit()->viennit()) {
                if( v.tyyppi() % 100 == TositeVienti::VASTAKIRJAUS && v.tili() &&
                    kp()->tilit()->tiliNumerolla(v.tili()).onkoValidi()) {
                    oma = v.tili();
                    break;
                }
            }
        }
        maksutapatili = oma ? oma : kululaskuVelkaTili();
    }

    if( maksutapatili)
        ui->vastatiliLine->valitseTiliNumerolla(maksutapatili);

    ui->vastatiliLabel->setVisible( !maksutapatili  );
    ui->vastatiliLine->setVisible( !maksutapatili );
    ui->tiliInfo->setVisible(maksutapatili);
    ui->saldoInfo->setVisible(maksutapatili);

    vastatiliMuuttui();

    emit tosite()->tarkastaSarja( kp()->tilit()->tiliNumerolla(maksutapatili).onko(TiliLaji::KATEINEN) );
}

void TuloMenoApuri::vastatiliMuuttui()
{
    int vastatilinumero = ui->vastatiliLine->valittuTilinumero();

    // Jotta saldoa ei haettaisi tolkuttoman montaa kertaa,
    // varmistetaan että vastatili on todella muuttunut
    if( vastatilinumero == vastatili_ &&
        vastatiliSaldoPaivitetty_.msecsTo(QDateTime::currentDateTime()) < 1000 ) return;


    Tili vastatili = kp()->tilit()->tiliNumerolla( vastatilinumero );
    const bool uusiEraMaksutapa = ui->maksutapaCombo->currentData(MaksutapaModel::UusiEraRooli).toBool();

    bool eritellankotaso = vastatili.eritellaankoTase();

    // Tase-erä valitaan aina automaattisesti (laskulla uusi erä, tiliotteella
    // maksettava erä), joten valintaa ei näytetä käyttäjälle lainkaan.
    // Valintalogiikka alla toimii piilotettunakin.
    Q_UNUSED(eritellankotaso)
    ui->eraLabel->setVisible(false);
    ui->eraCombo->setVisible(false);
    ui->eraCombo->asetaTili( vastatili.numero() , ui->asiakasToimittaja->id());

    if( vastatili_ != vastatilinumero ) {
        // Vastatili on todellisuudessa muuttunut, vastatilin mukainen tase-erä
        if( valitutErat_.contains(vastatili_)) {
            ui->eraCombo->valitse(valitutErat_.value(vastatili_));
        } else {
            if( uusiEraMaksutapa )
                ui->eraCombo->valitseUusiEra();
            else
                ui->eraCombo->valitseEiEraa();
        }
    }

    vastatili_ = vastatilinumero;
    vastatiliSaldoPaivitetty_ = QDateTime::currentDateTime();


    const QString lisatietovalinta = kp()->asetukset()->asetus(AsetusModel::LaskuLisatiedot);

    bool laskulle =
            (lisatietovalinta == "KAIKKI" ? true :
            (lisatietovalinta == "EI" ? false :
            (vastatili.onko(TiliLaji::OSTOVELKA) || vastatili.onko(TiliLaji::MYYNTISAATAVA))
            && vastatili.eritellaankoTase()
            && ui->maksutapaCombo->currentData(MaksutapaModel::UusiEraRooli).toBool() ));


    if( onKululasku() )
        laskulle = false;       // ei laskunumeroa, eräpäivää eikä viitettä

    ui->viiteLabel->setVisible( laskulle );
    ui->viiteEdit->setVisible( laskulle );

    ui->laskupvmLabel->setVisible( laskulle );
    ui->laskuPvm->setVisible( laskulle );

    ui->laskunnumeroLabel->setVisible(laskulle);
    ui->laskuNumeroEdit->setVisible(laskulle);

    ui->erapaivaLabel->setVisible( laskulle );
    ui->erapaivaEdit->setVisible( laskulle );    

    emit tosite()->tarkastaSarja( vastatili.onko(TiliLaji::KATEINEN));
    paivitaVeroFiltterit(tosite()->pvm(), ui->alvCombo->currentData().toInt());

    tositteelle();

    int vastatilinNumero = vastatili.numero();
    ui->tiliInfo->setText( vastatili.nimiNumero());
    ui->saldoInfo->clear();
    KpKysely* kysely = kpk("/saldot");
    if( kp()->yhteysModel() &&  vastatilinNumero && kysely) {
        kysely->lisaaAttribuutti("tili", vastatilinNumero);
        kysely->lisaaAttribuutti("pvm", kp()->paivamaara());
        connect( kysely, &KpKysely::vastaus, this, &TuloMenoApuri::vastaSaldoSaapuu);
        connect( kysely, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
            qWarning() << "TuloMenoApuri: saldon haku epäonnistui" << koodi << selitys;
        });
        kysely->kysy();
    }
}

void TuloMenoApuri::kohdennusMuuttui()
{
    rivi()->setKohdennus( ui->kohdennusCombo->kohdennus());
    tositteelle();    
}

void TuloMenoApuri::merkkausMuuttui()
{
    rivi()->setMerkkaukset( ui->merkkauksetCC->selectedDatas());
    tositteelle();

}

void TuloMenoApuri::paivitaJaksotusNakyvyys()
{
    // Jaksotus vaikuttaa vain tilinpäätökseen: piilossa, ellei sitä ole
    // otettu käyttöön asetuksista tai riville on jo merkitty jakso
    const bool nayta = kp()->asetukset()->onko("NaytaJaksotus") || ui->alkuEdit->date().isValid();
    ui->jaksotusLabel->setVisible(nayta);
    ui->alkuEdit->setVisible(nayta);
    ui->jaksoViiva->setVisible(nayta);
    ui->loppuEdit->setVisible(nayta);
}

void TuloMenoApuri::jaksoAlkaaMuuttui()
{
    QDate alkupvm = ui->alkuEdit->date();
    rivi()->setJaksoalkaa( alkupvm);
    ui->loppuEdit->setEnabled( alkupvm.isValid() );
    if(alkupvm.isValid())
        ui->loppuEdit->setDateRange(alkupvm, QDate());
    tositteelle();
}

void TuloMenoApuri::jaksoLoppuuMuuttui()
{
    rivi()->setJaksopaattyy( ui->loppuEdit->date());
    tositteelle();
}

void TuloMenoApuri::poistoAikaMuuttuu()
{
    rivi()->setPoistoaika(  ui->poistoSpin->value() * 12);
    tositteelle();
}

void TuloMenoApuri::paivitaVeroFiltterit(const QDate &pvm, int verokoodi)
{
    if( !kp()->onkoAlvVelvollinen(pvm)) {
        ui->alvCombo->setCurrentIndex(0);
        veroFiltteri_->setFilterRegularExpression( QRegularExpression("^0") );
        return;
    }
    bool maksuperuste = kp()->onkoMaksuperusteinenAlv(pvm) &&
            ( ui->vastatiliLine->valittuTili().onko(TiliLaji::OSTOVELKA) || ui->vastatiliLine->valittuTili().onko(TiliLaji::MYYNTISAATAVA) )
                && ui->vastatiliLine->valittuTili().eritellaankoTase() ;
    if( menoa_) {
        veroFiltteri_->setFilterRegularExpression( QRegularExpression(  maksuperuste ?
                                            "^(0|2[4-9]|927| " + QString::number(verokoodi) + ")"
                                            : "^(0|2[1-69]|927|" + QString::number(verokoodi) + ")" ) );
        if( verokoodi == AlvKoodi::OSTOT_NETTO && maksuperuste)
            ui->alvCombo->setCurrentIndex( ui->alvCombo->findData(AlvKoodi::MAKSUPERUSTEINEN_OSTO, VerotyyppiModel::KoodiRooli) );
        else if( verokoodi == AlvKoodi::MAKSUPERUSTEINEN_OSTO && !maksuperuste)
            ui->alvCombo->setCurrentIndex( ui->alvCombo->findData(AlvKoodi::OSTOT_NETTO, VerotyyppiModel::KoodiRooli) );
        else
            ui->alvCombo->setCurrentIndex( ui->alvCombo->findData(verokoodi, VerotyyppiModel::KoodiRooli) );
    } else {
        veroFiltteri_->setFilterRegularExpression( QRegularExpression( maksuperuste ?
                                           "^(0|1[4-9]|" + QString::number(verokoodi) + ")"
                                           : "^(0|1[1-79]|" + QString::number(verokoodi) + ")" ) );
        if(verokoodi == AlvKoodi::MYYNNIT_NETTO && maksuperuste)
            ui->alvCombo->setCurrentIndex( ui->alvCombo->findData(AlvKoodi::MAKSUPERUSTEINEN_MYYNTI, VerotyyppiModel::KoodiRooli) );
        else if(verokoodi == AlvKoodi::MAKSUPERUSTEINEN_MYYNTI && !maksuperuste)
            ui->alvCombo->setCurrentIndex( ui->alvCombo->findData(AlvKoodi::MYYNNIT_NETTO, VerotyyppiModel::KoodiRooli) );
        else
            ui->alvCombo->setCurrentIndex( ui->alvCombo->findData(verokoodi, VerotyyppiModel::KoodiRooli) );
    }

    // Päivämäärä muuttaa voimassa olevat kannat: valintaan vain päivän kannat,
    // ja tyhjällä rivillä vanha kanta vaihtuu päivän vastaavaan
    asetaAlvKannat(ui->alvProssa, pvm);
    if( !ui->maaraEdit->euro() ) {
        const double nykyinen = alvProssa();
        const double vakioitu = vakioAlv(nykyinen, pvm);
        if( qAbs(vakioitu - nykyinen) > 1e-5)
            setAlvProssa(vakioitu);
    }

}

void TuloMenoApuri::haeRivi(const QModelIndex &index)
{
    // Removing the current row can emit currentRowChanged with an invalid index
    if( !index.isValid() || index.row() >= rivit_->rowCount())
        return;
    bool resetoinnissa = resetoidaanko();
    if(!resetoinnissa) resetointiKaynnissa_ = true;

    int rivilla = index.row();
    
    ApuriRivi* rivi = rivit_->rivi(rivilla);
    int tilinumero = rivi->tilinumero();

    if( !tilinumero) {
        if( tosite()->tyyppi() == TositeTyyppi::TULO )
            tilinumero = kp()->tilit()->tiliTyypilla(TiliLaji::LVTULO).numero();
        else
            tilinumero = kp()->tilit()->tiliTyypilla(TiliLaji::MENO).numero();
        ui->tiliEdit->valitseTiliNumerolla( tilinumero );
        tiliMuuttui();
    } else {
        ui->tiliEdit->valitseTiliNumerolla(tilinumero);
    }

    paivitaVeroFiltterit( tosite()->pvm(), rivi->alvkoodi() );
    ui->alvCombo->setCurrentIndex( ui->alvCombo->findData( rivi->alvkoodi(), VerotyyppiModel::KoodiRooli ) );
    setAlvProssa( rivi->alvprosentti());    

    verolajiMuuttui();
    ui->maaraEdit->setCents( rivi->brutto() );
    ui->verotonEdit->setCents( rivi->netto());

    ui->vahennysCheck->setChecked( !rivi->alvvahennys() );
    ui->poistoSpin->setValue( rivi->poistoaika() / 12 );

    ui->alkuEdit->setDate( rivi->jaksoalkaa() );
    ui->loppuEdit->setEnabled( rivi->jaksoalkaa().isValid());
    ui->loppuEdit->setDate( rivi->jaksopaattyy());
    paivitaJaksotusNakyvyys();


    ui->seliteEdit->setText( rivi->selite() );
    paivitaTuotteet(rivi);

    // Received e-invoice: the row description comes from the invoice and is
    // not edited; a click shows the products (eventFilter). A row the user
    // added (no description yet) can be described freely.
    // Laskun rivit tunnistetaan tuotteista (items). Vain vanhoilla laskuilla,
    // joilla ei ole tuotteita lainkaan, lukitaan pelkkä tositteen selite.
    bool laskullaTuotteita = false;
    for( int i = 0; i < rivit_->rowCount() && !laskullaTuotteita; i++)
        laskullaTuotteita = !rivit_->rivi(i)->items().isEmpty();
    const bool lukittu = tosite()->tyyppi() == TositeTyyppi::SAAPUNUTVERKKOLASKU &&
            ( !rivi->items().isEmpty() ||
              ( !laskullaTuotteita && rivi->tositteelta() && !rivi->selite().isEmpty() ) );
    ui->seliteEdit->setReadOnly(lukittu);
    ui->seliteEdit->setCursor( lukittu ? Qt::PointingHandCursor : Qt::IBeamCursor );
    ui->seliteEdit->setToolTip( lukittu ? tr("Näytä tuotteet") : QString());
    if( lukittu )
        ui->seliteEdit->setCursorPosition(0);

    haeKohdennukset();
    if(!resetoinnissa) resetointiKaynnissa_ = false;
}

void TuloMenoApuri::paivitaTuotteet(ApuriRivi *rivi)
{
    const QVariantList items = rivi ? rivi->items() : QVariantList();
    QStringList nimet;
    if( !items.isEmpty())
        TositeViennit::tuotteet(QVariantMap{{QStringLiteral("items"), items}}, &nimet, nullptr);
    const bool on = !nimet.isEmpty();
    tuotteetLabel_->setVisible(on);
    tuotteetNappi_->setVisible(on);
    if( on ) {
        const QString teksti = nimet.join(QStringLiteral(", "));
        tuotteetNappi_->setText(tuotteetNappi_->fontMetrics().elidedText(teksti, Qt::ElideRight, 360));
    }
}

void TuloMenoApuri::haeKohdennukset()
{
    int nykyinenKohdennus = rivit_->rowCount() ? rivi()->kohdennus(  ) : 0 ;
    QVariantList merkatut =  rivit_->rowCount() ?  rivi()->merkkaukset( ) : QVariantList();
    QDate pvm = tosite()->data(Tosite::PVM).toDate();

    ui->kohdennusCombo->valitseKohdennus(nykyinenKohdennus);
    ui->kohdennusCombo->suodataPaivalla(pvm);

    ui->kohdennusLabel->setVisible( ui->kohdennusCombo->count() > 1);
    ui->kohdennusCombo->setVisible( ui->kohdennusCombo->count() > 1);

    ui->merkkauksetCC->haeMerkkaukset(pvm);

    ui->merkkauksetLabel->setVisible( ui->merkkauksetCC->count());
    ui->merkkauksetCC->setVisible( ui->merkkauksetCC->count());

    ui->merkkauksetCC->setSelectedItems( merkatut );
}


void TuloMenoApuri::alusta(bool meno)
{
    menoa_ = meno;

    if(meno) {
        ui->tiliLabel->setText( tr("Meno&tili") );        
        ui->tiliEdit->suodataTyypilla("(AP|D).*");
        ui->toimittajaLabel->setText( tr("Toimittaja"));
        ui->asiakasToimittaja->asetaVihje(QString());

        // Kululaskussa "laskuttaja" on henkilö, jolle kulut korvataan
        // (yleensä työntekijä): selkeämpi nimi ja vihje henkilön nimestä
        if( tosite()->tyyppi() == TositeTyyppi::KULULASKU ) {
            ui->toimittajaLabel->setText( tr("Laskuttaja"));
            ui->asiakasToimittaja->asetaVihje(tr("Kulujen korvauksen saajan nimi"));
        }
        const bool kulu = onKululasku();
        ui->seliteLabel->setText( kulu ? tr("Kauppa tai käyttötarkoitus") : tr("R&iviselite"));
        ui->asiakasToimittaja->setVisible(!kulu);
        tyontekijaCombo_->setVisible(kulu);
        if( kulu )
            haeTyontekijat();
    } else {
        ui->tiliLabel->setText( tr("Tulo&tili"));
        ui->tiliEdit->suodataTyypilla("(AP|C).*");

        ui->toimittajaLabel->setText( tr("Asiakas"));
        ui->asiakasToimittaja->asetaVihje(QString());
        ui->asiakasToimittaja->setVisible(true);
        tyontekijaCombo_->setVisible(false);
    }

    // Alustetaan maksutapacombo
    maksutapaModel_->lataa( meno ? MaksutapaModel::MENO : MaksutapaModel::TULO );

    int viimeIndeksi = ui->maksutapaCombo->findText( viimeMaksutapa_);
    if( viimeIndeksi > -1)
        ui->maksutapaCombo->setCurrentIndex( viimeIndeksi );
    else if( ui->maksutapaCombo->count())
        ui->maksutapaCombo->setCurrentIndex(0);


    ui->vastatiliLine->suodataTyypilla("[AB]");
    maksutapaMuuttui();

    // Kululasku: ei maksutapaa -- velka työntekijälle kirjataan aina
    // tilille 2940, ja maksu hoidetaan palkanlaskennan kautta
    const bool kululasku = onKululasku() && kululaskuVelkaTili();
    ui->maksutapaLabel->setVisible(!kululasku);
    ui->maksutapaCombo->setVisible(!kululasku);

    bool alv = kp()->asetukset()->onko( AsetusModel::AlvVelvollinen );
    ui->alvLabel->setVisible(alv);
    ui->alvCombo->setVisible(alv);

    ui->erapaivaEdit->setDateRange(QDate(), QDate());

    paivitaVeroFiltterit(tosite()->pvm(), ui->alvCombo->currentData().toInt());

}

int TuloMenoApuri::rivilla() const
{

    if( ui->tilellaView->currentIndex().row() < 0 )
        return 0;
    return ui->tilellaView->currentIndex().row();

}

ApuriRivi *TuloMenoApuri::rivi()
{    
    return rivit_->rivi(rivilla());
}

void TuloMenoApuri::setAlvProssa(double prosentti)
{
    ui->alvProssa->setCurrentText(QString("%L1 %").arg(prosentti,0,'f',2));
}

double TuloMenoApuri::alvProssa() const
{
    if(ui->alvCombo->currentData(VerotyyppiModel::NollaLajiRooli).toBool() )
        return 0.0;

    QString txt = ui->alvProssa->currentText();
    txt.replace(",",".");
    QRegularExpression valiRe("[^\\d\\.]");
    int vali = txt.indexOf(valiRe);
    if( vali > 0)
        txt = txt.left(vali);    
    return txt.toDouble();
}

void TuloMenoApuri::vastaSaldoSaapuu(QVariant *data)
{
    QVariantMap map = data->toMap();
    double saldo = map.value(QString::number(ui->vastatiliLine->valittuTilinumero())).toDouble();
    ui->saldoInfo->setText(QString("%L1 €").arg(saldo,0,'f',2));
}

bool TuloMenoApuri::eventFilter(QObject *target, QEvent *event)
{
    if( target == ui->seliteEdit ) {
        bool avaa = event->type() == QEvent::MouseButtonRelease &&
                static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton;
        if( event->type() == QEvent::KeyPress ) {
            const int nappain = static_cast<QKeyEvent*>(event)->key();
            avaa = nappain == Qt::Key_Enter || nappain == Qt::Key_Return;
        }
        if( avaa && ui->seliteEdit->isReadOnly() && rivit_->rowCount() ) {
            QVariantList items = rivi()->items();
            if( items.isEmpty() )
                items << QVariantMap{{"orig", rivi()->selite()}, {"tr", QVariantMap()}};
            QTimer::singleShot(0, this, [this, items] { ViennitView::naytaTuotteet(this, items); });
        }
        return ApuriWidget::eventFilter(target, event);
    }
    if( event->type() == QEvent::KeyPress) {
        QKeyEvent *keyEvent = static_cast<QKeyEvent*>(event);
        if(keyEvent->key() == Qt::Key_Enter || keyEvent->key() == Qt::Key_Return) {
            ui->tiliEdit->setFocus();
        }
    }
    return ApuriWidget::eventFilter(target, event);
}

void TuloMenoApuri::kumppaniValittu(QVariantMap data)
{
    QVariant d(data);
    kumppaniTiedot(&d);
    ui->eraCombo->asetaTili(ui->vastatiliLine->valittuTilinumero(), data.value("id").toInt());
}

void TuloMenoApuri::kumppaniTiedot(QVariant *data)
{
    QVariantMap map = data->toMap();

    if(! ui->maaraEdit->asCents() || tuonnissa_) {
        if(menoa_  ) {
            if( map.contains("menotili"))
                ui->tiliEdit->valitseTiliNumerolla( map.value("menotili").toInt() );
        } else {
            if( map.contains("tulotili"))
                ui->tiliEdit->valitseTiliNumerolla( map.value("tulotili").toInt());
        }
    }

    if( tosite()->tyyppi() == TositeTyyppi::KULULASKU && tosite()->otsikko().isEmpty() )
        tosite()->asetaOtsikko( tr("Kululasku %1").arg(map.value("nimi").toString()) );

    if( !resetoidaanko() )
        teeTositteelle();
}

void TuloMenoApuri::eraValittu( EraMap era)
{
    if( !ui->asiakasToimittaja->id())
        ui->asiakasToimittaja->valitse(era.kumppani());
    valitutErat_.insert( vastatili_, era);
}



// ---------------------------------------------------------------------------
// Kululasku ja palkanlaskenta

bool TuloMenoApuri::onKululasku()
{
    return tosite() && tosite()->tyyppi() == TositeTyyppi::KULULASKU;
}

int TuloMenoApuri::kululaskuVelkaTili()
{
    // palkkatilit.KV (oma kululaskuvelkatili, esim. 2946); ilman asetusta
    // 2940 Velat työntekijöille kuten pilvessä; ilman sitäkin vanha käytös
    const int kv = QJsonDocument::fromJson(kp()->asetukset()->asetus(AsetusModel::Palkkatilit).toUtf8())
            .toVariant().toMap().value(QStringLiteral("KV")).toInt();
    if( kv && kp()->tilit()->tiliNumerolla(kv).onkoValidi())
        return kv;
    return kp()->tilit()->tiliNumerolla(2940).onkoValidi() ? 2940 : 0;
}

namespace {
QString palkkaUrl(const QString& polku, const QUrlQuery& lisa = QUrlQuery())
{
    PilviModel* pilvi = kp()->pilvi();
    if( !pilvi || pilvi->pilvi().id() <= 0 || !qobject_cast<PilviModel*>(kp()->yhteysModel()))
        return QString();
    QUrl url(pilvi->service(QStringLiteral("payroll")));
    if( !url.isValid() || url.isEmpty())
        return QString();
    url.setPath(polku);
    QUrlQuery query(lisa);
    query.addQueryItem(QStringLiteral("cloud_id"), QString::number(pilvi->pilvi().id()));
    url.setQuery(query);
    return url.toString();
}
}

void TuloMenoApuri::haeTyontekijat()
{
    const QString url = palkkaUrl(QStringLiteral("/api/palkat/expense-claims/employees"));
    if( url.isEmpty())
        return;     // paikallinen kirjanpito: nimi kirjoitetaan käsin
    auto* kysely = new PilviKysely(kp()->pilvi(), KpKysely::GET, url);
    kysely->naytaPalvelinvirheet(false);
    connect( kysely, &KpKysely::vastaus, this, [this](QVariant* vastaus) {
        const QString nykyinen = tyontekijaCombo_->currentText();
        const QSignalBlocker esto(tyontekijaCombo_);
        tyontekijaCombo_->clear();
        const QVariantList lista = vastaus->toList();
        for(const auto& item : lista) {
            const QVariantMap map = item.toMap();
            tyontekijaCombo_->addItem(map.value("name").toString(), map.value("id").toString());
        }
        int i = kululaskuTyontekijaId_.isEmpty() ? -1 : tyontekijaCombo_->findData(kululaskuTyontekijaId_);
        if( i < 0 && !nykyinen.isEmpty()) i = tyontekijaCombo_->findText(nykyinen);
        if( i >= 0 )
            tyontekijaCombo_->setCurrentIndex(i);
        else {
            tyontekijaCombo_->setCurrentIndex(-1);
            tyontekijaCombo_->setEditText(nykyinen);
        }
    });
    kysely->kysy();
}

void TuloMenoApuri::haeKuittireitit()
{
    // GET /api/palkat/autobook/receipt-routes: kiinteät reitit (X-RA.., pilven
    // lista on ratkaiseva, esim. X-RY, X-RV) ja omat reitit (X-RM..), kullakin
    // tili ja alv-%
    const QString url = palkkaUrl(QStringLiteral("/api/palkat/autobook/receipt-routes"));
    if( url.isEmpty() || tosite()->tyyppi() == TositeTyyppi::TULO )
        return;
    auto* kysely = new PilviKysely(kp()->pilvi(), KpKysely::GET, url);
    kysely->naytaPalvelinvirheet(false);
    connect( kysely, &KpKysely::vastaus, this, [this](QVariant* vastaus) {
        const QVariantMap reitit = vastaus ? vastaus->toMap().value(QStringLiteral("routes")).toMap() : QVariantMap();
        // Reitin oma nimi käyttöliittymän kielellä (routeNames {suffix: {kieli: nimi}}), varalla fi
        const QVariantMap nimet = vastaus ? vastaus->toMap().value(QStringLiteral("routeNames")).toMap() : QVariantMap();
        const QString kieli = Kielet::instanssi()->uiKieli();
        const QSignalBlocker esto(reittiCombo_);
        reittiCombo_->clear();
        reittiCombo_->addItem(tr("Valitse kuittireitti…"), QVariant());
        QStringList avaimet = reitit.keys();
        // Fixed a..l first, then custom rm..rz
        std::sort(avaimet.begin(), avaimet.end(), [](const QString& a, const QString& b) {
            if( a.length() != b.length()) return a.length() < b.length();
            return a < b;
        });
        for( const QString& avain : std::as_const(avaimet)) {
            const QVariantMap r = reitit.value(avain).toMap();
            const int tili = r.value(QStringLiteral("debit_account_code"), r.value(QStringLiteral("account_code"))).toInt();
            if( !tili ) continue;
            const QString koodi = QStringLiteral("X-") + (avain.length() == 1 ? QStringLiteral("R") + avain : avain).toUpper();
            const double prosentti = r.value(QStringLiteral("tax_rate")).toString().replace(',', '.').toDouble();
            const QVariantMap kielet = nimet.value(avain, nimet.value(avain.toLower())).toMap();
            QString nimi = kielet.value(kieli).toString();
            if( nimi.isEmpty() ) nimi = kielet.value(QStringLiteral("fi")).toString();
            if( nimi.isEmpty() ) nimi = r.value(QStringLiteral("item_name")).toString();
            // X-R<kirjain> + reitin nimi, sitten tilinumero ja alv-% (ei tilin nimeä:
            // samalle tilille menevät reitit näyttivät muuten samalta)
            reittiCombo_->addItem(QStringLiteral("%1   %2   · %3 · %4 %")
                                  .arg(koodi, nimi, QString::number(tili), QLocale().toString(prosentti)),
                                  QVariantMap{{"tili", tili}, {"alv", prosentti}});
        }
        const bool on = reittiCombo_->count() > 1;
        reittiCombo_->setVisible(on);
        if( QObject* otsikko = reittiCombo_->property("otsikko").value<QObject*>())
            static_cast<QWidget*>(otsikko)->setVisible(on);
    });
    kysely->kysy();
}

void TuloMenoApuri::kuittireittiValittu(int indeksi)
{
    const QVariantMap r = reittiCombo_->itemData(indeksi).toMap();
    if( r.isEmpty() )
        return;
    const int tili = r.value("tili").toInt();
    if( !kp()->tilit()->tiliNumerolla(tili).onkoValidi()) {
        emit kp()->onni(tr("Kuittireitin tiliä %1 ei ole tilikartassa").arg(tili), Kirjanpito::Stop);
        return;
    }
    ui->tiliEdit->valitseTiliNumerolla(tili);      // sets the account's default VAT
    if( kp()->onkoAlvVelvollinen(tosite()->pvm()) ) {
        const double alv = r.value("alv").toDouble();
        if( alv < 0.001 ) {
            // 0 % route = VAT not deductible: booked gross without VAT
            const int idx = ui->alvCombo->findData( AlvKoodi::EIALV, VerotyyppiModel::KoodiRooli);
            if( idx >= 0 ) ui->alvCombo->setCurrentIndex(idx);
        } else {
            const bool maksuperuste = kp()->onkoMaksuperusteinenAlv(tosite()->pvm()) &&
                    ui->vastatiliLine->valittuTili().onko(TiliLaji::OSTOVELKA);
            const int koodi = maksuperuste ? AlvKoodi::MAKSUPERUSTEINEN_OSTO : AlvKoodi::OSTOT_NETTO;
            const int idx = ui->alvCombo->findData( koodi, VerotyyppiModel::KoodiRooli);
            if( idx >= 0 ) {
                ui->alvCombo->setCurrentIndex(idx);
                setAlvProssa(alv);
            }
        }
    }
    tositteelle();
}

void TuloMenoApuri::haeKululaskunTyontekija(int tositeId)
{
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("tositeId"), QString::number(tositeId));
    const QString url = palkkaUrl(QStringLiteral("/api/palkat/expense-claims"), q);
    if( url.isEmpty() || tositeId <= 0)
        return;
    auto* kysely = new PilviKysely(kp()->pilvi(), KpKysely::GET, url);
    kysely->naytaPalvelinvirheet(false);
    connect( kysely, &KpKysely::vastaus, this, [this](QVariant* vastaus) {
        const QVariantList lista = vastaus->toList();
        if( lista.isEmpty()) return;
        const QVariantMap claim = lista.first().toMap();
        kululaskuTyontekijaId_ = claim.value("employeeId").toString();
        // Maksun tila palkanlaskennasta: avoin / maksettu
        const bool maksettu = claim.value("status").toString() == QLatin1String("paid");
        kululaskuTila_->setText( maksettu ? tr("Maksettu") : tr("Maksamatta"));
        kululaskuTila_->setStyleSheet( maksettu ? QStringLiteral("color: #2e7d32; font-weight: bold;")
                                                : QStringLiteral("color: #c62828; font-weight: bold;"));
        kululaskuTila_->setVisible(true);
        const int i = tyontekijaCombo_->findData(kululaskuTyontekijaId_);
        if( i >= 0 ) {
            const QSignalBlocker esto(tyontekijaCombo_);
            tyontekijaCombo_->setCurrentIndex(i);
        }
    });
    kysely->kysy();
}

void TuloMenoApuri::tyontekijaValittu()
{
    // Työntekijä vain, jos teksti vastaa listan nimeä; muuten palkaton henkilö
    const QString nimi = tyontekijaCombo_->currentText().trimmed();
    const int i = nimi.isEmpty() ? -1 : tyontekijaCombo_->findText(nimi);
    kululaskuTyontekijaId_ = i >= 0 ? tyontekijaCombo_->itemData(i).toString() : QString();
    if( !resetoidaanko() )
        tositteelle();
}

void TuloMenoApuri::rekisteroiKululasku(int tositeId, const QString &tyontekijaId)
{
    // Palkanlaskennan rekisteröinti pidetään tositteen mukaisena: avoin
    // rekisteröinti poistetaan ja tehdään uudelleen, jotta summa ja
    // työntekijä vastaavat tallennettua tositetta (muuten maksuaineisto
    // palauttaa EXPENSE_CLAIM_VOUCHER_CHANGED). Maksussa olevaan tai
    // maksettuun ei kosketa.
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("tositeId"), QString::number(tositeId));
    const QString hakuUrl = palkkaUrl(QStringLiteral("/api/palkat/expense-claims"), q);
    if( hakuUrl.isEmpty() || tositeId <= 0)
        return;

    auto rekisteroi = [tositeId, tyontekijaId]() {
        if( tyontekijaId.isEmpty()) return;     // palkaton henkilö: maksetaan pankista
        auto* kysely = new PilviKysely(kp()->pilvi(), KpKysely::POST,
                                       palkkaUrl(QStringLiteral("/api/palkat/expense-claims")));
        kysely->naytaPalvelinvirheet(false);
        QObject::connect( kysely, &KpKysely::virhe, kp(), [](int, const QString& selitys, QVariant vastaus) {
            // Jo kokonaan maksettu (jäljellä <= 0): ei rekisteröidä, ei virhettä
            if( selitys.contains(QLatin1String("EXPENSE_CLAIM_ALREADY_SETTLED"))
                || vastaus.toString().contains(QLatin1String("EXPENSE_CLAIM_ALREADY_SETTLED"))
                || vastaus.toMap().value("code").toString() == QLatin1String("EXPENSE_CLAIM_ALREADY_SETTLED"))
                return;
            // Vain Kululasku-tosite (120) voi rekisteröidä kululaskun
            if( selitys.contains(QLatin1String("EXPENSE_CLAIM_NOT_EXPENSE_VOUCHER"))
                || vastaus.toString().contains(QLatin1String("EXPENSE_CLAIM_NOT_EXPENSE_VOUCHER"))
                || vastaus.toMap().value("errorCode").toString() == QLatin1String("EXPENSE_CLAIM_NOT_EXPENSE_VOUCHER")
                || vastaus.toMap().value("code").toString() == QLatin1String("EXPENSE_CLAIM_NOT_EXPENSE_VOUCHER")) {
                emit kp()->onni(TuloMenoApuri::tr("Kululasku kirjataan Kululasku-tositteella. Vaihda tositetyypiksi Kululasku."), Kirjanpito::Stop);
                return;
            }
            emit kp()->onni(TuloMenoApuri::tr("Kululaskua ei voitu liittää työntekijälle palkanlaskentaan.")
                            + "<br>" + selitys, Kirjanpito::Stop);
        });
        QVariantMap data;
        data.insert("employeeId", tyontekijaId);
        data.insert("tositeId", tositeId);
        kysely->kysy(data);
    };

    auto* haku = new PilviKysely(kp()->pilvi(), KpKysely::GET, hakuUrl);
    haku->naytaPalvelinvirheet(false);
    QObject::connect( haku, &KpKysely::vastaus, kp(), [rekisteroi](QVariant* vastaus) {
        const QVariantList lista = vastaus->toList();
        if( lista.isEmpty()) { rekisteroi(); return; }
        const QVariantMap claim = lista.first().toMap();
        const QString status = claim.value("status").toString();
        if( status == QLatin1String("paid")) {
            // Maksettua ei rekisteröidä uudelleen (palkanlaskenta huomaa
            // summan muutoksen: EXPENSE_CLAIM_VOUCHER_CHANGED)
            emit kp()->onni(TuloMenoApuri::tr("Kululasku on jo maksettu palkanlaskennassa. Jos muutit summaa, korjaa maksu palkanlaskennan Kulukorvaukset-sivulla."), Kirjanpito::Stop);
            return;
        }
        if( status != QLatin1String("open"))
            return;
        auto* poisto = new PilviKysely(kp()->pilvi(), KpKysely::DELETE,
                                       palkkaUrl(QStringLiteral("/api/palkat/expense-claims/%1").arg(claim.value("id").toString())));
        poisto->naytaPalvelinvirheet(false);
        QObject::connect( poisto, &KpKysely::vastaus, kp(), [rekisteroi](QVariant*) { rekisteroi(); });
        poisto->kysy();
    });
    haku->kysy();
}


QString TuloMenoApuri::kululaskuSelite(const QString &selite)
{
    static const QRegularExpression items(QStringLiteral("\\s*\\|\\s*items:.*$"));
    QString teksti = selite;
    teksti.remove(items);
    teksti = teksti.trimmed();
    if( teksti.isEmpty())
        return teksti;
    return teksti + QStringLiteral(" | items:") + teksti;
}

void TuloMenoApuri::tunnistaKululaskunTilit()
{
    if( !onKululasku() || !qobject_cast<PilviModel*>(kp()->yhteysModel()))
        return;

    // Kaikki tunnistettavat rivit kerralla (yhtenäinen tulos, vähemmän pyyntöjä)
    QVariantList lines;
    QList<int> rivinumerot;
    for(int i = 0; i < rivit_->rowCount(); i++) {
        ApuriRivi* r = rivit_->rivi(i);
        static const QRegularExpression items(QStringLiteral("\\s*\\|\\s*items:.*$"));
        QString kuvaus = r->selite();
        kuvaus.remove(items);
        kuvaus = kuvaus.trimmed();
        if( r->tiliKasin() || kuvaus.isEmpty())
            continue;
        QVariantMap line;
        line.insert("description", kuvaus);
        line.insert("amount", r->brutto().toDouble());
        line.insert("vat_rate", r->alvprosentti());
        lines.append(line);
        rivinumerot.append(i);
    }
    if( lines.isEmpty())
        return;

    QVariantMap pyynto;
    pyynto.insert("type", "cost");
    pyynto.insert("partner_name", QString());
    pyynto.insert("lines", lines);

    const int kierros = ++tunnistusKierros_;
    auto* kysely = kpk(QStringLiteral("/ai/classify-accounts"), KpKysely::POST);
    if( !kysely)
        return;
    if( auto* pk = qobject_cast<PilviKysely*>(kysely))
        pk->naytaPalvelinvirheet(false);
    // Virhe (402 tilaus ei voimassa, verkko...): käyttäjä valitsee tilin itse
    connect( kysely, &KpKysely::vastaus, this, [this, kierros, rivinumerot, lines](QVariant* vastaus) {
        if( kierros != tunnistusKierros_ || !onKululasku())
            return;     // uudempi tunnistus käynnissä
        const QVariantList tulos = vastaus->toMap().value("lines").toList();
        for(int j = 0; j < tulos.count() && j < rivinumerot.count(); j++) {
            const int i = rivinumerot.at(j);
            if( i >= rivit_->rowCount()) continue;
            ApuriRivi* r = rivit_->rivi(i);
            if( r->tiliKasin()) continue;
            const int tili = tulos.at(j).toMap().value("account_code").toInt();
            if( !tili || !kp()->tilit()->tiliNumerolla(tili).onkoValidi()) continue;
            r->setTili(tili);
            if( i == rivilla()) {
                tunnistusAsettaa_ = true;
                ui->tiliEdit->valitseTiliNumerolla(tili);
                tunnistusAsettaa_ = false;
            }
        }
        rivit_->layoutChanged();
        tositteelle();
    });
    kysely->kysy(pyynto);
}
