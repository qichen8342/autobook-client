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
#include "finvoicetoimittaja.h"
#include "db/kirjanpito.h"
#include "rekisteri/asiakastoimittajadlg.h"
#include "pilvi/pilvikysely.h"
#include "maaritys/verkkolasku/verkkolaskumaaritys.h"
#include <QSettings>
#include <QFileInfo>
#include <QRegularExpression>
#include <QDebug>
#include "model/lasku.h"
#include "db/tositetyyppimodel.h"
#include "model/tositerivi.h"
#include "rekisteri/maamodel.h"
#include "liite/liitteetmodel.h"
#include "model/tositerivit.h"
#include "model/tositerivi.h"
#include "laskutus/tulostus/laskuntulostaja.h"

#include "model/toiminimimodel.h"

FinvoiceToimittaja::FinvoiceToimittaja(QObject *parent) :
    AbstraktiToimittaja(parent)
{

}

void FinvoiceToimittaja::toimita()
{
    if( !kp()->asetukset()->luku("FinvoiceKaytossa") ) {
        virhe(tr("Verkkolaskutusta ei ole määritelty käyttöön kirjanpidon asetuksista"));
    } else if(!kp()->pilvi()->kayttajaPilvessa()) {
        virhe(tr("Verkkolaskujen toimittaminen edellyttää kirjautumista AutoBookin pilveen"));
    } else if( kp()->asetukset()->asetus(AsetusModel::LaskuIbanit).isEmpty() ) {
        virhe(tr("Laskutuksen asetuksissa ei ole määritelty yhtään tilinumeroa."));
    } else {
        if( init_.isEmpty() || init_.value("ovt") != kp()->asetukset()->asetus(AsetusModel::OvtTunnnus))    // Varmistetaan, ettei kirjanpito vaihtunut
            alustaInit();
        if( kp()->asetukset()->luku("FinvoiceKaytossa") == VerkkolaskuMaaritys::PAIKALLINEN) {
           paikallinenVerkkolasku();
        } else if( kp()->asetukset()->luku("FinvoiceKaytossa") == VerkkolaskuMaaritys::MAVENTA) {
            tarkistaOsoite();
        }
    }
}

FinvoiceToimittaja::OsoiteTila FinvoiceToimittaja::arvioiOsoite(const QString &ovt, const QString &valittaja,
                                                                const QVariantList &rekisteri, QStringList *loydetyt)
{
    bool loytyi = false;
    QStringList lista;
    for( const QVariant& v : rekisteri ) {
        const QVariantMap m = v.toMap();
        const QString eia = m.value("eia").toString();
        const QString op = m.value("operator").toString();
        if( eia.isEmpty() || eia.contains(QRegularExpression("\\D")) )
            continue;       // only OVT addresses (digits), as in the customer dialog
        if( eia == ovt && op.compare(valittaja, Qt::CaseInsensitive) == 0 )
            loytyi = true;
        lista << QStringLiteral("%1 (%2)").arg(eia, op);
    }
    if( loydetyt ) *loydetyt = lista;
    if( loytyi ) return OSOITE_KUNNOSSA;
    return lista.isEmpty() ? EI_REKISTERISSA : OSOITE_VANHENTUNUT;
}

