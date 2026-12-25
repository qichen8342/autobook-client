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

#include <QDesktopServices>
#include <QUrl>
#include <QMessageBox>
#include <QInputDialog>
#include <QLabel>
#include <QDebug>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QDateTime>
#include <QStandardItemModel>
#include <QScrollArea>
#include <QTimer>
#include <functional>

#include "alvsivu.h"
#include "alvkausimuutos.h"
#include "ui_arvonlisavero.h"
#include "db/kirjanpito.h"

#include "alvilmoitusdialog.h"
#include "alvlaskelma.h"
#include <QShortcut>
#include <QKeySequence>

#include "naytin/naytinikkuna.h"
#include "tools/ohjeikkuna.h"

#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"
#include "kieli/kielet.h"
#include <QJsonDocument>

#include "alvilmoitustenmodel.h"
#include "alvkaudet.h"
#include "eumyyntiyhteenvetodialogi.h"
#include "verovarmennetila.h"
#include "db/kpkysely.h"
#include "db/tilimodel.h"
#include "model/euro.h"
#include <utility>

AlvSivu::AlvSivu() :
    ui(new Ui::AlvSivu)
{
    ui->setupUi(this);

    connect( kp()->alvIlmoitukset()->kaudet(), &AlvKaudet::haettu, this, &AlvSivu::paivitaKaudet);

    ui->ilmoituksetView->setModel( kp()->alvIlmoitukset() );
    ui->ilmoituksetView->setSelectionMode(QAbstractItemView::SingleSelection);
    ui->ilmoituksetView->setSelectionBehavior(QAbstractItemView::SelectRows);

    connect(ui->alkaaEdit, &QDateEdit::dateChanged, this, &AlvSivu::paivitaLoppu);
    connect(ui->paattyyEdit, &QDateEdit::dateChanged, this, &AlvSivu::paivitaErapaiva);
    // Mallin päivitys näyttää tiedot uudelleen, mutta ei käynnistä uutta
    // latausta (muuten lataus -> modelReset -> lataus jatkuisi loputtomiin).
    connect( kp()->alvIlmoitukset(), &AlvIlmoitustenModel::modelReset, this, [this] {
        mallistaPaivitys_ = true;
        siirrySivulle();
        mallistaPaivitys_ = false;
        paivitaPoikkeavat();
        paivitaVeroRistiriidat();
        valitseTallennettu();
    });

    connect( ui->tilitaNappi, SIGNAL(clicked(bool)), this, SLOT(ilmoita()));
    // Ohje: alv-ilmoituksen laatiminen (kaudet, tavallinen ilmoitus, linkki nollailmoitukseen)
    OhjeIkkuna::lisaaOhjeNappi( ui->tilitaNappi, QStringLiteral("kirjaus/alv-ilmoitus#ilmoitus"));
    connect( ui->tilitysNappi, SIGNAL(clicked(bool)), this, SLOT(naytaIlmoitus()));
    // "Näytä tilitys" -nappi piilotetaan: rivin kaksoisnapsautus tekee saman.
    // F9-pikanäppäin säilytetään erillisenä oikotienä, koska piilotetun napin
    // oma pikanäppäin ei laukea.
    ui->tilitysNappi->setVisible(false);
    QShortcut* naytaOikotie = new QShortcut(QKeySequence(Qt::Key_F9), this);
    connect( naytaOikotie, &QShortcut::activated, this, [this]() {
        if( ui->ilmoituksetView->currentIndex().isValid())
            naytaIlmoitus();
    });
    // Rivin kaksoisnapsautus näyttää ilmoituksen laskelman
    connect( ui->ilmoituksetView, &QAbstractItemView::doubleClicked, this, [this](const QModelIndex& index) {
        if( index.isValid() && index.column() != AlvIlmoitustenModel::VEROTARKISTUS)
            naytaIlmoitus();
    });
    // Verohallinnon tiedot -sarakkeen napsautus avaa Verohallinnon tiedoista
    // muodostetun ilmoituksen PDF:n, kun Verohallinnolla on kauden ilmoitus
    connect( ui->ilmoituksetView, &QAbstractItemView::clicked, this, [this](const QModelIndex& index) {
        if( index.isValid() && index.column() == AlvIlmoitustenModel::VEROTARKISTUS)
            naytaVeronIlmoitusPdf(index);
    });
    connect(ui->ilmoituksetView->selectionModel(), SIGNAL(currentRowChanged(QModelIndex,QModelIndex)), this, SLOT(riviValittu()));
    connect( ui->poistaTilitysNappi, &QPushButton::clicked, this, &AlvSivu::poistaIlmoitus);
    connect( ui->sahkoinenNappi, &QPushButton::clicked, this, &AlvSivu::laheteSahkoisesti);

    // Lähetetyn kauden korjaus: kausi avataan korjattavaksi, tositteet
    // korjataan ja lähetetään korvaava ilmoitus (tai korjaus perutaan).
    aloitaKorjausNappi_ = new QPushButton(QIcon(":/pic/lucide/pencil.svg"), tr("Aloita korjaus"), this);
    peruKorjausNappi_ = new QPushButton(QIcon(":/pic/lucide/x.svg"), tr("Peru korjaus"), this);
    const int poistoIndeksi = ui->horizontalLayout_3->indexOf(ui->poistaTilitysNappi);
    ui->horizontalLayout_3->insertWidget(poistoIndeksi + 1, aloitaKorjausNappi_);
    ui->horizontalLayout_3->insertWidget(poistoIndeksi + 2, peruKorjausNappi_);
    connect( aloitaKorjausNappi_, &QPushButton::clicked, this, &AlvSivu::aloitaKorjaus);
    connect( peruKorjausNappi_, &QPushButton::clicked, this, &AlvSivu::peruKorjaus);

    // Palvelin tarkistaa ilmoitukset automaattisesti vasta 3 päivän kuluttua
    // lähetyksestä; "Tarkista nyt" vertaa valitun ilmoituksen heti.
    veroTarkistusNappi_ = new QPushButton(QIcon(":/pic/lucide/refresh-cw.svg"), tr("Tarkista Verohallinnosta"), this);
    veroTarkistusNappi_->setEnabled(false);
    ui->horizontalLayout_3->insertWidget(poistoIndeksi + 3, veroTarkistusNappi_);
    connect( veroTarkistusNappi_, &QPushButton::clicked, this, &AlvSivu::tarkistaVerohallinnosta);

    // Jaettu VeroVarmenneTila-olio (ks. AlvIlmoitustenModel::varmenneTila())
    // päivittyy vain kun joku kutsuu sen paivita()-metodia -- tälle sivulle
    // asti jäätiin aiemmin näkemättä tuloksia lainkaan, jos käyttäjä ei ollut
    // vielä poikennut Asetukset-sivun Vero-välilehdellä samassa istunnossa.
    // Kun tulos saapuu, kirjoitetaan napit ja "Ilmoituksen tila" -sarake
    // uusiksi tuoreilla tiedoilla.
    connect( kp()->alvIlmoitukset()->varmenneTila(), &VeroVarmenneTila::paivitetty, this, &AlvSivu::riviValittu);

    connect( ui->kaudelleCombo, &QComboBox::currentTextChanged, this, &AlvSivu::kausiValittu);

    connect( ui->yhteenvetoButton, &QPushButton::clicked, this, &AlvSivu::yhteenvetoIlmoitus);

    // Kausivalinta pystysuunnassa keskelle samalle linjalle eräpäivän ja
    // painikkeen kanssa (QFormLayout jäi muuten ryhmän yläreunaan)
    ui->horizontalLayout_2->setAlignment(ui->formLayout, Qt::AlignVCenter);
    ui->horizontalLayout_2->setAlignment(ui->formLayout_2, Qt::AlignVCenter);

    // Ilmoitusten määräpäivät (palvelimen /alv/eu "deadlines", valmiiksi
    // käännetyt lauseet) sivun alaosaan: ilmoitustaulukon alle, painikerivin yläpuolelle.
    // (Aiemmin yritettiin lisätä yhteenvetoryhmän viereen, mutta ryhmä on sisäkkäisessä
    // asettelussa, joten indexOf palautti -1 ja label jäi irralleen vasempaan yläkulmaan.)
    maaraajatLabel_ = new QLabel(this);
    maaraajatLabel_->setWordWrap(true);
    maaraajatLabel_->setTextFormat(Qt::RichText);
    maaraajatLabel_->hide();
    ui->verticalLayout_3->insertWidget( ui->verticalLayout_3->count() - 1, maaraajatLabel_ );

    connect( kp()->alvIlmoitukset(), &AlvIlmoitustenModel::kirjaamattomatPaivitetty,
             this, &AlvSivu::paivitaKirjaamattomat);
    connect( kp()->alvIlmoitukset(), &AlvIlmoitustenModel::veroCheckPaivitetty,
             this, &AlvSivu::paivitaVeroRistiriidat);
    // Kirjanpidon vaihtuessa edellisen kirjanpidon muistutukset pois heti
    // (ettei "Merkitse käsitellyksi" poista uuden kirjanpidon samaa kuukautta)
    connect( kp(), &Kirjanpito::tietokantaVaihtui, this, [this] {
        ++korjausHaku_;
        naytaKorjausehdotukset(QVariantList());
    });
}

AlvSivu::~AlvSivu()
{
    delete ui;
}

void AlvSivu::changeEvent(QEvent *event)
{
    KitupiikkiSivu::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        const QVariant currentPeriod = ui->kaudelleCombo->currentData();
        ui->retranslateUi(this);
        // Koodissa luodut painikkeet eivät kuulu .ui:hin, joten retranslateUi
        // ei käännä niitä: muuten kielen vaihdon jälkeen jäivät edelliselle kielelle
        aloitaKorjausNappi_->setText(tr("Aloita korjaus"));
        peruKorjausNappi_->setText(tr("Peru korjaus"));
        if( !veroTarkistusKaynnissa_)
            veroTarkistusNappi_->setText(tr("Tarkista Verohallinnosta"));
        paivitaKaudet();
        if( currentPeriod.isValid() ) {
            const int index = ui->kaudelleCombo->findData(currentPeriod);
            if( index >= 0 ) {
                ui->kaudelleCombo->setCurrentIndex(index);
            }
        }
        kausiValittu();
        riviValittu();
        if( !yhteenvetoIlmoitus_.isEmpty() ) {
            QVariant data = yhteenvetoIlmoitus_;
            yhteenvetoTiedotSaapuu(&data);
        } else {
            paivitaErapaiva();
        }
    }
}

void AlvSivu::siirrySivulle()
{
    // Odottava verokauden muutos käyttöön, kun sen voimaantulopäivä on tullut
    if( kp()->asetukset() )
        AlvKausiMuutos::sovellaOdottava(kp()->asetukset(), QDate::currentDate());
    alustaa_ = true;
    riviValittu();      // Jotta napit harmaantuvat

    // Haetaan ilmoitukset tuoreina, jotta putken tuomat myöhäiset laskut
    // näkyvät poikkeavina kausina. Vain kun sivulle oikeasti siirrytään,
    // ei silloin kun mallin päivitys kutsuu tätä.
    if( !mallistaPaivitys_ ) {
        kp()->alvIlmoitukset()->lataa();
        haeKorjausehdotukset();
    }

    ui->alkaaEdit->setDate( kp()->alvIlmoitukset()->viimeinenIlmoitus().addDays(1) );
    paivitaLoppu();

    // Päivämäärät kapeiksi, Verohallinnon tiedot -sarakkeelle eniten tilaa
    // (siinä näkyvät myös poikkeavat kentät, kun ylälaidan bannerit poistettiin)
    {
        const int w = ui->ilmoituksetView->viewport()->width();
        QHeaderView* h = ui->ilmoituksetView->horizontalHeader();
        h->resizeSection(AlvIlmoitustenModel::ALKAA, w * 10 / 100);
        h->resizeSection(AlvIlmoitustenModel::PAATTYY, w * 10 / 100);
        h->resizeSection(AlvIlmoitustenModel::ERAPVM, w * 10 / 100);
        h->resizeSection(AlvIlmoitustenModel::VERO, w * 12 / 100);
        h->resizeSection(AlvIlmoitustenModel::TILA, w * 22 / 100);
        h->setStretchLastSection(true);
    }

    ui->sahkoinenNappi->setVisible( kp()->pilvi() && kp()->pilvi()->pilvi() );

    // Haetaan tuore varmenteen tila aina kun tälle sivulle tullaan (sama
    // periaate kuin veromaaritys.cpp:ssä) -- muuten "Ilmoituksen tila"
    // -sarake ja sähköisen lähetyksen nappi voivat jäädä pysyvästi
    // näyttämään "ei käytössä", vaikka varmenne olisikin kunnossa, koska
    // kukaan ei ole vielä kutsunut paivita()-metodia tässä istunnossa.
    // Not from a model reset: the refresh fetches the periods, which resets
    // the model again (endless loop)
    if( !mallistaPaivitys_ && kp()->pilvi() && kp()->pilvi()->pilvi() )
        kp()->alvIlmoitukset()->varmenneTila()->paivita();

    paivitaKaudet();

    ui->yhteenvetoGroup->hide();
    pyydaYhteenvetoTiedot();

    alustaa_ = false;

}


