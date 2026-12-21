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
#ifndef OHJEIKKUNA_H
#define OHJEIKKUNA_H

#include <QDialog>
#include <QUrl>
#include <functional>

class QToolButton;

/**
 * @brief Palvelimelta ladattava ohjesivu ohjelman sisällä
 *
 * Ohjeteksti (esimerkkeineen ja käännöksineen) ylläpidetään palvelimella,
 * joten sitä voi muuttaa ilman uutta ohjelmaversiota.
 */
class OhjeIkkuna : public QDialog
{
    Q_OBJECT
public:
    static void nayta(const QString& sivu, QWidget* parent = nullptr);

    static QUrl osoite(const QString& sivu);

    /**
     * @brief Lisää kentän viereen ?-painikkeen, joka avaa ohjesivun
     *
     * Painike sijoitetaan kentän omaan asetteluun (QFormLayout tai
     * QBoxLayout) ja se piiloutuu/näkyy kentän mukana.
     */
    static QToolButton* lisaaOhjeNappi(QWidget* kentta, const QString& sivu);
    // Sivu valitaan vasta painettaessa (esim. valitun tositetyypin mukaan)
    static QToolButton* lisaaOhjeNappi(QWidget* kentta, std::function<QString()> sivu);

private:
    OhjeIkkuna(const QUrl& url, QWidget* parent);
};

#endif // OHJEIKKUNA_H
