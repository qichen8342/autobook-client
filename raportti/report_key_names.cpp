#include "report_key_names.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QVariantMap>
#include "db/kirjanpito.h"
#include "kieli/kielet.h"
#include "kieli/monikielinen.h"

// Lähdetekstit merkitään lupdatea varten; käännös haetaan vasta näytettäessä,
// jotta nimi seuraa käyttöliittymän kieltä myös kielen vaihtuessa.
static const QHash<QString, const char*>& lahteet()
{
    static const QHash<QString, const char*> T = {
        // Tase
        { QStringLiteral("tase/yleinen"),      QT_TRANSLATE_NOOP("ReportKeyNames", "Balance sheet / General") },
        { QStringLiteral("tase/PMA"),          QT_TRANSLATE_NOOP("ReportKeyNames", "Balance sheet / PMA") },
        // Tuloslaskelma
        { QStringLiteral("tulos/yleinen"),     QT_TRANSLATE_NOOP("ReportKeyNames", "Income statement / General") },
        { QStringLiteral("tulos/mikrobrutto"), QT_TRANSLATE_NOOP("ReportKeyNames", "Income statement / Micro (gross)") },
        { QStringLiteral("tulos/pienbrutto"),  QT_TRANSLATE_NOOP("ReportKeyNames", "Income statement / Small (gross)") },
    };
    return T;
}

const QHash<QString, QString>& ReportKeyNames::table()
{
    static QHash<QString, QString> T;
    T.clear();
    for (auto it = lahteet().cbegin(); it != lahteet().cend(); ++it)
        T.insert(it.key(), QCoreApplication::translate("ReportKeyNames", it.value()));
    return T;
}

QString ReportKeyNames::displayName(const QString& key)
{
    const auto it = lahteet().constFind(key);
    if( it != lahteet().cend() )
        return QCoreApplication::translate("ReportKeyNames", it.value());

    // Käyttäjän kopioima tai muu tuntematon raportti: nimi kirjanpidon asetuksista
    if( !kp() || !kp()->asetukset() )
        return key;
    const QString kieli = Kielet::instanssi() ? Kielet::instanssi()->uiKieli() : QString();
    QString nimi;
    const QString nimiJson = kp()->asetukset()->asetus(key + QStringLiteral("/nimi"));
    if( !nimiJson.isEmpty() )
        nimi = Monikielinen(QJsonDocument::fromJson(nimiJson.toUtf8()).toVariant()).teksti(kieli);
    if( nimi.isEmpty() ) {
        const QVariantMap maaritys = QJsonDocument::fromJson(
                    kp()->asetukset()->asetus(key).toUtf8()).toVariant().toMap();
        nimi = Monikielinen(maaritys.value(QStringLiteral("nimi"))).teksti(kieli);
        if( nimi.isEmpty() )
            nimi = Monikielinen(maaritys.value(QStringLiteral("muoto"))).teksti(kieli);
    }
    if( nimi.isEmpty() )
        return key;
    // Tase ja tulos samassa listassa: tyyppi eteen, kuten vakioraporteissa
    const QString tyyppi = key.startsWith(QStringLiteral("tase/"))
            ? QCoreApplication::translate("ReportKeyNames", "Balance sheet")
            : QCoreApplication::translate("ReportKeyNames", "Income statement");
    return QStringLiteral("%1 / %2").arg(tyyppi, nimi);
}

QStringList ReportKeyNames::reportKeys(const QString& prefix)
{
    QStringList avaimet;
    if( !kp() || !kp()->asetukset() )
        return avaimet;
    const QStringList kaikki = kp()->asetukset()->avaimet(prefix);
    for( const QString& avain : kaikki ) {
        // "tase/yleinen" on raportti; "tase/yleinen/nimi" on sen nimen käännös
        if( avain.count(QLatin1Char('/')) == 1 && avain.length() > prefix.length() )
            avaimet.append(avain);
    }
    return avaimet;
}
