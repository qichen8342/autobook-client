#include "tuotekaannokset.h"

#include "db/kirjanpito.h"
#include "db/kpkysely.h"
#include "kieli/kielet.h"
#include "laskutus/tuote.h"
#include "laskutus/tuotemodel.h"
#include <QApplication>

TuoteKaannokset *TuoteKaannokset::instanssi()
{
    static TuoteKaannokset* olio = new TuoteKaannokset(qApp);
    return olio;
}

TuoteKaannokset::TuoteKaannokset(QObject *parent) : QObject(parent)
{
    // Kirjanpidon vaihtuessa raporttikieli voi vaihtua
    connect(kp(), &Kirjanpito::tietokantaVaihtui, this, [this] {
        kieli_.clear();
        kaannokset_.clear();
        pyydetyt_.clear();
    });
}

void TuoteKaannokset::pyyda(const QStringList &nimet)
{
    QStringList uudet;
    for( const QString& n : nimet ) {
        const QString nimi = n.trimmed();
        if( !nimi.isEmpty() && !pyydetyt_.contains(nimi) && !uudet.contains(nimi) )
            uudet << nimi;
    }
    if( !kp()->yhteysModel() )
        return;
    // Ei käännettävää, mutta raporttikieli vielä tuntematon: kysytään se
    // tyhjällä pyynnöllä (ei maksa mitään)
    if( uudet.isEmpty() ) {
        if( !kieli_.isEmpty() || kieliPyydetty_ )
            return;
        kieliPyydetty_ = true;
    }
    for( const QString& nimi : uudet )
        pyydetyt_.insert(nimi, true);

    KpKysely* kysely = kpk(QStringLiteral("/tositteet/items/translate"), KpKysely::POST);
    if( !kysely )
        return;
    connect(kysely, &KpKysely::vastaus, this, [this, uudet](QVariant* data) {
        kasitteleVastaus(uudet, data ? data->toMap() : QVariantMap());
    });
    connect(kysely, &KpKysely::virhe, this, [this, uudet] {
        // Uusi yritys seuraavalla kerralla
        for( const QString& nimi : uudet )
            pyydetyt_.remove(nimi);
    });
    kysely->kysy(QVariantMap{{"names", uudet}});
}

void TuoteKaannokset::kasitteleVastaus(const QStringList &pyydetyt, const QVariantMap &vastaus)
{
    const QString kieli = vastaus.value("lang").toString().left(2).toLower();
    const QStringList kaannetyt = vastaus.value("names").toStringList();
    if( kieli.isEmpty() )
        return;
    kieli_ = kieli;
    if( kaannetyt.count() != pyydetyt.count() )
        return;
    for( int i = 0; i < pyydetyt.count(); ++i ) {
        kaannokset_.insert(pyydetyt.at(i).trimmed(), kaannetyt.at(i));
        pyydetyt_.insert(pyydetyt.at(i).trimmed(), true);
    }
}

QVariantMap TuoteKaannokset::omatNimet(const QString &nimi, const QString &kieli, int tuoteId) const
{
    if( tuoteId <= 0 || !kp()->tuotteet() )
        return QVariantMap();
    const Tuote tuote = kp()->tuotteet()->tuote(tuoteId);
    const QVariantMap nimet = tuote.kieliNimet();
    // Muokattu nimi laskulla: tuotteen nimet eivät enää kuvaa riviä
    const QString tuotteenNimi = nimet.value(kieli, tuote.nimike(kieli)).toString().trimmed();
    if( tuotteenNimi != nimi )
        return QVariantMap();
    QVariantMap tr;
    for( auto it = nimet.constBegin(); it != nimet.constEnd(); ++it ) {
        if( it.key() != kieli && it.value().toString() != nimi )
            tr.insert(it.key(), it.value());
    }
    return tr;
}

bool TuoteKaannokset::tarvitseeKaannoksen(const QString &n, const QString &k, int tuoteId) const
{
    const QString nimi = n.trimmed();
    const QString kieli = k.left(2).toLower();
    if( nimi.isEmpty() )
        return false;
    if( kieli_.isEmpty() )
        return tuoteId <= 0;        // raporttikieli selviää ensin; vapaat rivit heti
    if( kieli_ == kieli )
        return false;
    return !omatNimet(nimi, kieli, tuoteId).contains(kieli_);
}

QVariantMap TuoteKaannokset::tuote(const QString &n, const QString &k, int tuoteId) const
{
    const QString nimi = n.trimmed();
    QString kieli = k.left(2).toLower();
    if( kieli.isEmpty() && Kielet::instanssi() )
        kieli = Kielet::instanssi()->uiKieli().left(2).toLower();
    QVariantMap tuote{{"orig", nimi}};
    if( !kieli.isEmpty() )
        tuote.insert("lang", kieli);

    QVariantMap tr = omatNimet(nimi, kieli, tuoteId);
    if( !kieli_.isEmpty() && kieli_ != kieli && !tr.contains(kieli_) ) {
        const QString kaannos = kaannokset_.value(nimi);
        if( !kaannos.isEmpty() && kaannos != nimi )
            tr.insert(kieli_, kaannos);
    }
    if( !tr.isEmpty() )
        tuote.insert("tr", tr);
    return tuote;
}

void TuoteKaannokset::asetaKaannos(const QString &kieli, const QString &nimi, const QString &kaannos)
{
    kieli_ = kieli;
    kaannokset_.insert(nimi.trimmed(), kaannos);
    pyydetyt_.insert(nimi.trimmed(), true);
}
