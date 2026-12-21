#include "integrationtesthooks.h"

#include <QCommandLineParser>

#include "integrationtestlog.h"

IntegrationTestHooks::Options IntegrationTestHooks::options_;

void IntegrationTestHooks::addCommandLineOptions(QCommandLineParser& parser)
{
    parser.addOptions({
                          {"enable-test-hooks",
                           "Salli integraatiotestien testikoukut"},
                          {"disable-test-hooks",
                           "Pakota normaali ohjelmavirta ja ohita integraatiotestien testikoukut"}
                      });
    parser.addOptions({
                          {"test-email",
                           "Paikallisen integraatiotestin kirjautumissahkoposti",
                           "email",
                           QString()},
                          {"test-password",
                           "Paikallisen integraatiotestin salasana",
                           "password",
                           QString()},
                          {"test-open-cloud",
                           "Avaa annettu pilvikirjanpito kirjautumisen jalkeen",
                           "id",
                           QString()},
                          {"test-switch-cloud",
                           "Vaihda annettuun pilvikirjanpitoon ensimmaisen avauksen jalkeen",
                           "id",
                           QString()},
                          {"test-open-first-cloud",
                           "Avaa ensimmainen pilvikirjanpito kirjautumisen jalkeen"},
                          {"test-open-tosite",
                           "Avaa annettu tosite kirjautumisen ja pilven avaamisen jalkeen",
                           "id",
                           QString()},
                          {"test-open-statement",
                           "Avaa annettu tilinpaatosaineisto kirjautumisen ja pilven avaamisen jalkeen",
                           "date",
                           QString()},
                          {"test-payroll-stress",
                           "Ajaa integraatiotestin palkkakirjauskuorman annetusta JSON-tiedostosta",
                           "path",
                           QString()},
                          {"test-system-import-payload",
                           "Ajaa integraatiotestin jarjestelmatuonnin annetusta JSON-tiedostosta",
                           "path",
                           QString()},
                          {"test-purchase-invoice-stress",
                           "Ajaa integraatiotestin ostolaskukuorman annetusta JSON-tiedostosta",
                           "path",
                           QString()},
                          {"test-sales-invoice-stress",
                           "Ajaa integraatiotestin myyntilaskukuorman annetusta JSON-tiedostosta",
                           "path",
                           QString()},
                          {"test-vat-stress",
                           "Ajaa integraatiotestin alv-ilmoituskuorman annetusta JSON-tiedostosta",
                           "path",
                           QString()},
                          {"test-vat-correction",
                           "Ajaa alv-korjauksen (laskenta + korvaava ilmoitus) annetulle kauden loppupaivalle yyyy-MM-dd",
                           "date",
                           QString()},
                          {"test-ui-check",
                           "Yhteistestin tarkistus: home | switch:<pilvi> | settingkey | delete | newbook | inventory[:date]",
                           "mode",
                           QString()},
                          {"test-settings-language-stress",
                           "Ajaa integraatiotestin kielenvaihtokuorman annetusta JSON-tiedostosta",
                           "path",
                           QString()},
                          {"test-cloud-create-web",
                           "Luo pilvikirjanpidon verkkolomakkeella (new-book), avaa ja poistaa sen"},
                          {"test-system-switch",
                           "Järjestelmäkonsolista kaksoisklikataan annetun nimistä kirjanpitoa ja tarkistetaan, ettei konsoli jää tyhjäksi",
                           "name"},
                          {"test-local-create-full",
                           "Luo velholla paikallisen kirjanpidon, avaa ja poistaa sen"},
                          {"test-cloud-create-full",
                           "Luo velholla pilvikirjanpidon loppuun asti, avaa sen ja poistaa sen (yhdessä test-cloud-create-wizardin kanssa)"},
                          {"test-cloud-create-wizard",
                           "Avaa uuden pilvikirjanpidon tiedot-sivun ja tarkistaa Google-sahkopostin pakotuksen"},
                          {"test-cloud-create-existing-email",
                           "Kayttaa annettua olemassa olevaa Google-sahkopostia uuden pilvikirjanpidon velhon onnistumisrajauksessa",
                           "email",
                           QString()},
                          {"test-cloud-create-missing-email",
                           "Kayttaa annettua puuttuvaa Google-sahkopostia uuden pilvikirjanpidon velhon estorajauksessa",
                           "email",
                           QString()},
                          {"test-settings-sweep",
                           "Kayo lapi kaikki asetussivut ja tarkistaa ettei ikkuna leveny ja etta tilikartan nimet kaannetaan"},
                          {"test-button-scan",
                           "Kayo lapi kaikki paasivut ja asetussivut ja luetteloi jokaisen napit (regressiotarkistus)"},
                          {"test-permissions",
                           "Avaa kayttooikeussivun ja tarkistaa etta jasenlista latautuu ja oikeudet valittyvat"},
                          {"test-ui-buttons",
                           "Ajaa paikallisessa integraatiotestissa oikeita UI-painalluksia ja sulkee avatut valintaikkunat"},
                          {"test-debug-ui",
                           "Kirjoittaa integraatiotestin UI-ohjauksen ajoitus- ja tilalokia tarkempaa vianrajausta varten"},
                          {"test-ui-map-file",
                           "Kirjoittaa integraatiotestin UI-kohteiden ruutukoordinaatit annettuun JSON-tiedostoon",
                           "path",
                           QString()},
                          {"test-skip-welcome",
                           "Ohita tervetulodialogi paikallisessa integraatiotestissa"}
                      });
}

