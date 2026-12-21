#include "alvkaudet.h"
#include <QVariantMap>
#include <QMessageBox>
#include <QApplication>

#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"
#include "alvkausimuutos.h"
#include "db/yhteysmodel.h"
#include <utility>
#include <algorithm>


AlvKaudet::AlvKaudet(QObject *parent)
    : QObject{parent}
{

}

void AlvKaudet::haeKaudet()
{
    kaudet_.clear();
    errorCode_.clear();
    varmenneTila = EIKAYTOSSA;
    // Jos haku käynnistyy uudelleen ennen kuin edellinen on valmis,
    // edellisen haun vastaukset eivät saa tulla listaan toiseen kertaan
    const int era = ++hakuEra_;
    haussa_ = 0;

    haeViitteet();

    const QList<int> vuodet = haettavatVuodet( kp()->tilitpaatetty(),
                                               kp()->asetukset()->pvm(AsetusModel::AlvAlkaa),
                                               kp()->paivamaara() );
    for( int vuosi : vuodet ) {
        haussa_++;
        QString url = QString("%1/info/periods/%2")
                .arg( kp()->pilvi()->service("vero"),
                      QString::number(vuosi) );
        KpKysely* kysymys = kpk(url);
        if( !kysymys ) {
            // Kirjanpito suljettiin (esim. uloskirjautuminen) kesken haun
            haussa_ = 0;
            return;
        }
        connect( kysymys, &KpKysely::vastaus, this, [this, era](QVariant* data) {
            if( era == hakuEra_ )
                saapuu(data);
        });
        // Without this, a failed query never decrements haussa_, so this
        // would stay stuck waiting forever for a completion that will
        // never arrive.
        virheJalkeenHaku(kysymys);
        kysymys->kysy();
    }
}

QList<int> AlvKaudet::haettavatVuodet(const QDate &tilitPaatetty, const QDate &alvAlkaa, const QDate &tanaan)
{
    // Kirjanpitoa vaihdettaessa tiedot eivät välttämättä ole vielä
    // latautuneet: virheellisen QDaten vuosi on 0 ja addYears() pitää sen
    // virheellisenä, joten vanha silmukka jäi ikuisesti lähettämään kyselyitä.
    if( !tanaan.isValid())
        return {};
    int alku = tanaan.year();
    if( tilitPaatetty.isValid())
        alku = tilitPaatetty.year();
    else if( alvAlkaa.isValid())
        alku = alvAlkaa.year();
    // Varmistus: korkeintaan kymmenen vuotta taaksepäin
    alku = qBound(tanaan.year() - 10, alku, tanaan.year());

    QList<int> vuodet;
    for( int vuosi = alku; vuosi <= tanaan.year(); vuosi++)
        vuodet.append(vuosi);
    // Marras-joulukuussa myös seuraavan vuoden kaudet (tulevat kaudet näkyviin
    // ajoissa; palvelin johtaa ne kauden pituudesta)
    if( tanaan.month() >= 11 )
        vuodet.append(tanaan.year() + 1);
    return vuodet;
}

void AlvKaudet::virheJalkeenHaku(KpKysely *kysymys)
{
    const int era = hakuEra_;
    connect( kysymys, &KpKysely::virhe, this, [this, era](int koodi, const QString& selitys, QVariant) {
        qWarning() << "AlvKaudet: kausien haku epäonnistui" << koodi << selitys;
        if( era != hakuEra_ )
            return;
        haussa_--;
        if( haussa_ < 1 && !kaudet_.isEmpty()) {
            std::sort(kaudet_.begin(), kaudet_.end(), AlvKaudet::descSort);
            varmenneTila = OK;
            synkronoiAsetus();
            emit haettu();
        }
    });
}

void AlvKaudet::tyhjenna()
{
    kaudet_.clear();
    emit haettu();
}

