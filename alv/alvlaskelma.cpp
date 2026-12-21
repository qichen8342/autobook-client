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
#include "alvlaskelma.h"
#include "alv/alvkaudet.h"
#include "db/kirjanpito.h"
#include "db/verotyyppimodel.h"
#include "model/tosite.h"
#include "model/tositeviennit.h"
#include "db/tositetyyppimodel.h"
#include "liite/liitteetmodel.h"
#include "alvilmoitustenmodel.h"
#include "pilvi/pilvimodel.h"
#include <QDebug>
#include "laskutus/iban.h"
#include "laskutus/tulostus/laskunalaosa.h"
#include "veroilmoitusvirhe.h"
#include "db/asetusmodel.h"
#include <QJsonDocument>
#include "raportti/selitesiivous.h"

AlvLaskelma::AlvLaskelma(QObject *parent, const QString kielikoodi) :
  Raportteri (parent, kielikoodi),
  tosite_( new Tosite(this))
{

}

AlvLaskelma::~AlvLaskelma()
{
}

void AlvLaskelma::yhdistaVirhe(KpKysely *kysely)
{
    connect( kysely, &KpKysely::virhe, this, [this](int, const QString& selitys, QVariant) {
        emit laskuVirhe(selitys);
    });
}

RaportinKirjoittaja AlvLaskelma::kirjoitaLaskelma()
{
    rk = RaportinKirjoittaja();
    rk.asetaKieli(kielikoodi_);
    koodattu_.clear();

    kirjoitaOtsikot();
    kirjoitaYhteenveto();
    kirjoitaMaksutiedot();
    kirjoitaIlmoitusTiedot();
    kirjoitaAvoinSaldo();
    rk.lisaaSivunvaihto();
    kirjoitaErittely();

    return rk;
}

void AlvLaskelma::korjaaHuojennus(Euro liikevaihto, Euro veroa)
{
    liikevaihto_ = liikevaihto;
    verohuojennukseen_ = veroa;
    huojennus_ = huojennuksenMaara(liikevaihto, veroa);
}

Euro AlvLaskelma::huojennuksenMaara(Euro liikevaihto, Euro verohuojennukseen) const
{
    Euro huojennusraja = huojennusalku_ < QDate(2021,1,1) ? Euro("10000") : Euro("15000") ;
    Euro huojennus;
    if( liikevaihto < huojennusraja)
        huojennus = verohuojennukseen;
    else {
        const qlonglong osoittaja = (liikevaihto - huojennusraja).cents() * verohuojennukseen.cents();
        const qlonglong nimittaja = (Euro("30000") - huojennusraja).cents();
        const qlonglong vahennysSnt = nimittaja ? qRound64( 1.0 * osoittaja / nimittaja ) : 0;
        huojennus = verohuojennukseen - Euro(vahennysSnt);
    }
    if( huojennus > verohuojennukseen)
        huojennus = verohuojennukseen;
    if( huojennus < Euro(0) )
        huojennus = Euro::Zero;
    return huojennus;
}

int AlvLaskelma::huojennusKuukaudet(const QDate &alku, const QDate &loppu)
{
    // Virheellinen QDate pysyy virheellisenä addMonths():ssa -> ikuinen silmukka
    if( !alku.isValid() || !loppu.isValid() || alku >= loppu)
        return 0;

    int kuukaudet = 0;
    QDate pvm = alku;

    // Ensimmäinen kuukausi
    if( alku.day() == 1)
        kuukaudet = 1;
    // Viimeinen kuukausi
    if( loppu.addDays(1).day() == 1 &&
        ( alku.month() != loppu.month() || alku.year() != loppu.year()) )
        kuukaudet++;

    pvm = pvm.addMonths(1);

    while( pvm < loppu && (pvm.year() != loppu.year() || pvm.month() != loppu.month())) {
        kuukaudet++;
        pvm = pvm.addMonths(1);
    }

    return kuukaudet;

}

void AlvLaskelma::kirjoitaOtsikot()
{
    rk.asetaOtsikko( kaannaFi("ARVONLISÄVEROLASKELMA"));
    rk.asetaKausiteksti( QString("%1 - %2").arg(alkupvm_.toString("dd.MM.yyyy"), loppupvm_.toString("dd.MM.yyyy") ) );

    rk.lisaaPvmSarake();
    rk.lisaaSarake("TOSITE12345");
    rk.lisaaVenyvaSarake();
    rk.lisaaVenyvaSarake();
    rk.lisaaSarake("24,00 ");
    rk.lisaaEurosarake();

    RaporttiRivi otsikko;
    otsikko.lisaa(kaannaFi("Pvm"));
    otsikko.lisaa(kaannaFi("Tosite"));
    otsikko.lisaa(kaannaFi("Asiakas/Toimittaja") + QStringLiteral(": ") + kaannaFi("Selite"), 2);
    otsikko.lisaa("%",1,true);
    otsikko.lisaa("€",1,true);
    rk.lisaaOtsake(otsikko);
}

void AlvLaskelma::kirjoitaYhteenveto()
{

    RaporttiRivi otsikko;
    otsikko.lisaa(kaannaFi("Arvonlisäveroilmoituksen tiedot"),5);
    otsikko.lihavoi();
    otsikko.asetaKoko(14);

    rk.lisaaRivi(otsikko);
    rk.lisaaTyhjaRivi();

    if( kp()->onkoMaksuperusteinenAlv(loppupvm_)) {
        RaporttiRivi rivi;
        rivi.lisaa(kaannaFi("Maksuperusteinen arvonlisävero"),5);
        rk.lisaaRivi(rivi);
        rk.lisaaTyhjaRivi();
    }

    // Kotimaan myynti
    // Alv-uudistuksen 1.9.2024 mukainen
    yvRivi(301, kaannaFi("Suoritettava %1%:n vero kotimaan myynnistä").arg("24% / 25,5"), kotimaanmyyntivero(2550) + kotimaanmyyntivero(2400) );

    yvRivi(302, kaannaFi("Suoritettava %1%:n vero kotimaan myynnistä").arg("13,5 / 14.0"), kotimaanmyyntivero(1400) + kotimaanmyyntivero(1350));
    yvRivi(303, kaannaFi("Suoritettava %1%:n vero kotimaan myynnistä").arg(10), kotimaanmyyntivero(1000));

    rk.lisaaTyhjaRivi();
    yvRivi(305, kaannaFi("Vero tavaraostoista muista EU-maista"),taulu_.summa(AlvKoodi::YHTEISOHANKINNAT_TAVARAT + AlvKoodi::ALVKIRJAUS));
    yvRivi(306,kaannaFi("Vero palveluostoista muista EU-maista"),taulu_.summa(AlvKoodi::YHTEISOHANKINNAT_PALVELUT + AlvKoodi::ALVKIRJAUS));
    yvRivi(304, kaannaFi("Vero tavaroiden maahantuonnista EU:n ulkopuolelta"), taulu_.summa( AlvKoodi::MAAHANTUONTI + AlvKoodi::ALVKIRJAUS ));
    yvRivi(318, kaannaFi("Vero rakentamispalveluiden ja metalliromun ostoista"), taulu_.summa(AlvKoodi::RAKENNUSPALVELU_OSTO + AlvKoodi::ALVKIRJAUS));

    rk.lisaaTyhjaRivi();

    Euro verot = taulu_.summa(100, 199);
    Euro vahennys = taulu_.summa(200,299);
    maksettava_ = verot - vahennys - huojennus();

    yvRivi(307, kaannaFi("Verokauden vähennettävä vero"), vahennys);

    rk.lisaaTyhjaRivi();

    yvRivi(308, kaannaFi("Maksettava vero / Palautukseen oikeuttava vero"), maksettava_);

    if( onkoKorjaus()) {
        // Ei ilmoituskoodia: vain tieto korjauksen vaikutuksesta
        yvRivi(0, kaannaFi("Aiemmin ilmoitettu maksettava vero"), korjattavaMaksettava_);
        yvRivi(0, kaannaFi("Korjauksen muutos maksettavaan veroon"), maksettava_ - korjattavaMaksettava_);
    }

    rk.lisaaTyhjaRivi();

    yvRivi(309, kaannaFi("0-verokannan alainen liikevaihto"), taulu_.summa(AlvKoodi::ALV0));

    rk.lisaaTyhjaRivi();
    yvRivi(311, kaannaFi("Tavaroiden myynnit muihin EU-maihin"), taulu_.summa(AlvKoodi::YHTEISOMYYNTI_TAVARAT));
    yvRivi(312, kaannaFi("Palveluiden myynnit muihin EU-maihin"), taulu_.summa(AlvKoodi::YHTEISOMYYNTI_PALVELUT));
    yvRivi(313, kaannaFi("Tavaraostot muista EU-maista"), taulu_.summa(AlvKoodi::YHTEISOHANKINNAT_TAVARAT));
    yvRivi(314, kaannaFi("Palveluostot muista EU-maista"), taulu_.summa(AlvKoodi::YHTEISOHANKINNAT_PALVELUT));

    rk.lisaaTyhjaRivi();

    yvRivi(310, kaannaFi("Tavaroiden maahantuonnit EU:n ulkopuolelta"), taulu_.summa(AlvKoodi::MAAHANTUONTI));

    rk.lisaaTyhjaRivi();

    yvRivi(319, kaannaFi("Rakentamispalveluiden ja metalliromun myynnit"), taulu_.summa(AlvKoodi::RAKENNUSPALVELU_MYYNTI));
    yvRivi(320, kaannaFi("Rakentamispalveluiden ja metalliromun ostot"), taulu_.summa(AlvKoodi::RAKENNUSPALVELU_OSTO));

    rk.lisaaTyhjaRivi();

    if( huojennus()) {
        yvRivi(315, kaannaFi("Alarajahuojennukseen oikeuttava liikevaihto"), liikevaihto_ );
        yvRivi(316, kaannaFi("Alarajahuojennukseen oikeuttava vero"), verohuojennukseen_);
        yvRivi(317, kaannaFi("Alarajahuojennuksen määrä"), huojennus());
    }

    rk.lisaaTyhjaRivi();

}

