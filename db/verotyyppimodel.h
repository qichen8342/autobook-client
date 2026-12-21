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

#ifndef VEROTYYPPIMODEL_H
#define VEROTYYPPIMODEL_H

#include <QAbstractListModel>
#include <QIcon>

#include "kitsas.h"

class QComboBox;

/**
 * @brief Alv-verolajit
 */
struct VeroTyyppi
{
    VeroTyyppi() {}
    VeroTyyppi(AlvKoodi::Koodi uKoodi,
               const QString& uSelite,
               const QString& uKuvake = QString(),
               bool uNollalaji = false);

    AlvKoodi::Koodi koodi;
    QString selite;
    QIcon   kuvake;
    bool    nollalaji;
};


/**
 * @brief Käytettävien verotyyppien model
 */
class VerotyyppiModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum {
        KoodiRooli        = Qt::UserRole,
        SeliteRooli       = Qt::UserRole + 1,
        KoodiTekstiRooli  = Qt::UserRole + 2,
        NollaLajiRooli    = Qt::UserRole + 3
    };

    explicit VerotyyppiModel(QObject* parent = nullptr);

    /**
     * @brief Alv-lajin valintalaatikon leveys pitkillä nimillä
     *
     * Avattu lista levenee pisimmän nimen mukaan (nimi näkyy aina kokonaan).
     * Jos merkkeja > 0, suljettu laatikko pidetään kiinteän levyisenä eikä
     * pisin nimi levennä koko lomaketta; koko nimi näkyy työkaluvihjeenä.
     * Kutsutaan setModel():n jälkeen.
     */
    static void sovitaCombo(QComboBox* combo, int merkkeja = 0);

    // QAbstractItemModel overrides
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index,
                  int role = Qt::DisplayRole) const override;

    QString seliteKoodilla(int koodi, const QString& kieli = QString()) const;
    QString yhdistelmaSeliteKoodilla(int koodi, const QString& kieli = QString()) const;
    QIcon   kuvakeKoodilla(int koodi) const;
    bool    nollaTyyppi(int koodi) const;

    static int oletusAlvProsentti() { return 24; }

protected:
    QList<VeroTyyppi> tyypit;

private:
    void buildTypes();   // 统一构建/刷新列表（避免重复构造函数实现）
};

#endif // VEROTYYPPIMODEL_H
