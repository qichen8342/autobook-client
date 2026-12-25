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

#include "debugtrace.h"

#include <QSqlDatabase>
#include <QComboBox>
#include <QSignalBlocker>
#include <QSqlQuery>
#include <QSqlError>
#include <QVariant>
#include <QFileInfo>
#include <QSettings>
#include <QPrinter>
#include <QMessageBox>
#include <QApplication>
#include <QDesktopServices>
#include <QUrl>
#include <QTextStream>
#include <QBuffer>
#include <QRandomGenerator>
#include <QFileDialog>
#include <QRegularExpression>

#include <QDebug>

#include <ctime>

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QDateTime>

#include "kirjanpito.h"
#include "naytin/naytinikkuna.h"

#include "tilimodel.h"

#include "pilvi/pilvimodel.h"
#include "sqlite/sqlitemodel.h"
#include "tositetyyppimodel.h"
#include "alv/alvilmoitustenmodel.h"
#include "rekisteri/ryhmatmodel.h"
#include "kierto/kiertomodel.h"

#include "tools/finvoicehaku.h"
#include "tools/ohjeikkuna.h"
#include "kieli/kielet.h"
#include "laskutus/laskudlg/laskudialogitehdas.h"
#include "laskutus/vakioviite/vakioviitemodel.h"
#include "laskutus/huoneisto/huoneistomodel.h"
#include "raportti/raporttivalinnat.h"
#include "liite/liitecache.h"

#include "model/toiminimimodel.h"
#include "model/bannermodel.h"

Kirjanpito::Kirjanpito(const QString& portableDir) :
    QObject(nullptr),
    harjoitusPvm( QDate::currentDate()),
    asetusModel_(new AsetusModel(this)),
    tiliModel_( new TiliModel(this)),
    tilikaudetModel_(new TilikausiModel( this)),
    kohdennukset_(new KohdennusModel(this)),
    veroTyypit_( new VerotyyppiModel(this)),
    tiliTyypit_( new TilityyppiModel(this)),
    tuotteet_( new TuoteModel(this)),
    ryhmat_( new RyhmatModel(this)),
    alvIlmoitukset_( new AlvIlmoitustenModel(this)),
    vakioviitteet_( new VakioViiteModel(this)),
    huoneistot_( new HuoneistoModel(this)),
    raporttiValinnat_( new RaporttiValinnat),
    liiteCache_(new LiiteCache(this, this)),
    printer_(new QPrinter(QPrinter::HighResolution)),
    tempDir_(new QTemporaryDir(QDir::temp().absoluteFilePath("kitsas-XXXXXX"))),
    portableDir_(portableDir),
    networkManager_(new QNetworkAccessManager(this)),
    pilviModel_(new PilviModel(this)),
    sqliteModel_( new SQLiteModel(this)),
    yhteysModel_(nullptr),
    tositeTyypit_( new TositeTyyppiModel(this)),
    kiertoModel_( new KiertoModel(this)),
    toiminimiModel_( new ToiminimiModel(this)),
    bannerit_( new BannerModel(this))
{
    if( portableDir.isEmpty())
        settings_ = new QSettings(this);
    else
    {
        // Asentamattomassa windows-versiossa asetukset ohjelman hakemistoon
        QDir portable(portableDir);
        settings_ = new QSettings(portable.absoluteFilePath("kitsas.ini"),QSettings::IniFormat, this);
    }

    // Jos järjestelmässä ei ole yhtään tulostinta, otetaan käyttöön pdf-tulostus jotta
    // saadaan dialogit
    if( !printer_->isValid())
        printer()->setOutputFileName( QDir::temp().absoluteFilePath("print.pdf") );

    printer_->setPageSize(QPageSize(QPageSize::A4));
    printer_->setPageMargins(QMarginsF(10,5,5,5), QPageLayout::Millimeter);

    if( !tempDir_->isValid())
    {
        delete tempDir_;

        tempDir_ = new QTemporaryDir( QDir::home().absoluteFilePath("kitsas-XXXXXX")  );
        if( !tempDir_->isValid())
            QMessageBox::critical(nullptr, tr("Tilapäishakemiston luominen epäonnistui"),
                                  tr("AutoBook ei onnistunut luomaan tilapäishakemistoa. Raporttien ja laskujen esikatselu ei toimi."));
    }

    // Asetuksen tallennus palvelimelle epäonnistui (arvo on jo palautettu
    // välimuistissa): kerrotaan käyttäjälle, ettei muutos jäänyt voimaan.
    // Asetussivut näyttävät oman ilmoituksensa eivätkä lähetä tätä signaalia.
    connect( asetusModel_, &AsetusModel::tallennusVirhe, this, [this](int koodi, const QString& selitys) {
        emit onni(tr("Asetuksen muutosta ei tallennettu palvelimelle (%1). Yritä uudelleen.")
                      .arg(selitys.isEmpty() ? QString::number(koodi) : selitys), Stop);
    });

    FinvoiceHaku* verkkolaskuhaku = FinvoiceHaku::init(this);
    connect( this, &Kirjanpito::tietokantaVaihtui, verkkolaskuhaku, &FinvoiceHaku::haeUudet);
    connect( pilvi(), &PilviModel::kirjauduttu, verkkolaskuhaku, &FinvoiceHaku::haeUudet);

    connect( this, &Kirjanpito::tietokantaVaihtui, vakioviitteet_, &VakioViiteModel::lataa);
    connect( this, &Kirjanpito::tietokantaVaihtui, liiteCache_, &LiiteCache::tyhjenna);

    LaskuDialogiTehdas::kaynnista(this, this);
}

