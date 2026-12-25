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

#include <QAction>
#include <QActionGroup>

#include <QStackedWidget>
#include <QToolBar>
#include <QSettings>
#include <QStatusBar>
#include <QFileDialog>
#include <QDateEdit>
#include <QMouseEvent>
#include <QShortcut>

#include <QMenuBar>

#include <QDebug>
#include <QDockWidget>

#include <QDesktopServices>
#include <QUrl>
#include <QUrlQuery>
#include <QFile>
#include <QTextStream>
#include <QSaveFile>

#include <QScreen>
#include <QGuiApplication>
#include <QTimer>
#include <QApplication>
#include <QDateTime>
#include <QFont>
#include <QFontMetrics>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QProcess>
#include <QDir>
#include <QFileInfo>
#include <functional>
#include <memory>

#include "kitupiikkiikkuna.h"
#include "varit.h"

#include "aloitussivu/aloitussivu.h"
#include "kirjaus/kirjauswg.h"
#include "kirjaus/kirjaussivu.h"
#include "maaritys/maarityssivu.h"
#include "selaus/selauswg.h"
#include "raportti/raporttisivu.h"
#include "arkisto/arkistosivu.h"
#include "laskutus/laskusivu.h"
#include "kierto/kiertosivu.h"
#include "alv/alvsivu.h"
#include "alv/alvilmoitustenmodel.h"
#include "alv/verovarmennetila.h"
#include "kirjaus/tallennettuwidget.h"
#include "toimisto/hubtoimistosivu.h"

#include "db/kirjanpito.h"
#include "testing/integrationtestlog.h"
#include "db/tositetyyppimodel.h"

#include "onniwidget.h"

#include "lisaikkuna.h"
#include "laskutus/laskudlg/laskudialogitehdas.h"
#include "kirjaus/siirrydlg.h"

#include "tools/inboxlista.h"
#include "tools/devtool.h"
#include "tools/verkkolaskuvirheet.h"
#include "tools/assistantcontrolclient.h"
#include "tools/assistantinfopipeserver.h"
#include "tools/aiavustaja.h"
#include "testing/integrationtestuiautomation.h"
#include "testing/integrationtestlog.h"

#include "sqlite/sqlitemodel.h"
#include "pilvi/pilvimodel.h"
#include "pilvi/pilvikysely.h"
#include "kieli/kielet.h"

#include "saldodock/saldodock.h"
#include "laskutus/toimittaja/laskuntoimittaja.h"

#include <QtWebEngineWidgets/QWebEngineView>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QToolButton>
#include <QPointer>
#include <QMessageBox>

#include "versio.h"
#include "debugtrace.h"
#include <QWebEngineView>
#include <QQuickWidget>

#ifdef Q_OS_WIN
#include <dwmapi.h>
#ifndef DWMWA_CAPTION_COLOR
#define DWMWA_CAPTION_COLOR 35
#endif
#ifndef DWMWA_TEXT_COLOR
#define DWMWA_TEXT_COLOR 36
#endif
#endif

namespace {

int scaledToolbarIconSize(int baseSize)
{
    return qMax(16, qRound(static_cast<double>(baseSize) * 0.9));
}

QString wrappedSidebarText(const QString& text)
{
    const QString plainText = QString(text).replace(QLatin1Char('\n'), QLatin1Char(' ')).simplified();
    const QFontMetrics metrics(qApp->font());
    constexpr int maximumWidth = 124;
    if( metrics.horizontalAdvance(plainText) <= maximumWidth )
        return plainText;

    int lastSpace = -1;
    for( int index = 0; index < plainText.size(); ++index ) {
        if( plainText.at(index).isSpace() )
            lastSpace = index;
        if( metrics.horizontalAdvance(plainText.left(index + 1)) > maximumWidth ) {
            const int splitAt = lastSpace > 0 ? lastSpace : qMax(1, index);
            return plainText.left(splitAt).trimmed() + QLatin1Char('\n')
                    + plainText.mid(splitAt).trimmed();
        }
    }
    return plainText;
}

#ifdef Q_OS_WIN
// Windows 11's native title bar can be recolored via DWM to match the app's
// dark sidebar instead of staying the default white -- no frameless/
// custom-drawn window needed. COLORREF is 0x00BBGGRR (reversed from QColor's
// RGB order). Silently does nothing on Windows 10 builds too old to support
// these attributes (DwmSetWindowAttribute just returns an error, ignored).
void varitTitlepalkki(QWidget* ikkuna, const QColor& vari = Kitsas::kBrandPrimary)
{
    const HWND hwnd = reinterpret_cast<HWND>(ikkuna->winId());
    const COLORREF tausta = RGB(vari.red(), vari.green(), vari.blue());
    const COLORREF teksti = RGB(255, 255, 255);
    DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &tausta, sizeof(tausta));
    DwmSetWindowAttribute(hwnd, DWMWA_TEXT_COLOR, &teksti, sizeof(teksti));
}
#endif

// The sidebar toolbar swaps to a light background (palette(window)) for the
// checked/selected button, but stays on the navy brand color otherwise -- a
// single icon color can't read well against both. Each sidebar icon has a
// navy-on-light variant (the path passed in) and a white-on-navy sibling,
// found either under a "white/" subfolder (":/pic/sidebar/x.svg" ->
// ":/pic/sidebar/white/x.svg") or with a "-white" suffix
// (":/pic/logo.png" -> ":/pic/logo-white.png"). If no sibling exists, the
// same icon is used for both states (unchanged behavior for icons not yet
// converted to this scheme).
QString unselectedIconPath(const QString& path)
{
    const int lastSlash = path.lastIndexOf(QLatin1Char('/'));
    if( lastSlash >= 0 ) {
        const QString candidate = path.left(lastSlash + 1) + QStringLiteral("white/") + path.mid(lastSlash + 1);
        if( QFile::exists(candidate) )
            return candidate;
    }
    const int lastDot = path.lastIndexOf(QLatin1Char('.'));
    if( lastDot > lastSlash ) {
        const QString candidate = path.left(lastDot) + QStringLiteral("-white") + path.mid(lastDot);
        if( QFile::exists(candidate) )
            return candidate;
    }
    return QString();
}

QIcon toolbarActionIcon(const QString& path)
{
    QPixmap source(path);
    if( source.isNull() ) {
        return QIcon(path);
    }

    const QString whitePath = unselectedIconPath(path);
    if( !whitePath.isEmpty() ) {
        QPixmap whiteSource(whitePath);
        QIcon icon;
        icon.addPixmap(whiteSource, QIcon::Normal, QIcon::Off);
        icon.addPixmap(source, QIcon::Normal, QIcon::On);
        return icon;
    }

    if( path.endsWith(QStringLiteral("/palka.png")) ) {
        const QImage image = source.toImage().convertToFormat(QImage::Format_ARGB32);
        int left = image.width();
        int top = image.height();
        int right = -1;
        int bottom = -1;

        for( int y = 0; y < image.height(); ++y ) {
            for( int x = 0; x < image.width(); ++x ) {
                if( qAlpha(image.pixel(x, y)) > 0 ) {
                    left = qMin(left, x);
                    top = qMin(top, y);
                    right = qMax(right, x);
                    bottom = qMax(bottom, y);
                }
            }
        }

        if( right >= left && bottom >= top ) {
            const QRect bounds(left, top, right - left + 1, bottom - top + 1);
            source = QPixmap::fromImage(image.copy(bounds));
        }

        const int canvasSize = qMax(source.width(), source.height());
        QPixmap canvas(canvasSize, canvasSize);
        canvas.fill(Qt::transparent);
        QPainter painter(&canvas);
        const int x = (canvasSize - source.width()) / 2;
        const int y = (canvasSize - source.height()) / 2;
        painter.drawPixmap(x, y, source);
        painter.end();
        return QIcon(canvas);
    }

    return QIcon(source);
}

QString assistantLanguageCode()
{
    const QString uiKieli = Kielet::instanssi() ? Kielet::instanssi()->uiKieli() : QStringLiteral("fi");
    return Kielet::normalizedUiLanguageCode(uiKieli);
}

QString assistantExecutablePath()
{
    const QString appDir = QDir::toNativeSeparators(QCoreApplication::applicationDirPath());
    QStringList candidates = {
        QDir(appDir).filePath(QStringLiteral("assistant/autobook-assistant.exe")),
        QDir(appDir).filePath(QStringLiteral("autobook-assistant/autobook-assistant.exe")),
        QDir(appDir).filePath(QStringLiteral("autobook-assistant.exe")),
    };
    // Kehitysympäristö: lähdepuun autobook-assistant haetaan exe-hakemistosta
    // ylöspäin (ei kiinteää levyasemaa, esim. E:\kitsas\build\debug\debug -> E:\kitsas)
    QDir ylempi(appDir);
    for( int taso = 0; taso < 5 && ylempi.cdUp(); taso++) {
        candidates << ylempi.filePath(QStringLiteral("autobook-assistant/dist/win-unpacked/autobook-assistant.exe"))
                   << ylempi.filePath(QStringLiteral("autobook-assistant/autobook-assistant.exe"));
    }

    for( const QString& candidate : candidates ) {
        if( QFileInfo::exists(candidate) ) {
            return QDir::toNativeSeparators(candidate);
        }
    }
    return QString();
}

