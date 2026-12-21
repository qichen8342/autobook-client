#include "aiavustaja.h"

#include <QWebEngineView>
#include <QWebEnginePage>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebChannel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrlQuery>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScreen>
#include <QGuiApplication>
#include <QCloseEvent>
#include <QFile>
#include <QFileDialog>
#include <QStandardPaths>
#include <QDesktopServices>
#include <QBuffer>
#include <QPixmap>
#include <QDir>
#include <QTimer>
#include <QCursor>
#include <QWindow>
#include <QApplication>
#include <QFontInfo>

#include "db/kirjanpito.h"
#include "db/asetusmodel.h"
#include "pilvi/pilvimodel.h"
#include "kieli/kielet.h"
#include "debugtrace.h"
#include "tools/ohjeikkuna.h"

namespace {

// Kehyksetön ikkuna: Alt+F4 vain piilottaa, kuten Electron-versiossa
class AvustajaNakyma : public QWebEngineView
{
public:
    std::function<void()> suljettaessa;
protected:
    void closeEvent(QCloseEvent* event) override {
        event->ignore();
        if( suljettaessa ) suljettaessa();
    }
};

QString lueTiedosto(const QString& polku)
{
    QFile tiedosto(polku);
    if( !tiedosto.open(QIODevice::ReadOnly) )
        return QString();
    return QString::fromUtf8(tiedosto.readAll());
}

QVariantMap jsonMap(const QByteArray& data, bool* ok = nullptr)
{
    QJsonParseError virhe;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &virhe);
    if( ok ) *ok = virhe.error == QJsonParseError::NoError && doc.isObject();
    return doc.object().toVariantMap();
}

constexpr int KEHOTTEEN_VOIMASSAOLO_S = 10 * 60;
constexpr int HISTORIAN_PITUUS = 12;
// Paneelin keskustelun perusfonttikoko sivulla (panel.html: .log 14px).
// Sivu skaalataan niin, että tämä vastaa sovelluksen käyttöliittymäfonttia.
constexpr double PANEELIN_SIVUFONTTI_PX = 14.0;
// Paneelin koko sivun pikseleinä ennen skaalausta
constexpr int PANEELIN_LEVEYS = 520;
constexpr int PANEELIN_KORKEUS = 780;

double paneelinSkaala()
{
    // 1.3: teksti ja paneelin leveys noin 1,3-kertaisiksi (pieni teksti oli
    // vaikeasti luettavaa); ikkuna rajataan edelleen näytön kokoon
    const double fonttiPx = QFontInfo(QApplication::font()).pixelSize();
    return qBound(1.1, 1.3 * fonttiPx / PANEELIN_SIVUFONTTI_PX, 2.1);
}

QVariantList viimeiset(const QVariantList& lista, int lkm)
{
    return lista.mid(qMax(0, int(lista.count()) - lkm));
}

}

AiAvustaja::AiAvustaja(QWidget *paaikkuna)
    : QObject(paaikkuna),
      paaikkuna_(paaikkuna),
      verkko_(new QNetworkAccessManager(this))
{
    if( qEnvironmentVariableIsSet("AUTOBOOK_AVUSTAJA_TESTI") ) {
        connect(kp()->pilvi(), &PilviModel::kirjauduttu, this, [this] {
            QTimer::singleShot(4000, this, [this] {
                asetaKieli(Kielet::instanssi() ? Kielet::instanssi()->uiKieli() : QStringLiteral("fi"));
                vaihda();
            });
        });
    }
}

AiAvustaja::~AiAvustaja()
{
    delete pallo_;
    delete paneeli_;
}

// ---- Ohjauskomennot -------------------------------------------------------

void AiAvustaja::nayta()
{
    luoIkkunat();
    if( paneeli_->isVisible() )
        return;
    pallo_->show();
}

void AiAvustaja::piilota()
{
    if( paneeli_ ) paneeli_->hide();
    if( pallo_ ) pallo_->hide();
}

void AiAvustaja::vaihda()
{
    luoIkkunat();
    if( paneeli_->isVisible() ) {
        paneeli_->hide();
        pallo_->show();
    } else {
        paneeli_->show();
        paneeli_->raise();
        paneeli_->activateWindow();
        pallo_->hide();
    }
}

void AiAvustaja::lopeta()
{
    // Vastaa Electron-ohjelman sulkemista: ikkunat ja muistissa oleva keskustelu pois
    delete pallo_;
    delete paneeli_;
    pallo_ = nullptr;
    paneeli_ = nullptr;
    nollaaKeskustelu();
    keskustelunPilvi_ = 0;
    raahataan_ = false;
}

void AiAvustaja::asetaKieli(const QString &kieli)
{
    kieli_ = normalisoiKieli(kieli);
    emit kieliVaihtui(kieli_);
}

QString AiAvustaja::normalisoiKieli(const QString &kieli)
{
    const QString arvo = kieli.trimmed().toLower();
    for( const char* koodi : {"zh", "en", "sv", "tr", "ru", "et", "fa", "th", "es", "vi", "uk"} ) {
        if( arvo.startsWith(QLatin1String(koodi)) )
            return QString::fromLatin1(koodi);
    }
    return QStringLiteral("fi");
}

// ---- Ikkunat ---------------------------------------------------------------

