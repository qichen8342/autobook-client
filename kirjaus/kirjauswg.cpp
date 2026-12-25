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

#include <QDebug>
#include <QSignalBlocker>
#include <QCoreApplication>
#include "tools/ohjeikkuna.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QSqlQueryModel>
#include <QMessageBox>
#include <QSet>
#include <QIntValidator>
#include <QFileDialog>
#include <QDesktopServices>
#include <QUrl>
#include <QMenu>
#include <QAction>
#include <QPrintDialog>
#include <QPrinter>
#include <QPainter>
#include <QJsonDocument>

#include <QShortcut>
#include <QSettings>

#include <QSortFilterProxyModel>
#include <QCompleter>

#include <QClipboard>
#include <QMimeData>

#include "kirjauswg.h"
#include "liite/liitecache.h"
#include "liite/liitteetmodel.h"

#include "tilidelegaatti.h"
#include "eurodelegaatti.h"
#include "pvmdelegaatti.h"
#include "kohdennusdelegaatti.h"

#include "siirrydlg.h"

#include "db/kirjanpito.h"
#include "naytin/naytinikkuna.h"
#include "pilvi/pilvikysely.h"
#include "kieli/kielet.h"
#include "naytin/naytinview.h"
#include <QPointer>
#include "ui_kopioitosite.h"

#include "db/tositetyyppimodel.h"

#include "apuri/tulomenoapuri.h"
#include "viennitview.h"
#include "apuri/siirtoapuri.h"
#include "apuri/tiliote/tilioteapuri.h"
#include "apuri/palkkaapuri.h"
#include "model/tosite.h"
#include "model/tositeviennit.h"
#include "model/tositeloki.h"

#include "arkistoija/arkistoija.h"

#include "db/yhteysmodel.h"
#include "../kierto/kiertowidget.h"
#include "../kierto/kiertomodel.h"
#include "kommentitwidget.h"

#include "muumuokkausdlg.h"
#include "pilvi/pilvimodel.h"
#include "alv/alvilmoitustenmodel.h"
#include "kirjaussivu.h"
#include "maksatus/maksatuswidget.h"
#include <utility>

#include "tools/busyguard.h"

KirjausWg::KirjausWg(KirjausSivu *parent, QList<int> selauslista)
    : QWidget(parent),
      tosite_( new Tosite(this)),
      apuri_(nullptr),              
      selausLista_(selauslista),
      kirjausSivu_{parent}
{
    ui = new Ui::KirjausWg();
    ui->setupUi(this);
    ui->matchCodeEdit->addAction(QIcon(QStringLiteral(":/pic/lucide/search.svg")), QLineEdit::LeadingPosition);
    ui->matchCodeEdit->setPlaceholderText(tr("Etsi..."));

    viennitTab_ = ui->tabWidget->widget(VIENNIT);
    memoTab_ = ui->tabWidget->widget(MUISTIINPANOT);
    liitteetTab_ = ui->tabWidget->widget(LIITTEET);
    varastoTab_ = ui->tabWidget->widget(VARASTO);
    lokiTab_ = ui->tabWidget->widget(LOKI);
    kiertoTab_ = new KiertoWidget(tosite(), this);
    kommentitTab_ = new KommentitWidget(tosite(), this);
    maksatusTab_ = new MaksatusWidget(tosite(), this);

    connect( ui->lisaaRiviNappi, SIGNAL(clicked(bool)), this, SLOT(lisaaRivi()));
    connect(ui->kopioiRiviNappi, &QPushButton::clicked, this, &KirjausWg::kopioiRivi);
    connect(ui->liitaRiviNappi, &QPushButton::clicked, this, &KirjausWg::liitaRivi);
    connect( ui->poistariviNappi, SIGNAL(clicked(bool)), this, SLOT(poistaRivi()));
    connect( ui->tallennaButton, &QPushButton::clicked, this, [this] { this->tallenna(Tosite::LUONNOS); } );
    connect( ui->valmisNappi, &QPushButton::clicked, this, &KirjausWg::valmis);

    connect( ui->hylkaaNappi, SIGNAL(clicked(bool)), this, SLOT(hylkaa()));

    tyyppiProxy_ = new QSortFilterProxyModel(this);
    tyyppiProxy_->setSourceModel( kp()->tositeTyypit() );
    tyyppiProxy_->setFilterRole( TositeTyyppiModel::LisattavissaRooli);
//    tyyppiProxy_->setFilterFixedString("K");
    // LisattavissaRooli 返回的是 bool，使用 "true" 匹配
    tyyppiProxy_->setFilterFixedString(QStringLiteral("true"));
    tyyppiProxy_->setFilterCaseSensitivity(Qt::CaseInsensitive);
	
    ui->tositetyyppiCombo->setModel( tyyppiProxy_ );
    // Ohje valitun tositetyypin mukaan; muille tyypeille yleissivu
    OhjeIkkuna::lisaaOhjeNappi( ui->tositetyyppiCombo, [this] {
        switch( ui->tositetyyppiCombo->currentData(TositeTyyppiModel::KoodiRooli).toInt() ) {
        case TositeTyyppi::MENO:                return QStringLiteral("kirjaus/tositetyypit/meno");
        case TositeTyyppi::TULO:                return QStringLiteral("kirjaus/tositetyypit/tulo");
        case TositeTyyppi::KULULASKU:           return QStringLiteral("kirjaus/tositetyypit/kululasku");
        case TositeTyyppi::SAAPUNUTVERKKOLASKU: return QStringLiteral("kirjaus/tositetyypit/verkkolasku");
        case TositeTyyppi::SIIRTO:              return QStringLiteral("kirjaus/siirto");
        case TositeTyyppi::TILIOTE:             return QStringLiteral("kirjaus/tositetyypit/tiliote");
        case TositeTyyppi::TUONTI:
        case TositeTyyppi::PANKKITUONTI:        return QStringLiteral("kirjaus/tositetyypit/tuonti");
        default:                                return QStringLiteral("kirjaus/tositetyypit");
        }
    });

    connect( ui->tositetyyppiCombo, &QComboBox::currentTextChanged, this, &KirjausWg::vaihdaTositeTyyppi);

    connect( ui->lisaaliiteNappi, &QPushButton::clicked, this, &KirjausWg::lisaaUusiLiite);

    connect( ui->avaaNappi, &QPushButton::clicked, this, &KirjausWg::avaaLiite);
    connect( ui->tallennaLiiteNappi, &QPushButton::clicked, this, &KirjausWg::tallennaLiite);
    connect( ui->tulostaLiiteNappi, &QPushButton::clicked, this, &KirjausWg::tulostaLiite);
    connect( ui->poistaLiiteNappi, SIGNAL(clicked(bool)), this, SLOT(poistaLiite()));

    connect( ui->edellinenButton, &QPushButton::clicked, this, &KirjausWg::siirryEdelliseen);
    connect( ui->seuraavaButton, &QPushButton::clicked, this, &KirjausWg::siirrySeuraavaan);

    // Lisätoimintojen valikko
    QMenu *valikko = new QMenu(this);

    valikko->addAction(QIcon(":/pic/lucide/printer.svg"), tr("Tulosta tosite\tCtrl+P"), QKeySequence("Ctrl+P"), this, &KirjausWg::tulostaTosite );
    uudeksiAktio_ = valikko->addAction(QIcon(":/pic/lucide/copy.svg"), tr("Kopioi uuden pohjaksi\tCtrl+T"), QKeySequence("Ctrl+T"), this, &KirjausWg::pohjaksi );
    mallipohjaksiAktio_ = valikko->addAction(QIcon(":/pic/lucide/file-plus.svg"), tr("Tallenna mallipohjaksi"), [this] {this->tosite()->tallenna(Tosite::MALLIPOHJA);});
    poistaAktio_ = valikko->addAction(QIcon(":/pic/lucide/trash-2.svg"),tr("Poista tosite"),this, SLOT(poistaTosite()));
    // Deleted / not processed voucher: explicit restore (saved back to the
    // job list for a received invoice, otherwise as a draft)
    palautaAktio_ = valikko->addAction(QIcon(":/pic/lucide/rotate-ccw.svg"), tr("Palauta"), this, [this] {
        tosite()->tallenna(Tosite::LUONNOS);
    });
    palautaAktio_->setVisible(false);    

    tyhjennaViennitAktio_ = valikko->addAction(QIcon(":/pic/lucide/eraser.svg"),tr("Tyhjennä viennit"), [this] { this->tosite()->viennit()->tyhjenna(); if(apuri_) apuri_->reset(); });
    valikko->addAction(QIcon(":/pic/lucide/list-ordered.svg"), tr("Vaihda tunnistenumero"), [this] { this->vaihdaTunniste();});

    ui->valikkoNappi->setMenu( valikko );


    // Enterillä päiväyksestä eteenpäin
    ui->tositePvmEdit->installEventFilter(this);
    ui->otsikkoEdit->installEventFilter(this);

    // ---- tästä alkaen uutta ------    
    ui->viennitView->setTosite(tosite_);
    ui->matchCodeEdit->clear();
    paivitaMatchCodeNakyvyys();
    ui->lokiView->setModel( tosite_->loki() );
    ui->lokiView->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    ui->lokiView->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);

    ui->liiteView->setLiitteetModel( tosite_->liitteet() );    // Tämä muutettu

    kiertoTab_->hide();
    kommentitTab_->hide();
    maksatusTab_->hide();

    connect( tosite_, &Tosite::tilaTieto, this, &KirjausWg::paivita);
    connect( tosite_, &Tosite::talletettu, this, &KirjausWg::tallennettu);
    // tallennusVirheDetail() emitoituu ENNEN tallennusvirhe():a (ks.
    // Tosite::tallenuksessaVirhe()), joten sen kohdennettu käsittely ehtii
    // asettaa virheKasiteltyErikseen_-lipun ennen kuin geneerinen
    // tallennusEpaonnistui() tarkistaa sen.
    connect( tosite_, &Tosite::tallennusVirheDetail, this, &KirjausWg::tallennusVirheDetail);
    connect( tosite_, &Tosite::tallennusvirhe, this, &KirjausWg::tallennusEpaonnistui);

    connect( tosite_->liitteet(), &LiitteetModel::valittuVaihtui, this, &KirjausWg::paivitaLiiteNapit);

    connect( ui->viennitView->selectionModel(), SIGNAL(currentRowChanged(QModelIndex,QModelIndex)),
             this, SLOT(vientiValittu()));
    connect(tosite_->viennit(), &QAbstractItemModel::modelReset, this, &KirjausWg::vientiValittu);
    connect(tosite_->viennit(), &QAbstractItemModel::rowsInserted, this, &KirjausWg::paivitaMatchCodeNakyvyys);
    connect(tosite_->viennit(), &QAbstractItemModel::rowsRemoved,  this, &KirjausWg::paivitaMatchCodeNakyvyys);
    connect(tosite_->viennit(), &QAbstractItemModel::modelReset,   this, &KirjausWg::paivitaMatchCodeNakyvyys);

    connect( ui->tositePvmEdit, &KpDateEdit::dateChanged, this, [this]  (const QDate& pvm) { this->tosite()->asetaPvm(pvm);} );
    connect( ui->otsikkoEdit, &QLineEdit::textChanged, this, [this] { this->tosite()->setData(Tosite::OTSIKKO, ui->otsikkoEdit->text()); });
    // Tositesarja määräytyy tositetyypistä (Asetukset > Tositesarjat); käyttäjä ei voi muuttaa sitä (päätös 2026-12-22).
    // Siksi combo on vain näyttö: ei yhteyttä combo -> tosite, muuten clear()/addItems() kirjoittaisi väärän sarjan.
    ui->sarjaCombo->setEnabled(false);
    connect( ui->kommentitEdit, &QPlainTextEdit::textChanged, this, [this] { this->tosite()->asetaKommentti(ui->kommentitEdit->toPlainText());});
    // Search/filter box (non-apuri) or matchCode display (apuri): click on read-only → open reconciliation dialog
    connect(ui->matchCodeEdit, &QLineEdit::textChanged, this, [this](const QString& teksti) {
        if( !ui->matchCodeEdit->isReadOnly() )
            ui->viennitView->suodata(teksti);
    });
    ui->matchCodeEdit->installEventFilter(this);

    // Täsmäytys-sarakkeen kuvakkeiden selite täsmäytyskoodin viereen
    {
        QLabel* selite = new QLabel(this);
        selite->setObjectName(QStringLiteral("tasmaysSeliteLabel"));
        selite->setTextFormat(Qt::RichText);
        selite->setText(QStringLiteral("<img src=\":/pic/lucide/link.svg\" width=\"16\" height=\"16\"> %1"
                                       "&nbsp;&nbsp;&nbsp;&nbsp;"
                                       "<img src=\":/pic/lucide/info-lightgray.svg\" width=\"16\" height=\"16\"> %2")
                        .arg(tr("Täsmäytetty pankkitapahtumaan").toHtmlEscaped(),
                             tr("Ei pankkitäsmäytystä").toHtmlEscaped()));
        ui->horizontalLayout_2->addWidget(selite);
        // Piilotettu: selite näytti tositteen tilalta (molemmat "tilat"
        // yhtä aikaa) ja hämmensi käyttäjiä
        selite->hide();
    }

    connect( ui->lokiView, &QTableView::clicked, this, &KirjausWg::naytaLoki);

    connect( tosite(), &Tosite::pvmMuuttui, this, [this] (const QDate& pvm) { this->ui->tositePvmEdit->setDate(pvm);
                                                                              this->ui->vuosiLabel->setText( kp()->tilikaudet()->tilikausiPaivalle( pvm ).pitkakausitunnus() ); });
    connect( tosite(), &Tosite::otsikkoMuuttui, this, [this] (const QString& otsikko) { if(otsikko != this->ui->otsikkoEdit->text()) this->ui->otsikkoEdit->setText(otsikko);});
    connect( tosite(), &Tosite::matchCodeMuuttui, this, [this] (const QString&) {
        paivitaMatchCodeNakyvyys();
    });
    connect( tosite(), &Tosite::tunnisteMuuttui, this, &KirjausWg::tunnisteVaihtui);
    // Näytetään aina tyypin mukainen sarja (kirjattu: oma sarjansa), ei signaalin raakaa arvoa:
    // ladattu saapunut verkkolasku tai nollaus lähettäisi tyhjän ja kenttä katoaisi.
    connect( tosite(), &Tosite::sarjaMuuttui, this, [this] { naytaSarja( odotettuSarja() ); });
    connect( tosite(), &Tosite::tyyppiMuuttui, this, &KirjausWg::tositeTyyppiVaihtui);
    connect( tosite(), &Tosite::kommenttiMuuttui, this, &KirjausWg::paivitaKommentti);
    connect( tosite()->liitteet(), &LiitteetModel::liitettaTallennetaan, tosite(), &Tosite::tarkasta );
    connect( tosite()->liitteet(), &LiitteetModel::liitettaTallennetaan, ui->tallennetaanLabel, &QLabel::setVisible );
    connect( tosite()->liitteet(), &LiitteetModel::ocrKaynnissa, ui->ocrLabel, &QLabel::setVisible);

    connect( tosite()->liitteet(), &LiitteetModel::tuonti, this, &KirjausWg::tuonti);
    connect( tosite()->liitteet(), &LiitteetModel::tuontiVirhe, this, [this](const QString& selitys) {
        QMessageBox::warning(this, tr("Liitteen tulkitseminen epäonnistui"), selitys);
    });
    connect( tosite_, &Tosite::tarkastaSarja, this, &KirjausWg::paivitaSarja);
    connect( tosite_, &Tosite::ladattu, this, &KirjausWg::paivitaMaksutiedotNappi);
    connect( tosite_, &Tosite::talletettu, this, &KirjausWg::paivitaMaksutiedotNappi);
    connect( ui->maksutiedotNappi, &QPushButton::clicked, this, &KirjausWg::naytaMaksutiedot);
    connect( kp(), &Kirjanpito::tietokantaVaihtui, this, &KirjausWg::nollaaTietokannanvaihtuessa);
    connect( tosite(), &Tosite::huomioMuuttui, ui->huomioMerkki, &QToolButton::setChecked);
    connect( ui->huomioMerkki, &QToolButton::toggled, tosite(), &Tosite::asetaHuomio);

    // Tilapäisesti poistetaan Varasto
    // Voitaisiin tehdä niinkin, että poistetaan ja lisätään tarvittaessa ;)
    ui->tabWidget->removeTab( ui->tabWidget->indexOf( varastoTab_ ) );


    tosite()->asetaTyyppi( ui->tositetyyppiCombo->currentData(TositeTyyppiModel::KoodiRooli).toInt());
    tosite()->asetaPvm( ui->tositePvmEdit->date());

    connect( kiertoTab_, &KiertoWidget::tallenna, this, &KirjausWg::tallenna);

    connect( ui->muokkaaVientiNappi, &QPushButton::clicked, this, &KirjausWg::muokkaaVientia);
    connect( ui->lisaaVientiNappi, &QPushButton::clicked, this, &KirjausWg::uusiVienti);

