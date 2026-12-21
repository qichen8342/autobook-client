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
#ifndef ALVLASKELMA_H
#define ALVLASKELMA_H

#include "raportti/raportteri.h"
#include "model/tositevienti.h"

#include <QMap>
#include <QVariantMap>
#include <QHash>
#include <QSet>
#include <QQueue>
#include <QDateTime>

#include "alvkaudet.h"
#include "db/tilityyppimodel.h"

class Tosite;
class KpKysely;

/**
 * @brief Arvonlisälaskelman laatiminen
 *
 */
class AlvLaskelma : public Raportteri
{               
    Q_OBJECT

protected:
    struct TiliTaulu {
        QList<QVariantMap> viennit;
        void lisaa(const QVariantMap& rivi);
        Euro summa(bool debetista = false) const;
    };

    struct KantaTaulu {
        void lisaa(const QVariantMap& rivi);
        Euro summa(bool debetista = false) const;

        QMap<int, TiliTaulu> tilit;
    };

    struct KoodiTaulu {
        void lisaa(const QVariantMap& rivi);
        Euro summa(bool debetista = false) const;

        QMap<int, KantaTaulu> kannat;
    };

    struct AlvTaulu {
        void lisaa(const QVariantMap& rivi);
        Euro summa(int koodista, int koodiin = 0);

        QMap<int, KoodiTaulu> koodit;
    };


public:
    explicit AlvLaskelma(QObject *parent = nullptr, const QString kielikoodi = QString());
    ~AlvLaskelma() override;

    RaportinKirjoittaja kirjoitaLaskelma();

    Euro maksettava() const { return maksettava_;}
    Euro huojennus() const { return huojennus_;}
    Euro liikevaihto() const { return liikevaihto_;}
    Euro verohuojennukseen() const { return verohuojennukseen_;}
    bool huojennusAika() const { return huojennusalku_.isValid(); }

    void korjaaHuojennus(Euro liikevaihto = Euro::Zero, Euro veroa = Euro::Zero);
    Euro huojennuksenMaara(Euro liikevaihto, Euro verohuojennukseen) const;

    QDate loppupvm() const { return loppupvm_;}

    /**
     * @brief Asettaa laskelman Verohallintoon jo lähetetyn kauden korjaukseksi
     *
     * Kauden aiemmat alv-tositteet (alkuperäinen ja aiemmat korjaukset) jäävät
     * kirjanpitoon sellaisinaan. Onnistuneen korjausilmoituksen jälkeen
     * tallennetaan vain erotustosite: uusi laskelma miinus aiemmat tositteet.
     * Aiemmat tositteet haetaan laske()-kutsun alussa, ennen lähetystä.
     */
    void asetaKorjattavat(const QList<int>& tositeIdt);
    bool onkoKorjaus() const { return !korjattavat_.isEmpty(); }

    /**
     * @brief Lasketun ilmoituksen verohallinnolle lähetetyt koodit
     *
     * Käytettävissä vasta valmisteleTosite()-kutsun jälkeen. Vertailua varten,
     * kun jo Verohallinnon hyväksymä mutta kirjaamaton ilmoitus (ks.
     * AlvIlmoitustenModel::kirjaamattomat()) yritetään kirjata jälkikäteen:
     * kirjanpidon on tuotettava samat koodit kuin mitä Verohallinnolle on
     * aikanaan lähetetty, ennen kuin kuittaus liitetään tositteeseen.
     */
    QVariantMap ilmoitusKoodit() const;
    // Kaudella ei arvonlisäverotapahtumia: ilmoitus annetaan nollailmoituksena
    // (Verohallinnon "Ei toimintaa", palvelin muodostaa koodin 056)
    bool onNollailmoitus() const;
    // POST {vero}/vat -sanoma. kaudenAlku = /info/periods StartDate, tai
    // tyhjä, jolloin kautta ei lähetetä (palvelin päättelee sen itse).
    QVariantMap ilmoitusPayload(const QString& korjaus, const QDate& kaudenAlku) const;
    // Lasketaanko enintään ilmoitettavan kauden ajalta (ei esim. neljännestä kuukausikaudelle)
    bool laskelmaVastaaKautta(const QDate& kaudenAlku) const;

    /**
     * @brief Kirjaa jo Verohallinnon hyväksymän ilmoituksen kuittauksen ilman uutta lähetystä
     *
     * Käytetään kun /alv/history-rivi on booked==false (kuittaus vastaanotettu,
     * mutta ei kirjattu kirjanpitoon) ja käyttäjä on ensin varmistanut
     * ilmoitusKoodit()-vertailulla, että laskelma tuottaa samat koodit kuin
     * mitä Verohallinnolle on lähetetty. EI lähetä mitään uudelleen.
     */
    void kirjaaOlemassaOlevaIlmoitus(const QString& apiid, const QDateTime& apidate);

