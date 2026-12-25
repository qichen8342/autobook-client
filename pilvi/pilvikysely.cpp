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
#include "pilvikysely.h"
#include "debugtrace.h"
#include "db/kirjanpito.h"
#include "pilvimodel.h"
#include "kieli/kielet.h"

#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QApplication>
#include <QJsonObject>
#include <QJsonValue>
#include <QDebug>
#include <QTimer>
#include <QMessageBox>
#include <QPointer>
#include <QDateTime>
#include <QNetworkInformation>

#include "tuonti/csvtuonti.h"

#include <iostream>

namespace {

bool containsChineseText(const QString& text)
{
    for( const QChar character : text ) {
        const ushort code = character.unicode();
        if( (code >= 0x3400 && code <= 0x4dbf) || (code >= 0x4e00 && code <= 0x9fff) )
            return true;
    }
    return false;
}

QString duplicateJournalImportMessage(const QJsonObject& problem)
{
    if( problem.value("code").toString() != QStringLiteral("journal_import_duplicate_title_exists") )
        return QString();

    const QString existingTositeId = problem.value("existingTositeId").toVariant().toString();
    const QString sourceFileName = problem.value("sourceFileName").toString();
    const QString title = problem.value("existingOtsikko").toString();

    QStringList details;
    if( !existingTositeId.isEmpty() )
        details.append(QObject::tr("Olemassa oleva tosite: %1").arg(existingTositeId));
    if( !sourceFileName.isEmpty() )
        details.append(QObject::tr("Lähdetiedosto: %1").arg(sourceFileName));
    if( !title.isEmpty() )
        details.append(QObject::tr("Otsikko: %1").arg(title));

    QString message = QObject::tr("Samaa päiväkirjatuontia ei voi luoda uudelleen, koska samalla otsikolla on jo tosite.");
    if( !details.isEmpty() )
        message += QStringLiteral("\n\n") + details.join(QStringLiteral("\n"));
    message += QStringLiteral("\n\n") + QObject::tr("Jos tämä on sama aineisto, käytä aiemmin tuotua tositetta. Jos aineisto muuttui, korvaa vanha tosite uudella tarkoituksella.");
    return message;
}

QString duplicateAttachmentMessage(const QJsonObject& problem)
{
    if( problem.value("code").toString() != QStringLiteral("attachment_duplicate_name_exists") )
        return QString();

    const QString existingLiiteId = problem.value("existingLiiteId").toVariant().toString();
    const QString fileName = problem.value("filename").toString();
    const QString tositeId = problem.value("tositeId").toVariant().toString();

    QStringList details;
    if( !existingLiiteId.isEmpty() )
        details.append(QObject::tr("Olemassa oleva liite: %1").arg(existingLiiteId));
    if( !fileName.isEmpty() )
        details.append(QObject::tr("Tiedostonimi: %1").arg(fileName));
    if( !tositeId.isEmpty() )
        details.append(QObject::tr("Tosite: %1").arg(tositeId));

    QString message = QObject::tr("Tällä tositteella on jo samanniminen liite, mutta sisältö on eri.");
    if( !details.isEmpty() )
        message += QStringLiteral("\n\n") + details.join(QStringLiteral("\n"));
    message += QStringLiteral("\n\n") + QObject::tr("Jos tämä on korjattu tiedosto, poista vanha liite tai korvaa se tarkoituksella.");
    return message;
}

QString conflictProblemMessage(const QJsonObject& problem)
{
    // Palvelimen pysyvät 409/404-koodit, joille näytetään oma teksti
    // (palvelimen "virhe"-teksti voi muuttua).
    const QString code = problem.value("code").toString();
    if( code == QStringLiteral("tosite_number_taken") )
        return QObject::tr("Tositenumero %1 on jo käytössä tällä tilikaudella ja sarjassa "
                           "(myös poistetut tositteet säilyttävät numeronsa). Valitse toinen numero.")
                .arg(problem.value("tunniste").toVariant().toString());
    if( code == QStringLiteral("tosite_has_links") )
        return QObject::tr("Tositetta ei voi poistaa, koska siihen on kohdistettu toisen tositteen "
                           "vientejä (esim. maksu, tosite %1). Poista ensin kohdistus.")
                .arg(problem.value("linkedTositeId").toVariant().toString());
    if( code == QStringLiteral("tilikausi_has_vouchers") )
        return QObject::tr("Tilikautta ei voi poistaa, koska sillä on %1 kirjattua tositetta.")
                .arg(problem.value("bookedVouchers").toVariant().toString());
    if( code == QStringLiteral("era_not_found") )
        return QObject::tr("Kohdetositetta ei löydy: se on poistettu tai sitä ei ole kirjattu. "
                           "Päivitä näkymä ja yritä uudelleen.");
    return QString();
}

QVariant networkErrorPayload(const QByteArray& responseBody, const QNetworkReply* reply)
{
    QVariant payload = QJsonDocument::fromJson(responseBody).toVariant();
    QVariantMap problem = payload.toMap();

    // KpKysely::virhe historically carries QNetworkReply::NetworkError as
    // its first argument. Keep that ABI, but make the actual HTTP response
    // explicit so callers never present a Qt enum (for example 401) as an
    // HTTP status code.
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    problem.insert(QStringLiteral("httpStatus"), httpStatus);
    problem.insert(QStringLiteral("networkError"), static_cast<int>(reply->error()));
    return problem;
}

}