void AlvSivu::paivitaLoppu()
{
    QDate alkupvm = ui->alkaaEdit->date();
    int kaudenPituus = kp()->asetukset()->luku(AsetusModel::AlvKausi);
    // ALV-kauden pituuden pitää olla 1 (kuukausi), 3 (neljännesvuosi) tai
    // 12 (vuosi). Jos asetusta ei ole vielä tallennettu tai se on muuten
    // virheellinen, kaudenPituus voi olla 0, jolloin alla oleva lasku
    // tuottaisi päättymispäivän, joka on ennen alkamispäivää. Käytetään
    // silloin oletuksena kuukautta, jotta käyttäjälle ei näytetä mieletöntä
    // päivämääräväliä.
    if( kaudenPituus != 1 && kaudenPituus != 3 && kaudenPituus != 12 )
        kaudenPituus = 1;

    if( alkupvm.day() != 1)
        ui->alkaaEdit->setDate(QDate(alkupvm.year(), alkupvm.month(), 1));
    else
        ui->paattyyEdit->setDate( alkupvm.addMonths( kaudenPituus ).addDays(-1)  );
}

void AlvSivu::paivitaErapaiva()
{
    QDate loppupvm = ui->paattyyEdit->date();
    if( !kp()->onkoAlvVelvollinen(loppupvm))
        ui->erapaivaLabel->setText(tr("Ei alv-velvollinen"));
    else if( loppupvm.day() != loppupvm.daysInMonth()) {
        ui->paattyyEdit->setDate(QDate( loppupvm.year(), loppupvm.month(), loppupvm.daysInMonth()));
    } else {
        QDate erapaiva = kp()->alvIlmoitukset()->erapaiva(loppupvm);

        ui->erapaivaLabel->setText( erapaiva.toString("dd.MM.yyyy") );

        if( kp()->paivamaara().daysTo( erapaiva) < 1)
            ui->erapaivaLabel->setStyleSheet("color: red;");
        else if( kp()->paivamaara().daysTo( erapaiva) < 6)
            ui->erapaivaLabel->setStyleSheet("color: yellow;");
        else
            ui->erapaivaLabel->setStyleSheet("color: palette(text);");
    }
    const bool onLukittu = loppupvm <= kp()->tilitpaatetty();
    const bool onIlmoitettu = kp()->alvIlmoitukset()->onkoIlmoitettu(loppupvm) ||
                              kp()->alvIlmoitukset()->onkoIlmoitettu(ui->alkaaEdit->date());
    const bool eiVelvollinen = !kp()->onkoAlvVelvollinen(loppupvm);

    ui->tilitaNappi->setEnabled( !onLukittu && !onIlmoitettu && !eiVelvollinen );

    if( onLukittu )
        ui->tilitaNappi->setToolTip( tr("Valittu ajanjakso on jo lukitun tilikauden sisällä, eikä sille voi enää tehdä uutta alv-ilmoitusta.") );
    else if( onIlmoitettu )
        ui->tilitaNappi->setToolTip( tr("Valitulta ajanjaksolta on jo annettu alv-ilmoitus. Valitse toinen ajanjakso.") );
    else if( eiVelvollinen )
        ui->tilitaNappi->setToolTip( tr("Kirjanpito ei ole valittuna ajanjaksona arvonlisäverovelvollinen.") );
    else
        ui->tilitaNappi->setToolTip( QString() );
}

void AlvSivu::ilmoita()
{
    avaaIlmoitus(false, QString(), 0);
}

void AlvSivu::avaaIlmoitus(bool lahetys, const QString& korjausKoodi, int korvattavaTositeId)
{
    AlvIlmoitusDialog *dlg = new AlvIlmoitusDialog(this);
    dlg->asetaLahetys(lahetys, korjausKoodi);
    AlvLaskelma *laskelma = new AlvLaskelma(dlg, Kielet::instanssi()->nykyinen());

    connect(laskelma, &AlvLaskelma::valmis, dlg, &AlvIlmoitusDialog::naytaLaskelma);
    connect(laskelma, &AlvLaskelma::tallennettu, this, &AlvSivu::siirrySivulle);
    // Uusi laskelma valitaan listasta heti kun se näkyy siellä. Malli
    // ladataan kahdesti (/alv ja /alv/history), joten kohde pidetään hetken.
    const QDate laskelmanKausi = ui->paattyyEdit->date();
    connect(laskelma, &AlvLaskelma::tallennettu, this, [this, laskelmanKausi] {
        valittavaKausi_ = laskelmanKausi;
        valitseTallennettu();
        QTimer::singleShot(8000, this, [this, laskelmanKausi] {
            if( valittavaKausi_ == laskelmanKausi ) valittavaKausi_ = QDate();
        });
    });

    // Onko korvattava ilmoitus jo lähetetty Verohallintoon?
    bool korvattavaLahetetty = false;
    QDate korvattavanKausi;
    for(int i=0; korvattavaTositeId && i < kp()->alvIlmoitukset()->rowCount(); i++) {
        const QModelIndex rivi = kp()->alvIlmoitukset()->index(i, 0);
        if( rivi.data(AlvIlmoitustenModel::TositeIdRooli).toInt() == korvattavaTositeId) {
            korvattavaLahetetty = rivi.data(AlvIlmoitustenModel::LahetettyRooli).toBool();
            korvattavanKausi = rivi.data(AlvIlmoitustenModel::PaattyyRooli).toDate();
        }
    }
    // Vaikka valittu rivi olisi pelkkä laskelma, kauden aiempi lähetetty
    // ilmoitus on Verohallinnossa voimassa: kirjataan vain erotus, ettei
    // alv kirjaudu kahteen kertaan.
    // Myös uusi laskelma ("Laadi alv-ilmoitus") korjattavaksi avatulle,
    // jo lähetetylle kaudelle tallentuu erotuksena -- muuten koko kauden
    // vero kirjautuisi toiseen kertaan.
    if( !korvattavanKausi.isValid() && kp()->alvIlmoitukset()->kaudellaLahetetty(ui->paattyyEdit->date()))
        korvattavanKausi = ui->paattyyEdit->date();
    if( korvattavanKausi.isValid() && kp()->alvIlmoitukset()->kaudellaLahetetty(korvattavanKausi))
        korvattavaLahetetty = true;

    if( korvattavaLahetetty ) {
        // Lähetetyn kauden korjaus: alkuperäinen ja aiemmat korjaukset jäävät
        // kirjanpitoon, ja korjauksesta kirjataan vain erotustosite
        laskelma->asetaKorjattavat( kp()->alvIlmoitukset()->kaudenTositteet( korvattavanKausi ) );
    } else if( korvattavaTositeId )
        // Uusi ilmoitus korvaa saman kauden aiemman paikallisen laskelman,
        // joka poistetaan vasta kun uusi on onnistuneesti tallennettu
        connect(laskelma, &AlvLaskelma::tallennettu, this, [this, korvattavaTositeId] {
            poistaTosite(korvattavaTositeId);
        });
    connect(laskelma, &AlvLaskelma::laskuVirhe, this, [dlg](const QString& selitys) {
        // Without this, a failed query during laske() would leave dlg
        // (already constructed, not yet shown) silently stuck: valmis()
        // never fires, so it never appears and never gets cleaned up.
        QMessageBox::critical(dlg, tr("Arvonlisäverolaskelman laatiminen epäonnistui"), selitys);
        dlg->deleteLater();
    });

    laskelma->laske(ui->alkaaEdit->date(), ui->paattyyEdit->date());

}

void AlvSivu::naytaIlmoitus()
{
    // Ilmoitus on tositteen ensimmäinen liite
    int tositeId = kp()->alvIlmoitukset()->data( ui->ilmoituksetView->selectionModel()->currentIndex() , AlvIlmoitustenModel::TositeIdRooli ).toInt();
    if( !tositeId )
        return;     // filed elsewhere: no AutoBook calculation to show

    NaytinIkkuna::naytaLiite(tositeId, "alv");

}


void AlvSivu::poistaIlmoitus()
{
    const QModelIndex index = ui->ilmoituksetView->selectionModel()->currentIndex();
    int tositeId = kp()->alvIlmoitukset()->data( index, AlvIlmoitustenModel::TositeIdRooli ).toInt();

    // Erotellaan paikallinen luonnos siitä, että verottaja on jo käsitellyt
    // tämän kauden ilmoituksen (AlvKausi::KASITELTY/KASITTELYSSA) -- poistetun
    // paikallisen tositteen poistaminen ei perutu verottajalla tehtyä
    // ilmoitusta, joten tässä tapauksessa varoitetaan selvemmin, jotta
    // käyttäjä ei luule poistavansa vain tekemätöntä luonnosta.
    const QDate loppupvm = index.data(AlvIlmoitustenModel::PaattyyRooli).toDate();
    const AlvKausi kausi = kp()->alvIlmoitukset()->kaudet()->kausi(loppupvm);
    const bool jaKasitelty = kausi.tila() == AlvKausi::KASITELTY || kausi.tila() == AlvKausi::KASITTELYSSA;

    const QString kysymys = jaKasitelty
        ? tr("Verottaja on jo käsitellyt tämän kauden ilmoituksen!\n\n"
             "Tämä poistaa vain paikallisen tallenteen AutoBookista -- itse "
             "ilmoitusta verottajalla ei peruta eikä muuteta millään tavalla. "
             "Poistamisen jälkeen sinun on laadittava korjaava ilmoitus, jos "
             "tietoja pitää muuttaa.\n\n"
             "Haluatko todellakin poistaa paikallisen tallenteen?")
        : tr("Haluatko todellakin poistaa valitun alv-ilmoituksen?\n"
             "Poistamisen jälkeen sinun on laadittava uusi alv-ilmoitus.");

    if( QMessageBox::question(this, tr("Alv-ilmoituksen poistaminen"), kysymys,
                              QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes   )
    {
        poistaTosite(tositeId);
    }
}

void AlvSivu::poistaTosite(int tositeId)
{
    KpKysely *kysely = kpk(QString("/tositteet/%1").arg(tositeId), KpKysely::DELETE);
    connect( kysely, &KpKysely::vastaus, kp()->alvIlmoitukset(), &AlvIlmoitustenModel::lataa);
    connect( kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
        QMessageBox::critical(this, tr("Ilmoituksen poistaminen epäonnistui"), tr("%1 %2").arg(koodi).arg(selitys));
    });
    kysely->kysy();
}

