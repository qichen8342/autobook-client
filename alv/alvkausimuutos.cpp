#include "alvkausimuutos.h"
#include "alvkaudet.h"
#include "db/asetusmodel.h"
#include <QCoreApplication>

namespace AlvKausiMuutos {

const char* ODOTTAVA = "AlvKausiOdottava";
const char* ODOTTAVA_ALKAA = "AlvKausiOdottavaAlkaa";
const char* MUUTETTU = "AlvKausiMuutettu";

static bool kelvollinen(int kk) { return kk == 1 || kk == 3 || kk == 12; }

QDate voimaantulo(int nykyinen, int uusi, const QDate& tanaan)
{
    if( !kelvollinen(uusi) || !tanaan.isValid() || uusi == nykyinen )
        return QDate();

    // Pidempi kausi (tai nykyinen tuntematon): seuraavan vuoden alusta
    if( !kelvollinen(nykyinen) || uusi > nykyinen )
        return QDate(tanaan.year() + 1, 1, 1);

    // Lyhyempi kausi: seuraavan uuden (lyhyemmän) kauden alusta
    if( uusi == 1 )
        return QDate(tanaan.year(), tanaan.month(), 1).addMonths(1);
    // uusi == 3: seuraavan vuosineljänneksen alusta
    const int neljanneksenAlku = ((tanaan.month() - 1) / 3) * 3 + 1;
    return QDate(tanaan.year(), neljanneksenAlku, 1).addMonths(3);
}

bool alleVuosiEdellisesta(const QDate& muutettu, const QDate& tanaan)
{
    return muutettu.isValid() && tanaan.isValid() && muutettu.addMonths(12) > tanaan;
}

bool sovellaOdottava(AsetusModel* asetukset, const QDate& tanaan)
{
    if( !asetukset )
        return false;
    const int odottava = asetukset->luku(QString::fromLatin1(ODOTTAVA));
    const QDate alkaa = QDate::fromString(asetukset->asetus(QString::fromLatin1(ODOTTAVA_ALKAA)), Qt::ISODate);
    if( !kelvollinen(odottava) || !alkaa.isValid() || tanaan < alkaa )
        return false;
    asetukset->aseta(AsetusModel::AlvKausi, odottava);
    asetukset->poista(QString::fromLatin1(ODOTTAVA));
    asetukset->poista(QString::fromLatin1(ODOTTAVA_ALKAA));
    return true;
}

int kuukausina(int kaudenPituus)
{
    switch (kaudenPituus) {
    case AlvKausi::KUUKAUSI: return 1;
    case AlvKausi::NELJANNES: return 3;
    case AlvKausi::VUOSI: return 12;
    default: return 0;
    }
}

int synkronoi(AsetusModel* asetukset, int verottajaltaKk)
{
    if( !asetukset || !kelvollinen(verottajaltaKk) )
        return 0;
    const int aiempi = asetukset->luku(AsetusModel::AlvKausi);
    asetukset->poista(QString::fromLatin1(ODOTTAVA));
    asetukset->poista(QString::fromLatin1(ODOTTAVA_ALKAA));
    if( aiempi == verottajaltaKk )
        return 0;
    asetukset->aseta(AsetusModel::AlvKausi, verottajaltaKk);
    return aiempi;
}

QString nimi(int kk)
{
    switch (kk) {
    case 1: return QCoreApplication::translate("AlvKausiMuutos", "kuukausi");
    case 3: return QCoreApplication::translate("AlvKausiMuutos", "neljännesvuosi");
    case 12: return QCoreApplication::translate("AlvKausiMuutos", "vuosi");
    default: return QCoreApplication::translate("AlvKausiMuutos", "ei asetettu");
    }
}

}
