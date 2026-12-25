
#include "hubwebpage.h"
#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"
#include "kieli/kielet.h"
#include "debugtrace.h"
#include "qaction.h"

#include <QDesktopServices>
#include <QDir>
#include <QStandardPaths>
#include <QWebEngineDownloadRequest>
#include <QWebEngineNewWindowRequest>
#include <QWebEngineProfile>
#include <QWebEngineUrlSchemeHandler>
#include <QWebEngineUrlRequestJob>
#include <QWebEngineView>
#include <QPointer>
#include <QWebEngineLoadingInfo>
#include <QTimer>
#include <QApplication>
#include <QUrlQuery>
#include <QMessageBox>

namespace {
// kitsas: on rekisteröity skeemaksi (main.cpp), joten Chromium ei enää anna
// sen siirtymiä acceptNavigationRequestille ilman käsittelijää -- konsolin
// kaksoisklikkaus päätyisi about:blank#blocked -sivulle. Käsittelijä välittää
// linkin näkyvälle konsolisivulle.
class HubKitsasKasittelija : public QWebEngineUrlSchemeHandler
{
public:
    using QWebEngineUrlSchemeHandler::QWebEngineUrlSchemeHandler;
    static QList<QPointer<HubWebPage>>& sivut() { static QList<QPointer<HubWebPage>> l; return l; }

    void requestStarted(QWebEngineUrlRequestJob* job) override
    {
        const QUrl url = job->requestUrl();
        job->fail(QWebEngineUrlRequestJob::RequestAborted);
        HubWebPage* kohde = nullptr;
        for( const QPointer<HubWebPage>& sivu : sivut() ) {
            if( !sivu ) continue;
            QWebEngineView* v = QWebEngineView::forPage(sivu);
            if( v && v->isVisible() ) { kohde = sivu; break; }
            if( !kohde ) kohde = sivu;
        }
        debugTrace(QString("HubWebPage scheme handler path=%1 page=%2").arg(url.path()).arg(kohde != nullptr));
        if( kohde ) {
            QPointer<HubWebPage> p(kohde);
            QTimer::singleShot(0, kohde, [p, url] { if(p) p->kasitteleKitsasLinkki(url); });
        }
    }
};
}


namespace {

QUrl withAuthToken(const QUrl& url)
{
    QUrl target(url);
    QUrlQuery query(target);
    query.removeQueryItem(QStringLiteral("token"));
    query.addQueryItem(QStringLiteral("token"), kp()->pilvi()->token());
    target.setQuery(query);
    return target;
}

bool isSameOrigin(const QUrl& left, const QUrl& right)
{
    const auto defaultPort = [](const QUrl& url) {
        return url.port(url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) == 0 ? 443 : 80);
    };
    return left.scheme().compare(right.scheme(), Qt::CaseInsensitive) == 0
        && left.host().compare(right.host(), Qt::CaseInsensitive) == 0
        && defaultPort(left) == defaultPort(right);
}

}

