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
#include "sahkopostitoimittaja.h"

#include "smtpclient/SmtpMime"
#include "maaritys/emailmaaritys.h"

#include "laskutus/tulostus/laskuntulostaja.h"
#include "db/kirjanpito.h"
#include <QSettings>
#include "db/asetusmodel.h"
#include "db/tositetyyppimodel.h"

#include "liite/liitteetmodel.h"
#include "pilvi/pilvikysely.h"


SahkopostiToimittaja::SahkopostiToimittaja(QObject *parent)
    : AbstraktiToimittaja(parent)
{

}


void SahkopostiToimittaja::toimita()
{
    ema_.lataa();
    if( ema_.kitsasPalvelin()) {
        lahetaKitsas();
    } else {
        lahetaSmtp();
    }

}

QString SahkopostiToimittaja::viestinOtsikko()
{
    const Lasku lasku = tosite()->constLasku();
    const QString kieli = lasku.kieli().toLower();

    QString otsikko = lasku.tulkkaaMuuttujat( lasku.saateOtsikko() );
    if( otsikko.isEmpty()) {
        otsikko = QString("%3 %1 %2").arg(lasku.numero(), lasku.toiminimiTieto(ToiminimiModel::Nimi),
            tosite()->tyyppi() == TositeTyyppi::HYVITYSLASKU ? tulkkaa("hlasku", kieli) :
                           (tosite()->tyyppi() == TositeTyyppi::MAKSUMUISTUTUS ? tulkkaa("maksumuistutus", kieli)
                                                                            : tulkkaa("laskuotsikko", kieli)));
    };
    return otsikko;
}

void SahkopostiToimittaja::lahetaSmtp()
{
    SmtpClient smtp( ema_.palvelin(),  ema_.portti(), (SmtpClient::ConnectionType) ema_.suojaus());
    smtp.connectToHost();

    // Tehdään tässä välissä viesti valmiiksi
    const Lasku lasku = tosite()->constLasku();

    QString kenelleNimi = tosite()->kumppaninimi();
    QString kenelleEmail = lasku.email();
    QString kieli = lasku.kieli().toLower();

    LaskunTulostaja tulostaja(kp());

    QString otsikko = viestinOtsikko();


    MimeMessage message;

    message.setHeaderEncoding(MimePart::QuotedPrintable);
    message.setSender(EmailAddress(ema_.lahettajaOsoite(), ema_.lahettajaNimi()));
    if( kenelleEmail.contains(",")) {
        QStringList vastaanottajat = kenelleEmail.split(',');
        for(const auto& osoite :  vastaanottajat) {
            message.addRecipient(EmailAddress(osoite));
        }
    } else {
        message.addRecipient(EmailAddress(kenelleEmail, kenelleNimi));
    }


    if( !ema_.kopioOsoite().isEmpty())
        message.addBcc(EmailAddress(ema_.kopioOsoite()));

    message.setSubject(otsikko);

    QString viesti = lasku.tulkkaaMuuttujat(lasku.saate());
    if(viesti.isEmpty())
        viesti = lasku.tulkkaaMuuttujat( kp()->asetukset()->asetus("EmailSaate") );

    MimeText text(viesti);
    message.addPart(&text);

    QString filename = tulkkaa("laskuotsikko",kieli).toLower() + lasku.numero() + ".pdf";
    MimeByteArrayAttachment attachment(filename, tulostaja.pdf(*tosite()));
    attachment.setContentType("application/pdf");
    message.addPart(&attachment);

    QList<MimeByteArrayAttachment*> extraAttachments;

    for(int i=0; i < tosite()->liitteet()->rowCount(); i++) {
        const QModelIndex indeksi = tosite()->liitteet()->index(i);


        if( indeksi.data(LiitteetModel::RooliRooli).toString().isEmpty()) {

            MimeByteArrayAttachment* lisaLiite = new MimeByteArrayAttachment(indeksi.data(LiitteetModel::NimiRooli).toString(),
                                                                    indeksi.data(LiitteetModel::SisaltoRooli).toByteArray() );
            lisaLiite->setContentType(indeksi.data(LiitteetModel::TyyppiRooli).toString());
            extraAttachments.append(lisaLiite);

            message.addPart(lisaLiite);

        }
    }

    // Nyt otetaan yhteys ja kirjaudutaan

    if( !smtp.waitForReadyConnected()) {
        peruSmtpJaYritaKitsasVaraan(
            tr("Sähköpostipalvelimeen %1 yhdistäminen epäonnistui.").arg( ema_.palvelin()),
            extraAttachments);
        return;
    }

    if( !ema_.kayttaja().isEmpty() || !ema_.salasana().isEmpty()) {
        smtp.login(ema_.kayttaja(), ema_.salasana());
        if( !smtp.waitForAuthenticated()) {
            peruSmtpJaYritaKitsasVaraan(
                tr("Sähköpostipalvelimelle %1 kirjautuminen epäonnistui.").arg(ema_.palvelin()),
                extraAttachments);
            smtp.quit();
            return;
        }
    }

    smtp.sendMail(message);
    if( smtp.waitForMailSent()) {
        valmis();
    } else {
        peruSmtpJaYritaKitsasVaraan(
            tr("Laskun lähettäminen omalla sähköpostipalvelimella (%1) epäonnistui.").arg( ema_.palvelin()),
            extraAttachments);
    }

    smtp.quit();

    for(auto ptr : extraAttachments) {
        delete ptr;
    }
}

