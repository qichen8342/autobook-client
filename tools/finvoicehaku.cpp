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
#include "finvoicehaku.h"
#include "debugtrace.h"
#include <QJsonDocument>
#include <algorithm>
#include <limits>

#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"
#include "pilvi/pilvikysely.h"

#include "maaritys/verkkolasku/verkkolaskumaaritys.h"

#include "model/tosite.h"
#include "model/tositeviennit.h"
#include "liite/liitteetmodel.h"
#include "model/tositevienti.h"
#include "db/tositetyyppimodel.h"
#include "db/tilityyppimodel.h"
#include "db/verotyyppimodel.h"

#include <QDebug>
#include <QSettings>
#include <QUuid>
#include <QSet>
#include <QDir>
#include <QFile>
#include "apuri/apuririvi.h"
#include "model/euro.h"
#include "model/lasku.h"
#include <QTimer>
#include <QRegularExpression>
#include "kieli/kielet.h"
#include "laskutus/toimittaja/finvoicetoimittaja.h"



FinvoiceHaku::FinvoiceHaku(QObject *parent) : QObject(parent)
{
    // Palvelin noutaa laskut Maventasta 2 min välein; haetaan saapuneet
    // samassa tahdissa, ettei uusi lasku odota ohjelman uudelleenkäynnistystä
    QTimer* ajastin = new QTimer(this);
    ajastin->setInterval(2 * 60 * 1000);
    connect( ajastin, &QTimer::timeout, this, [this] {
        if( kp()->yhteysModel() && !qEnvironmentVariableIsSet("AUTOBOOK_FINVOICE_TESTI") )
            haeUudet();
    });
    ajastin->start();
}


FinvoiceHaku *FinvoiceHaku::init(Kirjanpito *kp)
{
    instanssi__ = new FinvoiceHaku(kp);
    return instanssi__;
}

void FinvoiceHaku::haeUudet()
{
    // Testitila: esimerkkilaskujen vertailu oikeiden laskujen noudon sijaan
    const QString testikansio = qEnvironmentVariable("AUTOBOOK_FINVOICE_TESTI");
    if( !testikansio.isEmpty() && kp()->yhteysModel()) {
        const QString raportti = testaaEsimerkit(testikansio);
        emit kp()->onni(tr("Verkkolaskutesti valmis: %1").arg(raportti));
        return;
    }

    // Tarkastetaan, että hakeminen on käytössä jotta
    // käyttäjä voi käyttää Maventaa myös pelkkään
    // verkkolaskujen lähettämiseen

    // Pilvikirjanpidossa haetaan aina, kun Maventa on otettu käyttöön
    // (palvelin ei enää itse muodosta tositteita saapuneista laskuista)
    if( kp()->asetukset()->onko("PaikallinenMaventaHaku") || qobject_cast<PilviModel*>(kp()->yhteysModel()) ) {
        haeUudetKayttajanPyynnosta();
    }
}

void FinvoiceHaku::haeUudetKayttajanPyynnosta()
{
    if( kp()->yhteysModel() && kp()->asetukset()->luku("FinvoiceKaytossa") == VerkkolaskuMaaritys::MAVENTA &&
            kp()->pilvi()->kayttajaPilvessa()
            && !hakuPaalla_
        ) {
        // Haetaan uudet laskut sekä paikalliseen että pilvikirjanpitoon
        haettuLkm_ = 0;
        ohitettuja_ = 0;
        hakuPaalla_ = true;
        ytunnus_ = kp()->asetukset()->ytunnus().simplified();
        aikaleima_ = QDateTime();

        QString osoite = kp()->pilvi()->finvoiceOsoite() + "/invoices/" + ytunnus_;
        PilviKysely *haku = new PilviKysely( kp()->pilvi(), PilviKysely::GET, osoite);
        connect( haku, &KpKysely::vastaus, this, [this, haku] (QVariant* data) {
            // Operaattorilta lukematta jääneet laskut (palvelin lukee ne uudelleen,
            // eivätkä ne ole listassa sillä välin)
            const int odottaa = haku->vastausOtsake("X-Autobook-Unresolved-Invoices").toInt();
            if( odottaa > 0 )
                debugTrace(QString("FinvoiceHaku: %1 laskua odottaa operaattorilta (palvelin lukee uudelleen)").arg(odottaa));
            listaSaapuu(data);
        });
        connect( haku, &KpKysely::virhe, this, [this] { this->hakuPaalla_=false;});
        haku->kysy();

        // Haetaan myös statustiedot
        QString statusosoite = kp()->pilvi()->finvoiceOsoite() + "/status/" + ytunnus_;
        PilviKysely *statushaku = new PilviKysely( kp()->pilvi(), PilviKysely::GET, statusosoite);
        connect( statushaku, &KpKysely::vastaus, this, &FinvoiceHaku::statusListaSaapuu);
        statushaku->kysy();
    }
}

void FinvoiceHaku::listaSaapuu(QVariant *data)
{
    hakulista_ = data->toList();
    if( !hakulista_.isEmpty() ) {
        emit kp()->onni(tr("Noudetaan uusia verkkolaskuja"), Kirjanpito::Haetaan);
        haeSeuraava();
    } else {
        hakuPaalla_ = false;
    }
}

QString FinvoiceHaku::laskuOsoite() const
{
    return kp()->pilvi()->finvoiceOsoite() + "/invoices/" + ytunnus_ + "/" + nykyinen_.value("id").toString();
}

QString FinvoiceHaku::asiakasId()
{
    // Pysyvä asennuskohtainen tunnus, jotta oma varaus tunnistetaan
    // myös uudelleenkäynnistyksen jälkeen
    QString id = kp()->settings()->value("FinvoiceAsiakasId").toString();
    if( id.isEmpty()) {
        id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        kp()->settings()->setValue("FinvoiceAsiakasId", id);
    }
    return id;
}

void FinvoiceHaku::haeSeuraava()
{
    nykyinen_ = hakulista_.takeFirst().toMap();
    varattu_ = false;
    varaa();
}

void FinvoiceHaku::varaa()
{
    debugTrace("FinvoiceHaku varaa " + nykyinen_.value("id").toString());
    PilviKysely *varaus = new PilviKysely( kp()->pilvi(), PilviKysely::POST, laskuOsoite() + "/claim");
    connect( varaus, &KpKysely::vastaus, this, [this] (QVariant*) {
        varattu_ = true;
        aloitaHaku();
    });
    connect( varaus, &KpKysely::virhe, this, [this] (int koodi, const QString& selitys, QVariant vastaus) {
        debugTrace(QString("FinvoiceHaku varaus virhe %1 %2").arg(koodi).arg(selitys));
        const int http = vastaus.toMap().value("httpStatus", koodi).toInt();
        if( http == 409) {
            // Toinen asiakas käsittelee tai on jo käsitellyt laskun
            jatka();
        } else if( http == 404) {
            // Palvelin ilman varausta (vanhempi versio): haetaan kuten ennenkin
            aloitaHaku();
        } else {
            qWarning() << "FinvoiceHaku: laskun varaus epäonnistui" << koodi << selitys;
            keskeyta();
        }
    });
    varaus->kysy( QVariantMap{{"client", asiakasId()}} );
}

void FinvoiceHaku::aloitaHaku()
{
    nykyTosite_ = new Tosite(this);
    nykyTosite_->asetaTyyppi(TositeTyyppi::SAAPUNUTVERKKOLASKU);

    PilviKysely *haku = new PilviKysely( kp()->pilvi(), PilviKysely::GET, laskuOsoite());
    haku->lisaaAttribuutti("format","JSON");
    connect( haku, &KpKysely::vastaus, this, &FinvoiceHaku::jsonSaapuu);
    connect( haku, &KpKysely::virhe, this, virheessa(QStringLiteral("JSON")));
    haku->kysy();
}

std::function<void(int, const QString&)> FinvoiceHaku::virheessa(const QString &vaihe)
{
    return [this, vaihe](int koodi, const QString& selitys) {
        ohita(QString("%1: %2 %3").arg(vaihe).arg(koodi).arg(selitys).trimmed());
    };
}

void FinvoiceHaku::ohita(const QString& syy, bool tilapainen)
{
    // Yksittäisen laskun virhe: vapautetaan varaus syyn kera ja jatketaan
    // seuraavaan, ettei yksi rikkinäinen lasku pysäytä koko hakua. Palvelin
    // laskee epäonnistumiset ja yrittää uudelleen enintään 5 kertaa, minkä
    // jälkeen lasku näkyy aloitussivulla epäonnistuneena.
    debugTrace("FinvoiceHaku ohita " + nykyinen_.value("id").toString() + " " + syy);
    ++ehdotusKierros_;
    if( varattu_) {
        PilviKysely *vapautus = new PilviKysely( kp()->pilvi(), PilviKysely::POST, laskuOsoite() + "/claim/release");
        QVariantMap vapautusData{{"client", asiakasId()}};
        if( !syy.isEmpty())
            vapautusData.insert("reason", syy.left(500));
        if( tilapainen )     // ei lasketa palvelimen 5 epäonnistumisen rajaan
            vapautusData.insert("transient", true);
        vapautus->kysy( vapautusData );
    }
    if( nykyTosite_ ) {
        nykyTosite_->disconnect(this);
        nykyTosite_->deleteLater();
        nykyTosite_ = nullptr;
    }
    ohitettuja_++;
    jatka();
}

