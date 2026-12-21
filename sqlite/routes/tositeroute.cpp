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
#include "tositeroute.h"
#include "kumppanitroute.h"

#include "kitsas.h"

#include "model/tosite.h"
#include "model/tositevienti.h"
#include "db/kirjanpito.h"
#include "db/tositetyyppimodel.h"

#include <algorithm>

#include "laskutus/viitenumero.h"

#include <QJsonDocument>
#include <QDate>
#include <QSqlError>
#include <QDebug>
#include <QRegularExpression>

TositeRoute::TositeRoute(SQLiteModel *model) :
    SQLiteRoute(model, "/tositteet")
{

}

QString TositeRoute::kysymys(const QUrlQuery &urlquery)
{
    QStringList ehdot;
    if( urlquery.hasQueryItem("luonnos") )
        ehdot.append( QString("( tosite.tila >= %1 and tosite.tila < %2 )").arg(Tosite::LUONNOS).arg(Tosite::KIRJANPIDOSSA) );
    else if( urlquery.hasQueryItem("saapuneet"))
        ehdot.append( QString("( tosite.tila > %1 and tosite.tila < %2 )").arg(Tosite::MALLIPOHJA).arg(Tosite::LUONNOS) );
    else if( urlquery.hasQueryItem("malli"))
        ehdot.append(QString("tosite.tila = %1").arg(Tosite::MALLIPOHJA));
    else if( urlquery.hasQueryItem("poistetut"))
        ehdot.append("tosite.tila = 0");
    else
        ehdot.append( QString("tosite.tila >= %1").arg(Tosite::KIRJANPIDOSSA));

    if( urlquery.hasQueryItem("alkupvm"))
        ehdot.append( QString("tosite.pvm >= '%1'").arg( urlquery.queryItemValue("alkupvm") ));
    if( urlquery.hasQueryItem("loppupvm"))
        ehdot.append( QString("tosite.pvm <= '%1'").arg( urlquery.queryItemValue("loppupvm")));

    if( urlquery.hasQueryItem("pvm"))
        ehdot.append( QString("tosite.pvm = '%1'").arg(urlquery.queryItemValue("pvm")));
    if( urlquery.hasQueryItem("kumppani"))
        ehdot.append( QString("kumppani = %1").arg(urlquery.queryItemValue("kumppani")));
    if( urlquery.hasQueryItem("tyyppi"))
        ehdot.append( QString("tosite.tyyppi = %1").arg(urlquery.queryItemValue("tyyppi")));
    if( urlquery.hasQueryItem("laskupvm"))
        ehdot.append( QString("tosite.laskupvm = '%1'").arg(urlquery.queryItemValue("laskupvm")));
    if( urlquery.hasQueryItem("viite")) {
        QString viite = urlquery.queryItemValue("viite");
        viite.remove(QRegularExpression("\\W"));
        viite.remove(QRegularExpression("^0+"));
        ehdot.append( QString("tosite.viite = '%1'").arg(viite));
    }




    QString jarjestys = "pvm";
    if( urlquery.queryItemValue("jarjestys") == "tyyppi,tosite")
        jarjestys = "tyyppi,sarja,tunniste";
    else if( urlquery.queryItemValue("jarjestys") == "tosite")
        jarjestys = "sarja,tunniste";
    else if( urlquery.queryItemValue("jarjestys") == "tyyppi,pvm")
        jarjestys = "tyyppi,pvm";
    else if( urlquery.hasQueryItem("malli"))
        jarjestys = "otsikko";

    QString kysymys = "SELECT tosite.id AS id, tosite.pvm AS pvm, tyyppi, tila, tunniste, otsikko, kumppani.nimi as kumppani, "
                      "tosite.sarja as sarja, liitteita, summa "
                      " FROM Tosite LEFT OUTER JOIN Kumppani on tosite.kumppani=kumppani.id  "
                      " LEFT OUTER JOIN (SELECT tosite, COUNT(id) AS liitteita FROM Liite GROUP BY tosite) AS lq ON tosite.id=lq.tosite "
                      " LEFT OUTER JOIN (SELECT tosite, SUM(debetsnt) / 100.0 AS summa FROM Vienti GROUP BY tosite) as sq ON tosite.id=sq.tosite "
                      "WHERE ";
    kysymys.append( ehdot.join(" AND ") + QString(" ORDER BY ") + jarjestys );
    return kysymys;
}

QVariant TositeRoute::get(const QString &polku, const QUrlQuery &urlquery)
{
    if( !polku.isEmpty())
        return hae( polku.toInt() );
    else if( urlquery.hasQueryItem("vienti"))
        return hae( 0 - urlquery.queryItemValue("vienti").toInt());

    // Muuten tositteiden lista

    QSqlQuery kysely( db());
    kysely.exec(kysymys(urlquery));

    QVariantList tositteet = resultList(kysely);

    return tositteet;
}

QVariant TositeRoute::post(const QString & /*polku*/, const QVariant &data)
{
    return hae( lisaaTaiPaivita(data) );
}

QVariant TositeRoute::put(const QString &polku, const QVariant &data)
{
    return hae( lisaaTaiPaivita(data, polku.toInt() ) );
}

