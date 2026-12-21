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
#include "kiertoselausmodel.h"
#include <QFont>
#include <QColor>
#include "model/tosite.h"
#include "db/kirjanpito.h"
#include "kiertomodel.h"
#include "db/tositetyyppimodel.h"
#include "db/tositetyyppimodel.h"
#include "model/tositeviennit.h"
#include <memory>
#include <QSet>

KiertoSelausModel::KiertoSelausModel(QObject *parent)
    : QAbstractTableModel(parent)
{

}

QVariant KiertoSelausModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if( orientation == Qt::Horizontal && role == Qt::DisplayRole) {
        switch (section) {
        case TILA: return tr("Tila");
        // Sarakkeessa on tositteen lähteen kuvake (verkkolasku, sähköposti…) ja mahdollinen kierto
        case KIERTO: return tr("Lähde");
        case PVM: return tr("Pvm");
        case ERAPVM: return tr("Eräpäivä");
        case SUMMA: return tr("Summa");
        case KUMPPANI: return tr("Toimittaja");
        case TUOTTEET: return tr("Tuotteet");
        case OTSIKKO: return tr("Otsikko");
        }
    }
    return QVariant();
}

int KiertoSelausModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return lista_.count();
}

int KiertoSelausModel::columnCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return 8;
}

QVariant KiertoSelausModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= lista_.count())
        return QVariant();

    const QVariantMap& map = lista_.at(index.row()).toMap();

    if( role == Qt::EditRole || role == Qt::DisplayRole) {
        switch (index.column()) {
        case TILA:
            if( map.value("tila").toInt() == Tosite::POISTETTU)
                return tr("Ei käsitelty");
            return Tosite::tilateksti(map.value("tila").toInt());
        case KIERTO: return kp()->kierrot()->nimi(map.value("kierto").toInt());
        case PVM: return map.value("pvm").toDate();
        case ERAPVM: return map.value("erapvm").toDate();
        case SUMMA:
            if( role == Qt::EditRole)
                return map.value("summa").toDouble();
            return QString("%L1 €").arg(map.value("summa").toDouble(),0,'f',2);
        case KUMPPANI: return map.value("kumppaninimi");
        case TUOTTEET: {
            QStringList nimet;
            TositeViennit::tuotteet(QVariantMap{{QStringLiteral("items"), map.value("tuotteet")}}, &nimet, nullptr);
            return nimet.join(QStringLiteral(", "));
        }
        case OTSIKKO: {
            if( map.value("otsikko").toString().isEmpty() && !map.value("laskunumero").toString().isEmpty())
                return tr("Lasku %1").arg(map.value("laskunumero").toString());
            return map.value("otsikko"); }
        }
    } else if( role == Qt::DecorationRole) {
        switch (index.column()) {
        case TILA: return Tosite::tilakuva(map.value("tila").toInt());
        case KIERTO: return kp()->tositeTyypit()->kuvake(map.value("tyyppi").toInt(), map);
        }
    } else if( role == Qt::ForegroundRole && map.value("tila").toInt() == Tosite::POISTETTU) {
        return QColor(Qt::gray);
    } else if( role == Qt::FontRole && map.value("tila").toInt() == Tosite::POISTETTU) {
        QFont fontti; fontti.setStrikeOut(true); return fontti;
    } else if( role == Qt::ForegroundRole && index.column() == ERAPVM) {
        if(  kp()->paivamaara() > map.value("erapvm").toDate())
            return QColor(Qt::red);                
    } else if( role == IdRooli) {
        return map.value("id").toInt();
    } else if( role == TilaRooli) {
        return map.value("tila").toInt();
    } else if( role == TuotteetRooli) {
        return map.value("tuotteet");
    }

    return QVariant();
}

