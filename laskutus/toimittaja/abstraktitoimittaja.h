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
#ifndef ABSTRAKTITOIMITTAJA_H
#define ABSTRAKTITOIMITTAJA_H

#include <QObject>
#include <QQueue>
#include <QTimer>

#include "model/tosite.h"
#include <QPointer>

class AbstraktiToimittaja : public QObject
{
    Q_OBJECT
public:
    explicit AbstraktiToimittaja(QObject *parent = nullptr);
    virtual ~AbstraktiToimittaja();

    void toimitaLasku(Tosite* tosite);

    virtual void toimita() = 0;

signals:
    void onnistuiMerkitty();
    void onnistui(int tositeId);
    void epaonnistui(const QString& kuvaus);
    // Delivery still succeeded (via some fallback), but something along the
    // way didn't work as configured -- e.g. the user's own SMTP settings
    // failed and delivery fell back to the Kitsas-hosted server. Distinct
    // from epaonnistui(): this must never affect the success/failure count
    // or delete the tosite, it's purely "this needs attention" alongside a
    // real success.
    void varoitus(const QString& kuvaus);

protected:
    void valmis(bool merkitty = false);
    void virhe(const QString& kuvaus);
    void varoita(const QString& kuvaus);

    Tosite* tosite() { return pTosite_;}

private:
    // QPointer: verkkovastaus voi saapua vasta, kun tosite on jo poistettu
    // (virhe() / valmis() kutsuu deleteLater) -- silloin vastaus ohitetaan
    QPointer<Tosite> pTosite_;

};

#endif // ABSTRAKTITOIMITTAJA_H