QString salaryActionText()
{
    return QObject::tr("Palkat");
}

QString salaryActionTooltip()
{
    return QObject::tr("Palkkahallinta");
}

QString salaryDisabledTooltip()
{
    return QObject::tr("Avaa pilvikirjanpito ensin, jotta palkat ovat käytettävissä.");
}

QString helpDisabledTooltip()
{
    return QObject::tr("Kirjaudu ensin sisään, jotta AI-avustaja on käytettävissä.");
}

}

KitupiikkiIkkuna* KitupiikkiIkkuna::instanssi__ = nullptr;

KitupiikkiIkkuna::KitupiikkiIkkuna(QWidget *parent) : QMainWindow(parent),
    tallennettuWidget_( new TallennettuWidget(this)),
    aloitussivu( new AloitusSivu(this)),
    laskutussivu( new LaskuSivu(this)),
    selaussivu( new SelausWg(this)),
    kiertosivu( new KiertoSivu(this)),
    raporttisivu( new RaporttiSivu(this)),
    maarityssivu( new MaaritysSivu()),
    arkistosivu( new ArkistoSivu()),
    alvsivu( new AlvSivu()),
    hubToimistoSivu(new HubToimistoSivu(this)),
    majavaSivu(new HubToimistoSivu(this, HubToimistoSivu::MAJAVA)),
    salarySivu(new HubToimistoSivu(this, HubToimistoSivu::SALARY)),
    systemSivu(new HubToimistoSivu(this, HubToimistoSivu::SYSTEM)),
    nykysivu(nullptr),
    onni_(new OnniWidget(this))

{
    debugTrace("constructor entered");

    instanssi__ = this;

    connect( kp(), &Kirjanpito::tietokantaVaihtui, this, &KitupiikkiIkkuna::suljeIkkunat);
    connect( kp(), &Kirjanpito::tietokantaVaihtui, this, [this]() {
        // Konsolista ladattu kirjanpito (kitsas:load:) ei saa viedä aloitussivulle
        paivitaAktiivisuudet(!qApp->property("pysyKonsolissa").toBool());
    });
    // Kun kirjanpito vaihdetaan toimiston näkymästä (tuplaklikkaus listassa),
    // siirrytään valitun kirjanpidon aloitussivulle eikä jäädä toimistoon
    connect( kp(), &Kirjanpito::tietokantaVaihtui, this, [this]() {
        // kitsas:load: -- konsolin listasta ladattu kirjanpito, konsoli jää näkyviin
        if( qApp->property("pysyKonsolissa").toBool() ) {
            QTimer::singleShot(5000, this, [] { qApp->setProperty("pysyKonsolissa", false); });
            return;
        }
        if( siirryKohdeSivulle() )
            return;
        if( nykysivu && ( nykysivu == sivut[HUBTOIMISTOSIVU] || nykysivu == sivut[MAJAVASIVU] ) )
            QMetaObject::invokeMethod(this, [this] { valitseSivu(ALOITUSSIVU); }, Qt::QueuedConnection);
    });
    connect(kp(), &Kirjanpito::perusAsetusMuuttui, this, [this]() { paivitaAktiivisuudet(); });
    connect(kp()->pilvi(), &PilviModel::kirjauduttu, this, [this]() { paivitaAktiivisuudet(); });

    setWindowIcon(QIcon(":/pic/autobook-desktop-window-icon-white.png"));
    setWindowTitle( QString("%1 %2").arg(qApp->applicationName(), qApp->applicationVersion()));
#ifdef Q_OS_WIN
    varitTitlepalkki(this);
#endif

    kirjaussivu =  new KirjausSivu(this);

    pino = new QStackedWidget;
    pino->setMinimumSize(0, 0);
    pino->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    setCentralWidget(pino);

    // Ensimmäinen QWebEngineView pääikkunassa vaihtaa ikkunan RHI-piirtoon,
    // jolloin Windows luo ikkunan uudelleen (ikkuna katoaa ja palaa näkyviin).
    // Pieni RHI-näkymä heti alussa: ikkuna on RHI-tilassa jo ennen ensimmäistä
    // näyttöä, eikä palkka-/toimistosivulle siirtyminen enää välähdä.
    // Tyhjä QWebEngineView ei kelpaa: sen sisäinen QQuickWidget luodaan vasta
    // sivun renderöinnin alkaessa. QQuickWidget vaatii RHI:n heti luotaessa
    // ja käyttää samaa oletustaustaa (Windowsissa D3D11) kuin WebEngine.
    if( !qApp->property("noweb").toBool() ) {
        QQuickWidget* lammitys = new QQuickWidget(this);
        lammitys->setAttribute(Qt::WA_TransparentForMouseEvents);
        lammitys->setFocusPolicy(Qt::NoFocus);
        lammitys->setGeometry(0, 0, 1, 1);
        lammitys->lower();
        lammitys->show();
    }

    debugTrace("before lisaaSivut");
    lisaaSivut();
    debugTrace("after lisaaSivut");
    luoHarjoitusDock();
    luoTestiDock();
    luoInboxDock();
    addDockWidget(Qt::BottomDockWidgetArea, SaldoDock::dock());

    // Himmennetään ne valinnat, jotka mahdollisia vain kirjanpidon ollessa auki
    debugTrace("before paivitaAktiivisuudet #1");
    paivitaAktiivisuudet();
    debugTrace("after paivitaAktiivisuudet #1");

    // A previously saved geometry can end up covering the taskbar/titlebar
    // area (e.g. saved while the window was in a transient bad state) --
    // restoreGeometry() itself does not validate against the current screen,
    // so fall back to a normal maximized window whenever the restored frame
    // does not fit within the available (taskbar-excluded) work area.
    const QByteArray savedGeometry = kp()->settings()->value("geometry").toByteArray();
    bool geometryOk = !savedGeometry.isEmpty() && restoreGeometry(savedGeometry);
    if( geometryOk ) {
        const QScreen *onScreen = screen() ? screen() : QGuiApplication::primaryScreen();
        if( !onScreen || !onScreen->availableGeometry().intersects(frameGeometry()) ) {
            geometryOk = false;
        }
    }
    if( !geometryOk ) {
        showMaximized();
    }

    // Ladataan viimeksi avoinna ollut kirjanpito
    // Vain sqlite
    if( kp()->settings()->contains("Viimeisin") && kp()->settings()->value("Viimeisin").toInt() == 0 )
    {
        QString viimeisin = kp()->settings()->value("Viimeisin").toString();

        // Portable-käsittely
        if( !kp()->portableDir().isEmpty() )
        {
            QDir portableDir( kp()->portableDir());
            viimeisin = QDir::cleanPath( portableDir.absoluteFilePath(viimeisin) );
        }
        // #78 Varmistetaan, että kirjanpito edelleen olemassa (0.7 8.3.2018)
        if( QFile::exists( viimeisin ) )
            kp()->sqlite()->avaaTiedosto(viimeisin, false);
        else
            aloitussivu->kirjanpitoVaihtui();

        paivitaAktiivisuudet();
    }
    else
        aloitussivu->kirjanpitoVaihtui();



    connect( selaussivu, &SelausWg::tositeValittu, this, &KitupiikkiIkkuna::naytaTosite );
    connect( kiertosivu, &KiertoSivu::tositeValittu, this, &KitupiikkiIkkuna::naytaTosite);
    connect( aloitussivu, &AloitusSivu::selaus, this, &KitupiikkiIkkuna::selaaTilia);
    connect( kirjaussivu, &KirjausSivu::palaaEdelliselleSivulle, this, &KitupiikkiIkkuna::palaaSivulta);

    connect( kp(), &Kirjanpito::onni, this, &KitupiikkiIkkuna::naytaOnni);
    connect( aloitussivu, SIGNAL(ktpkasky(QString)), this, SLOT(ktpKasky(QString)));

    connect( Kielet::instanssi(), &Kielet::uiKieliVaihtui, this, [this]() {
        paivitaValikkoTekstit();
        paivitaAktiivisuudet(false);
    });

    // Aktiot kirjaamisella ja selaamisella uudessa ikkunassa

    uusiKirjausAktio = new QAction(QIcon(":/pic/line/file-plus.svg"), tr("Kirjaa uudessa ikkunassa\tCtrl + W"), this);
    connect( uusiKirjausAktio, SIGNAL(triggered(bool)), this, SLOT(uusiKirjausIkkuna()));

    uusiSelausAktio = new QAction(QIcon(":/pic/line/book.svg"), tr("Selaa uudessa ikkunassa\tShift+F3"), this );
    connect( uusiSelausAktio, SIGNAL(triggered(bool)), this, SLOT(uusiSelausIkkuna()));
    // Ctrl+W / Shift+F3 (uusi kirjaus-/selausikkuna) poistettu: vain yksi pääikkuna

    uusiLaskuAktio = new QAction(QIcon(":/pic/line/file-text.svg"), tr("Uusi lasku\tShift+F4"), this);
    connect( uusiLaskuAktio, SIGNAL(triggered(bool)), this, SLOT(uusiLasku()));
    new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F4), this, SLOT(uusiLasku()), nullptr, Qt::ApplicationShortcut);

    new QShortcut(QKeySequence("Ctrl+G"), this, SLOT(siirryTositteeseen()), nullptr, Qt::ApplicationShortcut);
    new QShortcut(QKeySequence(Qt::Key_F8), this, SLOT(kirjaaKirjattavienKansiosta()), nullptr, Qt::ApplicationShortcut  );

    connect( new QShortcut(QKeySequence("Ctrl+D"), this), &QShortcut::activated, this, [] () { DevTool *dev = new DevTool(); dev->show(); } );

    connect( salarySivu, &HubToimistoSivu::toimistoLinkki, this, &KitupiikkiIkkuna::naytaToimisto);
    connect( salarySivu, &HubToimistoSivu::jarjestelmaTuontiPyynto, this, &KitupiikkiIkkuna::tuoJarjestelmaan);
    // Palkkakonsolin kitsas:tosite:<id> -linkki avaa tositteen
    connect( salarySivu, &HubToimistoSivu::tositeLinkki, this, [this](int tositeId) { naytaTosite(tositeId); });
    connect( hubToimistoSivu, &HubToimistoSivu::suljePyynto, this, &KitupiikkiIkkuna::palaaSivulta);
    connect( majavaSivu, &HubToimistoSivu::toimistoLinkki, this, &KitupiikkiIkkuna::naytaToimisto);
    connect( majavaSivu, &HubToimistoSivu::suljePyynto, this, &KitupiikkiIkkuna::palaaSivulta);
    connect( salarySivu, &HubToimistoSivu::suljePyynto, this, &KitupiikkiIkkuna::palaaSivulta);
    connect( systemSivu, &HubToimistoSivu::suljePyynto, this, &KitupiikkiIkkuna::palaaSivulta);
    connect( systemSivu, &HubToimistoSivu::aloitusPyynto, this, [this] {
        if( siirryKohdeSivulle() )
            return;
        if( pino->currentWidget() == systemSivu )
            valitseSivu(ALOITUSSIVU);
    });

    toolbar->installEventFilter(this);
    toolbar->setContextMenuPolicy(Qt::PreventContextMenu);
    assistantClient_ = new AssistantControlClient(this);
    aiAvustaja_ = new AiAvustaja(this);
    aiAvustaja_->asetaSivunNimi([this] {
        QString sivu = nykysivu ? nykysivu->ohjeSivunNimi() : QString();
        while( sivu.endsWith('/') ) sivu.chop(1);
        // Palkkasivu on verkkosovellus ilman omaa ohjesivua; Automatic-putken
        // asetukset (kuittireititys yms.) ovat sen yrityksen asetuksissa
        if( sivu.isEmpty() && nykysivu && nykysivu == salarySivu )
            sivu = QStringLiteral("automaatti");
        return sivu;
    });
    assistantInfoPipeServer_ = new AssistantInfoPipeServer(this);

    integrationUiAutomation_ = new IntegrationTestUiAutomation(this);
    integrationUiAutomation_->attach();

    LaskunToimittaja::luoInstanssi(this);   // Alustetaan laskujen toimittaja

    connect( kp()->pilvi(), &PilviModel::kirjauduttu, this, [this]() { paivitaAktiivisuudet(); });
    debugTrace("constructor finished");
}

