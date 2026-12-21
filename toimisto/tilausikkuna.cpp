#include "toimisto/webdialogit.h"
#include "tools/webzoomlukko.h"
#include "tilausikkuna.h"
#include <QTimer>

#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"
#include "kieli/kielet.h"
#include "versio.h"

#include <QWebEngineView>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineUrlRequestInterceptor>
#include <QWebEngineUrlRequestInfo>
#include <QWebEngineUrlSchemeHandler>
#include <QWebEngineUrlRequestJob>
#include <QVBoxLayout>
#include <QScreen>
#include <QPointer>
#include <QApplication>
#include <QUrlQuery>
#include <QDebug>
#include <algorithm>

namespace {

// Same "carry the bearer token / UI language as query params" pattern
// toimisto/hubtoimistosivu.cpp uses for majava/admin -- QWebEngineView::load()
// can't set a custom Authorization header, and Accept-Language never
// matches the desktop app's actual current language.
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

QString subscriptionUrl()
{
    QString url = kp()->pilvi()->service(QStringLiteral("subscription"));
    if (url.trimmed().isEmpty()) {
        url = QStringLiteral(KITSAS_API) + QStringLiteral("/subscription-ui");
    }
    return url;
}

class TilausHeaderInterceptor : public QWebEngineUrlRequestInterceptor
{
public:
    TilausHeaderInterceptor(const QString& token, const QString& bookId, const QList<QUrl>& palvelut,
                            QObject* parent = nullptr)
        : QWebEngineUrlRequestInterceptor(parent),
          token_(token.toUtf8()),
          bookId_(bookId.toUtf8()),
          palvelut_(palvelut)
    {
    }

    void interceptRequest(QWebEngineUrlRequestInfo& info) override
    {
        // Tunnisteet vain omien palveluiden pyynnöille: ei vuodeta muille
        // sivustoille, eikä CORS-esitarkistus kaada sivun ulkoisia hakuja
        const QUrl kohde = info.requestUrl();
        const bool oma = std::any_of(palvelut_.cbegin(), palvelut_.cend(), [&kohde](const QUrl& p) {
            return !p.host().isEmpty() && kohde.scheme() == p.scheme()
                && kohde.host() == p.host() && kohde.port() == p.port();
        });
        if( !oma )
            return;
        if( !token_.isEmpty() ) {
            info.setHttpHeader(QByteArrayLiteral("Authorization"), QByteArrayLiteral("Bearer ") + token_);
        }
        if( !bookId_.isEmpty() ) {
            info.setHttpHeader(QByteArrayLiteral("X-Book-Id"), bookId_);
        }
    }

private:
    QByteArray token_;
    QByteArray bookId_;
    QList<QUrl> palvelut_;
};

// Deliberately its own tiny QWebEnginePage, not a reuse of toimisto's
// HubWebPage -- HubWebPage's "kitsas:" scheme handler treats the path as a
// cloud id to log into, which would misinterpret CLOSE_MENU as a login
// attempt. This page only ever needs to close itself.
class TilausWebPage : public QWebEnginePage
{
public:
    explicit TilausWebPage(QWebEngineProfile *profile, QObject *parent, QDialog *dialog)
        : QWebEnginePage(profile, parent), dialog_(dialog)
    {
    }

protected:
    WEBDIALOGIT_OVERRIDES

    void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel taso, const QString &viesti,
                                  int rivi, const QString &lahde) override
    {
        qInfo() << "TilausIkkuna js" << taso << viesti << lahde << rivi;
    }

    bool acceptNavigationRequest(const QUrl &url, NavigationType /*type*/, bool /*isMainFrame*/) override
    {
        if (url.scheme() == QStringLiteral("kitsas")
            && url.path().compare(QStringLiteral("CLOSE_MENU"), Qt::CaseInsensitive) == 0) {
            dialog_->close();
            return false;
        }
        return true;
    }

private:
    QDialog *dialog_;
};

}

namespace {
// kitsas:CLOSE_MENU rekisteröidyllä skeemalla (main.cpp): ilman käsittelijää
// Chromium estäisi siirtymän eikä ikkuna sulkeutuisi
class TilausKitsasKasittelija : public QWebEngineUrlSchemeHandler
{
public:
    TilausKitsasKasittelija(QDialog* dialog, QObject* parent) : QWebEngineUrlSchemeHandler(parent), dialog_(dialog) {}
    void requestStarted(QWebEngineUrlRequestJob* job) override
    {
        const QUrl url = job->requestUrl();
        job->fail(QWebEngineUrlRequestJob::RequestAborted);
        if( dialog_ && url.path().compare(QStringLiteral("CLOSE_MENU"), Qt::CaseInsensitive) == 0 ) {
            QPointer<QDialog> d = dialog_;
            QTimer::singleShot(0, d, [d] { if(d) d->close(); });
        }
    }
private:
    QPointer<QDialog> dialog_;
};
}

