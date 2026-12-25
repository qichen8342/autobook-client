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

#include <QFileDialog>
#include <QFile>
#include <QImage>
#include <QPixmap>
#include <QSettings>
#include <QMessageBox>
#include <QDir>
#include <QFileInfo>
#include <QSignalBlocker>
#include <QFormLayout>
#include <QLabel>

#include "perusvalinnat.h"
#include "ui_perusvalinnat.h"
#include "arkistoija/arkistohakemistodialogi.h"

#include "db/kirjanpito.h"
#include "sqlite/sqlitemodel.h"
#include "pilvi/pilvimodel.h"
#include "db/yhteysmodel.h"
#include "validator/ytunnusvalidator.h"

#include "kieli/kielet.h"
#include "extra/aliasdialog.h"
#include "testing/integrationtesthooks.h"
#include "tools/autoupdater.h"
#include "versio.h"

Perusvalinnat::Perusvalinnat() :
    TallentavaMaaritysWidget(nullptr),
    ui(new Ui::Perusvalinnat)
{
    ui->setupUi(this);    

    // Yritysmuoto lukitaan pilvikirjanpidossa, kun se on kerran asetettu:
    // tilauksen hinta määräytyy sen mukaan (päätös 2026-12-25)
    muotoInfo_ = new QLabel(tr("Valinnan jälkeen ei voi muuttaa. Ota tarvittaessa yhteyttä asiakaspalveluun."), this);
    muotoInfo_->setWordWrap(true);
    muotoInfo_->setStyleSheet(QStringLiteral("color: palette(mid);"));
    muotoInfo_->hide();
    {
        int rivi = -1;
        QFormLayout::ItemRole rooli;
        ui->formLayout->getWidgetPosition(ui->muotoCombo, &rivi, &rooli);
        if( rivi >= 0 )
            ui->formLayout->insertRow(rivi + 1, QString(), muotoInfo_);
    }

    connect( ui->hakemistoNappi, &QPushButton::clicked, this, &Perusvalinnat::avaaHakemisto );
    connect( ui->avaaArkistoNappi, &QPushButton::clicked, this, [this] { kp()->avaaUrl( QUrl("file://" + ui->arkistoEdit->text(), QUrl::TolerantMode) ); });
    connect( ui->vaihdaArkistoNappi, &QPushButton::clicked, this, &Perusvalinnat::vaihdaArkistoHakemisto);
    // "Vastuu kirjanpidosta" -ilmoitusta ei enää näytetä harjoittelutilan poistossa
    // connect( ui->harjoitusCheck, &QPushButton::clicked, this, &Perusvalinnat::naytaVastuu);
    connect( ui->aliasButton, &QPushButton::clicked, this, &Perusvalinnat::vaihdaAlias);
    connect( ui->paivitaNappi, &QPushButton::clicked, this, [] { AutoUpdater::tarkistaPaivitykset(); });

    // kp()->kaanna() (tulkki.json) eikä tr() -- näiden merkkijonojen
    // olemassa oleva .ts-käännös ei tavoittanut kaikkia kieliä (esim. zh),
    // joten käytetään samaa dynaamista käännösmekanismia kuin muualla tässä
    // asetussivujen "sivun otsikko" -korjauksessa.
    auto paivitaNapinTeksti = [this] {
        ui->paivitaNappi->setText( AutoUpdater::instance()->paivitysSaatavilla() ?
                                        kp()->kaanna("Asenna päivitys") : kp()->kaanna("Tarkista päivitykset") );
    };
    connect( AutoUpdater::instance(), &AutoUpdater::tilaMuuttui, this, paivitaNapinTeksti );
    paivitaNapinTeksti();

    ui->versioLabel->setText( kp()->kaanna("Käytössä versio %1").arg( QString(KITSAS_VERSIO) ) );

#ifndef Q_OS_WIN
    // WinSparkle-pohjainen automaattipäivitys on toistaiseksi vain Windowsilla.
    ui->paivitaNappi->setEnabled(false);
    ui->paivitaNappi->setToolTip(kp()->kaanna("Automaattinen päivitystarkistus on toistaiseksi saatavilla vain Windows-versiossa."));
#endif

    ui->ytunnusEdit->setValidator(new YTunnusValidator());

}

Perusvalinnat::~Perusvalinnat()
{
    delete ui;
}

void Perusvalinnat::changeEvent(QEvent *event)
{
    TallentavaMaaritysWidget::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        ui->retranslateUi(this);
        ui->avaaArkistoNappi->setEnabled(!ui->arkistoEdit->text().isEmpty());
        ui->alvAlkaaEdit->setEnabled(ui->alvCheck->isChecked() && !alvLukittu_);
    }
}

