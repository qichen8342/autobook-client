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
#ifndef PILVIKYSELY_H
#define PILVIKYSELY_H

#include "db/kpkysely.h"
#include "pilvimodel.h"

#include <QNetworkReply>
#include <QRegularExpression>
#include <QElapsedTimer>

class YhteysModel;

class PilviKysely : public KpKysely
{
    Q_OBJECT
public:
    PilviKysely(PilviModel* parent, Metodi metodi=GET, QString polku = QString());

public slots:
    void kysy(const QVariant& data = QVariant()) override;
    virtual void lahetaTiedosto(const QByteArray& ba, const QMap<QString,QString>& meta = QMap<QString,QString>()) override;

public:
    // Kutsuja näyttää palvelimen HTTP-virheet itse (esim. vastauksen "state"),
    // joten yleistä "Palvelinvirhe"-ilmoitusta ei näytetä. Verkkovirheet näytetään.
    void naytaPalvelinvirheet(bool nayta) { naytaPalvelinvirheet_ = nayta; }

    // Onnistuneen vastauksen HTTP-otsake (luettavissa vastaus-signaalin käsittelijässä)
    QByteArray vastausOtsake(const QByteArray& nimi) const { return otsakkeet_.value(nimi.toLower()); }

    // true, kun käyttöjärjestelmä ilmoittaa, ettei koneella ole verkkoyhteyttä.
    // Erottaa käyttäjän oman verkon katkoksen palvelimen häiriöstä.
    static bool eiVerkkoyhteytta();

protected slots:
    void vastausSaapuu();
    void verkkovirhe(QNetworkReply* reply, QNetworkReply::NetworkError koodi);

protected:
    QElapsedTimer verkkoAjastin_;  // AUTOBOOK_NETTRACE: pyynnön kesto lokiin
    QElapsedTimer kirjoitusAjastin_;  // kirjoituspyynnön kesto autobook_trace.logiin
    static void asetaAikakatkaisu(QNetworkReply* reply, int aikakatkaisuMs = 90000);

    static QRegularExpression turvaRe__;

    // Transient failures (connection closed/refused, temporary network
    // failure, HTTP 502/503/504) of idempotent requests are retried with
    // exponential backoff (0.5s/1s/2s) before anything is shown to the user:
    // a single failed request is not proof that the server is down.
    // POST is never retried (the server may already have committed it).
    static constexpr int kMaxRetries = 3;
    int uudelleenyritysLaskuri_ = 0;
    QVariant viimeisinData_;
    bool uudelleenyritetaan_ = false;
    // lahetaTiedosto() doesn't go through kysy(), so a retry there can't
    // just replay viimeisinData_ through kysy() -- it would send the wrong
    // kind of request. Retry is kysy()-only; file uploads just report the
    // error as before.
    bool tiedostonLahetys_ = false;
    bool naytaPalvelinvirheet_ = true;
    QMap<QByteArray,QByteArray> otsakkeet_;

    // Näyttää verkkovirheilmoituksen, mutta saman viestin vain kerran 15 s
    // sisällä (useat samanaikaiset pyynnöt eivät tuota ilmoitussarjaa).
    static void naytaVerkkovirhe(const QString& teksti, int tyyppi);

    // "Yhteys palautui" näytetään vain, kun virheen JÄLKEEN lähetetty pyyntö
    // samalle palvelimelle onnistuu. Aikakatkaisussa ja HTTP 502-504:ssä muut
    // pyynnöt voivat toimia koko ajan, joten silloin vaaditaan sama polku.
    void merkitseVirhe(const QUrl& url, bool samaPolku);
    void tarkistaPalautuminen(const QUrl& url);
    static bool verkkovirheNaytetty__;
    static QString virhePalvelin__;
    static QString virhePolku__;
    static quint64 pyyntoLaskuri__;
    static quint64 virheRaja__;
    quint64 pyyntoNumero_ = 0;

};

#endif // PILVIKYSELY_H
