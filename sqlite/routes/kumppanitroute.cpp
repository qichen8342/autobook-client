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
#include "kumppanitroute.h"
#include "model/tositevienti.h"
#include <QSqlError>
#include <utility>
#include <QRegularExpression>

namespace {
// Sama vertailuavain kuin pilvessä (services/match_keys.py): kaikki
// välilyönnit (myös sitova välilyönti) pois ja isot kirjaimet.
QString vertailuavain(const QString& arvo)
{
    static const QRegularExpression tyhja(QStringLiteral("\\s"),
        QRegularExpression::UseUnicodePropertiesOption);
    return QString(arvo).remove(tyhja).toUpper();
}
}

KumppanitRoute::KumppanitRoute(SQLiteModel *model) :
    SQLiteRoute(model, "/kumppanit")
{

}

QVariant KumppanitRoute::get(const QString &polku, const QUrlQuery &urlquery)
{
    QSqlQuery kysely(db());

    if( polku.isEmpty())
    {
        if( urlquery.hasQueryItem("ryhma")) {
            kysely.prepare("SELECT id,nimi,alvtunnus FROM Kumppani "
                                "JOIN KumppaniRyhmassa ON Kumppani.id=KumppaniRyhmassa.kumppani "
                                "WHERE ryhma=? ORDER BY nimi");
            kysely.addBindValue( urlquery.queryItemValue("ryhma").toInt() );
            kysely.exec();
            return resultList(kysely);
        } else if( urlquery.hasQueryItem("alv")) {
            kysely.prepare("SELECT * FROM Kumppani WHERE "
                           "upper(replace(replace(replace(replace(alvtunnus,' ',''),char(160),''),char(9),''),char(10),''))=?");
            kysely.addBindValue( vertailuavain(urlquery.queryItemValue("alv")) );
            kysely.exec();
        } else if(urlquery.hasQueryItem("iban")) {
            kysely.prepare("SELECT id, nimi, alvtunnus, json FROM KumppaniIban JOIN Kumppani ON KumppaniIban.kumppani=Kumppani.id "
                                "WHERE upper(replace(replace(replace(replace(iban,' ',''),char(160),''),char(9),''),char(10),''))=?");
            kysely.addBindValue( vertailuavain(urlquery.queryItemValue("iban")) );
            kysely.exec();
        }
        else {
            kysely.exec("SELECT id,nimi,alvtunnus FROM Kumppani ORDER BY nimi");
            return resultList(kysely);
        }
    } else {
        kysely.prepare("SELECT * FROM Kumppani WHERE id=?");
        kysely.addBindValue( polku.toInt() );
        kysely.exec();
    }


    QVariantMap kumppani = resultMap(kysely);
    if(kumppani.isEmpty())
        return QVariantMap();

    int kumppaniid = kumppani.value("id").toInt();

    // Tilit
    QVariantList tililista;
    kysely.exec(QString("SELECT iban FROM KumppaniIban WHERE kumppani=%1").arg(kumppaniid));
    while(kysely.next())
        tililista.append(kysely.value(0));
    kumppani.insert("iban",tililista);

    // Menotili
    kysely.exec(QString("SELECT tili FROM Vienti WHERE tyyppi=%1 AND kumppani=%2 GROUP BY tili ORDER BY count(tili) DESC LIMIT 1")
                .arg(TositeVienti::OSTO + TositeVienti::KIRJAUS).arg(kumppaniid));
    if( kysely.next())
        kumppani.insert("menotili", kysely.value(0));

    // Tulotili
    kysely.exec(QString("SELECT tili FROM Vienti WHERE tyyppi=%1 AND kumppani=%2 GROUP BY tili ORDER BY count(tili) DESC LIMIT 1")
                .arg(TositeVienti::MYYNTI + TositeVienti::KIRJAUS).arg(kumppaniid));
    if( kysely.next())
        kumppani.insert("tulotili", kysely.value(0));

    // Ryhmat
    QVariantList ryhmat;
    kysely.exec(QString("SELECT ryhma FROM KumppaniRyhmassa WHERE kumppani=%1").arg(kumppaniid));
    while(kysely.next())
        ryhmat.append(kysely.value(0));
    if(!ryhmat.isEmpty())
        kumppani.insert("ryhmat", ryhmat);

    return kumppani;
}

QVariant KumppanitRoute::post(const QString &polku, const QVariant &data)
{

    QVariantMap map = data.toMap();

    if(polku == "yhdista")
        return yhdista(map);

    QVariantMap kopio(map);

    QSqlDatabase database = db();
    QSqlQuery kysely(database);
    if( !database.transaction() )
        throw SQLiteVirhe(database.lastError().text(), 500);

    int id = kumppaninLisays(map, kysely);
    if( id ) {
        if( !database.commit() ) {
            database.rollback();
            throw SQLiteVirhe(database.lastError().text(), 500);
        }
        kopio.insert("id", id);
        return kopio;
    } else {
        database.rollback();
        throw SQLiteVirhe(kysely);
    }
}

