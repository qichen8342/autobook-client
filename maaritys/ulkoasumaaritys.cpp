/*
   Copyright (C) 2019 Arto Hyvättinen

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program. If not, see <http://www.gnu.org/licenses/>.
*/

#include "ulkoasumaaritys.h"
#include "db/kirjanpito.h"
#include "kitupiikkiikkuna.h"

#include "ui_ulkoasumaaritys.h"

#include <QSettings>
#include <QApplication>
#include "kieli/kielet.h"
#include "saldodock/saldodock.h"
#include "testing/integrationtesthooks.h"
#include <QMessageBox>
#include <QComboBox>
#include <QIcon>
#include <QSignalBlocker>

namespace {

// Four selectable color themes. "" (default/Oletus) applies no palette/
// stylesheet override at all, leaving the app's existing hand-tuned look
// untouched. The other three set page background/text via QPalette (NOT
// QSS) -- a QSS rule on bare QWidget forces every widget in the app into
// "styled" (CSS box-model) rendering, which silently gives previously
// border-less widgets a default 1px frame and breaks native-look controls;
// QPalette changes propagate the same background/text colors without that
// side effect. QSS here is scoped to widget *types* that are meant to look
// different (buttons, inputs, tabs, ...), never to plain QWidget. Dialogs
// with their own explicit inline QSS (e.g. the login screens) still take
// precedence over these since a more specific/later rule wins.
struct Teema { QString avain; QString nimi; QString qss; QColor tausta; QColor teksti; };

// Three light, VS Code-family palettes -- all light *content*, since a full
// dark editor surface would need every custom-painted widget in the app
// re-audited (out of scope this round). Sidebar stays a dark, medium-tone
// color in every variant -- VS Code's own Light+ keeps a dark Activity Bar
// even in its "light" theme, and this app's sidebar icons are dark-stroke
// SVGs that read fine on a light content area but need a dark backdrop of
// their own to stay legible (a fully light sidebar was tried earlier this
// session and made the icons unreadable).

// VS Code "Light+" (Default Light): white editor, dark Activity Bar, #005fb8 blue.
QString lightPlusQss()
{
    return QStringLiteral(
        "QToolBar { background: #2c2c2c; border: none; spacing: 2px; }"
        "QToolBar QToolButton { color: #cccccc; padding: 6px; }"
        "QToolBar QToolButton:hover { background: #3f3f3f; border-radius: 0px; }"
        "QToolBar QToolButton:checked { background: #505050; color: #ffffff; border-left: 2px solid #005fb8; border-radius: 0px; }"
        "QPushButton { background: #005fb8; color: #ffffff; border: none; border-radius: 2px; padding: 6px 14px; }"
        "QPushButton:hover { background: #0258a8; }"
        "QPushButton:disabled { background: #e0e0e0; color: #a0a0a0; }"
        "QLineEdit, QComboBox, QSpinBox, QDateEdit, QPlainTextEdit, QTextEdit { background: #ffffff; color: #1e1e1e; border: 1px solid #cecece; border-radius: 2px; padding: 4px; }"
        "QGroupBox { border: 1px solid #d4d4d4; border-radius: 3px; margin-top: 10px; font-weight: 600; color: #1e1e1e; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
        "QTabBar::tab { background: #ececec; color: #3b3b3b; padding: 6px 14px; border: none; border-bottom: 1px solid transparent; }"
        "QTabBar::tab:selected { background: #ffffff; color: #005fb8; font-weight: 600; border-bottom: 2px solid #005fb8; }"
        "QHeaderView::section { background: #ececec; color: #1e1e1e; padding: 4px; border: none; border-bottom: 1px solid #cecece; }"
    );
}

// Stripe Dashboard-inspired: Stripe's actual brand navy (#0A2540) for the
// sidebar and its signature indigo-purple (#635BFF) as the accent -- a
// real, well-documented fintech design language instead of another guess,
// and a closer domain match (financial software) than a generic SaaS palette.
QString emeraldQss()
{
    return QStringLiteral(
        "QToolBar { background: #0a2540; border: none; spacing: 2px; }"
        "QToolBar QToolButton { color: #a3acb9; padding: 6px; }"
        "QToolBar QToolButton:hover { background: #1a3a5c; border-radius: 6px; }"
        "QToolBar QToolButton:checked { background: #635bff; color: #ffffff; border-radius: 6px; }"
        "QPushButton { background: #635bff; color: #ffffff; border: none; border-radius: 6px; padding: 6px 14px; font-weight: 600; }"
        "QPushButton:hover { background: #5851db; }"
        "QPushButton:disabled { background: #e3e8ee; color: #a3acb9; }"
        "QLineEdit, QComboBox, QSpinBox, QDateEdit, QPlainTextEdit, QTextEdit { background: #ffffff; color: #0a2540; border: 1px solid #e3e8ee; border-radius: 6px; padding: 3px; }"
        "QGroupBox { border: 1px solid #e3e8ee; border-radius: 8px; margin-top: 10px; font-weight: 600; color: #425466; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
        "QTabBar::tab { background: #f6f9fc; color: #425466; padding: 6px 14px; border-top-left-radius: 6px; border-top-right-radius: 6px; }"
        "QTabBar::tab:selected { background: #ffffff; color: #635bff; font-weight: 600; }"
        "QHeaderView::section { background: #f6f9fc; color: #0a2540; padding: 4px; border: none; border-bottom: 1px solid #e3e8ee; }"
    );
}

// Zoho Books-inspired: the user supplied real Zoho Books screenshots as a
// direct reference -- deep navy sidebar, bright blue accent, a real
// accounting-software palette instead of another guessed one.
QString solarizedLightQss()
{
    return QStringLiteral(
        "QToolBar { background: #1a1f36; border: none; spacing: 2px; }"
        "QToolBar QToolButton { color: #9099b7; padding: 6px; }"
        "QToolBar QToolButton:hover { background: #262c4a; border-radius: 4px; }"
        "QToolBar QToolButton:checked { background: #2f6fed; color: #ffffff; border-radius: 4px; }"
        "QPushButton { background: #2f6fed; color: #ffffff; border: none; border-radius: 6px; padding: 6px 14px; font-weight: 600; }"
        "QPushButton:hover { background: #2559c9; }"
        "QPushButton:disabled { background: #e3e8f4; color: #a3acc9; }"
        "QLineEdit, QComboBox, QSpinBox, QDateEdit, QPlainTextEdit, QTextEdit { background: #ffffff; color: #1a1f36; border: 1px solid #dfe3ee; border-radius: 6px; padding: 3px; }"
        "QGroupBox { border: 1px solid #dfe3ee; border-radius: 8px; margin-top: 10px; font-weight: 600; color: #1a1f36; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
        "QTabBar::tab { background: #f5f6fa; color: #5c6584; padding: 6px 14px; border-top-left-radius: 6px; border-top-right-radius: 6px; }"
        "QTabBar::tab:selected { background: #ffffff; color: #2f6fed; font-weight: 600; }"
        "QHeaderView::section { background: #f5f6fa; color: #1a1f36; padding: 4px; border: none; border-bottom: 1px solid #dfe3ee; }"
    );
}

QList<Teema> teemat()
{
    // Explicit context "Ulkoasu" (matching this .ui form's class, and thus
    // its existing .ts context block) rather than QObject::tr() -- a free
    // function's tr() would otherwise register these under context
    // "QObject", where none of the translation files have an entry, so the
    // lookup would silently fail and fall back to the raw Finnish text.
    return {
        { QStringLiteral(""), QCoreApplication::translate("Ulkoasu", "Oletus"), QString(), QColor(), QColor() },
        { QStringLiteral("gray"), QCoreApplication::translate("Ulkoasu", "VS Code Light+"), lightPlusQss(), QColor("#ffffff"), QColor("#1e1e1e") },
        { QStringLiteral("claude"), QCoreApplication::translate("Ulkoasu", "Stripe"), emeraldQss(), QColor("#ffffff"), QColor("#0a2540") },
        { QStringLiteral("blue"), QCoreApplication::translate("Ulkoasu", "Zoho-tyyli"), solarizedLightQss(), QColor("#ffffff"), QColor("#1a1f36") },
    };
}

bool sameLanguageFamily(const QString& left, const QString& right)
{
    if( left.startsWith("zh") && right.startsWith("zh") ) {
        return true;
    }
    return left == right;
}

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

UlkoasuMaaritys::UlkoasuMaaritys() :
    MaaritysWidget(),
    ui(new Ui::Ulkoasu)
{
    ui->setupUi(this);
    // Tekninen asetus (nopeampi pdf-esitys) ei kuulu käyttäjälle: piilotetaan,
    // tallennettu arvo jää voimaan
    ui->pikaPdfCheck->hide();

    for(int i=8; i < 21; i++) {
        ui->kokoCombo->addItem(QString("%1 pt").arg(i), i);
    }

    ui->kokoCombo->setCurrentIndex(4);
    ui->fonttiCombo->setCurrentFont(QFont("FreeSans"));

    connect(ui->oletusfontti, &QRadioButton::clicked, this, &UlkoasuMaaritys::asetaFontti);
    connect(ui->omafontti, &QRadioButton::clicked, this, &UlkoasuMaaritys::asetaFontti);
    connect(ui->fonttiCombo, &QFontComboBox::currentFontChanged, this, &UlkoasuMaaritys::asetaFontti);
    connect(ui->kokoCombo, &QComboBox::currentTextChanged, this, &UlkoasuMaaritys::asetaFontti);
    connect(ui->saldotCheck, &QCheckBox::clicked, this, &UlkoasuMaaritys::naytaSaldot);

    // Multi-theme color selection was tried and abandoned -- too many sharp
    // edges (QSS cascade vs QWidget-instance stylesheets on the sidebar/
    // titlebar, live-switch repaint gaps, endless subjective color
    // bikeshedding). Hidden rather than deleted, matching this file's
    // pattern elsewhere for shelved features -- the app always uses the
    // original dark-green brand look now, regardless of any "Teema" value
    // left over in settings from testing.
    ui->teemaGroup->hide();

    // Populated exactly once, here, and never cleared/rebuilt again --
    // matching the original (pre-multi-language) design's safety property,
    // where the three language options were static radio buttons, not a
    // dynamically-rebuilt list. paivitaKieliTekstit() (called from nollaa()
    // when this page (re)opens) only updates the current *selection*, never
    // the item list itself.
    populateUiLanguageCombo(ui->uiKieliCombo);
    connect( ui->uiKieliCombo, &QComboBox::currentTextChanged, this, &UlkoasuMaaritys::vaihdaKieli);

    // tilikarttaKieli valitsee AINOASTAAN tilikartan (kirjanpitodatan) kielen,
    // ei koko käyttöliittymän kieltä. KieliCombo:n affectUi on oletuksena true
    // (yleiskäyttöinen kielenvalitsin), joten tämä pitää nimenomaan sammuttaa
    // tässä -- muuten valinta kutsuu myös valitseUiKieli():tä ja vaihtaa koko
    // sovelluksen käyttöliittymäkielen tahattomasti.
    ui->tilikarttaKieli->setAffectUi(false);
    connect( ui->tilikarttaKieli, &KieliCombo::currentTextChanged, this, &UlkoasuMaaritys::vaihdaTilikarttaKieli);

    connect( ui->pikaPdfCheck, &QRadioButton::clicked, this, [] (bool checked) { kp()->settings()->setValue("PikaPdf", checked); });

    for( const Teema& teema : teemat() ) {
        ui->teemaCombo->addItem(teema.nimi, teema.avain);
    }
    connect( ui->teemaCombo, &QComboBox::currentTextChanged, this, &UlkoasuMaaritys::vaihdaTeema);
}

UlkoasuMaaritys::~UlkoasuMaaritys()
{
    delete ui;
}

void UlkoasuMaaritys::changeEvent(QEvent *event)
{
    MaaritysWidget::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        ui->retranslateUi(this);
        populateUiLanguageCombo(ui->uiKieliCombo);
        paivitaKieliTekstit();
    }
}

