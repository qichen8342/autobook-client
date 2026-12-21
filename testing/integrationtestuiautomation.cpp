#include "integrationtestuiautomation.h"

#include <QAbstractItemView>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QItemSelectionModel>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QSaveFile>
#include <QScreen>
#include <QStackedWidget>
#include <QTimer>
#include <QToolBar>
#include <QVariantMap>
#include <functional>
#include <memory>

#include "integrationtesthooks.h"
#include "integrationtestlog.h"
#include "kitupiikkiikkuna.h"
#include "aloitussivu/aloitussivu.h"
#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"

IntegrationTestUiAutomation::IntegrationTestUiAutomation(KitupiikkiIkkuna* window)
    : QObject(window), window_(window)
{
}

void IntegrationTestUiAutomation::attach()
{
    const QString path = uiMapPath();
    if( !window_ || path.isEmpty() ) {
        return;
    }

    if( uiMapTimer_ ) {
        return;
    }

    QFileInfo info(path);
    if( info.absoluteDir().exists() == false ) {
        QDir().mkpath(info.absolutePath());
    }

    uiMapTimer_ = new QTimer(this);
    uiMapTimer_->setInterval(250);
    connect(uiMapTimer_, &QTimer::timeout, this, &IntegrationTestUiAutomation::exportUiMap);
    uiMapTimer_->start();
    exportUiMap();
}

void IntegrationTestUiAutomation::switchCloudFromHome(int pilviId)
{
    if( !window_ || pilviId <= 0 ) {
        return;
    }

    IntegrationTestLog::info("ui switch return home target=", pilviId);
    window_->valitseSivu(KitupiikkiIkkuna::ALOITUSSIVU, false, true);
    QTimer::singleShot(300, this, [this, pilviId]() {
        IntegrationTestLog::info("ui switch home ready target=", pilviId);
        activateCloud(pilviId);
    });
}

void IntegrationTestUiAutomation::runUiButtonSequence()
{
    if( toolbarSequenceStarted_ || !IntegrationTestHooks::uiButtons() || !window_ ) {
        if( IntegrationTestHooks::debugUi() ) {
            IntegrationTestLog::info("ui debug toolbar sequence skipped started=", toolbarSequenceStarted_,
                                     "uiButtons=", IntegrationTestHooks::uiButtons(),
                                     "window=", window_ != nullptr);
        }
        return;
    }
    toolbarSequenceStarted_ = true;
    if( IntegrationTestHooks::debugUi() ) {
        IntegrationTestLog::info("ui debug toolbar sequence start currentPage=",
                                 window_->pino ? window_->pino->currentIndex() : -1);
    }

    auto clickPage = [this] (KitupiikkiIkkuna::Sivu page, const QString& logId) -> bool {
        QAction* action = window_->sivuaktiot[page];
        QWidget* widget = action ? window_->toolbar->widgetForAction(action) : nullptr;
        if( IntegrationTestHooks::debugUi() ) {
            IntegrationTestLog::info("ui debug toolbar probe id=", logId,
                                     "action=", action != nullptr,
                                     "visible=", action && action->isVisible(),
                                     "enabled=", action && action->isEnabled(),
                                     "widget=", widget != nullptr,
                                     "widgetVisible=", widget && widget->isVisible(),
                                     "widgetEnabled=", widget && widget->isEnabled());
        }
        if( !action || !action->isVisible() || !action->isEnabled() ) {
            IntegrationTestLog::warning("ui toolbar click failed id=", logId, "reason=action-disabled");
            return false;
        }
        IntegrationTestLog::info("ui toolbar click id=", logId);
        return clickWidget(widget, logId);
    };

    auto awaitPage = std::make_shared<std::function<void(KitupiikkiIkkuna::Sivu, const QString&, int)>>();
    *awaitPage = [this, awaitPage] (KitupiikkiIkkuna::Sivu page, const QString& logId, int attempt) -> void {
        if( window_->pino->currentWidget() == window_->sivut[page] ) {
            IntegrationTestLog::info("ui toolbar ready id=", logId);
            return;
        }
        if( attempt >= 10 ) {
            IntegrationTestLog::warning("ui toolbar ready failed id=", logId, "reason=page-not-active");
            return;
        }
        QTimer::singleShot(150, this, [page, logId, attempt, awaitPage]() {
            (*awaitPage)(page, logId, attempt + 1);
        });
    };

    QTimer::singleShot(250, this, [this, clickPage, awaitPage]() mutable {
        if( clickPage(KitupiikkiIkkuna::SELAUSSIVU, "toolbar-selaa") ) {
            (*awaitPage)(KitupiikkiIkkuna::SELAUSSIVU, "toolbar-selaa", 0);
        }
        QTimer::singleShot(500, this, [this, clickPage, awaitPage]() mutable {
            if( clickPage(KitupiikkiIkkuna::MAARITYSSIVU, "toolbar-asetukset") ) {
                (*awaitPage)(KitupiikkiIkkuna::MAARITYSSIVU, "toolbar-asetukset", 0);
            }
            QTimer::singleShot(500, this, [this, clickPage, awaitPage]() mutable {
                if( clickPage(KitupiikkiIkkuna::ALOITUSSIVU, "toolbar-aloita") ) {
                    (*awaitPage)(KitupiikkiIkkuna::ALOITUSSIVU, "toolbar-aloita", 0);
                }
                QTimer::singleShot(400, this, [this]() {
                    if( homeButtonSequenceStarted_ || !IntegrationTestHooks::uiButtons() ) {
                        return;
                    }
                    homeButtonSequenceStarted_ = true;
                    AloitusSivu* page = homePage();
                    if( !page ) {
                        return;
                    }
                    page->ui->tkpilviTab->setCurrentIndex(AloitusSivu::PILVI_TAB);
                    IntegrationTestLog::info("ui button sequence start");

                    QTimer::singleShot(200, this, [this, page]() {
                        if( clickWidget(page->ui->tilausButton, "tilausButton") ) {
                            awaitDialog("TilausWizard", "tilausButton");
                        }
                        QTimer::singleShot(1400, this, [this, page]() {
                            if( clickWidget(page->ui->logoutButton, "logoutButton") ) {
                                IntegrationTestLog::info("ui button sequence complete");
                            }
                        });
                    });
                });
            });
        });
    });
}