void FinvoiceHaku::vahvista(const QString& osoite, int tositeId, int yritys)
{
    // Varaus lopulliseksi: laskusta on nyt tosite. Epäonnistunut vahvistus
    // jättäisi laskun noudettavaksi uudelleen (kaksoistosite), joten yritetään
    // uudelleen kolmesti. Osoite annetaan valmiina, koska haku on jo voinut
    // siirtyä seuraavaan laskuun.
    PilviKysely *vahvistus = new PilviKysely( kp()->pilvi(), PilviKysely::POST, osoite);
    connect( vahvistus, &KpKysely::virhe, this, [this, osoite, tositeId, yritys](int koodi, const QString& selitys) {
        qWarning() << "FinvoiceHaku: varauksen vahvistus epäonnistui" << tositeId << yritys << koodi << selitys;
        if( yritys < 3 )
            QTimer::singleShot(5000 * yritys, this, [this, osoite, tositeId, yritys] { vahvista(osoite, tositeId, yritys + 1); });
    });
    vahvistus->kysy( QVariantMap{{"client", asiakasId()}, {"voucherId", tositeId}} );
}

void FinvoiceHaku::keskeyta()
{
    debugTrace("FinvoiceHaku keskeyta " + nykyinen_.value("id").toString());
    ++ehdotusKierros_;      // odottava ehdotus ei enää jatka tätä laskua
    if( varattu_) {
        PilviKysely *vapautus = new PilviKysely( kp()->pilvi(), PilviKysely::POST, laskuOsoite() + "/claim/release");
        vapautus->kysy( QVariantMap{{"client", asiakasId()}} );
        varattu_ = false;
    }
    hakulista_.clear();
    hakuPaalla_ = false;
}

void FinvoiceHaku::jsonSaapuu(QVariant *data)
{
    debugTrace("FinvoiceHaku json " + QString::fromUtf8(QJsonDocument::fromVariant(data ? *data : QVariant()).toJson(QJsonDocument::Compact)).left(1500));
    haeEhdotus(data->toMap());
}

void FinvoiceHaku::haeEhdotus(const QVariantMap &json)
{
    // Ehdotus lasketaan yleensä laskun saapuessa, mutta vanhoille laskuille
    // ensimmäisellä haulla (AI voi kestää kymmeniä sekunteja). Odotetaan
    // enintään 30 s, sen jälkeen tosite muodostetaan ilman ehdotusta.
    ehdotus_.clear();
    luokitteluEpaonnistui_ = false;
    // Pilven muodostama ennakkoverolasku: kirjaus tulee laskulla ("kirjaus"),
    // ei tiliöintiehdotusta eikä tekoälyä (päätös 2026-12-14)
    if( onkoEnnakkovero(json) ) {
        ++ehdotusKierros_;
        kasitteleJson(json);
        return;
    }
    const int kierros = ++ehdotusKierros_;
    auto jatkaJsonilla = [this, kierros, json] (const QVariantMap& ehdotus) {
        if( kierros != ehdotusKierros_ )
            return;     // jo jatkettu (aikakatkaisu tai vastaus)
        ++ehdotusKierros_;
        if( ehdotus.value("available").toBool())
            ehdotus_ = ehdotus;
        else
            luokitteluEpaonnistui_ = ehdotus.value("error").toString() == QLatin1String("classification_failed");
        kasitteleJson(json);
    };

    PilviKysely *haku = new PilviKysely( kp()->pilvi(), PilviKysely::GET, laskuOsoite() + "/suggestion");
    haku->lisaaAttribuutti("lang", Kielet::instanssi()->uiKieli());
    haku->naytaPalvelinvirheet(false);
    connect( haku, &KpKysely::vastaus, this, [jatkaJsonilla] (QVariant* data) {
        jatkaJsonilla( data ? data->toMap() : QVariantMap());
    });
    connect( haku, &KpKysely::virhe, this, [jatkaJsonilla] {
        jatkaJsonilla(QVariantMap());
    });
    QTimer::singleShot(30000, this, [jatkaJsonilla] { jatkaJsonilla(QVariantMap()); });
    haku->kysy();
}

void FinvoiceHaku::kasitteleJson(const QVariantMap &json)
{
    QString alvtunnus = json.value("toimittaja").toMap().value("alvtunnus").toString();
    if( alvtunnus.isEmpty())
        kumppaniSaapuu(nullptr, json);
    else {
        KpKysely *kysely = kpk("/kumppanit");
        kysely->lisaaAttribuutti("alv", alvtunnus);
        connect( kysely, &KpKysely::vastaus, this, [this, json] (QVariant* data) { this->kumppaniSaapuu(data, json); });
        connect( kysely, &KpKysely::virhe, this, virheessa(QStringLiteral("toimittaja")));
        kysely->kysy();
    }
}

void FinvoiceHaku::kumppaniSaapuu(QVariant *data, const QVariantMap json)
{
    // /kumppanit?alv= palauttaa paikallisessa kirjanpidossa yhden kumppanin
    // mappina, pilvessä mahdollisesti listana: kumpikin kelpaa
    // Hyväksytään vain kumppani, jonka ALV-tunnus todella täsmää myyjään:
    // listan ensimmäinen alkio voi olla eri kumppani (esim. factoring-yhtiö)
    const QString alv = json.value("toimittaja").toMap().value("alvtunnus").toString();
    auto normalisoi = [](QString s) { return s.remove(QRegularExpression("[\\s\\x{00A0}-]")).toUpper(); };
    QVariantList ehdokkaat;
    if( data && data->typeId() == QMetaType::QVariantList)
        ehdokkaat = data->toList();
    else if( data)
        ehdokkaat.append(data->toMap());
    // Kelpaa vain kumppani, jolla on id ja sama (ei-tyhjä) ALV-tunnus. Jos
    // samalla tunnuksella on useita, suositaan myyjän nimistä
    QString alvN = normalisoi(alv);
    if( alvN.length() <= 2) alvN.clear();   // pelkkä maatunnus ei ole tunnus
    const QString myyjaNimi = json.value("toimittaja").toMap().value("nimi").toString().simplified();
    QVariantMap kmap;
    for( const QVariant& e : std::as_const(ehdokkaat)) {
        const QVariantMap m = e.toMap();
        if( alvN.isEmpty() || m.value("id").toInt() <= 0) continue;
        if( normalisoi(m.value("alvtunnus").toString()) != alvN) continue;
        if( kmap.isEmpty()) kmap = m;
        if( m.value("nimi").toString().simplified().compare(myyjaNimi, Qt::CaseInsensitive) == 0) {
            kmap = m;
            break;
        }
    }
    if( kmap.value("id").toInt() > 0) {
        nykyTosite_->asetaKumppani(kmap.value("id").toInt() );
    } else {
        nykyTosite_->asetaKumppani(json.value("toimittaja").toMap());
    }

    asetaOtsaketiedot(nykyTosite_, json);
    const QDate pvm = json.value("lasku").toMap().value("pvm").toDate();

    bool aiEhdotus = false;
    // Palkoissa jo kirjattu lakisääteinen vakuutuslasku: ei vientejä, jottei
    // kulu kirjaudu kahteen kertaan. Pankkimaksu kirjataan palkkavelkaa vastaan.
    eiKirjata_ = eiKirjata(ehdotus_);
    const QString lakisaateinen = lakisaateinenTeksti(ehdotus_);
    const int menotili = kmap.value("menotili", kp()->asetukset()->asetus(AsetusModel::OletusMenotili)).toInt();
    QString ennakkoveroHuom;
    if( onkoEnnakkovero(json) ) {
        // Ennakkovero: täsmälleen pilven antama kirjaus, ei alvia
        bool ok = false;
        const QList<TositeVienti> viennit = ennakkoveroViennit(json, &ok, nykyTosite_->pvm());
        for( const TositeVienti& v : viennit )
            nykyTosite_->viennit()->lisaa(v);
        if( !ok ) {
            ennakkoveroHuom = tr("Ennakkoveron kirjauksen tiliä ei löydy tilikartasta – kirjaa lasku käsin.");
            nykyTosite_->asetaHuomio(true);
        }
    } else if( !json.value("vastaanottoVirhe").toString().isEmpty() ) {
        // Palvelin ei saanut verkkolaskun XML:ää luettua: toimittaja, lasku ja
        // alv ovat tyhjiä. Ei vientejä eikä tiliöintiehdotusta – käsin liitteen mukaan.
        nykyTosite_->asetaHuomio(true);
        aiEhdotus = false;
    } else if( !eiKirjata_ ) {
        for( const TositeVienti& vienti : muodostaViennit(json, ehdotus_, menotili,
                                                           kp()->onkoMaksuperusteinenAlv(pvm), &aiEhdotus))
            nykyTosite_->viennit()->lisaa(vienti);
    }

    QStringList huomautukset;
    if( !json.value("vastaanottoVirhe").toString().isEmpty() )
        huomautukset << tr("Verkkolaskun sisältöä ei voitu lukea. Kirjaa lasku käsin liitteen mukaan.");
    if( json.value("alvTarkistettava").toBool() )
        huomautukset << tr("Laskun arvonlisäverotiedot ovat puutteelliset – tarkista alv alkuperäisestä laskusta.");
    if( !ennakkoveroHuom.isEmpty() )
        huomautukset << ennakkoveroHuom;
    if( !lakisaateinen.isEmpty() ) {
        huomautukset << lakisaateinen;
        if( eiKirjata_ )
            nykyTosite_->asetaOtsikko( tr("Palkoissa jo kirjattu – ei kirjata uudelleen") + QStringLiteral(": ") + nykyTosite_->otsikko());
        else
            nykyTosite_->asetaHuomio(true);     // käyttäjä päättää: kuluksi tai poisto
        aiEhdotus = false;
    }
    // Sähköpostilla saapunut lasku: tiedot on tunnistettu liitteestä
    const QVariantMap sahkoposti = json.value("_email_source").toMap();
    if( sahkoposti.value("representation").toString() == QLatin1String("recognized_attachment")
            || sahkoposti.value("review_required").toBool() )
        huomautukset << tr("Lasku on tullut sähköpostilla ja sen tiedot on tunnistettu liitteestä – tarkista tiedot alkuperäistä liitettä vasten.");
    // Tunnistuksen havaitsemat puutteet: puuttuvia tietoja ei arvata
    for( const QVariant& koodi : sahkoposti.value("review_issues").toList() )
        huomautukset << QStringLiteral("• ") + tarkistusTeksti(koodi.toString());
    if( !json.value("lasku").toMap().value("pvm").toDate().isValid() )
        huomautukset << tr("Laskun päivämäärä puuttuu: tositteen päivämääränä on vastaanottopäivä.");
    if( aiEhdotus )
        huomautukset << tr("Tiliöinti on tekoälyn ehdotus – tarkista tilit ennen kirjaamista.");
    if( luokitteluEpaonnistui_ && json.value("vastaanottoVirhe").toString().isEmpty() && !onkoEnnakkovero(json) )
        huomautukset << tr("Automaattinen tiliöinti epäonnistui tällä kertaa – valitse tilit itse.");
    if( !huomautukset.isEmpty() )
        nykyTosite_->asetaKommentti(huomautukset.join("\n"));

    // Maventan laskutunnus talteen, jotta maksutiedot (QR- ja viivakoodi)
    // voidaan hakea myöhemmin tositteelta
    nykyTosite_->setData(Tosite::MAVENTAID, nykyinen_.value("id").toString());

    PilviKysely *haku = new PilviKysely( kp()->pilvi(), PilviKysely::GET, laskuOsoite());
    haku->lisaaAttribuutti("format","ORIGINAL_OR_GENERATED_IMAGE");
    // 503 finvoice_image_unavailable: kuvaa ei nyt saatu. Ei virheikkunaa eikä tyhjää
    // liitettä: lasku ohitetaan (varaus vapautetaan) ja palvelin yrittää myöhemmin uudelleen.
    haku->naytaPalvelinvirheet(false);
    connect( haku, &KpKysely::vastaus, this, &FinvoiceHaku::kuvaSaapuu);
    connect( haku, &KpKysely::virhe, this, [this](int koodi, const QString& selitys) {
        ohita(QString("kuva: %1 %2").arg(koodi).arg(selitys).trimmed(), koodi == 503);
    });
    haku->kysy();
}