PilviKysely::PilviKysely(PilviModel *parent, KpKysely::Metodi metodi, QString polku)
    : KpKysely (parent, metodi, polku)
{
    Q_ASSERT(polku != "/viennit/-1");
}

namespace {
// Kirjoituspyyntöjen (POST/PUT/PATCH/DELETE) jälki autobook_trace.logiin aina,
// jotta "tallensin, mutta palvelimella ei näy" voidaan tarkistaa jälkikäteen.
// Vain menetelmä, osoite, avaimet ja tila -- ei arvoja (henkilötiedot, tokenit).
QString metodiNimi(KpKysely::Metodi m)
{
    switch (m) {
    case KpKysely::POST: return QStringLiteral("POST");
    case KpKysely::PUT: return QStringLiteral("PUT");
    case KpKysely::PATCH: return QStringLiteral("PATCH");
    case KpKysely::DELETE: return QStringLiteral("DELETE");
    default: return QStringLiteral("GET");
    }
}
QString avaimetJalkeen(const QVariant& data)
{
    if (data.typeId() == QMetaType::QVariantMap)
        return QStringLiteral(" keys=") + data.toMap().keys().join(QLatin1Char(','));
    if (data.typeId() == QMetaType::QVariantList)
        return QStringLiteral(" items=%1").arg(data.toList().count());
    return QString();
}
}

