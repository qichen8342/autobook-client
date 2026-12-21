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

#include <QMessageBox>
#include <QTextDocument>
#include <QDesktopServices>
#include <QUrl>
#include <QFile>
#include <QSettings>

#include "tilinpaattaja.h"
#include "db/kirjanpito.h"
#include "tilinpaatoseditori/tilinpaatoseditori.h"
#include "arkistoija/aineistodialog.h"
#include "arkisto/varastonmuutos.h"
#include "model/euro.h"
#include <QSet>
#include <QLabel>
#include <QGroupBox>
#include <QFormLayout>
#include "tools/ikkunankoko.h"
#include <QRegularExpression>
#include <QVBoxLayout>

#include "ui_tilinpaattaja.h"
#include "ui_lukitsetilikausi.h"

#include "arkistosivu.h"
#include "poistaja.h"
#include "varastonmuutos.h"
#include "raportti/raportinlaatija.h"
#include "raportti/raporttivalinnat.h"
#include "raportti/raportinkirjoittaja.h"
#include "kieli/kielet.h"
#include "kieli/kielicombo.h"
#include "db/tilikausimodel.h"
#include <QFileDialog>
#include <QScrollArea>
#include <QScreen>
#include <QVBoxLayout>
#include <QFileInfo>
#include <QDir>
#include <QPointer>
#include <memory>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include "jaksottaja.h"
#include "tuloverodialog.h"
#include "yksityistilienpaattaja.h"

#include "arkisto/arkistosivu.h"

#include "naytin/naytinikkuna.h"
#include "alv/alvilmoitustenmodel.h"
#include "alv/alvsivu.h"


TilinPaattaja::TilinPaattaja(Tilikausi kausi,ArkistoSivu *arkisto , QWidget *parent) :
    QDialog(parent),
    tilikausi(kausi),
    arkistosivu(arkisto),
    ui(new Ui::TilinPaattaja)
{
    ui->setupUi(this);
    restoreGeometry( kp()->settings()->value("TilinpaatosDialogi").toByteArray());

    ui->tilioimattaFrame->hide();
    paivitaDialogi();

    connect( ui->lukitseNappi, SIGNAL(clicked(bool)), this, SLOT(lukitse()));
    connect( ui->poistoNappi, SIGNAL(clicked(bool)), this, SLOT(teePoistot()));
    connect( ui->jaksotusNappi, &QPushButton::clicked, this, &TilinPaattaja::teeJaksotukset);
    connect( ui->tuloveroNappi, &QPushButton::clicked, this, &TilinPaattaja::kirjaaTulovero);
    connect( ui->tilinpaatosNappi, SIGNAL(clicked(bool)), this, SLOT(muokkaa()));
    connect( ui->tulostaNappi, SIGNAL(clicked(bool)), this, SLOT(esikatsele()));
    connect( ui->mappiNappi, &QPushButton::clicked, this, &TilinPaattaja::mappi);
    // Kirjanpitoaineisto avataan tilikausisivun "Aineisto"-napista; täällä
    // sama toiminto oli päällekkäinen
    ui->mappiNappi->setVisible(false);

    // Tilinpäätöksen tila: vain tila ja määrä. Kaikki kirjaukset (jaksotukset,
    // tulovero, poistot, varastonmuutos) tehdään tilikausisivun alarivin
    // napeista, joten "Valmistavat toimet" -ryhmä on piilotettu.
    ui->valmisteluRyhma->setVisible(false);
    tilaRyhma_ = new QGroupBox(this);
    QFormLayout* tilaLeiska = new QFormLayout(tilaRyhma_);
    tilaLeiska->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    tilaLeiska->setHorizontalSpacing(24);
    jaksoLabel_ = new QLabel(tilaRyhma_);
    poistoLabel_ = new QLabel(tilaRyhma_);
    varastoLabel_ = new QLabel(tilaRyhma_);
    veroLabel_ = new QLabel(tilaRyhma_);
    tulosLabel_ = new QLabel(tilaRyhma_);
    jaksoTila_ = new QLabel(tilaRyhma_);
    poistoTila_ = new QLabel(tilaRyhma_);
    varastoTila_ = new QLabel(tilaRyhma_);
    veroTila_ = new QLabel(tilaRyhma_);
    tulosTila_ = new QLabel(tilaRyhma_);
    for( QLabel* l : {jaksoTila_, poistoTila_, varastoTila_, veroTila_, tulosTila_} ) {
        l->setTextFormat(Qt::RichText);
        l->setWordWrap(true);
    }
    tilaLeiska->addRow(jaksoLabel_, jaksoTila_);
    tilaLeiska->addRow(poistoLabel_, poistoTila_);
    tilaLeiska->addRow(varastoLabel_, varastoTila_);
    tilaLeiska->addRow(veroLabel_, veroTila_);
    tilaLeiska->addRow(tulosLabel_, tulosTila_);
    ui->verticalLayout->insertWidget(ui->verticalLayout->indexOf(ui->valmisteluRyhma) + 1, tilaRyhma_);
    paivitaTekstit();

    connect( ui->vahvistaNappi, SIGNAL(clicked(bool)), this, SLOT(vahvista()));
    connect( ui->yksityistiliButton, &QPushButton::clicked, this, &TilinPaattaja::paataYksityisTilit);

    connect( ui->ohjeNappi, &QPushButton::clicked, [] { kp()->ohje("tilikaudet/tilinpaatos/"); });
    ui->ohjeNappi->hide();      // Ohjesivut eivät ole käytössä

    // Vuoden raportit (tase, tuloslaskelma, varastoluettelo) alarivin painikkeeksi Sulje-painikkeen viereen
    {
        QPushButton* raportitNappi = new QPushButton(QIcon(":/pic/lucide/folders.svg"), tr("Lataa tase, tuloslaskelma ja varastot (PDF)..."), this);
        raportitNappi->setAutoDefault(false);
        ui->horizontalLayout_4->insertWidget(ui->horizontalLayout_4->indexOf(ui->suljeNappi), raportitNappi);
        connect( raportitNappi, &QPushButton::clicked, this, &TilinPaattaja::lataaVuodenRaportit);
    }

    // Pitkä varoitusteksti rivittyy, ettei se pakota ikkunaa leveäksi
    ui->varoLabel->setWordWrap(true);

    // Korkeus sisällön mukaan ja keskelle pääikkunaa
    sovitaSisaltoon(this, 720, 1000);
}

