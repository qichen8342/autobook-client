#include "integrationtestcontroller.h"

#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include "pilvi/pilvikysely.h"
#include "tools/finvoicehaku.h"
#include "rekisteri/asiakastoimittajavalinta.h"
#include <QStandardItemModel>
#include <QJsonObject>
#include <QJsonArray>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QMetaObject>
#include <QDebug>
#include <QApplication>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QGroupBox>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QAbstractButton>
#include <QLabel>
#include <QTabBar>
#include <QHeaderView>
#include <QDeadlineTimer>
#include <QDateEdit>
#include <QTableView>
#include <QAbstractItemModel>
#include <QAbstractButton>
#include <QPointer>
#include <QDir>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QWebEngineView>
#include <QWebEnginePage>
#include "sqlite/sqlitemodel.h"
#include <QGuiApplication>
#include <QPixmap>
#include <QRegularExpression>
#include <QScreen>
#include <QWindow>

#include "integrationtesthooks.h"
#include "maaritys/tilinavaus/tilinavaus.h"
#include "tools/aiavustaja.h"
#include "maaritys/verkkolasku/verkkolaskumaaritys.h"
#include <QTabWidget>
#include <QDateEdit>
#include <QCheckBox>
#include "integrationtestlog.h"
#include "integrationtestuiautomation.h"
#include "kitupiikkiikkuna.h"
#include "db/kirjanpito.h"
#include "db/tositetyyppimodel.h"
#include "pilvi/pilvimodel.h"
#include "naytin/naytinikkuna.h"
#include "tilinpaatoseditori/tilinpaatoseditori.h"
#include "kirjaus/kirjauswg.h"
#include "apuri/palkkaapuri.h"
#include "apuri/tulomenoapuri.h"
#include "laskutus/laskudlg/laskudialogitehdas.h"
#include "laskutus/laskudlg/kantalaskudialogi.h"
#include "model/lasku.h"
#include "model/tosite.h"
#include "alv/alvsivu.h"
#include "alv/alvilmoitusdialog.h"
#include "alv/alvlaskelma.h"
#include "alv/alvilmoitustenmodel.h"
#include "alv/alvkaudet.h"
#include "pilvi/pilvimodel.h"
#include "pilvi/paivitysinfo.h"
#include "maaritys/perusvalinnat.h"
#include "uusikirjanpito/uusipilviikkuna.h"
#include "kieli/kielet.h"
#include <QCheckBox>
#include <QRegularExpression>
#include "tools/kpeuroedit.h"
#include "db/tilinvalintaline.h"
#include "maaritys/maarityssivu.h"
#include "maaritys/ulkoasumaaritys.h"
#include "maaritys/tilikarttamuokkaus.h"
#include "db/tilimodel.h"
#include "db/tilityyppimodel.h"
#include "laskutus/tulostus/laskuntulostaja.h"
#include "kitupiikkisivu.h"
#include "maaritys/kayttooikeudet/kayttooikeussivu.h"
#include "maaritys/kayttooikeudet/kayttooikeusmodel.h"
#include "db/yhteysmodel.h"
#include "uusikirjanpito/uusivelho.h"
#include <QListWidget>
#include <QTableWidget>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QPlainTextEdit>
#include <QPdfWriter>
#include <QPainter>
#include <QBuffer>
#include <QImage>
#include "model/tositerivit.h"
#include "model/tositerivi.h"
#include "model/euro.h"
#include "liite/liitteetmodel.h"
#include "tools/kpdateedit.h"
#include "arkisto/varastonmuutos.h"
#include "db/tilikausimodel.h"
#include <QListView>

namespace {

bool clickTestWidgetAt(QWidget* widget, const QPoint& localPos, const QString& logId)
{
    if( !widget || !widget->isVisible() || !widget->isEnabled() ) {
        IntegrationTestLog::warning("ui button click failed id=", logId, "reason=widget-not-clickable");
        return false;
    }
    const QPoint globalPos = widget->mapToGlobal(localPos);
    IntegrationTestLog::info("ui button click id=", logId);
    QMouseEvent moveEvent(QEvent::MouseMove, QPointF(localPos), QPointF(globalPos), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(widget, &moveEvent);
    QMouseEvent pressEvent(QEvent::MouseButtonPress, QPointF(localPos), QPointF(globalPos), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(widget, &pressEvent);
    QMouseEvent releaseEvent(QEvent::MouseButtonRelease, QPointF(localPos), QPointF(globalPos), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(widget, &releaseEvent);
    return true;
}

bool clickTestWidget(QWidget* widget, const QString& logId)
{
    if( !widget || !widget->isVisible() || !widget->isEnabled() ) {
        IntegrationTestLog::warning("ui button click failed id=", logId, "reason=widget-not-clickable");
        return false;
    }
    return clickTestWidgetAt(widget, widget->rect().center(), logId);
}

QString sanitizeFileToken(QString value)
{
    value.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]+")), QStringLiteral("_"));
    while( value.contains(QStringLiteral("__")) ) {
        value.replace(QStringLiteral("__"), QStringLiteral("_"));
    }
    value.remove(QRegularExpression(QStringLiteral("^_+|_+$")));
    return value.isEmpty() ? QStringLiteral("item") : value;
}

// This app doesn't link QtTest (QT += testlib isn't in kitsas.pro), so keystrokes
// are hand-rolled the same way IntegrationTestUiAutomation::clickWidget() already
// hand-rolls mouse clicks, rather than using QTest::keyClicks.
void sendKeyEvent(QWidget* widget, Qt::Key key, const QString& text)
{
    if( !widget )
        return;
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, text);
    QApplication::sendEvent(widget, &press);
    QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier, text);
    QApplication::sendEvent(widget, &release);
}

// Widgets with custom keyPressEvent overrides (e.g. KpDateEdit's masked
// day/month/year entry) branch on event->key() itself, not just event->text()
// -- a synthetic Key_unknown for every character silently no-ops those
// branches. Map back to the real Qt::Key so hand-rolled events read the same
// as a genuine keypress would.
Qt::Key qtKeyForChar(QChar ch)
{
    if( ch.isDigit() )
        return static_cast<Qt::Key>(Qt::Key_0 + (ch.unicode() - QChar('0').unicode()));
    if( ch.isLetter() ) {
        const QChar upper = ch.toUpper();
        if( upper.unicode() >= QChar('A').unicode() && upper.unicode() <= QChar('Z').unicode() )
            return static_cast<Qt::Key>(Qt::Key_A + (upper.unicode() - QChar('A').unicode()));
    }
    switch( ch.unicode() ) {
        case '.': return Qt::Key_Period;
        case ',': return Qt::Key_Comma;
        case '-': return Qt::Key_Minus;
        case ' ': return Qt::Key_Space;
        default: return Qt::Key_unknown;
    }
}

void sendKeyClicks(QWidget* widget, const QString& text)
{
    for( const QChar& ch : text )
        sendKeyEvent(widget, qtKeyForChar(ch), QString(ch));
}

void typeInto(QLineEdit* field, const QString& text, const QString& logId)
{
    if( !field || text.isEmpty() )
        return;
    clickTestWidget(field, logId);
    field->selectAll();
    sendKeyClicks(field, text);
}

// KpDateEdit's input mask is "00.00.2\000" -- the century is a fixed literal
// "20", leaving only 6 editable digits (ddMMyy), not 8 (ddMMyyyy). Typing 8
// digits overflows the mask (the trailing 2 are silently dropped) and lands
// on the wrong year, e.g. 2025 typed as ddMMyyyy becomes 20-06-2020, not
// 2025. It also overwrites digits at the current cursor position as you
// type, like a real user filling in a date mask left-to-right -- selectAll()
// leaves the cursor at the END of the (already non-empty, defaulted-to-
// today) text, past the mask's editable range, so put the cursor at the
// start instead.
void typeIntoDateField(QLineEdit* field, const QDate& date, const QString& logId)
{
    if( !field || !date.isValid() )
        return;
    clickTestWidget(field, logId);
    field->setCursorPosition(0);
    sendKeyClicks(field, date.toString("ddMMyy"));
}

// KpEuroEdit's keyPressEvent implements its own digit-shift money entry
// (comma as decimal separator, '.'/',' just move the cursor) -- typing a
// literal "50.00" character-by-character does not land 50.00, it shifts
// all four digits into the integer part. Set the value directly via the
// widget's own API instead, then re-fire textEdited by hand exactly like
// TuloMenoApuri::tuo() already does for the same field.
void typeEuro(QLineEdit* fieldBase, const QString& text, const QString& logId)
{
    KpEuroEdit* field = qobject_cast<KpEuroEdit*>(fieldBase);
    if( !field || text.isEmpty() )
        return;
    bool ok = false;
    const double value = text.toDouble(&ok);
    if( !ok )
        return;
    clickTestWidget(field, logId);
    field->setValue(value);
    emit field->textEdited(field->text());
}

QWidget* findTopLevelByClassName(const QString& className, QWidget* exclude)
{
    for( QWidget* widget : QApplication::topLevelWidgets() ) {
        if( !widget || widget == exclude || !widget->isVisible() ) {
            continue;
        }
        if( QString(widget->metaObject()->className()).endsWith(className) ) {
            return widget;
        }
    }
    return nullptr;
}

qlonglong payrollFieldCents(const QVariantMap& payload, const char* key)
{
    bool ok = false;
    const qlonglong cents = payload.value(QString::fromUtf8(key)).toLongLong(&ok);
    return ok ? cents : 0;
}

qlonglong payrollGrossCents(const QVariantMap& payload)
{
    return payrollFieldCents(payload, "palkka") +
           payrollFieldCents(payload, "palkkio") +
           payrollFieldCents(payload, "lisa") +
           payrollFieldCents(payload, "loma");
}

qlonglong payrollNetCents(const QVariantMap& payload)
{
    const qlonglong deductions =
            payrollFieldCents(payload, "pidatys") +
            payrollFieldCents(payload, "elake") +
            payrollFieldCents(payload, "tvr") +
            payrollFieldCents(payload, "ay") +
            payrollFieldCents(payload, "uo");
    const qlonglong reimbursements =
            payrollFieldCents(payload, "km") +
            payrollFieldCents(payload, "paivaraha") +
            payrollFieldCents(payload, "ateria");
    return payrollGrossCents(payload) + reimbursements - deductions;
}

int payrollExpectedRows(const QVariantMap& payload)
{
    int rows = 0;
    if( payrollNetCents(payload) )
        rows += 1;
    for( const char* key : {"palkka", "palkkio", "lisa", "loma", "km", "paivaraha", "ateria", "pidatys", "elake", "tvr", "ay", "uo"} ) {
        if( payrollFieldCents(payload, key) )
            rows += 1;
    }
    if( payrollFieldCents(payload, "luontois") )
        rows += 2;
    if( payrollFieldCents(payload, "sv") )
        rows += 2;
    return rows;
}

QDate systemImportPostingDate(const QVariantMap& payload)
{
    const QDate direct = payload.value("tositepvm").toDate();
    if( direct.isValid() )
        return direct;
    const QDate iso = QDate::fromString(payload.value("tositepvm").toString(), Qt::ISODate);
    if( iso.isValid() )
        return iso;
    const QDate fallbackDirect = payload.value("pvm").toDate();
    if( fallbackDirect.isValid() )
        return fallbackDirect;
    return QDate::fromString(payload.value("pvm").toString(), Qt::ISODate);
}

int systemImportExpectedRows(const QVariantMap& payload)
{
    return payload.value("viennit").toList().count();
}

class PayrollStressRunner : public QObject
{
public:
    PayrollStressRunner(KitupiikkiIkkuna* window, const QString& scenarioPath)
        : QObject(window), window_(window), scenarioPath_(scenarioPath)
    {
    }

    void start()
    {
        if( started_ )
            return;
        started_ = true;

        if( scenarioPath_.trimmed().isEmpty() ) {
            IntegrationTestLog::warning("client payroll stress skipped missing scenario path");
            return;
        }

        QFile file(scenarioPath_);
        if( !file.open(QIODevice::ReadOnly) ) {
            IntegrationTestLog::warning("client payroll stress skipped unreadable scenario path=", scenarioPath_);
            return;
        }

        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
        QVariantList rows;
        if( document.isArray() ) {
            rows = document.array().toVariantList();
        } else {
            rows = document.object().toVariantMap().value("scenarios").toList();
        }

        for( int index = 0; index < rows.count(); ++index ) {
            const QVariantMap source = rows.at(index).toMap();
            QVariantMap fields = source.value("fields").toMap();
            if( fields.isEmpty() )
                fields = source;
            fields.remove("name");
            fields.remove("title");
            fields.remove("postingDate");
            fields.remove("sequence");

            QVariantMap normalized;
            normalized.insert(
                "name",
                source.value("name").toString().trimmed().isEmpty()
                    ? QString("payroll_%1").arg(index + 1)
                    : source.value("name").toString().trimmed()
            );
            normalized.insert(
                "title",
                source.value("title").toString().trimmed().isEmpty()
                    ? normalized.value("name").toString()
                    : source.value("title").toString().trimmed()
            );
            const QDate postingDate = QDate::fromString(source.value("postingDate").toString(), Qt::ISODate);
            normalized.insert("postingDate", postingDate.isValid() ? postingDate : QDate::currentDate());
            normalized.insert("fields", fields);
            scenarios_.append(normalized);
        }

        if( scenarios_.isEmpty() ) {
            IntegrationTestLog::warning("client payroll stress skipped empty scenario list");
            return;
        }

        kirjausWg_ = window_->findChild<KirjausWg*>("kirjausWg");
        if( !kirjausWg_ ) {
            IntegrationTestLog::warning("client payroll stress failed missing kirjaus widget");
            return;
        }

        QObject::connect(
            kirjausWg_->tosite(),
            &Tosite::talletettu,
            this,
            [this](int id, int tunniste, const QDate& pvm, const QString& sarja, int tila) {
                if( !saveInFlight_ || currentIndex_ >= scenarios_.count() )
                    return;
                const QVariantMap scenario = scenarios_.at(currentIndex_).toMap();
                const QVariantMap fields = scenario.value("fields").toMap();
                saveInFlight_ = false;
                IntegrationTestLog::info(
                    "client payroll saved seq=", (currentIndex_ + 1),
                    "scenario=", scenario.value("name").toString(),
                    "tosite=", id,
                    "tunniste=", tunniste,
                    "pvm=", pvm.toString(Qt::ISODate),
                    "sarja=", sarja,
                    "tila=", tila,
                    "rows=", payrollExpectedRows(fields),
                    "gross_cents=", payrollGrossCents(fields),
                    "net_cents=", payrollNetCents(fields)
                );
                currentIndex_ += 1;
                QTimer::singleShot(250, this, [this]() { runNext(); });
            }
        );
        QObject::connect(
            kirjausWg_->tosite(),
            &Tosite::tallennusvirhe,
            this,
            [this](int virhe) {
                if( !saveInFlight_ || currentIndex_ >= scenarios_.count() )
                    return;
                const QVariantMap scenario = scenarios_.at(currentIndex_).toMap();
                saveInFlight_ = false;
                IntegrationTestLog::warning(
                    "client payroll stress failed seq=", (currentIndex_ + 1),
                    "scenario=", scenario.value("name").toString(),
                    "virhe=", virhe
                );
            }
        );

        IntegrationTestLog::info("client payroll stress start total=", scenarios_.count(), "path=", scenarioPath_);
        QTimer::singleShot(250, this, [this]() { runNext(); });
    }

private:
    void runNext()
    {
        if( !window_ || !kirjausWg_ || saveInFlight_ )
            return;

        if( currentIndex_ >= scenarios_.count() ) {
            IntegrationTestLog::info("client payroll stress completed total=", scenarios_.count());
            return;
        }

        const QVariantMap scenario = scenarios_.at(currentIndex_).toMap();
        const QVariantMap fields = scenario.value("fields").toMap();
        const QDate postingDate = scenario.value("postingDate").toDate();

        window_->valitseSivu(KitupiikkiIkkuna::KIRJAUSSIVU, false, true);
        kirjausWg_->tosite()->nollaa(postingDate.isValid() ? postingDate : QDate::currentDate(), TositeTyyppi::PALKKA);
        kirjausWg_->tosite()->asetaOtsikko(scenario.value("title").toString());

        PalkkaApuri* apuri = qobject_cast<PalkkaApuri*>(kirjausWg_->apuri());
        if( !apuri ) {
            IntegrationTestLog::warning("client payroll stress failed missing palkka apuri seq=", (currentIndex_ + 1));
            return;
        }

        apuri->applyIntegrationPayload(fields);
        saveInFlight_ = true;
        IntegrationTestLog::info(
            "client payroll scenario start seq=", (currentIndex_ + 1),
            "scenario=", scenario.value("name").toString(),
            "title=", scenario.value("title").toString(),
            "pvm=", postingDate.toString(Qt::ISODate),
            "rows=", payrollExpectedRows(fields),
            "gross_cents=", payrollGrossCents(fields),
            "net_cents=", payrollNetCents(fields)
        );
        QMetaObject::invokeMethod(kirjausWg_, "valmis", Qt::QueuedConnection);
    }

    KitupiikkiIkkuna* window_ = nullptr;
    KirjausWg* kirjausWg_ = nullptr;
    QString scenarioPath_;
    QVariantList scenarios_;
    int currentIndex_ = 0;
    bool started_ = false;
    bool saveInFlight_ = false;
};

class SystemImportRunner : public QObject
{
public:
    SystemImportRunner(KitupiikkiIkkuna* window, const QString& payloadPath)
        : QObject(window), window_(window), payloadPath_(payloadPath)
    {
    }

    void start()
    {
        if( started_ )
            return;
        started_ = true;

        if( payloadPath_.trimmed().isEmpty() ) {
            IntegrationTestLog::warning("client system import skipped missing payload path");
            return;
        }

        QFile file(payloadPath_);
        if( !file.open(QIODevice::ReadOnly) ) {
            IntegrationTestLog::warning("client system import skipped unreadable payload path=", payloadPath_);
            return;
        }

        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
        payload_ = document.object().toVariantMap();
        if( payload_.isEmpty() || payload_.value("viennit").toList().isEmpty() ) {
            IntegrationTestLog::warning("client system import skipped empty payload path=", payloadPath_);
            return;
        }

        kirjausWg_ = window_->findChild<KirjausWg*>("kirjausWg");
        if( !kirjausWg_ ) {
            IntegrationTestLog::warning("client system import failed missing kirjaus widget");
            return;
        }

        QObject::connect(
            kirjausWg_->tosite(),
            &Tosite::talletettu,
            this,
            [this](int id, int tunniste, const QDate& pvm, const QString& sarja, int tila) {
                if( !saveInFlight_ )
                    return;
                saveInFlight_ = false;
                IntegrationTestLog::info(
                    "client system import saved batch=", payload_.value("batchId").toString(),
                    "source=", payload_.value("source").toString(),
                    "tosite=", id,
                    "tunniste=", tunniste,
                    "pvm=", pvm.toString(Qt::ISODate),
                    "sarja=", sarja,
                    "tila=", tila,
                    "rows=", systemImportExpectedRows(payload_)
                );
            }
        );
        QObject::connect(
            kirjausWg_->tosite(),
            &Tosite::tallennusvirhe,
            this,
            [this](int virhe) {
                if( !saveInFlight_ )
                    return;
                saveInFlight_ = false;
                IntegrationTestLog::warning(
                    "client system import failed batch=", payload_.value("batchId").toString(),
                    "virhe=", virhe
                );
            }
        );

        QTimer::singleShot(250, this, [this]() { run(); });
    }

private:
    void run()
    {
        if( !window_ || !kirjausWg_ || saveInFlight_ )
            return;

        const QDate postingDate = systemImportPostingDate(payload_);
        window_->valitseSivu(KitupiikkiIkkuna::KIRJAUSSIVU, false, true);
        kirjausWg_->tosite()->nollaa(postingDate.isValid() ? postingDate : QDate::currentDate(), TositeTyyppi::PALKKA);
        if( !payload_.value("otsikko").toString().trimmed().isEmpty() )
            kirjausWg_->tosite()->asetaOtsikko(payload_.value("otsikko").toString().trimmed());

        saveInFlight_ = true;
        IntegrationTestLog::info(
            "client system import start batch=", payload_.value("batchId").toString(),
            "source=", payload_.value("source").toString(),
            "title=", payload_.value("otsikko").toString(),
            "pvm=", postingDate.toString(Qt::ISODate),
            "rows=", systemImportExpectedRows(payload_)
        );
        QMetaObject::invokeMethod(kirjausWg_, "tuonti", Qt::DirectConnection, Q_ARG(QVariantMap, payload_));
        QMetaObject::invokeMethod(kirjausWg_, "valmis", Qt::QueuedConnection);
    }

    KitupiikkiIkkuna* window_ = nullptr;
    KirjausWg* kirjausWg_ = nullptr;
    QString payloadPath_;
    QVariantMap payload_;
    bool started_ = false;
    bool saveInFlight_ = false;
};

int purchaseInvoiceExpectedRows(const QVariantMap& payload)
{
    if( payload.value("tyyppi").toInt() == TositeTyyppi::SAAPUNUTVERKKOLASKU )
        return qMax(1, payload.value("alv").toList().count());
    return 1;
}

// Purchase/incoming invoices (KULULASKU, SAAPUNUTVERKKOLASKU) are ordinary KirjausWg
// vouchers handled by TuloMenoApuri, so this reuses the exact SystemImportRunner
// mechanism (nollaa + tuonti + valmis) looped over multiple scenarios like
// PayrollStressRunner. Unlike sales invoices, there is no separate "send" step.
class PurchaseInvoiceStressRunner : public QObject
{
public:
    PurchaseInvoiceStressRunner(KitupiikkiIkkuna* window, const QString& scenarioPath)
        : QObject(window), window_(window), scenarioPath_(scenarioPath)
    {
    }

    void start()
    {
        if( started_ )
            return;
        started_ = true;

        if( scenarioPath_.trimmed().isEmpty() ) {
            IntegrationTestLog::warning("client purchase invoice stress skipped missing scenario path");
            return;
        }

        QFile file(scenarioPath_);
        if( !file.open(QIODevice::ReadOnly) ) {
            IntegrationTestLog::warning("client purchase invoice stress skipped unreadable scenario path=", scenarioPath_);
            return;
        }

        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
        QVariantList rows;
        if( document.isArray() ) {
            rows = document.array().toVariantList();
        } else {
            rows = document.object().toVariantMap().value("scenarios").toList();
        }

        for( int index = 0; index < rows.count(); ++index ) {
            const QVariantMap source = rows.at(index).toMap();
            QVariantMap payload = source.value("payload").toMap();
            if( payload.isEmpty() )
                payload = source;
            payload.remove("name");
            payload.remove("title");
            payload.remove("postingDate");

            QVariantMap normalized;
            normalized.insert(
                "name",
                source.value("name").toString().trimmed().isEmpty()
                    ? QString("purchase_invoice_%1").arg(index + 1)
                    : source.value("name").toString().trimmed()
            );
            normalized.insert(
                "title",
                source.value("title").toString().trimmed().isEmpty()
                    ? normalized.value("name").toString()
                    : source.value("title").toString().trimmed()
            );
            const QDate postingDate = QDate::fromString(source.value("postingDate").toString(), Qt::ISODate);
            normalized.insert("postingDate", postingDate.isValid() ? postingDate : QDate::currentDate());
            normalized.insert("payload", payload);
            scenarios_.append(normalized);
        }

        if( scenarios_.isEmpty() ) {
            IntegrationTestLog::warning("client purchase invoice stress skipped empty scenario list");
            return;
        }

        kirjausWg_ = window_->findChild<KirjausWg*>("kirjausWg");
        if( !kirjausWg_ ) {
            IntegrationTestLog::warning("client purchase invoice stress failed missing kirjaus widget");
            return;
        }

        QObject::connect(
            kirjausWg_->tosite(),
            &Tosite::talletettu,
            this,
            [this](int id, int tunniste, const QDate& pvm, const QString& sarja, int tila) {
                if( !saveInFlight_ || currentIndex_ >= scenarios_.count() )
                    return;
                const QVariantMap scenario = scenarios_.at(currentIndex_).toMap();
                const QVariantMap payload = scenario.value("payload").toMap();
                saveInFlight_ = false;
                IntegrationTestLog::info(
                    "client purchase invoice saved seq=", (currentIndex_ + 1),
                    "scenario=", scenario.value("name").toString(),
                    "tosite=", id,
                    "tunniste=", tunniste,
                    "pvm=", pvm.toString(Qt::ISODate),
                    "sarja=", sarja,
                    "tila=", tila,
                    "rows=", purchaseInvoiceExpectedRows(payload)
                );
                currentIndex_ += 1;
                QTimer::singleShot(250, this, [this]() { runNext(); });
            }
        );
        QObject::connect(
            kirjausWg_->tosite(),
            &Tosite::tallennusvirhe,
            this,
            [this](int virhe) {
                if( !saveInFlight_ || currentIndex_ >= scenarios_.count() )
                    return;
                const QVariantMap scenario = scenarios_.at(currentIndex_).toMap();
                saveInFlight_ = false;
                IntegrationTestLog::warning(
                    "client purchase invoice stress failed seq=", (currentIndex_ + 1),
                    "scenario=", scenario.value("name").toString(),
                    "virhe=", virhe
                );
            }
        );

        IntegrationTestLog::info("client purchase invoice stress start total=", scenarios_.count(), "path=", scenarioPath_);
        QTimer::singleShot(250, this, [this]() { runNext(); });
    }

private:
    void runNext()
    {
        if( !window_ || !kirjausWg_ || saveInFlight_ )
            return;

        if( currentIndex_ >= scenarios_.count() ) {
            IntegrationTestLog::info("client purchase invoice stress completed total=", scenarios_.count());
            return;
        }

        const QVariantMap scenario = scenarios_.at(currentIndex_).toMap();
        const QVariantMap payload = scenario.value("payload").toMap();
        const QDate postingDate = scenario.value("postingDate").toDate();
        const int tyyppi = payload.value("tyyppi").toInt() == TositeTyyppi::SAAPUNUTVERKKOLASKU
                ? TositeTyyppi::SAAPUNUTVERKKOLASKU
                : TositeTyyppi::KULULASKU;

        window_->valitseSivu(KitupiikkiIkkuna::KIRJAUSSIVU, false, true);
        // Reset with a generic type first (like an operator opening a fresh voucher),
        // then drive the real type combo below -- matching real usage instead of
        // jumping straight to the target type.
        kirjausWg_->tosite()->nollaa(postingDate.isValid() ? postingDate : QDate::currentDate(), TositeTyyppi::MENO);

        if( QComboBox* tyyppiCombo = kirjausWg_->findChild<QComboBox*>("tositetyyppiCombo") ) {
            clickTestWidget(tyyppiCombo, "purchase-invoice-tyyppi-combo");
            const int idx = tyyppiCombo->findData(tyyppi, TositeTyyppiModel::KoodiRooli);
            if( idx >= 0 )
                tyyppiCombo->setCurrentIndex(idx);
            else
                IntegrationTestLog::warning("client purchase invoice tyyppi not selectable tyyppi=", tyyppi);
        }

        TuloMenoApuri* apuri = qobject_cast<TuloMenoApuri*>(kirjausWg_->apuri());
        if( !apuri ) {
            IntegrationTestLog::warning("client purchase invoice stress failed missing tulomeno apuri seq=", (currentIndex_ + 1));
            return;
        }

        // TuloMenoApuri::maksutapaMuuttui() only auto-fills the counterparty/
        // liability account (vastatiliLine) from a maksutapaCombo entry that
        // has a real account attached. This test company has no configured
        // payment methods (maksutavat-), so the combo only has the "all
        // counter accounts" placeholder (tili=0) -- exactly the situation the
        // app itself handles by showing vastatiliLine/vastatiliLabel for
        // manual entry (see TuloMenoApuri::maksutapaMuuttui, `!maksutapatili`).
        // Do what a real user would do in that state: type a real liability
        // account into vastatiliLine directly.
        if( QComboBox* maksutapaCombo = apuri->findChild<QComboBox*>("maksutapaCombo") ) {
            clickTestWidget(maksutapaCombo, "purchase-invoice-maksutapa-combo");
            int targetIdx = -1;
            for( int i = 0; i < maksutapaCombo->count(); ++i ) {
                if( maksutapaCombo->itemData(i, Qt::UserRole).toInt() != 0 ) {
                    targetIdx = i;
                    break;
                }
            }
            if( targetIdx >= 0 && targetIdx != maksutapaCombo->currentIndex() ) {
                maksutapaCombo->setCurrentIndex(targetIdx);
            } else if( targetIdx < 0 ) {
                if( TilinvalintaLine* vastatiliLine = apuri->findChild<TilinvalintaLine*>("vastatiliLine") ) {
                    const int ostovelatTili = kp()->tilit()->tiliTyypilla(TiliLaji::OSTOVELKA).numero();
                    if( ostovelatTili ) {
                        clickTestWidget(vastatiliLine, "purchase-invoice-vastatili-line");
                        vastatiliLine->valitseTiliNumerolla(ostovelatTili);
                    } else {
                        IntegrationTestLog::warning("client purchase invoice no ostovelat account found");
                    }
                }
            }
        }

        typeInto(kirjausWg_->findChild<QLineEdit*>("otsikkoEdit"), scenario.value("title").toString(), "purchase-invoice-otsikko");

        const QString supplierName = payload.value("kumppaninimi").toString();
        if( !supplierName.isEmpty() ) {
            if( QWidget* asiakasToimittaja = apuri->findChild<QWidget*>("asiakasToimittaja") ) {
                if( QComboBox* combo = asiakasToimittaja->findChild<QComboBox*>() ) {
                    if( QLineEdit* comboEdit = combo->lineEdit() ) {
                        typeInto(comboEdit, supplierName, "purchase-invoice-toimittaja");
                        sendKeyEvent(comboEdit, Qt::Key_Return, QString());
                    }
                }
            }
        }

        typeInto(apuri->findChild<QLineEdit*>("viiteEdit"), payload.value("viite").toString(), "purchase-invoice-viite");
        typeInto(apuri->findChild<QLineEdit*>("laskuNumeroEdit"), payload.value("laskunnumero").toString(), "purchase-invoice-numero");
        const QDate erapvm = payload.value("erapvm").toDate();
        if( erapvm.isValid() )
            typeIntoDateField(apuri->findChild<QLineEdit*>("erapaivaEdit"), erapvm, "purchase-invoice-erapvm");
        typeEuro(apuri->findChild<QLineEdit*>("maaraEdit"), payload.value("summa").toString(), "purchase-invoice-maara");

        saveInFlight_ = true;
        IntegrationTestLog::info(
            "client purchase invoice scenario start seq=", (currentIndex_ + 1),
            "scenario=", scenario.value("name").toString(),
            "title=", scenario.value("title").toString(),
            "pvm=", postingDate.toString(Qt::ISODate),
            "tyyppi=", tyyppi,
            "rows=", purchaseInvoiceExpectedRows(payload)
        );

        QTimer::singleShot(300, this, [this]() { clickSave(0); });
    }

