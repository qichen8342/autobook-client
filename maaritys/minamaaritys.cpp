#include "minamaaritys.h"
#include "debugtrace.h"

#include "ui_minamaaritys.h"

#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"
#include "pilvi/pilvikayttaja.h"

#include "aloitussivu/salasananvaihto.h"
#include "tilaus/tilauswizard.h"
#include "tilaus/laskutustietodialog.h"
#include "aloitussivu/kaksivaihedialog.h"
#include "testing/integrationtesthooks.h"

#include <QMessageBox>

MinaMaaritys::MinaMaaritys() :
    ui{ new Ui::MinaMaaritys }
{
    ui->setupUi(this);
    // Laskujen kierto (hyväksyntä) ei ole AutoBookissa käytössä, joten kierron
    // sähköposti-ilmoitusten päivät piilotetaan (arvot säilyvät palvelimella)
    ui->paivaGroup->hide();

    // Two-factor auth / password-change section and the view-mode + order
    // sections are not in use -- hidden per explicit request rather than
    // removed, so the widgets and their connections stay intact underneath.
    ui->tunnistatumisGroup->hide();
    ui->nakymaGroup->hide();
    ui->tilausGroup->hide();

    connect( ui->salasanaNappi, &QPushButton::clicked, this, &MinaMaaritys::vaihdaSalasana);
    connect( ui->normaaliRadio, &QRadioButton::toggled, this, &MinaMaaritys::paivitaMoodi);
    connect( ui->toffeeRadio, &QRadioButton::toggled, this, &MinaMaaritys::paivitaMoodi);
    connect( ui->tilausButton, &QPushButton::clicked, this, &MinaMaaritys::tilausNappi);
    connect( ui->laskutusButton, &QPushButton::clicked, this, &MinaMaaritys::laskutusTiedot);

    connectMuutokset();
}

MinaMaaritys::~MinaMaaritys()
{
    delete ui;
}

void MinaMaaritys::changeEvent(QEvent *event)
{
    MaaritysWidget::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        ui->retranslateUi(this);
        paivitaMoodi();
        nollaa();
    }
}

bool MinaMaaritys::nollaa()
{
    PilviKayttaja kayttaja = kp()->pilvi()->kayttaja();

    if( IntegrationTestHooks::mode() && !kp()->pilvi()->kayttajaPilvessa() ) {
        minaMap_.clear();
        ui->nimiEdit->clear();
        ui->emailEdit->clear();
        ui->phoneEdit->clear();
        ui->normaaliRadio->setChecked(true);
        ui->kayta2fa->setChecked(false);
        ui->ilmoSu->setChecked(false);
        ui->ilmoMa->setChecked(false);
        ui->ilmoTi->setChecked(false);
        ui->ilmoKe->setChecked(false);
        ui->ilmoTo->setChecked(false);
        ui->ilmoPe->setChecked(false);
        ui->ilmoLa->setChecked(false);
    } else {
        hae();
    }

    if( kayttaja.planId()) {
        QString info = kayttaja.planName();
        if( kayttaja.cloudCount()) info.append("\n" + tr("Käytössä %1 kirjanpitoa").arg(kayttaja.cloudCount()));
        if( kayttaja.capacity()) info.append("\n" + tr("Tilaukseen sisältyy %1, jonka jälkeen lisäkirjanpidot maksavat %2 /kk")
                                                  .arg(kayttaja.capacity() == 1 ? tr("yksi kirjanpito") : tr("%1 kirjanpitoa").arg(kayttaja.capacity()), kayttaja.extraMonthly().display(true))
                                             );
        ui->tilausInfo->setText( info );
        ui->tilausButton->setText( tr("Tilaukseni"));
    } else if( kayttaja.trialPeriod().isValid()) {
        ui->tilausInfo->setText(tr("Kokeilujakso %1 saakka").arg(kayttaja.trialPeriod().toString("dd.MM.yyyy")));
    } else {
        ui->tilausInfo->setText( tr("Ei voimassa olevaa tilausta") );
    }

    return true;
}

bool MinaMaaritys::onkoMuokattu()
{
    const bool muokattu =
            ui->nimiEdit->text() != minaMap_.value("name").toString() ||
            ui->emailEdit->text() != minaMap_.value("email").toString() ||
            ui->phoneEdit->text() != minaMap_.value("phone").toString() ||
            ui->kayta2fa->isChecked() != minaMap_.value("use2fa").toBool() ||
            ui->toffeeRadio->isChecked() != minaMap_.value("pro").toBool() ||
            paivalista() != minaMap_.value("emaildays").toList();
    if( muokattu )
        debugTrace(QString("MinaMaaritys muokattu nimi=%1 email=%2 phone=%3 2fa=%4 pro=%5 days=%6")
                   .arg(ui->nimiEdit->text() != minaMap_.value("name").toString())
                   .arg(ui->emailEdit->text() != minaMap_.value("email").toString())
                   .arg(ui->phoneEdit->text() != minaMap_.value("phone").toString())
                   .arg(ui->kayta2fa->isChecked() != minaMap_.value("use2fa").toBool())
                   .arg(ui->toffeeRadio->isChecked() != minaMap_.value("pro").toBool())
                   .arg(paivalista() != minaMap_.value("emaildays").toList()));
    return muokattu;
}