void AlvKaudet::haeViitteet()
{
    // Verohallinnon viitenumerot (172 = oma-aloitteiset verot: alv ja
    // työnantajasuoritukset, 173 = tulovero). Verohallinnon tieto korvaa
    // käsin syötetyn arvon, jos ne eroavat. Ennen viitteet haettiin vain
    // uutta kirjanpitoa luotaessa, joten palvelimella luodulta kirjanpidolta
    // ne puuttuivat (alv-laskelman maksutiedoissa "Ei asetettu").
    if( !kp() || !kp()->pilvi() || !kp()->asetukset() )
        return;
    const QString url = QString("%1/info/refs").arg(kp()->pilvi()->service("vero"));
    KpKysely* kysymys = kp()->pilvi()->kysely(url);
    connect( kysymys, &KpKysely::vastaus, this, [](QVariant* data) {
        if( !data || !kp() || !kp()->asetukset() || !kp()->yhteysModel()
            || !kp()->yhteysModel()->onkoOikeutta(YhteysModel::ASETUKSET) )
            return;
        const QVariantMap viitteet = data->toMap();
        QVariantMap muutokset;
        auto paivita = [&](const QString& koodi, const QString& asetus) {
            const QString uusi = viitteet.value(koodi).toString().trimmed();
            if( uusi.isEmpty() )
                return;
            auto pelkat = [](QString s) { return s.remove(QChar(' ')); };
            if( pelkat(kp()->asetukset()->asetus(asetus)) != pelkat(uusi) )
                muutokset.insert(asetus, uusi);
        };
        paivita(QStringLiteral("172"), QStringLiteral("VeroOmaViite"));
        paivita(QStringLiteral("173"), QStringLiteral("VeroTuloViite"));
        if( !muutokset.isEmpty() )
            kp()->asetukset()->aseta(muutokset);
    });
    connect( kysymys, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
        qWarning() << "AlvKaudet: veroviitteiden haku epäonnistui" << koodi << selitys;
    });
    kysymys->kysy();
}

AlvKausi AlvKaudet::kausi(const QDate &date) const
{
    for( const auto& kausi : std::as_const(kaudet_)) {
        if( kausi.alkupvm() <= date &&  kausi.loppupvm() >= date) return kausi;
    }
    return AlvKausi();
}

QList<AlvKausi> AlvKaudet::kaudet() const
{
    return kaudet_;
}

bool AlvKaudet::onko()
{
    return !kaudet_.isEmpty();
}

QString AlvKaudet::virhe() const
{
    if( kaudet_.isEmpty())
        return errorCode_;
    else
        return QString();
}

void AlvKaudet::saapuu(QVariant *data)
{
    QVariantList list = data->toList();

    if(list.isEmpty()) {
        QVariantMap map = data->toMap();
        if(map.contains("ErrorCode")) {
            errorCode_ = map.value("ErrorCode").toString();
        }
    } else {
        for(const auto& item : std::as_const(list)) {
            const AlvKausi uusi(item.toMap());
            // Varmistus: sama kausi (alku + loppu) vain kerran
            const bool joListalla = std::any_of(kaudet_.cbegin(), kaudet_.cend(), [&uusi](const AlvKausi& k) {
                return k.alkupvm() == uusi.alkupvm() && k.loppupvm() == uusi.loppupvm();
            });
            if( !joListalla )
                kaudet_.append(uusi);
        }
    }
    haussa_--;
    if( haussa_ < 1 && !kaudet_.isEmpty()) {
        std::sort(kaudet_.begin(), kaudet_.end(), AlvKaudet::descSort);
        varmenneTila = OK;
        synkronoiAsetus();
        emit haettu();
    }
}

bool AlvKaudet::descSort(const AlvKausi &a, const AlvKausi &b)
{
    return b.loppupvm() < a.loppupvm();
}

AlvKausi::AlvKausi() :
    tila_{EIKAUTTA}
{
}

