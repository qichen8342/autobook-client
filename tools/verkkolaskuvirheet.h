/*
   Copyright (C) 2026 AutoBook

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
#ifndef VERKKOLASKUVIRHEET_H
#define VERKKOLASKUVIRHEET_H

#include <QDialog>

class QTableWidget;
class QPushButton;

/**
 * @brief Verkkolaskut, joiden nouto epäonnistui toistuvasti
 *
 * Palvelin yrittää noutoa enintään viisi kertaa. Sen jälkeen lasku näkyy
 * tässä syineen, ja käyttäjä voi palauttaa sen noudettavaksi.
 */
class VerkkolaskuVirheet : public QDialog
{
    Q_OBJECT
public:
    explicit VerkkolaskuVirheet(QWidget* parent = nullptr);

private:
    void lataa();
    void listaSaapuu(QVariant* data);
    void yritaUudelleen(bool kaikki);

    QTableWidget* taulu_;
    QPushButton* valitutNappi_;
    QPushButton* kaikkiNappi_;
    QString ytunnus_;
    int kesken_ = 0;
};

#endif // VERKKOLASKUVIRHEET_H
