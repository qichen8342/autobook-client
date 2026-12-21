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

#ifndef ALVILMOITUSDIALOG_H
#define ALVILMOITUSDIALOG_H

#include <QDialog>
#include <QEvent>
#include "raportti/raportinkirjoittaja.h"

#include <functional>

class QLineEdit;

class AlvLaskelma;

namespace Ui {
class AlvIlmoitusDialog;
}

/**
 * @brief Arvonlisäilmoituksen tekemisen dialogi
 *
 * Näyttäää esikatselun valitun kauden alv-ilmoituksesta ja tekee alv-kirjaukset jos dialogi hyväksytään.
 *
 * Käytetään AlvIlmoitusDialogi::teeAlvIlmoitus() -funktiolla
 */
class AlvIlmoitusDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AlvIlmoitusDialog(QWidget *parent = nullptr);
    ~AlvIlmoitusDialog();

public:
    void accept() override;
    void reject() override;

    /**
     * @brief Lähetetäänkö ilmoitus verottajalle (ALV-sivun "Lähetä sähköisesti")
     * @param korjausKoodi Korvaavan ilmoituksen korjauksen syy (CLC/LGL/TXA/LAW),
     *        tyhjä uudelle ilmoitukselle
     */
    void asetaLahetys(bool lahetys, const QString& korjausKoodi);

    /**
     * @brief Täyttää veroilmoituksen yhteyshenkilön ja puhelinnumeron
     *
     * Vain tyhjät kentät täytetään (puhelin "+358" lasketaan tyhjäksi), järjestys:
     * 1) Asetukset > Verot (VeroYhteysHenkilo / VeroYhteysPuhelin)
     * 2) Asetukset > Yhteystiedot -sivun puhelinnumero
     * 3) pilven oletusyhteystieto GET /alv/default-contact (viimeksi ilmoittanut,
     *    valtuutuslomake, kirjautunut käyttäjä) -- jos palvelin tukee
     * Muuten puhelimeksi jää "+358". @param muuttui kutsutaan täytön jälkeen.
     */
    static void taytaYhteystiedot(QLineEdit* nimi, QLineEdit* puhelin, std::function<void()> muuttui);

private:

    Ui::AlvIlmoitusDialog *ui;
    bool lahetys_ = false;
    QString korjausKoodi_;
    RaportinKirjoittaja *kirjoittaja;

    /**
     * @brief Kirjoittaa raporttiin väliotsikon
     * @param teksti
     */
    void otsikko(const QString& teksti);
    /**
     * @brief Kirjoittaa raporttiin tietorivin
     * @param nimike
     * @param senttia
     */
    void luku(const QString& nimike, qlonglong senttia, bool viiva = false);


    void tarkastaKelpo();
    void paivitaHuojennus();
    void sovitaNaytolle();

    void ilmoitusVirhe(const QString& koodi, const QString& viesti);
    void tallennusVirhe(const QString& koodi);

public slots:
    void naytaLaskelma(RaportinKirjoittaja rk);

protected:
    void changeEvent(QEvent *event) override;
    void laskemaTallennettu();
    AlvLaskelma *laskelma_;

private:
    void paivitaKorjausSyyt();
    void paivitaIlmoitusSaatavuus(bool ilmoitusKaytossa);
    // Laskelman esikatselu Chromiumilla (WebEngine) kuten muut raportit;
    // luodaan ensimmäisellä naytaLaskelma()-kutsulla ilmoitusBrowserin tilalle
    QWidget* esikatselu_ = nullptr;
    QWidget* esikatselu() const;
};

#endif // ALVILMOITUSDIALOG_H