HubWebPage::HubWebPage(QObject *parent)
    : QWebEnginePage{parent}
{
    action(QWebEnginePage::SavePage)->setVisible(false);
    action(QWebEnginePage::Reload)->setVisible(false);
    action(QWebEnginePage::ViewSource)->setVisible(false);
    action(QWebEnginePage::Forward)->setText(tr("Seuraava sivu"));
    action(QWebEnginePage::Back)->setText(tr("Edellinen sivu"));
    action(QWebEnginePage::OpenLinkInNewTab)->setVisible(false);
    action(QWebEnginePage::OpenLinkInNewWindow)->setVisible(false);
    action(QWebEnginePage::CopyLinkToClipboard)->setVisible(false);
    action(QWebEnginePage::CopyImageUrlToClipboard)->setVisible(false);
    action(QWebEnginePage::CopyImageToClipboard)->setVisible(false);
    action(QWebEnginePage::Paste)->setText(tr("Liitä"));
    action(QWebEnginePage::PasteAndMatchStyle)->setVisible(false);
    action(QWebEnginePage::Copy)->setText(tr("Kopioi"));
    action(QWebEnginePage::Cut)->setText(tr("Leikkaa"));
    action(QWebEnginePage::SelectAll)->setVisible(false);
    action(QWebEnginePage::DownloadImageToDisk)->setVisible(false);
    action(QWebEnginePage::DownloadLinkToDisk)->setVisible(false);
    action(QWebEnginePage::Undo)->setText(tr("kumoa"));
    action(QWebEnginePage::Redo)->setText(tr("Tee uudelleen"));

    connect( this, &HubWebPage::newWindowRequested, this, &HubWebPage::openLinkInNewWindow);

    latausAjastin_ = new QTimer(this);
    latausAjastin_->setSingleShot(true);
    latausAjastin_->setInterval(0);   // konsoli lähettää latauksen vasta kaksoisklikkauksesta
    connect( latausAjastin_, &QTimer::timeout, this, [this] {
        const QString id = odottavaLataus_;
        odottavaLataus_.clear();
        if( !id.isEmpty())
            login(id, true);
    });
    connect( kp(), &Kirjanpito::tietokantaVaihtui, this, &HubWebPage::ilmoitaLadattu);
    HubKitsasKasittelija::sivut().append(this);
    if( !profile()->urlSchemeHandler("kitsas") )
        profile()->installUrlSchemeHandler("kitsas", new HubKitsasKasittelija(profile()));
    connect( profile(), &QWebEngineProfile::downloadRequested, this, &HubWebPage::downloadRequested);
    // Cloud pages (payroll, office console) change with every deployment: no disk
    // cache, otherwise an old page survives restarts and there is no way to
    // hard-reload it inside the app
    if( profile()->httpCacheType() == QWebEngineProfile::DiskHttpCache ) {
        profile()->clearHttpCache();
        profile()->setHttpCacheType(QWebEngineProfile::MemoryHttpCache);
    }

    // Jäljitys tyhjän konsolin selvittämiseen: latauksen tila ja sivun tekstin määrä
    connect( this, &QWebEnginePage::loadingChanged, this, [this](const QWebEngineLoadingInfo& info) {
        if( info.status() == QWebEngineLoadingInfo::LoadStartedStatus )
            return;
        debugTrace(QString("HubWebPage load status=%1 domain=%6 error=%2 %3 errorPage=%4 url=%5")
                   .arg(int(info.status())).arg(info.errorCode()).arg(info.errorString())
                   .arg(info.isErrorPage()).arg(info.url().toString(QUrl::RemoveQuery)).arg(int(info.errorDomain())));
        if( info.url().scheme() == QLatin1String("qrc") )
            return;
        QTimer::singleShot(3000, this, [this] {
            runJavaScript(QStringLiteral("(document.body?document.body.innerText.length:-1)+'|'+(document.body?document.body.innerHTML.length:-1)+'|'+document.title"),
                          [](const QVariant& v) { debugTrace("HubWebPage content " + v.toString()); });
        });
    });
}


void HubWebPage::kasitteleKitsasLinkki(const QUrl &url)
{
    const QString path = url.path();
    if(path.startsWith("load:")) {
        // Konsolin listan yksi klikkaus: vaihda kirjanpito, pysy konsolissa.
        // kitsas:cancel-load peruu vielä odottavan latauksen (vanha konsoli:
        // yksi klikkaus lähetti latauksen, kaksoisklikkaus perui sen).
        odottavaLataus_ = path.mid(5);
        latausAjastin_->start();
    } else if(path == QLatin1String("cancel-load")) {
        latausAjastin_->stop();
        odottavaLataus_.clear();
    } else if(path.endsWith(":vat") || path.endsWith(":payroll")) {
        // kitsas:<id>:vat / :payroll -- avaa kirjanpito suoraan ALV- tai
        // palkkailmoitussivulle (konsolin "本月未完成"-luettelo)
        const int kaksoispiste = path.lastIndexOf(':');
        qApp->setProperty("kohdeSivu", path.mid(kaksoispiste + 1));
        login(path.left(kaksoispiste));
    } else if(path == QLatin1String("reload")) {
        emit uudelleenlatausPyynto();
    } else if(path.startsWith(QLatin1String("tosite:"))) {
        // Palkkakonsolin (esim. kertymätäsmäytys) linkki: avaa tosite
        const int id = path.mid(7).toInt();
        if( id > 0 )
            emit tositeLinkki(id);
    } else if(path.startsWith("SU-")) {
        supportLogin(path.mid(3));
    } else {
        login(path);
    }
}

