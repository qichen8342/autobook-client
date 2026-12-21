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
#include "verkkolaskumaaritys.h"

#include "db/kirjanpito.h"
#include "db/yhteysmodel.h"
#include "pilvi/pilvimodel.h"
#include "pilvi/pilvikysely.h"
#include "kieli/kielet.h"
#include "model/toiminimimodel.h"

#include <QCheckBox>
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QMap>
#include <QEvent>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QSpinBox>
#include <QPointer>
#include <QUrlQuery>
#include <QVBoxLayout>

VerkkolaskuMaaritys::VerkkolaskuMaaritys() :
    MaaritysWidget()
{
    otsikko_ = new QLabel(this);
    QFont lihava = otsikko_->font();
    lihava.setBold(true);
    lihava.setPointSizeF(lihava.pointSizeF() * 1.2);
    otsikko_->setFont(lihava);
    otsikko_->setWordWrap(true);

    viesti_ = new QLabel(this);
    viesti_->setWordWrap(true);
    seuraava_ = new QLabel(this);
    seuraava_->setWordWrap(true);
    // Osoite ja operaattori tulevat palvelimelta; näytetään harmaina,
    // ei muokattavissa
    ovtLabel_ = new QLabel(this);
    ovtEdit_ = new QLineEdit(this);
    ovtEdit_->setEnabled(false);
    operaattoriLabel_ = new QLabel(this);
    operaattoriEdit_ = new QLineEdit(this);
    operaattoriEdit_->setEnabled(false);
    QFormLayout* osoiteLeiska = new QFormLayout;
    osoiteLeiska->addRow(ovtLabel_, ovtEdit_);
    osoiteLeiska->addRow(operaattoriLabel_, operaattoriEdit_);
    testiLabel_ = new QLabel(this);
    testiLabel_->setStyleSheet("color: #b45309;");
    virheLabel_ = new QLabel(this);
    virheLabel_->setWordWrap(true);
    virheLabel_->setStyleSheet("color: #b91c1c;");
    edellytysLabel_ = new QLabel(this);
    edellytysLabel_->setWordWrap(true);

    sahkopostiLabel_ = new QLabel(this);
    sahkoposti_ = new QLineEdit(this);
    QHBoxLayout* spostiRivi = new QHBoxLayout;
    spostiRivi->addWidget(sahkopostiLabel_);
    spostiRivi->addWidget(sahkoposti_, 1);
    spostiVihje_ = new QLabel(this);
    spostiVihje_->setWordWrap(true);

    // Vanhan operaattorin irtisanomisviesti, jonka asiakas lähettää itse.
    // Lähetettävä versio on aina suomeksi; alla käännös vain tiedoksi.
    siirtoGroup_ = new QGroupBox(this);
    tuplaLabel_ = new QLabel(this);
    tuplaLabel_->setWordWrap(true);
    tuplaLabel_->setStyleSheet("color: #b45309; font-weight: bold;");
    vastaanottajaLabel_ = new QLabel(this);
    vastaanottajaLabel_->setWordWrap(true);
    vastaanottajaLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    aiheLabel_ = new QLabel(this);
    aiheEdit_ = new QLineEdit(this);
    aiheEdit_->setReadOnly(true);
    kopioiAiheNappi_ = new QPushButton(this);
    QHBoxLayout* aiheRivi = new QHBoxLayout;
    aiheRivi->addWidget(aiheLabel_);
    aiheRivi->addWidget(aiheEdit_, 1);
    aiheRivi->addWidget(kopioiAiheNappi_);
    runkoEdit_ = new QPlainTextEdit(this);
    runkoEdit_->setReadOnly(true);
    runkoEdit_->setMinimumHeight(170);
    kopioiRunkoNappi_ = new QPushButton(this);
    mailtoNappi_ = new QPushButton(this);
    QHBoxLayout* viestiNapit = new QHBoxLayout;
    viestiNapit->addWidget(kopioiRunkoNappi_);
    viestiNapit->addWidget(mailtoNappi_);
    viestiNapit->addStretch();
    viiteLabel_ = new QLabel(this);
    viiteLabel_->setWordWrap(true);
    viiteLabel_->setStyleSheet("color: palette(mid);");
    viiteEdit_ = new QPlainTextEdit(this);
    viiteEdit_->setReadOnly(true);
    viiteEdit_->setMinimumHeight(170);
    // Vasemmalla lähetettävä suomenkielinen viesti, oikealla käännös tiedoksi
    QVBoxLayout* suomiSarake = new QVBoxLayout;
    suomiSarake->addLayout(aiheRivi);
    suomiSarake->addWidget(runkoEdit_);
    suomiSarake->addLayout(viestiNapit);
    QVBoxLayout* viiteSarake = new QVBoxLayout;
    viiteSarake->addWidget(viiteLabel_);
    viiteSarake->addWidget(viiteEdit_);
    QHBoxLayout* sarakkeet = new QHBoxLayout;
    sarakkeet->addLayout(suomiSarake, 1);
    sarakkeet->addLayout(viiteSarake, 1);
    QVBoxLayout* siirtoLeiska = new QVBoxLayout(siirtoGroup_);
    siirtoLeiska->addWidget(tuplaLabel_);
    siirtoLeiska->addWidget(vastaanottajaLabel_);
    siirtoLeiska->addLayout(sarakkeet);

    connect( kopioiAiheNappi_, &QPushButton::clicked, this, [this] { QGuiApplication::clipboard()->setText(aiheEdit_->text()); });
    connect( kopioiRunkoNappi_, &QPushButton::clicked, this, [this] { QGuiApplication::clipboard()->setText(runkoEdit_->toPlainText()); });
    connect( mailtoNappi_, &QPushButton::clicked, this, [this] {
        QUrl url(QStringLiteral("mailto:") + irtisanomisosoite());
        QUrlQuery query;
        query.addQueryItem("subject", QString::fromUtf8(QUrl::toPercentEncoding(aiheEdit_->text())));
        query.addQueryItem("body", QString::fromUtf8(QUrl::toPercentEncoding(runkoEdit_->toPlainText())));
        url.setQuery(query);
        QDesktopServices::openUrl(url);
    });


    tarkistaNappi_ = new QPushButton(this);
    avaaNappi_ = new QPushButton(this);
    liitaNappi_ = new QPushButton(this);
    siirraNappi_ = new QPushButton(this);
    paivitaNappi_ = new QPushButton(this);
    tunnistaNappi_ = new QPushButton(this);
    // Toisen palveluntarjoajan alla oleva Maventa-tili: siirto AutoBookiin
    // (palvelin tarjoaa "takeover", jos Maventa tarjoaa yrityksen siirrettäväksi,
    // muuten "request_transfer", joka välittää pyynnön Maventan tukeen)
    takeoverNappi_ = new QPushButton(this);
    pyydaSiirtoNappi_ = new QPushButton(this);
    QHBoxLayout* napit = new QHBoxLayout;
    for( QPushButton* nappi : {tarkistaNappi_, avaaNappi_, liitaNappi_, takeoverNappi_, pyydaSiirtoNappi_,
                               siirraNappi_, tunnistaNappi_, paivitaNappi_})
        napit->addWidget(nappi);
    napit->addStretch();

    suosiCheck_ = new QCheckBox(this);

    // Verkkolaskujen hälytysrajat (palvelin: GET/PUT /settings/<pilvi>)
    halytysGroup_ = new QGroupBox(this);
    halytysMaxSpin_ = new QSpinBox(this);
    halytysMaxSpin_->setRange(0, 1000000);
    halytysKerroinSpin_ = new QSpinBox(this);
    halytysKerroinSpin_->setRange(0, 1000);
    halytysKerroinSpin_->setSuffix(QStringLiteral(" ×"));
    halytysVirheSpin_ = new QSpinBox(this);
    halytysVirheSpin_->setRange(0, 1000000);
    halytysEmail_ = new QLineEdit(this);
    halytysEmail_->setValidator(new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral("^$|^[^@\\s]+@[^@\\s]+\\.[^@\\s]+$")), this));
    halytysMaxLabel_ = new QLabel(this);
    halytysKerroinLabel_ = new QLabel(this);
    halytysVirheLabel_ = new QLabel(this);
    halytysEmailLabel_ = new QLabel(this);
    halytysVihje_ = new QLabel(this);
    halytysVihje_->setWordWrap(true);
    QFormLayout* halytysLeiska = new QFormLayout(halytysGroup_);
    halytysLeiska->addRow(halytysVihje_);
    halytysLeiska->addRow(halytysMaxLabel_, halytysMaxSpin_);
    halytysLeiska->addRow(halytysKerroinLabel_, halytysKerroinSpin_);
    halytysLeiska->addRow(halytysVirheLabel_, halytysVirheSpin_);
    halytysLeiska->addRow(halytysEmailLabel_, halytysEmail_);
    // Osoite tulee keskitetystä konfiguraatiosta (Firestore), ei asiakkaan muokattavissa
    halytysEmailLabel_->setVisible(false);
    halytysEmail_->setVisible(false);
    halytysOletusNappi_ = new QPushButton(QIcon(":/pic/lucide/rotate-ccw.svg"), QString(), this);
    halytysLeiska->addRow(QString(), halytysOletusNappi_);
    connect( halytysOletusNappi_, &QPushButton::clicked, this, &VerkkolaskuMaaritys::palautaHalytysOletukset);
    for( QSpinBox* spin : {halytysMaxSpin_, halytysKerroinSpin_, halytysVirheSpin_} )
        connect( spin, &QSpinBox::valueChanged, this, [this] { emit tallennaKaytossa(onkoMuokattu()); });
    connect( halytysEmail_, &QLineEdit::textEdited, this, [this] { emit tallennaKaytossa(onkoMuokattu()); });

    QVBoxLayout* leiska = new QVBoxLayout(this);
    leiska->addWidget(otsikko_);
    leiska->addWidget(testiLabel_);
    leiska->addWidget(viesti_);
    leiska->addLayout(osoiteLeiska);
    verkotLabel_ = new QLabel(this);
    verkotLabel_->setWordWrap(true);
    verkotLabel_->setTextFormat(Qt::RichText);
    verkotLabel_->setVisible(false);
    leiska->addWidget(verkotLabel_);
    leiska->addWidget(seuraava_);
    leiska->addWidget(virheLabel_);
    leiska->addWidget(edellytysLabel_);
    leiska->addLayout(spostiRivi);
    leiska->addWidget(spostiVihje_);
    leiska->addWidget(siirtoGroup_);
    leiska->addLayout(napit);
    leiska->addWidget(suosiCheck_);
    leiska->addWidget(halytysGroup_);
    leiska->addStretch();

    connect( tarkistaNappi_, &QPushButton::clicked, this, [this] { kutsu("check", false, false); });
    connect( avaaNappi_, &QPushButton::clicked, this, [this] { kutsu("open", true, false); });
    connect( liitaNappi_, &QPushButton::clicked, this, [this] { kutsu("link", true, false); });
    connect( siirraNappi_, &QPushButton::clicked, this, [this] { kutsu("transfer", true, true); });
    connect( paivitaNappi_, &QPushButton::clicked, this, [this] { kutsu("refresh", false, false); });
    connect( tunnistaNappi_, &QPushButton::clicked, this, [this] { kutsu("verify_identity", false, false); });
    connect( takeoverNappi_, &QPushButton::clicked, this, [this] { kutsu("takeover", false, true); });
    connect( pyydaSiirtoNappi_, &QPushButton::clicked, this, [this] { kutsu("request_transfer", true, true); });
    connect( suosiCheck_, &QCheckBox::clicked, this, [this] { emit tallennaKaytossa(onkoMuokattu()); });

    paivitaTekstit();
}

