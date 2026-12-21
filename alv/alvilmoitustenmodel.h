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

#ifndef ALVILMOITUSTENMODEL_H
#define ALVILMOITUSTENMODEL_H

#include <QDate>
#include <QAbstractTableModel>
#include <QList>
#include <QHash>

class VeroVarmenneTila;
class AlvKaudet;

#include "model/euro.h"

/**
 * @brief Tehtyjen arvonlisäilmoitusten model
 */
class AlvIlmoitustenModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Sarake
    {
        ALKAA, PAATTYY, ERAPVM, VERO, TILA, VEROTARKISTUS
    };
    enum
    {
        TositeIdRooli = Qt::UserRole,
        PaattyyRooli = Qt::UserRole + 1,
        EraPvmRooli = Qt::UserRole + 2,
        AlkaaRooli = Qt::UserRole + 3,
        MapRooli = Qt::UserRole + 4,
        LahetettyRooli = Qt::UserRole + 5,
        KorvattuRooli = Qt::UserRole + 6,
        /** Kauden viimeisin ilmoitus on avattu korjattavaksi (POST /alv/{id}/korjaus) */
        KorjattavanaRooli = Qt::UserRole + 7,
        /** Kirjanpito ei enää vastaa kauden viimeisintä ilmoitusta (palvelimen poikkeaa) */
        PoikkeaaRooli = Qt::UserRole + 8,
        /** Palvelimen Verohallinnon tietoihin tekemän vertailun tulos (/alv/history veroCheck) */
        VeroCheckRooli = Qt::UserRole + 9,
        /** /alv/history-rivin filingId (POST /alv/history/{filingId}/vero-check), 0 jos ei ole */
        FilingIdRooli = Qt::UserRole + 10
    };

    AlvIlmoitustenModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent=QModelIndex()) const;
    int columnCount(const QModelIndex &parent=QModelIndex()) const;

    QVariant headerData(int section, Qt::Orientation orientation, int role) const;
    QVariant data(const QModelIndex &index, int role) const;

    qlonglong marginaalialijaama(const QDate& paiva, int kanta) const;
    bool onkoIlmoitettu(const QDate& paiva) const;

    /**
     * @brief Onko päivän lukitseva alv-ilmoitus lähetetty sähköisesti Verohallintoon
     *
     * Lukitus (onkoIlmoitettu) seuraa kirjattua alv-tilitystä, ei sähköistä
     * lähetystä. Tällä erotellaan käyttäjälle näytettävät tekstit.
     */
    bool onkoLahetetty(const QDate& paiva) const;
    /**
     * @brief Lyhyt kuvaus päivän lukitsevasta alv-ilmoituksesta, tyhjä jos ei lukittu
     */
    QString lukitusTeksti(const QDate& paiva) const;
    /**
     * @brief Pidempi ohje päivän lukitsevasta alv-ilmoituksesta, tyhjä jos ei lukittu
     */
    QString lukitusOhje(const QDate& paiva) const;

    /**
     * @brief Kauden kaikki alv-tositteet (alkuperäinen ja korjaukset) vanhimmasta alkaen
     */
    QList<int> kaudenTositteet(const QDate& paattyy) const;

    QDate viimeinenIlmoitus() const;

    /**
     * @brief Alv-ilmoituksen eräpäivä
     * @param loppupaiva Verokauden viimeinen päivä
     * @return
     */
    QDate erapaiva(const QDate& loppupaiva) const;    

    AlvKaudet* kaudet() { return kaudet_;}
    VeroVarmenneTila* varmenneTila() { return varmenneTila_;}

    /**
     * @brief Verohallinnon hyväksymät, mutta kirjanpitoon kirjaamattomat ilmoitukset
     *
     * /alv/history-kyselyn rivit, joissa kind=="vat" ja booked==false: Verohallinto
     * on vastaanottanut ilmoituksen, mutta mikään paikallinen 9100-tosite ei
     * kanna sen kuittausta (esim. yhteys katkesi tallennuksen ja lähetyksen
     * välissä). Käytetään ALV-sivun varoitusbannerin rakentamiseen.
     */
    QVariantList kirjaamattomat() const { return kirjaamattomat_;}

    /**
     * @brief Ilmoitukset, joiden tiedot eroavat Verohallinnon tiedoista
     *
     * Voimassa olevat (ei korvatut) ilmoitukset, joiden veroCheck.status on
     * "mismatch". Rivit: id, alkaa, paattyy, message, tooltip (erot riveittäin).
     */
    QVariantList veroRistiriidat() const;
    /**
     * @brief Verohallinnon kausilistan kaudet (päättyy välillä alku..loppu),
     * joilta ilmoitus puuttuu eikä paikallista laskelmaa ole. Tilikauden
     * lukitseminen varoittaa näistä: lukitulle kaudelle ei voi enää kirjata
     * alv-laskelmaa.
     * @return kausien loppupäivät
     */
    QList<QDate> ilmoittamattomatKaudet(const QDate& alku, const QDate& loppu) const;
    /** Kausivertailun tulos (POST /alv/period/{pvm}/vero-check), AutoBookista lähettämätön kausi */
    void asetaKausiVeroCheck(const QDate& paattyy, const QVariantMap& check);

    /**
     * @brief Päivittää yhden ilmoituksen veroCheck-tuloksen ("Tarkista nyt" -vastaus)
     * @param filingId /alv/history-rivin filingId
     */
    void asetaVeroCheck(int filingId, const QVariantMap& check);

