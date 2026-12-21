#include "toimisto/webdialogit.h"
#include "tools/webzoomlukko.h"
#include "uusipilviikkuna.h"

#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"
#include "kieli/kielet.h"
#include "debugtrace.h"

#include <QWebEngineView>
#include <QWebEnginePage>
#include <QVBoxLayout>
#include <QUrlQuery>
#include <QWebEngineProfile>
#include <QWebEngineUrlRequestInterceptor>
#include <QWebEngineUrlRequestInfo>
#include <QWebEngineUrlSchemeHandler>
#include <QWebEngineUrlRequestJob>
#include <QPointer>
#include <QTimer>
#include <QDesktopServices>

namespace {

// Same "carry the bearer token / UI language as query params" pattern as
// toimisto/tilausikkuna.cpp -- QWebEngineView::load() can't set a custom
// Authorization header, and Accept-Language never matches the desktop
// app's actual current language.
QUrl withAuthAndLang(const QString &url)
{
    QUrl target(url);
    QUrlQuery query(target);
    query.removeQueryItem(QStringLiteral("token"));
    query.addQueryItem(QStringLiteral("token"), kp()->pilvi()->token());
    query.removeQueryItem(QStringLiteral("lang"));
    query.addQueryItem(QStringLiteral("lang"), Kielet::instanssi()->uiKieli());
    target.setQuery(query);
    return target;
}

// Kirjautumistunniste Authorization-otsakkeessa kaikkiin sivun pyyntöihin
// (myös sivun omat fetch-kutsut). ?token= säilyy vielä siirtymäajan, kunnes
// palvelin vahvistaa, ettei sivu enää tarvitse sitä osoitteessa.
class UusiPilviTokenInterceptor : public QWebEngineUrlRequestInterceptor
{
public:
    UusiPilviTokenInterceptor(const QString& token, const QUrl& palvelu, QObject* parent)
        : QWebEngineUrlRequestInterceptor(parent), token_(token.toUtf8()), palvelu_(palvelu) {}
    void interceptRequest(QWebEngineUrlRequestInfo& info) override
    {
        // Vain palvelun omille pyynnöille: muille sivustoille (esim. PRH:n
        // avoin rajapinta) tunniste vuotaisi, ja Authorization-otsake laukaisisi
        // CORS-esitarkistuksen, jonka PRH hylkää (403) -> Y-tunnushaku epäonnistui
        const QUrl kohde = info.requestUrl();
        if( kohde.scheme() != palvelu_.scheme() || kohde.host() != palvelu_.host()
            || kohde.port() != palvelu_.port() )
            return;
        if( !token_.isEmpty())
            info.setHttpHeader(QByteArrayLiteral("Authorization"), QByteArrayLiteral("Bearer ") + token_);
    }
private:
    QByteArray token_;
    QUrl palvelu_;
};

// Own tiny QWebEnginePage, not a reuse of toimisto's HubWebPage, for the
// same reason tilausikkuna.cpp gives: HubWebPage's "kitsas:" scheme handler
// treats the path as a cloud id to log into, which would misinterpret
// CLOSE_MENU as a login attempt.
// kitsas:-skeeman käsittelijä tämän ikkunan profiilille: jos
// kitsas:CLOSE_MENU-siirtymä päätyy lataukseksi asti (eikä
// acceptNavigationRequest ehtinyt käsitellä sitä), viesti välitetään silti.
class KitsasSkeemaKasittelija : public QWebEngineUrlSchemeHandler
{
public:
    KitsasSkeemaKasittelija(UusiPilviIkkuna* dialog, QObject* parent)
        : QWebEngineUrlSchemeHandler(parent), dialog_(dialog) {}

    void requestStarted(QWebEngineUrlRequestJob* job) override
    {
        const QUrl url = job->requestUrl();
        job->fail(QWebEngineUrlRequestJob::RequestAborted);
        debugTrace(QString("UusiPilviIkkuna scheme handler path=%1 query=%2").arg(url.path(), url.query()));
        if( url.path().compare(QStringLiteral("CLOSE_MENU"), Qt::CaseInsensitive) != 0 || !dialog_ )
            return;
        bool ok = false;
        const int cloudId = QUrlQuery(url).queryItemValue(QStringLiteral("id")).toInt(&ok);
        QPointer<UusiPilviIkkuna> dialog = dialog_;
        QTimer::singleShot(0, dialog, [dialog, ok, cloudId] {
            if( !dialog ) return;
            dialog->close();
            if( ok && cloudId > 0 )
                emit dialog->cloudCreated(cloudId);
        });
    }

private:
    QPointer<UusiPilviIkkuna> dialog_;
};

class UusiPilviWebPage : public QWebEnginePage
{
public:
    explicit UusiPilviWebPage(QWebEngineProfile *profile, QObject *parent, UusiPilviIkkuna *dialog)
        : QWebEnginePage(profile, parent), dialog_(dialog)
    {
    }

protected:
    WEBDIALOGIT_OVERRIDES