VerkkolaskuMaaritys::~VerkkolaskuMaaritys()
{
}

void VerkkolaskuMaaritys::changeEvent(QEvent *event)
{
    MaaritysWidget::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        paivitaTekstit();
        // Palvelimen tekstit tulevat käyttöliittymän kielellä
        if( isVisible() )
            hae();
    }
}

void VerkkolaskuMaaritys::paivitaTekstit()
{
    ovtLabel_->setText(tr("Verkkolaskuosoite"));
    operaattoriLabel_->setText(tr("Operaattoritunnus"));
    sahkopostiLabel_->setText(tr("Allekirjoittajan sähköposti"));
    spostiVihje_->setText(tr("Kutsu lähetetään henkilölle, jolla on yrityksen nimenkirjoitusoikeus "
                             "(toimitusjohtaja, hallituksen jäsen tai prokuristi). Kutsu on voimassa 7 päivää."));
    halytysGroup_->setTitle(tr("Verkkolaskujen hälytykset"));
    halytysVihje_->setText(tr("Hälytys lähetetään sähköpostilla, kun verkkolaskuja tulee poikkeuksellisen paljon "
                              "tai niiden käsittely epäonnistuu usein."));
    halytysMaxLabel_->setText(tr("Verkkolaskuja enintään päivässä"));
    halytysKerroinLabel_->setText(tr("Hälytys, kun määrä kasvaa tavallisesta"));
    halytysVirheLabel_->setText(tr("Epäonnistuneita enintään päivässä"));
    halytysEmailLabel_->setText(tr("Hälytysten sähköposti"));
    halytysOletusNappi_->setText(tr("Palauta oletusarvot"));
    tarkistaNappi_->setText(tr("Tarkista"));
    avaaNappi_->setText(tr("Avaa Maventa-tili"));
    liitaNappi_->setText(tr("Liitä Maventa-tili"));
    siirraNappi_->setText(tr("Siirrä osoite Maventaan"));
    paivitaNappi_->setText(tr("Päivitä tila"));
    tunnistaNappi_->setText(tr("Tunnistaudu"));
    takeoverNappi_->setText(tr("Siirrä Maventa-tili AutoBookiin"));
    pyydaSiirtoNappi_->setText(tr("Pyydä tilin siirtoa"));
    siirtoGroup_->setTitle(tr("Ilmoita vanhalle operaattorille palvelun päättymisestä"));
    tuplaLabel_->setText(tr("Jos vanhaa palvelua ei irtisanota, molemmat operaattorit laskuttavat."));
    aiheLabel_->setText(tr("Aihe"));
    kopioiAiheNappi_->setText(tr("Kopioi aihe"));
    kopioiRunkoNappi_->setText(tr("Kopioi viesti"));
    mailtoNappi_->setText(tr("Avaa sähköpostiohjelmassa"));
    viiteLabel_->setText(tr("Vain tiedoksi – lähetä suomenkielinen versio"));
    suosiCheck_->setText(tr("Käytä verkkolaskua ensisijaisena laskutustapana"));
    naytaTila();
}