void AiAvustaja::luoIkkunat()
{
    if( pallo_ && paneeli_ )
        return;

    QScreen* naytto = QGuiApplication::primaryScreen();
    const QRect alue = naytto ? naytto->availableGeometry() : QRect(0, 0, 1280, 800);

    if( !pallo_ )
        pallo_ = luoIkkuna(QStringLiteral("qrc:/avustaja/bubble.html"), QSize(56, 56),
                           QPoint(alue.x() + alue.width() - 80, alue.y() + alue.height() - 160));
    if( !paneeli_ ) {
        // Teksti samankokoiseksi kuin muussa käyttöliittymässä; ikkuna
        // skaalautuu samassa suhteessa, mutta mahtuu aina näytölle
        // Teksti (zoom) ei pienene näytön korkeuden mukaan: aiemmin korkeusraja
        // kumosi tekstin suurennuksen kokonaan. Vain leveys rajaa zoomia; liian
        // korkea ikkuna lyhennetään, ja sivun keskiosa vierii (flex-asettelu).
        double skaala = paneelinSkaala();
        skaala = qMin(skaala, (alue.width() - 80) / double(PANEELIN_LEVEYS));
        const QSize koko(qRound(PANEELIN_LEVEYS * skaala),
                         qMin(qRound(PANEELIN_KORKEUS * skaala), alue.height() - 100));
        paneeli_ = luoIkkuna(QStringLiteral("qrc:/avustaja/panel.html"), koko,
                             QPoint(alue.x() + alue.width() - koko.width() - 40,
                                    alue.y() + qMax(60, alue.height() - koko.height() - 60)));
        paneeli_->setZoomFactor(skaala);
    }
}

QWebEngineView *AiAvustaja::luoIkkuna(const QString &sivu, const QSize &koko, const QPoint &paikka)
{
    AvustajaNakyma* nakyma = new AvustajaNakyma();
    // Tool: ei tehtäväpalkissa. Ei isäntäikkunaa, jotta pysyy päällä
    // pääikkunan pienentämisestä riippumatta (kuten Electronissa).
    nakyma->setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    nakyma->setAttribute(Qt::WA_TranslucentBackground);
    nakyma->setContextMenuPolicy(Qt::NoContextMenu);
    nakyma->setFixedSize(koko);
    nakyma->move(paikka);
    nakyma->page()->setBackgroundColor(Qt::transparent);

    if( sivu.endsWith(QLatin1String("panel.html")) )
        nakyma->suljettaessa = [this] { if( paneeli_ ) paneeli_->hide(); if( pallo_ ) pallo_->show(); };
    else
        nakyma->suljettaessa = [this] { piilota(); };

    QWebChannel* kanava = new QWebChannel(nakyma->page());
    kanava->registerObject(QStringLiteral("silta"), this);
    nakyma->page()->setWebChannel(kanava);

    // window.assistant on käytettävissä jo ennen sivun omia skriptejä
    QWebEngineScript skripti;
    skripti.setName(QStringLiteral("avustaja-silta"));
    skripti.setInjectionPoint(QWebEngineScript::DocumentCreation);
    skripti.setWorldId(QWebEngineScript::MainWorld);
    skripti.setRunsOnSubFrames(false);
    skripti.setSourceCode(lueTiedosto(QStringLiteral(":/qtwebchannel/qwebchannel.js")) + "\n"
                          + lueTiedosto(QStringLiteral(":/avustaja/silta.js")));
    nakyma->page()->scripts().insert(skripti);

    if( sivu.endsWith(QLatin1String("panel.html")) ) {
        connect(nakyma->page(), &QWebEnginePage::loadFinished, this, [this, nakyma] {
            // Sama fonttiperhe kuin käyttöliittymässä (varafontit sivulta)
            QString perhe = QApplication::font().family()
                    .replace(QLatin1Char('\\'), QLatin1String("\\\\"))
                    .replace(QLatin1Char('"'), QLatin1String("\\\""));
            nakyma->page()->runJavaScript(QStringLiteral(
                "document.documentElement.style.fontFamily = '\"%1\", \"Segoe UI\", \"Microsoft YaHei\", "
                "\"PingFang SC\", \"Noto Sans\", sans-serif';"
                "document.body.style.fontFamily = 'inherit';").arg(perhe.replace(QLatin1Char('\''), QLatin1String("\\'"))));
            emit kieliVaihtui(kieli_);
            if( qEnvironmentVariableIsSet("AUTOBOOK_AVUSTAJA_TESTI") )
                QTimer::singleShot(1500, this, &AiAvustaja::itsetesti);
        });
    }

    nakyma->load(QUrl(sivu));
    return nakyma;
}

// ---- window.assistant ------------------------------------------------------

void AiAvustaja::vastaa(int tunnus, const QVariant &tulos)
{
    if( tunnus > 0 )
        emit vastaus(tunnus, tulos);
}