void TilinPaattaja::lataaVuodenRaportit()
{
    const QString kansio = QFileDialog::getExistingDirectory(this, tr("Valitse kansio raporteille"), QDir::homePath());
    if( kansio.isEmpty()) return;

    const Tilikausi kausi = tilikausi;
    const Tilikausi edellinen = kp()->tilikaudet()->tilikausiPaivalle(kausi.alkaa().addDays(-1));
    const bool vertailu = edellinen.alkaa().isValid();
    const QString kieli = Kielet::normalizeLang2(raporttiKieli_ ? raporttiKieli_->kieli() : Kielet::instanssi()->nykyinen());
    const QString vuosi = kausi.paattyy().toString("yyyy-MM-dd");

    auto tiedostot = std::make_shared<QStringList>();
    auto odotetaan = std::make_shared<int>(3);
    QPointer<TilinPaattaja> ikkuna(this);
    auto valmis = [ikkuna, kansio, tiedostot, odotetaan](const QString& polku) {
        if( !polku.isEmpty()) *tiedostot << QFileInfo(polku).fileName();
        // Täsmälleen kerran: ylimääräinen valmistumisilmoitus ei saa näyttää viestiä uudelleen
        if( --(*odotetaan) != 0 || !ikkuna) return;
        // Ei avata Resurssienhallintaa automaattisesti (näytti ylimääräiseltä
        // kansioikkunalta); käyttäjä voi avata kansion viestin painikkeesta
        QMessageBox viesti(QMessageBox::Information, tr("Vuoden raportit"),
                           tr("Tallennettu kansioon %1:\n%2").arg(QDir::toNativeSeparators(kansio), tiedostot->join("\n")),
                           QMessageBox::Ok, ikkuna);
        QPushButton* avaa = viesti.addButton(tr("Avaa kansio"), QMessageBox::ActionRole);
        viesti.exec();
        if( viesti.clickedButton() == avaa )
            QDesktopServices::openUrl(QUrl::fromLocalFile(kansio));
    };

    // Tase ja tuloslaskelma, vertailusarakkeena edellinen tilikausi
    for( const QString& tyyppi : {QStringLiteral("tase"), QStringLiteral("tulos")}) {
        RaporttiValinnat valinnat(tyyppi);
        valinnat.aseta(RaporttiValinnat::RaportinMuoto, tyyppi + QStringLiteral("/yleinen"));
        valinnat.aseta(RaporttiValinnat::Kieli, kieli);
        valinnat.aseta(RaporttiValinnat::AlkuPvm, kausi.alkaa());
        valinnat.aseta(RaporttiValinnat::LoppuPvm, kausi.paattyy());
        if( tyyppi == QStringLiteral("tase")) {
            valinnat.lisaaSarake(RaporttiValintaSarake(kausi.paattyy()));
            if( vertailu) valinnat.lisaaSarake(RaporttiValintaSarake(edellinen.paattyy()));
        } else {
            valinnat.lisaaSarake(RaporttiValintaSarake(kausi.alkaa(), kausi.paattyy()));
            if( vertailu) valinnat.lisaaSarake(RaporttiValintaSarake(edellinen.alkaa(), edellinen.paattyy()));
        }
        const QString polku = QDir(kansio).filePath(
                Varastonmuutos::kaanna(kieli, tyyppi == QStringLiteral("tase") ? QT_TR_NOOP("Tase %1.pdf") : QT_TR_NOOP("Tuloslaskelma %1.pdf"), "TilinPaattaja").arg(vuosi));
        RaportinLaatija* laatija = new RaportinLaatija(this);
        connect(laatija, &RaportinLaatija::raporttiValmis, this,
                [laatija, polku, valmis](const RaportinKirjoittaja& kirjoittaja, const RaporttiValinnat&) {
            QFile tiedosto(polku);
            const bool ok = tiedosto.open(QIODevice::WriteOnly) && tiedosto.write(kirjoittaja.pdf(false, true)) > 0;
            laatija->deleteLater();
            valmis(ok ? polku : QString());
        });
        connect(laatija, &RaportinLaatija::tyhjaRaportti, this, [laatija, valmis](const RaporttiValinnat&) {
            laatija->deleteLater();
            valmis(QString());
        });
        laatija->laadi(valinnat);
    }

    // Varastoluettelo (sama PDF kuin varastonmuutoksen dialogista)
    Varastonmuutos* varasto = new Varastonmuutos(kp()->tilikaudet()->tilikausiPaivalle(kausi.paattyy()), this);
    connect(varasto, &Varastonmuutos::pdfValmis, this, valmis);
    varasto->vieListaPdf(QDir(kansio).filePath(Varastonmuutos::kaanna(kieli, QT_TRANSLATE_NOOP("Varastonmuutos", "Inventaario %1.pdf")).arg(vuosi)), kieli);
}