bool Perusvalinnat::nollaa()
{
    TallentavaMaaritysWidget::nollaa();
    // Edellisen YTJ-haun lukitukset pois; uusi haku lukitsee tarvittaessa
    alvLukittu_ = false;
    ui->palkkaIlmoitusCheck->setEnabled(true);
    ui->alvPaattyyEdit->setEnabled( ui->alvCheck->isChecked() );
    ui->alvCheck->setToolTip(QString());
    ui->palkkaIlmoitusCheck->setToolTip(QString());

    connect( ui->laajuusCombo, &QComboBox::currentTextChanged, this, &Perusvalinnat::alvilaajuudesta);

    SQLiteModel *sqlite = qobject_cast<SQLiteModel*>( kp()->yhteysModel() );
    if( sqlite ) {
        ui->sijaintiLabel->setText( sqlite->tiedostopolku() );

        ui->aliasLabel->hide();
        ui->aliasEdit->hide();
        ui->aliasButton->hide();
    } else {
        ui->sijaintiLabel->hide();
        ui->hakemistoNappi->hide();
        ui->tsLabel->hide();

        ui->aliasLabel->hide();
        ui->aliasEdit->hide();
        ui->aliasButton->hide();

        // Alias toistaiseksi poissa käytöstä
        // ui->aliasEdit->setText( kp()->pilvi()->pilvi().alias() );
    }    

    ui->karttaInfo->setText( QString("%1 %2")
                             .arg(kp()->asetukset()->asetus(AsetusModel::Tilikartta), kp()->asetukset()->pvm(AsetusModel::TilikarttaPvm).toString("dd.MM.yyyy")));
    ui->alvAlkaaEdit->setEnabled( ui->alvCheck->isChecked());

    const bool muotoLukittu = qobject_cast<PilviModel*>(kp()->yhteysModel())
            && !kp()->asetukset()->asetus(AsetusModel::Muoto).isEmpty();
    ui->muotoCombo->setEnabled(!muotoLukittu);
    muotoInfo_->setVisible(muotoLukittu);

    ui->arkistoEdit->setText(kp()->settings()->value("arkistopolku/" + kp()->asetukset()->uid()).toString());
    ui->avaaArkistoNappi->setEnabled( !ui->arkistoEdit->text().isEmpty() );

    if( kp()->yhteysModel() ) {
        KpKysely* kokokysely = kpk("/info");
        connect(kokokysely, &KpKysely::vastaus, this, &Perusvalinnat::kokoSaapuu);
        connect(kokokysely, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
            qWarning() << "Perusvalinnat: kirjanpidon koon haku epäonnistui" << koodi << selitys;
        });
        kokokysely->kysy();
    } else if( IntegrationTestHooks::mode() ) {
        ui->kokoEdit->setText(tr("N/A"));
    }

    ui->alvAlkaaEdit->setNullable(false);
    ui->alvPaattyyEdit->setNullable(true);

    ui->alvCheck->setEnabled(qobject_cast<PilviModel*>(kp()->yhteysModel()) == nullptr || kp()->pilvi()->pilvi().vat() ||
                             kp()->asetukset()->onko(AsetusModel::AlvVelvollinen));

    haeRekisterit();

    return true;
}

void Perusvalinnat::haeRekisterit()
{
    // Rekisteritiedot (YTJ) samalla periaatteella kuin alv-kausi: kun ne
    // saadaan, ne korvaavat asetuksen ja valinta lukitaan; muuten käyttäjä
    // valitsee itse. Vain pilvikirjanpidolle.
    PilviModel* pilvi = qobject_cast<PilviModel*>(kp()->yhteysModel());
    if( !pilvi || pilvi->pilvi().id() <= 0 )
        return;
    const QString palvelu = pilvi->service(QStringLiteral("vero"));
    if( palvelu.isEmpty() )
        return;
    KpKysely* kysely = kpk(palvelu + QStringLiteral("/info/registrations"));
    if( !kysely )
        return;
    const int kirjanpito = pilvi->pilvi().id();
    const int era = ++rekisteriEra_;      // vain uusimman haun vastaus käsitellään
    connect( kysely, &KpKysely::vastaus, this, [this, kirjanpito, era](QVariant* data) {
        if( !data || era != rekisteriEra_ || !kp()->pilvi() || kp()->pilvi()->pilvi().id() != kirjanpito )
            return;
        kasitteleRekisterit(data->toMap());
    });
    connect( kysely, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
        // Esim. palvelin ei vielä tue rajapintaa: valinnat jäävät käyttäjän hallintaan
        qWarning() << "Perusvalinnat: rekisteritietojen haku epäonnistui" << koodi << selitys;
    });
    kysely->kysy();
}