void AlvLaskelma::kirjoitaMaksutiedot()
{
    // Korjauksessa maksetaan vain muutos aiemmin ilmoitettuun
    const Euro maksettavaNyt = onkoKorjaus() ? maksettava_ - korjattavaMaksettava_ : maksettava_;

    // Maksutiedot näytetään aina (myös palautuksessa): Verohallinnon tilit ja
    // yrityksen oma viite pitää löytyä laskelmasta, vaikka maksettavaa ei olisi.
    // Viivakoodi tulostetaan vain, kun maksettavaa on ja kaikki tiedot löytyvät.
    const QString verottajaTilit = kp()->pilvi() ? kp()->pilvi()->service("veroiban") : QString();
    QStringList verottajaTiliLista;
    for( const QString& t : verottajaTilit.split(",", Qt::SkipEmptyParts))
        if( !t.trimmed().isEmpty()) verottajaTiliLista << t.trimmed();

    const QString viite = kp()->asetukset()->asetus(AsetusModel::VeroOmaViite).remove(QChar(' '));

    // Selvä erotus yhteenvedon ja maksutietojen väliin
    RaporttiRivi erotin;
    erotin.lisaa(QString(), 6);
    erotin.viivaYlle();
    rk.lisaaRivi(erotin);

    if( kp()->alvIlmoitukset()->kaudet()->onko()) {
        AlvKausi kausi = kp()->alvIlmoitukset()->kaudet()->kausi( loppupvm_ );
        if( kausi.alkupvm().isValid() && (kausi.alkupvm() != alkupvm_ || kausi.loppupvm() != loppupvm_)) {
            RaporttiRivi poikkeus;
            poikkeus.lisaa(kaannaFi("Laskelman kausi poikkeaa verottajan järjestelmässä olevasta alv-kaudesta %1 - %2").arg(kausi.alkupvm().toString("dd.MM.yyyy"), kausi.loppupvm().toString("dd.MM.yyyy")),5);
            rk.lisaaRivi(poikkeus);
        }
    }

    QDate erapvm = kp()->alvIlmoitukset()->erapaiva(loppupvm_);

    RaporttiRivi otsikko;
    otsikko.lisaa(kaannaFi("Maksutiedot"),5);
    otsikko.lihavoi();
    otsikko.asetaKoko(12);
    rk.lisaaRivi(otsikko);

    RaporttiRivi saajaRivi;
    saajaRivi.lisaa(kaannaFi("Saaja"),3);
    saajaRivi.lisaa(QStringLiteral("Verohallinto"),3);
    rk.lisaaRivi(saajaRivi);

    RaporttiRivi tililleRivi;
    tililleRivi.lisaa(kaannaFi("Tilille"),3);
    QStringList tiliTekstit;
    for(const auto& tili : verottajaTiliLista) {
        Iban iban(tili);
        tiliTekstit.append(iban.pankki() + " " + iban.valeilla() );
    }
    // Verohallinto ei julkaise tilejään vero.fi:ssä; jos palvelin ei niitä anna,
    // ohjataan OmaVeroon eikä arvata tilinumeroita
    tililleRivi.lisaa(tiliTekstit.isEmpty() ? kaannaFi("Katso OmaVero > Maksut") : tiliTekstit.join("\n"),3);
    rk.lisaaRivi(tililleRivi);

    RaporttiRivi viiteRivi;
    viiteRivi.lisaa(kaannaFi("Viitenumero"),3);
    viiteRivi.lisaa( viite.isEmpty() ? kaannaFi("Ei asetettu (Asetukset > Verot)")
                                     : Iban::lisaaValit(viite), 3);
    viiteRivi.lihavoi();
    rk.lisaaRivi( viiteRivi );

    RaporttiRivi eraPvmRivi;
    eraPvmRivi.lisaa(kaannaFi("Eräpäivä"),3);
    eraPvmRivi.lisaa( erapvm.toString("dd.MM.yyyy"), 3 );
    rk.lisaaRivi( eraPvmRivi );

    RaporttiRivi summaRivi;
    if( maksettavaNyt > Euro::Zero) {
        summaRivi.lisaa(kaannaFi("Maksettavaa"),3);
        summaRivi.lisaa(maksettavaNyt.display(), 3);
    } else {
        summaRivi.lisaa(kaannaFi("Palautettavaa"),3);
        summaRivi.lisaa(Euro(-maksettavaNyt.cents()).display(), 3);
    }
    summaRivi.lihavoi();
    rk.lisaaRivi(summaRivi);

    // Viivakoodi vain maksettaessa ja kun tili ja viite ovat tiedossa
    if( !( maksettavaNyt > Euro::Zero) || verottajaTiliLista.isEmpty() || viite.isEmpty()) {
        rk.lisaaTyhjaRivi();
        return;
    }

    Iban verottajaIban(verottajaTiliLista.first());

    QString koodi = QString("5 %1 %2 %3 %4 %5")
                       .arg(verottajaIban.valeitta().mid(2,16))    // Numeerinen tilinumero
                       .arg(maksettavaNyt.cents(), 8, 10, QChar('0'))
                       .arg(viite.mid(2,2) )
                       .arg(viite.mid(4),21,QChar('0'))
                       .arg( erapvm.toString("yyMMdd"))
                       .remove(QChar(' '));


    RaporttiRivi virtuaaliRivi;
    virtuaaliRivi.lisaa(kaannaFi("Virtuaaliviivakoodi"),2);
    virtuaaliRivi.lisaa( koodi, 2 );
    rk.lisaaRivi(virtuaaliRivi);
    rk.lisaaTyhjaRivi();

    RaporttiRivi koodiRivi(RaporttiRivi::VIIVAKOODI);
    koodiRivi.lisaa("",2);
    const auto koodattu = LaskunAlaosa::code128(koodi);
    koodiRivi.lisaa(koodattu,2);
    rk.lisaaRivi(koodiRivi);

}

void AlvLaskelma::kirjoitaIlmoitusTiedot()
{
    QVariantMap map = tosite_->data(Tosite::ALV).toMap();
    const QString& id = map.value("apiid").toString();
    const QString& date = map.value("apidate").toString();

    if( id.isEmpty()) return;

    rk.lisaaTyhjaRivi();
    RaporttiRivi apiInfo;
    apiInfo.lisaa("",2);
    apiInfo.lisaa(kaannaFi("Ilmoitettu rajapinnan kautta"));
    apiInfo.lisaa(date);
    rk.lisaaRivi(apiInfo);
    RaporttiRivi apiId;
    apiId.lisaa("",3);
    apiId.lisaa(id);
    rk.lisaaRivi(apiId);
}

int AlvLaskelma::vaaditaanRooliTili(const QString& asetusavain, const QString& roolinNimi)
{
    const int tili = kp()->asetukset()->luku(asetusavain);
    if( !tili ) {
        roolitiliVirhe_ = true;
        emit laskuVirhe( kaanna("Tiliä \"%1\" ei ole määritetty tämän kirjanpidon asetuksiin. "
                                "Ota yhteyttä tilitoimistoon asian korjaamiseksi ennen ilmoituksen lähettämistä.")
                              .arg(roolinNimi) );
    }
    return tili;
}

void AlvLaskelma::kirjaaVerot()
{
    Euro vero = taulu_.summa(100,199);
    Euro vahennys = taulu_.summa(200,299);

    QString selite = kaanna("Arvonlisävero %1 - %2")
            .arg( alkupvm_.toString("dd.MM.yyyy"), loppupvm_.toString("dd.MM.yyyy"));

    if( vero ) {
        TositeVienti verot;
        verot.setSelite(selite);
        verot.setTili( vaaditaanRooliTili("AlvVelkatili", kaanna("Arvonlisäverovelka")) );
        if(vero > Euro(0))
            verot.setDebet( vero );
        else
            verot.setKredit( Euro(0) - vero);
        verot.setAlvKoodi( AlvKoodi::TILITYS );

        if(vero)
            lisaaKirjausVienti(verot);
    }
    if( vahennys )
    {
        TositeVienti vahennysRivi;
        vahennysRivi.setSelite(selite);
        vahennysRivi.setTili( vaaditaanRooliTili("AlvSaatavatili", kaanna("Arvonlisäverosaatava")) );
        if( vahennys > Euro::Zero)
            vahennysRivi.setKredit( vahennys );
        else
            vahennysRivi.setDebet( Euro::Zero - vahennys );
        vahennysRivi.setAlvKoodi( AlvKoodi::TILITYS);

        if(vahennys)
            lisaaKirjausVienti( vahennysRivi );
    }
    if( vero != vahennys) {
        TositeVienti maksu;
        maksu.setSelite( selite );
        // Maksutilin kautta: maksettava JA palautettava samalle alv-tilille
        // (AlvMaksettava) kuten OmaVerossa: saldo + = velkaa Verolle,
        // saldo - = Vero on velkaa meille. AlvPalautettava jää vain vanhoja
        // kirjauksia varten.
        if( kp()->asetukset()->onko("AlvMaksutilinKautta") &&
                kp()->asetukset()->luku("AlvMaksettava")) {
            maksu.setTili( kp()->asetukset()->luku("AlvMaksettava") );
        } else if( vahennys > vero && kp()->asetukset()->onko("AlvPalautusSaatavatilille")) {
            maksu.setTili( vaaditaanRooliTili("VerosaatavaTili", kaanna("Verosaatavatili")) );
        } else {
            maksu.setTili( vaaditaanRooliTili("VerovelkaTili", kaanna("Verovelkatili")) );
        }

        maksu.setAlvKoodi( AlvKoodi::TILITYS );
        if( vero > vahennys )
            maksu.setKredit(  vero - vahennys );
        else
            maksu.setDebet(  vahennys - vero );

        lisaaKirjausVienti( maksu );
    }
}

void AlvLaskelma::kirjoitaErittely()
{
    RaporttiRivi otsikko;
    otsikko.lisaa(kaannaFi("Erittely"),5);
    otsikko.lihavoi();
    otsikko.asetaKoko(14);

    rk.lisaaRivi(otsikko);
    rk.lisaaTyhjaRivi();


    QMapIterator<int, KoodiTaulu> koodiIter(taulu_.koodit);
    while( koodiIter.hasNext()) {
        koodiIter.next();
        int koodi = koodiIter.key();
        // Tilityksen tekniset rivit (901) eivät kuulu erittelyyn: tilityksen
        // tulos näkyy "Arvonlisäveron avoin saldo" -osiossa
        if( koodi == AlvKoodi::TILITYS )
            continue;

        const KoodiTaulu &taulu = koodiIter.value();
        QMapIterator<int, KantaTaulu> kantaIter(taulu.kannat);
        while( kantaIter.hasNext()) {
            kantaIter.next();
            double verokanta = kantaIter.key() / 100.0;

            RaporttiRivi kantaOtsikko;
            kantaOtsikko.lisaa( kaksikielinen( kp()->alvTyypit()->yhdistelmaSeliteKoodilla(koodi, kielikoodi_),
                                               kp()->alvTyypit()->yhdistelmaSeliteKoodilla(koodi, QStringLiteral("fi")) ), 4 );
            kantaOtsikko.lisaa( QString("%L1").arg(verokanta,0,'f',2));
            kantaOtsikko.lisaa( kantaIter.value().summa(debetistaKoodilla(koodi)) );
            kantaOtsikko.lihavoi();
            rk.lisaaRivi(kantaOtsikko);

            QMapIterator<int,TiliTaulu> tiliIter( kantaIter.value().tilit );
            while( tiliIter.hasNext()) {
                tiliIter.next();

                RaporttiRivi tiliOtsikko;
                {
                    const Tili tili = kp()->tilit()->tiliNumerolla( tiliIter.key() );
                    tiliOtsikko.lisaa( QString::number(tili.numero()) + QStringLiteral(" ") + kaksikielinen( tili.nimi(kielikoodi_), tili.nimi(QStringLiteral("fi")) ), 4 );
                }
                rk.lisaaRivi(tiliOtsikko);

                for(auto& vienti : tiliIter.value().viennit) {
                    RaporttiRivi rivi;
                    // Alv-päivä (alvPvm), jos rivi kuuluu toiseen kauteen kuin kirjauspäivä
                    QDate alvPvm = QDate::fromString(vienti.value("alvPvm").toString(), Qt::ISODate);
                    if( !alvPvm.isValid() )
                        alvPvm = QDate::fromString(vienti.value("json").toMap().value("alvPvm").toString(), Qt::ISODate);
                    rivi.lisaa( alvPvm.isValid() ? alvPvm : vienti.value("pvm").toDate() );
                    QVariantMap tositeMap = vienti.value("tosite").toMap();
                    rivi.lisaa( kp()->tositeTunnus(tositeMap.value("tunniste").toInt(),
                                tositeMap.value("pvm").toDate(),
                                tositeMap.value("sarja").toString(),
                                true));

                    // Selitteeseen paatyy joskus ulkopuolisen tuonti-/
                    // tiliointijarjestelman jattamia teknisia tarkistus-
                    // merkintoja, jotka tekevat erittelysta lukukelvottoman
                    // -- siivoaSelite() poistaa ne, tavallista kasin
                    // kirjoitettua selitetta se ei koske.
                    QString kumppani = vienti.value("kumppani").toMap().value("nimi").toString();
                    // specialMarker1 (pankin täsmäytyksen ohitus) ei kuulu
                    // alv-erittelyyn, joten sitä ei anneta; pitkä selite
                    // katkaistaan kuten muissa raporteissa.
                    QString selite = siivoaSelite(vienti.value("selite").toString(), kumppani, QString(), kielikoodi_);

                    // "Kumppani: selite" yhtenä solona kahden sarakkeen yli,
                    // samoin kuin päiväkirjassa ja pääkirjassa
                    rivi.lisaa(katkaiseNayttoon(yhdistaKumppaniJaSelite(kumppani, selite)), 2);

                    rivi.lisaa(  QString("%L1").arg(verokanta,0,'f',2) );


                    Euro debet = Euro::fromVariant(vienti.value("debet"));
                    Euro kredit = Euro::fromVariant(vienti.value("kredit"));

                    if( debetistaKoodilla( koodi ) )
                        rivi.lisaa( debet - kredit );
                    else
                        rivi.lisaa( kredit - debet );

                    rk.lisaaRivi( rivi );
                }
                // Tilin summa
                RaporttiRivi tiliSumma;
                tiliSumma.lisaa(QString(), 4);
                tiliSumma.lisaa(  QString("%L1").arg(verokanta,0,'f',2) );
                tiliSumma.lisaa( tiliIter.value().summa( debetistaKoodilla(koodi) ) );
                tiliSumma.viivaYlle();
                rk.lisaaRivi(tiliSumma);
                rk.lisaaTyhjaRivi();
            }
        }
    }
    // Marginaalierittely
    for( RaporttiRivi& rivi : marginaaliRivit_)
        rk.lisaaRivi(rivi);
}