void HubWebPage::supportLogin(const QString &cloudId)
{
    KpKysely* kysymys = kp()->pilvi()->loginKysely(
        QString("/auth/support/%1").arg(cloudId));
    connect( kysymys, &KpKysely::vastaus, this, [] (QVariant* vastaus) { kp()->pilvi()->alustaPilvi(vastaus, false); });
    connect( kysymys, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
        QMessageBox::critical(nullptr, QObject::tr("Kirjautuminen epäonnistui"), QString("%1 %2").arg(koodi).arg(selitys));
    });
    kysymys->kysy();
}

void HubWebPage::login(const QString &cloudId, bool pysyKonsolissa)
{
    KpKysely* kysymys = kp()->pilvi()->loginKysely(
        QString("/auth/%1").arg(cloudId));
    connect( kysymys, &KpKysely::vastaus, this, [this, pysyKonsolissa] (QVariant* vastaus) {
        if( pysyKonsolissa ) {
            // Pääikkuna ei siirry aloitussivulle tämän vaihdon jälkeen
            qApp->setProperty("pysyKonsolissa", true);
            emit kirjanpitoLadataanKonsolissa();
            kp()->pilvi()->alustaPilvi(vastaus, false);
        } else {
            kp()->pilvi()->alustaPilvi(vastaus, false);
            emit kirjanpitoVaihdettu();
        }
    });
    connect( kysymys, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
        QMessageBox::critical(nullptr, QObject::tr("Kirjautuminen epäonnistui"), QString("%1 %2").arg(koodi).arg(selitys));
    });
    kysymys->kysy();
}