void Perusvalinnat::kasitteleRekisterit(const QVariantMap &tiedot)
{
    const bool ytj = tiedot.value("Source").toString() == QLatin1String("ytj");
    const QString tarkistettu = QDate::fromString(tiedot.value("checkedAt").toString().left(10), Qt::ISODate)
                                    .toString("dd.MM.yyyy");

    if( !ytj ) {
        // Tietoa ei saatu: ei täytetä mitään asetuksista, valinnat vapaina
        const QString vihje = tr("Rekisteritietoa ei saatu YTJ:stä, valinta perustuu kirjanpidon asetukseen.");
        ui->alvCheck->setToolTip(vihje);
        ui->palkkaIlmoitusCheck->setToolTip(vihje);
        return;
    }

    const QVariantMap alv = tiedot.value("vat").toMap();
    const QVariantMap tyonantaja = tiedot.value("employer").toMap();

    const bool saaMuuttaa = kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::ASETUKSET);
    // Kaikki muutokset yhdellä PATCH-kutsulla: erilliset pyynnöt voisivat
    // saapua palvelimelle eri järjestyksessä kuin lomakkeen tallennus
    QVariantMap muutokset;
    auto lippu = [&](const QString& avain, const QVariant& arvo) {
        if( arvo.isNull() || kp()->asetukset()->onko(avain) == arvo.toBool() )
            return;
        muutokset.insert(avain, arvo.toBool() ? QVariant(QStringLiteral("ON")) : QVariant());
    };
    auto pvm = [&](const QString& avain, const QVariant& arvo) {
        const QDate paiva = QDate::fromString(arvo.toString().left(10), Qt::ISODate);
        if( !paiva.isValid() || kp()->asetukset()->pvm(avain) == paiva )
            return;
        muutokset.insert(avain, paiva.toString(Qt::ISODate));
    };
    lippu(QStringLiteral("AlvVelvollinen"), alv.value("registered"));
    pvm(QStringLiteral("AlvAlkaa"), alv.value("since"));
    if( alv.value("registered").toBool() && alv.value("until").isNull() ) {
        // Rekisteröinti voimassa ilman päättymistä: vanha päättymispäivä pois
        if( kp()->asetukset()->onko(QStringLiteral("AlvLoppuu")) )
            muutokset.insert(QStringLiteral("AlvLoppuu"), QVariant());
    } else {
        pvm(QStringLiteral("AlvLoppuu"), alv.value("until"));
    }
    lippu(QStringLiteral("PalkkaIlmoitusVelvollinen"), tyonantaja.value("registered"));
    if( saaMuuttaa && !muutokset.isEmpty() )
        kp()->asetukset()->aseta(muutokset);

    // Kenttä, johon YTJ antoi vastauksen, asetetaan aina YTJ:n mukaiseksi
    // ennen lukitsemista (myös kun tallennettu asetus ei muuttunut, mutta
    // käyttäjä ehti muuttaa kenttää). Muut kentät jätetään ennalleen. Ilman
    // asetusoikeutta asetuksia ei kirjoiteta, joten kentät pidetään tallennetuissa
    // arvoissa, ettei sivu näytä muokatulta.
    if( saaMuuttaa ) {
        QSignalBlocker esto(ui->alvCheck);
        if( !alv.value("registered").isNull() )
            ui->alvCheck->setChecked( alv.value("registered").toBool() );
        const QDate alkaa = QDate::fromString(alv.value("since").toString().left(10), Qt::ISODate);
        if( alkaa.isValid() )
            ui->alvAlkaaEdit->setDate( alkaa );
        const QDate loppuu = QDate::fromString(alv.value("until").toString().left(10), Qt::ISODate);
        if( loppuu.isValid() )
            ui->alvPaattyyEdit->setDate( loppuu );
        else if( alv.value("registered").toBool() && alv.value("until").isNull() )
            ui->alvPaattyyEdit->setDate( QDate() );
    }
    if( !saaMuuttaa ) {
        // Ilman oikeutta lukittaviin kenttiin palautetaan tallennetut arvot,
        // ettei käyttäjän keskeneräinen muutos jää lukittuna lomakkeelle
        QSignalBlocker e1(ui->alvCheck), e2(ui->palkkaIlmoitusCheck);
        if( !alv.value("registered").isNull() ) {
            ui->alvCheck->setChecked( kp()->asetukset()->onko(QStringLiteral("AlvVelvollinen")) );
            ui->alvAlkaaEdit->setDate( kp()->asetukset()->pvm(QStringLiteral("AlvAlkaa")) );
            ui->alvPaattyyEdit->setDate( kp()->asetukset()->pvm(QStringLiteral("AlvLoppuu")) );
        }
        if( !tyonantaja.value("registered").isNull() )
            ui->palkkaIlmoitusCheck->setChecked( kp()->asetukset()->onko(QStringLiteral("PalkkaIlmoitusVelvollinen")) );
    }
    if( saaMuuttaa && !tyonantaja.value("registered").isNull() ) {
        QSignalBlocker esto(ui->palkkaIlmoitusCheck);
        ui->palkkaIlmoitusCheck->setChecked( tyonantaja.value("registered").toBool() );
    }

    QString vihje = tr("Tieto saadaan YTJ:stä (tarkistettu %1). Muutos tehdään Verohallinnossa tai YTJ:ssä.").arg(tarkistettu);
    if( !saaMuuttaa && !muutokset.isEmpty() )
        vihje += QStringLiteral("\n") + tr("YTJ:n tieto poikkeaa tallennetusta asetuksesta, mutta sinulla ei ole oikeutta päivittää asetuksia.");
    const bool alvTiedossa = !alv.value("registered").isNull();
    const bool tyonantajaTiedossa = !tyonantaja.value("registered").isNull();
    if( alvTiedossa ) {
        alvLukittu_ = true;
        ui->alvCheck->setEnabled(false);
        ui->alvAlkaaEdit->setEnabled(false);
        ui->alvPaattyyEdit->setEnabled(false);
        ui->alvCheck->setToolTip(vihje);
    }
    if( tyonantajaTiedossa ) {
        ui->palkkaIlmoitusCheck->setEnabled(false);
        ui->palkkaIlmoitusCheck->setToolTip(vihje);
    }
}

