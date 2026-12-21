#include "integrationtestloginautomation.h"

#include <QLabel>
#include <QLineEdit>

#include "integrationtesthooks.h"
#include "integrationtestlog.h"

bool IntegrationTestLoginAutomation::startIfRequested(QLineEdit* emailEdit,
                                                      QLineEdit* passwordEdit,
                                                      QLabel* messageLabel,
                                                      bool& automationStarted,
                                                      bool& emailOk,
                                                      const std::function<void()>& updateStates,
                                                      const std::function<void(const QVariantMap&)>& auth)
{
    if( automationStarted || !emailEdit || !passwordEdit || !IntegrationTestHooks::mode() ) {
        return false;
    }

    const QString email = IntegrationTestHooks::email().trimmed();
    const QString password = IntegrationTestHooks::password();
    if( email.isEmpty() || password.isEmpty() ) {
        return false;
    }

    automationStarted = true;
    emailEdit->setText(email);
    passwordEdit->setText(password);
    emailOk = true;
    if( updateStates ) {
        updateStates();
    }
    if( messageLabel ) {
        messageLabel->hide();
    }

    IntegrationTestLog::info("client auto-login start email=", email);

    QVariantMap map;
    map.insert("email", email);
    map.insert("password", password);
    map.insert("requestKey", false);
    if( auth ) {
        auth(map);
    }
    return true;
}

int IntegrationTestLoginAutomation::resolveOpenCloudId(const QVariantMap& loginReply)
{
    const int forcedCloudId = IntegrationTestHooks::openCloudId();
    if( forcedCloudId > 0 ) {
        return forcedCloudId;
    }

    if( IntegrationTestHooks::openFirstCloud() ) {
        const QVariantList clouds = loginReply.value("clouds").toList();
        if( !clouds.isEmpty() ) {
            return clouds.first().toMap().value("id").toInt();
        }
    }

    return 0;
}