bool FinvoiceHaku::onkoEnnakkovero(const QVariantMap &json)
{
    const QVariant e = json.contains("ennakkovero") ? json.value("ennakkovero")
                                                     : json.value("payload").toMap().value("ennakkovero");
    return !e.toMap().isEmpty();
}

QList<TositeVienti> FinvoiceHaku::ennakkoveroViennit(const QVariantMap &json, bool *ok, const QDate &tositePvm)
{
    // "kirjaus": {"debet": "<asetusavain>", "kredit": "<asetusavain>"}: tilit
    // kirjanpidon omista asetuksista (ei kiinteitä tilinumeroita). Numero kelpaa myös.
    if( ok ) *ok = false;
    QList<TositeVienti> tulos;
    const QVariantMap kirjaus = json.contains("kirjaus") ? json.value("kirjaus").toMap()
                                                         : json.value("payload").toMap().value("kirjaus").toMap();
    auto tili = [](const QVariant& arvo) -> int {
        bool numero = false;
        const int n = arvo.toString().toInt(&numero);
        // Ostovelkatili: sama oletus kuin muilla saapuneilla laskuilla (vanhat kirjanpidot)
        const int nro = numero ? n
                      : arvo.toString() == QLatin1String("Ostovelkatili") ? kp()->asetukset()->luku("Ostovelkatili", 2960)
                      : kp()->asetukset()->luku(arvo.toString());
        return nro && kp()->tilit()->tiliNumerolla(nro).onkoValidi() ? nro : 0;
    };
    const int debet = tili(kirjaus.value("debet"));
    const int kredit = tili(kirjaus.value("kredit"));
    const QVariantMap lasku = json.value("lasku").toMap();
    // Summa tiukasti: "123.45" tai "123,45", positiivinen; muuten ei kirjausta
    // Kokonaisosa enintään 12 numeroa (ei ylivuotoa)
    static const QRegularExpression summaRe(QStringLiteral("^\\s*(\\d{1,12})(?:[.,](\\d{1,2}))?\\s*$"));
    const QRegularExpressionMatch m = summaRe.match(lasku.value("summa", json.value("summa")).toString());
    if( !m.hasMatch() )
        return tulos;
    const qlonglong sentit = m.captured(1).toLongLong() * 100 + m.captured(2).leftJustified(2, QLatin1Char('0')).toLongLong();
    const Euro summa = Euro::fromCents(sentit);
    // Sama päivä kuin tositteella (laskun pvm, muuten vastaanottopäivä)
    const QDate pvm = tositePvm.isValid() ? tositePvm
                    : lasku.value("pvm").toDate().isValid() ? lasku.value("pvm").toDate() : QDate::currentDate();
    if( !debet || !kredit || sentit <= 0 )
        return tulos;

    TositeVienti vasta;      // verotili (velka Verohallinnolle)
    vasta.setPvm(pvm);
    vasta.setTyyppi(TositeVienti::OSTO + TositeVienti::VASTAKIRJAUS);
    vasta.setTili(kredit);
    vasta.setKredit(summa);
    // Oma tase-erä vain, jos tilillä on tase-erittely (pankkimaksun täsmäytys)
    if( kp()->tilit()->tiliNumerolla(kredit).eritellaankoTase() )
        vasta.setEra(-1);
    tulos << vasta;

    TositeVienti kulu;       // ennakkovero
    kulu.setPvm(pvm);
    kulu.setTyyppi(TositeVienti::OSTO + TositeVienti::KIRJAUS);
    kulu.setTili(debet);
    kulu.setDebet(summa);
    kulu.setAlvKoodi(AlvKoodi::EIALV);
    tulos << kulu;

    if( ok ) *ok = true;
    return tulos;
}

bool FinvoiceHaku::eiKirjata(const QVariantMap &ehdotus)
{
    return ehdotus.value("lahde").toString() == QLatin1String("statutory")
            && ehdotus.value("eiKirjata").toBool();
}

QString FinvoiceHaku::lakisaateinenTeksti(const QVariantMap &ehdotus)
{
    if( ehdotus.value("lahde").toString() != QLatin1String("statutory") )
        return QString();
    const QString syy = ehdotus.value("syy").toString();
    const QString laji = ehdotus.value("laji").toString();
    const QString vakuuttaja = ehdotus.value("vakuuttaja").toString();   // erisnimi, ei käännetä

    QString lajiNimi;
    if( laji == QLatin1String("tyel") ) lajiNimi = tr("Työeläkevakuutus (TyEL)");
    else if( laji == QLatin1String("unemployment") ) lajiNimi = tr("Työttömyysvakuutus");
    else if( laji == QLatin1String("pension") ) lajiNimi = tr("Eläkevakuutus");
    else lajiNimi = tr("Lakisääteinen vakuutus");
    const QString nimi = vakuuttaja.isEmpty() ? lajiNimi : QStringLiteral("%1, %2").arg(lajiNimi, vakuuttaja);

    QStringList rivit;
    if( syy == QLatin1String("statutory_credit_note") ) {
        // Hyvityslasku (myös työttömyysvakuutusrahaston palautus)
        rivit << tr("Lakisääteisen vakuutuksen hyvityslasku.") + QStringLiteral(" (") + nimi + QStringLiteral(")");
        rivit << tr("Tarkista, kohdistuuko hyvitys palkoissa kirjattuihin maksuihin, ennen kuin kirjaat sen.");
    } else if( syy == QLatin1String("policy_evidence_conflicts") ) {
        rivit << tr("Vakuutuksen tiedot ovat ristiriitaiset: laskulta ja palkkatiedoista löytyi eri tietoja.") + QStringLiteral(" (") + nimi + QStringLiteral(")");
        rivit << tr("Tarkista, onko maksu jo kirjattu palkoissa, ennen kuin kirjaat laskun.");
    } else if( eiKirjata(ehdotus) ) {
        rivit << tr("Palkoissa jo kirjattu – ei kirjata uudelleen.") + QStringLiteral(" (") + nimi + QStringLiteral(")");
        rivit << tr("Laskua ei kirjata kuluksi, koska maksu on jo kirjattu palkkakirjauksessa. Maksa lasku normaalisti: pankkimaksu kirjataan palkkojen vakuutusmaksuvelkaa vastaan.");
    } else if( syy == QLatin1String("tyel_policy_unread") ) {
        // TyEL-lasku ilman luettavaa vakuutusnumeroa: työntekijöiden TyEL vai yrittäjän oma YEL?
        rivit << tr("Työeläkeyhtiön TyEL-lasku, jonka vakuutusnumeroa ei voitu lukea.") + QStringLiteral(" (") + nimi + QStringLiteral(")");
        rivit << tr("Jos kyse on työntekijöiden TyEL-maksusta, se on jo kirjattu palkoissa: maksa lasku, mutta älä kirjaa sitä. Jos kyse on omasta YEL-maksustasi, kirjaa lasku kuluksi.");
    } else {
        rivit << tr("Lakisääteinen vakuutuslasku, jonka vakuutusnumeroa ei voitu tarkistaa.") + QStringLiteral(" (") + nimi + QStringLiteral(")");
        rivit << tr("Jos maksu on jo kirjattu palkoissa, älä kirjaa laskua kuluksi vaan poista tosite. Muuten kirjaa lasku tavallisena kuluna.");
    }
    // Tuntematon syykoodi näytetään sellaisenaan, ei hiljaa ohiteta
    static const QSet<QString> tunnetut = {"tyel_accrued_in_payroll", "unemployment_accrued_in_payroll",
                                           "statutory_credit_note", "policy_lookup_failed",
                                           "policy_evidence_conflicts", "tyel_policy_unread"};
    if( !syy.isEmpty() && !tunnetut.contains(syy) )
        rivit << tr("Syykoodi: %1").arg(syy);

    const QVariantMap maara = ehdotus.value("maaraTarkistus").toMap();
    if( !maara.isEmpty() ) {
        const QString lasku = Euro::fromCents(maara.value("billCents").toLongLong()).display();
        if( maara.value("matches").toBool() ) {
            rivit << tr("Summa %1 vastaa kuukauden %2 palkoissa kirjattua määrää.")
                     .arg(lasku, maara.value("month").toString());
        } else {
            QStringList vertailu;
            for( const QVariant& v : maara.value("compared").toList() ) {
                const QVariantMap m = v.toMap();
                vertailu << QStringLiteral("%1: %2").arg(m.value("month").toString(),
                                                         Euro::fromCents(m.value("accruedCents").toLongLong()).display());
            }
            rivit << tr("Huom! Laskun summa %1 ei vastaa palkoissa kirjattua määrää (%2).")
                     .arg(lasku, vertailu.isEmpty() ? tr("ei kirjauksia") : vertailu.join(QStringLiteral(", ")));
        }
    }
    return rivit.join(QStringLiteral("\n"));
}

