#include "hubtoimistosivu.h"
#include "tools/webzoomlukko.h"

#include <QWebEngineView>
#include <QHBoxLayout>
#include <QUrlQuery>

#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"
#include "hubwebpage.h"
#include "kieli/kielet.h"
#include <QtGlobal>
#include <QApplication>
#include <QDesktopServices>
#include <QTimer>

namespace {

// The admin/majava consoles are plain server-rendered pages navigated to
// directly (QWebEngineView::load), which can't carry a custom Authorization
// header the way KpKysely's API calls do. Both blueprints accept the same
// bearer token via a "token" query parameter instead (see majava.py's
// _apply_query_token_authorization) specifically for this case, so it has to
// be appended here or every load 401s regardless of the user's real rights.
//
// Language is the same story: the console is a separate server-rendered
// page with its own gettext-style i18n (firm_console.py's
// _firm_console_language()), entirely independent of the Qt client's
// Kielet/.qm translator. Without a "lang" query parameter it defaults to
// English (or Accept-Language, which the embedded QWebEngineView never
// sets to match the app), so the console silently stops following language
// switches the rest of the app already reflects.
QUrl withAuthToken(const QString& url)
{
    QUrl target(url);
    QUrlQuery query(target);
    query.removeQueryItem(QStringLiteral("token"));
    query.addQueryItem(QStringLiteral("token"), kp()->pilvi()->token());
    query.removeQueryItem(QStringLiteral("lang"));
    query.addQueryItem(QStringLiteral("lang"), Kielet::instanssi()->uiKieli());
    // Konsoli käyttää kitsas:-linkkejä (kirjanpidon vaihto) vain, kun se
    // tietää olevansa työpöytäsovelluksessa
    if( !query.hasQueryItem(QStringLiteral("client")) )
        query.addQueryItem(QStringLiteral("client"), QStringLiteral("desktop"));
    target.setQuery(query);
    return target;
}

// Payroll's own API layer enforces the "Pk" right on every read/write
// (see enforce_write_right("Pk") in cloud/routes/palkat_api.py), independently
// of which URL loaded the console shell -- so unlike admin/majava (whose
// availability is itself permission-gated by the server, hence looked up by
// name), the payroll URL doesn't need a server round trip: it's always
// "<cloud base>/payroll", so it's built directly from the base URL the
// client already has.
// Supervalvojalle palvelin ei anna admin/majava-osoitetta, kun ladattu
// kirjanpito ei ole tilitoimiston -- konsoli jäi latausanimaatioon. Johdetaan
// osoite saman palvelimen järjestelmäkonsolista; palvelin päättää oikeudet.
QString konsoliVaraosoite(const QString& polku)
{
    if( kp()->pilvi()->service(QStringLiteral("system")).isEmpty() )
        return QString();
    QUrl perus(kp()->pilvi()->service(QStringLiteral("system")));
    perus.setPath(polku);
    perus.setQuery(QString());
    return perus.toString();
}

QString urlFor(HubToimistoSivu::Jarjestelma jarjestelma)
{
    switch( jarjestelma ) {
    case HubToimistoSivu::SYSTEM:
        // Only returned in /auth services for e-mails listed in the
        // Firestore system_admins/config document (firm management console).
        return kp()->pilvi()->service(QStringLiteral("system"));
    case HubToimistoSivu::MAJAVA: {
        const QString url = kp()->pilvi()->service(QStringLiteral("majava"));
        return url.isEmpty() ? konsoliVaraosoite(QStringLiteral("/majava")) : url;
    }
    case HubToimistoSivu::SALARY: {
        const QString base = kp()->pilvi()->service(QStringLiteral("vero"));
        return base.isEmpty() ? QString() : base + QStringLiteral("/payroll");
    }
    case HubToimistoSivu::ADMIN:
    default: {
        const QString url = kp()->pilvi()->service(QStringLiteral("admin"));
        return url.isEmpty() ? konsoliVaraosoite(QStringLiteral("/admin")) : url;
    }
    }
}

}

HubToimistoSivu::HubToimistoSivu(QWidget* parent, Jarjestelma jarjestelma)
    :  KitupiikkiSivu(parent),
    jarjestelma_(jarjestelma)
{

}