    void clickSave(int attempt)
    {
        QPushButton* valmisNappi = kirjausWg_->findChild<QPushButton*>("valmisNappi");
        if( !valmisNappi || !valmisNappi->isEnabled() ) {
            if( attempt >= 20 ) {
                IntegrationTestLog::warning("client purchase invoice save button never enabled, giving up");
                saveInFlight_ = false;
                return;
            }
            QTimer::singleShot(300, this, [this, attempt]() { clickSave(attempt + 1); });
            return;
        }
        clickTestWidget(valmisNappi, "purchase-invoice-valmis");
        // A "similar voucher already exists" confirmation can pop up async after
        // the click (KirjausWg::tarkastaTuplatJaTallenna); if so, confirm "Yes"
        // rather than leaving it stuck on the default Cancel.
        QTimer::singleShot(400, this, [this]() { confirmDuplicateWarningIfAny(0); });
    }

    void confirmDuplicateWarningIfAny(int attempt)
    {
        if( QWidget* box = findTopLevelByClassName("QMessageBox", window_) ) {
            if( auto* messageBox = qobject_cast<QMessageBox*>(box) ) {
                IntegrationTestLog::info("client purchase invoice confirming message box text=", messageBox->text());
                if( QAbstractButton* yes = messageBox->button(QMessageBox::Yes) )
                    clickTestWidget(yes, "purchase-invoice-duplicate-yes");
                else
                    messageBox->accept();
            }
            return;
        }
        if( attempt < 10 )
            QTimer::singleShot(200, this, [this, attempt]() { confirmDuplicateWarningIfAny(attempt + 1); });
    }

    KitupiikkiIkkuna* window_ = nullptr;
    KirjausWg* kirjausWg_ = nullptr;
    QString scenarioPath_;
    QVariantList scenarios_;
    int currentIndex_ = 0;
    bool started_ = false;
    bool saveInFlight_ = false;
};

// Sales invoices (MYYNTILASKU) are a separate module from KirjausWg, driven
// through LaskuDialogiTehdas::myyntilasku() -> a real, shown TavallinenLaskuDialogi.
// Unlike purchase invoices, saving with tilaan=LAHETETAAN also triggers a "send"
// step (LaskunToimittaja::toimita()) after the dialog itself closes -- the dialog
// closing only proves "saved", so completion is keyed off Kirjanpito::onni's
// "Lasku toimitettu" text, the one signal that fires after delivery actually finishes.
class SalesInvoiceStressRunner : public QObject
{
public:
    SalesInvoiceStressRunner(KitupiikkiIkkuna* window, const QString& scenarioPath)
        : QObject(window), window_(window), scenarioPath_(scenarioPath)
    {
    }

    void start()
    {
        if( started_ )
            return;
        started_ = true;

        if( scenarioPath_.trimmed().isEmpty() ) {
            IntegrationTestLog::warning("client sales invoice stress skipped missing scenario path");
            return;
        }
        QFile file(scenarioPath_);
        if( !file.open(QIODevice::ReadOnly) ) {
            IntegrationTestLog::warning("client sales invoice stress skipped unreadable scenario path=", scenarioPath_);
            return;
        }
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
        QVariantList rows;
        if( document.isArray() )
            rows = document.array().toVariantList();
        else
            rows = document.object().toVariantMap().value("scenarios").toList();

        for( int index = 0; index < rows.count(); ++index ) {
            const QVariantMap source = rows.at(index).toMap();
            QVariantMap payload = source.value("payload").toMap();
            if( payload.isEmpty() )
                payload = source;
            QVariantMap normalized;
            normalized.insert(
                "name",
                source.value("name").toString().trimmed().isEmpty()
                    ? QString("sales_invoice_%1").arg(index + 1)
                    : source.value("name").toString().trimmed()
            );
            const QDate invoiceDate = QDate::fromString(source.value("invoiceDate").toString(), Qt::ISODate);
            normalized.insert("invoiceDate", invoiceDate.isValid() ? invoiceDate : QDate::currentDate());
            normalized.insert("payload", payload);
            scenarios_.append(normalized);
        }
        if( scenarios_.isEmpty() ) {
            IntegrationTestLog::warning("client sales invoice stress skipped empty scenario list");
            return;
        }

        IntegrationTestLog::info("client sales invoice stress start total=", scenarios_.count(), "path=", scenarioPath_);
        QTimer::singleShot(250, this, [this]() { runNext(); });
    }

private:
    void runNext()
    {
        if( currentIndex_ >= scenarios_.count() ) {
            IntegrationTestLog::info("client sales invoice stress completed total=", scenarios_.count());
            return;
        }

        const QVariantMap scenario = scenarios_.at(currentIndex_).toMap();
        const QVariantMap payload = scenario.value("payload").toMap();
        const QDate invoiceDate = scenario.value("invoiceDate").toDate();

        KantaLaskuDialogi* dlg = LaskuDialogiTehdas::myyntilasku();
        if( !dlg ) {
            IntegrationTestLog::warning("client sales invoice stress failed to create dialog seq=", (currentIndex_ + 1));
            return;
        }
        dialog_ = dlg;

        // The dialog has just been constructed/shown -- its children have no
        // layout/geometry yet on this same event-loop turn (a KpDateEdit typed
        // into right here silently keeps its default/current-date text, and
        // QAbstractItemView::edit() on the line-item table fails outright).
        // Defer every interaction to let the dialog actually render first.
        QTimer::singleShot(300, this, [this, payload, invoiceDate]() { fillLineItemAndSave(payload, invoiceDate, 0); });
    }

    void fillLineItemAndSave(const QVariantMap& payload, const QDate& invoiceDate, int attempt)
    {
        if( !dialog_ )
            return;

        if( QLineEdit* pvmEdit = dialog_->findChild<QLineEdit*>("laskuPvm") ) {
            typeIntoDateField(pvmEdit, invoiceDate, "sales-invoice-pvm");
        }

        // Avoid the real modal print dialog on save: force "do not print" delivery.
        if( QComboBox* laskutusCombo = dialog_->findChild<QComboBox*>("laskutusCombo") ) {
            const int idx = laskutusCombo->findData(Lasku::EITULOSTETA);
            if( idx >= 0 )
                laskutusCombo->setCurrentIndex(idx);
            else
                IntegrationTestLog::warning("client sales invoice EITULOSTETA option not found");
        }

        QTableView* rivitView = dialog_->findChild<QTableView*>("rivitView");
        QAbstractItemModel* model = rivitView ? rivitView->model() : nullptr;
        if( !rivitView || !model || model->rowCount() == 0 || !rivitView->isVisible() ) {
            if( attempt >= 20 ) {
                IntegrationTestLog::warning("client sales invoice missing line-item row");
            } else {
                QTimer::singleShot(300, this, [this, payload, invoiceDate, attempt]() { fillLineItemAndSave(payload, invoiceDate, attempt + 1); });
                return;
            }
        } else {
            // QAbstractItemView::edit() on a freshly-shown top-level dialog's
            // table reliably fails here ("edit: editing failed") even once
            // the view reports itself visible/active -- its internal
            // geometry/layout cache isn't settled yet in this headless-style
            // driving. setData() is exactly what the cell editors' own
            // setModelData() would have called on commit (see
            // TositeRivit::setData), so driving the real, visible dialog's
            // real model this way still exercises the same business logic a
            // human's keystrokes would, without depending on that lifecycle.
            // Setting AHINTA on the row that is currently the model's last row
            // makes TositeRivit::setData() auto-append a fresh blank row right
            // there (mirrors real usage: the grid always keeps one open blank
            // row at the end) -- do that first, then set the description, so
            // the description is the last write and isn't disturbed by it.
            const QModelIndex hintaIdx = model->index(0, 3);
            rivitView->setCurrentIndex(hintaIdx);
            clickTestWidget(rivitView, "sales-invoice-rivi-hinta");
            bool ok = false;
            const double hinta = payload.value("yksikkohinta").toString().toDouble(&ok);
            if( ok )
                model->setData(hintaIdx, hinta, Qt::EditRole);

            const QModelIndex nimikeIdx = model->index(0, 0);
            rivitView->setCurrentIndex(nimikeIdx);
            clickTestWidget(rivitView, "sales-invoice-rivi-nimike");
            model->setData(nimikeIdx, payload.value("kuvaus").toString(), Qt::EditRole);
        }

        saveInFlight_ = true;
        IntegrationTestLog::info(
            "client sales invoice scenario start seq=", (currentIndex_ + 1),
            "pvm=", dialog_->findChild<QLineEdit*>("laskuPvm") ? dialog_->findChild<QLineEdit*>("laskuPvm")->text() : QString()
        );

        QObject::connect(kp(), &Kirjanpito::onni, this, &SalesInvoiceStressRunner::handleOnni);
        QObject::connect(dialog_, &QDialog::finished, this, &SalesInvoiceStressRunner::handleDialogFinished);

        QTimer::singleShot(300, this, [this]() { clickSave(0); });
    }

    void clickSave(int attempt)
    {
        if( !dialog_ )
            return;
        QPushButton* valmisNappi = dialog_->findChild<QPushButton*>("valmisNappi");
        if( !valmisNappi || !valmisNappi->isEnabled() ) {
            if( attempt >= 20 ) {
                QPushButton* tallennaNappi = dialog_->findChild<QPushButton*>("tallennaNappi");
                QPushButton* luonnosNappi = dialog_->findChild<QPushButton*>("luonnosNappi");
                IntegrationTestLog::warning(
                    "client sales invoice save button never enabled, giving up",
                    "tallennaEnabled=", tallennaNappi ? tallennaNappi->isEnabled() : false,
                    "luonnosEnabled=", luonnosNappi ? luonnosNappi->isEnabled() : false
                );
                saveInFlight_ = false;
                return;
            }
            QTimer::singleShot(300, this, [this, attempt]() { clickSave(attempt + 1); });
            return;
        }
        clickTestWidget(valmisNappi, "sales-invoice-valmis");
        // tarkasta()-validation failures and save/network errors both surface as
        // a blocking QMessageBox rather than a signal this class can reach
        // (Tosite* is protected on KantaLaskuDialogi) -- detect and log it.
        QTimer::singleShot(400, this, [this]() { watchForErrorDialog(0); });
    }

    void watchForErrorDialog(int attempt)
    {
        if( !saveInFlight_ )
            return;
        if( QWidget* box = findTopLevelByClassName("QMessageBox", window_) ) {
            if( auto* messageBox = qobject_cast<QMessageBox*>(box) ) {
                saveInFlight_ = false;
                IntegrationTestLog::warning(
                    "client sales invoice stress blocked by dialog seq=", (currentIndex_ + 1),
                    "text=", messageBox->text()
                );
                messageBox->accept();
            }
            return;
        }
        if( attempt < 15 )
            QTimer::singleShot(200, this, [this, attempt]() { watchForErrorDialog(attempt + 1); });
    }

    void handleDialogFinished(int result)
    {
        IntegrationTestLog::info("client sales invoice dialog finished seq=", (currentIndex_ + 1), "result=", result);
        dialog_ = nullptr;
    }

    void handleOnni(const QString& teksti, Kirjanpito::Onni onni)
    {
        Q_UNUSED(onni);
        if( !saveInFlight_ || !teksti.contains("toimitettu") )
            return;
        saveInFlight_ = false;
        IntegrationTestLog::info("client sales invoice sent seq=", (currentIndex_ + 1), "teksti=", teksti);
        currentIndex_ += 1;
        QTimer::singleShot(400, this, [this]() { runNext(); });
    }

    KitupiikkiIkkuna* window_ = nullptr;
    QPointer<KantaLaskuDialogi> dialog_;
    QString scenarioPath_;
    QVariantList scenarios_;
    int currentIndex_ = 0;
    bool started_ = false;
    bool saveInFlight_ = false;
};

// VAT filing: navigate to the real ALVSIVU page, click the real "tilitaNappi"
// button (same as AlvSivu::ilmoita()'s wiring), wait for the async AlvLaskelma
// calculation to populate a real (non-modal) AlvIlmoitusDialog, then click its
// real OK button. Defaults to leaving "ilmoitaGroup" (submit-to-Verohallinto)
// unchecked -- local save only -- since real electronic filing already has
// dedicated coverage via cloud/scripts/smoke_vat_submission.py and repeatedly
// hitting the tax authority's test API from a stress loop isn't warranted.
// VAT correction joint-test runner (--test-vat-correction [mode:]yyyy-MM-dd).
// Same chains as AlvSivu/AlvIlmoitusDialog, minus the confirmation dialogs.
// Modes:
//   correction (default) – replacement return (reason CLC) + difference voucher
//   resend   – latest filing is not_received: live vero-check, then a NEW
//              filing (no replacement) with the same figures
//   unlock   – POST /alv/<latest>/korjaus (period filed elsewhere, period_check
//              mismatch), then a correction
//   inspect  – log the period's rows: Vero column text, veroCheck status/total
//   pdf      – GET the Vero return PDF for the period's latest row
// Logs one RESULT line: BLOCKED, SAVED, OK or ERROR.
class VatCorrectionRunner : public QObject
{
public:
    VatCorrectionRunner(KitupiikkiIkkuna* window, const QString& arg)
        : QObject(window)
    {
        const int kp = arg.indexOf(':');
        tila_ = kp > 0 ? arg.left(kp) : QStringLiteral("correction");
        paattyy_ = QDate::fromString(kp > 0 ? arg.mid(kp + 1) : arg, Qt::ISODate);
    }

    void start()
    {
        IntegrationTestLog::info("client vat correction start mode=", tila_,
                                 "period=", paattyy_.toString(Qt::ISODate),
                                 "vero=", kp()->pilvi()->service("vero"));
        if( !paattyy_.isValid() ) {
            tulos("ERROR", "invalid period");
            return;
        }
        lataaJa([this]() { ajaTila(); });
    }

private:
    void lataaJa(std::function<void()> jatko)
    {
        AlvIlmoitustenModel* malli = kp()->alvIlmoitukset();
        auto* yhteys = new QMetaObject::Connection;
        // /alv/history tulee erikseen /alv:n jälkeen: odotetaan veroCheck-päivitystä
        *yhteys = connect(malli, &AlvIlmoitustenModel::veroCheckPaivitetty, this, [yhteys, jatko]() {
            QObject::disconnect(*yhteys);
            delete yhteys;
            QTimer::singleShot(200, jatko);
        });
        malli->lataa();
    }

    // Kauden rivit: uusin ensin (malli on jo järjestetty)
    QList<QModelIndex> rivit() const
    {
        QList<QModelIndex> lista;
        AlvIlmoitustenModel* malli = kp()->alvIlmoitukset();
        for( int r = 0; r < malli->rowCount(); r++) {
            const QModelIndex i = malli->index(r, 0);
            if( i.data(AlvIlmoitustenModel::PaattyyRooli).toDate() == paattyy_)
                lista << i;
        }
        return lista;
    }

    void ajaTila()
    {
        logitaRivit();
        if( tila_ == QStringLiteral("inspect")) {
            tulos("OK", "inspect done");
        } else if( tila_ == QStringLiteral("pdf")) {
            pdf();
        } else if( tila_ == QStringLiteral("resend")) {
            uudelleen();
        } else if( tila_ == QStringLiteral("unlock")) {
            avaa();
        } else if( tila_ == QStringLiteral("check")) {
            tarkista();
        } else if( tila_ == QStringLiteral("cleanup")) {
            siivoa();
        } else {
            laske(QStringLiteral("CLC"));
        }
    }

    void logitaRivit()
    {
        for( const QModelIndex& i : rivit()) {
            const QVariantMap c = i.data(AlvIlmoitustenModel::VeroCheckRooli).toMap();
            const QModelIndex sarake = i.sibling(i.row(), AlvIlmoitustenModel::VEROTARKISTUS);
            IntegrationTestLog::info("client vat row tosite=", i.data(AlvIlmoitustenModel::TositeIdRooli).toInt(),
                                     "sent=", i.data(AlvIlmoitustenModel::LahetettyRooli).toBool(),
                                     "replaced=", i.data(AlvIlmoitustenModel::KorvattuRooli).toBool(),
                                     "filingId=", i.data(AlvIlmoitustenModel::FilingIdRooli).toInt(),
                                     "status=", c.value("status").toString(),
                                     "veroTotal=", c.value("veroTotal").toString(),
                                     "column=", sarake.data(Qt::DisplayRole).toString());
        }
    }

    void pdf()
    {
        const QList<QModelIndex> lista = rivit();
        if( lista.isEmpty()) { tulos("ERROR", "no rows"); return; }
        const QModelIndex i = lista.first();
        const int filingId = i.data(AlvIlmoitustenModel::FilingIdRooli).toInt();
        const QString polku = filingId
            ? QString("/alv/history/%1/vero-pdf").arg(filingId)
            : QString("/alv/period/%1/vero-pdf").arg(paattyy_.toString("yyyy-MM-dd"));
        KpKysely* kysely = kpk(polku, KpKysely::GET);
        connect(kysely, &KpKysely::vastaus, this, [this, polku](QVariant* data) {
            const QByteArray b = data->toByteArray();
            tulos(b.startsWith("%PDF") ? "OK" : "ERROR",
                  QString("%1 bytes=%2 pdf=%3").arg(polku).arg(b.size()).arg(b.startsWith("%PDF")));
        });
        connect(kysely, &KpKysely::virhe, this, [this, polku](int k, const QString& s, QVariant v) {
            tulos("ERROR", QString("%1 %2 %3 %4").arg(polku).arg(k).arg(s, v.toMap().value("error").toString()));
        });
        kysely->kysy();
    }

    void uudelleen()
    {
        int filingId = 0;
        for( const QModelIndex& i : rivit())
            if( i.data(AlvIlmoitustenModel::LahetettyRooli).toBool() &&
                !i.data(AlvIlmoitustenModel::KorvattuRooli).toBool() &&
                i.data(AlvIlmoitustenModel::VeroCheckRooli).toMap().value("status").toString() == QStringLiteral("not_received"))
                filingId = i.data(AlvIlmoitustenModel::FilingIdRooli).toInt();
        if( !filingId) { tulos("BLOCKED", "no not_received filing in period"); return; }
        KpKysely* kysely = kpk(QString("/alv/history/%1/vero-check").arg(filingId), KpKysely::POST);
        connect(kysely, &KpKysely::vastaus, this, [this, filingId](QVariant* data) {
            const QVariantMap c = data->toMap().value("veroCheck").toMap();
            IntegrationTestLog::info("client vat resend live check filingId=", filingId, "status=", c.value("status").toString());
            if( c.value("status").toString() != QStringLiteral("not_received")) {
                tulos("BLOCKED", "vero now has the return: " + c.value("status").toString());
                return;
            }
            laske(QString());   // uusi ilmoitus, ei korjauksen syytä
        });
        connect(kysely, &KpKysely::virhe, this, [this](int k, const QString& s, QVariant) {
            tulos("BLOCKED", QString("live check failed %1 %2").arg(k).arg(s));
        });
        kysely->kysy();
    }

    // "Tarkista Verohallinnosta": voimassa oleva lähetetty ilmoitus (filingId)
    // tai muuten kausivertailu, sitten mallin rivit uudelleen
    void tarkista()
    {
        int filingId = 0;
        for( const QModelIndex& i : rivit())
            if( !filingId && i.data(AlvIlmoitustenModel::LahetettyRooli).toBool() &&
                !i.data(AlvIlmoitustenModel::KorvattuRooli).toBool())
                filingId = i.data(AlvIlmoitustenModel::FilingIdRooli).toInt();
        const QString polku = filingId
            ? QString("/alv/history/%1/vero-check").arg(filingId)
            : QString("/alv/period/%1/vero-check").arg(paattyy_.toString("yyyy-MM-dd"));
        KpKysely* kysely = kpk(polku, KpKysely::POST);
        connect(kysely, &KpKysely::vastaus, this, [this, polku](QVariant* data) {
            const QVariantMap c = data->toMap().value("veroCheck").toMap();
            IntegrationTestLog::info("client vat check", polku, "status=", c.value("status").toString(),
                                     "veroTotal=", c.value("veroTotal").toString());
            lataaJa([this]() { logitaRivit(); tulos("OK", "check done"); });
        });
        connect(kysely, &KpKysely::virhe, this, [this, polku](int k, const QString& s, QVariant) {
            tulos("ERROR", QString("%1 %2 %3").arg(polku).arg(k).arg(s));
        });
        kysely->kysy();
    }

    // Kuten AlvSivu::avaaIlmoitus(): uuden laskelman tallennuksen jälkeen
    // poistetaan kauden korvattu lähettämätön laskelma
    void siivoa()
    {
        int poistettava = 0;
        bool uudempiLahetetty = false;
        for( const QModelIndex& i : rivit()) {    // uusin ensin
            if( i.data(AlvIlmoitustenModel::LahetettyRooli).toBool())
                uudempiLahetetty = true;
            else if( uudempiLahetetty && !poistettava)
                poistettava = i.data(AlvIlmoitustenModel::TositeIdRooli).toInt();
        }
        if( !poistettava) { tulos("OK", "nothing to clean up"); return; }
        KpKysely* kysely = kpk(QString("/tositteet/%1").arg(poistettava), KpKysely::DELETE);
        connect(kysely, &KpKysely::vastaus, this, [this, poistettava](QVariant*) {
            tulos("OK", QString("deleted unsent calculation %1").arg(poistettava));
        });
        connect(kysely, &KpKysely::virhe, this, [this, poistettava](int k, const QString& s, QVariant v) {
            tulos("BLOCKED", QString("delete %1 refused %2 %3 %4").arg(poistettava).arg(k)
                  .arg(s, v.toMap().value("code").toString()));
        });
        kysely->kysy();
    }

    void avaa()
    {
        const QList<QModelIndex> lista = rivit();
        if( lista.isEmpty()) { tulos("ERROR", "no rows"); return; }
        const int tositeId = lista.first().data(AlvIlmoitustenModel::TositeIdRooli).toInt();
        KpKysely* kysely = kpk(QString("/alv/%1/korjaus").arg(tositeId), KpKysely::POST);
        connect(kysely, &KpKysely::vastaus, this, [this, tositeId](QVariant*) {
            IntegrationTestLog::info("client vat unlock ok tosite=", tositeId);
            lataaJa([this]() { laske(QStringLiteral("CLC")); });
        });
        connect(kysely, &KpKysely::virhe, this, [this, tositeId](int k, const QString& s, QVariant v) {
            tulos("BLOCKED", QString("unlock %1 refused %2 %3 %4").arg(tositeId).arg(k)
                  .arg(s, v.toMap().value("code").toString()));
        });
        kysely->kysy();
    }

    void laske(const QString& korjauskoodi)
    {
        AlvIlmoitustenModel* malli = kp()->alvIlmoitukset();
        const QList<int> aiemmat = malli->kaudenTositteet(paattyy_);
        QStringList idt;
        for( int id : aiemmat) idt << QString::number(id);
        IntegrationTestLog::info("client vat correction previous ids=", idt.join(','),
                                 "replacement=", korjauskoodi);

        const AlvKausi kausi = malli->kaudet()->kausi(paattyy_);
        const QDate alku = kausi.alkupvm().isValid() ? kausi.alkupvm() : QDate(paattyy_.year(), paattyy_.month(), 1);

        // Sama ehto kuin AlvSivu::avaaIlmoitus(): lähetetyn kauden laskelma on erotus
        AlvLaskelma* l = new AlvLaskelma(this);
        if( !aiemmat.isEmpty() && malli->kaudellaLahetetty(paattyy_))
            l->asetaKorjattavat(aiemmat);
        connect(l, &AlvLaskelma::laskuVirhe, this, [this](const QString& s) { tulos("BLOCKED", s); });
        connect(l, &AlvLaskelma::ilmoitusVirhe, this, [this](const QString& k, const QString& v) {
            tulos("ERROR", QString("ilmoitusVirhe %1 %2").arg(k, v));
        });
        connect(l, &AlvLaskelma::tallennusVirhe, this, [this](const QString& k) {
            tulos("ERROR", QString("tallennusVirhe %1").arg(k));
        });
        connect(l, &AlvLaskelma::tallennettu, this, [this, l]() {
            tulos("SAVED", QString("full308=%1").arg(l->maksettava().display()));
        });
        connect(l, &Raportteri::valmis, this, [this, l, korjauskoodi](RaportinKirjoittaja) {
            l->korjaaHuojennus();
            l->kirjoitaLaskelma();
            l->kirjaaVerot();
            l->kirjaaHuojennus();
            if( l->onkoRoolitiliVirheita()) {
                tulos("ERROR", "roolitili");
                return;
            }
            l->valmisteleTosite();
            IntegrationTestLog::info("client vat correction submit to=", kp()->pilvi()->service("vero") + "/vat",
                                     "full308=", l->maksettava().display(), "replacement=", korjauskoodi);
            l->ilmoitaJaTallenna(korjauskoodi);
        });
        l->laske(alku, paattyy_);
    }

    void tulos(const QString& tila, const QString& viesti)
    {
        if( valmis_ )
            return;
        valmis_ = true;
        IntegrationTestLog::info("client vat correction RESULT=", tila, "mode=", tila_,
                                 "period=", paattyy_.toString(Qt::ISODate), "detail=", viesti);
    }

    QString tila_;
    QDate paattyy_;
    bool valmis_ = false;
};

// Joint-test checks (--test-ui-check mode). One "client ui check RESULT=" line each.
//   home        – planLabel text (book subscription) and the news header line
//   switch:<id> – start a token refresh for the open book and immediately open
//                 book <id>; then save a marker setting -> server must record it
//                 on <id> (race fix in PilviModel)
//   settingkey  – the Asetus key of Perusvalinnat's practice checkbox in the
//                 current UI language (must be "Harjoitus"), save it, and send
//                 a PATCH with a non-ASCII key (server must answer 400)
//   delete      – delete the open book; log the server code
//   newbook     – open the new-book web page (server checks the Bearer header)
class UiCheckRunner : public QObject
{
public:
    UiCheckRunner(KitupiikkiIkkuna* window, const QString& arg)
        : QObject(window), window_(window)
    {
        const int kp = arg.indexOf(':');
        tila_ = kp > 0 ? arg.left(kp) : arg;
        arvo_ = kp > 0 ? arg.mid(kp + 1) : QString();
    }

    void start()
    {
        IntegrationTestLog::info("client ui check start mode=", tila_, "arg=", arvo_,
                                 "cloud=", kp()->pilvi()->pilvi().id());
        if( tila_ == QStringLiteral("home")) koti();
        else if( tila_ == QStringLiteral("switch")) vaihto();
        else if( tila_ == QStringLiteral("settingkey")) asetusavain();
        else if( tila_ == QStringLiteral("delete")) poisto();
        else if( tila_ == QStringLiteral("newbook")) uusiKirja();
        else if( tila_ == QStringLiteral("inventory")) varasto(0);
        else if( tila_ == QStringLiteral("inventory-orphan")) { orpo_ = true; varasto(0); }
        else tulos("ERROR", "unknown mode");
    }

private:
    // inventory[:yyyy-MM-dd] – year-end inventory change on the fiscal year of the
    // date (default today): step 0 creates (+100 €), step 1 edits the same voucher
    // (+250 €), step 2 sets inventory back to the book balance -> voucher deleted
    void varasto(int vaihe)
    {
        const QDate pvm = arvo_.isEmpty() ? QDate::currentDate() : QDate::fromString(arvo_, Qt::ISODate);
        const Tilikausi kausi = kp()->tilikaudet()->tilikausiPaivalle(pvm);
        const int ennen = kausi.luku("varastonmuutos");
        auto* dlg = new Varastonmuutos(kausi, window_);
        dlg->show();
        QTimer::singleShot(5000, this, [this, dlg, vaihe, ennen, pvm]() {
            QTableWidget* taulu = dlg->findChild<QTableWidget*>();
            if( !taulu || taulu->rowCount() == 0 || !taulu->isEnabled()) {
                tulos("FAIL", QString("step=%1 no inventory rows (locked or no accounts)").arg(vaihe));
                return;
            }
            auto* inv = qobject_cast<QDoubleSpinBox*>(taulu->cellWidget(0, 3));
            const double perus = taulu->item(0, 2)->data(Qt::UserRole).toLongLong() / 100.0;
            const double lisa = vaihe == 0 ? 100.0 : vaihe == 1 ? 250.0 : 0.0;
            inv->setValue(perus + lisa);
            IntegrationTestLog::info("client inventory step=", vaihe, "account=", taulu->item(0, 0)->text(),
                                     "previousYear=", taulu->item(0, 1)->text(), "base=", perus,
                                     "change=", lisa, "voucherBefore=", ennen);
            connect(dlg, &Varastonmuutos::kirjattu, this, [this, vaihe, ennen, pvm]() {
                QTimer::singleShot(3000, this, [this, vaihe, ennen, pvm]() {
                    const int jalkeen = kp()->tilikaudet()->tilikausiPaivalle(pvm).luku("varastonmuutos");
                    IntegrationTestLog::info("client inventory step=", vaihe, "voucherAfter=", jalkeen);
                    if( vaihe == 0 && !jalkeen) { tulos("FAIL", "no voucher id stored"); return; }
                    if( vaihe == 0 && orpo_) {
                        // Keskeytynyt tallennus: tosite on, viittaus tilikaudelta puuttuu.
                        // Avattaessa tositteen pitää löytyä ja muokkauksen kohdistua siihen.
                        Tilikausi k = kp()->tilikaudet()->tilikausiPaivalle(pvm);
                        k.set("varastonmuutos", 0);
                        k.tallenna(k.alkaa());
                        orpoId_ = jalkeen;
                        IntegrationTestLog::info("client inventory orphan created voucher=", jalkeen, "key cleared");
                        QTimer::singleShot(3000, this, [this]() { varasto(1); });
                        return;
                    }
                    if( vaihe == 1 && !orpo_ && jalkeen != ennen) {
                        tulos("FAIL", QString("edit created new voucher %1 != %2").arg(jalkeen).arg(ennen)); return;
                    }
                    if( vaihe == 1 && orpo_ && jalkeen != orpoId_) {
                        tulos("FAIL", QString("orphan %1 not adopted, now %2").arg(orpoId_).arg(jalkeen)); return;
                    }
                    if( vaihe == 2) {
                        tulos(jalkeen ? "FAIL" : "OK", QString("deleted voucher %1, key now %2").arg(ennen).arg(jalkeen));
                        return;
                    }
                    varasto(vaihe + 1);
                });
            });
            QDialogButtonBox* napit = dlg->findChild<QDialogButtonBox*>();
            QPushButton* ok = napit->button(QDialogButtonBox::Ok);
            if( !ok->isEnabled()) { tulos("FAIL", QString("step=%1 save disabled").arg(vaihe)); return; }
            ok->click();
            QTimer::singleShot(15000, this, [this, vaihe]() {
                if( QMessageBox* mb = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                    const QString t = mb->text();
                    mb->accept();
                    tulos("FAIL", QString("step=%1 error dialog '%2'").arg(vaihe).arg(t));
                }
            });
        });
    }