// Oma SMTP-lähetys epäonnistui (yhteys, kirjautuminen tai itse lähetys) --
// jos tililtä löytyy pilviyhteys, yritetään vielä Kitsaksen omalla
// palvelimella ennen kuin luovutetaan kokonaan. Lähettäjän nimi/osoite
// pysyy samana kummassakin polussa (lahetaViesti() käyttää samaa ema_-
// oliota), joten asiakkaalle näkyvä lähettäjä ei vaihdu -- vain se, minkä
// palvelimen kautta viesti kulkee. Käyttäjälle jää silti näkyvä varoitus,
// jotta rikkinäinen oma asetus ei jää huomaamatta piiloutuen onnistuneen
// varajärjestelmällä-lähetyksen taakse.
void SahkopostiToimittaja::peruSmtpJaYritaKitsasVaraan(const QString &alkuperainenVirhe, QList<MimeByteArrayAttachment*> &extraAttachments)
{
    if( !kp()->yhteysModel() || !kp()->pilvi() || ema_.kitsasPalvelin() ) {
        // Ei pilviyhteyttä (tai varajärjestelmä oli jo se, mikä yritettiin) --
        // ei ole mihin varautua, tämä on lopullinen virhe.
        virhe(alkuperainenVirhe + "\n" + tr("Tarkista sähköpostien lähettämisen asetukset."));
        return;
    }
    varoita(tr("%1\nLasku lähetettiin sen sijaan järjestelmän oletussähköpostipalvelimella. Tarkista omat sähköpostiasetuksesi.").arg(alkuperainenVirhe));
    for(auto ptr : extraAttachments) {
        delete ptr;
    }
    extraAttachments.clear();
    lahetaKitsas();
}

void SahkopostiToimittaja::lahetaKitsas()
{

    liitteet_.clear();
    ladattavat_.clear();

    // Palvelimen /email ottaa liitteet vastaan vain aiemmin /attachment-
    // osoitteeseen ladattujen liitteiden tunnisteina (id) -- viestin sisään
    // upotettu base64-sisältö jätetään siellä kokonaan huomiotta, jolloin
    // asiakkaalle lähtisi lasku ilman PDF:ää. Ladataan siksi ensin kaikki
    // liitteet yksi kerrallaan ja lähetetään viesti vasta sitten.
    LaskunTulostaja tulostaja(kp());

    QVariantMap map;
    map.insert("sisalto", tulostaja.pdf(*tosite()));
    map.insert("filename", tulkkaa("laskuotsikko",tosite()->constLasku().kieli() ).toLower() + tosite()->laskuNumero() + ".pdf");
    map.insert("contentType", "application/pdf");
    ladattavat_.append(map);

    for (int liiteIndeksi = 0; liiteIndeksi < tosite()->liitteet()->rowCount(); liiteIndeksi++)
   {
        // Hypätään laskun kuvan ja sen käännöskopioiden yli
        if( LaskunTulostaja::onkoLaskunKuva( tosite()->liitteet()->index(liiteIndeksi).data(LiitteetModel::RooliRooli).toString() )) {
            continue;
        }

        QVariantMap map;

        const QModelIndex index = tosite()->liitteet()->index(liiteIndeksi);
        map.insert("sisalto", index.data(LiitteetModel::SisaltoRooli).toByteArray());
        map.insert("filename", index.data(LiitteetModel::NimiRooli).toString());
        map.insert("contentType", index.data(LiitteetModel::TyyppiRooli).toString());

        ladattavat_.append(map);
    }

    lataaSeuraavaLiite();

}

void SahkopostiToimittaja::lataaSeuraavaLiite()
{
    if( liitteet_.count() >= ladattavat_.count()) {
        lahetaViesti();
        return;
    }

    const QVariantMap& ladattava = ladattavat_.at(liitteet_.count());
    QMap<QString,QString> meta;
    meta.insert("Filename", ladattava.value("filename").toString());
    const QString tyyppi = ladattava.value("contentType").toString();
    if( !tyyppi.isEmpty())
        meta.insert("Content-type", tyyppi);

    QString osoite = kp()->pilvi()->finvoiceOsoite() + "/attachment";
    PilviKysely *pk = new PilviKysely( kp()->pilvi(), KpKysely::POST,
                osoite );
    connect( pk, &PilviKysely::vastaus, this, &SahkopostiToimittaja::liiteLiitetty);
    connect( pk, &KpKysely::virhe, this, [this] (int, const QString& selitys) {
        this->virhe(tr("Liitteen liittäminen sähköpostiin epäonnistui.") + "\n" + selitys);
    });
    pk->lahetaTiedosto(ladattava.value("sisalto").toByteArray(), meta);
}

