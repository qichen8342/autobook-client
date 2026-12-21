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

#include <cmath>

#include "poistaja.h"
#include "ui_poistaja.h"
#include "kieli/kielet.h"
#include "kieli/kielicombo.h"
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QScreen>
#include <QGroupBox>
#include <QUrl>
#include <QDesktopServices>
#include <QFile>
#include <QDir>
#include <QFileDialog>
#include <QPushButton>
#include "db/tilimodel.h"

#include "model/tosite.h"
#include "model/tositevienti.h"
#include "model/tositeviennit.h"
#include "liite/liitteetmodel.h"
#include "db/tositetyyppimodel.h"
#include "raportti/raportinkirjoittaja.h"

#include <QSqlQuery>
#include <QDebug>
#include <QMessageBox>
#include <QTemporaryFile>
#include <QPrinter>
#include <QPainter>
#include <QSqlError>

Poistaja::Poistaja(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::Poistaja)
{
    ui->setupUi(this);
    connect( ui->buttonBox, &QDialogButtonBox::helpRequested, [] { kp()->ohje("tilikaudet/tilinpaatos/poistot/");});
}

Poistaja::~Poistaja()
{
    delete ui;
}

int Poistaja::poistotili(int tasetili)
{
    // Kaikki kirjanpidot käyttävät vakiotilikarttaa (yritys), joten poistojen
    // tulostilit ovat kiinteät eivätkä muokattavissa. Sama jako kuin
    // tilikartat/yritys/tilit.json ja vuosi-ilmoituksen (6B) kentät.
    switch (tasetili) {
    case 1021:
        return 6820;
    case 1031: case 1033: case 1035: case 1037: case 1039: case 1041: case 1049:
        return 6830;
    case 1051: case 1055: case 1057: case 1061:
        return 6840;
    case 1073: case 1075: case 1081: case 1089:
        return 6850;
    case 1121: case 1125: case 1131: case 1135: case 1141: case 1165:
        return 6860;
    case 1161: case 1171: case 1173: case 1175: case 1179:
    case 1201: case 1209: case 1211: case 1213: case 1249:
        return 6870;
    case 1301: case 1303: case 1305: case 1315: case 1329:
        return 6890;
    default:
        return 0;
    }
}

