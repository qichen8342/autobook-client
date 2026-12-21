#ifndef INTEGRATIONTESTLOGINAUTOMATION_H
#define INTEGRATIONTESTLOGINAUTOMATION_H

#include <functional>
#include <QVariantMap>

class QLineEdit;
class QLabel;

class IntegrationTestLoginAutomation
{
public:
    static bool startIfRequested(QLineEdit* emailEdit,
                                 QLineEdit* passwordEdit,
                                 QLabel* messageLabel,
                                 bool& automationStarted,
                                 bool& emailOk,
                                 const std::function<void()>& updateStates,
                                 const std::function<void(const QVariantMap&)>& auth);

    static int resolveOpenCloudId(const QVariantMap& loginReply);
};

#endif // INTEGRATIONTESTLOGINAUTOMATION_H