TilinPaattaja::~TilinPaattaja()
{
    kp()->settings()->setValue("TilinpaatosDialogi", saveGeometry());
    delete ui;
}

void TilinPaattaja::changeEvent(QEvent *event)
{
    QDialog::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        ui->retranslateUi(this);
        // Vain tekstit käännetään uudelleen: kielen vaihto ei muuta tilikauden
        // tietoja, joten palvelimelta ei haeta mitään. paivitaDialogi() teki
        // kaksi pyyntöä ja tilikausien päivityksen jokaisella LanguageChange-
        // tapahtumalla; toistuvissa kielitapahtumissa tästä tuli satoja
        // pyyntöjä minuutissa, jotka peruivat toisiaan ja jumittivat ohjelman.
        paivitaTekstit();
        if( !data_.isEmpty() ) {
            QVariant data = data_;
            dataSaapuu(&data);
        }
    }
}

void TilinPaattaja::paivitaTekstit()
{
    // Yrityksen nimi ikkunan otsikkoon (retranslateUi palauttaa pelkän otsikon)
    const QString yritys = kp()->asetukset()->nimi();
    if( !yritys.isEmpty() && !windowTitle().endsWith(yritys))
        setWindowTitle(windowTitle() + QStringLiteral(" – ") + yritys);

    ui->otsikkoLabel->setText(tr("Tilinpäätös tilikaudelle %1 - %2")
                              .arg(tilikausi.alkaa().toString("dd.MM.yyyy"),
                              tilikausi.paattyy().toString("dd.MM.yyyy")));

    // Vain lyhyt huomautus keskeneräisestä kaudesta; pitkä kehotus ja
    // alv-muistutus poistettu (alv-tilanne näkyy ALV-sivulla)
    const bool kesken = kp()->paivamaara() < tilikausi.paattyy();
    ui->varoKuvake->setVisible( kesken );
    ui->varoLabel->setText( kesken ? QStringLiteral("<b>%1</b>").arg(tr("Tilikausi on vielä kesken")) : QString() );

    // Poistot näkyvät "Tilinpäätöksen tila" -ryhmässä, ei omana vaiheenaan
    ui->poistoLabel->setVisible(false);
    ui->label_3->setText(tr("Tee tarvittavat tilinpäätöksen oikaisut"));

    // Jaksotusten käyttöohje vaiheen 2 alle

    // Vaiheiden numerointi näkyvien rivien mukaan: käännöksen alussa oleva
    // numero ("3. ...") korvataan juoksevalla numerolla, käännökset säilyvät
    {
        static const QRegularExpression numero(QStringLiteral("^\\s*\\d+\\.\\s*"));
        int n = 0;
        for( QLabel* vaihe : vaiheet() ) {
            if( !vaihe || !vaihe->isVisibleTo(this) )
                continue;
            QString teksti = vaihe->text();
            teksti.remove(numero);
            vaihe->setText(QStringLiteral("%1. %2").arg(++n).arg(teksti.trimmed()));
        }
    }

    if( tilaRyhma_ ) {
        tilaRyhma_->setTitle(tr("Tilinpäätöksen tila"));
        jaksoLabel_->setText(tr("Jaksotukset"));
        poistoLabel_->setText(tr("Poistot"));
        veroLabel_->setText(tr("Tulovero"));
        varastoLabel_->setText(tr("Varastonmuutos"));
        tulosLabel_->setText(tr("Tilikauden tulos"));
    }
    tasaaSarakkeet();
    naytaTilannetiedot();
}

