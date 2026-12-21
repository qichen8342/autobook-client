/*
   Copyright (C) 2026 Arto Hyvättinen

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
#include "veroilmoitusvirhe.h"

#include <QCoreApplication>
#include <QVariantMap>

namespace {

// Tunnetut Verohallinnon rajapinnan virhekoodit, joille on käännetty selkokielinen
// selitys. Koodit on kerätty aiemmin koodissa (mm. alvilmoitusdialog.cpp,
// verovarmennetila.cpp) esiintyneistä tapauksista -- laajenna listaa sitä mukaa
// kun uusia tunnistettuja koodeja tulee vastaan.
QString tunnetunKoodinTeksti(const QString& koodi)
{
    if( koodi == "1040" )
        return QCoreApplication::translate("VeroIlmoitusVirhe",
            "Verottajan valtuus tai veroasioinnin tiedot eivät ole vielä voimassa.");
    if( koodi == "VAT101" )
        return QCoreApplication::translate("VeroIlmoitusVirhe",
            "Yritystä ei ole merkitty ALV-rekisteriin.");
    if( koodi == "1103" )
        return QCoreApplication::translate("VeroIlmoitusVirhe",
            "Y-tunnus on virheellinen tai puuttuu.");
    if( koodi == "1005" )
        return QCoreApplication::translate("VeroIlmoitusVirhe",
            "ALV-kausia ei saatu haettua Verohallinnolta juuri nyt.");
    if( koodi == "PKI020" )
        return QCoreApplication::translate("VeroIlmoitusVirhe",
            "Varmenteen hakemisessa käytetyt tunnukset olivat virheellisiä.");
    return QString();
}

QString etsiKoodi(const QVariantMap& map)
{
    const QStringList avaimet = {
        QStringLiteral("ErrorCode"),
        QStringLiteral("errorcode"),
        QStringLiteral("error"),
    };
    for( const QString& avain : avaimet ) {
        const QString arvo = map.value(avain).toString().trimmed();
        if( !arvo.isEmpty() )
            return arvo;
    }
    return QString();
}

QString etsiSelite(const QVariantMap& map)
{
    const QStringList avaimet = {
        QStringLiteral("ErrorText"),
        QStringLiteral("errorText"),
        QStringLiteral("detail"),
        QStringLiteral("error"),
        QStringLiteral("hint"),
        QStringLiteral("virhe"),
    };
    for( const QString& avain : avaimet ) {
        const QString arvo = map.value(avain).toString().trimmed();
        if( !arvo.isEmpty() )
            return arvo;
    }
    return QString();
}

}

namespace {

QString virheteksti(const QVariantMap& map, const QString& oletusteksti)
{
    const QString koodi = etsiKoodi(map);
    if( !koodi.isEmpty() ) {
        const QString tunnettu = tunnetunKoodinTeksti(koodi);
        if( !tunnettu.isEmpty() )
            return tunnettu;
    }

    const QString selite = etsiSelite(map);
    if( !selite.isEmpty() )
        return selite;

    return oletusteksti.trimmed();
}

}

QString veroIlmoituksenVirheteksti(const QVariant& vastaus, const QString& oletusteksti)
{
    const QVariantMap map = vastaus.toMap();
    const QString teksti = virheteksti(map, oletusteksti);

    // Palvelin lokalisoi tuntemattomat verottajan hylkäykset yleiseksi
    // malliksi ja välittää verottajan alkuperäisen selityksen ErrorTextRaw-
    // kentässä -- näytetään se lisäksi, jotta hylkäyksen syy ei katoa.
    const QString raaka = map.value(QStringLiteral("ErrorTextRaw")).toString().trimmed();
    if( !raaka.isEmpty() && !teksti.contains(raaka) )
        return teksti.isEmpty() ? raaka : teksti + QChar('\n') + raaka;
    return teksti;
}
