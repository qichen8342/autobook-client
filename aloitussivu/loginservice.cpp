#include "loginservice.h"
#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"
#include "pilvi/pilvikysely.h"
#include "debugtrace.h"


#include <QApplication>
#include <QNetworkRequest>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QWidget>
#include <QMessageBox>

#include <QLabel>
#include <QLineEdit>
#include <QCheckBox>
#include <QPushButton>
#include <QSettings>

#include <QRegularExpressionValidator>
#include <QDebug>

#include <QTcpServer>
#include <QTcpSocket>
#include <QHostAddress>
#include <QDesktopServices>
#include <QCryptographicHash>
#include <QRandomGenerator>
#include <QUrl>
#include <QUrlQuery>

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincred.h>
#pragma comment(lib, "Advapi32.lib")
#endif

#include "versio.h"
#include "kieli/kielet.h"
#include "kaksivaihedialog.h"
#include "pilvi/paivitysinfo.h"
#include "testing/integrationtestlog.h"
#include "testing/integrationtestloginautomation.h"
#include "tools/busyguard.h"

namespace {

constexpr int kRetryDelayMs[] = { 2000, 5000, 10000, 20000, 30000, 45000 };
constexpr int kRetryDelayCount = sizeof(kRetryDelayMs) / sizeof(kRetryDelayMs[0]);
// Firebase Web API key (public by design; identifies the Firebase project for the
// Identity Toolkit REST endpoints). Architecture A: the client authenticates with
// Firebase directly, so the backend never sees the password.
constexpr auto kFirebaseApiKey = "AIzaSyAHyTw9sqed9i1RXiGSFOBEze5A3cDvyG4";
constexpr auto kRememberLoginKey = "RememberCloudLogin";
constexpr auto kRememberEmailKey = "RememberCloudEmail";
constexpr auto kRememberPasswordKey = "RememberCloudPassword";

// Google OAuth (Desktop client for the loopback flow). The secret is not truly
// secret for an installed app and is protected by PKCE; it only exchanges the
// Google code for a token, which is then turned into a Firebase idToken.
// Google OAuth client credentials are not published. Pass them at build time, e.g.
// qmake "DEFINES+=AUTOBOOK_GOOGLE_CLIENT_ID=\\\"...\\\"" "DEFINES+=AUTOBOOK_GOOGLE_CLIENT_SECRET=\\\"...\\\""
#ifndef AUTOBOOK_GOOGLE_CLIENT_ID
#define AUTOBOOK_GOOGLE_CLIENT_ID ""
#endif
#ifndef AUTOBOOK_GOOGLE_CLIENT_SECRET
#define AUTOBOOK_GOOGLE_CLIENT_SECRET ""
#endif
constexpr auto kGoogleClientId = AUTOBOOK_GOOGLE_CLIENT_ID;
constexpr auto kGoogleClientSecret = AUTOBOOK_GOOGLE_CLIENT_SECRET;
constexpr auto kGoogleAuthEndpoint = "https://accounts.google.com/o/oauth2/v2/auth";
constexpr auto kGoogleTokenEndpoint = "https://oauth2.googleapis.com/token";

// Localised login messages that follow the UI language chosen in the login
// dropdown (the built-in .qm translations do not cover these custom strings).
QString loginViesti(const char* fi, const char* sv, const char* en,
                    const char* zh, const char* ru, const char* tr, const char* et,
                    const char* fa, const char* th, const char* es, const char* vi)
{
    const QString k = Kielet::instanssi() ? Kielet::instanssi()->uiKieli() : QStringLiteral("fi");
    if( k.startsWith(QStringLiteral("zh")) ) return QString::fromUtf8(zh);
    if( k.startsWith(QStringLiteral("sv")) ) return QString::fromUtf8(sv);
    if( k.startsWith(QStringLiteral("en")) ) return QString::fromUtf8(en);
    if( k.startsWith(QStringLiteral("ru")) ) return QString::fromUtf8(ru);
    if( k.startsWith(QStringLiteral("tr")) ) return QString::fromUtf8(tr);
    if( k.startsWith(QStringLiteral("et")) ) return QString::fromUtf8(et);
    if( k.startsWith(QStringLiteral("fa")) ) return QString::fromUtf8(fa);
    if( k.startsWith(QStringLiteral("th")) ) return QString::fromUtf8(th);
    if( k.startsWith(QStringLiteral("es")) ) return QString::fromUtf8(es);
    if( k.startsWith(QStringLiteral("vi")) ) return QString::fromUtf8(vi);
    if( k.startsWith(QStringLiteral("uk")) ) return QCoreApplication::translate("LoginService", fi);
    return QString::fromUtf8(fi);
}

QString normalizedRememberEmail(const QString& email)
{
    return email.trimmed().toLower();
}

QString rememberPasswordCredentialTarget(const QString& email)
{
    const QString normalized = normalizedRememberEmail(email);
    if( normalized.isEmpty() ) {
        return QString();
    }
    return QStringLiteral("AutoBook.CloudPassword.%1").arg(normalized);
}

QString loadRememberedPasswordFromCredentialStore(const QString& email)
{
#ifdef Q_OS_WIN
    const QString target = rememberPasswordCredentialTarget(email);
    if( target.isEmpty() ) {
        return QString();
    }

    PCREDENTIALW credential = nullptr;
    if( !CredReadW(reinterpret_cast<LPCWSTR>(target.utf16()), CRED_TYPE_GENERIC, 0, &credential) || !credential ) {
        return QString();
    }

    const QByteArray secret(reinterpret_cast<const char*>(credential->CredentialBlob),
                            static_cast<int>(credential->CredentialBlobSize));
    const QString password = QString::fromUtf8(secret);
    CredFree(credential);
    return password;
#else
    Q_UNUSED(email);
    return QString();
#endif
}

void saveRememberedPasswordToCredentialStore(const QString& email, const QString& password)
{
#ifdef Q_OS_WIN
    const QString target = rememberPasswordCredentialTarget(email);
    if( target.isEmpty() ) {
        return;
    }

    const QByteArray secret = password.toUtf8();
    CREDENTIALW credential{};
    credential.Type = CRED_TYPE_GENERIC;
    credential.TargetName = const_cast<LPWSTR>(reinterpret_cast<LPCWSTR>(target.utf16()));
    credential.Persist = CRED_PERSIST_LOCAL_MACHINE;
    credential.CredentialBlobSize = static_cast<DWORD>(secret.size());
    credential.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char*>(secret.constData()));
    credential.UserName = const_cast<LPWSTR>(reinterpret_cast<LPCWSTR>(normalizedRememberEmail(email).utf16()));
    CredWriteW(&credential, 0);
#else
    Q_UNUSED(email);
    Q_UNUSED(password);
#endif
}