bool Poistaja::teepoistot(const Tilikausi &kausi, const QVariantList &poistot,
                          const QVariantMap &saldot, const QString &esto)
{
    saldot_ = saldot;
    // Syy, miksi poistoja ei voi kirjata (jo kirjattu, lukittu, ei poistettavaa);
    // ikkuna näytetään silti, jotta käyttäjä näkee tilanteen
    QString syy = esto;
    if( syy.isEmpty() && poistot.isEmpty())
        syy = tr("Ei poistettavia hyödykkeitä.");
    if( !syy.isEmpty()) {
        ui->otsakeLabel->setText(QStringLiteral("<b>%1</b>").arg(syy.toHtmlEscaped()));
        ui->otsakeLabel->setTextFormat(Qt::RichText);
    }
    if( QPushButton* ok = ui->buttonBox->button(QDialogButtonBox::Ok)) {
        ok->setText(tr("Kirjaa poistot"));
        ok->setEnabled(syy.isEmpty());
    }

    // Suomen poistosäännöt käyttöliittymän kielellä
    QGroupBox* saannot = new QGroupBox(tr("Poistojen säännöt (Suomi)"), this);
    QLabel* saannotTeksti = new QLabel(saannot);
    saannotTeksti->setWordWrap(true);
    saannotTeksti->setTextFormat(Qt::RichText);
    QStringList kohdat = {
        tr("Pysyvien vastaavien hankintameno kirjataan kuluksi suunnitelman mukaisina poistoina sen vaikutusaikana (KPL 5:5 §)."),
        tr("Koneet, kalusto ja ajoneuvot: menojäännöspoisto enintään 25 % vuodessa (EVL 30 §)."),
        tr("Rakennukset: menojäännöspoisto enintään 7 % (myymälä-, tehdas-, varasto- ja työpajarakennukset) tai 4 % (toimisto- ja asuinrakennukset); kevyet rakennelmat 20 % (EVL 34 §)."),
        tr("Aineettomat oikeudet ja pitkävaikutteiset menot: tasapoisto vaikutusaikana, enintään 10 vuotta (EVL 24 §)."),
        tr("Verotuksessa poistoa voi vähentää enintään kirjanpidossa kirjatun määrän (EVL 54 §). Kun kirjanpidon poisto on verotuksen enimmäismäärän suuruinen, vuosi-ilmoitusta ei tarvitse oikaista; enimmäismäärän ylittävä osa (hyllypoisto) vähennetään vasta myöhempinä vuosina."),
        tr("Poistot kirjataan tilikauden viimeiselle päivälle, ja poistolaskelma liitetään tositteeseen."),
        tr("Ohje on yleisluontoinen. Epäselvissä tapauksissa kysy tilitoimistolta.") };
    for( QString& k : kohdat) k = k.toHtmlEscaped();
    saannotTeksti->setText(QStringLiteral("<ul style=\"margin-left:-20px\"><li>") + kohdat.join(QStringLiteral("</li><li>")) + QStringLiteral("</li></ul>"));
    QVBoxLayout* saannotLeiska = new QVBoxLayout(saannot);
    saannotLeiska->addWidget(saannotTeksti);
    if( QVBoxLayout* leiska = qobject_cast<QVBoxLayout*>(layout()))
        leiska->insertWidget(leiska->indexOf(ui->buttonBox), saannot);

    // Poistolaskelman kieli valitaan erikseen (oletuksena käyttöliittymän kieli)
    KieliCombo* kieliCombo = new KieliCombo(this);
    kieliCombo->setAffectUi(false);
    kieliCombo->valitse(Kielet::normalizeLang2(Kielet::instanssi()->nykyinen()));
    QHBoxLayout* kieliRivi = new QHBoxLayout;
    kieliRivi->addStretch();
    kieliRivi->addWidget(new QLabel(tr("Raportin kieli"), this));
    kieliRivi->addWidget(kieliCombo);
    if( QVBoxLayout* leiska = qobject_cast<QVBoxLayout*>(layout()))
        leiska->insertLayout(1, kieliRivi);
    auto paivita = [this, kausi, poistot, kieliCombo] {
        ui->browser->setHtml( poistoehdotus(kausi, poistot, kieliCombo->kieli()).html() );
    };
    connect(kieliCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, paivita);
    paivita();

    // Poistolaskelma PDF:ksi (raportin kielellä), esim. tilinpäätösaineistoon
    QPushButton* pdfNappi = ui->buttonBox->addButton(tr("Tallenna PDF..."), QDialogButtonBox::ActionRole);
    connect(pdfNappi, &QPushButton::clicked, this, [this, kausi, poistot, kieliCombo] {
        const QString polku = QFileDialog::getSaveFileName(this, tr("Tallenna PDF..."),
                QDir::home().filePath(tulkkaa("Poistolaskelma", kieliCombo->kieli()) + QStringLiteral(" %1.pdf").arg(kausi.paattyy().toString("yyyy-MM-dd"))),
                QStringLiteral("PDF (*.pdf)"));
        if( polku.isEmpty()) return;
        QFile tiedosto(polku);
        if( tiedosto.open(QIODevice::WriteOnly) && tiedosto.write(poistoehdotus(kausi, poistot, kieliCombo->kieli()).pdf(false, true)) > 0) {
            tiedosto.close();
            QDesktopServices::openUrl(QUrl::fromLocalFile(polku));
        } else {
            QMessageBox::critical(this, tr("Tallenna PDF..."), tiedosto.errorString());
        }
    });
    // Ikkuna mahtuu näytölle
    if( QScreen* naytto = screen()) {
        const QRect alue = naytto->availableGeometry();
        resize( qMin(width(), alue.width() * 9 / 10), qMin(height(), alue.height() * 85 / 100) );
    }
    if( exec() && syy.isEmpty() ) {
        // Kirjaillaan poistoja tekemällä uusi tosite ja tallentamalla se

        Tosite *poistotosite = new Tosite(this);
        poistotosite->asetaPvm( kausi.paattyy() );
        poistotosite->asetaTyyppi( TositeTyyppi::POISTOLASKELMA );
        poistotosite->asetaOtsikko( tulkkaa("Suunnitelman mukaiset poistot %1").arg(kausi.kausivaliTekstina()));
        poistotosite->asetaSarja( kp()->tositeTyypit()->sarja( TositeTyyppi::POISTOLASKELMA ) ) ;

        poistotosite->liitteet()->lisaa( poistoehdotus(kausi, poistot, kieliCombo->kieli()).pdf(), "poistolaskelma.pdf", "poistolaskelma");

        for( const auto& rivi : poistot) {
            QVariantMap map = rivi.toMap();
            TositeVienti tasevienti;
            TositeVienti tulosvienti;

            Tili* tili = kp()->tilit()->tili(map.value("tili").toInt());
            if( !tili ) {
                QMessageBox::critical(this, tr("Tilikarttavirhe"), tr("Tili %1 puuttuu").arg(map.value("tili").toInt()));
                return false;
            }
            Tili* tulostili = kp()->tilit()->tili( poistotili(tili->numero()) );
            if( !tulostili) {
                QMessageBox::critical(this, tr("Tilikarttavirhe"),
                                      tr("Tilille %1 ei ole määritelty kelvollista poistotiliä. Poistojen automaattikirjaamista ei voi tehdä.")
                                      .arg(tili->nimiNumero()));
                return false;
            }

            tasevienti.setPvm( kausi.paattyy() );
            tasevienti.setTyyppi( TositeVienti::POISTO + TositeVienti::VASTAKIRJAUS);
            tasevienti.setTili( tili->numero());

            tulosvienti.setPvm( kausi.paattyy() );
            tulosvienti.setTyyppi( TositeVienti::POISTO);
            tulosvienti.setTili( tulostili->numero());

            tasevienti.setKredit( map.value("poisto").toDouble());
            tulosvienti.setDebet( map.value("poisto").toDouble());

            tasevienti.setKohdennus( map.value("kohdennus").toInt());
            tulosvienti.setKohdennus( map.value("kohdennus").toInt());

            tulosvienti.setJaksoalkaa( map.contains("jaksoalkaa") ? map.value("jaksoalkaa").toDate() : kausi.alkaa() );
            tulosvienti.setJaksoloppuu( map.contains("jaksoloppuu") ? map.value("jaksoloppuu").toDate() : kausi.paattyy() );
            tulosvienti.setJaksotustili( tili->numero() );      // Jaksotukset tasetilille

            QString selite = map.contains("eraid") ?
                        tulkkaa("Tasaeräpoisto %1 ").arg( map.value("nimike").toString())
                      : tulkkaa("Menojäännöspoisto %1").arg(tili->nimiNumero());

            if( map.contains("eraid"))
                tasevienti.setEra(map.value("eraid").toInt());

            tasevienti.setSelite( selite );
            tulosvienti.setSelite( selite );

            poistotosite->viennit()->lisaa(tasevienti);
            poistotosite->viennit()->lisaa(tulosvienti);

        }
        connect( poistotosite, &Tosite::talletettu, this, &Poistaja::poistettu);
        poistotosite->tallenna();

        return true;
    }
    return false;
}