void HubToimistoSivu::siirrySivulle()
{    
    if( qApp->property("noweb").toBool()) {
        QString url = urlFor(jarjestelma_);
        url.replace("client=desktop","client=web");
        QDesktopServices::openUrl(url);
    } else if( !view_ ) {
        alusta();
        naytaSivu();
    } else if( view_->url().isEmpty() ||
               view_->url().scheme() == QLatin1String("qrc") ||
               ladattuAvain_ != latausAvain() ||
               lataaUudelleen_ ||
               poistuttuKotisivulta() ) {
        lataaUudelleen_ = false;
        // Ladataan vain, jos sivua ei vielä ole tai kirjanpito/kieli vaihtui;
        // muuten näytetään jo ladattu konsoli sellaisenaan ilman välkkymistä
        naytaSivu();
    }
}

bool HubToimistoSivu::poistuttuKotisivulta() const
{
    // Konsolin linkki (esim. kirjanpidon palkkakuvake) voi viedä näkymän toiselle
    // sivulle (/salary...). Sivupalkin painike palauttaa aina konsolin
    // etusivulle, muuten käyttäjä jäisi jumiin vieraalle sivulle.
    if( !view_ )
        return false;
    const QUrl koti(urlFor(jarjestelma_));
    const QUrl nyt = view_->url();
    if( koti.isEmpty() || nyt.isEmpty() || nyt.scheme() == QLatin1String("qrc") )
        return false;
    return nyt.host() != koti.host() || nyt.path() != koti.path();
}

QString HubToimistoSivu::latausAvain() const
{
    // Kaikki konsolit riippuvat ladatusta kirjanpidosta: palkat sen tokenista,
    // toimisto- ja valtuutuskonsoli toimivat ladatun tilitoimiston puolesta
    // (palvelin a5547c8c), järjestelmäkonsoli näyttää ladatun kirjanpidon.
    // Ladataan siis uudelleen kirjanpidon tai kielen vaihtuessa -- muuten
    // näkyisi edellisen kirjanpidon tiedot.
    const QString kieli = Kielet::instanssi()->uiKieli();
    const int pilvi = kp()->pilvi() ? kp()->pilvi()->pilvi().id() : 0;
    return QStringLiteral("%1|%2").arg(pilvi).arg(kieli);
}

void HubToimistoSivu::alustaSivu()
{
    if( view_ && pysyKonsolissa_ ) {
        // Kirjautumissignaaleja voi tulla useampi; ei ladata konsolia
        // uudelleen ennen kuin aikakatkaisu nollaa lipun
        ladattuAvain_ = latausAvain();
        return;
    }
    if( view_) {
        // Jo ladattua sivua ei tyhjennetä, jos sen avain (kieli; palkoilla myös
        // kirjanpito) ei muuttunut. Palkkanäkymä tyhjennetään kirjanpidon
        // vaihtuessa, jolloin seuraava siirtyminen lataa sen uudella tokenilla.
        if( !view_->url().isEmpty() &&
            view_->url().scheme() != QLatin1String("qrc") &&
            ladattuAvain_ == latausAvain())
            return;
        if( isVisible()) {
            naytaSivu();        // näkyvissä: uuden kirjanpidon palkat heti
            return;
        }
        view_->load(QUrl("qrc:/loading.html"));
        if( jarjestelma_ == MAJAVA ) {
            const QString url = urlFor(jarjestelma_);
            if(!url.isEmpty()) view_->load(withAuthToken(url));
            else view_->setHtml(QStringLiteral("<html><body style='font-family:Segoe UI,sans-serif;color:#555;padding:40px'>%1</body></html>").arg(HubToimistoSivu::tr("Tätä sivua ei voi avata ladatulla kirjanpidolla. Lataa tilitoimiston kirjanpito.")));
        }
    }
}

