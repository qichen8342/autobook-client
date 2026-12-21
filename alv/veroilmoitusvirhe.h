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
#ifndef VEROILMOITUSVIRHE_H
#define VEROILMOITUSVIRHE_H

#include <QString>
#include <QVariant>

/**
 * @brief Muuntaa Verohallinnon rajapinnan virhevastauksen käyttäjälle näytettäväksi tekstiksi
 *
 * Kokeilee ensin tunnettuja virhekoodeja (kentät "ErrorCode"/"errorcode"/"error"), joille on
 * käännetty selkokielinen selitys. Jos koodia ei tunnisteta, poimitaan vastauksen rungosta
 * palvelimen oma selite (ErrorText/errorText/detail/error/hint/virhe). Jos kumpaakaan ei
 * löydy, käytetään kutsujan antamaa oletustekstiä (yleensä HTTP-virheen selitys).
 *
 * @param vastaus KpKysely::virhe-signaalin mukana tullut vastauksen runko
 * @param oletusteksti Näytettävä teksti, jos mitään tarkempaa ei löydy
 */
QString veroIlmoituksenVirheteksti(const QVariant& vastaus, const QString& oletusteksti);

#endif // VEROILMOITUSVIRHE_H
