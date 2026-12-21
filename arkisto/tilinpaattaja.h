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

#ifndef TILINPAATTAJA_H
#define TILINPAATTAJA_H

#include <QDialog>
#include <QEvent>

#include "db/tilikausi.h"

namespace Ui {
class TilinPaattaja;
}

class ArkistoSivu;

/**
 * @brief Tilinpäätösdialogi
 *
 * Poistojen tekeminen, tilikauden lukitseminen, tilinpäätöksen muokkaaminen,
 * esikatselu/tulostaminen ja lopulta vahvistaminen
 *
 */
class TilinPaattaja : public QDialog
{
    Q_OBJECT

public:
    explicit TilinPaattaja(Tilikausi kausi, ArkistoSivu* arkisto, QWidget *parent = nullptr);
    ~TilinPaattaja();

public slots:
    void paivitaDialogi();
    // Vain käännettävät tekstit; ei palvelinpyyntöjä (kielen vaihto)
    void paivitaTekstit();
    // Tilakatsaus: poistot, varastonmuutos ja tuloksen siirto taseeseen
    void haeTilannetiedot();
    void naytaTilannetiedot();
    QList<class QLabel*> vaiheet() const;
    void tasaaSarakkeet();

private slots:
    void lukitse();
public:
    /** Tila-ryhmän keskeneräiset kirjaukset tekstinä (lukitsemisen varmistus) */
    QStringList keskeneraiset() const;
private slots:
    void teePoistot();
    void teeJaksotukset();
    void kirjaaTulovero();
    void muokkaa();
    void esikatsele();
    void mappi();
    void vahvista();
    void paataYksityisTilit();
    void lataaVuodenRaportit();

protected slots:
    void changeEvent(QEvent *event) override;
    void dataSaapuu(QVariant* data);

signals:
    void lukittu(Tilikausi kausi);
    void vahvistettu();

private:
    Tilikausi tilikausi;
    ArkistoSivu *arkistosivu;
    Ui::TilinPaattaja *ui;
    QVariantMap data_;
    class KieliCombo* raporttiKieli_ = nullptr;
    bool tilinpaatosOlemassa_ = false;
    class QGroupBox* tilaRyhma_ = nullptr;
    class QLabel* poistoLabel_ = nullptr;
    class QLabel* jaksoLabel_ = nullptr;
    class QLabel* veroLabel_ = nullptr;
    class QLabel* jaksoTila_ = nullptr;
    class QLabel* veroTila_ = nullptr;
    class QLabel* tulosLabel_ = nullptr;
    class QLabel* poistoTila_ = nullptr;
    class QLabel* varastoLabel_ = nullptr;
    class QLabel* varastoTila_ = nullptr;
    class QLabel* tulosTila_ = nullptr;
    QVariantMap saldot_;
    QVariantMap seuraavaSaldot_;
    // Tilan haun virheet (näytetään ja huomioidaan lukitsemisessa)
    bool dataVirhe_ = false;        // /tilikaudet
    bool saldoVirhe_ = false;       // /saldot tilikauden lopussa
    bool seuraavaVirhe_ = false;    // /saldot seuraavan kauden alussa
    class QLabel* jaksoOhje_ = nullptr;
};

#endif // TILINPAATTAJA_H