void FinvoiceToimittaja::tarkistaOsoite()
{
    // Before sending: is the stored e-invoice address (OVT + operator) still in
    // the address register? Operators change and companies stop receiving
    // e-invoices; sending to a stale address bounces only much later.
    const QVariantMap asiakas = tosite()->kumppanimap();
    const QString ovt = asiakas.value("ovt").toString();
    const QString valittaja = asiakas.value("operaattori").toString();
    const QString alv = asiakas.value("alvtunnus").toString();
    const QString ytunnus = alv.startsWith("FI") ? AsiakasToimittajaDlg::alvToY(alv) : QString();
    if( ytunnus.isEmpty() || ovt.isEmpty() || tosite()->lasku().lahetystapa() == Lasku::POSTITUS ) {
        aloitaMaventa();    // nothing to check against (foreign customer, postal delivery)
        return;
    }

    PilviKysely *pk = new PilviKysely( kp()->pilvi(), KpKysely::GET, kp()->pilvi()->finvoiceOsoite() + "/lookup");
    pk->lisaaAttribuutti("mybid", kp()->asetukset()->ytunnus());
    pk->lisaaAttribuutti("bid", ytunnus);
    pk->naytaPalvelinvirheet(false);
    connect( pk, &PilviKysely::vastaus, this, [this, ovt, valittaja, ytunnus] (QVariant* data) {
        // Not a list (malformed or unexpected response): the check failed, do not block
        if( !data || data->typeId() != QMetaType::QVariantList ) {
            qWarning() << "FinvoiceToimittaja: odottamaton osoitehaun vastaus";
            aloitaMaventa();
            return;
        }
        QStringList loydetyt;
        const OsoiteTila tila = arvioiOsoite(ovt, valittaja, data ? data->toList() : QVariantList(), &loydetyt);
        if( tila == OSOITE_KUNNOSSA ) {
            aloitaMaventa();
        } else if( tila == EI_REKISTERISSA ) {
            virhe(tr("Asiakas (%1) ei ole verkkolaskuosoitteiden rekisterissä eikä voi vastaanottaa verkkolaskuja. "
                     "Lähetä lasku sähköpostilla tai tulosta se.").arg(ytunnus));
        } else {
            virhe(tr("Asiakkaan verkkolaskuosoite %1 (%2) ei ole enää voimassa. Rekisterissä olevat osoitteet: %3. "
                     "Päivitä osoite asiakkaan tietoihin ja lähetä uudelleen.")
                  .arg(ovt, valittaja, loydetyt.join(QStringLiteral(", "))));
        }
    });
    // The check itself failed (network, service down): do not block sending
    connect( pk, &KpKysely::virhe, this, [this] (int koodi, const QString& selitys) {
        qWarning() << "FinvoiceToimittaja: osoitteen tarkistus epäonnistui" << koodi << selitys;
        aloitaMaventa();
    });
    pk->kysy();
}

void FinvoiceToimittaja::alustaInit()
{
    const AsetusModel* asetukset = kp()->asetukset();

    init_.insert("ovt", asetukset->asetus(AsetusModel::OvtTunnnus));
    init_.insert("operaattori", asetukset->asetus(AsetusModel::Operaattori));
    init_.insert("nimi", asetukset->asetus(AsetusModel::OrganisaatioNimi));
    init_.insert("alvtunnus", AsiakasToimittajaDlg::yToAlv( asetukset->asetus(AsetusModel::Ytunnus) ) );
    init_.insert("kotipaikka", asetukset->asetus(AsetusModel::Kotipaikka));
    init_.insert("osoite", asetukset->asetus(AsetusModel::Katuosoite));
    init_.insert("postinumero", asetukset->asetus(AsetusModel::Postinumero));
    init_.insert("kaupunki", asetukset->asetus(AsetusModel::Kaupunki));
    init_.insert("unitdecimals", kp()->asetukset()->luku("LaskuYksikkoDesimaalit", 2));

    QVariantList tilit;
    for(const QString& ibanStr : asetukset->asetus(AsetusModel::LaskuIbanit).split(',')) {
        Iban iban(ibanStr);
        QVariantMap tili;

        tili.insert("iban", iban.valeitta());
        const Tili& haettuTili = kp()->tilit()->tiliIbanilla(iban.valeitta());
        if( haettuTili.onkoValidi() && !haettuTili.bic().isEmpty()) {
            tili.insert("bic", haettuTili.bic());
        } else {
            tili.insert("bic", iban.bic());
        }
        tilit.append(tili);
    }
    init_.insert("tilit", tilit);
}

void FinvoiceToimittaja::paikallinenVerkkolasku()
{
    QString osoite = kp()->pilvi()->finvoiceOsoite() + "/create";
    PilviKysely *pk = new PilviKysely( kp()->pilvi(), KpKysely::POST,
                osoite );
    if( kp()->asetukset()->onko("FinvoiceSOAP")) pk->lisaaAttribuutti("soap");
    connect( pk, &PilviKysely::vastaus, this, &FinvoiceToimittaja::laskuSaapuu);
    connect( pk, &KpKysely::virhe, this, [this] {  this->virhe(tr("Verkkolaskun muodostaminen epäonnistui"));} );

    pk->kysy(finvoiceJson());

}