QVariant KumppanitRoute::put(const QString &polku, const QVariant &data)
{
    QVariantMap map = data.toMap();
    QVariantMap kopio(map);

    int id = polku.toInt();
    kopio.insert("id", id);

    QString nimi = map.take("nimi").toString();
    QString alvtunnus = map.take("alvtunnus").toString();
    QVariantList iban = map.take("iban").toList();
    QVariantList ryhmat = map.take("ryhmat").toList();

    map.remove("menotili");
    map.remove("tulotili");

    QSqlDatabase database = db();
    QSqlQuery kysely(database);

    if( !database.transaction() )
        throw SQLiteVirhe(database.lastError().text(), 500);

    kysely.prepare("INSERT INTO Kumppani (id,nimi,alvtunnus,json) VALUES (?,?,?,?)"
                   "ON CONFLICT (id) DO UPDATE SET nimi=EXCLUDED.nimi, alvtunnus=EXCLUDED.alvtunnus, json=EXCLUDED.json");
    kysely.addBindValue(id);
    kysely.addBindValue(nimi);
    kysely.addBindValue(alvtunnus);
    kysely.addBindValue( mapToJson(map) );
    if(!kysely.exec()) {
        db().rollback();
        throw SQLiteVirhe(kysely);
    }

    if( !kysely.exec(QString("DELETE FROM KumppaniIban WHERE kumppani=%1").arg(id)) ) {
        database.rollback();
        throw SQLiteVirhe(kysely);
    }

    kysely.prepare("INSERT INTO KumppaniIban (kumppani,iban) VALUES (?,?) ON CONFLICT (iban) DO UPDATE SET kumppani=EXCLUDED.kumppani");
    for(const QVariant& var : std::as_const( iban )) {
        kysely.addBindValue(id);
        kysely.addBindValue(var.toString());
        if(!kysely.exec()) {
            db().rollback();
            throw SQLiteVirhe(kysely);
        }
    }

    if( !kysely.exec(QString("DELETE FROM KumppaniRyhmassa WHERE kumppani=%1").arg(id)) ) {
        database.rollback();
        throw SQLiteVirhe(kysely);
    }

    kysely.prepare("INSERT INTO KumppaniRyhmassa (kumppani,ryhma) VALUES (?,?)");
    for( const QVariant& ryhma : std::as_const( ryhmat )) {
        kysely.addBindValue(id);
        kysely.addBindValue(ryhma.toInt());
        if(!kysely.exec()) {
            db().rollback();
            throw SQLiteVirhe(kysely);
        }
    }

    if( !database.commit() ) {
        database.rollback();
        throw SQLiteVirhe(database.lastError().text(), 500);
    }

    return kopio;
}

QVariant KumppanitRoute::doDelete(const QString &polku)
{
    QSqlQuery kysely(db());
    kysely.prepare("DELETE FROM Kumppani WHERE id=?");
    kysely.addBindValue(polku.toInt());
    if( !kysely.exec())
        throw SQLiteVirhe(kysely);
    return QVariant();

}

int KumppanitRoute::kumppaninLisays(QVariantMap &map, QSqlQuery &kysely)
{
    QString nimi = map.take("nimi").toString();
    QString alvtunnus = map.take("alvtunnus").toString();
    QVariantList iban = map.take("iban").toList();
    QVariantList ryhmat = map.take("ryhmat").toList();

    kysely.prepare("INSERT INTO Kumppani (nimi,alvtunnus,json) VALUES (?,?,?)");
    kysely.addBindValue(nimi);
    kysely.addBindValue(alvtunnus);
    kysely.addBindValue( mapToJson(map) );
    if(!kysely.exec()) {
        return 0;
    }

    int id = kysely.lastInsertId().toInt();

    // Uusi kumppani ei vie olemassa olevaa IBAN-linkkiä (esim. factoring-tiliä)
    kysely.prepare("INSERT INTO KumppaniIban (kumppani,iban) VALUES (?,?) ON CONFLICT (iban) DO NOTHING");
    for(const QVariant& var : std::as_const( iban )) {
        kysely.addBindValue(id);
        kysely.addBindValue(var.toString());
        if(!kysely.exec()) {
            return 0;
        }
    }

    kysely.prepare("INSERT INTO KumppaniRyhmassa (kumppani,ryhma) VALUES (?,?)");
    for( const QVariant& ryhma : std::as_const( ryhmat )) {
        kysely.addBindValue(id);
        kysely.addBindValue(ryhma.toInt());
        if(!kysely.exec()) {
            return 0;
        }
    }
    return id;

}

QVariant KumppanitRoute::yhdista(const QVariantMap& data)
{
    const int vanha = data.value("vanha").toInt();
    const int uusi = data.value("uusi").toInt();

    if( !vanha || !uusi || vanha == uusi)
        throw SQLiteVirhe("Virheellinen yhdistäminen");

    if( !db().transaction())
        throw SQLiteVirhe(db().lastError().text());

    QSqlQuery kysely(db());

    kysely.prepare("UPDATE Vienti SET kumppani=? WHERE kumppani=?");
    kysely.addBindValue(uusi);
    kysely.addBindValue(vanha);
    if( !kysely.exec()) {
        db().rollback();
        throw SQLiteVirhe(kysely);
    }

    kysely.prepare("UPDATE Tosite SET kumppani=? WHERE kumppani=?");
    kysely.addBindValue(uusi);
    kysely.addBindValue(vanha);
    if( !kysely.exec()) {
        db().rollback();
        throw SQLiteVirhe(kysely);
    }

    kysely.prepare("DELETE FROM KumppaniIban WHERE kumppani=?");
    kysely.addBindValue(vanha);
    if( !kysely.exec()) {
        db().rollback();
        throw SQLiteVirhe(kysely);
    }

    kysely.prepare("DELETE FROM Kumppani WHERE id=?");
    kysely.addBindValue(vanha);
    if( !kysely.exec()) {
        db().rollback();
        throw SQLiteVirhe(kysely);
    }

    if( !db().commit()) {
        db().rollback();
        throw SQLiteVirhe(db().lastError().text());
    }
    return QVariant();
}