void PilviKysely::kysy(const QVariant &data)
{
    viimeisinData_ = data;
    tiedostonLahetys_ = false;

    PilviModel *model = qobject_cast<PilviModel*>( parent() );
    QString osoite = polku().contains("//") ? polku() : model->pilvi().url() + polku();
    QUrl url( osoite );
    url.setQuery( urlKysely() );

    QNetworkRequest request( url );

    request.setRawHeader("Authorization", QString("bearer %1").arg( model->token() ).toLatin1());
    request.setRawHeader("User-Agent", QString(qApp->applicationName() + " " + qApp->applicationVersion() ).toLatin1()  );
    const QString uiLanguage = Kielet::instanssi() ? Kielet::instanssi()->uiKieli() : QStringLiteral("fi");
    request.setRawHeader("X-UI-Language", uiLanguage.toUtf8());

    QNetworkReply *reply = nullptr;

    if( metodi() == GET)    {
        reply = kp()->networkManager()->get( request );
    } else if(metodi() == DELETE) {
        reply = kp()->networkManager()->deleteResource( request );
    } else  {
        request.setRawHeader("Content-Type","application/json");
        QByteArray ba = QJsonDocument::fromVariant(data).toJson(QJsonDocument::Compact);

        if( metodi() == POST )
            reply = kp()->networkManager()->post(request, ba);
        else if( metodi() == PATCH)
            reply = kp()->networkManager()->sendCustomRequest(request, "PATCH", ba);
        else if( metodi() == PUT)
            reply = kp()->networkManager()->put(request, ba);


    }

    if( metodi() != GET ) {
        kirjoitusAjastin_.start();
        debugTrace(QString("WRITE send %1 %2%3%4").arg(metodiNimi(metodi()), url.host(), url.path(),
                                                      avaimetJalkeen(data)));
        if( !reply )
            debugTrace(QString("WRITE fail %1 %2 (ei lähetetty)").arg(metodiNimi(metodi()), url.path()));
    }
    if( qEnvironmentVariableIsSet("AUTOBOOK_NETTRACE") ) {
        verkkoAjastin_.start();
        debugTrace(QString("NET send %1 %2").arg(QString::fromLatin1(reply->operation() == QNetworkAccessManager::GetOperation ? "GET" : "OTHER"), url.path()));
    }
    pyyntoNumero_ = ++pyyntoLaskuri__;
    connect( reply, &QNetworkReply::finished, this, &PilviKysely::vastausSaapuu );
    connect(reply, &QNetworkReply::errorOccurred, this,
        [this, reply](QNetworkReply::NetworkError code){ this->verkkovirhe(reply, code); });

    // Tuontitulkki voi kysyä tekoälyltä tilejä (enintään ~60 s)
    asetaAikakatkaisu(reply, polku().contains("tuontitulkki") ? 150000 : 90000);
}

void PilviKysely::lahetaTiedosto(const QByteArray &ba, const QMap<QString,QString>& meta)
{
    tiedostonLahetys_ = true;

    PilviModel *model = qobject_cast<PilviModel*>( parent() );
    QString osoite = polku().contains("//") ? polku() : model->pilvi().url() + polku();

    QUrl url( osoite );
    url.setQuery( urlKysely() );
    QNetworkRequest request( url );

    request.setRawHeader("Authorization", QString("bearer %1").arg( model->token() ).toLatin1());
    request.setRawHeader("User-Agent", QString(qApp->applicationName() + " " + qApp->applicationVersion() ).toLatin1()  );
    const QString uiLanguage = Kielet::instanssi() ? Kielet::instanssi()->uiKieli() : QStringLiteral("fi");
    request.setRawHeader("X-UI-Language", uiLanguage.toUtf8());

    if( !meta.contains("Content-type")) {
        QString tunnistettutyyppi = tiedostotyyppi(ba);
        if( !tunnistettutyyppi.isNull())
            request.setRawHeader("Content-type", tunnistettutyyppi.toLatin1());
    }
    QMapIterator<QString,QString> iter(meta);
    while( iter.hasNext()) {
        iter.next();
        const QString name = iter.key();
        QString value = iter.value();

        if( name == "Filename") {
            // Turvataan tiedostonnimi skandeilta
            request.setRawHeader("Filename-Base64", value.toUtf8().toBase64());
            value.remove(turvaRe__);
        }
        request.setRawHeader(name.toLatin1(), value.toLatin1());
    }

    QNetworkReply *reply = metodi()==KpKysely::POST ?
                kp()->networkManager()->post(request, ba) :
                kp()->networkManager()->put(request, ba);
    kirjoitusAjastin_.start();
    debugTrace(QString("WRITE send %1 %2%3 file bytes=%4").arg(metodiNimi(metodi()), url.host(), url.path()).arg(ba.size()));
    pyyntoNumero_ = ++pyyntoLaskuri__;
    connect( reply, &QNetworkReply::finished, this, &PilviKysely::vastausSaapuu);
    connect( reply, &QNetworkReply::uploadProgress, this, &KpKysely::lahetysEdistyi);
    connect(reply, &QNetworkReply::errorOccurred, this,
        [this, reply](QNetworkReply::NetworkError code){ this->verkkovirhe(reply, code); });

    // Tekstintunnistus (ocr) voi kestää palvelimella jopa ~280 s
    asetaAikakatkaisu(reply, urlKysely().hasQueryItem("ocr") ? 310000 : 90000);
}

