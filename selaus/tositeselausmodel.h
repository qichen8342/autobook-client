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

#ifndef TOSITESELAUSMODEL_H
#define TOSITESELAUSMODEL_H

#include <QAbstractTableModel>
#include <QDate>
#include <QList>
#include <QSet>
#include <QSqlQuery>

class TositeSelausProxyModel;

#include "model/euro.h"

class SQLiteModel;

/**
 * @brief Yhden tositteen tiedot tositteiden selauksessa
 */
class TositeSelausRivi
{
public:
    TositeSelausRivi(const QVariantMap& data, bool samakausi = false);
    TositeSelausRivi(QSqlQuery& data, bool samakausi=false);
    QVariant data(int sarake, int role, int selaustila, bool alternateColor=false) const;

    QString getSarja() const { return sarja; }
    int getTyyppi() const { return tositeTyyppi; }
    QString getEtsi() const { return etsiTeksti;}
    bool getHuomio() const { return huomio;}
    int getTilioimatta() const { return tilioimatta;}

protected:

    int tositeId;
    int tila;
    QDate pvm;
    int tositeTyyppi;
    QString tositeTunniste;
    QString vertailuTunniste;

    QString otsikko;
    QString kumppani;
    Euro summa;

    bool liitteita;
    QString etsiTeksti;
    QString sarja;
    int tilioimatta = 0;
    bool sahkoposti = false;    // sähköpostilla saapunut lasku (oma kuvake)

    bool huomio;

    // Pilven koosteet (GET /tositteet): tuotteet ja täsmäytyksen tila
    QVariantList tuotteet;
    int tuotteitaYhteensa = 0;
    QString tasmaysTila;     // matched / partial / none / skipped
    int tasmattyja = 0;
    int tasmattavia = 0;
    int ohitettuja = 0;      // SM1: not reconciled
    int avoimia() const { return qMax(0, tasmattavia - tasmattyja); }
    // Täsmättäviä rivejä/ryhmiä on, mutta yhtään ei täsmätty (pilven tila
    // "none"/"unmatched" ja matchCounts.total > 0): näytetään punaisena
    bool eiTasmatty() const {
        return tasmattavia > 0 && tasmattyja == 0 &&
               (tasmaysTila == QLatin1String("none") || tasmaysTila == QLatin1String("unmatched"));
    }
    QVariantMap abkMerkinta;     // abkStatus / abkStatusReason (pilven kooste)
    int tarkistettavia = 0;      // reviewCount: tarkistettavien asiakirjojen määrä
    bool has9999Warning = false;    // account 9999 unbalanced (cloud: has9999Warning)
    bool hasBalanceWarning = false; // debit != credit in draft (cloud: hasBalanceWarning)
    bool hasTemporaryAccount = false; // at least one DT row (cloud: hasTemporaryAccount)
    bool hasElsewhereAccount = false; // at least one DX row (cloud: hasElsewhereAccount)
};

/**
 * @brief Tositteiden selauksen model
 */
class TositeSelausModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Sarake
    {
        TUNNISTE, PVM, TOSITETYYPPI, SUMMA, ASIAKASTOIMITTAJA, TUOTTEET, TASMAYS, OTSIKKO
    };

    enum
    {
        TositeIdRooli = Qt::UserRole,
        TositeTyyppiRooli = Qt::UserRole + 1,
        TositeSarjaRooli = Qt::UserRole + 6,
        TasmaysLuvutRooli = Qt::UserRole + 7,   // {open, matched, skipped, total} for the icon delegate
        TuotteitaRooli = Qt::UserRole + 8,      // product count, products column only
        AbkTilaRooli = Qt::UserRole + 9,        // review / not_booked text, drawn after the counts
        EtsiRooli = Qt::UserRole + 128

    };

    enum {
        SAAPUNEET = 1,
        LUONNOKSET = 2,
        KIRJANPIDOSSA = 3,
        POISTETUT = 4
    };

    TositeSelausModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex &parent) const;
    int columnCount(const QModelIndex &parent) const;

    QVariant headerData(int section, Qt::Orientation orientation, int role) const;
    QVariant data(const QModelIndex &index, int role) const;

    QList<int> tyyppiLista() const;
    QStringList sarjaLista() const;

    int tyyppi(int rivi) const { return rivit_.at(rivi).getTyyppi();}
    QString sarja(int rivi) const { return rivit_.at(rivi).getSarja();}
    QString etsiTeksti(int rivi) const { return rivit_.at(rivi).getEtsi();}
    bool huomio(int rivi) const { return rivit_.at(rivi).getHuomio() || rivit_.at(rivi).getTilioimatta();}

public slots:
    void lataa(const QDate& alkaa, const QDate& loppuu, int tila = KIRJANPIDOSSA);
    void tietoSaapuu(QVariant *var);
    void latausVirhe();

protected:
    void lataaSqlite(SQLiteModel* sqlite, const QDate& alkaa, const QDate& loppuu);

    QList<TositeSelausRivi> rivit_;

    QSet<int> kaytetytTyypit_;
    QSet<QString> kaytetytSarjat_;

    int tila_ = KIRJANPIDOSSA;
    bool samakausi_ = false;
    bool ladataan_ = false;

};

#endif // TOSITESELAUSMODEL_H
