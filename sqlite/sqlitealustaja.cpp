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
#include "sqlitealustaja.h"
#include "db/tositetyyppimodel.h"
#include "model/tosite.h"

#include <QSqlQuery>
#include <QFile>
#include <QTextStream>
#include <QMessageBox>
#include <QApplication>
#include <QSqlError>
#include <QJsonDocument>
#include <QDate>
#include <QProgressDialog>


bool SqliteAlustaja::luoKirjanpito(const QString &polku, const QVariantMap &initials)
{
    bool onnistui = false;
    {
        SqliteAlustaja alustaja;

        QVariantMap initMap = initials.value("init").toMap();

        onnistui =  alustaja.alustaTietokanta(polku) &&
                alustaja.teeInit(initMap) &&
                alustaja.lopputoimet() &&
                !alustaja.progress->wasCanceled();

        alustaja.progress->close();

        // Luontiyhteys suljetaan: se on EXCLUSIVE-lukitustilassa ja piti
        // tiedoston lukittuna koko ohjelman ajon ajan
        alustaja.asetusKysely = QSqlQuery();
        alustaja.otsikkoKysely = QSqlQuery();
        alustaja.tiliKysely = QSqlQuery();
        alustaja.tilikausiKysely = QSqlQuery();
        alustaja.db.close();
        alustaja.db = QSqlDatabase();
    }
    QSqlDatabase::removeDatabase("uusi");

    return onnistui;
}

SqliteAlustaja::SqliteAlustaja() :
    QObject(nullptr)
{
    progress = new QProgressDialog(tr("Alustetaan kirjanpitoa..."), tr("Peruuta"),0,10);
    progress->setMinimumDuration(500);

    db = QSqlDatabase::addDatabase("QSQLITE","uusi");
}

QString SqliteAlustaja::json(const QVariant &var)
{
    return QString::fromUtf8( QJsonDocument::fromVariant(var).toJson(QJsonDocument::Compact) ) ;
}

bool SqliteAlustaja::alustaTietokanta(const QString &polku)
{

    progress->setValue(1);
    qApp->processEvents();

    db.setDatabaseName(polku);
    if( !db.open() ){
        qWarning() << "Tietokannan luominen epäonnistui:" << db.lastError().text();
        QMessageBox::critical(nullptr, tr("Kirjanpidon %1 luominen epäonnistui").arg(polku),
                              tr("Kirjanpidon luominen epäonnistui"));
        return false;
    }
    progress->setValue(2);

    // Kirjanpidon luomisen ajaksi synkronointi pois käytöstä
    {
        QSqlQuery pragmaSync(db);
        pragmaSync.exec("PRAGMA SYNCHRONOUS = OFF");
    }

    QSqlQuery query(db);

    // Luodaan tietokanta
    // Tietokannan luontikäskyt ovat resurssitiedostossa luo.sql
    QFile sqltiedosto(":/sqlite/luo.sql");
    sqltiedosto.open(QIODevice::ReadOnly);
    QTextStream in(&sqltiedosto);

    QString sqluonti = in.readAll();
    sqluonti.replace("\n","");
    sqluonti.replace("\r","");
    QStringList sqlista = sqluonti.split(";");

    for(const QString& kysely : sqlista)
    {
        if(!kysely.isEmpty() &&  !query.exec(kysely))
        {
            qWarning() << "SQL-lause" << kysely << "epäonnistui:" << query.lastError().text();
            QMessageBox::critical(nullptr, tr("Kirjanpidon luominen epäonnistui"),
                                  tr("Kirjanpidon luominen epäonnistui"));
            return false;
        }
        qApp->processEvents();
    }
    progress->setValue(4);

    asetusKysely = QSqlQuery(db);
    // Kuten alkuperäisessä Kitsaassa: jo kirjoitettu asetus (esim. tilikartan
    // LaskuSeuraavaId) säilyy, myöhempi samanniminen ohitetaan virheettä
    asetusKysely.prepare("INSERT OR IGNORE INTO Asetus(avain,arvo) VALUES(?,?)");
    otsikkoKysely = QSqlQuery(db);
    otsikkoKysely.prepare("INSERT INTO Otsikko(numero,taso,json) VALUES (?,?,?)");
    tiliKysely = QSqlQuery( db );
    tiliKysely.prepare("INSERT INTO Tili(numero,tyyppi,iban,json) VALUES(?,?,?,?)");
    tilikausiKysely = QSqlQuery( db );
    tilikausiKysely.prepare("INSERT INTO Tilikausi(alkaa,loppuu,json) VALUES (?,?,?)");

    progress->setValue(6);
    return true;
}