void AiAvustaja::kutsu(int tunnus, const QString &nimi, const QVariant &arg)
{
    const QVariantMap map = arg.toMap();

    if( nimi == QLatin1String("toggle") ) {
        vaihda();
    } else if( nimi == QLatin1String("hide") ) {
        if( paneeli_ ) paneeli_->hide();
        if( pallo_ ) pallo_->show();
    } else if( nimi == QLatin1String("quit") ) {
        // Ikkunat poistetaan vasta, kun tästä kutsusta on palattu
        QMetaObject::invokeMethod(this, &AiAvustaja::lopeta, Qt::QueuedConnection);
    } else if( nimi == QLatin1String("moveWindow") ) {
        // Paneelin otsikkopalkki
        if( paneeli_ && paneeli_->isVisible() && paneeli_->windowHandle() )
            paneeli_->windowHandle()->startSystemMove();
    } else if( nimi == QLatin1String("dragStart") ) {
        raahataan_ = true;
        raahausSiirtyma_ = QPoint(map.value("x").toInt(), map.value("y").toInt());
        raahausAlku_ = QCursor::pos();
    } else if( nimi == QLatin1String("dragMove") ) {
        if( raahataan_ && pallo_ && map.contains("screenX") ) {
            // Pallo siirretään järjestelmän siirrolla heti, kun hiiri on liikkunut:
            // sivun omat hiiritapahtumat katkeavat, kun osoitin karkaa 56 px ikkunasta
            if( (QCursor::pos() - raahausAlku_).manhattanLength() > 3 && pallo_->windowHandle()
                    && pallo_->windowHandle()->startSystemMove() ) {
                raahataan_ = false;
            } else {
                pallo_->move(qRound(map.value("screenX").toDouble()) - raahausSiirtyma_.x(),
                             qRound(map.value("screenY").toDouble()) - raahausSiirtyma_.y());
            }
        }
    } else if( nimi == QLatin1String("dragEnd") ) {
        raahataan_ = false;
    } else if( nimi == QLatin1String("getToken") ) {
        vastaa(tunnus, tokenTiedot());
    } else if( nimi == QLatin1String("getUser") ) {
        vastaa(tunnus, kayttajaTiedot());
    } else if( nimi == QLatin1String("getLanguage") ) {
        vastaa(tunnus, kieli_);
    } else if( nimi == QLatin1String("getFileLimit") ) {
        const int raja = qEnvironmentVariableIntValue("ASSISTANT_TEXT_ATTACHMENT_MAX_BYTES");
        vastaa(tunnus, raja > 0 ? raja : 200 * 1024);
    } else if( nimi == QLatin1String("validateToken") ) {
        tarkastaToken(tunnus);
    } else if( nimi == QLatin1String("getCredits") ) {
        haeKrediitit(tunnus);
    } else if( nimi == QLatin1String("ask") ) {
        // Paikallinen kirjanpito: ei tekoälykysymyksiä (ohjeet ovat käytössä)
        if( paikallinenKirjanpito() )
            vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "local_book"}});
        else
            kysy(tunnus, map);
    } else if( nimi == QLatin1String("listConversations") || nimi == QLatin1String("openConversation")
               || nimi == QLatin1String("deleteConversation") || nimi == QLatin1String("newConversation") ) {
        keskustelut(tunnus, nimi, arg);
    } else if( nimi == QLatin1String("downloadFile") ) {
        lataaTiedosto(tunnus, map);
    } else if( nimi == QLatin1String("capture") ) {
        vastaa(tunnus, kaappaa());
    } else if( nimi == QLatin1String("searchDocs") ) {
        haeOhjeista(tunnus, arg.toString());
    } else if( nimi == QLatin1String("docsAnswer") ) {
        ohjeVastaus(tunnus, map.value("question").toString());
    } else if( nimi == QLatin1String("openHelp") ) {
        const QString sivu = map.value("page").toString();
        if( !sivu.isEmpty() )
            OhjeIkkuna::nayta(sivu, paneeli_);
        vastaa(tunnus, QVariantMap{{"ok", !sivu.isEmpty()}});
    } else if( nimi == QLatin1String("helpUrl") ) {
        // Ohjesivu näytetään paneelin sisällä (Ohjeaiheet-välilehti)
        const QString sivu = map.value("page").toString();
        vastaa(tunnus, sivu.isEmpty() ? QString() : OhjeIkkuna::osoite(sivu).toString());
    } else if( nimi == QLatin1String("getPage") ) {
        vastaa(tunnus, sivunNimi_ ? sivunNimi_().trimmed() : QString());
    } else {
        vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "unknown_call"}});
    }
}

// ---- Kirjautumistiedot (sama sisältö kuin AssistantInfoPipeServerillä) -----

QVariantMap AiAvustaja::tokenTiedot() const
{
    const PilviModel* pilvi = kp()->pilvi();
    const QString token = pilvi ? pilvi->token().trimmed() : QString();
    if( token.isEmpty() )
        return QVariantMap{{"ok", false}, {"error", "no_token"}};
    const int pilviId = pilvi->pilviId();
    return QVariantMap{{"ok", true}, {"token", token},
                       {"scope", pilviId > 0 ? QStringLiteral("cloud") : QStringLiteral("user")},
                       {"cloud_id", pilviId}};
}