QList<QLabel*> TilinPaattaja::vaiheet() const
{
    // Vaiheet näyttöjärjestyksessä
    return { ui->label, ui->poistoLabel, ui->label_2, ui->label_3, ui->label_4, ui->label_9,
             ui->label_5, ui->label_6, ui->label_7, ui->yksityistiliLabel, ui->vahvistaLabel };
}

void TilinPaattaja::tasaaSarakkeet()
{
    // Kaksi saraketta kaikissa ryhmissä: vasemman sarakkeen otsikot yhtä
    // leveiksi, jotta oikean sarakkeen sisältö alkaa samasta kohdasta
    QList<QLabel*> otsikot = vaiheet();
    if( tilaRyhma_ )
        otsikot << jaksoLabel_ << poistoLabel_ << varastoLabel_ << veroLabel_ << tulosLabel_;
    int leveys = 0;
    for( QLabel* l : std::as_const(otsikot) ) {
        if( !l ) continue;
        l->setMinimumWidth(0);
        if( l->isVisibleTo(this) )
            leveys = qMax(leveys, l->sizeHint().width());
    }
    for( QLabel* l : std::as_const(otsikot) )
        if( l ) l->setMinimumWidth(leveys);
}

void TilinPaattaja::paivitaDialogi()
{
    // Haetaan tilikausi uudelleen tietokannasta siltä varalta, että vaikkapa
    // poistotieto olisi päivittynyt ...

    tilikausi = kp()->tilikaudet()->tilikausiPaivalle( tilikausi.paattyy() );

    bool lukittu = kp()->tilitpaatetty() >= tilikausi.paattyy();

    // Vanhat tilatiedot pois, ettei lukitsemisen tarkistus käytä niitä
    data_.clear();
    saldot_.clear();
    dataVirhe_ = false;
    saldoVirhe_ = false;
    seuraavaVirhe_ = false;

    paivitaTekstit();

    ui->valmisteluRyhma->setEnabled( !lukittu);
    ui->lukitseNappi->setVisible(!lukittu);
    ui->lukitseTehty->setVisible(lukittu);
    ui->lukittuLabel->setVisible(lukittu);
    ui->tilinpaatosNappi->setEnabled(lukittu);

    KpKysely *kysely = kpk(QString("/tilikaudet/%1").arg(tilikausi.paattyy().toString(Qt::ISODate)));
    connect( kysely, &KpKysely::vastaus, this, &TilinPaattaja::dataSaapuu);
    connect( kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
        // Tila näytetään epäonnistuneena, ei jäädä "Haetaan..."-tilaan
        dataVirhe_ = true;
        naytaTilannetiedot();
        QMessageBox::critical(this, tr("Tilikauden tietojen hakeminen epäonnistui"), tr("%1 %2").arg(koodi).arg(selitys));
    });
    kysely->kysy();

    tilinpaatosOlemassa_ = false;
    KpKysely* tkysely = kpk(QString("/liitteet/0/TP_%1").arg(tilikausi.paattyy().toString(Qt::ISODate)), KpKysely::GET);
    connect( tkysely, &KpKysely::vastaus, this, [this, lukittu] () {
        this->ui->tulostaNappi->setEnabled(lukittu);
        this->ui->vahvistaNappi->setEnabled(lukittu);
        tilinpaatosOlemassa_ = true;
    });
    tkysely->kysy();

    haeTilannetiedot();

    kp()->tilikaudet()->paivita();
}

void TilinPaattaja::haeTilannetiedot()
{
    KpKysely* kysely = kpk(QStringLiteral("/saldot"));
    kysely->lisaaAttribuutti("pvm", tilikausi.paattyy());
    connect( kysely, &KpKysely::vastaus, this, [this](QVariant* data) {
        saldot_ = data ? data->toMap() : QVariantMap();
        naytaTilannetiedot();
    });
    connect( kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
        qWarning() << "TilinPaattaja: saldojen haku epäonnistui" << koodi << selitys;
        saldoVirhe_ = true;
        naytaTilannetiedot();
    });
    kysely->kysy();

    // Lukitulla kaudella tarkistetaan myös siirto: seuraavan kauden ensimmäisen
    // päivän "edellisten tilikausien tulos" = tämän kauden lopun saldo + tulos
    seuraavaSaldot_.clear();
    if( kp()->tilitpaatetty() >= tilikausi.paattyy() ) {
        KpKysely* seuraava = kpk(QStringLiteral("/saldot"));
        seuraava->lisaaAttribuutti("pvm", tilikausi.paattyy().addDays(1));
        connect( seuraava, &KpKysely::vastaus, this, [this](QVariant* data) {
            seuraavaSaldot_ = data ? data->toMap() : QVariantMap();
            naytaTilannetiedot();
        });
        connect( seuraava, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
            qWarning() << "TilinPaattaja: seuraavan kauden saldojen haku epäonnistui" << koodi << selitys;
            seuraavaVirhe_ = true;
            naytaTilannetiedot();
        });
        seuraava->kysy();
    }
}