QString VerkkolaskuMaaritys::onboardingOsoite(const QString &toiminto) const
{
    const int cloudId = kp()->pilvi()->pilvi().id();
    QString osoite = QString("%1/onboarding/%2").arg(kp()->pilvi()->finvoiceOsoite()).arg(cloudId);
    if( !toiminto.isEmpty())
        osoite += "/" + toiminto;
    QUrl url(osoite);
    QUrlQuery query(url);
    query.addQueryItem("lang", Kielet::instanssi()->uiKieli());
    url.setQuery(query);
    return url.toString();
}

bool VerkkolaskuMaaritys::nollaa()
{
    suosiCheck_->setChecked( kp()->asetukset()->onko("FinvoiceSuosi") );
    tila_.clear();
    hae();
    haeHalytykset();
    return true;
}

bool VerkkolaskuMaaritys::tallenna()
{
    if( kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::ASETUKSET))
        kp()->asetukset()->aseta("FinvoiceSuosi", suosiCheck_->isChecked() ? "ON" : "EI");
    tallennaHalytykset();
    return true;
}

bool VerkkolaskuMaaritys::onkoMuokattu()
{
    return suosiCheck_->isChecked() != kp()->asetukset()->onko("FinvoiceSuosi")
           || ( !halytykset_.isEmpty() && halytysMuutokset() != halytykset_ );
}

