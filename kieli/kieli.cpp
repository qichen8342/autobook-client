/*
   Copyright (C) 2019 Arto Hyvattinen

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
#include "kieli.h"

Kieli::Kieli()
{
}

Kieli::Kieli(const QString &lyhenne, const QString &nimi)
    : lyhenne_(lyhenne), nimi_(nimi)
{
}

const QString Kieli::lyhenne() const
{
    return lyhenne_;
}

const QString Kieli::nimi() const
{
    return nimi_;
}

const QString Kieli::lippu() const
{
    // Chinese uses a dedicated bundled icon; other languages stay under /liput/.
    if( lyhenne_.startsWith(QLatin1String("zh"), Qt::CaseInsensitive) ) {
        return QStringLiteral(":/pic/zh.png");
    }
    if( lyhenne_.startsWith(QLatin1String("fa"), Qt::CaseInsensitive) ) {
        return QStringLiteral(":/liput/ir.png");
    }
    if( lyhenne_.startsWith(QLatin1String("uk"), Qt::CaseInsensitive) ) {
        return QStringLiteral(":/liput/ua.png");
    }
    if( lyhenne_.startsWith(QLatin1String("ar"), Qt::CaseInsensitive) ) {
        return QStringLiteral(":/liput/iq.png");
    }
    return QStringLiteral(":/liput/%1.png").arg(lyhenne_.toLower());
}