void removeRememberedPasswordFromCredentialStore(const QString& email)
{
#ifdef Q_OS_WIN
    const QString target = rememberPasswordCredentialTarget(email);
    if( target.isEmpty() ) {
        return;
    }
    CredDeleteW(reinterpret_cast<LPCWSTR>(target.utf16()), CRED_TYPE_GENERIC, 0);
#else
    Q_UNUSED(email);
#endif
}

QString bodySnippet(const QByteArray& body, int maxLen = 240)
{
    const QString text = QString::fromUtf8(body).simplified();
    if( text.length() <= maxLen ) {
        return text;
    }
    return text.left(maxLen) + "...";
}

QString replyUrlString(QNetworkReply* reply)
{
    return reply ? reply->url().toString() : QString();
}

QString simplifiedServerText(QString text)
{
    text.replace(QRegularExpression("<[^>]+>"), " ");
    return text.simplified();
}

QString serverErrorTextFromVariant(const QVariant& value)
{
    if( !value.isValid() || value.isNull() ) {
        return QString();
    }

    if( value.canConvert<QVariantMap>() ) {
        const QVariantMap map = value.toMap();
        const QString detail = simplifiedServerText(map.value("detail").toString());
        const QString virhe = simplifiedServerText(map.value("virhe").toString());
        const QString message = simplifiedServerText(map.value("message").toString());
        const QString errorDescription = simplifiedServerText(map.value("error_description").toString());
        const QString error = simplifiedServerText(map.value("error").toString());
        const QString description = simplifiedServerText(map.value("description").toString());
        const QString title = simplifiedServerText(map.value("title").toString());

        if( !detail.isEmpty() ) return detail;
        if( !virhe.isEmpty() ) return virhe;
        if( !message.isEmpty() ) return message;
        if( !errorDescription.isEmpty() ) return errorDescription;
        if( !error.isEmpty() ) return error;
        if( !description.isEmpty() ) return description;

        const QString nestedErrors = serverErrorTextFromVariant(map.value("errors"));
        if( !nestedErrors.isEmpty() ) {
            return nestedErrors;
        }

        const QString nestedInvalidParams = serverErrorTextFromVariant(map.value("invalid-params"));
        if( !nestedInvalidParams.isEmpty() ) {
            return nestedInvalidParams;
        }

        return title;
    }

    if( value.canConvert<QVariantList>() ) {
        const QVariantList list = value.toList();
        for( const QVariant& item : list ) {
            const QString nested = serverErrorTextFromVariant(item);
            if( !nested.isEmpty() ) {
                return nested;
            }
        }
        return QString();
    }

    return simplifiedServerText(value.toString());
}

QString serverErrorTextFromBody(const QByteArray& body)
{
    if( body.trimmed().isEmpty() ) {
        return QString();
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    if( parseError.error == QJsonParseError::NoError && !document.isNull() ) {
        return serverErrorTextFromVariant(document.toVariant());
    }

    return simplifiedServerText(QString::fromUtf8(body));
}

QString serverErrorTextFromReply(QNetworkReply* reply)
{
    return reply ? serverErrorTextFromBody(reply->peek(4096)) : QString();
}

void showMessageLabel(QLabel* label, const QString& text, const QString& styleSheet)
{
    if( !label ) {
        return;
    }
    // Render as a clean rounded "pill" that fits the rest of the login UI,
    // instead of a harsh full-yellow / raw-red block. The legacy colour hint in
    // styleSheet only selects the severity (warning vs error).
    // Transparent background with dark text, to fit the minimal glass login card
    // (no coloured box). Warnings/info use near-black, errors a muted red.
    const bool warning = styleSheet.contains(QStringLiteral("yellow"), Qt::CaseInsensitive);
    const QString pill = warning
        ? QStringLiteral("QLabel { background: transparent; color:#1b2330; font-weight:600; padding:6px 4px; }")
        : QStringLiteral("QLabel { background: transparent; color:#b0453d; font-weight:600; padding:6px 4px; }");
    label->setWordWrap(true);
    label->setText(text.toHtmlEscaped());
    label->setStyleSheet(pill);
    label->show();
}

void logHttpReply(const QString& tag, QNetworkReply* reply)
{
    if( !reply ) {
        IntegrationTestLog::warning(tag, " reply missing");
        return;
    }
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    IntegrationTestLog::info(tag,
                             " url=", replyUrlString(reply),
                             " status=", status,
                             " error=", reply->error(),
                             " errorString=", reply->errorString(),
                             " body=", bodySnippet(reply->peek(512)));
}

QNetworkReply* startAuthRequest(const QString& baseUrl, QVariantMap map, bool fallbackAttempted = false)
{
    const bool passwordLogin = map.contains("email") && map.contains("password") && !map.contains("key");
    const QUrl url(baseUrl + (passwordLogin ? "/auth/login" : "/auth"));
    IntegrationTestLog::info("client auth request",
                             "url=", url.toString(),
                             "email=", map.value("email").toString(),
                             "hasKey=", map.contains("key"),
                             "has2fa=", map.contains("code"),
                             "fallback=", fallbackAttempted);
    map.insert("application", qApp->applicationName());
    map.insert("version", qApp->applicationVersion());
    map.insert("build", KITSAS_BUILD);
    map.insert("os", QSysInfo::prettyProductName());

    QNetworkRequest request(url);
    request.setRawHeader("Content-Type","application/json");
    request.setRawHeader("User-Agent",QString(qApp->applicationName() + " " + qApp->applicationVersion() ).toLatin1());
    QNetworkReply* reply = kp()->networkManager()->post(request, QJsonDocument::fromVariant(map).toJson(QJsonDocument::Compact));
    reply->setProperty("requestBaseUrl", baseUrl);
    reply->setProperty("fallbackAttempted", fallbackAttempted);
    reply->setProperty("requestKind", "auth");
    reply->setProperty("authPayload", map);
    return reply;
}

bool shouldUseDirectPasswordAuth(const QVariantMap& map)
{
    return IntegrationTestHooks::mode() &&
           map.contains("email") &&
           map.contains("password") &&
           !map.contains("key");
}

QWidget* topLevelLoginWidget(QObject* object)
{
    QWidget* widget = qobject_cast<QWidget*>(object);
    return widget ? widget->window() : nullptr;
}

}