QVariantMap VerkkolaskuMaaritys::halytysMuutokset() const
{
    // Hälytysten sähköpostiosoite ei ole asiakkaan muokattavissa: se tulee
    // palvelimelta keskitetystä (Firestore) konfiguraatiosta, joten sitä ei lähetetä
    return QVariantMap{{"dailyMax", halytysMaxSpin_->value()},
                       {"spikeFactor", halytysKerroinSpin_->value()},
                       {"dailyFailures", halytysVirheSpin_->value()}};
}

void VerkkolaskuMaaritys::haeHalytykset()
{
    halytykset_.clear();
    const int pilviId = kp()->pilvi() ? kp()->pilvi()->pilviId() : 0;
    halytysGroup_->setVisible(pilviId > 0);
    halytysGroup_->setEnabled(false);
    if( !pilviId )
        return;
    KpKysely* kysely = kp()->pilvi()->loginKysely(QString("/settings/%1").arg(pilviId));
    QPointer<VerkkolaskuMaaritys> sivu(this);
    connect( kysely, &KpKysely::vastaus, this, [sivu](QVariant* data) {
        if( sivu ) sivu->naytaHalytykset(data ? data->toMap() : QVariantMap());
    });
    connect( kysely, &KpKysely::virhe, this, [sivu](int koodi) {
        // 403: ei kirjanpidon hallintaoikeutta -> näytetään, mutta ei muokattavissa
        if( sivu ) sivu->halytysGroup_->setVisible(koodi == 403);
    });
    kysely->kysy();
}

void VerkkolaskuMaaritys::naytaHalytykset(const QVariantMap &m)
{
    // Tasaiset avaimet = voimassa olevat arvot; "defaults" = järjestelmän oletukset,
    // "overridden" = tälle kirjanpidolle muutetut kentät
    halytysMaxSpin_->setValue(m.value("dailyMax").toString().toInt());
    halytysKerroinSpin_->setValue(m.value("spikeFactor").toString().toInt());
    halytysVirheSpin_->setValue(m.value("dailyFailures").toString().toInt());

    const QVariantMap oletus = m.value("defaults").toMap();
    QStringList muutetut = m.value("overridden").toStringList();
    muutetut.removeAll(QStringLiteral("warningEmail"));
    const QList<QPair<QWidget*, QString>> kentat = {
        {halytysMaxSpin_, "dailyMax"}, {halytysKerroinSpin_, "spikeFactor"},
        {halytysVirheSpin_, "dailyFailures"}};
    for( const auto& kentta : kentat ) {
        kentta.first->setToolTip( oletus.contains(kentta.second)
            ? tr("Oletus: %1").arg(oletus.value(kentta.second).toString()) : QString() );
        // Muutettu arvo lihavoituna, jotta erottuu oletuksesta
        QFont fontti = kentta.first->font();
        fontti.setBold(muutetut.contains(kentta.second));
        kentta.first->setFont(fontti);
    }
    halytysOletusNappi_->setEnabled(!muutetut.isEmpty());
    halytykset_ = halytysMuutokset();
    halytysGroup_->setEnabled(true);
    emit tallennaKaytossa(onkoMuokattu());
}

void VerkkolaskuMaaritys::palautaHalytysOletukset()
{
    // null = takaisin järjestelmän oletukseen
    const int pilviId = kp()->pilvi() ? kp()->pilvi()->pilviId() : 0;
    if( !pilviId ) return;
    KpKysely* kysely = kp()->pilvi()->loginKysely(QString("/settings/%1").arg(pilviId), KpKysely::PUT);
    QPointer<VerkkolaskuMaaritys> sivu(this);
    connect( kysely, &KpKysely::vastaus, this, [sivu](QVariant* data) {
        if( sivu ) sivu->naytaHalytykset(data ? data->toMap() : QVariantMap());
    });
    connect( kysely, &KpKysely::virhe, this, [sivu](int koodi, const QString& selitys) {
        if( sivu )
            QMessageBox::critical(sivu, tr("Verkkolaskujen hälytykset"),
                                  tr("Hälytysasetusten tallentaminen epäonnistui (%1).\n%2").arg(koodi).arg(selitys));
    });
    kysely->kysy(QVariantMap{{"dailyMax", QVariant()}, {"spikeFactor", QVariant()},
                             {"dailyFailures", QVariant()}});
}

