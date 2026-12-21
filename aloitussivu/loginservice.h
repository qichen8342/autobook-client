#ifndef LOGINSERVICE_H
#define LOGINSERVICE_H

#include <QObject>
#include <QRegularExpression>
#include <QNetworkReply>
#include "pilvi/pilvikayttaja.h"

class QLineEdit;
class QPushButton;
class QCheckBox;
class QLabel;
class QTcpServer;
class QWidget;

class LoginService : public QObject
{
    Q_OBJECT
public:
    explicit LoginService(QWidget *parent = nullptr);

    void registerWidgets( QLineEdit* emailEdit, QLineEdit* passwordEdit,
                          QLabel* messageLabel, QCheckBox* rememberBox,
                          QPushButton* loginButon, QPushButton* forgotButton,
                          QLabel* passwordLabel);

    void keyLogin();

    // Sign in with a Google account: opens the system browser (OAuth loopback),
    // exchanges the code for a Google token, turns it into a Firebase idToken via
    // signInWithIdp, then runs the normal backend /auth flow.
    void googleLogin();

    // When set, a successful login authenticates the user but does NOT open
    // the last-used cloud book yet (PilviModel::kirjautuminen runs with
    // avaaPilvi=0). The caller reads pendingCloudId() afterwards and opens
    // the book itself once it is safe to do so (see TervetuloDialogi, used
    // before the main window exists). Off by default so AloitusSivu's
    // in-window login keeps opening the book immediately, as before.
    void setDeferCloudOpen(bool defer) { deferCloudOpen_ = defer; }
    int pendingCloudId() const { return pendingCloudId_; }

    static QString verkkovirheteksti(QNetworkReply::NetworkError virhe, const QString &virheTeksti);

signals:
    void logged(PilviKayttaja kayttaja);    


private:
    void emailMuokattu();
    void paivitaTilat();

    void login();
    void loginVastaus();

    // Architecture A: authenticate directly with Firebase (Google verifies the
    // email+password, and creates the gmail account if it does not exist yet),
    // then send the resulting Firebase idToken to our backend. The backend never
    // sees the password.
    void firebaseAuth(const QString& email, const QString& password, bool signUp = false);
    void firebaseVastaus();

    void request2fa(const QVariantMap& map);

    void forgetPassword();
    void verkkovirhe(QNetworkReply::NetworkError virhe);
    void vaihtoLahti();

    void kirjauduttu(PilviKayttaja kayttaja);

    void auth(QVariantMap map, bool resetRetry = true);
    bool onkoUudelleenYritettavaVirhe(QNetworkReply::NetworkError virhe) const;
    void ajoitaKirjautuminenUudelleen();

    // Google OAuth (loopback) helpers.
    void handleGoogleRedirect(const QString& redirectUri);
    void exchangeGoogleCode(const QString& code, const QString& redirectUri);
    void firebaseSignInWithGoogle(const QString& googleAccessToken);
    void googleVirhe(const QString& viesti);
    QWidget* loginWindow() const;
    void restoreLoginWindowAfterExternalAuth();
    bool beginLoginAttempt();
    void finishLoginAttempt();



protected:
    QLineEdit* emailEdit_ = nullptr;
    QLineEdit* passwordEdit_ = nullptr;
    QLabel* messageLabel_ = nullptr;
    QCheckBox* rememberBox_ = nullptr;
    QPushButton* loginButton_ = nullptr;
    QPushButton* forgetButton_ = nullptr;
    QLabel* passwordLabel_ = nullptr;

private:
    bool emailOk_ = false;
    bool automationStarted_ = false;
    int authRetryAttempt_ = 0;
    QVariantMap pendingAuthMap_;

    QTcpServer* googleServer_ = nullptr;
    QString googleVerifier_;
    QString googleState_;

    bool deferCloudOpen_ = false;
    int pendingCloudId_ = 0;
    bool loginInProgress_ = false;


public:
    static QRegularExpression emailRE;

};

#endif // LOGINSERVICE_H
