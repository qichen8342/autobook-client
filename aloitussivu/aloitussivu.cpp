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

#include <QTabBar>
#include <QFile>
#include <QStringList>
#include <QSqlQuery>
#include <QSslSocket>
#include <QNetworkRequest>

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPushButton>
#include <QIcon>
#include <QSettings>
#include <QFileDialog>
#include <QDesktopServices>

#include "palautedialogi.h"
#include <QListWidget>
#include <QMessageBox>

#include <QRegularExpression>

#include <QDialog>
#include <QDebug>


#include <QSettings>
#include <QSysInfo>

#include "pilvi/paivitysinfo.h"
#include "ui_aboutdialog.h"
#include "ui_muistiinpanot.h"

#include "aloitussivu.h"
#include "debugtrace.h"
#include "db/kirjanpito.h"
#include "versio.h"
#include "pilvi/pilvimodel.h"
#include "sqlite/sqlitemodel.h"

#include "uusikirjanpito/uusivelho.h"
#include "uusikirjanpito/uusipilviikkuna.h"
#include "kitupiikkituonti/vanhatuontidlg.h"
#include "pilvi/pilveensiirto.h"

#include "kirjanpitodelegaatti.h"

#include <QJsonDocument>
#include <QTimer>
#include <QSortFilterProxyModel>

#include "toimisto/tilausikkuna.h"
#include "versio.h"

#include "luotunnusdialogi.h"

#include "kieli/kielet.h"

#include "loginservice.h"
#include "toffeelogin.h"
#include "tervetuloasivu.h"

#include <QStackedWidget>
#include <QLayout>

#include <QSslError>
#include <QClipboard>
#include <QSize>
#include <QApplication>
#include <QFileInfo>