void AlvLaskelma::yvRivi(int koodi, const QString &selite, Euro euro)
{
    if( euro ) {
        RaporttiRivi rivi;
        rivi.lisaa(QString(), 1);
        rivi.lisaa( koodi ? QString::number(koodi) : QString());
        rivi.lisaa(selite, 3);
        rivi.lisaa( euro);
        if( koodi == 308)   // #1050: Lihavoidaan varsinainen maksurivi
            rivi.lihavoi();
        rk.lisaaRivi(rivi);
    }
    if( koodi && euro)
        koodattu_.insert(koodi, euro.cents() );
}

QString AlvLaskelma::kaksikielinen(const QString &kaannos, const QString &suomeksi) const
{
    if( kielikoodi_.isEmpty() || kielikoodi_ == QLatin1String("fi") ||
        suomeksi.isEmpty() || kaannos == suomeksi )
        return kaannos.isEmpty() ? suomeksi : kaannos;
    return kaannos + QStringLiteral(" | ") + suomeksi;
}

QString AlvLaskelma::kaannaFi(const QString &teksti) const
{
    return kaksikielinen( kaanna(teksti), tulkkaa(teksti, QStringLiteral("fi")) );
}

Euro AlvLaskelma::kotimaanmyyntivero(int prosentinsadasosa)
{
    return taulu_.koodit.value(AlvKoodi::MYYNNIT_NETTO + AlvKoodi::ALVKIRJAUS).kannat.value(prosentinsadasosa).summa() +
            taulu_.koodit.value(AlvKoodi::MYYNNIT_BRUTTO + AlvKoodi::ALVKIRJAUS).kannat.value(prosentinsadasosa).summa() +
            taulu_.koodit.value(AlvKoodi::MAKSUPERUSTEINEN_MYYNTI + AlvKoodi::ALVKIRJAUS).kannat.value(prosentinsadasosa).summa() +
            taulu_.koodit.value(AlvKoodi::MYYNNIT_MARGINAALI + AlvKoodi::ALVKIRJAUS).kannat.value(prosentinsadasosa).summa() +
            taulu_.koodit.value(AlvKoodi::ENNAKKOLASKU_MYYNTI + AlvKoodi::ALVKIRJAUS).kannat.value(prosentinsadasosa).summa() +
            taulu_.koodit.value(AlvKoodi::MAAHANTUONTI_PALVELUT + AlvKoodi::ALVKIRJAUS).kannat.value(prosentinsadasosa).summa();
}


void AlvLaskelma::tilaaNollausLista(const QDate &pvm, bool palautukset)
{
    // HUOM: haetaan erääntyneet erät laskujen (/myyntilaskut, /ostolaskut)
    // kautta, saldopvm-rajauksella -- EI enää tililtä KOHDENTAMATONALVVELKA/
    // -SAATAVA suoraan (/erat), koska tämän funktion oma nollausvienti
    // nollaa juuri sen tilin erän palvelimella pysyvästi. Jos samaa kautta
    // laskettaisiin myöhemmin uudelleen (esim. korjausilmoitus), /erat ei
    // enää löytäisi jo nollattua erää, ja sen alv katoaisi laskelmasta.
    // Laskun oma saatava/velka-erä (jota kysytään tässä) EI nolaannu tämän
    // funktion kirjauksista, ja saldopvm palauttaa tilanteen sellaisena kuin
    // se oli pvm-päivänä riippumatta myöhemmistä tapahtumista -- siksi tämä
    // haku antaa saman tuloksen joka kerta kun sama kausi lasketaan uudelleen.
    nollausPvm_ = pvm;
    nollattavatHaut_ = palautukset ? 2 : 1;

    KpKysely *kysely = kpk("/myyntilaskut");
    kysely->lisaaAttribuutti("eraantynyt");
    kysely->lisaaAttribuutti("eraloppupvm", pvm);
    kysely->lisaaAttribuutti("saldopvm", pvm);
    const int velkaTili = kp()->tilit()->tiliTyypilla(TiliLaji::KOHDENTAMATONALVVELKA).numero();
    connect( kysely, &KpKysely::vastaus, this, [this,velkaTili] (QVariant *data) { this->nollaaMaksuperusteisetErat(data, velkaTili);} );
    yhdistaVirhe(kysely);
    kysely->kysy();

    if(palautukset) {
        KpKysely *pkysely = kpk("/ostolaskut");
        pkysely->lisaaAttribuutti("eraantynyt");
        pkysely->lisaaAttribuutti("eraloppupvm", pvm);
        pkysely->lisaaAttribuutti("saldopvm", pvm);
        const int saatavaTili = kp()->tilit()->tiliTyypilla(TiliLaji::KOHDENTAMATONALVSAATAVA).numero();
        connect( pkysely, &KpKysely::vastaus, this, [this,saatavaTili] (QVariant *data) { this->nollaaMaksuperusteisetErat(data, saatavaTili);} );
        yhdistaVirhe(pkysely);
        pkysely->kysy();
    }

}

void AlvLaskelma::nollaaMaksuperusteisetErat(QVariant *variant, int tili)
{
    // /myyntilaskut ja /ostolaskut palauttavat rivin per vienti, joten sama
    // eraid voi toistua -- kerätään uniikit erät.
    QSet<int> eraidt;
    for( const auto& item : variant->toList()) {
        const int eraid = item.toMap().value("eraid").toInt();
        if( eraid)
            eraidt.insert(eraid);
    }
    for( int eraid : std::as_const(eraidt))
        nollattavatMaksuperusteErat_.enqueue( qMakePair(eraid, tili) );

    nollattavatHaut_--;
    if( !nollattavatHaut_)
        hae();
}

void AlvLaskelma::nollaaMaksuperusteinenEra(QVariant *variant)
{
    const auto [eraid, tilinumero] = nollattavatMaksuperusteErat_.head();

    // Erän saldo lasketaan itse tililtä nollausPvm_-päivään asti kirjatuista
    // vienneistä -- ei erän "nykyisestä" (mahdollisesti jo nollatusta)
    // saldosta -- jotta tulos on sama joka kerta kun kausi lasketaan uudelleen.
    Euro saldo = Euro::Zero;
    QVariantMap ensimmainen;
    for( const auto& item : variant->toList()) {
        const QVariantMap map = item.toMap();
        if( ensimmainen.isEmpty())
            ensimmainen = map;
        // HUOM: SQLiteRoute::resultList() muuntaa "debetsnt"/"kreditsnt"-
        // kentät valmiiksi Euro-merkkijonoiksi "debet"/"kredit" -- raakoja
        // senttikenttiä ei enää ole tarjolla tässä vaiheessa.
        saldo = saldo + Euro(map.value("debet").toString()) - Euro(map.value("kredit").toString());
    }

    if( !saldo || ensimmainen.isEmpty()) {
        // Jo maksettu/nollattu ennen nollausPvm_-päivää (ei pitäisi tapahtua,
        // koska /myyntilaskut- ja /ostolaskut-haku on jo rajattu saldopvm:llä,
        // mutta ei jätetä laskelmaa väärään tilaan jos näin silti käy).
        nollattavatMaksuperusteErat_.dequeue();
        hae();
        return;
    }

    Tili* tili = kp()->tilit()->tili(tilinumero);

    TositeVienti kohdentamattomasta;
    TositeVienti maksuun;
    kohdentamattomasta.setTili(tilinumero);
    kohdentamattomasta.setAlvKoodi(AlvKoodi::TILITYS);
    kohdentamattomasta.setEra(eraid);

    const QVariantMap kumppani = ensimmainen.value("kumppani").toMap();
    if(!kumppani.isEmpty()) {
        kohdentamattomasta.setKumppani( kumppani );
        maksuun.setKumppani( kumppani );
    }

    kohdentamattomasta.setAlvProsentti(ensimmainen.value("alvprosentti").toDouble());
    maksuun.setAlvProsentti(ensimmainen.value("alvprosentti").toDouble());

    kohdentamattomasta.setKredit(saldo);
    maksuun.setDebet(saldo);

    if(tili && tili->onko(TiliLaji::KOHDENTAMATONALVVELKA)) {
        maksuun.setTili(vaaditaanRooliTili("AlvVelkatili", kaanna("Arvonlisäverovelka")));
        maksuun.setAlvKoodi(AlvKoodi::MAKSUPERUSTEINEN_MYYNTI + AlvKoodi::ALVKIRJAUS);
    } else if(tili && tili->onko(TiliLaji::KOHDENTAMATONALVSAATAVA)){
        maksuun.setTili(vaaditaanRooliTili("AlvSaatavatili", kaanna("Arvonlisäverosaatava")));
        maksuun.setAlvKoodi(AlvKoodi::MAKSUPERUSTEINEN_OSTO + AlvKoodi::ALVVAHENNYS);
    }

    // HUOM: pankin/kuittausjärjestelmän tuomille tositteille (esim. ABK-
    // tuonti) /viennit-vastauksen "tosite" sisältää vain {id, pvm, tyyppi} --
    // ei "tunniste"/"sarja"-kenttiä, joten tositeTunnus() palauttaa tyhjän
    // merkkijonon. Käytetään silloin tosite.id:tä viitteenä, jottei selite
    // jää pelkäksi "... alv "-tekstiksi ilman mitään tunnistetta.
    const QVariantMap alkuperainenTosite = ensimmainen.value("tosite").toMap();
    QString viite = kp()->tositeTunnus(alkuperainenTosite.value("tunniste").toInt(),
                                        alkuperainenTosite.value("pvm").toDate(),
                                        alkuperainenTosite.value("sarja").toString());
    if( viite.isEmpty())
        viite = QString("#%1").arg(alkuperainenTosite.value("id").toInt());
    kohdentamattomasta.setSelite(tr("Vanhentunut maksuperusteinen alv %1").arg(viite));
    maksuun.setSelite(kohdentamattomasta.selite());
    lisaaKirjausVienti(kohdentamattomasta);
    lisaaKirjausVienti(maksuun);

    nollattavatMaksuperusteErat_.dequeue();
    hae();
}

