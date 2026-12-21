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
#include "sqlitekysely.h"
#include "sqlitemodel.h"
#include "kieli/kielet.h"

#include <QSqlQuery>

#include <QDebug>
#include <QDateTime>
#include <QMessageBox>
#include <QSqlError>
#include <QJsonDocument>
#include <QDebug>

namespace {

QString localizedDatabaseFailure()
{
    const QString language = Kielet::instanssi() ? Kielet::instanssi()->uiKieli() : QStringLiteral("fi");
    if( language == QLatin1String("sv") ) return QStringLiteral("\u00c5tg\u00e4rden kunde inte genomf\u00f6ras. F\u00f6rs\u00f6k igen.");
    if( language == QLatin1String("en") ) return QStringLiteral("The operation could not be completed. Please try again.");
    if( language == QLatin1String("zh") ) return QStringLiteral("\u64cd\u4f5c\u65e0\u6cd5\u5b8c\u6210\u3002\u8bf7\u91cd\u8bd5\u3002");
    if( language == QLatin1String("ru") ) return QStringLiteral("\u041d\u0435 \u0443\u0434\u0430\u043b\u043e\u0441\u044c \u0432\u044b\u043f\u043e\u043b\u043d\u0438\u0442\u044c \u043e\u043f\u0435\u0440\u0430\u0446\u0438\u044e. \u041f\u043e\u043f\u0440\u043e\u0431\u0443\u0439\u0442\u0435 \u0435\u0449\u0435 \u0440\u0430\u0437.");
    if( language == QLatin1String("et") ) return QStringLiteral("Toimingut ei saanud l\u00f5pule viia. Proovige uuesti.");
    if( language == QLatin1String("tr") ) return QStringLiteral("\u0130\u015flem tamamlanamad\u0131. L\u00fctfen tekrar deneyin.");
    if( language == QLatin1String("fa") ) return QStringLiteral("\u0627\u0646\u062c\u0627\u0645 \u0639\u0645\u0644\u06cc\u0627\u062a \u0645\u0645\u06a9\u0646 \u0646\u06cc\u0633\u062a. \u0644\u0637\u0641\u0627\u064b \u062f\u0648\u0628\u0627\u0631\u0647 \u062a\u0644\u0627\u0634 \u06a9\u0646\u06cc\u062f.");
    if( language == QLatin1String("th") ) return QStringLiteral("\u0e44\u0e21\u0e48\u0e2a\u0e32\u0e21\u0e32\u0e23\u0e16\u0e14\u0e33\u0e40\u0e19\u0e34\u0e19\u0e01\u0e32\u0e23\u0e44\u0e14\u0e49 \u0e42\u0e1b\u0e23\u0e14\u0e25\u0e2d\u0e07\u0e43\u0e2b\u0e21\u0e48\u0e2d\u0e35\u0e01\u0e04\u0e23\u0e31\u0e49\u0e07");
    if( language == QLatin1String("vi") ) return QStringLiteral("Không thể thực hiện thao tác. Vui lòng thử lại.");
    return QStringLiteral("Toimintoa ei voitu suorittaa. Yritä uudelleen.");
}

}

SQLiteKysely::SQLiteKysely(SQLiteModel *parent, KpKysely::Metodi metodi, QString polku)
    : KpKysely (parent, metodi, polku)
{

}

void SQLiteKysely::kysy(const QVariant &data)
{
    try {
        SQLiteModel* model = qobject_cast<SQLiteModel*>( parent() );
        model->reitita(this, data);
    } catch ( SQLiteVirhe &e ) {
        qWarning() << "[" << e.koodi() << " " << polku() << "] " << e.selitys();
        emit virhe( e.koodi(), localizedDatabaseFailure() );
    }
    deleteLater();
}

void SQLiteKysely::lahetaTiedosto(const QByteArray &ba, const QMap<QString, QString> &meta)
{
    try {
        SQLiteModel* model = qobject_cast<SQLiteModel*>( parent() );
        QMap<QString,QString> omameta(meta);
        if( !omameta.contains("Content-type")) {
            QString arvattu = tiedostotyyppi(ba);
            if( !arvattu.isNull())
                omameta.insert("Content-type", arvattu);
        }
        model->reitita(this, ba, omameta);
    } catch ( SQLiteVirhe &e ) {
        qWarning() << "[" << e.koodi() << " " << polku() << "] " << e.selitys();
        emit virhe( e.koodi(), localizedDatabaseFailure() );
    }
}


void SQLiteKysely::vastaa(const QVariant &tulos)
{
    vastaus_ = tulos;
    emit vastaus(&vastaus_);
}

void SQLiteKysely::vastaaLisayksesta(const QPair<const QVariant, int> &tulos)
{
    vastaus_ = tulos.first;
    emit vastaus(&vastaus_);
    if( tulos.second)
        emit lisaysVastaus(vastaus_, tulos.second);
}

SQLiteVirhe::SQLiteVirhe(const QString &selitys, int virhekoodi) :
    selitys_(selitys), koodi_(virhekoodi)
{

}

SQLiteVirhe::SQLiteVirhe(const QSqlQuery &kysely)
{
    selitys_ = kysely.lastError().text() + " : " + kysely.lastQuery();
    koodi_ = 500;
}

QString SQLiteVirhe::selitys() const
{
    return selitys_;
}

int SQLiteVirhe::koodi() const
{
    return koodi_;
}


