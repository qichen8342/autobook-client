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

#include <QSqlQuery>
#include <QVariant>
#include <QDebug>

#include "kohdennus.h"



Kohdennus::Kohdennus(int tyyppi)
    : KantaVariantti(), tyyppi_(tyyppi)
{

}

Kohdennus::Kohdennus(QVariantMap &data) :
    KantaVariantti(data)
{
    id_ = data_.take("id").toInt();

    tyyppi_ = data_.take("tyyppi").toInt();
    nimi_.aseta( data_.take("nimi"));

    // Oletuskohdennus "Yleinen" luodaan vain fi/sv/en-nimillä (sqlite/luo.sql),
    // joten muilla kielillä se näkyisi englanniksi. Täydennetään puuttuvat
    // kielet (samat nimet kuin tilikarttojen raportit.json), jos käyttäjä ei
    // ole nimennyt kohdennusta uudelleen.
    if( id_ == 0 && nimi_.kaannos("fi") == QLatin1String("Yleinen") ) {
        static const QList<QPair<QString,QString>> yleinen = {
            { "zh", QString::fromUtf8("通用") },
            { "ru", QString::fromUtf8("Общий") },
            { "et", QString::fromUtf8("Üldine") },
            { "tr", QString::fromUtf8("Genel") },
            { "fa", QString::fromUtf8("عمومی") },
            { "th", QString::fromUtf8("ทั่วไป") },
            { "es", QString::fromUtf8("General") },
        };
        for( const auto& kaannos : yleinen ) {
            if( nimi_.kaannos(kaannos.first).isEmpty() )
                nimi_.aseta(kaannos.second, kaannos.first);
        }
    }
    kuuluu_ = data.take("kuuluu").toInt();
    vienteja_ = data.take("lkm").toInt();
    vienteja_ += data.take("mlkm").toInt();
}

QIcon Kohdennus::tyyppiKuvake() const
{
    if( tyyppi() == KUSTANNUSPAIKKA)
        return QIcon(":/pic/lucide/target.svg");
    else if( tyyppi() == PROJEKTI )
        return QIcon(":/pic/lucide/folder-kanban.svg");
    else if( tyyppi() == MERKKAUS )
        return QIcon(":/pic/lucide/tag.svg");
    else
        return QIcon(":/pic/tyhja.png");
}


void Kohdennus::asetaId(int id)
{
    id_ = id;
}

void Kohdennus::asetaNimi(const QString &nimi, const QString &kieli)
{
    nimi_.aseta(nimi, kieli);
}

void Kohdennus::asetaTyyppi(Kohdennus::KohdennusTyyppi tyyppi)
{
    tyyppi_ = tyyppi;
    if( tyyppi != PROJEKTI)
        kuuluu_ = 0;
}

void Kohdennus::asetaKuuluu(int kohdennusid)
{
    kuuluu_ = kohdennusid;
}

QVariantMap Kohdennus::data() const
{
    QVariantMap map(KantaVariantti::data());

    if(id())
        map.insert("id", id());
    map.insert("nimi", nimi_.map());
    map.insert("tyyppi", tyyppi());
    if( tyyppi() == PROJEKTI)
        map.insert("kuuluu", kuuluu());
    return map;
}