AloitusSivu::AloitusSivu(QWidget *parent) :
    KitupiikkiSivu(parent),
    login_{new LoginService(this)}
{

    ui = new Ui::Aloitus;
    ui->setupUi(this);

    initLoginService();

    // Support tab is hidden per earlier explicit request -- keep the widget
    // and its connections intact (tukitab stays a valid page in tkpilviTab,
    // just not shown) so nothing downstream that references it breaks.
    const int tukiTabIndex = ui->tkpilviTab->indexOf(ui->tukitab);
    if( tukiTabIndex >= 0 )
        // Poistetaan välilehtipalkista kokonaan (sivu jää olemaan): piilotettu välilehti
        // sotki välilehtien leveyslaskennan, jolloin "Pilvi" vieritettiin näkyvistä.
        ui->tkpilviTab->removeTab(tukiTabIndex);
    // 273 px ei riitä kahdelle välilehdelle pitkillä kielillä
    ui->tkpilviTab->setMinimumWidth(330);
    ui->tkpilviTab->setMaximumWidth(330);

    // tietojaNappi used to be hidden (was the "Tietoja"/About button) --
    // re-shown and repurposed per explicit request as the feedback entry
    // point, since there was previously no in-app way for a customer to
    // report a problem (e.g. wrong automatic account classification) with
    // attachments and have it reach info@autobook.fi (palvelin lähettää, vastaanottaja määritetään palvelimella).
    ui->tietojaNappi->setText( tr("Ota yhteyttä"));
    ui->tietojaNappi->setIcon( QIcon(":/pic/panel/mail.svg"));
    ui->tietojaNappi->setToolTip( tr("Lähetä palautetta tai ilmoita ongelmasta"));

    // Storage-location badges are line icons rendered at a fixed pixel size;
    // a plain <pixmap> in the .ui would load the SVG at its native (tiny)
    // size, so they're set here via QIcon instead. Content never changes,
    // only visibility does (see kirjanpitoVaihtui()), so setting it once here is enough.
    ui->paikallinenKuva->setPixmap( QIcon(":/pic/line/laptop.svg").pixmap(32,32) );
    ui->pilviKuva->setPixmap( QIcon(":/pic/line/cloud.svg").pixmap(32,32) );
    ui->procloud->setPixmap( QIcon(":/pic/panel/gem.svg").pixmap(32,32) );
    ui->label_2->setPixmap( QIcon(":/pic/lucide/e-invoice-blue.svg").pixmap(32,32) );
    ui->outboxImage->setPixmap( QIcon(":/pic/panel/mail.svg").pixmap(32,32) );
    ui->label_4->setPixmap( QIcon(":/pic/panel/circle-alert.svg").pixmap(32,32) );

    // These already carry an icon set in the .ui file, but QPushButton's
    // default icon size (16x16) makes them nearly invisible next to the
    // button text -- bump them up so the icons actually read. (The icons
    // themselves used to silently fail to load: pic.qrc had every
    // "panel/*.svg" file registered under the wrong <qresource prefix="/">
    // block instead of prefix="/pic", so ":/pic/panel/*.svg" -- the path
    // used everywhere in code and .ui files -- didn't resolve to anything.
    // Fixed in pic.qrc; nothing to work around here anymore.)
    for( QPushButton* nappi : { ui->kitupiikkituontiNappi, ui->varmistaNappi, ui->poistaNappi,
                                 ui->uusiNappi, ui->muistiinpanotNappi } ) {
        nappi->setIconSize(QSize(18, 18));
    }

    // Native welcome page (TervetuloaSivu) replaces the old HTML "tervetuloa"
    // content shown in ui->selain when no book is open -- stacked in place of
    // ui->selain so the rest of the layout (tilikausiCombo, tkpilviTab etc.)
    // is untouched.
    {
        // ui->selain sits inside ui->verticalLayout_2, a sub-layout nested via
        // addLayout() into an outer layout -- it is NOT the direct layout of
        // any widget, so ui->selain->parentWidget()->layout() (the widget's
        // top-level layout) never contains it and indexOf() silently returns
        // -1. Must operate on the named nested layout itself.
        QBoxLayout* selainLayout = ui->verticalLayout_2;
        const int selainIndeksi = selainLayout ? selainLayout->indexOf(ui->selain) : -1;
        if( selainLayout && selainIndeksi >= 0 ) {
            QLayoutItem* vanhaKohta = selainLayout->takeAt(selainIndeksi);
            delete vanhaKohta;

            selainStack_ = new QStackedWidget(this);
            tervetuloaSivu_ = new TervetuloaSivu(selainStack_);
            selainStack_->addWidget(tervetuloaSivu_);
            selainStack_->addWidget(ui->selain);

            selainLayout->insertWidget(selainIndeksi, selainStack_);
        }
    }

    connect( ui->uusiNappi, &QPushButton::clicked, this, &AloitusSivu::uusiTietokanta);
    connect( ui->avaaNappi, &QPushButton::clicked, this, &AloitusSivu::avaaTietokanta);
    connect( ui->kitupiikkituontiNappi, &QPushButton::clicked, this, &AloitusSivu::tuoKitupiikista);
    connect( ui->tietojaNappi, &QPushButton::clicked, this, &AloitusSivu::avaaPalaute);
    connect(ui->varmistaNappi, &QPushButton::clicked, this, &AloitusSivu::varmuuskopioi);
    connect(ui->muistiinpanotNappi, &QPushButton::clicked, this, &AloitusSivu::muistiinpanot);
    connect(ui->poistaNappi, &QPushButton::clicked, this, &AloitusSivu::poistaListalta);

    connect( ui->tilikausiCombo, &QComboBox::currentTextChanged, this, &AloitusSivu::haeSaldot);
    connect( ui->tilikausiCombo, &QComboBox::currentTextChanged, this, &AloitusSivu::haeKpInfo);
    connect( ui->selain, SIGNAL(anchorClicked(QUrl)), this, SLOT(linkki(QUrl)));

    connect( kp(), SIGNAL(tietokantaVaihtui()), this, SLOT(kirjanpitoVaihtui()));
    connect( kp()->asetukset(), &AsetusModel::asetusMuuttui, this, &AloitusSivu::kirjanpitoVaihtui);
    connect( Kielet::instanssi(), &Kielet::kieliVaihtui, this, &AloitusSivu::haeSaldot );

    connect( kp()->pilvi(), &PilviModel::kirjauduttu, this, &AloitusSivu::kirjauduttu);
    // Tilausrivi seuraa avointa kirjanpitoa: päivitetään heti kirjanpidon vaihtuessa
    connect( kp(), &Kirjanpito::tietokantaVaihtui, this, [this]() {
        if( kp()->pilvi()->kayttaja().id())
            kirjauduttu(kp()->pilvi()->kayttaja());
    });
    connect( kp()->pilvi(), &PilviModel::avaaminenPaattyi, this, [this] (bool) { setOpeningUi(false); });
    connect( ui->logoutButton, &QPushButton::clicked, this, &AloitusSivu::pilviLogout );
    connect( ui->rekisteroiButton, &QPushButton::clicked, this, [] {
        LuoTunnusDialogi dialogi;
        dialogi.exec();
    });

    connect( ui->viimeisetView, &QListView::clicked, this, &AloitusSivu::avaaViimeisin);
    connect( ui->pilviView, &QListView::clicked, this, &AloitusSivu::avaaPilviListasta);
    connect( kp()->pilvi(), &PilviModel::poistoEpaonnistui, this, &AloitusSivu::pilviPoistoEpaonnistui);


    connect( ui->tilausButton, &QPushButton::clicked, this,
             [this] () { TilausIkkuna::avaa(window()); });

    connect( ui->kopioiPilveenNappi, &QPushButton::clicked, this, &AloitusSivu::siirraPilveen);
    connect( ui->pilviPoistaButton, &QPushButton::clicked, this, &AloitusSivu::poistaPilvesta);

    connect( kp(), &Kirjanpito::logoMuuttui, this, &AloitusSivu::logoMuuttui);


    QSortFilterProxyModel* sqliteproxy = new QSortFilterProxyModel(this);
    sqliteproxy->setSourceModel( kp()->sqlite());
    ui->viimeisetView->setModel( sqliteproxy );
    sqliteproxy->setSortRole(Qt::DisplayRole);
    sqliteproxy->setSortCaseSensitivity(Qt::CaseInsensitive);

    pilviProxy_ = new QSortFilterProxyModel(this);
    pilviProxy_->setSortRole(Qt::DisplayRole);
    pilviProxy_->setSortCaseSensitivity(Qt::CaseInsensitive);
    pilviProxy_->setSortLocaleAware(true);
    pilviProxy_->setFilterCaseSensitivity(Qt::CaseInsensitive);
    pilviProxy_->setFilterRole(Qt::DisplayRole);
    pilviProxy_->setSourceModel( kp()->pilvi() );

    connect( ui->pilviSuodin, &QLineEdit::textChanged, pilviProxy_, &QSortFilterProxyModel::setFilterFixedString);
    connect( kp()->pilvi(), &PilviModel::modelReset, this, [this] { this->pilviProxy_->sort(0);});
    connect( kp()->pilvi(), &PilviModel::modelReset, this, &AloitusSivu::yritaAutomaattinenAvaus);
    // No fixed-delay timer here: the fallback attempt (local book, or
    // nothing) instead fires from siirrySivulle() the first time this
    // page is actually shown, so it only runs once the page's own UI
    // (including the local-books view built above) has finished loading
    // rather than racing an arbitrary guess at how long that takes.

    ui->pilviView->setModel( pilviProxy_ );

    ui->pilviView->setItemDelegate(new KirjanpitoDelegaatti(this, true));
    ui->vaaraSalasana->setVisible(false);
    ui->palvelinvirheLabel->setVisible(false);

    const int viimeIndeksi = kp()->settings()->value("TietokonePilviValilehti").toInt();
    if( viimeIndeksi == TIETOKONE_TAB)
        ui->tkpilviTab->setCurrentIndex(TIETOKONE_TAB);
    else
        ui->tkpilviTab->setCurrentIndex(PILVI_TAB);

    ui->inboxFrame->setVisible(false);
    ui->inboxFrame->installEventFilter(this);
    ui->outboxFrame->setVisible(false);
    ui->outboxFrame->installEventFilter(this);
    ui->tilioimattaFrame->setVisible(false);
    ui->tilioimattaFrame->installEventFilter(this);

    if( kp()->pilvi()->kayttaja()) {
        kirjauduttu( kp()->pilvi()->kayttaja() );
    } else if( kp()->settings()->contains("AuthKey")) {
        ui->pilviPino->setCurrentIndex(SISAANTULO);
        qApp->processEvents();
        QTimer::singleShot(500, login_, &LoginService::keyLogin );
    }

}