void HubToimistoSivu::naytaSivu()
{
    ladattuAvain_ = latausAvain();
    view_->load(QUrl("qrc:/loading.html"));
    QString url = urlFor(jarjestelma_);
    // Konsolin linkki kitsas:<id>:payroll avaa palkkojen sähköisen ilmoituksen
    if( jarjestelma_ == SALARY && !url.isEmpty()
        && !qApp->property("palkkaSivu").toString().isEmpty() ) {
        QUrl u(url);
        QUrlQuery q(u);
        q.addQueryItem(QStringLiteral("page"), qApp->property("palkkaSivu").toString());
        u.setQuery(q);
        url = u.toString();
        qApp->setProperty("palkkaSivu", QVariant());
    }
    if( !url.isEmpty()) view_->load(withAuthToken(url));
    else view_->setHtml(QStringLiteral("<html><body style='font-family:Segoe UI,sans-serif;color:#555;padding:40px'>%1</body></html>").arg(HubToimistoSivu::tr("Tätä sivua ei voi avata ladatulla kirjanpidolla. Lataa tilitoimiston kirjanpito.")));
}

bool HubToimistoSivu::sivuLadattu() const
{
    return view_ && !view_->url().isEmpty()
        && view_->url().scheme().startsWith(QLatin1String("http"));
}

void HubToimistoSivu::kysyTallentamatta(const std::function<void(bool)>& vastaus)
{
    if( !sivuLadattu() ) {
        vastaus(false);
        return;
    }
    // Myös saman palvelimen kehykset; vieraan kehyksen lukeminen heittää virheen
    view_->page()->runJavaScript(QStringLiteral(
        "(function tarkista(w){"
        "try{if(typeof w.autobookHasUnsaved==='function'&&w.autobookHasUnsaved()===true)return true;}catch(e){}"
        "for(var i=0;i<w.frames.length;i++){try{if(tarkista(w.frames[i]))return true;}catch(e){}}"
        "return false;})(window)"),
        [vastaus](const QVariant& tulos) {
            // Skripti palauttaa aina totuusarvon; tyhjä tulos = tarkistus ei onnistunut,
            // jolloin ei vastata ja sulkeminen kysyy aikakatkaisun jälkeen
            if( tulos.isValid()) vastaus(tulos.toBool());
        });
}

void HubToimistoSivu::alusta()
{
    HubWebPage* webPage = new HubWebPage(this);
    view_ = new QWebEngineView(webPage, this);
    lukitseZoom(view_);

    QHBoxLayout* layout = new QHBoxLayout;
    layout->addWidget(view_);
    setLayout(layout);

    view_->load(QUrl("qrc:/loading.html"));
    connect( kp()->pilvi(), &PilviModel::kirjauduttu, this, &HubToimistoSivu::alustaSivu);

    // Listan yksi klikkaus lataa kirjanpidon konsolin taustalla: näkyvää
    // konsolia ei ladata uudelleen uuden kirjanpidon takia
    connect( webPage, &HubWebPage::kirjanpitoLadataanKonsolissa, this, [this] {
        pysyKonsolissa_ = true;
        QTimer::singleShot(5000, this, [this] { pysyKonsolissa_ = false; });
    });

    if( jarjestelma_ == MAJAVA ) {
        connect( webPage, &HubWebPage::toimistoLinkki, this, &HubToimistoSivu::toimistoLinkki);
    }
    connect( webPage, &HubWebPage::tositeLinkki, this, &HubToimistoSivu::tositeLinkki);
    if( jarjestelma_ == SYSTEM ) {
        // Konsoli siirtyy kirjanpidon vaihdon jälkeen omassa näkymässään
        // palkkasivulle. Vaihto vie aloitussivulle, ja konsoli ladataan
        // alusta seuraavalla käynnillä, ettei palkkasivu jää näkyviin.
        connect( webPage, &HubWebPage::kirjanpitoVaihdettu, this, [this] {
            lataaUudelleen_ = true;
            emit aloitusPyynto();
        });
    }
}

void HubToimistoSivu::naytaToimisto(const QString &id)
{    
    view_->load(QUrl("qrc:/loading.html"));
    const QString url = kp()->pilvi()->service("admin");
    if( !url.isEmpty()) {
        QUrl target = withAuthToken(url);
        QUrlQuery query(target);
        query.addQueryItem(QStringLiteral("office"), id);
        target.setQuery(query);
        view_->load(target);
    }
}


