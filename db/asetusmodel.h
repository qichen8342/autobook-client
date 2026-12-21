/*
   Copyright (C) 2017 Arto Hyvättinen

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

#ifndef ASETUSMODEL_H
#define ASETUSMODEL_H

#include <QObject>
#include <QHash>
#include <QDateTime>
#include <QVariant>
#include <QColor>
#include <functional>

/**
 * @brief Asetusten käsittely
 *
 * Asetukset tallennetaan välittömästi tietokantaan
 * Yleisimmille tietotyypeille on valmiiksi muunnosfunktiot
 *
 * Tyhjä arvo (tai nolla) tarkoittaa, että kyseinen asetus poistetaan
 *
 */
class AsetusModel : public QObject
{
    Q_OBJECT
public:
    explicit AsetusModel(QObject *parent);

    enum Asetukset {
        AlvVelvollinen /** AlvVelvollinen - Maksaa arvonlisäveroa */,
        EriSarjaan /** Tositteet numeroidaan sarjoittain */,
        KateisSarjaan /** Käteistositteet omaan sarjaansa */,
        OrganisaatioNimi /** Oman organisaation nimi */,
        Katuosoite /** Oma katuosoite */,
        Postinumero /** Oma postinumero */,
        Kaupunki /** Oma postitoimipaikka */,
        Aputoiminimi /** Laskulle tulostuva aputoiminimi */,
        Logonsijainti /** Logon sijainti */,
        LaskuIkkunaKorkeus,
        Puhelin,
        Email,
        Kotisivu,
        Kotipaikka,
        Ytunnus,
        LaskuIbanit,
        LaskuRF,
        LaskuQR,
        LaskuViivakoodi,
        LaskuVirtuaaliviivakoodi,
        LaskuTilisiirto,
        LaskuKateistili,
        LaskuEnnakkosaatavaTili,
        LaskuSaatavaTili,
        EnnakkoAlvTili,        
        LaskuMaksuaika,
        EmailSaate,
        LaskuPeruskorko,
        LaskuEnnakkoTili,
        UID,
        Muistiinpanot,
        AlvKausi,
        ArkistoRaportit,
        Muoto,
        Laajuus,
        Tositesarjat,
        Tilikartta,
        SmtpServer,
        SmtpPort,
        SmtpUser,
        SmtpPassword,
        EmailNimi,
        EmailOsoite,
        EmailKopio,
        EmailSSL,
        EmailMuoto,
        TilinpaatosValinnat,
        TilinpaatosKieli,
        VeroYhteysPuhelin,
        VeroYhteysHenkilo,
        Palkkatilit,
        OvtTunnnus,
        Operaattori,
        TilikarttaPvm,
        VakioTilikartta,
        FinvoiceKaytossa,
        VeroTuloViite,
        PalkkaFiTilit,
        Piilotilit,
        Suosikkitilit,
        Naytetaantilit,
        Laajuudet,
        OletusMenotili,
        LaskuRiviTyyppi,
        OletusMyyntitili,
        VariKehys,
        VariVarjo,
        LaskuKorttitili,
        LaskuLisatiedot,
        Toiminimet,
        TilitietoMaksuHyvaksytty,
        AvausKuukausittain,
        TilinAvausPvm,
        MaventaAutentikointiTila,
        VeroOmaViite,
        OhitaAlvLukko,
        AlvAlkaa,
        NaytaTilinpaatoksenLaatimisPvm,
        NaytaLaskunTulostusPvm,
        LaskuModerniUlkoasu
    };


    /**
     * @brief Palauttaa asetuksen annetulla avaimella
     * @param avain Haettava avain
     * @return asetus, tai String() jos asetusta ei ole
     */
    QString asetus(const QString& avain, const QString oletus = QString()) const;
    QString asetus(int avain, const QString& oletus = QString()) const;

    void aseta(const QString& avain, const QString& arvo);
    // Palauttaa tallennuskyselyn, jotta kutsuja voi odottaa palvelimen
    // vastausta. ilmoitaVirhe=false: kutsuja näyttää virheen itse, eikä
    // tallennusVirhe()-signaalia lähetetä (ei kahta ilmoitusta).
    class KpKysely* aseta(const QVariantMap& map, bool ilmoitaVirhe = true);

    void aseta(int tunnus, const QString& arvo);
    /**
     * @brief Poistaa asetuksen annetulla avaimella
     * @param avain
     */
    void poista(const QString& avain);
    void poista(int tunnus);

    QDate pvm(const QString& avain, const QDate oletus = QDate()) const;
    QDate pvm(int tunnus, const QDate& oletus = QDate()) const;

    void aseta(const QString &avain, const QDate& pvm);

