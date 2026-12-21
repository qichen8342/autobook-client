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
#ifndef TOSITEROUTE_H
#define TOSITEROUTE_H

#include "../sqliteroute.h"

class TositeRoute : public SQLiteRoute
{
public:
    TositeRoute(SQLiteModel *model);

    QVariant get(const QString &polku, const QUrlQuery &urlquery) override;
    QVariant post(const QString &polku, const QVariant &data) override;
    QVariant put(const QString &polku, const QVariant &data) override;
    QVariant patch(const QString &polku, const QVariant &data) override;
    QVariant doDelete(const QString &polku) override;

    static QString kysymys(const QUrlQuery &urlquery);

protected:
    int lisaaTaiPaivita(const QVariant pyynto, const int paivitettavanTositeId = 0);
    QVariantList lokinpurku(QSqlQuery &kysely) const;

    QVariant hae(int tositeId);

    /**
     * @brief Käsittelee Kumppanin map:in
     *
     * Jos kumppanilla on id, palauttaa sen. Muuten tallentaa kumppanin
     * ja palauttaa kumppanin tiedot. Kumppani tallennetaan
     * cacheen, koska usein samalla tositteella kumppani
     * on useamman kerran esillä.
     *
     * @param map
     * @return kumppanin id
     */
    int kumppaniMapista(QVariantMap &map);
    QHash<QString,int> kumppaniCache_;

    /**
     * @brief Linkittää tositteen T saapumis-/maksutapahtumat eräksi matchCode-kentän perusteella
     *
     * Peilaa pilvipalvelun services/era_linking.py-toteutusta (ks.
     * F:\cloud\services\era_linking.py, server-puolen spesifikaatio): kun
     * tallennetun tositteen jollakin viennillä on json.matchCode, etsitään
     * samalla tilillä ja samalla koodilla olevat muut elävät viennit (koko
     * kirjanpidosta) ja asetetaan niille yhteinen eraid, poistaen samalla
     * specialMarker1 (SM1) -lipun linkitetyiltä riveiltä. Vain AO/BO-tilit
     * (asiakassaatavat/ostovelat) osallistuvat -- sama koodi voi esiintyä
     * myös kulu-/alv-/välitilillä, eikä niitä saa linkittää (ks. #1126-
     * tyyppinen 10157-data-bugi, jossa näin kävi virheellisesti palvelimen
     * puolella ennen korjausta afef81ab).
     *
     * Kutsutaan tallennuksen (lisaaTaiPaivita) onnistuneen commitin jälkeen,
     * vain silloin kun jollakin tositteen viennillä on matchCode. Virhe ei
     * saa estää tositteen tallennusta -- se vain kirjataan lokiin, ja
     * seuraava samaan tositteeseen kohdistuva tallennus yrittää linkitystä
     * uudelleen (operaatio on idempotentti).
     */
    void linkitaMatchCodet(int tositeId);

    /**
     * @brief Kirjaa maksuperusteisen alv:n "täydennysviennit" (vrt.
     * apuri/tiliote/taydennysviennit.cpp TaydennysViennit::viennit(), joka
     * ajaa saman logiikan käsin tehtävässä tiliote-täsmäytyksessä) kun
     * linkitaMatchCodet() on juuri yhdistänyt tositteen T jonkin AO/BO-rivin
     * (maksu) toisen tositteen (laskun) eraan.
     *
     * Ilman tätä matchCode-linkitys vain asettaa eraid:n -- se EI koskaan
     * muunna laskun maksuperusteista kohdentamaton-koodia (418/428, tilit
     * BLM/ALM) todelliseksi alv-kirjaukseksi (118/228, tilit AlvVelkatili/
     * AlvSaatavatili), toisin kuin käsin tehty tiliote-täsmäytys. Tämä
     * aiheutti maksuperusteisen alv-ilmoituksen katoamisen kokonaan
     * putkituoduilla laskuilla, jotka maksetaan pankki-CSV:n kautta eikä
     * tiliote-täsmäytyksen UI:n kautta (löydetty backend-tiimin
     * autobook-cloud-00380-jn2 -testiaineistolla).
     *
     * Kirjataan maksun OMALLE tositteelle, maksun omalla päivämäärällä,
     * yksi debet/kredit-pari per laskun tositteella oleva kohdentamaton-
     * koodinen (400-499) vienti, osuutena maksun osuudesta laskun AO/BO-
     * rivin koko summasta. Vain saman dokumentin (json.abkDoc, CSV:n
     * "Tosite"-sarake) kohdentamaton-rivit otetaan mukaan, jos ankkurilla
     * on abkDoc -- muuten koko tositteen kohdentamaton-rivit, kuten ennen
     * (kasin tehty, yhden dokumentin tosite). Idempotentti: uudelleenlinkitys
     * päivittää aiemmin luodut rivit (tunnistettu json.maksuperusteTaydennys-
     * merkinnällä) paikalleen sen sijaan että loisi niitä uudelleen.
     *
     * HUOM: käy läpi KAIKKI erät joihin tositteen T jokin oma vienti kuuluu,
     * ei vain T:n omia maksurivejä -- muuten "maksu ennen laskua" -tuonti-
     * järjestys (pankki-CSV ennen lasku-CSV:ta) jättäisi jo aiemmin tuodun
     * maksun käsittelemättä, koska linkitys siirtää sen vasta nyt laskun
     * eräksi, mutta se itse asuu TOISELLA, jo aiemmin tallennetulla
     * tositteella (autobook-cloud-00381-8xm).
     */
    void kirjaaMaksuperusteinenTaydennys(int tositeId);
};

#endif // TOSITEROUTE_H
