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

#ifndef ALVMAARITYS_H
#define ALVMAARITYS_H

#include <QDate>
#include <QEvent>
#include <QVariantMap>
#include <QHash>
#include <QByteArray>

class QLabel;

#include "../kitupiikkisivu.h"



class QPushButton;

namespace Ui {
class AlvSivu;
}


/**
 * @brief Arvonlisäveromääritysten sivu, jolla tehdään alv-tilitys
 */
class AlvSivu : public KitupiikkiSivu
{
    Q_OBJECT
public:
    AlvSivu();

    ~AlvSivu() override;

    void siirrySivulle() override;

    QString ohjeSivunNimi() override { return "alv";}

    // "09/2026", "Q3 2026", "2025" + aikaväli
    static QString kausiTeksti(const QDate& alku, const QDate& loppu);
    /**
     * @brief Varoittaa ennen tilikauden lukitsemista, jos tilikaudella on
     * ilmoittamattomia alv-kausia (lukitulle kaudelle ei voi kirjata laskelmaa)
     * @return true, jos lukitusta jatketaan
     */
    static bool lukitusAlvVaroitusHyvaksytty(QWidget* parent, const QDate& alku, const QDate& loppu);

protected:
    /** Yli kolmen rivin banneri käärityksi pystysuunnassa vierittyvään alueeseen */
    QWidget* rajaaKorkeus(QWidget* banneri);
    /** Verohallinnon tiedoista ilmoituksen PDF (veroCheck-sarakkeen napsautus) */
    void naytaVeronIlmoitusPdf(const QModelIndex& index);

public slots:
    void paivitaLoppu();
    void paivitaErapaiva();
    void ilmoita();
    void naytaIlmoitus();
    void poistaIlmoitus();
    void riviValittu();
    void laheteSahkoisesti();
    void paivitaKirjaamattomat();
    void aloitaKorjaus();
    void peruKorjaus();
    void paivitaPoikkeavat();
    void paivitaVeroRistiriidat();
    void tarkistaVerohallinnosta();
    /** Täsmäytyksen muuttamat ilmoitetut kaudet (GET /alv/korjausehdotukset) */
    void haeKorjausehdotukset();

protected:
    void changeEvent(QEvent *event) override;
    void paivitaKaudet();
    void kausiValittu();

    void pyydaYhteenvetoTiedot();
    void yhteenvetoTiedotSaapuu(QVariant* data);
    void yhteenvetoIlmoitus();

    void avaaIlmoitus(bool lahetys, const QString& korjausKoodi, int korvattavaTositeId);
    void poistaTosite(int tositeId);
    void kirjaaKirjaamaton(const QVariantMap& rivi);

    // Siirretty pois IlmoitinTuottaja-luokasta sen mukana, kun erillinen
    // "Näytä ilmoitinaineisto/Aloita korjaus" -nappi poistettiin -- tarkistus
    // itsessään on edelleen tarpeen sähköisen lähetyksen napin gatingissa.
    bool voikoMuodostaaIlmoituksen(const QVariantMap& map) const;

private:
    // Verohallinnon ilmoituksen PDF:t (avain: polku + kieli + vertailutulos);
    // samaa ilmoitusta ei haeta palvelimelta uudelleen jokaisella napsautuksella.
    QHash<QString, QByteArray> veroPdfMuisti_;
    Ui::AlvSivu *ui;
    QDate seuraavaAlkaa;
    QDate seuraavaLoppuu;
    bool alustaa_ = true;

    QVariantMap yhteenvetoIlmoitus_;
    QLabel* maaraajatLabel_ = nullptr;
    QWidget* kirjaamattomatBanneri_ = nullptr;
    // Lähetetyn kauden avaaminen korjattavaksi (POST/DELETE /alv/{id}/korjaus)
    QPushButton* aloitaKorjausNappi_ = nullptr;
    QPushButton* peruKorjausNappi_ = nullptr;
    // Kaudet, joiden kirjanpito on muuttunut ilmoituksen jälkeen
    QWidget* poikkeavatBanneri_ = nullptr;
    // Ilmoitukset, jotka eroavat Verohallinnon tiedoista (veroCheck mismatch)
    QWidget* veroRistiriidatBanneri_ = nullptr;
    // POST /alv/history/{filingId}/vero-check
    QPushButton* veroTarkistusNappi_ = nullptr;
    bool veroTarkistusKaynnissa_ = false;
    // laheteSahkoisesti(): kadonneen lähetyksen reaaliaikainen tarkistus tehty
    bool uudelleenlahetysTarkistettu_ = false;
    bool mallistaPaivitys_ = false;
    // Juuri tallennetun laskelman kausi: valitaan listasta, kun malli on
    // ladattu uudelleen (ettei alarivin napit kohdistu vanhaan riviin)
    QDate valittavaKausi_;
    void valitseTallennettu();
public:
    /** Korjausehdotusten banneri vastauksesta (erillisenä testattavaksi) */
    void naytaKorjausehdotukset(const QVariantList& kaudet, const QString& virhe = QString());
    QWidget* korjausehdotuksetBanneri() const { return korjausehdotuksetBanneri_; }
    /** "2026-06" tai "2026-06-01..2026-06-30" -> kuukausiavain DELETE-kutsuun */
    static QString korjausKuukausi(const QString& kausi);
    /** Yhden syyrivin teksti: pvm, alv-koodi, tili, debet/kredit */
    static QString korjausRiviTeksti(const QVariantMap& rivi);
private:
    QWidget* korjausehdotuksetBanneri_ = nullptr;
    int korjausHaku_ = 0;

};

#endif // ALVMAARITYS_H
