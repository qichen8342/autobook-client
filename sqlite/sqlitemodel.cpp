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
#include "sqlitemodel.h"
#include "db/kirjanpito.h"
#include "sqlitekysely.h"

#include "sqlitealustaja.h"
#include "tools/waitcursorguard.h"

#include <QSettings>
#include <QImage>
#include <QMessageBox>
#include <QDebug>
#include <QSqlError>
#include <QSqlQuery>
#include <QApplication>
#include <QJsonDocument>
#include <QRegularExpression>

#include "routes/initroute.h"
#include "routes/tositeroute.h"
#include "routes/viennitroute.h"
#include "routes/kumppanitroute.h"
#include "routes/liitteetroute.h"
#include "routes/asetuksetroute.h"
#include "routes/tilikaudetroute.h"
#include "routes/saldotroute.h"
#include "routes/asiakkaatroute.h"
#include "routes/budjettiroute.h"
#include "routes/eraroute.h"
#include "routes/myyntilaskutroute.h"
#include "routes/ostolaskutroute.h"
#include "routes/toimittajatroute.h"
#include "routes/kohdennusroute.h"
#include "routes/tuotteetroute.h"
#include "routes/tilitroute.h"
#include "routes/alvroute.h"
#include "routes/ryhmatroute.h"
#include "routes/tuontitulkki.h"
#include "routes/inforoute.h"
#include "routes/vakioviiteroute.h"

#include "versio.h"

#include <QPalette>

SQLiteModel::SQLiteModel(QObject *parent)
    : YhteysModel(parent)
{
    tietokanta_ = QSqlDatabase::addDatabase("QSQLITE", "KIRJANPITO");

    lisaaRoute(new TositeRoute(this));
    lisaaRoute(new ViennitRoute(this));
    lisaaRoute(new KumppanitRoute(this));
    lisaaRoute(new LiitteetRoute(this));
    lisaaRoute(new InitRoute(this));
    lisaaRoute(new SaldotRoute(this));
    lisaaRoute(new TilikaudetRoute(this));
    lisaaRoute(new AsetuksetRoute(this));
    lisaaRoute(new AsiakkaatRoute(this));
    lisaaRoute(new BudjettiRoute(this));
    lisaaRoute(new EraRoute(this));
    lisaaRoute(new MyyntilaskutRoute(this));
    lisaaRoute(new OstolaskutRoute(this));
    lisaaRoute(new ToimittajatRoute(this));
    lisaaRoute(new KohdennusRoute(this));
    lisaaRoute(new TuotteetRoute(this));
    lisaaRoute(new TilitRoute(this));
    lisaaRoute(new RyhmatRoute(this));
    lisaaRoute(new TuontiTulkki(this));
    lisaaRoute(new AlvRoute(this));
    lisaaRoute(new VakioviiteRoute(this));
    lisaaRoute(new InfoRoute(this));
}

SQLiteModel::~SQLiteModel()
{
    for( auto route : routes_)
        delete route;
}


int SQLiteModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return viimeiset_.count();
}

QVariant SQLiteModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return QVariant();

    QVariantMap map = viimeiset_.at(index.row()).toMap();
    switch (role) {
    case Qt::DisplayRole:
    case NimiRooli:
        return map.value("nimi").toString();
    case Qt::DecorationRole:
    {
        QImage image = map.value("logo").value<QImage>();
        if( image.isNull())
            return QPixmap(":/pic/autobook-desktop-window-icon.png").scaled(16, 16, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        else
            return QPixmap::fromImage(image);
    }
    case PolkuRooli:
        {
            QString polku = map.value("polku").toString();
            // Palautetaan aina täydellinen polku
            QDir portableDir( kp()->portableDir() );
            if( !kp()->portableDir().isEmpty())
                polku = QDir::cleanPath(portableDir.absoluteFilePath(polku));
            return polku;
        }
    }
    if( role == Qt::ForegroundRole) {
        if( map.value("harjoitus").toBool()) {
            if( QPalette().base().color().lightness() > 128)
                return QColor(Qt::darkGreen);
            else
                return QColor(Qt::green);
        }
        const QString& polku = map.value("polku").toString();
        if( polku.contains(QRegularExpression("\\d{6}")) ) {
            if( QPalette().base().color().lightness() > 128)
                return QColor(Qt::darkMagenta);
            else
                return QColor(Qt::magenta);
        }
    }

    return QVariant();
}