QVariantMap AiAvustaja::kayttajaTiedot() const
{
    const PilviModel* pilvi = kp()->pilvi();
    const QString token = pilvi ? pilvi->token().trimmed() : QString();
    const QString email = pilvi ? pilvi->kayttaja().email().trimmed() : QString();
    const QString nimi = pilvi ? pilvi->kayttaja().nimi().trimmed() : QString();
    const QString yritys = kp()->asetukset() ? kp()->asetukset()->nimi().trimmed() : QString();
    QStringList osoite;
    if( kp()->asetukset() ) {
        const QString katu = kp()->asetukset()->asetus(AsetusModel::Katuosoite).trimmed();
        const QString posti = QStringLiteral("%1 %2").arg(kp()->asetukset()->asetus(AsetusModel::Postinumero).trimmed(),
                                                          kp()->asetukset()->asetus(AsetusModel::Kaupunki).trimmed()).trimmed();
        if( !katu.isEmpty() ) osoite << katu;
        if( !posti.isEmpty() ) osoite << posti;
    }
    const bool kirjautunut = !token.isEmpty() || !email.isEmpty();
    return QVariantMap{{"ok", kirjautunut || !yritys.isEmpty()}, {"logged_in", kirjautunut},
                       {"email", email}, {"name", nimi}, {"company", yritys},
                       {"address", osoite.join(QStringLiteral(", "))},
                       {"cloud_id", pilvi ? pilvi->pilviId() : 0}};
}

bool AiAvustaja::paikallinenKirjanpito() const
{
    // Avoinna on kirjanpito, joka ei ole pilvessä (SQLite-tiedosto)
    return kp()->yhteysModel() && !qobject_cast<PilviModel*>(kp()->yhteysModel());
}

bool AiAvustaja::pilviKirjanpito() const
{
    const QVariantMap token = tokenTiedot();
    return token.value("ok").toBool() && token.value("scope") == QLatin1String("cloud")
           && token.value("cloud_id").toInt() > 0;
}

QString AiAvustaja::pohjaOsoite() const
{
    QString osoite = qEnvironmentVariable("CLOUD_BASE", QStringLiteral("https://api.autobook.fi"));
    while( osoite.endsWith('/') ) osoite.chop(1);
    return osoite;
}

// ---- Palvelinkutsut --------------------------------------------------------

namespace {

QNetworkRequest pyynto(const QUrl& osoite, const QString& token)
{
    QNetworkRequest req(osoite);
    req.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    return req;
}

int tila(QNetworkReply* reply)
{
    return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}

}

void AiAvustaja::tarkastaToken(int tunnus)
{
    const QVariantMap token = tokenTiedot();
    if( !token.value("ok").toBool() ) {
        vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "no_token"}});
        return;
    }
    const QString osoite = pilviKirjanpito()
            ? QStringLiteral("%1/auth/%2").arg(pohjaOsoite()).arg(token.value("cloud_id").toInt())
            : pohjaOsoite() + QStringLiteral("/auth/");
    QNetworkReply* reply = verkko_->get(pyynto(QUrl(osoite), token.value("token").toString()));
    connect(reply, &QNetworkReply::finished, this, [this, reply, tunnus] {
        reply->deleteLater();
        const int status = tila(reply);
        if( status < 200 || status >= 300 )
            debugTrace(QStringLiteral("AiAvustaja validateToken %1 %2 status=%3 %4")
                       .arg(QDateTime::currentDateTimeUtc().toString(Qt::ISODate), reply->url().toString())
                       .arg(status).arg(QString::fromUtf8(reply->readAll().left(300))));
        // Vain 401 tarkoittaa vanhentunutta tokenia. Palvelimen tilapäinen virhe
        // (5xx, 429) tai yhteyskatkos ei saa näyttää "token vanhentunut"
        // -ilmoitusta: tarkistus toistuu 30 s välein.
        if( status == 401 )
            vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "invalid_token"}, {"status", status}});
        else if( status == 0 || status == 429 || status >= 500 || (status >= 200 && status < 300) )
            vastaa(tunnus, QVariantMap{{"ok", true}, {"status", status}});
        else
            vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "validate_failed"}, {"status", status}});
    });
}

void AiAvustaja::haeKrediitit(int tunnus)
{
    if( !pilviKirjanpito() ) {
        vastaa(tunnus, QVariantMap{{"ok", false}});
        return;
    }
    const QVariantMap token = tokenTiedot();
    const QUrl osoite(QStringLiteral("%1/%2/ai/credits").arg(pohjaOsoite()).arg(token.value("cloud_id").toInt()));
    QNetworkReply* reply = verkko_->get(pyynto(osoite, token.value("token").toString()));
    connect(reply, &QNetworkReply::finished, this, [this, reply, tunnus] {
        reply->deleteLater();
        bool ok = false;
        QVariantMap data = jsonMap(reply->readAll(), &ok);
        const int status = tila(reply);
        if( status < 200 || status >= 300 || !ok ) {
            vastaa(tunnus, QVariantMap{{"ok", false}});
            return;
        }
        data.insert("ok", true);
        vastaa(tunnus, data);
    });
}

