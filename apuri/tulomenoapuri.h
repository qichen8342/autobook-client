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
#ifndef TULOMENOAPURI_H
#define TULOMENOAPURI_H

#include "apuriwidget.h"
#include "model/euro.h"
#include "model/eramap.h"

class QSortFilterProxyModel;
class ApuriRivit;
class KohdennusProxyModel;
class QCompleter;
class ApuriRivi;
class MaksutapaModel;

namespace Ui {
class TuloMenoApuri;
}

class TuloMenoApuri : public ApuriWidget
{
    Q_OBJECT    

public:
    TuloMenoApuri(QWidget *parent = nullptr, Tosite* tosite = nullptr);
    virtual ~TuloMenoApuri() override;

    void otaFokus() override;
    void tuo(QVariantMap map) override;

public slots:
    void salliMuokkaus(bool sallitaanko = true) override;
    void eiKirjausta();

protected slots:
    void lisaaRivi();
    void poistaRivi();

    void tiliMuuttui();
    void verolajiMuuttui();

    void pvmMuuttui(const QDate& pvm);
    void maaraMuuttui();
    void verotonMuuttui();
    void veroprossaMuuttui();
    void alvVahennettavaMuuttui();
    void seliteMuuttui();
    void maksutapaMuuttui();    
    void vastatiliMuuttui();
    void kohdennusMuuttui();
    void merkkausMuuttui();
    void jaksoAlkaaMuuttui();
    void paivitaJaksotusNakyvyys();
    void jaksoLoppuuMuuttui();
    void poistoAikaMuuttuu();
    void paivitaVeroFiltterit(const QDate& pvm, int verokoodi);

    void haeRivi(const QModelIndex& index);
    void haeKohdennukset();

    void kumppaniValittu(QVariantMap data);
    void kumppaniTiedot(QVariant* data);
    void eraValittu(EraMap era);

protected:
    void teeReset() override;
    bool teeTositteelle() override;

    void alusta(bool meno);
    int rivilla() const;
    ApuriRivi *rivi();

    void setAlvProssa(double prosentti);
    double alvProssa() const;

    void vastaSaldoSaapuu(QVariant* data);

    bool eventFilter(QObject *target, QEvent* event) override;

    // Kululasku: korvauksen saaja valitaan palkanlaskennan työntekijöistä
    // ja velka kirjataan tilille 2940 (velat työntekijöille). Tallennuksen
    // jälkeen kululasku rekisteröidään palkanlaskentaan työntekijälle.
    bool onKululasku();
    void haeTyontekijat();
    // Receipt routes (cloud payroll settings): picking one fills the expense account and VAT
    void haeKuittireitit();
    void kuittireittiValittu(int indeksi);
    void haeKululaskunTyontekija(int tositeId);
    void tyontekijaValittu();
    static void rekisteroiKululasku(int tositeId, const QString& tyontekijaId);
    static int kululaskuVelkaTili();
    void tunnistaKululaskunTilit();
    static QString kululaskuSelite(const QString& selite);

private:
    Ui::TuloMenoApuri *ui;
    ApuriRivit* rivit_;
    // "Rivi 1 / 2": shown above the expense fields when there are several rows,
    // so the amounts are not mistaken for the whole voucher total
    class QLabel* riviLabel_ = nullptr;
    void paivitaRiviLabel();

    bool menoa_ = false;
    bool tuonnissa_ = false;
    // "Ei kirjausta": kaikki viennit tilille 9999. teeTositteelle() rakentaa
    // viennit riveistä uudelleen (myös tallennettaessa), joten 9999 pitää
    // asettaa siellä, muuten tallennus palauttaa alkuperäiset tilit.
    bool eiKirjausta_ = false;
    bool aiempiMaksu_ = false;              // ostovelassa abkPriorPaid-rivi
    bool aiempiMaksuVaroitettu_ = false;

    QSortFilterProxyModel* veroFiltteri_;
    MaksutapaModel *maksutapaModel_;

    QString viimeMaksutapa_;
    QString arkistotunnus_;

    int vastatili_ = 0;    
    QDateTime vastatiliSaldoPaivitetty_;
    QMap<int,EraMap> valitutErat_;

    class QComboBox* tyontekijaCombo_ = nullptr;
    class QComboBox* reittiCombo_ = nullptr;
    // Row's products (imported items): click opens the translated list
    class QPushButton* tuotteetNappi_ = nullptr;
    class QLabel* tuotteetLabel_ = nullptr;
    void paivitaTuotteet(ApuriRivi* rivi);
    QString kululaskuTyontekijaId_;
    class QLabel* kululaskuTila_ = nullptr;
    class QTimer* tunnistusAjastin_ = nullptr;
    bool tunnistusAsettaa_ = false;
    int tunnistusKierros_ = 0;

};

#endif // TULOMENOAPURI_H