//    tosite()->liitteet()->naytaLadattuLiite();
    connect( tosite(), &Tosite::ladattu, this, &KirjausWg::tositeLadattu);
    connect( tosite(), &Tosite::talletettu, this, [this](int,int,const QDate&,const QString&,int) { tositeLadattu(); });

    connect(kommentitTab_, &KommentitWidget::kommentteja, this, &KirjausWg::naytaKommenttimerkki);

    connect( ui->otsikkoEdit, &QLineEdit::editingFinished, this, &KirjausWg::paivitaOtsikkoSelitteeksi);
    connect( ui->tabWidget, &QTabWidget::currentChanged, this, &KirjausWg::tabVaihtuu);
}

void KirjausWg::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        ui->retranslateUi(this);
    }
}

KirjausWg::~KirjausWg()
{
    // Tallennetaan ruudukon sarakkeiden leveydet
    QStringList leveysLista;
    for(int i=0; i<ui->viennitView->model()->columnCount(); i++)
        leveysLista.append( QString::number( ui->viennitView->horizontalHeader()->sectionSize(i) ) );

    kp()->settings()->setValue("KirjausWgRuudukko", leveysLista);

    delete ui;
}

void KirjausWg::lisaaRivi()
{   
    // Lisätään valinnan jälkeen
    QModelIndex indeksi = tosite_->viennit()->lisaaVienti(ui->viennitView->currentIndex().isValid() ? ui->viennitView->currentIndex().row() + 1 : 0);

    ui->viennitView->setFocus(Qt::TabFocusReason);
    ui->viennitView->setCurrentIndex( indeksi.sibling( indeksi.row(), TositeViennit::TILI )  );

}

void KirjausWg::kopioiRivi()
{
    const QModelIndex nykyinen = ui->viennitView->currentIndex();
    if (!nykyinen.isValid())
        return;
    kopioituTiliointi_ = tosite_->viennit()->kopioiTiliointi(nykyinen.row());
    vientiValittu();
}

void KirjausWg::liitaRivi()
{
    if (kopioituTiliointi_)
        tosite_->viennit()->liitaTiliointi(nykyinenRivi(), *kopioituTiliointi_);
}

void KirjausWg::paivitaOtsikkoSelitteeksi()
{
    const QString otsikko = ui->otsikkoEdit->text();
    for(int i=0; i < tosite()->viennit()->rowCount(); i++) {
        QModelIndex indeksi = tosite()->viennit()->index(i, TositeViennit::SELITE);
        if( indeksi.flags() & Qt::ItemIsEditable && indeksi.data(Qt::DisplayRole).toString().isEmpty()) {
            tosite()->viennit()->setData(indeksi, otsikko);
        }
    }
}

void KirjausWg::poistaRivi()
{
    QModelIndex nykyinen = ui->viennitView->currentIndex();
    if( nykyinen.isValid() && nykyinen.sibling(nykyinen.row(), TositeViennit::SELITE).flags() & Qt::ItemIsEditable)
    {
        tosite_->viennit()->removeRows( nykyinen.row(), 1 );
    }
}

void KirjausWg::tyhjenna()
{
    int tyyppi = ui->tositetyyppiCombo->currentData(TositeTyyppiModel::KoodiRooli).toInt();
    if( tyyppi == TositeTyyppi::TILIOTE)
        tyyppi = TositeTyyppi::MENO;
    tosite_->nollaa( ui->tositePvmEdit->date(), tyyppi );
    ui->ocrHuomioLabel->hide();
    ui->tabWidget->setCurrentIndex(0);
    ui->tositetyyppiCombo->setFocus();
    ui->tositePvmEdit->setDateRange( kp()->tilitpaatetty().addDays(1), kp()->tilikaudet()->kirjanpitoLoppuu() );

    if( kp()->asetukset()->onko(AsetusModel::AlvVelvollinen))
        ui->viennitView->showColumn(TositeViennit::ALV);
    else
        ui->viennitView->hideColumn(TositeViennit::ALV);
    ui->tallennetaanLabel->hide();
    poistaAktio_->setEnabled(false);
    ui->ocrLabel->hide();
    ui->maksutiedotNappi->hide();
    ui->tabWidget->setTabEnabled(ui->tabWidget->indexOf(ui->tabWidget->findChild<QWidget*>("lokiTab")), false);
    const int maksatusIndex = ui->tabWidget->indexOf(maksatusTab_);
    if(maksatusIndex > 0) ui->tabWidget->setTabEnabled(maksatusIndex, false);

    emit naytaPohjat(true);
}