bool SqliteAlustaja::aseta(const QString &avain, const QVariant &arvo)
{
    asetusKysely.addBindValue(avain);
    if( arvo.toString().isEmpty()) {
        asetusKysely.addBindValue( json(arvo) );
    } else {
        asetusKysely.addBindValue(arvo);
    }
    if( !asetusKysely.exec()) {
        qWarning() << "Asetuksen" << avain << "kirjoittaminen epäonnistui:" << asetusKysely.lastError().text();
        QMessageBox::critical(nullptr, tr("Kirjanpidon luominen epäonnistui"),
                              tr("Asetuksen %1 kirjoittaminen epäonnistui: %2").arg(avain, asetusKysely.lastError().text()));
        return false;
    }
    return true;
}

bool SqliteAlustaja::lopputoimet()
{
    if( !aseta("LaskuSeuraavaId",100))
        return false;

    {
        QSqlQuery pragmaSync(db);
        pragmaSync.exec("PRAGMA SYNCHRONOUS = NORMAL");
    }
    {
        QSqlQuery pragmaJournal(db);
        pragmaJournal.exec("PRAGMA JOURNAL_MODE = DELETE");
    }
#ifndef KITSAS_DEVEL
    {
        QSqlQuery pragmaLock(db);
        pragmaLock.exec("PRAGMA LOCKING_MODE = EXCLUSIVE");
    }
#endif
    progress->setValue(10);
    return true;
}

bool SqliteAlustaja::teeInit(const QVariantMap &initMap)
{
    if( !kirjoitaAsetukset( initMap.value("asetukset").toMap()))
        return false;
    if( !kirjoitaTilit( initMap.value("tilit").toList()))
        return false;
    if( !kirjoitaTilikaudet( initMap.value("tilikaudet").toList() ))
        return false;
    progress->setValue(8);
    return true;
}

bool SqliteAlustaja::kirjoitaAsetukset(const QVariantMap &asetukset)
{
    QMapIterator<QString,QVariant> iter(asetukset);
    while( iter.hasNext() ) {
        iter.next();
        if( !aseta( iter.key(), iter.value() ))
            return false;
        qApp->processEvents();
    }
    return true;
}

bool SqliteAlustaja::kirjoitaTilit(const QVariantList &tililista)
{
    for(QVariant var : tililista) {
        QVariantMap map = var.toMap();
        int numero = map.take("numero").toInt();
        QString tyyppi = map.take("tyyppi").toString();
        if( tyyppi.startsWith(QChar('H'))) {
            otsikkoKysely.addBindValue(numero);
            otsikkoKysely.addBindValue( tyyppi.mid(1).toInt() );
            otsikkoKysely.addBindValue( json(map) );
            if( !otsikkoKysely.exec()) {
                QMessageBox::critical(nullptr, tr("Kirjanpidon luominen epäonnistui"),
                                      tr("Otsikon %1 kirjoittaminen epäonnistui: %2").arg(numero).arg(otsikkoKysely.lastError().text()));
                return false;
            }
        } else {
            tiliKysely.addBindValue(numero);
            tiliKysely.addBindValue(tyyppi);
            tiliKysely.addBindValue( map.take("iban"));
            tiliKysely.addBindValue( json(map) );
            if( !tiliKysely.exec()) {
                QMessageBox::critical(nullptr, tr("Kirjanpidon luominen epäonnistui"),
                                      tr("Tilin %1 kirjoittaminen epäonnistui: %2").arg(numero).arg(tiliKysely.lastError().text()));
                return false;
            }
        }
        qApp->processEvents();

    }
    return true;
}

bool SqliteAlustaja::kirjoitaTilikaudet(const QVariantList &kausilista)
{
    if( kausilista.count() > 1) {
        if( !kirjoitaAvausTosite( kausilista.first().toMap().value("loppuu").toDate() ))
            return false;
    }

    for( QVariant var : kausilista) {
        QVariantMap map = var.toMap();
        tilikausiKysely.addBindValue( map.take("alkaa").toDate() );
        tilikausiKysely.addBindValue( map.take("loppuu").toDate() );
        tilikausiKysely.addBindValue( json(map) );
        if( !tilikausiKysely.exec()) {
            QMessageBox::critical(nullptr, tr("Kirjanpidon luominen epäonnistui"),
                                  tr("Tilikauden kirjoittaminen epäonnistui: %1").arg(tilikausiKysely.lastError().text()));
            return false;
        }
    }
    return true;
}

bool SqliteAlustaja::kirjoitaAvausTosite(const QDate &tilinavauspaiva)
{
    QSqlQuery avauskysely = QSqlQuery( db );
    avauskysely.prepare("INSERT INTO Tosite (pvm,tyyppi,tila,tunniste,otsikko) "
                        "VALUES (?,?,?,1,'Tilinavaus') ");
    avauskysely.addBindValue(tilinavauspaiva);
    avauskysely.addBindValue(TositeTyyppi::TILINAVAUS);
    avauskysely.addBindValue(Tosite::KIRJANPIDOSSA);
    if( !avauskysely.exec()) {
        QMessageBox::critical(nullptr, tr("Kirjanpidon luominen epäonnistui"),
                              tr("Tilinavaustositteen kirjoittaminen epäonnistui: %1").arg(avauskysely.lastError().text()));
        return false;
    }
    return true;
}