public slots:
    void lataa();
    void dataSaapuu(QVariant* data);
    void historiaSaapuu(QVariant* data);
    void kaudetPaivitetetty();

public:
    /**
     * @brief Kaudet, joiden kirjanpito on muuttunut ilmoituksen jälkeen
     * (esim. myöhässä tuotu lasku). Rivit: id, alkaa, paattyy, kentat, lahetetty.
     */
    QVariantList poikkeavat() const;
    /** Onko kaudelle (kausipaattyy) lähetetty jokin ilmoitus Verohallintoon */
    bool kaudellaLahetetty(const QDate& paattyy) const;
    /** Onko Verohallinnolla kauden ilmoitus (veroCheck sisältää Verohallinnon
     *  luvut), vaikka ilmoitusta ei olisi lähetetty AutoBookista (esim. OmaVero). */
    bool verollaIlmoitus(const QDate& paattyy) const;

signals:
    void kirjaamattomatPaivitetty();
    /** /alv/history saapui: veroCheck-tulokset (ja veroRistiriidat()) päivittyivät */
    void veroCheckPaivitetty();

protected:
    class AlvIlmoitusTieto {
    public:
        AlvIlmoitusTieto();
        AlvIlmoitusTieto(const QVariantMap& data);
        // Row for a period known only from the Tax Administration
        AlvIlmoitusTieto(const QDate& alkaa, const QDate& paattyy);

        int tositeId() const { return tositeId_;}
        QDate alkaa() const { return alkaa_;}
        QDate paattyy() const { return paattyy_;}
        Euro maksettava() const { return maksettava_;}
        QVariantMap marginaaliAliJaama() const { return marginaaliAliJaama_;}
        QDateTime ilmoitettu() const { return ilmoitettu_;}
        QDateTime apiPvm() const { return apiPvm_;}
        bool lahetetty() const { return !apiId_.isEmpty();}
        QString apiId() const { return apiId_;}
        bool korjaus() const { return korjaus_;}
        bool korjattavana() const { return korjattavana_;}
        bool poikkeaa() const { return poikkeaa_;}
        QStringList poikkeavatKentat() const { return poikkeavatKentat_;}

        QVariantMap map() const;

    protected:
        int tositeId_ = 0;
        QDate alkaa_;
        QDate paattyy_;
        Euro maksettava_;
        QVariantMap marginaaliAliJaama_;
        QDateTime ilmoitettu_;
        QString apiId_;
        QDateTime apiPvm_;
        bool korjaus_ = false;
        bool korjattavana_ = false;
        bool poikkeaa_ = false;
        QStringList poikkeavatKentat_;
    };

    int ilmoitusPaivalle(const QDate& paiva) const;
    /** Päivän kattavan kauden viimeisin (suurin tositeId) ilmoitus tai nullptr */
    const AlvIlmoitusTieto* viimeisinPaivalle(const QDate& paiva) const;

    /**
     * @brief Tälle riville tehty myöhempi korjaus (suurin tositeId, korjaus_==true),
     * tai nullptr jos tätä riviä ei ole korvattu.
     */
    // "Alkuperäinen ilmoitus" / "Korjaus N (erotus)", kun kaudella on useampi ilmoitus
    QString versioTeksti(const AlvIlmoitusTieto& tieto) const;
    static QString aikaleima(const QDateTime& aika);
    const AlvIlmoitusTieto* korvaavaKorjaus(const AlvIlmoitusTieto& tieto) const;
    /** Rivin veroCheck-kartta; tyhjä = ei vielä tarkistettu tai ei historiassa */
    QVariantMap veroCheck(const AlvIlmoitusTieto& tieto) const;
    static QString veroCheckTyokaluvihje(const QVariantMap& check);

protected:
    QList<AlvIlmoitusTieto> ilmoitukset_;
    // Periods the Tax Administration has a return for, but with no AutoBook
    // calculation (filed elsewhere, e.g. OmaVero): shown as extra rows only.
    QList<AlvIlmoitusTieto> vainVerolla_;
    // Display order: >= 0 index into ilmoitukset_, < 0 = -(i+1) into vainVerolla_
    QList<int> rivit_;
    void rakennaRivit();
    const AlvIlmoitusTieto& rivinTieto(int rivi) const;
    bool vainVerollaRivi(int rivi) const { return rivit_.value(rivi) < 0; }
    QVariantList kirjaamattomat_;
    // /alv/history-rivien veroCheck kuittaustunnuksen (apiid) ja kauden
    // päättymispäivän mukaan (jälkimmäinen varalla, jos apiid puuttuu)
    QHash<QString, QVariantMap> veroCheckApiId_;
    // veroCheckApiId_/filingIdApiId_-avain: kuittaus + kauden loppupäivä
    static QString veroCheckAvain(const QString& apiid, const QDate& paattyy);
    QHash<QDate, QVariantMap> veroCheckKausi_;
    // Lähetetyn ilmoituksen (submitted) filingId kuittaustunnuksen mukaan
    QHash<QString, int> filingIdApiId_;

    VeroVarmenneTila* varmenneTila_;
    AlvKaudet* kaudet_;

};

#endif // ALVILMOITUSTENMODEL_H