void KiertoSelausModel::lataa()
{
    const int tunnus = ++latausTunnus_;
    const bool haePoistetut = kaikki_ && poistetut_;
    auto tulokset = std::make_shared<QVariantList>();
    auto odottaa = std::make_shared<int>(kaikki_ ? (haePoistetut ? 3 : 2) : 1);
    auto valmis = [this, tunnus, tulokset, odottaa] {
        if( tunnus != latausTunnus_ || --*odottaa != 0 ) return;
        QVariantList yhdistetyt;
        QSet<int> idt;
        for( const QVariant& rivi : *tulokset ) {
            const int id = rivi.toMap().value("id").toInt();
            if( idt.contains(id) ) continue;
            idt.insert(id);
            yhdistetyt.append(rivi);
        }
        beginResetModel();
        lista_ = yhdistetyt;
        endResetModel();
        for( int i = 0; i < lista_.size(); ++i )
            if( lista_.at(i).toMap().value("__kirjattu").toBool() )
                haeKirjatunTiedot(i, tunnus);
    };
    auto hae = [this, tunnus, tulokset, valmis](const QString& polku, bool kirjatut = false) {
        KpKysely *kysely = kpk(polku);
        connect( kysely, &KpKysely::vastaus, this, [this, tunnus, tulokset, valmis, kirjatut](QVariant* data) {
            if( tunnus != latausTunnus_ ) return;
            if( data ) {
                for( const QVariant& rivi : data->toList() ) {
                    QVariantMap map = rivi.toMap();
                    if( kirjatut ) {
                        if( map.value("tila").toInt() < Tosite::KIRJANPIDOSSA ) continue;
                        map.insert("kumppaninimi", map.value("kumppani"));
                        map.insert("__kirjattu", true);
                    }
                    tulokset->append(map);
                }
            }
            valmis();
        });
        connect( kysely, &KpKysely::virhe, this, [valmis](int koodi, const QString& selitys, QVariant) {
            qWarning() << "KiertoSelausModel: kiertojen haku epäonnistui" << koodi << selitys;
            valmis();
        });
        kysely->kysy();
    };
    hae(kaikki_ ? QStringLiteral("/kierrot/kaikki") : QStringLiteral("/kierrot/tyolista"));
    if( haePoistetut ) hae(QStringLiteral("/kierrot/kaikki?poistetut=1"));
    if( kaikki_ ) {
        QString polku = QStringLiteral("/tositteet?tyyppi=%1").arg(TositeTyyppi::SAAPUNUTVERKKOLASKU);
        if( alkaa_.isValid() ) polku += QStringLiteral("&alkupvm=") + alkaa_.toString(Qt::ISODate);
        if( loppuu_.isValid() ) polku += QStringLiteral("&loppupvm=") + loppuu_.toString(Qt::ISODate);
        hae(polku, true);
    }
}

void KiertoSelausModel::haeKirjatunTiedot(int rivi, int tunnus)
{
    const int id = lista_.at(rivi).toMap().value("id").toInt();
    KpKysely* kysely = kpk(QStringLiteral("/tositteet/%1").arg(id));
    if( !kysely ) return;
    connect( kysely, &KpKysely::vastaus, this, [this, rivi, tunnus, id](QVariant* data) {
        if( tunnus != latausTunnus_ || !data || rivi >= lista_.size() ) return;
        QVariantMap map = lista_.at(rivi).toMap();
        if( map.value("id").toInt() != id ) return;
        const QVariantMap tiedot = data->toMap();
        map.insert("erapvm", tiedot.value("erapvm"));
        map.insert("maventaid", tiedot.value("maventaid"));
        map.insert("lahde", tiedot.value("lahde"));
        QVariantList tuotteet;
        for( const QVariant& vienti : tiedot.value("viennit").toList() )
            for( const QVariant& tuote : vienti.toMap().value("items").toList() )
                if( !tuotteet.contains(tuote) ) tuotteet.append(tuote);
        map.insert("tuotteet", tuotteet);
        lista_[rivi] = map;
        emit dataChanged(index(rivi, KIERTO), index(rivi, OTSIKKO));
    });
    connect( kysely, &KpKysely::virhe, this, [id](int koodi, const QString& selitys, QVariant) {
        qWarning() << "KiertoSelausModel: tositteen tietojen haku epäonnistui" << id << koodi << selitys;
    });
    kysely->kysy();
}

void KiertoSelausModel::asetaPaivat(const QDate& alkaa, const QDate& loppuu)
{
    if( alkaa_ == alkaa && loppuu_ == loppuu ) return;
    alkaa_ = alkaa;
    loppuu_ = loppuu;
    if( kaikki_ ) lataa();
}

void KiertoSelausModel::naytaPoistetut(bool nayta)
{
    poistetut_ = nayta;
    if( kaikki_)
        lataa();
}

void KiertoSelausModel::naytaKaikki(bool nayta)
{
    kaikki_ = nayta;
    lataa();
}

void KiertoSelausModel::saapuu(QVariant *data)
{
    beginResetModel();
    lista_ = data->toList();
    endResetModel();
}
