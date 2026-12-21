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

#include <QApplication>
#include <QWebEngineUrlScheme>
#include <QDialog>
#include <QGuiApplication>
#include <QSplashScreen>
#include <QIcon>
#include <QFontDatabase>
#include <QFont>
#include <QPdfDocument>
#include <QDir>
#include <QSharedMemory>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QUrl>

#include "db/kirjanpito.h"
#include "sqlite/sqlitemodel.h"
#include "raportti/raportinkirjoittaja.h"

#include "kitupiikkiikkuna.h"
#include "versio.h"
#include "kieli/kielet.h"

#include <QDebug>

#include <QStyleFactory>
#include <QSettings>

#include "debugtrace.h"

#include <QFile>
#include <QFileInfo>
#include <QCommandLineParser>
#include <QtEnvironmentVariables>
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QStringList>
#include <QTimer>
#include <QDate>
#include <memory>

#include "aloitussivu/tervetulodialogi.h"
#include "maaritys/ulkoasumaaritys.h"
#include "pilvi/pilvimodel.h"

#include "tools/kitsaslokimodel.h"
#include "aloitussivu/toffeelogin.h"
#include "testing/integrationtestcontroller.h"
#include "testing/integrationtesthooks.h"

#include "laskutus/laskunuusinta.h"
#include "tools/autoupdater.h"
#include "tools/crashhandler.h"

namespace {
// Kaikki dialogit modaalisiksi: pääikkunaa ei voi käyttää ennen kuin avattu
// dialogi on suljettu. Moni dialogi avataan show():lla (ei exec()), jolloin se
// olisi muuten ei-modaalinen ja jäi pääikkunan taakse. Modaalisuus asetetaan
// Polish-tapahtumassa, eli ennen ensimmäistä näyttämistä (myöhemmin asetettuna
// se ei tulisi voimaan ilman piilotusta ja uudelleen näyttämistä).
class DialogitModaalisiksi : public QObject
{
public:
    using QObject::QObject;
protected:
    bool eventFilter(QObject* kohde, QEvent* tapahtuma) override
    {
        if( tapahtuma->type() == QEvent::Polish) {
            QDialog* dialogi = qobject_cast<QDialog*>(kohde);
            if( dialogi && dialogi->isWindow() && dialogi->windowModality() == Qt::NonModal)
                dialogi->setWindowModality(Qt::ApplicationModal);
        }
        return QObject::eventFilter(kohde, tapahtuma);
    }
};
}