void AlvLaskelma::laskeMarginaaliVerotus(int kanta)
{
    int laskukanta = kanta;
    KoodiTaulu taulu = taulu_.koodit.value(AlvKoodi::MYYNNIT_MARGINAALI);
    KantaTaulu ktaulu = taulu.kannat.value(kanta);

    if(kanta == 2400) {
        KantaTaulu utaulu = taulu.kannat.value(2550);
        for(const TiliTaulu& ttaulu : utaulu.tilit.values()) {
            for(const auto& rivi: ttaulu.viennit) {
                ktaulu.lisaa(rivi);
            }
        }
        if( loppupvm_ > QDate(2024,9,1))
            laskukanta = 2550;
    }
    Euro myynti = ktaulu.summa();


    KoodiTaulu ostotaulu = taulu_.koodit.value(AlvKoodi::OSTOT_MARGINAALI);
    KantaTaulu oktaulu = ostotaulu.kannat.value(kanta);
    Euro ostot = oktaulu.summa(true);
    if( kanta == 2400) {
        KantaTaulu utaulu = ostotaulu.kannat.value(2550);
        ostot += utaulu.summa(true);
    } else if( kanta == 1400) {
        KantaTaulu utaulu = ostotaulu.kannat.value(1350);
        ostot += utaulu.summa(true);
    }

    Euro alijaama = kp()->alvIlmoitukset()->marginaalialijaama(alkupvm_.addDays(-1), kanta);

    Euro marginaali = myynti - ostot - alijaama;      // TODO: Alijäämän lisäys
    Euro vero = Euro::fromDouble( laskukanta / (10000.0 + laskukanta) *  marginaali.toDouble() );

    if( myynti || ostot ) {
        marginaaliRivit_.append(RaporttiRivi());
        marginaaliRivi(kaanna("Voittomarginaalimenettely myynti"),laskukanta,myynti);
        marginaaliRivi(kaanna("Voittomarginaalimenettely ostot"), laskukanta, ostot);
        if( alijaama )
            marginaaliRivi(kaanna("Aiempi alijäämä"), kanta, alijaama);
        if( marginaali > Euro::Zero || kp()->asetukset()->onko("AlvMatkatoimisto")) {
            marginaaliRivi(kaanna("Marginaali"), laskukanta, marginaali);
            marginaaliRivi(kaanna("Vero"),laskukanta,vero);
        } else if( marginaali < Euro::Zero) {
            marginaaliRivi(kaanna("Alijäämä"), laskukanta, Euro::Zero -marginaali);
        }
    }

    if( vero > Euro::Zero || (vero < Euro::Zero && kp()->asetukset()->onko("AlvMatkatoimisto"))) {
        // Marginaalivero kirjataan kaikille marginaalitileille
        QMapIterator<int,TiliTaulu> kirjausIter(ktaulu.tilit);
        while( kirjausIter.hasNext()) {
            kirjausIter.next();
            int tili = kirjausIter.key();
            Euro tilinmyynti = kirjausIter.value().summa();

            QString selite = kaanna("Voittomarginaalivero (Verokanta %1 %, osuus %2 %)")
                    .arg(laskukanta / 100.0, 0, 'f', 2)
                    .arg(tilinmyynti.cents() * 100.0 / myynti.cents(), 0, 'f', 2);
            TositeVienti tililta;
            tililta.setTili(tili);
            Euro eurot = Euro::fromDouble(tilinmyynti.toDouble() / myynti.toDouble() * vero.toDouble());
            if( eurot > Euro::Zero)
                tililta.setDebet( eurot );
            else
                tililta.setKredit( Euro::Zero-eurot);

            tililta.setAlvProsentti(laskukanta / 100.0);
            tililta.setSelite(selite);
            tililta.setAlvKoodi(AlvKoodi::MYYNNIT_MARGINAALI + AlvKoodi::TILITYS);
            tililta.setTyyppi(TositeVienti::BRUTTOOIKAISU);
            lisaaKirjausVienti(tililta);

            TositeVienti tilille;
            tilille.setTili(vaaditaanRooliTili("AlvVelkatili", kaanna("Arvonlisäverovelka")));
            if( eurot > Euro::Zero)
                tilille.setKredit( eurot );
            else
                tilille.setDebet( Euro::Zero-eurot);
            tilille.setAlvProsentti( laskukanta / 100.0);
            tilille.setSelite( selite );
            tilille.setAlvKoodi(AlvKoodi::MYYNNIT_MARGINAALI + AlvKoodi::ALVKIRJAUS);
            lisaaKirjausVienti(tilille);
        }

    } else if( marginaali < Euro::Zero) {
        // Marginaaliveron alijäämä laitetaan muistiin
        marginaaliAlijaamat_.insert( QString::number(kanta / 100,'f',2), Euro::Zero - marginaali);
    }

}

void AlvLaskelma::marginaaliRivi(const QString selite, int kanta, Euro summa)
{
    RaporttiRivi rr;
    rr.lisaa("",2);
    rr.lisaa(selite);
    rr.lisaa(QString("%L1").arg(kanta / 100.0,0,'f',2) );
    rr.lisaa(summa);
    marginaaliRivit_.append(rr);

}

void AlvLaskelma::hae()
{
    // Jos nollattavia maksuperusteisia eriä, niin nollataan ne ensiksi
    if( !nollattavatMaksuperusteErat_.isEmpty()) {
        const auto [eraid, tilinumero] = nollattavatMaksuperusteErat_.head();
        KpKysely* kysely = kpk("/viennit");
        kysely->lisaaAttribuutti("tili", tilinumero);
        kysely->lisaaAttribuutti("era", eraid);
        kysely->lisaaAttribuutti("loppupvm", nollausPvm_);
        connect(kysely, &KpKysely::vastaus, this, &AlvLaskelma::nollaaMaksuperusteinenEra);
        yhdistaVirhe(kysely);
        kysely->kysy();
    } else {
        KpKysely* kysely = kpk("/viennit");
        kysely->lisaaAttribuutti("alkupvm", alkupvm_);
        kysely->lisaaAttribuutti("loppupvm", loppupvm_);
        // Maksuperusteisen alvin täydennysrivit, jotka on kirjattu suljetun
        // kauden jälkeiselle päivälle, kuuluvat alkuperäiseen alv-kauteen
        // (json alvPvm): palvelin rajaa COALESCE(alvPvm, pvm):n mukaan.
        // Vanha palvelin ohittaa parametrin.
        kysely->lisaaAttribuutti("alvpvm", 1);
        connect( kysely, &KpKysely::vastaus, this, &AlvLaskelma::viennitSaapuu);
        yhdistaVirhe(kysely);
        kysely->kysy();
    }

}

AlvKausi::KaudenPituus AlvLaskelma::kaudenPituus(AlvKausi::KaudenPituus verohallinnolta, int alvKausiKuukautta)
{
    // Ensisijaisesti Verohallinnon kausilistasta, muuten kirjanpidon asetuksesta
    if( verohallinnolta != AlvKausi::EITIEDOSSA )
        return verohallinnolta;
    switch (alvKausiKuukautta) {
    case 1: return AlvKausi::KUUKAUSI;
    case 3: return AlvKausi::NELJANNES;
    case 12: return AlvKausi::VUOSI;
    default: return AlvKausi::EITIEDOSSA;
    }
}

void AlvLaskelma::laske(const QDate &alkupvm, const QDate &loppupvm, AlvKausi::KaudenPituus pituus)
{
    alkupvm_ = alkupvm;
    loppupvm_ = loppupvm;
    pituus_ = pituus;
    // Kutsujat eivät välitä kauden pituutta: ilman tätä periodMonths oli aina 0
    // ja huojennuksen tyyppi aina kuukausikauden (1) myös neljännes-/vuosikaudella
    if( pituus_ == AlvKausi::EITIEDOSSA )
        pituus_ = kaudenPituus( kp()->alvIlmoitukset()->kaudet()->kausi(loppupvm).pituus(),
                                kp()->asetukset()->luku(AsetusModel::AlvKausi) );

    // Korjauksessa haetaan kauden aiemmat tositteet ensin, jotta erotus
    // voidaan muodostaa heti onnistuneen lähetyksen jälkeen
    if( !korjattavat_.isEmpty() && korjattaviaHaettu_ < korjattavat_.count())
        haeKorjattavat();
    else
        aloitaLaskenta();
}

void AlvLaskelma::asetaKorjattavat(const QList<int> &tositeIdt)
{
    korjattavat_ = tositeIdt;
    korjattaviaHaettu_ = 0;
    korjattavatViennit_.clear();
    korjattavaMaksettava_ = Euro::Zero;
    viimeisinLahetettyId_ = 0;
    viimeisinLahetetty308_ = 0;
    korjattavatKokonaiset_ = 0;
    korjattavienMaksettavat_.clear();
    viimeisinLahetetytKoodit_.clear();
}

void AlvLaskelma::haeKorjattavat()
{
    KpKysely* kysely = kpk(QString("/tositteet/%1").arg(korjattavat_.at(korjattaviaHaettu_)));
    connect( kysely, &KpKysely::vastaus, this, &AlvLaskelma::korjattavaSaapuu);
    yhdistaVirhe(kysely);
    kysely->kysy();
}

void AlvLaskelma::korjattavaSaapuu(QVariant *data)
{
    kirjaaKorjattava(data->toMap());

    korjattaviaHaettu_++;
    if( korjattaviaHaettu_ < korjattavat_.count()) {
        haeKorjattavat();
        return;
    }

    // Erotus = uusi laskelma - KAIKKI kauden aiemmat tositteet. Jos niissä on
    // ylimääräinen laskelma, erotus vähentäisi sen toiseen kertaan --
    // tammikuun 2026 virhe: erotus +459,52 € ja kirjanpidon kausi nollassa.
    // Pysäytetään ennen lähetystä; mitään ei lähetetä eikä kirjata.
    const QString este = korjauksenEste();
    if( !este.isEmpty()) {
        qCritical() << "AlvLaskelma: korjausta ei voi tehdä:" << este << "tositteet" << korjattavat_;
        emit laskuVirhe(este);
        return;
    }
    aloitaLaskenta();
}