QString FinvoiceHaku::tarkistusTeksti(const QString &koodi)
{
    // payload._email_source.review_issues -koodit luettavaksi
    static const QRegularExpression riviRe(QStringLiteral("^row_(\\d+)_(.+)$"));
    const QRegularExpressionMatch rivi = riviRe.match(koodi);
    if( rivi.hasMatch() ) {
        const QString n = rivi.captured(1);
        const QString lopuke = rivi.captured(2);
        if( lopuke == QLatin1String("missing_net") ) return tr("Rivi %1: veroton summa puuttuu").arg(n);
        if( lopuke == QLatin1String("missing_vat") ) return tr("Rivi %1: arvonlisävero puuttuu").arg(n);
        if( lopuke == QLatin1String("vat_rate_missing") ) return tr("Rivi %1: verokanta puuttuu").arg(n);
        if( lopuke == QLatin1String("vat_mismatch") ) return tr("Rivi %1: arvonlisävero ei täsmää verokantaan").arg(n);
    }
    if( koodi.startsWith(QLatin1String("missing_")) ) {
        const QString kentta = koodi.mid(8);
        QString nimi;
        if( kentta == QLatin1String("supplier_name") ) nimi = tr("toimittajan nimi");
        else if( kentta == QLatin1String("buyer_name") ) nimi = tr("ostajan nimi");
        else if( kentta == QLatin1String("invoice_number") ) nimi = tr("laskun numero");
        else if( kentta == QLatin1String("invoice_date") ) nimi = tr("laskun päivämäärä");
        else if( kentta == QLatin1String("due_date") ) nimi = tr("eräpäivä");
        else if( kentta == QLatin1String("iban") ) nimi = tr("tilinumero (IBAN)");
        else if( kentta == QLatin1String("currency") ) nimi = tr("valuutta");
        else if( kentta == QLatin1String("rows") ) nimi = tr("laskurivit");
        else if( kentta == QLatin1String("gross_total") ) nimi = tr("loppusumma");
        else if( kentta == QLatin1String("net_total") ) nimi = tr("veroton summa");
        else if( kentta == QLatin1String("vat_total") ) nimi = tr("arvonlisävero yhteensä");
        else nimi = kentta;
        return tr("Laskulta puuttuu: %1").arg(nimi);
    }
    if( koodi == QLatin1String("invalid_currency") ) return tr("Valuutta on virheellinen");
    if( koodi == QLatin1String("invalid_invoice_date") ) return tr("Laskun päivämäärä on virheellinen");
    if( koodi == QLatin1String("invalid_due_date") ) return tr("Eräpäivä on virheellinen");
    if( koodi == QLatin1String("totals_mismatch") ) return tr("Laskun summat eivät täsmää keskenään");
    if( koodi == QLatin1String("row_net_totals_mismatch") ) return tr("Rivien verottomat summat eivät täsmää laskun verottomaan summaan");
    if( koodi == QLatin1String("row_vat_totals_mismatch") ) return tr("Rivien arvonlisäverot eivät täsmää laskun verosummaan");
    if( koodi == QLatin1String("buyer_mismatch") ) return tr("Ostajan Y-tunnus ei ole tämän kirjanpidon Y-tunnus – lasku ei ehkä kuulu tälle yritykselle");
    if( koodi == QLatin1String("xml_not_rendered") ) return tr("Laskun kuvaa ei voitu muodostaa – katso alkuperäinen liite");
    if( koodi == QLatin1String("finvoice_format_review") ) return tr("Verkkolaskun muoto vaatii tarkistusta");
    if( koodi == QLatin1String("recognition_missing") ) return tr("Liitettä ei voitu tunnistaa – syötä tiedot käsin");
    if( koodi == QLatin1String("barcode_differs") ) return tr("Laskun pankkiviivakoodi ei vastaa tunnistettua tilinumeroa tai viitenumeroa, eikä viivakoodia käytetty – tarkista maksutiedot alkuperäisestä laskusta");
    if( koodi == QLatin1String("iban_from_barcode") ) return tr("Tilinumeroa ei tunnistettu, se täydennettiin pankkiviivakoodista");
    if( koodi == QLatin1String("reference_from_barcode") ) return tr("Viitenumeroa ei tunnistettu, se täydennettiin pankkiviivakoodista");
    return tr("Tarkistettava: %1").arg(koodi);
}

void FinvoiceHaku::asetaOtsaketiedot(Tosite *tosite, const QVariantMap &json)
{
    // Laskun otsaketiedot tositteelle (erillisenä, jotta testattavissa)
    QVariantMap lasku = json.value("lasku").toMap();
    QDate pvm = lasku.value("pvm").toDate();

    if( pvm.isValid() ) {
        tosite->asetaPvm(pvm);
        tosite->asetaLaskupvm(pvm);
    } else {
        // Tunnistettu lasku ilman päivämäärää: tosite tarvitsee päivämäärän,
        // käytetään vastaanottopäivää (laskun oma päivämäärä jää tyhjäksi)
        // ISO 8601; vanhemmissa tallenteissa välilyönti T:n paikalla
        const QDateTime saapui = QDateTime::fromString(
                    json.value("_email_source").toMap().value("received_at").toString().trimmed().replace(' ', 'T'), Qt::ISODate);
        tosite->asetaPvm(saapui.isValid() ? saapui.toLocalTime().date() : QDate::currentDate());
    }
    tosite->asetaErapvm(lasku.value("erapvm").toDate());
    tosite->asetaViite(lasku.value("viite").toString());

    // Laskun numero ja otsikko verkkolaskulta: ilman niitä tosite näkyi
    // nimettömänä ja listoilla viitteellä ("Lasku 1232")
    const QString laskunumero = lasku.value("numero").toString();
    if( !laskunumero.isEmpty())
        tosite->asetaLaskuNumero(laskunumero);

    // Muut Finvoicen otsaketiedot, jos palvelin ne antaa
    if( lasku.value("toimituspvm").toDate().isValid())
        tosite->lasku().setToimituspvm( lasku.value("toimituspvm").toDate() );
    if( !lasku.value("tilausnumero").toString().isEmpty())
        tosite->lasku().setTilausNumero( lasku.value("tilausnumero").toString() );
    if( !lasku.value("ostajanviite").toString().isEmpty())
        tosite->lasku().setAsiakasViite( lasku.value("ostajanviite").toString() );
    if( lasku.value("tilauspvm").toDate().isValid())
        tosite->lasku().setTilausPvm( lasku.value("tilauspvm").toDate() );
    if( !lasku.value("tilaaja").toString().isEmpty())
        tosite->lasku().setTilaaja( lasku.value("tilaaja").toString() );
    if( !lasku.value("sopimusnumero").toString().isEmpty())
        tosite->lasku().setSopimusnumero( lasku.value("sopimusnumero").toString() );
    if( !lasku.value("myyja").toString().isEmpty())
        tosite->lasku().setMyyja( lasku.value("myyja").toString() );
    if( lasku.contains("viivastyskorko"))
        // Palvelin antaa koron suomalaisittain ("5,1")
        tosite->lasku().setViivastyskorko( lasku.value("viivastyskorko").toString().replace(',', '.').toDouble() );
    QStringList lisatiedot;
    for( const char* avain : {"lisatiedot", "maksuehto"})
        if( !lasku.value(avain).toString().isEmpty())
            lisatiedot << lasku.value(avain).toString();
    if( !lisatiedot.isEmpty())
        tosite->lasku().setLisatiedot( lisatiedot.join("\n") );
    // Vain näyttöä ja maksua varten (kiertosivun QR/viivakoodi): myyjä on
    // vähentänyt aiemman suorituksen, kirjaus pysyy laskun kokonaissummassa
    for( const char* avain : {"maksettava", "aiemminSuoritettu"})
        if( !lasku.value(avain).toString().trimmed().isEmpty())
            tosite->lasku().set(avain, lasku.value(avain).toString().trimmed());
    const QVariantList laskurivit = json.value("rivit").toList();
    QString otsikko = laskurivit.value(0).toMap().value("nimi").toString().simplified();
    if( laskurivit.count() > 1 && !otsikko.isEmpty())
        otsikko = tr("%1 ym.").arg(otsikko);
    if( otsikko.isEmpty())
        otsikko = json.value("toimittaja").toMap().value("nimi").toString();
    if( !laskunumero.isEmpty())
        otsikko = otsikko.isEmpty() ? laskunumero : QString("%1 %2").arg(otsikko, laskunumero);
    // Pilven valmis otsikko (esim. "Ennakkovero 2027, erä 3/12, eräpäivä 23.03.2027")
    const QString valmisOtsikko = lasku.value("otsikko").toString().simplified();
    if( !valmisOtsikko.isEmpty() )
        otsikko = valmisOtsikko;
    tosite->asetaOtsikko(otsikko);
}

