#include "laatijanraportti.h"
#include "../raportinlaatija.h"

#include "kieli/kielet.h"
#include "db/kirjanpito.h"
#include "db/kpkysely.h"

LaatijanRaportti::LaatijanRaportti(RaportinLaatija *laatija, const RaporttiValinnat &valinnat) :
    QObject(laatija), valinnat_(valinnat)
{
    kielikoodi_ = Kielet::normalizeLang2(valinnat.arvo(RaporttiValinnat::Kieli).toString());
    if( kielikoodi_.isEmpty() && Kielet::instanssi() ) {
        kielikoodi_ = Kielet::normalizeLang2(Kielet::instanssi()->nykyinen());
    }
    rk.asetaKieli(kielikoodi_);
}

QString LaatijanRaportti::nimi() const
{
    return tulkkaa( valinnat().arvo(RaporttiValinnat::Tyyppi).toString(), kielikoodi() );
}

void LaatijanRaportti::valmis()
{
    if( valmistunut_ )
        return;
    valmistunut_ = true;
    RaportinLaatija* laatija = qobject_cast<RaportinLaatija*>(parent());
    laatija->valmis(this);
}

void LaatijanRaportti::tyhja()
{
    if( valmistunut_ )
        return;
    valmistunut_ = true;
    RaportinLaatija* laatija = qobject_cast<RaportinLaatija*>(parent());
    laatija->tyhja(this);
}

void LaatijanRaportti::virheJalkeenTyhja(KpKysely *kysely)
{
    // A query that already has some data queued up (e.g. a second parallel
    // KpKysely for the same report) may still arrive after this and call
    // valmis(); the valmistunut_ guard in valmis()/tyhja() makes sure only
    // the first of the two wins instead of double-emitting/double-deleting.
    connect(kysely, &KpKysely::virhe, this, [this](int, const QString&, QVariant) {
        tyhja();
    });
}

QString LaatijanRaportti::kaanna(const QString &teksti) const
{
    return tulkkaa(teksti, kielikoodi_);
}

QString LaatijanRaportti::alvTeksti(const QVariantMap &data)
{
    const int alvKoodi = data.value("alvkoodi").toInt() % 100;
    const double alvProsentti = data.value("alvprosentti").toDouble();

    switch(alvKoodi) {
    case AlvKoodi::EIALV: return QString();
    case AlvKoodi::ALV0: return "0%";
    case AlvKoodi::MYYNNIT_NETTO: case AlvKoodi::OSTOT_NETTO: return QString("%L1").arg(alvProsentti,0,'f',2);
    case AlvKoodi::MYYNNIT_BRUTTO: case AlvKoodi::OSTOT_BRUTTO: return QString("B%L1").arg(alvProsentti,0,'f',2);
    case AlvKoodi::MYYNNIT_MARGINAALI: case AlvKoodi::OSTOT_MARGINAALI: return QString("M%L1").arg(alvProsentti,0,'f',2);
    case AlvKoodi::YHTEISOHANKINNAT_PALVELUT: case AlvKoodi::YHTEISOHANKINNAT_TAVARAT: return QString("EU%L1").arg(alvProsentti,0,'f',2);
    case AlvKoodi::YHTEISOMYYNTI_PALVELUT: case AlvKoodi::YHTEISOMYYNTI_TAVARAT: return "EU";
    case AlvKoodi::RAKENNUSPALVELU_OSTO: return QString("R%L1").arg(alvProsentti,0,'f',2);
    case AlvKoodi::RAKENNUSPALVELU_MYYNTI: return "R";
    case AlvKoodi::MAAHANTUONTI: case AlvKoodi::MAAHANTUONTI_PALVELUT: return QString("MT%L1").arg(alvProsentti,0,'f',2);
    case AlvKoodi::MAKSUPERUSTEINEN_MYYNTI: case AlvKoodi::MAKSUPERUSTEINEN_OSTO: return QString("MP%L1").arg(alvProsentti,0,'f',2);
    case AlvKoodi::ENNAKKOLASKU_MYYNTI: return QString("E%L1").arg(alvProsentti,0,'f',2);
    }
    return "";
}