LoginService::LoginService(QWidget *parent)
    : QObject{parent}
{
    connect( kp()->pilvi(), &PilviModel::kirjauduttu, this, &LoginService::kirjauduttu);
    connect( kp()->pilvi()->paivitysInfo(), &PaivitysInfo::verkkovirhe, this, &LoginService::verkkovirhe);   
}

void LoginService::registerWidgets(QLineEdit *emailEdit, QLineEdit *passwordEdit, QLabel *messageLabel, QCheckBox *rememberBox,
                                   QPushButton *loginButon, QPushButton *forgotButton, QLabel *passwordLabel)
{
    emailEdit_ = emailEdit;
    passwordEdit_ = passwordEdit;
    messageLabel_ = messageLabel;
    rememberBox_ = rememberBox;
    loginButton_ = loginButon;
    forgetButton_ = forgotButton;
    passwordLabel_ = passwordLabel;

    emailEdit_->setValidator(new QRegularExpressionValidator(emailRE, this));

    messageLabel_->hide();
    loginButton_->setEnabled(false);
    forgetButton_->setEnabled(false);    
    rememberBox_->setEnabled(true);
    rememberBox_->setChecked(kp()->settings()->value(kRememberLoginKey,
                                                     kp()->settings()->contains("AuthKey")).toBool());
    passwordEdit_->setEchoMode(QLineEdit::Password);
    if( rememberBox_->isChecked() ) {
        const QString rememberedEmail = kp()->settings()->value(kRememberEmailKey).toString();
        emailEdit_->setText(rememberedEmail);
        QString rememberedPassword = loadRememberedPasswordFromCredentialStore(rememberedEmail);
        if( rememberedPassword.isEmpty() ) {
            rememberedPassword = kp()->settings()->value(kRememberPasswordKey).toString();
            if( !rememberedPassword.isEmpty() ) {
                saveRememberedPasswordToCredentialStore(rememberedEmail, rememberedPassword);
                kp()->settings()->remove(kRememberPasswordKey);
            }
        }
        passwordEdit_->setText(rememberedPassword);
        if( emailRE.match(rememberedEmail.trimmed()).hasMatch() ) {
            emailOk_ = true;
        }
    }

    // Direct login: show the password field from the start instead of revealing
    // it only after the email is typed. There is no server-side email precheck;
    // the email is just format-validated, so both fields show together. The
    // password *label* is left to the .ui (the new login dialog uses an in-field
    // icon and keeps the text label hidden).
    passwordEdit_->setVisible(true);

    connect( emailEdit_, &QLineEdit::textEdited, this, &LoginService::emailMuokattu);
    connect( passwordEdit_, &QLineEdit::textEdited, this, &LoginService::paivitaTilat);
    connect( loginButton_, &QPushButton::clicked, this, &LoginService::login);
    connect( forgetButton_, &QPushButton::clicked, this, &LoginService::forgetPassword);
    connect( rememberBox_, &QCheckBox::toggled, this, [this] (bool checked) {
        const QString currentEmail = emailEdit_ ? emailEdit_->text().trimmed() : QString();
        const QString storedEmail = kp()->settings()->value(kRememberEmailKey).toString().trimmed();
        if( !checked ) {
            kp()->settings()->setValue(kRememberLoginKey, false);
            kp()->settings()->remove(kRememberEmailKey);
            kp()->settings()->remove(kRememberPasswordKey);
            removeRememberedPasswordFromCredentialStore(currentEmail);
            if( normalizedRememberEmail(storedEmail) != normalizedRememberEmail(currentEmail) ) {
                removeRememberedPasswordFromCredentialStore(storedEmail);
            }
        }
    });
    QTimer::singleShot(0, this, [this]() {
        IntegrationTestLoginAutomation::startIfRequested(
            emailEdit_,
            passwordEdit_,
            messageLabel_,
            automationStarted_,
            emailOk_,
            [this]() { paivitaTilat(); },
            [this](const QVariantMap& map) {
                // Local integration tests authenticate directly against the
                // backend's /auth/login path so they can exercise AUTH_MODE=
                // local_only without depending on a matching Firebase user.
                if( shouldUseDirectPasswordAuth(map) )
                    auth(map);
                else if( map.contains("email") && map.contains("password") && !map.contains("key") )
                    firebaseAuth(map.value("email").toString().trimmed(), map.value("password").toString());
                else
                    auth(map);
            }
        );
    });
    emailEdit_->setPlaceholderText(tr("Kirjoita sähköpostiosoitteesi"));

}

void LoginService::emailMuokattu()
{
    const QString email = emailEdit_->text().trimmed();
    emailOk_ = emailRE.match(email).hasMatch() && !email.endsWith("gmail.co");
    passwordEdit_->setPlaceholderText(QString());
    messageLabel_->hide();
    paivitaTilat();
}


void LoginService::forgetPassword()
{
    QVariantMap map;

    map.insert("email", emailEdit_->text());
    QNetworkAccessManager *mng = kp()->networkManager();

    QNetworkRequest request(QUrl( kp()->pilvi()->pilviLoginOsoite() + "/users") );

    request.setRawHeader("Content-Type","application/json");
    request.setRawHeader("User-Agent", QString(qApp->applicationName() + " " + qApp->applicationVersion()).toUtf8());

    QNetworkReply *reply = mng->post( request, QJsonDocument::fromVariant(map).toJson(QJsonDocument::Compact) );
    connect( reply, &QNetworkReply::finished, this, &LoginService::vaihtoLahti);
}



void LoginService::paivitaTilat()
{
    forgetButton_->setEnabled( emailOk_);

    bool passOk = passwordEdit_->text().length() >= 10;
    loginButton_->setEnabled( emailOk_ && passOk );
    rememberBox_->setEnabled( emailOk_ && passOk );
}

void LoginService::login()
{
    BusyGuard guard;
    if( !beginLoginAttempt() )
        return;

    if( !rememberBox_->isChecked() ) {
        removeRememberedPasswordFromCredentialStore(kp()->settings()->value(kRememberEmailKey).toString());
        removeRememberedPasswordFromCredentialStore(emailEdit_->text().trimmed());
        kp()->settings()->remove(kRememberEmailKey);
        kp()->settings()->remove(kRememberPasswordKey);
    }
    authRetryAttempt_ = 0;
    messageLabel_->hide();

    QVariantMap map;
    map.insert("email", emailEdit_->text().trimmed());
    map.insert("password", passwordEdit_->text());
    map.insert("requestKey", rememberBox_ && rememberBox_->isChecked());
    if( shouldUseDirectPasswordAuth(map) ) {
        auth(map);
        return;
    }

    // Architecture A: let Firebase verify the credentials (and create the gmail
    // account if it does not exist); firebaseVastaus() then posts the idToken to
    // /auth. The password never reaches our backend.
    firebaseAuth(emailEdit_->text().trimmed(), passwordEdit_->text());
}