Kirjanpito::~Kirjanpito()
{
    pilviModel_->sulje();
    sqliteModel_->sulje();
    tietokanta_.close();
    delete tempDir_;
    delete printer_;
}

QString Kirjanpito::kirjanpitoPolku()
{
    SQLiteModel* sqlite = qobject_cast<SQLiteModel*>( yhteysModel() );
    if( sqlite)
        return sqlite->tiedostopolku();
    PilviModel* pilvi = qobject_cast<PilviModel*>(yhteysModel());
    if( pilvi )
        return QString::number(pilvi->pilviId());
    return QString();
}

QDate Kirjanpito::paivamaara() const
{
    if( onkoHarjoitus())
        return harjoitusPvm;
    else
        return QDate::currentDate();
}

Tilikausi Kirjanpito::tilikausiPaivalle(const QDate &paiva) const
{
    return tilikaudet()->tilikausiPaivalle(paiva);
}

void Kirjanpito::ohje(const QString &ohjesivu)
{
    // Sama sisäinen ohjeikkuna kuin ?-painikkeissa: käyttöliittymän kielellä
    // (lang-parametri) eikä ulkoisessa selaimessa. Isäntänä aktiivinen
    // ikkuna, jotta ohje toimii myös modaalisen dialogin päällä.
    QString sivu = ohjesivu;
    while( sivu.startsWith('/'))
        sivu.remove(0, 1);
    OhjeIkkuna::nayta(sivu, QApplication::activeWindow());
}

QString Kirjanpito::ohjeOsoite()
{
    return ohjeOsoite__.isEmpty() ? PilviModel::pilviLoginOsoite() + QStringLiteral("/docs") : ohjeOsoite__;
}

void Kirjanpito::asetaOhjeOsoite(const QString &ohjeOsoite)
{
    ohjeOsoite__ = ohjeOsoite;
}

void Kirjanpito::avaaUrl(const QUrl &url)
{
    if( url.fileName().endsWith(".pdf"))
        NaytinIkkuna::naytaTiedosto( url.path() );
    else if( !QDesktopServices::openUrl(url) )
    {
        if( url.fileName().endsWith("html"))
            QMessageBox::critical(nullptr, tr("Selaimen käynnistäminen epäonnistui"),
                                  tr("AutoBook ei saanut käynnistettyä selainta tiedoston %1 näyttämiseksi. Onhan järjestelmässäsi "
                                     "määritelty oletusselain avaamaan internet-sivuja?\n\n").arg(url.toDisplayString()));
        else
            QMessageBox::critical(nullptr, tr("Tiedoston näyttäminen epäonnistui"),
                                  tr("AutoBook ei saanut käynnistettyä ulkoista ohjelmaa tiedoston %1 näyttämiseksi.").arg(url.toDisplayString() ));
    }
}

QString Kirjanpito::tilapainen(QString nimi) const
{
    return tempDir_->filePath(nimi.replace("XXXX", satujono(8)));
}

bool Kirjanpito::onkoAlvVelvollinen(const QDate &paiva) const
{
    // Onko annettuna päivänä arvonlisäverovelvollinen
    if( !asetukset()->onko("AlvVelvollinen"))
        return false;
    if( asetukset()->onko("AlvAlkaa") && asetukset()->pvm("AlvAlkaa") > paiva )
        return false;
    if( asetukset()->onko("AlvLoppuu") && asetukset()->pvm("AlvLoppuu") < paiva )
        return false;
    return true;
}

bool Kirjanpito::onkoMaksuperusteinenAlv(const QDate &paiva) const
{
    // Onko annettuna päivänä maksuperusteinen alv käytössä
    if( !asetukset()->onko("AlvVelvollinen") || !asetukset()->onko("MaksuAlvAlkaa"))
        return false;
    if( asetukset()->pvm("MaksuAlvAlkaa") > paiva )
        return false;
    if( asetukset()->onko("MaksuAlvLoppuu") && asetukset()->pvm("MaksuAlvLoppuu") <= paiva )
        return false;
    return true;
}