void TilinPaattaja::naytaTilannetiedot()
{
    if( !poistoTila_ || !varastoTila_ || !tulosTila_ || !jaksoTila_ || !veroTila_ )
        return;
    const QString virheTeksti = QStringLiteral("<span style='color:#b91c1c'>%1</span>").arg(tr("Tilan haku epäonnistui"));
    if( saldot_.isEmpty() ) {
        const QString haetaan = QStringLiteral("<span style='color:gray'>%1</span>").arg(tr("Haetaan..."));
        for( QLabel* l : {poistoTila_, varastoTila_} )
            l->setText(saldoVirhe_ ? virheTeksti : haetaan);
        for( QLabel* l : {jaksoTila_, veroTila_} )
            l->setText(dataVirhe_ ? virheTeksti : haetaan);
        if( saldoVirhe_ ) tulosTila_->setText(virheTeksti); else tulosTila_->clear();
        return;
    }
    auto saldo = [this](int tili) { return Euro::fromVariant(saldot_.value(QString::number(tili))); };
    const QString ok = QStringLiteral("<span style='color:#15803d'>&#10004;</span> ");
    const QString kesken = QStringLiteral("<span style='color:#b45309'>&#9888;</span> ");
    const QString eiOle = QStringLiteral("<span style='color:gray'>&#8212; %1</span>");

    // Jaksotukset ja tulovero: tila palvelimen tilikausitiedoista (kirjattu /
    // kirjattavaa / ei mitään)
    if( data_.isEmpty() ) {
        const QString t = dataVirhe_ ? virheTeksti : QStringLiteral("<span style='color:gray'>%1</span>").arg(tr("Haetaan..."));
        jaksoTila_->setText(t);
        veroTila_->setText(t);
    } else {
        const QVariant jaksot = data_.value("jaksotukset");
        if( jaksot.toString() == QLatin1String("kirjattu") )
            jaksoTila_->setText(ok + tr("Jaksotukset kirjattu"));
        else if( !jaksot.toList().isEmpty() || data_.contains("verosaaminen") )
            jaksoTila_->setText(kesken + tr("Jaksotukset kirjaamatta"));
        else
            jaksoTila_->setText(eiOle.arg(tr("Ei jaksotettavaa")));

        const QString muoto = kp()->asetukset()->asetus(AsetusModel::Muoto);
        const QVariant vero = data_.value("tulovero");
        if( muoto == "ay" || muoto == "ky" || muoto == "tmi" )
            veroTila_->setText(eiOle.arg(tr("Tuloverotus yrittäjän verotuksessa")));
        else if( vero.toString() == QLatin1String("kirjattu") )
            veroTila_->setText(ok + tr("Tulovero kirjattu"));
        else if( qAbs(vero.toMap().value("tulo").toDouble()) < 1e-3 )
            veroTila_->setText(eiOle.arg(tr("Ei verotettavaa tuloverossa")));
        else
            veroTila_->setText(kesken + tr("Tulovero kirjaamatta"));
    }

    // Poistot: tuloslaskelman saldo on kredit - debet, joten kulu on negatiivinen
    Euro poistot;
    for( auto it = saldot_.cbegin(); it != saldot_.cend(); ++it ) {
        const Tili* tili = kp()->tilit()->tili(it.key().toInt());
        if( tili && tili->onko(TiliLaji::POISTO) )
            poistot -= Euro::fromVariant(it.value());
    }
    const QVariant poistoData = data_.value("poistot");
    if( poistot )
        poistoTila_->setText(ok + tr("Poistot kirjattu: %1").arg(poistot.display()));
    else if( poistoData.toString() != QLatin1String("kirjattu") && !poistoData.toList().isEmpty() )
        poistoTila_->setText(kesken + tr("Poistot kirjaamatta"));
    else
        poistoTila_->setText(eiOle.arg(tr("Ei poistettavaa")));

    // Varastonmuutos: muutostilien saldo (kredit - debet) = varaston lisäys
    Euro muutos;
    Euro varasto;
    QSet<int> muutostilit;
    for( int vtili : Varastonmuutos::varastotilit() ) {
        varasto += saldo(vtili);
        muutostilit.insert(Varastonmuutos::muutostili(vtili));
    }
    for( int mtili : std::as_const(muutostilit) )
        muutos += saldo(mtili);
    if( muutos )
        varastoTila_->setText(ok + tr("Varastonmuutos kirjattu: %1").arg(muutos.display()));
    else if( varasto )
        varastoTila_->setText(kesken + tr("Varastonmuutos kirjaamatta (varasto taseessa %1)").arg(varasto.display()));
    else
        varastoTila_->setText(eiOle.arg(tr("Ei varastoa")));

    // Tilikauden tulos näkyy taseessa tilikauden tulos -tilillä koko kauden
    // ajan; edellisten tilikausien tulokseen se siirtyy vasta tilikauden
    // päätyttyä (seuraavan kauden alussa) automaattisesti, ilman kirjausta.
    const Tili tulostili = kp()->tilit()->tiliTyypilla(TiliLaji::KAUDENTULOS);
    const Tili edellisettili = kp()->tilit()->tiliTyypilla(TiliLaji::EDELLISTENTULOS);
    const Euro tulos = saldo(tulostili.numero());
    const QString tulosNimi = QStringLiteral("%1 %2").arg(tulostili.numero()).arg(tulostili.nimi()).toHtmlEscaped();
    const QString edellisetNimi = QStringLiteral("%1 %2").arg(edellisettili.numero()).arg(edellisettili.nimi()).toHtmlEscaped();
    const bool paattynyt = kp()->tilitpaatetty() >= tilikausi.paattyy();
    const bool tappio = tulos < Euro::Zero;
    if( paattynyt ) {
        const QString edKey = QString::number(edellisettili.numero());
        if( !seuraavaSaldot_.contains(edKey) ) {
            tulosTila_->setText(seuraavaVirhe_ ? virheTeksti
                                : QStringLiteral("<span style='color:gray'>%1</span>").arg(tr("Tarkistetaan siirtoa...")));
        } else {
            // Saldot ovat kredit - debet: tappio ja kertynyt tappio negatiivisia
            const Euro odotettu = saldo(edellisettili.numero()) + tulos;
            const Euro seuraava = Euro::fromVariant(seuraavaSaldot_.value(edKey));
            if( seuraava == odotettu )
                tulosTila_->setText(ok + ( tappio
                    ? tr("Tilikauden tappio %1 on siirretty tilille %2. Seuraavan tilikauden alussa saldo on %3.")
                    : tr("Tilikauden voitto %1 on siirretty tilille %2. Seuraavan tilikauden alussa saldo on %3.") )
                        .arg(tulos.display(), edellisetNimi, seuraava.display()));
            else
                tulosTila_->setText(kesken + tr("Tuloksen siirto ei täsmää: tilin %1 saldo seuraavan tilikauden alussa on %2, odotettu %3 (erotus %4).")
                        .arg(edellisetNimi, seuraava.display(), odotettu.display(), (seuraava - odotettu).display()));
        }
    }
    else
        tulosTila_->setText( ( tappio
            ? tr("Tappio tähän mennessä %1, taseessa tilillä %2. Siirtyy tilille %3 automaattisesti tilikauden päätyttyä.")
            : tr("Voitto tähän mennessä %1, taseessa tilillä %2. Siirtyy tilille %3 automaattisesti tilikauden päätyttyä.") )
                .arg(tulos.display(), tulosNimi, edellisetNimi));
}

