#ifndef INTEGRATIONTESTCONTROLLER_H
#define INTEGRATIONTESTCONTROLLER_H

#include <QObject>

class Kirjanpito;
class KitupiikkiIkkuna;

class IntegrationTestController : public QObject
{
    Q_OBJECT
public:
    IntegrationTestController(Kirjanpito* kirjanpito, KitupiikkiIkkuna* window);

    void attach();

private:
    void handleLoginStateChanged();
    void handleDatabaseChanged();
    void scheduleOpenFirstCloudIfNeeded(int delayMs = 0);
    void tryOpenFirstCloud();

    Kirjanpito* kirjanpito_ = nullptr;
    KitupiikkiIkkuna* window_ = nullptr;

    bool attached_ = false;
    bool switchScheduled_ = false;
    bool uiButtonsScheduled_ = false;
    bool tositeScheduled_ = false;
    bool statementScheduled_ = false;
    bool payrollScheduled_ = false;
    bool systemImportScheduled_ = false;
    bool purchaseInvoiceScheduled_ = false;
    bool salesInvoiceScheduled_ = false;
    bool vatReportingScheduled_ = false;
    bool settingsLanguageScheduled_ = false;
    bool cloudCreateWizardScheduled_ = false;
    bool localCreateScheduled_ = false;
    bool systemSwitchScheduled_ = false;
    bool einvoiceScheduled_ = false;
    bool uiTarkistusScheduled_ = false;
    bool kokonaistestiScheduled_ = false;
    bool lookupScheduled_ = false;
    bool webCreateScheduled_ = false;
    bool vatCorrectionScheduled_ = false;
    bool uiCheckScheduled_ = false;
    bool settingsSweepScheduled_ = false;
    bool buttonScanScheduled_ = false;
    bool permissionsScheduled_ = false;
    bool openFirstCloudScheduled_ = false;
    bool openFirstCloudAttempted_ = false;
};

#endif // INTEGRATIONTESTCONTROLLER_H