    bool onko(const QString& avain) const;
    bool onko(int tunnus) const;
    void aseta(const QString& avain, bool totuusarvo);

    void asetaVar(const QString& avain, const QVariant& arvo);

    QStringList lista(const QString& avain) const;
    void aseta(const QString& avain, const QStringList& arvo);

    int luku(const QString& avain, int oletusarvo = 0) const;
    int luku(int tunnus, int oletusarvo = 0) const;

    QColor vari(int tunnus, const QColor oletus = QColor(Qt::darkGray));

    qulonglong isoluku(const QString &avain, qulonglong oletusarvo = 0) const;
    void aseta(const QString &avain, int luku);
    void aseta(int tunnus, int luku);
    void aseta(const QString& avain, qulonglong luku);

    /**
     * @brief Palauttaa listan avaimista, jotka alkavat annetulla alulla
     * @param avaimenAlku Teksti, jolla haettavat avaimet alkavat, tyhjä hakee kaikki
     * @return
     */
    QStringList avaimet(const QString& avaimenAlku = QString()) const;

    QStringList kielet() const;
    QString kieli(const QString& lyhenne) const;

    void lataa(const QVariantMap &lista);
    void tyhjenna() { asetukset_.clear(); }
    // Palvelimen jo tallentamat arvot välimuistiin ilman uutta tallennusta
    void paivitaValimuisti(const QVariantMap& arvot);

    /**
     * @brief Hakee asetukset palvelimelta (GET /asetukset) ja päivittää välimuistin.
     * Toisella koneella tehdyt muutokset näkyvät ilman uudelleenkirjautumista.
     * valmis(onnistui, muuttui): kutsutaan konteksti-olion eläessä. Jos palvelin
     * ei tue hakua, välimuisti pysyy ennallaan (onnistui=false).
     */
    void haePalvelimelta(QObject* konteksti, std::function<void(bool onnistui, bool muuttui)> valmis);

    /**
     * @brief Pilkuilla eroteltu luettelo (esim. suosikkitilit): yhdistetään omat
     * muutokset (pohja -> uusi) palvelimen tuoreimpaan arvoon, ettei toisen
     * koneen samanaikainen muutos katoa.
     */
    void asetaLuetteloYhdistaen(const QString& avain, const QString& pohja, const QString& uusi);

    /**
     * @brief Koko arvona tallennettava asetus (esim. toiminimet JSON): tallennetaan
     * vain, jos palvelimen arvo on yhä pohja. Muuten välimuistiin päivitetään
     * palvelimen arvo, mitään ei tallenneta ja kutsutaan ristiriita(palvelimella).
     */
    void asetaTarkistaen(const QString& avain, const QString& pohja, const QString& uusi,
                         QObject* konteksti, std::function<void(const QString& palvelimella)> ristiriita);

    // Ilmoitus: toinen kone muutti saman asetuksen, omaa muutosta ei tallennettu
    static void naytaRistiriita(const QString& mika);
    static QString avain(int tunnus) { return avaimet__.at(tunnus); }

    // Yhdistämisen logiikka erikseen testattavaksi
    static QString yhdistaLuettelo(const QString& pohja, const QString& omat, const QString& palvelimella);

    QString nimi() const { return asetus(AsetusModel::OrganisaatioNimi);}
    QString ytunnus() const { return asetus(AsetusModel::Ytunnus);}
    QString uid() const { return asetus(AsetusModel::UID);}

signals:
    void asetusMuuttui();
    void tallennusVirhe(int koodi, const QString& selitys);


protected:
    // Split out of aseta(QString,QString) so a test can exercise the failed-
    // save path directly with a fake KpKysely instead of a real network
    // request.
    // Epäonnistunut tallennus palauttaa paikallisen välimuistin arvot
    // (ennen), jos niitä ei ole sillä välin muutettu uudelleen (asetettu).
    void virheJalkeenTallennus(class KpKysely* kysely, const QString& avain,
                               const QVariantMap& ennen = QVariantMap(),
                               const QVariantMap& asetettu = QVariantMap(),
                               bool ilmoitaVirhe = true);

    QHash<QString,QString> asetukset_;

    // Kirjoitusten järjestysnumerot: GET /asetukset -vastaus ei saa palauttaa
    // välimuistiin arvoa avaimelle, johon on kirjoitettu haun alkamisen jälkeen
    // (vanha vastaus kumoaisi onnistuneen tallennuksen).
    quint64 kirjoitusSarja_ = 0;
    QHash<QString, quint64> viimeKirjoitus_;
    void merkitseKirjoitus(const QStringList& avaimet);

    static std::map<int,QString> avaimet__;


};

#endif // ASETUSMODEL_H