void TilausIkkuna::avaa(QWidget *parent)
{
    // Vain yksi Tilaukseni-ikkuna kerrallaan, ja se on modaalinen:
    // pääikkunaan pääsee vasta, kun tämä suljetaan
    static QPointer<TilausIkkuna> auki;
    if( auki ) {
        auki->raise();
        auki->activateWindow();
        return;
    }
    if( !parent )
        parent = QApplication::activeWindow();
    auki = new TilausIkkuna(parent);
    auki->setAttribute(Qt::WA_DeleteOnClose);
    auki->setWindowModality(Qt::ApplicationModal);
    auki->show();
}

TilausIkkuna::TilausIkkuna(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Tilaukseni"));
    // Content-sized popup, not a full window -- the page itself is a
    // narrow ~300px card plus padding. 460 was too short once the topbar
    // was removed and its content (AI top-up, tier/period selectors,
    // preview, terms, submit) started needing a scrollbar to fit.
    // Wider than the original 360 so the explanatory paragraphs wrap into
    // fewer lines; the height is fitted to the page after load (below) so
    // neither scrollbar is ever needed.
    resize(1040, 620);

    view_ = new QWebEngineView(this);
    QWebEngineProfile* profile = new QWebEngineProfile(this);
    profile->setUrlRequestInterceptor(new TilausHeaderInterceptor(
                                           kp()->pilvi()->token(),
                                           kp()->pilvi()->pilvi().bookId(),
                                           // Tilaussivu voi kutsua myös pilven pääosoitetta
                                           QList<QUrl>{ QUrl(subscriptionUrl()),
                                                        QUrl(PilviModel::pilviLoginOsoite()),
                                                        QUrl(QStringLiteral(KITSAS_API)) },
                                           profile));
    profile->installUrlSchemeHandler("kitsas", new TilausKitsasKasittelija(this, profile));
    view_->setPage(new TilausWebPage(profile, view_, this));
    lukitseZoom(view_);   // sivun vaihdon jälkeen: skripti kuuluu uudelle sivulle

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(view_);

    const QUrl url = withAuthAndLang(subscriptionUrl());
    qInfo() << "TilausIkkuna loading" << url.toString(QUrl::RemovePassword | QUrl::RemoveQuery);

    connect(view_, &QWebEngineView::loadStarted, this, [] { qInfo() << "TilausIkkuna loadStarted"; });
    connect(view_->page(), &QWebEnginePage::renderProcessTerminated, this,
            [](QWebEnginePage::RenderProcessTerminationStatus tila, int koodi) {
                qWarning() << "TilausIkkuna render process terminated" << tila << koodi;
            });
    // Vahtikoira: jos sivu ei ole valmis 15 s kuluttua (WebEngine jumissa,
    // ikkuna jäisi tyhjäksi), ladataan kerran uudelleen
    QTimer::singleShot(15000, this, [this, url] {
        if (!valmis_) {
            qWarning() << "TilausIkkuna load timeout, reloading";
            view_->load(url);
        }
    });
    connect(view_, &QWebEngineView::loadFinished, this, [this, url](bool ok) {
        qInfo() << "TilausIkkuna loadFinished" << ok;
        valmis_ = true;
        if (!ok) {
            qWarning() << "TilausIkkuna load failed" << url.toString(QUrl::RemovePassword | QUrl::RemoveQuery);
            view_->setHtml(QStringLiteral("<html><body style=\"font-family:sans-serif;padding:24px;\">"
                                          "<h3>%1</h3><p>%2</p></body></html>")
                          .arg(tr("Tilauksen lataaminen epäonnistui"),
                               tr("Yritä hetken kuluttua uudelleen.")));
            return;
        }
        // No horizontal scrollbar; let the card use the full width, then grow
        // the dialog to the content height (capped to the screen). The
        // vertical scrollbar stays, so content taller than the cap is still
        // reachable.
        view_->page()->runJavaScript(QStringLiteral(
            "(function(){var s=document.createElement('style');"
            "s.textContent='html,body{overflow-x:hidden!important;}"
            "body>*{max-width:none!important;}';"
            "document.head.appendChild(s);"
            "return Math.ceil(document.documentElement.scrollHeight);})()"),
            [this](const QVariant &result) {
                const int sisalto = result.toInt();
                if (sisalto <= 0)
                    return;
                int maksimi = 900;
                if (QScreen *naytto = screen())
                    maksimi = naytto->availableGeometry().height() - 60;
                resize(width(), qMin(sisalto, maksimi));
            });
    });

    view_->load(url);
}