    void koti()
    {
        window_->valitseSivu(KitupiikkiIkkuna::ALOITUSSIVU, false, true);
        QTimer::singleShot(3000, this, [this]() {
            QLabel* plan = window_->findChild<QLabel*>(QStringLiteral("planLabel"));
            const QString html = kp()->pilvi()->paivitysInfo()->toHtml();
            const QString uutisrivi = html.section(QStringLiteral("</div>"), 0, 0)
                                          .remove(QRegularExpression(QStringLiteral("<[^>]*>")));
            tulos("OK", QString("plan='%1' newsHeader='%2'")
                  .arg(plan ? plan->text() : QStringLiteral("<no label>"), uutisrivi));
        });
    }

    void vaihto()
    {
        const int kohde = arvo_.toInt();
        const int alku = kp()->pilvi()->pilvi().id();
        // Käynnistää avoimen kirjanpidon (alku) tokenin uusinnan ja heti perään
        // toisen kirjanpidon avaamisen -- sama kilpatilanne kuin tuotannossa
        kp()->pilvi()->paivitaLista();
        kp()->pilvi()->avaaPilvesta(kohde);
        QTimer::singleShot(8000, this, [this, alku, kohde]() {
            const int nyt = kp()->pilvi()->pilvi().id();
            const QString merkki = QString("JtSwitch%1").arg(QDateTime::currentSecsSinceEpoch());
            kp()->asetukset()->aseta(QStringLiteral("JtSwitchMarker"), merkki);
            QTimer::singleShot(4000, this, [this, alku, kohde, nyt, merkki]() {
                const int lopuksi = kp()->pilvi()->pilvi().id();
                tulos(nyt == kohde && lopuksi == kohde ? "OK" : "FAIL",
                      QString("from=%1 target=%2 openAfter8s=%3 openAfter12s=%4 marker=%5")
                      .arg(alku).arg(kohde).arg(nyt).arg(lopuksi).arg(merkki));
            });
        });
    }

    void asetusavain()
    {
        Perusvalinnat* sivu = new Perusvalinnat();
        sivu->setAttribute(Qt::WA_DeleteOnClose);
        QCheckBox* harjoitus = sivu->findChild<QCheckBox*>(QStringLiteral("harjoitusCheck"));
        QCheckBox* alv = sivu->findChild<QCheckBox*>(QStringLiteral("alvCheck"));
        const QString avain = harjoitus ? harjoitus->property("Asetus").toString() : QString();
        const QString alvAvain = alv ? alv->property("Asetus").toString() : QString();
        IntegrationTestLog::info("client ui check keys lang=", Kielet::instanssi()->uiKieli(),
                                 "practiceKey=", avain, "vatKey=", alvAvain);
        sivu->deleteLater();
        if( avain != QStringLiteral("Harjoitus") || alvAvain != QStringLiteral("AlvVelvollinen")) {
            tulos("FAIL", QString("translated keys practice='%1' vat='%2'").arg(avain, alvAvain));
            return;
        }
        kp()->asetukset()->aseta(avain, true);
        // Palvelimen suoja: ei-ASCII-avain hylätään 400:lla
        KpKysely* huono = kpk(QStringLiteral("/asetukset"), KpKysely::PATCH);
        connect(huono, &KpKysely::vastaus, this, [this](QVariant*) {
            tulos("FAIL", "server accepted a non-ASCII setting key");
        });
        connect(huono, &KpKysely::virhe, this, [this](int k, const QString& s, QVariant v) {
            const QString code = v.toMap().value("code").toString();
            tulos(code == QStringLiteral("setting_key_invalid") ? "OK" : "FAIL",
                  QString("saved Harjoitus=ON; bad key -> %1 %2 code=%3").arg(k).arg(s, code));
        });
        QVariantMap huonoAvain;
        huonoAvain.insert(QStringLiteral("测试键"), QStringLiteral("x"));
        huono->kysy(huonoAvain);
    }

    void poisto()
    {
        const int id = kp()->pilvi()->pilvi().id();
        connect(kp()->pilvi(), &PilviModel::poistoEpaonnistui, this, [this, id](const QString& virhe) {
            tulos("REFUSED", QString("cloud=%1 code=%2").arg(id).arg(virhe));
        });
        kp()->pilvi()->poistaNykyinenPilvi();
        // AloitusSivu näyttää hylkäyksestä modaalisen viestin, joka estää tämän
        // ajurin oman slotin ajon: luetaan avoimen viestin teksti ja suljetaan se
        QTimer::singleShot(5000, this, [this, id]() {
            if( QMessageBox* mb = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                const QString teksti = mb->text();
                mb->accept();
                tulos("REFUSED", QString("cloud=%1 dialog='%2'").arg(id).arg(teksti.left(120)));
                return;
            }
            if( !kp()->pilvi()->pilvi())
                tulos("DELETED", QString("cloud=%1").arg(id));
        });
    }

    void uusiKirja()
    {
        auto* ikkuna = new UusiPilviIkkuna(window_);
        ikkuna->setAttribute(Qt::WA_DeleteOnClose);
        ikkuna->show();
        QTimer::singleShot(10000, this, [this, ikkuna]() {
            ikkuna->close();
            tulos("OK", "new-book page opened for 10 s; check server log for Authorization header");
        });
    }

    void tulos(const QString& tila, const QString& viesti)
    {
        if( valmis_ ) return;
        valmis_ = true;
        IntegrationTestLog::info("client ui check RESULT=", tila, "mode=", tila_, "detail=", viesti);
    }

    KitupiikkiIkkuna* window_;
    QString tila_;
    QString arvo_;
    bool valmis_ = false;
    bool orpo_ = false;
    int orpoId_ = 0;
};

class VatReportingStressRunner : public QObject
{
public:
    VatReportingStressRunner(KitupiikkiIkkuna* window, const QString& scenarioPath)
        : QObject(window), window_(window), scenarioPath_(scenarioPath)
    {
    }

    void start()
    {
        if( started_ )
            return;
        started_ = true;

        if( scenarioPath_.trimmed().isEmpty() ) {
            IntegrationTestLog::warning("client vat stress skipped missing scenario path");
            return;
        }
        QFile file(scenarioPath_);
        if( !file.open(QIODevice::ReadOnly) ) {
            IntegrationTestLog::warning("client vat stress skipped unreadable scenario path=", scenarioPath_);
            return;
        }
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
        QVariantList rows;
        if( document.isArray() )
            rows = document.array().toVariantList();
        else
            rows = document.object().toVariantMap().value("scenarios").toList();

        for( int index = 0; index < rows.count(); ++index ) {
            const QVariantMap source = rows.at(index).toMap();
            QVariantMap normalized;
            normalized.insert(
                "name",
                source.value("name").toString().trimmed().isEmpty()
                    ? QString("vat_%1").arg(index + 1)
                    : source.value("name").toString().trimmed()
            );
            normalized.insert("alkupvm", QDate::fromString(source.value("alkupvm").toString(), Qt::ISODate));
            normalized.insert("loppupvm", QDate::fromString(source.value("loppupvm").toString(), Qt::ISODate));
            normalized.insert("submitElectronically", source.value("submitElectronically").toBool());
            scenarios_.append(normalized);
        }
        if( scenarios_.isEmpty() ) {
            IntegrationTestLog::warning("client vat stress skipped empty scenario list");
            return;
        }

        IntegrationTestLog::info("client vat stress start total=", scenarios_.count(), "path=", scenarioPath_);
        QTimer::singleShot(250, this, [this]() { runNext(); });
    }

private:
    void runNext()
    {
        if( currentIndex_ >= scenarios_.count() ) {
            IntegrationTestLog::info("client vat stress completed total=", scenarios_.count());
            return;
        }

        const QVariantMap scenario = scenarios_.at(currentIndex_).toMap();
        const QDate alkupvm = scenario.value("alkupvm").toDate();
        const QDate loppupvm = scenario.value("loppupvm").toDate();
        submitElectronically_ = scenario.value("submitElectronically").toBool();

        window_->valitseSivu(KitupiikkiIkkuna::ALVSIVU, false, true);
        AlvSivu* alvsivu = window_->findChild<AlvSivu*>();
        if( !alvsivu ) {
            IntegrationTestLog::warning("client vat stress failed missing alv page");
            return;
        }

        if( QDateEdit* alkaaEdit = alvsivu->findChild<QDateEdit*>("alkaaEdit") ) {
            if( alkaaEdit->isVisible() && alkupvm.isValid() )
                alkaaEdit->setDate(alkupvm);
        }
        if( QDateEdit* paattyyEdit = alvsivu->findChild<QDateEdit*>("paattyyEdit") ) {
            if( paattyyEdit->isVisible() && loppupvm.isValid() )
                paattyyEdit->setDate(loppupvm);
        }

        saveInFlight_ = true;
        IntegrationTestLog::info(
            "client vat scenario start seq=", (currentIndex_ + 1),
            "scenario=", scenario.value("name").toString(),
            "alkupvm=", alkupvm.toString(Qt::ISODate),
            "loppupvm=", loppupvm.toString(Qt::ISODate),
            "submitElectronically=", submitElectronically_
        );

        clickTilitaButton(alvsivu, 0);
    }

    void clickTilitaButton(AlvSivu* alvsivu, int attempt)
    {
        QPushButton* tilitaNappi = alvsivu->findChild<QPushButton*>("tilitaNappi");
        if( !tilitaNappi || !tilitaNappi->isEnabled() ) {
            if( attempt >= 20 ) {
                IntegrationTestLog::warning("client vat tilitaNappi never enabled, giving up");
                saveInFlight_ = false;
                return;
            }
            QTimer::singleShot(300, this, [this, alvsivu, attempt]() { clickTilitaButton(alvsivu, attempt + 1); });
            return;
        }
        clickTestWidget(tilitaNappi, "vat-tilita");
        QTimer::singleShot(300, this, [this]() { awaitIlmoitusDialog(0); });
    }

    void awaitIlmoitusDialog(int attempt)
    {
        if( !saveInFlight_ )
            return;
        if( QWidget* widget = findTopLevelByClassName("AlvIlmoitusDialog", window_) ) {
            dialog_ = qobject_cast<QDialog*>(widget);
            QTimer::singleShot(200, this, [this]() { fillAndConfirmDialog(0); });
            return;
        }
        if( attempt >= 25 ) {
            IntegrationTestLog::warning("client vat stress dialog never appeared seq=", (currentIndex_ + 1));
            saveInFlight_ = false;
            return;
        }
        QTimer::singleShot(200, this, [this, attempt]() { awaitIlmoitusDialog(attempt + 1); });
    }

    void fillAndConfirmDialog(int attempt)
    {
        if( !dialog_ ) {
            saveInFlight_ = false;
            return;
        }
        QDialogButtonBox* buttonBox = dialog_->findChild<QDialogButtonBox*>("buttonBox");
        QAbstractButton* okButton = buttonBox ? buttonBox->button(QDialogButtonBox::Ok) : nullptr;
        if( !okButton || !okButton->isEnabled() ) {
            if( attempt >= 25 ) {
                IntegrationTestLog::warning("client vat stress ok button never ready seq=", (currentIndex_ + 1));
                saveInFlight_ = false;
                return;
            }
            QTimer::singleShot(200, this, [this, attempt]() { fillAndConfirmDialog(attempt + 1); });
            return;
        }

        if( QGroupBox* ilmoitaGroup = dialog_->findChild<QGroupBox*>("ilmoitaGroup") ) {
            if( ilmoitaGroup->isVisible() && ilmoitaGroup->isCheckable() )
                ilmoitaGroup->setChecked(submitElectronically_);
        }

        QObject::connect(dialog_, &QDialog::finished, this, &VatReportingStressRunner::handleDialogFinished);
        clickTestWidget(okButton, "vat-ilmoitus-ok");
        // If e-filing is off, a one-time "saved locally" info box appears before
        // the dialog closes; if it's on and filing fails, an error box appears
        // instead. Either way, watch for and dismiss it rather than hang.
        QTimer::singleShot(400, this, [this]() { watchForFollowupMessageBox(0); });
    }

    void watchForFollowupMessageBox(int attempt)
    {
        if( !saveInFlight_ )
            return;
        if( QWidget* box = findTopLevelByClassName("QMessageBox", window_) ) {
            if( auto* messageBox = qobject_cast<QMessageBox*>(box) ) {
                IntegrationTestLog::info("client vat stress dismissing message box text=", messageBox->text());
                messageBox->accept();
            }
            return;
        }
        if( attempt < 15 )
            QTimer::singleShot(200, this, [this, attempt]() { watchForFollowupMessageBox(attempt + 1); });
    }

    void handleDialogFinished(int result)
    {
        if( !saveInFlight_ )
            return;
        saveInFlight_ = false;
        IntegrationTestLog::info("client vat scenario finished seq=", (currentIndex_ + 1), "result=", result);
        dialog_ = nullptr;
        currentIndex_ += 1;
        QTimer::singleShot(400, this, [this]() { runNext(); });
    }

    KitupiikkiIkkuna* window_ = nullptr;
    QPointer<QDialog> dialog_;
    QString scenarioPath_;
    QVariantList scenarios_;
    int currentIndex_ = 0;
    bool started_ = false;
    bool saveInFlight_ = false;
    bool submitElectronically_ = false;
};

// Reproduces a reported crash: switching the UI language via Settings ->
// Kayttoliittyma (Appearance) from Russian to Chinese. Real-clicks into the
// settings list to open Ulkoasu, then real-selects languages on the actual
// uiKieliCombo widget one at a time.
class SettingsLanguageStressRunner : public QObject
{
public:
    struct TextCheck {
        QString objectName;
        QString property;
        QString equals;
        QString contains;
        QString notContains;
    };

    struct Scenario {
        QString language;
        QList<TextCheck> checks;
    };

    SettingsLanguageStressRunner(KitupiikkiIkkuna* window, const QString& scenarioPath)
        : QObject(window), window_(window), scenarioPath_(scenarioPath)
    {
    }

    void start()
    {
        if( started_ )
            return;
        started_ = true;

        if( scenarioPath_.trimmed().isEmpty() ) {
            IntegrationTestLog::warning("client settings language stress skipped missing scenario path");
            return;
        }
        QFile file(scenarioPath_);
        if( !file.open(QIODevice::ReadOnly) ) {
            IntegrationTestLog::warning("client settings language stress skipped unreadable scenario path=", scenarioPath_);
            return;
        }
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
        const QVariantMap rootMap = document.object().toVariantMap();
        const int repeatCount = qMax(1, rootMap.value("repeatCount").toInt());
        verifyAllPages_ = rootMap.value("verifyAllPages").toBool();
        const QVariantList windowSize = rootMap.value("windowSize").toList();
        if( windowSize.count() == 2 ) {
            const QSize size(windowSize.at(0).toInt(), windowSize.at(1).toInt());
            if( size.width() >= 800 && size.height() >= 600 ) {
                window_->showNormal();
                window_->resize(size);
            }
        }
        QVariantList rows;
        if( document.isArray() )
            rows = document.array().toVariantList();
        else
            rows = rootMap.value("scenarios").toList();

        QList<Scenario> baseScenarios;
        for( const auto& row : rows ) {
            const QVariantMap map = row.toMap();
            const QString code = map.value("language").toString().trimmed();
            if( code.isEmpty() )
                continue;

            Scenario scenario;
            scenario.language = code;
            const QVariantList checks = map.value("checks").toList();
            for( const auto& checkValue : checks ) {
                const QVariantMap checkMap = checkValue.toMap();
                TextCheck check;
                check.objectName = checkMap.value("objectName").toString().trimmed();
                check.property = checkMap.value("property").toString().trimmed();
                check.equals = checkMap.value("equals").toString();
                check.contains = checkMap.value("contains").toString();
                check.notContains = checkMap.value("notContains").toString();
                if( !check.objectName.isEmpty() )
                    scenario.checks.append(check);
            }
            baseScenarios.append(scenario);
        }
        for( int iteration = 0; iteration < repeatCount; ++iteration ) {
            for( const Scenario& scenario : std::as_const(baseScenarios) ) {
                scenarios_.append(scenario);
            }
        }
        if( scenarios_.isEmpty() ) {
            IntegrationTestLog::warning("client settings language stress skipped empty scenario list");
            return;
        }

        initializeEvidenceDir();

        IntegrationTestLog::info("client settings language stress start total=", scenarios_.count(),
                                 "repeatCount=", repeatCount,
                                 "verifyAllPages=", verifyAllPages_,
                                 "windowSize=", QStringLiteral("%1x%2").arg(window_->width()).arg(window_->height()),
                                 "evidenceDir=", evidenceDir_,
                                 "path=", scenarioPath_);
        QTimer::singleShot(300, this, [this]() { openSettings(0); });
    }

private:
    void initializeEvidenceDir()
    {
        if( !evidenceDir_.isEmpty() )
            return;

        const QFileInfo info(scenarioPath_);
        const QString baseName = sanitizeFileToken(info.completeBaseName());
        const QString stamp = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd_HHmmss"));
        evidenceDir_ = QDir::cleanPath(QDir::current().absoluteFilePath(
            QStringLiteral("artifacts/desktop_language_visual/%1_%2").arg(baseName, stamp)));
        QDir().mkpath(evidenceDir_);
    }

    void captureWindowEvidence(const QString& phase, int seq, const QString& code, int row, const QString& title)
    {
        initializeEvidenceDir();
        QWidget* top = window_ ? window_->window() : nullptr;
        if( !top ) {
            IntegrationTestLog::warning("client settings language screenshot skipped missing top window seq=", seq,
                                        "code=", code, "phase=", phase);
            return;
        }

        QScreen* screen = top->windowHandle() ? top->windowHandle()->screen() : QGuiApplication::primaryScreen();
        if( !screen ) {
            IntegrationTestLog::warning("client settings language screenshot skipped missing screen seq=", seq,
                                        "code=", code, "phase=", phase);
            return;
        }

        const QString fileName = QStringLiteral("seq_%1_%2_row_%3_%4_%5.png")
                .arg(seq, 3, 10, QLatin1Char('0'))
                .arg(sanitizeFileToken(code))
                .arg(row, 2, 10, QLatin1Char('0'))
                .arg(sanitizeFileToken(phase))
                .arg(sanitizeFileToken(title));
        const QString path = QDir(evidenceDir_).filePath(fileName);
        QPixmap pixmap = top->grab();
        if( pixmap.isNull() || pixmap.width() <= 1 || pixmap.height() <= 1 ) {
            pixmap = screen->grabWindow(top->winId());
        }
        if( pixmap.isNull() || pixmap.width() <= 1 || pixmap.height() <= 1 || !pixmap.save(path) ) {
            IntegrationTestLog::warning("client settings language screenshot FAILED seq=", seq,
                                        "code=", code,
                                        "phase=", phase,
                                        "size=", QStringLiteral("%1x%2").arg(pixmap.width()).arg(pixmap.height()),
                                        "path=", path);
            return;
        }

        IntegrationTestLog::info("client settings language screenshot seq=", seq,
                                 "code=", code,
                                 "row=", row,
                                 "phase=", phase,
                                 "title=", title,
                                 "path=", path);
        logTruncatedTexts(top, code, phase, row);
    }

    // Kirjaa näkyvät tekstit, jotka eivät mahdu: painikkeet/otsikot (sizeHint > leveys),
    // välilehdet ja taulukon sarakeotsikot.
    void logTruncatedTexts(QWidget* top, const QString& code, const QString& phase, int row)
    {
        auto path = [](QWidget* w) {
            QStringList p;
            for( QWidget* x = w; x && p.size() < 4; x = x->parentWidget())
                if( !x->objectName().isEmpty()) p.prepend(x->objectName());
            return p.join('/');
        };
        for( QWidget* w : top->findChildren<QWidget*>()) {
            if( !w->isVisible() || w->width() < 2) continue;
            QString text;
            if( auto* l = qobject_cast<QLabel*>(w)) { if( l->wordWrap() || l->textFormat() == Qt::RichText || l->text().startsWith('<')) continue; text = l->text(); }
            else if( auto* b = qobject_cast<QAbstractButton*>(w)) text = b->text();
            if( !text.trimmed().isEmpty() && w->sizeHint().width() > w->width() + 4)
                IntegrationTestLog::info("client truncation code=", code, "phase=", phase, "row=", row,
                                         "kind=", w->metaObject()->className(), "need=", w->sizeHint().width(), "have=", w->width(),
                                         "at=", path(w), "text=", QString(text).replace('\n', ' '));
            if( auto* tb = qobject_cast<QTabBar*>(w)) {
                for( int i = 0; i < tb->count(); ++i) {
                    if( !tb->isTabVisible(i)) continue;
                    const int need = tb->fontMetrics().horizontalAdvance(QString(tb->tabText(i)).remove('&')) + (tb->tabIcon(i).isNull() ? 0 : tb->iconSize().width() + 4);
                    if( tb->tabRect(i).width() < need + 8 || !tb->rect().contains(tb->tabRect(i)))
                        IntegrationTestLog::info("client truncation code=", code, "phase=", phase, "row=", row,
                                                 "kind= tab", "at=", path(w), "text=", tb->tabText(i));
                }
            }
            if( auto* hv = qobject_cast<QHeaderView*>(w); hv && hv->orientation() == Qt::Horizontal && hv->model()) {
                for( int i = 0; i < hv->count(); ++i) {
                    if( hv->isSectionHidden(i)) continue;
                    const QString t = hv->model()->headerData(i, Qt::Horizontal).toString();
                    if( t.isEmpty() || (i == hv->count() - 1 && hv->stretchLastSection())) continue;
                    if( hv->sectionSize(i) < hv->fontMetrics().horizontalAdvance(t) + 12)
                        IntegrationTestLog::info("client truncation code=", code, "phase=", phase, "row=", row,
                                                 "kind= header", "need=", hv->fontMetrics().horizontalAdvance(t) + 12, "have=", hv->sectionSize(i),
                                                 "at=", path(w), "text=", t);
                }
            }
        }
    }

    void openSettings(int attempt)
    {
        window_->valitseSivu(KitupiikkiIkkuna::MAARITYSSIVU, false, true);
        MaaritysSivu* maaritysSivu = window_->findChild<MaaritysSivu*>();
        QListWidget* settingsList = maaritysSivu ? maaritysSivu->findChild<QListWidget*>() : nullptr;
        if( !maaritysSivu || !settingsList || settingsList->count() < 2 ) {
            if( attempt >= 20 ) {
                IntegrationTestLog::warning("client settings language stress failed missing settings list");
                return;
            }
            QTimer::singleShot(300, this, [this, attempt]() { openSettings(attempt + 1); });
            return;
        }

        // Row index 1 is "Kayttoliittyma" (Ulkoasu/Appearance) -- fixed by
        // MaaritysSivu's own construction order, not looked up by translated
        // text, since changing that exact text is the whole point of the test.
        QListWidgetItem* ulkoasuItem = settingsList->item(1);
        const QRect itemRect = settingsList->visualItemRect(ulkoasuItem);
        settingsList->setCurrentItem(ulkoasuItem);
        clickTestWidgetAt(settingsList->viewport(), itemRect.center(), "settings-open-ulkoasu");
        // setCurrentItem() alone doesn't fire itemClicked (only a real click
        // does) -- MaaritysSivu::valitseSivu(QListWidgetItem*) is the exact
        // public slot that click is wired to, so call it directly to actually
        // swap in the Ulkoasu page.
        maaritysSivu->valitseSivu(ulkoasuItem);

        QTimer::singleShot(300, this, [this]() { findLanguageCombo(0); });
    }

    void findLanguageCombo(int attempt)
    {
        QComboBox* combo = languageCombo();
        if( !combo || combo->count() == 0 ) {
            if( attempt >= 20 ) {
                IntegrationTestLog::warning("client settings language stress failed missing language combo");
                return;
            }
            QTimer::singleShot(300, this, [this, attempt]() { findLanguageCombo(attempt + 1); });
            return;
        }
        QTimer::singleShot(300, this, [this]() { switchNext(); });
    }

    QComboBox* languageCombo()
    {
        MaaritysSivu* maaritysSivu = window_->findChild<MaaritysSivu*>();
        UlkoasuMaaritys* ulkoasu = maaritysSivu ? maaritysSivu->findChild<UlkoasuMaaritys*>() : nullptr;
        return ulkoasu ? ulkoasu->findChild<QComboBox*>("uiKieliCombo") : nullptr;
    }

    void switchNext()
    {
        if( currentIndex_ >= scenarios_.count() ) {
            IntegrationTestLog::info("client settings language stress completed total=", scenarios_.count());
            return;
        }

        QComboBox* combo = languageCombo();
        if( !combo ) {
            IntegrationTestLog::warning("client settings language stress lost language combo mid-run");
            return;
        }

        const Scenario& scenario = scenarios_.at(currentIndex_);
        const QString code = scenario.language;
        const int idx = combo->findData(code);
        if( idx < 0 ) {
            IntegrationTestLog::warning("client settings language stress unknown language code=", code);
            currentIndex_ += 1;
            QTimer::singleShot(300, this, [this]() { switchNext(); });
            return;
        }

        IntegrationTestLog::info("client settings language switch start seq=", (currentIndex_ + 1), "code=", code);
        clickTestWidget(combo, "settings-language-combo");

        // UlkoasuMaaritys::vaihdaKieli() no longer shows a blocking modal --
        // Kielet::valitseUiKieli() only reloads translator content
        // synchronously and defers the actual live-retranslate broadcast to
        // its own QTimer::singleShot(0, ...) turn of the event loop (see
        // that function's comment for why). So setCurrentIndex below returns
        // immediately, but the widgets this scenario's checks inspect won't
        // have their new text yet -- verification has to wait for that
        // deferred broadcast to actually run first.
        combo->setCurrentIndex(idx);

        // Reaching this line at all means the process survived this switch.
        IntegrationTestLog::info("client settings language switch survived seq=", (currentIndex_ + 1), "code=", code);
        const int seq = currentIndex_ + 1;
        QTimer::singleShot(50, this, [this, scenario, seq, code]() {
            verifyScenario(scenario, seq);
            captureWindowEvidence(QStringLiteral("post-switch"), seq, code, -1, QStringLiteral("ulkoasu"));
            if( verifyAllPages_ ) {
                currentSweepScenario_ = scenario;
                currentSweepSeq_ = seq;
                toolbarSweepIndex_ = 0;
                QTimer::singleShot(200, this, [this]() { toolbarSweepPage(); });
                return;
            }
            advanceScenario();
        });
    }

    // Clicks through the main sidebar toolbar itself for this language --
    // distinct from the settings sub-page sweep below, which only ever
    // exercises the settings list and never the toolbar's own navigation.
    void toolbarSweepPage()
    {
        const QList<KitupiikkiIkkuna::Sivu>& pages = toolbarSweepPages();
        if( toolbarSweepIndex_ >= pages.count() ) {
            window_->valitseSivu(KitupiikkiIkkuna::MAARITYSSIVU, false, true);
            QTimer::singleShot(200, this, [this]() { openSettingsForSweep(0); });
            return;
        }
        const KitupiikkiIkkuna::Sivu page = pages.at(toolbarSweepIndex_);
        // sivuaktiot[] (the actual QAction each toolbar icon triggers) is
        // protected on KitupiikkiIkkuna and not reachable from here; the
        // public valitseSivu() slot is exactly what aktivoiSivu() calls in
        // response to a real toolbar click, so it exercises the same page
        // switch and retranslated toolbar/page text.
        window_->valitseSivu(page, false, true);
        qApp->processEvents();
        const int index = toolbarSweepIndex_;
        QTimer::singleShot(200, this, [this, index]() {
            captureWindowEvidence(QStringLiteral("toolbar"), currentSweepSeq_, currentSweepScenario_.language,
                                   index, QStringLiteral("nav"));
            sweepSubTabs(index);
            toolbarSweepIndex_ += 1;
            toolbarSweepPage();
        });
    }

    // Sivun sisäiset välilehdet (esim. laskut: myynnit/ostot/asiakkaat...): jokainen auki,
    // kuva ja katkenneiden tekstien tarkistus. Palauttaa alkuperäisen välilehden.
    void sweepSubTabs(int pageIndex)
    {
        QWidget* top = window_ ? window_->window() : nullptr;
        if( !top ) return;
        int bar = 0;
        for( QTabBar* tb : top->findChildren<QTabBar*>()) {
            if( !tb->isVisible() || tb->count() < 2 ) continue;
            const int alku = tb->currentIndex();
            for( int i = 0; i < tb->count(); ++i ) {
                if( i == alku || !tb->isTabEnabled(i) || !tb->isTabVisible(i) ) continue;
                tb->setCurrentIndex(i);
                const QDeadlineTimer odota(700);
                while( !odota.hasExpired() ) qApp->processEvents(QEventLoop::AllEvents, 50);
                captureWindowEvidence(QStringLiteral("subtab"), currentSweepSeq_, currentSweepScenario_.language,
                                      pageIndex * 100 + bar * 10 + i, QStringLiteral("tab"));
            }
            if( tb->count() > alku && alku >= 0 ) tb->setCurrentIndex(alku);
            ++bar;
        }
    }

    QString readWidgetProperty(QWidget* root, const TextCheck& check) const
    {
        if( !root )
            return QString();
        QObject* object = root->findChild<QObject*>(check.objectName);
        if( !object )
            return QString();

        const QString property = check.property.trimmed().isEmpty()
                ? QStringLiteral("text")
                : check.property.trimmed();

        if( property == QStringLiteral("currentText") ) {
            if( auto* combo = qobject_cast<QComboBox*>(object) )
                return combo->currentText();
        } else if( property == QStringLiteral("currentData") ) {
            if( auto* combo = qobject_cast<QComboBox*>(object) )
                return combo->currentData().toString();
        } else if( property == QStringLiteral("title") ) {
            if( auto* box = qobject_cast<QGroupBox*>(object) )
                return box->title();
        } else if( property == QStringLiteral("windowTitle") ) {
            if( auto* widget = qobject_cast<QWidget*>(object) )
                return widget->windowTitle();
        }

        const QVariant value = object->property(property.toUtf8().constData());
        return value.isValid() ? value.toString() : QString();
    }

    void verifyScenario(const Scenario& scenario, int seq)
    {
        MaaritysSivu* maaritysSivu = window_->findChild<MaaritysSivu*>();
        UlkoasuMaaritys* ulkoasu = maaritysSivu ? maaritysSivu->findChild<UlkoasuMaaritys*>() : nullptr;
        if( !ulkoasu ) {
            IntegrationTestLog::warning("client settings language verify failed missing ulkoasu page seq=", seq,
                                        "code=", scenario.language);
            return;
        }

        for( const TextCheck& check : scenario.checks ) {
            const QString actual = readWidgetProperty(ulkoasu, check);
            bool ok = true;
            if( !check.equals.isEmpty() && actual != check.equals )
                ok = false;
            if( !check.contains.isEmpty() && !actual.contains(check.contains) )
                ok = false;
            if( !check.notContains.isEmpty() && actual.contains(check.notContains) )
                ok = false;

            if( ok ) {
                IntegrationTestLog::info("client settings language assert ok seq=", seq,
                                         "code=", scenario.language,
                                         "object=", check.objectName,
                                         "property=", check.property.trimmed().isEmpty() ? QStringLiteral("text") : check.property,
                                         "value=", actual);
            } else {
                IntegrationTestLog::warning("client settings language assert FAILED seq=", seq,
                                            "code=", scenario.language,
                                            "object=", check.objectName,
                                            "property=", check.property.trimmed().isEmpty() ? QStringLiteral("text") : check.property,
                                            "actual=", actual,
                                            "equals=", check.equals,
                                            "contains=", check.contains,
                                            "notContains=", check.notContains);
            }
        }
    }