void PilviKysely::asetaAikakatkaisu(QNetworkReply *reply, int aikakatkaisuMs)
{
    QTimer* timeoutTimer = new QTimer(reply);
    timeoutTimer->setSingleShot(true);
    connect(timeoutTimer, &QTimer::timeout, reply, [reply] {
        if( reply->isRunning() )
            reply->abort();
    });
    // 90 s: palvelin voi odottaa saman kirjanpidon alv-ilmoituksen
    // (Verohallinnon kutsu, enintään ~60 s) valmistumista ennen tallennusta
    timeoutTimer->start(aikakatkaisuMs);
}

void PilviKysely::vastausSaapuu()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply*>( sender());
    if( verkkoAjastin_.isValid() )
        debugTrace(QString("NET done %1 ms=%2").arg(reply->url().path()).arg(verkkoAjastin_.elapsed()));
    if( metodi() != GET )
        debugTrace(QString("WRITE done %1 %2 http=%3 err=%4 ms=%5%6")
                       .arg(metodiNimi(metodi()), reply->url().path())
                       .arg(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt())
                       .arg(int(reply->error()))
                       .arg(kirjoitusAjastin_.isValid() ? kirjoitusAjastin_.elapsed() : -1)
                       .arg(uudelleenyritetaan_ ? QStringLiteral(" retry") : QString()));
    if( reply->error()) {
        if( uudelleenyritetaan_ ) {
            // verkkovirhe() already scheduled a retry for this failure and
            // decided not to surface it -- don't emit virhe() for it, and
            // don't delete this PilviKysely, it still has a retry pending.
            reply->deleteLater();
            return;
        }

        QByteArray vastaus = reply->readAll();

        qCritical() << " (VIRHE!) " << reply->error() << " " << reply->request().url().toString() ;
        qCritical() <<  QString::fromUtf8(vastaus);


        const QJsonObject problem = QJsonDocument::fromJson(vastaus).object();
        QString selite = duplicateJournalImportMessage(problem);
        if( selite.isEmpty() )
            selite = duplicateAttachmentMessage(problem);
        if( selite.isEmpty() )
            selite = conflictProblemMessage(problem);
        if( selite.isEmpty() )
            selite = problem.value("detail").toString();
        if( selite.isEmpty() )
            selite = problem.value("virhe").toString();
        if( selite.isEmpty() )
            selite = problem.value("error").toString();
        const bool chineseUi = Kielet::instanssi()
                && Kielet::instanssi()->uiKieli().startsWith(QStringLiteral("zh"));
        if( !chineseUi && containsChineseText(selite) ) {
            qWarning() << "Discarding unexpected Chinese API error text for" << reply->request().url();
            selite.clear();
        }
        if( selite.isEmpty() ) {
            // Ei käännettyä tekstiä: näytetään vähintään palvelimen koodi
            const QString virhekoodi = problem.value("code").toString().isEmpty()
                    ? problem.value("errorCode").toString() : problem.value("code").toString();
            selite = virhekoodi.isEmpty() ? tr("Pyyntö epäonnistui. Yritä uudelleen myöhemmin.")
                                         : Kielet::jarjestelmaIlmoitus(virhekoodi);
        }

        // Testivarmenteella kirjanpito on vain luku -tilassa (409). Monet
        // kutsujat näyttävät vain virhekoodin, joten syy kerrotaan tässä
        // kerran kaikille kirjoituksille. Ei toistuvia ikkunoita, jos useampi
        // pyyntö hylätään samalla kertaa.
        const QString koodi = problem.value("code").toString();
        const QString errorCode = problem.value("errorCode").toString();
        if( koodi == QLatin1String("test_environment_read_only") ||
            errorCode == QLatin1String("TEST_ENVIRONMENT_READ_ONLY") ) {
            static QDateTime edellinen;
            const QDateTime nyt = QDateTime::currentDateTime();
            if( !edellinen.isValid() || edellinen.secsTo(nyt) > 5 ) {
                edellinen = nyt;
                const QString teksti = selite;
                QTimer::singleShot(0, qApp, [teksti] {
                    QMessageBox::information(QApplication::activeWindow(),
                                             tr("Testiympäristö"), teksti);
                });
            }
        }
        QVariant variantti = networkErrorPayload(vastaus, reply);
        emit virhe( reply->error(), selite, variantti);

        this->deleteLater();
        reply->deleteLater();
        return;
    } else {
        QByteArray luettu = reply->readAll();

        if( reply->header(QNetworkRequest::ContentTypeHeader).toString().startsWith("application/json") ) {
            vastaus_ = QJsonDocument::fromJson(luettu).toVariant();
        } else {
            vastaus_ = luettu;
        }        
        tarkistaPalautuminen(reply->request().url());
        otsakkeet_.clear();
        for( const auto& pari : reply->rawHeaderPairs() )
            otsakkeet_.insert(pari.first.toLower(), pari.second);
        emit vastaus( &vastaus_ );
        if( metodi() == KpKysely::POST) {
            QString location = QString::fromLatin1(reply->rawHeader("Location"));

            int lisattyid = location.mid( location.lastIndexOf('/') + 1 ).toInt();
            if(lisattyid)
                emit lisaysVastaus(vastaus_, lisattyid);
        }
    }

    this->deleteLater();
    reply->deleteLater();
}