AloitusSivu::~AloitusSivu()
{
    kp()->settings()->setValue("TietokonePilviValilehti", ui->tkpilviTab->currentIndex() );
    delete ui;
}


void AloitusSivu::siirrySivulle()
{
    // Tilausrivi näyttää avoimen kirjanpidon tilauksen: päivitetään, kun
    // sivulle palataan (kirjanpito on voinut vaihtua)
    if( kp()->pilvi()->kayttaja().id())
        kirjauduttu(kp()->pilvi()->kayttaja());

    if( ui->tilikausiCombo->currentIndex() < 0)
        ui->tilikausiCombo->setCurrentIndex( kp()->tilikaudet()->indeksiPaivalle( QDate::currentDate() ) );
    if( ui->tilikausiCombo->currentIndex() < 0)
        ui->tilikausiCombo->setCurrentIndex( ui->tilikausiCombo->count()-1 );

    if( !sivulla )
    {
        connect( kp(), &Kirjanpito::kirjanpitoaMuokattu, this, &AloitusSivu::haeSaldot);
        sivulla = true;
        // First time this page is actually shown, its own views (local
        // recent-books list included) are guaranteed built -- the right
        // moment to try the cloud-preferred/local-fallback auto-open,
        // rather than guessing with a fixed delay. If the cloud list is
        // still loading, the modelReset-triggered call above handles
        // that once it lands (automaattinenAvausYritetty_ makes this
        // idempotent either way).
        yritaAutomaattinenAvaus();
    }

    // Päivitetään aloitussivua
    if( kp()->yhteysModel() )
    {
        haeSaldot();
        haeKpInfo();
    } else {
        if( selainStack_ ) selainStack_->setCurrentWidget(tervetuloaSivu_);
        if( tervetuloaSivu_ ) tervetuloaSivu_->paivitaKieli();
        ui->selain->paivita();
    }
    ui->muistiinpanotNappi->setEnabled( kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::ASETUKSET) );
}


bool AloitusSivu::poistuSivulta(int /* minne */)
{
    disconnect( kp(), &Kirjanpito::kirjanpitoaMuokattu, this, &AloitusSivu::haeSaldot);
    sivulla = false;
    return true;
}

void AloitusSivu::yritaAutomaattinenAvaus()
{
    if( automaattinenAvausYritetty_ )
        return;
    if( qApp->property("deferredCloudOpenPending").toBool() ) {
        automaattinenAvausYritetty_ = true;
        return;
    }
    if( kp()->yhteysModel() )
    {
        // A book is already open (e.g. this fired from the cloud list's
        // modelReset well after the user had already opened something
        // locally) -- nothing to do, and don't block a later legitimate
        // attempt by marking this done.
        return;
    }

    // A logged-in cloud user's list may still be loading the first time
    // this runs (from siirrySivulle(), right as the page is shown) --
    // wait for the modelReset that follows instead of jumping straight
    // to the local fallback and losing "cloud preferred" priority. Not
    // logged in at all is not a pending state, though: go straight to
    // the local fallback below.
    if( pilviProxy_->rowCount() == 0 && kp()->pilvi()->kayttaja().id() )
        return;

    automaattinenAvausYritetty_ = true;

    if( pilviProxy_->rowCount() > 0 )
    {
        const int pilviId = pilviProxy_->index(0,0).data(PilviModel::IdRooli).toInt();
        kp()->pilvi()->avaaPilvesta( pilviId );
        return;
    }

    QAbstractItemModel* sqliteModel = ui->viimeisetView->model();
    if( sqliteModel && sqliteModel->rowCount() > 0 )
    {
        const QString polku = sqliteModel->index(0,0).data(SQLiteModel::PolkuRooli).toString();
        if( !polku.isEmpty() && QFileInfo::exists(polku) )
            kp()->sqlite()->avaaTiedosto( polku );
        return;
    }

    // Neither cloud nor local has a book to open -- this is a normal
    // state (new install, fresh user), not an error, so it's left as
    // silent: siirrySivulle()/kirjanpitoVaihtui() already show the
    // welcome page whenever no book is open.
}