void VerkkolaskuMaaritys::tallennaHalytykset()
{
    const int pilviId = kp()->pilvi() ? kp()->pilvi()->pilviId() : 0;
    if( !pilviId || halytykset_.isEmpty() )
        return;
    const QVariantMap uudet = halytysMuutokset();
    QVariantMap muutetut;
    for( auto it = uudet.cbegin(); it != uudet.cend(); ++it )
        if( halytykset_.value(it.key()) != it.value() )
            muutetut.insert(it.key(), it.value());
    if( muutetut.isEmpty() )
        return;
    KpKysely* kysely = kp()->pilvi()->loginKysely(QString("/settings/%1").arg(pilviId), KpKysely::PUT);
    QPointer<VerkkolaskuMaaritys> sivu(this);
    connect( kysely, &KpKysely::vastaus, this, [sivu](QVariant* data) {
        if( sivu ) sivu->naytaHalytykset(data ? data->toMap() : QVariantMap());
    });
    connect( kysely, &KpKysely::virhe, this, [sivu](int koodi, const QString& selitys) {
        if( !sivu ) return;
        // 400 invalid_<kenttä>: mitään ei tallennettu
        // Palvelin: koodi "invalid_warningEmail", viesti "invalid warningEmail"
        const QString viesti = selitys.contains(QLatin1String("warningEmail"))
                ? tr("Hälytysten sähköpostiosoite ei kelpaa.")
                : tr("Hälytysasetusten tallentaminen epäonnistui (%1).\n%2").arg(koodi).arg(selitys);
        QMessageBox::critical(sivu, tr("Verkkolaskujen hälytykset"), viesti);
    });
    kysely->kysy(muutetut);
}

void VerkkolaskuMaaritys::hae()
{
    edellytysLabel_->clear();
    const bool pilvessa = kp()->pilvi()->kayttajaPilvessa();
    const bool pilvikirja = qobject_cast<PilviModel*>(kp()->yhteysModel()) && kp()->pilvi()->pilvi().id() > 0;
    if( !pilvessa || !pilvikirja || kp()->pilvi()->finvoiceOsoite().isEmpty()) {
        edellytysLabel_->setText( !pilvessa ? tr("Kirjaudu AutoBook-pilveen ottaaksesi verkkolaskutuksen käyttöön.")
                                            : tr("Verkkolaskutus on käytettävissä pilveen tallennetuissa kirjanpidoissa."));
        naytaTila();
        return;
    }
    odottaa_ = true;
    naytaTila();
    PilviKysely* pk = new PilviKysely( kp()->pilvi(), KpKysely::GET, onboardingOsoite());
    pk->naytaPalvelinvirheet(false);
    connect( pk, &PilviKysely::vastaus, this, &VerkkolaskuMaaritys::tilaSaapui);
    connect( pk, &PilviKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant vastaus) { virhe(koodi, selitys, vastaus); });
    pk->kysy();
}

void VerkkolaskuMaaritys::kutsu(const QString &toiminto, bool tarvitseeSahkopostin, bool vahvistus)
{
    const QString email = sahkoposti_->text().trimmed();
    if( tarvitseeSahkopostin && !QRegularExpression(R"(^[^@\s]+@[^@\s]+\.\w+$)").match(email).hasMatch()) {
        QMessageBox::warning(this, tr("Verkkolasku"), tr("Anna allekirjoittajan sähköpostiosoite."));
        sahkoposti_->setFocus();
        return;
    }
    if( vahvistus ) {
        const QString vanha = tila_.value("currentOperatorName").toString();
        const QString vanhaNimi = vanha.isEmpty() ? tr("nykyiseltä palveluntarjoajalta") : vanha;
        QString otsikko;
        QString teksti;
        if( toiminto == QLatin1String("takeover") ) {
            otsikko = tr("Siirrä Maventa-tili AutoBookiin");
            teksti = tr("Yrityksen Maventa-tili siirretään palveluntarjoajalta %1 AutoBookiin. "
                        "Siirron jälkeen verkkolaskut lähetetään ja vastaanotetaan AutoBookin kautta. Jatketaanko?")
                        .arg(vanhaNimi);
        } else if( toiminto == QLatin1String("request_transfer") ) {
            otsikko = tr("Pyydä tilin siirtoa");
            teksti = tr("Maventan tukeen lähetetään pyyntö siirtää yrityksen Maventa-tili palveluntarjoajalta %1 AutoBookiin. "
                        "Siirto vaatii yleensä allekirjoittajan vahvistuksen sähköpostilla. Jatketaanko?")
                        .arg(vanhaNimi);
        } else {
            otsikko = tr("Siirrä osoite Maventaan");
            teksti = tr("Verkkolaskuosoitteesi %1 siirretään operaattorilta %2 Maventaan. "
                        "Siirron jälkeen laskut vastaanotetaan AutoBookiin. Jatketaanko?")
                        .arg(tila_.value("ovt").toString(), vanha.isEmpty() ? tr("nykyiseltä operaattorilta") : vanha);
        }
        if( QMessageBox::question(this, otsikko, teksti,
                QMessageBox::Yes | QMessageBox::Cancel) != QMessageBox::Yes)
            return;
    }

    QVariantMap data;
    if( tarvitseeSahkopostin )
        data.insert("signatoryEmail", email);
    if( vahvistus )
        data.insert("confirm", true);

    odottaa_ = true;
    naytaTila();
    PilviKysely* pk = new PilviKysely( kp()->pilvi(), KpKysely::POST, onboardingOsoite(toiminto));
    pk->naytaPalvelinvirheet(false);
    connect( pk, &PilviKysely::vastaus, this, &VerkkolaskuMaaritys::tilaSaapui);
    connect( pk, &PilviKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant vastaus) { virhe(koodi, selitys, vastaus); });
    pk->kysy(data);
}