bool PilviKysely::verkkovirheNaytetty__ = false;
QString PilviKysely::virhePalvelin__;
QString PilviKysely::virhePolku__;
quint64 PilviKysely::pyyntoLaskuri__ = 0;
quint64 PilviKysely::virheRaja__ = 0;

void PilviKysely::merkitseVirhe(const QUrl &url, bool samaPolku)
{
    verkkovirheNaytetty__ = true;
    virhePalvelin__ = url.host();
    virhePolku__ = samaPolku ? url.path() : QString();
    virheRaja__ = pyyntoLaskuri__;
}

void PilviKysely::tarkistaPalautuminen(const QUrl &url)
{
    if( !verkkovirheNaytetty__ || pyyntoNumero_ <= virheRaja__ || url.host() != virhePalvelin__
        || ( !virhePolku__.isEmpty() && url.path() != virhePolku__ ) )
        return;
    verkkovirheNaytetty__ = false;
    emit kp()->onni(tr("Yhteys palvelimeen palautui"), Kirjanpito::Onnistui);
}

bool PilviKysely::eiVerkkoyhteytta()
{
    // Epäonnistunut lataus yritetään uudelleen seuraavalla kerralla
    if( !QNetworkInformation::instance() )
        QNetworkInformation::loadBackendByFeatures(QNetworkInformation::Feature::Reachability);
    QNetworkInformation* info = QNetworkInformation::instance();
    return info && info->reachability() == QNetworkInformation::Reachability::Disconnected;
}

void PilviKysely::naytaVerkkovirhe(const QString &teksti, int tyyppi)
{
    static QString edellinen;
    static QDateTime edellinenAika;
    const QDateTime nyt = QDateTime::currentDateTime();
    if( teksti == edellinen && edellinenAika.isValid() && edellinenAika.secsTo(nyt) < 15 )
        return;
    edellinen = teksti;
    edellinenAika = nyt;
    emit kp()->onni(teksti, static_cast<Kirjanpito::Onni>(tyyppi));
}