RaportinKirjoittaja Poistaja::poistoehdotus(const Tilikausi &kausi, const QVariantList &poistot, const QString& kieli)
{
    RaportinKirjoittaja kirjoittaja;
    kirjoittaja.asetaKieli(kieli);

    kirjoittaja.asetaOtsikko(tulkkaa("Poistolaskelma", kieli));
    // Kausi = koko tilikausi (kuten muissa tilinpäätösraporteissa)
    kirjoittaja.asetaKausiteksti( kausi.kausivaliTekstina() );

    kirjoittaja.lisaaSarake("TUN123456/31.12.9999");
    kirjoittaja.lisaaVenyvaSarake();
    kirjoittaja.lisaaEurosarake();
    kirjoittaja.lisaaSarake("Menojäännöspoisto 25 %XX");
    kirjoittaja.lisaaEurosarake();
    kirjoittaja.lisaaEurosarake();

    RaporttiRivi otsikko;
    otsikko.lisaa(tulkkaa("Tili/Pvm", kieli));
    otsikko.lisaa(tulkkaa("Nimike/Kohdennus", kieli));
    otsikko.lisaa(tulkkaa("Saldo ennen", kieli),1, true);
    otsikko.lisaa(tulkkaa("Sääntö", kieli), 1, true);
    otsikko.lisaa(tulkkaa("Poisto", kieli),1,true);
    otsikko.lisaa(tulkkaa("Saldo jälkeen", kieli),1,true);
    kirjoittaja.lisaaOtsake(otsikko);

    // Tileittäin: tilirivi (tili -> kiinteä poistotili), erät tai menojäännös,
    // tilin välisumma; lopuksi kaikki yhteensä ja kirjattavat viennit
    // Yhteenveto: kaikki vakiotilikartan poistettavat tilit, myös nollat
    {
        QMap<int, Euro> poistoTileittain;
        for( const auto& rivi : poistot) {
            const QVariantMap map = rivi.toMap();
            poistoTileittain[map.value("tili").toInt()] += Euro::fromDouble(map.value("poisto").toDouble());
        }
        RaporttiRivi otsake;
        otsake.lisaa(tulkkaa("Yhteenveto", kieli), 6);
        otsake.lihavoi();
        kirjoittaja.lisaaRivi(otsake);
        Euro saldoYht, poistoYht;
        for( int i = 0; i < kp()->tilit()->rowCount(); i++) {
            Tili* tili = kp()->tilit()->tiliPIndeksilla(i);
            if( !tili || tili->otsikkotaso() || !poistotili(tili->numero())) continue;
            Tili* tulostili = kp()->tilit()->tili(poistotili(tili->numero()));
            const Euro saldo(saldot_.value(QString::number(tili->numero())).toString());
            const Euro poisto = poistoTileittain.value(tili->numero());
            saldoYht += saldo;
            poistoYht += poisto;
            RaporttiRivi rr;
            rr.lisaa(QString::number(tili->numero()));
            rr.lisaa(tulostili ? QStringLiteral("%1 → %2").arg(tili->nimi(kieli), tulostili->nimiNumero(kieli)) : tili->nimi(kieli));
            rr.lisaa(saldo, true);
            // Tilin poistosääntö: tasapoisto vuosina tai menojäännöspoisto prosentteina
            if( tili->luku("tasaerapoisto"))
                rr.lisaa(tulkkaa("Tasapoisto %1 v", kieli).arg(tili->luku("tasaerapoisto") / 12), 1, true);
            else if( tili->luku("menojaannospoisto"))
                rr.lisaa(tulkkaa("Menojäännöspoisto %1 %", kieli).arg(tili->luku("menojaannospoisto")), 1, true);
            else
                rr.lisaa(QString());
            rr.lisaa(poisto, true);
            rr.lisaa(saldo - poisto, true);
            kirjoittaja.lisaaRivi(rr);
        }
        RaporttiRivi summa;
        summa.lisaa(QString());
        summa.lisaa(tulkkaa("Kaikki yhteensä", kieli));
        summa.lisaa(saldoYht, true);
        summa.lisaa(QString());
        summa.lisaa(poistoYht, true);
        summa.lisaa(saldoYht - poistoYht, true);
        summa.lihavoi();
        summa.viivaYlle();
        kirjoittaja.lisaaRivi(summa);
        if( !poistot.isEmpty()) {
            kirjoittaja.lisaaRivi();
            RaporttiRivi erittely;
            erittely.lisaa(tulkkaa("Erittely", kieli), 6);
            erittely.lihavoi();
            kirjoittaja.lisaaRivi(erittely);
        }
    }

    int edellinentili = 0;
    Euro tiliEnnen, tiliPoisto;

    // Tilikohtaiset summat ovat yhteenvedossa; erittelyssä vain erät
    auto tiliYhteensa = [&]() {
        tiliEnnen = Euro::Zero;
        tiliPoisto = Euro::Zero;
    };

    for(const auto& rivi : poistot) {
        QVariantMap map = rivi.toMap();
        Tili* tili = kp()->tilit()->tili( map.value("tili").toInt() );
        if( !tili)
            continue;

        if( tili->numero() != edellinentili) {
            tiliYhteensa();
            kirjoittaja.lisaaRivi();
            RaporttiRivi tilirivi;
            tilirivi.lisaa( QString::number( tili->numero() ) );
            // Kiinteä poistojen tulostili näkyviin: "Rakennukset → 6830 Poistot rakennuksista"
            Tili* tulostili = kp()->tilit()->tili( poistotili(tili->numero()) );
            tilirivi.lisaa( tulostili ? QStringLiteral("%1 → %2").arg(tili->nimi(kieli), tulostili->nimiNumero(kieli))
                                      : tili->nimi(kieli), 5);
            tilirivi.lihavoi();
            kirjoittaja.lisaaRivi(tilirivi);
            edellinentili = tili->numero();
        }

        const Euro ennen = Euro::fromDouble(map.value("ennen").toDouble());
        const Euro poisto = Euro::fromDouble(map.value("poisto").toDouble());

        RaporttiRivi rr;
        if( map.contains("eraid")) {
            // Tasaeräpoisto
            rr.lisaa( map.value("pvm").toDate());
            rr.lisaa( map.value("nimike").toString() );
            rr.lisaa( ennen );
            rr.lisaa( tulkkaa("Tasapoisto %1 v", kieli).arg(map.value("poistoaika").toInt() / 12), 1, true);
        } else {
            rr.lisaa("");
            rr.lisaa( kp()->kohdennukset()->kohdennus( map.value("kohdennus").toInt() ).nimi() );
            rr.lisaa( ennen );
            rr.lisaa( tulkkaa("Menojäännöspoisto %1 %", kieli).arg(tili->luku("menojaannospoisto")), 1, true);
        }
        rr.lisaa( poisto );
        rr.lisaa( ennen - poisto );
        kirjoittaja.lisaaRivi(rr);
    }

    // Yhteenveto sisältää jo tilikohtaiset summat, kokonaissumman ja tilit
    // (tasetili -> poistotili), joten erittelyn jälkeen niitä ei toisteta
    return kirjoittaja;
}