void AiAvustaja::kysy(int tunnus, const QVariantMap &data)
{
    const QVariantMap token = tokenTiedot();
    if( !token.value("ok").toBool() ) {
        vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "no_token"}});
        return;
    }
    const bool pilvessa = pilviKirjanpito();
    const int pilviId = token.value("cloud_id").toInt();

    QVariantMap runko;
    runko.insert("question", data.value("prompt").toString());
    runko.insert("ocr_text", data.value("ocr_text").toString());
    runko.insert("docs_snippet", data.value("docs_snippet").toString());
    runko.insert("user_email", kayttajaTiedot().value("email").toString());
    runko.insert("text_attachment", data.contains("text_attachment") ? data.value("text_attachment") : QVariant());
    // Ohjetietokanta: käyttöliittymän kieli ja nykyinen näkymä
    runko.insert(ohjeKonteksti());

    const QVariantMap liite = data.value("attachment").toMap();
    if( !liite.value("dataUrl").toString().isEmpty() ) {
        runko.insert("attachment", QVariantMap{
                         {"type", liite.value("type").toString().isEmpty() ? QStringLiteral("image") : liite.value("type").toString()},
                         {"name", liite.value("name").toString()},
                         {"data_url", liite.value("dataUrl").toString()}});
    }

    if( runko.value("question").toString().isEmpty() ) {
        vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "empty_question"}});
        return;
    }

    if( pilvessa ) {
        // Toisen kirjanpidon avaaminen aloittaa oman keskustelun
        if( keskustelunPilvi_ != pilviId ) {
            nollaaKeskustelu();
            keskustelunPilvi_ = pilviId;
        }
        runko.insert("conversation_id", keskusteluId_);
    }
    // Historia lähetetään aina: tallennetut keskustelut tunteva palvelin ohittaa sen
    if( !historia_.isEmpty() )
        runko.insert("history", viimeiset(historia_, HISTORIAN_PITUUS));

    if( !pilvessa ) {
        lahetaKysymys(tunnus, runko, false);
        return;
    }

    // Kirjanpitokohtainen järjestelmäkehote, välimuistissa 10 min
    if( kehotteenPilvi_ == pilviId && !jarjestelmaKehote_.isEmpty()
            && kehoteHaettu_.secsTo(QDateTime::currentDateTimeUtc()) < KEHOTTEEN_VOIMASSAOLO_S ) {
        runko.insert("system_prompt", jarjestelmaKehote_);
        lahetaKysymys(tunnus, runko, false);
        return;
    }
    const QUrl osoite(QStringLiteral("%1/%2/prompt/prompt_ai.json").arg(pohjaOsoite()).arg(pilviId));
    QNetworkReply* reply = verkko_->get(pyynto(osoite, token.value("token").toString()));
    connect(reply, &QNetworkReply::finished, this, [this, reply, tunnus, runko, pilviId] () mutable {
        reply->deleteLater();
        const int status = tila(reply);
        const QString kehote = (status >= 200 && status < 300) ? jsonMap(reply->readAll()).value("system_prompt").toString() : QString();
        if( !kehote.isEmpty() ) {
            jarjestelmaKehote_ = kehote;
            kehotteenPilvi_ = pilviId;
            kehoteHaettu_ = QDateTime::currentDateTimeUtc();
            runko.insert("system_prompt", kehote);
        }
        lahetaKysymys(tunnus, runko, false);
    });
}

void AiAvustaja::lahetaKysymys(int tunnus, const QVariantMap &runko, bool uusittu)
{
    const QVariantMap token = tokenTiedot();
    if( !token.value("ok").toBool() ) {
        vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "no_token"}});
        return;
    }
    const bool pilvessa = pilviKirjanpito();
    const QString osoite = pilvessa
            ? QStringLiteral("%1/%2/ai/ask").arg(pohjaOsoite()).arg(token.value("cloud_id").toInt())
            : pohjaOsoite() + QStringLiteral("/ai/ask");

    QNetworkRequest req = pyynto(QUrl(osoite), token.value("token").toString());
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    // AI-vastaus voi kestää pitkään
    req.setTransferTimeout(180000);
    QNetworkReply* reply = verkko_->post(req, QJsonDocument::fromVariant(runko).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, tunnus, runko, uusittu, pilvessa] {
        reply->deleteLater();
        const int status = tila(reply);
        const QByteArray teksti = reply->readAll();

        // Vanhentunut token: yritetään kerran uudelleen (token voi olla jo uusittu)
        if( status == 401 && !uusittu ) {
            lahetaKysymys(tunnus, runko, true);
            return;
        }
        if( status == 0 ) {
            vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "ai_failed"}, {"message", reply->errorString()}});
            return;
        }
        if( status == 429 ) {
            vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "query_limit_exceeded"}, {"status", 429},
                                       {"body", QString::fromUtf8(teksti)}, {"noBook", !pilvessa}});
            return;
        }
        if( status < 200 || status >= 300 ) {
            vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "ai_failed"}, {"status", status},
                                       {"body", QString::fromUtf8(teksti)}, {"noBook", !pilvessa}});
            return;
        }

        bool ok = false;
        const QVariantMap data = jsonMap(teksti, &ok);
        const QString vastausTeksti = ok && !data.value("answer").toString().isEmpty()
                ? data.value("answer").toString() : QString::fromUtf8(teksti);
        if( ok && data.value("history").typeId() == QMetaType::QVariantList )
            historia_ = viimeiset(data.value("history").toList(), HISTORIAN_PITUUS);
        if( ok && !data.value("conversation_id").toString().isEmpty() )
            keskusteluId_ = data.value("conversation_id").toString();

        QVariantMap tulos{{"ok", true}, {"answer", vastausTeksti},
                          {"sources", ok && data.value("sources").typeId() == QMetaType::QVariantList ? data.value("sources") : QVariantList()},
                          {"downloads", ok && data.value("downloads").typeId() == QMetaType::QVariantList ? data.value("downloads") : QVariantList()},
                          {"credits", ok && data.value("credits").typeId() == QMetaType::Double ? data.value("credits") : QVariant()}};
        vastaa(tunnus, tulos);
    });
}

