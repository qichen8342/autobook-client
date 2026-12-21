#include "toffeelogin.h"
#include "ui_toffeelogin.h"
#include "loginservice.h"
#include "kieli/kielet.h"

#include <QComboBox>
#include <QGuiApplication>
#include <QIcon>
#include <QScreen>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QTimer>

namespace {

void populateUiLanguageCombo(QComboBox* combo)
{
    const QString currentCode = combo->currentData().toString();
    const QSignalBlocker blocker(combo);
    combo->clear();

    for( const Kieli& kieli : Kielet::instanssi()->uiKielet() ) {
        combo->addItem(QIcon(kieli.lippu()), Kielet::kieliOmallaKielella(kieli.lyhenne()), kieli.lyhenne());
    }

    const int index = combo->findData(currentCode);
    combo->setCurrentIndex(index >= 0 ? index : combo->findData(Kielet::instanssi()->uiKieli()));
}

}

ToffeeLogin::ToffeeLogin(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::ToffeeLogin),
    loginService{new LoginService(this)}
{
    ui->setupUi(this);

    ui->versioLabel->setText( QString("%1 %2").arg(qApp->applicationName(), qApp->applicationVersion() ));

    populateUiLanguageCombo(ui->kieliCombo);
    ui->kieliCombo->setCurrentIndex(ui->kieliCombo->findData(Kielet::instanssi()->uiKieli()));
    paivitaKieliTekstit();

    connect( ui->kieliCombo, &QComboBox::currentTextChanged, this, &ToffeeLogin::vaihdaKieli);
    connect( loginService, &LoginService::logged, this, &ToffeeLogin::logged);

    loginService->setDeferCloudOpen(true);
    loginService->registerWidgets( ui->emailEdit,
                                   ui->salaEdit,
                                   ui->infoLabel,
                                   ui->muistaBox,
                                   ui->loginNappi,
                                   ui->unohdusNappi,
                                   ui->salaLabel);

}

void ToffeeLogin::paivitaKieliTekstit()
{
    const QString selectedLanguage = ui->kieliCombo->currentData().toString();
    ui->retranslateUi(this);
    populateUiLanguageCombo(ui->kieliCombo);
    ui->kieliCombo->setCurrentIndex(ui->kieliCombo->findData(selectedLanguage.isEmpty() ? Kielet::instanssi()->uiKieli() : selectedLanguage));
    ui->versioLabel->setText( QString("%1 %2").arg(qApp->applicationName(), qApp->applicationVersion() ));
}

ToffeeLogin::~ToffeeLogin()
{
    delete ui;
}

int ToffeeLogin::exec()
{
    setWindowState(windowState() | Qt::WindowMaximized);
    show();
    setGeometry( QGuiApplication::primaryScreen()->availableGeometry() );
    return QDialog::exec();
}

void ToffeeLogin::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    raise();
    activateWindow();
    QTimer::singleShot(0, this, [this]() {
        raise();
        activateWindow();
    });
}

void ToffeeLogin::reject()
{
    qApp->exit(0);
}

int ToffeeLogin::keyExec()
{
    loginService->keyLogin();
    return exec();
}

void ToffeeLogin::vaihdaKieli()
{
    const QString selectedLanguage = ui->kieliCombo->currentData().toString();
    Kielet::instanssi()->valitseUiKieli(selectedLanguage.isEmpty() ? QStringLiteral("fi") : selectedLanguage);
    paivitaKieliTekstit();
}

void ToffeeLogin::logged(PilviKayttaja kayttaja)
{
    if( kayttaja ) {
        QDialog::accept();
    }
}

int ToffeeLogin::pendingCloudId() const
{
    return loginService ? loginService->pendingCloudId() : 0;
}