void AlvLaskelma::kirjaaKorjattava(const QVariantMap &map)
{
    // Vähennetään vain kirjanpidossa oleva tosite: poistettu (tila 0) tai
    // muuten kirjaamaton tosite ei ole kirjanpidossa, joten sen vähentäminen
    // erotuksesta kirjaisi sen vaikutuksen toiseen kertaan
    const bool kirjanpidossa = !map.contains("tila") ||
                               map.value("tila").toInt() >= Tosite::KIRJANPIDOSSA;
    const QVariantMap alv = map.value("alv").toMap();
    if( kirjanpidossa) {
        for(const auto& vienti : map.value("viennit").toList())
            korjattavatViennit_.append( TositeVienti(vienti.toMap()) );
        korjattavaMaksettava_ += Euro::fromVariant( alv.value("maksettava") );
        korjattavienMaksettavat_.append( qMakePair(map.value("id").toInt(),
                                                   Euro::fromVariant( alv.value("maksettava") ).cents()) );
        if( alv.value("korjaus").toMap().isEmpty())
            korjattavatKokonaiset_++;
    } else {
        qWarning() << "AlvLaskelma: ohitetaan kirjanpidosta poistettu korjattava tosite"
                   << map.value("id").toInt() << "tila" << map.value("tila").toInt();
    }
    const int id = map.value("id").toInt();
    if( kirjanpidossa && !alv.value("apiid").toString().isEmpty() && id > viimeisinLahetettyId_) {
        viimeisinLahetettyId_ = id;
        viimeisinLahetetty308_ = alv.value("koodit").toMap().value("308").toLongLong();
        viimeisinLahetetytKoodit_ = alv.value("koodit").toMap();
    }

}

bool AlvLaskelma::koodatutSamat(const QVariantMap &koodit) const
{
    // Nollakentät eivät erota ilmoituksia: verrataan vain nollasta poikkeavia
    QMap<int, qlonglong> aiemmat;
    for( auto it = koodit.constBegin(); it != koodit.constEnd(); ++it)
        if( it.value().toLongLong())
            aiemmat.insert(it.key().toInt(), it.value().toLongLong());
    QMap<int, qlonglong> nyt;
    for( auto it = koodattu_.constBegin(); it != koodattu_.constEnd(); ++it)
        if( it.value().cents())
            nyt.insert(it.key(), it.value().cents());
    return !nyt.isEmpty() && nyt == aiemmat;
}

QString AlvLaskelma::korjauksenEste() const
{
    // Kirjanpidossa saa olla kaudelta vain yksi kokonainen laskelma
    // (alkuperäinen); myöhemmät korjaukset ovat erotustositteita.
    if( korjattavatKokonaiset_ > 1)
        return tr("Kaudella on kirjanpidossa %1 kokonaista alv-laskelmaa, vaikka sallittu on yksi. "
                  "Korjausta ei voi tehdä ennen kuin ylimääräiset laskelmat on poistettu.")
                .arg(korjattavatKokonaiset_);
    // Verrataan vain viimeisimpään lähetettyyn asti: sen jälkeiset
    // lähettämättömät erotustositteet (korjaus kesken) kuuluvat summaan
    // mutta eivät vielä Verohallinnolle ilmoitettuun lukuun.
    qlonglong lahetettyynAsti = 0;
    for( const auto& [tid, sentit] : std::as_const(korjattavienMaksettavat_))
        if( tid <= viimeisinLahetettyId_)
            lahetettyynAsti += sentit;
    if( viimeisinLahetettyId_ && lahetettyynAsti != viimeisinLahetetty308_)
        return tr("Kauden aiempien alv-tositteiden yhteissumma (%1) ei vastaa "
                  "Verohallinnolle viimeksi ilmoitettua veroa (%2). Kaudella on "
                  "ylimääräinen tai poistettu alv-laskelma. Korjausta ei voi tehdä "
                  "ennen kuin kauden alv-tositteet on tarkistettu.")
                .arg(Euro(lahetettyynAsti).display(), Euro(viimeisinLahetetty308_).display());
    return QString();
}

void AlvLaskelma::muodostaErotus()
{
    // Erotus = uusi koko kauden laskelma - kauden aiemmat alv-tositteet,
    // ryhmiteltynä tilin, alv-koodin, verokannan, vientityypin ja erän mukaan.
    // Molemmat puolet ovat tasapainossa, joten myös erotus on.
    struct Rivi {
        TositeVienti malli;
        qlonglong sentit = 0;
    };
    QMap<QString, Rivi> rivit;
    auto avain = [](const TositeVienti& v) {
        return QString("%1|%2|%3|%4|%5")
                .arg(v.tili()).arg(v.alvKoodi())
                .arg(qRound64(v.alvProsentti() * 100))
                .arg(v.tyyppi()).arg(v.eraId());
    };
    for(const auto& v : tosite_->viennit()->viennit()) {
        Rivi& r = rivit[avain(v)];
        r.malli = v;
        r.sentit += v.debetEuro().cents() - v.kreditEuro().cents();
    }
    for(const auto& v : std::as_const(korjattavatViennit_)) {
        const QString a = avain(v);
        if( !rivit.contains(a))
            rivit[a].malli = v;
        rivit[a].sentit -= v.debetEuro().cents() - v.kreditEuro().cents();
    }

    // Kirjataan kauden viimeiselle päivälle kuten Verohallinnossa, tai
    // lukitun tilikauden jälkeen korjauksen päivälle
    const QDate pvm = loppupvm_ > kp()->tilitpaatetty() ? loppupvm_ : kp()->paivamaara();
    const QString selite = kaanna("Arvonlisäveroilmoituksen korjaus %1 - %2")
            .arg(alkupvm_.toString("dd.MM.yyyy"), loppupvm_.toString("dd.MM.yyyy"));

    QList<TositeVienti> erotus;
    for(const auto& r : std::as_const(rivit)) {
        if( !r.sentit)
            continue;
        TositeVienti v;
        v.setPvm(pvm);
        v.setTili(r.malli.tili());
        v.setAlvKoodi(r.malli.alvKoodi());
        v.setAlvProsentti(r.malli.alvProsentti());
        v.setTyyppi(r.malli.tyyppi());
        if( r.malli.eraId())
            v.setEra(r.malli.eraId());
        v.setSelite(selite);
        if( r.sentit > 0)
            v.setDebet( Euro(r.sentit) );
        else
            v.setKredit( Euro(-r.sentit) );
        erotus.append(v);
    }
    tosite_->viennit()->asetaViennit(erotus);

    tosite_->setData( Tosite::PVM, pvm );
    tosite_->setData( Tosite::OTSIKKO, selite );

    QVariantMap alvdata = tosite_->data(Tosite::ALV).toMap();
    QVariantMap korjaus;
    korjaus.insert("alkuperainen", korjattavat_.first());
    QVariantList aiemmat;
    for(int id : std::as_const(korjattavat_))
        aiemmat.append(id);
    korjaus.insert("aiemmat", aiemmat);
    korjaus.insert("tyyppi", "erotus");
    alvdata.insert("korjaus", korjaus);
    // Koodit ovat Verohallintoon lähetetyn korvaavan ilmoituksen koko kauden
    // luvut, maksettava on vain tämän korjauksen muutos
    alvdata.insert("maksettavayhteensa", maksettava().toString());
    alvdata.insert("maksettava", (maksettava() - korjattavaMaksettava_).toString());
    tosite_->setData( Tosite::ALV, alvdata );
}

void AlvLaskelma::aloitaLaskenta()
{
    // Pilvikirjanpito: palvelin kirjaa 12 kk:n ikääntymisen ja maksuperusteisen
    // alvin päättymisen tälle kaudelle (POST /alv/maksuperuste/valmistele),
    // sen jälkeen haetaan viennit. Uusi kutsu ei kirjaa mitään lisää.
    if( kp()->pilviHoitaaMaksuperusteen() ) {
        KpKysely* kysely = kpk(QStringLiteral("/alv/maksuperuste/valmistele"), KpKysely::POST);
        connect( kysely, &KpKysely::vastaus, this, [this](QVariant*) { hae(); });
        connect( kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant vastaus) {
            const QVariantMap v = vastaus.toMap();
            const QString virhekoodi = v.value("code").toString();
            // Vapaa aikaväli (esim. alv-raportti muulle kuin yhdelle kaudelle):
            // palvelin ei kirjannut mitään -> luetaan viennit sellaisenaan
            if( virhekoodi == QLatin1String("vat_period_range_mismatch") ) {
                hae();
                return;
            }
            QString teksti;
            if( virhekoodi == QLatin1String("invalid_period") )
                teksti = tr("Virheellinen arvonlisäverokausi.");
            else
                teksti = v.value("detail").toString();
            if( teksti.isEmpty() ) {
                // koodi on Qt:n verkkovirhe; HTTP-tila on httpStatus-kentässä
                const int http = v.value("httpStatus").toInt();
                teksti = QStringLiteral("%1 %2").arg(http ? http : koodi).arg(selitys);
            }
            // Kutsuja näyttää virheen (laskuVirhe); laskentaa ei jatketa
            emit laskuVirhe(tr("Maksuperusteisen arvonlisäveron valmistelu epäonnistui.") + QStringLiteral("\n\n") + teksti);
        });
        kysely->kysy(QVariantMap{{"alkupvm", alkupvm_.toString(Qt::ISODate)},
                                 {"loppupvm", loppupvm_.toString(Qt::ISODate)}});
        return;
    }
    // Jos maksuperusteinen nollaus, tehdään se ensin
    // Jos maksuperusteinen käytössä, ovat erääntyvät vuosi sitten tehdyt erät
    if( kp()->onkoMaksuperusteinenAlv(loppupvm_))
        tilaaNollausLista(loppupvm_.addYears(-1));
    else if( kp()->asetukset()->pvm("MaksuAlvLoppuu") == alkupvm_)
        // Kun maksuperusteinen alv päätetään, erääntyvät kaikki erät
        tilaaNollausLista( alkupvm_, true);
    else
        hae();
}


void AlvLaskelma::viennitSaapuu(QVariant *viennit)
{
    // Tallennetaan viennit tauluun
    QVariantList lista = viennit->toList();
    for(auto& item : lista) {
        QVariantMap map = item.toMap();
        if( map.value("alvkoodi").toInt() && map.value("tosite").toMap().value("tyyppi").toInt() != TositeTyyppi::ALVLASKELMA )
            taulu_.lisaa(map);
    }

    viimeistele();
}

void AlvLaskelma::haeHuojennusJosTarpeen()
{
    QDate huojennusloppu;

    if( loppupvm_ >= QDate(2025,1,1)) {
    // Alarajahuojennus päättyy vuoden 2025 alusta!
    // 31.12.2024 ilmoitetaan huojennus myös kesken tilikautta (huojennustyyppi 5)
    } else if ( (loppupvm_ == kp()->tilikaudet()->tilikausiPaivalle(loppupvm_).paattyy() && alkupvm_.daysTo(loppupvm_) < 32) ||
                ( alkupvm_.daysTo(loppupvm_) < 32 && loppupvm_ == QDate(2024,12,31) ) ) {
        huojennusalku_ = kp()->tilikaudet()->tilikausiPaivalle(loppupvm_).alkaa();
        huojennusloppu = loppupvm_;
    } else if( loppupvm_.month() == 12 && loppupvm_.day() == 31 && alkupvm_.daysTo(loppupvm_) > 31) {
        // Jos alv-kausi muu kuin kuukausi, lasketaan verovuoden mukaisesti
        huojennusloppu = loppupvm_;
        huojennusalku_ = QDate(loppupvm_.year(),1,1);
        QDate alvalkaa = kp()->asetukset()->pvm("AlvAlkaa");
        if( alvalkaa.isValid() && alvalkaa > huojennusalku_)
            huojennusalku_ = alvalkaa;
    }


    if( huojennusalku_.isValid() ){
        suhteutuskuukaudet_ = huojennusKuukaudet(huojennusalku_, loppupvm_);

        // Sitten tehdään huojennushaku
        KpKysely* kysely = kpk("/viennit");
        kysely->lisaaAttribuutti("alkupvm", huojennusalku_);
        kysely->lisaaAttribuutti("loppupvm", huojennusloppu);
        connect( kysely, &KpKysely::vastaus, this, &AlvLaskelma::laskeHuojennus);
        yhdistaVirhe(kysely);
        kysely->kysy();

    } else {
        viimeViimeistely();
    }
}

