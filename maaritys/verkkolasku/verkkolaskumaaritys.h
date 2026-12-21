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
#ifndef VERKKOLASKUMAARITYS_H
#define VERKKOLASKUMAARITYS_H

#include "../maarityswidget.h"
#include <QVariant>

class QLabel;
class QLineEdit;
class QCheckBox;
class QPushButton;
class QPlainTextEdit;
class QGroupBox;

/**
 * @brief Verkkolaskutuksen (Maventa) käyttöönotto
 *
 * Operaattori on aina Maventa. Sivu ei kysy osoitetta eikä operaattoria,
 * vaan näyttää palvelimen <finvoice>/onboarding/<cloudId> -tilakoneen:
 * tarkistus, uuden tilin avaaminen, olemassa olevan Maventa-tilin
 * liittäminen tai vanhan osoitteen siirto Maventaan. Palvelin kutsuu
 * Maventan rajapintaa ja palauttaa tekstit valmiiksi käännettyinä.
 */
class VerkkolaskuMaaritys : public MaaritysWidget
{
    Q_OBJECT
public:

    enum {
        EIKAYTOSSA = 0,
        PAIKALLINEN = 1,
        MAVENTA = 2
    };

    VerkkolaskuMaaritys();
    ~VerkkolaskuMaaritys() override;

    bool tallenna() override;
    bool nollaa() override;
    bool onkoMuokattu() override;

protected:
    void changeEvent(QEvent* event) override;

private:
    void paivitaTekstit();
    QString onboardingOsoite(const QString& toiminto = QString()) const;
    void hae();
    void kutsu(const QString& toiminto, bool tarvitseeSahkopostin, bool vahvistus);
    void tilaSaapui(QVariant* data);
    void virhe(int koodi, const QString& selitys, const QVariant& vastaus);
    void naytaTila();
    void tallennaTila();
    void naytaIrtisanominen();
    QString irtisanomisosoite() const;

    QLabel* otsikko_;
    QLabel* viesti_;
    QLabel* seuraava_;
    QLabel* ovtLabel_;
    QLineEdit* ovtEdit_;
    QLabel* operaattoriLabel_;
    QLineEdit* operaattoriEdit_;
    QLabel* testiLabel_;
    QLabel* virheLabel_;
    QLabel* edellytysLabel_;
    QLabel* sahkopostiLabel_;
    QLabel* spostiVihje_;
    QLineEdit* sahkoposti_;
    QPushButton* tarkistaNappi_;
    QPushButton* avaaNappi_;
    QPushButton* liitaNappi_;
    QPushButton* siirraNappi_;
    QPushButton* paivitaNappi_;
    QPushButton* tunnistaNappi_;
    QGroupBox* siirtoGroup_;
    QLabel* tuplaLabel_;
    QLabel* vastaanottajaLabel_;
    QLabel* aiheLabel_;
    QLineEdit* aiheEdit_;
    QPushButton* kopioiAiheNappi_;
    QPlainTextEdit* runkoEdit_;
    QPushButton* kopioiRunkoNappi_;
    QPushButton* mailtoNappi_;
    QLabel* viiteLabel_;
    QPlainTextEdit* viiteEdit_;
    QCheckBox* suosiCheck_;

    class QLabel* verkotLabel_ = nullptr;    // vastaanottoverkkojen tila

    // Verkkolaskujen hälytysrajat
    void haeHalytykset();
    void tallennaHalytykset();
    QVariantMap halytysMuutokset() const;
    void naytaHalytykset(const QVariantMap& data);
    void palautaHalytysOletukset();
    class QPushButton* halytysOletusNappi_ = nullptr;
    class QPushButton* takeoverNappi_ = nullptr;
    class QPushButton* pyydaSiirtoNappi_ = nullptr;
    QVariantMap halytykset_;    // palvelimelta ladatut arvot (tyhjä = ei ladattu)
    class QGroupBox* halytysGroup_ = nullptr;
    class QSpinBox* halytysMaxSpin_ = nullptr;
    class QSpinBox* halytysKerroinSpin_ = nullptr;
    class QSpinBox* halytysVirheSpin_ = nullptr;
    class QLineEdit* halytysEmail_ = nullptr;
    class QLabel* halytysMaxLabel_ = nullptr;
    class QLabel* halytysKerroinLabel_ = nullptr;
    class QLabel* halytysVirheLabel_ = nullptr;
    class QLabel* halytysEmailLabel_ = nullptr;
    class QLabel* halytysVihje_ = nullptr;

    QVariantMap tila_;
    bool odottaa_ = false;
};

#endif // VERKKOLASKUMAARITYS_H