KitupiikkiIkkuna::~KitupiikkiIkkuna()
{
    if( instanssi__ == this ) {
        instanssi__ = nullptr;
    }
    suljeAssistant();
    kp()->settings()->setValue("geometry",saveGeometry());


    QString viimepolku = kp()->kirjanpitoPolku();
    if( viimepolku.isEmpty())
        kp()->settings()->remove("Viimeisin");
    else if( viimepolku.toInt() )
        kp()->settings()->setValue("Viimeisin",viimepolku);
    else if( !kp()->portableDir().isEmpty())
    {
        QDir portableDir( kp()->portableDir());
        kp()->settings()->setValue("Viimeisin", QDir::cleanPath( portableDir.relativeFilePath( kp()->kirjanpitoPolku() ) ));
    }
    else
        kp()->settings()->setValue("Viimeisin", kp()->kirjanpitoPolku() );
}

void KitupiikkiIkkuna::valitseSivu(int mikasivu, bool paluu, bool siirry)
{

    if( nykysivu && !nykysivu->poistuSivulta(mikasivu))
    {
        // Sivulta ei saa poistua!
        // Palautetaan valinta nykyiselle sivulle
        sivuaktiot[ edellisetIndeksit.isEmpty() ? pino->currentIndex() : edellisetIndeksit.top()  ]->setChecked(true);
        return;
    }

    if( !paluu )
        edellisetIndeksit.push( pino->currentIndex() );
    else if( !edellisetIndeksit.isEmpty())
        edellisetIndeksit.pop();

    nykysivu = sivut[mikasivu]; // TODO! TILAPÄINEN TESTI
    sivuaktiot[mikasivu]->setChecked(true);

    // Sivu esille
    pino->setCurrentWidget( nykysivu);

    // Laittaa sivun valmiiksi
    if(siirry) {
        debugTrace(QString("before siirrySivulle mikasivu=%1").arg(mikasivu));
        nykysivu->siirrySivulle();
        debugTrace(QString("after siirrySivulle mikasivu=%1").arg(mikasivu));
    }

    // Palkit piiloon hallintasivuilla, takaisin kirjanpitosivuilla
    paivitaHarjoitusDock();
    paivitaTestiDock();

    if( integrationUiAutomation_ ) {
        integrationUiAutomation_->exportUiMap();
    }

}