void FinvoiceToimittaja::laskuSaapuu(QVariant *data)
{
    QByteArray lasku = data->toByteArray();

    QString hakemisto = kp()->settings()->value( QString("FinvoiceHakemisto/%1").arg(kp()->asetukset()->asetus(AsetusModel::UID))).toString();
    QString tnimi = QString("%1/lasku%2.xml")
            .arg(hakemisto)
            .arg(tosite()->lasku().numero().toULong(),8,10,QChar('0'));
    QFile out(tnimi);
    if( !out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        virhe(tr("Laskutiedoston %1 tallentaminen epäonnistui.\n%2").arg(tnimi, out.errorString()));
        return;
    }
    if( out.write(lasku) != lasku.size() || out.error() != QFileDevice::NoError ) {
        virhe(tr("Laskutiedoston %1 kirjoittaminen epäonnistui.\n%2").arg(tnimi, out.errorString()));
        return;
    }
    out.close();
    valmis();
}


QVariantMap FinvoiceToimittaja::finvoiceJson()
{
    QVariantMap asiakas = tosite()->kumppanimap();
    if( (asiakas.value("ovt").toString().isEmpty() || asiakas.value("operaattori").toString().isEmpty()) &&
         tosite()->lasku().lahetystapa() != Lasku::POSTITUS ) {
        virhe(tr("Verkkolaskun saajalle ei ole määritelty verkkolaskutusosoitetta"));
        return QVariantMap();
    }

    MaaModel::Maa maa = MaaModel::instanssi()->maaKoodilla(asiakas.value("maa").toString());
    asiakas.insert("maanimi", maa.englanniksi());

    QVariantMap pyynto;
    QVariantMap init(init_);
    Lasku lasku = tosite()->lasku();

    if( lasku.toiminimi() ) {
        init.insert("aputoiminimi", kp()->toiminimet()->tieto(ToiminimiModel::Nimi, lasku.toiminimi() ));
    }

    pyynto.insert("init", init);
    pyynto.insert("asiakas", asiakas);

    int tyyppi = tosite()->tyyppi();


    if( lasku.maksutapa() == Lasku::KATEINEN  || lasku.maksutapa() == Lasku::KORTTIMAKSU)
        lasku.set("tyyppi", "KUITTI");
    else if( tyyppi == TositeTyyppi::HYVITYSLASKU)
        lasku.set("tyyppi", "HYVITYSLASKU");
    else if( tyyppi == TositeTyyppi::MAKSUMUISTUTUS)
        lasku.set("tyyppi", "MAKSUMUISTUTUS");
    else if( lasku.maksutapa() == Lasku::ENNAKKOLASKU)
        lasku.set("tyyppi", "ENNAKKOLASKU");
    else
        lasku.set("tyyppi", "LASKU");

    pyynto.insert("lasku", lasku.data() );


    for( int i = 0; i < tosite()->rivit()->rowCount(); i++ ) {
        TositeRivi rivi = tosite()->rivit()->rivi(i);
        if( !rivi.unKoodi().isEmpty() ) {
            rivi.setYksikko( kp()->kaanna("UN_" + rivi.unKoodi(), lasku.kieli().toLower()) );
            tosite()->rivit()->asetaRivi(i, rivi);
        }
    }

    pyynto.insert("rivit", tosite()->rivit()->rivit());
    pyynto.insert("docid", tosite()->id());

    return pyynto;

}