    void advanceScenario()
    {
        currentIndex_ += 1;
        QTimer::singleShot(250, this, [this]() { switchNext(); });
    }

    void openSettingsForSweep(int attempt)
    {
        window_->valitseSivu(KitupiikkiIkkuna::MAARITYSSIVU, false, true);
        MaaritysSivu* maaritysSivu = window_->findChild<MaaritysSivu*>();
        QListWidget* settingsList = maaritysSivu ? maaritysSivu->findChild<QListWidget*>() : nullptr;
        if( !maaritysSivu || !settingsList || settingsList->count() == 0 ) {
            if( attempt >= 20 ) {
                IntegrationTestLog::warning("client settings language sweep failed missing settings list seq=", currentSweepSeq_,
                                            "code=", currentSweepScenario_.language);
                advanceScenario();
                return;
            }
            QTimer::singleShot(150, this, [this, attempt]() { openSettingsForSweep(attempt + 1); });
            return;
        }
        sweepRow_ = 0;
        sweepPageCount_ = 0;
        QTimer::singleShot(100, this, [this]() { visitSweepRow(); });
    }

    void visitSweepRow()
    {
        MaaritysSivu* maaritysSivu = window_->findChild<MaaritysSivu*>();
        QListWidget* settingsList = maaritysSivu ? maaritysSivu->findChild<QListWidget*>() : nullptr;
        if( !maaritysSivu || !settingsList ) {
            IntegrationTestLog::warning("client settings language sweep lost settings page seq=", currentSweepSeq_,
                                        "code=", currentSweepScenario_.language);
            advanceScenario();
            return;
        }
        while( sweepRow_ < settingsList->count() ) {
            QListWidgetItem* item = settingsList->item(sweepRow_++);
            if( !item || item->isHidden() )
                continue;

            const QString title = item->text();
            const QRect itemRect = settingsList->visualItemRect(item);
            settingsList->setCurrentItem(item);
            clickTestWidgetAt(settingsList->viewport(), itemRect.center(),
                              QStringLiteral("settings-sweep-%1-%2").arg(currentSweepSeq_).arg(sweepRow_));
            maaritysSivu->valitseSivu(item);
            IntegrationTestLog::info("client settings language sweep page seq=", currentSweepSeq_,
                                     "code=", currentSweepScenario_.language,
                                     "row=", (sweepRow_ - 1),
                                     "title=", title);
            captureWindowEvidence(QStringLiteral("sweep"), currentSweepSeq_, currentSweepScenario_.language,
                                  (sweepRow_ - 1), title);
            sweepPageCount_ += 1;
            QTimer::singleShot(80, this, [this]() { visitSweepRow(); });
            return;
        }

        IntegrationTestLog::info("client settings language sweep completed seq=", currentSweepSeq_,
                                 "code=", currentSweepScenario_.language,
                                 "pages=", sweepPageCount_);
        QTimer::singleShot(120, this, [this]() { reopenUlkoasuAfterSweep(0); });
    }

    void reopenUlkoasuAfterSweep(int attempt)
    {
        MaaritysSivu* maaritysSivu = window_->findChild<MaaritysSivu*>();
        QListWidget* settingsList = maaritysSivu ? maaritysSivu->findChild<QListWidget*>() : nullptr;
        if( !maaritysSivu || !settingsList || settingsList->count() < 2 ) {
            if( attempt >= 20 ) {
                IntegrationTestLog::warning("client settings language sweep failed reopen ulkoasu seq=", currentSweepSeq_,
                                            "code=", currentSweepScenario_.language);
                advanceScenario();
                return;
            }
            QTimer::singleShot(120, this, [this, attempt]() { reopenUlkoasuAfterSweep(attempt + 1); });
            return;
        }
        QListWidgetItem* item = settingsList->item(1);
        const QRect itemRect = settingsList->visualItemRect(item);
        settingsList->setCurrentItem(item);
        clickTestWidgetAt(settingsList->viewport(), itemRect.center(), "settings-reopen-ulkoasu");
        maaritysSivu->valitseSivu(item);
        QTimer::singleShot(120, this, [this]() { advanceScenario(); });
    }

    KitupiikkiIkkuna* window_ = nullptr;
    QString scenarioPath_;
    QList<Scenario> scenarios_;
    int currentIndex_ = 0;
    Scenario currentSweepScenario_;
    int currentSweepSeq_ = 0;
    int sweepRow_ = 0;
    int sweepPageCount_ = 0;
    int toolbarSweepIndex_ = 0;
    bool verifyAllPages_ = false;
    bool started_ = false;
    QString evidenceDir_;

    // Offline-safe main toolbar pages. HUBTOIMISTOSIVU/MAJAVASIVU/SALARYSIVU
    // load cloud console URLs and are covered by the separate majava/admin
    // permission-gate flow, not here. Run this against a book with real
    // invoice/report data (e.g. legacy-oy-full-ledger.kitsas) -- the thin
    // settings-only fixture (settings-language-visual-fixture.db) crashes on
    // LASKUTUSSIVU/TULOSTESIVU because it lacks the state those pages need
    // (null yhteysModel(), empty report query state), confirmed via cdb.
    static const QList<KitupiikkiIkkuna::Sivu>& toolbarSweepPages()
    {
        static const QList<KitupiikkiIkkuna::Sivu> pages = {
            KitupiikkiIkkuna::ALOITUSSIVU, KitupiikkiIkkuna::KIRJAUSSIVU,
            KitupiikkiIkkuna::SELAUSSIVU, KitupiikkiIkkuna::KIERTOSIVU,
            KitupiikkiIkkuna::LASKUTUSSIVU, KitupiikkiIkkuna::TULOSTESIVU,
            KitupiikkiIkkuna::ARKISTOSIVU, KitupiikkiIkkuna::ALVSIVU
        };
        return pages;
    }
};

// Sweeps every settings sub-page to guard the fixes made this session against
// regressions: for each page it verifies the process survives (no crash), the
// main window is not forced wider (the width-stability fix), and -- on the
// chart-of-accounts page -- that account names are actually translated rather
// than showing the "[Translation missing]" placeholder (the chart-translation
// fix).
class SettingsSweepRunner : public QObject
{
public:
    SettingsSweepRunner(KitupiikkiIkkuna* window)
        : QObject(window), window_(window)
    {
    }

    void start()
    {
        if( started_ )
            return;
        started_ = true;
        baselineWidth_ = topWindow()->width();
        IntegrationTestLog::info("client settings sweep start baselineWidth=", baselineWidth_);
        openSettings(0);
    }

private:
    QWidget* topWindow() const
    {
        return window_->window();
    }

    void openSettings(int attempt)
    {
        window_->valitseSivu(KitupiikkiIkkuna::MAARITYSSIVU, false, true);
        MaaritysSivu* maaritysSivu = window_->findChild<MaaritysSivu*>();
        QListWidget* settingsList = maaritysSivu ? maaritysSivu->findChild<QListWidget*>() : nullptr;
        if( !maaritysSivu || !settingsList || settingsList->count() < 2 ) {
            if( attempt >= 20 ) {
                IntegrationTestLog::warning("client settings sweep failed missing settings list");
                return;
            }
            QTimer::singleShot(300, this, [this, attempt]() { openSettings(attempt + 1); });
            return;
        }
        total_ = settingsList->count();
        IntegrationTestLog::info("client settings sweep opened total pages=", total_);
        QTimer::singleShot(300, this, [this]() { visitNext(0); });
    }

    void visitNext(int row)
    {
        MaaritysSivu* maaritysSivu = window_->findChild<MaaritysSivu*>();
        QListWidget* settingsList = maaritysSivu ? maaritysSivu->findChild<QListWidget*>() : nullptr;
        if( !maaritysSivu || !settingsList ) {
            IntegrationTestLog::warning("client settings sweep lost settings page mid-run");
            return;
        }

        if( row >= settingsList->count() ) {
            IntegrationTestLog::info("client settings sweep completed pages=", visited_,
                                     "widthFailures=", widthFailures_,
                                     "translationChecked=", translationChecked_,
                                     "translationMissing=", translationMissing_,
                                     "maxWidth=", maxWidth_, "baselineWidth=", baselineWidth_);
            return;
        }

        QListWidgetItem* item = settingsList->item(row);
        if( !item || item->isHidden() ) {
            QTimer::singleShot(30, this, [this, row]() { visitNext(row + 1); });
            return;
        }

        const QString title = item->text();
        maaritysSivu->valitseSivu(item);
        qApp->processEvents();

        // Give the freshly-created sub-page a moment to lay out, then inspect.
        QTimer::singleShot(250, this, [this, row, title]() {
            const int w = topWindow()->width();
            if( w > maxWidth_ ) maxWidth_ = w;
            // Allow a small tolerance; a real regression grew it by hundreds of px.
            const bool widened = w > baselineWidth_ + 8;
            if( widened ) {
                widthFailures_ += 1;
                IntegrationTestLog::warning("client settings sweep WIDTH GREW page=", title,
                                            "width=", w, "baseline=", baselineWidth_);
            } else {
                IntegrationTestLog::info("client settings sweep page ok=", title, "width=", w);
            }

            checkChartTranslations();

            visited_ += 1;
            QTimer::singleShot(120, this, [this, row]() { visitNext(row + 1); });
        });
    }

    void checkChartTranslations()
    {
        TilikarttaMuokkaus* chart = window_->findChild<TilikarttaMuokkaus*>();
        if( !chart )
            return;
        QTableView* view = chart->findChild<QTableView*>();
        QAbstractItemModel* model = view ? view->model() : nullptr;
        if( !model )
            return;

        int missing = 0;
        int cjk = 0;
        int checked = 0;
        const int rows = model->rowCount();
        for( int r = 0; r < rows; ++r ) {
            const QModelIndex idx = model->index(r, TiliModel::NIMI);
            const QString name = model->data(idx, Qt::DisplayRole).toString();
            if( name.isEmpty() )
                continue;
            checked += 1;
            if( name.startsWith(QLatin1Char('[')) )
                missing += 1;
            for( const QChar& c : name ) {
                if( c.unicode() >= 0x4E00 && c.unicode() <= 0x9FFF ) { cjk += 1; break; }
            }
        }
        translationChecked_ = checked;
        translationMissing_ = missing;
        IntegrationTestLog::info("client settings sweep chart translations checked=", checked,
                                 "missingPlaceholders=", missing, "chineseNames=", cjk);
    }

    KitupiikkiIkkuna* window_ = nullptr;
    int baselineWidth_ = 0;
    int maxWidth_ = 0;
    int total_ = 0;
    int visited_ = 0;
    int widthFailures_ = 0;
    int translationChecked_ = 0;
    int translationMissing_ = 0;
    bool started_ = false;
};

// Opens the user-permissions settings page and verifies the member list loads
// from GET /permissions (regression guard for the earlier empty-list bug) and
// that granular rights round-trip through the API: each member's rights and the
// owner "Om" marker come back and populate the model. Also logs the current
// user's effective rights bitmap (from the cloud-open payload) so a regression
// in rights delivery is caught. Read-only -- it never saves, so the production
// book is left untouched.
class PermissionsRunner : public QObject
{
public:
    PermissionsRunner(KitupiikkiIkkuna* window)
        : QObject(window), window_(window)
    {
    }

    void start()
    {
        if( started_ )
            return;
        started_ = true;
        const qlonglong ownRights = kp()->yhteysModel() ? kp()->yhteysModel()->oikeudet() : 0;
        const int canManage = (kp()->yhteysModel() &&
                kp()->yhteysModel()->onkoOikeutta(YhteysModel::KAYTTOOIKEUDET)) ? 1 : 0;
        IntegrationTestLog::info("client permissions test start currentUserRightsBitmap=", ownRights,
                                 "canManagePermissions=", canManage);
        openPermissionsPage(0);
    }

private:
    void openPermissionsPage(int attempt)
    {
        window_->valitseSivu(KitupiikkiIkkuna::MAARITYSSIVU, false, true);
        MaaritysSivu* maaritysSivu = window_->findChild<MaaritysSivu*>();
        QListWidget* settingsList = maaritysSivu ? maaritysSivu->findChild<QListWidget*>() : nullptr;
        if( !maaritysSivu || !settingsList || settingsList->count() < 2 ) {
            if( attempt >= 20 ) {
                IntegrationTestLog::warning("client permissions test failed missing settings list");
                return;
            }
            QTimer::singleShot(300, this, [this, attempt]() { openPermissionsPage(attempt + 1); });
            return;
        }
        // Select each visible settings sub-page until the permissions page exists.
        for( int row = 0; row < settingsList->count(); ++row ) {
            QListWidgetItem* item = settingsList->item(row);
            if( !item || item->isHidden() )
                continue;
            maaritysSivu->valitseSivu(item);
            qApp->processEvents();
            if( window_->findChild<KayttoOikeusSivu*>() )
                break;
        }
        if( !window_->findChild<KayttoOikeusSivu*>() ) {
            IntegrationTestLog::warning("client permissions test could not open permissions page (hidden by rights?)");
            return;
        }
        IntegrationTestLog::info("client permissions page opened; awaiting member list");
        waitForMembers(0);
    }

    void waitForMembers(int attempt)
    {
        KayttoOikeusSivu* page = window_->findChild<KayttoOikeusSivu*>();
        QListView* view = page ? page->findChild<QListView*>() : nullptr;
        QAbstractItemModel* model = view ? view->model() : nullptr;
        const int users = model ? model->rowCount() : 0;
        if( users <= 0 ) {
            if( attempt >= 30 ) {
                IntegrationTestLog::warning("client permissions test FAILED member list empty after wait");
                return;
            }
            QTimer::singleShot(300, this, [this, attempt]() { waitForMembers(attempt + 1); });
            return;
        }

        int owners = 0;
        int withRights = 0;
        for( int r = 0; r < users; ++r ) {
            const QStringList rights =
                    model->data(model->index(r, 0), KayttooikeusModel::OikeusRooli).toStringList();
            if( rights.contains(QStringLiteral("Om")) )
                owners += 1;
            if( !rights.isEmpty() )
                withRights += 1;
        }
        IntegrationTestLog::info("client permissions test completed members=", users,
                                 "owners=", owners, "membersWithRights=", withRights);
    }

    KitupiikkiIkkuna* window_ = nullptr;
    bool started_ = false;
};

// Walks every main page (sidebar) and every settings sub-page and inventories
// all buttons on each. This is a broad regression guard: it verifies every
// page navigates without crashing and reports, per page, how many buttons
// exist / are visible / are enabled -- so a button that stopped rendering (or
// a page that started crashing) after a UI change shows up immediately.
class ClientButtonScanRunner : public QObject
{
public:
    ClientButtonScanRunner(KitupiikkiIkkuna* window)
        : QObject(window), window_(window)
    {
    }

    void start()
    {
        if( started_ )
            return;
        started_ = true;
        IntegrationTestLog::info("client button scan start");
        visitPage(0);
    }

private:
    QString pageName(int p) const
    {
        switch(p) {
        case KitupiikkiIkkuna::ALOITUSSIVU: return QStringLiteral("aloitus");
        case KitupiikkiIkkuna::KIRJAUSSIVU: return QStringLiteral("kirjaus");
        case KitupiikkiIkkuna::SELAUSSIVU: return QStringLiteral("selaus");
        case KitupiikkiIkkuna::KIERTOSIVU: return QStringLiteral("kierto");
        case KitupiikkiIkkuna::LASKUTUSSIVU: return QStringLiteral("laskutus");
        case KitupiikkiIkkuna::TULOSTESIVU: return QStringLiteral("tulosteet");
        case KitupiikkiIkkuna::ARKISTOSIVU: return QStringLiteral("arkisto");
        case KitupiikkiIkkuna::ALVSIVU: return QStringLiteral("alv");
        case KitupiikkiIkkuna::MAARITYSSIVU: return QStringLiteral("maaritys");
        case KitupiikkiIkkuna::HUBTOIMISTOSIVU: return QStringLiteral("hubtoimisto");
        case KitupiikkiIkkuna::SALARYSIVU: return QStringLiteral("salary");
        default: return QString::number(p);
        }
    }

    void inventory(const QString& page, QWidget* w)
    {
        if( !w ) {
            IntegrationTestLog::warning("client button scan page unavailable=", page);
            pagesFailed_ += 1;
            return;
        }
        const QList<QAbstractButton*> buttons = w->findChildren<QAbstractButton*>();
        int vis = 0;
        int ena = 0;
        for( QAbstractButton* b : buttons ) {
            if( b->isVisible() ) vis += 1;
            if( b->isVisible() && b->isEnabled() ) ena += 1;
        }
        totalButtons_ += buttons.count();
        visibleButtons_ += vis;
        pagesScanned_ += 1;
        IntegrationTestLog::info("client button scan page=", page, "buttons=", buttons.count(),
                                 "visible=", vis, "enabledVisible=", ena);
    }

    // The current page is the single visible KitupiikkiSivu inside the window's
    // stacked area. Using this instead of the protected pino/sivut members
    // keeps the runner outside KitupiikkiIkkuna's internals.
    QWidget* currentPageWidget() const
    {
        const QList<KitupiikkiSivu*> pages = window_->findChildren<KitupiikkiSivu*>();
        for( KitupiikkiSivu* p : pages ) {
            if( p->isVisible() )
                return p;
        }
        return nullptr;
    }

    void visitPage(int page)
    {
        if( page >= KitupiikkiIkkuna::SIVUT_LOPPU ) {
            QTimer::singleShot(200, this, [this]() { sweepSettings(0); });
            return;
        }
        window_->valitseSivu(static_cast<KitupiikkiIkkuna::Sivu>(page), false, true);
        qApp->processEvents();
        QTimer::singleShot(300, this, [this, page]() {
            inventory(pageName(page), currentPageWidget());
            visitPage(page + 1);
        });
    }

    void sweepSettings(int attempt)
    {
        window_->valitseSivu(KitupiikkiIkkuna::MAARITYSSIVU, false, true);
        ms_ = window_->findChild<MaaritysSivu*>();
        settingsList_ = ms_ ? ms_->findChild<QListWidget*>() : nullptr;
        if( !ms_ || !settingsList_ || settingsList_->count() < 2 ) {
            if( attempt >= 20 ) { finish(); return; }
            QTimer::singleShot(300, this, [this, attempt]() { sweepSettings(attempt + 1); });
            return;
        }
        QTimer::singleShot(250, this, [this]() { visitSetting(0); });
    }

    void visitSetting(int row)
    {
        if( !ms_ || !settingsList_ || row >= settingsList_->count() ) {
            finish();
            return;
        }
        QListWidgetItem* item = settingsList_->item(row);
        if( !item || item->isHidden() ) {
            QTimer::singleShot(20, this, [this, row]() { visitSetting(row + 1); });
            return;
        }
        const QString title = item->text();
        ms_->valitseSivu(item);
        qApp->processEvents();
        QTimer::singleShot(200, this, [this, row, title]() {
            inventory(QStringLiteral("maaritys/") + title, ms_);
            visitSetting(row + 1);
        });
    }

    void finish()
    {
        IntegrationTestLog::info("client button scan completed pagesScanned=", pagesScanned_,
                                 "pagesFailed=", pagesFailed_,
                                 "totalButtons=", totalButtons_,
                                 "visibleButtons=", visibleButtons_);
    }

    KitupiikkiIkkuna* window_ = nullptr;
    MaaritysSivu* ms_ = nullptr;
    QListWidget* settingsList_ = nullptr;
    int pagesScanned_ = 0;
    int pagesFailed_ = 0;
    int totalButtons_ = 0;
    int visibleButtons_ = 0;
    bool started_ = false;
};

class CloudCreateWizardRunner : public QObject
{
public:
    CloudCreateWizardRunner(KitupiikkiIkkuna* window,
                            const QString& existingEmail,
                            const QString& missingEmail)
        : QObject(window),
          window_(window),
          existingEmail_(existingEmail.trimmed().toLower()),
          missingEmail_(missingEmail.trimmed().toLower())
    {
    }

    void start()
    {
        if( started_ )
            return;
        started_ = true;
        appendArtifactLine(QStringLiteral("START"));

        if( !window_ ) {
            IntegrationTestLog::warning("client cloud-create wizard failed missing window");
            appendArtifactLine(QStringLiteral("FAIL missing-window"));
            return;
        }

        if( existingEmail_.isEmpty() ) {
            IntegrationTestLog::warning("client cloud-create wizard skipped missing existing Google email");
            appendArtifactLine(QStringLiteral("SKIP missing-existing-email"));
            return;
        }

        if( missingEmail_.isEmpty() ) {
            missingEmail_ = QStringLiteral("missing-user@example.com");
        }

        wizard_ = new UusiVelho(window_);
        wizard_->setAttribute(Qt::WA_DeleteOnClose, true);
        wizard_->setStartId(UusiVelho::TIEDOT);
        wizard_->asetaPilveen(true);
        wizard_->setField("nimi", QStringLiteral("Integration Test Oy"));
        if( !wizard_->lataaKartta(QStringLiteral(":/tilikartat/yritys.kitsaskartta")) ) {
            IntegrationTestLog::warning("client cloud-create wizard failed tilikartta load");
            appendArtifactLine(QStringLiteral("FAIL tilikartta-load"));
            wizard_->close();
            return;
        }

        wizard_->show();
        wizard_->raise();
        wizard_->activateWindow();

        QTimer::singleShot(300, this, [this]() { prepareInputs(); });
    }

private:
    void prepareInputs()
    {
        if( !wizard_ )
            return;

        QWizardPage* page = wizard_->page(UusiVelho::TIEDOT);
        nameEdit_ = page ? page->findChild<QLineEdit*>(QStringLiteral("nimiEdit")) : nullptr;
        emailEdit_ = page ? page->findChild<QLineEdit*>(QStringLiteral("emailEdit")) : nullptr;
        nextButton_ = wizard_->button(QWizard::NextButton);
        if( !page || !nameEdit_ || !emailEdit_ || !nextButton_ ) {
            IntegrationTestLog::warning("client cloud-create wizard failed missing page widgets");
            appendArtifactLine(QStringLiteral("FAIL missing-page-widgets"));
            wizard_->close();
            return;
        }

        typeInto(nameEdit_, QStringLiteral("Integration Test Oy"), QStringLiteral("cloud-create-name"));
        QTimer::singleShot(200, this, [this]() { runInvalidDomainCheck(); });
    }

    void runInvalidDomainCheck()
    {
        if( !emailEdit_ )
            return;

        typeInto(emailEdit_, QStringLiteral("user@example.com"), QStringLiteral("cloud-create-invalid-email"));
        QTimer::singleShot(300, this, [this]() {
            logState(QStringLiteral("invalid-domain"));
            const bool blocked = nextButton_ && !nextButton_->isEnabled();
            IntegrationTestLog::info("client cloud-create invalid-domain blocked=", blocked);
            appendArtifactLine(QStringLiteral("CHECK invalid-domain blocked=%1").arg(blocked ? 1 : 0));
            runMissingGoogleCheck();
        });
    }

    void runMissingGoogleCheck()
    {
        if( !emailEdit_ )
            return;

        typeInto(emailEdit_, missingEmail_, QStringLiteral("cloud-create-missing-email"));
        waitForCheckedEmail(missingEmail_, [this]() {
            logState(QStringLiteral("missing-google"));
            const bool blocked = nextButton_ && !nextButton_->isEnabled();
            const bool exists = wizardPageProperty("pilviEmailExists").toBool();
            IntegrationTestLog::info("client cloud-create missing-google blocked=", blocked,
                                     "exists=", exists);
            appendArtifactLine(QStringLiteral("CHECK missing-google blocked=%1 exists=%2")
                               .arg(blocked ? 1 : 0)
                               .arg(exists ? 1 : 0));
            runExistingGoogleCheck();
        });
    }

    void runExistingGoogleCheck()
    {
        if( !emailEdit_ )
            return;

        typeInto(emailEdit_, existingEmail_, QStringLiteral("cloud-create-existing-email"));
        waitForCheckedEmail(existingEmail_, [this]() {
            logState(QStringLiteral("existing-google"));
            const bool allowed = nextButton_ && nextButton_->isEnabled();
            const bool exists = wizardPageProperty("pilviEmailExists").toBool();
            IntegrationTestLog::info("client cloud-create existing-google allowed=", allowed,
                                     "exists=", exists);
            IntegrationTestLog::info("client cloud-create wizard completed");
            appendArtifactLine(QStringLiteral("CHECK existing-google allowed=%1 exists=%2")
                               .arg(allowed ? 1 : 0)
                               .arg(exists ? 1 : 0));
            if( IntegrationTestHooks::cloudCreateFullRequested() && allowed ) {
                clickThrough();
                return;
            }
            appendArtifactLine(QStringLiteral("DONE"));
            if( wizard_ ) {
                wizard_->close();
            }
        });
    }

    // --test-cloud-create-full: velhon loppuun asti, luonti, avaus ja poisto
    void clickThrough(int askel = 0)
    {
        if( !wizard_ )
            return;
        if( askel > 30 ) {
            appendArtifactLine(QStringLiteral("FAIL wizard-stuck page=%1").arg(wizard_->currentId()));
            wizard_->close();
            return;
        }
        QAbstractButton* valmis = wizard_->button(QWizard::FinishButton);
        QAbstractButton* seuraava = wizard_->button(QWizard::NextButton);
        appendArtifactLine(QStringLiteral("PAGE id=%1 next=%2 finish=%3")
                           .arg(wizard_->currentId())
                           .arg(seuraava && seuraava->isVisible() && seuraava->isEnabled() ? 1 : 0)
                           .arg(valmis && valmis->isVisible() && valmis->isEnabled() ? 1 : 0));
        if( valmis && valmis->isVisible() && valmis->isEnabled() ) {
            // Sama kuin AloitusSivu::uusiTietokanta palvelimelle
            const QVariantMap data = wizard_->data();
            wizard_->close();
            luoPilvi(data);
            return;
        }
        if( seuraava && seuraava->isVisible() && seuraava->isEnabled() )
            seuraava->click();
        QTimer::singleShot(600, this, [this, askel]() { clickThrough(askel + 1); });
    }

    void luoPilvi(const QVariantMap& data)
    {
        appendArtifactLine(QStringLiteral("CREATE start"));
        luontiAlkoi_ = QDateTime::currentDateTime();
        avausYhteys_ = connect( kp()->pilvi(), &PilviModel::avaaminenPaattyi, this, [this](bool ok) {
            disconnect(avausYhteys_);
            const int id = kp()->pilvi()->pilvi().id();
            appendArtifactLine(QStringLiteral("CREATE %1 id=%2 name=%3 plan=%4 validUntil=%5 ms=%6")
                               .arg(ok ? "PASS" : "FAIL").arg(id)
                               .arg(kp()->asetukset()->asetus(AsetusModel::OrganisaatioNimi),
                                    kp()->pilvi()->pilvi().planName(),
                                    kp()->pilvi()->pilvi().planValidUntil().toString(Qt::ISODate))
                               .arg(luontiAlkoi_.msecsTo(QDateTime::currentDateTime())));
            if( !ok || id <= 0 ) {
                appendArtifactLine(QStringLiteral("DONE"));
                return;
            }
            QTimer::singleShot(1500, this, [this, id]() { poista(id); });
        });
        kp()->pilvi()->uusiPilvi(data);
    }

    void poista(int id)
    {
        appendArtifactLine(QStringLiteral("DELETE start id=%1").arg(id));
        connect( kp()->pilvi(), &PilviModel::poistoEpaonnistui, this, [this](const QString& virhe) {
            appendArtifactLine(QStringLiteral("DELETE FAIL %1").arg(virhe));
            appendArtifactLine(QStringLiteral("DONE"));
        });
        kp()->pilvi()->poistaNykyinenPilvi();
        odotaPoisto(id, 0);
    }

    void odotaPoisto(int id, int kierros)
    {
        // PilviModel::poistettu sulkee kirjanpidon (pilvi-id -> 0)
        if( kp()->pilvi()->pilvi().id() != id ) {
            appendArtifactLine(QStringLiteral("DELETE PASS id=%1").arg(id));
            appendArtifactLine(QStringLiteral("DONE"));
            return;
        }
        if( kierros > 60 ) {
            appendArtifactLine(QStringLiteral("DELETE TIMEOUT id=%1").arg(id));
            appendArtifactLine(QStringLiteral("DONE"));
            return;
        }
        QTimer::singleShot(500, this, [this, id, kierros]() { odotaPoisto(id, kierros + 1); });
    }

    void waitForCheckedEmail(const QString& email, const std::function<void()>& onReady, int attempt = 0)
    {
        if( !wizard_ || attempt >= 40 ) {
            IntegrationTestLog::warning("client cloud-create wizard timeout email=", email,
                                        "checked=", wizardPageProperty("pilviEmailChecked").toString(),
                                        "pending=", wizardPageProperty("pilviEmailCheckPending").toBool());
            appendArtifactLine(QStringLiteral("TIMEOUT email=%1 checked=%2 pending=%3")
                               .arg(email,
                                    wizardPageProperty("pilviEmailChecked").toString(),
                                    wizardPageProperty("pilviEmailCheckPending").toBool() ? QStringLiteral("1")
                                                                                           : QStringLiteral("0")));
            if( onReady ) {
                onReady();
            }
            return;
        }

        const QString checked = wizardPageProperty("pilviEmailChecked").toString().trimmed().toLower();
        const bool pending = wizardPageProperty("pilviEmailCheckPending").toBool();
        if( !pending && checked == email ) {
            if( onReady ) {
                onReady();
            }
            return;
        }

        QTimer::singleShot(250, this, [this, email, onReady, attempt]() {
            waitForCheckedEmail(email, onReady, attempt + 1);
        });
    }

    QVariant wizardPageProperty(const char* name) const
    {
        QWizardPage* page = wizard_ ? wizard_->page(UusiVelho::TIEDOT) : nullptr;
        return page ? page->property(name) : QVariant();
    }

