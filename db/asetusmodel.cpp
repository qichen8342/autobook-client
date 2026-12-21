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

#include <QDebug>
#include <QDate>
#include <QString>
#include <QVariant>
#include <QMessageBox>
#include <QApplication>
#include <QJsonDocument>

#include "asetusmodel.h"
#include <QSet>
#include "kpkysely.h"
#include "debugtrace.h"
#include <QPointer>
#include "kirjanpito.h"
#include "kieli/kielet.h"

AsetusModel::AsetusModel(QObject *parent)
    : QObject(parent)
{

}

namespace {
// Laskun ulkoasu on yhtenäinen (käyttäjän päätös 16.11.2026): näitä
// asetuksia ei voi enää muuttaa, ja aiemmin tallennetut arvot ohitetaan --
// käytetään samaa oletusta kuin uudessa kirjanpidossa. Suomen vaatimat
// maksutiedot (tilisiirtolomake, pankkiviivakoodi) tulostetaan aina.
// LaskuIbanit ei kuulu tähän: se on tilitieto, ei ulkoasu.
bool lukittuLaskuasetus(const QString& avain)
{
    static const QSet<QString> lukitut{
        QStringLiteral("LaskuRiviTyyppi"), QStringLiteral("LaskuYksikkoDesimaalit"),
        QStringLiteral("LaskuTilisiirto"), QStringLiteral("LaskuRF"),
        QStringLiteral("LaskuTuotekoodit"), QStringLiteral("LaskuNaytaTulostusPvm"),
        QStringLiteral("LaskuModerni"), QStringLiteral("LaskuViivakoodi"),
        QStringLiteral("LaskuQR"), QStringLiteral("LaskuVirtuaaliViivakoodi"),
        QStringLiteral("LaskuIkkuna"), QStringLiteral("LaskuIkkunaX"),
        QStringLiteral("LaskuIkkunaY"), QStringLiteral("LaskuIkkunaLeveys"),
        QStringLiteral("LaskuIkkunaKorkeus")};
    return lukitut.contains(avain);
}
// Lukituista nämä ovat aina päällä: maksun voi maksaa skannaamalla
// (QR-koodi) tai kopioimalla virtuaaliviivakoodin (käyttäjän päätös)
bool aina(const QString& avain)
{
    return avain == QLatin1String("LaskuQR") || avain == QLatin1String("LaskuVirtuaaliViivakoodi");
}
}

QString AsetusModel::asetus(const QString &avain, const QString oletus) const
{
    if( lukittuLaskuasetus(avain) )
        return aina(avain) ? QStringLiteral("ON") : oletus;
    return asetukset_.value(avain, oletus);
}

QString AsetusModel::asetus(int avain, const QString &oletus) const
{
    return asetus(avaimet__.at(avain), oletus);
}

void AsetusModel::aseta(const QString &avain, const QString &arvo)
{
    QVariantMap ennen;
    ennen.insert(avain, asetukset_.contains(avain) ? QVariant(asetukset_.value(avain)) : QVariant());
    if (arvo.isNull())
        asetukset_.remove(avain);
    else
        asetukset_[avain] = arvo;

    QVariantMap asetus;
    asetus.insert(avain, arvo.isNull() ? QVariant() : QVariant(arvo));

    merkitseKirjoitus(QStringList{avain});
    KpKysely *paivitys = kpk("/asetukset", KpKysely::PATCH);
    // Ilman tätä epäonnistunut tallennus jäisi täysin näkymättömiin:
    // välimuisti päivitettiin jo yllä, joten ohjelma luulisi asetuksen
    // tallentuneen palvelimelle.
    virheJalkeenTallennus(paivitys, avain, ennen, asetus);
    paivitys->kysy(asetus);
}