bool UlkoasuMaaritys::nollaa()
{
    paivitaKieliTekstit();

    QString fonttinimi = kp()->settings()->value("Fontti").toString();
    int koko = kp()->settings()->value("FonttiKoko").toInt();

    if( fonttinimi.isEmpty()) {
        ui->oletusfontti->setChecked(true);

    }
    else {
        ui->omafontti->setChecked(true);
        ui->fonttiCombo->setCurrentFont(QFont(fonttinimi));
        ui->kokoCombo->setCurrentText(QString("%1 pt").arg(koko));
    }

    ui->fonttiCombo->setEnabled( !fonttinimi.isEmpty() );
    ui->kokoCombo->setEnabled( !fonttinimi.isEmpty());

    ui->uiKieliCombo->setCurrentIndex(ui->uiKieliCombo->findData(Kielet::instanssi()->uiKieli()));

    ui->karttakieliGroup->setVisible( kp()->yhteysModel() );
    ui->tilikarttaKieli->valitse( Kielet::instanssi()->nykyinen() );

    ui->saldotCheck->setChecked( kp()->settings()->value("SaldoDock").toBool() );

    ui->pikaPdfCheck->setChecked( kp()->settings()->value("PikaPdf").toBool() );

    const int teemaIndex = ui->teemaCombo->findData( kp()->settings()->value("Teema").toString() );
    ui->teemaCombo->setCurrentIndex( teemaIndex >= 0 ? teemaIndex : 0 );

    return true;
}

