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
#include "asiakastoimittajalistamodel.h"

#include "db/kirjanpito.h"
#include <utility>

AsiakasToimittajaListaModel::AsiakasToimittajaListaModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int AsiakasToimittajaListaModel::rowCount(const QModelIndex &parent) const
{
    // For list models only the root node (an invalid parent) should return the list's size. For all
    // other (valid) parents, rowCount() should return 0 so that it does not become a tree model.
    if (parent.isValid())
        return 0;


    return lista_.count();
}

QVariant AsiakasToimittajaListaModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= lista_.count())
        return QVariant();

    if( role == Qt::DisplayRole || role == Qt::EditRole)
        return lista_.at(index.row()).nimi;
    if( role == IdRooli)
        return lista_.at(index.row()).id;


    return QVariant();
}

int AsiakasToimittajaListaModel::idAlvTunnuksella(const QString tunnus) const
{
    auto avain = [](QString s) { return s.remove(' ').remove('-').remove(QChar(0x00A0)).toUpper(); };
    const QString haku = avain(tunnus);
    if( haku.length() <= 2) return 0;   // tyhjä tai pelkkä maatunnus ("FI")
    for(const auto& item : std::as_const( lista_ )) {
        if( avain(item.alvtunnus) == haku)
            return item.id;
    }
    return 0;
}

int AsiakasToimittajaListaModel::idNimella(const QString &nimi) const
{
    const QString lower = nimi.toLower();
    for(const auto& item : std::as_const( lista_ )) {
        if( item.nimi.toLower() == lower)
            return item.id;
    }
    return 0;
}

QString AsiakasToimittajaListaModel::alvtunnus(int id) const
{
    for( const auto& item : lista_) {
        if( item.id == id)
            return item.alvtunnus;
    }
    return QString();
}

QString AsiakasToimittajaListaModel::nimi(int id) const
{
    for( const auto& item : lista_) {
        if( item.id == id)
            return item.nimi;
    }
    return QString();
}

AsiakasToimittajaListaModel *AsiakasToimittajaListaModel::instanssi()
{
    if( !instanssi__) {
        instanssi__ = new AsiakasToimittajaListaModel;
        instanssi__->lataa();

        connect(kp(), &Kirjanpito::kirjanpitoaMuokattu, instanssi__, &AsiakasToimittajaListaModel::lataa);
        connect(kp(), &Kirjanpito::tietokantaVaihtui, instanssi__, &AsiakasToimittajaListaModel::lataa);
    }
    return instanssi__;
}

void AsiakasToimittajaListaModel::lataa()
{
    KpKysely* kysely = kpk("/kumppanit");
    if( kysely ) {
        connect( kysely, &KpKysely::vastaus, this, &AsiakasToimittajaListaModel::saapuu);
        connect( kysely, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
            qWarning() << "AsiakasToimittajaListaModel: kumppanien haku epäonnistui" << koodi << selitys;
        });
        kysely->kysy();
    }
}

void AsiakasToimittajaListaModel::saapuu(QVariant *variant)
{
    beginResetModel();
    lista_.clear();
    QVariantList lista = variant->toList();

    for( const auto& item : std::as_const( lista )) {
        QVariantMap map = item.toMap();
        lista_.append( Item( map.value("id").toInt(), map.value("nimi").toString(),
                             map.value("alvtunnus").toString()) );
    }

    endResetModel();
}

AsiakasToimittajaListaModel::Item::Item(int uId, QString uNimi, QString uAlvtunnus) :
    id(uId), nimi(uNimi), alvtunnus(uAlvtunnus)
{

}

AsiakasToimittajaListaModel* AsiakasToimittajaListaModel::instanssi__ = nullptr;