    void logState(const QString& step) const
    {
        QWizardPage* page = wizard_ ? wizard_->page(UusiVelho::TIEDOT) : nullptr;
        const QString line = QStringLiteral(
            "STATE step=%1 nextEnabled=%2 complete=%3 pending=%4 exists=%5 checked=%6 error=%7 subtitle=%8")
            .arg(step,
                 nextButton_ && nextButton_->isEnabled() ? QStringLiteral("1") : QStringLiteral("0"),
                 page && page->isComplete() ? QStringLiteral("1") : QStringLiteral("0"),
                 wizardPageProperty("pilviEmailCheckPending").toBool() ? QStringLiteral("1") : QStringLiteral("0"),
                 wizardPageProperty("pilviEmailExists").toBool() ? QStringLiteral("1") : QStringLiteral("0"),
                 wizardPageProperty("pilviEmailChecked").toString(),
                 wizardPageProperty("pilviEmailError").toString(),
                 page ? page->subTitle() : QString());
        appendArtifactLine(line);
        IntegrationTestLog::info(
            "client cloud-create state step=", step,
            "nextEnabled=", nextButton_ && nextButton_->isEnabled(),
            "complete=", page && page->isComplete(),
            "pending=", wizardPageProperty("pilviEmailCheckPending").toBool(),
            "exists=", wizardPageProperty("pilviEmailExists").toBool(),
            "checked=", wizardPageProperty("pilviEmailChecked").toString(),
            "error=", wizardPageProperty("pilviEmailError").toString(),
            "subtitle=", page ? page->subTitle() : QString()
        );
    }

    void appendArtifactLine(const QString& line) const
    {
        QFile file(QStringLiteral("cloud_create_wizard_e2e.txt"));
        if( !file.open(QIODevice::Append | QIODevice::Text) ) {
            return;
        }
        const QByteArray stamp = QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8();
        file.write(stamp);
        file.write(" ");
        file.write(line.toUtf8());
        file.write("\n");
        file.close();
    }

    KitupiikkiIkkuna* window_ = nullptr;
    QPointer<UusiVelho> wizard_;
    QPointer<QLineEdit> nameEdit_;
    QPointer<QLineEdit> emailEdit_;
    QPointer<QAbstractButton> nextButton_;
    QString existingEmail_;
    QString missingEmail_;
    bool started_ = false;
    QDateTime luontiAlkoi_;
    QMetaObject::Connection avausYhteys_;
};

}

// --test-cloud-create-web: pilvikirjanpidon luonti /clouds/new-book
// -verkkolomakkeella (UusiPilviIkkuna), avaus ja poisto. Tulokset
// tiedostoon cloud_create_web_e2e.txt.
static void testaaSiirtoLukitus(QObject* omistaja, std::function<void(const QString&)> kirjaa, std::function<void()> valmis);

class WebCreateRunner : public QObject
{
public:
    WebCreateRunner(KitupiikkiIkkuna* window, const QString& email)
        : QObject(window), window_(window), email_(email) {}

    void start()
    {
        kirjaa(QStringLiteral("START"));
        // Google-kirjautumisessa ei ole --test-email -parametria: käytetään
        // kirjautuneen käyttäjän osoitetta
        if( email_.isEmpty() && kp()->pilvi() )
            email_ = kp()->pilvi()->kayttaja().email();
        ikkuna_ = new UusiPilviIkkuna(window_);
        ikkuna_->setAttribute(Qt::WA_DeleteOnClose);
        connect( ikkuna_, &UusiPilviIkkuna::cloudCreated, this, [this](int id) {
            kirjaa(QStringLiteral("PAGE cloudCreated id=%1 ms=%2").arg(id).arg(kello_.elapsed()));
            avaa(id);
        });
        connect( ikkuna_->nakyma(), &QWebEngineView::loadFinished, this, [this](bool ok) {
            kirjaa(QStringLiteral("PAGE loadFinished ok=%1").arg(ok ? 1 : 0));
            if( ok && !taytetty_ ) {
                taytetty_ = true;
                QTimer::singleShot(1500, this, [this]() { tayta(); });
            }
        });
        ikkuna_->show();
    }

private:
    static QString nimi()
    {
        const QString n = qEnvironmentVariable("AUTOBOOK_E2E_NAME");
        return n.isEmpty() ? QStringLiteral("Web Test Oy") : n;
    }

    void tayta()
    {
        if( !ikkuna_ ) return;
        // Täytetään pakolliset kentät ja hyväksytään ehdot; input/change-
        // tapahtumat, jotta sivun oma validointi päivittää Luo-painikkeen
        const QString js = QStringLiteral(
            "(function(){"
            " function set(id,v){var e=document.getElementById(id); if(!e) return 'missing '+id;"
            "  if(e.type==='checkbox'){e.checked=v;} else {e.value=v;}"
            "  e.dispatchEvent(new Event('input',{bubbles:true})); e.dispatchEvent(new Event('change',{bubbles:true})); return '';}"
            " var r=[set('fName','%2'), set('fEmail','%1'), set('fHarjoitus',true), set('fTerms',true)];"
            // Yhtiömuoto on pakollinen (rev 00504): valitaan Oy
            " var s=[].slice.call(document.querySelectorAll('select')).filter(function(x){return [].slice.call(x.options).some(function(o){return /^Oy\\b/.test(o.text);});})[0];"
            " if(s){var o=[].slice.call(s.options).filter(function(o){return /^Oy\\b/.test(o.text);})[0]; s.value=o.value;"
            "  s.dispatchEvent(new Event('input',{bubbles:true})); s.dispatchEvent(new Event('change',{bubbles:true}));} else r.push('missing company-type');"
            " var b=document.getElementById('createBtn');"
            " return r.join('')+'|disabled='+(b?b.disabled:'nobutton')+'|tk='+(document.getElementById('fTkAlkaa')||{}).value+'..'+(document.getElementById('fTkPaattyy')||{}).value;"
            "})()").arg(email_, nimi());
        ikkuna_->nakyma()->page()->runJavaScript(js, [this](const QVariant& v) {
            kirjaa(QStringLiteral("FILL %1").arg(v.toString()));
            // Kuvakaappaukset ulkoasun tarkistukseen: lomake ja avattu kuukausiruudukko
            QTimer::singleShot(500, this, [this]() {
                if( !ikkuna_ ) return;
                ikkuna_->grab().save(QStringLiteral("newbook_form.png"));
                ikkuna_->nakyma()->page()->runJavaScript(QStringLiteral(
                    "(function(){var e=document.querySelector('.flatpickr-input:not([type=hidden])')||document.querySelector('[id*=iirto]');"
                    " if(e&&e._flatpickr){e._flatpickr.open();return 'open';} if(e){e.click();return 'click';} return 'none';})()"),
                    [this](const QVariant& v) {
                        kirjaa(QStringLiteral("MONTHPICKER %1").arg(v.toString()));
                        QTimer::singleShot(800, this, [this]() {
                            if( !ikkuna_ ) return;
                            ikkuna_->grab().save(QStringLiteral("newbook_month.png"));
                            ikkuna_->nakyma()->page()->runJavaScript(QStringLiteral(
                                "document.querySelectorAll('.flatpickr-calendar.open').forEach(function(c){c.classList.remove('open')});"));
                            QTimer::singleShot(300, this, [this]() { klikkaa(); });
                        });
                    });
            });
        });
    }

    void klikkaa()
    {
        if( !ikkuna_ ) return;
        kello_.start();
        ikkuna_->nakyma()->page()->runJavaScript(QStringLiteral(
            "(function(){var b=document.getElementById('createBtn'); if(!b) return 'nobutton';"
            " if(b.disabled) return 'disabled'; b.click(); return 'clicked';})()"),
            [this](const QVariant& v) {
                kirjaa(QStringLiteral("CLICK %1").arg(v.toString()));
                QTimer::singleShot(30000, this, [this]() { aikakatkaisu(); });
            });
    }

    void aikakatkaisu()
    {
        if( valmis_ || !ikkuna_ ) return;
        // Kerätään sivulla näkyvä virheteksti
        ikkuna_->nakyma()->page()->runJavaScript(QStringLiteral("document.body.innerText.slice(0,400)"),
            [this](const QVariant& v) {
                kirjaa(QStringLiteral("FAIL timeout page=%1").arg(v.toString().simplified()));
                kirjaa(QStringLiteral("DONE"));
            });
    }

    void avaa(int id)
    {
        // Sama kuin AloitusSivu::uusiTietokanta verkkolomakkeelle
        avausYhteys_ = connect( kp()->pilvi(), &PilviModel::avaaminenPaattyi, this, [this, id](bool ok) {
            disconnect(avausYhteys_);
            valmis_ = true;
            kirjaa(QStringLiteral("CREATE %1 id=%2 open=%3 plan=%4 validUntil=%5 ms=%6")
                   .arg(ok && kp()->pilvi()->pilvi().id() == id ? "PASS" : "FAIL").arg(id)
                   .arg(kp()->pilvi()->pilvi().id())
                   .arg(kp()->pilvi()->pilvi().planName(), kp()->pilvi()->pilvi().planValidUntil().toString(Qt::ISODate))
                   .arg(kello_.elapsed()));
            // AUTOBOOK_E2E_KEEP: kirjanpito jätetään (esim. vaihtostressiä varten)
            if( ok && qEnvironmentVariableIsSet("AUTOBOOK_E2E_KEEP") ) { kirjaa(QStringLiteral("KEPT id=%1").arg(id)); kirjaa(QStringLiteral("DONE")); return; }
            if( ok ) QTimer::singleShot(1500, this, [this, id]() {
                testaaSiirtoLukitus(this, [this](const QString& r) { kirjaa(r); }, [this, id]() { poista(id); });
            });
            else kirjaa(QStringLiteral("DONE"));
        });
        kp()->pilvi()->paivitaLista(id);
    }

    void poista(int id)
    {
        connect( kp()->pilvi(), &PilviModel::poistoEpaonnistui, this, [this](const QString& virhe) {
            kirjaa(QStringLiteral("DELETE FAIL %1").arg(virhe));
            kirjaa(QStringLiteral("DONE"));
        });
        kp()->pilvi()->poistaNykyinenPilvi();
        odota(id, 0);
    }

    void odota(int id, int kierros)
    {
        if( kp()->pilvi()->pilvi().id() != id ) {
            kirjaa(QStringLiteral("DELETE PASS id=%1").arg(id));
            kirjaa(QStringLiteral("DONE"));
        } else if( kierros > 60 ) {
            kirjaa(QStringLiteral("DELETE TIMEOUT id=%1").arg(id));
            kirjaa(QStringLiteral("DONE"));
        } else {
            QTimer::singleShot(500, this, [this, id, kierros]() { odota(id, kierros + 1); });
        }
    }

    void kirjaa(const QString& rivi) const
    {
        QFile file(QStringLiteral("cloud_create_web_e2e.txt"));
        if( file.open(QIODevice::Append | QIODevice::Text) )
            file.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8() + " " + rivi.toUtf8() + "\n");
    }

    KitupiikkiIkkuna* window_ = nullptr;
    QString email_;
    QPointer<UusiPilviIkkuna> ikkuna_;
    QElapsedTimer kello_;
    QMetaObject::Connection avausYhteys_;
    bool taytetty_ = false;
    bool valmis_ = false;
};

// Siirtokuukauden lukitus Tilinavaus-sivulta: lukitus päälle, tarkistus,
// lukitus pois, tarkistus. Toimii sekä paikallisessa että pilvessä
// (pilvessä tallennus on asynkroninen, siksi odotetaan).
static void testaaSiirtoLukitus(QObject* omistaja, std::function<void(const QString&)> kirjaa, std::function<void()> valmis)
{
    const QDate tp0 = kp()->tilitpaatetty();
    const QDate alv0 = kp()->asetukset()->pvm("AlvAlkaa");
    const QDate alku = kp()->tilikaudet()->tilikausiPaivalle(tp0.addDays(1)).alkaa();
    if( !alku.isValid() ) { kirjaa("SIIRTO FAIL no-fiscal-year"); valmis(); return; }
    const QDate kuukausi = alku.addMonths(3);
    kirjaa(QString("SIIRTO before TilitPaatetty=%1 AlvAlkaa=%2 month=%3").arg(tp0.toString(Qt::ISODate), alv0.toString(Qt::ISODate), kuukausi.toString(Qt::ISODate)));

    auto aseta = [](bool lukitse, const QDate& kk) {
        Tilinavaus* sivu = new Tilinavaus();
        sivu->nollaa();
        QTabWidget* tabit = sivu->findChild<QTabWidget*>("saldoTabs");
        tabit->setCurrentIndex(1);
        sivu->findChild<QDateEdit*>()->setDate(kk);
        QCheckBox* check = sivu->findChild<QCheckBox*>("siirtoLukitusCheck");
        if( check->isChecked() != lukitse ) check->click();
        else { check->click(); check->click(); }
        const bool ok = sivu->tallenna();
        sivu->deleteLater();
        return ok;
    };

    const bool ok1 = aseta(true, kuukausi);
    QTimer::singleShot(8000, omistaja, [=]() {
        const QDate tp = kp()->tilitpaatetty();
        const QDate alv = kp()->asetukset()->pvm("AlvAlkaa");
        const bool lukko = kp()->asetukset()->onko("SiirtoLukitus");
        const bool pass = ok1 && lukko && tp == kuukausi.addDays(-1) && alv == kuukausi;
        kirjaa(QString("SIIRTO LOCK %1 saved=%2 SiirtoLukitus=%3 TilitPaatetty=%4 AlvAlkaa=%5 SiirtosaldoPvm=%6")
               .arg(pass ? "PASS" : "FAIL").arg(ok1).arg(lukko).arg(tp.toString(Qt::ISODate), alv.toString(Qt::ISODate),
               kp()->asetukset()->pvm("SiirtosaldoPvm").toString(Qt::ISODate)));
        const bool ok2 = aseta(false, kuukausi);
        QTimer::singleShot(8000, omistaja, [=]() {
            const QDate tp2 = kp()->tilitpaatetty();
            const QDate alv2 = kp()->asetukset()->pvm("AlvAlkaa");
            const bool lukko2 = kp()->asetukset()->onko("SiirtoLukitus");
            const bool pass2 = ok2 && !lukko2 && tp2 == tp0;
            kirjaa(QString("SIIRTO UNLOCK %1 saved=%2 SiirtoLukitus=%3 TilitPaatetty=%4 AlvAlkaa=%5")
                   .arg(pass2 ? "PASS" : "FAIL").arg(ok2).arg(lukko2).arg(tp2.toString(Qt::ISODate), alv2.toString(Qt::ISODate)));
            valmis();
        });
    });
}

// --test-local-create-full: paikallisen kirjanpidon luonti velholla, avaus,
// tarkistus ja poisto. Tulokset tiedostoon local_create_e2e.txt.
class LocalCreateRunner : public QObject
{
public:
    explicit LocalCreateRunner(KitupiikkiIkkuna* window) : QObject(window), window_(window) {}

    void start()
    {
        kirjaa(QStringLiteral("START"));
        hakemisto_ = QDir::temp().filePath(QStringLiteral("autobook_local_e2e"));
        QDir(hakemisto_).removeRecursively();
        QDir().mkpath(hakemisto_);

        wizard_ = new UusiVelho(window_);
        wizard_->setAttribute(Qt::WA_DeleteOnClose, true);
        wizard_->asetaPilveen(false);
        wizard_->setStartId(UusiVelho::TIEDOT);
        wizard_->setField("nimi", QStringLiteral("Paikallinen Testi Oy"));
        if( !wizard_->lataaKartta(QStringLiteral(":/tilikartat/yritys.kitsaskartta")) ) {
            kirjaa(QStringLiteral("FAIL tilikartta-load"));
            kirjaa(QStringLiteral("DONE"));
            wizard_->close();
            return;
        }
        wizard_->show();
        QTimer::singleShot(500, this, [this]() { klikkaa(0); });
    }

private:
    void klikkaa(int askel)
    {
        if( !wizard_ )
            return;
        if( askel > 30 ) {
            kirjaa(QStringLiteral("FAIL wizard-stuck page=%1").arg(wizard_->currentId()));
            kirjaa(QStringLiteral("DONE"));
            wizard_->close();
            return;
        }
        if( wizard_->currentId() == UusiVelho::SIJAINTI ) {
            // Tallennuspaikka väliaikaishakemistoon
            wizard_->setField("sijainti", hakemisto_);
            // Joka ajolla uusi nimi: keskeytyneen ajon jäänne ei estä velhoa
            if( tiedosto_.isEmpty())
                tiedosto_ = QStringLiteral("paikallinen_testi_%1.abk").arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss"));
            wizard_->setField("tiedosto", tiedosto_);
        }
        QAbstractButton* valmis = wizard_->button(QWizard::FinishButton);
        QAbstractButton* seuraava = wizard_->button(QWizard::NextButton);
        kirjaa(QStringLiteral("PAGE id=%1 next=%2 finish=%3")
               .arg(wizard_->currentId())
               .arg(seuraava && seuraava->isVisible() && seuraava->isEnabled() ? 1 : 0)
               .arg(valmis && valmis->isVisible() && valmis->isEnabled() ? 1 : 0));
        if( valmis && valmis->isVisible() && valmis->isEnabled() ) {
            const QString polku = wizard_->polku();
            const QVariantMap data = wizard_->data();
            wizard_->close();
            luo(polku, data);
            return;
        }
        if( seuraava && seuraava->isVisible() && seuraava->isEnabled() )
            seuraava->click();
        QTimer::singleShot(500, this, [this, askel]() { klikkaa(askel + 1); });
    }

    void luo(const QString& polku, const QVariantMap& data)
    {
        // Sama kuin AloitusSivu::uusiTietokanta paikalliselle
        QElapsedTimer kello;
        kello.start();
        const bool luotu = kp()->sqlite()->uusiKirjanpito(polku, data);
        kirjaa(QStringLiteral("CREATE %1 path=%2 exists=%3 ms=%4")
               .arg(luotu ? "PASS" : "FAIL", polku)
               .arg(QFileInfo::exists(polku) ? 1 : 0).arg(kello.elapsed()));
        if( !luotu ) {
            kirjaa(QStringLiteral("DONE"));
            return;
        }
        kello.restart();
        const bool auki = kp()->sqlite()->avaaTiedosto(polku, false);
        const QString nimi = kp()->asetukset()->asetus(AsetusModel::OrganisaatioNimi);
        const bool paikallinen = qobject_cast<SQLiteModel*>(kp()->yhteysModel()) != nullptr;
        kirjaa(QStringLiteral("OPEN %1 local=%2 name=%3 accounts=%4 ms=%5")
               .arg(auki && paikallinen && nimi == QStringLiteral("Paikallinen Testi Oy") ? "PASS" : "FAIL")
               .arg(paikallinen ? 1 : 0).arg(nimi).arg(kp()->tilit()->rowCount()).arg(kello.elapsed()));
        QTimer::singleShot(1500, this, [this, polku]() {
            testaaSiirtoLukitus(this, [this](const QString& r) { kirjaa(r); }, [this, polku]() { poista(polku); });
        });
    }

    void poista(const QString& polku)
    {
        // Suljetaan ja poistetaan tiedosto
        kp()->sqlite()->sulje();
        kp()->yhteysAvattu(nullptr);
        yritaPoistaa(polku, 0);
    }

    void yritaPoistaa(const QString& polku, int kierros)
    {
        // SQLite vapauttaa tiedostolukon vasta, kun yhteys on täysin suljettu
        QTimer::singleShot(1000, this, [this, polku, kierros]() {
            QFile::remove(polku + "-wal");
            QFile::remove(polku + "-shm");
            if( QFile::remove(polku) || !QFileInfo::exists(polku) ) {
                QDir(hakemisto_).removeRecursively();
                kirjaa(QStringLiteral("DELETE PASS path=%1 tries=%2").arg(polku).arg(kierros + 1));
                kirjaa(QStringLiteral("DONE"));
            } else if( kierros >= 10 ) {
                kirjaa(QStringLiteral("DELETE FAIL path=%1 (tiedosto lukittuna)").arg(polku));
                kirjaa(QStringLiteral("DONE"));
            } else {
                yritaPoistaa(polku, kierros + 1);
            }
        });
    }

    void kirjaa(const QString& rivi) const
    {
        QFile file(QStringLiteral("local_create_e2e.txt"));
        if( !file.open(QIODevice::Append | QIODevice::Text) )
            return;
        file.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8() + " " + rivi.toUtf8() + "\n");
    }

    KitupiikkiIkkuna* window_ = nullptr;
    QPointer<UusiVelho> wizard_;
    QString hakemisto_;
    QString tiedosto_;
};

// --test-system-switch <nimi>: järjestelmäkonsoli, kaksoisklikkaus toiseen
// kirjanpitoon, konsoli uudelleen; konsolin tekstin pituus ennen ja jälkeen.
// Tulokset tiedostoon system_switch_e2e.txt.
class SystemSwitchRunner : public QObject
{
public:
    SystemSwitchRunner(KitupiikkiIkkuna* window, const QString& nimi) : QObject(window), window_(window), nimi_(nimi) {}

    void start()
    {
        kirjaa(QString("START from=%1 target=%2").arg(kp()->pilvi()->pilvi().id()).arg(nimi_));
        lahtoId_ = kp()->pilvi()->pilvi().id();
        window_->valitseSivu(KitupiikkiIkkuna::SYSTEMSIVU);
        QTimer::singleShot(8000, this, [this] { mittaa("BEFORE", [this](int pituus) {
            if( pituus < 50 ) { kirjaa("FAIL console-empty-before"); kirjaa("DONE"); return; }
            klikkaa();
        }); });
    }

private:
    QWebEngineView* nakyma() const
    {
        // Näkyvä web-näkymä = juuri avattu konsoli
        for( QWebEngineView* v : window_->findChildren<QWebEngineView*>() )
            if( v->isVisible() ) return v;
        return nullptr;
    }

    void mittaa(const QString& vaihe, std::function<void(int)> jatko)
    {
        QWebEngineView* v = nakyma();
        if( !v ) { kirjaa(vaihe + " no-view"); jatko(0); return; }
        kirjaa(vaihe + " url=" + v->url().toString(QUrl::RemoveQuery));
        window_->grab().save(QString("system_switch_%1.png").arg(vaihe));
        v->page()->runJavaScript(QStringLiteral("document.body?document.body.innerText.slice(0,160).replace(/\s+/g,' '):''"), [this, vaihe](const QVariant& t) {
            kirjaa(vaihe + " text=" + t.toString());
        });
        v->page()->runJavaScript(QStringLiteral("document.body?document.body.innerText.length:0"), [this, vaihe, jatko](const QVariant& x) {
            kirjaa(QString("%1 textLength=%2 book=%3 accountingFirm=%4 %5").arg(vaihe).arg(x.toInt()).arg(kp()->pilvi()->pilvi().id())
                   .arg(kp()->pilvi()->pilvi().tilitoimisto()).arg(sivupalkki()));
            jatko(x.toInt());
        });
    }

    // Vaihdon jälkeen jokainen sivupalkin sivu: ikkunan otsikossa uusi
    // kirjanpito, web-konsoleissa sivu ladattu uudelleen (ei vanhaa sisältöä)
    void kayLapi(int i)
    {
        static const QList<int> sivut = { KitupiikkiIkkuna::ALOITUSSIVU, KitupiikkiIkkuna::KIRJAUSSIVU,
            KitupiikkiIkkuna::SELAUSSIVU, KitupiikkiIkkuna::LASKUTUSSIVU, KitupiikkiIkkuna::TULOSTESIVU,
            KitupiikkiIkkuna::ARKISTOSIVU, KitupiikkiIkkuna::ALVSIVU, KitupiikkiIkkuna::SALARYSIVU,
            KitupiikkiIkkuna::HUBTOIMISTOSIVU, KitupiikkiIkkuna::MAJAVASIVU, KitupiikkiIkkuna::MAARITYSSIVU,
            KitupiikkiIkkuna::SYSTEMSIVU };
        if( i >= sivut.size() ) {
            kirjaa(QString("PAGES %1").arg(virheita_ ? "FAIL" : "PASS"));
            kirjaa("DONE");
            return;
        }
        const int sivu = sivut.at(i);
        window_->valitseSivu(sivu);
        QTimer::singleShot(6000, this, [this, i, sivu] {
            const QString nimi = kp()->asetukset()->nimi();
            const bool otsikko = window_->windowTitle().contains(nimi);
            QWebEngineView* v = nakyma();
            if( !v ) {
                if( !otsikko ) ++virheita_;
                kirjaa(QString("PAGE %1 native title=%2 %3").arg(sivu).arg(otsikko ? "ok" : "WRONG").arg(window_->windowTitle()));
                kayLapi(i + 1);
                return;
            }
            const QString ladattu = v->url().toString(QUrl::RemoveQuery);
            v->page()->runJavaScript(QStringLiteral("document.body?document.body.innerText:''"), [this, i, sivu, otsikko, ladattu, nimi](const QVariant& x) {
                const QString teksti = x.toString();
                const bool vanha = teksti.contains(QStringLiteral("Starting Point Oy")) && !teksti.contains(nimi);
                const bool estetty = teksti.contains(QStringLiteral("请先加载事务所账套")) || teksti.contains(QStringLiteral("tilitoimiston kirjanpito"));
                if( !otsikko || vanha || teksti.length() < 50 ) ++virheita_;
                kirjaa(QString("PAGE %1 web url=%2 title=%3 text=%4 shows-old-book=%5 office-required-notice=%6")
                       .arg(sivu).arg(ladattu).arg(otsikko ? "ok" : "WRONG").arg(teksti.length()).arg(vanha).arg(estetty));
                kayLapi(i + 1);
            });
        });
    }

    // Toimisto-/Valtuutus-merkintöjen tila sivupalkissa
    QString sivupalkki() const
    {
        QStringList tulos;
        for( const char* nimi : {"Toimisto", "Valtuutus", "Järjestelmä"} ) {
            const QString teksti = QCoreApplication::translate("KitupiikkiIkkuna", nimi);
            for( QAction* a : window_->findChildren<QAction*>() )
                if( a->text() == teksti ) {
                    tulos << QString("%1:visible=%2,enabled=%3").arg(nimi).arg(a->isVisible()).arg(a->isEnabled());
                    break;
                }
        }
        return tulos.join(' ');
    }

    void klikkaa()
    {
        QWebEngineView* v = nakyma();
        const QString js = QStringLiteral(
            "(function(n){var rows=[].slice.call(document.querySelectorAll('tr'));"
            " var r=rows.filter(function(t){return t.innerText.indexOf(n)>=0;})[0];"
            " if(!r) return 'norow';"
            " var c=r.querySelector('td:nth-child(2)')||r;"
            " c.dispatchEvent(new MouseEvent('dblclick',{bubbles:true,cancelable:true,view:window}));"
            " return 'dblclick';})(%1)").arg(QString("'%1'").arg(nimi_));
        v->page()->runJavaScript(js, [this](const QVariant& x) {
            kirjaa("CLICK " + x.toString());
            odota(0);
        });
    }

    void odota(int kierros)
    {
        const int id = kp()->pilvi()->pilvi().id();
        if( id > 0 && id != lahtoId_ && kp()->yhteysModel() ) {
            kirjaa(QString("SWITCHED to=%1").arg(id));
            // Kuten käyttäjä: konsoli uudelleen vaihdon jälkeen
            QTimer::singleShot(3000, this, [this] {
                window_->valitseSivu(KitupiikkiIkkuna::SYSTEMSIVU);
                QTimer::singleShot(8000, this, [this] { mittaa("AFTER", [this](int pituus) {
                    kirjaa(pituus >= 50 ? "SWITCH PASS console-rendered" : "SWITCH FAIL console-empty");
                    kayLapi(0);
                }); });
            });
            return;
        }
        if( kierros > 40 ) { kirjaa("FAIL no-switch"); kirjaa("DONE"); return; }
        QTimer::singleShot(500, this, [this, kierros] { odota(kierros + 1); });
    }

    void kirjaa(const QString& rivi) const
    {
        QFile file(QStringLiteral("system_switch_e2e.txt"));
        if( file.open(QIODevice::Append | QIODevice::Text) )
            file.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8() + " " + rivi.toUtf8() + "\n");
    }

    KitupiikkiIkkuna* window_ = nullptr;
    QString nimi_;
    int lahtoId_ = 0;
    int virheita_ = 0;
};

// --test-system-switch "A|B|C" + AUTOBOOK_E2E_ROUNDS: vaihtostressi
// järjestelmäkonsolin kaksoisklikkauksella. Joka kierroksella: otsikko,
// Toimisto/Valtuutus käytössä vain tilitoimiston kirjanpidossa, järjestelmä-
// ja palkkakonsoli eivät jää tyhjiksi. Tulokset switch_stress_e2e.txt.
class SwitchStressRunner : public QObject
{
public:
    SwitchStressRunner(KitupiikkiIkkuna* window, const QStringList& nimet, int kierroksia)
        : QObject(window), window_(window), nimet_(nimet), kierroksia_(kierroksia) {}

    void start()
    {
        kirjaa(QString("START books=%1 rounds=%2").arg(nimet_.join(",")).arg(kierroksia_));
        seuraava();
    }

private:
    QWebEngineView* nakyma() const
    {
        for( QWebEngineView* v : window_->findChildren<QWebEngineView*>() )
            if( v->isVisible() ) return v;
        return nullptr;
    }
    QAction* toiminto(const char* nimi) const
    {
        const QString teksti = QCoreApplication::translate("KitupiikkiIkkuna", nimi);
        for( QAction* a : window_->findChildren<QAction*>() )
            if( a->text() == teksti ) return a;
        return nullptr;
    }
    void mittaa(std::function<void(int)> jatko)
    {
        QWebEngineView* v = nakyma();
        if( !v ) { jatko(0); return; }
        v->page()->runJavaScript(QStringLiteral("document.body?document.body.innerText.length:0"),
                                 [jatko](const QVariant& x) { jatko(x.toInt()); });
    }

    void seuraava()
    {
        if( kierros_ >= kierroksia_ * nimet_.size() ) {
            kirjaa(QString("STRESS %1 rounds=%2 failures=%3").arg(virheita_ ? "FAIL" : "PASS").arg(kierros_).arg(virheita_));
            kirjaa("DONE");
            return;
        }
        const QString kohde = nimet_.at(kierros_ % nimet_.size());
        if( kp()->asetukset()->nimi() == kohde ) { ++kierros_; seuraava(); return; }
        window_->valitseSivu(KitupiikkiIkkuna::SYSTEMSIVU);
        QTimer::singleShot(5000, this, [this, kohde] {
            QWebEngineView* v = nakyma();
            if( !v ) { ++virheita_; kirjaa("FAIL no-console-view"); ++kierros_; seuraava(); return; }
            lahtoId_ = kp()->pilvi()->pilvi().id();
            const QString js = QStringLiteral(
                "(function(n){var r=[].slice.call(document.querySelectorAll('tr')).filter(function(t){"
                "var c=t.querySelector('td:nth-child(2)');return c&&c.innerText.trim()===n;})[0];"
                " if(!r) return 'norow'; (r.querySelector('td:nth-child(2)')||r).dispatchEvent("
                "new MouseEvent('dblclick',{bubbles:true,cancelable:true,view:window})); return 'dblclick';})('%1')").arg(kohde);
            v->page()->runJavaScript(js, [this, kohde](const QVariant& x) {
                if( x.toString() != "dblclick" ) { ++virheita_; kirjaa("FAIL " + x.toString() + " " + kohde); ++kierros_; seuraava(); return; }
                kello_.start();
                odota(kohde, 0);
            });
        });
    }