AlvKausi::AlvKausi(const QVariantMap &map)
{
    alkupvm_ = map.value("StartDate").toDate();
    loppupvm_ = map.value("EndDate").toDate();
    erapvm_ = map.value("DueDate").toDate();

    QString status = map.value("Status").toString();
    if( status == "Processed") tila_ = KASITELTY;
    else if(status == "Being Processed") tila_ = KASITTELYSSA;
    else if(status == "Missing") tila_ = PUUTTUVA;
    else if(status == "Estimated") tila_ = ARVIOITU;
    else if(status == "Expired") tila_ = ERAANTYNYT;
    else tila_ = EIKAUTTA;

    QString frequence = map.value("Frequency").toString();
    if( frequence == "VATANN") pituus_ = VUOSI;
    else if( frequence == "VATQTR") pituus_ = NELJANNES;
    else if( frequence == "VATMON") pituus_ = KUUKAUSI;
    else pituus_ = EITIEDOSSA;

    const QString vaihe = map.value("Phase").toString();
    if( vaihe == "filed") vaihe_ = ILMOITETTU;
    else if( vaihe == "due") vaihe_ = ILMOITETTAVA;
    else if( vaihe == "upcoming") vaihe_ = TULEVA;
    else vaihe_ = VAIHETUNTEMATON;

    // Vanha palvelin ei lähetä Sourcea: tulkitaan Verohallinnon tiedoksi
    // kuten ennenkin
    const QString lahde = map.value("Source").toString();
    const QString syy = map.value("SourceReason").toString();
    verottajalta_ = lahde.isEmpty() || lahde == QLatin1String("vero")
                    || ( lahde == QLatin1String("derived") && syy.isEmpty());
}

QString AlvKausi::tilaInfo() const
{
    switch(tila()) {
        case KASITELTY: return AlvKaudet::tr("Käsitelty");
        case KASITTELYSSA: return AlvKaudet::tr("Käsittelyssä");
        case PUUTTUVA: return AlvKaudet::tr("Ilmoitus puuttuu");
        case ARVIOITU: return AlvKaudet::tr("Arvioitu");
        case ERAANTYNYT: return AlvKaudet::tr("Erääntynyt");
        default: return QString();
    }
}

void AlvKaudet::synkronoiAsetus()
{
    // Valtuutetulla asiakkaalla kauden pituus tulee Verohallinnolta: palvelin
    // hylkää asetuksesta poikkeavan ilmoituksen (VAT_PERIOD_SETTINGS_MISMATCH).
    // Asetus korjataan heti haun jälkeen, ja käyttäjälle kerrotaan muutoksesta.
    if( !kp() || !kp()->asetukset() )
        return;
    // Asetuksista johdetut kaudet eivät saa korjata asetusta (kehä:
    // asetus -> palvelimen varakaudet -> "Verohallinnon" pituus -> asetus)
    // Ratkaisee tämän päivän kausi: sen on oltava Verohallinnon vahvistama
    // (historiallinen vahvistettu kausi ei tee nykyisestä varakaudesta varmaa)
    const AlvKausi nyt = kausi(kp()->paivamaara());
    if( !nyt.alkupvm().isValid() || !nyt.verottajalta() )
        return;
    const int verottajalta = AlvKausiMuutos::kuukausina(nyt.pituus());
    const int aiempi = AlvKausiMuutos::synkronoi(kp()->asetukset(), verottajalta);
    if( !aiempi )
        return;
    // Ei-modaalinen ikkuna: ei pysäytä hakua kutsuvaa koodia eikä testejä,
    // mutta pysyy näkyvissä, kunnes käyttäjä kuittaa sen.
    QMessageBox* viesti = new QMessageBox(QMessageBox::Information,
        tr("Alv-kausi muuttui"),
        tr("Verohallinnon tietojen mukaan alv-kautesi on <b>%1</b>, mutta asetuksissa oli <b>%2</b>.<br><br>"
           "Asetus on päivitetty Verohallinnon mukaiseksi, koska ilmoitus hylätään, jos kausi poikkeaa Verohallinnon tiedosta. "
           "Jos kausi on mielestäsi väärä, tarkista ja hae muutosta OmaVerossa.")
            .arg(AlvKausiMuutos::nimi(verottajalta), AlvKausiMuutos::nimi(aiempi)),
        QMessageBox::Ok, qApp ? QApplication::activeWindow() : nullptr);
    viesti->setAttribute(Qt::WA_DeleteOnClose);
    viesti->setWindowModality(Qt::NonModal);
    viesti->show();
}