    static int huojennusKuukaudet(const QDate& alku, const QDate& loppu);
    static AlvKausi::KaudenPituus kaudenPituus(AlvKausi::KaudenPituus verohallinnolta, int alvKausiKuukautta);

signals:
    void tallennettu();
    void ilmoitusVirhe(const QString& koodi, const QString& viesti);
    // Tositteen tallennus epäonnistui (koodi = palvelimen virhekoodi)
    void tallennusVirhe(const QString& koodi);

    // Emitted when a query started from laske() fails. Without this, a
    // failed query during calculation never emits valmis()/tyhjaraportti(),
    // so callers waiting on those signals (e.g. a wait cursor, or a dialog
    // that only appears once valmis() fires) would hang forever.
    void laskuVirhe(const QString& selitys);

public slots:
    void laske(const QDate& alkupvm, const QDate& loppupvm, AlvKausi::KaudenPituus pituus = AlvKausi::EITIEDOSSA);
    void kirjaaHuojennus();
    void tyhjennaHuojennus();
    void valmisteleTosite();

    // vahvistaEiVastaanotettu: edellinen yritys jäi vaille Verohallinnon vastausta
    // (OUTCOME_UNKNOWN_CONFIRM_REQUIRED) ja käyttäjä on todennut OmaVerosta, ettei
    // ilmoitusta vastaanotettu -> palvelimelle confirmNotReceived: true
    void ilmoitaJaTallenna(const QString korjaus = QString(), bool vahvistaEiVastaanotettu = false);
    void tositeTallennusVirhe(int virhe, const QString& koodi, const QVariant& vastaus);
    void tallenna();
    /**
     * @brief Tallentaa laskelman lähettämättä sitä Verohallintoon
     *
     * Jos kaudelta on jo lähetetty ilmoitus (asetaKorjattavat), tallennetaan
     * vain erotus kauden aiempiin tositteisiin, ettei alv kirjaudu kahdesti.
     */
    void tallennaLaskelma();
    void kirjaaVerot();

public:
    // Tosi, jos kirjaaVerot()/kirjaaHuojennus() on törmännyt puuttuvaan
    // roolitilin asetukseen (ks. vaaditaanRooliTili()). Kutsujan (esim.
    // AlvIlmoitusDialog::accept()) pitää tarkistaa tämä ja keskeyttää
    // tallennus, ei jatkaa puutteellisella kirjauksella.
    bool onkoRoolitiliVirheita() const { return roolitiliVirhe_; }
    // Palvelimen lokalisoima selitys onnistuneesta lähetyksestä (POST /vat
    // "notice"): käsittelyaika, kuittinumero. Tyhjä, jos palvelin ei antanut.
    QString ilmoituksenHuomautus() const { return huomautus_; }

protected:
    QString huomautus_;
    void yhdistaVirhe(KpKysely* kysely);
    void viennitSaapuu(QVariant* viennit);
    void haeHuojennusJosTarpeen();
    void laskeHuojennus(QVariant* viennit);
    void tallennusValmis();
    void ilmoitettu(QVariant* data);

    void haeKorjattavat();
    void korjattavaSaapuu(QVariant* data);
    void aloitaLaskenta();
    void muodostaErotus();

protected:
    void viimeistele();
    void viimeViimeistely();
    void hae();
    void lisaaKirjausVienti(TositeVienti vienti);

    void oikaiseBruttoKirjaukset();

    void kirjoitaOtsikot();
    void kirjoitaYhteenveto();
    void kirjoitaMaksutiedot();
    void kirjoitaIlmoitusTiedot();
    void kirjoitaErittely();
    void yvRivi(int koodi, const QString& selite, Euro euro);
    // Käännös raportin kielelle + " | " + suomenkielinen alkuteksti
    // (pelkkä suomi, kun raportin kieli on suomi tai käännös on sama)
    QString kaannaFi(const QString& teksti) const;
    QString kaksikielinen(const QString& kaannos, const QString& suomeksi) const;
    Euro kotimaanmyyntivero(int prosentinsadasosa);

    void tilaaNollausLista(const QDate& pvm, bool palautukset = false);
    void nollaaMaksuperusteisetErat(QVariant* variant, int tili);
    void nollaaMaksuperusteinenEra(QVariant* variant);

    void laskeMarginaaliVerotus(int kanta);
    void marginaaliRivi(const QString selite, int kanta, Euro summa);

