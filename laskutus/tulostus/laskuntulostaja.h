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
#ifndef LASKUNTULOSTAJA_H
#define LASKUNTULOSTAJA_H

#include "model/tosite.h"
#include "tulostusruudukko.h"
#include "laskuntietolaatikko.h"
#include "laskunalaosa.h"
#include <QObject>
#include <QColor>

class KitsasInterface;
class QPagedPaintDevice;
class QPainter;
class KpKysely;

class LaskunTulostaja : public QObject, public SivunVaihtaja
{
    Q_OBJECT
public:
    explicit LaskunTulostaja(KitsasInterface* kitsas, QObject *parent = nullptr);

    void tulosta(Tosite &tosite,
                 QPagedPaintDevice* printer,
                 QPainter* painter);

    QByteArray pdf( Tosite& tosite);
    void tallennaLaskuLiite( Tosite& tosite);

    // Laskun oma kuva ("lasku") tai sen käännöskopio ("lasku_zh" ym.):
    // näitä ei lähetetä asiakkaalle erillisinä liitteinä
    static bool onkoLaskunKuva(const QString& rooli);

public:
    virtual qreal vaihdaSivua(QPainter *painter, QPagedPaintDevice *device) override;
    qreal tulostaErittely(const QStringList& erittely, QPainter *painter, QPagedPaintDevice *device, qreal alalaita);    

private:
    void tallennaKaannosKopio(Tosite& tosite);

signals:
    void laskuLiiteTallennettu(QVariantMap tosite);
    void laskuLiitteenTallennusEpaonnistui(QVariantMap tosite, int virhekoodi, QString selitys);

protected:
    bool tulostaSuomesta(Tosite& tosite);

    qreal tulostaBanner(QPainter* painter, const QString& bannerId);

    void tulostaLuonnos(QPainter* painter);
    qreal tulostaRuudukko(Tosite &tosite, QPainter* painter, QPagedPaintDevice* device, qreal alalaita, bool tulostaKuukaudet = true);
    qreal muistutettavatLaskut(Tosite &tosite, QPainter* painter, QPagedPaintDevice* device, qreal alalaita);

    // Wires a failed upload to laskuLiitteenTallennusEpaonnistui() + deleteLater(),
    // exposed as protected so a test can drive it with a fake KpKysely.
    void virheJalkeenSignaali(KpKysely* kysely, const QVariantMap& tallennettava);

private:
    KitsasInterface *kitsas_;
    LaskunTietoLaatikko tietoLaatikko_;
    LaskunAlaosa alaOsa_;
    QString kieli_;
    QColor varjoVari_;
    bool moderni_ = false;

    // Modernin ulkoasun sivunumerointi "Sivu x / y": kokonaissivumäärä
    // saadaan erillisellä kuiva-ajolla ennen varsinaista tulostusta
    void piirraSivunumero(QPainter* painter);
    int sivu_ = 1;
    int sivuja_ = 0;
    bool kuivaAjo_ = false;

};

#endif // LASKUNTULOSTAJA_H