bool Perusvalinnat::onkoMuokattu()
{
    return TallentavaMaaritysWidget::onkoMuokattu() ;
}


bool Perusvalinnat::tallenna()
{
    // Tyhjä nimi tarkoittaa yleensä, ettei kirjanpidon asetuksia ole saatu
    // ladattua -- tyhjän lomakkeen tallentaminen pyyhkisi oikeat tiedot
    if( ui->organisaatioEdit->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, tr("Asetusten tallentaminen"),
                             tr("Organisaation nimi puuttuu. Kirjanpidon asetuksia ei ehkä ole ladattu oikein. "
                                "Avaa kirjanpito uudelleen ennen kuin tallennat asetuksia."));
        return false;
    }
    ui->ytunnusEdit->setText(ui->ytunnusEdit->text().simplified());

    // Jos muoto tai laajuus vaihtuu, vaikuttaa se tilikarttaan ja ehkä myös alviin
    TallentavaMaaritysWidget::tallenna();
    emit kp()->perusAsetusMuuttui();     // Uusi lataus, koska nimi tai kuva saattoi vaihtua!    
    kp()->tilit()->paivitaTilat();        

    return true;
}

void Perusvalinnat::alvilaajuudesta()
{
    // YTJ:n mukaan lukittua alv-tietoa ei muuteta tilikartan laajuuden mukaan
    if( alvLukittu_ )
        return;
    int laajuus = ui->laajuusCombo->currentData().toInt();
    int alvlaajuus = kp()->asetukset()->luku("alvlaajuus");
    ui->alvCheck->setChecked( laajuus >= alvlaajuus );
}



void Perusvalinnat::naytaVastuu(bool harjoitus)
{
    if( !harjoitus) {
        QMessageBox::warning(this,
                             tr("Vastuu kirjanpidosta"),
                             tr("Olet itse vastuussa kirjanpitosi oikeellisuudesta ja laillisuudesta sekä siitä, että kaikki verot maksetaan asianmukaisesti.\n\n"
                                "Ohjelmalla ei ole mitään takuuta. AutoBook Oy ei myöskään anna oikeudellista neuvontaa kirjanpidosta tai verotuksesta.\n\n"
                                "Käänny tarvittaessa kirjanpidon ammattilaisen puoleen"));
    }
}

void Perusvalinnat::vaihdaAlias()
{
    AliasDialog dlg(this);
    dlg.asetaAlias(kp()->pilvi()->pilvi().alias());
    if( dlg.exec() == QDialog::Accepted) {
        const QString& alias = dlg.alias();
        kp()->pilvi()->asetaAlias(alias);
        ui->aliasEdit->setText(alias);
    }
}

void Perusvalinnat::avaaHakemisto()
{
    QFileInfo info( ui->sijaintiLabel->text() );
    kp()->avaaUrl( QUrl("file://" + info.dir().absolutePath(), QUrl::TolerantMode));
}

void Perusvalinnat::vaihdaArkistoHakemisto()
{
    ui->arkistoEdit->setText( ArkistohakemistoDialogi::valitseArkistoHakemisto(this) );
    ui->avaaArkistoNappi->setEnabled( !ui->arkistoEdit->text().isEmpty());
}

void Perusvalinnat::kokoSaapuu(QVariant *data)
{
    QVariantMap map = data->toMap();
    long koko = map.value("koko").toInt();
    double megaa = koko / 1e6;
    ui->kokoEdit->setText(tr("%L1 Mt").arg(megaa,0,'f',1));

}