void IntegrationTestUiAutomation::exportUiMap()
{
    const QString path = uiMapPath();
    if( !window_ || path.isEmpty() ) {
        return;
    }

    QFileInfo info(path);
    if( info.absoluteDir().exists() == false ) {
        QDir().mkpath(info.absolutePath());
    }

    QVariantMap payload;
    payload.insert("timestamp_utc", QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    payload.insert("window_title", window_->windowTitle());
    payload.insert("window_handle", QString::number(static_cast<qulonglong>(window_->winId())));
    payload.insert("window_visible", window_->isVisible());

    const QRect frame = window_->frameGeometry();
    QVariantMap windowRect;
    windowRect.insert("x", frame.x());
    windowRect.insert("y", frame.y());
    windowRect.insert("width", frame.width());
    windowRect.insert("height", frame.height());
    payload.insert("window_rect", windowRect);

    payload.insert("current_page", window_->pino ? window_->pino->currentIndex() : -1);
    payload.insert("toolbar", toolbarSnapshot());
    if( homePage() ) {
        payload.insert("home", homeSnapshot());
    }

    QSaveFile file(path);
    if( !file.open(QIODevice::WriteOnly | QIODevice::Truncate) ) {
        IntegrationTestLog::warning("ui map write failed path=", path);
        return;
    }
    const QByteArray bytes = QJsonDocument::fromVariant(payload).toJson(QJsonDocument::Indented);
    file.write(bytes);
    file.commit();
}

AloitusSivu* IntegrationTestUiAutomation::homePage() const
{
    return window_ ? window_->aloitussivu : nullptr;
}

bool IntegrationTestUiAutomation::pointLooksUsable(QWidget* window, const QPoint& globalPoint)
{
    if( !window || !window->isVisible() || globalPoint.x() <= 0 || globalPoint.y() <= 0 ) {
        return false;
    }

    const QRect frame = window->frameGeometry();
    if( frame.isValid() && frame.adjusted(-8, -8, 8, 8).contains(globalPoint) ) {
        return true;
    }

    return QGuiApplication::screenAt(globalPoint) != nullptr;
}

bool IntegrationTestUiAutomation::clickWidget(QWidget* widget, const QString& logId) const
{
    if( !widget || !widget->isVisible() || !widget->isEnabled() ) {
        IntegrationTestLog::warning("ui button click failed id=", logId, "reason=widget-not-clickable");
        return false;
    }

    const QPoint localPos = widget->rect().center();
    const QPoint globalPos = widget->mapToGlobal(localPos);
    IntegrationTestLog::info("ui button click id=", logId);

    QMouseEvent moveEvent(
        QEvent::MouseMove,
        QPointF(localPos),
        QPointF(globalPos),
        Qt::NoButton,
        Qt::NoButton,
        Qt::NoModifier
    );
    QApplication::sendEvent(widget, &moveEvent);

    QMouseEvent pressEvent(
        QEvent::MouseButtonPress,
        QPointF(localPos),
        QPointF(globalPos),
        Qt::LeftButton,
        Qt::LeftButton,
        Qt::NoModifier
    );
    QApplication::sendEvent(widget, &pressEvent);

    QMouseEvent releaseEvent(
        QEvent::MouseButtonRelease,
        QPointF(localPos),
        QPointF(globalPos),
        Qt::LeftButton,
        Qt::NoButton,
        Qt::NoModifier
    );
    QApplication::sendEvent(widget, &releaseEvent);
    return true;
}

void IntegrationTestUiAutomation::awaitDialog(const QString& className, const QString& logId, int attempt)
{
    const QWidgetList topLevelWidgets = QApplication::topLevelWidgets();
    for(QWidget* widget : topLevelWidgets) {
        if( !widget || !widget->isVisible() ) {
            continue;
        }
        const QString widgetClass = widget->metaObject()->className();
        if( widget == window_ || !widgetClass.endsWith(className) ) {
            continue;
        }

        IntegrationTestLog::info("ui modal open id=", logId, "class=", widgetClass);
        QTimer::singleShot(250, widget, [widget, logId, widgetClass]() {
            if( !QMetaObject::invokeMethod(widget, "reject", Qt::QueuedConnection) ) {
                widget->close();
            }
            IntegrationTestLog::info("ui modal close id=", logId, "class=", widgetClass);
        });
        return;
    }

    if( attempt >= 20 ) {
        IntegrationTestLog::warning("ui modal open failed id=", logId, "class=", className);
        return;
    }

    QTimer::singleShot(200, this, [this, className, logId, attempt]() {
        awaitDialog(className, logId, attempt + 1);
    });
}

QString IntegrationTestUiAutomation::toolbarLogId(int sivu) const
{
    switch(sivu) {
    case KitupiikkiIkkuna::ALOITUSSIVU:
        return "toolbar-aloita";
    case KitupiikkiIkkuna::SELAUSSIVU:
        return "toolbar-selaa";
    case KitupiikkiIkkuna::MAARITYSSIVU:
        return "toolbar-asetukset";
    default:
        return QString();
    }
}

QVariantMap IntegrationTestUiAutomation::toolbarSnapshot() const
{
    QVariantMap snapshot;
    QVariantMap targets;
    if( !window_ || !window_->toolbar ) {
        snapshot.insert("targets", targets);
        return snapshot;
    }

    const QRect frame = window_->frameGeometry();
    for(int sivu : {KitupiikkiIkkuna::ALOITUSSIVU, KitupiikkiIkkuna::SELAUSSIVU, KitupiikkiIkkuna::MAARITYSSIVU}) {
        const QString logId = toolbarLogId(sivu);
        QAction* action = window_->sivuaktiot[sivu];
        QWidget* widget = action ? window_->toolbar->widgetForAction(action) : nullptr;
        QVariantMap target;
        target.insert("id", logId);
        const QRect actionRect = action ? window_->toolbar->actionGeometry(action) : QRect();
        const bool visible = widget &&
                             widget->isVisible() &&
                             widget->isVisibleTo(window_) &&
                             action &&
                             action->isVisible() &&
                             actionRect.isValid() &&
                             !actionRect.isEmpty();
        target.insert("visible", false);
        target.insert("enabled", widget && widget->isEnabled() && action && action->isEnabled());
        if( visible ) {
            const QPoint globalCenter = window_->toolbar->mapToGlobal(actionRect.center());
            if( globalCenter.x() > 0 && globalCenter.y() > 0 &&
                (!frame.isValid() || frame.adjusted(-8, -8, 8, 8).contains(globalCenter)) ) {
                target.insert("visible", true);
            }
            QVariantMap centerMap;
            centerMap.insert("x", globalCenter.x());
            centerMap.insert("y", globalCenter.y());
            target.insert("center", centerMap);
            QVariantMap rectMap;
            rectMap.insert("x", actionRect.x());
            rectMap.insert("y", actionRect.y());
            rectMap.insert("width", actionRect.width());
            rectMap.insert("height", actionRect.height());
            target.insert("rect", rectMap);
        }
        targets.insert(logId, target);
    }

    snapshot.insert("targets", targets);
    return snapshot;
}

QVariantMap IntegrationTestUiAutomation::widgetTarget(QWidget* widget, const QString& logId) const
{
    QVariantMap target;
    target.insert("id", logId);
    target.insert("visible", false);
    target.insert("enabled", widget && widget->isEnabled());
    if( !widget ) {
        return target;
    }

    const QRect rect = widget->rect();
    if( !rect.isValid() || rect.isEmpty() ) {
        return target;
    }
    const QPoint localCenter = rect.center();
    const QPoint globalCenter = widget->mapToGlobal(localCenter);
    const bool visible = widget->isVisible() &&
                         widget->isVisibleTo(window_) &&
                         pointLooksUsable(window_, globalCenter);

    QVariantMap rectMap;
    rectMap.insert("x", rect.x());
    rectMap.insert("y", rect.y());
    rectMap.insert("width", rect.width());
    rectMap.insert("height", rect.height());
    target.insert("rect", rectMap);

    QVariantMap centerMap;
    centerMap.insert("x", globalCenter.x());
    centerMap.insert("y", globalCenter.y());
    target.insert("center", centerMap);
    target.insert("visible", visible);

    return target;
}

QVariantList IntegrationTestUiAutomation::cloudTargets() const
{
    QVariantList targets;
    AloitusSivu* page = homePage();
    if( !page || !page->ui->pilviView->isVisible() || !page->pilviProxy_ ) {
        return targets;
    }

    for(int row = 0; row < page->pilviProxy_->rowCount(); row++) {
        const QModelIndex index = page->pilviProxy_->index(row, 0);
        const QRect rect = page->ui->pilviView->visualRect(index);
        if( !rect.isValid() || rect.isEmpty() ) {
            continue;
        }
        const QPoint localCenter = rect.center();
        const QPoint globalCenter = page->ui->pilviView->viewport()->mapToGlobal(localCenter);
        if( !pointLooksUsable(window_, globalCenter) ) {
            continue;
        }

        QVariantMap target;
        target.insert("id", QString("cloud:%1").arg(index.data(PilviModel::IdRooli).toInt()));
        target.insert("cloud_id", index.data(PilviModel::IdRooli).toInt());
        target.insert("row", row);
        target.insert("name", index.data(Qt::DisplayRole).toString());
        target.insert("visible", true);
        target.insert("enabled", page->ui->pilviView->isEnabled());
        QVariantMap centerMap;
        centerMap.insert("x", globalCenter.x());
        centerMap.insert("y", globalCenter.y());
        target.insert("center", centerMap);
        QVariantMap rectMap;
        rectMap.insert("x", rect.x());
        rectMap.insert("y", rect.y());
        rectMap.insert("width", rect.width());
        rectMap.insert("height", rect.height());
        target.insert("rect", rectMap);
        targets.append(target);
    }

    return targets;
}

QVariantMap IntegrationTestUiAutomation::homeSnapshot() const
{
    AloitusSivu* page = homePage();
    QVariantMap snapshot;
    if( !page ) {
        return snapshot;
    }

    if( IntegrationTestLog::enabled() ) {
        page->ui->tkpilviTab->setCurrentIndex(AloitusSivu::PILVI_TAB);
        if( kp()->pilvi()->kayttaja().id() ) {
            page->ui->pilviPino->setCurrentIndex(AloitusSivu::LISTA);
        }
        page->ui->pilviSuodin->clear();
        qApp->processEvents();
    }

    snapshot.insert("page_visible", page->isVisible());
    snapshot.insert("cloud_list_visible", page->ui->pilviView->isVisible() && page->ui->pilviView->isVisibleTo(window_));
    snapshot.insert("cloud_list", widgetTarget(page->ui->pilviView->viewport(), "cloud-list"));
    snapshot.insert("tab_index", page->ui->tkpilviTab->currentIndex());
    snapshot.insert("pilvi_stack_index", page->ui->pilviPino->currentIndex());
    snapshot.insert("cloud_count", page->pilviProxy_ ? page->pilviProxy_->rowCount() : 0);
    snapshot.insert("cloud_targets", cloudTargets());

    QVariantMap buttons;
    buttons.insert("tilausButton", widgetTarget(page->ui->tilausButton, "tilausButton"));
    buttons.insert("logoutButton", widgetTarget(page->ui->logoutButton, "logoutButton"));
    snapshot.insert("buttons", buttons);

    return snapshot;
}

void IntegrationTestUiAutomation::activateCloud(int cloudId)
{
    activateCloudAttempt(cloudId, 0);
}

void IntegrationTestUiAutomation::activateCloudAttempt(int cloudId, int attempt)
{
    AloitusSivu* page = homePage();
    if( !IntegrationTestHooks::mode() || !page || cloudId <= 0 || !page->pilviProxy_ ) {
        return;
    }

    page->ui->tkpilviTab->setCurrentIndex(AloitusSivu::PILVI_TAB);
    page->ui->pilviSuodin->clear();

    if( !page->ui->pilviView->isVisible() || page->pilviProxy_->rowCount() <= 0 ) {
        if( attempt < 10 ) {
            QTimer::singleShot(200, this, [this, cloudId, attempt]() {
                activateCloudAttempt(cloudId, attempt + 1);
            });
        } else {
            IntegrationTestLog::warning("ui click cloud failed id=", cloudId, "reason=list-not-visible");
        }
        return;
    }

    QModelIndex targetIndex;
    for(int row = 0; row < page->pilviProxy_->rowCount(); row++) {
        const QModelIndex index = page->pilviProxy_->index(row, 0);
        if( index.data(PilviModel::IdRooli).toInt() == cloudId ) {
            targetIndex = index;
            break;
        }
    }

    if( !targetIndex.isValid() ) {
        if( attempt < 10 ) {
            QTimer::singleShot(200, this, [this, cloudId, attempt]() {
                activateCloudAttempt(cloudId, attempt + 1);
            });
        } else {
            IntegrationTestLog::warning("ui click cloud failed id=", cloudId, "reason=row-not-found");
        }
        return;
    }

    page->ui->pilviView->scrollTo(targetIndex, QAbstractItemView::PositionAtCenter);
    page->ui->pilviView->setCurrentIndex(targetIndex);
    if( page->ui->pilviView->selectionModel() ) {
        page->ui->pilviView->selectionModel()->setCurrentIndex(
            targetIndex,
            QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows
        );
    }
    page->ui->pilviView->setFocus(Qt::OtherFocusReason);
    qApp->processEvents();

    const QRect rect = page->ui->pilviView->visualRect(targetIndex);
    if( !rect.isValid() || rect.isEmpty() ) {
        if( attempt < 10 ) {
            QTimer::singleShot(200, this, [this, cloudId, attempt]() {
                activateCloudAttempt(cloudId, attempt + 1);
            });
        } else {
            IntegrationTestLog::warning("ui click cloud failed id=", cloudId, "reason=invalid-rect");
        }
        return;
    }

    const QPoint localPos = rect.center();
    const QPoint globalPos = page->ui->pilviView->viewport()->mapToGlobal(localPos);
    const QModelIndex resolvedIndex = page->ui->pilviView->indexAt(localPos);
    IntegrationTestLog::info("ui click cloud id=", cloudId,
                             "row=", targetIndex.row(),
                             "resolvedId=", resolvedIndex.data(PilviModel::IdRooli).toInt());

    QMouseEvent moveEvent(
        QEvent::MouseMove,
        QPointF(localPos),
        QPointF(globalPos),
        Qt::NoButton,
        Qt::NoButton,
        Qt::NoModifier
    );
    QApplication::sendEvent(page->ui->pilviView->viewport(), &moveEvent);

    QMouseEvent pressEvent(
        QEvent::MouseButtonPress,
        QPointF(localPos),
        QPointF(globalPos),
        Qt::LeftButton,
        Qt::LeftButton,
        Qt::NoModifier
    );
    QApplication::sendEvent(page->ui->pilviView->viewport(), &pressEvent);

    QMouseEvent releaseEvent(
        QEvent::MouseButtonRelease,
        QPointF(localPos),
        QPointF(globalPos),
        Qt::LeftButton,
        Qt::NoButton,
        Qt::NoModifier
    );
    QApplication::sendEvent(page->ui->pilviView->viewport(), &releaseEvent);
}

QString IntegrationTestUiAutomation::uiMapPath() const
{
    return IntegrationTestHooks::uiMapFile().trimmed();
}