bool SQLiteModel::avaaTiedosto(const QString &polku, bool ilmoitavirheestaAvattaessa, bool asetaAktiiviseksi)
{

    WaitCursorGuard wait;

    tietokanta_.setDatabaseName( polku );
    tiedostoPolku_.clear();
    if( asetaAktiiviseksi)
        kp()->yhteysAvattu(nullptr);

    if( !tietokanta_.open())
    {
        if( ilmoitavirheestaAvattaessa ) {
            QMessageBox::critical(nullptr, tr("Tietokannan avaaminen epäonnistui"),
                                  tr("Tiedostoa %1 ei voi avata").arg(polku));
        }
        qWarning() << "SQLiteYhteys: Tietokannan avaaminen epäonnistui : " << tietokanta_.lastError().text();
        return false;
    }

    // Lukitaan tietokanta, jotta käyttäminen on varmasti turvallista
#ifndef KITSAS_DEVEL
    {
        QSqlQuery pragmaLock(tietokanta_);
        pragmaLock.exec("PRAGMA LOCKING_MODE = EXCLUSIVE");
    }
#endif
    {
        QSqlQuery pragmaJournal(tietokanta_);
        pragmaJournal.exec("PRAGMA JOURNAL_MODE = WAL");
    }

    QSqlQuery query( tietokanta_ );
    query.exec("SELECT arvo FROM Asetus WHERE avain='KpVersio'");

    if( query.lastError().isValid() )
    {
        // Tietokanta on jo käytössä
        if( ilmoitavirheestaAvattaessa )
        {
            if( query.lastError().text().contains("locked"))
            {
                QMessageBox::critical(nullptr, tr("Kirjanpitoa ei voi avata"),
                                      tr("Kirjanpitotiedosto %1 on jo käytössä.\n\n"
                                         "Sulje kaikki AutoBook-ohjelman ikkunat ja yritä uudelleen.\n\n"
                                         "Ellei tämä auta, käynnistä tietokoneesi uudelleen.").arg(polku));
            }
            else if( query.lastError().text().contains("no such table: Asetus") ) {
                QMessageBox::critical(nullptr,
                                      tr("Kirjanpitoa ei voi avata"),
                                      tr("Tiedosto %1 avattiin SQLite-tietokantana, mutta siitä puuttuu AutoBookin kirjanpitotietokannan Asetus-taulu. Kirjanpidon versiota ei voida lukea.").arg(polku) + "\n\n" +
                                      tr("Tarkista, että avasit oikean tiedoston. Jos kyseessä on kirjanpitotiedosto, palauta ajantasainen varmuuskopio."));
            }
            else
            {
                QMessageBox::critical(nullptr,
                                      tr("Kirjanpitoa ei voi avata"),
                                      tr("Tiedostoa %1 ei voi avata").arg(polku));
            }
        }
        tietokanta_.close();
        return false;
    }
    // Tarkastetaan versio
    if( query.next()) {
        int versio = query.value(0).toInt();
        if( versio > TIETOKANTAVERSIO) {
                QMessageBox::critical(nullptr, tr("Kirjanpitoa %1 ei voi avata").arg(polku),
                                  tr("Kirjanpito on luotu uudemmalla AutoBookin versiolla, eikä käytössäsi oleva versio %1 pysty avaamaan sitä.\n\n"
                                     "Voidaksesi avata tiedoston, sinun on asennettava uudempi versio AutoBookista. Lataa ohjelma "
                                     "osoitteesta https://autobook.fi")
                                  .arg( qApp->applicationVersion() ));
            tietokanta_.close();
            return false;
        } else if( versio < TIETOKANTAVERSIO) {
                if(QMessageBox::question(nullptr, tr("Kirjanpidon päivittäminen"),
                                     tr("Avataksesi kirjanpidon pitää se päivittää yhteensopivaksi nykyisen version kanssa. Päivityksen jälkeen kirjanpitoa ei voi enää avata varhaisemmilla esiversioilla. "
                                        "\nPäivitetäänkö kirjanpito nyt?"), QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel)!= QMessageBox::Yes) {
                tietokanta_.close();
                return false;
            }
            // Tietokannan päivitys tehdään transaktiossa: jos jokin askel epäonnistuu,
            // koko päivitys perutaan eikä KpVersio-numeroa nosteta puolivalmiiseen tilaan.
            if( !tietokanta_.transaction() ) {
                QMessageBox::critical(nullptr, tr("Tietokannan päivitys epäonnistui"),
                                      tr("Tietokannan päivitystä ei voitu aloittaa.\n%1").arg(tietokanta_.lastError().text()));
                tietokanta_.close();
                return false;
            }
            bool paivitysOnnistui = true;

            auto suorita = [&](const QString& sql) {
                if( !paivitysOnnistui )
                    return;
                if( !query.exec(sql) ) {
                    qWarning() << "Tietokannan päivitys epäonnistui:" << sql << query.lastError().text();
                    paivitysOnnistui = false;
                }
            };

                // #603 IBAN siirretään omaan tietokantakenttään, jotta säilyy päivitysten ylitse
            if( versio < 24) {
                suorita("ALTER TABLE Tili ADD COLUMN iban VARCHAR(32)");
                QSqlQuery ibanquery( tietokanta_ );
                ibanquery.exec("SELECT numero,json FROM Tili WHERE tyyppi='ARP'");
                while(ibanquery.next() && paivitysOnnistui) {
                    QVariantMap map = QJsonDocument::fromJson(ibanquery.value("json").toByteArray()).toVariant().toMap();
                    if( map.contains("JSON")) {
                        QSqlQuery ibanUpdate( tietokanta_ );
                        ibanUpdate.prepare("UPDATE Tili SET IBAN=:iban WHERE numero=:numero");
                        ibanUpdate.bindValue(":iban", map.value("IBAN").toString());
                        ibanUpdate.bindValue(":numero", ibanquery.value("numero").toInt());
                        if( !ibanUpdate.exec() ) {
                            qWarning() << "Tietokannan päivitys epäonnistui:" << ibanUpdate.lastError().text();
                            paivitysOnnistui = false;
                        }
                    }
                }
            }
            // #539 Vakioviitteiden taulun luominen
            if( versio < 23 )
                suorita("CREATE TABLE Vakioviite ( viite integer PRIMARY KEY NOT NULL, tili INTEGER REFERENCES Tili(numero) ON DELETE CASCADE, kohdennus INTEGER REFERENCES Kohdennus(id) ON DELETE CASCADE, "
                        " otsikko TEXT, alkaen DATE, paattyen DATE, json TEXT) ");
            if( versio < 22) {
                // Ensimmäisen version jälkeen on lisätty kenttä laskupäivälle
                suorita("ALTER TABLE Tosite ADD COLUMN laskupvm DATE");
                suorita("ALTER TABLE Tosite ADD COLUMN erapvm DATE");
                suorita("ALTER TABLE Tosite ADD COLUMN viite TEXT");
                suorita("ALTER TABLE Vienti ADD COLUMN arkistotunnus TEXT");
                suorita("UPDATE Tosite SET erapvm = (SELECT MAX(erapvm) FROM Vienti WHERE Vienti.tosite=Tosite.id)");
                suorita("UPDATE Tosite SET viite = (SELECT MAX(viite) FROM Vienti WHERE Vienti.tosite=Tosite.id)");

                if( versio == 21) {
                    suorita("UPDATE Tosite SET laskupvm = (SELECT MAX(laskupvm) FROM Vienti WHERE Vienti.tosite=Tosite.id)");
                } else {
                    suorita("UPDATE Tosite SET laskupvm=pvm");
                }
            }
            suorita(QString("UPDATE Asetus SET arvo=%1 WHERE avain='KpVersio'").arg(TIETOKANTAVERSIO));

            if( paivitysOnnistui && !tietokanta_.commit() ) {
                qWarning() << "Tietokannan päivityksen tallentaminen epäonnistui:" << tietokanta_.lastError().text();
                paivitysOnnistui = false;
                tietokanta_.rollback();
            }

            if( !paivitysOnnistui ) {
                tietokanta_.rollback();
                QMessageBox::critical(nullptr, tr("Tietokannan päivitys epäonnistui"),
                                      tr("Kirjanpitotiedoston %1 päivitys epäonnistui. Tiedostoa ei muutettu.").arg(polku));
                tietokanta_.close();
                return false;
            }
        }
    } else {
        // Tämä ei ole lainkaan kelvollinen tietokanta
        QMessageBox::critical(nullptr, tr("Tiedostoa %1 ei voi avata").arg(polku),
                              tr("Valitsemasi tiedosto ei ole AutoBookin tietokanta, tai tiedosto on vahingoittunut."));
        qWarning() << tietokanta_.lastError().text();
        tietokanta_.close();
        return false;
    }        

    // Varmistetaan, että kaikilla kirjanpidoilla on UID, jota käytetään
    // esim. arkistohakemiston sijainnin tallettamiseen
    query.prepare("INSERT OR IGNORE INTO Asetus(Avain,Arvo) VALUES('UID',?)");
    query.addBindValue(Kirjanpito::satujono(16));
    if( !query.exec() )
        qWarning() << "Kirjanpidon UID:n tallentaminen epäonnistui:" << query.lastError().text();


    // Merkitään avausaika
    {
        QSqlQuery q(tietokanta_);
        q.exec("UPDATE Asetus SET arvo=CURRENT_TIMESTAMP WHERE avain='Avattu'");
    }

    tiedostoPolku_ = polku;

    alusta();
    if( asetaAktiiviseksi)
        lisaaViimeisiin();   

    connect( kp(), &Kirjanpito::perusAsetusMuuttui, this, &SQLiteModel::lisaaViimeisiin );

    return true;
}