namespace {
// Pilven JSON: kenttä joko päätasolla tai payload-kentän alla
QVariant kentta(const QVariantMap& json, const char* avain)
{
    if( json.contains(QLatin1String(avain)) )
        return json.value(QLatin1String(avain));
    return json.value(QStringLiteral("payload")).toMap().value(QLatin1String(avain));
}
}

QList<TositeVienti> FinvoiceHaku::muodostaViennit(const QVariantMap &json, const QVariantMap &ehdotus,
                                                  int menotili, bool maksuperusteinen, bool *aiEhdotus)
{
    // Saapuneen verkkolaskun viennit samalla logiikalla kuin käsin kirjattaessa
    // (ApuriRivi): mm. käännetyn verovelvollisuuden vero- ja vähennysviennit
    // sekä maksuperusteisen alvin kohdentamaton saatava syntyvät oikein.
    // Erillinen funktio, jotta sitä voi testata palvelimen esimerkkilaskuilla.
    QList<TositeVienti> tulos;
    const QVariantMap lasku = json.value("lasku").toMap();
    const QDate pvm = lasku.value("pvm").toDate();
    const QVariantList ehdotusRivit = ehdotus.value("rivit").toList();

    static const QSet<int> myyntikoodit = {AlvKoodi::MYYNNIT_NETTO, AlvKoodi::MYYNNIT_BRUTTO,
                                           AlvKoodi::MYYNNIT_MARGINAALI, AlvKoodi::YHTEISOMYYNTI_TAVARAT,
                                           AlvKoodi::YHTEISOMYYNTI_PALVELUT, AlvKoodi::RAKENNUSPALVELU_MYYNTI,
                                           AlvKoodi::MAKSUPERUSTEINEN_MYYNTI};
    static const QSet<int> kaannetyt = {AlvKoodi::YHTEISOHANKINNAT_TAVARAT, AlvKoodi::YHTEISOHANKINNAT_PALVELUT,
                                        AlvKoodi::RAKENNUSPALVELU_OSTO, AlvKoodi::MAAHANTUONTI,
                                        AlvKoodi::MAAHANTUONTI_PALVELUT};

    Euro saldo;     // debet - kredit, vastakirjaus tasaa
    for( const QVariant& alvi : json.value("alv").toList()) {
        const QVariantMap alvmap = alvi.toMap();
        int koodi = alvmap.value("alvkoodi").toInt();
        double prosentti = alvmap.value("alvprosentti").toDouble();
        // Saapunut lasku on aina ostoa: myynnin koodi (11–18) vastaavaksi ostokoodiksi
        if( myyntikoodit.contains(koodi))
            koodi += 10;

        const double laskunProsentti = prosentti;   // laskun oma kanta (ennen käännetyn muutosta)
        auto sopii = [&](const QVariantMap& e) {
            // Käännetyn verovelvollisuuden ehdotuksella on Suomen verokanta
            // (esim. 25,5), vaikka laskun oma rivi on 0 %: sekin kelpaa.
            const bool kaannettyEhdotus = laskunProsentti < 0.01 && kaannetyt.contains(e.value("alvkoodi").toInt());
            return qAbs(e.value("alvprosentti").toDouble() - laskunProsentti) <= 0.01 || kaannettyEhdotus;
        };
        auto ehdotuksenTili = [&](const QVariantMap& e) {
            // An unknown suggested account falls back to the default expense
            // account, but the VAT treatment of the suggestion still applies.
            const int ehdotettuTili = e.value("tili").toInt();
            return ehdotettuTili && kp()->tilit()->tiliNumerolla(ehdotettuTili).onkoValidi() ? ehdotettuTili : menotili;
        };
        auto ehdotuksenMerkinta = [&](const QVariantMap& e) {
            QVariantMap m;
            m.insert("lahde", e.value("lahde", ehdotus.value("lahde")));
            m.insert("peruste", e.value("peruste", ehdotus.value("peruste")));
            // Palvelimen yksiselitteiset alv-kentät: näytetään käyttäjälle
            // ("tarkistettava" = needs_review), ei päätellä asiakkaassa
            for( const char* avain : {"vat_basis", "vat_source", "needs_review", "review_reason"})
                if( e.contains(avain))
                    m.insert(avain, e.value(avain));
            if( aiEhdotus )
                *aiEhdotus |= m.value("lahde").toString() == "ai";
            return m;
        };

        int tili = menotili;
        QVariantMap merkinta;
        QList<QVariantMap> sopivat;
        for( const QVariant& er : ehdotusRivit ) {
            const QVariantMap e = er.toMap();
            if( sopii(e) )
                sopivat << e;
        }
        if( !sopivat.isEmpty() ) {
            const QVariantMap& e = sopivat.first();
            tili = ehdotuksenTili(e);
            // Käännetty verovelvollisuus ilman Suomen alvia laskulla (koodi 0):
            // otetaan ehdotuksen koodi ja Suomen yleinen verokanta
            const int ehdotettuKoodi = e.value("alvkoodi").toInt();
            if( koodi == AlvKoodi::EIALV && kaannetyt.contains(ehdotettuKoodi)) {
                koodi = ehdotettuKoodi;
                prosentti = yleinenAlv(pvm) / 100.0;
            }
            merkinta = ehdotuksenMerkinta(e);
        }
        // Maksuperusteisessa kirjanpidossa ostot maksuperusteisella koodilla
        if( maksuperusteinen && koodi == AlvKoodi::OSTOT_NETTO)
            koodi = AlvKoodi::MAKSUPERUSTEINEN_OSTO;

        const Euro ryhmanNetto = Euro::fromString(alvmap.value("netto").toString());
        const Euro ryhmanVero = Euro::fromString(alvmap.value("vero").toString());

        // Saman verokannan jako eri tileille: jokaisella ehdotusrivillä oma
        // "netto" ja valinnaisesti "laskurivit" (json.rivit-indeksit 0-).
        // Jaetaan vain, jos nettojen summa täsmää laskun verokannan nettoon;
        // muuten koko verokanta yhdelle tilille kuten ennenkin.
        struct Osa { int tili; QVariantMap merkinta; Euro netto; Euro vero; QSet<int> rivit; bool rajattu; };
        QList<Osa> osat;
        const QVariantList laskunRivit = json.value("rivit").toList();
        auto riviSopii = [&](const QVariantMap& rivi) {
            const double riviProsentti = rivi.value("alvprosentti").toDouble();
            // Käännetyn verovelvollisuuden riveillä laskun oma kanta on 0
            return qAbs(riviProsentti - alvmap.value("alvprosentti").toDouble()) <= 0.01 ||
                   (kaannetyt.contains(koodi) && riviProsentti < 0.01);
        };
        if( sopivat.count() > 1 ) {
            // Jaetaan vain, kun kaikki ehdot täyttyvät; muuten vanha tapa
            Euro summa;
            // Käännetyssä verovelvollisuudessa vero lasketaan verokannasta
            // riveittäin: jako muuttaisi pyöristystä -> ei jaeta
            bool kelpaa = ryhmanNetto != Euro::Zero && !kaannetyt.contains(koodi);
            const int ekaKoodi = sopivat.first().value("alvkoodi").toInt();
            for( const QVariantMap& e : sopivat ) {
                const Euro n = Euro::fromString(e.value("netto").toString());
                // netto pakollinen, samanmerkkinen kuin ryhmä ja ei nolla
                // Uusi muoto tunnistetaan laskurivit-kentästä: vanhalla palvelimella
                // oli rivikohtainen numeerinen netto ilman laskurivejä (ei jaeta)
                if( !e.contains("netto") || !e.contains("laskurivit") || n == Euro::Zero || (n.cents() > 0) != (ryhmanNetto.cents() > 0) ) { kelpaa = false; break; }
                // sama alv-koodi kaikilla (muuten käännetty/tavallinen sekaisin)
                if( e.value("alvkoodi").toInt() != ekaKoodi ) { kelpaa = false; break; }
                // järjettömän suuret summat (ylivuoto summattaessa) -> ei jaeta
                if( qAbs(n.cents()) > 100000000000000LL ) { kelpaa = false; break; }
                // laskurivit, jos annettu, on oltava lista
                if( e.contains("laskurivit") && e.value("laskurivit").typeId() != QMetaType::QVariantList ) { kelpaa = false; break; }
                // laskurivit: olemassa ja tätä verokantaa
                for( const QVariant& lr : e.value("laskurivit").toList() ) {
                    bool ok = false;
                    const int nro = lr.toInt(&ok);
                    if( !ok || nro < 0 || nro >= laskunRivit.count() || !riviSopii(laskunRivit.at(nro).toMap()) ) { kelpaa = false; break; }
                }
                if( !kelpaa ) break;
                // vero * netto ei saa ylivuotaa (jako sentteinä)
                if( qAbs(n.cents()) && qAbs(ryhmanVero.cents()) > std::numeric_limits<qlonglong>::max() / qAbs(n.cents()) ) { kelpaa = false; break; }
                summa += n;
            }
            if( kelpaa && summa == ryhmanNetto ) {
                // Vero suurimman jäännöksen menetelmällä: jokainen osa saa
                // nettonsa suhteessa joko alas- tai ylöspyöristetyn veron,
                // etumerkki pysyy ryhmän verona ja summa on täsmälleen laskun vero
                const qlonglong veroAbs = qAbs(ryhmanVero.cents());
                const qlonglong nettoAbs = qAbs(ryhmanNetto.cents());
                const qlonglong etumerkki = ryhmanVero.cents() < 0 ? -1 : 1;
                QList<qlonglong> sentit;
                QList<QPair<qlonglong,int>> jaannokset;
                qlonglong jaettu = 0;
                for( int i = 0; i < sopivat.count(); ++i ) {
                    const qlonglong n = qAbs(Euro::fromString(sopivat.at(i).value("netto").toString()).cents());
                    const qlonglong osoittaja = veroAbs * n;
                    sentit << osoittaja / nettoAbs;
                    jaannokset << qMakePair(osoittaja % nettoAbs, i);
                    jaettu += sentit.last();
                }
                std::stable_sort(jaannokset.begin(), jaannokset.end(),
                                 [](const QPair<qlonglong,int>& a, const QPair<qlonglong,int>& b){ return a.first > b.first; });
                for( int k = 0; k < veroAbs - jaettu && k < jaannokset.count(); ++k )
                    sentit[jaannokset.at(k).second] += 1;

                for( int i = 0; i < sopivat.count(); ++i ) {
                    const QVariantMap& e = sopivat.at(i);
                    Osa osa;
                    osa.tili = ehdotuksenTili(e);
                    osa.merkinta = i == 0 ? merkinta : ehdotuksenMerkinta(e);
                    osa.netto = Euro::fromString(e.value("netto").toString());
                    osa.vero = Euro::fromCents(etumerkki * sentit.at(i));
                    osa.rajattu = e.contains("laskurivit");
                    for( const QVariant& n : e.value("laskurivit").toList() )
                        osa.rivit.insert(n.toInt());
                    osat << osa;
                }
            }
        }
        const bool jaettu = osat.count() > 1;
        if( osat.isEmpty() )
            osat << Osa{tili, merkinta, ryhmanNetto, ryhmanVero, {}, false};

        for( const Osa& osa : osat ) {
        // Rivin selitteeksi saman verokannan laskurivien nimet ja lisätiedot,
        // esim. "Tuote 1 – Rivin lisätieto"
        QStringList nimet;
        QVariantList tuotteet;      // json.items: {orig, lang, tr:{raporttikieli: käännös}}
        for( int riviNro = 0; riviNro < laskunRivit.count(); ++riviNro ) {
            if( osa.rajattu && !osa.rivit.contains(riviNro) )
                continue;
            const QVariantMap rivi = laskunRivit.at(riviNro).toMap();
            if( !riviSopii(rivi) )
                continue;
            // Nimike, kuvaus (selite) ja rivin lisätieto samaan selitteeseen
            QStringList osat;
            for( const char* avain : {"nimi", "selite", "lisatiedot"}) {
                const QString osa = rivi.value(avain).toString().simplified();
                if( !osa.isEmpty() && !osat.contains(osa))
                    osat << osa;
            }
            const QString teksti = osat.join(" – ");
            if( !teksti.isEmpty() && !nimet.contains(teksti))
                nimet << teksti;

            // Tuote rakenteisena: alkuperäinen nimi ja käännös raporttikielelle
            // (pilvi: kaannokset[kieli] = {nimi trimmattuna: käännös})
            const QString nimi = rivi.value("nimi").toString().trimmed();
            if( !nimi.isEmpty() ) {
                QVariantMap tuote;
                tuote.insert("orig", nimi);
                const QString laskunKieli = kentta(json, "kieli").toString().left(2).toLower();
                if( !laskunKieli.isEmpty() )
                    tuote.insert("lang", laskunKieli);
                // Kaikki pilven valmiiksi kääntämät kielet, ei vain raporttikieli
                const QVariantMap kaikki = kentta(json, "kaannokset").toMap();
                QVariantMap tr;
                for( auto it = kaikki.constBegin(); it != kaikki.constEnd(); ++it ) {
                    const QString kieli = it.key().left(2).toLower();
                    if( kieli.isEmpty() || kieli == laskunKieli )
                        continue;
                    const QVariantMap sanasto = it.value().toMap();
                    QString kaannos = sanasto.value(nimi).toString();
                    if( kaannos.isEmpty() )
                        kaannos = sanasto.value(nimi.simplified()).toString();
                    if( !kaannos.isEmpty() )
                        tr.insert(kieli, kaannos);
                }
                if( !tr.isEmpty() )
                    tuote.insert("tr", tr);
                tuotteet << tuote;
            }
        }

        ApuriRivi apuri(osa.tili, pvm);
        apuri.setAlvkoodi(koodi);
        apuri.setAlvprosentti(prosentti);
        apuri.setNetto( osa.netto );
        // Laskun oma veron määrä (pyöristykset laskun mukaan); käännetyssä
        // verovelvollisuudessa vero lasketaan verokannasta
        const Euro vero = osa.vero;
        // Jaetussa ryhmässä myös 0-vero asetetaan, ettei ApuriRivi laske sitä
        // uudelleen verokannasta (summa ei enää täsmäisi laskuun)
        if( !kaannetyt.contains(koodi) && (vero || jaettu))
            apuri.setNetonVero(vero);
        if( !nimet.isEmpty())
            apuri.setSelite( nimet.join(", ").left(200) );

        bool ensimmainen = true;
        for( const QVariant& v : apuri.viennit(TositeVienti::OSTO, false, QString(), QVariantMap(), pvm)) {
            TositeVienti vienti(v.toMap());
            if( ensimmainen && !osa.merkinta.isEmpty())
                vienti.insert("ehdotus", osa.merkinta);
            // Tuotteet nettoriville ja verorivelle (kuten ABK-tuonnissa);
            // selitteeseen ei lisätä items-osaa (selite katkaistaan 200 merkkiin)
            if( !tuotteet.isEmpty() )
                vienti.insert("items", tuotteet);
            ensimmainen = false;
            // Jaossa 0,00 €:n verorivi säilytetään: ilman sitä tulo/meno-apuri
            // laskisi veron uudelleen verokannasta tositetta avattaessa
            saldo += vienti.debetEuro() - vienti.kreditEuro();
            tulos.append(vienti);
        }
        }   // osat
    }

    // Vastakirjaus ostovelkaan. Ehdotettu vastatili kelpaa vain, jos sillä on
    // tase-erittely: muuten ostovelan erä ei täsmäydy ja tallennus pysähtyisi
    // varoitukseen.
    TositeVienti vasta;
    vasta.setPvm(pvm);
    vasta.setTyyppi(TositeVienti::OSTO + TositeVienti::VASTAKIRJAUS);
    vasta.setEra(-1);
    if( saldo > Euro::Zero)
        vasta.setKredit(saldo);
    else
        vasta.setDebet(Euro::Zero - saldo);
    vasta.setTili(kp()->asetukset()->luku("Ostovelkatili", 2960));
    const int vastatili = ehdotus.value("vastatili").toInt();
    const Tili ehdotettu = kp()->tilit()->tiliNumerolla(vastatili);
    // Tausta ehdottaa ei kirjausta -tiliksi 9999; käytetään tilikartan omaa
    // Muualla kirjattu -tiliä (DX), ei ostovelkaa 2960 (palkoissa jo kirjattu velka)
    const int eiKirjaustaTili = kp()->tilit()->eiKirjaustaTili();
    if( eiKirjaustaTili && ( vastatili == 9999 ||
            ( ehdotettu.onkoValidi() && ehdotettu.tyyppiKoodi() == QLatin1String("DX")))) {
        vasta.setTili(eiKirjaustaTili);
        vasta.setEra(0);
    } else if( vastatili && ehdotettu.onkoValidi() && ehdotettu.eritellaankoTase())
        vasta.setTili(vastatili);
    else if( vastatili && ehdotettu.onkoValidi() && ehdotus.value("lahde").toString() == QLatin1String("fixed")) {
        // Kirjanpidon omista asetuksista (ennakkovero: VeroOmaverotili 2920):
        // käytetään sellaisenaan, vaikka tiliä ei eritellä (ei erää)
        vasta.setTili(vastatili);
        vasta.setEra(0);
    }

    // Myyjä on vähentänyt laskulta aiemman suorituksen (lasku.aiemminSuoritettu):
    // ostovelka kahdelle riville, jotta pankkimaksu täsmää maksettavaan osaan ja
    // aiemmin maksettu osa täsmätään aiempaan ylisuoritukseen (omistaja 2026-12-23).
    // Vain kun summat täsmäävät kirjattavaan velkaan täsmälleen (ei pyöristysvaraa);
    // muuten yksi rivi kuten ennenkin. Kulu- ja alv-rivit eivät muutu.
    auto sentit = [](const QVariant& arvo, bool* ok) -> qlonglong {
        static const QRegularExpression re(QStringLiteral("^\\s*(\\d{1,12})(?:[.,](\\d{1,2}))?\\s*$"));
        const QRegularExpressionMatch m = re.match(arvo.toString());
        *ok = m.hasMatch();
        return *ok ? m.captured(1).toLongLong() * 100 + m.captured(2).leftJustified(2, QLatin1Char('0')).toLongLong() : 0;
    };
    bool okM = false, okA = false;
    const qlonglong maksettava = sentit(lasku.value("maksettava"), &okM);
    const qlonglong aiemmin = sentit(lasku.value("aiemminSuoritettu"), &okA);
    const bool jaetaan = okM && okA && aiemmin > 0 && saldo > Euro::Zero && vasta.era().value("id").toInt() != 0
            && maksettava + aiemmin == saldo.cents();      // täsmälleen, sama sääntö kuin kiertosivulla
    if( jaetaan ) {
        TositeVienti aiempi = vasta;        // sama tili ja kumppani, oma uusi erä
        aiempi.setEra(-1);
        aiempi.setKredit(Euro::fromCents(aiemmin));
        aiempi.setSelite(vasta.selite().isEmpty() ? tr("Aiemmin maksettu")
                                                  : tr("Aiemmin maksettu") + QStringLiteral(": ") + vasta.selite());
        aiempi.insert("abkPriorPaid", true);
        tulos.prepend(aiempi);
        if( maksettava > 0 ) {
            vasta.setKredit(Euro::fromCents(maksettava));
            tulos.prepend(vasta);
        }
    } else {
        tulos.prepend(vasta);
    }
    return tulos;
}