void LoginService::firebaseAuth(const QString& email, const QString& password, bool signUp)
{
    const QString endpoint = signUp ? QStringLiteral("signUp") : QStringLiteral("signInWithPassword");
    const QUrl url(QStringLiteral("https://identitytoolkit.googleapis.com/v1/accounts:%1?key=%2")
                   .arg(endpoint, QString::fromLatin1(kFirebaseApiKey)));

    QVariantMap body;
    body.insert("email", email);
    body.insert("password", password);
    body.insert("returnSecureToken", true);

    IntegrationTestLog::info("client firebase request endpoint=", endpoint, "email=", email);

    QNetworkRequest request(url);
    request.setRawHeader("Content-Type", "application/json");
    QNetworkReply* reply = kp()->networkManager()->post(request, QJsonDocument::fromVariant(body).toJson(QJsonDocument::Compact));
    reply->setProperty("fbEmail", email);
    reply->setProperty("fbPassword", password);
    reply->setProperty("fbSignUp", signUp);
    connect(reply, &QNetworkReply::finished, this, &LoginService::firebaseVastaus);
}

void LoginService::firebaseVastaus()
{
    QNetworkReply* reply = qobject_cast<QNetworkReply*>(sender());
    if( !reply )
        return;
    reply->deleteLater();

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray vastaus = reply->readAll();
    const bool signUp = reply->property("fbSignUp").toBool();
    const QString email = reply->property("fbEmail").toString();
    const QString password = reply->property("fbPassword").toString();
    const QVariantMap map = QJsonDocument::fromJson(vastaus).toVariant().toMap();

    if( status == 200 ) {
        const QString idToken = map.value("idToken").toString();
        if( idToken.isEmpty() ) {
            showMessageLabel(messageLabel_, tr("Kirjautuminen epäonnistui"), "color: red;");
            finishLoginAttempt();
            return;
        }
        IntegrationTestLog::info("client firebase auth ok signup=", signUp, "email=", email);
        // Send the Firebase idToken to our backend; it verifies the token and
        // creates the local user if needed. Our backend never sees the password.
        QVariantMap authMap;
        authMap.insert("id_token", idToken);
        authMap.insert("requestKey", rememberBox_ && rememberBox_->isChecked());
        authRetryAttempt_ = 0;
        auth(authMap);
        return;
    }

    const QString fbError = map.value("error").toMap().value("message").toString();
    IntegrationTestLog::warning("client firebase auth failed status=", status, "signup=", signUp, "error=", fbError);

    if( !signUp && email.endsWith(QStringLiteral("@gmail.com"), Qt::CaseInsensitive) ) {
        // Sign-in failed for a gmail address. Firebase's email-enumeration
        // protection cannot distinguish "wrong password" from "no account", so
        // try to create the account. signUp reports EMAIL_EXISTS if it already
        // existed (meaning the sign-in failure was a wrong password).
        firebaseAuth(email, password, true);
        return;
    }

    QString viesti = tr("Virheellinen salasana");
    if( fbError.contains("WEAK_PASSWORD") )
        viesti = tr("Salasana on liian heikko (vähintään 6 merkkiä)");
    showMessageLabel(messageLabel_, viesti, "color: red;");
    if( passwordEdit_ )
        passwordEdit_->clear();
    if( rememberBox_ )
        rememberBox_->setChecked(false);
    finishLoginAttempt();
}

void LoginService::keyLogin()
{
    if( kp()->pilvi()->kayttaja() ) {
        return;
    }
    if( !beginLoginAttempt() )
        return;

    if( kp()->settings()->contains("AuthKey") ) {
        QVariantMap map;

        QVariantMap keyMap;
        QStringList keyData = kp()->settings()->value("AuthKey").toString().split(",");
        keyMap.insert("id",keyData.value(0));
        keyMap.insert("secret", keyData.value(1));
        map.insert("key", keyMap);
        map.insert("requestKey",true);
        kp()->settings()->setValue(kRememberLoginKey, true);
        authRetryAttempt_ = 0;

        auth(map);
        return;
    }

    if( !kp()->settings()->value(kRememberLoginKey).toBool() ) {
        finishLoginAttempt();
        return;
    }

    const QString rememberedEmail = emailEdit_
            ? emailEdit_->text().trimmed()
            : kp()->settings()->value(kRememberEmailKey).toString().trimmed();
    QString rememberedPassword = passwordEdit_
            ? passwordEdit_->text()
            : QString();
    if( rememberedPassword.isEmpty() ) {
        rememberedPassword = loadRememberedPasswordFromCredentialStore(rememberedEmail);
    }

    if( !emailRE.match(rememberedEmail).hasMatch() || rememberedPassword.isEmpty() ) {
        finishLoginAttempt();
        return;
    }

    authRetryAttempt_ = 0;
    QVariantMap map;
    map.insert("email", rememberedEmail);
    map.insert("password", rememberedPassword);
    map.insert("requestKey", true);
    if( shouldUseDirectPasswordAuth(map) ) {
        auth(map);
        return;
    }
    // Architecture A: remembered email/password is verified through Firebase too.
    firebaseAuth(rememberedEmail, rememberedPassword);
}