    bool acceptNavigationRequest(const QUrl &url, NavigationType type, bool isMainFrame) override
    {
        debugTrace(QString("UusiPilviIkkuna nav type=%1 main=%2 url=%3")
                   .arg(type).arg(isMainFrame).arg(url.toString(QUrl::RemoveQuery)) +
                   (url.scheme() == QStringLiteral("kitsas") ? " query=" + url.query() : QString()));
        if (url.scheme() == QStringLiteral("kitsas")
            && url.path().compare(QStringLiteral("CLOSE_MENU"), Qt::CaseInsensitive) == 0) {
            bool ok = false;
            const int cloudId = QUrlQuery(url).queryItemValue(QStringLiteral("id")).toInt(&ok);
            // Close this dialog *before* emitting -- a cloudCreated handler
            // closing/rejecting the parent wizard (see uusialkusivu.cpp)
            // would otherwise destroy this dialog (it's parented to the
            // wizard) out from under the rest of this method.
            dialog_->close();
            if (ok && cloudId > 0)
                emit dialog_->cloudCreated(cloudId);
            return false;
        }
        // Linkit (esim. käyttöehdot) avataan järjestelmän selaimeen,
        // jottei lomake vaihdu toiseen sivuun
        if (type == NavigationTypeLinkClicked && isMainFrame
            && (url.scheme() == QStringLiteral("https") || url.scheme() == QStringLiteral("http"))) {
            QDesktopServices::openUrl(url);
            return false;
        }
        return true;
    }

    // target="_blank" / window.open: väliaikainen sivu, jonka ensimmäinen
    // osoite avataan järjestelmän selaimeen
    QWebEnginePage* createWindow(WebWindowType) override
    {
        QWebEnginePage* valiaikainen = new QWebEnginePage(profile(), this);
        connect(valiaikainen, &QWebEnginePage::urlChanged, valiaikainen, [valiaikainen](const QUrl& url) {
            if (!url.isValid() || url.isEmpty() || url.scheme() == QStringLiteral("about"))
                return;
            QDesktopServices::openUrl(url);
            valiaikainen->deleteLater();
        });
        return valiaikainen;
    }

private:
    UusiPilviIkkuna *dialog_;
};

}

UusiPilviIkkuna::UusiPilviIkkuna(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Uusi kirjanpito pilveen"));
    // Sized to exactly match the rendered page's content box (measured
    // headlessly against the page as shipped) so the QWebEngineView never
    // shows a scrollbar in either direction; re-measure and update this if
    // the page's layout changes.
    // 640: "yritys jo toiminnassa" -rivi kasvatti sisällön 627 px:iin
    // (mitattu 778 px leveydellä kaikilla 10 kielellä, 2026-10-15)
    // 605: sisältö 589 px kaikilla kielillä; siirtokuukausi + toiminnassa
    // samassa laatikossa, muut valinnat 3. sarakkeessa (2026-10-24)
    resize(778, 605);

    view_ = new QWebEngineView(this);
    QWebEngineProfile* profile = new QWebEngineProfile(this);
    profile->setUrlRequestInterceptor(new UusiPilviTokenInterceptor(
        kp()->pilvi()->token(), QUrl(kp()->pilvi()->service(QStringLiteral("newbook"))), profile));
    profile->installUrlSchemeHandler("kitsas", new KitsasSkeemaKasittelija(this, profile));
    view_->setPage(new UusiPilviWebPage(profile, view_, this));
    lukitseZoom(view_);   // sivun vaihdon jälkeen: skripti kuuluu uudelle sivulle

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(view_);

    const QString palvelu = kp()->pilvi()->service(QStringLiteral("newbook"));
    debugTrace(QString("UusiPilviIkkuna open service='%1'").arg(palvelu));
    connect(view_, &QWebEngineView::loadFinished, this, [](bool ok) {
        debugTrace(QString("UusiPilviIkkuna loadFinished ok=%1").arg(ok));
    });
    connect(this, &QDialog::finished, this, [](int r) {
        debugTrace(QString("UusiPilviIkkuna finished result=%1").arg(r));
    });
    view_->load(withAuthAndLang(palvelu + QStringLiteral("/clouds/new-book")));
}
