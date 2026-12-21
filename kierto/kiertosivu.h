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
#ifndef KIERTOSIVU_H
#define KIERTOSIVU_H

#include "kitupiikkisivu.h"
#include "kirjaus/kirjaussivu.h"
#include <array>

class KiertoSelausModel;
class QSortFilterProxyModel;
class QComboBox;
class QCheckBox;
class KpDateEdit;
class QLabel;
class QLineEdit;

namespace Ui {
    class KiertoSivu;
}

class KiertoSivu : public KitupiikkiSivu
{
    Q_OBJECT
public:
    enum { TYOLISTA, KAIKKI};

    KiertoSivu(QWidget *parent = nullptr);
    ~KiertoSivu() override;

    void siirrySivulle() override;

    QString ohjeSivunNimi() override { return "kierto";}
signals:
    void tositeValittu(int id, QList<int> lista, KirjausSivu::Takaisinpaluu paluu);
protected:
    void changeEvent(QEvent* event) override;
private:
    void naytaTosite(const QModelIndex& index);
    void naytaTuotteet(const QModelIndex& index);
    void vaihdaTab(int tab);
    void paivitaTabTekstit();
    void naytaSuodatus(bool nayta);
    void siirraPvmVali(bool seuraava);
    void paivitaTilasto();

private:
    Ui::KiertoSivu* ui;
    KiertoSelausModel *model;

    // Kaikki-välilehden suodatus
    QSortFilterProxyModel* suodatin_ = nullptr;
    QComboBox* kasittelyCombo_ = nullptr;
    KpDateEdit* alkuEdit_ = nullptr;
    KpDateEdit* loppuEdit_ = nullptr;
    QLabel* viivaLabel_ = nullptr;
    QLineEdit* hakuEdit_ = nullptr;
    QWidget* tilastoWidget_ = nullptr;
    std::array<QLabel*, 5> tilastoKuvakkeet_{};
    std::array<QLabel*, 5> tilastoLuvut_{};
    class QPushButton* edellinenNappi_ = nullptr;
    class QPushButton* seuraavaNappi_ = nullptr;
    int tuotePyynto_ = 0;
};

#endif // KIERTOSIVU_H