void AsetusModel::virheJalkeenTallennus(KpKysely *kysely, const QString &avain,
                                        const QVariantMap &ennen, const QVariantMap &asetettu,
                                        bool ilmoitaVirhe)
{
    connect(kysely, &KpKysely::virhe, this, [this, avain, ennen, asetettu, ilmoitaVirhe](int koodi, const QString& selitys, QVariant) {
        qWarning() << "AsetusModel: asetuksen" << avain << "tallennus epäonnistui" << koodi << selitys;
        // Välimuisti päivitettiin jo ennen palvelimen vastausta: palautetaan
        // tallentamattomat arvot, ettei ohjelma näytä palvelimelta puuttuvia
        // arvoja tallennettuina (ne katoaisivat seuraavassa latauksessa).
        bool palautettu = false;
        for (auto it = asetettu.constBegin(); it != asetettu.constEnd(); ++it) {
            const QString nyt = asetukset_.value(it.key());
            const bool olemassa = asetukset_.contains(it.key());
            const bool omaArvo = it.value().isNull() ? !olemassa : (olemassa && nyt == it.value().toString());
            if (!omaArvo)
                continue;   // muutettu uudelleen tämän jälkeen: ei kumota uudempaa
            const QVariant vanha = ennen.value(it.key());
            if (vanha.isNull())
                asetukset_.remove(it.key());
            else
                asetukset_.insert(it.key(), vanha.toString());
            palautettu = true;
        }
        if (palautettu)
            emit asetusMuuttui();
        if (ilmoitaVirhe)
            emit tallennusVirhe(koodi, selitys);
    });
}

KpKysely* AsetusModel::aseta(const QVariantMap &map, bool ilmoitaVirhe)
{
    QVariantMap ennen;
    QVariantMap asetettu;
    QMapIterator<QString, QVariant> iter(map);
    while (iter.hasNext()) {
        iter.next();
        ennen.insert(iter.key(), asetukset_.contains(iter.key()) ? QVariant(asetukset_.value(iter.key())) : QVariant());
        if (iter.value().isNull()) {
            asetukset_.remove(iter.key());
            asetettu.insert(iter.key(), QVariant());
        } else {
            asetukset_.insert(iter.key(), iter.value().toString());
            asetettu.insert(iter.key(), iter.value().toString());
        }
    }
    merkitseKirjoitus(map.keys());
    KpKysely *paivitys = kpk("/asetukset", KpKysely::PATCH);
    connect(paivitys, &KpKysely::vastaus, this, &AsetusModel::asetusMuuttui);
    virheJalkeenTallennus(paivitys, map.keys().join(','), ennen, asetettu, ilmoitaVirhe);
    paivitys->kysy(map);
    return paivitys;
}

void AsetusModel::aseta(int tunnus, const QString &arvo)
{
    aseta(avaimet__.at(tunnus), arvo);
}

void AsetusModel::poista(const QString &avain)
{
    aseta(avain, QString());
}

void AsetusModel::poista(int tunnus)
{
    poista(avaimet__.at(tunnus));
}

QDate AsetusModel::pvm(const QString &avain, const QDate oletus) const
{
    if (!asetukset_.contains(avain))
        return oletus;
    return QDate::fromString(asetus(avain), Qt::ISODate);
}

QDate AsetusModel::pvm(int tunnus, const QDate &oletus) const
{
    return pvm(avaimet__.at(tunnus), oletus);
}

void AsetusModel::aseta(const QString &avain, const QDate &pvm)
{
    aseta(avain, pvm.toString(Qt::ISODate));
}

bool AsetusModel::onko(const QString &avain) const
{
    if (lukittuLaskuasetus(avain))
        return aina(avain);
    if (!asetukset_.contains(avain) || asetus(avain).isEmpty() || asetus(avain) == "0" || asetus(avain) == "EI")
        return false;
    else
        return true;
}

bool AsetusModel::onko(int tunnus) const
{
    return onko(avaimet__.at(tunnus));
}

void AsetusModel::aseta(const QString &avain, bool totuusarvo)
{
    if (totuusarvo)
        aseta(avain, QString("ON"));
    else
        aseta(avain, QString("EI"));
}