bool Kirjanpito::pilviHoitaaMaksuperusteen() const
{
    // Pilvikirjanpito: palvelin kirjaa täydennykset, ikääntymisen ja päättymisen.
    // Paikallinen (sqlite) kirjanpito hoitaa ne itse kuten ennenkin.
    PilviModel* malli = const_cast<Kirjanpito*>(this)->pilvi();
    return malli && malli->pilvi();
}

void Kirjanpito::asetaLogo(const QImage &logo)
{
    logo_ = logo;

    QByteArray ba;

    QBuffer buffer(&ba);
    buffer.open(QIODevice::WriteOnly);
    if(!logo.isNull())
        logo_.save(&buffer, "PNG");
    buffer.close();

    KpKysely *kysely = kpk("/liitteet/0/logo", KpKysely::PUT);
    kysely->lahetaTiedosto(ba);

    emit logoMuuttui();
}

bool Kirjanpito::onkoPilvessa() const
{
    return qobject_cast<PilviModel*>(yhteysModel_);
}

QString Kirjanpito::tositeTunnus(int tunniste, const QDate &pvm, bool vertailu)
{
    Q_ASSERT("Vanha tositetunnus");
    QString vuositunnus = tilikaudetModel_->tilikausiPaivalle(pvm).kausitunnus();

    // Tässä voidaan siivota pois laji jos ollaan yhdessä sarjassa

    if( vertailu )
        return QString("%1/%2")
                .arg( tunniste, 8, 10, QChar('0') )
                .arg( vuositunnus );

    return QString("%1/%2")
            .arg(tunniste)
            .arg(vuositunnus);
}

QString Kirjanpito::tositeTunnus(int tunniste, const QDate &pvm, const QString &sarja, bool samakausi, bool vertailu) const
{
    if(tunniste)
        return tilikaudet()->tositeTunnus(tunniste, pvm, sarja, samakausi, vertailu);
    else
        return QString();
}

bool Kirjanpito::avaaTietokanta(const QString &tiedosto, bool ilmoitaVirheesta)
{
    return sqlite()->avaaTiedosto(tiedosto, ilmoitaVirheesta);
}

void Kirjanpito::yhteysAvattu(YhteysModel *model)
{
    debugTrace("yhteysAvattu entered");
    if( yhteysModel_ && model != yhteysModel_ ) {
        yhteysModel_->sulje();
    }
    yhteysModel_ = model;
    logo_ = QImage();

    if( yhteysModel() ) {
        debugTrace("yhteysAvattu: logokysely");
        KpKysely *logokysely = kpk("/liitteet/0/logo");
        connect( logokysely, &KpKysely::vastaus, this, &Kirjanpito::logoSaapui);
        connect( logokysely, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
            qWarning() << "Kirjanpito: logon haku epäonnistui" << koodi << selitys;
        });
        logokysely->kysy();

        debugTrace("yhteysAvattu: tuotteet");
        tuotteet()->lataa();
        debugTrace("yhteysAvattu: ryhmat");
        ryhmat()->paivita();
        debugTrace("yhteysAvattu: huoneistot");
        huoneistot()->paivita();
        debugTrace("yhteysAvattu: alvIlmoitukset");
        alvIlmoitukset()->lataa();
        debugTrace("yhteysAvattu: raporttiValinnat");
        raporttiValinnat()->nollaa();
        debugTrace("yhteysAvattu: toiminimet");
        kp()->toiminimet()->lataa();
        debugTrace("yhteysAvattu: bannerit");
        kp()->bannerit()->lataa();
        debugTrace("yhteysAvattu: tuontiInfo");
        tuontiInfo_.paivita();
    }

    debugTrace("yhteysAvattu: before emit tietokantaVaihtui");
    emit tietokantaVaihtui();
    debugTrace("yhteysAvattu finished");
}

void Kirjanpito::odotusKursori(bool on)
{
    if(on) {
        if(waitCursorDepth_++ == 0)
            qApp->setOverrideCursor(QCursor(Qt::WaitCursor));
    } else {
        if(waitCursorDepth_ <= 0) {
            waitCursorDepth_ = 0;
            return;
        }
        if(--waitCursorDepth_ == 0)
            qApp->restoreOverrideCursor();
    }
}

bool Kirjanpito::lataaUudelleen()
{
    return avaaTietokanta(kirjanpitoPolku());
}

void Kirjanpito::asetaHarjoitteluPvm(const QDate &pvm)
{
    harjoitusPvm = pvm;
}

void Kirjanpito::logoSaapui(QVariant *reply)
{
    QByteArray ba = reply->toByteArray();

    logo_ = QImage::fromData( ba );
    emit logoMuuttui();
}