void AlvLaskelma::laskeHuojennus(QVariant *viennit)
{

    liikevaihto_ = 0;

    Euro veroon;
    Euro vahennys;

    QList<TositeVienti> lista;

    for(const auto& var : viennit->toList()) {
        TositeVienti vienti = var.toMap();
        if( vienti.value("tosite").toMap().value("tyyppi").toInt() != TositeTyyppi::ALVLASKELMA || vienti.value("pvm").toDate() <= alkupvm_)
            lista.append(vienti);
    }

    lista.append(tosite_->viennit()->viennit());

    for( const auto& vienti : lista ) {

        if( vienti.tyyppi() == TositeVienti::BRUTTOOIKAISU)
            continue;

        int alvkoodi = vienti.alvKoodi();
        Euro debetEuro = vienti.debetEuro();
        Euro kreditEuro = vienti.kreditEuro();


        if( alvkoodi > 0 && alvkoodi < 100) {
            // Tämä on veron tai vähennyksen peruste
            if( alvkoodi == AlvKoodi::MYYNNIT_NETTO ||
                    alvkoodi == AlvKoodi::YHTEISOMYYNTI_TAVARAT ||
                    alvkoodi == AlvKoodi::ALV0 ||
                    alvkoodi == AlvKoodi::RAKENNUSPALVELU_MYYNTI ) {
                liikevaihto_ += kreditEuro - debetEuro;
            } else if( alvkoodi == AlvKoodi::MYYNNIT_BRUTTO) {
                Euro brutto = kreditEuro - debetEuro;
                Euro netto = Euro::fromDouble( ( 100 * brutto.toDouble() / (100 + vienti.alvProsentti()) )) ;
                liikevaihto_ += netto;
                veroon += brutto - netto;
            } else if( alvkoodi == AlvKoodi::OSTOT_BRUTTO) {
                Euro brutto = debetEuro - kreditEuro;
                Euro netto = Euro::fromDouble( ( 100 * brutto.toDouble() / (100 + vienti.alvProsentti()) )) ;
                vahennys += brutto - netto;
            } else if( alvkoodi == AlvKoodi::MYYNNIT_MARGINAALI) {
                liikevaihto_ += kreditEuro - debetEuro;
            }
        } else if( alvkoodi > 100 && alvkoodi < 200 && vienti.alvProsentti() > 1e-5) {
            // Tämä on maksettava vero
            if( alvkoodi == AlvKoodi::MYYNNIT_NETTO + AlvKoodi::ALVKIRJAUS ||
                alvkoodi == AlvKoodi::MYYNNIT_BRUTTO + AlvKoodi::ALVKIRJAUS ) {
                veroon += kreditEuro - debetEuro;
            } else if( alvkoodi == AlvKoodi::MYYNNIT_MARGINAALI + AlvKoodi::ALVKIRJAUS) {
                qlonglong vero = kreditEuro - debetEuro;
                veroon += vero;
                liikevaihto_ -= vero;
            } else if( alvkoodi == AlvKoodi::MAKSUPERUSTEINEN_MYYNTI + AlvKoodi::ALVKIRJAUS ||
                       alvkoodi == AlvKoodi::ENNAKKOLASKU_MYYNTI + AlvKoodi::ALVKIRJAUS ) {
                // Käytettyjen tavaroiden sekä taide-, keräily- ja antiikkiesineiden marginaaliverojärjestelmää
                // ja matkatoimistopalvelujen marginaaliverojärjestelmää sovellettaessa liikevaihtoon
                // luetaan ostajalta veloitettu myyntihinta vähennettynä myynnistä suoritetun
                // arvonlisäveron osuudella.

                // Maksuperusteisessa alvissa veron peruste voi olla kirjattu toiselle verokaudelle, joten
                // se joudutaan laskemaan samoin verokirjauksesta

                Euro vero = kreditEuro - debetEuro;
                double veroprossa = vienti.alvProsentti();
                qlonglong liikevaihtoon = Euro::fromDouble( 100 * vero.toDouble() /  veroprossa);
                veroon += vero;
                liikevaihto_ += liikevaihtoon;
            }
        } else if( alvkoodi > 200 && alvkoodi < 300) {
            // Kaikki ostojen alv-vähennykset lasketaan huojennukseen
            vahennys += debetEuro - kreditEuro;
        }
    }


    verohuojennukseen_ = veroon - vahennys;
    liikevaihto_ = liikevaihto_ * 12 / (suhteutuskuukaudet_ ? suhteutuskuukaudet_ : 1);
    huojennus_ = huojennuksenMaara(liikevaihto_, verohuojennukseen_);

    viimeViimeistely();

}

void AlvLaskelma::tallennusValmis()
{
    kp()->alvIlmoitukset()->lataa();
    emit tallennettu();
}

void AlvLaskelma::ilmoitettu(QVariant *data)
{
    // Tässä tallennetaan ilmoituksen tunniste jne.
    const QVariantMap map = data->toMap();
    const QString status = map.value("status").toString();

    if( status == "OK") {
        huomautus_ = map.value("notice").toString();
        QVariantMap alvdata = tosite_->data(Tosite::ALV).toMap();
        alvdata.insert("apiid", map.value("id").toString());
        alvdata.insert("apidate", map.value("timestamp").toString());
        alvdata.insert("payload", map.value("payload"));
        tosite_->setData(Tosite::ALV, alvdata);

        kirjoitaLaskelma();
        // Lähetetyn kauden korjaus: aiemmat tositteet säilyvät, tallennetaan erotus
        if( onkoKorjaus())
            muodostaErotus();
        tallenna();

        // Alv-kauden pituutta ei enää muuteta asetuksiin ilmoituksen perusteella:
        // väärä kausi olisi muuttunut huomaamatta asetukseksi. Palvelin hylkää
        // asetuksesta poikkeavan kauden (VAT_PERIOD_SETTINGS_MISMATCH), ja kauden
        // pituutta muutetaan vain asetuksista.

    } else {
        const QString viesti = veroIlmoituksenVirheteksti(map, map.value("ErrorText").toString());
        qCritical() << "Alv-ilmoituksen lähetys epäonnistui: " << viesti;
        emit ilmoitusVirhe(map.value("ErrorCode").toString(), viesti);
    }
}

bool AlvLaskelma::onNollailmoitus() const
{
    if( huojennus_ )
        return false;
    for( auto iter = koodattu_.cbegin(); iter != koodattu_.cend(); ++iter)
        if( iter.value().cents() != 0)
            return false;
    return true;
}

QVariantMap AlvLaskelma::ilmoitusKoodit() const
{
    return tosite_->data(Tosite::ALV).toMap().value("koodit").toMap();
}

void AlvLaskelma::tallennaLaskelma()
{
    if( onkoKorjaus())
        muodostaErotus();
    tallenna();
}

void AlvLaskelma::kirjaaOlemassaOlevaIlmoitus(const QString &apiid, const QDateTime &apidate)
{
    QVariantMap alvdata = tosite_->data(Tosite::ALV).toMap();
    alvdata.insert("apiid", apiid);
    alvdata.insert("apidate", apidate.toString(Qt::ISODateWithMs));
    tosite_->setData(Tosite::ALV, alvdata);

    kirjoitaLaskelma();
    if( onkoKorjaus())
        muodostaErotus();
    tallenna();
}

void AlvLaskelma::viimeistele()
{

    oikaiseBruttoKirjaukset();
    laskeMarginaaliVerotus(2400);
    laskeMarginaaliVerotus(1400);
    laskeMarginaaliVerotus(1000);
    haeHuojennusJosTarpeen();
}

void AlvLaskelma::viimeViimeistely()
{
    if( !avoimetHaettu_ ) {
        avoinHaettavat_ = tilitysTilit();
        haeAvoimet();
        return;
    }
    kirjoitaLaskelma();
    emit valmis( rk );
}

int AlvLaskelma::tilitysTili(bool palautus) const
{
    // Sama tilivalinta kuin kirjaaVerot():n erotusrivillä
    AsetusModel* asetukset = kp()->asetukset();
    if( asetukset->onko("AlvMaksutilinKautta") && asetukset->luku("AlvMaksettava"))
        return asetukset->luku("AlvMaksettava");
    if( palautus && asetukset->onko("AlvPalautusSaatavatilille"))
        return asetukset->luku("VerosaatavaTili");
    return asetukset->luku("VerovelkaTili");
}

QList<int> AlvLaskelma::tilitysTilit() const
{
    QList<int> tilit;
    for( int tili : { tilitysTili(false), tilitysTili(true) })
        if( tili && !tilit.contains(tili))
            tilit.append(tili);
    // Vanha erillinen palautustili: näytetään avoin saldo, kunnes vanhat
    // palautukset on saatu (uusia palautuksia sille ei enää kirjata)
    const int vanhaPalautus = kp()->asetukset()->onko("AlvMaksutilinKautta")
            ? kp()->asetukset()->luku("AlvPalautettava") : 0;
    if( vanhaPalautus && !tilit.contains(vanhaPalautus))
        tilit.append(vanhaPalautus);
    return tilit;
}

void AlvLaskelma::haeAvoimet()
{
    if( avoinHaettavat_.isEmpty()) {
        avoimetHaettu_ = true;
        viimeViimeistely();
        return;
    }
    const int tili = avoinHaettavat_.first();
    KpKysely* kysely = kpk("/viennit");
    if( !kysely ) {
        avoinHaettavat_.removeFirst();
        haeAvoimet();
        return;
    }
    kysely->lisaaAttribuutti("tili", tili);
    kysely->lisaaAttribuutti("loppupvm", loppupvm_);
    connect( kysely, &KpKysely::vastaus, this, [this, tili](QVariant* data) { avoimetSaapuu(data, tili); });
    // Saldon haun virhe ei estä laskelmaa: osio vain jää pois tältä tililtä
    connect( kysely, &KpKysely::virhe, this, [this](int, const QString&, QVariant) {
        avoinVirhe_ = true;
        if( !avoinHaettavat_.isEmpty())
            avoinHaettavat_.removeFirst();
        haeAvoimet();
    });
    kysely->kysy();
}

void AlvLaskelma::avoimetSaapuu(QVariant *data, int tili)
{
    const bool vastaavaa = kp()->tilit()->tiliNumerolla(tili).onko(TiliLaji::VASTAAVAA);
    Euro saldo;
    // Tämän kauden alv-laskelma (myös aiempi versio, alkuperäinen tai sen
    // korjaus) ei ole "aiempaa" saldoa. Tunnistetaan kauden tekstistä
    // ("pp.kk.vvvv - pp.kk.vvvv" on kaikissa kielissä selitteessä), ei
    // kirjauspäivästä: lukitun kauden korjaus kirjataan myöhemmälle päivälle.
    const QString kausiTeksti = QStringLiteral("%1 - %2")
            .arg(alkupvm_.toString("dd.MM.yyyy"), loppupvm_.toString("dd.MM.yyyy"));
    for( const QVariant& item : data->toList()) {
        const QVariantMap vienti = item.toMap();
        const QVariantMap tosite = vienti.value("tosite").toMap();
        if( tosite.value("tyyppi").toInt() == TositeTyyppi::ALVLASKELMA &&
            vienti.value("selite").toString().contains(kausiTeksti) )
            continue;
        const Euro debet = Euro::fromVariant(vienti.value("debet"));
        const Euro kredit = Euro::fromVariant(vienti.value("kredit"));
        saldo += vastaavaa ? debet - kredit : kredit - debet;
    }
    avoinAiempi_.insert(tili, saldo);
    if( !avoinHaettavat_.isEmpty())
        avoinHaettavat_.removeFirst();
    haeAvoimet();
}

