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
#ifndef FINVOICEHAKU_H
#define FINVOICEHAKU_H

#include <QObject>
#include <QVariantMap>
#include <QDateTime>
#include <functional>

class Kirjanpito;

class Tosite;
#include "model/tositevienti.h"

class FinvoiceHaku : public QObject
{
    Q_OBJECT
public:
    static FinvoiceHaku *init(Kirjanpito* kp);
    void haeUudet();
    void haeUudetKayttajanPyynnosta();
    static FinvoiceHaku *instanssi();

    enum Status { SEND_OK = 1, SEND_FAILED = 2 } ;

    // Saapuneen laskun JSONista tositteen otsaketiedot ja viennit. Erillään
    // verkkoliikenteestä, jotta niitä voi testata palvelimen esimerkkilaskuilla.
    static void asetaOtsaketiedot(Tosite* tosite, const QVariantMap& json);
    // Sähköpostilaskun tunnistuksen tarkistuskoodi luettavaksi tekstiksi
    static QString tarkistusTeksti(const QString& koodi);
    // Lakisääteinen vakuutuslasku (TyEL, työttömyysvakuutus), jonka kulu on
    // jo kirjattu palkoissa: ehdotuksen lahde="statutory". Palauttaa
    // käyttäjälle näytettävän selityksen (tyhjä, jos lasku on tavallinen).
    static QString lakisaateinenTeksti(const QVariantMap& ehdotus);
    static bool eiKirjata(const QVariantMap& ehdotus);
    /** Pilven muodostama ennakkoverolasku ("ennakkovero"-kenttä) */
    static bool onkoEnnakkovero(const QVariantMap& json);
    /** Ennakkoverolaskun viennit "kirjaus"-kentän asetusavaimista; ok=false jos tili puuttuu */
    static QList<TositeVienti> ennakkoveroViennit(const QVariantMap& json, bool* ok = nullptr, const QDate& tositePvm = QDate());
    static QList<TositeVienti> muodostaViennit(const QVariantMap& json, const QVariantMap& ehdotus,
                                               int menotili, bool maksuperusteinen, bool* aiEhdotus = nullptr);
    // Ajaa kansion esimerkkilaskut (part*.json: [{scenario, json, expected_voucher}])
    // ja kirjoittaa kenttäkohtaisen vertailun kansioon (raportti.md). Ei tallenna mitään.
    static QString testaaEsimerkit(const QString& kansio);

protected:
    explicit FinvoiceHaku(QObject *parent = nullptr);

protected:
    void kpVaihtui();
    void listaSaapuu(QVariant *data);
    void haeSeuraava();
    // Lasku varataan palvelimelta ennen tositteen muodostamista, jotta
    // samasta laskusta ei synny kahta tositetta (esim. kaksi käyttäjää
    // samassa pilvikirjanpidossa)
    void varaa();
    void aloitaHaku();
    void jsonSaapuu(QVariant *data);
    // Pilven tiliöintiehdotus (muisti / AI); ei estä tositteen muodostamista
    void haeEhdotus(const QVariantMap& json);
    void kasitteleJson(const QVariantMap& json);
    void kumppaniSaapuu(QVariant *data, const QVariantMap json);
    QString laskunTiedosto(const QString& loppu) const;
    void kuvaSaapuu(QVariant *data);
    void haeKaannos();
    void haeLiitteet();
    void liitelistaSaapuu(QVariant *data);
    void haeSeuraavaLiite();
    void haeXml();
    void xmlSaapuu(QVariant *data);
    void tallennettu(int tositeId);
    void jatka();
    void keskeyta();
    void ohita(const QString& syy = QString(), bool tilapainen = false);
    // Palauttaa virheslotin, joka ohittaa laskun ja kertoo palvelimelle syyn
    std::function<void(int, const QString&)> virheessa(const QString& vaihe);
    void vahvista(const QString& osoite, int tositeId, int yritys);
    QString laskuOsoite() const;
    static QString asiakasId();

    void statusListaSaapuu(QVariant *data);
    void seuraavaStatus();

    Tosite* nykyTosite_ = nullptr;

    QVariantMap nykyinen_;
    QVariantList hakulista_;
    int haettuLkm_ = 0;
    int ohitettuja_ = 0;     // virheen takia ohitetut laskut tällä haulla
    bool hakuPaalla_ = false;
    QString ytunnus_;
    QDateTime aikaleima_;
    bool varattu_ = false;
    QVariantList liitteet_;
    QVariantMap ehdotus_;
    bool luokitteluEpaonnistui_ = false;   // suggestion: error "classification_failed"
    bool eiKirjata_ = false;    // tallennetaan hylättynä ilman vientejä
    int ehdotusKierros_ = 0;

    QVariantList statusLista_;

    static FinvoiceHaku* instanssi__;
signals:


};

#endif // FINVOICEHAKU_H
