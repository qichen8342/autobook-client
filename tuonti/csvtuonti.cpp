/*
   Copyright (C) 2018 Arto Hyvättinen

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

#include "db/kohdennusmodel.h"
#include "csvtuonti.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonParseError>
#include "tuontisarakedelegaatti.h"
#include "tilimuuntomodel.h"
#include "kirjaus/tilidelegaatti.h"
#include "db/kirjanpito.h"

#include "validator/ibanvalidator.h"
#include "validator/viitevalidator.h"

#include "ui_tilimuuntodlg.h"
#include "db/tositetyyppimodel.h"
#include "model/tositevienti.h"
#include "tuontiapu.h"

#include <QRegularExpression>
#include <QFile>
#include <QDebug>
#include <QMessageBox>

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QtCore5Compat/QTextCodec>
#else
#include <QTextCodec>
#endif


namespace {

// Sisältääkö sarakkeen otsikko jonkin avainsanoista (suomi tai englanti)
bool otsikossa(const QString& otsikko, std::initializer_list<const char*> sanat)
{
    for(const char* sana : sanat)
        if( otsikko.contains(QLatin1String(sana), Qt::CaseInsensitive))
            return true;
    return false;
}

}

namespace Tuonti {



CsvTuonti::CsvTuonti()
    : ui( new Ui::CsvTuonti)
{
    ui->setupUi(this);
}

CsvTuonti::~CsvTuonti()
{
    delete ui;
}

QVariantMap CsvTuonti::tuo(const QByteArray &data)
{
    CsvTuonti tuonti;
    return tuonti.tuonti(data);
}

QVariantMap CsvTuonti::tuonti(const QByteArray &data)
{
    tuoListaan( data );
    if( csv_.count() < 2)
        return QVariantMap();

    ui->tuontiTable->setRowCount( muodot_.count() );
    ui->tiliCombo->suodataTyypilla("ARP");

    TuontiSarakeDelegaatti* delegaatti = new TuontiSarakeDelegaatti();
    ui->tuontiTable->setItemDelegateForColumn(2, delegaatti);

    QStringList otsikot = csv_.first();

    connect( ui->kirjausRadio, SIGNAL(toggled(bool)), delegaatti, SLOT(asetaTyyppi(bool)));
    connect( ui->kirjausRadio, SIGNAL(toggled(bool)), this, SLOT(tarkistaTiliValittu()));
    connect( ui->tiliCombo, &TiliCombo::tiliValittu, this, &CsvTuonti::tarkistaTiliValittu);

    // Arvioidaan, onko tiliote vai kirjaus
    if( otsikot.contains("arkistointitunnus", Qt::CaseInsensitive) ||
        muodot_.contains(TILI) || muodot_.contains(VIITE))
        ui->oteRadio->setChecked(true);


    // Täytetään ruutua
    for(int i=0; i < muodot_.count(); i++)
    {
        // Otsake
        QTableWidgetItem *otsikkoItem = new QTableWidgetItem( otsikot.at(i) );
        otsikkoItem->setFlags(Qt::ItemIsEnabled);
        ui->tuontiTable->setItem(i,0,otsikkoItem);

        QTableWidgetItem *tyyppiItem = new QTableWidgetItem( tyyppiTeksti( muodot_.at(i) ) );
        tyyppiItem->setFlags(Qt::ItemIsEnabled);
        ui->tuontiTable->setItem(i,1,tyyppiItem);

        QTableWidgetItem *tuontiItem = new QTableWidgetItem( 0 );
        tuontiItem->setData(TyyppiRooli, muodot_.at(i));
        ui->tuontiTable->setItem(i,2,tuontiItem);

        if( i < csv_.at(1).count() )
        {
            QTableWidgetItem *esimItem = new QTableWidgetItem( csv_.at(1).at(i));
            esimItem->setFlags(Qt::ItemIsEnabled);
            ui->tuontiTable->setItem(i,3,esimItem);
        }
    }
    paivitaOletukset();
    connect( ui->kirjausRadio, SIGNAL(toggled(bool)), this, SLOT(paivitaOletukset()));
    connect( ui->ohjeNappi, &QPushButton::clicked, []{ kp()->ohje("kirjaus/tuonti");});


    if( exec() == QDialog::Accepted )
    {
        if( ui->kirjausRadio->isChecked())  // Tuo kirjauksia
            return kirjaukset();
        else
            return tiliote();
    }    
    return QVariantMap();

}

QVariantMap CsvTuonti::kirjaukset()
{

    QMap<QString,int> muuntotaulukko;

    QRegularExpression numRe("\\d+");
    auto csvTilinumero = [&numRe](const QString& tieto) {
        return numRe.match(tieto).captured().toInt();
    };
    if( ui->muuntoRadio->isChecked())
    {
        // Tuodaan kirjauksia
        // Ensiksi muuntotaulukko
        QList<QPair<int,QString>> tilinimet;
        QRegularExpression tiliRe("(\\d+)\\s?(.*)");

        for(int r=1; r < csv_.count(); r++)
        {
            int tilinro = 0;
            QString tilinimi;
            for( int c=0; c < muodot_.count(); c++)
            {
                if( c  >= csv_.at(r).count() )
                    continue;   // Rivimäärä ei täsmää

                int tuonti = ui->tuontiTable->item(c,2)->data(Qt::EditRole).toInt();
                QString tieto = csv_.at(r).at(c);
                if( tuonti == DEBETTILI || tuonti == KREDITTILI) {
                    // #1126 Lisätään tilimuuntoon myös debet- ja kredit-tilit
                    QRegularExpressionMatch mats = tiliRe.match(tieto);
                    tilinro = mats.captured(1).toInt();
                    if( mats.captured(2).length() > 2)
                        tilinimi = mats.captured(2);
                    if( !tilinimet.contains(qMakePair(tilinro, tilinimi)))
                        tilinimet.append(qMakePair(tilinro, tilinimi));

                }
                if( tuonti == TILINUMERO )
                {
                    QRegularExpressionMatch mats = tiliRe.match(tieto);
                    tilinro = mats.captured(1).toInt();
                    if( mats.captured(2).length() > 2)
                        tilinimi = mats.captured(2);
                }
                else if( tuonti == TILINIMI)
                    tilinimi = tieto;
            }
            if( !tilinimet.contains(qMakePair(tilinro, tilinimi)))
                tilinimet.append(qMakePair(tilinro, tilinimi));
        }

        TiliMuuntoModel muuntomodel( tilinimet );

        QDialog muuntoDlg;
        Ui::TiliMuunto mUi;
        mUi.setupUi(&muuntoDlg);

        mUi.muuntoView->setModel( &muuntomodel);
        TiliDelegaatti* delegaatti = new TiliDelegaatti(this);
        delegaatti->etsiKayttoon(false);
        mUi.muuntoView->setItemDelegateForColumn( TiliMuuntoModel::UUSI , delegaatti);
        mUi.muuntoView->horizontalHeader()->setStretchLastSection(true);
        connect( mUi.ohjeNappi, &QPushButton::clicked, []{ kp()->ohje("kirjaus/tuonti");});


        if( muuntoDlg.exec() != QDialog::Accepted )
            return QVariantMap();

        // Muuntotaulun haku
        muuntotaulukko = muuntomodel.muunnettu();

        // Varoitetaan tileistä, joille käyttäjä ei valinnut kohdetiliä. Muunnos
        // antaa niille arvon 0, jolloin vientien tili jää tyhjäksi. Ilman tätä
        // varoitusta tällaiset viennit menivät aiemmin hiljaisesti hukkaan.
        QStringList muuntamattomat;
        for(auto it = muuntotaulukko.constBegin(); it != muuntotaulukko.constEnd(); ++it) {
            const QString avain = it.key().trimmed();
            if( it.value() == 0 && !avain.isEmpty() &&
                numRe.match(avain).captured() == avain &&
                !muuntamattomat.contains(avain))
                muuntamattomat.append(avain);
        }
        if( !muuntamattomat.isEmpty()) {
            QMessageBox::warning(this, tr("Kohdetiliä ei valittu"),
                tr("Seuraaville tileille ei valittu kohdetiliä:\n\n%1\n\n"
                   "Näiden rivien tili jää tyhjäksi, ja se on täydennettävä käsin "
                   "ennen tositteen tallentamista.")
                   .arg(muuntamattomat.join(QStringLiteral(", "))));
        }

    }
    QVariantMap map;
    map.insert("tyyppi", TositeTyyppi::TUONTI);
    QVariantList viennit;

    // autobook-automatic-putken tuottama CSV tunnistetaan PELKÄSTÄ
    // ABK_MATCH_CODE-otsikosta, vaikka jokainen solu sarakkeessa olisi
    // tyhjä (esim. kuukausi, jolta ei vielä ole yhtään täsmäytettyä riviä).
    // Tätä tarvitaan, jotta /tositteet-tallennuksen era-linkitys (katso
    // sqlite/routes/tositeroute.cpp: linkitaMatchCodet) käynnistyy myös
    // silloin kun tällä KERTAA tuodulla tositteella itsellään ei ole yhtään
    // matchCode-arvoa -- muuten täysin täsmäyttämättömät, putken tuomat
    // laskut (esim. kuukausi ennen ensimmäistä maksua) eivät koskaan
    // näkyisi avoimina CsvTuonti-reittiä tallennettaessa (vrt. palvelimen
    // /api/journal-imports, joka ajaa linkityksen aina).
    bool onkoAbkPutkituonti = false;
    if( !csv_.isEmpty()) {
        for( const QString& otsikko : csv_.at(0)) {
            if( otsikko.trimmed().compare(QStringLiteral("ABK_MATCH_CODE"), Qt::CaseInsensitive) == 0) {
                onkoAbkPutkituonti = true;
                break;
            }
        }
    }
    if( onkoAbkPutkituonti)
        map.insert("abkJournalImport", true);
    // Pilvikirjanpidossa palvelin muuntaa maksuperusteisen alvin koodit
    // (11->18, 111->418, ...) asiakirjoittain; palvelin kuluttaa lipun
    if( kp()->pilviHoitaaMaksuperusteen() )
        map.insert("csvTuonti", true);

    // CSV:stä tuleva ALVKOODI otetaan sellaisenaan, joten tarkistetaan tässä
    // ainakin ilmeisin virhe: myynnin ja ostojen alvkoodit sekaisin debet-/
    // kredit-suunnan kanssa. Tuonti ei-katkea tästä, mutta käyttäjää
    // varoitetaan, jotta virhe ei jää huomaamatta ennen tositteen tallennusta.
    QStringList alvSuuntaVaroitukset;

    // Tuotu tosite ei muuten saa otsikkoa lainkaan (Tosite::tallennettava()
    // yrittää paikata sen ensimmäisen viennin selitteellä vasta tallennuksen
    // yhteydessä, mikä ei näy tallennusta edeltävissä varoitusdialogeissa --
    // esim. alvTarkastus()-varoitus näytti aina "uusi tosite, ei otsikkoa"
    // riippumatta siitä mitä tuotiin). Käytetään sen sijaan tuodun aineiston
    // päivämääräväliä otsikkona, jotta käyttäjä tunnistaa minkä tuonnin
    // varoitus koskee.
    QDate paivaMin, paivaMax;

    for(int r=1; r < csv_.count(); r++)
    {
        TositeVienti vienti;
        int kreditTili = 0;

        QString tositetunnus;
        QString selite;
        QString matchKoodi;
        QString sm1;
        QString abkLahde;
        QVariantList abkTuotteet;
        QString kohdennusTieto;


        for( int c=0; c < muodot_.count(); c++)
        {
            if( c >= csv_.at(r).count() )
                continue;

            int tuonti = ui->tuontiTable->item(c,2)->data(Qt::EditRole).toInt();
            QString tieto = csv_.at(r).at(c);
            qlonglong sentit = TuontiApu::sentteina(tieto);

            if( tuonti == PAIVAMAARA )
                vienti.setPvm( tulkitsePvm(tieto) );
            else if( tuonti == TOSITETUNNUS)
            {
                tositetunnus = tieto;
                if( !tieto.isEmpty())
                    vienti.setKumppani(tieto);
            }
            else if( tuonti == SELITE && !tieto.isEmpty())
            {
                if( !selite.isEmpty())
                    selite.append(" ");
                selite.append(tieto);
            }
            else if( tuonti == TILINUMERO || tuonti == DEBETTILI || tuonti == KREDITTILI)
            {
                int nro = csvTilinumero(tieto);
                if(nro && !muuntotaulukko.isEmpty())
                    nro = muuntotaulukko.value(QString::number(nro));
                if( tuonti == KREDITTILI)
                    kreditTili = nro;
                else
                    vienti.setTili(nro);
            }
            else if( tuonti == DEBETEURO)
               vienti.setDebet(sentit);
            else if( tuonti == KREDITEURO)
                vienti.setKredit(sentit);
            else if( tuonti == RAHAMAARA)
            {
                if( sentit > 0)
                    vienti.setDebet(sentit);
                else
                    vienti.setKredit(0 - sentit);
            }
            else if( tuonti == KOHDENNUS)
                kohdennusTieto = tieto;
            else if( (tuonti == BRUTTOALVP || tuonti == ALVPROSENTTI) && sentit )
            {
                vienti.setAlvProsentti( sentit / 100.0 );
            }
            else if( tuonti == ALVKOODI && sentit)
            {
                vienti.setAlvKoodi(static_cast<int>(sentit / 100));
            }
            else if( tuonti == RAHASENTIT && tieto.toLongLong() < 100) {
                if( vienti.debetSnt())
                    vienti.setDebet( vienti.debetSnt() + tieto.toLongLong());
                else if(vienti.kreditSnt())
                    vienti.setKredit( vienti.kreditSnt() + tieto.toLongLong());

            }
            else if( tuonti == SAAJAMAKSAJA && !tieto.isEmpty())
                vienti.setKumppani(tieto);
            else if( tuonti == MATCHKOODI && !tieto.isEmpty())
                matchKoodi = tieto;
            else if( tuonti == SPECIAALIMERKKI1 && tieto.trimmed().compare("SM1", Qt::CaseInsensitive) == 0)
                sm1 = QStringLiteral("SM1");
            else if( tuonti == ABKLAHDE && !tieto.isEmpty())
                abkLahde = tieto;
            else if( tuonti == ABKMATCHREASON && !tieto.trimmed().isEmpty())
                vienti.insert("matchReason", tieto.trimmed());
            else if( tuonti == ABKTUOTTEET && !tieto.trimmed().isEmpty()) {
                // ABK_ITEMS: JSON-lista [{"orig":..,"lang":..,"tr":{..}}];
                // virheellinen tai tyhjä solu jätetään pois
                QJsonParseError virhe;
                const QJsonDocument doc = QJsonDocument::fromJson(tieto.toUtf8(), &virhe);
                if( virhe.error == QJsonParseError::NoError && doc.isArray() )
                    abkTuotteet = doc.array().toVariantList();
            }
        }

        if( !matchKoodi.isEmpty())
            vienti.setMatchCode(matchKoodi);
        if( !sm1.isEmpty())
            vienti.setSpecialMarker1(sm1);
        if( !abkTuotteet.isEmpty())
            vienti.insert("items", abkTuotteet);
        if( !abkLahde.isEmpty()) {
            // ABK_SOURCE on muotoa "avain=arvo|avain=arvo", esim.
            // "kind=sale|inv_date=2026-01-18|due=25.01.2026". inv_date on
            // tyypillisesti jo ISO-muodossa, due usein suomalaisessa
            // pp.kk.vvvv-muodossa -- kokeillaan molempia.
            auto jasennaAbkPvm = [](const QString& arvo) {
                QDate pvm = QDate::fromString(arvo, Qt::ISODate);
                if( !pvm.isValid())
                    pvm = QDate::fromString(arvo, QStringLiteral("dd.MM.yyyy"));
                return pvm;
            };
            for( const QString& pari : abkLahde.split(QChar('|'))) {
                const int yhtasuuri = pari.indexOf(QChar('='));
                if( yhtasuuri < 0)
                    continue;
                const QString avain = pari.left(yhtasuuri).trimmed();
                const QString arvo = pari.mid(yhtasuuri + 1).trimmed();
                if( avain.compare(QStringLiteral("inv_date"), Qt::CaseInsensitive) == 0) {
                    const QDate pvm = jasennaAbkPvm(arvo);
                    if( pvm.isValid())
                        vienti.setAbkLaskupvm(pvm.toString(Qt::ISODate));
                } else if( avain.compare(QStringLiteral("due"), Qt::CaseInsensitive) == 0) {
                    const QDate pvm = jasennaAbkPvm(arvo);
                    if( pvm.isValid())
                        vienti.setAbkErapvm(pvm.toString(Qt::ISODate));
                } else if( avain.compare(QStringLiteral("kind"), Qt::CaseInsensitive) == 0 && !arvo.isEmpty()) {
                    // sale / cost / bank / receipt sellaisenaan: pilvi merkitsee
                    // tämän perusteella laskun vastarivit (ostolaskut/myyntilaskut)
                    vienti.insert("abkKind", arvo);
                } else if( avain.compare(QStringLiteral("pay_kind"), Qt::CaseInsensitive) == 0 && !arvo.isEmpty()) {
                    // Purpose of a bank payment from a confirmed match (supplier,
                    // customer_receipt, payroll, expense_claim, tax, fee). Copied as-is.
                    vienti.insert("abkPayKind", arvo.toLower());
                } else if( avain.compare(QStringLiteral("pay_ref"), Qt::CaseInsensitive) == 0 && !arvo.isEmpty()) {
                    vienti.insert("abkPayRef", arvo);
                } else if( avain.compare(QStringLiteral("kind_marker"), Qt::CaseInsensitive) == 0 && !arvo.isEmpty()) {
                    // Receipt / sales / payroll route (X-S, X-P, X-RA..X-RL, X-RM..):
                    // the cloud learns and reads classification memory per route
                    vienti.insert("abkRoute", arvo.toUpper());
                } else if( avain.compare(QStringLiteral("status"), Qt::CaseInsensitive) == 0 && !arvo.isEmpty()) {
                    // not_booked / review: automaation merkintä, näytetään täsmäytyssarakkeessa
                    vienti.insert("abkStatus", arvo.toLower());
                } else if( avain.compare(QStringLiteral("status_reason"), Qt::CaseInsensitive) == 0 && !arvo.isEmpty()) {
                    vienti.insert("abkStatusReason", arvo);
                }
            }
        }

        // Kustannuspaikka vain tulos- ja menotileille (ei alv-, saatava-,
        // velka- eikä pankkiriveille). Tuntematon tai tyhjä ei koskaan estä
        // tuontia: rivi jää oletuskustannuspaikalle ja selitteeseen jää
        // merkintä, jotta käyttäjä voi korjata sen myöhemmin.
        if( !kohdennusTieto.trimmed().isEmpty()) {
            const Tili kohdeTili = kp()->tilit()->tiliNumerolla(vienti.tili());
            if( kohdeTili.onkoValidi() && kohdeTili.onko(TiliLaji::TULOS)) {
                const int id = kohdennusTunnus(kohdennusTieto);
                vienti.setKohdennus(id);
                if( id == 0 ) {
                    const QString merkinta = tr("%1 (kustannuspaikkaa ei löytynyt)").arg(kohdennusTieto.trimmed());
                    selite = selite.isEmpty() ? merkinta : selite + QStringLiteral(" | ") + merkinta;
                }
            }
        }

        if( !tositetunnus.isEmpty())
            vienti.setSelite( QString("%1 : %2").arg(tositetunnus).arg(selite));
        else
            vienti.setSelite( selite );

        // Yksi CsvTuonti-tosite kokoaa monta dokumenttia (esim. kuukauden
        // kaikki laskut) yhteen vientilistaan -- tallennetaan CSV:n oma
        // dokumenttitunnus (sama "Tosite"-sarake kuin ABK_MATCH_CODE/
        // ABK_SOURCE-ryhmittelyssä) joka riville, jotta maksuperusteisen
        // alv:n täydennysvientien haku (TositeRoute::kirjaaMaksuperusteinen-
        // Taydennys) voi rajata itsensä saman dokumentin riveihin eikä
        // sekoita montaa dokumenttia keskenään (peilaa pilven abkDoc-kentän
        // käyttöä, autobook-cloud-00381-8xm).
        if( !tositetunnus.isEmpty())
            vienti.setAbkDoc(tositetunnus);

        if( vienti.alvProsentti() > 1e-5 && !vienti.alvKoodi())
        {
            if( vienti.debet() > 1e-6 )
                vienti.setAlvKoodi(AlvKoodi::OSTOT_BRUTTO);
            else
                vienti.setAlvKoodi(AlvKoodi::MYYNNIT_BRUTTO);
        }

        // ABK-putken CSV-tuonti ei tunne maksuperusteista alv:ia lainkaan --
        // se kirjoittaa aina suoriteperusteiset koodit (11/111/21/221), vaikka
        // kohdekirjanpito olisi maksuperusteinen. Tehdään tässä sama muunnos
        // kuin käyttäjä saisi manuaalisesti kirjatessaan (vrt.
        // apuri/tulomenoapuri.cpp: onkoMaksuperusteinenAlv(pvm) && vastatili
        // on AO/BO), jotta tuonti ei koskaan hiljaa kirjaa suoriteperusteista
        // alv:ia maksuperusteiseen kirjanpitoon: 11->18, 111->418 (BLM-tili,
        // oma era), 21->28, 221->428 (ALM-tili, oma era). Vastatilin (AO/BO)
        // puolella era nollataan alempana, ettei äsken asetettu "oma era"
        // -merkintä vuoda sinne.
        {
            const int koodi = vienti.alvKoodi();
            const bool onMyyntiNetto = koodi == AlvKoodi::MYYNNIT_NETTO;
            const bool onMyyntiAlv   = koodi == AlvKoodi::MYYNNIT_NETTO + AlvKoodi::ALVKIRJAUS;
            const bool onOstoNetto   = koodi == AlvKoodi::OSTOT_NETTO;
            const bool onOstoAlv     = koodi == AlvKoodi::OSTOT_NETTO + AlvKoodi::ALVVAHENNYS;

            // Pilvikirjanpidossa muunnos tehdään palvelimella (csvTuonti-lippu)
            if( kreditTili && !kp()->pilviHoitaaMaksuperusteen() &&
                (onMyyntiNetto || onMyyntiAlv || onOstoNetto || onOstoAlv)) {
                const Tili vastatili = kp()->tilit()->tiliNumerolla(kreditTili);
                const bool avaaAvoimenEran = (onMyyntiNetto || onMyyntiAlv)
                        ? vastatili.onko(TiliLaji::MYYNTISAATAVA)
                        : vastatili.onko(TiliLaji::OSTOVELKA);

                QDate maksuperustePvm = QDate::fromString(vienti.abkLaskupvm(), Qt::ISODate);
                if( !maksuperustePvm.isValid())
                    maksuperustePvm = vienti.pvm();

                if( avaaAvoimenEran && maksuperustePvm.isValid() &&
                    kp()->onkoMaksuperusteinenAlv(maksuperustePvm)) {
                    if( onMyyntiNetto) {
                        vienti.setAlvKoodi(AlvKoodi::MAKSUPERUSTEINEN_MYYNTI);
                    } else if( onMyyntiAlv) {
                        vienti.setAlvKoodi(AlvKoodi::MAKSUPERUSTEINEN_MYYNTI + AlvKoodi::MAKSUPERUSTEINEN_KOHDENTAMATON);
                        vienti.setTili( kp()->tilit()->tiliTyypilla(TiliLaji::KOHDENTAMATONALVVELKA).numero());
                        vienti.setEra(Kitsas::UUSI_ERA);
                    } else if( onOstoNetto) {
                        vienti.setAlvKoodi(AlvKoodi::MAKSUPERUSTEINEN_OSTO);
                    } else if( onOstoAlv) {
                        vienti.setAlvKoodi(AlvKoodi::MAKSUPERUSTEINEN_OSTO + AlvKoodi::MAKSUPERUSTEINEN_KOHDENTAMATON);
                        vienti.setTili( kp()->tilit()->tiliTyypilla(TiliLaji::KOHDENTAMATONALVSAATAVA).numero());
                        vienti.setEra(Kitsas::UUSI_ERA);
                    }
                }
            }
        }

        // Myynnin alvkoodit (11/111) kuuluvat normaalisti kredit-riville ja
        // ostojen alvkoodit (21/221) debet-riville. Jos suunta on väärinpäin,
        // kyseessä on todennäköisesti sekaannus myynti- ja ostokoodin välillä
        // (esim. tuottotili merkitty ostokoodilla) -- kerätään varoitus, ei
        // katkaista tuontia, koska hyvitys-/oikaisuvienneissä suunta on aidosti
        // päinvastainen.
        {
            const int koodi = vienti.alvKoodi();
            const bool onMyyntikoodi = koodi == AlvKoodi::MYYNNIT_NETTO ||
                                       koodi == AlvKoodi::MYYNNIT_NETTO + AlvKoodi::ALVKIRJAUS;
            const bool onOstokoodi = koodi == AlvKoodi::OSTOT_NETTO ||
                                      koodi == AlvKoodi::OSTOT_NETTO + AlvKoodi::ALVVAHENNYS;
            if( onMyyntikoodi && vienti.debetSnt() > 0 && !vienti.kreditSnt() ) {
                alvSuuntaVaroitukset.append(
                    tr("Rivi %1: tili %2, myynnin alvkoodi debet-puolella (%3 €)")
                        .arg(r).arg(vienti.tili()).arg(vienti.debet(), 0, 'f', 2));
            } else if( onOstokoodi && vienti.kreditSnt() > 0 && !vienti.debetSnt() ) {
                alvSuuntaVaroitukset.append(
                    tr("Rivi %1: tili %2, ostojen alvkoodi kredit-puolella (%3 €)")
                        .arg(r).arg(vienti.tili()).arg(vienti.kredit(), 0, 'f', 2));
            }
        }
        // Tuodaan rivi myös silloin, kun tiliä ei tunnistettu, kunhan rivillä on
        // debet- tai kredit-summa. Näin tuonnista ei katoa vientejä hiljaisesti,
        // vaan käyttäjä täydentää puuttuvan tilin tositetta muokatessaan.
        if( vienti.tili() || vienti.debetSnt() || vienti.kreditSnt()) {
            viennit.append(vienti);
            if( vienti.pvm().isValid() ) {
                if( !paivaMin.isValid() || vienti.pvm() < paivaMin )
                    paivaMin = vienti.pvm();
                if( !paivaMax.isValid() || vienti.pvm() > paivaMax )
                    paivaMax = vienti.pvm();
            }
        }

        if( kreditTili) {
            vienti.setTili(kreditTili);
            // Maksuperusteisen alv:n pending-rivi (111->418 / 221->428, ks.
            // yllä) sai oman eränsä (-1) vain itselleen -- vastatili (AO/BO)
            // avaa eränsä normaalisti tositteen tallennuksessa, ei tässä.
            vienti.setEra(0);
            if( vienti.debet() > 1e-5)
                vienti.setKredit(vienti.debet());
            else
                vienti.setDebet(vienti.kredit());
            viennit.append(vienti);
        }
    }

    if( !alvSuuntaVaroitukset.isEmpty() ) {
        QMessageBox::warning(this, tr("Arvonlisäverokoodit"),
            tr("Seuraavilla riveillä alvkoodin suunta ei täsmää debet-/kredit-puolen kanssa. "
               "Tarkista rivit tuonnin jälkeen ennen tositteen tallentamista:\n\n%1")
                .arg(alvSuuntaVaroitukset.join("\n")));
    }

    if( paivaMin.isValid() ) {
        map.insert("otsikko", paivaMin == paivaMax
                    ? paivaMin.toString("dd.MM.yyyy")
                    : QStringLiteral("%1-%2").arg(paivaMin.toString("dd.MM.yyyy"), paivaMax.toString("dd.MM.yyyy")));
    }

    if( !tuntemattomatKohdennukset_.isEmpty()) {
        QStringList nimet;
        for( auto it = tuntemattomatKohdennukset_.cbegin(); it != tuntemattomatKohdennukset_.cend(); ++it)
            nimet << tr("%1: %2 riviä").arg(it.key()).arg(it.value());
        QMessageBox::warning(this, tr("Kustannuspaikat"),
            tr("Seuraavia kustannuspaikkoja ei löytynyt, joten rivit kirjattiin oletuskustannuspaikalle ja selitteeseen jäi merkintä. "
               "Lisää kustannuspaikat asetuksiin (Kustannuspaikat) ja korjaa rivit tarvittaessa:\n\n%1")
                .arg(nimet.join("\n")));
        tuntemattomatKohdennukset_.clear();
    }

    map.insert("viennit", viennit);
    return map;
}

QVariantMap CsvTuonti::tiliote()
{
    QVariantMap map;
    QVariantList tapahtumat;

    map.insert("tili", ui->tiliCombo->valittuTilinumero() );
    QDate alkaa;
    QDate loppuu;

    for(int r=1; r < csv_.count(); r++)
    {

        QVariantMap rivi;
        QDate pvm;

        for( int c=0; c < muodot_.count(); c++)
        {
            int tuonti = ui->tuontiTable->item(c,2)->data(Qt::EditRole).toInt();
            if( c >= csv_.at(r).count())
                continue;

            QString tieto = csv_.at(r).at(c);

            if( tuonti == PAIVAMAARA )
            {
                pvm = tulkitsePvm(tieto);
                rivi.insert("pvm", pvm);
            }
            else if( tuonti == IBAN)
            {
                tieto.remove(' ');
                // Jos suomalainen IBAN, poimitaan vain se. Tämä siksi, että
                // samalla kentällä voi olla myös BIC-kenttä
                if( tieto.startsWith("FI"))
                  tieto = tieto.left(18);
                rivi.insert("iban", tieto);
            }
            else if( tuonti == VIITENRO ) {
                tieto.remove(' ');
                rivi.insert("viite", tieto);
            } else if( tuonti == RAHAMAARA)
            {
                rivi.insert("euro", Euro(TuontiApu::sentteina(tieto)).toString() );
            }
            else if( tuonti == RAHASENTIT) {
                Euro euro( rivi.value("euro").toString());
                if( euro.cents() > 0)
                    euro = euro + Euro(tieto.toLongLong());
                else
                    euro = euro - Euro(tieto.toLongLong());
                rivi.insert("euro", euro.toString());
            }
            else if( tuonti == SELITE && !tieto.isEmpty())
            {
                QString selite = rivi.value("selite").toString();
                if( !selite.isEmpty())
                    selite.append(" ");
                selite.append(tieto);
                rivi.insert("selite", selite);
            }
            else if( tuonti == ARKISTOTUNNUS)
                rivi.insert("arkistotunnus", tieto);
            else if( tuonti == KTOKOODI)
                rivi.insert("ktokoodi", tieto.toInt());
            else if( tuonti == SAAJAMAKSAJA)
                rivi.insert("saajamaksaja", tieto);
            else if( tuonti == MATCHKOODI && !tieto.isEmpty()) {
                rivi.insert("matchCode", tieto);
                rivi.insert("matchCodeEdited", true);
            }
            else if( tuonti == SPECIAALIMERKKI1 && tieto.trimmed().compare("SM1", Qt::CaseInsensitive) == 0)
                rivi.insert("specialMarker1", QStringLiteral("SM1"));

        }
        if( !alkaa.isValid() || pvm < alkaa)
            alkaa = pvm;
        if( !loppuu.isValid() || pvm > loppuu)
            loppuu = pvm;

        tapahtumat.append(rivi);

    }
    map.insert("tyyppi", 400);
    map.insert("alkupvm", alkaa);
    map.insert("loppupvm", loppuu);

    map.insert("tapahtumat", tapahtumat);

    return map;
}

QString CsvTuonti::haistettuKoodattu(const QByteArray &data)
{
    // Haistelee koodausta ääkkösten avulla
    // Vaihtoehtoina utf8, Latin1, 8859-15

    QRegularExpression skandit("[äöÄÖ€]");

    QString utf8 = QString::fromUtf8(data);
    if( utf8.contains(skandit))
        return utf8;

    QString latin1 = QString::fromLatin1(data);
    if( latin1.contains(skandit))
        return latin1;

    QString iso15 = QTextCodec::codecForName("ISO-8859-15")->toUnicode(data);
    if( iso15.contains(skandit))
        return iso15;

    // Ellei muuta, niin oletuksena tulee utf8
    return utf8;
}

QChar CsvTuonti::haistaErotin(const QString &data)
{
    // Päättelee, mikä on CSV-erottimena

    int pilkut = 0;
    int puolipisteet = 0;
    int sarkaimet = 0;

    bool lainattu = false;

    for(const QChar& mki : data)
    {
        if( mki == QChar('\"'))
            lainattu = !lainattu;
        if( !lainattu)
        {
            if( mki == QChar(','))
                pilkut++;
            else if( mki == QChar(';'))
                puolipisteet++;
            else if( mki == QChar('\t'))
                sarkaimet++;
        }
    }
    if( puolipisteet >= pilkut && puolipisteet > sarkaimet)
        return QChar(';');
    else if( sarkaimet > pilkut && sarkaimet > puolipisteet)
        return QChar('\t');
    else
        return QChar(',');
}

QList<QStringList> CsvTuonti::csvListana(const QByteArray &data)
{
    QList<QStringList> csv;

    QString kaikki = haistettuKoodattu(data);
    // UTF-8 BOM pois, ettei se jää ensimmäisen otsikon alkuun
    if( kaikki.startsWith(QChar(0xFEFF)))
        kaikki.remove(0, 1);
    QStringList listana = kaikki.split(QRegularExpression("\\r?\\n"));
    if( listana.isEmpty())
        return {};
    QChar erotin = haistaErotin(listana.first());

    // Nyt sitten luodaan rivi kerrallaan listaa
    for(QString rivi : listana)
    {
        QStringList nykyinenRivi;
        QString nykyinenSana;
        bool lainattuna = false;

        for(int i = 0; i < rivi.length(); i++)
        {
            QChar merkki = rivi.at(i);
            if( merkki == QChar('"'))
            {
                if( lainattuna && rivi.length() > i+1 && rivi.at(i+1) == QChar('"'))
                {
                    nykyinenSana.append('"');
                    i++;
                }
                else
                    lainattuna = !lainattuna;
            }
            else if( !lainattuna && merkki == erotin )
            {
                // Erotin löytyi, sana tuli valmiiksi
                nykyinenRivi.append(nykyinenSana);
                nykyinenSana.clear();
            }
            else
            {
                // Muuten merkki lisätään paikalleen
                nykyinenSana.append(merkki);
            }
        }
        // Lopuksi viimeinen sana riville ja rivi tauluun
        if( nykyinenRivi.length())
        {
            nykyinenRivi.append(nykyinenSana);
            csv.append(nykyinenRivi);
        }
    }
    return csv;
}

QDate CsvTuonti::tulkitsePvm(const QString &teksti)
{
    const QString t = teksti.trimmed();

    // Vuosi ensin: 2026-05-31, 2026.05.31, 2026/05/31
    static const QRegularExpression vuosiEnsinRe(R"(^(\d{4})[-./](\d{1,2})[-./](\d{1,2})(?:[ T].*)?$)");
    // Päivä ensin (suomalainen järjestys): 31.05.2026, 31-05-2026, 31/05/2026, 31.05.26
    static const QRegularExpression paivaEnsinRe(R"(^(\d{1,2})[-./](\d{1,2})[-./](\d{4}|\d{2})(?:[ T].*)?$)");

    QRegularExpressionMatch m = vuosiEnsinRe.match(t);
    if( m.hasMatch() )
        return QDate(m.captured(1).toInt(), m.captured(2).toInt(), m.captured(3).toInt());

    m = paivaEnsinRe.match(t);
    if( m.hasMatch() ) {
        int vuosi = m.captured(3).toInt();
        if( vuosi < 100 )
            vuosi += 2000;
        const QDate paivaEnsin(vuosi, m.captured(2).toInt(), m.captured(1).toInt());
        if( paivaEnsin.isValid() )
            return paivaEnsin;
        // Englanninkielinen (US) järjestys kuukausi ensin: 12/31/2026
        return QDate(vuosi, m.captured(1).toInt(), m.captured(2).toInt());
    }

    return QDate::fromString(t, Qt::RFC2822Date);
}

QString CsvTuonti::tyyppiTeksti(int muoto)
{
    switch (muoto) {
    case TEKSTI:
        return tr("Teksti");
    case LUKUTEKSTI:
        return tr("Luku ja teksti");
    case LUKU:
        return tr("Luku");
    case ALLESATA:
        return tr("Pieni luku");
    case RAHA:
        return tr("Rahamäärä");
    case TILI:
        return tr("IBAN-tilinumero");
    case VIITE:
        return tr("Viitenumero");
    case SUOMIPVM:
    case ISOPVM:
    case USPVM:
    case NDEAPVM:
        return tr("Päivämäärä");        
    default:
        return QString();
    }
}

QString CsvTuonti::tuontiTeksti(int tuominen)
{
    switch (tuominen) {
    case PAIVAMAARA:
        return tr("Päivämäärä");
    case TOSITETUNNUS:
        return tr("Tositteen tunnus");
    case TILINUMERO:
        return tr("Tilin numero");
    case DEBETEURO:
        return tr("Debet euroa");
    case KREDITEURO:
        return tr("Kredit euroa");
    case SELITE:
        return tr("Selite");
    case RAHAMAARA:
        return tr("Määrä euroa");
    case IBAN:
        return tr("IBAN-tilinumero");
    case VIITENRO:
        return tr("Viitenumero");
    case ARKISTOTUNNUS:
        return tr("Arkistotunnus");
    case KOHDENNUS:
        return tr("Kohdennus");
    case TILINIMI:
        return tr("Tilin nimi");
    case BRUTTOALVP:
        return tr("Alv % Bruttokirjaus");
    case SAAJAMAKSAJA:
        return tr("Saajan/Maksajan nimi");
    case KTOKOODI:
        return tr("Tapahtuman lajikoodi");
    case ALVPROSENTTI:
        return tr("Alv %");
    case ALVKOODI:
        return tr("Alvkoodi");
    case DEBETTILI:
        return tr("Debet-tili");
    case KREDITTILI:
        return tr("Kredit-tili");
    case RAHASENTIT:
        return tr("Sentit");
    case MATCHKOODI:
        return tr("Täsmäytyskoodi");
    case SPECIAALIMERKKI1:
        return tr("SM1-merkintä (ei täsmäytystä)");
    case ABKTUOTTEET:
        return tr("Tuotteet (ABK_ITEMS)");
    case ABKMATCHREASON:
        return tr("Täsmäytyksen syy (ABK_MATCH_REASON)");
    default:
        return QString();
    }
}

bool CsvTuonti::onkoCsv(const QByteArray &data)
{
    QByteArray kooditestiin = data.left(1024);
    int ulkona = 0;

    for( char merkki : kooditestiin)
    {
        if( merkki < 10 )
            ulkona++;
    }

    if( ulkona > kooditestiin.length() / 3)
        return false;

    QByteArray testattava = data.left(4096);

    QList<QStringList> lista = CsvTuonti::csvListana(testattava);

    // Kelpo CSV:ssä on alussakin vähintään 2 riviä, ja riveillä sama pituus
    if( lista.count() < 2 )
        return false;

    for(int i=1; i < lista.count()-1; i++)        
        if( lista.at(i).length() < 2 ||  lista.at(i).length() != lista.at(i-1).length())
            // OP:n csv:ssä vain otsikkorivi päättyy puolipisteeseen.
            // Siksi hyväksytään se, että rivi voi päättyä taikka olla päättymättä välimerkkiin
            if( !(lista.at(i-1).last().isEmpty() && lista.at(i-1).length() == lista.at(i).length()+1   ) &&
                !(lista.at(i).last().isEmpty() && lista.at(i).length() == lista.at(i+1).length() ))
                return false;

    return true;
}

void CsvTuonti::paivitaOletukset()
{
    QStringList otsikot = csv_.first();

    bool pvmkaytetty = false;

    if( ui->kirjausRadio->isChecked())  // Kirjauksia
    {
        for(int i=0; i < muodot_.count(); i++)
        {
            QString otsikko = otsikot.at(i).toLower() ;
            Sarakemuoto muoto = muodot_.at(i);

            if( (muoto == SUOMIPVM || muoto == ISOPVM || muoto == USPVM)  && !pvmkaytetty )
            {
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, PAIVAMAARA);
                pvmkaytetty = true;
            }
            else if( muoto == RAHA  && otsikossa(otsikko, {"debet", "debit"}))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, DEBETEURO);
            else if( muoto == RAHA  && otsikossa(otsikko, {"kredit", "credit"}))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, KREDITEURO);
            else if( otsikossa(otsikko, {"tosite", "voucher"}))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, TOSITETUNNUS);
            else if( otsikossa(otsikko, {"selite", "selitys", "kuvaus", "description", "memo", "narrative"}))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, SELITE);
            else if( ((otsikko=="nro" || otsikko=="tilinumero" || otsikko=="tilin numero" ||
                       otsikko=="account" || otsikko=="account number" || otsikko=="account no") && muoto == LUKU) ||
                     ((otsikko.contains("tili") || otsikko == "account") && muoto == LUKUTEKSTI) )
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, TILINUMERO);
            else if( otsikko == "kohdennus" || otsikko == "costcenter" || otsikko == "cost center" || otsikko == "cost centre" )
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, KOHDENNUS);
            else if( (otsikko == "tili"  || otsikko == "luokka" ||
                      otsikko == "account" || otsikko == "account name" || otsikko == "category") && muoto == TEKSTI)
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, TILINIMI);
            else if( otsikko=="alv %" || otsikko=="vat %")
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, BRUTTOALVP);
            else if( otsikko=="yhteensä" || otsikko=="total" || otsikko=="amount" || otsikko.contains("euroa"))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, RAHAMAARA);
            else if( otsikko=="alv%" || otsikko=="alvprosentti" || otsikko=="vat%" || otsikko=="vatpercent" ||
                     otsikko=="vat rate" || otsikko=="tax rate")
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, ALVPROSENTTI);
            else if( otsikko=="alvkoodi" || otsikko=="vatcode" || otsikko=="vat code" || otsikko=="tax code")
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, ALVKOODI);
            else if( (otsikko.contains("debet") && otsikko.contains("tili")) ||
                     otsikko == "debit account" || otsikko == "debitaccount")
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, DEBETTILI);
            else if( (otsikko.contains("kredit") && otsikko.contains("tili")) ||
                     otsikko == "credit account" || otsikko == "creditaccount")
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, KREDITTILI);
            else if( otsikossa(otsikko, {"saaja", "vastapuoli", "maksaja",
                                         "payee", "payer", "counterparty", "beneficiary", "recipient"}) &&
                     !otsikossa(otsikko, {"tili", "account", "iban"}))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, SAAJAMAKSAJA);
            else if( otsikko.contains("matchcode") || otsikko.contains("match_code") ||
                     otsikko.contains("täsmäytyskoodi"))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, MATCHKOODI);
            else if( otsikko.contains("specialmarker1") || otsikko.contains("special_marker1") ||
                     otsikko.contains("mk1"))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, SPECIAALIMERKKI1);
            else if( otsikko.contains("abk_source", Qt::CaseInsensitive) || otsikko.contains("abksource", Qt::CaseInsensitive))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, ABKLAHDE);
            else if( otsikko.trimmed().compare(QStringLiteral("abk_items"), Qt::CaseInsensitive) == 0)
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, ABKTUOTTEET);
            else if( otsikko.trimmed().compare(QStringLiteral("abk_match_reason"), Qt::CaseInsensitive) == 0)
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, ABKMATCHREASON);
            else
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, EITUODA);
        }
    }
    else
    {
        bool rahakaytetty = false;
        bool senttikaytetty = false;
        bool kokoraha = false;

        for(int i=0; i < muodot_.count(); i++)
        {
            const QString& otsikko = otsikot.at(i);
            Sarakemuoto muoto = muodot_.at(i);

            if( (muoto == SUOMIPVM || muoto==ISOPVM || muoto == USPVM) && !pvmkaytetty)
            {
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, PAIVAMAARA);
                pvmkaytetty = true;
            }
            else if( (muoto == RAHA || muoto==LUKU || muoto==ALLESATA) && !rahakaytetty)
            {
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, RAHAMAARA);
                rahakaytetty = true;
                if( muoto == LUKU || muoto == ALLESATA)
                    kokoraha = true;    // Rahamäärä on kokonaisluku joten voidaan tuoda sentit erikseen
            }
            else if( muoto == TILI)
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, IBAN);
            else if( muoto == VIITE || otsikossa(otsikko, {"viite", "reference"}))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, VIITENRO);
            else if( muoto == LUKU && otsikossa(otsikko, {"laji", "type code", "transaction code"}))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, KTOKOODI);
            else if( otsikossa(otsikko, {"arkisto", "archive"}))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, ARKISTOTUNNUS);
            else if( otsikossa(otsikko, {"saaja", "vastapuoli", "maksaja",
                                         "payee", "payer", "counterparty", "beneficiary", "recipient"}) &&
                     !otsikossa(otsikko, {"tili", "account", "iban"}))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, SAAJAMAKSAJA);
            else if( otsikossa(otsikko, {"selite", "viesti", "kuvaus",
                                         "description", "message", "memo", "details", "narrative"}))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, SELITE);
            else if( muoto == ALLESATA && rahakaytetty && !senttikaytetty && kokoraha) {
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, RAHASENTIT);
                senttikaytetty = true;
            }
            else if( otsikko.contains("matchcode", Qt::CaseInsensitive) ||
                     otsikko.contains("match_code", Qt::CaseInsensitive) ||
                     otsikko.contains("täsmäytyskoodi", Qt::CaseInsensitive))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, MATCHKOODI);
            else if( otsikko.contains("specialmarker1", Qt::CaseInsensitive) ||
                     otsikko.contains("special_marker1", Qt::CaseInsensitive) ||
                     otsikko.contains("mk1", Qt::CaseInsensitive))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, SPECIAALIMERKKI1);
            else if( otsikko.contains("abk_source", Qt::CaseInsensitive) || otsikko.contains("abksource", Qt::CaseInsensitive))
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, ABKLAHDE);
            else if( otsikko.trimmed().compare(QStringLiteral("abk_items"), Qt::CaseInsensitive) == 0)
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, ABKTUOTTEET);
            else if( otsikko.trimmed().compare(QStringLiteral("abk_match_reason"), Qt::CaseInsensitive) == 0)
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, ABKMATCHREASON);
            else
                ui->tuontiTable->item(i,2)->setData(Qt::EditRole, EITUODA);
        }
    }
}

void CsvTuonti::tarkistaTiliValittu()
{
    ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(
                ui->kirjausRadio->isChecked() ||  ui->tiliCombo->valittuTilinumero() );
}

int CsvTuonti::tuoListaan(const QByteArray &data)
{
    csv_ = csvListana(data);

    // Tämän jälkeen sitten analysoidaan listaa eli mitä sisältää
    // Päivämäärän perässä voi olla kellonaika, esim. "21.05.2026 13:42:14"
    QRegularExpression suomipvmRe("^[0123]?\\d\\.[01]?\\d\\.\\d{4}([ T]\\d{1,2}:\\d\\d(:\\d\\d)?)?$");
    QRegularExpression isopvmRe("^\\d{4}-[01]\\d-[0123]\\d([ T]\\d{1,2}:\\d\\d(:\\d\\d)?)?$");
    QRegularExpression uspvmRe(R"(^\d\d [A-Z][a-z][a-z] 20\d\d( \d\d:\d\d:\d\d)?$)");
    QRegularExpression ndeaPvmRe(R"(\d{4}/[01]\d/[0123]\d)");
    // Myös tuhaterottimet ja valuuttamerkit: 1,234.56  1.234,56  €12.50  $-3.00
    QRegularExpression rahaRe(R"(^[€$£]?[+-]?[€$£]?(\d+|\d{1,3}([.,]\d{3})+)([.,]\d{0,2})?[€$£]?$)");
    QRegularExpression lukuTekstiRe("^\\d+\\s.*");
    QRegularExpression lukuRe("^[+-]?\\d+$");
    QRegularExpression valiRe("\\s");
    valiRe.setPatternOptions(QRegularExpression::UseUnicodePropertiesOption);


    // Muototauluun luetaan datasarakkeiden muoto
    // Jos yhdelläkin rivillä ei ole samassa muodossa, tulee muodoksi TEKSTI
    muodot_.resize( csv_.first().length() );

    for( int r = 1; r < csv_.count(); r++)
    {
        QStringList rivi = csv_.at(r);

        for(int i=0; i < qMin(rivi.length(), csv_.first().length()); i++)
        {
            const QString& teksti = rivi.at(i);
            QString valeitta = teksti;
            valeitta.remove(valiRe);

            Sarakemuoto muoto = TEKSTI;

            if( valeitta.isEmpty())
                muoto = TYHJA;
            else if( teksti.count(suomipvmRe)  )
                muoto = SUOMIPVM;
            else if( teksti.count(isopvmRe))
                muoto = ISOPVM;
            else if( teksti.contains(uspvmRe))
                muoto = USPVM;
            else if( teksti.contains(ndeaPvmRe))
                muoto = NDEAPVM;
            else if( tulkitsePvm(teksti).isValid() )
                muoto = SUOMIPVM;
            // Tilinumeron kanssa samaan kenttään on voitu tunkea IBAN-joten kokeillaan
            // myös vähän muokatuilla versioilla
            else if( !valeitta.startsWith("RF") &&
                     ( IbanValidator::kelpaako(valeitta) ||
                     IbanValidator::kelpaako(valeitta.left(18)) ||
                     IbanValidator::kelpaako(teksti.left(teksti.indexOf(QChar(' '))) ))  )
                muoto = TILI;
            else if( ViiteValidator::kelpaako(valeitta ) )
                muoto = VIITE;
            else if( teksti.contains(lukuRe)) {
                if( teksti.toLongLong() > -1 && teksti.toLongLong() < 100)
                    muoto = ALLESATA;
                else
                    muoto = LUKU;
            } else if( valeitta.contains(rahaRe))
                muoto = RAHA;
            else if( teksti.contains(lukuTekstiRe))
                muoto = LUKUTEKSTI;


            auto onPvm = [](int m) { return m == SUOMIPVM || m == ISOPVM || m == USPVM || m == NDEAPVM; };

            if(muodot_[i] != TEKSTI && muodot_[i] != muoto && muoto != TYHJA)
            {
                // Eri päivämäärämuotoja samassa sarakkeessa: sarake on silti
                // päivämäärä, koska tulkitsePvm() tulkitsee jokaisen arvon erikseen
                if( onPvm(muodot_[i]) && onPvm(muoto) )
                    ;
                else if( muodot_[i] == TYHJA || (muodot_[i]==LUKU && muoto == LUKUTEKSTI) ||                        
                        (muodot_[i]==LUKU && muoto==RAHA) ||
                        (muodot_[i]==ALLESATA && muoto==LUKU) ||
                        (muodot_[i]==ALLESATA && muoto==RAHA))
                    muodot_[i] = muoto;
                else if( muodot_[i]==RAHA && ( muoto==LUKU || muoto == ALLESATA || muoto==VIITE))
                    muodot_[i] = RAHA;
                else if( (muodot_[i] == LUKU && muoto == VIITE ) || (muodot_[i] == VIITE && muoto == LUKU) )
                    muodot_[i] = LUKU;
                else
                    muodot_[i] = TEKSTI;
            }
        }
    }

    return csv_.count();
}


int CsvTuonti::kohdennusTunnus(const QString &tieto)
{
    // CSV:ssä kustannuspaikan voi antaa numerona (tunniste) tai nimenä millä
    // tahansa kielellä; kirjainkoolla ja ylimääräisillä väleillä ei ole väliä.
    // Tositteen "CP:XX"/"CP-XX"-merkinnästä otetaan pelkkä XX.
    QString haettava = tieto.simplified();
    static const QRegularExpression cpEtuliite(QStringLiteral("^CP\\s*[:\\-]\\s*"), QRegularExpression::CaseInsensitiveOption);
    haettava.remove(cpEtuliite);
    haettava = haettava.trimmed();
    if( haettava.isEmpty())
        return 0;
    bool numero = false;
    const int id = haettava.toInt(&numero);
    if( numero && kp()->kohdennukset()->kohdennus(id).id() == id)
        return id;
    for( Kohdennus k : kp()->kohdennukset()->kohdennukset()) {
        const QVariantMap nimet = k.nimiKielinen().map();
        if( k.nimi().simplified().compare(haettava, Qt::CaseInsensitive) == 0)
            return k.id();
        for( auto it = nimet.cbegin(); it != nimet.cend(); ++it)
            if( it.value().toString().simplified().compare(haettava, Qt::CaseInsensitive) == 0)
                return k.id();
    }
    tuntemattomatKohdennukset_[tieto.trimmed()]++;
    return 0;
}

}