void AlvLaskelma::kirjoitaAvoinSaldo()
{
    const QList<int> tilit = tilitysTilit();
    // Puuttuva saldo ei saa näkyä nollana (väärä "avoinna"-summa)
    if( avoinVirhe_ || tilit.isEmpty() || (avoinAiempi_.isEmpty() && !maksettava_))
        return;

    // Palkkojen ennakonpidätys / sairausvakuutusmaksu samalla tilillä?
    const QVariantMap palkkatilit = QJsonDocument::fromJson(
        kp()->asetukset()->asetus(AsetusModel::Palkkatilit).toUtf8()).toVariant().toMap();

    RaporttiRivi erotin;
    erotin.lisaa(QString(), 6);
    erotin.viivaYlle();
    rk.lisaaRivi(erotin);

    RaporttiRivi otsikko;
    otsikko.lisaa(kaannaFi("Arvonlisäveron avoin saldo"),5);
    otsikko.lihavoi();
    otsikko.asetaKoko(12);
    rk.lisaaRivi(otsikko);

    for( int tili : tilit) {
        const bool vastaavaa = kp()->tilit()->tiliNumerolla(tili).onko(TiliLaji::VASTAAVAA);
        const Euro aiempi = avoinAiempi_.value(tili);

        // Tämän kauden tilityksen vaikutus tilin saldoon (tilin luonteen mukaan)
        Euro tama;
        if( maksettava_ > Euro::Zero && tilitysTili(false) == tili )
            tama = vastaavaa ? Euro::Zero - maksettava_ : maksettava_;
        else if( maksettava_ < Euro::Zero && tilitysTili(true) == tili )
            tama = vastaavaa ? Euro::Zero - maksettava_ : maksettava_;

        if( !aiempi && !tama && (!avoinAiempi_.contains(tili) ||
                                  (tili != tilitysTili(false) && tili != tilitysTili(true))))
            continue;

        const Tili t = kp()->tilit()->tiliNumerolla(tili);
        RaporttiRivi tiliRivi;
        tiliRivi.lisaa( QString::number(tili) + QStringLiteral(" ") +
                        kaksikielinen( t.nimi(kielikoodi_), t.nimi(QStringLiteral("fi")) ), 6);
        rk.lisaaRivi(tiliRivi);

        if( avoinAiempi_.contains(tili)) {
            RaporttiRivi aiempiRivi;
            aiempiRivi.lisaa(kaannaFi("Aiemmilta kausilta avoinna"),5);
            aiempiRivi.lisaa(aiempi);
            rk.lisaaRivi(aiempiRivi);
        }

        RaporttiRivi tamaRivi;
        tamaRivi.lisaa(kaannaFi("Tämän kauden tilitys"),5);
        tamaRivi.lisaa(tama);
        rk.lisaaRivi(tamaRivi);

        RaporttiRivi yhteensa;
        yhteensa.lisaa(kaannaFi("Avoinna tilityksen jälkeen"),5);
        yhteensa.lisaa(aiempi + tama);
        yhteensa.viivaYlle();
        yhteensa.lihavoi();
        rk.lisaaRivi(yhteensa);

        if( palkkatilit.value("EP").toInt() == tili || palkkatilit.value("SB").toInt() == tili) {
            RaporttiRivi palkka;
            palkka.lisaa(kaannaFi("Tilillä on myös palkkojen ennakonpidätykset ja sairausvakuutusmaksut."),6);
            rk.lisaaRivi(palkka);
        } else if( avoinAiempi_.contains(tili) && aiempi ) {
            RaporttiRivi huom;
            huom.lisaa(kaannaFi("Aiempien kausien saldo ei ole nolla – tarkista, että veron maksut ja palautukset on kirjattu tälle tilille."),6);
            rk.lisaaRivi(huom);
        }
        rk.lisaaTyhjaRivi();
    }
}

void AlvLaskelma::kirjaaHuojennus()
{
    if( !huojennus() || !kp()->asetukset()->luku("AlvHuojennusTili"))
        return;

    QString selite = kaanna("Arvonlisäveron alarajahuojennus");

    bool maksutilinkautta = ( kp()->asetukset()->onko("AlvMaksutilinKautta") && kp()->asetukset()->luku("AlvMaksettava") && kp()->asetukset()->luku("AlvPalautettava") );

    Euro kaudenvero = taulu_.summa(100,199) - taulu_.summa(200,299);
    if( kaudenvero > Euro::Zero &&
            ( kp()->asetukset()->onko("AlvPalautusSaatavatilille") || maksutilinkautta ) &&
            huojennus() > kaudenvero) {
        TositeVienti huojennusVerolta;
        huojennusVerolta.setTili( maksutilinkautta ?
                                      kp()->asetukset()->luku("AlvMaksettava") :
                                      vaaditaanRooliTili("VerovelkaTili", kaanna("Verovelkatili")) );
        huojennusVerolta.setSelite( selite );
        huojennusVerolta.setDebet( kaudenvero );
        lisaaKirjausVienti( huojennusVerolta );

        TositeVienti huojennusSaatavaan;
        huojennusSaatavaan.setTili( maksutilinkautta ?
                                        kp()->asetukset()->luku("AlvPalautettava") :
                                        vaaditaanRooliTili("VerosaatavaTili", kaanna("Verosaatavatili")) );
        huojennusSaatavaan.setSelite( selite );
        huojennusSaatavaan.setDebet( huojennus() - kaudenvero );
        lisaaKirjausVienti( huojennusSaatavaan );

    } else {
        TositeVienti huojennettava;
        huojennettava.setTili( maksutilinkautta ? kp()->asetukset()->luku("AlvMaksettava") :
                                   vaaditaanRooliTili("VerosaatavaTili", kaanna("Verosaatavatili")) );
        huojennettava.setSelite( selite );
        huojennettava.setDebet( huojennus() );
        lisaaKirjausVienti( huojennettava );
    }

    TositeVienti huojentaja;
    huojentaja.setTili( kp()->asetukset()->luku("AlvHuojennusTili") );
    huojentaja.setSelite( selite );
    huojentaja.setKredit( huojennus() );
    lisaaKirjausVienti( huojentaja );

}

void AlvLaskelma::tyhjennaHuojennus()
{
    koodattu_.remove(315);
    koodattu_.remove(316);
    koodattu_.remove(317);
}

void AlvLaskelma::valmisteleTosite()
{
    tosite_->setData( Tosite::PVM, loppupvm_ );
    tosite_->setData( Tosite::OTSIKKO, kaanna("Arvonlisäveroilmoitus %1 - %2")
                     .arg(alkupvm_.toString("dd.MM.yyyy"), loppupvm_.toString("dd.MM.yyyy")));
    tosite_->setData( Tosite::TYYPPI, TositeTyyppi::ALVLASKELMA  );
    tosite_->asetaSarja( kp()->tositeTyypit()->sarja( TositeTyyppi::ALVLASKELMA ) ) ;

    QVariantMap lisat;
    QVariantMap koodit;
    QMapIterator<int,Euro> iter(koodattu_);
    while( iter.hasNext()) {
        iter.next();
        koodit.insert( QString::number( iter.key() ), iter.value().cents());
    }
    if( kp()->onkoMaksuperusteinenAlv(loppupvm_) && loppupvm_ < QDate(2025,1,1))
        koodit.insert("337",1);

    lisat.insert("koodit", koodit);
    lisat.insert("kausialkaa", alkupvm_);
    lisat.insert("kausipaattyy", loppupvm_);
    lisat.insert("erapvm", kp()->alvIlmoitukset()->erapaiva(loppupvm_));
    lisat.insert("maksettava", maksettava());
    if( !marginaaliAlijaamat_.isEmpty() )
        lisat.insert("marginaalialijaama", marginaaliAlijaamat_);
    tosite_->setData( Tosite::ALV, lisat);
}

void AlvLaskelma::ilmoitaJaTallenna(const QString korjaus, bool vahvistaEiVastaanotettu)
{
    const QDate kaudenAlku = kp()->alvIlmoitukset()->kaudet()->kausi(loppupvm_).alkupvm();
    if( !laskelmaVastaaKautta(kaudenAlku)) {
        // Esim. kuukausikauden kirjanpidossa laskettu koko neljännes: luvut
        // ilmoitettaisiin syyskuun kuukausi-ilmoituksena. Ei lähetetä.
        emit ilmoitusVirhe(QStringLiteral("VAT_PERIOD_SETTINGS_MISMATCH"),
                           tr("Laskelman aikaväli %1 - %2 ei vastaa alv-kautta. "
                              "Valitse ilmoitettava kausi alv-sivun kausivalinnasta.")
                           .arg(alkupvm_.toString("dd.MM.yyyy"), loppupvm_.toString("dd.MM.yyyy")));
        return;
    }
    // Korjaus, jonka luvut ovat täsmälleen samat kuin viimeksi
    // Verohallinnolle ilmoitetut: ei korjattavaa. Ei lähetetä eikä kirjata
    // (muuten Verohallintoon menisi turha korvaava ilmoitus ja kirjanpitoon
    // tyhjä erotustosite).
    // Koskee vain korvaavaa ilmoitusta (korjauksen syy annettu). Kadonneen
    // lähetyksen uudelleenlähetys (veroCheck not_received) lähtee uutena
    // ilmoituksena samoin luvuin, eikä sitä saa estää -- palvelin tarkistaa
    // Verohallinnolta reaaliajassa ennen lähetystä, ettei kautta ilmoiteta kahdesti.
    if( !korjaus.isEmpty() && onkoKorjaus() && viimeisinLahetettyId_ &&
        koodatutSamat(viimeisinLahetetytKoodit_)) {
        emit ilmoitusVirhe(QStringLiteral("VAT_CORRECTION_UNCHANGED"),
                           tr("Kauden luvut ovat samat kuin Verohallinnolle viimeksi ilmoitetut. "
                              "Korjausilmoitusta ei tarvita, joten mitään ei lähetetty eikä kirjattu."));
        return;
    }
    QVariantMap payload = ilmoitusPayload(korjaus, kaudenAlku);
    if( vahvistaEiVastaanotettu )
        payload.insert("confirmNotReceived", true);

    QString url = QString("%1/vat").arg( kp()->pilvi()->service("vero") );
    KpKysely* kysymys = kpk(url, KpKysely::POST);
    connect( kysymys, &KpKysely::vastaus, this, &AlvLaskelma::ilmoitettu);
    connect( kysymys, &KpKysely::virhe, this, [this] (int koodi, const QString& selite, const QVariant& vastaus) {
        const QString viesti = veroIlmoituksenVirheteksti(vastaus, selite);
        qCritical() << "Alv-ilmoituksen lähetys epäonnistui:" << viesti;
        // Vanhan muodon virhe ({"status":"ER","ErrorCode":...}) voi tulla myös
        // HTTP-virheen rungossa: koodi siitä, jotta erikoistapaukset tunnistetaan
        const QString errorCode = vastaus.toMap().value("ErrorCode").toString();
        emit ilmoitusVirhe(errorCode.isEmpty() ? QString::number(koodi) : errorCode, viesti);
    });
    kysymys->kysy(payload);
}