QVariant TositeRoute::patch(const QString &polku, const QVariant &data)
{
    QVariantMap map = data.toMap();
    int tositeid = polku.toInt();
    int tila = map.value("tila").toInt();

    // Haetaan tunniste
    if( !db().transaction())
        throw SQLiteVirhe(db().lastError().text());
    QSqlQuery kysely(db());
    int tunniste = 0;

    kysely.prepare("SELECT tunniste, pvm, sarja FROM Tosite WHERE id=?");
    kysely.addBindValue(tositeid);
    if( !kysely.exec()) {
        db().rollback();
        throw SQLiteVirhe(kysely);
    }
    if( kysely.next() ) {
        if( kysely.value(0).toInt())
            tunniste = kysely.value(0).toInt();
        else if( tila >= Tosite::KIRJANPIDOSSA) {
            QDate pvm = kysely.value(1).toDate();
            Tilikausi kausi = kp()->tilikaudet()->tilikausiPaivalle(pvm);
            QString sarja = kysely.value(2).toString();
            if( sarja.isEmpty()) {
                kysely.prepare("SELECT MAX(tunniste) FROM Tosite WHERE pvm BETWEEN ? AND ? AND sarja IS NULL");
                kysely.addBindValue(kausi.alkaa().toString(Qt::ISODate));
                kysely.addBindValue(kausi.paattyy().toString(Qt::ISODate));
            } else {
                kysely.prepare("SELECT MAX(tunniste) FROM Tosite WHERE pvm BETWEEN ? AND ? AND sarja = ?");
                kysely.addBindValue(kausi.alkaa().toString(Qt::ISODate));
                kysely.addBindValue(kausi.paattyy().toString(Qt::ISODate));
                kysely.addBindValue(sarja);
            }
            if( !kysely.exec()) {
                db().rollback();
                throw SQLiteVirhe(kysely);
            }
            if( kysely.next()) {
                tunniste = kysely.value(0).toInt() + 1;
            }
        }
    }

    // Päivitetään
    kysely.prepare("UPDATE Tosite SET tila=?, tunniste=? WHERE id=?");
    kysely.addBindValue(tila);
    kysely.addBindValue(tunniste);
    kysely.addBindValue(tositeid);
    if(!kysely.exec()) {
        db().rollback();
        throw SQLiteVirhe(kysely);
    }

    // Lisätään tositelokiin
    kysely.prepare("INSERT INTO Tositeloki (tosite, tila, data) VALUES (?,?,?) ");
    kysely.addBindValue(tositeid);
    kysely.addBindValue(tila);
    kysely.addBindValue(mapToJson(map));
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

QVariant TositeRoute::doDelete(const QString &polku)
{
    int tositeid = polku.toInt();

    QSqlQuery kysely(db());

    kysely.prepare("UPDATE Tosite SET tila=0 WHERE id=?");
    kysely.addBindValue(tositeid);
    if(!kysely.exec())
        throw SQLiteVirhe(kysely);

    // Lisätään tositelokiin
    kysely.prepare("INSERT INTO Tositeloki (tosite, tila) VALUES (?,0) ");
    kysely.addBindValue(tositeid);
    if( !kysely.exec())
        throw SQLiteVirhe(kysely);

    return QVariant();
}



int TositeRoute::lisaaTaiPaivita(const QVariant pyynto, const int paivitettavanTositeId)
{
    QVariantMap map = pyynto.toMap();
    QByteArray lokiin = QJsonDocument::fromVariant(pyynto).toJson(QJsonDocument::Compact);

    QSqlQuery kysely(db());

    auto execOrRollback = [this](QSqlQuery& q) {
        if( !q.exec()) {
            db().rollback();
            throw SQLiteVirhe(q);
        }
    };
    auto execSqlOrRollback = [this](QSqlQuery& q, const QString& sql) {
        if( !q.exec(sql)) {
            db().rollback();
            throw SQLiteVirhe(q);
        }
    };

    if( !db().transaction())
        throw SQLiteVirhe(db().lastError().text());

    // Uusi laskunumero päivitetään lopuksi vasta kun koko tallennus on onnistunut,
    // jotta epäonnistunut tallennus ei "polta" numeroa.
    QString uusiLaskuSeuraavaId;

    QDate pvm = map.take("pvm").toDate();
    int tyyppi = map.take("tyyppi").toInt();
    QVariantList viennit = map.take("viennit").toList();
    int tila = map.contains("tila") ? map.take("tila").toInt() : Tosite::KIRJANPIDOSSA;
    QString otsikko = map.take("otsikko").toString();
    QVariantList rivit = map.take("rivit").toList();
    int kumppani = kumppaniMapista(map);
    QVariantList liita = map.take("liita").toList();
    QString sarja = map.take("sarja").toString();
    int tunniste = map.take("tunniste").toInt();
    QDate laskupvm = map.take("laskupvm").toDate();
    QDate erapvm = map.take("erapvm").toDate();
    QString viitenro = map.take("viite").toString();
    // EI take(): abkJournalImport jää mukaan tositteen omaan json-kenttään
    // (mapToJson(map) alla), samalla tavoin kuin kaikki muutkin tunnistamat-
    // tomat ylimääräiset avaimet -- tätä käytetään vain linkitaMatchCodet()-
    // laukaisuehdon toisena puolena.
    const bool onAbkPutkituonti = map.value(QStringLiteral("abkJournalImport")).toBool();


    Tilikausi kausi = kp()->tilikaudet()->tilikausiPaivalle(pvm);

    if( tunniste && paivitettavanTositeId) {
        // Tarkistetaan, pitääkö tunniste hakea uudelleen
        execSqlOrRollback(kysely, QString("SELECT sarja, alkaa FROM Tosite JOIN Tilikausi ON Tosite.pvm BETWEEN Tilikausi.alkaa AND Tilikausi.loppuu "
                             "WHERE Tosite.id=%1").arg(paivitettavanTositeId) );
        if( !kysely.next() || kysely.value("alkaa").toDate() != kausi.alkaa() || kysely.value("sarja").toString() != sarja )
            tunniste = 0;
    }
    if( tila < Tosite::KIRJANPIDOSSA)
        tunniste = 0;

    // Tunnisteen hakeminen
    // Myös poistetut (tila=0) tositteet otetaan mukaan maksimiin: poistettu
    // tosite säilyttää numeronsa, joten sitä ei saa antaa uudelleen toiselle
    // tositteelle (muuten samalla numerolla olisi sekä poistettu että voimassa
    // oleva tosite). Luonnoksilla tunniste on aina 0, joten ne eivät vaikuta.
    if( !tunniste && tila >= Tosite::KIRJANPIDOSSA) {
        if( sarja.isNull() )
            execSqlOrRollback(kysely, QString("SELECT MAX(tunniste) as tunniste FROM Tosite WHERE pvm BETWEEN '%1' AND '%2' AND sarja IS NULL AND (tila >= 100 OR tila = 0)")
                         .arg(kausi.alkaa().toString(Qt::ISODate)).arg(kausi.paattyy().toString(Qt::ISODate)));
        else
            execSqlOrRollback(kysely, QString("SELECT MAX(tunniste) as tunniste FROM Tosite WHERE pvm BETWEEN '%1' AND '%2' AND sarja='%3' AND (tila >= 100 OR tila = 0)")
                         .arg(kausi.alkaa().toString(Qt::ISODate)).arg(kausi.paattyy().toString(Qt::ISODate)).arg(sarja));
        if( kysely.next())
            tunniste = kysely.value("tunniste").toInt() + 1;
    }
    // Laskun numero ja viite
    if( map.contains("lasku") && !map.value("lasku").toMap().contains("numero") && tila >= Tosite::KIRJANPIDOSSA &&
            tyyppi >= TositeTyyppi::MYYNTILASKU && tyyppi <= TositeTyyppi::MAKSUMUISTUTUS) {
        // LaskuSeuraavaId käsitellään käsin, jotta ei tule päällekkäisiä numeroita
        // vaikka olisi monta instanssia. Kirjoitus samaan transaktioon, jotta
        // epäonnistunut tallennus ei polta numeroa; asetusten välimuisti
        // päivitetään vasta commitin jälkeen.
        qulonglong laskunumero = kp()->asetukset()->isoluku("LaskuSeuraavaId", 1);

        QSqlQuery laskunumerokysely( db());
        if( !laskunumerokysely.exec("SELECT arvo FROM Asetus WHERE avain='LaskuSeuraavaId'")) {
            db().rollback();
            throw SQLiteVirhe(laskunumerokysely);
        }

        if( laskunumerokysely.next()) {
            qulonglong haettu = laskunumerokysely.value(0).toULongLong();
            if( haettu > laskunumero)
                laskunumero = haettu;
        }
        qulonglong numerointialkaa = kp()->asetukset()->asetus("LaskuNumerointialkaa").toULongLong();
        if( numerointialkaa > laskunumero)
            laskunumero = numerointialkaa;

        QVariantMap laskumap = map.value("lasku").toMap();

        uusiLaskuSeuraavaId = QString::number(laskunumero + 1);
        QSqlQuery laskunumeroTallennus(db());
        laskunumeroTallennus.prepare("INSERT INTO Asetus (avain,arvo,muokattu) VALUES ('LaskuSeuraavaId',?,current_timestamp) "
                                     "ON CONFLICT (avain) DO UPDATE SET arvo = EXCLUDED.arvo, muokattu=current_timestamp");
        laskunumeroTallennus.addBindValue(uusiLaskuSeuraavaId);
        execOrRollback(laskunumeroTallennus);

        laskumap.insert("numero", laskunumero);

        if( viitenro.isEmpty()) {
            ViiteNumero viite(ViiteNumero::LASKU, laskunumero);
            laskumap.insert("viite", viite.viite() );
            viitenro = viite.viite();
        }
        map.insert("lasku", laskumap);
    }

    // Lisätään itse tosite
    QSqlQuery tositelisays(db());

    if( !laskupvm.isValid())
        laskupvm = pvm;

    if( paivitettavanTositeId ) {
        tositelisays.prepare("INSERT INTO Tosite (id, pvm, tyyppi, tila, tunniste, otsikko, kumppani, sarja, laskupvm, erapvm, viite, json) "
                             "VALUES (?,?,?,?,?,?,?,?,?,?,?,?) "
                             "ON CONFLICT(id) DO UPDATE "
                             "SET pvm=EXCLUDED.pvm, tyyppi=EXCLUDED.tyyppi, tila=EXCLUDED.tila, tunniste=EXCLUDED.tunniste, otsikko=EXCLUDED.otsikko, "
                             "kumppani=EXCLUDED.kumppani, sarja=EXCLUDED.sarja, laskupvm=EXCLUDED.laskupvm, erapvm=EXCLUDED.erapvm, viite=EXCLUDED.viite, json=EXCLUDED.json");

        tositelisays.addBindValue(paivitettavanTositeId);
    } else {
        tositelisays.prepare("INSERT INTO Tosite (pvm, tyyppi, tila, tunniste, otsikko, kumppani, sarja, laskupvm, erapvm, viite, json) "
                             "VALUES (?,?,?,?,?,?,?,?,?,?,?)");
    }
    tositelisays.addBindValue(pvm);
    tositelisays.addBindValue(tyyppi);
    tositelisays.addBindValue(tila);
    tositelisays.addBindValue(tunniste);
    tositelisays.addBindValue(otsikko);
    tositelisays.addBindValue(kumppani ? kumppani : QVariant());
    tositelisays.addBindValue(sarja);
    tositelisays.addBindValue(laskupvm);
    tositelisays.addBindValue(erapvm);
    tositelisays.addBindValue(viitenro);
    tositelisays.addBindValue( mapToJson(map) );
    execOrRollback(tositelisays);


    int tositeId = paivitettavanTositeId ? paivitettavanTositeId : tositelisays.lastInsertId().toInt();


    // Lisätään viennit
    QSet<int> vanhatviennit;
    if( paivitettavanTositeId) {
        execSqlOrRollback(kysely, QString("SELECT id FROM Vienti WHERE tosite=%1").arg(paivitettavanTositeId));
        while(kysely.next())
            vanhatviennit.insert(kysely.value(0).toInt());
    }

    int rivinumero = 0;
    bool onMatchCodeja = false;
    for( auto const& vientivar : viennit ) {
        QVariantMap vientimap = vientivar.toMap();
        if( !vientimap.value("matchCode").toString().trimmed().isEmpty())
            onMatchCodeja = true;

        // #1128: Käytetään importid-kenttää silloin kun tuodaan Kitupiikistä tietokantaa ja tämän takia pitää säilyttää
        // vientien id:t vaikka tositteiden id:t muuttuvat (sen takia että Kitupiikki käytti id:tä 0 tilinavauksessa
        int vientiid = paivitettavanTositeId ? vientimap.take("id").toInt() : vientimap.take("importid").toInt();
        QDate vientipvm = vientimap.take("pvm").toDate();
        int tili = vientimap.take("tili").toInt();
        int kohdennus = vientimap.take("kohdennus").toInt();
        QString selite = vientimap.take("selite").toString();
        qlonglong debet = qRound64( vientimap.take("debet").toDouble() * 100 );
        qlonglong kredit =  qRound64( vientimap.take("kredit").toDouble() * 100);
        QVariantList merkkaukset = vientimap.take("merkkaukset").toList();
        int kumppani = kumppaniMapista(vientimap);
        QDate jaksoalkaa = vientimap.take("jaksoalkaa").toDate();
        QDate jaksoloppuu = vientimap.take("jaksoloppuu").toDate();
        int vientityyppi = vientimap.take("tyyppi").toInt();
        double alvprosentti = vientimap.value("alvprosentti",0.0).toDouble();
        vientimap.take("alvprosentti");
        int alvkoodi = vientimap.take("alvkoodi").toInt();
        int eraid = vientimap.take("era").toMap().value("id").toInt();
        QString arkistotunnus = vientimap.take("arkistotunnus").toString();

        rivinumero++;

        if( vientiid ) {
            if( !vanhatviennit.contains(vientiid)) {
                db().rollback();
                throw SQLiteVirhe("Virheellinen viennin id", 206);
            }
            vanhatviennit.remove(vientiid);
            kysely.prepare("INSERT INTO Vienti (id, tosite, pvm, tili, kohdennus, selite, debetsnt, kreditsnt, eraid, json, alvkoodi, alvprosentti, rivi, kumppani, jaksoalkaa, jaksoloppuu, tyyppi, arkistotunnus) "
                           "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
                           "ON CONFLICT (id) DO UPDATE SET tosite=EXCLUDED.tosite, pvm=EXCLUDED.pvm, tili=EXCLUDED.tili, kohdennus=EXCLUDED.kohdennus,"
                           "selite=EXCLUDED.selite, debetsnt=EXCLUDED.debetsnt, kreditsnt=EXCLUDED.kreditsnt, eraid=EXCLUDED.eraid,"
                           "json=EXCLUDED.json, alvkoodi=EXCLUDED.alvkoodi, alvprosentti=EXCLUDED.alvprosentti, rivi=EXCLUDED.rivi,"
                           "kumppani=EXCLUDED.kumppani, jaksoalkaa=EXCLUDED.jaksoalkaa, jaksoloppuu=EXCLUDED.jaksoloppuu,"
                           "tyyppi=EXCLUDED.tyyppi, arkistotunnus=EXCLUDED.arkistotunnus");
            kysely.addBindValue( vientiid );
        } else {
            kysely.prepare("INSERT INTO Vienti (tosite, pvm, tili, kohdennus, selite, debetsnt, kreditsnt, eraid, json, alvkoodi, alvprosentti, rivi, kumppani, jaksoalkaa, jaksoloppuu, tyyppi, arkistotunnus) "
                           "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) ");
        }
        kysely.addBindValue(tositeId);
        kysely.addBindValue(vientipvm);
        kysely.addBindValue(tili);
        kysely.addBindValue(kohdennus);
        kysely.addBindValue(selite);

        kysely.addBindValue( debet ? debet : QVariant());
        kysely.addBindValue( kredit ? kredit : QVariant());

        kysely.addBindValue( eraid > 0 ? eraid : QVariant());
        kysely.addBindValue( mapToJson(vientimap) );
        kysely.addBindValue( alvkoodi );
        kysely.addBindValue( alvkoodi ? QString::number(alvprosentti,'f',2) : QVariant());
        kysely.addBindValue( rivinumero );
        kysely.addBindValue( kumppani ? kumppani : QVariant());
        kysely.addBindValue( jaksoalkaa );
        kysely.addBindValue( jaksoloppuu );
        kysely.addBindValue( vientityyppi );
        kysely.addBindValue( arkistotunnus );

        execOrRollback(kysely);


        if( !vientiid)
            vientiid = kysely.lastInsertId().toInt();

        // Uusi erä käyttöön
        if( eraid == Kitsas::UUSI_ERA)
            execSqlOrRollback(kysely, QString("UPDATE Vienti SET eraid=%1 WHERE id=%1").arg(vientiid) );

        if( vientiid )
            execSqlOrRollback(kysely, QString("DELETE FROM Merkkaus WHERE vienti=%1").arg(vientiid));

        // Merkkaukset
        for(const auto& merkkaus : merkkaukset) {
            execSqlOrRollback(kysely, QString("INSERT INTO Merkkaus(vienti,kohdennus) VALUES (%1,%2)")
                        .arg(vientiid)
                        .arg(merkkaus.toInt()));
        }

    }

    // Kiinnitetään esilähetetyt liitteet
    for(const auto& liite : liita)
        execSqlOrRollback(kysely, QString("UPDATE Liite SET tosite=%1 WHERE id=%2")
                    .arg(tositeId).arg(liite.toInt()) );

    if( paivitettavanTositeId )
        execSqlOrRollback(kysely, QString("DELETE FROM Rivi WHERE tosite=%1").arg(paivitettavanTositeId));

    kysely.prepare("INSERT INTO Rivi(tosite,rivi,tuote,myyntikpl,ostokpl, ahinta, json) VALUES (?,?,?,?,?,?,?) ");
    for(int rivi=0; rivi < rivit.count(); rivi++)
    {
        QVariantMap rmap = rivit.at(rivi).toMap();
        kysely.addBindValue(tositeId);
        kysely.addBindValue(rivi + 1);
        kysely.addBindValue(rmap.take("tuote").toString());
        kysely.addBindValue(rmap.take("myyntikpl").toDouble());
        kysely.addBindValue(rmap.take("ostokpl").toDouble());
        kysely.addBindValue(rmap.take("ahinta").toDouble());
        kysely.addBindValue( mapToJson(rmap) );
        execOrRollback(kysely);
    }


    // Poistettujen poistamiset
    for(int poistoid : vanhatviennit)
        execSqlOrRollback(kysely, QString("DELETE FROM Vienti WHERE id=%1").arg(poistoid));


    // Lisätään lokitieto
    kysely.prepare("INSERT INTO Tositeloki (tosite, tila, data) VALUES (?,?,?)");
    kysely.addBindValue(tositeId);
    kysely.addBindValue(tila);
    kysely.addBindValue(lokiin);
    execOrRollback(kysely);


    if( !db().commit()) {
        db().rollback();
        throw SQLiteVirhe(db().lastError().text());
    }

    // Laskunumeron välimuisti päivitetään vasta kun tallennus on varmasti
    // onnistunut, jotta epäonnistunut tallennus ei polta juoksevaa numeroa.
    if( !uusiLaskuSeuraavaId.isEmpty())
        kp()->asetukset()->aseta("LaskuSeuraavaId", uusiLaskuSeuraavaId);

    // Tapahtuu vasta päätallennuksen oman transaktion ulkopuolella, omana
    // operaationaan -- virhe tässä ei saa viedä onnistunutta tallennusta
    // mukanaan (ks. linkitaMatchCodet()-dokumentaatio). Ajetaan kun
    // tositteella on vähintään yksi matchCode-kentän sisältävä vienti TAI
    // tosite on itse merkitty abkJournalImport-putkituonniksi (CsvTuonti
    // asettaa tämän kun CSV:n otsikossa on ABK_MATCH_CODE-sarake, vaikka
    // jokainen solu siinä olisikin tyhjä -- esim. kuukausi, jolta ei vielä
    // ole yhtään täsmäytettyä riviä). EI aina, koska moni AO/BO-rivi (käsin
    // tehty muistiotosite, Tilinavaus/Siirtosaldo-avaussaldo) on
    // tarkoituksella ilman eraa, eikä sitä saa yllättäen alkaa näyttää
    // avoimena laskuna /myyntilaskut|ostolaskut-listoilla tai
    // maksuperusteisessa alv:ssa pelkästä tallennuksesta.
    if( onMatchCodeja || onAbkPutkituonti) {
        try {
            linkitaMatchCodet(tositeId);
            kirjaaMaksuperusteinenTaydennys(tositeId);
        } catch( const std::exception& e) {
            qWarning() << "linkitaMatchCodet epaonnistui tositteelle" << tositeId << ":" << e.what();
        } catch(...) {
            qWarning() << "linkitaMatchCodet epaonnistui tositteelle" << tositeId << "(tuntematon virhe)";
        }
    }

    return tositeId;
}

namespace {

struct MatchRivi {
    int id = 0;
    int tili = 0;
    int tyyppi = 0;
    int eraid = 0;      // 0 == NULL
    qlonglong debet = 0;
    qlonglong kredit = 0;
    QString tilityyppi;
    QStringList koodit;
};

QStringList jaaMatchKoodit(const QString& matchCode)
{
    QStringList tulos;
    for( QString osa : matchCode.split(QStringLiteral(" || "))) {
        osa = osa.trimmed();
        if( !osa.isEmpty())
            tulos.append(osa);
    }
    return tulos;
}

MatchRivi lueMatchRivi(QSqlQuery& kysely)
{
    MatchRivi r;
    r.id = kysely.value(0).toInt();
    r.tili = kysely.value(1).toInt();
    r.tyyppi = kysely.value(2).toInt();
    r.eraid = kysely.value(3).toInt();
    r.debet = kysely.value(4).toLongLong();
    r.kredit = kysely.value(5).toLongLong();
    const QVariantMap json = QJsonDocument::fromJson(kysely.value(6).toByteArray()).toVariant().toMap();
    r.tilityyppi = kysely.value(7).toString();
    r.koodit = jaaMatchKoodit(json.value(QStringLiteral("matchCode")).toString());
    return r;
}

const char* MATCHRIVI_SARAKKEET =
    "Vienti.id, Vienti.tili, Vienti.tyyppi, COALESCE(Vienti.eraid,0), "
    "COALESCE(Vienti.debetsnt,0), COALESCE(Vienti.kreditsnt,0), COALESCE(Vienti.json,''), "
    "COALESCE(Tili.tyyppi,'') ";

} // namespace

void TositeRoute::linkitaMatchCodet(int tositeId)
{
    QSqlQuery kysely(db());

    // Tositteen T kaikki viennit (ei vain AO/BO -- askeleet 3 ja 4 tarvitsevat
    // myos muita tileja, esim. eraid-viitteen kohteen tyypitysta varten).
    QList<MatchRivi> tositteenViennit;
    kysely.prepare(QString("SELECT %1 FROM Vienti "
                            "LEFT OUTER JOIN Tili ON Vienti.tili = Tili.numero "
                            "WHERE Vienti.tosite = ?").arg(MATCHRIVI_SARAKKEET));
    kysely.addBindValue(tositeId);
    if( !kysely.exec()) {
        qWarning() << "linkitaMatchCodet: tositteen vientien haku epaonnistui" << kysely.lastError().text();
        return;
    }
    while( kysely.next())
        tositteenViennit.append(lueMatchRivi(kysely));

    // ASKEL 1: (koodi,tili)-avaimet AO/BO-tileilta, joilla on koodeja.
    // Sama koodi voi esiintya myos kulu-/alv-/valitileilla (esim. 10157-
    // datan bugi), mutta niita ei linkiteta -- vain AO/BO osallistuu.
    QList<QPair<QString,int>> avaimet;
    for( const MatchRivi& r : std::as_const(tositteenViennit)) {
        if( r.tilityyppi != QLatin1String("AO") && r.tilityyppi != QLatin1String("BO"))
            continue;
        for( const QString& koodi : r.koodit) {
            const QPair<QString,int> avain(koodi, r.tili);
            if( !avaimet.contains(avain))
                avaimet.append(avain);
        }
    }

    static const QRegularExpression pgRe(QStringLiteral("__PG:(\\d+)\\s*$"));

    for( const auto& avain : std::as_const(avaimet)) {
        const QString koodi = avain.first;
        const int tili = avain.second;

        // ASKEL 2: kaikki elavat viennit koko kirjanpidossa samalla tililla,
        // joiden koodeihin kuuluu tama koodi.
        QList<MatchRivi> jasenet;
        kysely.prepare(QString("SELECT %1 FROM Vienti "
                                "JOIN Tosite ON Vienti.tosite = Tosite.id "
                                "LEFT OUTER JOIN Tili ON Vienti.tili = Tili.numero "
                                "WHERE Vienti.tili = ? AND Tosite.tila >= 100").arg(MATCHRIVI_SARAKKEET));
        kysely.addBindValue(tili);
        if( !kysely.exec()) {
            qWarning() << "linkitaMatchCodet: jasenten haku epaonnistui" << kysely.lastError().text();
            continue;
        }
        while( kysely.next()) {
            MatchRivi r = lueMatchRivi(kysely);
            if( r.koodit.contains(koodi))
                jasenet.append(r);
        }
        std::sort(jasenet.begin(), jasenet.end(), [](const MatchRivi& a, const MatchRivi& b) { return a.id < b.id; });

        QList<MatchRivi> multi, single;
        for( const MatchRivi& r : std::as_const(jasenet)) {
            if( r.koodit.count() > 1)
                multi.append(r);
            else
                single.append(r);
        }

        const QRegularExpressionMatch pgMatch = pgRe.match(koodi);

        int eraTavoite = 0;
        QHash<int,MatchRivi> joukko;
        for( const MatchRivi& r : std::as_const(single))
            joukko.insert(r.id, r);

        if( pgMatch.hasMatch()) {
            // a) PG-koodi: kohde on pg-tositteen ensimmainen (pienin id) elava
            // vienti samalla tililla.
            const int pgTositeId = pgMatch.captured(1).toInt();
            kysely.prepare(QString("SELECT %1 FROM Vienti "
                                    "JOIN Tosite ON Vienti.tosite = Tosite.id "
                                    "LEFT OUTER JOIN Tili ON Vienti.tili = Tili.numero "
                                    "WHERE Vienti.tosite = ? AND Vienti.tili = ? AND Tosite.tila >= 100 "
                                    "ORDER BY Vienti.id LIMIT 1").arg(MATCHRIVI_SARAKKEET));
            kysely.addBindValue(pgTositeId);
            kysely.addBindValue(tili);
            if( !kysely.exec() || !kysely.next())
                continue;   // skipped: pg-kohdetta ei loytynyt
            const MatchRivi kohde = lueMatchRivi(kysely);
            eraTavoite = kohde.eraid ? kohde.eraid : kohde.id;
            joukko.insert(kohde.id, kohde);
        } else if( multi.count() > 1) {
            continue;   // skipped: monta-moneen, ei ilmaistavissa
        } else {
            const bool onDebetPuoli = std::any_of(jasenet.cbegin(), jasenet.cend(), [](const MatchRivi& r) { return r.debet > 0; });
            const bool onKreditPuoli = std::any_of(jasenet.cbegin(), jasenet.cend(), [](const MatchRivi& r) { return r.kredit > 0; });
            if( jasenet.count() < 2 || !onDebetPuoli || !onKreditPuoli)
                continue;   // vain toinen puoli kirjattu viela

            // KORJATTU (autobook-cloud-00378-ptg, commit 8904aee0): kun ei ole
            // monta-koodisia jasenia, ankkuriksi EI saa valita pelkastaan
            // pienimman id:n jasenta -- jos maksu tuodaan ennen laskua (tai
            // lasku tuodaan uudelleen suuremmalla id:lla), maksu tulisi
            // virheellisesti eraksi eika lasku koskaan saisi tyyppia
            // 202/102 eika naky laskulistoilla. Ankkuri on sen sijaan
            // "lasku-puolen" (AO-debet tai BO-kredit) ensimmainen jasen, tai
            // jos sellaista ei ole, pienimman id:n jasen. era = AINA
            // ankkurin oma id (ei koskaan ankkurin eraid, ei edes multi-
            // tapauksessa).
            const QString tilityyppi = jasenet.isEmpty() ? QString() : jasenet.first().tilityyppi;
            auto onLaskuPuoli = [&tilityyppi](const MatchRivi& r) {
                return (tilityyppi == QLatin1String("AO") && r.debet > 0) ||
                       (tilityyppi == QLatin1String("BO") && r.kredit > 0);
            };
            MatchRivi ankkuri;
            if( !multi.isEmpty()) {
                ankkuri = multi.first();
            } else {
                auto it = std::find_if(jasenet.cbegin(), jasenet.cend(), onLaskuPuoli);
                ankkuri = (it != jasenet.cend()) ? *it : jasenet.first();
            }
            eraTavoite = ankkuri.id;
            joukko.insert(ankkuri.id, ankkuri);
        }

        for( auto it = joukko.cbegin(); it != joukko.cend(); ++it) {
            const MatchRivi& jasen = it.value();
            if( jasen.eraid == eraTavoite)
                continue;
            kysely.prepare("SELECT json FROM Vienti WHERE id=?");
            kysely.addBindValue(jasen.id);
            if( !kysely.exec() || !kysely.next())
                continue;
            QVariantMap json = QJsonDocument::fromJson(kysely.value(0).toByteArray()).toVariant().toMap();
            json.remove(QStringLiteral("specialMarker1"));
            kysely.prepare("UPDATE Vienti SET eraid=?, json=? WHERE id=?");
            kysely.addBindValue(eraTavoite);
            kysely.addBindValue(QString::fromUtf8(QJsonDocument::fromVariant(json).toJson(QJsonDocument::Compact)));
            kysely.addBindValue(jasen.id);
            kysely.exec();
        }
    }

    // ASKEL 3: tositteen T viela avoimet (eraton) AO-debet/BO-kredit -rivit
    // saavat oman era-numeronsa.
    kysely.prepare(QString("SELECT Vienti.id FROM Vienti "
                            "LEFT OUTER JOIN Tili ON Vienti.tili = Tili.numero "
                            "WHERE Vienti.tosite = ? AND Vienti.eraid IS NULL AND Vienti.tyyppi = 0 AND "
                            "((Tili.tyyppi='AO' AND COALESCE(Vienti.debetsnt,0) > 0) OR "
                            " (Tili.tyyppi='BO' AND COALESCE(Vienti.kreditsnt,0) > 0))"));
    kysely.addBindValue(tositeId);
    QList<int> omaEra;
    if( kysely.exec()) {
        while( kysely.next())
            omaEra.append(kysely.value(0).toInt());
    }
    for( int id : std::as_const(omaEra)) {
        kysely.prepare("UPDATE Vienti SET eraid=? WHERE id=? AND eraid IS NULL");
        kysely.addBindValue(id);
        kysely.addBindValue(id);
        kysely.exec();
    }

    // ASKEL 4: laskun/ostolaskun rivin tyypitys. Kandidaatit: tositteen T
    // viennit seka jokainen niiden eraid-viitteen kohde (voi olla toisessa
    // tositteessa).
    QSet<int> kandidaatit;
    kysely.prepare("SELECT id, eraid FROM Vienti WHERE tosite=?");
    kysely.addBindValue(tositeId);
    if( kysely.exec()) {
        while( kysely.next()) {
            kandidaatit.insert(kysely.value(0).toInt());
            if( !kysely.value(1).isNull())
                kandidaatit.insert(kysely.value(1).toInt());
        }
    }
    for( int id : std::as_const(kandidaatit)) {
        kysely.prepare("SELECT Vienti.eraid, Vienti.tyyppi, COALESCE(Vienti.debetsnt,0), COALESCE(Vienti.kreditsnt,0), COALESCE(Tili.tyyppi,'') "
                       "FROM Vienti LEFT OUTER JOIN Tili ON Vienti.tili=Tili.numero WHERE Vienti.id=?");
        kysely.addBindValue(id);
        if( !kysely.exec() || !kysely.next())
            continue;
        const int eraid = kysely.value(0).isNull() ? 0 : kysely.value(0).toInt();
        const int tyyppi = kysely.value(1).toInt();
        const qlonglong debet = kysely.value(2).toLongLong();
        const qlonglong kredit = kysely.value(3).toLongLong();
        const QString tilityyppi = kysely.value(4).toString();

        // Tyypitetaan vain kun rivi ON itse oman eransa ankkuri (eraid==id)
        // eika sille ole viela tyyppia -- ei koskaan ylikirjoiteta.
        if( eraid != id || tyyppi != 0)
            continue;

        int uusiTyyppi = 0;
        if( tilityyppi == QLatin1String("AO") && debet > 0)
            uusiTyyppi = TositeVienti::MYYNTI + TositeVienti::VASTAKIRJAUS;
        else if( tilityyppi == QLatin1String("BO") && kredit > 0)
            uusiTyyppi = TositeVienti::OSTO + TositeVienti::VASTAKIRJAUS;

        if( uusiTyyppi) {
            kysely.prepare("UPDATE Vienti SET tyyppi=? WHERE id=?");
            kysely.addBindValue(uusiTyyppi);
            kysely.addBindValue(id);
            kysely.exec();
        }
    }
}

void TositeRoute::kirjaaMaksuperusteinenTaydennys(int tositeId)
{
    QSqlQuery kysely(db());

    // Tositteen T kaikki erat, joihin jokin SEN OMA vienti kuuluu (ei vain
    // T:n omat AO/BO-rivit): jos T on MAKSU joka linkittyi juuri olemassa
    // olevaan laskun eraan, T:n oma eraid loytyy tasta. Jos T on sen sijaan
    // LASKU (ankkuri), ja sen eraan on jo aiemmin -- esim. pankki-CSV tuotu
    // ENNEN lasku-CSV:ta -- linkittynyt maksuja TOISILLA tositteilla, ne
    // maksut eivat koskaan nayttaydy "T:n omina maksuriveina", koska ne
    // asuvat fyysisesti eri tositteella. Siksi haetaan KAIKKI maksut joka
    // eralta, ei vain T:lla olevat (autobook-cloud-00381-8xm: payment-first
    // import-jarjestys, esim. S4/S2).
    kysely.prepare("SELECT DISTINCT eraid FROM Vienti WHERE tosite=? AND eraid IS NOT NULL");
    kysely.addBindValue(tositeId);
    if( !kysely.exec()) {
        qWarning() << "kirjaaMaksuperusteinenTaydennys: erien haku epaonnistui" << kysely.lastError().text();
        return;
    }
    QList<int> erat;
    while( kysely.next())
        erat.append(kysely.value(0).toInt());

    struct Maksu { int id; int eraid; qlonglong debet; qlonglong kredit; QDate pvm; QString selite; int kumppani; int tosite; };
    QList<Maksu> maksut;
    for( int eraid : std::as_const(erat)) {
        kysely.prepare("SELECT Vienti.id, Vienti.eraid, COALESCE(Vienti.debetsnt,0), COALESCE(Vienti.kreditsnt,0), "
                        "Vienti.pvm, COALESCE(Vienti.selite,''), COALESCE(Vienti.kumppani,0), Vienti.tosite "
                        "FROM Vienti LEFT OUTER JOIN Tili ON Vienti.tili=Tili.numero "
                        "WHERE Vienti.eraid=? AND Vienti.id<>Vienti.eraid AND (Tili.tyyppi='AO' OR Tili.tyyppi='BO')");
        kysely.addBindValue(eraid);
        if( !kysely.exec()) {
            qWarning() << "kirjaaMaksuperusteinenTaydennys: maksurivien haku epaonnistui" << kysely.lastError().text();
            continue;
        }
        while( kysely.next()) {
            maksut.append({ kysely.value(0).toInt(), kysely.value(1).toInt(), kysely.value(2).toLongLong(),
                             kysely.value(3).toLongLong(), kysely.value(4).toDate(), kysely.value(5).toString(),
                             kysely.value(6).isNull() ? 0 : kysely.value(6).toInt(), kysely.value(7).toInt() });
        }
    }
    for( const Maksu& maksu : std::as_const(maksut)) {
        // Ankkuri = laskun oma AO/BO-rivi (eraid == oma id), jonka tositteella
        // mahdolliset kohdentamaton-koodiset (400-499) rivit asuvat.
        kysely.prepare("SELECT tosite, COALESCE(debetsnt,0), COALESCE(kreditsnt,0), COALESCE(json,'') FROM Vienti WHERE id=?");
        kysely.addBindValue(maksu.eraid);
        if( !kysely.exec() || !kysely.next())
            continue;
        const int laskuTositeId = kysely.value(0).toInt();
        const qlonglong ankkuriDebet = kysely.value(1).toLongLong();
        const qlonglong ankkuriKredit = kysely.value(2).toLongLong();
        const qlonglong asentit = ankkuriDebet - ankkuriKredit;
        if( !asentit)
            continue;
        // ankkurin oma abkDoc (CSV:n "Tosite"-sarake) -- jos asetettu, vain
        // SAMAN dokumentin kohdentamaton-rivit saavat osallistua, etteivat
        // yhteen CsvTuonti-tositteeseen kootut MONET dokumentit sekoitu
        // keskenaan (autobook-cloud-00381-8xm). Jos ei asetettu (esim. kasin
        // tehty tosite), kaytetaan koko tositteen kohdentamaton-riveja, kuten
        // aiemmin.
        const QVariantMap ankkuriJson = QJsonDocument::fromJson(kysely.value(3).toByteArray()).toVariant().toMap();
        const QString ankkuriAbkDoc = ankkuriJson.value(QStringLiteral("abkDoc")).toString();

        const qlonglong omaSentit = maksu.kredit - maksu.debet;
        const double osuusErasta = static_cast<double>(omaSentit) / static_cast<double>(asentit);
        if( qAbs(osuusErasta) < 1e-5)
            continue;

        kysely.prepare("SELECT id, tili, COALESCE(debetsnt,0), COALESCE(kreditsnt,0), COALESCE(alvkoodi,0), "
                        "COALESCE(alvprosentti,'0'), eraid, COALESCE(json,'') FROM Vienti WHERE tosite=? AND CAST(COALESCE(alvkoodi,0) AS INTEGER)/100=4");
        kysely.addBindValue(laskuTositeId);
        if( !kysely.exec())
            continue;
        struct Pending { int id; int tili; qlonglong debet; qlonglong kredit; int alvkoodi; QString prosentti; int eraid; QString abkDoc; };
        QList<Pending> pendingRivit;
        while( kysely.next()) {
            const QVariantMap pJson = QJsonDocument::fromJson(kysely.value(7).toByteArray()).toVariant().toMap();
            Pending p{ kysely.value(0).toInt(), kysely.value(1).toInt(), kysely.value(2).toLongLong(),
                       kysely.value(3).toLongLong(), kysely.value(4).toInt(), kysely.value(5).toString(),
                       kysely.value(6).isNull() ? 0 : kysely.value(6).toInt(), pJson.value(QStringLiteral("abkDoc")).toString() };
            if( !ankkuriAbkDoc.isEmpty() && p.abkDoc != ankkuriAbkDoc)
                continue;
            pendingRivit.append(p);
        }
        for( const Pending& p : std::as_const(pendingRivit)) {
            const qlonglong pendingDelta = p.kredit - p.debet;
            const qlonglong sentit = qRound64(osuusErasta * static_cast<double>(pendingDelta));
            if( !sentit)
                continue;

            // 418 (MAKSUPERUSTEINEN_MYYNTI+KOHDENTAMATON) -> 118
            // (MAKSUPERUSTEINEN_MYYNTI+ALVKIRJAUS); 428 -> 228, samaan tapaan.
            const int reaaliKoodi = (p.alvkoodi % 100) + (p.alvkoodi >= AlvKoodi::MAKSUPERUSTEINEN_OSTO + AlvKoodi::MAKSUPERUSTEINEN_KOHDENTAMATON
                                                           ? AlvKoodi::ALVVAHENNYS : AlvKoodi::ALVKIRJAUS);
            const int reaaliTili = kp()->tilit()->tiliTyypilla(
                        p.tili == kp()->tilit()->tiliTyypilla(TiliLaji::KOHDENTAMATONALVVELKA).numero()
                        ? TiliLaji::ALVVELKA : TiliLaji::ALVSAATAVA).numero();
            if( !reaaliTili)
                continue;

            const QString selite = maksu.selite;
            const QString merkintaJson = QString("{\"maksuperusteTaydennys\":{\"maksu\":%1,\"pending\":%2}}")
                    .arg(maksu.id).arg(p.id);

            // Idempotenssi: etsitaan taman (maksu,pending)-parin aiemmin
            // luomat rivit maksun OMALTA tositteelta ja paivitetaan ne
            // paikalleen sen sijaan etta luotaisiin uudet joka tallennuksella.
            auto etsiAiempi = [&](int tili) -> int {
                QSqlQuery haku(db());
                haku.prepare("SELECT id FROM Vienti WHERE tosite=? AND tili=? AND "
                             "json LIKE '%\"maksu\":' || ? || ',\"pending\":' || ? || '%'");
                haku.addBindValue(maksu.tosite);
                haku.addBindValue(tili);
                haku.addBindValue(maksu.id);
                haku.addBindValue(p.id);
                if( haku.exec() && haku.next())
                    return haku.value(0).toInt();
                return 0;
            };

            const int pendingRiviId = etsiAiempi(p.tili);
            const int reaaliRiviId = etsiAiempi(reaaliTili);

            // Pending-tilin rivi (TILITYS, sama era kuin pending-rivilla jo on).
            {
                const qlonglong debet = sentit > 0 ? sentit : 0;
                const qlonglong kredit = sentit < 0 ? -sentit : 0;
                if( pendingRiviId) {
                    kysely.prepare("UPDATE Vienti SET pvm=?, debetsnt=?, kreditsnt=?, selite=?, json=? WHERE id=?");
                    kysely.addBindValue(maksu.pvm);
                    kysely.addBindValue(debet ? QVariant(debet) : QVariant());
                    kysely.addBindValue(kredit ? QVariant(kredit) : QVariant());
                    kysely.addBindValue(selite);
                    kysely.addBindValue(merkintaJson);
                    kysely.addBindValue(pendingRiviId);
                } else {
                    QSqlQuery rivino(db());
                    rivino.prepare("SELECT COALESCE(MAX(rivi),0)+1 FROM Vienti WHERE tosite=?");
                    rivino.addBindValue(maksu.tosite);
                    const int rivi = (rivino.exec() && rivino.next()) ? rivino.value(0).toInt() : 1;

                    kysely.prepare("INSERT INTO Vienti(tosite,pvm,tili,selite,debetsnt,kreditsnt,eraid,alvkoodi,alvprosentti,rivi,json) "
                                    "VALUES (?,?,?,?,?,?,?,?,?,?,?)");
                    kysely.addBindValue(maksu.tosite);
                    kysely.addBindValue(maksu.pvm);
                    kysely.addBindValue(p.tili);
                    kysely.addBindValue(selite);
                    kysely.addBindValue(debet ? QVariant(debet) : QVariant());
                    kysely.addBindValue(kredit ? QVariant(kredit) : QVariant());
                    kysely.addBindValue(p.eraid ? QVariant(p.eraid) : QVariant());
                    kysely.addBindValue(AlvKoodi::TILITYS);
                    kysely.addBindValue(p.prosentti);
                    kysely.addBindValue(rivi);
                    kysely.addBindValue(merkintaJson);
                }
                if( !kysely.exec())
                    qWarning() << "kirjaaMaksuperusteinenTaydennys: pending-rivin kirjoitus epaonnistui" << kysely.lastError().text();
            }
            // Reaalitilin rivi (todellinen alv-kirjaus, koodi 118/228).
            {
                const qlonglong debet = sentit < 0 ? -sentit : 0;
                const qlonglong kredit = sentit > 0 ? sentit : 0;
                if( reaaliRiviId) {
                    kysely.prepare("UPDATE Vienti SET pvm=?, debetsnt=?, kreditsnt=?, selite=?, json=? WHERE id=?");
                    kysely.addBindValue(maksu.pvm);
                    kysely.addBindValue(debet ? QVariant(debet) : QVariant());
                    kysely.addBindValue(kredit ? QVariant(kredit) : QVariant());
                    kysely.addBindValue(selite);
                    kysely.addBindValue(merkintaJson);
                    kysely.addBindValue(reaaliRiviId);
                } else {
                    QSqlQuery rivino(db());
                    rivino.prepare("SELECT COALESCE(MAX(rivi),0)+1 FROM Vienti WHERE tosite=?");
                    rivino.addBindValue(maksu.tosite);
                    const int rivi = (rivino.exec() && rivino.next()) ? rivino.value(0).toInt() : 1;

                    kysely.prepare("INSERT INTO Vienti(tosite,pvm,tili,selite,debetsnt,kreditsnt,alvkoodi,alvprosentti,rivi,json) "
                                    "VALUES (?,?,?,?,?,?,?,?,?,?)");
                    kysely.addBindValue(maksu.tosite);
                    kysely.addBindValue(maksu.pvm);
                    kysely.addBindValue(reaaliTili);
                    kysely.addBindValue(selite);
                    kysely.addBindValue(debet ? QVariant(debet) : QVariant());
                    kysely.addBindValue(kredit ? QVariant(kredit) : QVariant());
                    kysely.addBindValue(reaaliKoodi);
                    kysely.addBindValue(p.prosentti);
                    kysely.addBindValue(rivi);
                    kysely.addBindValue(merkintaJson);
                }
                if( !kysely.exec())
                    qWarning() << "kirjaaMaksuperusteinenTaydennys: reaalirivin kirjoitus epaonnistui" << kysely.lastError().text();
            }
        }
    }
}

QVariantList TositeRoute::lokinpurku(QSqlQuery &kysely) const
{
    QVariantList lista;
    while( kysely.next()) {
        // Sijoitetaan ensin json-kenttä
        QVariantMap map;
        map.insert("data", QJsonDocument::fromJson( kysely.value("data").toString().toUtf8() ).toVariant().toMap());
        map.insert("aika", kysely.value("aika"));
        map.insert("tila", kysely.value("tila"));
        lista.append(map);
    }
    return lista;
}

QVariant TositeRoute::hae(int tositeId)
{
    QSqlQuery kysely(db());
    if( tositeId > 0)
        kysely.exec(QString("SELECT tosite.id as id, pvm, tyyppi, tila, tunniste, sarja, otsikko, Tosite.laskupvm, Tosite.erapvm, Tosite.viite, tosite.json as json, "
                        "tosite.kumppani as kumppani FROM Tosite "
                        "WHERE tosite.id=%1").arg(tositeId));
    else
        kysely.exec(QString("SELECT tosite.id as id, tosite.pvm as pvm, tosite.tyyppi as tosite, tila, tunniste, sarja, otsikko, Tosite.laskupvm, Tosite.erapvm, Tosite.viite, tosite.json as json, "
                        "tosite.kumppani as kumppani FROM Vienti JOIN Tosite ON Vienti.tosite=Tosite.id "
                        "WHERE vienti.id=%1").arg(0-tositeId));


    QVariantMap tosite = resultMap(kysely);

    const int kumppaniId = tosite.value("kumppani").toInt();
    if( kumppaniId ) {
        kysely.exec(QString("SELECT * FROM Kumppani WHERE id=%1").arg(kumppaniId));
        tosite.insert("kumppani", resultMap(kysely));
    }

    tositeId = tosite.value("id").toInt();

    // Viennit
    kysely.exec(QString("SELECT vienti.id as id, tyyppi, pvm, tili, kohdennus, selite, debetsnt, kreditsnt, eraid as era_id, alvprosentti, alvkoodi, "
                "kumppani.id as kumppani_id, kumppani.nimi as kumppani_nimi, jaksoalkaa, jaksoloppuu, arkistotunnus, vienti.json as json FROM Vienti "
                "LEFT OUTER JOIN kumppani ON vienti.kumppani=kumppani.id "
                "WHERE tosite=%1 ORDER BY rivi").arg(tositeId) );
    QVariantList viennit = resultList(kysely);
    taydennaEratJaMerkkaukset(viennit);
    tosite.insert("viennit", viennit);

    // Liitteet
    kysely.exec(QString("SELECT id, nimi, roolinimi, tyyppi, json FROM Liite WHERE tosite=%1").arg(tositeId));
    tosite.insert("liitteet", resultList(kysely));

    // Rivit
    kysely.exec(QString("SELECT tuote, myyntikpl, ostokpl, ahinta, json FROM Rivi WHERE tosite=%1")
                .arg(tositeId));
    tosite.insert("rivit", resultList(kysely));

    // Loki
    kysely.exec(QString("SELECT aika, tila, data FROM Tositeloki WHERE tosite=%1 ORDER BY aika DESC")
                .arg(tositeId));        
    tosite.insert("loki", lokinpurku(kysely));

    return tosite;
}

int TositeRoute::kumppaniMapista(QVariantMap &map)
{
    int kumppaniId = 0;

    QVariantMap kumppani = map.take("kumppani").toMap();
    if( kumppani.isEmpty())
        return 0;

    if( kumppani.contains("id"))
        kumppaniId = kumppani.value("id").toInt();

    const QString& nimi = kumppani.value("nimi").toString();
    if( !kumppaniId && nimi.isEmpty() )
        return 0;

    // Myyjän ALV-tunnus on kumppanikartassa (vanhoissa kutsuissa ulkona).
    // Jos tunnus on, se ratkaisee: nimi-välimuistia ja IBANia (joka voi olla
    // factoring-yhtiön) ei käytetä, ja nimiosuman tunnus ei saa olla eri
    QString alv = kumppani.value("alvtunnus").toString();
    if( alv.isEmpty()) alv = map.value("alvtunnus").toString();
    alv.remove(' ').remove('-').remove(QChar(0x00A0));
    if( alv.length() <= 2) alv.clear();   // pelkkä maatunnus ("FI") ei ole tunnus
    const QString alvNormSql = "upper(replace(replace(replace(alvtunnus,' ',''),'-',''),char(160),''))";

    if( !kumppaniId && alv.isEmpty() && kumppaniCache_.contains(nimi))
        kumppaniId = kumppaniCache_.value(nimi);

    QSqlQuery kumppaniKysely( db() );

    if( !kumppaniId && !alv.isEmpty()) {
        kumppaniKysely.prepare("SELECT id FROM Kumppani WHERE " + alvNormSql + "=? ORDER BY (nimi=?) DESC, id");
        kumppaniKysely.addBindValue( alv.toUpper() );
        kumppaniKysely.addBindValue( nimi );
        kumppaniKysely.exec();
        if(kumppaniKysely.next()) {
            kumppaniId = kumppaniKysely.value("id").toInt();
        }
    }

    if( !kumppaniId && alv.isEmpty() && !map.value("iban").toList().isEmpty()) {
        for(const QVariant& iban : map.value("iban").toList()) {
            kumppaniKysely.prepare("SELECT kumppani FROM KumppaniIban WHERE iban=?");
            kumppaniKysely.addBindValue( iban.toString() );
            kumppaniKysely.exec();
            if(kumppaniKysely.next()) {
                kumppaniId = kumppaniKysely.value("kumppani").toInt();
                break;
            }
        }
    }

    if( !kumppaniId ) {
        // Parameterized, so this no longer needs the old !nimi.contains("'")
        // guard that skipped the lookup entirely for names containing an
        // apostrophe (silently causing a duplicate Kumppani to be created).
        kumppaniKysely.prepare("SELECT id FROM Kumppani WHERE nimi=? AND (? = '' OR coalesce(alvtunnus,'')='' OR "
                               + alvNormSql + "=?) ORDER BY id");
        kumppaniKysely.addBindValue( nimi );
        kumppaniKysely.addBindValue( alv );
        kumppaniKysely.addBindValue( alv.toUpper() );
        kumppaniKysely.exec();
        if(kumppaniKysely.next()) {
            kumppaniId = kumppaniKysely.value("id").toInt();
        }
    }


    // Kumppani pitää lisätä
    if(!kumppaniId) {
        kumppaniId = KumppanitRoute::kumppaninLisays(kumppani, kumppaniKysely) ;
        if( kumppaniId ) {
            kumppaniCache_.insert(nimi, kumppaniId);
        } else {
            db().rollback();
            throw SQLiteVirhe(kumppaniKysely);
       }
    } else if (!map.value("iban").toList().isEmpty()) {
        kumppaniKysely.prepare("INSERT INTO KumppaniIban (kumppani,iban) VALUES (?,?) ON CONFLICT (iban) DO NOTHING");
        // Olemassa olevaa IBAN-linkkiä ei siirretä toiselle kumppanille: maksun
        // saaja (esim. factoring) ei saa vaihtua myyjäksi tai päinvastoin
        for(const auto& var : map.value("iban").toList()) {
            kumppaniKysely.addBindValue(kumppaniId);
            kumppaniKysely.addBindValue(var.toString());
            if(!kumppaniKysely.exec()) {
                db().rollback();
                throw SQLiteVirhe(kumppaniKysely);
            }
        }
    }

    return kumppaniId;
}