void IntegrationTestHooks::initialize(const QCommandLineParser& parser)
{
    Options parsed;
    const QString emailRequested = parser.value("test-email").trimmed();
    const QString passwordRequested = parser.value("test-password");
    const QString openCloudRequested = parser.value("test-open-cloud").trimmed();
    const QString switchCloudRequested = parser.value("test-switch-cloud").trimmed();
    const QString openTositeRequested = parser.value("test-open-tosite").trimmed();
    const QString openStatementRequested = parser.value("test-open-statement").trimmed();
    const QString payrollStressRequested = parser.value("test-payroll-stress").trimmed();
    const QString systemImportPayloadRequested = parser.value("test-system-import-payload").trimmed();
    const QString purchaseInvoiceStressRequested = parser.value("test-purchase-invoice-stress").trimmed();
    const QString salesInvoiceStressRequested = parser.value("test-sales-invoice-stress").trimmed();
    const QString vatStressRequested = parser.value("test-vat-stress").trimmed();
    const QString settingsLanguageStressRequested = parser.value("test-settings-language-stress").trimmed();
    const QString vatCorrectionRequested = parser.value("test-vat-correction").trimmed();
    const QString uiCheckRequested = parser.value("test-ui-check").trimmed();
    const bool cloudCreateWizardRequested = parser.isSet("test-cloud-create-wizard");
    const bool cloudCreateFullRequested = parser.isSet("test-cloud-create-full");
    const bool localCreateFullRequested = parser.isSet("test-local-create-full");
    const QString systemSwitchRequested = parser.value("test-system-switch").trimmed();
    const bool cloudCreateWebRequested = parser.isSet("test-cloud-create-web");
    const QString cloudCreateExistingEmailRequested = parser.value("test-cloud-create-existing-email").trimmed();
    const QString cloudCreateMissingEmailRequested = parser.value("test-cloud-create-missing-email").trimmed();
    const bool settingsSweepRequested = parser.isSet("test-settings-sweep");
    const bool buttonScanRequested = parser.isSet("test-button-scan");
    const bool permissionsRequested = parser.isSet("test-permissions");
    const QString uiMapFileRequested = parser.value("test-ui-map-file").trimmed();
    const bool uiButtonsRequested = parser.isSet("test-ui-buttons");
    const bool debugUiRequested = parser.isSet("test-debug-ui");
    const bool openFirstCloudRequested = parser.isSet("test-open-first-cloud");
    const bool skipWelcomeRequested = parser.isSet("test-skip-welcome");

    parsed.requested =
            !emailRequested.isEmpty() ||
            !passwordRequested.isEmpty() ||
            !openCloudRequested.isEmpty() ||
            !switchCloudRequested.isEmpty() ||
            !openTositeRequested.isEmpty() ||
            !openStatementRequested.isEmpty() ||
            !payrollStressRequested.isEmpty() ||
            !systemImportPayloadRequested.isEmpty() ||
            !purchaseInvoiceStressRequested.isEmpty() ||
            !salesInvoiceStressRequested.isEmpty() ||
            !vatStressRequested.isEmpty() ||
            !settingsLanguageStressRequested.isEmpty() ||
            !vatCorrectionRequested.isEmpty() ||
            !uiCheckRequested.isEmpty() ||
            cloudCreateWizardRequested ||
            localCreateFullRequested ||
            !systemSwitchRequested.isEmpty() ||
            cloudCreateWebRequested ||
            !cloudCreateExistingEmailRequested.isEmpty() ||
            !cloudCreateMissingEmailRequested.isEmpty() ||
            settingsSweepRequested ||
            buttonScanRequested ||
            permissionsRequested ||
            !uiMapFileRequested.isEmpty() ||
            uiButtonsRequested ||
            debugUiRequested ||
            openFirstCloudRequested ||
            skipWelcomeRequested;

    parsed.hooksEnabled =
            parser.isSet("enable-test-hooks") &&
            !parser.isSet("disable-test-hooks");

    if( parser.isSet("enable-test-hooks") && parser.isSet("disable-test-hooks") ) {
        IntegrationTestLog::configWarning("--disable-test-hooks overrides --enable-test-hooks");
    }
    if( parsed.requested && !parsed.hooksEnabled ) {
        IntegrationTestLog::configWarning("ignoring --test-* arguments because --enable-test-hooks was not provided");
    }

    parsed.mode = parsed.hooksEnabled && parsed.requested;
    if( parsed.mode ) {
        parsed.email = emailRequested;
        parsed.password = passwordRequested;
        parsed.openCloudId = parsePositiveInt(openCloudRequested);
        parsed.switchCloudId = parsePositiveInt(switchCloudRequested);
        parsed.openFirstCloud = openFirstCloudRequested;
        parsed.openTositeId = parsePositiveInt(openTositeRequested);
        parsed.openStatementDate = openStatementRequested;
        parsed.payrollStressPath = payrollStressRequested;
        parsed.systemImportPayloadPath = systemImportPayloadRequested;
        parsed.purchaseInvoiceStressPath = purchaseInvoiceStressRequested;
        parsed.salesInvoiceStressPath = salesInvoiceStressRequested;
        parsed.vatStressPath = vatStressRequested;
        parsed.settingsLanguageStressPath = settingsLanguageStressRequested;
        parsed.vatCorrectionPeriod = vatCorrectionRequested;
        parsed.uiCheck = uiCheckRequested;
        parsed.cloudCreateWizard = cloudCreateWizardRequested;
        parsed.cloudCreateFull = cloudCreateFullRequested;
        parsed.localCreateFull = localCreateFullRequested;
        parsed.systemSwitch = systemSwitchRequested;
        parsed.cloudCreateWeb = cloudCreateWebRequested;
        parsed.cloudCreateExistingEmail = cloudCreateExistingEmailRequested;
        parsed.cloudCreateMissingEmail = cloudCreateMissingEmailRequested;
        parsed.settingsSweep = settingsSweepRequested;
        parsed.buttonScan = buttonScanRequested;
        parsed.permissions = permissionsRequested;
        parsed.uiButtons = uiButtonsRequested;
        parsed.debugUi = debugUiRequested;
        parsed.uiMapFile = uiMapFileRequested;
        parsed.skipWelcome = skipWelcomeRequested;
    }

    options_ = parsed;
}