bool AlvLaskelma::laskelmaVastaaKautta(const QDate &kaudenAlku) const
{
    // Laskelma saa alkaa kauden sisällä (ensimmäinen kausi AlvAlkaa-päivästä),
    // mutta ei ennen kauden alkua
    if( kaudenAlku.isValid())
        return alkupvm_ >= kaudenAlku;
    // Ilman kausilistaa: laskelma ei saa olla kautta pidempi
    const int kuukautta = (loppupvm_.year() - alkupvm_.year()) * 12 + loppupvm_.month() - alkupvm_.month() + 1;
    const int kaudenKuukaudet = pituus_ == AlvKausi::KUUKAUSI ? 1
                              : pituus_ == AlvKausi::NELJANNES ? 3
                              : pituus_ == AlvKausi::VUOSI ? 12 : 0;
    return kaudenKuukaudet == 0 || kuukautta <= kaudenKuukaudet;
}

QVariantMap AlvLaskelma::ilmoitusPayload(const QString &korjaus, const QDate &kaudenAlku) const
{
    QVariantMap payload;
    if( !korjaus.isEmpty())
        payload.insert("replacement", korjaus);
    payload.insert("period", loppupvm_.toString("yyyy-MM-dd"));
    // Koko kausi, jotta palvelin tarkastaa nollailmoituksen koko kaudelta.
    // Alku Verohallinnon kausilistasta (/info/periods StartDate): laskelman
    // alkupvm_ voi olla AlvAlkaa, joka osuu kauden keskelle, joten sitä ei
    // lähetetä: ilman kausilistaa palvelin päättelee kauden itse.
    if( kaudenAlku.isValid()) {
        payload.insert("periodStart", kaudenAlku.toString("yyyy-MM-dd"));
        payload.insert("periodMonths", pituus_ == AlvKausi::KUUKAUSI ? 1
                                     : pituus_ == AlvKausi::NELJANNES ? 3
                                     : pituus_ == AlvKausi::VUOSI ? 12 : 0);
    }
    payload.insert("person", kp()->asetukset()->asetus(AsetusModel::VeroYhteysHenkilo));
    payload.insert("phone", kp()->asetukset()->asetus(AsetusModel::VeroYhteysPuhelin));
    if( huojennus_ ) {
        int relief = 1;
        if( pituus_ == AlvKausi::NELJANNES)
            relief = 2;
        else if( pituus_ == AlvKausi::VUOSI)
            relief = 4;
        // Viimeinen huojennettu alv-ilmoitus
        else if( loppupvm_ == QDate(2024,12,31) && kp()->tilikaudet()->tilikausiPaivalle(loppupvm_).paattyy() > loppupvm_ )
            relief = 5;
        payload.insert("relief", relief);
    }
    if( onNollailmoitus() && korjaus.isEmpty()) {
        // Nollailmoitus: koodeja ei saa lähettää yhdessä noActivity-lipun kanssa
        payload.insert("noActivity", true);
        payload.insert("codes", QVariantMap());
    } else {
        payload.insert("codes", tosite_->data(Tosite::ALV).toMap().value("koodit").toMap());
    }
    return payload;
}

void AlvLaskelma::tositeTallennusVirhe(int virhe, const QString &koodi, const QVariant &)
{
    emit tallennusVirhe( koodi.isEmpty() ? QString::number(virhe) : koodi );
}

void AlvLaskelma::tallenna()
{
    // Sama Chromium (WebEngine) -moottori kuin muissa raporteissa, jotta
    // pitkät selitteet rivittyvät sanojen välistä eivätkä sanan sisältä.
    tosite_->liitteet()->lisaa( rk.pdfWebEngine(), "alv.pdf", "alv" );

    connect( tosite_, &Tosite::talletettu, this, &AlvLaskelma::tallennusValmis, Qt::UniqueConnection);
    connect( tosite_, &Tosite::tallennusVirheDetail, this, &AlvLaskelma::tositeTallennusVirhe, Qt::UniqueConnection);
    tosite_->tallenna();
}

void AlvLaskelma::lisaaKirjausVienti(TositeVienti vienti)
{
    vienti.setPvm( loppupvm_ );
    taulu_.lisaa(vienti);

    tosite_->viennit()->lisaa(vienti);
}

void AlvLaskelma::oikaiseBruttoKirjaukset()
{
    QMapIterator<int,KantaTaulu> myyntiIter( taulu_.koodit.value( AlvKoodi::MYYNNIT_BRUTTO ).kannat );
    while( myyntiIter.hasNext())
    {
        myyntiIter.next();
        QMapIterator<int,TiliTaulu> tiliIter( myyntiIter.value().tilit );
        while( tiliIter.hasNext())
        {
            tiliIter.next();
            int tili = tiliIter.key();
            Euro brutto = tiliIter.value().summa();
            int sadasosaprosentti = myyntiIter.key();

            Euro netto = Euro::fromDouble( brutto.toDouble() * 10000.0 / ( 10000.0 + sadasosaprosentti) );
            Euro vero = brutto - netto;

            QString selite = kaanna("Bruttomyyntien oikaisu %3 BRUTTO %1, NETTO %2")
                    .arg(brutto.display(true), netto.display(true), kp()->tilit()->tiliNumerolla(tili).nimiNumero() );

            TositeVienti pois;
            pois.setTili(tili);
            if( vero > Euro::Zero)
                pois.setDebet( vero);
            else
                pois.setKredit(Euro::Zero - vero);
            pois.setAlvKoodi( AlvKoodi::MYYNNIT_BRUTTO );
            pois.setAlvProsentti( sadasosaprosentti / 100.0 );
            pois.setTyyppi(TositeVienti::BRUTTOOIKAISU);
            pois.setSelite(selite);
            lisaaKirjausVienti( pois );

            TositeVienti veroon;
            veroon.setTili( vaaditaanRooliTili("AlvVelkatili", kaanna("Arvonlisäverovelka")) );
            if(vero > Euro::Zero)
                veroon.setKredit( vero);
            else
                veroon.setDebet(Euro::Zero - vero);
            veroon.setAlvKoodi( AlvKoodi::ALVKIRJAUS + AlvKoodi::MYYNNIT_BRUTTO);
            veroon.setTyyppi( TositeVienti::BRUTTOOIKAISU );
            veroon.setAlvProsentti( sadasosaprosentti / 100.0);
            veroon.setSelite(selite);
            lisaaKirjausVienti( veroon );
        }
    }

    QMapIterator<int,KantaTaulu> ostoIter( taulu_.koodit.value( AlvKoodi::OSTOT_BRUTTO ).kannat );
    while( ostoIter.hasNext())
    {
        ostoIter.next();
        QMapIterator<int,TiliTaulu> tiliIter( ostoIter.value().tilit );
        while( tiliIter.hasNext())
        {
            tiliIter.next();
            int tili = tiliIter.key();
            Euro brutto = tiliIter.value().summa(true);
            int sadasosaprosentti = ostoIter.key();

            Euro netto = Euro::fromDouble(brutto.toDouble() * 10000.0 / ( 10000 + sadasosaprosentti));
            Euro vero = brutto - netto;

            QString selite = kaanna("Brutto-ostojen oikaisu %3 BRUTTO %1, NETTO %2")
                    .arg(brutto.display(true), netto.display(true), kp()->tilit()->tiliNumerolla(tili).nimiNumero() );

            TositeVienti pois;
            pois.setTili(tili);
            if( vero > Euro::Zero)
                pois.setKredit( vero);
            else
                pois.setDebet( Euro::Zero - vero);

            pois.setAlvKoodi( AlvKoodi::OSTOT_BRUTTO );
            pois.setAlvProsentti( sadasosaprosentti / 100.0 );
            pois.setSelite(selite);
            pois.setTyyppi( TositeVienti::BRUTTOOIKAISU );
            lisaaKirjausVienti( pois );

            TositeVienti veroon;
            veroon.setTili( vaaditaanRooliTili("AlvSaatavatili", kaanna("Arvonlisäverosaatava")) );
            if( vero > Euro::Zero)
                veroon.setDebet( vero);
            else
                veroon.setKredit( Euro::Zero - vero );
            veroon.setAlvKoodi( AlvKoodi::ALVVAHENNYS + AlvKoodi::OSTOT_BRUTTO);
            veroon.setAlvProsentti( sadasosaprosentti / 100.0);
            veroon.setSelite(selite);
            veroon.setTyyppi( TositeVienti::BRUTTOOIKAISU );
            lisaaKirjausVienti( veroon );
        }
    }
}

bool AlvLaskelma::debetistaKoodilla(int alvkoodi)
{
    return  (( alvkoodi / 100 == 0 || alvkoodi / 100 == 4 ) && alvkoodi % 20 / 10 == 0  ) ||  ( alvkoodi / 100 == 2 )  || alvkoodi ==AlvKoodi::VAHENNYSKELVOTON ;
}

void AlvLaskelma::AlvTaulu::lisaa(const QVariantMap &rivi)
{
    int koodi = rivi.value("alvkoodi").toInt();
    if( koodi == AlvKoodi::EIALV) return;     // Ei verottomia

    if( !koodit.contains(koodi))
        koodit.insert(koodi, KoodiTaulu());
    koodit[koodi].lisaa(rivi);
}

Euro AlvLaskelma::AlvTaulu::summa(int koodista, int koodiin)
{
    if( !koodiin)
        koodiin = koodista;

    Euro s = 0;
    QMapIterator<int,KoodiTaulu> iter(koodit);
    while( iter.hasNext()) {
        iter.next();
        if( iter.key() >= koodista && iter.key() <= koodiin )
            s += iter.value().summa( debetistaKoodilla( iter.key() ) );
    }
    return s;
}

void AlvLaskelma::KoodiTaulu::lisaa(const QVariantMap &rivi)
{
    int kanta = qRound( rivi.value("alvprosentti").toDouble() * 100 );
    if( !kannat.contains(kanta))
        kannat.insert(kanta, KantaTaulu());
    kannat[kanta].lisaa(rivi);
}

Euro AlvLaskelma::KoodiTaulu::summa(bool debetista) const
{
    Euro s;
    QMapIterator<int,KantaTaulu> iter(kannat);
    while( iter.hasNext()) {
        iter.next();
        s += iter.value().summa(debetista);
    }
    return s;
}

void AlvLaskelma::KantaTaulu::lisaa(const QVariantMap &rivi)
{
    int tili = rivi.value("tili").toInt();
    if( !tilit.contains(tili))
        tilit.insert(tili, TiliTaulu());
    tilit[tili].lisaa(rivi);
}

Euro AlvLaskelma::KantaTaulu::summa(bool debetista) const
{
    Euro s;
    QMapIterator<int,TiliTaulu> iter(tilit);
    while( iter.hasNext()) {
        iter.next();
        s += iter.value().summa(debetista);
    }
    return s;
}

void AlvLaskelma::TiliTaulu::lisaa(const QVariantMap &rivi)
{
    viennit.append(rivi);
}

Euro AlvLaskelma::TiliTaulu::summa(bool debetista) const
{
    Euro s = 0;
    for( auto& vienti : viennit ) {
        if( debetista ) {
            s += Euro::fromVariant(vienti.value("debet"));
            s -= Euro::fromVariant(vienti.value("kredit"));
        } else {
            s -= Euro::fromVariant( vienti.value("debet"));
            s += Euro::fromVariant( vienti.value("kredit"));
        }
    }
    return s;
}