void AsetusModel::asetaVar(const QString &avain, const QVariant &arvo)
{
    if (arvo.isNull()) {
        poista(avain);
    }
    else if (arvo.metaType().id() == QMetaType::QDate) {
        aseta(avain, arvo.toDate().toString(Qt::ISODate));
    }
    else if (arvo.metaType().id() == QMetaType::Bool) {
        if (arvo.toBool())
            aseta(avain, true);
        else
            aseta(avain, false);
    }
    else if (arvo.metaType().id() == QMetaType::QStringList) {
        aseta(avain, arvo.toStringList().join('\n'));
    }
    else {
        aseta(avain, arvo.toString());
    }
}

QStringList AsetusModel::lista(const QString &avain) const
{
    if (asetus(avain).isEmpty())
        return QStringList();

    return asetus(avain).split('\n');
}

void AsetusModel::aseta(const QString &avain, const QStringList &arvo)
{
    aseta(avain, arvo.join('\n'));
}

int AsetusModel::luku(const QString &avain, int oletusarvo) const
{
    if (asetukset_.contains(avain) && !lukittuLaskuasetus(avain))
        return asetukset_.value(avain).toInt();
    else
        return oletusarvo;
}

int AsetusModel::luku(int tunnus, int oletusarvo) const
{
    return luku(avaimet__.at(tunnus), oletusarvo);
}

QColor AsetusModel::vari(int tunnus, const QColor oletus)
{
    const QString &koodi = asetus(tunnus);
    if (koodi.isEmpty())
        return oletus;
    QStringList lista = koodi.split(",");
    return QColor(lista.value(0).toInt(),
                  lista.value(1).toInt(),
                  lista.value(2).toInt());
}

qulonglong AsetusModel::isoluku(const QString &avain, qulonglong oletusarvo) const
{
    if (asetukset_.contains(avain))
        return asetukset_.value(avain).toULongLong();
    else
        return oletusarvo;
}

void AsetusModel::aseta(const QString &avain, int luku)
{
    if (!luku)
        poista(avain);
    else
        aseta(avain, QString::number(luku));
}

void AsetusModel::aseta(int tunnus, int luku)
{
    if (!luku)
        poista(tunnus);
    else
        aseta(tunnus, QString::number(luku));
}

void AsetusModel::aseta(const QString &avain, qulonglong luku)
{
    if (!luku)
        poista(avain);
    else
        aseta(avain, QString::number(luku));
}

QStringList AsetusModel::avaimet(const QString &avaimenAlku) const
{
    if (avaimenAlku.isEmpty())
        return asetukset_.keys();
    QStringList vastaus;

    QHashIterator<QString, QString> iter(asetukset_);
    while (iter.hasNext()) {
        iter.next();
        if (iter.key().startsWith(avaimenAlku)) {
            vastaus.append(iter.key());
        }
    }

    return vastaus;
}

QStringList AsetusModel::kielet() const
{
    QStringList lista;
    for (const auto &kieli : Kielet::instanssi()->kielet()) {
        lista.append(kieli.nimi());
    }
    return lista;
}

QString AsetusModel::kieli(const QString &lyhenne) const
{
    for (const auto &kieli : Kielet::instanssi()->kielet()) {
        if (kieli.lyhenne() == lyhenne)
            return kieli.nimi();
    }
    return QString();
}

void AsetusModel::lataa(const QVariantMap &lista)
{
    asetukset_.clear();
    QMapIterator<QString, QVariant> iter(lista);
    while (iter.hasNext()) {
        iter.next();
        asetukset_.insert(iter.key(), iter.value().toString());
    }

    // Ladataan kielet
    Kielet::instanssi()->asetaKielet(asetus("kielet"));
}

void AsetusModel::paivitaValimuisti(const QVariantMap &arvot)
{
    for(auto iter = arvot.constBegin(); iter != arvot.constEnd(); ++iter)
        asetukset_.insert(iter.key(), iter.value().toString());
    emit asetusMuuttui();
}

void AsetusModel::merkitseKirjoitus(const QStringList &avaimet)
{
    ++kirjoitusSarja_;
    for (const QString& avain : avaimet)
        viimeKirjoitus_.insert(avain, kirjoitusSarja_);
}

