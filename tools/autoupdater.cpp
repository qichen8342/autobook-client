#include "autoupdater.h"
#include "versio.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QVersionNumber>
#include <QXmlStreamReader>

AutoUpdater* AutoUpdater::instance()
{
    static AutoUpdater* olio = new AutoUpdater();
    return olio;
}

AutoUpdater::AutoUpdater(QObject* parent) : QObject(parent)
{

}

void AutoUpdater::tarkistaTaustalla()
{
    if( !verkko_ )
        return;

    QNetworkReply* vastaus = verkko_->get( QNetworkRequest( QUrl("https://api.autobook.fi/appcast.xml") ) );
    connect(vastaus, &QNetworkReply::finished, this, [this, vastaus] {
        vastaus->deleteLater();
        if( vastaus->error() != QNetworkReply::NoError )
            return;

        // Etsitään appcastin <enclosure>-elementeistä uusin
        // sparkle:shortVersionString ja verrataan käytössä olevaan.
        QString uusinVersio;
        QXmlStreamReader xml(vastaus);
        while( !xml.atEnd() ) {
            xml.readNext();
            if( xml.isStartElement() && xml.name() == QLatin1String("enclosure") ) {
                const QString versio = xml.attributes().value("sparkle:shortVersionString").toString();
                if( !versio.isEmpty() &&
                    ( uusinVersio.isEmpty() ||
                      QVersionNumber::fromString(versio) > QVersionNumber::fromString(uusinVersio) ) )
                    uusinVersio = versio;
            }
        }
        if( uusinVersio.isEmpty() )
            return;

        const bool oliSaatavilla = paivitysSaatavilla_;
        paivitysSaatavilla_ = QVersionNumber::fromString(uusinVersio) > QVersionNumber::fromString(KITSAS_VERSIO);
        if( paivitysSaatavilla_ != oliSaatavilla )
            emit tilaMuuttui();
    });
}

#ifdef Q_OS_WIN

#include <winsparkle.h>

#include <QApplication>
#include <QMessageBox>
#include <QMetaObject>
#include <QString>

namespace {

// WinSparkle kutsuu tätä muusta kuin pääsäikeestä juuri ennen asentimen
// käynnistämistä kysyäkseen, saako ohjelman sulkea. Meillä ei ole (vielä)
// yleistä "tallentamattomia muutoksia" -tilaa koko sovellukselle, joten
// varsinainen "muista tallentaa" -muistutus näytetään jo ennen tarkistuksen
// käynnistämistä (ks. tarkistaPaivitykset()) -- tässä vain sallitaan sulkeutuminen.
int __cdecl voikoSulkea()
{
    return 1; // TRUE
}

// Kutsutaan myös muusta kuin pääsäikeestä. QApplication::quit() pitää ajaa
// pääsäikeessä, joten kutsu välitetään sinne jonotettuna.
void __cdecl pyydaSulkeutumaan()
{
    QMetaObject::invokeMethod(qApp, []{ qApp->quit(); }, Qt::QueuedConnection);
}

} // namespace

void AutoUpdater::alusta()
{
    // Pilvi generoi appcastin dynaamisesti julkaisutiedoista (routes/appcast.py).
    // Ei allekirjoitusta (sparkle:edSignature) -- asennuspaketin eheys
    // varmistetaan muualla jakelussa.
    win_sparkle_set_appcast_url("https://api.autobook.fi/appcast.xml");
    win_sparkle_set_app_details(L"AutoBook Oy", L"AutoBook", QString(KITSAS_VERSIO).toStdWString().c_str());
    win_sparkle_set_can_shutdown_callback(&voikoSulkea);
    win_sparkle_set_shutdown_request_callback(&pyydaSulkeutumaan);
    // Vastataan WinSparklen sisäiseen "Saako tarkistaa automaattisesti?"
    // -kysymykseen etukäteen, jottei se näytä omaa ensimmäisen käynnistyksen
    // lupaponnahdusikkunaansa -- tarkistus hoidetaan hiljaa alla.
    win_sparkle_set_automatic_check_for_updates(0);
    win_sparkle_init();

    // Ei automaattista ponnahdusikkunaa käynnistyksessä -- WinSparklen oma
    // automaattitarkistus jätetään pois päältä. Sen sijaan haetaan appcast
    // hiljaa taustalla itse, ja tulos näkyy vain asetussivun napin tekstinä
    // (ks. perusvalinnat.cpp). Käyttäjä avaa WinSparklen ikkunan itse
    // klikkaamalla, jolloin kutsutaan tarkistaPaivitykset().
    instance()->verkko_ = new QNetworkAccessManager(instance());
    instance()->tarkistaTaustalla();
}

void AutoUpdater::lopeta()
{
    win_sparkle_cleanup();
}

void AutoUpdater::tarkistaPaivitykset()
{
    // Jos tausta on jo havainnut päivityksen, ei kysytä enää erikseen --
    // napin teksti ("Asenna päivitys") on jo kertonut sen. Muutoin
    // muistutetaan tallentamisesta, koska WinSparkle voi sulkea ohjelman
    // asennuksen ajaksi.
    if( !instance()->paivitysSaatavilla() ) {
        const auto vastaus = QMessageBox::question(
                    nullptr,
                    QObject::tr("Tarkista päivitykset"),
                    QObject::tr("Ohjelma tarkistaa nyt, onko uudempi versio saatavilla.\n\n"
                                 "Jos päivitys asennetaan, ohjelma sulkeutuu asennuksen ajaksi -- "
                                 "tallenna ensin kesken olevat muutoksesi.\n\n"
                                 "Jatketaanko?"),
                    QMessageBox::Yes | QMessageBox::No,
                    QMessageBox::Yes);
        if( vastaus != QMessageBox::Yes )
            return;
    }

    win_sparkle_check_update_with_ui();
}

#else

void AutoUpdater::alusta() {}
void AutoUpdater::lopeta() {}
void AutoUpdater::tarkistaPaivitykset() {}

#endif
