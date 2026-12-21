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
#ifndef VIENNITVIEW_H
#define VIENNITVIEW_H

#include <QTableView>

class Tosite;

/**
 * @brief Vientiruudukko kirjausnäkymässä
 */
class ViennitView : public QTableView
{
    Q_OBJECT
public:
    ViennitView(QWidget *parent = nullptr);
    ~ViennitView();

    void setTosite(Tosite* tosite);
    // Opens the same matching dialog as the row's reconciliation cell, for the
    // selected row (or the first row with an amount)
    void avaaTasmays();
    static QList<QPair<QString, QString>> tuoteKielet();
    // Product list (json "items") in a dialog with a display-language choice
    static void naytaTuotteet(QWidget* parent, const QVariantList& items);

public slots:
    void suodata(const QString& teksti);

protected:
    void seuraavaSarake();

    bool eventFilter(QObject *watched, QEvent *event) override;

    void keyPressEvent(QKeyEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    bool edit(const QModelIndex& index, EditTrigger trigger, QEvent* event) override;
    void tallennaRuudukko();
    void closeEditor(QWidget* editor, QAbstractItemDelegate::EndEditHint hint) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void scrollContentsBy(int dx, int dy) override;
    // Sarakkeet mahtuvat aina näkymään (ei vaakavierityspalkkia): täsmäytys
    // kapeana, selite venyy, muita kavennetaan suhteessa tarvittaessa
    void sovitaSarakkeet();
    int vahimmaisLeveys(int sarake) const;
    // Käyttäjän toivomat leveydet: sovitus lasketaan aina näistä, ei
    // edellisen sovituksen tuloksesta (muuten sarakkeet kapenevat kerta kerralta)
    QMap<int,int> toivottuLeveys_;
    bool sovitetaan_ = false;

    void naytaSelite(int rivi);
    void muokkaaTasmaysta(int rivi);
    void muokkaa(const QModelIndex& index);

private:
    QString suodinTeksti_;

    /**
     * @brief CSV-tuonnissa selitteeseen tallennettu "tositetunnus : selite" -etuliite
     *
     * Käytetään vain tuontirajojen (katkoviiva + ryhmänumero) piirtämiseen; jos
     * riviltä ei löydy tätä etuliitettä (tavallinen käsin kirjattu vienti), rivi
     * ei kuulu mihinkään ryhmään eikä sille piirretä rajaa.
     */
    QString tositetunnusEtuliite(int rivi) const;

    Tosite* tosite_ = nullptr;
};

#endif // VIENNITVIEW_H