bool MinaMaaritys::tallenna()
{
    QVariantMap tallennus;

    if( ui->nimiEdit->text() != minaMap_.value("name").toString())
        tallennus.insert("name", ui->nimiEdit->text());
    if( ui->emailEdit->text() != minaMap_.value("email").toString())
        tallennus.insert("email", ui->emailEdit->text());
    if( ui->phoneEdit->text() != minaMap_.value("phone").toString())
        tallennus.insert("phone", ui->phoneEdit->text());
    if(ui->kayta2fa->isChecked() != minaMap_.value("use2fa").toBool())
        tallennus.insert("twofa", ui->kayta2fa->isChecked());
    if( ui->toffeeRadio->isChecked() != minaMap_.value("pro").toBool())
        tallennus.insert("pro", ui->toffeeRadio->isChecked());
    if( paivalista() != minaMap_.value("emaildays").toList())
        tallennus.insert("emaildays", paivalista());



    KpKysely* kysymys = kp()->pilvi()->loginKysely("/me", KpKysely::PATCH);
    connect( kysymys, &KpKysely::vastaus, this, &MinaMaaritys::tallennettu);
    connect( kysymys, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
        QMessageBox::critical(this, tr("Tallentaminen epäonnistui"), tr("%1 %2").arg(koodi).arg(selitys));
    });
    kysymys->kysy(tallennus);

    return false;
}

void MinaMaaritys::paivitaMoodi()
{
    // tilausGroup stays hidden (see constructor) -- not in use anymore.
}

void MinaMaaritys::vaihdaSalasana()
{
    Salasananvaihto dlg(this);
    dlg.exec();
}

void MinaMaaritys::tilausNappi()
{
    TilausWizard *tilaus = new TilausWizard;
    tilaus->nayta();
}

void MinaMaaritys::laskutusTiedot()
{
    LaskutustietoDialog dlg(this);
    dlg.exec();
}

void MinaMaaritys::hae()
{
    if( IntegrationTestHooks::mode() && !kp()->pilvi()->kayttajaPilvessa() ) {
        QVariant emptyReply{QVariantMap()};
        lueVastaus(&emptyReply);
        return;
    }

    KpKysely* kysymys = kp()->pilvi()->loginKysely("/me");
    connect( kysymys, &KpKysely::vastaus, this, &MinaMaaritys::lueVastaus);
    connect( kysymys, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
        QMessageBox::critical(this, tr("Tietojen hakeminen epäonnistui"), tr("%1 %2").arg(koodi).arg(selitys));
    });
    kysymys->kysy();
}

void MinaMaaritys::lueVastaus(QVariant *data)
{
    minaMap_ = data->toMap();

    ui->nimiEdit->setText( minaMap_.value("name").toString() );
    ui->emailEdit->setText( minaMap_.value("email").toString() );
    ui->phoneEdit->setText( minaMap_.value("phone").toString());

    bool proMode = minaMap_.value("pro").toBool();
    ui->normaaliRadio->setChecked( !proMode );
    ui->toffeeRadio->setChecked( proMode );

    // nakymaGroup stays hidden (see constructor) -- not in use anymore.

    ui->kayta2fa->setChecked( minaMap_.value("use2fa").toBool() );

    QVariantList viikonpaivat = minaMap_.value("emaildays").toList();
    ui->ilmoSu->setChecked( viikonpaivat.contains(0) );
    ui->ilmoMa->setChecked( viikonpaivat.contains(1) );
    ui->ilmoTi->setChecked( viikonpaivat.contains(2) );
    ui->ilmoKe->setChecked( viikonpaivat.contains(3) );
    ui->ilmoTo->setChecked( viikonpaivat.contains(4) );
    ui->ilmoPe->setChecked( viikonpaivat.contains(5) );
    ui->ilmoLa->setChecked( viikonpaivat.contains(6) );

    paivitaMoodi();
    tarkastaMuokkaus();
}

void MinaMaaritys::tallennettu(QVariant *data)
{
    QVariantMap map = data->toMap();

    if( map.contains("url2fa")) {
        kp()->avaaUrl(map.value("url2fa").toUrl());
        QMessageBox::information(this, tr("Kaksivaiheinen tunnistautuminen"),
                                 tr("Ota kaksivaiheinen tunnistautuminen käyttöön selaimeesi avautuvan QR-koodin avulla."));
    }

    if( map.contains("keyid")) {
        keyid_ = map.value("keyid").toString();
    }

    if( map.value("email").toString() == "ERROR" ) {
        QMessageBox::critical(this, tr("Sähköpostiosoitteen vaihtaminen"),
                              tr("Sähköpostiosoitteen vaihtaminen epäonnistui.") + "\n" +
                              tr("Tällä sähköpostiosoitteella on jo mahdollisesti AutoBookin käyttäjätunnus."));
        keyid_.clear();
    }

    if( map.contains("keyid") || map.value("email").toString() == "FAIL") {
        KaksivaiheDialog dlg(this);
        QString koodi = dlg.askEmailCode(ui->emailEdit->text());
        if( !koodi.isEmpty() ) {
            QVariantMap kmap;
            kmap.insert("keyid", keyid_);
            kmap.insert("code", koodi);
            KpKysely* kysely = kp()->pilvi()->loginKysely("/me", KpKysely::PATCH);
            connect( kysely, &KpKysely::vastaus, this, &MinaMaaritys::tallennettu);
            connect( kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
                QMessageBox::critical(this, tr("Vahvistuskoodin lähettäminen epäonnistui"), tr("%1 %2").arg(koodi).arg(selitys));
            });
            kysely->kysy(kmap);
        } else {
            keyid_.clear();
        }
    } else {
        nollaa();
    }
}

QVariantList MinaMaaritys::paivalista() const
{
    QVariantList lista;
    if( ui->ilmoSu->isChecked()) lista << 0;
    if( ui->ilmoMa->isChecked()) lista << 1;
    if( ui->ilmoTi->isChecked()) lista << 2;
    if( ui->ilmoKe->isChecked()) lista << 3;
    if( ui->ilmoTo->isChecked()) lista << 4;
    if( ui->ilmoPe->isChecked()) lista << 5;
    if( ui->ilmoLa->isChecked()) lista << 6;
    return lista;
}