QVariantMap AiAvustaja::ohjeKonteksti() const
{
    QVariantMap konteksti;
    konteksti.insert("lang", Kielet::instanssi() ? Kielet::instanssi()->uiKieli() : kieli_);
    const QString sivu = sivunNimi_ ? sivunNimi_().trimmed() : QString();
    if( !sivu.isEmpty() )
        konteksti.insert("ui_context", QVariantMap{{"page", sivu}});
    return konteksti;
}

void AiAvustaja::haeOhjeista(int tunnus, const QString &kysymys)
{
    // Maksuton ohjehaku (ei tekoälyä, ohjesivut ovat julkisia)
    const QVariantMap konteksti = ohjeKonteksti();
    QUrl osoite(pohjaOsoite() + QStringLiteral("/docs/search"));
    QUrlQuery kysely;
    kysely.addQueryItem("q", kysymys);
    kysely.addQueryItem("lang", konteksti.value("lang").toString());
    const QString sivu = konteksti.value("ui_context").toMap().value("page").toString();
    if( !sivu.isEmpty() )
        kysely.addQueryItem("page", sivu);
    osoite.setQuery(kysely);

    QNetworkRequest req(osoite);
    req.setTransferTimeout(15000);
    QNetworkReply* reply = verkko_->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, tunnus] {
        reply->deleteLater();
        const int status = tila(reply);
        bool ok = false;
        const QVariantMap data = jsonMap(reply->readAll(), &ok);
        if( status < 200 || status >= 300 || !ok ) {
            // Haun virhe ei saa estää kysymistä: tyhjä tulos -> suoraan tekoälylle
            vastaa(tunnus, QVariantMap{{"ok", false}, {"status", status}, {"results", QVariantList()}});
            return;
        }
        vastaa(tunnus, QVariantMap{{"ok", true}, {"results", data.value("results").toList()}});
    });
}

void AiAvustaja::ohjeVastaus(int tunnus, const QString &kysymys)
{
    // Vastaus pelkistä ohjesivuista: ei kirjanpidon tietoja, ei kuluta AI-kiintiötä.
    // Pilvikirjanpito: /{cloud_id}/ai/docs-answer; paikallinen kirjanpito (vain
    // käyttäjän token): /ai/docs-answer -- sama vastaus ja välimuisti.
    const QVariantMap token = tokenTiedot();
    if( !token.value("ok").toBool() ) {
        vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "no_token"}});
        return;
    }
    QVariantMap runko = ohjeKonteksti();
    runko.insert("question", kysymys);

    const QUrl osoite = pilviKirjanpito()
            ? QUrl(QStringLiteral("%1/%2/ai/docs-answer").arg(pohjaOsoite()).arg(token.value("cloud_id").toInt()))
            : QUrl(pohjaOsoite() + QStringLiteral("/ai/docs-answer"));
    QNetworkRequest req = pyynto(osoite, token.value("token").toString());
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(120000);
    QNetworkReply* reply = verkko_->post(req, QJsonDocument::fromVariant(runko).toJson(QJsonDocument::Compact));
    const bool paikallinen = paikallinenKirjanpito();
    connect(reply, &QNetworkReply::finished, this, [this, reply, tunnus, paikallinen] {
        reply->deleteLater();
        const int status = tila(reply);
        const QByteArray teksti = reply->readAll();
        bool ok = false;
        QVariantMap data = jsonMap(teksti, &ok);
        if( status < 200 || status >= 300 || !ok ) {
            vastaa(tunnus, QVariantMap{{"ok", false}, {"status", status}, {"body", QString::fromUtf8(teksti.left(500))}});
            return;
        }
        if( paikallinen ) {
            // Paikallinen kirjanpito: vain ohjesivut, ei tekoälyn vastausta
            data.remove("answer");
            data.insert("aiDisabled", true);
        }
        data.insert("ok", true);
        vastaa(tunnus, data);
    });
}

void AiAvustaja::keskustelut(int tunnus, const QString &nimi, const QVariant &arg)
{
    if( nimi == QLatin1String("newConversation") ) {
        nollaaKeskustelu();
        vastaa(tunnus, QVariantMap{{"ok", true}});
        return;
    }
    if( !pilviKirjanpito() ) {
        vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "no_book"}});
        return;
    }
    const QVariantMap token = tokenTiedot();
    const int pilviId = token.value("cloud_id").toInt();
    const QString id = arg.toString();
    if( nimi != QLatin1String("listConversations") && id.isEmpty() ) {
        vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "no_book"}});
        return;
    }

    const QString pohja = QStringLiteral("%1/%2/ai/conversations").arg(pohjaOsoite()).arg(pilviId);
    const QUrl osoite = nimi == QLatin1String("listConversations")
            ? QUrl(pohja + QStringLiteral("?limit=50"))
            : QUrl(pohja + "/" + QString::fromUtf8(QUrl::toPercentEncoding(id)));
    const QNetworkRequest req = pyynto(osoite, token.value("token").toString());
    QNetworkReply* reply = nimi == QLatin1String("deleteConversation") ? verkko_->deleteResource(req) : verkko_->get(req);

    connect(reply, &QNetworkReply::finished, this, [this, reply, tunnus, nimi, id, pilviId] {
        reply->deleteLater();
        const int status = tila(reply);
        const bool ok = status >= 200 && status < 300;
        if( status == 0 ) {
            vastaa(tunnus, QVariantMap{{"ok", false}, {"error", reply->errorString()}});
            return;
        }
        const QVariantMap data = jsonMap(reply->readAll());

        if( nimi == QLatin1String("listConversations") ) {
            if( !ok ) { vastaa(tunnus, QVariantMap{{"ok", false}, {"status", status}}); return; }
            vastaa(tunnus, QVariantMap{{"ok", true},
                                       {"conversations", data.contains("conversations") ? data.value("conversations") : QVariantList()},
                                       {"current", keskustelunPilvi_ == pilviId ? keskusteluId_ : QStringLiteral("new")}});
        } else if( nimi == QLatin1String("openConversation") ) {
            if( !ok || data.isEmpty() ) { vastaa(tunnus, QVariantMap{{"ok", false}, {"status", status}}); return; }
            keskusteluId_ = data.value("id").toString();
            keskustelunPilvi_ = pilviId;
            historia_.clear();
            vastaa(tunnus, QVariantMap{{"ok", true}, {"id", data.value("id")}, {"title", data.value("title")},
                                       {"messages", data.contains("messages") ? data.value("messages") : QVariantList()}});
        } else {
            const bool oliNykyinen = ok && id == keskusteluId_;
            if( oliNykyinen ) nollaaKeskustelu();
            vastaa(tunnus, QVariantMap{{"ok", ok}, {"status", status}, {"wasCurrent", oliNykyinen}});
        }
    });
}