void KirjausWg::valmis()
{
    if( apuri_ )
        apuri_->tositteelle();

    qlonglong debet = 0l;
    qlonglong kredit = 0l;
    for(const auto& vienti: tosite()->viennit()->viennit()) {
        debet +=  vienti.debetSnt();
        kredit += vienti.kreditSnt();
    }

    if( !debet && !kredit && tosite()->tyyppi() != TositeTyyppi::LIITETIETO) {
        if( QMessageBox::question(this, tr("Tositteen tallentaminen"),
                                  tr("Tositteessa ei ole yhtään vientiä.\n\n"
                                     "Tosite: %1\n\n"
                                     "Tallennatko tositteen ilman vientejä?")
                                  .arg(nykyisenTositteenTiedot())) != QMessageBox::Yes)
            return;
    }

    QString alvTarkastus = tosite_->viennit()->alvTarkastus();
    if( !alvTarkastus.isEmpty()) {
        if( QMessageBox::question(this, tr("Arvonlisäveron kirjaukset"),
                                  tr("Arvonlisäveron kirjaukset eivät täsmää.\n\n"
                                     "Tosite: %1\n"
                                     "Syy:%2\n\n"
                                     "Tallennetaanko tosite silti?")
                                  .arg(nykyisenTositteenTiedot(), alvTarkastus),
                                  QMessageBox::Ok | QMessageBox::Cancel) != QMessageBox::Ok)
            return;
    }


    if( !kululaskuVelkaVahvistettu() )
        return;

    ui->tallennaButton->setEnabled(false);
    ui->tallennetaanLabel->show();

    tarkastaTuplatJaTallenna(Tosite::KIRJANPIDOSSA);
}

void KirjausWg::hylkaa()
{
    if( !tarkastaHylkays()) return;
    tyhjenna();
    kirjausSivu_->tositeKasitelty(false);
}

void KirjausWg::poistaTosite()
{
    const bool saapunut = onkoSaapunutLasku();
    if( QMessageBox::question(this, saapunut ? tr("Ei käsitellä") : tr("Tositteen poistaminen"),
                              saapunut ? tr("Laskua ei käsitellä. Se säilyy, näkyy harmaana Kaikki-välilehdellä ja sen voi palauttaa milloin tahansa.")
                                       : tr("Haluatko todella poistaa tämän tositteen?"),
                              QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes)
    {
        KpKysely* kysely = kpk(QString("/tositteet/%1").arg( tosite()->data(Tosite::ID).toInt() ), KpKysely::DELETE );
        connect(kysely, &KpKysely::virhe, this, [this] (int /* virhe */, QString selitys) {QMessageBox::critical(this, tr("Tietokantavirhe"),
                                                                        tr("Tietokantavirhe tositetta poistettaessa\n\n%1").arg( selitys ));});
        connect(kysely, &KpKysely::vastaus, this, [this] {this->tyhjenna(); kirjausSivu_->tositeKasitelty(false); emit kp()->kirjanpitoaMuokattu();});

        kysely->kysy();
    }
}

void KirjausWg::vientiValittu()
{
    QModelIndex index = ui->viennitView->selectionModel()->currentIndex();
    bool muokattavissa =
            index.isValid() &&
            tosite()->viennit()->muokattavissa() &&
            index.data(TositeViennit::TyyppiRooli).toInt() != TositeVienti::ALVKIRJAUS;

    ui->kopioiRiviNappi->setEnabled(index.isValid());
    ui->liitaRiviNappi->setEnabled(muokattavissa && kopioituTiliointi_.has_value());
    ui->poistariviNappi->setEnabled( muokattavissa);
    ui->muokkaaVientiNappi->setEnabled( muokattavissa );

}

void KirjausWg::uusiVienti()
{
    MuuMuokkausDlg dlg(this);
    dlg.uusi( tosite()->viennit()->uusi( ui->viennitView->currentIndex().row() ) );
    if(dlg.exec() == QDialog::Accepted)
        tosite()->viennit()->lisaa(dlg.vienti());
}

void KirjausWg::muokkaaVientia()
{
    QModelIndex index = ui->viennitView->selectionModel()->currentIndex();
    if(index.isValid() && tosite()->viennit()->muokattavissa()) {
        MuuMuokkausDlg dlg(this);
        TositeVienti vienti = tosite()->viennit()->vienti(index.row());
        dlg.muokkaa(vienti);
        if( dlg.exec() == QDialog::Accepted) {
            tosite()->viennit()->asetaVienti(index.row(), dlg.vienti());
        }
    }
}


void KirjausWg::tulostaTosite()
{
    // Tilapäinen tositteen tulostus
    // Tähän voisi tulla parempi ;)

    kp()->printer()->setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Landscape, QMargins(10,20,10,10), QPageLayout::Millimeter));

    QPrintDialog printDialog( kp()->printer(), this);



    if( printDialog.exec() )
    {
        Arkistoija arkistoija(kp()->tilikaudet()->tilikausiPaivalle(tosite()->pvm()));               

        QByteArray ba = arkistoija.tositeRunko( tosite()->tallennettava(), true);
        QTextDocument doc;
        QFile css(":/arkisto/print.css");
        css.open(QIODevice::ReadOnly);
        doc.setDefaultStyleSheet( QString::fromUtf8( css.readAll() ) );

        QString teksti = "<div class=kirjanpito>" + kp()->asetukset()->asetus(AsetusModel::OrganisaatioNimi) + "</div>" + QString::fromUtf8(ba);

        doc.setHtml( teksti );
        doc.print( kp()->printer());

    }
}

void KirjausWg::naytaLoki()
{
    NaytinIkkuna *naytin = new NaytinIkkuna();    
    QVariant var = ui->lokiView->currentIndex().data(Qt::UserRole);

    QString data = QString::fromUtf8( QJsonDocument::fromVariant(var).toJson(QJsonDocument::Indented) );
    naytin->nayta(data);
}

void KirjausWg::pohjaksi()
{
    QDialog dlg;
    Ui::KopioiDlg ui;
    ui.setupUi(&dlg);
    ui.pvmEdit->setDate(kp()->paivamaara());
    ui.otsikkoEdit->setText(tosite()->otsikko());
    if( dlg.exec() == QDialog::Accepted) {
        if( apuri_) {
            delete apuri_;
            apuri_ = 0;
        }
        tosite_->pohjaksi( ui.pvmEdit->date(), ui.otsikkoEdit->text(), ui.sailytaErat->isChecked() );
        tositeTyyppiVaihtui( tosite()->tyyppi() );
        tosite()->tarkasta();
        tunnisteVaihtui(0);
    }
}

void KirjausWg::paivitaMatchCodeNakyvyys()
{
    const bool onRiveja = tosite_->viennit()->rowCount() > 0;
    ui->matchCodeEdit->setVisible(onRiveja);
    const int tyyppi = tosite_->tyyppi();
    const bool onTuonti = (tyyppi == TositeTyyppi::TUONTI || tyyppi == TositeTyyppi::PANKKITUONTI);
    if( !onTuonti ) {
        QStringList koodit;
        for( int i = 0; i < tosite_->viennit()->rowCount(); ++i ) {
            const QString mc = tosite_->viennit()->vienti(i).matchCode().trimmed();
            if( !mc.isEmpty() && !koodit.contains(mc) )
                koodit << mc;
        }
        QSignalBlocker esto(ui->matchCodeEdit);
        ui->matchCodeEdit->setReadOnly(true);
        ui->matchCodeEdit->setPlaceholderText(tr("Ei täsmäytystä"));
        ui->matchCodeEdit->setText(koodit.join(QStringLiteral(", ")));
        ui->matchCodeEdit->setCursorPosition(0);
        ui->matchCodeEdit->setToolTip(koodit.join(QLatin1Char('\n')));
        ui->viennitView->suodata(QString());
    } else {
        ui->matchCodeEdit->setReadOnly(false);
        ui->matchCodeEdit->setPlaceholderText(tr("Etsi..."));
        ui->matchCodeEdit->setToolTip(QString());
    }
}

void KirjausWg::tositeLadattu()
{
    ui->ocrHuomioLabel->hide();
    paivitaMatchCodeNakyvyys();
    // Show/hide the account-9999 imbalance warning
    const QVariantMap w9 = tosite()->warning9999();
    if( !w9.isEmpty()) {
        const qlonglong netCents = w9.value(QStringLiteral("netCents")).toLongLong();
        const double netEuro = qAbs(netCents) / 100.0;
        ui->warning9999Label->setText(
            tr("Tili %1 (Muualla kirjattu) on tässä tositteessa epätasapainossa: erotus %L2 €. Tarkista.")
                .arg(kp()->tilit()->eiKirjaustaTili()).arg(netEuro, 0, 'f', 2));
        ui->warning9999Label->setVisible(true);
    } else {
        ui->warning9999Label->setVisible(false);
    }

    // Show/hide the debit/credit balance warning (drafts only)
    const QVariantMap wb = tosite()->warningBalance();
    if( !wb.isEmpty()) {
        const qlonglong netCents = wb.value(QStringLiteral("netCents")).toLongLong();
        const double netEuro = qAbs(netCents) / 100.0;
        ui->warningBalanceLabel->setText(
            tr("Tositteen debet ja kredit eivät täsmää: erotus %L1 €. Tositetta ei voi kirjata kirjanpitoon.")
                .arg(netEuro, 0, 'f', 2));
        ui->warningBalanceLabel->setVisible(true);
    } else {
        ui->warningBalanceLabel->setVisible(false);
    }

    if(tosite()->tila() >= Tosite::SAAPUNUT && tosite()->tila() <= Tosite::HYVAKSYTTY)
        ui->tallennaButton->setText(tr("Tallenna kesken"));

    bool poistoOikeus = kp()->yhteysModel() &&  kp()->yhteysModel()->onkoOikeutta(  tosite()->tila() < Tosite::KIRJANPIDOSSA ? YhteysModel::TOSITE_LUONNOS : YhteysModel::TOSITE_MUOKKAUS  );
    if(  poistoOikeus && tosite()->tila() >= Tosite::KIRJANPIDOSSA ) {
        for(auto vienti : tosite()->viennit()->viennit()) {
            if( vienti.pvm() <= kp()->tilitpaatetty() ||
              ( vienti.alvKoodi() && kp()->alvIlmoitukset()->onkoIlmoitettu(vienti.pvm())  )) {
                poistoOikeus = false;
                break;
            }
        }
    }
    // Already deleted / not processed: nothing to delete again
    poistaAktio_->setEnabled(poistoOikeus && tosite()->id() && tosite()->tila() != Tosite::POISTETTU);
    // A received invoice is never deleted: the action only marks it "not processed"
    // (server sets tila 0; it stays visible and can be restored).
    poistaAktio_->setText( onkoSaapunutLasku() ? tr("Ei käsitellä") : tr("Poista tosite"));
    const bool poistettu = tosite()->id() && tosite()->tila() == Tosite::POISTETTU;
    palautaAktio_->setVisible(poistettu);
    palautaAktio_->setEnabled(poistettu && poistoOikeus);
    poistaAktio_->setVisible(!poistettu);
}

bool KirjausWg::onkoSaapunutLaskuTyyppi()
{
    return tosite()->tyyppi() == TositeTyyppi::SAAPUNUTVERKKOLASKU || tosite()->kierto() > 0;
}

bool KirjausWg::onkoSaapunutLasku()
{
    const int tila = tosite()->tila();
    return tila >= Tosite::SAAPUNUT && tila <= Tosite::HYVAKSYTTY;
}