void AloitusSivu::kirjanpitoVaihtui()
{

    bool avoinna = kp()->yhteysModel();

    ui->nimiLabel->setVisible(avoinna && !kp()->asetukset()->onko("LogossaNimi") );
    ui->tilikausiCombo->setVisible(avoinna );
    ui->logoLabel->setVisible( avoinna && !kp()->logo().isNull());
    ui->varmistaNappi->setEnabled(avoinna && qobject_cast<SQLiteModel*>(kp()->yhteysModel()) );
    ui->muistiinpanotNappi->setEnabled(avoinna);
    ui->poistaNappi->setEnabled( avoinna && qobject_cast<SQLiteModel*>(kp()->yhteysModel()));
    ui->pilviPoistaButton->setVisible( avoinna &&
                                       qobject_cast<PilviModel*>(kp()->yhteysModel()) &&
                                       kp()->pilvi()->onkoOikeutta(PilviModel::OMISTAJA) );
    // Easy to misclick when no cloud book is actually open yet (the button
    // otherwise sits right in the cloud-list panel from first login onward).
    ui->tilausButton->setVisible( avoinna && qobject_cast<PilviModel*>(kp()->yhteysModel()) );

    if( avoinna )
    {
        // Kirjanpito avattu
        ui->nimiLabel->setText( kp()->asetukset()->asetus(AsetusModel::OrganisaatioNimi));

        ui->tilikausiCombo->setModel( kp()->tilikaudet() );
        ui->tilikausiCombo->setModelColumn( 0 );

        // Valitaan nykyinen tilikausi
        // Pohjalle kuitenkin viimeinen tilikausi, jotta joku on aina valittuna
        ui->tilikausiCombo->setCurrentIndex( kp()->tilikaudet()->rowCount(QModelIndex()) - 1 );

        for(int i=0; i < kp()->tilikaudet()->rowCount(QModelIndex());i++)
        {
            Tilikausi kausi = kp()->tilikaudet()->tilikausiIndeksilla(i);
            if( kausi.alkaa() <= kp()->paivamaara() && kausi.paattyy() >= kp()->paivamaara())
            {
                ui->tilikausiCombo->setCurrentIndex(i);
                break;
            }
        }        
    } else {
        ui->inboxFrame->hide();
        ui->outboxFrame->hide();
        ui->tilioimattaFrame->hide();        
    }

    if( !kp()->asetukset()->asetus(AsetusModel::Tilikartta).isEmpty() )
        kp()->settings()->setValue("Tilikartta", kp()->asetukset()->asetus(AsetusModel::Tilikartta));

    bool pilvessa = qobject_cast<PilviModel*>( kp()->yhteysModel() );
    bool paikallinen = qobject_cast<SQLiteModel*>(kp()->yhteysModel());
    bool procloud = pilvessa && kp()->pilvi()->pilvi().planId() >= AvattuPilvi::PROPILVI ;

    ui->paikallinenKuva->setVisible(paikallinen);
    ui->pilviKuva->setVisible( pilvessa && !procloud);
    ui->procloud->setVisible( procloud );
    ui->kopioiPilveenNappi->setVisible(paikallinen && kp()->pilvi()->kayttaja() && kp()->pilvi()->kayttaja().moodi() == PilviKayttaja::NORMAALI);
    if( selainStack_ ) selainStack_->setCurrentWidget(avoinna ? static_cast<QWidget*>(ui->selain) : static_cast<QWidget*>(tervetuloaSivu_));
    if( !avoinna && tervetuloaSivu_ ) tervetuloaSivu_->paivitaKieli();
    ui->selain->paivita();
}

void AloitusSivu::linkki(const QUrl &linkki)
{
    if( linkki.scheme() == "ohje")
    {
        kp()->ohje( linkki.path() );
    }
    else if( linkki.scheme() == "selaa")
    {
        Tilikausi kausi = kp()->tilikaudet()->tilikausiIndeksilla( ui->tilikausiCombo->currentIndex() );
        QString tiliteksti = linkki.fileName();
        emit selaus( tiliteksti.toInt(), kausi );
    }
    else if( linkki.scheme() == "ktp")
    {
        QString toiminto = linkki.path().mid(1);

        if( toiminto == "uusi")
            uusiTietokanta();
        else
            emit ktpkasky(toiminto);
    }
    else if( linkki.scheme().startsWith("http"))
    {        
        Kirjanpito::avaaUrl( linkki );
    }
    else if( linkki.scheme() == "close") {
        const QString id = linkki.path();
        if( id.startsWith(QStringLiteral("piilota:alv:"))) {
            // Paikallisesti laskettu muistutus: kuitataan näytetyt kaudet
            // kirjanpidon asetuksiin, ei palvelimen ilmoituksiin
            QStringList piilotetut = kp()->asetukset()->lista(QStringLiteral("AloitusPiilotetutAlv"));
            for(const QString& avain : id.mid(12).split(',', Qt::SkipEmptyParts))
                if( !piilotetut.contains(avain))
                    piilotetut.append(avain);
            kp()->asetukset()->aseta(QStringLiteral("AloitusPiilotetutAlv"), piilotetut);
            ui->selain->paivita();
        } else if( !id.isEmpty() ) {
            kp()->pilvi()->poistaNotify(id);
            KpKysely* kysely = kp()->pilvi()->loginKysely(QString("/notifications/%1").arg(id), KpKysely::DELETE);
            kysely->kysy();
            ui->selain->paivita();
        }
    }
}