void VerkkolaskuMaaritys::tilaSaapui(QVariant *data)
{
    odottaa_ = false;
    tila_ = data ? data->toMap() : QVariantMap();
    tallennaTila();
    naytaTila();
}

void VerkkolaskuMaaritys::virhe(int /*koodi*/, const QString &selitys, const QVariant &vastaus)
{
    // Palvelin palauttaa virhetilanteissakin koko tilan käännettyine
    // virheviesteineen (esim. maventa_not_configured, invalid_email)
    QVariantMap palautettu = vastaus.toMap();
    if( palautettu.contains("state") ) {
        odottaa_ = false;
        tila_ = palautettu;
        naytaTila();
        return;
    }

    odottaa_ = false;
    const int http = palautettu.value("httpStatus").toInt();
    tila_.clear();
    tila_.insert("state", "ERROR");
    QVariantMap err;
    err.insert("message", http == 401 || http == 403
               ? tr("Sinulla ei ole oikeutta verkkolaskutuksen asetuksiin tässä kirjanpidossa.")
               : tr("Verkkolaskupalveluun ei saatu yhteyttä (%1 %2).").arg(http).arg(selitys));
    tila_.insert("error", err);
    tila_.insert("actions", QVariantList() << "refresh");
    naytaTila();
}

void VerkkolaskuMaaritys::tallennaTila()
{
    // Muu ohjelma (laskutustavat, OVT-haku) päättää verkkolaskun käytöstä
    // näiden asetusten perusteella
    if( !kp()->yhteysModel() || !kp()->yhteysModel()->onkoOikeutta(YhteysModel::ASETUKSET))
        return;
    const QString state = tila_.value("state").toString();
    if( state.isEmpty() || state == "ERROR" || state == "CHECKING")
        return;
    // Testiympäristön osoite ja operaattori vain näytetään, eivät päädy
    // kirjanpitoon; palvelin täyttää lähettäjän tiedot itse. Käyttöönoton tila
    // tallennetaan, jotta testikirjanpidostakin voi lähettää verkkolaskuja.
    const bool testi = tila_.value("testEnvironment").toBool();

    QVariantMap asetukset;
    const bool aktiivinen = state == "ACTIVE" && tila_.value("verified").toBool();
    asetukset.insert("FinvoiceKaytossa", aktiivinen ? MAVENTA : EIKAYTOSSA);
    asetukset.insert("MaventaAutentikointiTila", aktiivinen ? QString("VERIFIED") : state);
    if( aktiivinen && !testi ) {
        asetukset.insert("OvtTunnus", tila_.value("ovt").toString());
        asetukset.insert("Operaattori", tila_.value("operator").toString());
    }
    kp()->asetukset()->aseta(asetukset);
}