void AlvSivu::valitseTallennettu()
{
    if( !valittavaKausi_.isValid() )
        return;
    // Kauden uusin rivi (suurin tositetunnus) = juuri tallennettu laskelma
    AlvIlmoitustenModel* malli = kp()->alvIlmoitukset();
    QModelIndex paras;
    int parasId = -1;
    for( int r = 0; r < malli->rowCount(); r++) {
        const QModelIndex ind = malli->index(r, 0);
        if( ind.data(AlvIlmoitustenModel::PaattyyRooli).toDate() != valittavaKausi_ ) continue;
        const int id = ind.data(AlvIlmoitustenModel::TositeIdRooli).toInt();
        if( id > parasId ) { parasId = id; paras = ind; }
    }
    if( !paras.isValid() )
        return;
    ui->ilmoituksetView->selectionModel()->setCurrentIndex(paras,
        QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    ui->ilmoituksetView->scrollTo(paras);
    riviValittu();
}

void AlvSivu::riviValittu()
{
    QModelIndex index = ui->ilmoituksetView->selectionModel()->currentIndex();

    // Row for a period filed elsewhere (no AutoBook calculation): only the
    // Tax Administration check applies
    if( index.isValid() && !index.data(AlvIlmoitustenModel::TositeIdRooli).toInt()) {
        ui->tilitysNappi->setEnabled(false);
        ui->poistaTilitysNappi->setEnabled(false);
        ui->poistaTilitysNappi->setToolTip(QString());
        ui->sahkoinenNappi->setEnabled(false);
        aloitaKorjausNappi_->setEnabled(false);
        peruKorjausNappi_->setEnabled(false);
        if( !veroTarkistusKaynnissa_)
            veroTarkistusNappi_->setEnabled(true);
        ui->sahkoinenVirheLabel->setText(tr("Tällä kaudella ei ole AutoBookissa laskelmaa. Valitse kausi yllä ja tee laskelma."));
        ui->sahkoinenVirheLabel->setVisible(true);
        return;
    }

    ui->tilitysNappi->setEnabled( index.isValid() );
    // Verohallintoon lähetettyä ilmoitusta ei poisteta (palvelin palauttaa 409
    // alv_return_filed), vaan muutokset tehdään korjausilmoituksella
    const bool lahetetty = index.isValid() && index.data(AlvIlmoitustenModel::LahetettyRooli).toBool();
    ui->poistaTilitysNappi->setEnabled( index.isValid() && !lahetetty &&
                                        index.data(AlvIlmoitustenModel::PaattyyRooli).toDate() > kp()->tilitpaatetty() );
    ui->poistaTilitysNappi->setToolTip( lahetetty
        ? tr("Verohallintoon lähetettyä ilmoitusta ei voi poistaa. Tee tarvittaessa korjausilmoitus.")
        : QString() );

    QDate pvm = index.data(AlvIlmoitustenModel::PaattyyRooli).toDate();
    AlvKausi kausi = kp()->alvIlmoitukset()->kaudet()->kausi(pvm);
    bool voiIlmoittaa = kausi.tila() == AlvKausi::PUUTTUVA || kausi.tila() == AlvKausi::EIKAUTTA;
    bool jaKasitelty = kausi.tila() == AlvKausi::KASITELTY || kausi.tila() == AlvKausi::KASITTELYSSA;

    bool voikoMuodostaa = index.isValid() &&
                          voikoMuodostaaIlmoituksen(index.data(AlvIlmoitustenModel::MapRooli).toMap());

    // Sähköinen lähetys (uusi tai korvaava ilmoitus) vaatii, että verottajan
    // varmenne on kunnossa -- sama ehto kuin AlvIlmoitusDialog::naytaLaskelma()
    // "Gate A".
    VeroVarmenneTila* varmenne = kp()->alvIlmoitukset()->varmenneTila();
    bool varmenneKaytossa = kp()->alvIlmoitukset()->kaudet()->alvIlmoitusKaytossa() ||
                            ( varmenne && varmenne->isValid() );
    bool onkoHarjoitus = kp()->onkoHarjoitus();

    // Korvattua (myöhemmän korjauksen syrjäyttämää) riviä ei enää muokata --
    // käyttäjän pitää valita kauden viimeisin rivi, jos haluaa korjata.
    bool korvattu = index.isValid() && index.data(AlvIlmoitustenModel::KorvattuRooli).toBool();

    bool sahkoinenKaytossa = voikoMuodostaa && !onkoHarjoitus && varmenneKaytossa && !korvattu &&
                             ( jaKasitelty || voiIlmoittaa );

    ui->sahkoinenNappi->setEnabled( sahkoinenKaytossa );

    // Korjauksen voi aloittaa vain kauden viimeisimmälle Verohallintoon
    // lähetetylle ilmoitukselle; pelkän laskelman voi edelleen poistaa.
    const bool korjattavana = index.isValid() && index.data(AlvIlmoitustenModel::KorjattavanaRooli).toBool();
    // Myös muualla (esim. OmaVerossa) ilmoitetulle kaudelle, jonka palvelimen
    // kausivertailu (period_check) havaitsi poikkeavan kirjanpidosta: veroCheck
    // annetaan vain kauden uusimmalle laskelmalle, joten korvattu on poissuljettu.
    const bool muuallaPoikkeava = index.isValid() && !lahetetty &&
            index.data(AlvIlmoitustenModel::VeroCheckRooli).toMap().value("status").toString() == QStringLiteral("mismatch");
    aloitaKorjausNappi_->setEnabled( ( lahetetty || muuallaPoikkeava ) && !korvattu && !korjattavana &&
                                     index.data(AlvIlmoitustenModel::PaattyyRooli).toDate() > kp()->tilitpaatetty() );
    peruKorjausNappi_->setEnabled( korjattavana );
    // Vain lähetetylle, voimassa olevalle ilmoitukselle (korvattu = superseded)
    if( !veroTarkistusKaynnissa_)
        veroTarkistusNappi_->setEnabled( index.isValid() && !korvattu &&
            ( index.data(AlvIlmoitustenModel::FilingIdRooli).toInt() > 0 || !lahetetty ) &&
            index.data(AlvIlmoitustenModel::VeroCheckRooli).toMap().value("status").toString() != QStringLiteral("superseded"));
    aloitaKorjausNappi_->setToolTip( tr("Avaa kauden tositteet muokattaviksi. Korjaukset lähetetään korvaavalla ilmoituksella.") );
    peruKorjausNappi_->setToolTip( tr("Lukitsee kauden uudelleen ilman korvaavaa ilmoitusta. Onnistuu vain, jos tositteita ei ole muutettu.") );

    QString virhe;
    if( index.isValid() && !sahkoinenKaytossa ) {
        if( korvattu )
            virhe = tr("Tämä ilmoitus on korvattu myöhemmällä korjauksella. Valitse kauden viimeisin rivi.");
        else if( !voikoMuodostaa )
            virhe = tr("Tätä kautta ei voi lähettää sähköisesti verottajalle.");
        else if( onkoHarjoitus )
            virhe = tr("Harjoitustililtä ei voi lähettää ilmoituksia sähköisesti.");
        else {
            const QString ohje = varmenne ? varmenne->information().trimmed() : QString();
            virhe = ohje.isEmpty() ? tr("Verohallinnon varmenne ja valtuutus ei ole käytössä.") : ohje;
        }
    }
    ui->sahkoinenVirheLabel->setText(virhe);
    ui->sahkoinenVirheLabel->setVisible( !virhe.isEmpty() );
}

void AlvSivu::aloitaKorjaus()
{
    const QModelIndex index = ui->ilmoituksetView->selectionModel()->currentIndex();
    const int tositeId = index.data(AlvIlmoitustenModel::TositeIdRooli).toInt();
    if( !tositeId )
        return;
    const QDate alkaa = index.data(AlvIlmoitustenModel::AlkaaRooli).toDate();
    const QDate paattyy = index.data(AlvIlmoitustenModel::PaattyyRooli).toDate();

    if( QMessageBox::question(this, tr("Aloita korjaus"),
            tr("Kauden %1 - %2 tositteet avataan muokattaviksi.\n\n"
               "Verohallinnolle lähetetty ilmoitus pysyy voimassa, kunnes lähetät korvaavan ilmoituksen. "
               "Kun olet korjannut tositteet, valitse tämä rivi ja lähetä korvaava ilmoitus sähköisesti.\n\n"
               "Jos et muuta tositteita, voit perua korjauksen, jolloin kausi lukitaan uudelleen.\n\n"
               "Avataanko kausi korjattavaksi?")
                .arg(alkaa.toString("dd.MM.yyyy"), paattyy.toString("dd.MM.yyyy")),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes )
        return;

    KpKysely* kysely = kpk(QString("/alv/%1/korjaus").arg(tositeId), KpKysely::POST);
    if( !kysely )
        return;
    connect( kysely, &KpKysely::vastaus, kp()->alvIlmoitukset(), &AlvIlmoitustenModel::lataa);
    connect( kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant vastaus) {
        const QString virhekoodi = vastaus.toMap().value("code").toString();
        QString teksti;
        if( virhekoodi == QStringLiteral("alv_return_not_latest") )
            teksti = tr("Kaudelle on jo tehty myöhempi ilmoitus. Valitse kauden viimeisin rivi.");
        else if( virhekoodi == QStringLiteral("alv_correction_open") )
            teksti = tr("Kausi on jo avattu korjattavaksi.");
        else if( virhekoodi == QStringLiteral("alv_no_vero_mismatch") )
            teksti = tr("Korjauksen voi aloittaa vain, jos kauden uusin laskelma poikkeaa Verohallinnon tiedoista.");
        else if( !vastaus.toMap().value("detail").toString().isEmpty() )
            teksti = vastaus.toMap().value("detail").toString();    // palvelimen käännös
        else
            teksti = tr("%1 %2").arg(koodi).arg(selitys);
        QMessageBox::critical(this, tr("Korjauksen aloittaminen epäonnistui"), teksti);
        kp()->alvIlmoitukset()->lataa();
    });
    kysely->kysy();
}

void AlvSivu::tarkistaVerohallinnosta()
{
    const QModelIndex index = ui->ilmoituksetView->selectionModel()->currentIndex();
    const int filingId = index.data(AlvIlmoitustenModel::FilingIdRooli).toInt();
    // AutoBookista lähettämätön kausi: palvelimen kausivertailu
    const bool kausivertailu = !filingId && index.isValid() &&
            !index.data(AlvIlmoitustenModel::LahetettyRooli).toBool();
    const QDate paattyy = index.data(AlvIlmoitustenModel::PaattyyRooli).toDate();
    if( ( !filingId && !kausivertailu ) || veroTarkistusKaynnissa_)
        return;

    KpKysely* kysely = kausivertailu
        ? kpk(QString("/alv/period/%1/vero-check").arg(paattyy.toString("yyyy-MM-dd")), KpKysely::POST)
        : kpk(QString("/alv/history/%1/vero-check").arg(filingId), KpKysely::POST);
    if( !kysely )
        return;

    // Palvelin kysyy Verohallinnolta kahdesti, kumpikin enintään ~20 s
    veroTarkistusKaynnissa_ = true;
    veroTarkistusNappi_->setEnabled(false);
    veroTarkistusNappi_->setText(tr("Tarkistetaan…"));
    auto valmis = [this] {
        veroTarkistusKaynnissa_ = false;
        veroTarkistusNappi_->setText(tr("Tarkista Verohallinnosta"));
        riviValittu();
    };

    connect( kysely, &KpKysely::vastaus, this, [this, filingId, kausivertailu, paattyy, valmis](QVariant* data) {
        const QVariantMap check = data->toMap().value("veroCheck").toMap();
        if( kausivertailu) {
            // null = kaudella ei ole laskelmaa tai se on jo lähetetty AutoBookista
            if( check.isEmpty())
                QMessageBox::information(this, tr("Tarkista Verohallinnosta"),
                                         tr("Tätä kautta ei voitu verrata Verohallinnon tietoihin."));
            else
                kp()->alvIlmoitukset()->asetaKausiVeroCheck(paattyy, check);
        } else if( !check.isEmpty()) {
            kp()->alvIlmoitukset()->asetaVeroCheck(filingId, check);
        }
        valmis();
    });
    connect( kysely, &KpKysely::virhe, this, [this, valmis](int koodi, const QString& selitys, QVariant) {
        valmis();
        QMessageBox::warning(this, tr("Tarkistus epäonnistui"),
                             tr("Ilmoitusta ei voitu verrata Verohallinnon tietoihin: %1 %2").arg(koodi).arg(selitys));
    });
    kysely->kysy();
}

void AlvSivu::peruKorjaus()
{
    const QModelIndex index = ui->ilmoituksetView->selectionModel()->currentIndex();
    const int tositeId = index.data(AlvIlmoitustenModel::TositeIdRooli).toInt();
    if( !tositeId )
        return;

    KpKysely* kysely = kpk(QString("/alv/%1/korjaus").arg(tositeId), KpKysely::DELETE);
    if( !kysely )
        return;
    connect( kysely, &KpKysely::vastaus, kp()->alvIlmoitukset(), &AlvIlmoitustenModel::lataa);
    connect( kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant vastaus) {
        const QVariantMap map = vastaus.toMap();
        QString teksti;
        if( map.value("code").toString() == QStringLiteral("alv_correction_dirty") ) {
            // Palvelin vertaa tositteista laskettua ilmoitusta lähetettyyn
            // (kokonaisina euroina) ja kertoo, mitkä kentät eroavat.
            QStringList kentat;
            for( const QVariant& kentta : map.value("boxes").toList() )
                kentat.append(kentta.toString());
            teksti = tr("Kauden tositteita on muutettu korjauksen aloittamisen jälkeen, joten korjausta ei voi perua. "
                        "Palauta tositteet ennalleen tai lähetä korvaava ilmoitus.");
            if( !kentat.isEmpty() )
                teksti += QStringLiteral("\n\n") + tr("Eroavat kentät: %1").arg(kentat.join(", "));
        } else {
            teksti = tr("%1 %2").arg(koodi).arg(selitys);
        }
        QMessageBox::critical(this, tr("Korjauksen peruminen epäonnistui"), teksti);
    });
    kysely->kysy();
}