void PilviKysely::verkkovirhe(QNetworkReply* reply, QNetworkReply::NetworkError koodi)
{
    uudelleenyritetaan_ = false;

    const int http = reply ? reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() : 0;
    const bool palvelinTilapaisesti = http == 502 || http == 503 || http == 504;
    const bool tilapainen = koodi == QNetworkReply::RemoteHostClosedError
                         || koodi == QNetworkReply::ConnectionRefusedError
                         || koodi == QNetworkReply::TemporaryNetworkFailureError
                         || koodi == QNetworkReply::NetworkSessionFailedError
                         || palvelinTilapaisesti;

    const bool idempotentRequest = metodi() == GET || metodi() == PUT || metodi() == PATCH || metodi() == DELETE;
    // Retrying a POST after the connection closes is unsafe: the server may
    // have committed the new voucher before the response was lost.
    if( tilapainen && idempotentRequest && !tiedostonLahetys_ && uudelleenyritysLaskuri_ < kMaxRetries ) {
        uudelleenyritetaan_ = true;
        ++uudelleenyritysLaskuri_;
        const int viiveMs = 500 * (1 << (uudelleenyritysLaskuri_ - 1));   // 500ms, 1000ms, 2000ms
        QTimer::singleShot(viiveMs, this, [this]() { kysy(viimeisinData_); });
        return;
    }

    kp()->odotusKursori(false);

    // Ensin: onko vika käyttäjän omassa verkossa eikä palvelimessa?
    const bool verkkotasonVirhe = koodi < QNetworkReply::ContentAccessDenied;
    const bool aikakatkaisu = koodi == QNetworkReply::OperationCanceledError || koodi == QNetworkReply::TimeoutError;
    // Merkitään myös silloin, kun toistuva ilmoitus jätetään näyttämättä
    if( reply && ( verkkotasonVirhe || ( palvelinTilapaisesti && naytaPalvelinvirheet_ ) ) )
        merkitseVirhe(reply->request().url(), aikakatkaisu || palvelinTilapaisesti);
    if( verkkotasonVirhe && eiVerkkoyhteytta() ) {
        naytaVerkkovirhe(tr("<b>Ei verkkoyhteyttä</b><br>Tietokoneesi ei ole yhteydessä internetiin. Tarkista verkkoyhteys ja yritä uudelleen."), Kirjanpito::Verkkovirhe);
        return;
    }

    if( koodi == QNetworkReply::ConnectionRefusedError || koodi == QNetworkReply::HostNotFoundError
        || ( palvelinTilapaisesti && naytaPalvelinvirheet_ ) )
        naytaVerkkovirhe(tr("<b>Palvelimeen ei saada yhteyttä</b><br>Palvelin on ehkä tilapäisesti poissa käytöstä"), Kirjanpito::Verkkovirhe);
    else if( koodi == QNetworkReply::RemoteHostClosedError)
        naytaVerkkovirhe(tr("<b>Yhteys katkesi</b><br>Syynä voi olla suuri samanaikaisten pyyntöjen määrä palvelimelle. <br>Yritä uudelleen hetken kuluttua."), Kirjanpito::Verkkovirhe);
    else if( aikakatkaisu )
        naytaVerkkovirhe(tr("<b>Palvelin ei vastannut ajoissa</b><br>Yritä uudelleen hetken kuluttua."), Kirjanpito::Verkkovirhe);
    else if( koodi == 8 || koodi == 9)
        naytaVerkkovirhe(tr("<b>Häiriö verkkoyhteydessä</b>"), Kirjanpito::Verkkovirhe);
    else if( verkkotasonVirhe )
        naytaVerkkovirhe(tr("<b>Verkkovirhe %1</b>").arg(koodi), Kirjanpito::Verkkovirhe);
    else if( !naytaPalvelinvirheet_ )
        ;
    else if( koodi == QNetworkReply::ContentAccessDenied)
        naytaVerkkovirhe(tr("<b>Oikeutesi eivät riitä tähän toimintoon</b>"), Kirjanpito::Stop);
    else if( koodi == QNetworkReply::InternalServerError || koodi == QNetworkReply::UnknownServerError)
        // 500 = virhe palvelimen käsittelyssä, ei "palvelu poissa käytöstä"
        naytaVerkkovirhe(tr("<b>Palvelinvirhe</b>"), Kirjanpito::Stop);
    else if( koodi == QNetworkReply::ProtocolInvalidOperationError)
        naytaVerkkovirhe(tr("<b>Virhe palvelimella</b>"), Kirjanpito::Stop);
}

QRegularExpression PilviKysely::turvaRe__ = QRegularExpression("[^A-Za-z0-9/.-]");