void UlkoasuMaaritys::asetaFontti()
{
    if( ui->oletusfontti->isChecked()) {
        kp()->settings()->remove("Fontti");
        qApp->setFont( oletusfontti__ );
    } else {
        QFont fontti = ui->fonttiCombo->currentFont();
        qApp->setFont( QFont( fontti.family(), ui->kokoCombo->currentData().toInt() ) );
        kp()->settings()->setValue("Fontti", fontti.family());
        kp()->settings()->setValue("FonttiKoko", ui->kokoCombo->currentData().toInt());
    }
}

void UlkoasuMaaritys::naytaSaldot(bool naytetaanko)
{
    kp()->settings()->setValue("SaldoDock", naytetaanko);
    SaldoDock::dock()->alusta();
}

void UlkoasuMaaritys::vaihdaKieli()
{
    // Kielet::valitseUiKieli() below only reloads translator content and
    // schedules the actual live-retranslate broadcast for the next turn of
    // the event loop (see its own comment) -- it never touches this widget
    // synchronously, so it's safe to call directly from this combo's own
    // currentTextChanged signal. No "restart the program" prompt needed
    // anymore: by the time the broadcast fires, this call has already
    // returned, and changeEvent() above picks up QEvent::LanguageChange to
    // retranslate this page immediately.
    QString selectedUiLanguage = ui->uiKieliCombo->currentData().toString();
    if( selectedUiLanguage.isEmpty() ) {
        selectedUiLanguage = QStringLiteral("fi");
    }

    Kielet::instanssi()->valitseUiKieli(selectedUiLanguage);
    ui->tilikarttaKieli->valitse(selectedUiLanguage);
}