void KitupiikkiIkkuna::paivitaAktiivisuudet(bool resetToHome)
{
    debugTrace("paivitaAktiivisuudet entered");
    paivitaTestiDock();
    const bool hasScopedCloudBook =
            qobject_cast<PilviModel*>(kp()->yhteysModel()) &&
            kp()->pilvi()->pilviId() > 0;
    const bool hasOpenBook = kp()->yhteysModel();
    const bool loggedIn = kp()->pilvi()->kayttajaPilvessa();

    if( kp()->yhteysModel() )
    {
        const QString& nimi = kp()->asetukset()->nimi();

        if( Kirjanpito::db()->onkoHarjoitus())
            setWindowTitle( QString("%1 - %2 %3 [%4]").arg(nimi, qApp->applicationName(),  qApp->applicationVersion(), tr("Harjoittelu") ));
        else
            setWindowTitle( tr("%1 - %2 %3").arg(nimi, qApp->applicationName(), qApp->applicationVersion()));

        paivitaHarjoitusDock();
        // Ympäristö (testi/tuotanto) tulee palvelimelta varmenteen tilan
        // mukana; dock päivittyy, kun tila saapuu
        if( hasScopedCloudBook )
            kp()->alvIlmoitukset()->varmenneTila()->paivita();
        paivitaTestiDock();

        for(int i=KIRJAUSSIVU; i<SIVUT_LOPPU;i++)
            sivuaktiot[i]->setEnabled(true);

        sivuaktiot[KIRJAUSSIVU]->setEnabled( kp()->yhteysModel()->onkoOikeutta( YhteysModel::TOSITE_LUONNOS | YhteysModel::TOSITE_MUOKKAUS | YhteysModel::KIERTO_LISAAMINEN ));
        sivuaktiot[SELAUSSIVU]->setEnabled( kp()->yhteysModel()->onkoOikeutta( YhteysModel::TOSITE_SELAUS) );
        sivuaktiot[LASKUTUSSIVU]->setEnabled( kp()->yhteysModel()->onkoOikeutta( YhteysModel::LASKU_SELAUS ));
        sivuaktiot[TULOSTESIVU]->setEnabled( kp()->yhteysModel()->onkoOikeutta( YhteysModel::RAPORTIT ));
        sivuaktiot[ARKISTOSIVU]->setEnabled( kp()->yhteysModel()->onkoOikeutta( YhteysModel::TILINPAATOS | YhteysModel::BUDJETTI ));
        sivuaktiot[ALVSIVU]->setEnabled( kp()->yhteysModel()->onkoOikeutta( YhteysModel::ALV_ILMOITUS ));
        sivuaktiot[KIERTOSIVU]->setVisible(false);
        // ALV pysyy aina näkyvissä (kuten Palkat) -- piilottaminen
        // AlvVelvollinen-asetuksen perusteella sai toiminnon näyttämään
        // kadonneelta. Ei-ALV-velvolliselle se näkyy harmaana.
        sivuaktiot[ALVSIVU]->setVisible(true);
        sivuaktiot[ALVSIVU]->setEnabled( kp()->yhteysModel()->onkoOikeutta( YhteysModel::ALV_ILMOITUS )
                                         && kp()->asetukset()->onko("AlvVelvollinen") );

    } else {
        for(int i=KIRJAUSSIVU; i < MAARITYSSIVU; i++ )
            sivuaktiot[i]->setEnabled(false);
        setWindowTitle(tr("AutoBook %1").arg(qApp->applicationVersion()));
    }

    debugTrace("before SALARYSIVU block");
    const bool salaryAvailable = hasOpenBook && kp()->yhteysModel()
            && kp()->yhteysModel()->onkoOikeutta(YhteysModel::PALKKA);
    // Always visible like the other book-scoped sidebar items (Laskut,
    // Raportit, ALV, ...) -- only enabled/disabled by book/rights state, not
    // hidden outright, so the sidebar doesn't look like the feature is gone.
    sivuaktiot[SALARYSIVU]->setEnabled(salaryAvailable);
    sivuaktiot[SALARYSIVU]->setToolTip(
                salaryAvailable
                ? salaryActionTooltip()
                : salaryDisabledTooltip());
    debugTrace("after SALARYSIVU block");

    if( kp()->pilvi()->kayttajaPilvessa()) {
        // Supervalvojalla (services.system) toimisto- ja valtuutusmerkinnät näkyvät
        // aina; käytettävissä vain, kun ladattu kirjanpito on tilitoimiston
        const bool superKayttaja = !kp()->pilvi()->service("system").isEmpty();
        const bool adminAvailable = superKayttaja || !kp()->pilvi()->service("admin").isEmpty();
        // Näkyy, jos käyttäjällä on konsolioikeus jossain; käytössä vain,
        // kun ladattu kirjanpito on tilitoimiston oma (kirjanpitokohtainen
        // services.admin, palvelin rev fba50091)
        // Supervalvoja pääsee toimisto- ja valtuutussivuille aina, kuten
        // järjestelmäsivulle, vaikka ladattu kirjanpito ei olisi tilitoimiston
        const bool toimistoKirjanpito = superKayttaja || ( hasScopedCloudBook &&
                !kp()->pilvi()->pilvi().service("admin").isEmpty() );
        sivuaktiot[HUBTOIMISTOSIVU]->setVisible(adminAvailable);
        sivuaktiot[HUBTOIMISTOSIVU]->setEnabled(adminAvailable && toimistoKirjanpito);
        sivuaktiot[HUBTOIMISTOSIVU]->setToolTip(
                    adminAvailable && toimistoKirjanpito
                    ? tr("Open office")
                    : tr("Lataa ensin tilitoimiston kirjanpito"));

        const bool majavaAvailable = superKayttaja || !kp()->pilvi()->service("majava").isEmpty();
        sivuaktiot[MAJAVASIVU]->setVisible(majavaAvailable);
        sivuaktiot[MAJAVASIVU]->setEnabled(majavaAvailable && toimistoKirjanpito);
        if( !toimistoKirjanpito )
            sivuaktiot[MAJAVASIVU]->setToolTip(tr("Lataa ensin tilitoimiston kirjanpito"));

        // Server returns services.system only for super-admin e-mails
        // (Firestore system_admins/config).
        const bool systemAvailable = !kp()->pilvi()->service("system").isEmpty();
        sivuaktiot[SYSTEMSIVU]->setVisible(systemAvailable);
        sivuaktiot[SYSTEMSIVU]->setEnabled(systemAvailable);
    } else {
        sivuaktiot[HUBTOIMISTOSIVU]->setVisible(false);
        sivuaktiot[HUBTOIMISTOSIVU]->setEnabled(false);
        sivuaktiot[HUBTOIMISTOSIVU]->setToolTip(tr("Select and open a cloud book first to enable office."));

        sivuaktiot[MAJAVASIVU]->setVisible(false);
        sivuaktiot[MAJAVASIVU]->setEnabled(false);

        sivuaktiot[SYSTEMSIVU]->setVisible(false);
        sivuaktiot[SYSTEMSIVU]->setEnabled(false);
    }

    edellisetIndeksit.clear();  // Tyhjennetään "selaushistoria"
    if( ohjeAktio_ ) {
        ohjeAktio_->setEnabled(loggedIn);
        ohjeAktio_->setToolTip(loggedIn ? tr("AI-avustaja (F1)") : helpDisabledTooltip());
    }

    if( resetToHome ) {
        debugTrace("before valitseSivu(ALOITUSSIVU)");
        valitseSivu(ALOITUSSIVU);
        debugTrace("after valitseSivu(ALOITUSSIVU)");
    }
    if( integrationUiAutomation_ ) {
        integrationUiAutomation_->exportUiMap();
    }
    sovitaSivupalkki();
    debugTrace("paivitaAktiivisuudet finished");
}

void KitupiikkiIkkuna::paivitaValikkoTekstit()
{
    // Same double-set-then-rewrap pattern as MaaritysSivu::paivitaTekstit()
    // (see that function's comment): every toolbar action's text gets set
    // once below with the raw translated label, then again at the end of
    // this function via wrappedSidebarText() in the loop over
    // toolbar->actions(). Freeze repaints for the whole sequence so only the
    // final, already-wrapped labels are ever painted -- otherwise language
    // switches flash the unwrapped (wider) labels for one frame first.
    QWidget* updatesTarget = toolbar ? static_cast<QWidget*>(toolbar) : static_cast<QWidget*>(this);
    updatesTarget->setUpdatesEnabled(false);
    struct ReenableUpdates {
        QWidget* widget;
        ~ReenableUpdates() { widget->setUpdatesEnabled(true); }
    } reenableUpdates{updatesTarget};

    // luoHarjoitusDock() builds this label's text once from tr() and never
    // touches it again -- unlike every widget below, it isn't wired to any
    // language-change handler at all, so it was stuck showing whatever
    // language was active when the practice-mode banner was first built.
    if( harjoitusTeksti_ ) {
        harjoitusTeksti_->setText("<b>" + tr("Harjoittelutila käytössä") + "</b> " + tr("Voit nopeuttaa ajan kulumista"));
    }
    if( harjoitusDock ) {
        harjoitusDock->setWindowTitle(tr("Harjoittelu"));
    }
    if( testiTeksti_ ) {
        testiTeksti_->setText("<b>" + tr("Testiympäristö") + "</b> " +
                              tr("Kirjanpito on vain luku -tilassa, koska käytössä on testivarmenne. Vaihda tuotantovarmenne muokataksesi kirjanpitoa."));
    }

    if( sivuaktiot[ALOITUSSIVU] ) {
        sivuaktiot[ALOITUSSIVU]->setText(tr("Aloita"));
        sivuaktiot[ALOITUSSIVU]->setToolTip(tr("Erilaisia ohjattuja toimia") + "\t Home");
    }
    if( sivuaktiot[KIRJAUSSIVU] ) {
        sivuaktiot[KIRJAUSSIVU]->setText(tr("Uusi \ntosite"));
        sivuaktiot[KIRJAUSSIVU]->setToolTip(tr("Kirjaa uusi tosite") + "\t Ctrl+N");
    }
    if( sivuaktiot[SELAUSSIVU] ) {
        sivuaktiot[SELAUSSIVU]->setText(tr("Selaa"));
        sivuaktiot[SELAUSSIVU]->setToolTip(tr("Selaa kirjauksia aikajärjestyksessä") + "\t F3");
    }
    if( sivuaktiot[KIERTOSIVU] ) {
        sivuaktiot[KIERTOSIVU]->setText(tr("Kierto"));
        sivuaktiot[KIERTOSIVU]->setToolTip(tr("Käsittele kierrossa olevia laskuja") + "\t Ctrl+3");
    }
    if( sivuaktiot[LASKUTUSSIVU] ) {
        sivuaktiot[LASKUTUSSIVU]->setText(tr("Laskut"));
        sivuaktiot[LASKUTUSSIVU]->setToolTip(tr("Laskuta ja selaa laskuja") + "\t F4");
    }
    if( sivuaktiot[TULOSTESIVU] ) {
        sivuaktiot[TULOSTESIVU]->setText(tr("Raportit"));
        sivuaktiot[TULOSTESIVU]->setToolTip(tr("Tulosta erilaisia raportteja") + "\t Ctrl+5");
    }
    if( sivuaktiot[ARKISTOSIVU] ) {
        sivuaktiot[ARKISTOSIVU]->setText(tr("Tilikaudet"));
        sivuaktiot[ARKISTOSIVU]->setToolTip(tr("Tilinpäätös ja arkistot") + "\t Ctrl+6");
    }
    if( sivuaktiot[ALVSIVU] ) {
        sivuaktiot[ALVSIVU]->setText(tr("ALV"));
        sivuaktiot[ALVSIVU]->setToolTip(tr("Arvonlisäveron ilmoittaminen") + "\t Ctrl+7");
    }
    if( sivuaktiot[MAARITYSSIVU] ) {
        sivuaktiot[MAARITYSSIVU]->setText(tr("Asetukset"));
        sivuaktiot[MAARITYSSIVU]->setToolTip(tr("Kirjanpitoon liittyvät määritykset") + "\t Ctrl+8");
    }
    if( sivuaktiot[SALARYSIVU] ) {
        sivuaktiot[SALARYSIVU]->setText(salaryActionText());
        sivuaktiot[SALARYSIVU]->setToolTip(sivuaktiot[SALARYSIVU]->isEnabled()
                                           ? salaryActionTooltip()
                                           : salaryDisabledTooltip());
    }
    if( sivuaktiot[HUBTOIMISTOSIVU] ) {
        sivuaktiot[HUBTOIMISTOSIVU]->setText(tr("Toimisto"));
        sivuaktiot[HUBTOIMISTOSIVU]->setToolTip(sivuaktiot[HUBTOIMISTOSIVU]->isEnabled()
                                                ? tr("Tilitoimistojen käyttäjien ja kirjanpitojen hallinta") + "\t Ctrl+F9"
                                                : tr("Lataa ensin tilitoimiston kirjanpito"));
    }
    if( sivuaktiot[MAJAVASIVU] ) {
        sivuaktiot[MAJAVASIVU]->setText(tr("Valtuutus"));
        sivuaktiot[MAJAVASIVU]->setToolTip(tr("Myönnä sähköpostiosoitteille oikeuksia kirjanpitojen hallintaan"));
    }
    if( sivuaktiot[SYSTEMSIVU] ) {
        sivuaktiot[SYSTEMSIVU]->setText(tr("Järjestelmä"));
        sivuaktiot[SYSTEMSIVU]->setToolTip(tr("Tilitoimistojen ja oletusrekisteröinnin hallinta"));
    }
    if( ohjeAktio_ ) {
        ohjeAktio_->setText(tr("Avustaja"));
        ohjeAktio_->setToolTip(ohjeAktio_->isEnabled() ? tr("AI-avustaja (F1)") : helpDisabledTooltip());
    }
    if( toolbar ) {
        for( QAction *action : toolbar->actions() )
            action->setText(wrappedSidebarText(action->text()));
    }
}