void AsetusModel::naytaRistiriita(const QString &mika)
{
    QMessageBox::warning(QApplication::activeWindow(), tr("Muutosta ei tallennettu"),
        tr("Asetusta \"%1\" muutettiin juuri toisella laitteella. Muutostasi ei tallennettu, "
           "jotta toisen laitteen muutos ei katoa.\n\nAvaa sivu uudelleen, tarkista uusin sisältö "
           "ja tee muutoksesi sen jälkeen uudelleen.").arg(mika));
}

void AsetusModel::haePalvelimelta(QObject *konteksti, std::function<void(bool, bool)> valmis)
{
    KpKysely* haku = kpk("/asetukset");
    if (!haku) {
        if (valmis) valmis(false, false);
        return;
    }
    QPointer<QObject> ktx(konteksti);
    const quint64 alussa = kirjoitusSarja_;
    connect(haku, &KpKysely::vastaus, this, [this, ktx, valmis, alussa](QVariant* data) {
        const QVariantMap palvelin = data ? data->toMap() : QVariantMap();
        bool muuttui = false;
        // Vain palautetut avaimet päivitetään: palvelin jättää pois pitkät
        // (> 4000 merkkiä), sisäiset ja salaiset arvot, joten puuttuva avain
        // ei tarkoita tyhjää -- sitä ei poisteta välimuistista.
        for (auto it = palvelin.constBegin(); it != palvelin.constEnd(); ++it) {
            if (viimeKirjoitus_.value(it.key()) > alussa)
                continue;   // kirjoitettu haun aikana: vastaus voi olla vanhentunut
            const QString arvo = it.value().toString();
            if (!asetukset_.contains(it.key()) || asetukset_.value(it.key()) != arvo) {
                asetukset_.insert(it.key(), arvo);
                muuttui = true;
            }
        }
        if (muuttui)
            emit asetusMuuttui();
        if (ktx && valmis) valmis(!palvelin.isEmpty(), muuttui);
    });
    connect(haku, &KpKysely::virhe, this, [ktx, valmis](int koodi, const QString& selitys, QVariant) {
        qWarning() << "AsetusModel: asetusten haku palvelimelta epäonnistui" << koodi << selitys;
        if (ktx && valmis) valmis(false, false);
    });
    haku->kysy();
}

QString AsetusModel::yhdistaLuettelo(const QString &pohja, const QString &omat, const QString &palvelimella)
{
    auto osat = [](const QString& s) {
        QStringList l = s.split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (QString& x : l) x = x.trimmed();
        return l;
    };
    const QStringList p = osat(pohja), o = osat(omat);
    QStringList tulos = osat(palvelimella);
    for (const QString& x : o)                       // itse lisätyt
        if (!p.contains(x) && !tulos.contains(x)) tulos.append(x);
    for (const QString& x : p)                       // itse poistetut
        if (!o.contains(x)) tulos.removeAll(x);
    return tulos.join(QLatin1Char(','));
}