void KirjausWg::paivitaSelausLista(QList<int> lista)
{
    selausLista_ = lista;
}

void KirjausWg::siirryEdelliseen(bool tallennuksesta)
{
    int omaIndeksi = selausLista_.indexOf( tosite()->id() );
    if( omaIndeksi > 0) {
        if(!tallennuksesta && !tarkastaHylkays()) return;
        lataaTosite( selausLista_.at(omaIndeksi - 1) );
        selauksesta_ = EDELLISEEN;
    }
}

void KirjausWg::siirrySeuraavaan(bool tallennuksesta)
{
    int omaIndeksi = selausLista_.indexOf( tosite()->id() );
    if( omaIndeksi > -1 && omaIndeksi < selausLista_.count() - 1) {
        if(!tallennuksesta && !tarkastaHylkays()) return;
        lataaTosite( selausLista_.at(omaIndeksi + 1) );
        selauksesta_ = SEURAAVAAN;
    }
}



void KirjausWg::paivita(bool muokattu, int virheet, const Euro &debet, const Euro &kredit)
{
    // Yhdistetty varoitusten näyttäjä
    ui->varoKuva->setPixmap(QPixmap());
    ui->varoTeksti->clear();
    ui->varoTeksti->setToolTip(QString());
    if(kp()->tilitpaatetty() == kp()->tilikaudet()->kirjanpitoLoppuu()) {
        ui->varoKuva->setPixmap(QIcon(":/pic/lucide/octagon-x-red.svg").pixmap(32));
        ui->varoTeksti->setText( tr("Kirjanpidossa ei ole\navointa tilikautta."));
    }else if( virheet & Tosite::PVMLUKITTU )
    {
        ui->varoKuva->setPixmap( QIcon(":/pic/lucide/lock-gray.svg").pixmap(32));
        ui->varoTeksti->setText( tr("Kirjanpito lukittu\n%1 saakka").arg(kp()->tilitpaatetty().toString("dd.MM.yyyy")));
        virheet |= Tosite::PVMLUKITTU;
    }
    else if( virheet & Tosite::PVMALV )
    {
        // Näytetään lukitsevan kauden tiedot: sähköisesti lähetetty ilmoitus
        // vai pelkkä kirjattu alv-laskelma
        QDate lukittuPvm;
        for(const auto& vienti : tosite()->viennit()->viennit()) {
            if( vienti.alvKoodi() && kp()->alvIlmoitukset()->onkoIlmoitettu(vienti.pvm())) {
                lukittuPvm = vienti.pvm();
                break;
            }
        }
        const QString teksti = kp()->alvIlmoitukset()->lukitusTeksti(lukittuPvm);
        ui->varoTeksti->setText( teksti.isEmpty() ? tr("Alv-ilmoitus on jo annettu") : teksti );
        ui->varoTeksti->setToolTip( kp()->alvIlmoitukset()->lukitusOhje(lukittuPvm) );
        ui->varoKuva->setPixmap( QPixmap(":/pic/vero.png"));
    } else if( virheet & Tosite::EITASMAA) {
        ui->varoTeksti->setText( tr("Debet %1    Kredit %2    <b>Erotus %3</b>")
                     .arg(debet.display(true))
                     .arg(kredit.display(true))
                     .arg((debet-kredit).abs().display(true)) );
    } else if( virheet & Tosite::EIAVOINTAKUTTA )
    {
        ui->varoKuva->setPixmap(QIcon(":/pic/lucide/triangle-alert-amber.svg").pixmap(32));
        ui->varoTeksti->setText( tr("Päivämäärälle ei ole\ntilikautta kirjanpidossa."));
    } else if( virheet & Tosite::TILIPUUTTUU) {
        ui->varoTeksti->setText(tr("Tiliöintejä puuttuu"));
        ui->varoKuva->setPixmap(QIcon(":/pic/lucide/circle-orange.svg").pixmap(32));
    } else if( virheet & Tosite::PVMPUUTTUU) {
        ui->varoTeksti->setText(tr("Päivämääriä puuttuu"));
        ui->varoKuva->setPixmap(QIcon(":/pic/lucide/triangle-alert-amber.svg").pixmap(32));
    } else if( virheet & Tosite::EITASMAAPVM) {
        ui->varoTeksti->setText( tr("Debet ja kredit eivät täsmää jokaisella päivämäärällä."));
    }  else if( debet ) {
        // display() lisää jo €-merkin, joten käännöksen "%L1 €" saa pelkän luvun
        ui->varoTeksti->setText( tr("Summa %L1 €").arg(debet.toDouble(), 0, 'f', 2));
    } else {
        Euro dxDebet;
        for(const auto& v : tosite()->viennit()->viennit()) {
            if( v.tili() && kp()->tilit()->tiliNumerolla(v.tili()).tyyppiKoodi() == QLatin1String("DX"))
                dxDebet += v.debetEuro() + v.kreditEuro();
        }
        if( dxDebet )
            ui->varoTeksti->setText( tr("Muualla kirjattu %L1 €").arg(dxDebet.toDouble() / 2.0, 0, 'f', 2));
    }


    // Nappien enablointi
    // Täällä pitäisi olla jossain myös oikeuksien tarkastus ;)
    mallipohjaksiAktio_->setEnabled( tosite()->data(Tosite::TILA).toInt() <= Tosite::MALLIPOHJA && kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::TOSITE_LUONNOS));
    ui->tallennaButton->setVisible( tosite()->data(Tosite::TILA).toInt() < Tosite::KIRJANPIDOSSA && kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::TOSITE_LUONNOS));
    // A deleted / not processed voucher is only restored (menu), not saved or booked directly
    ui->tallennaButton->setEnabled( muokattu && !tosite()->liitteet()->tallennetaanko() && kp()->yhteysModel() && !(tosite()->id() && tosite()->tila() == Tosite::POISTETTU) );
    // Harmaana napista ei muuten näe, miksi tallentaa ei voi
    ui->tallennaButton->setToolTip( muokattu ? tr("Tallenna kesken, ei vielä kirjanpitoon    Ctrl+S")
                                             : tr("Ei tallennettavia muutoksia") );
    ui->valmisNappi->setVisible( kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::TOSITE_MUOKKAUS));

    const int tila = tosite()->tila();
    const int tyyppi = tosite()->tyyppi();

    const bool valmisSallittu = (muokattu || ( tila > Tosite::POISTETTU && tila < Tosite::KIRJANPIDOSSA )) &&
                                (!(virheet & ~Tosite::EITASMAAPVM) || (virheet == Tosite::PVMALV && (tila >= Tosite::KIRJANPIDOSSA || kp()->asetukset()->onko(AsetusModel::OhitaAlvLukko) )) || ( tyyppi == TositeTyyppi::TILIOTE && virheet == Tosite::TILIPUUTTUU && qobject_cast<PilviModel*>(kp()->yhteysModel()))) &&
                          !tosite()->liitteet()->tallennetaanko();

    ui->valmisNappi->setEnabled( valmisSallittu && !(tosite()->id() && tosite()->tila() == Tosite::POISTETTU) );

    uudeksiAktio_->setEnabled( !muokattu );

    // ALVLASKELMA-tositetta ei muokata käsin: korjaukset tehdään ALV-sivulta
    const bool onAlvLaskelma = tosite_->tyyppi() == TositeTyyppi::ALVLASKELMA;
    if( onAlvLaskelma )
        salliMuokkaus( Lukittu );
    else
        salliMuokkaus( tosite()->tila() < Tosite::KIRJANPIDOSSA && (tosite_->tyyppi() < TositeTyyppi::MYYNTILASKU || tosite_->tyyppi() > TositeTyyppi::MAKSUMUISTUTUS) ?
                       Sallittu :
                       ( virheet & Tosite::PVMLUKITTU ? Lukittu : (virheet & Tosite::PVMALV ? AlvLukittu : Sallittu) ));
    if( muokattu )
        kirjausSivu_->piilotaTallennus();

    emit naytaPohjat(!tosite()->liitteet()->rowCount() && !tosite()->id());
}