void AiAvustaja::lataaTiedosto(int tunnus, const QVariantMap &kuvaus)
{
    if( kuvaus.value("type").toString() != QLatin1String("download") ) {
        vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "invalid_descriptor"}});
        return;
    }
    const QVariantMap token = tokenTiedot();
    if( !token.value("ok").toBool() ) {
        vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "no_token"}});
        return;
    }
    QString polku = kuvaus.value("endpoint").toString();
    while( polku.startsWith('/') ) polku.remove(0, 1);
    QUrl osoite(pohjaOsoite() + "/" + polku);
    const QVariantMap parametrit = kuvaus.value("params").toMap();
    if( !parametrit.isEmpty() ) {
        QUrlQuery kysely(osoite);
        for( auto it = parametrit.cbegin(); it != parametrit.cend(); ++it ) {
            kysely.removeAllQueryItems(it.key());
            kysely.addQueryItem(it.key(), it.value().toString());
        }
        osoite.setQuery(kysely);
    }

    QNetworkRequest req = pyynto(osoite, token.value("token").toString());
    QNetworkReply* reply = nullptr;
    if( kuvaus.value("method").toString().toUpper() == QLatin1String("POST") ) {
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        const QVariant runko = kuvaus.contains("body") && !kuvaus.value("body").isNull() ? kuvaus.value("body") : QVariant(QVariantMap());
        reply = verkko_->post(req, QJsonDocument::fromVariant(runko).toJson(QJsonDocument::Compact));
    } else {
        reply = verkko_->get(req);
    }
    const QString nimi = kuvaus.value("filename").toString().isEmpty() ? QStringLiteral("download") : kuvaus.value("filename").toString();

    connect(reply, &QNetworkReply::finished, this, [this, reply, tunnus, nimi] {
        reply->deleteLater();
        const int status = tila(reply);
        if( status < 200 || status >= 300 ) {
            vastaa(tunnus, status ? QVariantMap{{"ok", false}, {"error", "download_failed"}, {"status", status}}
                                  : QVariantMap{{"ok", false}, {"error", reply->errorString()}});
            return;
        }
        const QByteArray sisalto = reply->readAll();
        const QString oletus = QDir(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).filePath(nimi);
        const QString tallennus = QFileDialog::getSaveFileName(paneeli_, QString(), oletus);
        if( tallennus.isEmpty() ) {
            vastaa(tunnus, QVariantMap{{"ok", false}, {"error", "cancelled"}});
            return;
        }
        QFile tiedosto(tallennus);
        if( !tiedosto.open(QIODevice::WriteOnly | QIODevice::Truncate) || tiedosto.write(sisalto) != sisalto.size() ) {
            vastaa(tunnus, QVariantMap{{"ok", false}, {"error", tiedosto.errorString()}});
            return;
        }
        tiedosto.close();
        QDesktopServices::openUrl(QUrl::fromLocalFile(tallennus));
        vastaa(tunnus, QVariantMap{{"ok", true}, {"path", QDir::toNativeSeparators(tallennus)}});
    });
}