void AsetusModel::asetaLuetteloYhdistaen(const QString &avain, const QString &pohja, const QString &uusi)
{
    if (pohja == uusi)
        return;
    // Välimuistin arvo ennen muutosta: epäonnistunut tallennus palauttaa tämän
    const bool oliOlemassa = asetukset_.contains(avain);
    const QString ennen = asetukset_.value(avain);
    // aseta() ottaa palautusarvon välimuistista, joten palautetaan ensin
    // alkuperäinen ja vasta sitten kirjoitetaan (muuten palautusarvo olisi
    // jo tallentamaton uusi arvo)
    auto tallenna = [this, avain, oliOlemassa, ennen](const QString& arvo) {
        if (oliOlemassa) asetukset_.insert(avain, ennen); else asetukset_.remove(avain);
        aseta(avain, arvo);
    };
    asetukset_.insert(avain, uusi);     // näkyy heti tällä koneella
    merkitseKirjoitus(QStringList{avain});
    KpKysely* haku = kpk("/asetukset");
    if (!haku) { tallenna(uusi); return; }
    connect(haku, &KpKysely::vastaus, this, [this, avain, pohja, uusi, tallenna](QVariant* data) {
        const QVariantMap palvelin = data ? data->toMap() : QVariantMap();
        // Ei tukea tai avain puuttuu vastauksesta (pitkä/salainen arvo):
        // puuttuva ei ole tyhjä, joten tallennetaan kuten ennen
        if (palvelin.isEmpty() || !palvelin.contains(avain)) { tallenna(uusi); return; }
        const QString nyt = palvelin.value(avain).toString();
        const QString tulos = (nyt == pohja) ? uusi : yhdistaLuettelo(pohja, uusi, nyt);
        if (nyt != pohja)
            debugTrace(QString("MERGE %1 (toinen kone muutti)").arg(avain));
        tallenna(tulos);
        emit asetusMuuttui();
    });
    connect(haku, &KpKysely::virhe, this, [tallenna, uusi](int, const QString&, QVariant) {
        tallenna(uusi);     // haku ei onnistu: tallennetaan kuten ennen
    });
    haku->kysy();
}

void AsetusModel::asetaTarkistaen(const QString &avain, const QString &pohja, const QString &uusi,
                                  QObject *konteksti, std::function<void (const QString &)> ristiriita)
{
    if (pohja == uusi)
        return;
    KpKysely* haku = kpk("/asetukset");
    if (!haku) { aseta(avain, uusi); return; }
    QPointer<QObject> ktx(konteksti);
    connect(haku, &KpKysely::vastaus, this, [this, avain, pohja, uusi, ktx, ristiriita](QVariant* data) {
        const QVariantMap palvelin = data ? data->toMap() : QVariantMap();
        if (palvelin.isEmpty()) { aseta(avain, uusi); return; }   // ei hakutukea: entinen tapa
        if (!palvelin.contains(avain)) {
            // Puuttuva avain: asetusta ei vielä ole, tai palvelin ei palauta sitä
            // (yli 4000 merkkiä). Pitkää arvoa ei voi verrata ennen tallennusta.
            // TODO: kun palvelimen _expected-tarkistus on tuotannossa, lähetä
            // pohja sen mukana (palvelin hylkää 409:llä). Siihen asti tallennetaan
            // kuten ennen ja merkitään lokiin.
            if (!pohja.isEmpty())
                debugTrace(QString("UNVERIFIED %1 (pitkä arvo, ristiriitaa ei voitu tarkistaa)").arg(avain));
            aseta(avain, uusi);
            return;
        }
        const QString nyt = palvelin.value(avain).toString();
        if (nyt == pohja || nyt == uusi) {
            aseta(avain, uusi);
            return;
        }
        // Toinen kone muutti saman asetuksen: ei kirjoiteta sen päälle
        debugTrace(QString("CONFLICT %1 (toinen kone muutti, ei tallennettu)").arg(avain));
        QVariantMap paivitys;
        paivitys.insert(avain, nyt);
        paivitaValimuisti(paivitys);
        if (ktx && ristiriita) ristiriita(nyt);
    });
    connect(haku, &KpKysely::virhe, this, [this, avain, uusi](int, const QString&, QVariant) {
        aseta(avain, uusi);
    });
    haku->kysy();
}