bool KirjausWg::kululaskuVelkaVahvistettu()
{
    // Kululaskujen velkatili (palkkatilit.KV): kredit kuuluu Kululasku-
    // tositteelle. Muilla tyypeillä vain muistutus, ei estoa. Vain uudet
    // rivit (ei id:tä), joten jo vahvistettu rivi ei kysy uudelleen.
    const int t = tosite()->tyyppi();
    const int kv = QJsonDocument::fromJson(kp()->asetukset()->asetus(AsetusModel::Palkkatilit).toUtf8())
            .toVariant().toMap().value(QStringLiteral("KV")).toInt();
    if( !kv || t == TositeTyyppi::KULULASKU || t == TositeTyyppi::PALKKA ||
        t == TositeTyyppi::TILINAVAUS || t == TositeTyyppi::SIIRTOSALDO )
        return true;
    // Jo tallennettu ja silloin vahvistettu KV-kredit (sama rivi-id) ei kysy uudelleen
    QSet<int> tallennetutKv;
    for( const QVariant& item : tosite()->tallennetutViennit()) {
        const QVariantMap m = item.toMap();
        if( m.value("tili").toInt() == kv && m.value("kredit").toDouble() > 0.0 )
            tallennetutKv.insert(m.value("id").toInt());
    }
    for( const TositeVienti& v : tosite()->viennit()->viennit())
        if( v.tili() == kv && v.kreditEuro() > Euro::Zero && !(v.id() && tallennetutKv.contains(v.id())) )
            return QMessageBox::question(this, tr("Kululasku"),
                    tr("Kululaskujen velkatilille kirjataan kululaskut vain Kululasku-tositteella. "
                       "Tallennetaanko silti?"),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
    return true;
}

void KirjausWg::tallenna(int tilaan)
{
    if( tilaan != Tosite::MALLIPOHJA ) {
        // Vahvistus ennen mallipohjan id:n nollausta (apuri vain päivittää viennit)
        if(apuri_)
            apuri_->tositteelle();
        if( !kululaskuVelkaVahvistettu() )
            return;
        // Kirjattaessa sarja tyypin mukaan (myös saapuneet verkkolaskut ja luonnokset)
        if( tilaan >= Tosite::KIRJANPIDOSSA && tosite()->tositetila() < Tosite::KIRJANPIDOSSA )
            tosite()->asetaSarja( odotettuSarja() );
    }

    int tila = tosite()->tila();
    if( tila == Tosite::MALLIPOHJA && tilaan != Tosite::MALLIPOHJA) {
        tosite()->setData(Tosite::ID, 0);
    } else if(tilaan == Tosite::LUONNOS && tila >= Tosite::SAAPUNUT && tila <= Tosite::HYVAKSYTTY) {
        tilaan = tila;      // Kierron luonnokset jäävät paikalleen ;)
    }

    if( tilaan == Tosite::MALLIPOHJA) {
        tosite()->setData(Tosite::TILA, Tosite::MALLIPOHJA);
    }

    ui->tallennaButton->setEnabled(false);
    BusyGuard guard;
    ui->tallennetaanLabel->show();
    if(apuri_)
        apuri_->tositteelle();      // tila (myös mallipohja) on nyt asetettu

    tarkastaTuplatJaTallenna(tilaan);
}

void KirjausWg::tallennettu(int /* id */, int tunniste, const QDate &pvm, const QString& sarja, int tila)
{
    paivitaMatchCodeNakyvyys();

    if( ui->tositetyyppiCombo->currentData(TositeTyyppiModel::KoodiRooli) == TositeTyyppi::TILIOTE)
        ui->tositetyyppiCombo->setCurrentIndex(0);

    kp()->odotusKursori(false);
    ui->tallennetaanLabel->hide();

    kirjausSivu_->tallennettu(tunniste, pvm, sarja, tila);

    if( selauksesta_ == EDELLISEEN && ui->edellinenButton->isEnabled()) {
        siirryEdelliseen(true);
    } else if( selauksesta_ == SEURAAVAAN && ui->seuraavaButton->isEnabled()) {
        siirrySeuraavaan(true);
    } else {
        tyhjenna();
        kirjausSivu_->tositeKasitelty(true);
    }
}

void KirjausWg::tallennusEpaonnistui(int virhe)
{
    if( virhe && !virheKasiteltyErikseen_ ) {
        QMessageBox::critical(this, tr("Tallennus epäonnistui"), tr("Tositteen tallentaminen epäonnistui (Virhe %1)").arg(virhe));
    }
    virheKasiteltyErikseen_ = false;
    ui->tallennetaanLabel->hide();
    ui->tallennaButton->setEnabled(true);
}

QString KirjausWg::tallennusVirheTeksti(const QString &koodi, const QVariantMap &data)
{
    // Palvelimen virhekoodit (code) ovat pysyviä; näyttöteksti kirjoitetaan
    // tässä itse ja palvelimen "virhe"-teksti on vain varalla.
    if( koodi == QStringLiteral("tosite_amount_invalid") )
        return tr("Tositteella on summa, joka ei ole luku (%1). Korjaa summa ja tallenna uudelleen.")
                .arg(data.value("value").toString());
    if( koodi == QStringLiteral("tosite_amount_too_large") )
        return tr("Tositteella on liian suuri summa (%1). Tarkista summa.")
                .arg(data.value("value").toString());
    if( koodi == QStringLiteral("tosite_type_conflict") ) {
        // Rows contradict the voucher type (cloud save check)
        const QString ristiriita = data.value("conflict").toString();
        const int rivi = data.value("rivi").toInt();
        QString syy;
        if( ristiriita == QLatin1String("payable_in_sales_voucher"))
            syy = tr("Myyntitositteella ei voi olla ostovelan riviä.");
        else if( ristiriita == QLatin1String("receivable_in_purchase_voucher"))
            syy = tr("Ostotositteella ei voi olla myyntisaamisen riviä.");
        else if( ristiriita == QLatin1String("payable_row_kind_mismatch"))
            syy = tr("Ostovelan rivi on tuonnissa merkitty muuksi kuin ostoksi.");
        else if( ristiriita == QLatin1String("receivable_row_kind_mismatch"))
            syy = tr("Myyntisaamisen rivi on tuonnissa merkitty muuksi kuin myynniksi.");
        else
            syy = ristiriita;
        return rivi > 0 ? tr("Rivi %1: %2 Tarkista rivin tili tai tositelaji.").arg(rivi).arg(syy)
                        : tr("%1 Tarkista rivin tili tai tositelaji.").arg(syy);
    }
    if( koodi == QStringLiteral("tosite_restore_vat_voucher") )
        return tr("Alv-laskelmaa tai -ilmoitusta ei voi palauttaa. Laadi uusi alv-laskelma.");
    if( koodi == QStringLiteral("tosite_restore_needs_entries") )
        return tr("Poistetun myyntilaskun viennit on poistettu. Tallenna lasku ensin keskeneräisenä ja kirjaa se sitten uudelleen.");
    if( koodi == QStringLiteral("tosite_date_invalid") )
        return tr("Tositteella on virheellinen päivämäärä (kenttä %1).")
                .arg(data.value("field").toString());
    if( koodi == QStringLiteral("alv_period_locked") ) {
        const QDate pvm = data.value("date").toDate();
        return pvm.isValid()
            ? tr("Päivämäärän %1 alv-kaudelta on jo annettu alv-ilmoitus. Alv-koodillisia vientejä ei voi enää kirjata tälle kaudelle.")
                  .arg(pvm.toString("dd.MM.yyyy"))
            : tr("Tositteen alv-kaudelta on jo annettu alv-ilmoitus, joten tositetta ei voi enää muuttaa tai poistaa.");
    }
    if( koodi == QStringLiteral("tosite_fiscal_period_closed") ) {
        const QDate suljettu = data.value("closedUntil").toDate();
        return suljettu.isValid()
            ? tr("Tilikausi on päätetty %1 asti. Tositteella on vienti, jonka päivämäärä osuu päätetylle kaudelle.")
                  .arg(suljettu.toString("dd.MM.yyyy"))
            : tr("Tositteella on vienti, jonka päivämäärä osuu päätetylle tilikaudelle.");
    }
    if( koodi == QStringLiteral("tosite_balance_mismatch") ) {
        const qlonglong netCents = data.value("netCents").toLongLong();
        if( netCents != 0 ) {
            const double netEuro = qAbs(netCents) / 100.0;
            return tr("Tositteen debet ja kredit eivät täsmää (erotus %L1 €), joten sitä ei voi kirjata kirjanpitoon.")
                .arg(netEuro, 0, 'f', 2);
        }
        return tr("Tositteen debet ja kredit eivät täsmää, joten sitä ei voi kirjata kirjanpitoon.");
    }
    if( koodi == QStringLiteral("tosite_number_taken") )
        return tr("Tositenumero %1 on jo käytössä tällä tilikaudella ja sarjassa "
                  "(myös poistetut tositteet säilyttävät numeronsa). Valitse toinen numero.")
                .arg(data.value("tunniste").toString());
    if( koodi == QStringLiteral("EXPENSE_CLAIM_PAY_ON_PAGE") )
        return tr("Tämä kululasku on liitetty työntekijälle. Maksa se palkanlaskennan Kululaskut-sivulla, ei tällä tositteella.");
    if( koodi == QStringLiteral("tosite_stale_version") )
        return tr("Joku muu on muokannut tätä tositetta sillä välin. Avaa tosite uudelleen nähdäksesi uusimman version.");
    QString teksti = data.value("detail").toString();
    if( teksti.isEmpty() )
        teksti = data.value("virhe").toString();
    if( teksti.isEmpty() && !koodi.isEmpty() )
        teksti = Kielet::jarjestelmaIlmoitus(koodi);
    return teksti;
}

void KirjausWg::tallennusVirheDetail(int virhe, const QString& koodi, const QVariant& data)
{
    Q_UNUSED(virhe)
    if( koodi.isEmpty() )
        return;
    if( koodi != QStringLiteral("tosite_unassigned_account") ) {
        const QString viesti = tallennusVirheTeksti(koodi, data.toMap());
        if( viesti.isEmpty() )
            return;
        virheKasiteltyErikseen_ = true;
        QMessageBox::critical(this, tr("Tallennus epäonnistui"), viesti);
        return;
    }

    virheKasiteltyErikseen_ = true;

    const QVariantMap map = data.toMap();
    const int puuttuvia = map.value("unassignedCount").toInt();
    const double netto = map.value("netEur").toDouble();
    const QVariantList rivit = map.value("rows").toList();

    QString viesti = kp()->kaanna(
                "Tositteella on %1 riviä, joilta puuttuu tili (nettoerotus %2 €). "
                "Tositetta ei voi kirjata kirjanpitoon ennen kuin näille riveille "
                "on valittu tili:")
            .arg(puuttuvia)
            .arg(QString::number(netto, 'f', 2));
    viesti += "\n";

    for( const QVariant& riviVar : rivit ) {
        const QVariantMap rivi = riviVar.toMap();
        viesti += QStringLiteral("\n%1: %2 — %3  (%4 / %5)")
                .arg(rivi.value("rivi").toString(),
                     rivi.value("pvm").toString(),
                     rivi.value("selite").toString(),
                     rivi.value("debetEur").toString(),
                     rivi.value("kreditEur").toString());
    }

    QMessageBox::critical(this, tr("Tositetta ei voi kirjata"), viesti);
}

void KirjausWg::naytaOcrHuomiot(const QVariantMap& map)
{
    // Tekstintunnistuksen huomautukset: yksi rivi, ei dialogia. Maksuturvallisuuteen
    // liittyvät (IBAN, viite) ensin.
    const QStringList asiat = map.value("ocrIssues").toStringList();
    QStringList rivit;
    if( asiat.contains("iban_check_failed") )
        rivit << tr("Tunnistettu IBAN ei läpäissyt tarkistusta ja jätettiin tyhjäksi. Täytä se käsin alkuperäisestä laskusta.");
    if( asiat.contains("reference_check_failed") )
        rivit << tr("Tunnistettu viitenumero ei läpäissyt tarkistusta ja jätettiin tyhjäksi. Täytä se käsin alkuperäisestä laskusta.");
    if( asiat.contains("vat_review") )
        rivit << tr("Verokantaa tai rivien summia ei tunnistettu luotettavasti. Valitse verokanta itse ja tarkista summat.");
    else if( asiat.contains("mixed_vat") && map.value("alv").toList().count() < 2 )
        rivit << tr("Laskussa on useita verokantoja. Tarkista verokanta jokaiselta riviltä.");

    ui->ocrHuomioLabel->setText( rivit.join("\n") );
    ui->ocrHuomioLabel->setVisible( !rivit.isEmpty() );
}

void KirjausWg::tuonti(const QVariantMap& map)
{
    varmistaNollaus();
    if( tosite()->tila() >= Tosite::KIRJANPIDOSSA )
        return;

    const int nykyTyyppi = tosite()->tyyppi();

    naytaOcrHuomiot(map);

    // Taustan "tyyppi" on nykyään aina lopullinen, oikein priorisoitu vastaus:
    // jos kuitilla/laskulla on itsellään vahva tyyppimerkintä (document_type_marker),
    // se voittaa; muuten tausta kaikuttaa takaisin sen tositetyyppi-arvon, jonka
    // client lähetti kuvan mukana -- eli sama arvo kuin nykyTyyppi jo on. Siksi
    // tätä ei enää tarvitse (eikä pidä) suojata TULO-tapauksessa: jos tausta
    // haluaa vaihtaa Menosta Tuloksi tai päinvastoin, se perustuu kuitin
    // omaan, luotettavampaan merkintään.
    if( map.contains("tyyppi") && !tosite()->viennit()->summa() && tosite()->tila() != Tosite::MALLIPOHJA
        && nykyTyyppi != TositeTyyppi::MUISTIO)
        ui->tositetyyppiCombo->setCurrentIndex( ui->tositetyyppiCombo->findData( map.value("tyyppi") ) );
    if( map.value("tositepvm").toDate().isValid() && !tosite()->viennit()->summa()) {
        ui->tositePvmEdit->setDate( map.value("tositepvm").toDate() );
    }
    if( apuri_) {
        apuri_->tuo(map);
        const QDate& laskupvm = map.value("lasku").toMap().value("pvm").toDate();
        if( laskupvm.isValid())
            tosite()->asetaPvm(laskupvm);
    }

    else if( map.value("tyyppi") == TositeTyyppi::TUONTI) {
        if(map.contains("pvm"))
            tosite()->asetaPvm(map.value("pvm").toDate());
        if(map.contains("otsikko"))
            tosite()->asetaOtsikko(map.value("otsikko").toString());
        for(auto &vienti : map.value("viennit").toList()) {
            tosite()->viennit()->lisaa( vienti.toMap());
        }
    }
}

void KirjausWg::nollaaTietokannanvaihtuessa()
{
    kopioituTiliointi_.reset();
    vientiValittu();
    if( !isVisible() ) {
        nollausOdottaa_ = true;
        return;
    }
    nollausOdottaa_ = false;
    teeNollaus();
}

void KirjausWg::varmistaNollaus()
{
    if( nollausOdottaa_ ) {
        nollausOdottaa_ = false;
        teeNollaus();
    }
}

void KirjausWg::showEvent(QShowEvent *event)
{
    varmistaNollaus();
    QWidget::showEvent(event);
}

void KirjausWg::teeNollaus()
{
    ui->tositetyyppiCombo->setCurrentIndex(0);
    tositeTyyppiVaihtui(TositeTyyppi::MENO);
    tyhjenna();
    QDate pvm = kp()->paivamaara();
    if( pvm > kp()->tilikaudet()->kirjanpitoLoppuu())
        pvm = kp()->tilikaudet()->kirjanpitoLoppuu();
    tosite()->asetaPvm(pvm);
    // Sarjakenttä on vain näyttö: ei valintalistaa, näytetään tyypin mukainen sarja
    naytaSarja( odotettuSarja() );

    const int maksatusIndex = ui->tabWidget->indexOf(maksatusTab_);
    const bool maksatusNakyvissa = maksatusIndex > -1;
    const bool maksatusOikeus = kp()->pilvi()->pilvi().maksatusKaytossa();
    if( maksatusOikeus && !maksatusNakyvissa)
        ui->tabWidget->insertTab( ui->tabWidget->count()-1, maksatusTab_, QIcon(":/pic/lucide/euro.svg"), tr("Maksatus") );
    else if( !maksatusOikeus && maksatusNakyvissa)
        ui->tabWidget->removeTab(maksatusIndex);

    int kommentitIndex = ui->tabWidget->indexOf(kommentitTab_);
    bool pilvessa = qobject_cast<PilviModel*>(kp()->yhteysModel());
    if( pilvessa && kommentitIndex < 0)
        ui->tabWidget->insertTab( ui->tabWidget->count()-1, kommentitTab_, QIcon(":/pic/lucide/message-circle-lightgray.svg"), tr("Kommentit") );
    else if( !pilvessa && kommentitIndex > 0)
        ui->tabWidget->removeTab(kommentitIndex);


}


void KirjausWg::naytaKommenttimerkki(bool onko)
{
    int indeksi = ui->tabWidget->indexOf(kommentitTab_);
    if( indeksi > 0) {
        ui->tabWidget->setTabIcon(indeksi, QIcon(onko ? ":/pic/lucide/message-circle.svg" : ":/pic/lucide/message-circle-lightgray.svg"));
    }
}

void KirjausWg::vaihdaTunniste()
{
    bool ok;
    int tunniste = QInputDialog::getInt(this, tr("Valitse tositenumero"), tr("Uusi tositenumero:\n" "Ohjelma ei tarkasta tositenumeroa!"),
                                        tosite()->tunniste(), 1, 999999, 1, &ok);
    if( ok ) {
        tosite()->setData(Tosite::TUNNISTE, tunniste);
        tunnisteVaihtui(tunniste);
    }
}

void KirjausWg::siirryTositteeseen()
{
    int id = SiirryDlg::tositeId( ui->tositePvmEdit->date(), QString() );

    if( id )
    {
        if( ui->tallennaButton->isEnabled() )
        {
            if( QMessageBox::question(this, tr("AutoBook"), tr("Nykyistä kirjausta on muokattu. Siirrytkö toiseen tositteeseen tallentamatta tekemiäsi muutoksia?")) != QMessageBox::Yes)
            {
                return;
            }
        }
        lataaTosite(id);
    }
}



bool KirjausWg::eventFilter(QObject *watched, QEvent *event)
{
    if( watched == ui->matchCodeEdit && event->type() == QEvent::MouseButtonPress
            && ui->matchCodeEdit->isReadOnly() ) {
        ui->viennitView->avaaTasmays();
        return true;
    }
    if( watched == ui->tositePvmEdit || watched == ui->otsikkoEdit || watched == ui->tositetyyppiCombo)
    {
        if( event->type() == QEvent::KeyPress)
        {
            QKeyEvent *keyEvent = static_cast<QKeyEvent*>(event);
            if( keyEvent->key() == Qt::Key_Enter ||
                keyEvent->key() == Qt::Key_Return)
            {
                focusNextChild();
                return true;
            }
            // Otsikosta pääsee tabulaattorilla uudelle riville
            else if( keyEvent->key() == Qt::Key_Tab && watched == ui->otsikkoEdit )
            {
                if( apuri_) {
                    apuri_->otaFokus();
                    return true;
                }

                if( !tosite_->viennit()->rowCount() )
                    lisaaRivi();
                ui->viennitView->setFocus(Qt::TabFocusReason);
                ui->viennitView->setCurrentIndex( ui->viennitView->model()->index(0,TositeViennit::TILI));
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void KirjausWg::paivitaLiiteNapit()
{
    bool valittu = tosite()->liitteet()->naytettavaIndeksi() > -1;


    ui->poistaLiiteNappi->setEnabled(valittu);
    ui->avaaNappi->setEnabled(valittu);
    ui->tallennaLiiteNappi->setEnabled(valittu);
    ui->tulostaLiiteNappi->setEnabled(valittu && tosite()->liitteet()->naytettava().data(LiitteetModel::TyyppiRooli).toString() != "application/octet-stream");

    if( tosite_->liitteet()->rowCount() )
        ui->tabWidget->setTabIcon( ui->tabWidget->indexOf(liitteetTab_) , QIcon(":/pic/lucide/paperclip-brand.svg"));
    else
        ui->tabWidget->setTabIcon( ui->tabWidget->indexOf(liitteetTab_), QIcon(":/pic/liite"));
}

void KirjausWg::tarkastaTuplatJaTallenna(int tila)
{
    // 11.3.2025 Lisätty oikeustarkastus ennen kuin tehdään tuplatositteen etsiminen, koska muuten pelkällä hyväksymisoikeudella saa aikaan virheenß
    // Tuotu tosite: sama päivä, otsikko ja summa = sama tuonti. Kumppania
    // tuonnilla ei yleensä ole, joten alla oleva kumppanipohjainen tarkastus
    // ei koskaan laukea. Uutta tuontitositetta ei päästetä tallentumaan, jos
    // täsmälleen sama on jo kirjanpidossa (poistetut eivät estä).
    if( (tosite()->tyyppi() == TositeTyyppi::TUONTI || tosite()->tyyppi() == TositeTyyppi::PANKKITUONTI) && !tosite()->id() &&
        tila >= Tosite::KIRJANPIDOSSA &&
        kp()->yhteysModel()->onkoOikeutta( YhteysModel::TOSITE_SELAUS )) {
        KpKysely *kysely = kpk("/tositteet");
        kysely->lisaaAttribuutti("pvm", tosite()->pvm());
        kysely->lisaaAttribuutti("tyyppi", tosite()->tyyppi());
        connect(kysely, &KpKysely::vastaus, this, [this, tila] (QVariant* data)  { this->tuontiTuplaTietoSaapuu(data, tila);});
        connect(kysely, &KpKysely::virhe, this, [this] (int virhe, const QString&) { this->tallennusEpaonnistui(virhe); });
        kysely->kysy();
        return;
    }

    if( !tosite()->kumppani() ||
        !kp()->yhteysModel()->onkoOikeutta( YhteysModel::TOSITE_SELAUS )
        ) {
        tosite()->tallenna(tila);
    } else {
        KpKysely *kysely = kpk("/tositteet");
        kysely->lisaaAttribuutti("kumppani", tosite()->kumppani());
        kysely->lisaaAttribuutti("laskupvm",tosite()->laskupvm());
        kysely->lisaaAttribuutti("tyyppi", tosite()->tyyppi());
        if( !tosite()->laskuNumero().isEmpty())
            kysely->lisaaAttribuutti("laskunumero", tosite()->laskuNumero());
        if( !tosite()->viite().isEmpty())
            kysely->lisaaAttribuutti("viite", tosite()->viite());
        connect(kysely, &KpKysely::vastaus, this, [this, tila] (QVariant* data)  { this->tuplaTietoSaapuu(data, tila);});
        connect(kysely, &KpKysely::virhe, this, [this] (int virhe, const QString&) { this->tallennusEpaonnistui(virhe); });
        kysely->kysy();
    }
}

void KirjausWg::tuplaTietoSaapuu(QVariant *data, int tila)
{
    QVariantList lista = data->toList();
    QString tuplat;

    Euro summa = tosite()->viennit()->summa();

    for(const auto& item : std::as_const(lista)) {
        QVariantMap map = item.toMap();
        if( map.value("id").toInt() == tosite()->id()) {
            // Sallii aina saman tositteen muokkaamisen
            tosite()->tallenna(tila);
            return;
        }
        if( Euro(map.value("summa").toString()) != summa)
            continue;
        tuplat.append(QString("%1, %2, %3 €\n")
                      .arg(kp()->tositeTunnus(map.value("tunniste").toInt(),
                                               map.value("pvm").toDate(),
                                               map.value("sarja").toString(), true),
                           map.value("otsikko").toString(),
                           Euro(map.value("summa").toString()).local()));
    }

    if( !tuplat.isEmpty()) {
        ui->tallennetaanLabel->hide();
        int vastaus = QMessageBox::question(this, tr("Samankaltainen tosite löytyi"),
                              tr("Kirjanpidosta löytyy jo samankaltainen tosite.\n\n"
                                 "Tallennettava tosite: %1\n"
                                 "Vertailuperuste: sama kumppani, laskupäivä, tositetyyppi ja summa%2%3.\n\n"
                                 "Samankaltaiset tositteet:\n%4\n"
                                 "Tallennetaanko tosite silti?")
                              .arg(nykyisenTositteenTiedot(),
                                   tosite()->laskuNumero().isEmpty() ? QString() : tr(", laskunumero"),
                                   tosite()->viite().isEmpty() ? QString() : tr(", viite"),
                                   tuplat.trimmed()),
                              QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::Cancel);
        if( vastaus == QMessageBox::No)
            tyhjenna();
        if( vastaus != QMessageBox::Yes)
            return;
    }
    tosite()->tallenna(tila);
}

void KirjausWg::tuontiTuplaTietoSaapuu(QVariant *data, int tila)
{
    const QVariantList lista = data->toList();
    const Euro summa = tosite()->viennit()->summa();
    const QString otsikko = tosite()->otsikko().trimmed();

    QString tuplat;
    for(const auto& item : lista) {
        const QVariantMap map = item.toMap();
        if( Euro(map.value("summa").toString()) != summa ||
            map.value("otsikko").toString().trimmed() != otsikko)
            continue;
        tuplat.append(QString("%1, %2 €\n")
                      .arg(kp()->tositeTunnus(map.value("tunniste").toInt(),
                                               map.value("pvm").toDate(),
                                               map.value("sarja").toString(), true),
                           Euro(map.value("summa").toString()).local()));
    }

    if( !tuplat.isEmpty()) {
        ui->tallennetaanLabel->hide();
        ui->tallennaButton->setEnabled(true);
        QMessageBox::warning(this, tr("Tosite on jo tuotu"),
                             tr("Sama tuonti on jo kirjanpidossa, eikä sitä tallenneta uudelleen.\n\n"
                                "Tallennettava tosite: %1\n"
                                "Vertailuperuste: tuontitosite, sama päivämäärä, otsikko ja summa.\n\n"
                                "Olemassa oleva tosite:\n%2\n\n"
                                "Jos tuonti on tarkoitus tehdä uudelleen, poista ensin vanha tosite.")
                             .arg(nykyisenTositteenTiedot(), tuplat.trimmed()));
        return;
    }
    tosite()->tallenna(tila);
}

QString KirjausWg::nykyisenTositteenTiedot()
{
    const QString tunnus = tosite()->tunniste()
            ? kp()->tositeTunnus(tosite()->tunniste(), tosite()->pvm(), tosite()->sarja(), true)
            : tr("uusi tosite");
    const QString otsikko = tosite()->otsikko().trimmed().isEmpty()
            ? tr("ei otsikkoa")
            : tosite()->otsikko().trimmed();

    return tr("%1, päivä %2, otsikko \"%3\", summa %4 €")
            .arg(tunnus,
                 tosite()->pvm().toString("dd.MM.yyyy"),
                 otsikko,
                 tosite()->viennit()->summa().local());
}

void KirjausWg::tabVaihtuu(int index)
{
    if( index == ui->tabWidget->indexOf(maksatusTab_)) {
        maksatusTab_->reload();
    }
}

bool KirjausWg::tarkastaHylkays()
{
    if( ((ui->tallennaButton->isVisible() && ui->tallennaButton->isEnabled()) || (ui->valmisNappi->isVisible() &&  ui->valmisNappi->isEnabled()))
            && tosite()->viennit()->summa() && tosite()->muutettu() ) {
        if( QMessageBox::question(this, tr("Keskeytä kirjaus"),
                                  tosite()->tila() <= Tosite::MALLIPOHJA ?
                                    tr("Haluatko keskeyttää kirjauksen tallentamatta tositetta?") :
                                    tr("Haluatko keskeyttää kirjauksen tallentamatta muutoksia?")
                                  ,
                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            return false;
        }
    }
    return true;
}


// Lasku-kenttä, johon käyttäjän "maksettu"-merkinnän päivä tallennetaan
// (myös ostolaskutroute suodattaa erääntyneistä tällä)
static const char* MAKSETTU_MERKITTY = "maksettuMerkitty";

void KirjausWg::paivitaMaksutiedotNappi()
{
    ui->maksutiedotNappi->hide();

    // Näytetään jokaisella saapuneella verkkolaskulla; käyttäjän "maksettu"-merkintä
    // välitetään palvelimelle, joka merkitsee sen maksutietosivulle
    if( tosite()->tyyppi() != TositeTyyppi::SAAPUNUTVERKKOLASKU || tosite()->id() <= 0 ||
        tosite()->data(Tosite::MAVENTAID).toString().isEmpty() ||
        kp()->pilvi()->finvoiceOsoite().isEmpty() || !kp()->pilvi()->kayttajaPilvessa())
        return;

    const bool maksettu = tosite()->constLasku().data().contains(MAKSETTU_MERKITTY);
    ui->maksutiedotNappi->setText( maksettu ? tr("Maksutiedot (maksettu)") : tr("Maksutiedot"));
    ui->maksutiedotNappi->show();
}

void KirjausWg::merkitseMaksetuksi(bool maksettu)
{
    // Pelkkä merkintä: varsinainen maksu kirjataan tiliotteelta
    if( maksettu == tosite()->constLasku().data().contains(MAKSETTU_MERKITTY))
        return;
    const bool muitaMuutoksia = tosite()->muutettu();
    if( maksettu)
        tosite()->lasku().set(MAKSETTU_MERKITTY, QDate::currentDate());
    else
        tosite()->lasku().unset(MAKSETTU_MERKITTY);

    if( muitaMuutoksia) {
        // Ei tallenneta käyttäjän keskeneräisiä muutoksia hänen puolestaan
        tosite()->tarkasta();
        QMessageBox::information(this, tr("Maksutiedot"),
                                 tr("Merkintä tallentuu, kun tallennat tositteen."));
    } else {
        tosite()->tallenna( tosite()->tila());
    }
    paivitaMaksutiedotNappi();
}

void KirjausWg::naytaMaksutiedot()
{
    const QString maventaId = tosite()->data(Tosite::MAVENTAID).toString();
    const QString osoite = QString("%1/invoices/%2/%3").arg( kp()->pilvi()->finvoiceOsoite(),
                                                           kp()->asetukset()->ytunnus().simplified(),
                                                           maventaId);
    const int tositeId = tosite()->id();
    const bool maksettu = tosite()->constLasku().data().contains(MAKSETTU_MERKITTY);
    PilviKysely* haku = new PilviKysely( kp()->pilvi(), KpKysely::GET, osoite);
    haku->lisaaAttribuutti("format", "PAYMENT_CODES");
    haku->lisaaAttribuutti("lang", Kielet::instanssi()->uiKieli());
    haku->lisaaAttribuutti("paid", maksettu ? 1 : 0);
    haku->naytaPalvelinvirheet(false);  // not_payable näytetään omana ilmoituksena
    connect( haku, &KpKysely::vastaus, this, [this, tositeId](QVariant* data) {
        if( !data)
            return;
        NaytinIkkuna* ikkuna = new NaytinIkkuna;
        ikkuna->show();
        ikkuna->view()->nayta( data->toByteArray());
        // Sivun sulkeuduttua kysytään, onnistuiko maksu
        QPointer<KirjausWg> itse(this);
        connect( ikkuna, &QObject::destroyed, this, [itse, tositeId] {
            if( !itse || itse->tosite()->id() != tositeId)
                return;
            const auto vastaus = QMessageBox::question(itse, tr("Maksutiedot"),
                                      tr("Onko lasku maksettu onnistuneesti?"),
                                      QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            itse->merkitseMaksetuksi( vastaus == QMessageBox::Yes);
        });
    });
    connect( haku, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant vastaus) {
        const QVariantMap map = vastaus.toMap();
        if( map.value("code").toString() == "not_payable" || map.value("httpStatus").toInt() == 404) {
            ui->maksutiedotNappi->hide();
            QMessageBox::information(this, tr("Maksutiedot"),
                                     tr("Laskulta puuttuu maksutietoja, joten maksukoodeja ei voi muodostaa."));
        } else {
            QMessageBox::warning(this, tr("Maksutiedot"),
                                 tr("Maksutietojen haku epäonnistui (%1 %2).").arg(koodi).arg(selitys));
        }
    });
    haku->kysy();
}

void KirjausWg::lataaTosite(int id)
{
    varmistaNollaus();
    BusyGuard guard;
    tosite_->lataa(id);
    ui->idLabel->setText(QString::number(id));
    ui->tabWidget->setTabEnabled(ui->tabWidget->indexOf(ui->tabWidget->findChild<QWidget*>("lokiTab")), true);

    const int maksatusIndex = ui->tabWidget->indexOf(maksatusTab_);
    if(maksatusIndex > 0) ui->tabWidget->setTabEnabled(maksatusIndex, true);

    emit naytaPohjat(false);    
}

void KirjausWg::lisaaUusiLiite()
{
    QStringList polku = QFileDialog::getOpenFileNames(this, tr("Valitse tosite"),QString(),tr("Pdf-tiedostot (*.pdf);;Kuvat (*.png *.jpg);;Csv-tiedosto (*.csv);;Kaikki tiedostot (*)"));
    for(const auto& p : polku)
        lisaaLiite(p);

}

void KirjausWg::paivitaKommentti(const QString &kommentti)
{
    int kommenttiIndeksi = ui->tabWidget->indexOf(memoTab_);

    if( kommentti.isEmpty())
    {
        ui->tabWidget->setTabIcon(kommenttiIndeksi, QIcon(":/pic/lucide/message-square-lightgray.svg"));
    }
    else
    {
        ui->tabWidget->setTabIcon(kommenttiIndeksi, QIcon(":/pic/lucide/message-square.svg"));
    }

    if( kommentti != ui->kommentitEdit->toPlainText())
        ui->kommentitEdit->setPlainText( kommentti );

}

void KirjausWg::lisaaLiite(const QString& polku)
{
    if( !polku.isEmpty())
    {
        tosite()->liitteet()->lisaaHetiTiedosto(polku);
        // Valitsee lisätyn liitteen
        ui->liiteView->setCurrentIndex( tosite()->liitteet()->index( tosite()->liitteet()->rowCount() - 1 ) );
        paivitaLiiteNapit();
    }

}


void KirjausWg::lisaaLiiteDatasta(const QByteArray &data, const QString &nimi)
{
     tosite()->liitteet()->lisaaHeti(data, nimi);
      ui->liiteView->setCurrentIndex( tosite()->liitteet()->index( tosite()->liitteet()->rowCount() - 1 ) );
     paivitaLiiteNapit();

}

void KirjausWg::salliMuokkaus(MuokkausSallinta sallitaanko)
{
     bool alvSallittu = sallitaanko == AlvLukittu ?
                       ( kp()->asetukset()->onko(AsetusModel::OhitaAlvLukko) && kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::ALV_ILMOITUS) ):
                       sallitaanko == Sallittu;


    ui->tositePvmEdit->setEnabled( alvSallittu );
    ui->tositetyyppiCombo->setEnabled( alvSallittu );
    ui->kommentitEdit->setEnabled(sallitaanko != Lukittu);
    ui->otsikkoEdit->setEnabled(sallitaanko != Lukittu);
    ui->lisaaliiteNappi->setEnabled(sallitaanko != Lukittu);
    ui->poistaLiiteNappi->setEnabled( alvSallittu );
    ui->lisaaRiviNappi->setEnabled( alvSallittu );
    ui->lisaaVientiNappi->setEnabled( alvSallittu );
    ui->huomioMerkki->setEnabled( sallitaanko != Lukittu);

    tyhjennaViennitAktio_->setEnabled( sallitaanko == Sallittu);

    if(sallitaanko == Sallittu)
        ui->tositePvmEdit->setDateRange( kp()->tilitpaatetty().addDays(1), kp()->tilikaudet()->kirjanpitoLoppuu() );
    else
        ui->tositePvmEdit->setDateRange( kp()->tilikaudet()->kirjanpitoAlkaa(), kp()->tilikaudet()->kirjanpitoLoppuu() );

    tosite_->viennit()->asetaMuokattavissa( alvSallittu && !apuri_ );

    ui->kopioiRiviNappi->setVisible(!apuri_);
    ui->liitaRiviNappi->setVisible(!apuri_);
    vientiValittu();

    ui->lisaaRiviNappi->setVisible( !apuri_);
    ui->lisaaRiviNappi->setEnabled( alvSallittu );

    ui->lisaaVientiNappi->setVisible(!apuri_);
    ui->lisaaVientiNappi->setEnabled( alvSallittu );

    ui->muokkaaVientiNappi->setVisible(!apuri_);
    ui->muokkaaVientiNappi->setEnabled( alvSallittu );

    ui->poistariviNappi->setVisible( !apuri_);
    ui->poistariviNappi->setEnabled( alvSallittu );

    if( apuri_ ) {
        apuri_->salliMuokkaus( alvSallittu );
    }
}

void KirjausWg::vaihdaTositeTyyppi()
{
    const int tyyppi = ui->tositetyyppiCombo->currentData(TositeTyyppiModel::KoodiRooli).toInt();

    // Käyttäjä vaihtoi tyyppiä: tiliotteen automaattinen otsikko
    // ("Tiliote 1.1. - 31.1. Pankkitili") ei sovi muulle tyypille.
    // Käyttäjän itse kirjoittama otsikko säilyy.
    if( tyyppi != TositeTyyppi::TILIOTE && tyyppi != tosite()->tyyppi() ) {
        const QString otsikko = tosite()->otsikko();
        const QString etuliite = QCoreApplication::translate("TilioteApuri", "Tiliote %1 - %2 %3").section('%', 0, 0);
        if( otsikko.startsWith(QStringLiteral("Tiliote ")) ||
            (!etuliite.trimmed().isEmpty() && otsikko.startsWith(etuliite)))
            tosite()->asetaOtsikko(QString());
    }

    tosite()->asetaTyyppi( tyyppi );
}

void KirjausWg::tositeTyyppiVaihtui(int tyyppiKoodi)
{
    // Tässä voisi laittaa muutenkin apurit paikalleen
    if( apuri_ )
    {
        ui->tabWidget->removeTab( ui->tabWidget->indexOf( apuri_) );
        delete apuri_;
    }
    apuri_ = nullptr;
    paivitaMatchCodeNakyvyys();

    // Liitetiedoilla ei ole vientejä
    ui->tabWidget->setTabEnabled( ui->tabWidget->indexOf(viennitTab_) , tyyppiKoodi != TositeTyyppi::LIITETIETO);

    // Varasto ei toistaiseksi käytössä
    // ui->tabWidget->setTabEnabled( ui->tabWidget->indexOf(varastoTab_), false);

    if( tyyppiKoodi == TositeTyyppi::TULO || tyyppiKoodi == TositeTyyppi::MENO
            || tyyppiKoodi == TositeTyyppi::KULULASKU || tyyppiKoodi == TositeTyyppi::SAAPUNUTVERKKOLASKU)
    {
        apuri_ = new TuloMenoApuri(this, tosite_);
    } else if( tyyppiKoodi == TositeTyyppi::SIIRTO) {
        apuri_ = new SiirtoApuri(this, tosite_);
    } else if( tyyppiKoodi == TositeTyyppi::TILIOTE ) {
        apuri_ = new TilioteApuri(this, tosite_);
    } else if( tyyppiKoodi == TositeTyyppi::PALKKA) {
        apuri_ = new PalkkaApuri(this, tosite_);
    }

    bool lisattavatyyppi = kp()->tositeTyypit()->onkolisattavissa(tyyppiKoodi);
    if( lisattavatyyppi )
        ui->tositetyyppiCombo->setCurrentIndex( ui->tositetyyppiCombo->findData( tosite_->data(Tosite::TYYPPI).toInt(), TositeTyyppiModel::KoodiRooli ) );
    else
        ui->tositetyyppiLabel->setText( kp()->tositeTyypit()->nimi(tyyppiKoodi) );
    ui->tositetyyppiCombo->setVisible( lisattavatyyppi );
    ui->tositetyyppiLabel->setVisible( !lisattavatyyppi );

    paivitaSarja();

    if( apuri_)
    {
        ui->tabWidget->insertTab(0, apuri_, QIcon(":/pic/lucide/wand-sparkles.svg"), tr("Kirjaa"));
        ui->tabWidget->setCurrentIndex(0);
        apuri_->reset();
    }

    ui->eiKirjaustaButton->setVisible(qobject_cast<TuloMenoApuri*>(apuri_) != nullptr);
    if( auto* tma = qobject_cast<TuloMenoApuri*>(apuri_) ) {
        connect(ui->eiKirjaustaButton, &QPushButton::clicked, tma, &TuloMenoApuri::eiKirjausta,
                Qt::UniqueConnection);
    }

    if( tyyppiKoodi == TositeTyyppi::LIITETIETO)
        ui->tabWidget->setCurrentIndex(1);
    else
        ui->tabWidget->setCurrentIndex(0);

    if( tyyppiKoodi == TositeTyyppi::MUU && !tosite_->viennit()->rowCount())
        lisaaRivi();

    if( ui->otsikkoEdit->text().startsWith("Tiliote") && tyyppiKoodi != TositeTyyppi::TILIOTE && !tosite()->resetoidaanko())
        ui->otsikkoEdit->clear();
}

void KirjausWg::tunnisteVaihtui(int tunniste)
{
    if(tunniste)
        ui->tunnisteLabel->setText(QString::number(tunniste));
    else if( tosite()->tositetila() == 0 && tosite()->id() )
        ui->tunnisteLabel->setText( onkoSaapunutLaskuTyyppi() ? tr("Ei käsitelty") : tr("Poistettu"));
    else if( tosite()->tositetila() == 0 )
        ui->tunnisteLabel->setText(tr("Uusi tosite"));
    else
        ui->tunnisteLabel->setText( Tosite::tilateksti(tosite()->tositetila()) );
    naytaSarja( odotettuSarja() );

    int omaIndeksi = selausLista_.indexOf( tosite()->id() );

    ui->edellinenButton->setVisible( omaIndeksi > -1 );
    ui->seuraavaButton->setVisible( omaIndeksi > -1);

    if( omaIndeksi > 0) {
        ui->edellinenButton->setEnabled(true);
        kp()->liiteCache()->tositteenLiitteidenEnnakkoHaku( selausLista_.at(omaIndeksi - 1) );
    } else {
        ui->edellinenButton->setEnabled(false);
    }

    if( omaIndeksi > -1 && omaIndeksi < selausLista_.count() - 1) {
        ui->seuraavaButton->setEnabled( true );
        kp()->liiteCache()->tositteenLiitteidenEnnakkoHaku( selausLista_.at(omaIndeksi + 1) );
    } else {
        ui->seuraavaButton->setEnabled( false );
    }

    if( tunniste ) {
        ui->vuosiLabel->setVisible(true);
        ui->edellinenButton->setVisible(true);
        ui->tallennaButton->setVisible(false);

        ui->tunnisteLabel->setText( QString::number( tunniste ) );
        ui->vuosiLabel->setText( kp()->tilikaudet()->tilikausiPaivalle( tosite()->pvm() ).pitkakausitunnus() );
    }

    int kiertoIndex = ui->tabWidget->indexOf(kiertoTab_);
    if( kp()->kierrot()->rowCount() && ui->tabWidget->count()) {
        if( kiertoIndex < 0)
            kiertoIndex = ui->tabWidget->insertTab( ui->tabWidget->count()-1, kiertoTab_, QIcon(":/pic/lucide/repeat.svg"), tr("Kierto") );

        if( tosite()->tositetila() >= Tosite::HYLATTY && tosite()->tositetila() <= Tosite::HYVAKSYTTY)
        {
            ui->tabWidget->setCurrentWidget(kiertoTab_);
            ui->tabWidget->setTabIcon( kiertoIndex, QIcon(":/pic/lucide/repeat.svg") );
        } else {
            ui->tabWidget->setTabIcon( kiertoIndex, QIcon(":/pic/lucide/repeat-lightgray.svg") );
        }
    } else if( kiertoIndex >= 0) {
        ui->tabWidget->removeTab(kiertoIndex);
    }

}

// Tositesarja määräytyy aina tositetyypistä (Asetukset > Tositesarjat), käyttäjä ei valitse sitä.
// Kirjaamaton tosite (uusi, luonnos, saapunut verkkolasku) saa sarjan tyypin mukaan;
// kirjattu tosite pitää sarjansa, ettei tositenumero muutu.
QString KirjausWg::odotettuSarja() const
{
    if( tosite_->tositetila() >= Tosite::KIRJANPIDOSSA )
        return tosite_->sarja();
    return kp()->tositeTyypit()->sarja( tosite_->tyyppi(), sarjaKateinen_ );
}

void KirjausWg::naytaSarja(const QString &sarja)
{
    // Täsmälleen yksi rivi = näytettävä sarja (combo on lukittu, ei valintalistaa)
    ui->sarjaCombo->clear();
    if( !sarja.isEmpty() )
        ui->sarjaCombo->addItem(sarja);
    // Tyhjää kenttää ei näytetä: asiakas luulisi sen virheeksi
    ui->sarjaLabel->setVisible( !sarja.isEmpty() );
    ui->sarjaCombo->setVisible( !sarja.isEmpty() );
}

void KirjausWg::paivitaSarja(bool kateinen)
{
    sarjaKateinen_ = kateinen;
    const QString sarja = odotettuSarja();
    // Uudelle tositteelle sarja heti; tallennetulle (luonnos, saapunut) vain näyttö,
    // ettei pelkkä avaaminen merkitse tositetta muokatuksi. Sarja kirjoitetaan kirjattaessa (tallenna).
    if( !tosite()->id() )
        tosite()->asetaSarja( sarja );
    naytaSarja( sarja );
}


void KirjausWg::poistaLiite()
{

    if( ui->liiteView->currentIndex().isValid() )
    {
        if( QMessageBox::question(this, tr("Poista liite"),
                                  tr("Poistetaanko liite %1. Poistettua liitettä ei voi palauttaa!").arg( ui->liiteView->currentIndex().data(Qt::DisplayRole).toString()),
                                  QMessageBox::Yes, QMessageBox::Cancel) == QMessageBox::Yes )
        {
            ui->poistaLiiteNappi->setEnabled(false);
            tosite()->liitteet()->poista( ui->liiteView->currentIndex().row() );
        }
    }


}