bool IntegrationTestHooks::hooksEnabled()
{
    return options_.hooksEnabled;
}

bool IntegrationTestHooks::mode()
{
    return options_.mode;
}

bool IntegrationTestHooks::requested()
{
    return options_.requested;
}

QString IntegrationTestHooks::email()
{
    return options_.email;
}

QString IntegrationTestHooks::password()
{
    return options_.password;
}

int IntegrationTestHooks::openCloudId()
{
    return options_.openCloudId;
}

int IntegrationTestHooks::switchCloudId()
{
    return options_.switchCloudId;
}

bool IntegrationTestHooks::openFirstCloud()
{
    return options_.openFirstCloud;
}

int IntegrationTestHooks::openTositeId()
{
    return options_.openTositeId;
}

QString IntegrationTestHooks::openStatementDate()
{
    return options_.openStatementDate;
}

QString IntegrationTestHooks::payrollStressPath()
{
    return options_.payrollStressPath;
}

QString IntegrationTestHooks::systemImportPayloadPath()
{
    return options_.systemImportPayloadPath;
}

QString IntegrationTestHooks::purchaseInvoiceStressPath()
{
    return options_.purchaseInvoiceStressPath;
}

QString IntegrationTestHooks::salesInvoiceStressPath()
{
    return options_.salesInvoiceStressPath;
}

QString IntegrationTestHooks::vatStressPath()
{
    return options_.vatStressPath;
}

QString IntegrationTestHooks::settingsLanguageStressPath()
{
    return options_.settingsLanguageStressPath;
}

QString IntegrationTestHooks::uiCheck()
{
    return options_.uiCheck;
}

QString IntegrationTestHooks::vatCorrectionPeriod()
{
    return options_.vatCorrectionPeriod;
}

bool IntegrationTestHooks::cloudCreateWizardRequested()
{
    return options_.cloudCreateWizard;
}

QString IntegrationTestHooks::cloudCreateExistingEmail()
{
    return options_.cloudCreateExistingEmail;
}

QString IntegrationTestHooks::cloudCreateMissingEmail()
{
    return options_.cloudCreateMissingEmail;
}

bool IntegrationTestHooks::settingsSweepRequested()
{
    return options_.settingsSweep;
}

bool IntegrationTestHooks::buttonScanRequested()
{
    return options_.buttonScan;
}

bool IntegrationTestHooks::permissionsRequested()
{
    return options_.permissions;
}

bool IntegrationTestHooks::uiButtons()
{
    return options_.uiButtons;
}

bool IntegrationTestHooks::debugUi()
{
    return options_.debugUi;
}

QString IntegrationTestHooks::uiMapFile()
{
    return options_.uiMapFile;
}

bool IntegrationTestHooks::skipWelcome()
{
    return options_.skipWelcome;
}

int IntegrationTestHooks::parsePositiveInt(const QString& value)
{
    bool ok = false;
    const int parsed = value.toInt(&ok);
    return ok && parsed > 0 ? parsed : 0;
}

bool IntegrationTestHooks::cloudCreateFullRequested()
{
    return options_.cloudCreateFull;
}

QString IntegrationTestHooks::systemSwitch()
{
    return options_.systemSwitch;
}

bool IntegrationTestHooks::localCreateFullRequested()
{
    return options_.localCreateFull;
}

bool IntegrationTestHooks::cloudCreateWebRequested()
{
    return options_.cloudCreateWeb;
}