static QString randomUrlSafe(int bytes)
{
    QByteArray raw(bytes, Qt::Uninitialized);
    QRandomGenerator::system()->generate(raw.begin(), raw.end());
    return QString::fromLatin1(raw.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

void LoginService::googleLogin()
{
    debugTrace("googleLogin entered");
    if( !beginLoginAttempt() )
        return;

    // PKCE code verifier + challenge, and an anti-CSRF state.
    googleVerifier_ = randomUrlSafe(48);
    const QByteArray challenge =
            QCryptographicHash::hash(googleVerifier_.toLatin1(), QCryptographicHash::Sha256)
            .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    googleState_ = randomUrlSafe(16);

    // Loopback listener on 127.0.0.1:<random free port> for the OAuth redirect.
    if( googleServer_ ) {
        googleServer_->close();
        googleServer_->deleteLater();
        googleServer_ = nullptr;
    }
    googleServer_ = new QTcpServer(this);
    if( !googleServer_->listen(QHostAddress::LocalHost, 0) ) {
        googleVirhe(loginViesti("Google-kirjautumista ei voitu aloittaa.",
                                "Google-inloggningen kunde inte startas.",
                                "Could not start Google sign-in.",
                                "无法启动 Google 登录。",
                                "Не удалось начать вход через Google.",
                                "Google girişi başlatılamadı.",
                                "Google'i sisselogimist ei õnnestunud alustada.",
                                "ورود با Google آغاز نشد.",
                                "ไม่สามารถเริ่มการเข้าสู่ระบบด้วย Google ได้",
                                "No se pudo iniciar el inicio de sesión con Google.",
                                "Không thể bắt đầu đăng nhập bằng Google."));
        return;
    }
    const quint16 port = googleServer_->serverPort();
    const QString redirect = QStringLiteral("http://127.0.0.1:%1").arg(port);
    connect( googleServer_, &QTcpServer::newConnection, this, [this, redirect]() {
        handleGoogleRedirect(redirect);
    });

    QUrl url(QString::fromLatin1(kGoogleAuthEndpoint));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("response_type"), QStringLiteral("code"));
    q.addQueryItem(QStringLiteral("client_id"), QString::fromLatin1(kGoogleClientId));
    q.addQueryItem(QStringLiteral("redirect_uri"), redirect);
    q.addQueryItem(QStringLiteral("scope"), QStringLiteral("openid email profile"));
    q.addQueryItem(QStringLiteral("code_challenge"), QString::fromLatin1(challenge));
    q.addQueryItem(QStringLiteral("code_challenge_method"), QStringLiteral("S256"));
    q.addQueryItem(QStringLiteral("state"), googleState_);
    q.addQueryItem(QStringLiteral("prompt"), QStringLiteral("select_account"));
    url.setQuery(q);

    showMessageLabel(messageLabel_,
                     loginViesti("Jatka kirjautumista avautuneessa selaimessa…",
                                 "Fortsätt inloggningen i webbläsaren som öppnades…",
                                 "Continue signing in the browser that opened…",
                                 "请在打开的浏览器中继续登录…",
                                 "Продолжите вход в открывшемся браузере…",
                                 "Açılan tarayıcıda girişe devam edin…",
                                 "Jätkake sisselogimist avanenud brauseris…",
                                 "برای ادامه ورود، در مرورگری که باز شد ادامه دهید…",
                                 "ดำเนินการเข้าสู่ระบบต่อในเบราว์เซอร์ที่เปิดขึ้น…",
                                 "Continúa el inicio de sesión en el navegador que se ha abierto…",
                                 "Hãy tiếp tục đăng nhập trong trình duyệt vừa mở…"),
                     "background-color: yellow; color: black;");
    IntegrationTestLog::info("client google login started port=", port);
    debugTrace(QString("before openUrl port=%1").arg(port));
    QDesktopServices::openUrl(url);
    debugTrace("after openUrl");
}

void LoginService::handleGoogleRedirect(const QString& redirectUri)
{
    debugTrace("handleGoogleRedirect entered");
    if( !googleServer_ )
        return;
    QTcpSocket* sock = googleServer_->nextPendingConnection();
    if( !sock )
        return;
    connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
    connect(sock, &QTcpSocket::readyRead, this, [this, sock, redirectUri]() {
        debugTrace("redirect readyRead entered");
        const QByteArray request = sock->readAll();
        const QString firstLine = QString::fromUtf8(request).section(QStringLiteral("\r\n"), 0, 0);
        const QString target = firstLine.section(QLatin1Char(' '), 1, 1); // "/?code=...&state=..."
        const QUrl u(QStringLiteral("http://127.0.0.1") + target);
        const QUrlQuery q(u);
        const QString code = q.queryItemValue(QStringLiteral("code"));
        const QString state = q.queryItemValue(QStringLiteral("state"));
        const QString error = q.queryItemValue(QStringLiteral("error"));

        const QByteArray html =
            "<!doctype html><html><head><meta charset='utf-8'>"
            "<title>AutoBook</title></head>"
            "<body style='font-family:sans-serif;text-align:center;padding:48px;color:#1e3258'>"
            "<h2>AutoBook</h2><p>Voit sulkea t\xC3\xA4m\xC3\xA4n v\xC3\xA4lilehden ja palata AutoBookiin.</p>"
            "</body></html>";
        sock->write("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                    "Connection: close\r\nContent-Length: " + QByteArray::number(html.size())
                    + "\r\n\r\n" + html);
        sock->flush();
        sock->disconnectFromHost();

        if( googleServer_ ) {
            googleServer_->close();
            googleServer_->deleteLater();
            googleServer_ = nullptr;
        }

        if( !error.isEmpty() || code.isEmpty() || state != googleState_ ) {
            IntegrationTestLog::warning("google redirect error=", error, "hasCode=", !code.isEmpty(),
                                        "stateOk=", (state == googleState_));
            googleVirhe(loginViesti("Google-kirjautuminen peruuntui.",
                                    "Google-inloggningen avbröts.",
                                    "Google sign-in was cancelled.",
                                    "Google 登录已取消。",
                                    "Вход через Google отменён.",
                                    "Google girişi iptal edildi.",
                                    "Google'i sisselogimine tühistati.",
                                    "ورود با Google لغو شد.",
                                    "การเข้าสู่ระบบด้วย Google ถูกยกเลิก",
                                    "Se canceló el inicio de sesión con Google.",
                                    "Đăng nhập bằng Google đã bị hủy."));
            return;
        }
        debugTrace("before exchangeGoogleCode");
        exchangeGoogleCode(code, redirectUri);
        debugTrace("after exchangeGoogleCode call");
    });
}

void LoginService::exchangeGoogleCode(const QString& code, const QString& redirectUri)
{
    debugTrace("exchangeGoogleCode entered");
    QNetworkRequest request(QUrl(QString::fromLatin1(kGoogleTokenEndpoint)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    QUrlQuery body;
    body.addQueryItem(QStringLiteral("code"), code);
    body.addQueryItem(QStringLiteral("client_id"), QString::fromLatin1(kGoogleClientId));
    body.addQueryItem(QStringLiteral("client_secret"), QString::fromLatin1(kGoogleClientSecret));
    body.addQueryItem(QStringLiteral("redirect_uri"), redirectUri);
    body.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("authorization_code"));
    body.addQueryItem(QStringLiteral("code_verifier"), googleVerifier_);

    QNetworkReply* reply = kp()->networkManager()->post(request, body.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        debugTrace("token exchange reply finished");
        reply->deleteLater();
        const QVariantMap map = QJsonDocument::fromJson(reply->readAll()).toVariant().toMap();
        const QString accessToken = map.value(QStringLiteral("access_token")).toString();
        if( accessToken.isEmpty() ) {
            IntegrationTestLog::warning("google token exchange failed status=",
                reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt());
            googleVirhe(loginViesti("Google-kirjautuminen epäonnistui.",
                                "Google-inloggningen misslyckades.",
                                "Google sign-in failed.",
                                "Google 登录失败。",
                                "Не удалось войти через Google.",
                                "Google girişi başarısız oldu.",
                                "Google'i sisselogimine ebaõnnestus.",
                                "ورود با Google ناموفق بود.",
                                "การเข้าสู่ระบบด้วย Google ล้มเหลว",
                                "El inicio de sesión con Google falló.",
                                "Đăng nhập bằng Google thất bại."));
            return;
        }
        firebaseSignInWithGoogle(accessToken);
    });
}

void LoginService::firebaseSignInWithGoogle(const QString& googleAccessToken)
{
    const QUrl url(QStringLiteral("https://identitytoolkit.googleapis.com/v1/accounts:signInWithIdp?key=%1")
                   .arg(QString::fromLatin1(kFirebaseApiKey)));
    QVariantMap body;
    body.insert("postBody", QStringLiteral("access_token=%1&providerId=google.com").arg(googleAccessToken));
    body.insert("requestUri", "http://127.0.0.1");
    body.insert("returnIdpCredential", true);
    body.insert("returnSecureToken", true);

    QNetworkRequest request(url);
    request.setRawHeader("Content-Type", "application/json");
    QNetworkReply* reply = kp()->networkManager()->post(request,
        QJsonDocument::fromVariant(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const QVariantMap map = QJsonDocument::fromJson(reply->readAll()).toVariant().toMap();
        const QString idToken = map.value(QStringLiteral("idToken")).toString();
        if( idToken.isEmpty() ) {
            IntegrationTestLog::warning("firebase signInWithIdp failed status=",
                reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt());
            googleVirhe(loginViesti("Google-kirjautuminen epäonnistui.",
                                "Google-inloggningen misslyckades.",
                                "Google sign-in failed.",
                                "Google 登录失败。",
                                "Не удалось войти через Google.",
                                "Google girişi başarısız oldu.",
                                "Google'i sisselogimine ebaõnnestus.",
                                "ورود با Google ناموفق بود.",
                                "การเข้าสู่ระบบด้วย Google ล้มเหลว",
                                "El inicio de sesión con Google falló.",
                                "Đăng nhập bằng Google thất bại."));
            return;
        }
        IntegrationTestLog::info("client google login ok email=", map.value("email").toString());
        QVariantMap authMap;
        authMap.insert("id_token", idToken);
        authMap.insert("requestKey", rememberBox_ && rememberBox_->isChecked());
        authRetryAttempt_ = 0;
        auth(authMap);
    });
}

void LoginService::googleVirhe(const QString& viesti)
{
    finishLoginAttempt();
    showMessageLabel(messageLabel_, viesti, "color: red;");
}

QString LoginService::verkkovirheteksti(QNetworkReply::NetworkError virhe, const QString &virheTeksti = "")
{
    if( virhe == QNetworkReply::ConnectionRefusedError)
        return tr("Palvelin ei juuri nyt ole käytettävissä. Yritä myöhemmin uudelleen.");
    else if( virhe == QNetworkReply::TemporaryNetworkFailureError || virhe == QNetworkReply::NetworkSessionFailedError)
        return("Verkkoon ei saada yhteyttä");
    else if( virhe == QNetworkReply::HostNotFoundError)
        return("Palvelinta ei löydetä. Tarkasta verkkoyhteys.");
    else if( virhe == QNetworkReply::InternalServerError ||
             virhe == QNetworkReply::ServiceUnavailableError ||
             virhe == QNetworkReply::UnknownServerError)
        return tr("Palvelu on tilapäisesti poissa käytöstä.");
    else
        return tr("Palvelinyhteydessä on virhe (%1: %2)").arg(virhe).arg(virheTeksti);
}

void LoginService::loginVastaus()
{
    kp()->odotusKursori(false);

    QNetworkReply* reply = qobject_cast<QNetworkReply*>( sender() );
    if( reply ) reply->deleteLater();
    logHttpReply("client auth response", reply);
    const int status = reply ? reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() : 0;
    const QByteArray vastaus = reply ? reply->readAll() : QByteArray();
    const QString palvelinVirhe = serverErrorTextFromBody(vastaus);
    if( reply && reply->error() != QNetworkReply::NoError && status <= 0 ) {
        finishLoginAttempt();
        return;
    }
    QWidget* myParent = qobject_cast<QWidget*>(parent());
    const bool keyLogin = pendingAuthMap_.contains("key");
    const bool requestKey = pendingAuthMap_.value("requestKey").toBool();

    if( status == 401) {
        if( keyLogin ) {
            removeRememberedPasswordFromCredentialStore(kp()->settings()->value(kRememberEmailKey).toString());
            kp()->settings()->remove("AuthKey");
            kp()->settings()->remove(kRememberEmailKey);
            kp()->settings()->remove(kRememberPasswordKey);
        }
        kp()->settings()->setValue(kRememberLoginKey, false);
        authRetryAttempt_ = 0;
        pendingAuthMap_.clear();
        IntegrationTestLog::warning("client login failed status=401");
        showMessageLabel(messageLabel_, tr("Virheellinen salasana"), "color: red;");
        if( passwordEdit_ )
            passwordEdit_->clear();
        if( rememberBox_ ) {
            rememberBox_->setChecked(false);
        }
        finishLoginAttempt();
        return;
    }

    if( status == 429 ) {
        authRetryAttempt_ = 0;
        pendingAuthMap_.clear();
        IntegrationTestLog::warning("client login failed status=429");
        showMessageLabel(messageLabel_,
                         tr("Liian monta kirjautumisyritystä. Yritä myöhemmin uudelleen."),
                         "color: red;");
        if( passwordEdit_ )
            passwordEdit_->clear();
        finishLoginAttempt();
        return;
    }

    // 5xx: verkkovirhe() on jo kertonut syyn kirjautumisruudussa. Ei toista
    // ilmoitusta, eikä salasanaa tai muistamista nollata palvelimen häiriön takia.
    if( status >= 500 ) {
        authRetryAttempt_ = 0;
        pendingAuthMap_.clear();
        IntegrationTestLog::warning("client login failed status=", status);
        finishLoginAttempt();
        return;
    }

    if( status != 200) {
        kp()->settings()->setValue(kRememberLoginKey, false);
        authRetryAttempt_ = 0;
        pendingAuthMap_.clear();
        IntegrationTestLog::warning("client login failed status=", status);
        QMessageBox::critical(myParent, tr("Virhe kirjautumisessa"),
                              tr("Palvelin ilmoitti virheen %1").arg(status));
        if( passwordEdit_ )
            passwordEdit_->clear();
        if( rememberBox_ ) {
            rememberBox_->setChecked(false);
        }
        finishLoginAttempt();
        return;
    }

    QJsonDocument doc = QJsonDocument::fromJson( vastaus );
    QVariantMap map = doc.toVariant().toMap();

    if( map.contains("request2fa")) {
        authRetryAttempt_ = 0;
        IntegrationTestLog::info("client login requires 2fa");
        request2fa(map);
    } else {
        const QVariantMap userMap = map.value("user").toMap();
        const QString rememberedEmail = !pendingAuthMap_.value("email").toString().trimmed().isEmpty()
                ? pendingAuthMap_.value("email").toString().trimmed()
                : userMap.value("email").toString().trimmed();

        if( !requestKey ) {
            removeRememberedPasswordFromCredentialStore(kp()->settings()->value(kRememberEmailKey).toString());
            kp()->settings()->remove("AuthKey");
            kp()->settings()->remove(kRememberEmailKey);
            kp()->settings()->remove(kRememberPasswordKey);
        } else {
            kp()->settings()->setValue(kRememberLoginKey, true);
            if( !rememberedEmail.isEmpty() ) {
                kp()->settings()->setValue(kRememberEmailKey, rememberedEmail);
            }
            if( pendingAuthMap_.contains("email") && pendingAuthMap_.contains("password") ) {
                saveRememberedPasswordToCredentialStore(rememberedEmail,
                                                        pendingAuthMap_.value("password").toString());
                kp()->settings()->remove(kRememberPasswordKey);
            }
        }
        authRetryAttempt_ = 0;
        pendingAuthMap_.clear();
        int viimeisin = kp()->settings()->value("Viimeisin").toInt();

        // Only auto-open the last-used cloud book if the freshly logged-in user
        // still has it in their cloud list. If they have no books at all, or just
        // logged in with a different account (e.g. a new Google account) than the
        // one that saved "Viimeisin", attempting to open it would return 403 and
        // pop a scary "no permission to open the book" dialog even though the user
        // simply has nothing to open. In that case skip the auto-open and just
        // show the start page / cloud list. The 403 dialog then only appears when
        // the user actively opens a book that genuinely fails to load.
        bool viimeisinKaytettavissa = false;
        if( viimeisin ) {
            const QVariantList pilvet = map.value("clouds").toList();
            for( const QVariant& p : pilvet ) {
                if( p.toMap().value("id").toInt() == viimeisin ) {
                    viimeisinKaytettavissa = true;
                    break;
                }
            }
        }

        const int automationCloudId = IntegrationTestLoginAutomation::resolveOpenCloudId(map);
        const int avattavaPilvi = automationCloudId ? automationCloudId :
                                  (viimeisin && viimeisinKaytettavissa && !kp()->yhteysModel() ? viimeisin : 0);
        IntegrationTestLog::info("client login ok user=", map.value("user").toMap().value("id").toInt(),
                                 "clouds=", map.value("clouds").toList().size(),
                                 "openCloud=", avattavaPilvi);

        // Kirjaudutaan. Avaaminen joko heti (normaalisti) tai vasta myöhemmin
        // kutsujan pyynnöstä (deferCloudOpen_ -- ks. TervetuloDialogi), jotta
        // kirjanpidon avaaminen ei laukea ennen kuin pääikkuna on olemassa.
        if( deferCloudOpen_ ) {
            pendingCloudId_ = avattavaPilvi;
            kp()->pilvi()->kirjautuminen( map, 0);
        } else {
            kp()->pilvi()->kirjautuminen( map, avattavaPilvi);
        }

        emailEdit_->clear();
        if( passwordEdit_ ) {
            passwordEdit_->clear();
            passwordEdit_->hide();
        }
        if( passwordLabel_ )
            passwordLabel_->hide();
        finishLoginAttempt();

    }
}

void LoginService::request2fa(const QVariantMap &map)
{
    QWidget* myParent = qobject_cast<QWidget*>(parent());
    KaksivaiheDialog dlg(myParent);
    const QString code = dlg.askCode( map.value("name").toString() );
    if( !code.isEmpty()) {
        IntegrationTestLog::info("client 2fa code submitted");
        QVariantMap tmap;
        tmap.insert("code", code);
        tmap.insert("key", map.value("request2fa"));
        tmap.insert("requestKey", map.value("requestKey").toBool());
        authRetryAttempt_ = 0;

        auth(tmap);
    } else {
        finishLoginAttempt();
    }

}

bool LoginService::onkoUudelleenYritettavaVirhe(QNetworkReply::NetworkError virhe) const
{
    return virhe == QNetworkReply::TemporaryNetworkFailureError ||
           virhe == QNetworkReply::NetworkSessionFailedError ||
           virhe == QNetworkReply::InternalServerError ||
           virhe == QNetworkReply::ServiceUnavailableError ||
           virhe == QNetworkReply::UnknownServerError;
}

void LoginService::ajoitaKirjautuminenUudelleen()
{
    // Auto-retry disabled by request: a failed sign-in must NOT keep hammering
    // the server on a timer. Show the message once and let the user retry
    // manually. (Covers every retry path, including HTTP 5xx / service
    // unavailable from a cold or down backend.)
    showMessageLabel(messageLabel_,
                     loginViesti("Palvelin ei juuri nyt ole käytettävissä. Yritä myöhemmin uudelleen.",
                                 "Servern är inte tillgänglig just nu. Försök igen senare.",
                                 "The server is not available right now. Please try again later.",
                                 "服务器暂时不可用，请稍后重试。",
                                 "Сервер сейчас недоступен. Повторите попытку позже.",
                                 "Sunucu şu anda kullanılamıyor. Lütfen daha sonra tekrar deneyin.",
                                 "Server pole praegu saadaval. Proovige hiljem uuesti.",
                                 "سرور در حال حاضر در دسترس نیست. لطفاً بعداً دوباره تلاش کنید.",
                                 "เซิร์ฟเวอร์ไม่พร้อมใช้งานในขณะนี้ กรุณาลองใหม่ภายหลัง",
                                 "El servidor no está disponible en este momento. Inténtalo de nuevo más tarde.",
                                 "Máy chủ hiện không khả dụng. Vui lòng thử lại sau."),
                     "background-color: yellow; color: black;");
}

void LoginService::verkkovirhe(QNetworkReply::NetworkError virhe)
{    
    QNetworkReply* reply = qobject_cast<QNetworkReply*>(sender());
    if( reply ) {
        IntegrationTestLog::warning("client network error",
                                    " url=", replyUrlString(reply),
                                    " status=", reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),
                                    " error=", virhe,
                                    " errorString=", reply->errorString(),
                                    " body=", bodySnippet(reply->peek(512)));
    }
    // Käyttäjän oma verkko poikki: älä väitä palvelinta epäkäytettäväksi.
    if( virhe < QNetworkReply::ContentAccessDenied &&
        ( PilviKysely::eiVerkkoyhteytta() ||
          virhe == QNetworkReply::TemporaryNetworkFailureError ||
          virhe == QNetworkReply::NetworkSessionFailedError ) ) {
        showMessageLabel(messageLabel_,
                         loginViesti("Tietokoneesi ei ole yhteydessä internetiin. Tarkista verkkoyhteys ja yritä uudelleen.",
                                     "Datorn är inte ansluten till internet. Kontrollera nätverksanslutningen och försök igen.",
                                     "Your computer is not connected to the internet. Check your network connection and try again.",
                                     "你的电脑未连接到互联网。请检查网络连接后重试。",
                                     "Компьютер не подключён к интернету. Проверьте сетевое подключение и повторите попытку.",
                                     "Bilgisayarınız internete bağlı değil. Ağ bağlantınızı kontrol edip tekrar deneyin.",
                                     "Teie arvuti pole internetiga ühendatud. Kontrollige võrguühendust ja proovige uuesti.",
                                     "رایانه شما به اینترنت متصل نیست. اتصال شبکه را بررسی کرده و دوباره تلاش کنید.",
                                     "คอมพิวเตอร์ของคุณไม่ได้เชื่อมต่ออินเทอร์เน็ต กรุณาตรวจสอบการเชื่อมต่อเครือข่ายแล้วลองใหม่",
                                     "Tu equipo no está conectado a internet. Comprueba la conexión de red e inténtalo de nuevo.",
                                     "Máy tính của bạn chưa kết nối internet. Hãy kiểm tra kết nối mạng và thử lại."),
                         "background-color: yellow; color: black;");
        finishLoginAttempt();
        return;
    }
    // HTTP 500 = virhe palvelimen käsittelyssä, ei "palvelin poissa käytöstä".
    if( virhe == QNetworkReply::InternalServerError ) {
        showMessageLabel(messageLabel_,
                         loginViesti("Palvelimella tapahtui virhe kirjautumisessa. Yritä uudelleen; jos virhe toistuu, ota yhteyttä tukeen.",
                                     "Ett serverfel uppstod vid inloggningen. Försök igen; kontakta supporten om felet kvarstår.",
                                     "The server ran into an error while signing you in. Try again; if it keeps happening, contact support.",
                                     "服务器在处理登录时出错。请重试；如果反复出现，请联系客服。",
                                     "При входе на сервере произошла ошибка. Повторите попытку; если ошибка повторяется, обратитесь в поддержку.",
                                     "Oturum açılırken sunucuda bir hata oluştu. Tekrar deneyin; sorun sürerse destekle iletişime geçin.",
                                     "Sisselogimisel tekkis serveris viga. Proovige uuesti; kui viga kordub, võtke ühendust toega.",
                                     "هنگام ورود، خطایی در سرور رخ داد. دوباره تلاش کنید؛ اگر تکرار شد با پشتیبانی تماس بگیرید.",
                                     "เกิดข้อผิดพลาดที่เซิร์ฟเวอร์ระหว่างเข้าสู่ระบบ กรุณาลองใหม่ หากยังเกิดซ้ำโปรดติดต่อฝ่ายสนับสนุน",
                                     "Se produjo un error en el servidor al iniciar sesión. Inténtalo de nuevo; si se repite, contacta con soporte.",
                                     "Máy chủ gặp lỗi khi đăng nhập. Hãy thử lại; nếu lỗi lặp lại, vui lòng liên hệ hỗ trợ."),
                         "background-color: yellow; color: black;");
        finishLoginAttempt();
        return;
    }
    if( onkoUudelleenYritettavaVirhe(virhe) ) {
        ajoitaKirjautuminenUudelleen();
        return;
    }

    const QString palvelinVirhe = serverErrorTextFromReply(reply);
    const QString displayTxt = palvelinVirhe.isEmpty()
                                   ? verkkovirheteksti(virhe, reply ? reply->errorString() : QString())
                                   : palvelinVirhe;

    qWarning() << "LoginService verkkovirhe " << virhe << " " << displayTxt;

    showMessageLabel(messageLabel_,
                     displayTxt,
                     palvelinVirhe.isEmpty() ? "background-color: yellow; color: black;"
                                             : "color: red;");
    finishLoginAttempt();
}

