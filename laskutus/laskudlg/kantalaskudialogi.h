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
#ifndef KANTALASKUDIALOGI_H
#define KANTALASKUDIALOGI_H

#include <QDialog>
#include <QVariantMap>


#include "naytin/esikatseltava.h"

class Tosite;
class HuoneistoModel;
class QSortFilterProxyModel;

namespace Ui {
class LaskuDialogi;
}

class Lasku;
class KantaLaskuDialogi : public QDialog, public Esikatseltava
{
    Q_OBJECT
public:
    KantaLaskuDialogi(Tosite* tosite, QWidget* parent = nullptr);
    ~KantaLaskuDialogi() override;

    // Verkkolaskuosoitehaun tuloksista ne, joiden participant.bid on asiakkaan
    // Y-tunnus. vieraat: muiden yritysten tiedot / tunnuksen puuttuminen.
    static QVariantList tunnuksenOsoitteet(const QString& ytunnus, const QVariantList& lista,
                                           QStringList* vieraat = nullptr);

    QString asiakkaanAlvTunnus() const;
    int maksutapa() const;

    // Integraatiotestien suljettu verkkolaskukierros täyttää laskun suoraan
    Tosite* testiTosite() const { return tosite_; }

    void tulosta(QPagedPaintDevice* printer) const override;
    virtual QString otsikko() const override;


signals:
    void tallennettuValmiina();
    void alvTunnusVaihtui(const QString alvtunnus);

protected:
    Tosite* tosite() { return tosite_;}

    void teeConnectit();
    void alustaMaksutavat();

    void tositteelta();

    virtual void tositteelle();

    virtual void asiakasMuuttui();
    void taytaAsiakasTiedot(QVariant* data);
    void taytaAsiakasTiedotMapista(const QVariantMap& map);

    void paivitaLaskutustavat();
    void paivitaValvonnat();

    void laskutusTapaMuuttui();
    virtual void maksuTapaMuuttui();
    void valvontaMuuttui();
    void paivitaToistojakso();
    void paivitaViiteRivi();

    void laskeEraPaiva();
    void laskeMaksuaika();

    void naytaLoki();

    void naytaEsikatselu();
    virtual void tallenna(int tilaan) = 0;
    virtual bool tarkasta();

    void salliTallennus(bool sallinta);
    virtual QString ohje() { return "laskutus/luominen/"; }

    QDate paivamaara() const;
    void toimitusPaivaMuuttuu(const QDate &pvm);

    void kieliVaihtuu();

    void naytaLiite();
    void lisaaLiite();
    void poistaLiite();
    void paivitaLiiteNapit();

private:
    void alustaUi();
    void alustaToiminimiCombo();
    void alustaRivitTab();
    bool osoiteKunnossa();
    void lataaLoki();
    void verkkolaskuUrputus(const QString& viesti = QString());
    QString verkkolaskuOsoitePuuttuu(int finvoiceMoodi);
    void haeVerkkolaskuOsoite(const QString& ytunnus);
    void verkkolaskuOsoiteSaapui(const QString& ytunnus, const QVariantList& lista);
    // Hyväksytään vain tulokset, joiden Y-tunnus on asiakkaan oma
    void verkkolaskuTunnusTarkistus(const QString& ytunnus, const QVariantList& lista);
    bool verkkolaskuHakuVoimassa(const QString& ytunnus, int kierros) const;
    int verkkolaskuKierros_ = 0;
    QString verkkolaskuRistiriita_;
    void tallennaVerkkolaskuOsoite(int kumppaniId, const QString& ovt, const QString& operaattori);

    enum VerkkolaskuHaku { EI_HAETTU, HAETAAN, LOYTYI, EI_LOYTYNYT, EI_VALITTU, HAKU_EPAONNISTUI, EI_TASMAA };

protected:
    Ui::LaskuDialogi *ui;
    Tosite* tosite_;

    int asiakasId_ = 0;
    QVariantMap ladattuAsiakas_;

    bool paivitysKaynnissa_ = false;
    bool tositteeltaKaynnissa_ = false;
    bool tallennusSallittu_ = false;

    // Verkkolaskuosoitteen automaattihaku asiakkaalle, jolta osoite puuttuu
    VerkkolaskuHaku verkkolaskuHaku_ = EI_HAETTU;
    QString verkkolaskuHakuTunnus_;

    QSortFilterProxyModel* proxy_;


    static QRegularExpression emailRe__;

};


#endif // KANTALASKUDIALOGI_H