void FinvoiceToimittaja::aloitaMaventa()
{
    liitteet_.clear();
    liiteIndeksi_ = -1;

    LaskunTulostaja tulostaja(kp());
    QByteArray kuva = tulostaja.pdf(*tosite());

    // Maventa hyväksyy vain PDF-liitteitä, enintään 10 kpl ja yhteensä 1 Mt
    // (laskun kuva mukaan lukien); tarkistetaan ennen lähetystä
    int lkm = 1;
    qint64 koko = kuva.size();
    for(int i = 0; i < tosite()->liitteet()->rowCount(); i++) {
        const QModelIndex index = tosite()->liitteet()->index(i);
        if( LaskunTulostaja::onkoLaskunKuva( index.data(LiitteetModel::RooliRooli).toString() ))
            continue;
        const QByteArray sisalto = index.data(LiitteetModel::SisaltoRooli).toByteArray();
        if( !sisalto.startsWith("%PDF")) {
            virhe(tr("Verkkolaskun liitteiden on oltava PDF-tiedostoja (%1).")
                  .arg(index.data(LiitteetModel::NimiRooli).toString()));
            return;
        }
        lkm++;
        koko += sisalto.size();
    }
    if( lkm > 10 ) {
        virhe(tr("Verkkolaskussa voi olla enintään 10 liitettä laskun kuva mukaan lukien."));
        return;
    }
    if( koko > 1024 * 1024 ) {
        virhe(tr("Verkkolaskun liitteet saavat olla yhteensä enintään 1 Mt (nyt %1 kt).").arg(koko / 1024));
        return;
    }

    QString osoite = kp()->pilvi()->finvoiceOsoite() + "/attachment";
    PilviKysely *pk = new PilviKysely( kp()->pilvi(), KpKysely::POST,
                osoite );
    connect( pk, &PilviKysely::vastaus, this, &FinvoiceToimittaja::liiteLiitetty);
    connect( pk, &PilviKysely::virhe, this, [this] { this->virhe(tr("Verkkolaskun kuvan liittäminen epäonnistui")); });
    pk->lahetaTiedosto(kuva);

}