QString FinvoiceHaku::laskunTiedosto(const QString &loppu) const
{
    // Saapuneen laskun tiedostot englanniksi laskun numerolla: invoice_123.pdf
    const QString numero = nykyTosite_->lasku().numero();
    return FinvoiceToimittaja::verkkolaskuNimi( (numero.isEmpty() ? QString("invoice") : "invoice_" + numero) + loppu );
}

void FinvoiceHaku::kuvaSaapuu(QVariant *data)
{
    nykyTosite_->liitteet()->lisaa(data->toByteArray(), laskunTiedosto(".pdf"));
    haeKaannos();
}

void FinvoiceHaku::haeKaannos()
{
    // Konekäännös käyttöliittymän kielellä alkuperäisen rinnalle. Ei koskaan
    // estä tositteen muodostamista: sama kieli, virhe tai aikakatkaisu
    // -> jatketaan ilman käännöstä.
    const QString kieli = Kielet::instanssi()->uiKieli();
    const int kierros = ++ehdotusKierros_;
    auto jatka = [this, kierros] (const QByteArray& pdf, const QString& kieli, bool epaonnistui = false) {
        if( kierros != ehdotusKierros_ )
            return;
        ++ehdotusKierros_;
        if( pdf.startsWith("%PDF") )
            nykyTosite_->liitteet()->lisaa(pdf, laskunTiedosto(QString("_%1.pdf").arg(kieli)));
        else if( epaonnistui ) {
            // 503 invoice_translation_failed: käännös epäonnistui (ennen 404 = ei käännöstä)
            const QString vanha = nykyTosite_->kommentti();
            const QString lisa = tr("Laskun käännöstä ei saatu tällä kertaa – alkuperäinen lasku on liitteenä.");
            nykyTosite_->asetaKommentti( vanha.isEmpty() ? lisa : vanha + QStringLiteral("\n") + lisa );
        }
        haeLiitteet();
    };
    PilviKysely *haku = new PilviKysely( kp()->pilvi(), PilviKysely::GET, laskuOsoite());
    haku->lisaaAttribuutti("format", "TRANSLATED_IMAGE");
    haku->lisaaAttribuutti("lang", kieli);
    haku->naytaPalvelinvirheet(false);
    connect( haku, &KpKysely::vastaus, this, [jatka, kieli] (QVariant* data) {
        jatka( data ? data->toByteArray() : QByteArray(), kieli);
    });
    connect( haku, &KpKysely::virhe, this, [jatka, kieli] (int koodi) { jatka(QByteArray(), kieli, koodi == 503); });
    // Ensimmäinen käännös voi kestää 1–2 min (palvelin tallentaa sen välimuistiin)
    QTimer::singleShot(150000, this, [jatka, kieli] { jatka(QByteArray(), kieli); });
    haku->kysy();
}