void SahkopostiToimittaja::liiteLiitetty(QVariant *data)
{
    const QVariantMap vastaus = data->toMap();
    const QVariantMap& ladattava = ladattavat_.at(liitteet_.count());

    QVariantMap map;
    map.insert("id", vastaus.value("id"));
    map.insert("filename", ladattava.value("filename"));
    map.insert("contentType", ladattava.value("contentType"));
    liitteet_.append(map);

    lataaSeuraavaLiite();
}

void SahkopostiToimittaja::lahetaViesti()
{
    const Lasku lasku = tosite()->constLasku();

    QVariantMap viesti;
    viesti.insert("attachments", liitteet_);
    viesti.insert("senderName", ema_.lahettajaNimi());
    viesti.insert("senderAddress", ema_.lahettajaOsoite());
    // Palvelin lähettää aina alustan omasta noreply-osoitteesta, joten
    // käyttäjän oma osoite annetaan vastausosoitteeksi.
    if( !ema_.lahettajaOsoite().isEmpty())
        viesti.insert("replyTo", ema_.lahettajaOsoite());
    viesti.insert("docid", tosite()->id());

    // Nimi ja osoite on erotettava kulmasulkein ("Nimi" <osoite>) -- ilman
    // niitä palvelin tulkitsee koko merkkijonon yhdeksi virheelliseksi
    // osoitteeksi ("Nimi osoite"@verkkotunnus) ja SMTP hylkää vastaanottajan.
    QString nimi = tosite()->kumppaninimi();
    nimi.remove('"');
    if(lasku.email().contains(",") || nimi.isEmpty()) {
        viesti.insert("to", lasku.email());
    } else {
        viesti.insert("to", QString("\"%1\" <%2>")
                  .arg(nimi, lasku.email().trimmed()) );
    }
    viesti.insert("subject", viestinOtsikko());
    const QString kopioEmail = kp()->asetukset()->asetus(AsetusModel::EmailKopio);
    if( !kopioEmail.isEmpty())
        viesti.insert("bcc", kopioEmail);

    QString teksti = lasku.tulkkaaMuuttujat(lasku.saate());
    if( teksti.isEmpty())
        teksti = lasku.tulkkaaMuuttujat( kp()->asetukset()->asetus("EmailSaate") );
    // Palvelin lukee viestin tekstin kentästä "body"; "text" säilytetään
    // yhteensopivuuden vuoksi.
    viesti.insert("text", teksti);
    viesti.insert("body", teksti);

    QString osoite = kp()->pilvi()->finvoiceOsoite() + "/email" ;

    PilviKysely *pk = new PilviKysely( kp()->pilvi(), KpKysely::POST,
                osoite );
    connect( pk, &PilviKysely::vastaus, this, [this] (QVariant* data) {
        // Saman laskun aiempi lähetys on vielä kesken (HTTP 202 "sending"):
        // ei merkitä lähetetyksi, koska perillemenoa ei ole vielä vahvistettu
        if( data && data->toMap().value("status").toString() == QStringLiteral("sending") ) {
            this->virhe(tr("Laskun sähköpostilähetys on vielä kesken aiemmasta yrityksestä. "
                           "Tarkista hetken kuluttua, lähtikö viesti, ennen kuin lähetät uudelleen."));
            return;
        }
        // Osa vastaanottajista hylättiin, mutta viesti lähti ainakin yhdelle
        // Pilven käännetyt tekstit ensin (warningText / fallbackWarningText)
        const QVariantMap vastaus = data ? data->toMap() : QVariantMap();
        QString varoitus = vastaus.value("warningText").toString();
        if( varoitus.isEmpty() ) varoitus = vastaus.value("warning").toString();
        QString varaVaroitus = vastaus.value("fallbackWarningText").toString();
        if( varaVaroitus.isEmpty() ) varaVaroitus = vastaus.value("fallbackWarning").toString();
        QStringList varoitukset;
        if( !varoitus.isEmpty())
            varoitukset << tr("Sähköposti lähetettiin, mutta kaikki vastaanottajat eivät hyväksyneet sitä.") + "\n" + varoitus;
        // Oma lähetyspalvelin ei toiminut, viesti lähti AutoBookin osoitteesta
        if( !varaVaroitus.isEmpty())
            varoitukset << varaVaroitus;
        if( !varoitukset.isEmpty())
            this->varoita(varoitukset.join("\n\n"));
        this->valmis();
    });
    connect( pk, &KpKysely::virhe, this, [this] (int, const QString& selitys) {
        this->virhe(tr("Laskujen lähettäminen sähköpostilla epäonnistui.") + "\n" + selitys);
    });

    pk->kysy(viesti);


}