    void odota(const QString& kohde, int k)
    {
        const int id = kp()->pilvi()->pilvi().id();
        if( id > 0 && id != lahtoId_ && kp()->yhteysModel() && kp()->asetukset()->nimi() == kohde ) {
            QTimer::singleShot(2500, this, [this, kohde] { tarkista(kohde); });
            return;
        }
        if( k > 60 ) { ++virheita_; kirjaa("FAIL no-switch " + kohde); ++kierros_; seuraava(); return; }
        QTimer::singleShot(500, this, [this, kohde, k] { odota(kohde, k + 1); });
    }

    void tarkista(const QString& kohde)
    {
        const qint64 ms = kello_.elapsed();
        window_->grab().save(QString("stress_%1.png").arg(kierros_ + 1));
        QWidget* modaali = QApplication::activeModalWidget();
        kirjaa("TITLE " + window_->windowTitle() + " | modal=" +
               (modaali ? modaali->windowTitle() + "/" + modaali->metaObject()->className() : QString("-")));
        const bool otsikko = window_->windowTitle().contains(kohde);
        const bool toimisto = kp()->pilvi()->pilvi().tilitoimisto();
        QAction* t = toiminto("Toimisto");
        QAction* m = toiminto("Valtuutus");
        const bool tOk = !t || t->isEnabled() == toimisto;
        const bool mOk = !m || m->isEnabled() == toimisto;
        window_->valitseSivu(KitupiikkiIkkuna::SYSTEMSIVU);
        QTimer::singleShot(5000, this, [this, kohde, ms, otsikko, toimisto, tOk, mOk] { mittaa([this, kohde, ms, otsikko, toimisto, tOk, mOk](int jarjestelma) {
            window_->valitseSivu(KitupiikkiIkkuna::SALARYSIVU);
            QTimer::singleShot(5000, this, [this, kohde, ms, otsikko, toimisto, tOk, mOk, jarjestelma] { mittaa([this, kohde, ms, otsikko, toimisto, tOk, mOk, jarjestelma](int palkka) {
                const bool ok = otsikko && tOk && mOk && jarjestelma >= 50 && palkka >= 50;
                if( !ok ) ++virheita_;
                kirjaa(QString("ROUND %1 %2 -> %3 id=%4 switchMs=%5 title=%6 office=%7 officeBtn=%8 authBtn=%9 system=%10 payroll=%11")
                       .arg(kierros_ + 1).arg(ok ? "PASS" : "FAIL").arg(kohde).arg(kp()->pilvi()->pilvi().id()).arg(ms)
                       .arg(otsikko).arg(toimisto).arg(tOk ? "ok" : "WRONG").arg(mOk ? "ok" : "WRONG").arg(jarjestelma).arg(palkka));
                ++kierros_;
                seuraava();
            }); });
        }); });
    }

    void kirjaa(const QString& rivi) const
    {
        QFile file(QStringLiteral("switch_stress_e2e.txt"));
        if( file.open(QIODevice::Append | QIODevice::Text) )
            file.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8() + " " + rivi.toUtf8() + "\n");
    }

    KitupiikkiIkkuna* window_ = nullptr;
    QStringList nimet_;
    int kierroksia_ = 1;
    int kierros_ = 0;
    int virheita_ = 0;
    int lahtoId_ = 0;
    QElapsedTimer kello_;
};

// AUTOBOOK_E2E_EINVOICE=<cloudId>: verkkolaskun vaiheet 1-2 samoilla
// kutsuilla kuin asetussivu ja laskudialogi (onboarding GET, check, lookup).
// Tulokset einvoice_e2e.txt.
class EInvoiceRunner : public QObject
{
public:
    EInvoiceRunner(KitupiikkiIkkuna* window, int cloudId) : QObject(window), cloudId_(cloudId) {}

    void start()
    {
        kirjaa(QString("START cloud=%1 loaded=%2").arg(cloudId_).arg(kp()->pilvi()->pilvi().id()));
        if( kp()->pilvi()->pilvi().id() != cloudId_ )
            kp()->pilvi()->avaaPilvesta(cloudId_);
        odota(0);
    }

private:
    void odota(int k)
    {
        if( kp()->pilvi()->pilvi().id() == cloudId_ && kp()->yhteysModel() ) {
            kirjaa(QString("OPEN %1 bid=%2 finvoice=%3").arg(kp()->asetukset()->nimi(), kp()->asetukset()->ytunnus(), kp()->pilvi()->finvoiceOsoite()));
            // Sähköpostilasku ei tarvitse verkkolaskun käyttöönottoa
            if( !postiin().isEmpty() ) {
                QTimer::singleShot(3000, this, [this] { luoAsiakas(); });
                return;
            }
            // Kirjan verkkolaskut Maventan testiympäristöön (palvelin 66b82843)
            if( !kp()->asetukset()->onko("MaventaTestiymparisto") ) {
                kp()->asetukset()->aseta("MaventaTestiymparisto", true);
                kirjaa("SET MaventaTestiymparisto=ON");
            }
            QTimer::singleShot(3000, this, [this] { kayttoliittyma(); });
            return;
        }
        if( k > 60 ) { kirjaa("FAIL open"); kirjaa("DONE"); return; }
        QTimer::singleShot(500, this, [this, k] { odota(k + 1); });
    }

    // Kuten käyttäjä: Asetukset > Verkkolasku, Tarkista-painike, sivun tekstit
    QString sivunTekstit() const
    {
        QStringList t;
        QWidget* sivu = nullptr;
        for( QWidget* w : KitupiikkiIkkuna::instanssi__->findChildren<QWidget*>() )
            if( w->isVisible() && QString(w->metaObject()->className()) == "VerkkolaskuMaaritys" ) { sivu = w; break; }
        if( !sivu ) return "no-page";
        for( QLabel* l : sivu->findChildren<QLabel*>() )
            if( l->isVisible() && !l->text().trimmed().isEmpty() ) t << l->text().simplified();
        QStringList napit;
        for( QPushButton* b : sivu->findChildren<QPushButton*>() )
            if( b->isVisible() ) napit << b->text() + (b->isEnabled() ? "" : "(disabled)");
        return t.join(" | ") + " || buttons: " + napit.join(", ");
    }

    // Vaihe 4: myyntilasku verkkolaskuna itselle laskudialogista
    static QString postiin() { return qEnvironmentVariable("AUTOBOOK_E2E_MAIL_TO").trimmed(); }

    void luoAsiakas()
    {
        if( qEnvironmentVariableIsSet("AUTOBOOK_E2E_EINVOICE_RECV_ONLY") ) {
            // Aiemmin lähetetyn suljetun kierroksen odotetut arvot
            QFile f(postiin().isEmpty() ? "einvoice_loop_expected.json" : "mail_loop_expected.json");
            if( f.open(QIODevice::ReadOnly)) {
                odotettu_ = QJsonDocument::fromJson(f.readAll()).toVariant().toMap();
                lahetettyNumero_ = odotettu_.take("_numero").toString();
                lahetettyViite_ = odotettu_.take("_viite").toString();
                // Päivämäärät JSONista merkkijonoina takaisin QDate-arvoiksi
                for( const char* avain : {"toimituspvm", "tilauspvm"})
                    odotettu_.insert(avain, QDate::fromString(odotettu_.value(avain).toString().left(10), Qt::ISODate));
                kirjaa(QString("RECV_ONLY expected numero=%1").arg(lahetettyNumero_));
            }
            vastaanotto();
            return;
        }
        // Virheellinen (oma lähetetty) tosite pois ennen uutta ajoa
        const int poista = qEnvironmentVariableIntValue("AUTOBOOK_E2E_DELETE_ID");
        if( poista > 0 && !poistettu_ ) {
            poistettu_ = true;
            KpKysely* d = kpk(QString("/tositteet/%1").arg(poista), KpKysely::DELETE);
            connect(d, &KpKysely::vastaus, this, [this, poista](QVariant*) { kirjaa(QString("DELETE voucher %1 OK").arg(poista)); luoAsiakas(); });
            connect(d, &KpKysely::virhe, this, [this, poista](int k, const QString& t) { kirjaa(QString("DELETE voucher %1 ERROR %2 %3").arg(poista).arg(k).arg(t)); luoAsiakas(); });
            d->kysy();
            return;
        }
        // Laskulla on oltava myyjän tilinumero (Asetukset > Laskutus)
        if( kp()->asetukset()->asetus(AsetusModel::LaskuIbanit).isEmpty() ) {
            kp()->asetukset()->aseta("LaskuIbanit", QStringLiteral("FI2112345600000785"));
            kirjaa("SEND set LaskuIbanit=FI2112345600000785");
        }
        QVariantMap a;
        a.insert("nimi", QStringLiteral("AutoBook Accounting Oy (E2E)"));
        a.insert("alvtunnus", QStringLiteral("FI36551357"));
        a.insert("osoite", QStringLiteral("Terveystie 9"));
        a.insert("postinumero", QStringLiteral("84100"));
        a.insert("kaupunki", QStringLiteral("Ylivieska"));
        a.insert("maa", QStringLiteral("fi"));
        a.insert("kieli", QStringLiteral("FI"));
        if( postiin().isEmpty() ) {
            a.insert("ovt", QStringLiteral("003736551357"));
            a.insert("operaattori", QStringLiteral("003721291126"));
        } else {
            // Sähköpostilaskun kierros (AUTOBOOK_E2E_MAIL_TO): myyjänä erillinen
            // harjoituskirjanpito, jolla on omat y-tunnus ja tilinumero
            a.insert("nimi", QStringLiteral("AutoBook Accounting Oy"));
            a.insert("email", postiin());
            if( kp()->asetukset()->ytunnus() != QLatin1String("2861537-3") ) {
                kp()->asetukset()->aseta("Ytunnus", QStringLiteral("2861537-3"));
                kp()->asetukset()->aseta("Katuosoite", QStringLiteral("Testikatu 5"));
                kp()->asetukset()->aseta("Postinumero", QStringLiteral("00100"));
                kp()->asetukset()->aseta("Kaupunki", QStringLiteral("Helsinki"));
            }
            kp()->asetukset()->aseta("LaskuIbanit", QStringLiteral("FI8514303500123456"));
            // Lasku tulostaa tilinumeron ja BIC:n tililuettelon pankkitililtä
            // (LaskunAlaosa::lataaIbanit -> tiliIbanilla): tilinumero tilille
            const int pankkitili = kp()->tilit()->tiliTyypilla(TiliLaji::PANKKITILI).numero();
            if( Tili* tili = pankkitili ? kp()->tilit()->tili(pankkitili) : nullptr ) {
                if( tili->str("iban") != QLatin1String("FI8514303500123456") ) {
                    tili->set("iban", QStringLiteral("FI8514303500123456"));
                    tili->set("bic", QStringLiteral("NDEAFIHH"));
                    tili->set("pankki", QStringLiteral("Nordea"));
                    kp()->tilit()->tallenna(tili);
                }
                kirjaa(QString("MAIL bank account %1 iban=%2").arg(pankkitili).arg(tili->str("iban")));
            } else {
                kirjaa("MAIL FAIL no bank account");
            }
            odotettu_.insert("myyja_ytunnus", QStringLiteral("2861537-3"));
            odotettu_.insert("myyja_alvtunnus", QStringLiteral("FI28615373"));
            odotettu_.insert("myyja_iban", QStringLiteral("FI8514303500123456"));
            odotettu_.insert("myyja_bic", QStringLiteral("NDEAFIHH"));
            odotettu_.insert("myyja_nimi", kp()->asetukset()->nimi());
            kirjaa(QString("MAIL seller book=%1 name=%2 ytunnus=2861537-3 iban=FI8514303500123456 to=%3")
                   .arg(kp()->pilvi()->pilvi().id()).arg(kp()->asetukset()->nimi(), postiin()));
        }
        KpKysely* k = kpk("/kumppanit", KpKysely::POST);
        connect(k, &KpKysely::vastaus, this, [this](QVariant* v) {
            asiakas_ = v ? v->toMap() : QVariantMap();
            kirjaa("SEND customer " + QString::fromUtf8(QJsonDocument::fromVariant(asiakas_).toJson(QJsonDocument::Compact)).left(400));
            if( asiakas_.value("id").toInt() > 0 ) { avaaLasku(asiakas_.value("id").toInt()); return; }
            // POST ei palauttanut id:tä: haetaan nimellä kumppanilistasta
            KpKysely* haku = kpk("/kumppanit");
            connect(haku, &KpKysely::vastaus, this, [this](QVariant* l) {
                int id = 0;
                for( const QVariant& r : l->toList() )
                    if( r.toMap().value("nimi").toString() == (postiin().isEmpty() ? QStringLiteral("AutoBook Accounting Oy (E2E)")
                                                                                    : QStringLiteral("AutoBook Accounting Oy")) )
                        id = qMax(id, r.toMap().value("id").toInt());
                kirjaa(QString("SEND customer found id=%1").arg(id));
                avaaLasku(id);
            });
            haku->kysy();
        });
        connect(k, &KpKysely::virhe, this, [this](int koodi, const QString& selitys) {
            kirjaa(QString("SEND customer ERROR %1 %2").arg(koodi).arg(selitys)); kirjaa("DONE");
        });
        k->kysy(a);
    }

    void avaaLasku(int asiakasId)
    {
        kirjaa(QString("SEND settings FinvoiceKaytossa=%1 MaventaAutentikointiTila=%2")
               .arg(kp()->asetukset()->luku(AsetusModel::FinvoiceKaytossa))
               .arg(kp()->asetukset()->asetus(AsetusModel::MaventaAutentikointiTila)));
        dlg_ = LaskuDialogiTehdas::myyntilasku();
        if( !dlg_ ) { kirjaa("SEND FAIL no-dialog"); kirjaa("DONE"); return; }
        if( auto* valinta = dlg_->findChild<AsiakasToimittajaValinta*>("asiakas") ) {
            if( asiakasId > 0 ) valinta->valitse(asiakasId); else valinta->valitse(asiakas_);
        }
        QTimer::singleShot(4000, this, [this] {
            if( !dlg_ ) return;
            QComboBox* tapa = dlg_->findChild<QComboBox*>("laskutusCombo");
            const int idx = tapa ? tapa->findData(postiin().isEmpty() ? Lasku::VERKKOLASKU : Lasku::SAHKOPOSTI) : -1;
            QString tila = "missing";
            if( idx >= 0 ) {
                auto* malli = qobject_cast<QStandardItemModel*>(tapa->model());
                QStandardItem* it = malli ? malli->item(idx) : nullptr;
                tila = it ? QString("enabled=%1 tooltip=%2").arg(it->isEnabled()).arg(it->toolTip()) : "item";
                tapa->setCurrentIndex(idx);
            }
            kirjaa("SEND delivery verkkolasku " + tila + " current=" + (tapa ? tapa->currentText() : QString()));
            if( qEnvironmentVariableIsSet("AUTOBOOK_E2E_EINVOICE_FULL") ) {
                taytaKaikki();
            } else {
                QTableView* rivit = dlg_->findChild<QTableView*>("rivitView");
                QAbstractItemModel* m = rivit ? rivit->model() : nullptr;
                if( m && m->rowCount() > 0 ) {
                    m->setData(m->index(0, 3), 100.0, Qt::EditRole);
                    m->setData(m->index(0, 0), QStringLiteral("Kirjanpitopalvelu E2E"), Qt::EditRole);
                }
            }
            QTimer::singleShot(2000, this, [this] {
                if( !dlg_ ) return;
                dlg_->grab().save("einvoice_send_dialog.png");
                QPushButton* valmis = dlg_->findChild<QPushButton*>("valmisNappi");
                kirjaa(QString("SEND click valmis enabled=%1 text=%2").arg(valmis && valmis->isEnabled()).arg(valmis ? valmis->text() : QString()));
                connect(kp(), &Kirjanpito::onni, this, [this](const QString& t) { kirjaa("SEND onni " + t); });
                // Lähtevän laskun numero ja viite talteen vertailua varten
                connect(dlg_->testiTosite(), &Tosite::laskuTallennettu, this, [this](const QVariantMap& tallennettu) {
                    const QVariantMap l = tallennettu.value("lasku").toMap();
                    lahetettyNumero_ = l.value("numero").toString();
                    lahetettyViite_ = l.value("viite").toString().isEmpty() ? tallennettu.value("viite").toString() : l.value("viite").toString();
                    kirjaa(QString("SEND saved numero=%1 viite=%2").arg(lahetettyNumero_, lahetettyViite_));
                    kirjaa(QString("SEND saved lisatiedot=[%1] liita=%2 keys=%3")
                           .arg(l.value("lisatiedot").toString(),
                                QString::fromUtf8(QJsonDocument::fromVariant(tallennettu.value("liita")).toJson(QJsonDocument::Compact)),
                                QStringList(l.keys()).join(',')));
                    // Odotetut arvot talteen: vastaanoton voi ajaa myöhemmin erikseen
                    // (AUTOBOOK_E2E_EINVOICE_RECV_ONLY), kun lasku on ehtinyt perille
                    QVariantMap talteen = odotettu_;
                    talteen.insert("_numero", lahetettyNumero_);
                    talteen.insert("_viite", lahetettyViite_);
                    if( !postiin().isEmpty() && dlg_ ) {
                        // Sama PDF kuin sähköpostin liite: tilinumeron tarkistus
                        LaskunTulostaja tulostaja(kp());
                        QFile pdf("mail_invoice.pdf");
                        if( pdf.open(QIODevice::WriteOnly | QIODevice::Truncate) )
                            pdf.write(tulostaja.pdf(*dlg_->testiTosite()));
                        kirjaa(QString("MAIL pdf saved bytes=%1").arg(pdf.size()));
                    }
                    QFile f(postiin().isEmpty() ? "einvoice_loop_expected.json" : "mail_loop_expected.json");
                    if( f.open(QIODevice::WriteOnly | QIODevice::Truncate))
                        f.write(QJsonDocument::fromVariant(talteen).toJson());
                });
                for( QPlainTextEdit* p : dlg_->findChildren<QPlainTextEdit*>("lisatietoEdit") )
                    kirjaa(QString("SEND before click lisatietoEdit=[%1] visible=%2 parent=%3")
                           .arg(p->toPlainText()).arg(p->isVisibleTo(dlg_))
                           .arg(p->parentWidget() ? p->parentWidget()->objectName() : QString()));
                // Painike on poissa käytöstä, kunnes liitteet on liitetty
                auto painaKunValmis = std::make_shared<std::function<void(int)>>();
                *painaKunValmis = [this, valmis, painaKunValmis](int yritys) {
                    if( !dlg_ || !valmis ) return;
                    if( valmis->isEnabled() || yritys >= 60 ) {
                        kirjaa(QString("SEND click after %1 s enabled=%2").arg(yritys / 2.0).arg(valmis->isEnabled()));
                        valmis->click();
                        // click() tallentaa synkronisesti: tämä on palvelimelle lähtevä sisältö
                        if( dlg_ ) {
                            const QVariantMap lahteva = dlg_->testiTosite()->tallennettava();
                            kirjaa("SEND payload lasku keys=" + QStringList(lahteva.value("lasku").toMap().keys()).join(','));
                            kirjaa(QString("SEND payload lisatiedot=[%1] info=[%2] liita=%3")
                                   .arg(lahteva.value("lasku").toMap().value("lisatiedot").toString(),
                                        lahteva.value("info").toString(),
                                        QString::fromUtf8(QJsonDocument::fromVariant(lahteva.value("liita")).toJson(QJsonDocument::Compact))));
                        }
                        return;
                    }
                    QTimer::singleShot(500, this, [painaKunValmis, yritys] { (*painaKunValmis)(yritys + 1); });
                };
                (*painaKunValmis)(0);
                for( int s : {2000, 5000, 9000} )
                    QTimer::singleShot(s, this, [this] {
                        if( QMessageBox* mb = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()) ) {
                            kirjaa("SEND dialog: " + mb->text().simplified());
                            mb->grab().save("einvoice_send_msgbox.png");
                            if( QAbstractButton* k = mb->button(QMessageBox::Yes) ) k->click(); else mb->accept();
                        }
                    });
                QTimer::singleShot(20000, this, [this] {
                    kirjaa(QString("SEND dialog-open=%1").arg(dlg_ != nullptr && dlg_->isVisible()));
                    vastaanotto();
                });
            });
        });
    }

    // Vaihe 5: saapunut verkkolasku -- haku, Saapuneet-lista, avaus
    void vastaanotto()
    {
        // Palvelimen nouto Maventasta heti, sitten asiakasohjelman haku
        PilviKysely* poll = new PilviKysely(kp()->pilvi(), KpKysely::POST,
                                            kp()->pilvi()->finvoiceOsoite() + "/incoming/" + kp()->asetukset()->ytunnus() + "/poll");
        poll->naytaPalvelinvirheet(false);
        connect(poll, &PilviKysely::vastaus, this, [this](QVariant* v) {
            kirjaa("RECV server poll " + QString::fromUtf8(QJsonDocument::fromVariant(v ? *v : QVariant()).toJson(QJsonDocument::Compact)).left(400));
            // Mitä palvelimen odottavien lista sisältää (sama kutsu kuin FinvoiceHaku)
            PilviKysely* lista = new PilviKysely(kp()->pilvi(), KpKysely::GET,
                                                 kp()->pilvi()->finvoiceOsoite() + "/invoices/" + kp()->asetukset()->ytunnus());
            lista->naytaPalvelinvirheet(false);
            connect(lista, &PilviKysely::vastaus, this, [this](QVariant* l) {
                kirjaa("RECV pending list " + QString::fromUtf8(QJsonDocument::fromVariant(l ? *l : QVariant()).toJson(QJsonDocument::Compact)).left(1500));
            });
            connect(lista, &KpKysely::virhe, this, [this](int k, const QString& t) { kirjaa(QString("RECV pending list ERROR %1 %2").arg(k).arg(t)); });
            lista->kysy();
            if( FinvoiceHaku::instanssi() ) { FinvoiceHaku::instanssi()->haeUudet(); kirjaa("RECV client fetch triggered"); }
        });
        connect(poll, &KpKysely::virhe, this, [this](int k, const QString& t) {
            kirjaa(QString("RECV server poll ERROR %1 %2").arg(k).arg(t));
            if( FinvoiceHaku::instanssi() ) FinvoiceHaku::instanssi()->haeUudet();
        });
        poll->kysy(QVariantMap());
        // Odotetaan juuri lähetettyä laskua (otsikko päättyy laskun numeroon),
        // tarkistetaan 15 s välein enintään AUTOBOOK_E2E_RECV_WAIT sekuntia
        const QDateTime takaraja = QDateTime::currentDateTime().addSecs(qMax(45, qEnvironmentVariableIntValue("AUTOBOOK_E2E_RECV_WAIT")));
        auto tarkista = std::make_shared<std::function<void()>>();
        *tarkista = [this, takaraja, tarkista] {
            const QDate tanaan = QDate::currentDate();
            KpKysely* k = kpk("/tositteet");
            k->lisaaAttribuutti("alkupvm", tanaan.addDays(-30));
            k->lisaaAttribuutti("loppupvm", tanaan.addDays(30));
            k->lisaaAttribuutti("saapuneet", QString());
            connect(k, &KpKysely::vastaus, this, [this, takaraja, tarkista](QVariant* v) {
                const QVariantList l = v->toList();
                int id = 0;
                for( const QVariant& r : l ) {
                    const QVariantMap rm = r.toMap();
                    if( lahetettyNumero_.isEmpty() || rm.value("otsikko").toString().endsWith(" " + lahetettyNumero_) )
                        id = qMax(id, rm.value("id").toInt());
                }
                if( !id && QDateTime::currentDateTime() < takaraja ) {
                    QTimer::singleShot(15000, this, [tarkista] { (*tarkista)(); });
                    return;
                }
                kirjaa(QString("RECV arrived-list count=%1 match=%2 numero=%3").arg(l.count()).arg(id).arg(lahetettyNumero_));
                if( !id ) {
                    // Missä haettu lasku on? Luonnokset ja kaikki tämän päivän tositteet
                    for( const QString& suodin : {QString("luonnos"), QString()} ) {
                        KpKysely* q = kpk("/tositteet");
                        q->lisaaAttribuutti("alkupvm", QDate::currentDate().addDays(-30));
                        q->lisaaAttribuutti("loppupvm", QDate::currentDate().addDays(30));
                        if( !suodin.isEmpty() ) q->lisaaAttribuutti(suodin, QString());
                        connect(q, &KpKysely::vastaus, this, [this, suodin](QVariant* w) {
                            QStringList r;
                            for( const QVariant& x : w->toList() ) { const QVariantMap m = x.toMap();
                                r << QString("%1/t%2/tila%3/%4/%5").arg(m.value("id").toInt()).arg(m.value("tyyppi").toInt()).arg(m.value("tila").toInt()).arg(m.value("otsikko").toString(), m.value("pvm").toString()); }
                            kirjaa("RECV list " + (suodin.isEmpty() ? QString("all") : suodin) + ": " + r.join(" ; "));
                        });
                        q->kysy();
                    }
                    // Puuttuva id listojen välissä: avataan suoraan
                    const int suora = qEnvironmentVariableIntValue("AUTOBOOK_E2E_RECV_ID");
                    if( suora > 0 ) { QTimer::singleShot(4000, this, [this, suora] { avaaSaapunut(suora); }); return; }
                    QTimer::singleShot(6000, this, [this] { kirjaa("RECV FAIL nothing-arrived"); kirjaa("DONE"); });
                    return;
                }
                avaaSaapunut(id);
            });
            k->kysy();
        };
        QTimer::singleShot(15000, this, [tarkista] { (*tarkista)(); });
    }

    void avaaSaapunut(int id)
    {
                KpKysely* t = kpk(QString("/tositteet/%1").arg(id));
                connect(t, &KpKysely::vastaus, this, [this, id](QVariant* d) {
                    const QVariantMap m = d->toMap();
                    kirjaa("RECV voucher " + QString::fromUtf8(QJsonDocument::fromVariant(QVariantMap{
                        {"tyyppi", m.value("tyyppi")}, {"tila", m.value("tila")}, {"otsikko", m.value("otsikko")},
                        {"pvm", m.value("pvm")}, {"kumppani", m.value("kumppani")}, {"lasku", m.value("lasku")},
                        {"viennit", m.value("viennit")}, {"rivit", m.value("rivit")},
                        {"liitteet", m.value("liitteet")} }).toJson(QJsonDocument::Compact)).left(3000));
                    vertaaVastaanotettu(m);
                    // Kuten käyttäjä: tosite auki kirjausnäkymään
                    QMetaObject::invokeMethod(KitupiikkiIkkuna::instanssi__, "naytaTosite", Q_ARG(int, id), Q_ARG(QList<int>, QList<int>()), Q_ARG(KirjausSivu::Takaisinpaluu, KirjausSivu::PALATAAN_AINA));
                    QTimer::singleShot(8000, this, [this] {
                        KitupiikkiIkkuna::instanssi__->grab().save("einvoice_received.png");
                        kirjaa("RECV opened screenshot einvoice_received.png");
                        kirjaa("DONE");
                    });
                });
                connect(t, &KpKysely::virhe, this, [this](int koodi, const QString& selitys) { kirjaa(QString("RECV voucher ERROR %1 %2").arg(koodi).arg(selitys)); kirjaa("DONE"); });
                t->kysy();
    }

    // Suljettu kierros (AUTOBOOK_E2E_EINVOICE_FULL): lähtevälle laskulle kaikki
    // kentät erottuvilla arvoilla, jotta vastaanotetusta näkee, mikä katosi
    void taytaKaikki()
    {
        // Vain laskudialogin omat kentät: dialogin sisällä on piilotettuja
        // ikkunoita (esim. asiakasdialogi), joissa on samannimisiä kenttiä
        auto oma = [this](auto lista) -> decltype(lista.value(0)) {
            for( auto w : lista ) if( w->window() == dlg_ ) return w;
            return nullptr;
        };
        auto aseta = [this, oma](const char* nimi, const QString& arvo) {
            if( QLineEdit* e = oma(dlg_->findChildren<QLineEdit*>(nimi))) { e->setText(arvo); emit e->textEdited(arvo); e->editingFinished(); }
            else if( QPlainTextEdit* p = oma(dlg_->findChildren<QPlainTextEdit*>(nimi))) p->setPlainText(arvo);
            else kirjaa(QString("SEND FULL missing-field %1").arg(nimi));
            odotettu_.insert(nimi, arvo);
        };
        aseta("otsikkoEdit", "Otsikko LOOP-1");
        aseta("asViiteEdit", "ASV-LOOP-1");
        aseta("tilausnumeroEdit", "PO-LOOP-1");
        aseta("sopimusNumeroEdit", "SOP-LOOP-1");
        aseta("tilaajaEdit", "Tilaaja LOOP-1");
        aseta("myyjaEdit", "Myyjä LOOP-1");
        aseta("lisatietoEdit", "Lisätieto LOOP-1");
        if( KpDateEdit* d = dlg_->findChild<KpDateEdit*>("toimitusDate")) d->setDate(QDate::currentDate().addDays(-5));
        if( KpDateEdit* d = dlg_->findChild<KpDateEdit*>("tilausPvm")) d->setDate(QDate::currentDate().addDays(-9));
        if( QSpinBox* s = dlg_->findChild<QSpinBox*>("maksuaikaSpin")) s->setValue(21);
        if( QDoubleSpinBox* s = dlg_->findChild<QDoubleSpinBox*>("viivkorkoSpin")) s->setValue(9.5);
        odotettu_.insert("toimituspvm", QDate::currentDate().addDays(-5));
        odotettu_.insert("tilauspvm", QDate::currentDate().addDays(-9));
        odotettu_.insert("viivkorko", 9.5);

        // Neljä riviä eri verokannoilla; jokaisella nimike, yksikkö, kuvaus ja lisätieto
        // yks = UN/ECE-yksikkökoodi (näytetään ja lähetetään se), kuten käyttäjän valitsemana
        struct R { const char* nimi; const char* yks; double kpl; double hinta; int koodi; double alv; };
        const QDate pvm = QDate::currentDate();
        const QList<R> rivit = {
            {"Palvelu LOOP-1", "HUR", 2.0, 80.01, AlvKoodi::MYYNNIT_NETTO, yleinenAlv(pvm) / 100.0},
            {"Tuote LOOP-2",   "C62", 3.0, 10.02, AlvKoodi::MYYNNIT_NETTO, alennettuAlv(pvm) / 100.0},
            {"Lehti LOOP-3",   "KGM", 1.5, 20.03, AlvKoodi::MYYNNIT_NETTO, 10.0},
            {"Veroton LOOP-4", "MON", 1.0, 50.04, AlvKoodi::EIALV, 0.0},
        };
        TositeRivit* malli = dlg_->testiTosite()->rivit();
        while( malli->rowCount() > 0 ) malli->poistaRivi(0);
        QVariantList odRivit;
        int n = 1;
        for( const R& r : rivit ) {
            TositeRivi rivi;
            rivi.setNimike(r.nimi);
            // Kuten rivitaulukon muokkaus: laskutettava ja myyty määrä sekä yksikkökoodi
            rivi.setUNkoodi(r.yks);
            rivi.setLaskutetaanKpl(QString::number(r.kpl));
            rivi.setMyyntiKpl(r.kpl);
            rivi.setANetto(r.hinta);
            rivi.setAlvKoodi(r.koodi);
            rivi.setAlvProsentti(r.alv);
            rivi.setTili(kp()->asetukset()->luku(AsetusModel::OletusMyyntitili, 3000));
            rivi.setKuvaus(QString("Kuvaus LOOP-%1").arg(n));
            // Sähköpostikierros: verottoman rivin peruste näkyviin PDF:lle, jotta
            // tunnistus löytää alv-luokan
            const QString lisa = (!postiin().isEmpty() && r.koodi == AlvKoodi::EIALV)
                    ? QStringLiteral("Arvonlisäveroton koulutuspalvelu (AVL 39 §)")
                    : QString("Lisätieto LOOP-%1").arg(n);
            rivi.setLisatiedot(lisa);
            malli->lisaaRivi(rivi);
            odRivit << QVariantMap{{"nimi", r.nimi}, {"kpl", r.kpl}, {"hinta", r.hinta}, {"alv", r.alv}, {"yksikko", r.yks},
                                   {"kuvaus", QString("Kuvaus LOOP-%1").arg(n)}, {"lisatiedot", lisa}};
            n++;
        }
        odotettu_.insert("rivit", odRivit);

        // Liitteet: pieni PDF ja PNG
        QByteArray pdf;
        { QBuffer b(&pdf); b.open(QIODevice::WriteOnly); QPdfWriter w(&b); QPainter p(&w); p.drawText(200, 200, "Liite LOOP-1"); }
        QByteArray pdf2;
        { QBuffer b(&pdf2); b.open(QIODevice::WriteOnly); QPdfWriter w(&b); QPainter p(&w); p.drawText(200, 200, "Liite LOOP-2"); }
        // Sama tapa kuin laskudialogin Lisää-painike (lisaaHeti): pelkkä lisaa()
        // ei tallenna liitettä laskulle, joten se ei lähtisi verkkolaskulla.
        // Verkkolaskun liitteiden on oltava PDF (PNG estää lähetyksen ilmoituksella).
        // Sähköpostikierroksella laskun PDF on viestin ainoa liite
        if( postiin().isEmpty() ) {
            dlg_->testiTosite()->liitteet()->lisaaHeti(pdf, "liite-loop.pdf");
            dlg_->testiTosite()->liitteet()->lisaaHeti(pdf2, "liite-loop-2.pdf");
            odotettu_.insert("liitteet", QStringList{"liite-loop.pdf", "liite-loop-2.pdf"});
        }
        kirjaa(QString("SEND FULL filled rows=%1").arg(malli->rowCount()));
    }

    // Vastaanotetun tositteen vertailu lähetettyyn (kenttä / odotettu / saatu)
    void vertaaVastaanotettu(const QVariantMap& m)
    {
        if( odotettu_.isEmpty()) return;
        int ok = 0, virhe = 0;
        QStringList raportti{"# Suljettu kierros: lähetetty → vastaanotettu", "", "| Kenttä | Lähetetty | Vastaanotettu | |", "|---|---|---|---|"};
        auto rivi = [&](const QString& kentta, const QString& od, const QString& saatu, bool sisaltaa) {
            const bool osuma = !od.isEmpty() && (sisaltaa ? saatu.contains(od) : saatu == od);
            osuma ? ok++ : virhe++;
            raportti << QString("| %1 | %2 | %3 | %4 |").arg(kentta, od, QString(saatu).replace('\n', ' ').left(160), osuma ? "✅" : "❌");
        };
        const QVariantMap lasku = m.value("lasku").toMap();
        QStringList selitteet;
        for( const QVariant& v : m.value("viennit").toList()) selitteet << v.toMap().value("selite").toString();
        const QString kaikkiSelitteet = selitteet.join(" | ");
        const QString kaikkiTekstit = lasku.value("lisatiedot").toString() + " | " + m.value("otsikko").toString() + " | " + kaikkiSelitteet;

        rivi("Laskun numero", lahetettyNumero_, lasku.value("numero").toString(), false);
        rivi("Otsikko", odotettu_.value("otsikkoEdit").toString(), kaikkiTekstit, true);
        rivi("Asiakkaan viite → ostajan viite", odotettu_.value("asViiteEdit").toString(), lasku.value("asviite").toString(), false);
        rivi("Tilausnumero", odotettu_.value("tilausnumeroEdit").toString(), lasku.value("tilausnumero").toString(), false);
        rivi("Sopimusnumero", odotettu_.value("sopimusNumeroEdit").toString(), lasku.value("sopimusnumero").toString(), false);
        rivi("Tilaaja", odotettu_.value("tilaajaEdit").toString(), lasku.value("tilaaja").toString(), false);
        rivi("Myyjän yhteyshenkilö", odotettu_.value("myyjaEdit").toString(), lasku.value("myyja").toString(), false);
        rivi("Tilauspäivä", odotettu_.value("tilauspvm").toDate().toString(Qt::ISODate), lasku.value("tilauspvm").toString(), false);
        rivi("Lisätiedot", odotettu_.value("lisatietoEdit").toString(), lasku.value("lisatiedot").toString(), true);
        rivi("Toimituspäivä", odotettu_.value("toimituspvm").toDate().toString(Qt::ISODate), lasku.value("toimituspvm").toString(), false);
        rivi("Viivästyskorko", QString::number(odotettu_.value("viivkorko").toDouble()), QString::number(lasku.value("viivkorko").toDouble()), false);
        rivi("Viite", lahetettyViite_, lasku.value("viite").toString().isEmpty() ? m.value("viite").toString() : lasku.value("viite").toString(), false);
        for( const QVariant& r : odotettu_.value("rivit").toList()) {
            const QVariantMap rm = r.toMap();
            rivi("Rivin nimike", rm.value("nimi").toString(), kaikkiSelitteet, true);
            rivi("Rivin kuvaus", rm.value("kuvaus").toString(), kaikkiSelitteet, true);
            rivi("Rivin lisätieto", rm.value("lisatiedot").toString(), kaikkiSelitteet, true);
        }
        // Summat verokannoittain: odotettu netto = kpl × hinta
        for( const QVariant& r : odotettu_.value("rivit").toList()) {
            const QVariantMap rm = r.toMap();
            const Euro netto = Euro::fromDouble(rm.value("kpl").toDouble() * rm.value("hinta").toDouble());
            Euro saatu;
            for( const QVariant& v : m.value("viennit").toList()) {
                const QVariantMap vm = v.toMap();
                const int koodi = vm.value("alvkoodi").toInt();
                if( (koodi == AlvKoodi::OSTOT_NETTO || koodi == AlvKoodi::EIALV) && vm.value("tili").toInt() != kp()->asetukset()->luku("Ostovelkatili", 2960) &&
                    qAbs(vm.value("alvprosentti").toDouble() - rm.value("alv").toDouble()) < 0.01 )
                    saatu += Euro::fromVariant(vm.value("debet")) - Euro::fromVariant(vm.value("kredit"));
            }
            rivi(QString("Netto %1 %").arg(rm.value("alv").toDouble()), netto.display(), saatu.display(), false);
        }
        QStringList liitteet;
        for( const QVariant& l : m.value("liitteet").toList()) liitteet << l.toMap().value("nimi").toString();
        // Maventa sallii nimissä vain A-Z, 0-9, . ja _ : liite-loop.pdf -> liite_loop.pdf
        for( const QString& l : odotettu_.value("liitteet").toStringList())
            rivi("Liite", QString(l).replace('-', '_'), liitteet.join(", "), true);

        raportti.insert(1, QString("**%1 kunnossa, %2 puuttuu tai eroaa**").arg(ok).arg(virhe));
        QFile f("einvoice_loop_report.md");
        if( f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(raportti.join("\n").toUtf8());
        kirjaa(QString("LOOP report ok=%1 fail=%2 file=%3").arg(ok).arg(virhe).arg(QFileInfo(f).absoluteFilePath()));
    }

    QPointer<KantaLaskuDialogi> dlg_;
    QVariantMap asiakas_;
    QVariantMap odotettu_;
    QString lahetettyNumero_;
    QString lahetettyViite_;
    bool poistettu_ = false;

    bool klikkaa(const char* lahde, const QString& vaihe)
    {
        const QString teksti = QCoreApplication::translate("VerkkolaskuMaaritys", lahde);
        for( QPushButton* b : KitupiikkiIkkuna::instanssi__->findChildren<QPushButton*>() )
            if( b->isVisible() && b->text() == teksti ) {
                kirjaa(QString("%1 click enabled=%2").arg(vaihe).arg(b->isEnabled()));
                b->click();
                // Mahdollinen vahvistuskysely hyväksytään
                QTimer::singleShot(1500, this, [this, vaihe] {
                    if( QMessageBox* mb = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()) ) {
                        kirjaa(vaihe + " dialog: " + mb->text());
                        if( QAbstractButton* k = mb->button(QMessageBox::Yes) ) k->click(); else mb->accept();
                    }
                });
                return true;
            }
        kirjaa(vaihe + " no-button");
        return false;
    }

    void kayttoliittyma()
    {
        QMetaObject::invokeMethod(KitupiikkiIkkuna::instanssi__, "ktpKasky", Q_ARG(QString, QStringLiteral("maaritys/verkkolasku")));
        // Kuten käyttäjä: Asetusten listasta klikataan Verkkolasku
        QTimer::singleShot(1500, this, [] {
            const QString nimi = QCoreApplication::translate("MaaritysSivu", "Verkkolasku");
            for( QListWidget* lista : KitupiikkiIkkuna::instanssi__->findChildren<QListWidget*>() ) {
                if( !lista->isVisible() ) continue;
                const auto osumat = lista->findItems(nimi, Qt::MatchExactly);
                if( !osumat.isEmpty() ) { lista->setCurrentItem(osumat.first()); break; }
            }
        });
        // Avautuuko "Asetuksia on muutettu" -kysely, vaikka mitään ei muutettu?
        QTimer::singleShot(3000, this, [this] {
            if( QMessageBox* mb = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()) ) {
                kirjaa("UI_UNSAVED_PROMPT " + mb->text());
                if( QAbstractButton* kylla = mb->button(QMessageBox::Yes) ) kylla->click();
            }
        });
        QTimer::singleShot(6000, this, [this] {
            KitupiikkiIkkuna::instanssi__->grab().save("einvoice_ui_1.png");
            kirjaa("UI_OPEN " + sivunTekstit());
            const QString teksti = QCoreApplication::translate("VerkkolaskuMaaritys", "Tarkista");
            QPushButton* nappi = nullptr;
            for( QPushButton* b : KitupiikkiIkkuna::instanssi__->findChildren<QPushButton*>() )
                if( b->isVisible() && b->text() == teksti ) { nappi = b; break; }
            if( !nappi ) {
                kirjaa("UI_CHECK no-button (already active?)");
                // Jo käytössä: suoraan lähetykseen, ei tarkistusta (se palauttaisi tilan)
                if( qEnvironmentVariableIsSet("AUTOBOOK_E2E_EINVOICE_SEND") ) luoAsiakas(); else onboarding();
                return;
            }
            kirjaa(QString("UI_CHECK click enabled=%1").arg(nappi->isEnabled()));
            nappi->click();
            QTimer::singleShot(8000, this, [this] {
                KitupiikkiIkkuna::instanssi__->grab().save("einvoice_ui_2.png");
                kirjaa("UI_AFTER_CHECK " + sivunTekstit());
                // Liitä Maventa-tili: allekirjoittajan sähköposti + painike
                for( QLineEdit* e : KitupiikkiIkkuna::instanssi__->findChildren<QLineEdit*>() )
                    if( e->isVisible() && e->text().isEmpty() && [e]{ for(QWidget* w = e->parentWidget(); w; w = w->parentWidget()) if(QString(w->metaObject()->className()) == "VerkkolaskuMaaritys") return true; return false; }() ) { e->setText(QStringLiteral("test-user@example.com")); break; }
                if( !klikkaa("Liitä Maventa-tili", "UI_LINK") ) { onboarding(); return; }
                QTimer::singleShot(12000, this, [this] {
                    KitupiikkiIkkuna::instanssi__->grab().save("einvoice_ui_3.png");
                    kirjaa("UI_AFTER_LINK " + sivunTekstit());
                    klikkaa("Päivitä tila", "UI_REFRESH");
                    QTimer::singleShot(10000, this, [this] {
                        KitupiikkiIkkuna::instanssi__->grab().save("einvoice_ui_4.png");
                        kirjaa("UI_AFTER_REFRESH " + sivunTekstit());
                        if( qEnvironmentVariableIsSet("AUTOBOOK_E2E_EINVOICE_SEND") ) luoAsiakas();
                        else onboarding();
                    });
                });
            });
        });
    }

    QString osoite(const QString& toiminto = QString()) const
    {
        QString o = QString("%1/onboarding/%2").arg(kp()->pilvi()->finvoiceOsoite()).arg(cloudId_);
        if( !toiminto.isEmpty() ) o += "/" + toiminto;
        return o;
    }

    void pyynto(const QString& nimi, KpKysely::Metodi metodi, const QString& url, const QMap<QString,QString>& attr,
                const QVariant& data, std::function<void()> jatko)
    {
        PilviKysely* pk = new PilviKysely(kp()->pilvi(), metodi, url);
        pk->naytaPalvelinvirheet(false);
        for( auto it = attr.constBegin(); it != attr.constEnd(); ++it ) pk->lisaaAttribuutti(it.key(), it.value());
        connect(pk, &PilviKysely::vastaus, this, [this, nimi, jatko](QVariant* v) {
            kirjaa(nimi + " OK " + QString::fromUtf8(QJsonDocument::fromVariant(v ? *v : QVariant()).toJson(QJsonDocument::Compact)).left(1500));
            jatko();
        });
        connect(pk, &KpKysely::virhe, this, [this, nimi, jatko](int koodi, const QString& selitys, QVariant vastaus) {
            kirjaa(QString("%1 ERROR %2 %3 ").arg(nimi).arg(koodi).arg(selitys) +
                   QString::fromUtf8(QJsonDocument::fromVariant(vastaus).toJson(QJsonDocument::Compact)).left(1500));
            jatko();
        });
        if( data.isValid() ) pk->kysy(data); else pk->kysy();
    }

    void onboarding()
    {
        pyynto("ONBOARDING_GET", KpKysely::GET, osoite(), {}, QVariant(), [this] {
            pyynto("ONBOARDING_CHECK", KpKysely::POST, osoite("check"), {}, QVariantMap(), [this] {
                pyynto("LOOKUP", KpKysely::GET, kp()->pilvi()->finvoiceOsoite() + "/lookup",
                       {{"mybid", kp()->asetukset()->ytunnus()}, {"bid", QStringLiteral("3655135-7")}}, QVariant(), [this] {
                    kirjaa("DONE");
                });
            });
        });
    }

    void kirjaa(const QString& rivi) const
    {
        QFile file(QStringLiteral("einvoice_e2e.txt"));
        if( file.open(QIODevice::Append | QIODevice::Text) )
            file.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8() + " " + rivi.toUtf8() + "\n");
        if( rivi == QLatin1String("DONE") && valmis )
            QTimer::singleShot(0, kp(), valmis);
    }

    int cloudId_ = 0;
