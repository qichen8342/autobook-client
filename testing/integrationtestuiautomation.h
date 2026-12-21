#ifndef INTEGRATIONTESTUIAUTOMATION_H
#define INTEGRATIONTESTUIAUTOMATION_H

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

class QWidget;
class QTimer;
class KitupiikkiIkkuna;
class AloitusSivu;

class IntegrationTestUiAutomation : public QObject
{
    Q_OBJECT
public:
    explicit IntegrationTestUiAutomation(KitupiikkiIkkuna* window);

    void attach();
    void switchCloudFromHome(int pilviId);
    void runUiButtonSequence();
    void exportUiMap();

private:
    AloitusSivu* homePage() const;
    static bool pointLooksUsable(QWidget* window, const QPoint& globalPoint);
    bool clickWidget(QWidget* widget, const QString& logId) const;
    void awaitDialog(const QString& className, const QString& logId, int attempt = 0);
    QString toolbarLogId(int sivu) const;
    QVariantMap toolbarSnapshot() const;
    QVariantMap widgetTarget(QWidget* widget, const QString& logId) const;
    QVariantList cloudTargets() const;
    QVariantMap homeSnapshot() const;
    void activateCloud(int cloudId);
    void activateCloudAttempt(int cloudId, int attempt);
    QString uiMapPath() const;

    KitupiikkiIkkuna* window_ = nullptr;
    bool toolbarSequenceStarted_ = false;
    bool homeButtonSequenceStarted_ = false;
    QTimer* uiMapTimer_ = nullptr;
};

#endif // INTEGRATIONTESTUIAUTOMATION_H
