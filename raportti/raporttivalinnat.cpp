#include "raporttivalinnat.h"
#include "kieli/monikielinen.h"
#include "db/kirjanpito.h"
#include "db/tilikausi.h"
#include "kieli/kielet.h"

#include <QJsonDocument>
#include <QSettings>

namespace {

// Raportin ja alv-raportin viimeksi käytetty ajanjakso muistetaan
// QSettings-tiedostoon (paikallinen, ei synkronoidu pilveen -- sama
// periaate kuin esim. ilmoitintuottaja.cpp:n IlmoitinHakemisto-asetuksella),
// jotta ohjelman uudelleenkäynnistys ei nollaa käyttäjän valitsemaa kautta.
// Jos muistettu kausi on liian vanha (ei enää osu nykyiseen tilikauteen),
// sitä ei käytetä -- silloin palataan nykyisen tilikauden oletukseen, ettei
// vanha jäänyt kausi näytä virheellisesti ajantasaiselta.
const char* RAPORTTI_ALKU_ASETUS = "RaporttiViimeAlkuPvm";
const char* RAPORTTI_LOPPU_ASETUS = "RaporttiViimeLoppuPvm";
const char* ALV_ALKU_ASETUS = "RaporttiViimeAlvAlkuPvm";
const char* ALV_LOPPU_ASETUS = "RaporttiViimeAlvLoppuPvm";

bool onkoAsetusAvain(RaporttiValinnat::Valinta valinta, const char** avain)
{
    switch(valinta) {
    case RaporttiValinnat::AlkuPvm: *avain = RAPORTTI_ALKU_ASETUS; return true;
    case RaporttiValinnat::LoppuPvm: *avain = RAPORTTI_LOPPU_ASETUS; return true;
    case RaporttiValinnat::AlvAlkuPvm: *avain = ALV_ALKU_ASETUS; return true;
    case RaporttiValinnat::AlvLoppuPvm: *avain = ALV_LOPPU_ASETUS; return true;
    default: return false;
    }
}

QDate lueMuistettuPvm(const char* avain)
{
    if( !kp() || !kp()->settings() )
        return QDate();
    return kp()->settings()->value(avain).toDate();
}

}

RaporttiValinnat::RaporttiValinnat()
{
    aseta(Kohdennuksella, -1);
    aseta(Kieli, Kielet::instanssi()->nykyinen());
}

RaporttiValinnat::RaporttiValinnat(const QString &tyyppi)
{
    aseta(Kohdennuksella, -1);
    aseta(Kieli, Kielet::instanssi()->nykyinen());
    if( tyyppi.contains("/")) {
        const int kautta = tyyppi.indexOf('/');
        aseta(Tyyppi, tyyppi.left(kautta));
        aseta(RaportinMuoto, tyyppi);
    } else {
        aseta(Tyyppi, tyyppi);
    }
}

void RaporttiValinnat::varmistaAlustus() const
{
    if( alustettu_ || !kp() )
        return;
    alustettu_ = true;
    const_cast<RaporttiValinnat*>(this)->nollaa();
}

RaporttiValinnat::RaporttiValinnat(const RaporttiValinnat &toinen)
{
    valinnat_ = toinen.valinnat_;
    sarakkeet_ = toinen.sarakkeet_;
    // Kopio ei saa alustaa itseään uudelleen: nollaa() korvaisi käyttäjän
    // valitseman kauden oletuskaudella, jos se ei osu nykyiseen tilikauteen
    // (esim. raportti 01.06.2025- tulostui 01.06.2026-)
    alustettu_ = toinen.alustettu_ || !toinen.valinnat_.isEmpty();
}

void RaporttiValinnat::aseta(Valinta valinta, QVariant arvo)
{
    // Oletukset ensin, jotta myöhempi laiska alustus ei korvaa tätä arvoa
    varmistaAlustus();
    valinnat_.insert(valinta, arvo);

    const char* avain = nullptr;
    if( onkoAsetusAvain(valinta, &avain) && kp() && kp()->settings() && arvo.toDate().isValid() )
        kp()->settings()->setValue(avain, arvo.toDate());
}