void FinvoiceHaku::haeLiitteet()
{
    // Lähettäjän omat liitteet
    PilviKysely *haku = new PilviKysely( kp()->pilvi(), PilviKysely::GET, laskuOsoite() + "/attachments");
    connect( haku, &KpKysely::vastaus, this, &FinvoiceHaku::liitelistaSaapuu);
    connect( haku, &KpKysely::virhe, this, [this] (int koodi, const QString& selitys, QVariant vastaus) {
        if( vastaus.toMap().value("httpStatus", koodi).toInt() == 404) {
            // Palvelin ilman liitetukea (vanhempi versio)
            liitteet_.clear();
            haeXml();
        } else {
            qWarning() << "FinvoiceHaku: liitelistan haku epäonnistui" << koodi << selitys;
            ohita(QString("liitelista: %1 %2").arg(koodi).arg(selitys));
        }
    });
    haku->kysy();
}

void FinvoiceHaku::liitelistaSaapuu(QVariant *data)
{
    liitteet_ = data ? data->toMap().value("attachments").toList() : QVariantList();
    haeSeuraavaLiite();
}

void FinvoiceHaku::haeSeuraavaLiite()
{
    if( liitteet_.isEmpty()) {
        haeXml();
        return;
    }
    const QVariantMap liite = liitteet_.takeFirst().toMap();
    const QString nimi = liite.value("filename").toString().isEmpty()
            ? QString("liite_%1").arg(liite.value("id").toString()) : liite.value("filename").toString();
    PilviKysely *haku = new PilviKysely( kp()->pilvi(), PilviKysely::GET,
                                         kp()->pilvi()->finvoiceOsoite() + "/attachment/" + liite.value("id").toString());
    connect( haku, &KpKysely::vastaus, this, [this, nimi] (QVariant* data) {
        nykyTosite_->liitteet()->lisaa(data->toByteArray(), nimi);
        haeSeuraavaLiite();
    });
    connect( haku, &KpKysely::virhe, this, virheessa(QStringLiteral("liite")));
    haku->kysy();
}

void FinvoiceHaku::haeXml()
{
    PilviKysely *haku = new PilviKysely( kp()->pilvi(), PilviKysely::GET, laskuOsoite());
    haku->lisaaAttribuutti("format","XML");
    connect( haku, &KpKysely::vastaus, this, &FinvoiceHaku::xmlSaapuu);
    connect( haku, &KpKysely::virhe, this, virheessa(QStringLiteral("XML")));
    haku->kysy();
}

void FinvoiceHaku::xmlSaapuu(QVariant *data)
{
    if( ytunnus_ != kp()->asetukset()->ytunnus() ) {
        keskeyta();
        return;
    }
    connect( nykyTosite_, &Tosite::talletettu, this, [this] (int id) { tallennettu(id); });
    connect( nykyTosite_, &Tosite::tallennusvirhe, this, [this](int koodi) {
        ohita(QString("tallennus: %1").arg(koodi));
    });

    nykyTosite_->liitteet()->lisaa(data->toByteArray(), laskunTiedosto(".xml"));
    // Ei kirjattava lasku jää näkyviin Saapuneisiin hylättynä (ei avoimena työnä)
    nykyTosite_->tallenna(eiKirjata_ ? Tosite::HYLATTY : Tosite::SAAPUNUT);
}

void FinvoiceHaku::tallennettu(int tositeId)
{
    debugTrace(QString("FinvoiceHaku tallennettu %1").arg(tositeId));
    if( varattu_)
        vahvista( laskuOsoite() + "/claim/confirm", tositeId, 1);

    haettuLkm_++;
    QDateTime aikaleima = nykyinen_.value("received_at").toDateTime();
    if( aikaleima_.isNull() || aikaleima > aikaleima_)
        aikaleima_ = aikaleima.addSecs(1);

    jatka();
}

