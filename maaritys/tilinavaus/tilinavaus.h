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

#ifndef TILINAVAUS_H
#define TILINAVAUS_H

#include <QWidget>
#include <QDate>

#include "ui_tilinavaus.h"
#include "../maarityswidget.h"

class QSortFilterProxyModel;
class QDateEdit;
class QLabel;
class QTabWidget;
class TilinAvausView;

/**
 * @brief Määritywidget kirjanpidon tilinavauksen kirjaamiseen
 *
 * Näyttää taulukon, johon voi tilien kohdalle kirjata avaavat summat
 * edellisestä tilinpäätöksestä
 *
 */
class Tilinavaus : public MaaritysWidget
{
    Q_OBJECT
public:
    explicit Tilinavaus(QWidget *parent = nullptr);
    ~Tilinavaus() override;

signals:

public slots:
    void hlostoMuutos();
    void naytaPiilotetut(bool naytetaanko);
    void naytaVainKirjaukset(bool naytetaanko);
    void erittely(const QModelIndex& index);

    void info(qlonglong vastaavaa, qlonglong vastattavaa, qlonglong tulos);
    void siirry(const QString& minne);
    void saldoTabVaihtui(int index);
    void siirtosaldoPvmMuuttui(const QDate& pvm);

    void tuoTiedostosta();

public:
    bool nollaa() override;
    bool tallenna() override;
    bool onkoMuokattu() override;

    QString ohjesivu() override { return "maaritykset/tilinavaus";}

protected:
    // ★ 新增：响应语言切换，触发 retranslateUi 与模型刷新
    void changeEvent(QEvent* e) override;

private:
    TilinAvausView* nykyinenView() const;
    TilinavausModel* nykyinenModel() const;
    QDate nykyinenPvm() const;
    QDate siirtosaldoKirjausPvm() const;
    QDate siirtosaldoKuukausiPvm(const QDate& kirjausPvm) const;
    QDate siirtosaldoVarhaisinKuukausi() const;
    void paivitaPvmKentta();
    void tallennaSiirtoLukitus();
    QDate lukitusIlmanSiirtoa() const;
    void paivitaNykyinenInfo();
    void yhdistaView(TilinAvausView* view);

    Ui::Tilinavaus *ui;
    QTabWidget* saldoTabs_ = nullptr;
    TilinAvausView* siirtosaldoView_ = nullptr;
    QLabel* pvmLabel_ = nullptr;
    QDateEdit* pvmEdit_ = nullptr;
    class QCheckBox* lukitusCheck_ = nullptr;
    class QPushButton* nollausNappi_ = nullptr;
    void aloitaSiirtoAlusta();
    class KuukausiValitsin* kuukausiValitsin_ = nullptr;
    bool paivitetaanPvmKenttaa_ = false;
    bool siirtosaldoPvmMuokattu_ = false;
    bool lukitusMuokattu_ = false;
};

#endif // TILINAVAUS_H
