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
#ifndef VAKIOVIITEDLG_H
#define VAKIOVIITEDLG_H

#include <QDialog>

class VakioViiteModel;
class KpKysely;
class QComboBox;
class QDoubleSpinBox;
class QLabel;

namespace Ui {
class VakioViiteDlg;
}

class VakioViiteDlg : public QDialog
{
    Q_OBJECT

public:
    explicit VakioViiteDlg(VakioViiteModel* model, QWidget *parent = nullptr);
    ~VakioViiteDlg() override;

    void muokkaa(const QVariantMap& map);
    void uusi();

    void tarkasta();

    void accept() override;

protected:
    // Humble-object seam: the real implementation pops a QMessageBox, which
    // would hang a headless test waiting for a click that never comes. A
    // test subclass overrides this to record the call instead of showing UI.
    virtual void naytaVirhe(const QString& otsikko, const QString& viesti);

private:
    void tallennettu();
    void virheJalkeenNaytaVirhe(KpKysely* kysely);

    // Viitemaksun alv: oletuksena valitun tilin alv, käyttäjä voi muuttaa
    void luoAlvKentat();
    void asetaAlv(int koodi, double prosentti);
    void tililtaAlv();
    void paivitaProsenttiNakyvyys();

    VakioViiteModel* model_;
    QComboBox* alvCombo_ = nullptr;
    QDoubleSpinBox* alvSpin_ = nullptr;
    QLabel* alvProsenttiLabel_ = nullptr;

    Ui::VakioViiteDlg *ui;
};

#endif // VAKIOVIITEDLG_H
