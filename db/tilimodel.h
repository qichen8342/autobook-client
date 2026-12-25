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

#ifndef TILIMODEL_H
#define TILIMODEL_H

#include <QAbstractTableModel>
#include <QSqlDatabase>
#include <QList>
#include <QSet>
#include <QString>

#include "db/tili.h"

// 前置声明，cpp 里包含实际头文件：kieli/kielet.h 与 tilikartta.h
class Tilikartta;

/**
 * @brief Tilit
 *
 * Tilien tiedot
 *
 * ✅ 本头文件已为“多语言显示科目名”准备：
 *   - 新增 onLanguageChanged 插槽：语言变更时 reset model。
 *   - 新增 localizedNameFor()/localizedNimi()：供 cpp 在 data() 里取当前语言名称。
 */
class TiliModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Sarake
    {
        NRONIMI, NUMERO, NIMI, TYYPPI, ALV, SALDO
    };

    enum
    {
        NroRooli = Qt::UserRole + 2,
        NimiRooli = Qt::UserRole + 3,
        NroNimiRooli = Qt::UserRole + 4,
        OtsikkotasoRooli = Qt::UserRole + 5,
        TyyppiRooli = Qt::UserRole + 6,
        TilaRooli = Qt::UserRole + 8,
        OhjeRooli = Qt::UserRole + 9,
        LajitteluRooli = Qt::UserRole + 10,
        SaldoRooli = Qt::UserRole + 12,
        TilaValintaRooli = Qt::UserRole + 13
    };

    TiliModel(QObject *parent = nullptr);
    ~TiliModel() override;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent) const override;

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    QVariant data(const QModelIndex &index, int role) const override;

    Tili* lisaaTili(int numero, int otsikkotaso);
    void tallenna(Tili *tili);

    void poistaRivi( int riviIndeksi );

    Tili *tili(const QString& tilinumero) const;

    Tili *tili(int numero) const;
    Tili tiliIndeksilla(int i) const { return *tiliLista_.at(i); }
    Tili *tiliPIndeksilla(int i) const { return tiliLista_.at(i);}

    Tili tiliNumerolla(int numero, int otsikkotaso = 0) const;
    Tili tiliIbanilla(const QString& iban) const;

    // 原有：返回固化名称（仍保留做兜底）
    QString nimi(int numero) const;

    // 新增：按“当前语言”返回名称（在 cpp 里调用 Tilikartta::nimiFor）
    QString localizedNimi(int numero) const;

    /**
     * @brief Palauttaa ensimmäisen halutun tyyppisen tilin
     * @param luonne
     * @return
     */
    Tili tiliTyypilla(TiliLaji::TiliLuonne tyyppi) const;
    Tili tiliTyypilla(const QString& tyyppikoodi) const;

    /**
     * @brief "Ei kirjausta / muualla kirjattu" -tili: tilikartan DX-tyyppinen tili.
     * 0 jos tilikartassa ei ole DX-tiliä (sama sääntö kuin taustalla).
     */
    int eiKirjaustaTili() const;

    void lataa(QVariantList lista);

    void asetaSuosio(int tili, Tili::TiliTila tila);

    void paivitaTilat();

    double saldo(int tilinumero) { return saldot_.value(tilinumero);}

public slots:
    void haeSaldot();

private slots:
    void saldotSaapuu(QVariant* saldot);

    // ✅ 新增：语言切换时重置模型（在 cpp 构造函数里 connect）
    void onLanguageChanged(const QString& /*lang*/);

protected:
    void tyhjenna();

    // Overridable so a test can verify the poistaRivi()/tallenna() failure
    // path without a real QMessageBox blocking on a click that never comes.
    virtual void naytaVirhe(const QString& otsikko, const QString& viesti);

    // Split out of poistaRivi() so a test can exercise the failure path
    // directly with a fake KpKysely instead of a real network request.
    void virheJalkeenPoisto(class KpKysely* kysely, const QString& tilinNimi);

    // 辅助：给 data() 用，取“当前语言”的显示名，取不到则回退固化名
    QString localizedNameFor(const Tili* t) const;

protected:
    QList<Tili*> tiliLista_;
    QHash<int,Tili*> nroHash_;

    QString muoto_;
    QSet<int> piilotetut_;
    QSet<int> suosikit_;
    QSet<int> naytettavat_;
    QHash<int,double> saldot_;
};

#endif // TILIMODEL_H