QVariantMap AiAvustaja::kaappaa() const
{
    // Kuvakaappaus AutoBookin pääikkunasta (Electron etsi ikkunan otsikon perusteella)
    if( !paaikkuna_ )
        return QVariantMap{{"ok", false}, {"error", "window not found"}};
    QPixmap kuva = paaikkuna_->grab();
    if( kuva.isNull() )
        return QVariantMap{{"ok", false}, {"error", "capture failed"}};
    kuva.setDevicePixelRatio(1.0);
    if( kuva.width() > 1280 || kuva.height() > 720 )
        kuva = kuva.scaled(1280, 720, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    QByteArray png;
    QBuffer puskuri(&png);
    puskuri.open(QIODevice::WriteOnly);
    kuva.save(&puskuri, "PNG");
    return QVariantMap{{"ok", true}, {"name", paaikkuna_->windowTitle()},
                       {"dataUrl", QStringLiteral("data:image/png;base64,") + QString::fromLatin1(png.toBase64())},
                       {"width", kuva.width()}, {"height", kuva.height()}};
}

void AiAvustaja::itsetesti()
{
    // AUTOBOOK_AVUSTAJA_TESTI: kutsutaan paneelista jokaista window.assistant
    // -rajapinnan funktiota ja kirjoitetaan tulokset avustaja_testi.txt:hen
    if( !paneeli_ ) return;
    pallo_->grab().save(QStringLiteral("avustaja_pallo.png"));
    paneeli_->grab().save(QStringLiteral("avustaja_paneeli.png"));

    const QString skripti = QStringLiteral(R"JS(
(async () => {
  const t = [];
  const k = async (nimi, f) => { try { const r = await f(); t.push(nimi + ' ' + JSON.stringify(r).slice(0, 400)); } catch (e) { t.push(nimi + ' THROW ' + e); } };
  t.push('api ' + Object.keys(window.assistant).sort().join(','));
  await k('getLanguage', () => window.assistant.getLanguage());
  await k('getFileLimit', () => window.assistant.getFileLimit());
  await k('getUser', () => window.assistant.getUser());
  await k('getToken', async () => { const r = await window.assistant.getToken(); return { ok: r.ok, scope: r.scope, cloud_id: r.cloud_id, tokenLen: (r.token || '').length }; });
  await k('validateToken', () => window.assistant.validateToken());
  await k('getCredits', () => window.assistant.getCredits());
  await k('listConversations', async () => { const r = await window.assistant.listConversations(); return { ok: r.ok, n: (r.conversations || []).length, current: r.current, status: r.status }; });
  await k('newConversation', () => window.assistant.newConversation());
  await k('captureWindow', async () => { const r = await window.assistant.captureWindow(); return { ok: r.ok, name: r.name, w: r.width, h: r.height, len: (r.dataUrl || '').length }; });
  await k('ask', async () => { const r = await window.assistant.ask({ prompt: 'Testi: vastaa pelkällä sanalla OK.' }); return { ok: r.ok, error: r.error, status: r.status, answer: (r.answer || '').slice(0, 120), credits: r.credits }; });
  await k('listAfterAsk', async () => { const r = await window.assistant.listConversations(); return { ok: r.ok, n: (r.conversations || []).length, current: r.current }; });
  await k('downloadInvalid', () => window.assistant.downloadFile({ type: 'x' }));
  // Ohjeet ensin: ohjeista löytyvä, kirjanpidon tietoja koskeva ja aiheeton kysymys
  await k('searchDocs_jaksotus', async () => { const r = await window.assistant.searchDocs('期间分摊怎么用'); return { ok: r.ok, n: (r.results || []).length, first: (r.results || [])[0] && r.results[0].page }; });
  await k('searchDocs_offtopic', async () => { const r = await window.assistant.searchDocs('今天天气怎么样'); return { ok: r.ok, n: (r.results || []).length }; });
  await k('docsAnswer_1', async () => { const r = await window.assistant.docsAnswer({ question: '期间分摊怎么用' }); return { ok: r.ok, covered: r.covered, cached: r.cached, sources: (r.sources || []).map(s => s.page), answer: (r.answer || '').slice(0, 80), status: r.status }; });
  await k('docsAnswer_2_cached', async () => { const r = await window.assistant.docsAnswer({ question: '期间分摊怎么用' }); return { ok: r.ok, covered: r.covered, cached: r.cached }; });
  await k('openHelp', () => window.assistant.openHelp({ page: 'kirjaus/jaksotus', lang: 'zh' }));
  // Paneelin käyttöliittymä: kysymys -> ohjekortti ja Kysy tekoälyltä -painike
  await k('panelDocsCard', async () => {
    const input = document.getElementById('prompt') || document.querySelector('input[type=text], textarea');
    if (!input || typeof sendMessage !== 'function') return { ok: false, error: 'no-input-or-sendMessage' };
    input.value = '期间分摊怎么用';
    await sendMessage();
    await new Promise(r => setTimeout(r, 1500));
    const card = document.querySelector('.bubble.docs');
    return { ok: !!card, hits: card ? card.querySelectorAll('.docs-hit').length : 0,
             askButton: !!(card && card.querySelector('.docs-actions button')) };
  });
  window.__avustajaTesti = t;
})();
)JS");
    paneeli_->page()->runJavaScript(skripti);

    auto tarkista = std::make_shared<std::function<void(int)>>();
    *tarkista = [this, tarkista](int kierros) {
        if( !paneeli_ ) return;
        paneeli_->page()->runJavaScript(QStringLiteral("window.__avustajaTesti ? window.__avustajaTesti.join('\\n') : ''"),
                                        [this, tarkista, kierros](const QVariant& tulos) {
            const QString teksti = tulos.toString();
            if( teksti.isEmpty() && kierros < 240 ) {
                QTimer::singleShot(500, this, [tarkista, kierros] { (*tarkista)(kierros + 1); });
                return;
            }
            QFile f(QStringLiteral("avustaja_testi.txt"));
            if( f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text) )
                f.write((teksti.isEmpty() ? QStringLiteral("TIMEOUT") : teksti).toUtf8() + "\nDONE\n");
            if( paneeli_ ) paneeli_->grab().save(QStringLiteral("avustaja_paneeli_kysymys.png"));
        });
    };
    (*tarkista)(0);
}

void AiAvustaja::nollaaKeskustelu()
{
    keskusteluId_ = QStringLiteral("new");
    historia_.clear();
}