void AloitusSivu::setOpeningUi(bool opening)
{
    opening_ = opening;

    ui->avaaNappi->setEnabled(!opening);
    ui->uusiNappi->setEnabled(!opening);
    ui->pilviView->setEnabled(!opening);
    ui->viimeisetView->setEnabled(!opening);
    ui->kitupiikkituontiNappi->setEnabled(!opening);
    ui->kopioiPilveenNappi->setEnabled(!opening);
    ui->pilviPoistaButton->setEnabled(!opening);
}

void AloitusSivu::uusiTietokanta()
{
    if( opening_ )
        return;

    // Sama velho molemmille; välilehti ratkaisee vain tallennuspaikan:
    // "Paikalliset" (0) -> omalle koneelle, "Palvelin" (1) -> pilveen
    // (POST /clouds). "Oma kone vai pilvi" -aloitussivu ohitetaan.
    const bool palvelimelle = ui->tkpilviTab->currentIndex() == 1;

    // KYTKIN: pilvikirjanpidon luontitapa.
    //   false (testattu --test-cloud-create-full) = asiakasohjelman
    //         velho + POST /clouds
    //   true  (käytössä, testattu --test-cloud-create-web) = pilven
    //         /clouds/new-book -verkkolomake
    // Jos toinen tapa rikkoutuu, vaihdetaan tämä ja käännetään uudelleen.
    constexpr bool PILVI_LUONTI_VERKKOLOMAKKEELLA = true;
    if( palvelimelle ) {
        if( PILVI_LUONTI_VERKKOLOMAKKEELLA ) {
            UusiPilviIkkuna lomake( window() );
            connect( &lomake, &UusiPilviIkkuna::cloudCreated, this, [] (int cloudId) {
                kp()->pilvi()->paivitaLista(cloudId);
            });
            lomake.exec();
            return;
        }
    }

    UusiVelho velho( parentWidget() );
    velho.asetaPilveen(palvelimelle);
    velho.setStartId( palvelimelle ? UusiVelho::HARJOITUS : UusiVelho::VARMISTA );
    const int tulos = velho.exec();
    if( tulos == UusiVelho::PILVI_TULOS ) {
        // Pilvikirjanpito luodaan pilven verkkolomakkeella omassa ikkunassaan
        UusiPilviIkkuna lomake( window() );
        connect( &lomake, &UusiPilviIkkuna::cloudCreated, this, [] (int cloudId) {
            kp()->pilvi()->paivitaLista(cloudId);
        });
        lomake.exec();
        return;
    }
    if( tulos ) {
        setOpeningUi(true);
        if( velho.field("pilveen").toBool()) {
            // Pilvipuoli on asynkroninen: UI vapautuu vasta PilviModel::avaaminenPaattyi-signaalista
            kp()->pilvi()->uusiPilvi(velho.data());
            return;
        }
        if(kp()->sqlite()->uusiKirjanpito(velho.polku(), velho.data())) {
            kp()->sqlite()->avaaTiedosto(velho.polku());
        }
        setOpeningUi(false);
    }
}

void AloitusSivu::avaaTietokanta()
{
    if( opening_ )
        return;

    QString polku = QFileDialog::getOpenFileName(this, "Avaa kirjanpito",
                                                 QDir::homePath(),"Kirjanpito (*.abk *.kitsas)");   // .kitsas = vanhat tiedostot
    if( !polku.isEmpty()) {
        setOpeningUi(true);
        kp()->sqlite()->avaaTiedosto( polku );
        setOpeningUi(false);
    }
}

void AloitusSivu::avaaViimeisin(const QModelIndex &index)
{
    if( opening_ )
        return;

    setOpeningUi(true);
    kp()->sqlite()->avaaTiedosto( index.data(SQLiteModel::PolkuRooli).toString() );
    setOpeningUi(false);
}

void AloitusSivu::avaaPilviListasta(const QModelIndex &index)
{
    if( opening_ )
        return;

    setOpeningUi(true);
    // Pilvipuoli on asynkroninen: UI vapautuu vasta PilviModel::avaaminenPaattyi-signaalista
    kp()->pilvi()->avaaPilvesta( index.data(PilviModel::IdRooli).toInt() );
}

void AloitusSivu::tuoKitupiikista()
{
    VanhatuontiDlg dlg(this);
    dlg.exec();
}

void AloitusSivu::abouttiarallaa()
{
    Ui::AboutDlg aboutUi;
    QDialog aboutDlg;
    aboutUi.setupUi( &aboutDlg);
    connect( aboutUi.aboutQtNappi, &QPushButton::clicked, qApp, &QApplication::aboutQt);

    QString versioteksti = QString("<b>Versio %1</b><br>Käännetty %2")
            .arg( qApp->applicationVersion(), PaivitysInfo::buildDate().toString("dd.MM.yyyy"));

    QString kooste(KITSAS_BUILD);
    if( !kooste.isEmpty())
        versioteksti.append("<br>Kooste " + kooste);

    aboutUi.versioLabel->setText(versioteksti);    

    aboutDlg.exec();
}