void KitupiikkiIkkuna::palaaSivulta()
{
    if( !edellisetIndeksit.isEmpty())
        valitseSivu( edellisetIndeksit.pop(), true );
}

void KitupiikkiIkkuna::selaaTilia(int tilinumero, const Tilikausi& tilikausi)
{
    valitseSivu( SELAUSSIVU, false, false );
    selaussivu->selaa(tilinumero, tilikausi);
}

void KitupiikkiIkkuna::uusiKirjausIkkuna()
{
    LisaIkkuna *ikkuna = new LisaIkkuna;
    ikkuna->kirjaa();
}

void KitupiikkiIkkuna::uusiSelausIkkuna()
{
    LisaIkkuna *ikkuna = new LisaIkkuna;
    ikkuna->selaa();
}

void KitupiikkiIkkuna::uusiLasku()
{
    LaskuDialogiTehdas::myyntilasku();
}

void KitupiikkiIkkuna::naytaToimisto(const QString &id)
{
    hubToimistoSivu->naytaToimisto(id);
    valitseSivu(HUBTOIMISTOSIVU);
}

void KitupiikkiIkkuna::tuoJarjestelmaan(const QString &batchId)
{
    const QString trimmedBatchId = batchId.trimmed();
    if( trimmedBatchId.isEmpty() ) {
        emit kp()->onni(tr("<b>Jarjestelmatuonti epaonnistui</b><br>Puuttuva palkkaeran tunniste."), Kirjanpito::Stop);
        return;
    }

    QUrl url(kp()->pilvi()->service(QStringLiteral("payroll")));
    if( !url.isValid() || url.isEmpty() ) {
        emit kp()->onni(tr("<b>Jarjestelmatuonti epaonnistui</b><br>Palkkapalvelun osoitetta ei ole maaritetty."), Kirjanpito::Stop);
        return;
    }

    url.setPath(QStringLiteral("/api/palkat/batch/%1/system-import").arg(trimmedBatchId));
    QUrlQuery query(url);
    const int cloudId = kp()->pilvi()->pilvi().id();
    if( cloudId > 0 ) {
        query.removeAllQueryItems(QStringLiteral("cloud_id"));
        query.addQueryItem(QStringLiteral("cloud_id"), QString::number(cloudId));
    }
    url.setQuery(query);

    kp()->odotusKursori(true);
    auto* kysely = new PilviKysely(kp()->pilvi(), KpKysely::GET, url.toString());
    connect(
        kysely,
        &KpKysely::vastaus,
        this,
        [this, trimmedBatchId](QVariant* vastaus) {
            kp()->odotusKursori(false);
            const QVariantMap payload = vastaus ? vastaus->toMap() : QVariantMap();
            if( payload.isEmpty() || payload.value("viennit").toList().isEmpty() ) {
                emit kp()->onni(
                    tr("<b>Jarjestelmatuonti epaonnistui</b><br>Palkkaeran aineistoa ei saatu luettua."),
                    Kirjanpito::Stop
                );
                return;
            }

            valitseSivu(KIRJAUSSIVU, false, true);
            kirjaussivu->naytaTosite(-1, TositeTyyppi::PALKKA);
            QMetaObject::invokeMethod(
                kirjaussivu->kirjausWg(),
                "tuonti",
                Qt::DirectConnection,
                Q_ARG(QVariantMap, payload)
            );
            emit kp()->onni(
                tr("Palkkaeran %1 tiedot tuotiin jarjestelmaan.").arg(trimmedBatchId),
                Kirjanpito::Onnistui
            );
        }
    );
    connect(
        kysely,
        &KpKysely::virhe,
        this,
        [this](int, const QString& selitys, const QVariant&) {
            kp()->odotusKursori(false);
            emit kp()->onni(
                tr("<b>Jarjestelmatuonti epaonnistui</b><br>%1").arg(selitys.isEmpty() ? tr("Pyynto epaonnistui.") : selitys),
                Kirjanpito::Stop
            );
        }
    );
    kysely->kysy();
}

void KitupiikkiIkkuna::naytaTallennettu(int tunnus, const QDate &paiva, const QString &sarja, int tila)
{
    tallennettuWidget_->nayta(tunnus, paiva, sarja, tila, 5000);
}

void KitupiikkiIkkuna::aktivoiSivu(QAction *aktio)
{
    int sivu = aktio->data().toInt();
    valitseSivu(sivu);
}

void KitupiikkiIkkuna::naytaTosite(int tositeid, QList<int> lista, KirjausSivu::Takaisinpaluu paluu)
{
    // valitseSivu( KIRJAUSSIVU );        
    edellisetIndeksit.push( pino->currentIndex() == KIERTOSIVU ? KIERTOSIVU : SELAUSSIVU );
    pino->setCurrentWidget(kirjaussivu);
    nykysivu = kirjaussivu;
    kirjaussivu->naytaTosite(tositeid, -1, lista, paluu);
}

void KitupiikkiIkkuna::ktpKasky(const QString& kasky)
{
    if( kasky.startsWith("maaritys/"))
    {
        valitseSivu( MAARITYSSIVU, true );
        maarityssivu->valitseSivu(kasky.mid(9));
    }
    else if(kasky=="alvilmoitus")
    {
        valitseSivu(ALVSIVU, true);
        alvsivu->ilmoita();
    }
    else if( kasky == "raportit")
        valitseSivu( TULOSTESIVU, true);
    else if( kasky == "kirjaa")
        valitseSivu( KIRJAUSSIVU, true);
    else if( kasky == "uusitilikausi" || kasky=="arkisto" || kasky=="tilinpaatos")
    {
        valitseSivu( ARKISTOSIVU, true);
        if( kasky == "uusitilikausi")
            arkistosivu->uusiTilikausi();
        else if(kasky == "tilinpaatos")
            arkistosivu->tilinpaatosKasky();
            // Varmistaa, että tilinpäätös kohdistuu oikealle tilikaudelle
    } else if( kasky == "inbox") {
        if( qobject_cast<PilviModel*>( kp()->yhteysModel()  ) ) {
            valitseSivu(KIERTOSIVU, true, false);
            kiertosivu->siirrySivulle();
        } else {
            valitseSivu( SELAUSSIVU, true,false);
            selaussivu->naytaSaapuneet();
        }
    } else if( kasky == "outbox") {
        valitseSivu(LASKUTUSSIVU,false,false);
        laskutussivu->outbox();
    } else if( kasky == "huomio") {
        valitseSivu( SELAUSSIVU, false, false);
        selaussivu->naytaHuomioitavat();

    } else if( kasky == "verkkolaskuvirheet") {
        VerkkolaskuVirheet* dlg = new VerkkolaskuVirheet(this);
        dlg->show();
    }

}