void SQLiteModel::lataaViimeiset()
{
    beginResetModel();
    viimeiset_ = kp()->settings()->value("ViimeTiedostot").toList();

    QDir portableDir( kp()->portableDir() );

    QMutableListIterator<QVariant> iter( viimeiset_ );
    while( iter.hasNext())
    {
        QString polku = iter.next().toMap().value("polku").toString();
        if( !kp()->portableDir().isEmpty())
            polku = QDir::cleanPath(portableDir.absoluteFilePath(polku));
        if( !QFile::exists(polku))
            iter.remove();
    }

    kp()->settings()->setValue("ViimeTiedostot", viimeiset_);
    endResetModel();

}

void SQLiteModel::poistaListalta(const QString &polku)
{

    QDir portableDir( kp()->portableDir() );
    QString poistettava = kp()->portableDir().isEmpty() ? polku : portableDir.relativeFilePath(polku);

    beginResetModel();
    QMutableListIterator<QVariant> iter( viimeiset_ );
    while( iter.hasNext())
    {
        QString tamanpolku = iter.next().toMap().value("polku").toString();
        if( poistettava == tamanpolku )
            iter.remove();
    }
    endResetModel();
    kp()->settings()->setValue("ViimeTiedostot", viimeiset_);
    emit kp()->yhteysAvattu(nullptr);

}