bool LoginService::beginLoginAttempt()
{
    if( loginInProgress_ ) {
        IntegrationTestLog::warning("client login ignored because another login is in progress");
        return false;
    }
    loginInProgress_ = true;
    return true;
}

void LoginService::finishLoginAttempt()
{
    loginInProgress_ = false;
}

void LoginService::vaihtoLahti()
{
    QWidget* myParent = qobject_cast<QWidget*>(parent());
    QNetworkReply *reply = qobject_cast<QNetworkReply*>( sender());
    reply->deleteLater();
    if( reply->error()) {
        QMessageBox::critical(myParent, tr("Salasanan vaihtaminen epäonnistui"),
            tr("Salasanan vaihtopyynnön lähettäminen palvelimelle epäonnistui "
               "tietoliikennevirheen %1 takia.\n\n"
               "Yritä myöhemmin uudelleen").arg( reply->error() ));
        return;
    }
    QMessageBox::information(myParent, tr("Salasanan palauttaminen"),
                 tr("Sähköpostiisi on lähetetty linkki, jonka avulla "
                    "voit vaihtaa salasanan."));

}

void LoginService::kirjauduttu(PilviKayttaja kayttaja)
{
    if( kayttaja ) {
        emit logged(kayttaja);
    }
}

void LoginService::auth(QVariantMap map, bool resetRetry)
{
    if( resetRetry ) {
        authRetryAttempt_ = 0;
    }
    pendingAuthMap_ = map;
    QNetworkReply* reply = startAuthRequest(kp()->pilvi()->pilviLoginOsoite(), map, false);
    connect( reply, &QNetworkReply::errorOccurred, this, &LoginService::verkkovirhe);
    connect( reply, &QNetworkReply::finished, this, &LoginService::loginVastaus);
}




QRegularExpression LoginService::emailRE{QRegularExpression(R"(^[A-Z0-9a-z._%+-]+@[A-Za-z0-9.-]+[.][A-Za-z]{2,64}$)", QRegularExpression::UseUnicodePropertiesOption)};