void UlkoasuMaaritys::vaihdaTilikarttaKieli()
{
    Kielet::instanssi()->valitseKieli( ui->tilikarttaKieli->kieli() );
    QString kieliAvain = kp()->asetukset()->uid() + "/kieli";
    const bool sameLanguage = sameLanguageFamily(ui->tilikarttaKieli->kieli(), Kielet::instanssi()->uiKieli());
    if( sameLanguage )
        kp()->settings()->remove(kieliAvain);
    else
        kp()->settings()->setValue(kieliAvain, ui->tilikarttaKieli->kieli());
}

void UlkoasuMaaritys::vaihdaTeema()
{
    const QString avain = ui->teemaCombo->currentData().toString();
    kp()->settings()->setValue("Teema", avain);
    sovellaTallennettuTeema();
}

void UlkoasuMaaritys::sovellaTallennettuTeema()
{
    // Multi-theme selection was tried and shelved (see the constructor) --
    // always the original dark-green brand look now, ignoring any "Teema"
    // value left over in settings from earlier testing.
    qApp->setPalette(QApplication::style()->standardPalette());
    qApp->setStyleSheet(QString());
    if( KitupiikkiIkkuna::instanssi__ ) {
        KitupiikkiIkkuna::instanssi__->paivitaSivupalkinVari();
    }
}

void UlkoasuMaaritys::paivitaKieliTekstit()
{
    const QString chartLanguage = ui->tilikarttaKieli->kieli().isEmpty() ?
                Kielet::instanssi()->nykyinen() :
                ui->tilikarttaKieli->kieli();
    const int index = ui->uiKieliCombo->findData(Kielet::instanssi()->uiKieli());
    if( index >= 0 )
        ui->uiKieliCombo->setCurrentIndex(index);
    ui->tilikarttaKieli->alusta();
    ui->tilikarttaKieli->valitse(chartLanguage);
}

QFont UlkoasuMaaritys::oletusfontti__ = QFont();
QPalette UlkoasuMaaritys::oletuspaletti__ = QPalette();
