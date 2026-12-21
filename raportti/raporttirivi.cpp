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

#include <QRegularExpression>
#include <QMap>
#include <QSettings>
#include <QMetaType>
#include "raporttirivi.h"
#include "db/kirjanpito.h"

RaporttiRivi::RaporttiRivi(RivinKaytto kaytto)
    : lihava_(false), ylaviiva_(false), pistekoko_(10), rivinKaytto_(kaytto)
{

}

void RaporttiRivi::lisaa(const QString &teksti, int sarakkeet, bool tasaaOikealle)
{
    RaporttiRiviSarake uusi;
    uusi.arvo = QVariant(teksti);

    uusi.leveysSaraketta = sarakkeet;
    uusi.tasaaOikealle = tasaaOikealle;
    sarakkeet_.append(uusi);
}

void RaporttiRivi::lisaaLinkilla(RaporttiRiviSarake::Linkki linkkityyppi, int linkkitieto, const QString &teksti, int sarakkeet)
{
    RaporttiRiviSarake uusi;
    uusi.arvo = QVariant( teksti );

    uusi.leveysSaraketta = sarakkeet;
    uusi.linkkityyppi = linkkityyppi;
    uusi.linkkidata = QString::number(linkkitieto);
    sarakkeet_.append(uusi);
}

void RaporttiRivi::lisaaTositeTunnus(const QDate &pvm, const QString &sarja, int tunniste, bool samakausi)
{
    RaporttiRiviSarake uusi;
    uusi.arvo = kp()->tositeTunnus(tunniste,pvm,sarja,samakausi);
    uusi.linkkityyppi = RaporttiRiviSarake::TOSITE_ID;
    uusi.linkkidata = QString("%1-%2-%3")
                          .arg( kp()->tilikaudet()->tilikausiPaivalle(pvm).pitkakausitunnus() )
                          .arg( sarja )
                          .arg( tunniste, 8, 10, QChar('0'));
    sarakkeet_.append(uusi);
}

void RaporttiRivi::lisaa(qlonglong sentit, bool tulostanollat, bool tulostaplus, int leveysSaraketta)
{
    RaporttiRiviSarake uusi;
    if( sentit || tulostanollat)
        uusi.arvo = QVariant(sentit);

    uusi.tasaaOikealle = true;
    uusi.tulostaPlus = tulostaplus;
    uusi.leveysSaraketta = leveysSaraketta;

    sarakkeet_.append( uusi );
}

void RaporttiRivi::lisaa(double eurot, bool tulostanollat, bool tulostaplus)
{
    lisaa( qRound64( eurot * 100.0), tulostanollat, tulostaplus);
}

void RaporttiRivi::lisaa(const Euro &eurot, bool tulostanollat, bool tulostaplus, int leveysSaraketta)
{
    lisaa( eurot.cents(), tulostanollat, tulostaplus, leveysSaraketta );
}

void RaporttiRivi::lisaa(const QDate &pvm)
{
    RaporttiRiviSarake uusi;
    uusi.arvo = pvm;
    uusi.teksti = pvmTeksti(pvm);
    sarakkeet_.append(uusi);
}

QString RaporttiRivi::teksti(int sarake)
{
    QVariant arvo = sarakkeet_.at(sarake).arvo;

    if( arvo.typeId() == QMetaType::LongLong )
    {
        return euroTeksti( arvo.toLongLong(), sarakkeet_.at(sarake).tulostaPlus );
    }
    else if( arvo.typeId() == QMetaType::QDate)
    {
        return pvmTeksti( arvo.toDate() );
    }
    else if( arvo.typeId() == QMetaType::QString)
    {
        return arvo.toString();
    }
    else
        return QString();

}

QString RaporttiRivi::csv(int sarake)
{
    QVariant arvo = sarakkeet_.at(sarake).arvo;

    if( arvo.typeId() == QMetaType::LongLong )
    {
        QChar despilkku = kp()->settings()->value("CsvDesimaali", QChar(',')).toChar();
        if( despilkku == ',')
            return QString("\"%1\"").arg( arvo.toLongLong()  / 100.0 ,0,'f',2 ).replace('.',',');
        else
            return QString("\"%1\"").arg( arvo.toLongLong()  / 100.0 ,0,'f',2 );
    }
    else if( arvo.typeId() == QMetaType::QDate )
    {
        QString pvmmuoto = kp()->settings()->value("CsvPaivays", "dd.MM.yyyy").toString();
        return arvo.toDate().toString(pvmmuoto);
    }
    else if( arvo.typeId() == QMetaType::QString)
    {
        QString str = arvo.toString();
        if( str.contains(',') || str.contains('\"') || str.contains('\n') || str.contains(';') || str.contains(' ') || str.contains('\t'))
        {
            str.replace("\"", "\"\"");
            return QString("\"%1\"").arg(str);
        }
        return arvo.toString();
    }
    else
        return QString();
}

void RaporttiRivi::sisenna(int sisennys)
{
    sisennys_ = sisennys;
}


namespace {
QString raportinKieli_;

}

void RaporttiRivi::asetaLokaali(const QString &kieli)
{
    raportinKieli_ = kieli;
}

QString RaporttiRivi::raportinKieli()
{
    return raportinKieli_;
}

// Päivämäärät ja summat ovat aina suomalaisessa muodossa (16.10.2026, 1 234,56)
// raportin kielestä riippumatta; vain tekstit käännetään.
QString RaporttiRivi::pvmTeksti(const QDate &pvm)
{
    return pvm.isValid() ? pvm.toString("dd.MM.yyyy") : QString();
}

QString RaporttiRivi::euroTeksti(qlonglong sentit, bool plus)
{
    const QString teksti = QLocale(QLocale::Finnish, QLocale::Finland).toString(sentit / 100.0, 'f', 2);
    return plus && sentit > 0 ? QStringLiteral("+") + teksti : teksti;
}

QString RaporttiRivi::pvmTekstiIlmanVuotta(const QDate &pvm)
{
    return pvm.isValid() ? pvm.toString("dd.MM.") : QString();
}