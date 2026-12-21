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

#ifndef TILINAVAUSMODEL_H
#define TILINAVAUSMODEL_H

#include <QAbstractTableModel>
#include <QList>
#include <QMap>
#include <QVariant>     // QVariant / QVariantMap
#include <QString>      // QString (used in class AvausEra)
#include <QDate>        // QDate   (used in class AvausEra)

#include "db/kirjanpito.h"
#include "model/tosite.h"
#include "model/euro.h"

class TiliMuuntoModel;

/**
 * @brief Tilinavauksessa oleva yksi erä
 */
class AvausEra {
public:
    AvausEra(Euro saldo = Euro::Zero, const QDate& pvm = QDate(), const QString& eranimi = QString(),
             int kohdennus = 0, int vienti = 0, int kumppaniId = 0, QString kumppaniNimi = QString(),
             int tasapoisto = 0);

    QString eranimi() const { return eranimi_; }
    int kohdennus() const { return kohdennus_; }
    Euro saldo() const { return saldo_; }
    int vienti() const { return vienti_; }
    int kumppaniId() const { return kumppaniId_; }
    QString kumppaniNimi() const { return kumppaniNimi_; }
    int tasapoisto() const { return tasapoisto_; }
    QDate pvm() const { return pvm_; }

    void asetaNimi(const QString& nimi) { eranimi_ = nimi; }
    void asetaKohdennus(int kohdennus) { kohdennus_ = kohdennus; }
    void asetaSaldo(Euro saldo) { saldo_ = saldo; }
    void asetaKumppani(const QVariantMap& map);
    void asetaTasapoisto(int kuukautta) { tasapoisto_ = kuukautta; }
    void asetaPvm(const QDate& pvm) { pvm_ = pvm; }

protected:
    QString eranimi_;
    int kohdennus_ = 0;
    Euro saldo_;
    int vienti_ = 0;
    int kumppaniId_ = 0;
    QString kumppaniNimi_;
    int tasapoisto_ = 0;
    QDate pvm_;
};

/**
 * @brief Tilinavaukset
 *
 * Tätä modelia käytetään tilinavausten syöttämiseen määrittelynäkymässä
 *
 */
class TilinavausModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    // 同一张期初余额表支持两种业务语义：
    // TILINAVAUS 是传统期初余额，SIIRTOSALDO 是客户迁入系统时录入的迁入余额。
    // 二者共用行列、明细、校验和导入逻辑，只在凭证类型与日期设置上区分。
    enum SaldoTyyppi {
        TILINAVAUS,
        SIIRTOSALDO
    };

    enum Sarake { NRO, NIMI, SALDO, ERITTELY };

    enum {
        KaytossaRooli   = Qt::UserRole + 1,
        NumeroRooli     = Qt::UserRole + 2,
        NimiRooli       = Qt::UserRole + 3,
        ErittelyRooli   = Qt::UserRole + 4,
        LajitteluRooli  = Qt::UserRole + 11
    };

    enum Erittely {
        EI_ERITTELYA,
        TASEERAT,
        KOHDENNUKSET,
        KUUKAUDET
    };

    explicit TilinavausModel(QObject* parent = nullptr, SaldoTyyppi saldoTyyppi = TILINAVAUS);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    QVariant data(const QModelIndex &index, int role) const override;

    Qt::ItemFlags flags(const QModelIndex &index) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;

    bool onkoMuokattu() const { return muokattu_; }
    bool onkoSaldoja() const { return !erat_.isEmpty(); }
    void merkitseMuokatuksi() { muokattu_ = true; }

    void asetaErat(int tili, QList<AvausEra> erat);
    QList<AvausEra> erat(int tili) const;

    bool kuukausittain() const { return avausKuukausittain_; }
    void setKuukausittain(bool onko);
    SaldoTyyppi saldoTyyppi() const { return saldoTyyppi_; }
    QDate tositePvm() const;
    QString pvmAsetusAvain() const;
    Euro poikkeama() const;

signals:
    void kuukausittainenVaihtui(bool onko);

public slots:
    bool tallenna(int tila = Tosite::KIRJANPIDOSSA);
    void lataa();

    void paivitaInfo();
    void ladattu();

    /**
     * @brief 触发一次完整的模型重置
     * 仅在需要完全重建可视数据时使用（会影响选中与滚动位置）
     */
    void forceReset();

    /**
     * @brief 仅重新本地化并发出 dataChanged / headerDataChanged
     * 用于语言切换后刷新显示文本，保持当前选择与滚动位置
     */
    void retranslateAndNotify();

//    void tuo(TiliMuuntoModel* model);

protected:
    void idTietoSaapuu(QVariant* data);
    void luonnosIdSaapuu(QVariant* data);

    static Euro erasumma(const QList<AvausEra>& erat);

signals:
    void tilasto(const Euro& vastaava, const Euro& vastattava, const Euro& tulos);

protected:
    QMap<int, QList<AvausEra>> erat_;
    Tosite* tosite_;
    SaldoTyyppi saldoTyyppi_;

    bool muokattu_;
    int  kaudenTulosIndeksi_ = 0;
    bool avausKuukausittain_ = false;
};

#endif // TILINAVAUSMODEL_H