std::map<int, QString> AsetusModel::avaimet__ = {
    {AlvVelvollinen, "AlvVelvollinen"},
    {EriSarjaan, "erisarjaan"},
    {KateisSarjaan, "kateissarjaan"},
    {OrganisaatioNimi, "Nimi"},
    {Katuosoite, "Katuosoite"},
    {Postinumero, "Postinumero"},
    {Kaupunki, "Kaupunki"},
    {Aputoiminimi, "LaskuAputoiminimi"},
    {Logonsijainti, "LogonSijainti"},
    {LaskuIkkunaKorkeus, "LaskuIkkunaKorkeus"},
    {Puhelin, "Puhelin"},
    {Email, "Email"},
    {Kotisivu, "Kotisivu"},
    {Kotipaikka, "Kotipaikka"},
    {Ytunnus, "Ytunnus"},
    {LaskuIbanit, "LaskuIbanit"},
    {LaskuRF, "LaskuRF"},
    {LaskuQR, "LaskuQR"},
    {LaskuViivakoodi, "LaskuViivakoodi"},
    {LaskuVirtuaaliviivakoodi, "LaskuVirtuaaliViivakoodi"},
    {LaskuTilisiirto, "LaskuTilisiirto"},
    {LaskuKateistili, "LaskuKateistili"},
    {LaskuEnnakkosaatavaTili, "LaskuEnnakkosaatavat"},
    {LaskuSaatavaTili, "LaskuSaatavatili"},
    {EnnakkoAlvTili, "LaskuEnnakkoALV"},
    {LaskuMaksuaika, "LaskuMaksuaika"},
    {EmailSaate, "LaskuEmailSaate"},
    {LaskuPeruskorko, "LaskuPeruskorko"},
    {LaskuEnnakkoTili, "LaskuEnnakkotili"},
    {UID, "UID"},
    {Muistiinpanot, "Muistiinpanot"},
    {AlvKausi, "AlvKausi"},
    {ArkistoRaportit, "arkistoraportit"},
    {Muoto, "muoto"},
    {Laajuus, "laajuus"},
    {Tositesarjat, "tositesarjat"},
    {Tilikartta, "Tilikartta"},
    {SmtpServer, "SmtpServer"},
    {SmtpPort, "SmtpPort"},
    {SmtpUser, "SmtpUser"},
    {SmtpPassword, "SmtpPassword"},
    {EmailSSL, "EmailSSL"},
    {EmailNimi, "EmailNimi"},
    {EmailOsoite, "EmailOsoite"},
    {EmailKopio, "EmailKopio"},
    {EmailMuoto, "EmailMuoto"},
    {TilinpaatosValinnat, "tilinpaatosvalinnat"},
    {TilinpaatosKieli, "tpkieli"},
    {VeroYhteysPuhelin, "VeroYhteysPuhelin"},
    {VeroYhteysHenkilo, "VeroYhteysHenkilo"},
    {Palkkatilit, "palkkatilit"},
    {OvtTunnnus, "OvtTunnus"},
    {Operaattori, "Operaattori"},
    {TilikarttaPvm, "TilikarttaPvm"},
    {VakioTilikartta, "VakioTilikartta"},
    {FinvoiceKaytossa, "FinvoiceKaytossa"},
    {VeroTuloViite, "VeroTuloViite"},
    {PalkkaFiTilit, "PalkkaFiTilit"},
    {Piilotilit, "piilotilit"},
    {Suosikkitilit, "suosikkitilit"},
    {Naytetaantilit, "naytetaantilit"},
    {Laajuudet, "laajuudet"},
    {OletusMenotili, "OletusMenotili"},
    {LaskuRiviTyyppi, "LaskuRiviTyyppi"},
    {OletusMyyntitili, "OletusMyyntitili"},
    {VariKehys, "VariKehys"},
    {VariVarjo, "VariVarjo"},
    {LaskuKorttitili, "LaskuKorttitili"},
    {LaskuLisatiedot, "KirjausLaskuLisatiedot"},
    {Toiminimet, "Aputoiminimet"},
    {TilitietoMaksuHyvaksytty, "TilitietoMaksuHyvaksytty"},
    {AvausKuukausittain, "AvausKuukausittain"},
    {TilinAvausPvm, "TilinavausPvm"},
    {MaventaAutentikointiTila, "MaventaAutentikointiTila"},
    {VeroOmaViite, "VeroOmaViite"},
    {OhitaAlvLukko, "OhitaAlvLukko"},
    {AlvAlkaa, "AlvAlkaa"},
    {NaytaTilinpaatoksenLaatimisPvm, "NaytaTilinpaatoksenLaatimisPvm"},
    {NaytaLaskunTulostusPvm, "LaskuNaytaTulostusPvm"},
    {LaskuModerniUlkoasu, "LaskuModerni"}
};
