#ifndef INTEGRATIONTESTHOOKS_H
#define INTEGRATIONTESTHOOKS_H

#include <QString>

class QCommandLineParser;

class IntegrationTestHooks
{
public:
    static void addCommandLineOptions(QCommandLineParser& parser);
    static void initialize(const QCommandLineParser& parser);

    static bool hooksEnabled();
    static bool mode();
    static bool requested();

    static QString email();
    static QString password();
    static int openCloudId();
    static int switchCloudId();
    static bool openFirstCloud();
    static int openTositeId();
    static QString openStatementDate();
    static QString payrollStressPath();
    static QString systemImportPayloadPath();
    static QString purchaseInvoiceStressPath();
    static QString salesInvoiceStressPath();
    static QString vatStressPath();
    static QString settingsLanguageStressPath();
    static QString vatCorrectionPeriod();
    static QString uiCheck();
    static bool cloudCreateWizardRequested();
    static bool cloudCreateFullRequested();
    static bool localCreateFullRequested();
    static QString systemSwitch();
    static bool cloudCreateWebRequested();
    static QString cloudCreateExistingEmail();
    static QString cloudCreateMissingEmail();
    static bool settingsSweepRequested();
    static bool buttonScanRequested();
    static bool permissionsRequested();
    static bool uiButtons();
    static bool debugUi();
    static QString uiMapFile();
    static bool skipWelcome();

private:
    struct Options {
        bool hooksEnabled = false;
        bool mode = false;
        bool requested = false;
        QString email;
        QString password;
        int openCloudId = 0;
        int switchCloudId = 0;
        bool openFirstCloud = false;
        int openTositeId = 0;
        QString openStatementDate;
        QString payrollStressPath;
        QString systemImportPayloadPath;
        QString purchaseInvoiceStressPath;
        QString salesInvoiceStressPath;
        QString vatStressPath;
        QString settingsLanguageStressPath;
        QString vatCorrectionPeriod;
        QString uiCheck;
        bool cloudCreateWizard = false;
        bool cloudCreateFull = false;
        bool localCreateFull = false;
        QString systemSwitch;
        bool cloudCreateWeb = false;
        QString cloudCreateExistingEmail;
        QString cloudCreateMissingEmail;
        bool settingsSweep = false;
        bool buttonScan = false;
        bool permissions = false;
        bool uiButtons = false;
        bool debugUi = false;
        QString uiMapFile;
        bool skipWelcome = false;
    };

    static int parsePositiveInt(const QString& value);

    static Options options_;
};

#endif // INTEGRATIONTESTHOOKS_H