bool AlvSivu::voikoMuodostaaIlmoituksen(const QVariantMap &map) const
{
    QDate alkaa = map.value("kausialkaa").toDate();
    QDate loppuu = map.value("kausipaattyy").toDate();
    bool kausiKelvollinen = alkaa.isValid() && loppuu.isValid() &&
                            alkaa.year() == loppuu.year() &&
                            alkaa.day() == 1 && loppuu.day() == loppuu.daysInMonth();

    return kausiKelvollinen &&
            kp()->pilvi() &&
            !kp()->pilvi()->service("ilmoitinkoodi").isEmpty() &&
            !kp()->asetukset()->asetus(AsetusModel::Ytunnus).isEmpty() &&
            ( kp()->pilvi()->tilausvoimassa() ||
              qobject_cast<PilviModel*>(kp()->yhteysModel()));
}

void AlvSivu::laheteSahkoisesti()
{
    QModelIndex index = ui->ilmoituksetView->selectionModel()->currentIndex();
    if( !index.isValid() )
        return;

    const QDate loppupvm = index.data(AlvIlmoitustenModel::PaattyyRooli).toDate();
    const QDate alkupvm = index.data(AlvIlmoitustenModel::AlkaaRooli).toDate();
    AlvKausi kausi = kp()->alvIlmoitukset()->kaudet()->kausi(loppupvm);
    // Oletuksena korjaus, jos Verohallinnolla on jo tämän kauden ilmoitus
    // (myös korjattavana oleva); muuten uusi ilmoitus. Ratkaisee kauden
    // lähetetyt ilmoitukset, ei valitun rivin tila.
    // Kauden voimassa oleva AutoBookista lähetetty ilmoitus, jota Verohallinto
    // ei odotusajan jälkeenkään ole vastaanottanut (veroCheck not_received).
    AlvIlmoitustenModel* ilmoitukset = kp()->alvIlmoitukset();
    int kadonnutFilingId = 0;
    for( int r = 0; r < ilmoitukset->rowCount(); r++) {
        const QModelIndex ind = ilmoitukset->index(r, 0);
        if( ind.data(AlvIlmoitustenModel::PaattyyRooli).toDate() == loppupvm &&
            ind.data(AlvIlmoitustenModel::LahetettyRooli).toBool() &&
            !ind.data(AlvIlmoitustenModel::KorvattuRooli).toBool() &&
            ind.data(AlvIlmoitustenModel::VeroCheckRooli).toMap().value("status").toString() == QStringLiteral("not_received"))
            kadonnutFilingId = ind.data(AlvIlmoitustenModel::FilingIdRooli).toInt();
    }
    // Ennen uudelleenlähetystä tarkistetaan Verohallinnosta vielä kerran
    // reaaliajassa: ilmoitus on voinut juuri ehtiä perille, eikä kautta saa
    // ilmoittaa kahdesti. Palvelin tekee saman tarkistuksen vielä itse.
    if( kadonnutFilingId && !uudelleenlahetysTarkistettu_) {
        if( veroTarkistusKaynnissa_)
            return;
        KpKysely* tarkistus = kpk(QString("/alv/history/%1/vero-check").arg(kadonnutFilingId), KpKysely::POST);
        if( !tarkistus)
            return;
        const int tositeId = index.data(AlvIlmoitustenModel::TositeIdRooli).toInt();
        veroTarkistusKaynnissa_ = true;
        ui->sahkoinenNappi->setEnabled(false);
        connect( tarkistus, &KpKysely::vastaus, this, [this, kadonnutFilingId, tositeId](QVariant* data) {
            veroTarkistusKaynnissa_ = false;
            const QVariantMap check = data->toMap().value("veroCheck").toMap();
            if( !check.isEmpty())
                kp()->alvIlmoitukset()->asetaVeroCheck(kadonnutFilingId, check);
            if( check.value("status").toString() != QStringLiteral("not_received")) {
                riviValittu();
                QMessageBox::information(this, tr("Arvonlisäveroilmoituksen lähettäminen"),
                    tr("Verohallinnolla on nyt tämän kauden ilmoitus, joten sitä ei lähetetä uudelleen.") +
                    ( check.isEmpty() ? QString() : QStringLiteral("\n\n") + check.value("message").toString()));
                return;
            }
            // Valitaan sama rivi uudelleen ja jatketaan lähetykseen
            AlvIlmoitustenModel* malli = kp()->alvIlmoitukset();
            for( int r = 0; r < malli->rowCount(); r++) {
                const QModelIndex ind = malli->index(r, 0);
                if( ind.data(AlvIlmoitustenModel::TositeIdRooli).toInt() == tositeId) {
                    ui->ilmoituksetView->selectionModel()->setCurrentIndex(ind,
                        QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                    break;
                }
            }
            uudelleenlahetysTarkistettu_ = true;
            laheteSahkoisesti();
            uudelleenlahetysTarkistettu_ = false;
        });
        connect( tarkistus, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
            veroTarkistusKaynnissa_ = false;
            riviValittu();
            QMessageBox::warning(this, tr("Arvonlisäveroilmoituksen lähettäminen"),
                tr("Verohallinnon tietoja ei voitu tarkistaa, joten ilmoitusta ei lähetetä uudelleen. "
                   "Yritä myöhemmin uudelleen.") + QStringLiteral("\n\n%1 %2").arg(koodi).arg(selitys));
        });
        tarkistus->kysy();
        return;
    }

    // Kadonnut lähetys: Verohallinnolla ei ole kauden ilmoitusta, joten
    // oletuksena uusi ilmoitus, ei korjaus.
    bool kaudellaLahetetty = !kadonnutFilingId && kp()->alvIlmoitukset()->kaudellaLahetetty(loppupvm);
    // Muualla (esim. OmaVerossa) annettu ilmoitus: palvelimen kausivertailu
    // (period_check) on löytänyt Verohallinnolta kauden ilmoituksen
    // (veroStatus ei Missing/tyhjä), joten tämäkin lähetetään korvaavana.
    if( !kaudellaLahetetty && !kadonnutFilingId) {
        AlvIlmoitustenModel* malli = kp()->alvIlmoitukset();
        for( int r = 0; r < malli->rowCount() && !kaudellaLahetetty; r++) {
            const QModelIndex ind = malli->index(r, 0);
            if( ind.data(AlvIlmoitustenModel::PaattyyRooli).toDate() != loppupvm)
                continue;
            const QString veroStatus = ind.data(AlvIlmoitustenModel::VeroCheckRooli).toMap().value("veroStatus").toString();
            kaudellaLahetetty = !veroStatus.isEmpty() && veroStatus != QStringLiteral("Missing");
        }
    }
    // Kadonneen lähetyksen kaudella kauden tila (lasketaan paikallisesta
    // laskelmasta) ei kerro Verohallinnon tilannetta: reaaliaikainen
    // tarkistus juuri vahvisti, ettei ilmoitusta ole.
    const bool jaKasitelty = !kadonnutFilingId &&
            ( kausi.tila() == AlvKausi::KASITELTY || kausi.tila() == AlvKausi::KASITTELYSSA ||
              kaudellaLahetetty );

    // Ilmoituksen tyyppi: uusi ilmoitus tai korvaava ilmoitus korjauksen syyn
    // kanssa. Verohallinto hyväksyy jo käsitellylle kaudelle vain korvaavan
    // ilmoituksen, joten oletusvalinta tehdään kauden tilan mukaan.
    // Syykoodit ja tekstit samat kuin AlvIlmoitusDialogin korjausCombossa.
    const QList<QPair<QString,QString>> syyt = {
        { "CLC", QCoreApplication::translate("AlvIlmoitusDialog", "Laskuvirhe") },
        { "LGL", QCoreApplication::translate("AlvIlmoitusDialog", "Oikeuskäytännön muutos") },
        { "TXA", QCoreApplication::translate("AlvIlmoitusDialog", "Verotarkastuksessa saatu ohjaus") },
        { "LAW", QCoreApplication::translate("AlvIlmoitusDialog", "Laintulkintavirhe") }
    };
    QStringList vaihtoehdot;
    vaihtoehdot << tr("Uusi ilmoitus");
    for( const auto& syy : syyt )
        vaihtoehdot << tr("Korjaus: %1").arg(syy.second);

    QString kehote = tr("Kausi %1 - %2\nIlmoituksen tyyppi:")
                        .arg(alkupvm.toString("dd.MM.yyyy"), loppupvm.toString("dd.MM.yyyy"));
    // Jo ilmoitetun kauden korjauksesta muistutetaan myöhästymismaksun 45 päivän säännöstä
    if( jaKasitelty || index.data(AlvIlmoitustenModel::LahetettyRooli).toBool())
        kehote = tr("Huom: Jos korjaus annetaan 45 päivän kuluessa alkuperäisestä eräpäivästä, "
                    "myöhästymismaksua ei määrätä. Tämän jälkeen Verohallinto voi määrätä "
                    "myöhästymismaksun.") + QStringLiteral("\n\n") + kehote;

    // Verohallinto hyväksyy korjauksen vain kolmen vuoden kuluessa tilikauden
    // päättymisestä -- pelkkä muistutus, ei estoa, koska paikallinen tieto
    // tilikaudesta ei ole ehdottoman varma.
    const Tilikausi tilikausi = kp()->tilikaudet()->tilikausiPaivalle(loppupvm);
    const QDate tilikaudenPaattyy = tilikausi.paattyy().isValid() ? tilikausi.paattyy() : loppupvm;
    if( tilikaudenPaattyy.isValid() && tilikaudenPaattyy.addYears(3) < QDate::currentDate())
        kehote = tr("Huom: Verohallinto hyväksyy korjauksen yleensä vain kolmen vuoden kuluessa "
                    "tilikauden päättymisestä. Tämä tilikausi päättyi %1.")
                    .arg(tilikaudenPaattyy.toString("dd.MM.yyyy")) + QStringLiteral("\n\n") + kehote;

    QInputDialog kysely(this);
    kysely.setWindowTitle(tr("Arvonlisäveroilmoituksen lähettäminen"));
    kysely.setLabelText(kehote);
    kysely.setComboBoxItems(vaihtoehdot);
    kysely.setComboBoxEditable(false);
    kysely.setTextValue(vaihtoehdot.value(kaudellaLahetetty ? 1 : 0));
    // Pitkä huomautus rivittyy eikä levennä dialogia
    for(QLabel* label : kysely.findChildren<QLabel*>())
        label->setWordWrap(true);
    kysely.setMinimumWidth(420);
    if( kysely.exec() != QDialog::Accepted )
        return;
    const QString valinta = kysely.textValue();
    const int valittu = vaihtoehdot.indexOf(valinta);
    const bool korjaus = valittu > 0;

    // Kauden tila tulee palvelimelta, joka merkitsee kauden käsitellyksi jo
    // paikallisesti tallennetun alv-laskelman perusteella -- tila ei siis ole
    // varma tieto verottajan tilanteesta, joten ristiriidasta vain varoitetaan.
    QString varoitus;
    if( jaKasitelty && !korjaus )
        varoitus = tr("Verottaja on jo käsitellyt tämän kauden ilmoituksen. "
                      "Uutta ilmoitusta ei voi antaa, valitse korjauksen syy.");
    else if( !jaKasitelty && korjaus )
        varoitus = tr("Verottajalla ei ole tältä kaudelta käsiteltyä ilmoitusta, jota voisi korjata. "
                      "Valitse uusi ilmoitus.");
    if( !varoitus.isEmpty() &&
        QMessageBox::warning(this, tr("Arvonlisäveroilmoituksen lähettäminen"),
                             varoitus + QStringLiteral("\n\n") + tr("Haluatko silti jatkaa valitulla ilmoitustyypillä?"),
                             QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes )
        return;

    // Käytetään samaa laskenta+lähetys+tallennusketjua kuin uutta ilmoitusta
    // laadittaessa. Onnistuneen tallennuksen jälkeen kauden aiempi paikallinen
    // ilmoitus poistetaan, jotta kaudelle jää vain lähetetty ilmoitus.
    ui->alkaaEdit->setDate( alkupvm );
    ui->paattyyEdit->setDate( loppupvm );
    avaaIlmoitus(true, korjaus ? syyt.at(valittu - 1).first : QString(),
                 index.data(AlvIlmoitustenModel::TositeIdRooli).toInt());
}

void AlvSivu::paivitaKirjaamattomat()
{
    if( kirjaamattomatBanneri_) {
        ui->verticalLayout_3->removeWidget(kirjaamattomatBanneri_);
        kirjaamattomatBanneri_->deleteLater();
        kirjaamattomatBanneri_ = nullptr;
    }

    const QVariantList rivit = kp()->alvIlmoitukset()->kirjaamattomat();
    if( rivit.isEmpty())
        return;

    QWidget* banneri = new QWidget(this);
    QVBoxLayout* pystyLayout = new QVBoxLayout(banneri);
    pystyLayout->setContentsMargins(0, 0, 0, 6);

    for( const QVariant& v : rivit) {
        const QVariantMap rivi = v.toMap();
        const QDate pvm = rivi.value("period").toDate();
        const QString apiid = rivi.value("apiid").toString();

        QWidget* laatikko = new QWidget(banneri);
        laatikko->setStyleSheet("background-color:#fcf3cf; border:1px solid #f0c419; border-radius:4px;");
        QHBoxLayout* vaakaLayout = new QHBoxLayout(laatikko);

        // Lyhyt teksti, kuittaustunnus työkaluvihjeessä
        const AlvKausi alvkausi = kp()->alvIlmoitukset()->kaudet()->kausi(pvm);
        const QString lyhytKausi = alvkausi.alkupvm().isValid()
            ? kausiTeksti(alvkausi.alkupvm(), pvm) : pvm.toString("MM/yyyy");
        QLabel* teksti = new QLabel(
            tr("%1: Verohallinto on vastaanottanut ilmoituksen, mutta sitä ei ole kirjattu").arg(lyhytKausi),
            laatikko);
        teksti->setWordWrap(true);
        teksti->setToolTip(tr("Kuittaus %1").arg(apiid));

        QPushButton* nappi = new QPushButton(tr("Kirjaa ilmoitus"), laatikko);
        connect( nappi, &QPushButton::clicked, this, [this, rivi] { kirjaaKirjaamaton(rivi); });

        vaakaLayout->addWidget(teksti, 1);
        vaakaLayout->addWidget(nappi);
        pystyLayout->addWidget(laatikko);
    }

    banneri = rajaaKorkeus(banneri);
    ui->verticalLayout_3->insertWidget(0, banneri);
    kirjaamattomatBanneri_ = banneri;
}

void AlvSivu::paivitaPoikkeavat()
{
    if( poikkeavatBanneri_) {
        ui->verticalLayout_3->removeWidget(poikkeavatBanneri_);
        poikkeavatBanneri_->deleteLater();
        poikkeavatBanneri_ = nullptr;
    }
    // Ilmoitukset näkyvät nyt rivikohtaisesti (Tila-sarake), ei ylälaidan bannerina
    return;

    // Esim. putkesta myöhässä tuotu lasku ilmoitetulle kaudelle: palvelin ei
    // estä tuontia vaan merkitsee kauden poikkeavaksi (GET /alv poikkeaa).
    const QVariantList rivit = kp()->alvIlmoitukset()->poikkeavat();
    if( rivit.isEmpty())
        return;

    QWidget* banneri = new QWidget(this);
    QVBoxLayout* pystyLayout = new QVBoxLayout(banneri);
    pystyLayout->setContentsMargins(0, 0, 0, 6);

    for( const QVariant& v : rivit) {
        const QVariantMap rivi = v.toMap();
        const QString kausi = QStringLiteral("%1 - %2").arg(
                    rivi.value("alkaa").toDate().toString("dd.MM.yyyy"),
                    rivi.value("paattyy").toDate().toString("dd.MM.yyyy"));
        const QStringList kentat = rivi.value("kentat").toStringList();
        const bool lahetetty = rivi.value("lahetetty").toBool();
        const int tositeId = rivi.value("id").toInt();

        QWidget* laatikko = new QWidget(banneri);
        laatikko->setStyleSheet("background-color:#fcf3cf; border:1px solid #f0c419; border-radius:4px;");
        QHBoxLayout* vaakaLayout = new QHBoxLayout(laatikko);

        QString viesti = lahetetty
            ? tr("Kauden %1 kirjanpito on muuttunut ilmoituksen lähettämisen jälkeen, eikä se enää vastaa "
                 "Verohallinnolle ilmoitettuja lukuja. Aloita korjaus ja lähetä korvaava ilmoitus.").arg(kausi)
            : tr("Kauden %1 kirjanpito on muuttunut alv-laskelman jälkeen. Poista laskelma ja laadi uusi.").arg(kausi);
        if( !kentat.isEmpty())
            viesti += QStringLiteral(" ") + tr("Eroavat kentät: %1").arg(kentat.join(", "));
        QLabel* teksti = new QLabel(viesti, laatikko);
        teksti->setWordWrap(true);

        // Nappi valitsee kauden rivin; lähetetylle kaudelle aloitetaan suoraan korjaus
        QPushButton* nappi = new QPushButton(lahetetty ? tr("Aloita korjaus") : tr("Näytä"), laatikko);
        connect( nappi, &QPushButton::clicked, this, [this, tositeId, lahetetty] {
            AlvIlmoitustenModel* malli = kp()->alvIlmoitukset();
            for( int i = 0; i < malli->rowCount(); i++) {
                const QModelIndex ind = malli->index(i, 0);
                if( ind.data(AlvIlmoitustenModel::TositeIdRooli).toInt() == tositeId) {
                    ui->ilmoituksetView->selectionModel()->setCurrentIndex(ind,
                        QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                    ui->ilmoituksetView->scrollTo(ind);
                    if( lahetetty && aloitaKorjausNappi_->isEnabled())
                        aloitaKorjaus();
                    return;
                }
            }
        });

        vaakaLayout->addWidget(teksti, 1);
        vaakaLayout->addWidget(nappi);
        pystyLayout->addWidget(laatikko);
    }

    banneri = rajaaKorkeus(banneri);
    ui->verticalLayout_3->insertWidget(0, banneri);
    poikkeavatBanneri_ = banneri;
}

QString AlvSivu::korjausKuukausi(const QString &kausi)
{
    // "2026-06" sellaisenaan, "2026-06-01..2026-06-30" -> alkupäivän kuukausi
    return kausi.trimmed().left(7);
}

QString AlvSivu::korjausRiviTeksti(const QVariantMap &rivi)
{
    // cents = kredit - debet sentteinä
    const qlonglong sentit = rivi.value("cents").toLongLong();
    const QString summa = sentit < 0
            ? tr("debet %1").arg(Euro::fromCents(-sentit).display())
            : tr("kredit %1").arg(Euro::fromCents(sentit).display());
    QStringList osat;
    const QDate pvm = rivi.value("date").toDate();
    if( pvm.isValid() )
        osat << pvm.toString("dd.MM.yyyy");
    const int koodi = rivi.value("vatCode").toInt();
    if( koodi )
        osat << tr("alv-koodi %1").arg(koodi);
    const int tili = rivi.value("account").toInt();
    if( tili ) {
        const Tili t = kp()->tilit()->tiliNumerolla(tili);
        osat << (t.onkoValidi() ? t.nimiNumero() : QString::number(tili));
    }
    osat << summa;
    return osat.join(QStringLiteral(", "));
}

void AlvSivu::haeKorjausehdotukset()
{
    // Vain pilvessä: paikallisessa kirjanpidossa ei ole automaattista täsmäytystä
    const int haku = ++korjausHaku_;
    if( !kp()->pilvi() || !kp()->pilvi()->pilvi() ) {
        naytaKorjausehdotukset(QVariantList());
        return;
    }
    KpKysely* kysely = kpk(QStringLiteral("/alv/korjausehdotukset"));
    if( !kysely )
        return;
    connect( kysely, &KpKysely::vastaus, this, [this, haku](QVariant* data) {
        if( haku != korjausHaku_ )
            return;     // vanha vastaus
        naytaKorjausehdotukset( data ? data->toMap().value("periods").toList() : QVariantList() );
    });
    // Vanha palvelin ilman reittiä (404): ei banneria. Muu virhe näytetään,
    // ettei korjattava kausi katoa hiljaa (verkkovirhe, aikakatkaisu, 500)
    connect( kysely, &KpKysely::virhe, this, [this, haku](int koodi, const QString& selitys, QVariant vastaus) {
        if( haku != korjausHaku_ )
            return;
        // koodi on Qt:n verkkovirhe; HTTP-tila on vastauksen httpStatus-kentässä
        const int http = vastaus.toMap().value("httpStatus").toInt();
        if( http == 404 || koodi == 404 )
            naytaKorjausehdotukset(QVariantList());
        else
            naytaKorjausehdotukset(QVariantList(), tr("ALV-korjausmuistutuksia ei voitu hakea (%1 %2). Avaa sivu myöhemmin uudelleen.").arg(koodi).arg(selitys));
    });
    kysely->kysy();
}

void AlvSivu::naytaKorjausehdotukset(const QVariantList &kaudet, const QString &virhe)
{
    if( korjausehdotuksetBanneri_ ) {
        ui->verticalLayout_3->removeWidget(korjausehdotuksetBanneri_);
        korjausehdotuksetBanneri_->deleteLater();
        korjausehdotuksetBanneri_ = nullptr;
    }
    if( kaudet.isEmpty() && virhe.isEmpty() )
        return;

    QWidget* banneri = new QWidget(this);
    banneri->setObjectName("korjausehdotukset");
    QVBoxLayout* pystyLayout = new QVBoxLayout(banneri);
    pystyLayout->setContentsMargins(0, 0, 0, 6);

    if( !virhe.isEmpty() ) {
        QLabel* teksti = new QLabel(virhe, banneri);
        teksti->setWordWrap(true);
        teksti->setStyleSheet("background-color:#fadbd8; border:1px solid #c0392b; border-radius:4px; padding:4px;");
        pystyLayout->addWidget(teksti);
    }

    for( const QVariant& v : kaudet ) {
        const QVariantMap kausi = v.toMap();
        const QString kausiKoodi = kausi.value("period").toString();
        const QString kuukausi = korjausKuukausi(kausiKoodi);
        const QVariant palautus = kausi.value("returnId");
        const int tositeId = palautus.isNull() ? 0 : palautus.toInt();

        // Kauden nimi: "2026-06" -> 06/2026; väli -> kausiTeksti
        QString kausiNimi = kausiKoodi;
        if( kausiKoodi.contains(QStringLiteral("..")) ) {
            const QStringList pv = kausiKoodi.split(QStringLiteral(".."));
            kausiNimi = kausiTeksti(QDate::fromString(pv.value(0), Qt::ISODate), QDate::fromString(pv.value(1), Qt::ISODate));
        } else {
            const QDate alku = QDate::fromString(kuukausi + QStringLiteral("-01"), Qt::ISODate);
            if( alku.isValid() )
                kausiNimi = kausiTeksti(alku, alku.addMonths(1).addDays(-1));
        }

        QStringList rivit;
        for( const QVariant& s : kausi.value("reasons").toList() ) {
            const QVariantMap syy = s.toMap();
            const QString ref = syy.value("ref").toString();
            // Muutoksen lähde: täsmäytys / käsin / tuntematon sellaisenaan
            const QString lahde = syy.value("source").toString();
            const QString lahdeTeksti = lahde == QLatin1String("automatic_match") ? tr("täsmäytys")
                                      : lahde == QLatin1String("client") ? tr("muutettu käsin")
                                      : lahde;
            QStringList lisa;
            if( !lahdeTeksti.isEmpty() ) lisa << lahdeTeksti;
            if( !ref.isEmpty() ) lisa << ref;
            for( const QVariant& r : syy.value("rows").toList() )
                rivit << QStringLiteral("• ") + korjausRiviTeksti(r.toMap())
                         + (lisa.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(lisa.join(QStringLiteral(", "))));
        }

        QWidget* laatikko = new QWidget(banneri);
        laatikko->setStyleSheet("background-color:#fcf3cf; border:1px solid #f0c419; border-radius:4px;");
        QHBoxLayout* vaakaLayout = new QHBoxLayout(laatikko);

        QString viesti = tositeId
            ? tr("%1: Jo ilmoitetun kauden arvonlisävero on muuttunut. "
                 "Aloita korjaus, tarkista luvut ja lähetä korvaava ilmoitus.").arg(kausiNimi)
            : tr("%1: Jo ilmoitetun kauden arvonlisävero on muuttunut. "
                 "Kausi on ilmoitettu OmaVerossa – tee korjaus siellä ja merkitse sitten käsitellyksi.").arg(kausiNimi);
        if( !rivit.isEmpty() )
            viesti += QStringLiteral("\n") + rivit.join(QStringLiteral("\n"));
        QLabel* teksti = new QLabel(viesti, laatikko);
        teksti->setWordWrap(true);
        teksti->setTextInteractionFlags(Qt::TextSelectableByMouse);
        vaakaLayout->addWidget(teksti, 1);

        if( tositeId ) {
            // Kausi pysyy lukittuna: käyttäjä aloittaa korjauksen itse
            // olemassa olevalla prosessilla (valitaan rivi -> Aloita korjaus)
            QPushButton* nappi = new QPushButton(tr("Aloita korjaus"), laatikko);
            connect( nappi, &QPushButton::clicked, this, [this, tositeId] {
                AlvIlmoitustenModel* malli = kp()->alvIlmoitukset();
                for( int i = 0; i < malli->rowCount(); i++) {
                    const QModelIndex ind = malli->index(i, 0);
                    if( ind.data(AlvIlmoitustenModel::TositeIdRooli).toInt() == tositeId) {
                        ui->ilmoituksetView->selectionModel()->setCurrentIndex(ind,
                            QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                        ui->ilmoituksetView->scrollTo(ind);
                        // Jo avattu korjattavaksi: rivi valittuna riittää
                        if( aloitaKorjausNappi_->isEnabled() )
                            aloitaKorjaus();
                        return;
                    }
                }
                // Listaa ei ehkä ole vielä ladattu: päivitetään ja kerrotaan
                kp()->alvIlmoitukset()->lataa();
                QMessageBox::information(this, tr("Näytä"),
                    tr("Ilmoitusta ei löytynyt listasta. Lista päivitetään – yritä hetken kuluttua uudelleen."));
            });
            vaakaLayout->addWidget(nappi);
        } else {
            QPushButton* nappi = new QPushButton(tr("Merkitse käsitellyksi"), laatikko);
            connect( nappi, &QPushButton::clicked, this, [this, kuukausi, kausiNimi] {
                if( QMessageBox::question(this, tr("Merkitse käsitellyksi"),
                        tr("Oletko tehnyt kauden %1 korjauksen OmaVerossa?\n\n"
                           "Muistutus poistetaan. AutoBook ei lähetä mitään Verohallinnolle.").arg(kausiNimi),
                        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes )
                    return;
                KpKysely* poisto = kpk(QStringLiteral("/alv/korjausehdotukset/%1").arg(kuukausi), KpKysely::DELETE);
                if( !poisto )
                    return;
                // Kirjanpidon vaihtuessa kesken (esim. uudelleenyrityksen
                // odotus) pyyntö perutaan, ettei se kohdistu uuteen kirjanpitoon
                connect( kp(), &Kirjanpito::tietokantaVaihtui, poisto, &QObject::deleteLater);
                connect( poisto, &KpKysely::vastaus, this, &AlvSivu::haeKorjausehdotukset);
                connect( poisto, &KpKysely::virhe, this, [this](int koodi, const QString& selitys) {
                    QMessageBox::critical(this, tr("Merkitseminen epäonnistui"), tr("%1 %2").arg(koodi).arg(selitys));
                    haeKorjausehdotukset();
                });
                poisto->kysy();
            });
            vaakaLayout->addWidget(nappi);
        }
        pystyLayout->addWidget(laatikko);
    }

    // Aina vieritysalueeseen, korkeus rajattu: yksikin pitkä kausi
    // (monta syyriviä) ei saa työntää ilmoitustaulukkoa näkyvistä
    QScrollArea* alue = new QScrollArea(this);
    alue->setObjectName("korjausehdotuksetAlue");
    alue->setWidget(banneri);
    alue->setWidgetResizable(true);
    alue->setFrameShape(QFrame::NoFrame);
    alue->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    alue->setMaximumHeight(fontMetrics().height() * 10);
    alue->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    ui->verticalLayout_3->insertWidget(0, alue);
    korjausehdotuksetBanneri_ = alue;
}

void AlvSivu::paivitaVeroRistiriidat()
{
    if( veroRistiriidatBanneri_) {
        ui->verticalLayout_3->removeWidget(veroRistiriidatBanneri_);
        veroRistiriidatBanneri_->deleteLater();
        veroRistiriidatBanneri_ = nullptr;
    }
    // Poikkeamat näkyvät nyt rivikohtaisesti (Verohallinnon tiedot -sarake:
    // summa + poikkeavat kentät), ei ylälaidan bannerina
    return;

    // Palvelin vertaa lähetetyt ilmoitukset päivittäin Verohallinnon tietoihin
    // (esim. kuukausi-ilmoitus, joka on mennyt Verohallintoon neljännesvuoden
    // ilmoituksena). Ristiriidasta näytetään punainen banneri sivun yläreunassa.
    const QVariantList rivit = kp()->alvIlmoitukset()->veroRistiriidat();
    if( rivit.isEmpty())
        return;

    QWidget* banneri = new QWidget(this);
    QVBoxLayout* pystyLayout = new QVBoxLayout(banneri);
    pystyLayout->setContentsMargins(0, 0, 0, 6);

    for( const QVariant& v : rivit) {
        const QVariantMap rivi = v.toMap();
        const QString kausi = QStringLiteral("%1 - %2").arg(
                    rivi.value("alkaa").toDate().toString("dd.MM.yyyy"),
                    rivi.value("paattyy").toDate().toString("dd.MM.yyyy"));
        const int tositeId = rivi.value("id").toInt();

        QWidget* laatikko = new QWidget(banneri);
        laatikko->setStyleSheet("background-color:#fadbd8; border:1px solid #c0392b; border-radius:4px;");
        QHBoxLayout* vaakaLayout = new QHBoxLayout(laatikko);

        // Lyhyt yksirivinen teksti; palvelimen viesti ja kenttäkohtaiset
        // luvut näytetään työkaluvihjeessä (palvelimen viesti toisti
        // muuten saman "ei vastaa" -lauseen).
        const QString lyhytKausi = kausiTeksti(rivi.value("alkaa").toDate(), rivi.value("paattyy").toDate());
        const QStringList kentat = rivi.value("kentat").toStringList();
        QString viesti = rivi.value("status").toString() == QStringLiteral("not_received")
            ? tr("%1: Verohallinto ei ole vastaanottanut ilmoitusta, lähetä se uudelleen").arg(lyhytKausi)
            : kentat.isEmpty()
            ? tr("%1: ALV-ilmoitus poikkeaa Verohallinnon tiedoista").arg(lyhytKausi)
            : tr("%1: ALV-ilmoitus poikkeaa Verohallinnon tiedoista (kentät %2)")
                  .arg(lyhytKausi, kentat.join(", "));
        QLabel* teksti = new QLabel(viesti, laatikko);
        teksti->setWordWrap(true);
        teksti->setToolTip(kausi + QStringLiteral("\n") + rivi.value("tooltip").toString());

        QPushButton* nappi = new QPushButton(tr("Näytä"), laatikko);
        connect( nappi, &QPushButton::clicked, this, [this, tositeId] {
            AlvIlmoitustenModel* malli = kp()->alvIlmoitukset();
            for( int i = 0; i < malli->rowCount(); i++) {
                const QModelIndex ind = malli->index(i, 0);
                if( ind.data(AlvIlmoitustenModel::TositeIdRooli).toInt() == tositeId) {
                    ui->ilmoituksetView->selectionModel()->setCurrentIndex(ind,
                        QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                    ui->ilmoituksetView->scrollTo(ind);
                    return;
                }
            }
        });

        vaakaLayout->addWidget(teksti, 1);
        vaakaLayout->addWidget(nappi);
        pystyLayout->addWidget(laatikko);
    }

    banneri = rajaaKorkeus(banneri);
    ui->verticalLayout_3->insertWidget(0, banneri);
    veroRistiriidatBanneri_ = banneri;
}

void AlvSivu::kirjaaKirjaamaton(const QVariantMap &rivi)
{
    // Koodit ja korjaustieto tulevat suoraan /alv/history-rivin mukana
    // (palvelinkommitti d12d5bc0) -- ei erillistä snapshot-kyselyä, koska
    // snapshot lataa tositteen id:llä ja 404:ää jos tositetta ei koskaan
    // tallennettu (juuri booked==false-tapaus).
    const QString apiid = rivi.value("apiid").toString();
    const QDateTime apidate = QDateTime::fromString(rivi.value("ilmoitettu").toString(), Qt::ISODateWithMs);
    const bool korjaus = !rivi.value("replacement").isNull() && !rivi.value("replacement").toString().isEmpty();
    const QDate loppuu = rivi.value("period").toDate();
    const AlvKausi kausi = kp()->alvIlmoitukset()->kaudet()->kausi(loppuu);
    const QDate alkaa = kausi.alkupvm();

    if( !alkaa.isValid() || !loppuu.isValid()) {
        qWarning() << "AlvSivu: kirjaamattoman ilmoituksen kausi puuttuu" << rivi;
        return;
    }

    const QVariantMap lahetetytKoodit = rivi.value("codes").toMap();
    if( lahetetytKoodit.isEmpty()) {
        QMessageBox::warning(this, tr("Ilmoituksen kirjaaminen epäonnistui"),
            tr("Tälle ilmoitukselle ei ole tallennettu lähetettyjä koodeja, joten kirjanpitoa "
               "ei voida automaattisesti verrata lähetettyyn ilmoitukseen. Tarkista tilanne "
               "manuaalisesti."));
        return;
    }

    // Normalisoidaan sentteinä (int), jotta JSON-luvun ja paikallisen
    // qlonglong-arvon tyyppiero ei aiheuta virheellistä eroa vertailussa.
    // Avainten unioni: puuttuva koodi lasketaan nollaksi.
    auto normalisoi = [](const QVariantMap& koodit) {
        QMap<QString,qlonglong> normi;
        QMapIterator<QString,QVariant> it(koodit);
        while( it.hasNext()) {
            it.next();
            normi.insert(it.key(), it.value().toLongLong());
        }
        return normi;
    };
    const QMap<QString,qlonglong> lahetetytNormi = normalisoi(lahetetytKoodit);

    AlvLaskelma* laskelma = new AlvLaskelma(this);
    if( korjaus) {
        const QList<int> aiemmat = kp()->alvIlmoitukset()->kaudenTositteet(loppuu);
        if( !aiemmat.isEmpty())
            laskelma->asetaKorjattavat(aiemmat);
    }

    connect( laskelma, &AlvLaskelma::laskuVirhe, this, [this, laskelma](const QString& selitys) {
        QMessageBox::critical(this, tr("Ilmoituksen kirjaaminen epäonnistui"), selitys);
        laskelma->deleteLater();
    });

    connect( laskelma, &AlvLaskelma::valmis, this,
            [this, laskelma, apiid, apidate, lahetetytNormi, normalisoi](RaportinKirjoittaja) {
        laskelma->kirjaaVerot();
        laskelma->kirjaaHuojennus();
        if( laskelma->onkoRoolitiliVirheita()) {
            laskelma->deleteLater();
            return;
        }
        laskelma->valmisteleTosite();

        // Avainten unioni molemmilta puolilta, jotta nollaksi jäänyt koodi
        // toisella puolella ei jää huomaamatta.
        QMap<QString,qlonglong> laskettuNormi = normalisoi(laskelma->ilmoitusKoodit());
        for( auto it = lahetetytNormi.cbegin(); it != lahetetytNormi.cend(); ++it)
            if( !laskettuNormi.contains(it.key()))
                laskettuNormi.insert(it.key(), 0);
        QMap<QString,qlonglong> lahetetytTaydet = lahetetytNormi;
        for( auto it = laskettuNormi.cbegin(); it != laskettuNormi.cend(); ++it)
            if( !lahetetytTaydet.contains(it.key()))
                lahetetytTaydet.insert(it.key(), 0);

        if( laskettuNormi != lahetetytTaydet) {
            QMessageBox::warning(this, tr("Kirjanpito ei vastaa lähetettyä ilmoitusta"),
                tr("Kirjanpidosta laskettu arvonlisäveroilmoitus ei vastaa Verohallinnolle "
                   "aiemmin lähetettyä ilmoitusta. Peruuta tehdyt muutokset kirjanpitoon "
                   "tai anna korjausilmoitus, jotta tiedot täsmäävät."));
            laskelma->deleteLater();
            return;
        }

        connect( laskelma, &AlvLaskelma::tallennettu, this, [laskelma] {
            laskelma->deleteLater();
            kp()->alvIlmoitukset()->lataa();
        });
        laskelma->kirjaaOlemassaOlevaIlmoitus(apiid, apidate);
    });

    laskelma->laske(alkaa, loppuu);
}


QString AlvSivu::kausiTeksti(const QDate &alku, const QDate &loppu)
{
    const int kuukautta = (loppu.year() - alku.year()) * 12 + loppu.month() - alku.month() + 1;
    QString nimi;
    if( alku.day() == 1 && loppu.day() == loppu.daysInMonth()) {
        if( kuukautta == 1)
            nimi = alku.toString("MM/yyyy");
        else if( kuukautta == 3 && (alku.month() - 1) % 3 == 0)
            nimi = tr("Q%1 %2").arg((alku.month() - 1) / 3 + 1).arg(alku.year());
        else if( kuukautta == 12 && alku.month() == 1)
            nimi = QString::number(alku.year());
    }
    const QString vali = QString("%1 - %2").arg(alku.toString("dd.MM.yyyy"), loppu.toString("dd.MM.yyyy"));
    return nimi.isEmpty() ? vali : QString("%1  (%2)").arg(nimi, vali);
}

void AlvSivu::naytaVeronIlmoitusPdf(const QModelIndex &index)
{
    const QVariantMap check = index.data(AlvIlmoitustenModel::VeroCheckRooli).toMap();
    // Vain kun Verohallinnolla on kauden ilmoitus (luvut saatu tai verrattu)
    const QString status = check.value("status").toString();
    if( check.value("veroTotal").isNull() &&
        status != QStringLiteral("match") && status != QStringLiteral("mismatch"))
        return;
    const int filingId = index.data(AlvIlmoitustenModel::FilingIdRooli).toInt();
    const QDate paattyy = index.data(AlvIlmoitustenModel::PaattyyRooli).toDate();
    const QString polku = filingId
        ? QString("/alv/history/%1/vero-pdf").arg(filingId)
        : QString("/alv/period/%1/vero-pdf").arg(paattyy.toString("yyyy-MM-dd"));
    // Sama ilmoitus samalla kielellä ja samalla vertailutuloksella näytetään
    // muistista; uusi tarkistus (muuttunut check) hakee PDF:n uudelleen.
    const QString avain = polku + QLatin1Char('|') + Kielet::instanssi()->uiKieli() + QLatin1Char('|')
        + QString::fromUtf8(QJsonDocument::fromVariant(check).toJson(QJsonDocument::Compact));
    if( veroPdfMuisti_.contains(avain)) {
        NaytinIkkuna::nayta(veroPdfMuisti_.value(avain));
        return;
    }
    KpKysely* kysely = kpk(polku, KpKysely::GET);
    if( !kysely)
        return;
    kp()->odotusKursori(true);
    connect( kysely, &KpKysely::vastaus, this, [this, avain](QVariant* data) {
        kp()->odotusKursori(false);
        const QByteArray pdf = data->toByteArray();
        if( !pdf.startsWith("%PDF")) {
            QMessageBox::warning(this, tr("Verohallinnon ilmoitus"),
                                 tr("Verohallinnon ilmoitusta ei saatu näytettäväksi."));
            return;
        }
        veroPdfMuisti_.insert(avain, pdf);
        NaytinIkkuna::nayta(pdf);
    });
    connect( kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant vastaus) {
        kp()->odotusKursori(false);
        // Palvelin lokalisoi virheen (esim. vero_return_not_found) ja liittää
        // siihen lähetyksen tilan; tilan selitys näytetään, jos sitä ei jo ole
        QString teksti = vastaus.toMap().value("detail").toString();
        if( teksti.isEmpty() )
            teksti = vastaus.toMap().value("error").toString();
        const QString tila = vastaus.toMap().value("filingStatus").toMap().value("message").toString();
        if( !tila.isEmpty() && !teksti.contains(tila))
            teksti = teksti.isEmpty() ? tila : teksti + "\n\n" + tila;
        QMessageBox::warning(this, tr("Verohallinnon ilmoitus"),
                             teksti.isEmpty() ? QString("%1 %2").arg(koodi).arg(selitys) : teksti);
    });
    kysely->kysy();
}

QWidget* AlvSivu::rajaaKorkeus(QWidget *banneri)
{
    // Bannerissa on yksi rivi (laatikko) kutakin ilmoitusta kohden. Yli kolme
    // riviä vierittyy, ettei sivun yläosa työnnä taulukkoa näkyvistä.
    constexpr int maksimiRivit = 3;
    QVBoxLayout* layout = qobject_cast<QVBoxLayout*>(banneri->layout());
    if( !layout || layout->count() <= maksimiRivit)
        return banneri;

    QScrollArea* alue = new QScrollArea(this);
    alue->setWidget(banneri);
    alue->setWidgetResizable(true);
    alue->setFrameShape(QFrame::NoFrame);
    alue->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    alue->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    // Korkeus mitataan vasta asettelun jälkeen: sizeHint() ennen tyylitaulun
    // ja rivityksen soveltamista antoi liian suuren arvon (näkyi ~4,5 riviä).
    // Kolmannen rivin alareuna = tarkka kolmen rivin korkeus.
    auto mitoita = [alue, layout]() {
        QWidget* kolmas = layout->itemAt(maksimiRivit - 1)->widget();
        if( !kolmas || kolmas->geometry().bottom() <= 0)
            return false;
        alue->setFixedHeight(kolmas->geometry().bottom() + 1 + layout->contentsMargins().bottom());
        return true;
    };
    // Alustava arvio, ettei sivu hyppää ennen mittausta
    int arvio = layout->contentsMargins().top();
    for( int i = 0; i < maksimiRivit; i++)
        if( QWidget* rivi = layout->itemAt(i)->widget())
            arvio += rivi->minimumSizeHint().height() + qMax(0, layout->spacing());
    alue->setFixedHeight(arvio);
    // Mitataan uudelleen aina kun bannerin koko muuttuu (sivu näytetään,
    // ikkunan leveys muuttaa rivitystä)
    class Mitoittaja : public QObject {
    public:
        Mitoittaja(QObject* parent, std::function<bool()> f) : QObject(parent), f_(std::move(f)) {}
        bool eventFilter(QObject* o, QEvent* e) override {
            if( e->type() == QEvent::Resize || e->type() == QEvent::Show)
                QTimer::singleShot(0, this, [this]() { f_(); });
            return QObject::eventFilter(o, e);
        }
    private:
        std::function<bool()> f_;
    };
    banneri->installEventFilter(new Mitoittaja(alue, mitoita));
    QTimer::singleShot(0, alue, [mitoita]() { mitoita(); });
    return alue;
}

bool AlvSivu::lukitusAlvVaroitusHyvaksytty(QWidget *parent, const QDate &alku, const QDate &loppu)
{
    if( !kp()->asetukset()->onko("AlvVelvollinen"))
        return true;
    const QList<QDate> puuttuvat = kp()->alvIlmoitukset()->ilmoittamattomatKaudet(alku, loppu);
    if( puuttuvat.isEmpty())
        return true;
    QStringList kaudet;
    for( const QDate& paattyy : puuttuvat) {
        const AlvKausi kausi = kp()->alvIlmoitukset()->kaudet()->kausi(paattyy);
        kaudet << kausiTeksti(kausi.alkupvm().isValid() ? kausi.alkupvm() : paattyy, paattyy);
    }
    return QMessageBox::warning(parent, tr("Tilikauden lukitseminen"),
            tr("Tarkista ennen lukitsemista, onko seuraavien alv-kausien ilmoitus annettu: %1\n\n"
               "AutoBookissa ei ole näille kausille alv-laskelmaa, eikä Verohallinnon tiedoissa näy ilmoitusta. "
               "Lukitun tilikauden kaudelle ei voi enää tehdä alv-laskelmaa.\n\n"
               "Lukitaanko tilikausi?").arg(kaudet.join(", ")),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes;
}

void AlvSivu::paivitaKaudet()
{
    // Kausi valitaan aina listasta: päivämääriä ei voi syöttää käsin, jotta
    // laskelma vastaa aina täsmälleen ilmoitettavaa kautta
    ui->kaudelleCombo->blockSignals(true);
    ui->kaudelleCombo->clear();
    ui->alkaaEdit->setVisible(false);
    ui->paattyyEdit->setVisible(false);
    ui->alkaaLabel->setVisible(false);
    ui->paattyyLabel->setVisible(false);
    ui->ilmoitusGroup->setVisible(true);
    ui->kaudelleCombo->setVisible(true);
    ui->kaudelleLabel->setVisible(true);
    ui->kaudelleLabel->setText(tr("Alv-kausi"));

    // Vain Verohallinnon kausilistasta: ilman sitä kautta ei voi valita eikä
    // ilmoitusta tehdä, jottei kausi koskaan perustu arvaukseen
    QList<QPair<QDate,QDate>> kaudet;
    const QList<AlvKausi> verottajalta = kp()->alvIlmoitukset()->kaudet()->kaudet();
    for( const auto& kausi : verottajalta)
        if( kausi.tila() != AlvKausi::ERAANTYNYT)
            kaudet.append( qMakePair(kausi.alkupvm(), kausi.loppupvm()));
    const QDate alvAlkaa = kp()->asetukset()->pvm(AsetusModel::AlvAlkaa);
    if( kaudet.isEmpty()) {
        ui->kaudelleCombo->blockSignals(false);
        ui->kaudelleCombo->setVisible(false);
        ui->kaudelleLabel->setText(tr("Alv-kausia ei saatu Verohallinnosta. Alv-ilmoitusta ei voi tehdä ennen kuin kaudet on haettu."));
        ui->tilitaNappi->setEnabled(false);
        ui->tilitaNappi->setToolTip(ui->kaudelleLabel->text());
        return;
    }

    QStandardItemModel* malli = qobject_cast<QStandardItemModel*>(ui->kaudelleCombo->model());
    int oletus = -1;
    int oletusVara = -1;
    // Same cutoff as AlvIlmoitustenModel: periods up to the switch to AutoBook
    // belong to the previous system
    QDate siirtoraja;
    for( const QDate& pvm : { kp()->asetukset()->pvm("TilinavausPvm"), kp()->asetukset()->pvm("SiirtosaldoPvm") })
        if( pvm.isValid() && ( !siirtoraja.isValid() || pvm > siirtoraja))
            siirtoraja = pvm;
    for( const auto& kausi : std::as_const(kaudet)) {
        if( alvAlkaa.isValid() && kausi.second < alvAlkaa)
            continue;
        const AlvKausi verokausi = kp()->alvIlmoitukset()->kaudet()->kausi(kausi.second);
        // Ilmoitettu omien ilmoitusten tai Verohallinnon tiedon (Phase=filed) mukaan
        // Only AutoBook's own filed calculation blocks the period. A period the
        // Tax Administration merely marks as filed can still be calculated
        // locally (and then checked against the Tax Administration).
        const bool omaIlmoitus = kp()->alvIlmoitukset()->onkoIlmoitettu(kausi.second);
        // Existence of any local calculation (also one open for correction)
        const bool omaLaskelma = !kp()->alvIlmoitukset()->kaudenTositteet(kausi.second).isEmpty();
        const bool verollaIlmoitettu = !omaLaskelma && verokausi.vaihe() == AlvKausi::ILMOITETTU;
        // Filed before the switch to AutoBook (previous system): stays closed
        const bool ennenSiirtoa = siirtoraja.isValid() && kausi.second <= siirtoraja;
        const bool ilmoitettu = omaIlmoitus ||
                ( verollaIlmoitettu && ( kausi.second <= kp()->tilitpaatetty() || ennenSiirtoa ));
        // Lukitun tilikauden kausi: ilmoitetut jätetään pois, mutta
        // ilmoittamaton näytetään harmaana syyn kanssa, ettei se katoa
        // listasta (esim. joulukuu, kun tilikausi lukittiin ennen eräpäivää).
        const bool lukittu = kausi.second <= kp()->tilitpaatetty();
        if( lukittu && ( ilmoitettu || verokausi.tila() != AlvKausi::PUUTTUVA))
            continue;
        QString teksti = kausiTeksti(kausi.first, kausi.second);
        // Kesken oleva kausi näkyy, mutta sitä ei voi ilmoittaa ennen kauden päättymistä
        const bool tuleva = verokausi.tuleva() || kausi.second >= kp()->paivamaara();
        if( tuleva )
            teksti += QStringLiteral(" - ") + tr("kausi kesken, ilmoitettavissa %1 alkaen, eräpäivä %2")
                    .arg(kausi.second.addDays(1).toString("dd.MM.yyyy"),
                         verokausi.erapvm().isValid() ? verokausi.erapvm().toString("dd.MM.yyyy") : QStringLiteral("-"));
        else if( lukittu)
            teksti += QStringLiteral(" - ") + tr("tilikausi lukittu, avaa lukitus ilmoittaaksesi");
        else if( ilmoitettu)
            teksti += QStringLiteral(" - ") + tr("ilmoitettu, korjaa alla olevasta luettelosta");
        else if( verollaIlmoitettu)
            teksti += QStringLiteral(" - ") + tr("Verohallinnon mukaan ilmoitettu, AutoBookissa ei laskelmaa");
        ui->kaudelleCombo->addItem(
                    verokausi.tila() == AlvKausi::PUUTTUVA || verokausi.tila() == AlvKausi::EIKAUTTA
                        ? QIcon(":/pic/lucide/file-plus.svg") : QIcon(":/pic/lucide/pencil.svg"),
                    teksti, kausi.second);
        const int rivi = ui->kaudelleCombo->count() - 1;
        ui->kaudelleCombo->setItemData(rivi, kausi.first, Qt::UserRole + 1);
        if( ( ilmoitettu || lukittu || tuleva ) && malli)
            malli->item(rivi)->setEnabled(false);
        else if( verollaIlmoitettu )
            oletusVara = rivi;  // selectable, but an unfiled period is preferred as default
        else
            oletus = rivi;      // Lista on uusin ensin: viimeinen ilmoittamaton on vanhin
    }
    ui->kaudelleCombo->blockSignals(false);
    if( oletus < 0 )
        oletus = oletusVara;

    if( oletus >= 0) {
        ui->kaudelleCombo->setCurrentIndex(oletus);
        kausiValittu();
    } else {
        ui->kaudelleCombo->setCurrentIndex(-1);
        // tilitaNappi pysyy näkyvissä mutta harmaana, jotta toiminto näkyy
        ui->tilitaNappi->setEnabled(false);
        ui->tilitaNappi->setToolTip( tr("Kaikki alv-kaudet on jo ilmoitettu tai ne ovat lukitun tilikauden sisällä.") );
    }
}

void AlvSivu::kausiValittu()
{
    const QDate loppu = ui->kaudelleCombo->currentData().toDate();
    const QDate alku = ui->kaudelleCombo->currentData(Qt::UserRole + 1).toDate();
    if( !loppu.isValid() || !alku.isValid())
        return;
    // Asetetaan ensin loppu, jotta paivitaLoppu() ei laske sitä alusta uudelleen
    ui->paattyyEdit->blockSignals(true);
    ui->alkaaEdit->blockSignals(true);
    ui->alkaaEdit->setDate(alku);
    ui->paattyyEdit->setDate(loppu);
    ui->alkaaEdit->blockSignals(false);
    ui->paattyyEdit->blockSignals(false);
    // Eräpäivä, väri ja painikkeen tila kuten aiemmin päivämäärän muuttuessa
    paivitaErapaiva();
}

void AlvSivu::pyydaYhteenvetoTiedot()
{
    if( qobject_cast<PilviModel*>(kp()->yhteysModel())) {
        KpKysely* kysely = kpk("/alv/eu");
        kysely->lisaaAttribuutti("pvm", kp()->paivamaara());
        connect( kysely, &KpKysely::vastaus, this, &AlvSivu::yhteenvetoTiedotSaapuu);
        connect( kysely, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
            qWarning() << "AlvSivu: yhteenvetotietojen haku epäonnistui" << koodi << selitys;
        });
        kysely->kysy();
    }
}

void AlvSivu::yhteenvetoTiedotSaapuu(QVariant *data)
{
    QVariantMap map = data->toMap();

    QStringList rivit;
    for( const QVariant& v : map.value("deadlines").toList()) {
        const QVariantMap dl = v.toMap();
        const QString teksti = dl.value("text").toString().toHtmlEscaped();
        if( teksti.isEmpty())
            continue;
        rivit << ( dl.value("overdue").toBool()
                   ? QString("<span style=\"color:#c62828;\"><b>%1</b></span>").arg(teksti)
                   : teksti );
    }
    if( maaraajatLabel_) {
        maaraajatLabel_->setText(rivit.join("<br>"));
        maaraajatLabel_->setVisible(!rivit.isEmpty());
    }

    // Palvelimen vastaus talteen sellaisenaan: kielen vaihtuessa näkymä
    // muodostetaan siitä uudelleen
    yhteenvetoIlmoitus_ = map;
    ui->yhteenvetoButton->setText(tr("Tee &yhteenvetoilmoitus"));

    if( map.contains("tosite")) {
        ui->yhteenvetoGroup->setVisible(true);
        // Annetun kuukauden korjaus (korvaava ilmoitus): palvelin vertaa
        // asiakaskohtaisesti ilmoitettua kirjanpitoon ja antaa muuttuneet
        // rivit (poistettava asiakas 0,00). Korjausperustetta ei valita.
        const QVariantMap korjaus = map.value("korjaus").toMap();
        const QVariantList muutokset = korjaus.value("changes").toList();
        if( korjaus.value("needed").toBool() && !muutokset.isEmpty()) {
            bool puuttuvaTunnus = false;
            for( const auto& rivi : muutokset)
                if( rivi.toMap().value("alvtunnus").toString().isEmpty())
                    puuttuvaTunnus = true;
            ui->yhteenvetoButton->setText(tr("&Korjaa yhteenvetoilmoitus"));
            ui->yhteenvetoButton->setVisible(true);
            ui->yhteenvetoButton->setEnabled(!puuttuvaTunnus);
            ui->yhteenvetoLabel->setText( puuttuvaTunnus
                ? tr("Yhteenvetoilmoituksen tiedot ovat muuttuneet, mutta korjausta ei voi muodostaa, koska kaikkien yhteisömyynnin asiakkaiden ALV-tunnuksia ei ole syötetty.")
                : tr("Yhteenvetoilmoitus edelliseltä kuukaudelta on annettu, mutta kirjanpidon tiedot ovat sen jälkeen muuttuneet. Anna korvaava ilmoitus muuttuneista asiakkaista."));
        } else {
            ui->yhteenvetoLabel->setText(tr("Yhteenvetoilmoitus edelliseltä kuukaudelta on annettu"));
            ui->yhteenvetoButton->setVisible(false);
        }
    } else if( map.contains("ilmoitus")) {
        ui->yhteenvetoGroup->setVisible(true);
        ui->yhteenvetoButton->setVisible(true);

        QVariantList lista = map.value("ilmoitus").toList();
        bool puuttuvaAlvtunnus = false;
        for( const auto& rivi : std::as_const(lista)) {
            if( rivi.toMap().value("alvtunnus").toString().isEmpty()) {
                puuttuvaAlvtunnus = true;
                break;
            }
        }

        if( lista.isEmpty() ) {
            // Lyhyt: kapea sarake, pitkä teksti rivittyi kahdelle riville
            ui->yhteenvetoLabel->setText(tr("Ei EU-myyntiä"));
            ui->yhteenvetoButton->setEnabled(false);
        } else if( puuttuvaAlvtunnus ) {
            ui->yhteenvetoLabel->setText(tr("AutoBook ei voi muodostaa ilmoitusta, koska kaikkien yhteisömyynnin asiakkaiden ALV-tunnuksia ei ole syötetty."));
            ui->yhteenvetoButton->setEnabled(false);
        } else {
            ui->yhteenvetoLabel->setText(tr("Anna yhteenvetoilmoitus edelliseltä kuukaudelta 20. päivään mennessä."));
            ui->yhteenvetoButton->setEnabled(true);
        }

    }
}

void AlvSivu::yhteenvetoIlmoitus()
{
    EuMyyntiYhteenvetoDialogi* dlg = new EuMyyntiYhteenvetoDialogi(this);
    connect( dlg, &EuMyyntiYhteenvetoDialogi::tallennettu, this, &AlvSivu::pyydaYhteenvetoTiedot);
    if( yhteenvetoIlmoitus_.contains("tosite")) {
        // Korvaava ilmoitus samalle kuukaudelle, vain muuttuneet rivit
        QVariantMap korjaus;
        korjaus.insert("pvm", yhteenvetoIlmoitus_.value("pvm"));
        korjaus.insert("ilmoitus", yhteenvetoIlmoitus_.value("korjaus").toMap().value("changes"));
        korjaus.insert("korjaus", true);
        dlg->naytaIlmoitus(korjaus);
    } else {
        dlg->naytaIlmoitus(yhteenvetoIlmoitus_);
    }
}