void VerkkolaskuMaaritys::naytaTila()
{
    const QVariantList actions = tila_.value("actions").toList();
    const bool pilviOk = edellytysLabel_->text().isEmpty();

    otsikko_->setText( odottaa_ ? tr("Haetaan verkkolaskutuksen tilaa...")
                                : tila_.value("title").toString().isEmpty() ? tr("Verkkolasku (Maventa)") : tila_.value("title").toString());
    viesti_->setText( tila_.value("message").toString());
    viesti_->setVisible( !viesti_->text().isEmpty());
    seuraava_->setText( tila_.value("nextStep").toString());
    seuraava_->setVisible( !seuraava_->text().isEmpty());
    testiLabel_->setText( tr("Testiympäristö"));
    testiLabel_->setVisible( tila_.value("testEnvironment").toBool());

    // Palvelimen tieto; ennen ensimmäistä vastausta tallennettu arvo
    const QString ovt = tila_.contains("ovt") ? tila_.value("ovt").toString()
                                              : kp()->asetukset()->asetus(AsetusModel::OvtTunnnus);
    const QString operaattori = tila_.contains("operator") ? tila_.value("operator").toString()
                                                           : kp()->asetukset()->asetus(AsetusModel::Operaattori);
    ovtEdit_->setText(ovt);
    operaattoriEdit_->setText(operaattori);

    // Vastaanottoverkot (Maventa/Visma, Peppol, pankki); tyhjä ennen yrityksen vahvistusta
    const QVariantMap verkot = tila_.value("networks").toMap();
    const QVariantMap verkkovirheet = tila_.value("networkErrors").toMap();
    QStringList verkkoRivit;
    const QList<QPair<QString, QString>> verkkoNimet = {
        {"VISMA", tr("Maventa (Visma)")}, {"PEPPOL", tr("Peppol")}, {"BANK", tr("Pankkien verkkolaskut")}};
    for( const auto& verkko : verkkoNimet ) {
        if( !verkot.contains(verkko.first) )
            continue;
        const QString tila = verkot.value(verkko.first).toString();
        QString teksti;
        if( tila == QLatin1String("active") )
            teksti = QStringLiteral("✓ ") + tr("käytössä");
        else if( tila == QLatin1String("pending") )
            teksti = verkko.first == QLatin1String("BANK") ? tr("odottaa pankin hyväksyntää (muutama päivä)")
                                                          : tr("rekisteröinti käynnissä");
        else
            teksti = tr("rekisteröinti epäonnistui, yritetään automaattisesti uudelleen");
        QString rivi = QStringLiteral("<b>%1</b>: %2").arg(verkko.second.toHtmlEscaped(), teksti.toHtmlEscaped());
        if( verkkovirheet.contains(verkko.first) )
            rivi += QStringLiteral(" <small>(%1)</small>").arg(verkkovirheet.value(verkko.first).toString().toHtmlEscaped());
        verkkoRivit << rivi;
    }
    // Kaikki verkot yhdelle riville otsikon perään
    verkotLabel_->setText( verkkoRivit.isEmpty() ? QString()
                           : QStringLiteral("%1 %2").arg(tr("Vastaanotto verkoista:").toHtmlEscaped(),
                                                         verkkoRivit.join(QStringLiteral(" &nbsp;·&nbsp; "))) );
    verkotLabel_->setVisible( !verkkoRivit.isEmpty() );

    const QVariantMap err = tila_.value("error").toMap();
    // Maventan hylkäyksen (maventa_rejected) tarkempi syy error.detail-kentässä
    QString virheteksti = err.value("message").toString();
    const QString virheTarkemmin = err.value("detail").toString().trimmed();
    if( !virheTarkemmin.isEmpty() && !virheteksti.contains(virheTarkemmin) )
        virheteksti += QStringLiteral(" (%1)").arg(virheTarkemmin);
    virheLabel_->setText( virheteksti );
    virheLabel_->setVisible( !virheLabel_->text().isEmpty());
    edellytysLabel_->setVisible( !pilviOk );

    // Napit vain palvelimen "actions"-listan mukaan
    const bool saaMuokata = kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::ASETUKSET);
    auto nayta = [&](QPushButton* nappi, const char* toiminto) {
        nappi->setVisible( pilviOk && actions.contains(QString(toiminto)));
        nappi->setEnabled( !odottaa_ && saaMuokata );
    };
    nayta(tarkistaNappi_, "check");
    nayta(avaaNappi_, "open");
    // Kesken olevassa käyttöönotossa "open" vain lähettää allekirjoituspyynnön
    // uudelleen (nykyiseen kirjanpidon sähköpostiin)
    const QString state = tila_.value("state").toString();
    avaaNappi_->setText( state == "SIGNING_PENDING" || state == "TRANSFER_PENDING" || state == "SIGNING_FAILED"
                         ? tr("Lähetä kutsu uudelleen") : tr("Avaa Maventa-tili"));
    nayta(liitaNappi_, "link");
    nayta(siirraNappi_, "transfer");
    nayta(paivitaNappi_, "refresh");
    nayta(tunnistaNappi_, "verify_identity");
    nayta(takeoverNappi_, "takeover");
    nayta(pyydaSiirtoNappi_, "request_transfer");

    const bool tarvitaanSposti = avaaNappi_->isVisible() || liitaNappi_->isVisible() || siirraNappi_->isVisible()
                                 || pyydaSiirtoNappi_->isVisible();
    sahkopostiLabel_->setVisible(tarvitaanSposti);
    sahkoposti_->setVisible(tarvitaanSposti);
    sahkoposti_->setEnabled(!odottaa_ && saaMuokata);
    spostiVihje_->setVisible(tarvitaanSposti);

    naytaIrtisanominen();
    // Oletuksena kirjanpidon sähköposti; käyttäjän muutos säilyy
    if( tarvitaanSposti && sahkoposti_->text().isEmpty())
        sahkoposti_->setText( kp()->toiminimet()->tieto(ToiminimiModel::Sahkoposti));


    suosiCheck_->setVisible( tila_.value("state").toString() == "ACTIVE");
    suosiCheck_->setEnabled( saaMuokata );
}