void KitupiikkiIkkuna::naytaOnni(const QString &teksti,  Kirjanpito::Onni tyyppi)
{    
    onni_->nayta( teksti, tyyppi, (tyyppi == Kirjanpito::Onnistui) ? 5000 : 15000 );

    onni_->move( ( width() - onni_->width()) / 2 ,
                height() - onni_->height());
}

void KitupiikkiIkkuna::ohje()
{
    toggleAssistant();
}

void KitupiikkiIkkuna::toggleAssistant()
{
    const int pilvessa = kp()->pilvi()->kayttajaPilvessa();
    IntegrationTestLog::info("toggleAssistant pilvessa=", pilvessa);
    if( !pilvessa ) {
        return;
    }

    // Oletuksena avustaja AutoBookin sisällä; vanha Electron-ohjelma
    // vertailua varten ympäristömuuttujalla AUTOBOOK_ELECTRON_ASSISTANT
    if( aiAvustaja_ && !qEnvironmentVariableIsSet("AUTOBOOK_ELECTRON_ASSISTANT") ) {
        aiAvustaja_->asetaKieli(assistantLanguageCode());
        aiAvustaja_->vaihda();
        IntegrationTestLog::info("toggleAssistant native");
        return;
    }

    const QString executable = assistantExecutablePath();
    const QString languageCommand = QStringLiteral("language:%1").arg(assistantLanguageCode());
    IntegrationTestLog::info("toggleAssistant exe=", executable);
    if( executable.isEmpty() ) {
        IntegrationTestLog::warning("toggleAssistant no executable, opening web help");
        if( nykysivu )
            kp()->ohje( nykysivu->ohjeSivunNimi() );
        else
            kp()->ohje();
        return;
    }

    if( assistantClient_ ) {
        assistantClient_->sendCommand(languageCommand);
    }
    if( assistantClient_ && assistantClient_->sendCommand(QStringLiteral("toggle")) ) {
        IntegrationTestLog::info("toggleAssistant toggled already-running assistant");
        return;
    }

    const QFileInfo executableInfo(executable);
    qint64 processId = 0;
    // NOTE: do NOT pass "--lang=..." here. The assistant executable rejects that
    // option ("bad option: --lang=..") and exits immediately, so the assistant
    // would never start. The UI language is delivered right after launch via the
    // "language:<code>" IPC command below (lahetaAssistantKomento), so no
    // command-line language argument is needed.
    // ELECTRON_RUN_AS_NODE (perittynä esim. VS Coden ympäristöstä) saa
    // Electronin käynnistymään pelkkänä Nodena: avustaja kaatuu heti eikä
    // napsautus tee mitään. Poistetaan se avustajan ympäristöstä.
    QProcess avustaja;
    avustaja.setProgram(executable);
    avustaja.setWorkingDirectory(executableInfo.absolutePath());
    QProcessEnvironment ymparisto = QProcessEnvironment::systemEnvironment();
    ymparisto.remove(QStringLiteral("ELECTRON_RUN_AS_NODE"));
    avustaja.setProcessEnvironment(ymparisto);
    const bool started = avustaja.startDetached(&processId);
    IntegrationTestLog::info("toggleAssistant startDetached started=", started, "pid=", processId);
    if( !started ) {
        IntegrationTestLog::warning("toggleAssistant launch failed, opening web help");
        if( nykysivu )
            kp()->ohje( nykysivu->ohjeSivunNimi() );
        else
            kp()->ohje();
        return;
    }

    if( processId > 0 ) {
        assistantProcessId_ = processId;
    }

    // The freshly launched Electron process needs a moment before its control
    // pipe is listening; retry the "toggle"/language commands long enough to
    // cover a cold start (was too short before, so the panel never appeared).
    lahetaAssistantKomento(languageCommand, 40);
    lahetaAssistantKomento(QStringLiteral("toggle"), 40);
}

void KitupiikkiIkkuna::lahetaAssistantKomento(const QString& komento, int yrityksia)
{
    if( !assistantClient_ || komento.trimmed().isEmpty() || yrityksia <= 0 ) {
        return;
    }

    if( assistantClient_->sendCommand(komento) ) {
        return;
    }

    QTimer::singleShot(250, this, [this, komento, yrityksia]() {
        lahetaAssistantKomento(komento, yrityksia - 1);
    });
}

void KitupiikkiIkkuna::suljeAssistant()
{
    if( aiAvustaja_ )
        aiAvustaja_->lopeta();
    if( assistantClient_ ) {
        assistantClient_->sendCommand(QStringLiteral("quit"));
    }

    if( assistantProcessId_ > 0 ) {
        QProcess::execute(
                    QStringLiteral("taskkill"),
                    QStringList()
                    << QStringLiteral("/PID")
                    << QString::number(assistantProcessId_)
                    << QStringLiteral("/T")
                    << QStringLiteral("/F"));
        assistantProcessId_ = 0;
    }
}

void KitupiikkiIkkuna::siirryTositteeseen()
{
    int id = SiirryDlg::tositeId(kp()->paivamaara(), "" );
    if( !id || (nykysivu && !nykysivu->poistuSivulta(KIRJAUSSIVU) ))
    {
        return;
    }
    valitseSivu(KIRJAUSSIVU, false);
    kirjaussivu->naytaTosite( id );

}

void KitupiikkiIkkuna::kirjaaKirjattavienKansiosta()
{
    valitseSivu(KIRJAUSSIVU, false);
    kirjaussivu->lisaaKirjattavienKansiosta();
}

void KitupiikkiIkkuna::paivitaPossu()
{
    // Possulla on tonttulakki tuomaanpäivästä loppiaiseen ;)
    if( (QDate::currentDate().month() == 12 && QDate::currentDate().day() >= 21) ||
        (QDate::currentDate().month() == 1 && QDate::currentDate().day() <= 6) ) {
        sivuaktiot[ALOITUSSIVU]->setIcon(toolbarActionIcon(":/pic/autobook-desktop-window-icon.png"));
    } else {
        sivuaktiot[ALOITUSSIVU]->setIcon(toolbarActionIcon(":/pic/autobook-desktop-window-icon.png"));
    }

}



void KitupiikkiIkkuna::mousePressEvent(QMouseEvent *event)
{
    // Vähän kokeellista: palataan edelliselle sivulle, jos menty Käy-valinnalla ;)
    if( event->button() == Qt::BackButton )
        palaaSivulta();

    QMainWindow::mousePressEvent(event);
}

bool KitupiikkiIkkuna::eventFilter(QObject *watched, QEvent *event)
{
    // Sivupalkin oikean napin "avaa uudessa ikkunassa" -valikko poistettu
    // (käyttäjän päätös 20.11.2026): vain yksi pääikkuna
    return QMainWindow::eventFilter(watched, event);
}