void FinvoiceHaku::jatka()
{
    varattu_ = false;
    if( !hakulista_.isEmpty()) {
        haeSeuraava();
        return;
    }
    hakuPaalla_ = false;
    if( haettuLkm_ > 0)
        emit kp()->onni(tr("%1 verkkolaskua haettu").arg(haettuLkm_));

    // Ilmoitetaan, että haettu on. Jos jokin lasku ohitettiin virheen takia,
    // aikaleimaa ei siirretä: muuten myöhempi onnistunut lasku hyppäisi
    // ohitetun yli ja se jäisi kokonaan noutamatta.
    if( aikaleima_.isValid() && !ohitettuja_ ) {
        QString osoite = kp()->pilvi()->finvoiceOsoite() + "/invoices/" + ytunnus_;
        PilviKysely *haku = new PilviKysely( kp()->pilvi(), PilviKysely::PUT, osoite);
        haku->lisaaAttribuutti("lasttime",aikaleima_.toString(Qt::ISODate));
        haku->kysy();
    }
}

void FinvoiceHaku::statusListaSaapuu(QVariant *data)
{
    statusLista_ = data->toList();
    if(statusLista_.count())
        seuraavaStatus();
}

void FinvoiceHaku::seuraavaStatus()
{
    if( statusLista_.count()) {
        QVariant kasiteltava = statusLista_.takeLast();
        QVariantMap map = kasiteltava.toMap();

        int tositeId = map.value("docid").toInt();
        int status = map.value("status").toInt();

        // Ilman tositetta (docid puuttuu) tai tuntemattomalla tilalla ei ole
        // mitään päivitettävää: aiemmin tästä lähti PATCH /tositteet/0
        if( tositeId <= 0 || (status != SEND_OK && status != SEND_FAILED)) {
            seuraavaStatus();
            return;
        }

        KpKysely *kysely = kpk(QString("/tositteet/%1").arg(tositeId), KpKysely::PATCH);
        if(kysely) {
            QVariantMap data;
            if(status == SEND_OK) {
                data.insert("tila", Tosite::TOIMITETTULASKU);
            } else if( status == SEND_FAILED ) {
                data.insert("tila", Tosite::LAHETYSVIRHE);
            }
            connect(kysely, &KpKysely::vastaus, this, &FinvoiceHaku::seuraavaStatus);
            // Without this, a failed patch here silently stalls the whole
            // status queue: seuraavaStatus() never runs again for the
            // remaining items.
            connect(kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
                qWarning() << "FinvoiceHaku: tositteen tilan päivitys epäonnistui" << koodi << selitys;
                seuraavaStatus();
            });
            kysely->kysy(data);
        }
    }
}

FinvoiceHaku *FinvoiceHaku::instanssi()
{
   return instanssi__;
}

FinvoiceHaku* FinvoiceHaku::instanssi__ = nullptr;

// ---------------------------------------------------------------------------
// Esimerkkilaskujen testaus (palvelimen fixturet). Ajetaan ympäristömuuttujalla
// AUTOBOOK_FINVOICE_TESTI=<kansio>: haku ei tällöin nouda laskuja, vaan vertaa
// esimerkkien muunnosta odotettuun ja kirjoittaa raportin. Mitään ei tallenneta.

namespace {

QString euroTeksti(const Euro& e) { return e.display(true); }

}

QString FinvoiceHaku::testaaEsimerkit(const QString &kansio)
{
    QStringList raportti;
    int ok = 0, virheita = 0;
    raportti << "# Verkkolaskujen vastaanoton testi" << QString()
             << QString("Ajettu %1, kirjanpito: %2").arg(QDateTime::currentDateTime().toString("dd.MM.yyyy hh:mm"),
                                                         kp()->asetukset()->asetus(AsetusModel::OrganisaatioNimi))
             << QString();

    QDir dir(kansio);
    for( const QString& tiedosto : dir.entryList({"part*.json"}, QDir::Files, QDir::Name)) {
        QFile f(dir.filePath(tiedosto));
        if( !f.open(QIODevice::ReadOnly))
            continue;
        const QVariantList skenaariot = QJsonDocument::fromJson(f.readAll()).toVariant().toList();
        for( const QVariant& s : skenaariot ) {
            const QVariantMap sk = s.toMap();
            const QVariantMap json = sk.value("json").toMap();
            const QVariantMap lasku = json.value("lasku").toMap();
            const QVariantMap toimittaja = json.value("toimittaja").toMap();
            const QVariantList rivit = json.value("rivit").toList();

            Tosite tosite;
            tosite.asetaTyyppi(TositeTyyppi::SAAPUNUTVERKKOLASKU);
            tosite.asetaKumppani(toimittaja);
            asetaOtsaketiedot(&tosite, json);
            const QList<TositeVienti> viennit = muodostaViennit(json, json.value("_tiliehdotus").toMap(), 4000,
                                                                 sk.value("maksuperusteinen").toBool());

            raportti << QString("## %1").arg(sk.value("scenario").toString()) << QString()
                     << "| Kenttä | Odotettu | Saatu | |" << "|---|---|---|---|";
            auto kentta = [&](const QString& nimi, const QString& odotettu, const QString& saatu, bool sisaltaa = false) {
                const bool osuma = sisaltaa ? saatu.contains(odotettu) : saatu == odotettu;
                osuma ? ok++ : virheita++;
                raportti << QString("| %1 | %2 | %3 | %4 |").arg(nimi, odotettu, saatu, osuma ? "✅" : "❌");
            };
            const Lasku& l = tosite.constLasku();
            kentta("Laskun numero", lasku.value("numero").toString(), tosite.laskuNumero());
            kentta("Otsikko (1. rivi)", rivit.value(0).toMap().value("nimi").toString(), tosite.otsikko(), true);
            kentta("Otsikko (numero)", lasku.value("numero").toString(), tosite.otsikko(), true);
            kentta("Toimittaja", toimittaja.value("nimi").toString(), tosite.kumppaninimi());
            kentta("Laskun pvm", lasku.value("pvm").toString(), tosite.laskupvm().toString(Qt::ISODate));
            kentta("Tositteen pvm", lasku.value("pvm").toString(), tosite.pvm().toString(Qt::ISODate));
            kentta("Eräpäivä", lasku.value("erapvm").toString(), tosite.erapvm().toString(Qt::ISODate));
            kentta("Viite", lasku.value("viite").toString(), tosite.viite());
            kentta("Toimituspvm", lasku.value("toimituspvm").toString(), l.toimituspvm().toString(Qt::ISODate));
            kentta("Tilausnumero", lasku.value("tilausnumero").toString(), l.tilausNumero());
            kentta("Ostajan viite", lasku.value("ostajanviite").toString(), l.asiakasViite());
            kentta("Lisätiedot", lasku.value("lisatiedot").toString(), l.lisatiedot(), true);
            kentta("Maksuehto", lasku.value("maksuehto").toString(), l.lisatiedot(), true);
            kentta("Viivästyskorko", lasku.value("viivastyskorko").toString().replace(',', '.'),
                   QString::number(l.viivastyskorko()));
            QStringList selitteet;
            for( const TositeVienti& v : viennit) selitteet << v.selite();
            for( const QVariant& r : rivit ) {
                const QString lisa = r.toMap().value("selite").toString();
                if( !lisa.isEmpty())
                    kentta("Rivin selite", lisa, selitteet.join(" | "), true);
            }

            // Viennit: jokaiselle odotetulle sama tili, puoli, summa ja alv-koodi
            raportti << QString() << "| Odotettu vienti | Saatu | |" << "|---|---|---|";
            QList<TositeVienti> jaljella = viennit;
            for( const QVariant& o : sk.value("expected_voucher").toList()) {
                const QVariantMap od = o.toMap();
                const Euro debet = Euro::fromString(od.value("debet").toString());
                const Euro kredit = Euro::fromString(od.value("kredit").toString());
                const QString kuvaus = QString("%1 %2 %3 koodi %4 %5 %").arg(od.value("tili").toString(),
                        debet ? "D" : "K", euroTeksti(debet ? debet : kredit), od.value("alvkoodi").toString(),
                        od.value("alvprosentti").toString());
                int osuma = -1;
                for( int i = 0; i < jaljella.count(); i++) {
                    const TositeVienti& v = jaljella.at(i);
                    if( v.tili() == od.value("tili").toInt() && v.debetEuro() == debet && v.kreditEuro() == kredit &&
                        v.alvKoodi() == od.value("alvkoodi").toInt()) { osuma = i; break; }
                }
                if( osuma >= 0) {
                    ok++;
                    raportti << QString("| %1 | sama | ✅ |").arg(kuvaus);
                    jaljella.removeAt(osuma);
                } else {
                    virheita++;
                    raportti << QString("| %1 | puuttuu | ❌ |").arg(kuvaus);
                }
            }
            for( const TositeVienti& v : jaljella) {
                virheita++;
                raportti << QString("| (ei odotettu) | %1 %2 %3 koodi %4 %5 % | ❌ |").arg(QString::number(v.tili()),
                        v.debetEuro() ? "D" : "K", euroTeksti(v.debetEuro() ? v.debetEuro() : v.kreditEuro()),
                        QString::number(v.alvKoodi()), QString::number(v.alvProsentti()));
            }
            raportti << QString();
        }
    }
    raportti.insert(4, QString("**Yhteensä: %1 kunnossa, %2 virhettä**").arg(ok).arg(virheita));
    raportti.insert(5, QString());

    const QString polku = dir.filePath("raportti.md");
    QFile ulos(polku);
    if( ulos.open(QIODevice::WriteOnly | QIODevice::Truncate))
        ulos.write( raportti.join("\n").toUtf8() );
    return polku;
}