QString VerkkolaskuMaaritys::irtisanomisosoite() const
{
    // Palvelin täyttää oldOperator.email vain tarkistetuille operaattoreille
    return tila_.value("oldOperator").toMap().value("email").toString().trimmed();
}

void VerkkolaskuMaaritys::naytaIrtisanominen()
{
    // Vain kun Maventa-tili on täysin käytössä ja osoite oli aiemmin muulla
    // operaattorilla -- aiemmin irtisanominen jättäisi aukon vastaanottoon
    const QVariantMap oldOperator = tila_.value("oldOperator").toMap();
    QString vanha = oldOperator.value("name").toString().trimmed();
    if( vanha.isEmpty() )
        vanha = tila_.value("currentOperatorName").toString().trimmed();
    const bool nayta = tila_.value("state").toString() == "ACTIVE" && !vanha.isEmpty();
    siirtoGroup_->setVisible(nayta);
    // Palvelimen nextStep (kahden operaattorin laskutus) varoituksena laatikon yläpuolella
    seuraava_->setStyleSheet( nayta ? "QLabel { background: #fef3c7; color: #92400e; border: 1px solid #f59e0b;"
                                      " border-radius: 4px; padding: 8px; font-weight: bold; }"
                                    : QString());
    if( !nayta )
        return;

    const QString yritys = kp()->asetukset()->asetus(AsetusModel::OrganisaatioNimi);
    const QString bid = tila_.value("businessId").toString().isEmpty()
            ? kp()->asetukset()->ytunnus() : tila_.value("businessId").toString();
    const QString ovt = tila_.value("ovt").toString();

    const QString osoite = irtisanomisosoite();
    const bool pankki = oldOperator.value("kind").toString() == "bank";
    // Pankin verkkolaskupalvelu lopetetaan verkkopankissa tai asiakaspalvelussa
    if( pankki )
        vastaanottajaLabel_->setText(tr("Lopeta verkkolaskujen vastaanotto verkkopankissa tai ota yhteyttä pankin %1 asiakaspalveluun.").arg(vanha));
    else
        vastaanottajaLabel_->setText( osoite.isEmpty()
            ? tr("Lähetä viesti operaattorin %1 asiakaspalvelun sähköpostiin (osoite löytyy yleensä operaattorin laskusta tai sopimuksesta).").arg(vanha)
            : tr("Lähetä viesti operaattorille %1 osoitteeseen %2.").arg(vanha, osoite));
    // Sähköpostiohjelma aina; tuntematon vastaanottaja jää tyhjäksi
    mailtoNappi_->setVisible(true);

    // Lähetettävä teksti on aina suomeksi, käyttöliittymän kielestä riippumatta
    const QString fiAihe = QString("Verkkolaskupalvelun irtisanominen – %1 (%2)").arg(yritys, bid);
    const QString fiRunko = QString(
        "Hei,\n\n"
        "irtisanomme yrityksemme %1 (Y-tunnus %2) verkkolaskupalvelun, verkkolaskuosoite %3. "
        "Verkkolaskujemme vastaanotto siirtyy Maventaan (välittäjätunnus 003721291126).\n\n"
        "Pyydämme lopettamaan palvelun ja sen laskutuksen sekä poistamaan osoitteen %3 "
        "teidän välittäjätunnuksenne alta mahdollisimman pian. "
        "Vahvistattehan irtisanomisen vastaamalla tähän viestiin.\n\n"
        "Ystävällisin terveisin\n%1").arg(yritys, bid, ovt);
    aiheEdit_->setText(fiAihe);
    runkoEdit_->setPlainText(fiRunko);

    // Sama käännettynä, jotta asiakas ymmärtää mitä lähettää
    const bool suomeksi = Kielet::instanssi()->uiKieli().startsWith("fi");
    viiteLabel_->setVisible(!suomeksi);
    viiteEdit_->setVisible(!suomeksi);
    if( !suomeksi ) {
        viiteEdit_->setPlainText(
            tr("Aihe: Verkkolaskupalvelun irtisanominen – %1 (%2)").arg(yritys, bid) + "\n\n" +
            tr("Hei,\n\nirtisanomme yrityksemme %1 (Y-tunnus %2) verkkolaskupalvelun, verkkolaskuosoite %3. "
               "Verkkolaskujemme vastaanotto siirtyy Maventaan (välittäjätunnus 003721291126).\n\n"
               "Pyydämme lopettamaan palvelun ja sen laskutuksen sekä poistamaan osoitteen %3 "
               "teidän välittäjätunnuksenne alta mahdollisimman pian. "
               "Vahvistattehan irtisanomisen vastaamalla tähän viestiin.\n\n"
               "Ystävällisin terveisin\n%1").arg(yritys, bid, ovt));
    }
}