void AloitusSivu::avaaPalaute()
{
    PalauteDialogi dlg(this);
    dlg.exec();
}

void AloitusSivu::varmuuskopioi()
{
    QString tiedosto = kp()->sqlite()->tiedostopolku();
    bool onnistui = false;

    // Suljetaan tiedostoyhteys, jotta saadaan varmasti varmuuskopioitua kaikki
    const QString& asetusAvain = kp()->asetukset()->asetus(AsetusModel::UID) + "/varmistuspolku";
    const QString varmuushakemisto = kp()->settings()->value( asetusAvain, QDir::homePath()).toString();

    kp()->sqlite()->sulje();

    QFileInfo info(tiedosto);

    QString polku = QString("%1/%2-%3.abk")
            .arg(varmuushakemisto)
            .arg(info.baseName())
            .arg( QDate::currentDate().toString("yyMMdd"));

    QString tiedostoon = QFileDialog::getSaveFileName(this, tr("Varmuuskopioi kirjanpito"), polku, tr("Kirjanpito (*.abk)") );


    if( tiedostoon == tiedosto)
    {
        QMessageBox::critical(this, tr("Virhe"), tr("Tiedostoa ei saa kopioida itsensä päälle!"));
        tiedostoon.clear();
    }

    if( QFile::exists(tiedostoon))
        QFile::remove(tiedostoon);

    if( !tiedostoon.isEmpty() )
    {
        QFile kirjanpito( tiedosto);
        if( kirjanpito.copy(tiedostoon) ) {
            QMessageBox::information(this, kp()->asetukset()->asetus(AsetusModel::OrganisaatioNimi), tr("Kirjanpidon varmuuskopiointi onnistui."));
            onnistui = true;
        } else {
            QMessageBox::critical(this, tr("Virhe"), tr("Tiedoston varmuuskopiointi epäonnistui."));
        }
    }
    // Avataan tiedosto uudestaan
    kp()->sqlite()->avaaTiedosto(tiedosto);
    if( onnistui ) {
        QFileInfo varmuusinfo(tiedostoon);
        kp()->settings()->setValue( asetusAvain, varmuusinfo.absolutePath() );
        kp()->asetukset()->aseta("Varmuuskopioitu", QDateTime::currentDateTime().toString(Qt::ISODate));
    }
}

void AloitusSivu::muistiinpanot()
{
    QDialog dlg(this);
    Ui::Muistiinpanot mui;
    mui.setupUi(&dlg);

    mui.editori->setPlainText( kp()->asetukset()->asetus(AsetusModel::Muistiinpanot) );
    if( dlg.exec() == QDialog::Accepted )
        kp()->asetukset()->aseta(AsetusModel::Muistiinpanot, mui.editori->toPlainText());

    ui->selain->paivita();
}