public:
    // Kokonaistesti: kutsutaan, kun ajo on päättynyt (DONE)
    std::function<void()> valmis;
    QString lahetettyNumero() const { return lahetettyNumero_; }
};

IntegrationTestController::IntegrationTestController(Kirjanpito* kirjanpito, KitupiikkiIkkuna* window)
    : QObject(window), kirjanpito_(kirjanpito), window_(window)
{
}

void IntegrationTestController::scheduleOpenFirstCloudIfNeeded(int delayMs)
{
    if( openFirstCloudScheduled_ || openFirstCloudAttempted_ || !IntegrationTestHooks::openFirstCloud() ) {
        return;
    }

    if( !kp() || !kp()->pilvi() ) {
        return;
    }

    if( kp()->yhteysModel() || kp()->pilvi()->pilvi().id() > 0 ) {
        return;
    }

    openFirstCloudScheduled_ = true;
    QTimer::singleShot(qMax(0, delayMs), this, [this]() {
        openFirstCloudScheduled_ = false;
        tryOpenFirstCloud();
    });
}

void IntegrationTestController::tryOpenFirstCloud()
{
    if( openFirstCloudAttempted_ || !IntegrationTestHooks::openFirstCloud() || !kp() || !kp()->pilvi() ) {
        return;
    }

    if( kp()->yhteysModel() || kp()->pilvi()->pilvi().id() > 0 ) {
        return;
    }

    PilviModel* pilvi = kp()->pilvi();
    const int rowCount = pilvi->rowCount();
    if( rowCount <= 0 ) {
        IntegrationTestLog::info("client open-first-cloud refresh list");
        pilvi->paivitaLista();
        scheduleOpenFirstCloudIfNeeded(700);
        return;
    }

    const QModelIndex firstIndex = pilvi->index(0, 0);
    const int cloudId = pilvi->data(firstIndex, PilviModel::IdRooli).toInt();
    if( cloudId <= 0 ) {
        IntegrationTestLog::warning("client open-first-cloud failed invalid-first-cloud-id");
        return;
    }

    openFirstCloudAttempted_ = true;
    IntegrationTestLog::info("client open-first-cloud id=", cloudId);
    pilvi->avaaPilvesta(cloudId);
}

void IntegrationTestController::attach()
{
    if( attached_ || !IntegrationTestHooks::mode() || !kirjanpito_ || !window_ ) {
        return;
    }

    attached_ = true;
    QObject::connect(kp()->pilvi(), &PilviModel::kirjauduttu, this, [this]() {
        handleLoginStateChanged();
    });
    QObject::connect(kirjanpito_, &Kirjanpito::tietokantaVaihtui, this, [this]() {
        handleDatabaseChanged();
    });
    // Käyttäjä on voinut kirjautua jo aloitusikkunassa (esim. Googlella)
    // ennen kuin tämä kytkeytyi: kirjauduttu-signaali on silloin jo mennyt
    if( kp()->pilvi() && kp()->pilvi()->kayttajaPilvessa() )
        QTimer::singleShot(300, this, [this]() { handleLoginStateChanged(); });

    scheduleOpenFirstCloudIfNeeded(400);

    const QString settingsLanguageScenarioPath = IntegrationTestHooks::settingsLanguageStressPath().trimmed();
    if( !settingsLanguageScheduled_ && !settingsLanguageScenarioPath.isEmpty() ) {
        settingsLanguageScheduled_ = true;
        auto* runner = new SettingsLanguageStressRunner(window_, settingsLanguageScenarioPath);
        // Odota, että kirjanpito on auki (kirjautuminen + pilven avaus), muuten
        // asetussivulla ei ole vielä kielivalintaa.
        auto odota = std::make_shared<std::function<void(int)>>();
        *odota = [runner, odota](int kierros) {
            const bool valmis = kp()->yhteysModel() && kp()->pilvi() && kp()->pilvi()->pilvi().id() > 0;
            if( valmis || kierros >= 60 ) {
                QTimer::singleShot(3000, runner, [runner]() { runner->start(); });
                return;
            }
            QTimer::singleShot(500, runner, [odota, kierros]() { (*odota)(kierros + 1); });
        };
        QTimer::singleShot(500, runner, [odota]() { (*odota)(0); });
    }

    if( !settingsSweepScheduled_ && IntegrationTestHooks::settingsSweepRequested() ) {
        settingsSweepScheduled_ = true;
        auto* runner = new SettingsSweepRunner(window_);
        QTimer::singleShot(600, runner, [runner]() {
            runner->start();
        });
    }

    if( !buttonScanScheduled_ && IntegrationTestHooks::buttonScanRequested() ) {
        buttonScanScheduled_ = true;
        auto* runner = new ClientButtonScanRunner(window_);
        QTimer::singleShot(700, runner, [runner]() {
            runner->start();
        });
    }
}

// AUTOBOOK_E2E_UITARKISTUS: saapuneiden listan rivikuvakkeet (sähköpostilasku @ /
// verkkolasku e) ja sähköpostilaskujen tositteiden huomautukset. Tulokset
// tiedostoon ui_check.txt, kuvakaappaus ui_check_kierto.png.
class UiTarkistusRunner : public QObject
{
public:
    explicit UiTarkistusRunner(KitupiikkiIkkuna* window) : QObject(window), window_(window) {}

    void start()
    {
        kirjaa(QStringLiteral("START book=%1").arg(kp()->pilvi()->pilvi().id()));
        const QIcon sahkoposti = kp()->tositeTyypit()->kuvake(TositeTyyppi::SAAPUNUTVERKKOLASKU, QVariantMap{{"lahde", "email"}});
        const QIcon verkkolasku = kp()->tositeTyypit()->kuvake(TositeTyyppi::SAAPUNUTVERKKOLASKU);
        KpKysely* k = kpk("/tositteet");
        k->lisaaAttribuutti("alkupvm", QDate::currentDate().addDays(-60));
        k->lisaaAttribuutti("loppupvm", QDate::currentDate().addDays(60));
        k->lisaaAttribuutti("saapuneet", QString());
        connect(k, &KpKysely::vastaus, this, [this, sahkoposti, verkkolasku](QVariant* v) {
            QList<int> tarkistettavat;
            for( const QVariant& r : v->toList() ) {
                const QVariantMap m = r.toMap();
                const int tyyppi = m.value("tyyppi").toInt();
                const QIcon ikoni = kp()->tositeTyypit()->kuvake(tyyppi, m);
                const QString nimi = ikoni.cacheKey() == sahkoposti.cacheKey() ? QStringLiteral("@")
                                   : ikoni.cacheKey() == verkkolasku.cacheKey() ? QStringLiteral("e") : QStringLiteral("other");
                kirjaa(QStringLiteral("ROW id=%1 tyyppi=%2 lahde=%3 icon=%4 otsikko=%5")
                       .arg(m.value("id").toInt()).arg(tyyppi).arg(m.value("lahde").toString(), nimi, m.value("otsikko").toString()));
                if( m.value("lahde").toString() == QLatin1String("email") )
                    tarkistettavat << m.value("id").toInt();
            }
            tarkistaHuomautukset(tarkistettavat);
        });
        connect(k, &KpKysely::virhe, this, [this](int koodi, const QString& t) { kirjaa(QStringLiteral("LIST ERROR %1 %2").arg(koodi).arg(t)); kirjaa("DONE"); });
        k->kysy();
    }

private:
    void tarkistaHuomautukset(QList<int> idt)
    {
        if( idt.isEmpty() ) {
            window_->valitseSivu(KitupiikkiIkkuna::KIERTOSIVU);
            QTimer::singleShot(4000, this, [this] {
                window_->grab().save(QStringLiteral("ui_check_kierto.png"));
                kirjaa(QStringLiteral("DONE"));
            });
            return;
        }
        const int id = idt.takeFirst();
        KpKysely* k = kpk(QString("/tositteet/%1").arg(id));
        connect(k, &KpKysely::vastaus, this, [this, id, idt](QVariant* v) {
            const QVariantMap m = v->toMap();
            kirjaa(QStringLiteral("NOTE id=%1 pvm=%2 laskupvm=%3 maventaid=%4 info=[%5]")
                   .arg(id).arg(m.value("pvm").toString(), m.value("laskupvm").toString(),
                                m.value("maventaid").toString().left(20),
                                m.value("info").toString().replace('\n', QLatin1String(" | "))));
            tarkistaHuomautukset(idt);
        });
        connect(k, &KpKysely::virhe, this, [this, id, idt](int koodi, const QString&) {
            kirjaa(QStringLiteral("NOTE id=%1 ERROR %2").arg(id).arg(koodi));
            tarkistaHuomautukset(idt);
        });
        k->kysy();
    }

    void kirjaa(const QString& rivi) const
    {
        QFile file(QStringLiteral("ui_check.txt"));
        if( file.open(QIODevice::Append | QIODevice::Text) )
            file.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8() + " " + rivi.toUtf8() + "\n");
        if( rivi == QLatin1String("DONE") && valmis )
            QTimer::singleShot(0, kp(), valmis);
    }

    KitupiikkiIkkuna* window_ = nullptr;
public:
    std::function<void()> valmis;
};

// AUTOBOOK_E2E_KAIKKI: kaikki jäljellä olevat tarkistukset yhdellä
// kirjautumisella (ei uudelleenkäynnistyksiä). Tulokset kokonaistesti.txt:
//  1. saapuneiden kuvakkeet ja huomautukset (10203)
//  2. AI-avustaja: rajapinta, ohjeet ensin, paneelin ohjekortti
//  3. hälytysasetukset GET/PUT/oletus (10208) ja siirron nollaus (10208)
//  4. liitteen tallennus kesken -> tallennus estetty (10208)
//  5. sähköpostilasku 10208 -> 10203 ja automaattinen nouto 2 min välein ilman käynnistystä
class Kokonaistesti : public QObject
{
public:
    Kokonaistesti(KitupiikkiIkkuna* window, int vastaanottaja, int myyja)
        : QObject(window), window_(window), vastaanottaja_(vastaanottaja), myyja_(myyja) {}

    void start()
    {
        kirjaa(QStringLiteral("START receiver=%1 seller=%2").arg(vastaanottaja_).arg(myyja_));
        vaihe1();
    }

private:
    void tulos(const QString& nimi, bool ok, const QString& tieto = QString())
    {
        kirjaa(QStringLiteral("%1 %2 %3").arg(ok ? "PASS" : "FAIL", nimi, tieto));
        ok ? onnistui_++ : epaonnistui_++;
    }

    void avaa(int pilvi, std::function<void()> jatka, int kierros = 0)
    {
        if( kierros == 0 && kp()->pilvi()->pilvi().id() != pilvi )
            kp()->pilvi()->avaaPilvesta(pilvi);
        if( (kp()->pilvi()->pilvi().id() == pilvi && kp()->yhteysModel()) || kierros > 80 ) {
            QTimer::singleShot(2500, this, jatka);
            return;
        }
        QTimer::singleShot(500, this, [this, pilvi, jatka, kierros] { avaa(pilvi, jatka, kierros + 1); });
    }

    // 1. Kuvakkeet ja huomautukset
    void vaihe1()
    {
        avaa(vastaanottaja_, [this] {
            auto* r = new UiTarkistusRunner(window_);
            r->valmis = [this] {
                QFile f(QStringLiteral("ui_check.txt"));
                f.open(QIODevice::ReadOnly | QIODevice::Text);
                const QString t = QString::fromUtf8(f.readAll());
                const bool emailAt = !t.contains(QStringLiteral("lahde=email icon=e")) && t.contains(QStringLiteral("lahde=email icon=@"));
                const bool verkkoE = t.contains(QStringLiteral("lahde= icon=e"));
                tulos(QStringLiteral("icons"), emailAt && verkkoE, QStringLiteral("email=@ %1, operator=e %2").arg(emailAt).arg(verkkoE));
                tulos(QStringLiteral("mail-note"), t.contains(QStringLiteral("请对照原件核对")) || t.contains(QStringLiteral("alkuperäistä liitettä")));
                tulos(QStringLiteral("review-issue-note"), t.contains(QStringLiteral("IBAN")));
                // Siirron nollauspainike varsinaisessa kirjanpidossa harmaana
                Tilinavaus sivu;
                sivu.nollaa();
                QPushButton* nappi = sivu.findChild<QPushButton*>(QStringLiteral("siirtoNollausNappi"));
                const bool harjoitus = kp()->asetukset()->onko("Harjoitus");
                tulos(QStringLiteral("reset-button-real-book"), nappi && !nappi->isHidden() && nappi->isEnabled() == harjoitus,
                      QStringLiteral("practice=%1 enabled=%2 tooltip=%3").arg(harjoitus).arg(nappi && nappi->isEnabled()).arg(nappi ? nappi->toolTip() : QString()));
                vaihe2();
            };
            QFile::remove(QStringLiteral("ui_check.txt"));
            r->start();
        });
    }

    // 2. AI-avustaja
    void vaihe2()
    {
        AiAvustaja* avustaja = window_->findChild<AiAvustaja*>();
        if( !avustaja ) { tulos(QStringLiteral("assistant"), false, QStringLiteral("not found")); vaihe3(); return; }
        QFile::remove(QStringLiteral("avustaja_testi.txt"));
        qputenv("AUTOBOOK_AVUSTAJA_TESTI", "1");
        avustaja->asetaKieli(QStringLiteral("zh"));
        avustaja->vaihda();
        odotaTiedosto(QStringLiteral("avustaja_testi.txt"), 0, [this, avustaja](const QString& t) {
            auto rivi = [&t](const QString& alku) {
                for( const QString& r : t.split('\n') ) if( r.startsWith(alku + ' ') ) return r.mid(alku.length() + 1);
                return QString();
            };
            tulos(QStringLiteral("assistant-api"), rivi("api").contains("searchDocs") && rivi("api").contains("docsAnswer"), rivi("api").left(200));
            tulos(QStringLiteral("assistant-validateToken"), rivi("validateToken").contains("\"ok\":true"));
            tulos(QStringLiteral("assistant-ask"), rivi("ask").contains("\"ok\":true"), rivi("ask").left(160));
            tulos(QStringLiteral("assistant-capture"), rivi("captureWindow").contains("\"ok\":true"));
            tulos(QStringLiteral("docs-search-hit"), rivi("searchDocs_jaksotus").contains("kirjaus/jaksotus"), rivi("searchDocs_jaksotus"));
            tulos(QStringLiteral("docs-search-offtopic-empty"), rivi("searchDocs_offtopic").contains("\"n\":0"), rivi("searchDocs_offtopic"));
            tulos(QStringLiteral("docs-answer"), rivi("docsAnswer_1").contains("\"ok\":true") && rivi("docsAnswer_1").contains("kirjaus/jaksotus"), rivi("docsAnswer_1").left(220));
            tulos(QStringLiteral("docs-answer-cached"), rivi("docsAnswer_2_cached").contains("\"cached\":true"), rivi("docsAnswer_2_cached"));
            tulos(QStringLiteral("docs-open-help"), rivi("openHelp").contains("\"ok\":true"));
            tulos(QStringLiteral("panel-docs-card"), rivi("panelDocsCard").contains("\"ok\":true") && rivi("panelDocsCard").contains("\"askButton\":true"), rivi("panelDocsCard"));
            // Ohjeikkuna kiinni, avustaja pois
            for( QWidget* w : QApplication::topLevelWidgets() )
                if( w->inherits("OhjeIkkuna") ) w->close();
            avustaja->lopeta();
            qunsetenv("AUTOBOOK_AVUSTAJA_TESTI");
            vaihe3();
        });
    }

