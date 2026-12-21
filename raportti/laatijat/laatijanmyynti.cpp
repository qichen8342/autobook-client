#include "laatijanmyynti.h"
#include "db/kirjanpito.h"
#include "model/euro.h"
#include "db/tositetyyppimodel.h"
#include <QMap>
#include <utility>

LaatijanMyynti::LaatijanMyynti(RaportinLaatija *laatija, const RaporttiValinnat &valinnat) :
    LaatijanRaportti(laatija, valinnat)
{

}

void LaatijanMyynti::laadi()
{
    const QDate mista = valinnat().arvo(RaporttiValinnat::AlkuPvm).toDate();
    const QDate mihin = valinnat().arvo(RaporttiValinnat::LoppuPvm).toDate();
    const bool asiakkaittain = valinnat().arvo(RaporttiValinnat::MyyntiRyhmittely).toString() == QLatin1String("asiakas");

    rk.asetaOtsikko(kaanna("MYYNTI"));
    rk.asetaKausiteksti(QString("%1 - %2")
                        .arg(mista.toString("dd.MM.yyyy"), mihin.toString("dd.MM.yyyy")));

    rk.lisaaVenyvaSarake();
    rk.lisaaEurosarake();
    rk.lisaaEurosarake();
    rk.lisaaEurosarake();

    RaporttiRivi otsikko;
    otsikko.lisaa(kaanna(asiakkaittain ? "Asiakas" : "Tili"));
    otsikko.lisaa(kaanna("netto yht"),1,true);
    otsikko.lisaa(kaanna("ALV"),1,true);
    otsikko.lisaa(kaanna("brutto yht"),1,true);
    rk.lisaaOtsake(otsikko);

    // Liikevaihtotilien viennit, joista mukaan otetaan vain laskutositteet
    // (ks. viennitSaapuu): AutoBookilla laaditut ja tuodut laskut, kukin kerran
    KpKysely *kysely = kpk("/viennit");
    kysely->lisaaAttribuutti("alkupvm", mista);
    kysely->lisaaAttribuutti("loppupvm", mihin);

    connect( kysely, &KpKysely::vastaus, this, &LaatijanMyynti::viennitSaapuu);
    virheJalkeenTyhja(kysely);
    kysely->kysy();
}

void LaatijanMyynti::viennitSaapuu(QVariant *data)
{
    const bool asiakkaittain = valinnat().arvo(RaporttiValinnat::MyyntiRyhmittely).toString() == QLatin1String("asiakas");

    struct Summa { qlonglong netto = 0; qlonglong alv = 0; };
    QMap<QString, Summa> ryhmat;      // lajitteluavain -> summat
    QMap<QString, QString> nimet;     // lajitteluavain -> näytettävä nimi
    Summa muut;                       // asiakkaattomat viennit

    const QVariantList lista = data->toList();
    for(const auto& item : lista) {
        const QVariantMap vienti = item.toMap();
        const int tilinumero = vienti.value("tili").toInt();
        const Tili& tili = kp()->tilit()->tiliNumerolla(tilinumero);
        if( !tili.onkoValidi() || !tili.onko(TiliLaji::LVTULO))
            continue;

        // Myyntitositteet: myyntilasku, hyvityslasku (vähentää), tulotosite
        // ja tuodut myyntitositteet (esim. kassajärjestelmän kuukausikooste).
        // Tiliotteelta suoraan kirjattu tulo ei ole myyntitosite, joten se
        // jätetään pois.
        const int tositetyyppi = vienti.value("tosite").toMap().value("tyyppi").toInt();
        if( tositetyyppi != TositeTyyppi::MYYNTILASKU &&
            tositetyyppi != TositeTyyppi::HYVITYSLASKU &&
            tositetyyppi != TositeTyyppi::TULO &&
            tositetyyppi != TositeTyyppi::TUONTI )
            continue;

        // Myynti kirjataan kreditiin; hyvitykset debetiin vähentävät
        qlonglong summa = Euro(vienti.value("kredit").toString()).cents()
                        - Euro(vienti.value("debet").toString()).cents();

        // Bruttokirjauksessa veron osuus on tulotilillä: erotetaan se
        const int alvkoodi = vienti.value("alvkoodi").toInt() % 100;
        const double prosentti = vienti.value("alvprosentti").toDouble();
        qlonglong netto = summa;
        qlonglong alv = 0;
        if( prosentti > 1e-5 ) {
            if( alvkoodi == 12 ) {             // MYYNNIT_BRUTTO
                netto = qRound64(summa / (1.0 + prosentti / 100.0));
                alv = summa - netto;
            } else if( alvkoodi == 11 ) {      // MYYNNIT_NETTO
                alv = qRound64(summa * prosentti / 100.0);
            }
        }

        if( asiakkaittain ) {
            const QString asiakas = vienti.value("kumppani").toMap().value("nimi").toString().trimmed();
            if( asiakas.isEmpty()) {
                muut.netto += netto; muut.alv += alv;
                continue;
            }
            const QString avain = asiakas.toLower();
            nimet.insert(avain, asiakas);
            ryhmat[avain].netto += netto;
            ryhmat[avain].alv += alv;
        } else {
            const QString avain = QString("%1").arg(tilinumero, 10, 10, QChar('0'));
            nimet.insert(avain, tili.nimiNumero(kielikoodi()));
            ryhmat[avain].netto += netto;
            ryhmat[avain].alv += alv;
        }
    }

    Summa yhteensa;
    auto lisaaRivi = [this, &yhteensa](const QString& nimi, const Summa& s) {
        RaporttiRivi rivi;
        rivi.lisaa(nimi);
        rivi.lisaa(Euro::fromCents(s.netto));
        rivi.lisaa(Euro::fromCents(s.alv));
        rivi.lisaa(Euro::fromCents(s.netto + s.alv));
        rk.lisaaRivi(rivi);
        yhteensa.netto += s.netto;
        yhteensa.alv += s.alv;
    };

    for(auto it = ryhmat.cbegin(); it != ryhmat.cend(); ++it)
        lisaaRivi(nimet.value(it.key()), it.value());
    if( muut.netto || muut.alv )
        lisaaRivi(kaanna("Muu"), muut);

    RaporttiRivi summarivi(RaporttiRivi::EICSV);
    summarivi.lisaa(kaanna("Yhteensä"));
    summarivi.lisaa(Euro::fromCents(yhteensa.netto));
    summarivi.lisaa(Euro::fromCents(yhteensa.alv));
    summarivi.lisaa(Euro::fromCents(yhteensa.netto + yhteensa.alv));
    summarivi.viivaYlle();
    summarivi.lihavoi();
    rk.lisaaRivi(summarivi);

    valmis();
}