QStringList TilinPaattaja::keskeneraiset() const
{
    // Samat tarkistukset kuin tila-ryhmässä (naytaTilannetiedot): rivit, joilla
    // on keskeneräisyyden varoitusmerkki, pelkkänä tekstinä
    QStringList lista;
    // Tila ei vielä latautunut (tai haku epäonnistui): ei voida todeta valmiiksi
    if( dataVirhe_ || saldoVirhe_ ) {
        lista << tr("Tilan haku epäonnistui");
        return lista;
    }
    if( data_.isEmpty() || saldot_.isEmpty() ) {
        lista << tr("Tilinpäätöksen tilaa ei ole vielä haettu – tarkista tila ennen lukitsemista");
        return lista;
    }
    static const QString merkki = QStringLiteral("&#9888;");
    for( QLabel* l : {jaksoTila_, poistoTila_, varastoTila_, veroTila_} ) {
        if( !l || !l->text().contains(merkki) )
            continue;
        QTextDocument doc;
        doc.setHtml(l->text());
        lista << doc.toPlainText().remove(QChar(0x26A0)).trimmed();
    }
    return lista;
}

void TilinPaattaja::lukitse()
{
    if( ui->varoLabel->text().length())
    {
        // Lisävaroitus jos huomioitavaa ...

        QString varoitus = tr("<p><b>Haluatko todella lukita tilikauden alla olevista varoituksista "
                              "huolimatta: </b></p> %1").arg(ui->varoLabel->text());
        if( QMessageBox::critical(this, tr("Tilinpäätöksen laatiminen"),
                                  varoitus, QMessageBox::Yes | QMessageBox::Cancel) != QMessageBox::Yes )
            return;
    }
    // Kesken jääneet tilinpäätöskirjaukset (tila-ryhmän varoitukset):
    // luetellaan ja kysytään vielä kerran ennen lukitsemista
    const QStringList kesken = keskeneraiset();
    if( !kesken.isEmpty() &&
        QMessageBox::warning(this, tr("Tilinpäätöksen laatiminen"),
            tr("Seuraavat tilinpäätöskirjaukset ovat vielä kesken:") + QStringLiteral("\n\n• ") +
            kesken.join(QStringLiteral("\n• ")) + QStringLiteral("\n\n") +
            tr("Lukitaanko tilikausi silti?"),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes )
        return;

    // Ilmoittamaton alv-kausi (tyypillisesti joulukuu / Q4, eräpäivä vasta
    // helmikuussa): lukitun tilikauden kaudelle ei voi enää kirjata laskelmaa
    if( !AlvSivu::lukitusAlvVaroitusHyvaksytty(this, tilikausi.alkaa(), tilikausi.paattyy()))
        return;

    // Sitten kirjanpidon lukitseminen ja siihen liittyvä varoitus
    QDialog dlg(this);
    Ui::LukitseTilikausi ui;
    ui.setupUi( &dlg );
    if( dlg.exec() != QDialog::Accepted)
        return;

    // Lukitaan tilikausi!
    kp()->asetukset()->aseta("TilitPaatetty", tilikausi.paattyy());
    // Laaditaan arkisto
    if( QMessageBox::question(this, tr("Tilikauden lukitseminen"),
                              tr("Haluatko muodostaa lukitusta tilikaudesta sähköisen arkiston?"),
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::Yes) == QMessageBox::Yes)
        arkistosivu->teeArkisto(tilikausi);

    if( tilinpaatosOlemassa_ ) {
        QMessageBox::information(this, tr("Tilinpäätöksen päivittäminen"),
                                tr("Jos olet muokannut tilinpäätökseen vaikuttavia tietoja, muodosta tilinpäätösdokumentti uudelleen <b>Liitetiedot</b>-kohdasta."));
    }

    paivitaDialogi();
}

void TilinPaattaja::teePoistot()
{
    Poistaja *poistaja = new Poistaja(this);
    connect( poistaja, &Poistaja::poistettu, this, &TilinPaattaja::paivitaDialogi);
    poistaja->teepoistot(tilikausi, data_.value("poistot").toList());
}

void TilinPaattaja::teeJaksotukset()
{
    Jaksottaja *jaksottaja = new Jaksottaja(this);
    connect( jaksottaja, &Jaksottaja::jaksotettu, this, &TilinPaattaja::paivitaDialogi);
    jaksottaja->teeJaksotukset(tilikausi, data_.value("jaksotukset").toList(), data_.value("verosaaminen").toDouble());
}

void TilinPaattaja::kirjaaTulovero()
{
    TuloveroDialog *dlg = new TuloveroDialog(this);
    connect(dlg, &TuloveroDialog::tallennettu, this, &TilinPaattaja::paivitaDialogi);
    dlg->alusta( data_.value("tulovero").toMap(), tilikausi);
    dlg->show();
}

void TilinPaattaja::muokkaa()
{
    TilinpaatosEditori *editori = new TilinpaatosEditori(tilikausi, this );
    connect( editori, &TilinpaatosEditori::tallennettu, this, &TilinPaattaja::paivitaDialogi );

    connect( this, SIGNAL(vahvistettu()), editori, SLOT(close()));

    editori->show();
    editori->move( parentWidget()->mapToGlobal( QPoint(25,25) ) );
    editori->resize( parentWidget()->size() );


}

void TilinPaattaja::esikatsele()
{
    // Avataan tilinpäätös
    NaytinIkkuna::naytaLiite(0, QString("TP_%1").arg(tilikausi.paattyy().toString(Qt::ISODate)) );
}

void TilinPaattaja::mappi()
{
    AineistoDialog* aineisto = new AineistoDialog();
    aineisto->aineisto(tilikausi.alkaa(),
                       kp()->asetukset()->asetus(AsetusModel::TilinpaatosKieli));
}

void TilinPaattaja::vahvista()
{
    if( QMessageBox::question(this, tr("Vahvista tilinpäätös"),
                              tr("Onko tilinpäätös vahvistettu lopulliseksi?\n"
                                 "Vahvistettua tilinpäätöstä ei voi enää muokata.")) != QMessageBox::Yes)
        return;

    tilikausi.set("vahvistettu", kp()->paivamaara());
    tilikausi.tallenna();
    emit kp()->onni("Tilinpäätös vahvistettu", Kirjanpito::Onnistui);
    emit vahvistettu();
    close();
}

void TilinPaattaja::paataYksityisTilit()
{
    // Tilikauden tiedot haetaan uudelleen: ei päätetä tyhjillä saldoilla
    if( data_.isEmpty() ) {
        QMessageBox::information(this, tr("Yksityistilien päättäminen"),
                                 dataVirhe_ ? tr("Tilan haku epäonnistui")
                                            : tr("Tilikauden tietoja haetaan vielä. Yritä hetken kuluttua uudelleen."));
        return;
    }
    YksityistilienPaattaja *dlg = new YksityistilienPaattaja(this);
    const QVariant map = data_.value("yksityistilit");
    dlg->alusta(tilikausi, map.toMap());
    connect( dlg, &YksityistilienPaattaja::tallennettu, this, &TilinPaattaja::paivitaDialogi);
    dlg->show();
}

void TilinPaattaja::dataSaapuu(QVariant *data)
{
    data_ = data->toMap();

    bool poistotkirjattu = data_.value("poistot").toString() == "kirjattu";
    bool eipoistoja = data_.value("poistot").toList().isEmpty();

    // Poistojen tila näytetään "Tilinpäätöksen tila" -ryhmässä; vanhat
    // nappi ja merkit pysyvät piilossa
    Q_UNUSED(eipoistoja)


    bool jaksotuksetkirjattu = data_.value("jaksotukset").toString() == "kirjattu";
    bool eijaksotuksia = data_.value("jaksotukset").toList().isEmpty() &&
            !data_.contains("verosaaminen");
    bool kppaattyy = kp()->tilikaudet()->kirjanpitoLoppuu() == tilikausi.paattyy();

    ui->eiJaksotettavaaLabel->setVisible( !jaksotuksetkirjattu && eijaksotuksia);
    ui->jaksotTehty->setVisible( jaksotuksetkirjattu );
    ui->jaksotKirjattuLabel->setVisible( jaksotuksetkirjattu );
    ui->jaksotusNappi->setVisible(!jaksotuksetkirjattu && !eijaksotuksia && !kppaattyy);
    ui->jaksoStop->setVisible(kppaattyy && !eijaksotuksia);
    ui->jaksoAvaa->setVisible(kppaattyy && !eijaksotuksia);


    bool verokirjattu = data_.value("tulovero").toString() == "kirjattu";
    bool eiverotettavaa = qAbs(data_.value("tulovero").toMap().value("tulo").toDouble()) < 1e-3;
    const QString& muoto = kp()->asetukset()->asetus(AsetusModel::Muoto);
    bool vaaramuoto = muoto == "ay" || muoto == "ky"
            || muoto == "tmi";

    if( vaaramuoto )
        ui->eiveroaLabel->setText(tr("Tuloverotus yrittäjän verotuksessa"));
    else if( eiverotettavaa)
        ui->eiveroaLabel->setText(tr("Ei verotettavaa tuloverossa"));
    ui->eiveroaLabel->setVisible(!verokirjattu && (vaaramuoto || eiverotettavaa));
    ui->veroTehty->setVisible(verokirjattu);
    ui->veroKirjattuLabel->setVisible(verokirjattu);
    ui->tuloveroNappi->setVisible(!verokirjattu && !eiverotettavaa && !vaaramuoto);

    const int tilioimattomia = data_.value("tilioimatta").toInt();
    ui->tilioimattaFrame->setVisible(tilioimattomia);
    if( tilioimattomia ) {
        ui->lukitseNappi->setEnabled(false);
    }

    ui->yksityistiliGroup->setVisible( muoto == "tmi" );
    const bool yksityistilitPaatetty = data_.value("yksityistilit").toString() == "kirjattu";
    bool lukittu = kp()->tilitpaatetty() >= tilikausi.paattyy();

    ui->yksityistiliCheck->setVisible(yksityistilitPaatetty);
    ui->yksityistiliTehtyLabel->setVisible(yksityistilitPaatetty);
    ui->yksityistiliButton->setVisible(!yksityistilitPaatetty);
    ui->yksityistiliButton->setEnabled(!kppaattyy && lukittu);
    ui->yksityistilitStop->setVisible(kppaattyy);
    ui->yksityistilitStopLabel->setVisible(kppaattyy);
    if( muoto == "tmi") {
        ui->vahvistaLabel->setText(tr("11. Lukitse tilinpäätös"));
    }

    // Näkyvät vaiheet voivat muuttua (yksityistilit) -> numerointi ja tilat uudelleen
    paivitaTekstit();

}