QString FinvoiceToimittaja::verkkolaskuNimi(const QString &nimi, int numero)
{
    QString pohja = QFileInfo(nimi).completeBaseName();
    QString paate = QFileInfo(nimi).suffix().toLower();
    if( paate.isEmpty() )
        paate = "pdf";

    // Aksenttimerkit perusmuotoon (ä -> a + yhdistävä merkki, joka pudotetaan)
    QString tulos;
    for( const QChar& c : pohja.normalized(QString::NormalizationForm_KD) ) {
        const ushort u = c.unicode();
        if( (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9') || u == '_' )
            tulos.append(c);
        else if( c.category() == QChar::Mark_NonSpacing )
            continue;
        else if( !tulos.endsWith('_') )
            tulos.append('_');
    }
    while( tulos.startsWith('_') ) tulos.remove(0, 1);
    while( tulos.endsWith('_') ) tulos.chop(1);

    // Ei yhtään latinalaista kirjainta tai numeroa (esim. kiinankielinen nimi)
    if( tulos.isEmpty() )
        tulos = QString("attachment_%1").arg(numero);

    // Sama enimmäispituus kuin palvelimella (46 merkkiä päätteineen)
    tulos = tulos.left(qMax(1, 46 - 1 - int(paate.length())));
    while( tulos.endsWith('_') ) tulos.chop(1);

    return tulos + "." + paate;
}

void FinvoiceToimittaja::liiteLiitetty(QVariant *data)
{
    // Liitetään saapunut
    QVariantMap map = data->toMap();
    if( liiteIndeksi_ < 0) {
        map.insert("nimi", verkkolaskuNimi("invoice_" + tosite()->laskuNumero() + ".pdf"));
    } else {
        const QModelIndex index = tosite()->liitteet()->index(liiteIndeksi_);
        map.insert("nimi", verkkolaskuNimi(index.data(LiitteetModel::NimiRooli).toString(), liitteet_.count()));
    }
    liitteet_.append(map);

    // Siirrytään seuraavaan
    liiteIndeksi_++;

    // Hypätään laskun kuvan ja sen käännöskopioiden yli (voi olla useita peräkkäin)
    while( liiteIndeksi_ < tosite()->liitteet()->rowCount() &&
           LaskunTulostaja::onkoLaskunKuva( tosite()->liitteet()->index(liiteIndeksi_).data(LiitteetModel::RooliRooli).toString() )) {
        liiteIndeksi_++;
    }

    // Jos liitteitä on jäljellä, liitetään seuraava liite, muuten siirrytään
    // eteenpäin
    if( liiteIndeksi_ < tosite()->liitteet()->rowCount()) {
        const QByteArray& sisalto = tosite()->liitteet()->index(liiteIndeksi_).data(LiitteetModel::SisaltoRooli).toByteArray();
        QString osoite = kp()->pilvi()->finvoiceOsoite() + "/attachment";
        PilviKysely *pk = new PilviKysely( kp()->pilvi(), KpKysely::POST,
                    osoite );
        connect( pk, &PilviKysely::vastaus, this, &FinvoiceToimittaja::liiteLiitetty);
        connect( pk, &PilviKysely::virhe, this, [this] { this->virhe(tr("Liitteen liittäminen epäonnistui")); });
        pk->lahetaTiedosto(sisalto);

    } else {
        lahetaMaventa();
    }
}

void FinvoiceToimittaja::lahetaMaventa()
{
    QVariantMap pyynto = finvoiceJson();
    pyynto.insert("liitteet", liitteet_);

    QString osoite = kp()->pilvi()->finvoiceOsoite() + "/invoices/" + kp()->asetukset()->asetus(AsetusModel::Ytunnus);

    PilviKysely *pk = new PilviKysely( kp()->pilvi(), KpKysely::POST,
                osoite );
    connect( pk, &PilviKysely::vastaus, this, &FinvoiceToimittaja::maventaToimitettu);
    connect( pk, &KpKysely::virhe, this, &FinvoiceToimittaja::maventaVirhe);

    pk->kysy(pyynto);

}

void FinvoiceToimittaja::maventaToimitettu(QVariant *data)
{
    // Tosite on voitu jo poistaa (virhe/sulkeminen) ennen Maventan vastausta
    if( !tosite() )
        return;
    QVariantMap tulos = data->toMap();
    QString maventaId = tulos.value("id").toString();

    // Maventa ei vastannut (aikakatkaisu, 5xx tai ei laskun id:tä): tulos on
    // tuntematon, ei epäonnistunut – ei kehoteta lähettämään uudelleen
    if( tulos.value("operatorResultUnknown").toBool() || tulos.value("operatorStatus").toString() == QLatin1String("unknown") ) {
        virhe(tr("Verkkolaskuoperaattori ei vastannut, joten lähetyksen tulos on tuntematon. Tarkista Maventasta, lähtikö lasku, ennen kuin lähetät sen uudelleen."));
        return;
    }

    // Toistettu lähetys, jonka edellisen yrityksen operaattorivastausta ei
    // saatu talteen (HTTP 202): laskua ei merkitä lähetetyksi eikä lähetetä
    // uudelleen, ennen kuin tilanne on tarkistettu
    if( tulos.value("status").toString() == QStringLiteral("operator_result_unknown") ) {
        virhe(tr("Laskun aiemman lähetyksen tulosta ei saatu verkkolaskuoperaattorilta. "
                 "Lasku on voinut jo lähteä. Tarkista tilanne ennen kuin lähetät laskun uudelleen."));
        return;
    }
    if( maventaId.length() > 4 ) {

        tosite()->setData(Tosite::MAVENTAID, maventaId);

        connect( tosite(), &Tosite::talletettu, this, [this] { this->valmis(true);});
        connect( tosite(), &Tosite::tallennusvirhe, this, [this] { this->virhe(tr("Lähetetyksi merkitseminen epäonnistui"));});
        tosite()->tallenna(Tosite::LAHETETTYLASKU);

    } else {
        virhe(tr("Verkkolaskun lähettäminen Maventan palveluun epäonnistui. Tarkasta verkkolaskutuksen asetukset"));
    }  
}

void FinvoiceToimittaja::maventaVirhe(int koodi, const QString &selitys)
{
    if( koodi == 201 ) {
        virhe(tr("Käyttäjää ei ole yhdistetty Maventan tunnukseen. Määritä käyttäjä verkkolaskutuksen asetuksista."));
    } else {
        this->virhe(selitys);
    }

}