void AloitusSivu::poistaListalta()
{

    if( QMessageBox::question(this, tr("Poista kirjanpito luettelosta"),
                              tr("Haluatko poistaa tämän kirjanpidon viimeisten kirjanpitojen luettelosta?\n"
                                 "Kirjanpitoa ei poisteta levyltä."),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;

    kp()->sqlite()->poistaListalta( kp()->sqlite()->tiedostopolku() );
}

void AloitusSivu::poistaPilvesta()
{
    // Poistettavuuden (vain harjoituskirjanpito) tarkastaa palvelin omista
    // tiedoistaan; paikallinen asetus voi olla lataamatta tai vanhentunut.
    // Nimi pilvilistasta, jotta käyttäjä näkee varmasti mitä on poistamassa.
    const QString nimi = kp()->pilvi()->pilvi().nimi().isEmpty()
            ? kp()->asetukset()->nimi() : kp()->pilvi()->pilvi().nimi();
    if( QMessageBox::question(this, tr("Kirjanpidon poistaminen"),
                              tr("Haluatko todella poistaa tämän kirjanpidon %1 pysyvästi?").arg(nimi),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    kp()->pilvi()->poistaNykyinenPilvi();
}

void AloitusSivu::pilviPoistoEpaonnistui(const QString &virhe)
{
    // Palvelimen virheteksti voi tulla koodilla etuliitettynä
    // ("201 only practice clouds may be deleted"): tunnistetaan sisällöstä,
    // jotta käyttäjä näkee käännetyn selityksen eikä englanninkielistä raakatekstiä
    if( virhe.contains(QStringLiteral("only practice clouds may be deleted")) ||
        virhe.contains(QStringLiteral("only_practice_clouds_may_be_deleted"))) {
        QMessageBox::critical(this, tr("Kirjanpidon poistaminen"),
                              tr("Turvallisuussyistä voit poistaa vain harjoittelutilassa olevan kirjanpidon.\n\n"
                                 "Poistaaksesi tämän kirjanpidon sinun pitää ensin asettaa Asetukset/Perusvalinnat-sivulla "
                                 "määritys Harjoituskirjanpito."));
    } else if( virhe.contains(QStringLiteral("forbidden"))) {
        QMessageBox::critical(this, tr("Kirjanpidon poistaminen"),
                              tr("Sinulla ei ole oikeutta poistaa tätä kirjanpitoa."));
    } else {
        // Pelkkä palvelimen koodi (esim. book_delete_failed): ei raakaa koodia
        static const QRegularExpression pelkkaKoodi(QStringLiteral("^[A-Za-z0-9_.]+$"));
        const QString syy = pelkkaKoodi.match(virhe.trimmed()).hasMatch()
                ? Kielet::jarjestelmaIlmoitus(virhe) : virhe;
        QMessageBox::critical(this, tr("Kirjanpidon poistaminen"),
                              tr("Kirjanpidon poistaminen epäonnistui (%1).").arg(syy));
    }
}

void AloitusSivu::kpInfoSaapuu(QVariant *data)
{
    QVariantMap map = data ? data->toMap() : QVariantMap();

    ui->inboxFrame->setVisible(true);
    ui->inboxCount->setText( QString::number(map.value("tyolista").toInt()) );

    ui->outboxFrame->setVisible( map.value("lahetettavia").toInt());
    ui->outboxCount->setText( map.value("lahetettavia").toString());

    ui->tilioimattaFrame->setVisible( map.value("tilioimatta").toInt() );
    ui->tilioimattaCount->setText( map.value("tilioimatta").toString());

    ui->selain->asetaTilioimatta( map.value("tilioimatta").toInt() );
    ui->selain->asetaVerkkolaskuVirheita( map.value("verkkolaskuvirheita").toInt() );

}


bool AloitusSivu::eventFilter(QObject *target, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress && target == ui->inboxFrame) {
        emit ktpkasky("inbox");
        return true;
    } else if (event->type() == QEvent::MouseButtonPress && target == ui->outboxFrame) {
        emit ktpkasky("outbox");
        return true;
    } else if( event->type() == QEvent::MouseButtonPress && target == ui->tilioimattaFrame ) {
        emit ktpkasky("huomio");
        return true;
    }
    return false;
}


void AloitusSivu::kirjauduttu(const PilviKayttaja& kayttaja)
{    
    ui->salaEdit->clear();

    if( !kayttaja.id() && kayttaja.moodi() == PilviKayttaja::NORMAALI) {
        ui->pilviPino->setCurrentIndex(KIRJAUDU);        
        return;
    }

    ui->pilviPino->setCurrentIndex(LISTA);
    ui->kayttajaLabel->setText( kayttaja.nimi() );

    ui->planLabel->setStyleSheet("");

    if( kayttaja.suljettu() ) {
        switch (kayttaja.suljettu()) {
            case PilviKayttaja::MAKSAMATON:
                ui->planLabel->setText(tr("Käyttö estetty maksamattomien tilausmaksujen takia"));
                break;
            case PilviKayttaja::EHTOJEN_VASTAINEN:
                ui->planLabel->setText(tr("Käyttö estetty käyttösääntöjen vastaisen toiminnan takia"));
                break;
            case PilviKayttaja::KAYTTAJAN_PYYNNOSTA:
                ui->planLabel->setText(tr("Käyttäjätunnus suljettu tilapäisesti käyttäjän pyynnöstä"));
                break;
        default:
            ui->planLabel->setText(tr("Käyttäjätunnus suljettu"));
        }
        ui->planLabel->setStyleSheet("color: red; font-weight: bold;");
    } else if( kp()->pilvi()->pilvi()) {
        // AutoBookissa tilaus on kirjanpitokohtainen: kun pilvikirjanpito on
        // auki, näytetään vain sen tilaus -- ei koskaan käyttäjätunnuksen
        // omaa ("Free") tilausta, joka ei kerro tästä kirjanpidosta mitään
        const AvattuPilvi pilvi = kp()->pilvi()->pilvi();
        if( pilvi.planName().isEmpty())
            ui->planLabel->setText(tr("Ei tilausta"));
        else if( pilvi.planValidUntil().isValid())
            ui->planLabel->setText(tr("%1, voimassa %2 saakka").arg(pilvi.planName(), pilvi.planValidUntil().toString("dd.MM.yyyy")));
        else
            ui->planLabel->setText(pilvi.planName());
    } else if( kayttaja.planId()) {
        ui->planLabel->setText( kayttaja.planName() );
    } else if( kayttaja.trialPeriod().isValid()) {
        ui->planLabel->setText(tr("Kokeilujakso %1 saakka").arg( kayttaja.trialPeriod().toString("dd.MM.yyyy") ));
    } else {
        ui->planLabel->clear();
    }


    bool naytaNormaalit = kayttaja.moodi() == PilviKayttaja::NORMAALI || kayttaja.planId();

    ui->tilausButton->setVisible( naytaNormaalit && qobject_cast<PilviModel*>(kp()->yhteysModel()) );
    ui->uusiNappi->setVisible( naytaNormaalit );
    ui->tkpilviTab->setTabVisible(TIETOKONE_TAB, naytaNormaalit || kp()->sqlite()->rowCount());

    // Lyhyet tekstit: painikkeet ovat rinnakkain samalla rivillä
    ui->tilausButton->setText( tr("Tilaus") );
    ui->logoutButton->setText( tr("Ulos") );

    ui->pilviSuodin->clear();
    ui->etsiIcon->setVisible( kp()->pilvi()->rowCount() > 10 );
    ui->pilviSuodin->setVisible( kp()->pilvi()->rowCount() > 10 );

}

void AloitusSivu::loginVirhe()
{
    ui->pilviPino->setCurrentIndex(KIRJAUDU);
    ui->vaaraSalasana->setVisible(!ui->salaEdit->text().isEmpty());
    ui->salaEdit->clear();
}


void AloitusSivu::pilviLogout()
{
    ui->salaEdit->clear();
    kp()->pilvi()->kirjauduUlos();
    ui->vaaraSalasana->hide();

    // Toffee-moodissa ulos kirjauduttaessa annetaan heti uusi kirjautumisikkuna
    if( kp()->pilvi()->kayttaja().moodi() == PilviKayttaja::PRO) {
        ToffeeLogin dlg(this);
        dlg.exec();
    } else {
        ui->pilviPino->setCurrentIndex(KIRJAUDU);
    }
}

void AloitusSivu::logoMuuttui()
{
    if( kp()->logo().isNull() )
        ui->logoLabel->hide();
    else {
        double skaala = (1.0 * kp()->logo().width() ) / kp()->logo().height();
        ui->logoLabel->setPixmap( QPixmap::fromImage( kp()->logo().scaled( qRound( 64 * skaala),64,Qt::KeepAspectRatio) ) );
        ui->logoLabel->show();
    }
}

void AloitusSivu::haeSaldot()
{
    ui->selain->haSaldot( ui->tilikausiCombo->currentData(TilikausiModel::PaattyyRooli).toDate() );
}

void AloitusSivu::haeKpInfo()
{
    KpKysely* kysely = kpk("/info");
    if( kysely ) {
        // Tiliöimättömät lasketaan valitulta tilikaudelta, kuten selaus näyttää ne
        const QDate alkaa = ui->tilikausiCombo->currentData(TilikausiModel::AlkaaRooli).toDate();
        const QDate paattyy = ui->tilikausiCombo->currentData(TilikausiModel::PaattyyRooli).toDate();
        if( alkaa.isValid() && paattyy.isValid()) {
            kysely->lisaaAttribuutti("alkupvm", alkaa);
            kysely->lisaaAttribuutti("loppupvm", paattyy);
        }
        connect( kysely, &KpKysely::vastaus, this, &AloitusSivu::kpInfoSaapuu);
        connect( kysely, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
            qWarning() << "AloitusSivu: kirjanpidon info-haku epäonnistui" << koodi << selitys;
        });
        kysely->kysy();
    }
}

void AloitusSivu::siirraPilveen()
{
    PilveenSiirto *siirtoDlg = new PilveenSiirto();
    siirtoDlg->exec();
}


void AloitusSivu::initLoginService()
{
    login_->registerWidgets( ui->emailEdit, ui->salaEdit,
                             ui->palvelinvirheLabel, ui->muistaCheck,
                            ui->loginButton, ui->salasanaButton, ui->salaLabel
                            );

}

void AloitusSivu::changeEvent(QEvent* e)
{
    KitupiikkiSivu::changeEvent(e);
    if (e->type() == QEvent::LanguageChange) {
        // 重新翻译UI文本
        ui->retranslateUi(this);
        // retranslateUi palauttaa .ui-tiedoston tekstin "Tietoja"; painike on yhteydenotto
        ui->tietojaNappi->setText( tr("Ota yhteyttä"));
        ui->tietojaNappi->setToolTip( tr("Lähetä palautetta tai ilmoita ongelmasta"));
        if( tervetuloaSivu_ ) tervetuloaSivu_->paivitaKieli();

        // 重新设置 tilikausiCombo 模型列标题
        if (ui->tilikausiCombo && ui->tilikausiCombo->model()) {
            emit ui->tilikausiCombo->model()->headerDataChanged(Qt::Horizontal, 0, ui->tilikausiCombo->model()->columnCount() - 1);
        }

        // 重新加载 tilikausiCombo 当前选项显示文本
        if (ui->tilikausiCombo->currentIndex() >= 0) {
            ui->tilikausiCombo->setCurrentIndex(ui->tilikausiCombo->currentIndex());
        }

        // Re-apply the tab labels explicitly -- retranslateUi() above already
        // does this correctly, but do it again defensively. Must go through
        // context "Aloitus" (this .ui form's class, where the .ts translation
        // entries actually live), not this class's own tr() -- AloitusSivu::tr()
        // resolves to context "AloitusSivu", which has no matching entry, so
        // it was silently falling back to raw Finnish and overwriting the
        // correct translation retranslateUi() had just set.
        ui->tkpilviTab->setTabText(0, QCoreApplication::translate("Aloitus", "Tietokone"));
        ui->tkpilviTab->setTabText(1, QCoreApplication::translate("Aloitus", "Pilvi"));
        // Välilehtien leveys jäi edellisen kielen mukaiseksi (teksti katkesi molemmista
        // päistä): pakotetaan välilehtipalkki laskemaan koot uudelleen.
        ui->tkpilviTab->tabBar()->setIconSize(ui->tkpilviTab->tabBar()->iconSize());
        ui->tkpilviTab->tabBar()->updateGeometry();
        ui->tkpilviTab->updateGeometry();

        // 按钮文字重新翻译
        ui->tilausButton->setText(kp()->pilvi()->kayttaja().planId()
                                  ? tr("Tilaukseni") : tr("Tee tilaus"));

        // retranslateUi() 会把用户名/套餐标签重置为 "TextLabel"，已登录时重新填充
        if( ui->pilviPino->currentIndex() == LISTA )
            kirjauduttu( kp()->pilvi()->kayttaja() );
    }
}