Kirjanpito *Kirjanpito::db()
{
    return instanssi__;
}

void Kirjanpito::asetaInstanssi(Kirjanpito *kp)
{
    instanssi__ = kp;
//    kp->pilvi()->kirjaudu();
    kp->sqlite()->lataaViimeiset();
}

QString Kirjanpito::satujono(int pituus)
{
    // https://stackoverflow.com/questions/18862963/qt-c-random-string-generation
    const QString merkit("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789");

    QString randomString;
    for(int i=0; i<pituus; ++i)
    {
       int index = QRandomGenerator::global()->generate() % merkit.length() ;
       QChar nextChar = merkit.at(index);
       randomString.append(nextChar);
    }
    return randomString;
}

void Kirjanpito::paivita(int versioon)
{
    QFile sqltiedosto( QString(":/sql/update%1.sql").arg(versioon));
    sqltiedosto.open(QIODevice::ReadOnly);
    QTextStream in(&sqltiedosto);
    QString sqluonti = in.readAll();
    sqluonti.replace("\n"," ");
    QStringList sqlista = sqluonti.split(";");
    QSqlQuery query;

    foreach (QString kysely,sqlista)
    {
        query.exec(kysely);
        qApp->processEvents();
    }
}

Kirjanpito* Kirjanpito::instanssi__ = nullptr;
QString Kirjanpito::ohjeOsoite__;

Kirjanpito *kp()  { return Kirjanpito::db(); }

KpKysely *kpk(const QString &polku, KpKysely::Metodi metodi)
{
    if( kp()->yhteysModel() )
        return kp()->yhteysModel()->kysely(polku, metodi);
    return nullptr;
}

QIcon lippu(const QString &kielikoodi)
{
    return QIcon(Kieli(kielikoodi, QString()).lippu());
}

QString tulkkaa(const QString &teksti, const QString &kieli)
{
    return kp()->kaanna(teksti, kieli);
}

int yleinenAlv(const QDate &pvm)
{
    if( pvm >= QDate(2024,9,1))
        return 2550;
    else
        return 2400;
}

int alennettuAlv(const QDate &pvm)
{
    // Vero.fi: 14 % vuonna 2025 (10 %:n hyödykkeet siirtyivät 14 %:iin
    // 1.1.2025), 13,5 % 1.1.2026 alkaen
    if( pvm >= QDate(2026,1,1))
        return 1350;
    else
        return 1400;
}

// The chart of accounts stores the general / reduced rate as a plain
// number (24 / 14, or already 25.5 / 13.5). Any of those means "the rate in
// force on that date", so it is resolved against the posting date here;
// every other percentage (10, 0, ...) is returned unchanged.
QStringList voimassaOlevatAlvKannat(const QDate &pvm)
{
    // Valintalistoihin vain päivänä voimassa olevat kannat: vanhentuneet
    // (esim. 24 % tai 14 % vuonna 2026) johtaisivat vain harhaan
    const QDate paiva = pvm.isValid() ? pvm : kp()->paivamaara();
    QStringList kannat;
    for( double kanta : {yleinenAlv(paiva) / 100.0, alennettuAlv(paiva) / 100.0, 10.0})
        kannat << QString("%L1 %").arg(kanta, 0, 'f', 2);
    return kannat;
}

void asetaAlvKannat(QComboBox *combo, const QDate &pvm)
{
    // Säilytetään nykyinen arvo myös, jos se ei ole listassa (vanha tosite)
    const QString nykyinen = combo->currentText();
    const QSignalBlocker esto(combo);
    combo->clear();
    combo->addItems( voimassaOlevatAlvKannat(pvm) );
    combo->setCurrentText(nykyinen);
}

double vakioAlv(double prosentti, const QDate &pvm)
{
    const int sadasosat = qRound(prosentti * 100);
    if( sadasosat == 2400 || sadasosat == 2550)
        return yleinenAlv(pvm) / 100.0;
    if( sadasosat == 1400 || sadasosat == 1350)
        return alennettuAlv(pvm) / 100.0;
    return prosentti;
}

// ----------------------
// 统一翻译入口（唯一实现处）
// ----------------------
QString Kirjanpito::kaanna(const QString &teksti) const
{
    return Kielet::instanssi()->kaanna(teksti);
}

QString Kirjanpito::kaanna(const QString &teksti, const QString &kieli) const
{
    return Kielet::instanssi()->kaanna(teksti, kieli);
}

bool Kirjanpito::tilitHallittavissa()
{
    if( !qobject_cast<PilviModel*>(yhteysModel()))
        return true;
    if( !pilvi()->service("system").isEmpty())
        return true;        // supervalvoja
    return !pilvi()->pilvi().service("admin").isEmpty();   // tilitoimiston kirjanpitäjä
}
