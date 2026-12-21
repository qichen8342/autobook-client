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
#include "vakioviitemodel.h"

#include "db/kirjanpito.h"
#include "db/kpkysely.h"
#include "db/verotyyppimodel.h"
#include <utility>

VakioViiteModel::VakioViiteModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void VakioViiteModel::virheJalkeenLoki(KpKysely *kysely)
{
    connect(kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
        qWarning() << "VakioViiteModel: kysely epäonnistui" << koodi << selitys;
        emit virhe(koodi, selitys);
    });
}

QVariant VakioViiteModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if( role == Qt::DisplayRole && orientation == Qt::Horizontal) {
        switch (section) {
        case VIITE: return tr("Viite");
        case TILI: return tr("Tili");
        case KOHDENNUS: return tr("Kohdennus");
        case OTSIKKO: return tr("Otsikko");
        case ALV: return tr("Alv");
        }
    }
    return QVariant();
}

int VakioViiteModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return lista_.count();
}

int VakioViiteModel::columnCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return 5;
}

QVariant VakioViiteModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return QVariant();

    QVariantMap map = lista_.value(index.row()).toMap();

    if( role == Qt::DisplayRole) {
        switch (index.column()) {
        case VIITE: return map.value("viite");
        case TILI: {
                Tili* tili = kp()->tilit()->tili(map.value("tili").toInt());
                if(tili)
                    return tili->nimiNumero();
                return QString();
            }
        case KOHDENNUS:
            return kp()->kohdennukset()->kohdennus(map.value("kohdennus").toInt()).nimi();
        case OTSIKKO:
            return map.value("otsikko");
        case ALV: {
            // Ilman omaa asetusta viitemaksu kirjataan tilin oletusalvilla
            int koodi = map.value("alvkoodi", -1).toInt();
            double prosentti = map.value("alvprosentti").toDouble();
            if( koodi < 0 ) {
                Tili* tili = kp()->tilit()->tili(map.value("tili").toInt());
                if( !tili )
                    return QString();
                koodi = tili->alvlaji();
                prosentti = tili->alvprosentti();
            }
            const QString nimi = kp()->alvTyypit()->seliteKoodilla(koodi);
            prosentti = vakioAlv(prosentti, kp()->paivamaara());
            return prosentti > 1e-5 && !kp()->alvTyypit()->nollaTyyppi(koodi)
                    ? QString("%1 %L2 %").arg(nimi).arg(prosentti, 0, 'f', 1) : nimi;
        }
        }
    } else if( role == MapRooli) {
        return map;
    } else if( role == ViiteRooli) {
        return map.value("viite");
    } else if( role == TilinumeroRooli) {
        return  map.value("tili");
    }

    return QVariant();
}

void VakioViiteModel::lataa()
{
    KpKysely* kysely = kpk("/vakioviitteet");
    if( kysely) {
       connect(kysely, &KpKysely::vastaus, this, &VakioViiteModel::dataSaapuu);
       virheJalkeenLoki(kysely);
       kysely->kysy();
    }

}

bool VakioViiteModel::onkoViitetta(const QString &viite) const
{
    for(const auto& item : std::as_const( lista_ )) {
        if(viite == item.toMap().value("viite").toString())
            return true;
    }
    return false;
}

QString VakioViiteModel::seuraava() const
{
    qlonglong viiteluku = lista_.isEmpty() ? 999 : lista_.last().toMap().value("viite").toLongLong();
    viiteluku = (viiteluku + 10) / 10;
    QString numero = QString::number(viiteluku);

    int summa = 0;
    int indeksi = 0;
    for( int i = numero.length() - 1; i > -1; i--) {
        QChar ch = numero.at(i);
        int numero = ch.digitValue();

        if( indeksi % 3 == 0)
            summa += 7 * numero;
        else if( indeksi % 3 == 1)
            summa += 3 * numero;
        else
            summa += numero;

        indeksi++;
    }
    int tarkaste = ( 10 - summa % 10) % 10;
    return numero + QString::number(tarkaste);
}

void VakioViiteModel::dataSaapuu(QVariant *data)
{
    beginResetModel();
    lista_ = data->toList();
    endResetModel();
}