KpKysely *SQLiteModel::kysely(const QString &polku, KpKysely::Metodi metodi)
{
    return new SQLiteKysely(this, metodi, polku);
}

void SQLiteModel::sulje()
{
    {
        QSqlQuery q(tietokanta_);
        q.exec("DELETE FROM Liite WHERE tosite IS NULL");
    }
    tietokanta_.close();
    tiedostoPolku_.clear();
    disconnect( kp(), &Kirjanpito::perusAsetusMuuttui, this, &SQLiteModel::lisaaViimeisiin );
}

qlonglong SQLiteModel::oikeudet() const
{
    return TOSITE_SELAUS |
            TOSITE_LUONNOS |
            TOSITE_MUOKKAUS |
            LASKU_SELAUS |
            LASKU_LAATIMINEN |
            LASKU_LAHETTAMINEN |
            ALV_ILMOITUS |
            BUDJETTI |
            TILINPAATOS |
            ASETUKSET |
            TUOTTEET |
            RYHMAT |
            RAPORTIT;
}

bool SQLiteModel::uusiKirjanpito(const QString &polku, const QVariantMap &initials)
{
    return SqliteAlustaja::luoKirjanpito(polku, initials);
}

void SQLiteModel::reitita(SQLiteKysely* reititettavakysely, const QVariant &data)
{
    qInfo() << reititettavakysely->polku() + " " + reititettavakysely->urlKysely().toString();

    for( SQLiteRoute* route : routes_) {
        if( reititettavakysely->polku().startsWith( route->polku() ) ) {
            reititettavakysely->vastaa(route->route( reititettavakysely, data));
            return;
        }
    }
    qWarning() << " *** Kyselyä " << reititettavakysely->polku() << " ei reititetty ***";
    emit reititettavakysely->virhe(404);
}

void SQLiteModel::reitita(SQLiteKysely *reititettavakysely, const QByteArray &ba, const QMap<QString, QString> &meta)
{
    for( SQLiteRoute* route : routes_) {
        if( reititettavakysely->polku().startsWith( route->polku() ) ) {
            reititettavakysely->vastaaLisayksesta( route->byteArray(reititettavakysely, ba, meta) );
            return;
        }
    }
    emit reititettavakysely->virhe(404);
}


void SQLiteModel::lisaaViimeisiin()
{

    QVariantMap map;
    // PORTABLE polut tallennetaan suhteessa portable-hakemistoon
    QDir portableDir( kp()->portableDir() );
    QString polku = tiedostopolku();

    if(polku.isEmpty())
        return;

    if( !kp()->portableDir().isEmpty())
        polku = portableDir.relativeFilePath(polku);

    map.insert("polku", tiedostopolku() );
    map.insert("nimi", kp()->asetukset()->asetus(AsetusModel::OrganisaatioNimi) );
    if( !kp()->logo().isNull())
        map.insert("logo", kp()->logo().scaled(16,16,Qt::KeepAspectRatio));
    map.insert("harjoitus", kp()->onkoHarjoitus());

    beginResetModel();
    for( int i=0; i < viimeiset_.count(); i++ )
    {
        if( viimeiset_.value(i).toMap().value("polku").toString() == map.value("polku").toString()) {
            viimeiset_[i] = map;
            endResetModel();
            kp()->settings()->setValue("ViimeTiedostot", viimeiset_);
            return;
        }
    }

    viimeiset_.append(map);
    endResetModel();

    kp()->settings()->setValue("ViimeTiedostot", viimeiset_);
}

void SQLiteModel::lisaaRoute(SQLiteRoute *route)
{
    routes_.append(route);
}