void RaporttiValinnat::tyhjennaSarakkeet()
{
    sarakkeet_.clear();
}

void RaporttiValinnat::lisaaSarake(const RaporttiValintaSarake &sarake)
{
    sarakkeet_.append(sarake);
}

void RaporttiValinnat::asetaSarakkeet(QList<RaporttiValintaSarake> sarakkeet)
{
    sarakkeet_ = sarakkeet;
}

void RaporttiValinnat::nollaa()
{
    Tilikausi nykykausi = kp()->tilikausiPaivalle( kp()->paivamaara() );
    if( !nykykausi.alkaa().isValid())
        nykykausi = kp()->tilikaudet()->tilikausiIndeksilla( kp()->tilikaudet()->rowCount() - 1 );

    // Oletusarvot (nykyinen tilikausi / edellinen kuukausi alv:lle) --
    // käytetään näitä, jos muistettua kautta ei ole, tai jos se on liian
    // vanha (ei enää osu nykyiseen tilikauteen).
    const QDate oletusAlku = nykykausi.alkaa();
    const QDate oletusLoppu = nykykausi.paattyy();

    const QDate muistettuAlku = lueMuistettuPvm(RAPORTTI_ALKU_ASETUS);
    const QDate muistettuLoppu = lueMuistettuPvm(RAPORTTI_LOPPU_ASETUS);
    const bool muistettuKelpaa = muistettuAlku.isValid() && muistettuLoppu.isValid() &&
            muistettuAlku >= oletusAlku && muistettuLoppu <= oletusLoppu;

    valinnat_.insert( AlkuPvm, muistettuKelpaa ? muistettuAlku : oletusAlku );
    valinnat_.insert( LoppuPvm, muistettuKelpaa ? muistettuLoppu : oletusLoppu );
    aseta( Kohdennuksella, -1);

    QDate alvPvm = kp()->paivamaara().addMonths(-1);
    QDate alvAlku(alvPvm.year(), alvPvm.month(), 1);
    const QDate oletusAlvAlku = alvAlku;
    const QDate oletusAlvLoppu = alvAlku.addMonths(1).addDays(-1);

    const QDate muistettuAlvAlku = lueMuistettuPvm(ALV_ALKU_ASETUS);
    const QDate muistettuAlvLoppu = lueMuistettuPvm(ALV_LOPPU_ASETUS);
    const bool muistettuAlvKelpaa = muistettuAlvAlku.isValid() && muistettuAlvLoppu.isValid() &&
            muistettuAlvAlku >= oletusAlku && muistettuAlvLoppu <= oletusLoppu;

    valinnat_.insert( AlvAlkuPvm, muistettuAlvKelpaa ? muistettuAlvAlku : oletusAlvAlku );
    valinnat_.insert( AlvLoppuPvm, muistettuAlvKelpaa ? muistettuAlvLoppu : oletusAlvLoppu );
}

QString RaporttiValinnat::nimi() const
{
    const QString& muoto = arvo(RaportinMuoto).toString();
    if( muoto.isEmpty()) {
        return tulkkaa( arvo(Tyyppi).toString(), arvo(Kieli).toString() );
    } else {
        QString kaava = kp()->asetukset()->asetus(muoto);
        QJsonDocument doc = QJsonDocument::fromJson( kaava.toUtf8() );
        QVariantMap kmap = doc.toVariant().toMap();
        // Puuttuva raporttikieli -> varakieli (muuten ikkunan otsikko jää tyhjäksi)
        return Monikielinen(kmap.value("nimi")).teksti( arvo(Kieli).toString() );
    }
}


RaporttiValintaSarake::RaporttiValintaSarake()
{

}

RaporttiValintaSarake::RaporttiValintaSarake(const QDate &loppuPvm) :
    loppuPvm_(loppuPvm)
{

}

RaporttiValintaSarake::RaporttiValintaSarake(const QDate &alkuPvm, const QDate &loppuPvm, SarakeTyyppi tyyppi) :
    alkuPvm_(alkuPvm), loppuPvm_(loppuPvm), tyyppi_(tyyppi)
{

}