    // 3. Hälytysasetukset ja siirron nollaus harjoituskirjanpidossa
    void vaihe3()
    {
        avaa(myyja_, [this] {
            const QString polku = QString("/settings/%1").arg(myyja_);
            KpKysely* g = kp()->pilvi()->loginKysely(polku);
            connect(g, &KpKysely::vastaus, this, [this, polku](QVariant* v) {
                const QVariantMap m = v->toMap();
                const int oletus = m.value("defaults").toMap().value("dailyMax").toInt();
                tulos(QStringLiteral("alarm-get"), m.contains("defaults") && m.contains("overridden") && oletus > 0,
                      QString::fromUtf8(QJsonDocument::fromVariant(m).toJson(QJsonDocument::Compact)).left(300));
                KpKysely* p = kp()->pilvi()->loginKysely(polku, KpKysely::PUT);
                connect(p, &KpKysely::vastaus, this, [this, polku, oletus](QVariant* v2) {
                    const QVariantMap m2 = v2->toMap();
                    tulos(QStringLiteral("alarm-put"), m2.value("dailyMax").toInt() == 321 && m2.value("overridden").toStringList().contains("dailyMax"),
                          QStringLiteral("dailyMax=%1").arg(m2.value("dailyMax").toString()));
                    KpKysely* virhe = kp()->pilvi()->loginKysely(polku, KpKysely::PUT);
                    connect(virhe, &KpKysely::vastaus, this, [this](QVariant*) { tulos(QStringLiteral("alarm-invalid-email-400"), false, "accepted"); });
                    connect(virhe, &KpKysely::virhe, this, [this, polku, oletus](int koodi, const QString& t) {
                        // KpKysely antaa HTTP 400:sta oman virhekoodinsa (302); tarkistetaan viesti
                        tulos(QStringLiteral("alarm-invalid-email-400"), t.contains("warningEmail"), QStringLiteral("%1 %2").arg(koodi).arg(t.left(120)));
                        KpKysely* n = kp()->pilvi()->loginKysely(polku, KpKysely::PUT);
                        connect(n, &KpKysely::vastaus, this, [this, oletus](QVariant* v3) {
                            const QVariantMap m3 = v3->toMap();
                            tulos(QStringLiteral("alarm-reset-default"), m3.value("dailyMax").toInt() == oletus && m3.value("overridden").toList().isEmpty(),
                                  QStringLiteral("dailyMax=%1 overridden=%2").arg(m3.value("dailyMax").toString()).arg(m3.value("overridden").toStringList().join(',')));
                            nollaus();
                        });
                        connect(n, &KpKysely::virhe, this, [this](int koodi, const QString& t) { tulos(QStringLiteral("alarm-reset-default"), false, QStringLiteral("%1 %2").arg(koodi).arg(t)); nollaus(); });
                        n->kysy(QVariantMap{{"dailyMax", QVariant()}, {"spikeFactor", QVariant()}, {"dailyFailures", QVariant()}, {"warningEmail", QVariant()}});
                    });
                    virhe->kysy(QVariantMap{{"warningEmail", QStringLiteral("ei-osoite")}});
                });
                connect(p, &KpKysely::virhe, this, [this](int koodi, const QString& t) { tulos(QStringLiteral("alarm-put"), false, QStringLiteral("%1 %2").arg(koodi).arg(t)); nollaus(); });
                p->kysy(QVariantMap{{"dailyMax", 321}});
            });
            connect(g, &KpKysely::virhe, this, [this](int koodi, const QString& t) { tulos(QStringLiteral("alarm-get"), false, QStringLiteral("%1 %2").arg(koodi).arg(t)); nollaus(); });
            g->kysy();
        });
    }

    void nollaus()
    {
        // Harjoituskirjanpidossa painike käytössä; nollaus palauttaa poistomäärät
        {
            Tilinavaus sivu;
            sivu.nollaa();
            QPushButton* nappi = sivu.findChild<QPushButton*>(QStringLiteral("siirtoNollausNappi"));
            tulos(QStringLiteral("reset-button-practice-book"), nappi && nappi->isEnabled(),
                  QStringLiteral("practice=%1").arg(kp()->asetukset()->onko("Harjoitus")));
        }
        KpKysely* r = kp()->pilvi()->loginKysely(QString("/clouds/%1/settings/opening-balance/reset").arg(myyja_), KpKysely::POST);
        connect(r, &KpKysely::vastaus, this, [this](QVariant* v) {
            const QVariantMap m = v->toMap();
            tulos(QStringLiteral("reset-practice"), m.value("status") == QLatin1String("reset") && m.contains("deletedVouchers"),
                  QString::fromUtf8(QJsonDocument::fromVariant(m).toJson(QJsonDocument::Compact)));
            // Tavalliset tositteet säilyvät: aiemmin lähetetyt laskut (100, 101) yhä listalla
            KpKysely* l = kpk("/tositteet");
            l->lisaaAttribuutti("alkupvm", QDate::currentDate().addDays(-60));
            l->lisaaAttribuutti("loppupvm", QDate::currentDate().addDays(60));
            connect(l, &KpKysely::vastaus, this, [this](QVariant* lv) {
                int laskuja = 0;
                for( const QVariant& x : lv->toList() ) if( x.toMap().value("tyyppi").toInt() == TositeTyyppi::MYYNTILASKU ) laskuja++;
                tulos(QStringLiteral("reset-keeps-vouchers"), laskuja >= 2, QStringLiteral("sales invoices=%1").arg(laskuja));
                vaihe4();
            });
            l->kysy();
        });
        connect(r, &KpKysely::virhe, this, [this](int koodi, const QString& t) { tulos(QStringLiteral("reset-practice"), false, QStringLiteral("%1 %2").arg(koodi).arg(t)); vaihe4(); });
        r->kysy(QVariantMap());
    }

    // 4. Liite kesken -> laskun tallennus estetty
    void vaihe4()
    {
        dlg_ = LaskuDialogiTehdas::myyntilasku();
        if( !dlg_ ) { tulos(QStringLiteral("attachment-blocks-save"), false, "no dialog"); vaihe5(); return; }
        QTimer::singleShot(3000, this, [this] {
            if( !dlg_ ) { vaihe5(); return; }
            // Iso PDF, jotta liittäminen kestää hetken
            QByteArray pdf;
            { QBuffer b(&pdf); b.open(QIODevice::WriteOnly); QPdfWriter w(&b); w.setResolution(300); QPainter p(&w);
              for( int s = 0; s < 40; s++ ) { for( int i = 0; i < 400; i++ ) p.drawText(50, 50 + i * 10, QStringLiteral("Liite %1-%2 ").arg(s).arg(i).repeated(8)); if( s < 39 ) w.newPage(); } }
            QPushButton* valmis = dlg_->findChild<QPushButton*>("valmisNappi");
            QPushButton* tallenna = dlg_->findChild<QPushButton*>("tallennaNappi");
            dlg_->testiTosite()->liitteet()->lisaaHeti(pdf, "iso-liite.pdf");
            const bool estetty = valmis && !valmis->isEnabled() && tallenna && !tallenna->isEnabled();
            kirjaa(QStringLiteral("INFO attachment bytes=%1 uploading=%2").arg(pdf.size()).arg(dlg_->testiTosite()->liitteet()->tallennetaanko()));
            odotaLiite(0, estetty);
        });
    }

    void odotaLiite(int kierros, bool estetty)
    {
        if( !dlg_ ) { vaihe5(); return; }
        if( dlg_->testiTosite()->liitteet()->tallennetaanko() && kierros < 120 ) {
            QTimer::singleShot(250, this, [this, kierros, estetty] { odotaLiite(kierros + 1, estetty); });
            return;
        }
        // Valmis-painike ei välttämättä ole käytössä (rivit puuttuvat), mutta luonnos on
        QPushButton* luonnos = dlg_->findChild<QPushButton*>("luonnosNappi");
        QPushButton* tallenna = dlg_->findChild<QPushButton*>("tallennaNappi");
        tulos(QStringLiteral("attachment-blocks-save"), estetty,
              QStringLiteral("blocked-during-upload=%1 after: draft=%2 save=%3 waited=%4ms")
                  .arg(estetty).arg(luonnos && luonnos->isEnabled()).arg(tallenna && tallenna->isEnabled()).arg(kierros * 250));
        dlg_->reject();
        vaihe5();
    }

    // 5. Sähköpostilasku ja automaattinen nouto ilman uudelleenkäynnistystä
    void vaihe5()
    {
        qputenv("AUTOBOOK_E2E_EINVOICE_SEND", "1");
        qputenv("AUTOBOOK_E2E_EINVOICE_FULL", "1");
        qputenv("AUTOBOOK_E2E_MAIL_TO", "test-alerts@example.com");
        qputenv("AUTOBOOK_E2E_RECV_WAIT", "45");
        qunsetenv("AUTOBOOK_E2E_EINVOICE_RECV_ONLY");
        auto* r = new EInvoiceRunner(window_, myyja_);
        r->valmis = [this, r] {
            numero_ = r->lahetettyNumero();
            tulos(QStringLiteral("mail-send"), !numero_.isEmpty(), QStringLiteral("numero=%1").arg(numero_));
            qunsetenv("AUTOBOOK_E2E_MAIL_TO");
            if( numero_.isEmpty() ) { loppu(); return; }
            avaa(vastaanottaja_, [this] { lahetetty_.start(); odotaSaapuminen(); });
        };
        r->start();
    }

    void odotaSaapuminen()
    {
        // Ei käsin haeUudet()-kutsua: FinvoiceHaku noutaa itse 2 min välein
        KpKysely* k = kpk("/tositteet");
        k->lisaaAttribuutti("alkupvm", QDate::currentDate().addDays(-60));
        k->lisaaAttribuutti("loppupvm", QDate::currentDate().addDays(60));
        k->lisaaAttribuutti("saapuneet", QString());
        connect(k, &KpKysely::vastaus, this, [this](QVariant* v) {
            for( const QVariant& x : v->toList() ) {
                const QVariantMap m = x.toMap();
                if( m.value("otsikko").toString().endsWith(" " + numero_) ) {
                    tulos(QStringLiteral("mail-auto-fetch"), m.value("lahde").toString() == QLatin1String("email"),
                          QStringLiteral("voucher=%1 after %2 s lahde=%3").arg(m.value("id").toInt()).arg(lahetetty_.elapsed() / 1000).arg(m.value("lahde").toString()));
                    loppu();
                    return;
                }
            }
            if( lahetetty_.elapsed() > 10 * 60 * 1000 ) {
                tulos(QStringLiteral("mail-auto-fetch"), false, QStringLiteral("not arrived in 10 min"));
                loppu();
                return;
            }
            QTimer::singleShot(20000, this, [this] { odotaSaapuminen(); });
        });
        k->kysy();
    }

    void loppu()
    {
        kirjaa(QStringLiteral("SUMMARY pass=%1 fail=%2").arg(onnistui_).arg(epaonnistui_));
        kirjaa(QStringLiteral("DONE"));
    }

    void odotaTiedosto(const QString& nimi, int kierros, std::function<void(const QString&)> jatka)
    {
        QFile f(nimi);
        if( f.open(QIODevice::ReadOnly | QIODevice::Text) ) {
            const QString t = QString::fromUtf8(f.readAll());
            if( t.contains(QStringLiteral("DONE")) ) { jatka(t); return; }
        }
        if( kierros > 600 ) { jatka(QString()); return; }
        QTimer::singleShot(500, this, [this, nimi, kierros, jatka] { odotaTiedosto(nimi, kierros + 1, jatka); });
    }

    void kirjaa(const QString& rivi) const
    {
        QFile file(QStringLiteral("kokonaistesti.txt"));
        if( file.open(QIODevice::Append | QIODevice::Text) )
            file.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8() + " " + rivi.toUtf8() + "\n");
    }

    KitupiikkiIkkuna* window_ = nullptr;
    int vastaanottaja_ = 0;
    int myyja_ = 0;
    int onnistui_ = 0;
    int epaonnistui_ = 0;
    QString numero_;
    QElapsedTimer lahetetty_;
    QPointer<KantaLaskuDialogi> dlg_;
};

// AUTOBOOK_E2E_LOOKUP=<y-tunnus>: verkkolaskuosoitteen haku (vain luku) samalla
// kutsulla kuin laskudialogi. AUTOBOOK_E2E_LOOKUP_PROD: kirja Maventan
// tuotantoympäristöön (MaventaTestiymparisto pois). Tulos lookup_e2e.txt.
class LookupRunner : public QObject
{
public:
    explicit LookupRunner(QObject* parent) : QObject(parent) {}

    void start()
    {
        kirjaa(QStringLiteral("START book=%1 name=%2 mybid=%3 test-env=%4")
               .arg(kp()->pilvi()->pilvi().id()).arg(kp()->asetukset()->nimi(), kp()->asetukset()->ytunnus())
               .arg(kp()->asetukset()->onko("MaventaTestiymparisto")));
        if( qEnvironmentVariableIsSet("AUTOBOOK_E2E_LOOKUP_PROD") && kp()->asetukset()->onko("MaventaTestiymparisto") ) {
            kp()->asetukset()->aseta("MaventaTestiymparisto", false);
            kirjaa(QStringLiteral("SET MaventaTestiymparisto=OFF now=%1").arg(kp()->asetukset()->onko("MaventaTestiymparisto")));
            QTimer::singleShot(3000, this, [this] { hae(); });
            return;
        }
        hae();
    }

private:
    void hae()
    {
        const QString bid = qEnvironmentVariable("AUTOBOOK_E2E_LOOKUP");
        PilviKysely* pk = new PilviKysely(kp()->pilvi(), KpKysely::GET, kp()->pilvi()->finvoiceOsoite() + "/lookup");
        pk->lisaaAttribuutti("mybid", kp()->asetukset()->ytunnus());
        pk->lisaaAttribuutti("bid", bid);
        connect(pk, &PilviKysely::vastaus, this, [this, bid](QVariant* data) {
            kirjaa(QStringLiteral("LOOKUP bid=%1 OK %2").arg(bid,
                   QString::fromUtf8(QJsonDocument::fromVariant(data ? *data : QVariant()).toJson(QJsonDocument::Compact))));
            onboarding();
        });
        connect(pk, &KpKysely::virhe, this, [this, bid](int koodi, const QString& selitys, QVariant vastaus) {
            kirjaa(QStringLiteral("LOOKUP bid=%1 ERROR %2 %3 %4").arg(bid).arg(koodi).arg(selitys,
                   QString::fromUtf8(QJsonDocument::fromVariant(vastaus).toJson(QJsonDocument::Compact)).left(500)));
            onboarding();
        });
        pk->kysy();
    }

    // AUTOBOOK_E2E_ONBOARDING: verkkolaskun tila (vain luku) raakana ja
    // asetussivun kuvakaappaus (verkkojen lista)
    void onboarding()
    {
        if( !qEnvironmentVariableIsSet("AUTOBOOK_E2E_ONBOARDING") ) { kirjaa(QStringLiteral("DONE")); return; }
        PilviKysely* pk = new PilviKysely(kp()->pilvi(), KpKysely::GET,
                                          QString("%1/onboarding/%2").arg(kp()->pilvi()->finvoiceOsoite()).arg(kp()->pilvi()->pilvi().id()));
        pk->naytaPalvelinvirheet(false);
        connect(pk, &PilviKysely::vastaus, this, [this](QVariant* data) {
            kirjaa(QStringLiteral("ONBOARDING OK %1").arg(
                   QString::fromUtf8(QJsonDocument::fromVariant(data ? *data : QVariant()).toJson(QJsonDocument::Compact))));
            sivu();
        });
        connect(pk, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant vastaus) {
            kirjaa(QStringLiteral("ONBOARDING ERROR %1 %2 %3").arg(koodi).arg(selitys,
                   QString::fromUtf8(QJsonDocument::fromVariant(vastaus).toJson(QJsonDocument::Compact))));
            sivu();
        });
        pk->kysy();
    }

    void sivu()
    {
        auto* maaritys = new VerkkolaskuMaaritys();
        maaritys->setAttribute(Qt::WA_DeleteOnClose);
        maaritys->resize(900, 900);
        maaritys->nollaa();
        maaritys->show();
        QTimer::singleShot(30000, this, [this, maaritys] {
            maaritys->grab().save(QStringLiteral("onboarding_page.png"));
            maaritys->close();
            kirjaa(QStringLiteral("DONE"));
        });
    }

    void kirjaa(const QString& rivi) const
    {
        QFile file(QStringLiteral("lookup_e2e.txt"));
        if( file.open(QIODevice::Append | QIODevice::Text) )
            file.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8() + " " + rivi.toUtf8() + "\n");
    }
};

void IntegrationTestController::handleLoginStateChanged()
{
    if( !lookupScheduled_ && qEnvironmentVariableIsSet("AUTOBOOK_E2E_LOOKUP") ) {
        lookupScheduled_ = true;
        auto* runner = new LookupRunner(window_);
        auto odota = std::make_shared<std::function<void(int)>>();
        *odota = [runner, odota](int kierros) {
            if( (kp()->yhteysModel() && kp()->pilvi()->pilvi().id() > 0) || kierros >= 60 ) {
                QTimer::singleShot(3000, runner, [runner]() { runner->start(); });
                return;
            }
            QTimer::singleShot(500, runner, [odota, kierros]() { (*odota)(kierros + 1); });
        };
        QTimer::singleShot(700, runner, [odota]() { (*odota)(0); });
    }

    if( !kokonaistestiScheduled_ && qEnvironmentVariableIsSet("AUTOBOOK_E2E_KAIKKI") ) {
        kokonaistestiScheduled_ = true;
        auto* runner = new Kokonaistesti(window_, 10203, 10208);
        auto odota = std::make_shared<std::function<void(int)>>();
        *odota = [runner, odota](int kierros) {
            if( (kp()->yhteysModel() && kp()->pilvi()->pilvi().id() > 0) || kierros >= 60 ) {
                QTimer::singleShot(3000, runner, [runner]() { runner->start(); });
                return;
            }
            QTimer::singleShot(500, runner, [odota, kierros]() { (*odota)(kierros + 1); });
        };
        QTimer::singleShot(700, runner, [odota]() { (*odota)(0); });
    }

    if( !uiTarkistusScheduled_ && qEnvironmentVariableIsSet("AUTOBOOK_E2E_UITARKISTUS") ) {
        uiTarkistusScheduled_ = true;
        auto* runner = new UiTarkistusRunner(window_);
        auto odota = std::make_shared<std::function<void(int)>>();
        *odota = [runner, odota](int kierros) {
            if( (kp()->yhteysModel() && kp()->pilvi()->pilvi().id() > 0) || kierros >= 60 ) {
                QTimer::singleShot(3000, runner, [runner]() { runner->start(); });
                return;
            }
            QTimer::singleShot(500, runner, [odota, kierros]() { (*odota)(kierros + 1); });
        };
        QTimer::singleShot(700, runner, [odota]() { (*odota)(0); });
    }

    scheduleOpenFirstCloudIfNeeded(300);

    if( !webCreateScheduled_ && IntegrationTestHooks::cloudCreateWebRequested() ) {
        webCreateScheduled_ = true;
        auto* runner = new WebCreateRunner(window_, IntegrationTestHooks::email().trimmed());
        auto odota = std::make_shared<std::function<void(int)>>();
        *odota = [runner, odota](int kierros) {
            const bool valmis = kp()->yhteysModel() && kp()->pilvi()->pilvi().id() > 0;
            if( valmis || kierros >= 40 ) {
                QTimer::singleShot(2000, runner, [runner]() { runner->start(); });
                return;
            }
            QTimer::singleShot(500, runner, [odota, kierros]() { (*odota)(kierros + 1); });
        };
        QTimer::singleShot(700, runner, [odota]() { (*odota)(0); });
    }

    if( !systemSwitchScheduled_ && !IntegrationTestHooks::systemSwitch().isEmpty() ) {
        systemSwitchScheduled_ = true;
        const QStringList nimet = IntegrationTestHooks::systemSwitch().split('|', Qt::SkipEmptyParts);
        QObject* runner = nullptr;
        std::function<void()> kaynnista;
        if( nimet.size() > 1 ) {
            auto* r = new SwitchStressRunner(window_, nimet, qMax(1, qEnvironmentVariableIntValue("AUTOBOOK_E2E_ROUNDS")));
            runner = r; kaynnista = [r] { r->start(); };
        } else {
            auto* r = new SystemSwitchRunner(window_, IntegrationTestHooks::systemSwitch());
            runner = r; kaynnista = [r] { r->start(); };
        }
        auto odota = std::make_shared<std::function<void(int)>>();
        *odota = [runner, odota, kaynnista](int kierros) {
            const bool valmis = kp()->yhteysModel() && kp()->pilvi()->pilvi().id() > 0;
            if( valmis || kierros >= 40 ) {
                QTimer::singleShot(2000, runner, kaynnista);
                return;
            }
            QTimer::singleShot(500, runner, [odota, kierros]() { (*odota)(kierros + 1); });
        };
        QTimer::singleShot(700, runner, [odota]() { (*odota)(0); });
    }

    if( !einvoiceScheduled_ && qEnvironmentVariableIntValue("AUTOBOOK_E2E_EINVOICE") > 0 ) {
        einvoiceScheduled_ = true;
        auto* runner = new EInvoiceRunner(window_, qEnvironmentVariableIntValue("AUTOBOOK_E2E_EINVOICE"));
        auto odota = std::make_shared<std::function<void(int)>>();
        *odota = [runner, odota](int kierros) {
            const bool valmis = kp()->yhteysModel() && kp()->pilvi()->pilvi().id() > 0;
            if( valmis || kierros >= 40 ) {
                QTimer::singleShot(2000, runner, [runner]() { runner->start(); });
                return;
            }
            QTimer::singleShot(500, runner, [odota, kierros]() { (*odota)(kierros + 1); });
        };
        QTimer::singleShot(700, runner, [odota]() { (*odota)(0); });
    }

    if( !localCreateScheduled_ && IntegrationTestHooks::localCreateFullRequested() ) {
        localCreateScheduled_ = true;
        auto* runner = new LocalCreateRunner(window_);
        // Kuten pilvivelholla: odotetaan kirjautumisen jälkeinen avaus loppuun
        auto odota = std::make_shared<std::function<void(int)>>();
        *odota = [runner, odota](int kierros) {
            const bool valmis = kp()->yhteysModel() && kp()->pilvi()->pilvi().id() > 0;
            if( valmis || kierros >= 40 ) {
                QTimer::singleShot(2000, runner, [runner]() { runner->start(); });
                return;
            }
            QTimer::singleShot(500, runner, [odota, kierros]() { (*odota)(kierros + 1); });
        };
        QTimer::singleShot(700, runner, [odota]() { (*odota)(0); });
    }

    if( cloudCreateWizardScheduled_ || !IntegrationTestHooks::cloudCreateWizardRequested() ) {
        return;
    }

    const QString existingEmail = !IntegrationTestHooks::cloudCreateExistingEmail().trimmed().isEmpty()
            ? IntegrationTestHooks::cloudCreateExistingEmail().trimmed()
            : IntegrationTestHooks::email().trimmed();
    if( existingEmail.isEmpty() ) {
        IntegrationTestLog::warning("client cloud-create wizard skipped missing existing email");
        return;
    }

    cloudCreateWizardScheduled_ = true;
    const QString missingEmail = IntegrationTestHooks::cloudCreateMissingEmail().trimmed();
    auto* runner = new CloudCreateWizardRunner(window_, existingEmail, missingEmail);
    // Odotetaan, että kirjautumisen jälkeinen kirjanpidon avaus on valmis:
    // kirjanpidon vaihto sulkee kaikki dialogit (KitupiikkiIkkuna::suljeIkkunat),
    // myös kesken olevan velhon.
    auto odota = std::make_shared<std::function<void(int)>>();
    *odota = [runner, odota](int kierros) {
        const bool valmis = kp()->yhteysModel() && kp()->pilvi()->pilvi().id() > 0;
        if( valmis || kierros >= 40 ) {
            QTimer::singleShot(2000, runner, [runner]() { runner->start(); });
            return;
        }
        QTimer::singleShot(500, runner, [odota, kierros]() { (*odota)(kierros + 1); });
    };
    QTimer::singleShot(700, runner, [odota]() { (*odota)(0); });
}

void IntegrationTestController::handleDatabaseChanged()
{
    if( !kirjanpito_->yhteysModel() ) {
        scheduleOpenFirstCloudIfNeeded(300);
        return;
    }

    if( IntegrationTestHooks::debugUi() ) {
        IntegrationTestLog::info("ui debug db changed currentCloud=", kp()->pilvi()->pilvi().id(),
                                 "targetSwitch=", IntegrationTestHooks::switchCloudId(),
                                 "uiButtons=", IntegrationTestHooks::uiButtons());
    }

    if( !switchScheduled_ ) {
        const int targetCloudId = IntegrationTestHooks::switchCloudId();
        const int currentCloudId = kp()->pilvi()->pilvi().id();
        if( targetCloudId > 0 && currentCloudId > 0 && currentCloudId != targetCloudId ) {
            switchScheduled_ = true;
            IntegrationTestLog::info("switch cloud request from=", currentCloudId, "to=", targetCloudId);
            IntegrationTestLog::info("ui switch request target=", targetCloudId);
            QTimer::singleShot(0, window_, [this, targetCloudId]() {
                if( window_->integrationUiAutomation() ) {
                    window_->integrationUiAutomation()->switchCloudFromHome(targetCloudId);
                }
            });
        }
    }

    if( !uiButtonsScheduled_ && IntegrationTestHooks::uiButtons() ) {
        const int targetCloudId = IntegrationTestHooks::switchCloudId();
        const int currentCloudId = kp()->pilvi()->pilvi().id();
        if( currentCloudId > 0 && (targetCloudId <= 0 || currentCloudId == targetCloudId) ) {
            uiButtonsScheduled_ = true;
            if( IntegrationTestHooks::debugUi() ) {
                IntegrationTestLog::info("ui debug toolbar sequence scheduled currentCloud=", currentCloudId,
                                         "targetSwitch=", targetCloudId);
            }
            QTimer::singleShot(600, window_, [this]() {
                if( window_->integrationUiAutomation() ) {
                    window_->integrationUiAutomation()->runUiButtonSequence();
                }
            });
        } else if( IntegrationTestHooks::debugUi() ) {
            IntegrationTestLog::info("ui debug toolbar sequence waiting currentCloud=", currentCloudId,
                                     "targetSwitch=", targetCloudId);
        }
    }

    if( !tositeScheduled_ ) {
        const int tositeId = IntegrationTestHooks::openTositeId();
        if( tositeId > 0 ) {
            tositeScheduled_ = true;
            QTimer::singleShot(0, window_, [this, tositeId]() {
                IntegrationTestLog::info("client open tosite request id=", tositeId);
                QMetaObject::invokeMethod(
                    window_,
                    "naytaTosite",
                    Qt::QueuedConnection,
                    Q_ARG(int, tositeId)
                );
            });
        }
    }

    if( !statementScheduled_ ) {
        const QString statementDate = IntegrationTestHooks::openStatementDate().trimmed();
        if( !statementDate.isEmpty() ) {
            const QDate paattyy = QDate::fromString(statementDate, Qt::ISODate);
            if( !paattyy.isValid() ) {
                IntegrationTestLog::warning("client statement date invalid", statementDate);
            } else {
                const Tilikausi tilikausi = kp()->tilikaudet()->tilikausiPaivalle(paattyy);
                if( !tilikausi.alkaa().isValid() ) {
                    IntegrationTestLog::warning("client statement period missing for date=", statementDate);
                } else {
                    statementScheduled_ = true;
                    QTimer::singleShot(250, window_, [statementDate, tilikausi]() {
                        IntegrationTestLog::info("client open statement pdf request date=", statementDate);
                        NaytinIkkuna::naytaLiite(0, QString("TP_%1").arg(statementDate));
                        IntegrationTestLog::info("client open statement text request date=", statementDate);
                        TilinpaatosEditori *editori = new TilinpaatosEditori(tilikausi);
                        editori->show();
                    });
                }
            }
        }
    }

    if( !payrollScheduled_ ) {
        const QString scenarioPath = IntegrationTestHooks::payrollStressPath().trimmed();
        if( !scenarioPath.isEmpty() ) {
            payrollScheduled_ = true;
            auto* runner = new PayrollStressRunner(window_, scenarioPath);
            QTimer::singleShot(500, runner, [runner]() {
                runner->start();
            });
        }
    }

    if( !systemImportScheduled_ ) {
        const QString payloadPath = IntegrationTestHooks::systemImportPayloadPath().trimmed();
        if( !payloadPath.isEmpty() ) {
            systemImportScheduled_ = true;
            auto* runner = new SystemImportRunner(window_, payloadPath);
            QTimer::singleShot(500, runner, [runner]() {
                runner->start();
            });
        }
    }

    if( !purchaseInvoiceScheduled_ ) {
        const QString scenarioPath = IntegrationTestHooks::purchaseInvoiceStressPath().trimmed();
        if( !scenarioPath.isEmpty() ) {
            purchaseInvoiceScheduled_ = true;
            auto* runner = new PurchaseInvoiceStressRunner(window_, scenarioPath);
            QTimer::singleShot(500, runner, [runner]() {
                runner->start();
            });
        }
    }

    if( !salesInvoiceScheduled_ ) {
        const QString scenarioPath = IntegrationTestHooks::salesInvoiceStressPath().trimmed();
        if( !scenarioPath.isEmpty() ) {
            salesInvoiceScheduled_ = true;
            auto* runner = new SalesInvoiceStressRunner(window_, scenarioPath);
            QTimer::singleShot(500, runner, [runner]() {
                runner->start();
            });
        }
    }

    if( !vatReportingScheduled_ ) {
        const QString scenarioPath = IntegrationTestHooks::vatStressPath().trimmed();
        if( !scenarioPath.isEmpty() ) {
            vatReportingScheduled_ = true;
            auto* runner = new VatReportingStressRunner(window_, scenarioPath);
            QTimer::singleShot(500, runner, [runner]() {
                runner->start();
            });
        }
    }

    if( !uiCheckScheduled_ && !IntegrationTestHooks::uiCheck().isEmpty() ) {
        uiCheckScheduled_ = true;
        auto* runner = new UiCheckRunner(window_, IntegrationTestHooks::uiCheck());
        QTimer::singleShot(2500, runner, [runner]() {
            runner->start();
        });
    }

    if( !vatCorrectionScheduled_ && !IntegrationTestHooks::vatCorrectionPeriod().isEmpty() ) {
        vatCorrectionScheduled_ = true;
        auto* runner = new VatCorrectionRunner(window_, IntegrationTestHooks::vatCorrectionPeriod());
        QTimer::singleShot(1500, runner, [runner]() {
            runner->start();
        });
    }

    if( !permissionsScheduled_ && IntegrationTestHooks::permissionsRequested() ) {
        permissionsScheduled_ = true;
        auto* runner = new PermissionsRunner(window_);
        QTimer::singleShot(800, runner, [runner]() {
            runner->start();
        });
    }
}