    // Palauttaa asetuksissa nimenomaisesti valitun tilin (esim. "AlvVelkatili").
    // EI enää arvaa tiliä tililuettelon tilityypin perusteella, jos asetusta
    // ei ole annettu -- backend (pilvi) on ainoa totuuden lähde sille, mikä
    // tili mihin rooliin kuuluu, eikä asiakasohjelma saa päätellä sitä itse
    // tililuettelon tyyppimerkinnöistä (ne voivat olla epäluotettavia/eri
    // mieltä backendin kanssa). Jos asetusta ei ole annettu, emitoidaan
    // laskuVirhe() ja palautetaan 0 -- kutsuja jättää kirjauksen tekemättä
    // ja käyttöliittymä keskeyttää tallennuksen.
    int vaaditaanRooliTili(const QString& asetusavain, const QString& roolinNimi);

protected:
    QDate alkupvm_;
    QDate loppupvm_;
    QDate huojennusalku_;

    AlvTaulu taulu_;
    QMap<int,Euro> koodattu_;

    QHash<int,QPair<int,Euro>> maksuperusteiset_;
    QList<int> maksuperusteTositteet_;
    QList<QPair<int,Euro>> nollattavatErat_;
    QSet<int> nollatutErat_;
    int nollattavatHaut_ = 0;

    // (eraid, tili): tili on KOHDENTAMATONALVVELKA tai KOHDENTAMATONALVSAATAVA,
    // jolta erän saldo historiallisesti haetaan (ks. nollaaMaksuperusteinenEra).
    QQueue<QPair<int,int>> nollattavatMaksuperusteErat_;
    // Katkaisupäivä (esim. loppupvm_.addYears(-1)): erän saldo lasketaan
    // vain tähän päivään asti kirjatuista vienneistä, jotta laskelma antaa
    // saman tuloksen riippumatta siitä onko erä sittemmin nollattu.
    QDate nollausPvm_;

    bool roolitiliVirhe_ = false;

    // Arvonlisäveron avoin saldo: tilitystilien (maksettava / palautettava)
    // saldo kauden lopussa ilman tämän kauden alv-laskelmatositteita
    void haeAvoimet();
    void avoimetSaapuu(QVariant* data, int tili);
    void kirjoitaAvoinSaldo();
    int tilitysTili(bool palautus) const;
    QList<int> tilitysTilit() const;
    QMap<int,Euro> avoinAiempi_;
    QList<int> avoinHaettavat_;
    bool avoimetHaettu_ = false;
    bool avoinVirhe_ = false;     // jonkin tilin haku epäonnistui -> osio jätetään pois

    Euro maksettava_;

    Euro liikevaihto_;
    Euro verohuojennukseen_;
    int suhteutuskuukaudet_ = 12;
    Euro huojennus_;

    QList<RaporttiRivi> marginaaliRivit_;
    QVariantMap marginaaliAlijaamat_;

    Tosite* tosite_;
    AlvKausi::KaudenPituus pituus_;

    QList<int> korjattavat_;
    int korjattaviaHaettu_ = 0;
    QList<TositeVienti> korjattavatViennit_;
    Euro korjattavaMaksettava_;
    // Korjattavista viimeisin Verohallintoon lähetetty (suurin id) ja sen
    // ilmoittama kenttä 308 (senttiä): aiempien tositteiden summan on
    // vastattava tätä, muuten erotus vähentäisi jonkin laskelman kahdesti
    int viimeisinLahetettyId_ = 0;
    qlonglong viimeisinLahetetty308_ = 0;
    // Kirjanpidossa olevat korjattavat, jotka ovat kokonaisia laskelmia (ei erotus)
    int korjattavatKokonaiset_ = 0;
    // Kirjanpidossa olevat korjattavat: (tositeId, maksettava senttiä)
    QList<QPair<int,qlonglong>> korjattavienMaksettavat_;
    // Yhden aiemman tositteen kirjaus korjattaviin (ilman hakua)
    void kirjaaKorjattava(const QVariantMap& map);
    // Tyhjä, jos korjauksen voi tehdä; muuten käyttäjälle näytettävä syy
    QString korjauksenEste() const;
    // Viimeksi lähetetyn korjattavan koodit; koodatutSamat() vertaa laskelmaan
    QVariantMap viimeisinLahetetytKoodit_;
    bool koodatutSamat(const QVariantMap& koodit) const;


public:
    static bool debetistaKoodilla(int alvkoodi);

    friend class AlvLaskelmaTest;
};

#endif // ALVLASKELMA_H