bool HubWebPage::acceptNavigationRequest(const QUrl &url, NavigationType type, bool isMainFrame)
{
    debugTrace(QString("HubWebPage nav type=%1 main=%2 url=%3").arg(type).arg(isMainFrame).arg(url.toString(QUrl::RemoveQuery)));
    // Konsolin sisäiset siirtymät (esim. kirjanpidon vaihdon jälkeen
    // palkkanäkymään) eivät kanna alkuperäisen latauksen "lang"-parametria,
    // jolloin palvelin palaa kirjanpidon oletuskieleen. Lisätään käyttäjän
    // käyttöliittymäkieli saman palvelimen sivuille, joilta se puuttuu.
    if( isMainFrame
        && (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https"))
        && type != QWebEnginePage::NavigationTypeFormSubmitted
        && type != QWebEnginePage::NavigationTypeBackForward
        && type != QWebEnginePage::NavigationTypeReload
        && this->url().isValid() && !this->url().isLocalFile()
        && this->url().scheme() != QLatin1String("qrc")
        && isSameOrigin(url, this->url()) ) {
        QUrlQuery query(url);
        if( !query.hasQueryItem(QStringLiteral("lang")) ) {
            query.addQueryItem(QStringLiteral("lang"), Kielet::instanssi()->uiKieli());
            QUrl kielella(url);
            kielella.setQuery(query);
            QMetaObject::invokeMethod(this, [this, kielella] { load(kielella); }, Qt::QueuedConnection);
            return false;
        }
    }

    if( url.scheme() == "kitsas") {
        kasitteleKitsasLinkki(url);
        return false;
    } else if(url.scheme() == "office") {
        emit toimistoLinkki(url.path());
        return false;
    } else if( type == QWebEnginePage::NavigationTypeBackForward) {
        return url.scheme() == "http" || url.scheme() == "https";
    } else {
        return true;
    }
}

void HubWebPage::javaScriptConsoleMessage(JavaScriptConsoleMessageLevel level, const QString &message,
                                          int lineNumber, const QString &sourceID)
{
    // Konsolisivun JS-virheet jäljityslokiin (tyhjän sivun selvittäminen).
    // Osoitteesta poistetaan kysely, jottei tunniste päädy lokiin.
    if( level == ErrorMessageLevel || level == WarningMessageLevel )
        debugTrace(QString("HubWebPage js %1 %2:%3 %4")
                   .arg(level == ErrorMessageLevel ? "error" : "warning",
                        QUrl(sourceID).toString(QUrl::RemoveQuery)).arg(lineNumber).arg(message));
}

void HubWebPage::openLinkInNewWindow(QWebEngineNewWindowRequest &request)
{
    if( request.destination() == QWebEngineNewWindowRequest::InNewWindow || request.destination() == QWebEngineNewWindowRequest::InNewTab) {
        // Payroll payslips use target=_blank. The external browser has no
        // QWebEngine session or Authorization header, so carry the signed-in
        // cloud token in same-origin URLs just as the embedded console does.
        // Never add credentials to a third-party link.
        const QUrl target = request.requestedUrl();
        QDesktopServices::openUrl(isSameOrigin(target, url()) ? withAuthToken(target) : target);
    }
}

void HubWebPage::downloadRequested(QWebEngineDownloadRequest *download)
{
    if( !download ) return;

    // Downloads triggered from JS (blob: URLs, direct navigation to a
    // Content-Disposition: attachment response) don't always arrive with a
    // usable target directory/filename pre-filled -- fill in sane defaults
    // so the download can't silently fail with nothing visible to the user.
    if( download->downloadDirectory().isEmpty() ) {
        const QString downloadsDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        download->setDownloadDirectory(downloadsDir.isEmpty() ? QDir::homePath() : downloadsDir);
    }
    if( download->downloadFileName().trimmed().isEmpty() ) {
        download->setDownloadFileName(tr("lataus.pdf"));
    }

    connect( download, &QWebEngineDownloadRequest::isFinishedChanged, this, &HubWebPage::downloadFinished);
    download->accept();
}

void HubWebPage::downloadFinished()
{
    const QWebEngineDownloadRequest* download = qobject_cast<QWebEngineDownloadRequest*>(sender());
    if( !download || !download->isFinished() ) return;

    if( download->state() == QWebEngineDownloadRequest::DownloadCompleted ) {
        emit kp()->onni( tr("%1 ladattu").arg(download->downloadFileName()), Kirjanpito::Onni::Ladattu );
    } else {
        emit kp()->onni( tr("Latauksen %1 vastaanotto epäonnistui").arg(download->downloadFileName()), Kirjanpito::Onni::Verkkovirhe );
    }
}




void HubWebPage::ilmoitaLadattu()
{
    // Kerrotaan konsolille todella ladattu kirjanpito tapahtumana.
    // Vain saman palvelimen sivulle, ei vieraalle sivulle.
    const QUrl palvelin(kp()->pilvi()->service(QStringLiteral("system")).isEmpty()
                        ? kp()->pilvi()->service(QStringLiteral("vero"))
                        : kp()->pilvi()->service(QStringLiteral("system")));
    if( !url().isValid() || palvelin.isEmpty() || !isSameOrigin(url(), palvelin) )
        return;
    const int id = kp()->pilvi()->pilvi().id();
    if( id <= 0 )
        return;
    // Konsoli käyttää omaa kirjautumistaan, joten tokenia ei välitetä
    runJavaScript(QStringLiteral(
        "window.dispatchEvent(new CustomEvent('autobook-book-loaded',"
        "{detail:{cloudId:%1}}));").arg(id));
}