int main(int argc, char *argv[])
{
    // Installed first, before anything else: turns an unavoidable hard
    // crash (access violation etc.) into a graceful exit -- a minidump
    // under crashdumps\ next to the exe plus a plain message box, instead
    // of the process just silently vanishing. See tools/crashhandler.h for
    // why this can only make the SHUTDOWN graceful, not prevent or recover
    // from the crash itself.
    CrashHandler::install();

    // Required by Qt's own documentation whenever QtWebEngine is used
    // anywhere in the process: "Attribute Qt::AA_ShareOpenGLContexts must
    // be set on QCoreApplication before constructing QGuiApplication."
    // Missing this is a well-known cause of a hard crash (access violation)
    // the first time a QWebEnginePage actually renders/compositing kicks
    // in -- exactly the "every report preview crashes" symptom reported
    // after raportti/raportinkirjoittaja.cpp's new pdfWebEngine()/
    // tulostaWebEngine() (QWebEnginePage-based PDF rendering) started being
    // used unconditionally for every report preview.
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

    // "kitsas:" on pilvisivujen viesti asiakasohjelmalle (esim.
    // kitsas:CLOSE_MENU?id=...). Rekisteröimätöntä skeemaa Chromium kohtelee
    // ulkoisena protokollana ja estää siirtymän, jos käyttäjän klikkauksesta
    // on yli ~5 s (esim. kun sivu odottaa kirjanpidon luontia) -- silloin
    // viesti ei koskaan päässyt acceptNavigationRequestiin. Rekisteröitävä
    // ennen QApplicationin luontia.
    {
        QWebEngineUrlScheme skeema("kitsas");
        skeema.setSyntax(QWebEngineUrlScheme::Syntax::Path);
        // Ei LocalScheme-lippua: verkkosivulta ei saa siirtyä paikalliseen skeemaan
        skeema.setFlags(QWebEngineUrlScheme::SecureScheme);
        QWebEngineUrlScheme::registerScheme(skeema);
    }
    QApplication a(argc, argv);
    a.setApplicationVersion(KITSAS_VERSIO);
    a.setOrganizationDomain("AutoBook.fi");
    a.setOrganizationName("AutoBook Oy");
    a.installEventFilter(new DialogitModaalisiksi(&a));

    KitsasLokiModel::alusta();

    AutoUpdater::alusta();

#if defined (Q_OS_WIN) || defined (Q_OS_MACX)
    a.setStyle(QStyleFactory::create("Fusion"));
#else
    // #120 GNOME-ongelmien takia ei käytetä Linuxissa natiiveja dialogeja
    a.setAttribute(Qt::AA_DontUseNativeDialogs);
#endif
        
    QCommandLineParser parser;
    parser.addOptions({
                          {"api",
                           "Pilvipalvelun osoite",
                           "url",
                           KITSAS_API},
                          {"log",
                          "Lokitiedosto",
                          "tiedostopolku",
                          QString()},
                          {"pro",
                          "Kirjautuminen suoraan pilveen"},
                           {"demo",
                           "Demo-tila"},
                            {"noweb","Käytä aina ulkoista selainta"},
                            {"dump-report-pdf",
                             "Debug: kirjoittaa synteettisen testiraportin vanhalla ja uudella (HTML) "
                             "PDF-moottorilla annettuun hakemistoon (old.pdf / new.pdf) ja sulkeutuu heti, "
                             "ilman kirjautumista -- nopeaan visuaaliseen vertailuun kahden moottorin välillä.",
                             "hakemisto"},
                      });
    IntegrationTestHooks::addCommandLineOptions(parser);
    parser.addVersionOption();
    parser.process(a);
    IntegrationTestHooks::initialize(parser);

    a.setApplicationName( parser.isSet("pro") || PRO_VERSIO ? "AutoBook Pro" : "AutoBook");
#ifndef Q_OS_MACX
    a.setWindowIcon(QIcon(":/pic/autobook-desktop-window-icon-white.png"));
#endif


    Kielet::alustaKielet(":/tr/tulkki.json");

    PilviModel::asetaPilviLoginOsoite( parser.value("api") );
    KitsasLokiModel::setLoggingToFile( parser.value("log") );
    a.setProperty("noweb", parser.isSet("noweb"));

    // Single-instance guard: only one AutoBook (per application name) may run at
    // a time. A second launch detects the existing shared-memory lock and exits
    // instead of opening another window / login dialog. On Windows the segment
    // is freed automatically when the owning process ends; the attach/detach
    // clears a stale segment left by a crash (mainly relevant on Linux).
    QSharedMemory instanceLock( a.applicationName() + QStringLiteral("_single_instance") );
    if( instanceLock.attach() ) {
        instanceLock.detach();
    }
    if( !instanceLock.create(1) ) {
        QMessageBox::information( nullptr, a.applicationName(),
                                 QObject::tr("AutoBook on jo käynnissä.") );
        return 0;
    }

    QStringList argumentit = qApp->arguments();

    // Windowsin asentamattomalla versiolla
    // asetukset kirjoitetaan kitupiikki.ini -tiedostoon

#if defined  (Q_OS_WIN) && defined (KITSAS_PORTABLE)

    QFileInfo info(argumentit.at(0));
    QString polku = info.absoluteDir().absolutePath();

    Kirjanpito kirjanpito(polku);
#else
    Kirjanpito kirjanpito;
#endif

    Kirjanpito::asetaInstanssi(&kirjanpito);

    // Herätetään pilvi-backend heti prosessin käynnistyessä, ennen kuin
    // fontit/UI ehtivät edes latautua -- Cloud Run -palvelu skaalautuu
    // nollaan käyttämättömänä (minScale=0), joten tämä kevyt, tuloksesta
    // piittaamaton pyyntö antaa kylmäkäynnistykselle mahdollisimman paljon
    // aikaa ennen kuin käyttäjä ehtii kirjautumisikkunaan asti. Sama
    // /updateinfo-reitti kuin TervetuloaSivu::haeYoutubeLinkit() käyttää --
    // ei vaadi erillistä backend-reittiä.
    if( kp() && kp()->pilvi() && kp()->networkManager() ) {
        const QString herataUrl = kp()->pilvi()->pilviLoginOsoite();
        if( !herataUrl.isEmpty() ) {
            QNetworkReply* herataVastaus = kp()->networkManager()->get(
                        QNetworkRequest(QUrl(herataUrl + QStringLiteral("/updateinfo"))) );
            QObject::connect(herataVastaus, &QNetworkReply::finished, herataVastaus, &QNetworkReply::deleteLater);
        }
    }

    // Debug-only: dump both PDF engines' output for a synthetic report and
    // exit, with no login/book needed -- lets the two engines be compared as
    // plain files instead of clicking through the running app each time.
    if( parser.isSet("dump-report-pdf") ) {
        QDir outDir( parser.value("dump-report-pdf") );
        outDir.mkpath(".");

        RaportinKirjoittaja raportti;
        raportti.asetaOtsikko("Myynti");
        raportti.asetaKausiteksti("01.01.2026 - 31.12.2026");

        raportti.lisaaPvmSarake();
        raportti.lisaaVenyvaSarake();
        raportti.lisaaEurosarake();

        RaporttiRivi otsake;
        otsake.lisaa("Pvm");
        otsake.lisaa("Selite");
        otsake.lisaa("Euroa", 1, true);
        raportti.lisaaOtsake(otsake);

        const struct { int paiva; const char* selite; double eurot; } testirivit[] = {
            {  5, "Ohjelmistolisenssi Oy",        1250.00 },
            { 12, "Konsultointipalvelu Ab",        480.50 },
            { 19, "Tarvikehankinta - toimisto",     87.30 },
            { 26, "Vuokra elokuu",                 950.00 },
        };
        double summa = 0;
        for( const auto& r : testirivit ) {
            RaporttiRivi rivi;
            rivi.lisaa( QDate(2026,8,r.paiva) );
            rivi.lisaa( r.selite );
            rivi.lisaa( r.eurot );
            raportti.lisaaRivi(rivi);
            summa += r.eurot;
        }
        RaporttiRivi yhteensa;
        yhteensa.lihavoi();
        yhteensa.viivaYlle();
        yhteensa.lisaa("Yhteensä", 2);
        yhteensa.lisaa( summa );
        raportti.lisaaRivi(yhteensa);

        QFile vanha( outDir.filePath("old.pdf") );
        if( vanha.open(QIODevice::WriteOnly) ) {
            vanha.write( raportti.pdf(false, true) );
            vanha.close();
        }
        QFile uusi( outDir.filePath("new.pdf") );
        if( uusi.open(QIODevice::WriteOnly) ) {
            uusi.write( raportti.pdfHtml(true) );
            uusi.close();
        }
        qInfo() << "Dumped" << vanha.fileName() << "and" << uusi.fileName();

        // Second, wider report -- stress-tests the same CSS against a
        // realistic 6-column sales-detail layout instead of the 3-column
        // one above, since column-cramming issues only show up once there's
        // enough columns to fight over the page width.
        RaportinKirjoittaja leveaRaportti;
        leveaRaportti.asetaOtsikko("Myynti eritelty");
        leveaRaportti.asetaKausiteksti("01.01.2026 - 31.12.2026");
        leveaRaportti.lisaaPvmSarake();
        leveaRaportti.lisaaVenyvaSarake();
        leveaRaportti.lisaaSarake("999999XX");
        leveaRaportti.lisaaEurosarake();
        leveaRaportti.lisaaEurosarake();
        leveaRaportti.lisaaEurosarake();

        RaporttiRivi leveaOtsake;
        leveaOtsake.lisaa("Pvm");
        leveaOtsake.lisaa("Tuote");
        leveaOtsake.lisaa("Määrä", 1, true);
        leveaOtsake.lisaa("A-hinta", 1, true);
        leveaOtsake.lisaa("Veroton", 1, true);
        leveaOtsake.lisaa("Verollinen", 1, true);
        leveaRaportti.lisaaOtsake(leveaOtsake);

        const struct { int paiva; const char* tuote; int maara; double ahinta, veroton, verollinen; } leveatRivit[] = {
            {  3, "Kirjanpito-ohjelmiston vuosilisenssi", 1,  990.00,  990.00, 1227.60 },
            {  9, "Käyttöönottokoulutus (2h)",             2,  120.00,  240.00,  297.60 },
            { 14, "Lisäkäyttäjä",                          5,   15.00,   75.00,   93.00 },
            { 22, "Tukipalvelu, kk-maksu",                 1,   49.00,   49.00,   60.76 },
        };
        double leveaSumma = 0;
        for( const auto& r : leveatRivit ) {
            RaporttiRivi rivi;
            rivi.lisaa( QDate(2026,8,r.paiva) );
            rivi.lisaa( r.tuote );
            rivi.lisaa( QString::number(r.maara), 1, true );
            rivi.lisaa( r.ahinta );
            rivi.lisaa( r.veroton );
            rivi.lisaa( r.verollinen );
            leveaRaportti.lisaaRivi(rivi);
            leveaSumma += r.verollinen;
        }
        RaporttiRivi leveaYhteensa;
        leveaYhteensa.lihavoi();
        leveaYhteensa.viivaYlle();
        leveaYhteensa.lisaa("Yhteensä", 5);
        leveaYhteensa.lisaa( leveaSumma );
        leveaRaportti.lisaaRivi(leveaYhteensa);

        QFile vanhaLevea( outDir.filePath("old_wide.pdf") );
        if( vanhaLevea.open(QIODevice::WriteOnly) ) {
            vanhaLevea.write( leveaRaportti.pdf(false, true) );
            vanhaLevea.close();
        }
        QFile uusiLevea( outDir.filePath("new_wide.pdf") );
        if( uusiLevea.open(QIODevice::WriteOnly) ) {
            uusiLevea.write( leveaRaportti.pdfHtml(true) );
            uusiLevea.close();
        }
        qInfo() << "Dumped" << vanhaLevea.fileName() << "and" << uusiLevea.fileName();

        // Third report: mimics Tase/Tuloslaskelma (raportti/laatijat/laatijantasetulos.cpp)
        // -- a section header, indented line items under it (rivi.sisenna()),
        // and a bold subtotal. Indentation was never wired into html() at all
        // until this session -- this is the case that would have shown it.
        RaportinKirjoittaja taseRaportti;
        taseRaportti.asetaOtsikko("Tase");
        taseRaportti.asetaKausiteksti("31.12.2026");
        taseRaportti.lisaaVenyvaSarake();
        taseRaportti.lisaaEurosarake();

        RaporttiRivi vastaavaaOtsikko;
        vastaavaaOtsikko.lihavoi();
        vastaavaaOtsikko.lisaa("VASTAAVAA");
        taseRaportti.lisaaRivi(vastaavaaOtsikko);

        RaporttiRivi pysyvatOtsikko;
        pysyvatOtsikko.sisenna(1);
        pysyvatOtsikko.lihavoi();
        pysyvatOtsikko.lisaa("Pysyvät vastaavat");
        taseRaportti.lisaaRivi(pysyvatOtsikko);

        const struct { int taso; const char* nimi; double summa; } taseRivit[] = {
            { 2, "Koneet ja kalusto",        18500.00 },
            { 2, "Aineettomat oikeudet",      3200.00 },
        };
        double pysyvatSumma = 0;
        for( const auto& r : taseRivit ) {
            RaporttiRivi rivi;
            rivi.sisenna(r.taso);
            rivi.lisaa(r.nimi);
            rivi.lisaa(r.summa);
            taseRaportti.lisaaRivi(rivi);
            pysyvatSumma += r.summa;
        }
        RaporttiRivi pysyvatSumma_;
        pysyvatSumma_.sisenna(1);
        pysyvatSumma_.lihavoi();
        pysyvatSumma_.viivaYlle();
        pysyvatSumma_.lisaa("Pysyvät vastaavat yhteensä");
        pysyvatSumma_.lisaa(pysyvatSumma);
        taseRaportti.lisaaRivi(pysyvatSumma_);
        taseRaportti.lisaaTyhjaRivi();

        RaporttiRivi vastaavaaYhteensa;
        vastaavaaYhteensa.lihavoi();
        vastaavaaYhteensa.viivaYlle();
        vastaavaaYhteensa.lisaa("VASTAAVAA YHTEENSÄ");
        vastaavaaYhteensa.lisaa(pysyvatSumma);
        taseRaportti.lisaaRivi(vastaavaaYhteensa);

        QFile vanhaTase( outDir.filePath("old_tase.pdf") );
        if( vanhaTase.open(QIODevice::WriteOnly) ) {
            vanhaTase.write( taseRaportti.pdf(false, true) );
            vanhaTase.close();
        }
        QFile uusiTase( outDir.filePath("new_tase.pdf") );
        if( uusiTase.open(QIODevice::WriteOnly) ) {
            uusiTase.write( taseRaportti.pdfHtml(true) );
            uusiTase.close();
        }
        qInfo() << "Dumped" << vanhaTase.fileName() << "and" << uusiTase.fileName();

        // Fourth report: mimics Päiväkirja (raportti/laatijat/laatijanpaivakirja.cpp)
        // -- double-entry journal with a Debet/Kredit column pair per line
        // instead of one signed amount column.
        RaportinKirjoittaja paivakirjaRaportti;
        paivakirjaRaportti.asetaOtsikko("Päiväkirja");
        paivakirjaRaportti.asetaKausiteksti("01.08.2026 - 31.08.2026");
        paivakirjaRaportti.lisaaPvmSarake();
        paivakirjaRaportti.lisaaSarake("12345");
        paivakirjaRaportti.lisaaSarake("1234 ArvonlisäverosaamisetXX");
        paivakirjaRaportti.lisaaVenyvaSarake();
        paivakirjaRaportti.lisaaEurosarake();
        paivakirjaRaportti.lisaaEurosarake();

        RaporttiRivi pkOtsake;
        pkOtsake.lisaa("Pvm");
        pkOtsake.lisaa("Tosite");
        pkOtsake.lisaa("Tili");
        pkOtsake.lisaa("Selite");
        pkOtsake.lisaa("Debet", 1, true);
        pkOtsake.lisaa("Kredit", 1, true);
        paivakirjaRaportti.lisaaOtsake(pkOtsake);

        const struct { int paiva; const char* tosite; const char* tili; const char* selite; double debet, kredit; } pkRivit[] = {
            { 3, "1042", "1900 Pankkitili",         "Ohjelmistolisenssi Oy",  1250.00, 0 },
            { 3, "1042", "6100 Ohjelmistokulut",    "Ohjelmistolisenssi Oy",  0,        1250.00 },
            { 9, "1043", "1900 Pankkitili",         "Konsultointipalvelu Ab",  480.50, 0 },
            { 9, "1043", "6200 Ulkopuoliset palvelut", "Konsultointipalvelu Ab", 0,     480.50 },
        };
        double debetSumma = 0, kreditSumma = 0;
        for( const auto& r : pkRivit ) {
            RaporttiRivi rivi;
            rivi.lisaa( QDate(2026,8,r.paiva) );
            rivi.lisaa( r.tosite );
            rivi.lisaa( r.tili );
            rivi.lisaa( r.selite );
            rivi.lisaa( r.debet );
            rivi.lisaa( r.kredit );
            paivakirjaRaportti.lisaaRivi(rivi);
            debetSumma += r.debet;
            kreditSumma += r.kredit;
        }
        RaporttiRivi pkYhteensa;
        pkYhteensa.lihavoi();
        pkYhteensa.viivaYlle();
        pkYhteensa.lisaa("Yhteensä", 4);
        pkYhteensa.lisaa( debetSumma );
        pkYhteensa.lisaa( kreditSumma );
        paivakirjaRaportti.lisaaRivi(pkYhteensa);

        QFile vanhaPk( outDir.filePath("old_paivakirja.pdf") );
        if( vanhaPk.open(QIODevice::WriteOnly) ) {
            vanhaPk.write( paivakirjaRaportti.pdf(false, true) );
            vanhaPk.close();
        }
        QFile uusiPk( outDir.filePath("new_paivakirja.pdf") );
        if( uusiPk.open(QIODevice::WriteOnly) ) {
            uusiPk.write( paivakirjaRaportti.pdfHtml(true) );
            uusiPk.close();
        }
        // Raw HTML dump -- open this directly in any real browser (same
        // Chromium family as QWebEngineView) to see how the WebEngine
        // preview path would actually render it, since this environment
        // can't screenshot a live QWebEngineView window.
        QFile htmlPk( outDir.filePath("paivakirja.html") );
        if( htmlPk.open(QIODevice::WriteOnly) ) {
            htmlPk.write( paivakirjaRaportti.html().toUtf8() );
            htmlPk.close();
        }
        // Actual Chromium-rendered PDF, same pdfWebEngine() path now wired
        // into RaporttiNaytin::data() -- this is what a real export/print
        // will produce, not just the raw html() text.
        QFile webPk( outDir.filePath("web_paivakirja.pdf") );
        if( webPk.open(QIODevice::WriteOnly) ) {
            webPk.write( paivakirjaRaportti.pdfWebEngine(true) );
            webPk.close();
        }
        qInfo() << "Dumped" << vanhaPk.fileName() << "and" << uusiPk.fileName() << "and" << htmlPk.fileName() << "and" << webPk.fileName();

        // Debug-only: render each page of web_paivakirja.pdf to a PNG via
        // QPdfDocument -- lets the page-number stamps be checked visually
        // without relying on any external PDF viewer.
        {
            QPdfDocument pdfKatselu;
            QFile pdfTiedosto( webPk.fileName() );
            if( pdfTiedosto.open(QIODevice::ReadOnly) ) {
                pdfKatselu.load(&pdfTiedosto);
                for( int i=0; i < pdfKatselu.pageCount(); i++) {
                    QSizeF ptKoko = pdfKatselu.pagePointSize(i);
                    QImage kuva = pdfKatselu.render(i, (ptKoko * 2).toSize());
                    kuva.save( outDir.filePath(QString("web_paivakirja_sivu%1.png").arg(i+1)) );
                }
                qInfo() << "Rendered" << pdfKatselu.pageCount() << "page PNGs";
            }
        }

        // Fifth report: mimics Laskut (raportti/laatijat/laatijanlaskut.cpp)
        // -- 7 columns with TWO date columns (issue/due) plus two money
        // columns, stress-testing a wider mixed-type layout than the earlier
        // "wide" case.
        RaportinKirjoittaja laskuRaportti;
        laskuRaportti.asetaOtsikko("Myyntilaskut");
        laskuRaportti.asetaKausiteksti("01.08.2026 - 31.08.2026");
        laskuRaportti.lisaaSarake("XXXXXX");
        laskuRaportti.lisaaPvmSarake();
        laskuRaportti.lisaaPvmSarake();
        laskuRaportti.lisaaEurosarake();
        laskuRaportti.lisaaEurosarake();
        laskuRaportti.lisaaVenyvaSarake();
        laskuRaportti.lisaaVenyvaSarake();

        RaporttiRivi lOtsake;
        lOtsake.lisaa("Numero");
        lOtsake.lisaa("Laskupvm");
        lOtsake.lisaa("Eräpäivä");
        lOtsake.lisaa("Summa", 1, true);
        lOtsake.lisaa("Avoinna", 1, true);
        lOtsake.lisaa("Asiakas");
        lOtsake.lisaa("Selite");
        laskuRaportti.lisaaOtsake(lOtsake);

        const struct { int nro; int lpaiva, epaiva; double summa, avoinna; const char* asiakas; const char* selite; } lRivit[] = {
            { 1042, 3, 17, 1250.00,    0.00, "Esimerkki Oy",     "Ohjelmistolisenssi elokuu" },
            { 1043, 9, 23,  480.50,  480.50, "Testi Ab",         "Konsultointi 4h" },
            { 1044, 15, 29, 950.00,  950.00, "Malli Yhtiö Oy",   "Vuokra syyskuu" },
        };
        double laskuSumma = 0, laskuAvoinna = 0;
        for( const auto& r : lRivit ) {
            RaporttiRivi rivi;
            rivi.lisaa( QString::number(r.nro) );
            rivi.lisaa( QDate(2026,8,r.lpaiva) );
            rivi.lisaa( QDate(2026,8,r.epaiva) );
            rivi.lisaa( r.summa );
            rivi.lisaa( r.avoinna );
            rivi.lisaa( r.asiakas );
            rivi.lisaa( r.selite );
            laskuRaportti.lisaaRivi(rivi);
            laskuSumma += r.summa;
            laskuAvoinna += r.avoinna;
        }
        RaporttiRivi lYhteensa;
        lYhteensa.lihavoi();
        lYhteensa.viivaYlle();
        lYhteensa.lisaa("Yhteensä", 3);
        lYhteensa.lisaa( laskuSumma );
        lYhteensa.lisaa( laskuAvoinna );
        laskuRaportti.lisaaRivi(lYhteensa);

        QFile vanhaL( outDir.filePath("old_laskut.pdf") );
        if( vanhaL.open(QIODevice::WriteOnly) ) {
            vanhaL.write( laskuRaportti.pdf(false, true) );
            vanhaL.close();
        }
        QFile uusiL( outDir.filePath("new_laskut.pdf") );
        if( uusiL.open(QIODevice::WriteOnly) ) {
            uusiL.write( laskuRaportti.pdfHtml(true) );
            uusiL.close();
        }
        qInfo() << "Dumped" << vanhaL.fileName() << "and" << uusiL.fileName();

        // Sixth report: Chinese content -- CJK glyphs run taller than the
        // Latin metrics the header/summary row heights were tuned from,
        // so this is where a too-tight row would clip first. Mirrors the
        // indented Tase structure (triggers the whole-report row-height
        // doubling) plus Chinese column headers (stresses the header
        // row height fix directly).
        RaportinKirjoittaja zhRaportti;
        zhRaportti.asetaOtsikko("资产负债表");
        zhRaportti.asetaKausiteksti("2026-12-31");
        zhRaportti.lisaaVenyvaSarake();
        zhRaportti.lisaaEurosarake();

        RaporttiRivi zhOtsake;
        zhOtsake.lisaa("科目名称");
        zhOtsake.lisaa("金额（欧元）", 1, true);
        zhRaportti.lisaaOtsake(zhOtsake);

        RaporttiRivi zhOtsikko1;
        zhOtsikko1.lihavoi();
        zhOtsikko1.lisaa("资产");
        zhRaportti.lisaaRivi(zhOtsikko1);

        RaporttiRivi zhOtsikko2;
        zhOtsikko2.lihavoi();
        zhOtsikko2.sisenna(1);
        zhOtsikko2.lisaa("非流动资产");
        zhRaportti.lisaaRivi(zhOtsikko2);

        const struct { const char* nimi; double summa; } zhRivit[] = {
            { "机器设备",   18500.00 },
            { "无形资产",    3200.00 },
        };
        double zhSumma = 0;
        for( const auto& r : zhRivit ) {
            RaporttiRivi rivi;
            rivi.sisenna(2);
            rivi.lisaa( r.nimi );
            rivi.lisaa( r.summa );
            zhRaportti.lisaaRivi(rivi);
            zhSumma += r.summa;
        }
        RaporttiRivi zhValisumma;
        zhValisumma.lihavoi();
        zhValisumma.sisenna(1);
        zhValisumma.viivaYlle();
        zhValisumma.lisaa("非流动资产合计");
        zhValisumma.lisaa( zhSumma );
        zhRaportti.lisaaRivi(zhValisumma);

        RaporttiRivi zhTyhja;
        zhRaportti.lisaaRivi(zhTyhja);

        RaporttiRivi zhYhteensa;
        zhYhteensa.lihavoi();
        zhYhteensa.viivaYlle();
        zhYhteensa.lisaa("资产合计");
        zhYhteensa.lisaa( zhSumma );
        zhRaportti.lisaaRivi(zhYhteensa);

        QFile vanhaZh( outDir.filePath("old_zh.pdf") );
        if( vanhaZh.open(QIODevice::WriteOnly) ) {
            vanhaZh.write( zhRaportti.pdf(false, true) );
            vanhaZh.close();
        }
        QFile uusiZh( outDir.filePath("new_zh.pdf") );
        if( uusiZh.open(QIODevice::WriteOnly) ) {
            uusiZh.write( zhRaportti.pdfHtml(true) );
            uusiZh.close();
        }
        qInfo() << "Dumped" << vanhaZh.fileName() << "and" << uusiZh.fileName();

        // Seventh report: mimics Pääkirja (raportti/laatijat/laatijanpaakirja.cpp)
        // -- a bold account-header row (RaporttiRivi::lihavoi(), no
        // sisenna()) immediately followed by regular-weight transaction
        // rows under it, then the next bold account header. This is the
        // exact shape a user reported as still cramped in the running
        // app despite the header/lihava-row height fix -- reproducing it
        // here to measure the actual gap precisely instead of eyeballing
        // a screenshot.
        RaportinKirjoittaja pkkRaportti;
        pkkRaportti.asetaOtsikko("Pääkirja");
        pkkRaportti.asetaKausiteksti("01.01.2026 - 31.12.2026");
        pkkRaportti.lisaaPvmSarake();
        pkkRaportti.lisaaSarake("12345");
        pkkRaportti.lisaaVenyvaSarake();
        pkkRaportti.lisaaEurosarake();
        pkkRaportti.lisaaEurosarake();

        RaporttiRivi pkkOtsake;
        pkkOtsake.lisaa("Pvm");
        pkkOtsake.lisaa("Tosite");
        pkkOtsake.lisaa("Selite");
        pkkOtsake.lisaa("Debet", 1, true);
        pkkOtsake.lisaa("Kredit", 1, true);
        pkkRaportti.lisaaOtsake(pkkOtsake);

        RaporttiRivi pkkTili1;
        pkkTili1.lihavoi();
        pkkTili1.lisaa("2251 Edellisten tilikausien voitto/tappio", 3);
        pkkTili1.lisaa("");
        pkkTili1.lisaa(-50.00);
        pkkRaportti.lisaaRivi(pkkTili1);

        RaporttiRivi pkkTili2;
        pkkTili2.lihavoi();
        pkkTili2.lisaa("2880 Payroll 2880", 3);
        pkkTili2.lisaa("");
        pkkTili2.lisaa(0.00);
        pkkRaportti.lisaaRivi(pkkTili2);

        const struct { int paiva; const char* tosite; const char* selite; double debet; } pkkRivit[] = {
            { 31, "1", "Payroll batch b745 2026-08 | employee=e_official_test Monthly salary", 795.25 },
            { 28, "2", "Payroll batch b747 2026-09 | employee=e_official_test Monthly salary", 795.25 },
        };
        for( const auto& r : pkkRivit ) {
            RaporttiRivi rivi;
            rivi.lisaa( QDate(2026,8,r.paiva) );
            rivi.lisaa( r.tosite );
            rivi.lisaa( r.selite );
            rivi.lisaa( r.debet );
            rivi.lisaa( QString() );
            pkkRaportti.lisaaRivi(rivi);
        }

        QFile vanhaPkk( outDir.filePath("old_paakirja.pdf") );
        if( vanhaPkk.open(QIODevice::WriteOnly) ) {
            vanhaPkk.write( pkkRaportti.pdf(false, true) );
            vanhaPkk.close();
        }
        qInfo() << "Dumped" << vanhaPkk.fileName();

        // Tuloslaskelma with the same rows and figures as a printout from a
        // mainstream Finnish accounting package, rendered through the real
        // WebEngine path (pdfWebEngine) in a Latin, a CJK and an RTL
        // language -- for side-by-side layout comparison. Also long enough
        // to spill onto a second page, exercising the repeated <thead>.
        {
            struct TulosRivi { int taso; const char* teksti; bool lihava; bool otsikko; double kk; double vuosi; };
            const TulosRivi tulosRivit[] = {
                {0, "Liikevaihto", true, false, 21189.90, 133470.37},
                {1, "Yleiset myyntitilit", false, false, 21189.90, 133470.37},
                {2, "3000 Myynti", false, false, 0.00, 14.91},
                {2, "3001 Myynti 14%", false, false, 21189.90, 133455.46},
                {0, "Materiaalit ja palvelut", true, true, 0, 0},
                {1, "Aineet, tarvikkeet ja tavarat", true, true, 0, 0},
                {2, "Ostot tilikauden aikana", false, false, -5381.61, -53021.05},
                {3, "Aine-, tarvike- ja tavaraostot", false, false, -5381.61, -53021.05},
                {4, "4000 Ostot", false, false, -37.87, -295.00},
                {4, "4001 Ostot 14%", false, false, -5343.74, -52726.05},
                {0, "Materiaalit ja palvelut yhteensä", true, false, -5381.61, -53021.05},
                {0, "Henkilöstökulut", true, true, 0, 0},
                {1, "Palkat ja palkkiot", false, false, -5866.55, -35913.14},
                {2, "Työntekijöiden palkat ja palkkiot", false, false, -5866.55, -35913.14},
                {3, "5000 Työssäoloajan normaalipalkat", false, false, -5820.00, -34920.00},
                {3, "5100 Lisät ja korvaukset", false, false, -46.55, -993.14},
                {1, "Henkilösivukulut", true, false, -501.34, -7570.10},
                {2, "Eläkekulut", false, false, -413.83, -6750.14},
                {3, "6100 Eläkevakuutusmaksut", false, false, -413.83, -2381.33},
                {3, "6200 YEL", false, false, 0.00, -4368.81},
                {2, "Muut henkilösivukulut", false, false, -87.51, -819.96},
                {3, "6300 Sosiaaliturvamaksut", false, false, -63.64, -375.06},
                {3, "6400 Pakolliset vakuutusmaksut", false, false, -23.87, -146.14},
                {3, "6500 Muut henkilöstön vakuutusmaksut", false, false, 0.00, -298.76},
                {0, "Henkilöstökulut yhteensä", true, false, -6367.89, -43483.24},
                {0, "Liiketoiminnan muut kulut", false, false, -6636.73, -45356.84},
                {1, "Vapaaehtoiset henkilösivukulut", false, false, -38.94, -777.88},
                {2, "7030 Työterveyshuolto", false, false, -38.94, -777.88},
                {1, "Toimitilakulut", false, false, -6487.90, -39592.72},
                {2, "7230 Toimitilavuokrat", false, false, -5319.95, -31919.70},
                {2, "7310 Muut vuokrat ja vastikkeet", false, false, -80.02, -400.10},
                {2, "7340 Käyttö ja huolto", false, false, -293.53, -485.90},
                {2, "7360 Siivous ja puhtaanapito", false, false, -89.02, -655.86},
                {2, "7380 Vesi ja jätevesi", false, false, 0.00, -849.23},
                {2, "7390 Sähkö ja lämmitys", false, false, -705.38, -4146.53},
                {2, "7400 Jätehuolto", false, false, 0.00, -439.08},
                {2, "7430 Korjaukset", false, false, 0.00, -696.32},
                {1, "Kone- ja kalustokulut", false, false, 0.00, -768.06},
                {2, "7720 Kone- ja kalustovuokrat", false, false, 0.00, -715.72},
                {2, "7750 Koneiden ja kaluston pienhankinnat", false, false, 0.00, -52.34},
                {1, "Myyntikulut", false, false, -35.21, -352.17},
                {2, "8000 Myyntikulut", false, false, -35.21, -352.17},
                {1, "Markkinointikulut", false, false, 0.00, -663.34},
                {2, "8050 Markkinointikulut", false, false, 0.00, -663.34},
                {1, "Hallintopalvelut", false, false, 0.00, -1976.00},
                {2, "8380 Taloushallintopalvelut", false, false, 0.00, -1976.00},
                {1, "Muut hallintokulut", false, false, -74.69, -1226.59},
                {2, "8450 Muut hallintokulut", false, false, 0.00, -150.00},
                {2, "8500 Puhelinkulut", false, false, -46.73, -243.48},
                {2, "8564 Pankkikulut", false, false, -27.96, -169.12},
                {2, "8584 Vastuuvakuutukset", false, false, 0.00, -384.22},
                {2, "8620 Toimistotarvikkeet", false, false, 0.00, -279.77},
                {0, "Liikevoitto (-tappio)", true, false, 2803.67, -8390.76},
                {1, "Rahoitustuotot ja -kulut", true, true, 0, 0},
                {2, "9160 Muut korko- ja rahoitustuotot", false, false, 0.00, 0.04},
                {1, "Rahoitustuotot ja -kulut yhteensä", true, false, 0.00, 0.04},
                {0, "Tulos ennen tilinpäätössiirtoja ja veroja", true, false, 2803.67, -8390.72},
                {0, "Tilikauden voitto (tappio)", true, false, 2803.67, -8390.72},
            };
            for( const QString kieli : { QStringLiteral("fi"), QStringLiteral("zh"), QStringLiteral("fa") } ) {
                RaportinKirjoittaja tulos;
                tulos.asetaKieli(kieli);
                tulos.asetaOtsikko("Tuloslaskelma");
                tulos.lisaaVenyvaSarake();
                tulos.lisaaEurosarake();
                tulos.lisaaEurosarake();
                RaporttiRivi otsake(RaporttiRivi::EICSV);
                otsake.lisaa("");
                otsake.lisaa("6/2024", 1, true);
                otsake.lisaa("1/2024 - 6/2024", 1, true);
                tulos.lisaaOtsake(otsake);
                for( const auto& r : tulosRivit ) {
                    RaporttiRivi rivi;
                    rivi.sisenna(r.taso);
                    if( r.lihava ) rivi.lihavoi();
                    rivi.lisaa(r.teksti);
                    if( !r.otsikko ) {
                        rivi.lisaa(r.kk, true);
                        rivi.lisaa(r.vuosi, true);
                    }
                    tulos.lisaaRivi(rivi);
                }
                QFile webTulos( outDir.filePath(QString("web_tulos_%1.pdf").arg(kieli)) );
                if( webTulos.open(QIODevice::WriteOnly) ) {
                    webTulos.write( tulos.pdfWebEngine(true) );
                    webTulos.close();
                }
                qInfo() << "Dumped" << webTulos.fileName();
            }
        }
        return 0;
    }

#if defined (Q_OS_WIN)
    // Kierretään Qt:n bugi resurssitiedostosta ladattujen fonttien käytössä
    // PDF-tiedostoa luotaessa kopioimalla fontti ensin tilapäistiedostoon

    QTemporaryDir dir;

    if (dir.isValid())    {

        dir.setAutoRemove(true);

        QString tempPolku = dir.path();

        QString sansPolku = tempPolku + "/FreeSans.ttf";
        QFile::copy(":/aloitus/FreeSans.ttf",sansPolku);
        QFontDatabase::addApplicationFont(sansPolku);

        QString monoPolku = tempPolku + "/FreeMono.ttf";
        QFile::copy(":/aloitus/FreeMono.ttf", monoPolku);
        QFontDatabase::addApplicationFont(monoPolku);

        QString code128Polku = tempPolku + "/code128_XL.ttf";
        QFile::copy(":/lasku/code128_XL.ttf", code128Polku);
        QFontDatabase::addApplicationFont(code128Polku);
    }

    else

    {
        QFontDatabase::addApplicationFont(":/aloitus/FreeSans.ttf");
        QFontDatabase::addApplicationFont(":/aloitus/FreeMono.ttf");
        QFontDatabase::addApplicationFont(":/lasku/code128_XL.ttf");
    }
#else

    QFontDatabase::addApplicationFont(":/aloitus/FreeSans.ttf");
    QFontDatabase::addApplicationFont(":/aloitus/FreeMono.ttf");
    QFontDatabase::addApplicationFont(":/lasku/code128_XL.ttf");

#endif

    // Fonttimääritykset
    UlkoasuMaaritys::oletusfontti__ = a.font();
    UlkoasuMaaritys::sovellaTallennettuTeema();
    QString fonttinimi = kp()->settings()->value("Fontti").toString();
    // FreeSans used to be written as a custom selection by older releases.
    // On Windows it prevents the language-aware native UI font fallback from
    // taking effect, so migrate only that legacy value back to the default.
#ifdef Q_OS_WIN
    if( fonttinimi == QStringLiteral("FreeSans") ) {
        kp()->settings()->remove("Fontti");
        kp()->settings()->remove("FonttiKoko");
        fonttinimi.clear();
    }
#endif
    if( !fonttinimi.isEmpty()) {
        a.setFont( QFont( fonttinimi, kp()->settings()->value("FonttiKoko").toInt()) );
    }

    // If login (before the main window exists) resolves to a cloud book that
    // should be auto-opened, opening it is deferred until after the main
    // window is up (see LoginService::setDeferCloudOpen / pendingCloudId):
    // opening a book cascades into a whole batch of network-triggered loads
    // (products, groups, apartments, company names, ...) that must not run
    // while we are still inside the login dialog's / splash's own nested
    // event-loop plumbing -- doing so has caused real hangs.
    int pendingCloudId = 0;
    std::unique_ptr<KitupiikkiIkkuna> preparedIkkuna;

    if( parser.isSet("pro") ||  PRO_VERSIO ) {
        PilviKayttaja::asetaVersioMoodi(PilviKayttaja::PRO);
        ToffeeLogin loginDlg;
        if(loginDlg.keyExec() != QDialog::Accepted) {
            return 0;
        }
        pendingCloudId = loginDlg.pendingCloudId();
    } else if( !IntegrationTestHooks::skipWelcome() &&
               (!IntegrationTestHooks::mode() || IntegrationTestHooks::email().trimmed().isEmpty()) ) {
        // Testitilassakin näytetään kirjautuminen, jos automaattista
        // kirjautumista (--test-email) ei ole annettu: käyttäjä kirjautuu
        // itse (esim. Googlella) ja testi jatkuu sen jälkeen.
        // First-step login screen. Skipped when integration-test hooks are
        // active so the automated auto-login (which drives the hidden panel
        // login form) keeps working. Rejecting the dialog ("Sulje ohjelma")
        // closes the program; accepting it means the user either logged in or
        // chose "use without logging in" (local mode).
        debugTrace("before TervetuloDialogi construct");
        TervetuloDialogi tervetuloa;
        debugTrace("before TervetuloDialogi exec");
        int tervetuloaResult = tervetuloa.exec();
        debugTrace(QString("after TervetuloDialogi exec result=%1").arg(tervetuloaResult));
        if( tervetuloaResult != QDialog::Accepted)
            return 0;
        pendingCloudId = tervetuloa.pendingCloudId();
        kp()->settings()->setValue("ViimeksiVersiolla", a.applicationVersion());
    }
    a.setProperty("deferredCloudOpenPending", pendingCloudId > 0);
    a.setProperty("demo", parser.isSet("demo"));

    QSplashScreen *splash = nullptr;
    debugTrace("before splash");
    splash = new QSplashScreen;
    debugTrace("splash constructed");
    QString splashPath = QString(":/pic/splash_%1.png").arg(Kielet::instanssi()->uiKieli());
    debugTrace(QString("splashPath candidate=%1").arg(splashPath));
    if( !QFile::exists(splashPath) ) {
        splashPath = ":/pic/splash_fi.png";
    }
    debugTrace(QString("splashPath final=%1").arg(splashPath));
    QPixmap splashPixmap(splashPath);
    debugTrace(QString("splash pixmap loaded isNull=%1").arg(splashPixmap.isNull()));
    splash->setPixmap( splashPixmap );
    // Splash image hidden per request -- the object itself (and its
    // finish()/delete lifecycle below) is kept as-is, since other code
    // relies on it existing during startup; only the visible show() is
    // skipped.
    debugTrace("splash show skipped (disabled)");

// ---- 加载 ./font 目录下的所有字体（支持 .ttf / .otf / .ttc）----
{
    debugTrace("before font block");
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString cwd    = QDir::currentPath();
    const QStringList extraDirs = {
        appDir + "/font",
        cwd    + "/font",
        appDir + "/../font",
        appDir + "/../../font"
    };

    const QStringList patterns = {"*.ttf", "*.otf", "*.ttc"};

    for (const QString &dirPath : extraDirs) {
        debugTrace(QString("font dir scan start: %1").arg(dirPath));
        QDir d(dirPath);
        if (!d.exists())
            continue;

        for (const QString &pat : patterns) {
            const QStringList files = d.entryList(QStringList() << pat, QDir::Files);
            for (const QString &fn : files) {
                debugTrace(QString("addApplicationFont: %1").arg(fn));
                QFontDatabase::addApplicationFont(d.absoluteFilePath(fn));
            }
        }
        debugTrace(QString("font dir scan end: %1").arg(dirPath));
    }

    debugTrace("before QFontDatabase().families()");
    // Pick a good default UI font per language. A user-chosen font (the
    // "Fontti" setting) always wins and is left untouched.
    const bool hasCustomFont = !kp()->settings()->value("Fontti").toString().isEmpty();
    const QStringList fams = QFontDatabase().families();
    debugTrace("after QFontDatabase().families()");
    const QString preferredUiFamily = Kielet::preferredSansFamily();
    const bool isChinese = Kielet::instanssi() && Kielet::instanssi()->uiKieli().startsWith("zh");
    const bool isThai = Kielet::instanssi() && Kielet::instanssi()->uiKieli().startsWith("th");

    if (isChinese) {
        // Chinese: Microsoft YaHei UI is the clean, modern standard for
        // Chinese UIs on Windows (FangSong is a thin print/document serif and
        // looked poor for interface text).
        const QStringList prefer = {
            "Microsoft YaHei UI",
            "Microsoft YaHei",
            "Noto Sans CJK SC",
            "Source Han Sans SC",
            "PingFang SC",
            "WenQuanYi Micro Hei",
            "SimHei",
            "SimSun",
            "NSimSun"
        };
        QString chosenFamily;
        for (const QString &fam : prefer) {
            if (fams.contains(fam)) {
                chosenFamily = fam;
                break;
            }
        }
        if( chosenFamily.isEmpty() ) {
            chosenFamily = "SimSun";
        }

        // Route the bundled Latin fonts (and common hardcoded ones) to the
        // chosen CJK family so Chinese glyphs render everywhere.
        QFont::insertSubstitution("FreeSans",         chosenFamily);
        QFont::insertSubstitution("FreeMono",         chosenFamily);
        QFont::insertSubstitution("Arial",            chosenFamily);
        QFont::insertSubstitution("Times New Roman",  chosenFamily);

        if( !hasCustomFont && fams.contains(chosenFamily) ) {
            QFont f = a.font();
            f.setFamily(chosenFamily);
            a.setFont(f);
        }
    } else if( isThai ) {
        QFont::insertSubstitution("FreeSans", preferredUiFamily);
        QFont::insertSubstitution("FreeMono", preferredUiFamily);
        QFont::insertSubstitution("Arial", preferredUiFamily);
        QFont::insertSubstitution("Times New Roman", preferredUiFamily);

        if( !hasCustomFont && fams.contains(preferredUiFamily) ) {
            QFont f = a.font();
            f.setFamily(preferredUiFamily);
            a.setFont(f);
        }
    } else if( !hasCustomFont ) {
        // Other languages: prefer a clean native UI font over the bundled
        // FreeSans (which looks dated on Windows). Segoe UI covers Latin,
        // Cyrillic (ru) and extended Latin (et, tr) cleanly.
        const QStringList prefer = {
            "Segoe UI",
            "Noto Sans",
            "DejaVu Sans",
            "Arial"
        };
        for (const QString &fam : prefer) {
            if (fams.contains(fam)) {
                QFont f = a.font();
                f.setFamily(fam);
                a.setFont(f);
                break;
            }
        }
    }
    debugTrace("after font block");
}

    if( !preparedIkkuna ) {
        debugTrace("before KitupiikkiIkkuna construct");
        preparedIkkuna = std::make_unique<KitupiikkiIkkuna>();
        debugTrace("before ikkuna.show()");
        preparedIkkuna->show();
        debugTrace("after ikkuna.show()");
    }
    KitupiikkiIkkuna& ikkuna = *preparedIkkuna;
    IntegrationTestController integrationTestController(&kirjanpito, &ikkuna);
    integrationTestController.attach();

    // Avaa argumenttina olevan tiedostonnimen
    if( !parser.positionalArguments().isEmpty() && QFile(parser.positionalArguments().value(0)).exists())
        kirjanpito.sqlite()->avaaTiedosto( parser.positionalArguments().value(0) );

    new LaskunUusinta(&kirjanpito);

    // Splash must be gone before opening the deferred cloud book below:
    // PilviModel::avaaPilvesta() parents its QProgressDialog to
    // qApp->activeWindow(), which can still resolve to the splash screen at
    // this point. Deleting splash afterwards would then delete that dialog
    // too (Qt parents delete their children), leaving PilviModel holding a
    // dangling progressDialog_ pointer that a later async reply handler
    // (alustaPilvi/alusta/lataaInit) would dereference -- a real crash we
    // hit here.
    if( splash ) {
        splash->finish( &ikkuna );
        delete splash;
    }

    // Now that the main window exists and splash is gone, open the cloud
    // book login resolved to (if any) -- see the pendingCloudId comment above.
    if( pendingCloudId > 0 ) {
        debugTrace(QString("before deferred avaaPilvesta id=%1").arg(pendingCloudId));
        kp()->pilvi()->avaaPilvesta(pendingCloudId);
        a.setProperty("deferredCloudOpenPending", false);
        debugTrace("after deferred avaaPilvesta call");
    }

    const int paluuarvo = a.exec();
    AutoUpdater::lopeta();
    return paluuarvo;
}