void KitupiikkiIkkuna::tarkistaVerkkosivutJaSulje()
{
    struct Tila { int odottaa = 0; bool valmis = false; QStringList muokatut; QStringList vastaamatta; };
    auto tila = std::make_shared<Tila>();
    sulkuTarkistus_ = true;

    auto lopeta = [this, tila] {
        if( tila->valmis )
            return;
        tila->valmis = true;
        bool suljetaan = true;
        if( !tila->muokatut.isEmpty())
            suljetaan = QMessageBox::question(this, qApp->applicationName(),
                tr("Sivulla %1 on tallentamattomia tietoja. Suljetaanko ohjelma tallentamatta?")
                    .arg(tila->muokatut.join(QStringLiteral(", "))),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
        else if( !tila->vastaamatta.isEmpty())
            // Sivu ei vastannut ajoissa: tallentamattomia tietoja voi olla
            suljetaan = QMessageBox::question(this, qApp->applicationName(),
                tr("Sivu %1 ei vastannut. Siinä voi olla tallentamattomia tietoja. Suljetaanko ohjelma?")
                    .arg(tila->vastaamatta.join(QStringLiteral(", "))),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
        sulkuTarkistus_ = false;
        if( suljetaan ) {
            sulkuTarkistettu_ = true;
            if( !close() )
                sulkuTarkistettu_ = false;
        }
    };

    QList<int> tarkistettavat;
    for( int i = 0; i < SIVUT_LOPPU; i++ ) {
        auto hub = qobject_cast<HubToimistoSivu*>(sivut[i]);
        if( hub && hub->sivuLadattu() )
            tarkistettavat << i;
    }
    tila->odottaa = tarkistettavat.count();

    // Jumiutunut verkkosivu ei saa estää ohjelman sulkemista
    QTimer::singleShot(1500, this, lopeta);

    for( int i : tarkistettavat ) {
        const QString nimi = sivuaktiot[i] ? sivuaktiot[i]->text().remove('&').simplified() : QString();
        tila->vastaamatta << nimi;
        QPointer<KitupiikkiIkkuna> ikkuna(this);
        static_cast<HubToimistoSivu*>(sivut[i])->kysyTallentamatta([ikkuna, tila, nimi, lopeta](bool muokattu) {
            if( !ikkuna || tila->valmis )
                return;
            tila->vastaamatta.removeOne(nimi);
            if( muokattu )
                tila->muokatut << nimi;
            // Dialogia ei avata suoraan WebEnginen vastauskutsusta
            if( --tila->odottaa == 0 )
                QTimer::singleShot(0, ikkuna, lopeta);
        });
    }
}

void KitupiikkiIkkuna::closeEvent(QCloseEvent *event)
{
    if( sulkuTarkistus_ ) {
        event->ignore();
        return;
    }
    // Windowsin sammutusta ei viivytetä
    if( !sulkuTarkistettu_ && !qApp->isSavingSession() ) {
        for( KitupiikkiSivu* sivu : sivut ) {
            auto hub = qobject_cast<HubToimistoSivu*>(sivu);
            if( hub && hub->sivuLadattu() ) {
                event->ignore();
                tarkistaVerkkosivutJaSulje();
                return;
            }
        }
    }

    if( nykysivu && !nykysivu->poistuSivulta(-1) )
    {
        // Sivulla on tallentamattomia muutoksia, joten käyttäjä perui sulkemisen
        event->ignore();
        return;
    }

    // Pääikkunan sulkeutuessa sivuikkunatkin suljetaan
    suljeAssistant();
    qApp->quit();
    event->accept();
}

void KitupiikkiIkkuna::resizeEvent(QResizeEvent *event)
{
    qDebug() << "Resize " << event->size().height();
    const int sidebarWidth = qBound(124, event->size().width() / 8, 160);
    toolbar->setFixedWidth(sidebarWidth);
    for( QAction *action : toolbar->actions() ) {
        if( QWidget *button = toolbar->widgetForAction(action) )
            button->setFixedWidth(sidebarWidth - 6);
    }

    sovitaSivupalkki(event->size().height());
}

void KitupiikkiIkkuna::sovitaSivupalkki(int korkeus)
{
    // Kuvakkeen koko näkyvien merkintöjen määrän mukaan, jotta kaikki
    // mahtuvat (Toimisto/Valtuutus/Järjestelmä lisäävät merkintöjä)
    if( !toolbar ) return;
    if( korkeus <= 0 ) korkeus = height();
    int nakyvia = 0;
    for( QAction* a : toolbar->actions() )
        if( a->isVisible() && !a->isSeparator() ) ++nakyvia;
    if( nakyvia <= 0 ) return;
    const int teksti = toolbar->fontMetrics().height();
    // padding-top 10 + spacing 8/merkintö + napin pystytäyte ~8 + tekstirivi
    const int rivi = (korkeus - 60) / nakyvia - 8;
    const int kuvake = qBound(14, rivi - teksti - 10, scaledToolbarIconSize(48));
    toolbar->setIconSize(QSize(kuvake, kuvake));
}

QAction *KitupiikkiIkkuna::lisaaSivu(const QString &nimi, const QString &kuva, const QString &vihje, const QString &pikanappain, Sivu sivutunnus,
                                     KitupiikkiSivu *sivu)
{
    QAction *uusi = new QAction( nimi, aktioryhma);
    uusi->setIcon(toolbarActionIcon(kuva));
    uusi->setToolTip( vihje + "\t " + pikanappain );
    uusi->setShortcut(QKeySequence(pikanappain));
    uusi->setCheckable(true);
    uusi->setActionGroup(aktioryhma);
    uusi->setData(sivutunnus);
    toolbar->addAction(uusi);

    sivuaktiot[sivutunnus] = uusi;
    sivut[sivutunnus] = sivu;

    pino->addWidget(sivu);

    return uusi;
}




void KitupiikkiIkkuna::paivitaSivupalkinVari()
{
    // Multi-theme color selection was tried and shelved -- always the
    // AutoBook brand navy-green now, regardless of any "Teema" value left
    // over in settings from earlier testing.
    const QColor vari = Kitsas::kBrandPrimary;
    toolbar->setStyleSheet(QString("QToolBar {background-color: %1; spacing: 8px; padding-top: 10px; }  QToolBar::separator { border: none; margin-bottom: 16px; }  QToolButton { border: 0px solid lightgray; margin: 0px 0px 0px 3px; padding: 2px 0px; border-top-left-radius: 6px; border-bottom-left-radius: 6px; color: #ffffff; }  QToolButton:checked {background-color: palette(window); color: %1; } QToolButton:hover { font-weight: bold; } ").arg(vari.name()));

#ifdef Q_OS_WIN
    // Keep the native Windows title bar in sync with the sidebar -- they sit
    // flush against each other, so a mismatch reads as a jarring seam
    // whenever a non-default theme is active.
    varitTitlepalkki(this, vari);
#endif
}

void KitupiikkiIkkuna::lisaaSivut()
{
    // Luodaan vasemman reunan työkalupalkki
    toolbar = new QToolBar(tr("Valikko"), this);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    QFont toolbarFont = toolbar->font();
    const qreal currentSize = toolbarFont.pointSizeF() > 0.0 ? toolbarFont.pointSizeF() : static_cast<qreal>(toolbarFont.pointSize());
    if( currentSize > 0.0 ) {
        toolbarFont.setPointSizeF(currentSize * 0.8);
        toolbar->setFont(toolbarFont);
    }

    // Työkalupalkin namiskat sopeutuvat jonkin verran näytön kokoon, että mahtuvat läppärin näytöllekin
    /*
    QScreen *screen = QGuiApplication::primaryScreen();
    if( screen->availableGeometry().height() > 2048)
        toolbar->setIconSize(QSize(64,64));
    else if( screen->availableGeometry().height() > 1024)
        toolbar->setIconSize(QSize(48,48));
    else
        toolbar->setIconSize(QSize(32,32));
    */

    // AutoBook always uses the navy brand sidebar by default. (Upstream Kitsas
    // showed a neutral grey bar when connected to its "official" server; that
    // convention does not fit the AutoBook brand and made the sidebar look
    // grey on the default server but navy with an --api override.) The color
    // theme selector (Asetukset > Kayttoliittyma > Variteema) can override
    // this per-theme -- see paivitaSivupalkinVari().
    paivitaSivupalkinVari();

    toolbar->setMovable(false);

    // Gap between the title bar and the first (Aloita) button, equal to the
    // gap between buttons: QToolBar ignores the stylesheet's padding-top, but
    // its layout inserts the stylesheet "spacing" (8px) after this zero-height
    // item, so the top gap matches the inter-button gap exactly.
    QWidget* ylavali = new QWidget(toolbar);
    ylavali->setFixedHeight(0);
    ylavali->setAttribute(Qt::WA_TransparentForMouseEvents);
    toolbar->addWidget(ylavali);

    aktioryhma = new QActionGroup(this);
    lisaaSivu(tr("Aloita"),":/pic/autobook-desktop-window-icon.png",tr("Erilaisia ohjattuja toimia"),"Home", ALOITUSSIVU, aloitussivu);
    lisaaSivu(tr("Uusi \ntosite"),":/pic/sidebar/plus.svg",tr("Kirjaa uusi tosite"),"Ctrl+N", KIRJAUSSIVU, kirjaussivu);
    lisaaSivu(tr("Selaa"),":/pic/sidebar/list.svg",tr("Selaa kirjauksia aikajärjestyksessä"),"F3", SELAUSSIVU, selaussivu);
    lisaaSivu(tr("Kierto"),":/pic/sidebar/repeat.svg",tr("Käsittele kierrossa olevia laskuja"),"Ctrl+3", KIERTOSIVU, kiertosivu)->setVisible(false);
    lisaaSivu(tr("Laskut"),":/pic/sidebar/credit-card.svg",tr("Laskuta ja selaa laskuja"),"F4",LASKUTUSSIVU, laskutussivu);
    lisaaSivu(tr("Raportit"),":/pic/sidebar/bar-chart-3.svg",tr("Tulosta erilaisia raportteja"),"Ctrl+5", TULOSTESIVU, raporttisivu);
    lisaaSivu(tr("Tilikaudet"),":/pic/sidebar/archive.svg",tr("Tilinpäätös ja arkistot"),"Ctrl+6", ARKISTOSIVU, arkistosivu);
    lisaaSivu(tr("ALV"), ":/pic/sidebar/alv.svg", tr("Arvonlisäveron ilmoittaminen"), "Ctrl+7",ALVSIVU, alvsivu );
    lisaaSivu(tr("Asetukset"),":/pic/sidebar/settings.svg",tr("Kirjanpitoon liittyvät määritykset"),"Ctrl+8", MAARITYSSIVU, maarityssivu);
    lisaaSivu(salaryActionText(), ":/pic/sidebar/banknote.svg", salaryActionTooltip(), "", SALARYSIVU, salarySivu);
    lisaaSivu(tr("Toimisto"), ":/pic/sidebar/building-2.svg", tr("Tilitoimistojen käyttäjien ja kirjanpitojen hallinta"), "Ctrl+F9", HUBTOIMISTOSIVU, hubToimistoSivu);
    lisaaSivu(tr("Valtuutus"), ":/pic/sidebar/key.svg", tr("Myönnä sähköpostiosoitteille oikeuksia kirjanpitojen hallintaan"), "", MAJAVASIVU, majavaSivu);
    lisaaSivu(tr("Järjestelmä"), ":/pic/sidebar/server.svg", tr("Tilitoimistojen ja oletusrekisteröinnin hallinta"), "", SYSTEMSIVU, systemSivu)->setVisible(false);

    // Raportit ja Tilikaudet sivupalkissa Palkkojen jälkeen (ALV ja Palkat
    // ennen niitä). Vain napin paikka vaihtuu: Sivu-enumin järjestystä ei
    // muuteta, koska paivitaAktiivisuudet() käyttää sen indeksiväliä.
    for( Sivu siirrettava : {TULOSTESIVU, ARKISTOSIVU} ) {
        toolbar->removeAction(sivuaktiot[siirrettava]);
        toolbar->insertAction(sivuaktiot[HUBTOIMISTOSIVU], sivuaktiot[siirrettava]);
    }
    // Palkat ennen ALV:tä: järjestys Laskut, Palkat, ALV, Raportit, Tilikaudet
    toolbar->removeAction(sivuaktiot[ALVSIVU]);
    toolbar->insertAction(sivuaktiot[TULOSTESIVU], sivuaktiot[ALVSIVU]);


    // Pull Settings out of the main list now -- the remaining natural creation
    // order (Salary, Toimisto/management, Valtuutus/authorization) is already
    // the order we want. Settings and Help are re-added below, right after
    // Valtuutus, with no gap -- not pinned to the bottom of the sidebar.
    toolbar->removeAction(sivuaktiot[MAARITYSSIVU]);
    // System (super-admin firm console) goes after the assistant button.
    toolbar->removeAction(sivuaktiot[SYSTEMSIVU]);
    paivitaPossu();
    paivitaValikkoTekstit();
    aktioryhma->actions().first()->setChecked(true);

    connect(aktioryhma, SIGNAL(triggered(QAction*)), this, SLOT(aktivoiSivu(QAction*)));

    ohjeAktio_ = new QAction(QIcon(":/pic/sidebar/ai-white.svg"),tr("Avustaja"), this);
    ohjeAktio_->setShortcut( QKeySequence(Qt::Key_F1));
    ohjeAktio_->setToolTip(tr("AI-avustaja (F1)"));
    connect( ohjeAktio_, SIGNAL(triggered(bool)), this, SLOT(ohje()));

    // Asetukset Toimiston yläpuolelle (omistaja 2026-12-24)
    toolbar->insertAction(sivuaktiot[HUBTOIMISTOSIVU], sivuaktiot[MAARITYSSIVU]);
    // Järjestelmä ennen avustajaa (avustaja sivupalkin viimeisenä)
    toolbar->addAction(sivuaktiot[SYSTEMSIVU]);
    toolbar->addAction(ohjeAktio_);


    addToolBar(Qt::LeftToolBarArea, toolbar);
    toolbar->setFixedWidth(136);
    for( QAction *action : toolbar->actions() ) {
        if( QWidget *button = toolbar->widgetForAction(action) )
            button->setFixedWidth(130);
    }
}


void KitupiikkiIkkuna::luoHarjoitusDock()
{
    QLabel *teksti = new QLabel("<b>" + tr("Harjoittelutila käytössä") + "</b> " + tr("Voit nopeuttaa ajan kulumista"));
    teksti->setStyleSheet("color: white;");
    harjoitusTeksti_ = teksti;

    QDateEdit *pvmedit = new QDateEdit;
    pvmedit->setDate( QDate::currentDate());
    pvmedit->setStyleSheet("background: palette(window); border-radius: 0px; border: 1px solid black; color: palette(text);");
    pvmedit->setCalendarPopup(true);

    QHBoxLayout *leiska = new QHBoxLayout;
    leiska->addWidget(teksti, 3);
    leiska->addWidget(pvmedit,1, Qt::AlignRight);

    QWidget *wg = new QWidget;
    wg->setLayout(leiska);

    harjoitusDock = new QDockWidget(tr("Harjoittelu"));
    harjoitusDock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    harjoitusDock->setWidget(wg);
    harjoitusDock->setStyleSheet("background: green; border-bottom-left-radius: 10px;");
    harjoitusDock->setTitleBarWidget(new QWidget(this));

    addDockWidget(Qt::TopDockWidgetArea, harjoitusDock);
    connect( pvmedit, SIGNAL(dateChanged(QDate)), Kirjanpito::db(), SLOT(asetaHarjoitteluPvm(QDate)));
    connect( pvmedit, &QDateEdit::dateChanged, Kirjanpito::db(), &Kirjanpito::kirjanpitoaMuokattu );  // Jotta päivittyy ;)
    harjoitusDock->setVisible(false);
}

void KitupiikkiIkkuna::luoTestiDock()
{
    testiTeksti_ = new QLabel("<b>" + tr("Testiympäristö") + "</b> " +
                              tr("Kirjanpito on vain luku -tilassa, koska käytössä on testivarmenne. Vaihda tuotantovarmenne muokataksesi kirjanpitoa."));
    testiTeksti_->setStyleSheet("color: white;");
    testiTeksti_->setWordWrap(true);

    QHBoxLayout *leiska = new QHBoxLayout;
    leiska->addWidget(testiTeksti_, 1);
    QWidget *wg = new QWidget;
    wg->setLayout(leiska);

    testiDock_ = new QDockWidget(tr("Testiympäristö"));
    testiDock_->setFeatures(QDockWidget::NoDockWidgetFeatures);
    testiDock_->setWidget(wg);
    testiDock_->setStyleSheet("background: #c2410c; border-bottom-left-radius: 10px;");
    testiDock_->setTitleBarWidget(new QWidget(this));
    addDockWidget(Qt::TopDockWidgetArea, testiDock_);
    testiDock_->setVisible(false);

    connect( kp()->alvIlmoitukset()->varmenneTila(), &VeroVarmenneTila::paivitetty,
             this, &KitupiikkiIkkuna::paivitaTestiDock);
}

void KitupiikkiIkkuna::paivitaTestiDock()
{
    if( !testiDock_ )
        return;
    const bool pilvessa = qobject_cast<PilviModel*>(kp()->yhteysModel()) && kp()->pilvi()->pilviId() > 0;
    testiDock_->setVisible( pilvessa && !hallintaSivulla()
                            && kp()->alvIlmoitukset()->varmenneTila()->testiYmparisto());
}

bool KitupiikkiIkkuna::siirryKohdeSivulle()
{
    // kitsas:<id>:vat / :payroll -- kirjanpidon vaihdon jälkeen suoraan
    // ALV-sivulle tai palkkojen sähköiseen ilmoitukseen aloitussivun sijaan
    const QString kohde = qApp->property("kohdeSivu").toString();
    if( kohde.isEmpty() )
        return false;
    qApp->setProperty("kohdeSivu", QVariant());
    if( kohde == QLatin1String("payroll") ) {
        qApp->setProperty("palkkaSivu", QStringLiteral("batch"));
        QMetaObject::invokeMethod(this, [this] { valitseSivu(SALARYSIVU); }, Qt::QueuedConnection);
    } else {
        QMetaObject::invokeMethod(this, [this] { valitseSivu(ALVSIVU); }, Qt::QueuedConnection);
    }
    return true;
}

bool KitupiikkiIkkuna::hallintaSivulla() const
{
    // Toimisto-, käyttöoikeus- ja järjestelmäsivut eivät koske avattua
    // kirjanpitoa, joten harjoitus- ja testitilan palkit piilotetaan niiltä
    if( !nykysivu )
        return false;
    for( int s : {HUBTOIMISTOSIVU, MAJAVASIVU, SYSTEMSIVU} )
        if( sivut[s] == nykysivu )
            return true;
    return false;
}

void KitupiikkiIkkuna::paivitaHarjoitusDock()
{
    if( harjoitusDock )
        harjoitusDock->setVisible( Kirjanpito::db() && Kirjanpito::db()->onkoHarjoitus() && !hallintaSivulla() );
}

void KitupiikkiIkkuna::luoInboxDock()
{
    InboxLista *inbox = new InboxLista;

    inboxDock = new QDockWidget(tr("Kirjattavat"));
    inboxDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea );
    inboxDock->setWidget(inbox);

    addDockWidget(Qt::RightDockWidgetArea, inboxDock);
    inboxDock->setVisible( false );
    connect( inbox, &InboxLista::nayta, inboxDock, &QDockWidget::setVisible );

}

void KitupiikkiIkkuna::suljeIkkunat()
{
    const QWidgetList topLevelWidgets = QApplication::topLevelWidgets();
    for (QWidget *widget : topLevelWidgets) {
        if (widget != this &&
            widget->isVisible() &&
            ( qobject_cast<QDialog*>(widget) ||
              qobject_cast<QMainWindow*>(widget))) {
            debugTrace(QString("suljeIkkunat closes %1 '%2'")
                       .arg(widget->metaObject()->className(), widget->windowTitle()));
            widget->close();
        }
    }
}
