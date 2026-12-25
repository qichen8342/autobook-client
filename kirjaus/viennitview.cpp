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
#include "pilvi/pilvimodel.h"
#include <QStyledItemDelegate>
#include <QApplication>
#include "viennitview.h"

#include "model/tositeviennit.h"
#include "db/kirjanpito.h"

#include "tilidelegaatti.h"
#include "eurodelegaatti.h"
#include "pvmdelegaatti.h"
#include "kohdennusdelegaatti.h"
#include "model/tositeviennit.h"
#include "model/tosite.h"
#include "rekisteri/kumppanivalintadelegaatti.h"

#include "muumuokkausdlg.h"
#include "kieli/kielet.h"
#include "lisaikkuna.h"
#include <QDateTime>
#include <QLocale>
#include "tools/kphaku.h"

#include <QHeaderView>
#include <QSettings>
#include <QKeyEvent>
#include <QTimer>
#include <QPainter>
#include <QDialog>
#include <QVBoxLayout>
#include <QPlainTextEdit>
#include <QDialogButtonBox>
#include <QLabel>
#include <QRegularExpression>
#include <QCheckBox>
#include <QRadioButton>
#include <QComboBox>
#include <QMenu>
#include <QAction>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QDateEdit>
#include <QToolButton>
#include "maaritys/tilinavaus/kuukausivalitsin.h"
#include <QPushButton>
#include <QSignalBlocker>
#include <memory>
#include <functional>
#include <algorithm>
#include "db/kpkysely.h"
#include "db/tositetyyppimodel.h"

namespace {
enum class MatchSide { Unknown, Bank, Invoice, Other };

MatchSide matchSide(const QVariantMap& row, const QString& group, int voucherType = -1)
{
    const QString side = row.value("side").toString();
    if (side == QLatin1String("bank"))
        return MatchSide::Bank;
    if (side == QLatin1String("document"))
        return MatchSide::Invoice;
    const QString kind = row.value("abkKind", row.value("kind", row.value("side"))).toString().trimmed().toLower();
    if (kind == QLatin1String("bank"))
        return MatchSide::Bank;
    if (kind == QLatin1String("invoice") || kind == QLatin1String("sale") || kind == QLatin1String("cost"))
        return MatchSide::Invoice;
    if (!kind.isEmpty())
        return MatchSide::Other;
    if (voucherType == TositeTyyppi::TILIOTE || voucherType == TositeTyyppi::PANKKITUONTI ||
        group.startsWith(QLatin1String("BANK-IMPORT-")))
        return MatchSide::Bank;
    switch (voucherType) {
    case TositeTyyppi::TUONTI:
    case TositeTyyppi::MENO:
    case TositeTyyppi::SAAPUNUTVERKKOLASKU:
    case TositeTyyppi::TULO:
    case TositeTyyppi::MYYNTILASKU:
    case TositeTyyppi::HYVITYSLASKU:
        return MatchSide::Invoice;
    default:
        return MatchSide::Unknown;
    }
}

MatchSide matchGroupSide(const QVariantList& rows, const QString& group, int voucherType)
{
    MatchSide side = MatchSide::Unknown;
    for (const auto& entry : rows) {
        const auto row = entry.toMap();
        const QString doc = TositeVienti(row).abkDoc();
        if ((doc == QLatin1String("-") ? QString() : doc) != group)
            continue;
        const MatchSide rowSide = matchSide(row, group);
        if (rowSide == MatchSide::Unknown)
            continue;
        if (side != MatchSide::Unknown && side != rowSide)
            return MatchSide::Other;
        side = rowSide;
    }
    return side == MatchSide::Unknown ? matchSide({}, group, voucherType) : side;
}

// Estää täsmäytysikkunan sulkemisen (Esc / sulje-painike) pilvipyynnön ajaksi
class KiireSuodin : public QObject {
public:
    KiireSuodin(std::shared_ptr<bool> kiire, QObject* parent) : QObject(parent), kiire_(kiire) {}
protected:
    bool eventFilter(QObject* kohde, QEvent* tapahtuma) override {
        if( *kiire_ ) {
            if( tapahtuma->type() == QEvent::Close ) { tapahtuma->ignore(); return true; }
            if( tapahtuma->type() == QEvent::KeyPress &&
                static_cast<QKeyEvent*>(tapahtuma)->key() == Qt::Key_Escape ) return true;
        }
        return QObject::eventFilter(kohde, tapahtuma);
    }
private:
    std::shared_ptr<bool> kiire_;
};
}

// Routes of the open cloud book (GET /ai/reitit): [{route, key, fixed?, name?}]
static QVariantList reititValimuisti__;

class TasmaysDelegaatti : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QStyleOptionViewItem cell(option);
        initStyleOption(&cell, index);
        if (cell.icon.isNull() && cell.text.isEmpty()) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        // Täsmäyskuvake + (tarkistusmerkinnällä) huutomerkki ja teksti, keskitettynä
        const QIcon icon = cell.icon;
        const QString teksti = cell.text;
        cell.icon = QIcon();
        cell.text.clear();
        cell.features.setFlag(QStyleOptionViewItem::HasDecoration, false);
        const QStyle* style = cell.widget ? cell.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &cell, painter, cell.widget);
        const QSize size = cell.decorationSize.boundedTo(cell.rect.size());
        const QIcon::Mode mode = !cell.state.testFlag(QStyle::State_Enabled) ? QIcon::Disabled
                                : cell.state.testFlag(QStyle::State_Selected) ? QIcon::Selected : QIcon::Normal;
        const QFontMetrics fm(cell.font);
        const int vali = 4;
        int leveys = 0;
        if( !icon.isNull()) leveys += size.width();
        if( !teksti.isEmpty()) leveys += (leveys ? vali + 2 : 0) + size.width() + vali + fm.horizontalAdvance(teksti);
        int x = cell.rect.left() + qMax(2, (cell.rect.width() - leveys) / 2);
        const int y = cell.rect.center().y() - size.height() / 2;
        if( !icon.isNull()) {
            icon.paint(painter, QRect(QPoint(x, y), size), Qt::AlignCenter, mode);
            x += size.width() + vali + 2;
        }
        if( !teksti.isEmpty()) {
            QIcon(QStringLiteral(":/pic/lucide/circle-alert-amber.svg")).paint(painter, QRect(QPoint(x, y), size), Qt::AlignCenter, mode);
            x += size.width() + vali;
            painter->save();
            if( cell.state.testFlag(QStyle::State_Selected))
                painter->setPen(cell.palette.color(QPalette::HighlightedText));
            else {
                const QVariant vari = index.data(Qt::ForegroundRole);
                if( vari.typeId() == QMetaType::QColor) painter->setPen(vari.value<QColor>());
                else if( vari.typeId() == QMetaType::QBrush) painter->setPen(vari.value<QBrush>().color());
                else painter->setPen(cell.palette.color(QPalette::Text));
            }
            painter->drawText(QRect(x, cell.rect.top(), qMax(0, cell.rect.right() - x), cell.rect.height()),
                              Qt::AlignVCenter | Qt::AlignLeft, teksti);
            painter->restore();
        }
    }
};

// Document kind / route of a row: kind (+ route for receipts, sales and
// payroll). Fixed receipt routes X-RA..X-RL; custom ones come from the cloud.
class LuokkaDelegaatti : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex&) const override
    {
        QComboBox* combo = new QComboBox(parent);
        combo->addItem(QObject::tr("Tositelajin mukaan"), QString());
        combo->addItem(TositeViennit::luokkaTeksti("cost", QString()), QStringLiteral("cost|"));
        combo->addItem(TositeViennit::luokkaTeksti("sale", "X-S"), QStringLiteral("sale|X-S"));
        combo->addItem(TositeViennit::luokkaTeksti("payslip", "X-P"), QStringLiteral("payslip|X-P"));
        combo->addItem(TositeViennit::luokkaTeksti("bank", QString()), QStringLiteral("bank|"));
        combo->addItem(TositeViennit::luokkaTeksti("receipt", QString()), QStringLiteral("receipt|"));
        if( reititValimuisti__.isEmpty()) {
            // Paikallinen kirjanpito: kiinteät reitit (X-RJ poistettu -> X-RY,
            // uusi X-RV). Pilvessä lista tulee aina palvelimelta.
            for( const char c : {'A','B','C','D','E','F','G','H','I','K','L','T','U','V','Y'}) {
                const QString route = QStringLiteral("X-R") + QLatin1Char(c);
                combo->addItem(TositeViennit::luokkaTeksti("receipt", route), QStringLiteral("receipt|") + route);
            }
        } else {
            const QString kieli = Kielet::instanssi()->uiKieli();
            for( const QVariant& v : std::as_const(reititValimuisti__)) {
                const QVariantMap r = v.toMap();
                const QString route = r.value("route").toString().toUpper();
                if( !route.startsWith(QLatin1String("X-R")))
                    continue;       // sale / payroll / none are listed above
                // Reitin oma nimi käyttöliittymän kielellä (names {kieli: nimi}), varalla fi, sitten name
                const QVariantMap nimet = r.value("names").toMap();
                QString nimi = nimet.value(kieli).toString();
                if( nimi.isEmpty() ) nimi = nimet.value(QStringLiteral("fi")).toString();
                if( nimi.isEmpty() ) nimi = r.value("name").toString();
                QString teksti = TositeViennit::luokkaTeksti("receipt", route);
                if( !nimi.isEmpty())
                    teksti += QLatin1Char(' ') + nimi;
                combo->addItem(teksti, QStringLiteral("receipt|") + route);
            }
        }
        return combo;
    }
    void setEditorData(QWidget* editor, const QModelIndex& index) const override
    {
        QComboBox* combo = static_cast<QComboBox*>(editor);
        QString arvo = index.data(Qt::EditRole).toString();
        if( arvo == QLatin1String("|")) arvo.clear();
        int i = combo->findData(arvo);
        if( i < 0 && !arvo.isEmpty()) {
            // e.g. a custom receipt route X-RM.. from the import
            const int erotin = arvo.indexOf(QLatin1Char('|'));
            combo->addItem(TositeViennit::luokkaTeksti(arvo.left(erotin), arvo.mid(erotin + 1)), arvo);
            i = combo->count() - 1;
        }
        combo->setCurrentIndex(qMax(0, i));
    }
    void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const override
    {
        model->setData(index, static_cast<QComboBox*>(editor)->currentData(), Qt::EditRole);
    }
};

ViennitView::ViennitView(QWidget *parent)
    : QTableView (parent)
{
    setItemDelegateForColumn( TositeViennit::PVM, new PvmDelegaatti(this ) );
    setItemDelegateForColumn( TositeViennit::TILI, new TiliDelegaatti(this ) );
    setItemDelegateForColumn( TositeViennit::DEBET, new EuroDelegaatti(this));
    setItemDelegateForColumn( TositeViennit::KREDIT, new EuroDelegaatti(this));
    setItemDelegateForColumn( TositeViennit::KOHDENNUS, new KohdennusDelegaatti(this));
    setItemDelegateForColumn( TositeViennit::KUMPPANI, new KumppaniValintaDelegaatti(this));
    setItemDelegateForColumn( TositeViennit::TASMAYS, new TasmaysDelegaatti(this));
    setItemDelegateForColumn( TositeViennit::LUOKKA, new LuokkaDelegaatti(this));
    // Route list for the kind/route column (cloud books only; local books get
    // the fixed routes). Reloaded whenever another book is opened.
    auto lataaReitit = [this] {
        reititValimuisti__.clear();
        if( !qobject_cast<PilviModel*>(kp()->yhteysModel()) )
            return;
        if( KpKysely* reitit = kpk(QStringLiteral("/ai/reitit")) ) {
            connect( reitit, &KpKysely::vastaus, this, [](QVariant* data) {
                reititValimuisti__ = data->toMap().value("reitit").toList();
            });
            reitit->kysy();
        }
    };
    lataaReitit();
    connect( kp(), &Kirjanpito::tietokantaVaihtui, this, lataaReitit);

    setEditTriggers( QTableView::AllEditTriggers );

    horizontalHeader()->setStretchLastSection(false);
    // Sovitus pitää sarakkeet näkymässä; palkki ilmestyy vain jos ei mahdu
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    setFocusPolicy(Qt::StrongFocus);

    connect( this, &QTableView::doubleClicked, this, &ViennitView::muokkaa);

    viewport()->installEventFilter(this);
    QTimer::singleShot(10, this, [this] {
        QHeaderView* otsake = this->horizontalHeader();
        // Jos sarakkeiden määrä on muuttunut, vanha tila ei enää sovi: nollataan
        {
            QByteArray savedState = kp()->settings()->value("ViennitRuudukko").toByteArray();
            QHeaderView tmp(Qt::Horizontal);
            tmp.setModel(model());
            if( savedState.isEmpty() || !tmp.restoreState(savedState) ||
                tmp.count() != otsake->count() ) {
                kp()->settings()->remove("ViennitRuudukko");
                kp()->settings()->remove("ViennitJarjestys2");
            } else {
                otsake->restoreState(savedState);
            }
            kp()->settings()->remove("ViennitTuotteetSijoitettu");
            kp()->settings()->remove("ViennitLajiPaivamaaranJalkeen");
            kp()->settings()->remove("ViennitMatchReasonJarjestetty");
        }
        otsake->setSectionHidden(TositeViennit::LUOKKA, false);
        // Default order once (user may reorder later): PVM, LUOKKA ... SELITE, TUOTTEET, TASMAYS, MATCHREASON
        const bool jarjesta = !kp()->settings()->value("ViennitJarjestys2").toBool();
        if( jarjesta ) {
            auto siirraJalkeen = [otsake](int sarake, int kohde) {
                const int mista = otsake->visualIndex(sarake);
                const int k = otsake->visualIndex(kohde);
                otsake->moveSection(mista, mista > k ? k + 1 : k);
            };
            siirraJalkeen(TositeViennit::LUOKKA, TositeViennit::PVM);
            siirraJalkeen(TositeViennit::TUOTTEET, TositeViennit::SELITE);
            siirraJalkeen(TositeViennit::TASMAYS, TositeViennit::TUOTTEET);
            siirraJalkeen(TositeViennit::MATCHREASON, TositeViennit::TASMAYS);
        }
        // restoreState palauttaa myös venytystilat: asetetaan ne vasta tässä
        otsake->setStretchLastSection(false);
        for( int i = 0; i < otsake->count(); i++)
            otsake->setSectionResizeMode(i, QHeaderView::Interactive);
        otsake->setSectionResizeMode(TositeViennit::SELITE, QHeaderView::Interactive);
        if( !kp()->settings()->contains("ViennitRuudukko") ) {
            otsake->resizeSection(TositeViennit::SELITE, 120);
            otsake->resizeSection(TositeViennit::MATCHREASON, 90);
        }
        otsake->setSectionResizeMode(TositeViennit::TASMAYS, QHeaderView::Fixed);
        otsake->setSectionResizeMode(TositeViennit::MATCHREASON, QHeaderView::Interactive);
        connect( otsake, &QHeaderView::sectionResized, this, [this](int sarake, int, int uusi) {
            if( !sovitetaan_ && sarake != TositeViennit::KUMPPANI && sarake != TositeViennit::TASMAYS )
                toivottuLeveys_[sarake] = uusi;
        });
        // KUMPPANI now fills the free space; the old saved SELITE width was that filler width
        if( !kp()->settings()->value("ViennitKumppaniVenyy").toBool() ) {
            toivottuLeveys_[TositeViennit::SELITE] = 120;
            kp()->settings()->setValue("ViennitKumppaniVenyy", true);
        }
        sovitaSarakkeet();
        if( jarjesta ) {
            tallennaRuudukko();
            kp()->settings()->setValue("ViennitJarjestys2", true);
        }
    });
    horizontalHeader()->setSectionsMovable(true);

    // Tuotteet-sarakkeen kieli valitaan otsikon pikavalikosta (koko sarake)
    horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect( horizontalHeader(), &QHeaderView::customContextMenuRequested, this, [this](const QPoint& paikka) {
        if( horizontalHeader()->logicalIndexAt(paikka) != TositeViennit::TUOTTEET )
            return;
        QMenu valikko(this);
        const QString nyt = TositeViennit::tuoteNayttoKieli();
        auto lisaa = [&valikko, &nyt](const QString& nimi, const QString& koodi) {
            QAction* a = valikko.addAction(nimi);
            a->setCheckable(true);
            a->setChecked(nyt == koodi);
            a->setData(koodi);
        };
        lisaa(tr("Käyttöliittymän kieli"), QString());
        lisaa(tr("Alkuperäinen kieli"), QStringLiteral("orig"));
        valikko.addSeparator();
        for( const auto& k : ViennitView::tuoteKielet() )
            lisaa(k.second, k.first);
        QAction* valittu = valikko.exec(horizontalHeader()->mapToGlobal(paikka));
        if( !valittu )
            return;
        TositeViennit::asetaTuoteNayttoKieli(valittu->data().toString());
        if( model() ) {
            emit model()->headerDataChanged(Qt::Horizontal, TositeViennit::TUOTTEET, TositeViennit::TUOTTEET);
            emit model()->dataChanged(model()->index(0, TositeViennit::TUOTTEET),
                                      model()->index(model()->rowCount() - 1, TositeViennit::TUOTTEET));
        }
        viewport()->update();
    });
}

QList<QPair<QString, QString>> ViennitView::tuoteKielet()
{
    // Kielet omalla nimellään (sama luettelo kuin raporttikielissä)
    return {
        {"zh", QString::fromUtf8("\u4e2d\u6587")}, {"en", "English"}, {"fi", "Suomi"}, {"sv", "Svenska"},
        {"et", "Eesti"}, {"es", QString::fromUtf8("Espa\u00f1ol")}, {"ru", QString::fromUtf8("\u0420\u0443\u0441\u0441\u043a\u0438\u0439")},
        {"uk", QString::fromUtf8("\u0423\u043a\u0440\u0430\u0457\u043d\u0441\u044c\u043a\u0430")},
        {"tr", QString::fromUtf8("T\u00fcrk\u00e7e")}, {"th", QString::fromUtf8("\u0e44\u0e17\u0e22")},
        {"vi", QString::fromUtf8("Ti\u1ebfng Vi\u1ec7t")}, {"fa", QString::fromUtf8("\u0641\u0627\u0631\u0633\u06cc")}
    };
}

ViennitView::~ViennitView()
{
    tallennaRuudukko();
}

void ViennitView::tallennaRuudukko()
{
    // Save preferred widths, not the ones squeezed to fit the current window
    QHeaderView* otsake = horizontalHeader();
    QHash<int,int> sovitettu;
    sovitetaan_ = true;
    for( auto it = toivottuLeveys_.constBegin(); it != toivottuLeveys_.constEnd(); ++it ) {
        if( it.key() < otsake->count() ) {
            sovitettu.insert(it.key(), otsake->sectionSize(it.key()));
            otsake->resizeSection(it.key(), it.value());
        }
    }
    kp()->settings()->setValue("ViennitRuudukko", otsake->saveState());
    for( auto it = sovitettu.constBegin(); it != sovitettu.constEnd(); ++it )
        otsake->resizeSection(it.key(), it.value());
    sovitetaan_ = false;
}

void ViennitView::setTosite(Tosite *tosite)
{
    tosite_ = tosite;
    suodinTeksti_.clear();
    setModel( tosite->viennit());
}

void ViennitView::suodata(const QString& teksti)
{
    suodinTeksti_ = teksti;
    if( !model() ) return;
    const int rows = model()->rowCount();
    for( int i = 0; i < rows; i++ ) {
        if( teksti.isEmpty() ) {
            setRowHidden(i, false);
        } else {
            const QString kumppani = model()->index(i, TositeViennit::KUMPPANI).data().toString();
            const QString selite   = model()->index(i, TositeViennit::SELITE).data().toString();
            const QString viite    = model()->index(i, 0).data(TositeViennit::ViiteRooli).toString();
            const double debetVal  = model()->index(i, 0).data(TositeViennit::DebetRooli).toDouble();
            const double kreditVal = model()->index(i, 0).data(TositeViennit::KreditRooli).toDouble();
            const QString debetStr = debetVal > 1e-5 ? QString::number(debetVal, 'f', 2) : QString();
            const QString kreditStr = kreditVal > 1e-5 ? QString::number(kreditVal, 'f', 2) : QString();
            const bool match = KpHaku::osuu(teksti, kumppani) ||
                               KpHaku::osuu(teksti, selite) ||
                               KpHaku::osuu(teksti, viite) ||
                               (!debetStr.isEmpty()  && KpHaku::osuu(teksti, debetStr)) ||
                               (!kreditStr.isEmpty() && KpHaku::osuu(teksti, kreditStr));
            setRowHidden(i, !match);
        }
    }
}

void ViennitView::seuraavaSarake()
{
    const QModelIndex index = currentIndex();
    TositeViennit* vientiModel = qobject_cast<TositeViennit*>(model());

    if( index.row() == model()->rowCount() -1 &&
        index.column() == model()->columnCount() -1 &&
        vientiModel &&
        vientiModel->muokattavissa())
    {
        // Lisätään uusi rivi
        TositeViennit *vientiModel = tosite_->viennit();
        vientiModel->lisaaVienti( model()->rowCount() );
        setCurrentIndex( vientiModel->index( model()->rowCount() - 1, TositeViennit::TILI ) );
    } else if( index.column() == model()->columnCount() - 1 )
    {
        setCurrentIndex( model()->index(  index.row()+1 , TositeViennit::PVM ) );
    }
    else if( index.column() == TositeViennit::TILI)
    {
        // Jos tili on tulotili tai vastattavaa, hypätään suoraan Kreditiin
        Tili tili = kp()->tilit()->tiliNumerolla( currentIndex().data(TositeViennit::TiliNumeroRooli).toInt() );
        if( (tili.onko(TiliLaji::TULO) || tili.onko(TiliLaji::VASTATTAVAA)) && qAbs(index.sibling(index.row(), TositeViennit::DEBET).data(Qt::EditRole).toDouble()) < 1e-3)
            setCurrentIndex( model()->index( index.row(), TositeViennit::KREDIT ) );
        else
            setCurrentIndex( model()->index( index.row(), TositeViennit::DEBET ) );
    }
    else
    {
        // Jos ALV-sarake on piilotettu, niin sen yli hypätään
        bool kohdennukset = kp()->kohdennukset()->kohdennuksia();

        if( isColumnHidden( index.column() + 1) )
            setCurrentIndex( model()->index( index.row(), index.column() + 2 ) );
        else if( index.column() == TositeViennit::DEBET && index.data(Qt::EditRole).toDouble() > 1e-5)
            setCurrentIndex( model()->index( index.row(), index.column() + ( kohdennukset ? 2 : 3) ));
        else if( index.column() == TositeViennit::KREDIT && !kohdennukset)
            setCurrentIndex( model()->index( index.row(), index.column() + 2 ) );
        else
            setCurrentIndex( model()->index( index.row(), index.column() + 1 ) );
    }


    if( currentIndex().data(TositeViennit::TyyppiRooli).toInt() == TositeVienti::ALVKIRJAUS) {
        setCurrentIndex( currentIndex().sibling( currentIndex().row(), TositeViennit::SELITE  ) );
        seuraavaSarake();
    }

}

bool ViennitView::eventFilter(QObject *watched, QEvent *event)
{
    if( watched == viewport() && tosite_ && tosite_->viennit()->muokattavissa()) {
        if( event->type() == QEvent::MouseButtonPress)
        {            
            QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
            QModelIndex index = indexAt( mouseEvent->pos() );
            if( mouseEvent->button() == Qt::RightButton)
            {
                #if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                    QPoint globalPosition = mouseEvent->globalPosition().toPoint();
                #else
                    QPoint globalPosition = mouseEvent->globalPos();
                #endif

                if( index.column() == TositeViennit::KOHDENNUS && index.data(TositeViennit::PvmRooli).toDate().isValid() )  {

                    tosite_->viennit()->setData(index, KohdennusProxyModel::tagiValikko( index.data(TositeViennit::PvmRooli).toDate(),
                                                                                          index.data(TositeViennit::TagiIdListaRooli).toList(),
                                                                                          globalPosition),
                                                   TositeViennit::TagiIdListaRooli);
                    return false;
                }

            }
        }
    }

    return QTableView::eventFilter(watched, event);
}

void ViennitView::keyPressEvent(QKeyEvent *event)
{
    if( !currentIndex().isValid()) {
        QTableView::keyPressEvent( event );
        return;
    }

    if( event->modifiers() == Qt::KeyboardModifier::NoModifier &&
        event->key() == Qt::Key_Tab)
    {
        seuraavaSarake();
    } else if( event->key() == Qt::Key_Backtab) {
        if( currentIndex().column() == 0) {
            if( currentIndex().row() > 0) {
                setCurrentIndex( currentIndex().sibling(currentIndex().row()-1, TositeViennit::SELITE) );
            }
        } else {
            if( isColumnHidden(currentIndex().column()-1))
                setCurrentIndex( currentIndex().sibling( currentIndex().row(), currentIndex().column() - 2 ) );
            else
                setCurrentIndex( currentIndex().sibling( currentIndex().row(), currentIndex().column() - 1 ) );
        }
    } else if( (event->key() == Qt::Key_Enter || event->key() == Qt::Key_Return) && currentIndex().flags() & Qt::ItemIsEditable ) {
        QModelIndex indeksi = currentIndex();        

        if(indeksi.data(TositeViennit::TiliNumeroRooli).toInt() == 0
                && indeksi.data(TositeViennit::DebetRooli).toDouble() < 1e-5
                && indeksi.data(TositeViennit::KreditRooli).toDouble() < 1e-5 ) {
            muokkaa(currentIndex());
        } else {
            while( currentIndex().data(TositeViennit::TyyppiRooli) == TositeVienti::ALVKIRJAUS && currentIndex().row() < model()->rowCount() - 1) {
                setCurrentIndex( currentIndex().sibling(currentIndex().row()+1, TositeViennit::TILI) );
            }
            if( currentIndex().row() == model()->rowCount() -1 ) {
                tosite_->viennit()->lisaaVienti(model()->rowCount());
            }
            if( currentIndex().row() < model()->rowCount() - 1) {
                setCurrentIndex( model()->index(indeksi.row()+1, TositeViennit::TILI) );
            }

        }
    } else if( currentIndex().column() != TositeViennit::SELITE && event->key() == Qt::Key_Space ) {
        muokkaa( currentIndex());
    } else if( currentIndex().column() == TositeViennit::ALV) {
        if(event->key() == Qt::Key_0) {
            model()->setData(currentIndex(), AlvKoodi::EIALV, TositeViennit::AlvKoodiRooli);
        } else if( event->key() == Qt::Key_Space) {
            muokkaa(currentIndex());
        } else if( event->key() == Qt::Key_2 || event->key() == Qt::Key_1) {
            int tilinumero = currentIndex().data(TositeViennit::TiliNumeroRooli).toInt();
            const double nykyinen = currentIndex().data(TositeViennit::AlvProsenttiRooli).toDouble();
            Tili* tili = kp()->tilit()->tili(tilinumero);
            // 2 = viennin päivän yleinen kanta, 1 = vuorotellen alennettu / 10 %
            // (vain päivänä voimassa olevat kannat, ei vanhentuneita)
            const QDate pvm = currentIndex().data(TositeViennit::PvmRooli).toDate();
            const double alennettu = alennettuAlv(pvm) / 100.0;
            double prosentti =
                event->key() == Qt::Key_2 ? yleinenAlv(pvm) / 100.0 :
                    ( qAbs(nykyinen - alennettu) < 1e-5 ? 10.0 : alennettu );
            model()->setData(currentIndex(), prosentti, TositeViennit::AlvProsenttiRooli);

            if(tili && kp()->alvTyypit()->nollaTyyppi(currentIndex().data(TositeViennit::AlvKoodiRooli).toInt())) {
                if(tili->onko(TiliLaji::TULO))
                    model()->setData(currentIndex(), AlvKoodi::MYYNNIT_NETTO, TositeViennit::AlvKoodiRooli);
                else if(tili->onko(TiliLaji::MENO))
                    model()->setData(currentIndex(), AlvKoodi::OSTOT_NETTO, TositeViennit::AlvKoodiRooli);

            }
        } else if( event->key() == Qt::Key_Asterisk) {
            double prs= (100 + currentIndex().data(TositeViennit::AlvProsenttiRooli).toDouble()) / 100.0;
            double debet = currentIndex().data(TositeViennit::DebetRooli).toDouble();
            double kredit = currentIndex().data(TositeViennit::KreditRooli).toDouble();
            if( prs > 1) {
                model()->setData(currentIndex().sibling(currentIndex().row(), TositeViennit::DEBET), debet / prs);
                model()->setData(currentIndex().sibling(currentIndex().row(), TositeViennit::KREDIT), kredit / prs);
            }
        }
    } else
    {
        QTableView::keyPressEvent( event );
    }
}

void ViennitView::closeEditor(QWidget *editor, QAbstractItemDelegate::EndEditHint hint)
{
    QTableView::closeEditor(editor, QAbstractItemDelegate::NoHint);

    if( hint == QAbstractItemDelegate::EditNextItem)
        seuraavaSarake();
    else if( hint == QAbstractItemDelegate::EditPreviousItem) {
        if( currentIndex().column() > 0)
            setCurrentIndex( model()->index( currentIndex().row(), currentIndex().column()-1 ) );
        else if( currentIndex().row() > 0)
            setCurrentIndex(model()->index( currentIndex().row()-1, TositeViennit::SELITE));
    }
}

QString ViennitView::tositetunnusEtuliite(int rivi) const
{
    if( !model() || rivi < 0 || rivi >= model()->rowCount())
        return QString();
    const QString selite = model()->index(rivi, TositeViennit::SELITE).data(Qt::EditRole).toString();
    // "24 : PASS|..." tai pelkkä "24 :" (alv-rivillä ei tekstiä kaksoispisteen jälkeen)
    static const QRegularExpression etuliite(QStringLiteral("^\\s*([^:]+?)\\s+:(?:\\s|$)"));
    const QRegularExpressionMatch osuma = etuliite.match(selite);
    return osuma.hasMatch() ? osuma.captured(1) : QString();
}

void ViennitView::resizeEvent(QResizeEvent *event)
{
    QTableView::resizeEvent(event);
    sovitaSarakkeet();
}

void ViennitView::scrollContentsBy(int dx, int dy)
{
    QTableView::scrollContentsBy(dx, dy);
    // Ryhmänumerot piirretään viewportin reunaan: vieritetty kuva ei saa
    // jättää vanhoja numeroita näkyviin
    viewport()->update();
}

int ViennitView::vahimmaisLeveys(int sarake) const
{
    const QFontMetrics fm(font());
    switch (sarake) {
    case TositeViennit::PVM:
        return fm.horizontalAdvance(QStringLiteral("30.09.2026")) + 40;   // + kuvake
    case TositeViennit::TILI:
        // Tilin nimi näkyviin kokonaan (käyttäjän toive: 3 x aiempi leveys);
        // selite venyy jäljelle jäävään tilaan ja kapenee vastaavasti
        return 3 * ( fm.horizontalAdvance(QStringLiteral("2940 Palkkavelat")) + 16 );
    case TositeViennit::DEBET:
    case TositeViennit::KREDIT:
        return fm.horizontalAdvance(QStringLiteral("100 000,00 €")) + 16;
    case TositeViennit::ALV:
        return fm.horizontalAdvance(QStringLiteral("N 25,5 %")) + 16;
    case TositeViennit::LUOKKA:
        return 150;
    default:
        return 80;
    }
}

void ViennitView::sovitaSarakkeet()
{
    QHeaderView* otsake = horizontalHeader();
    if( !otsake || otsake->count() <= TositeViennit::TASMAYS || sovitetaan_ )
        return;
    const int tila = viewport()->width();
    if( tila < 300 )            // näkymä vasta rakentumassa
        return;
    sovitetaan_ = true;

    // Täsmäytys: kuvake + lyhyt merkintä ("Tarkistettava" tms.)
    const QFontMetrics fm(font());
    int tasmays = fm.horizontalAdvance(model() ? model()->headerData(TositeViennit::TASMAYS, Qt::Horizontal).toString() : QString());
    for( const QString& t : { TositeViennit::abkTilaTeksti(QStringLiteral("review")),
                              TositeViennit::abkTilaTeksti(QStringLiteral("not_booked")) })
        tasmays = qMax(tasmays, fm.horizontalAdvance(t) + 24 + 44);   // täsmäys- ja huutomerkkikuvake
    tasmays = qMax(tasmays + 16, 60);
    otsake->resizeSection(TositeViennit::TASMAYS, tasmays);
    otsake->resizeSection(TositeViennit::MATCHREASON, 90);

    const int syy = otsake->isSectionHidden(TositeViennit::MATCHREASON) ? 0 : 90;

    QList<int> muut;
    int toive = 0;
    for( int i = 0; i < otsake->count(); i++) {
        if( otsake->isSectionHidden(i) || i == TositeViennit::TASMAYS ||
            i == TositeViennit::MATCHREASON || i == TositeViennit::KUMPPANI )
            continue;
        if( !toivottuLeveys_.contains(i))
            toivottuLeveys_.insert(i, otsake->sectionSize(i));
        // Aiemmin liian kapeaksi tallentunut sarake palautetaan luettavaksi
        toivottuLeveys_[i] = qMax(toivottuLeveys_.value(i), vahimmaisLeveys(i));
        toive += toivottuLeveys_.value(i);
        muut.append(i);
    }

    const int kumppaniVahintaan = 160;
    const int kaytettavissa = tila - tasmays - syy - kumppaniVahintaan;
    const double kerroin = ( toive > kaytettavissa && toive > 0 ) ? qMax(0.4, double(kaytettavissa) / toive) : 1.0;
    int kaytetty = tasmays + syy;
    for( int i : muut ) {
        const int leveys = qMax(40, int(toivottuLeveys_.value(i) * kerroin));
        otsake->resizeSection(i, leveys);
        kaytetty += leveys;
    }
    // KUMPPANI takes whatever is left
    if( !otsake->isSectionHidden(TositeViennit::KUMPPANI) )
        otsake->resizeSection(TositeViennit::KUMPPANI, qMax(kumppaniVahintaan, tila - kaytetty));

    sovitetaan_ = false;
}

void ViennitView::paintEvent(QPaintEvent *event)
{
    QTableView::paintEvent(event);

    // CSV-tuonnissa yksi tosite voi sisältää monen eri alkuperäisen kuitin
    // vientejä peräkkäin. Alkuperäiset rivien väliset tyhjät rivit eivät
    // säily tuonnissa, joten piirretään näkyvä (katkoviiva + ryhmänumero)
    // raja aina kun selitteen "tositetunnus : ..." -etuliite vaihtuu --
    // tämä ei koske tavallista käsin kirjattua tositetta, koska sen
    // selitteessä ei ole tätä etuliitettä.
    if( !model() || model()->rowCount() < 2)
        return;

    QPainter painter(viewport());
    QPen kynä(palette().color(QPalette::Mid));
    kynä.setStyle(Qt::DashLine);

    // Ryhmänumero tummanpunaisena ja lihavoituna, jotta se erottuu (harmaa hukkui)
    const bool vaalea = palette().color(QPalette::Base).lightness() > 128;
    const QColor numeroVari = vaalea ? QColor(160, 0, 0) : QColor(255, 120, 120);
    QFont numeroFontti = font();
    numeroFontti.setBold(true);
    painter.setFont(numeroFontti);

    auto ryhmaTeksti = [this](int rivi, int nro) {
        const QString tunnus = tositetunnusEtuliite(rivi).trimmed();
        return ( !tunnus.isEmpty() && tunnus.length() <= 5 ) ? tunnus : QString::number(nro);
    };
    auto piirraNumero = [&](const QRect& alue, const QString& teksti) {
        // Tausta numeron alle, ettei se sekoitu päivämääräsarakkeen kuvakkeeseen
        const int leveys = painter.fontMetrics().horizontalAdvance(teksti) + 4;
        const QRect tausta(alue.left(), alue.top(), leveys, alue.height());
        painter.fillRect(tausta, palette().color(QPalette::Base));
        painter.setPen(numeroVari);
        painter.drawText(tausta, Qt::AlignCenter, teksti);
        return tausta.right();
    };

    QString edellinen = tositetunnusEtuliite(0);
    int ryhmaNro = 1;

    for(int rivi = 1; rivi < model()->rowCount(); rivi++)
    {
        const QString nykyinen = tositetunnusEtuliite(rivi);
        if( !nykyinen.isEmpty() && nykyinen != edellinen)
        {
            ryhmaNro++;
            const int y = rowViewportPosition(rivi);
            if( y >= 0 && y <= viewport()->height())
            {
                const int oikea = piirraNumero(QRect(2, y - 8, 40, 16), ryhmaTeksti(rivi, ryhmaNro));
                painter.setPen(kynä);
                painter.drawLine(oikea + 4, y, viewport()->width(), y);
            }
        }
        // Rivi ilman tunnusta ei katkaise ryhmää (muuten sama numero piirtyisi uudelleen)
        if( !nykyinen.isEmpty() )
            edellinen = nykyinen;
    }

    // Ensimmäinen ryhmä numeroidaan myös (1), kun ryhmiä on useampi
    if( ryhmaNro > 1 && !tositetunnusEtuliite(0).isEmpty()) {
        const int y = rowViewportPosition(0);
        if( y >= 0 && y <= viewport()->height())
            piirraNumero(QRect(2, y, 40, 16), ryhmaTeksti(0, 1));
    }
}

bool ViennitView::edit(const QModelIndex &index, EditTrigger trigger, QEvent *event)
{
    const int col = index.column();
    // Edited only through their popup dialogs; an inline editor would also swallow the double-click
    if( col == TositeViennit::SELITE || col == TositeViennit::TASMAYS || col == TositeViennit::MATCHREASON )
        return false;
    return QTableView::edit(index, trigger, event);
}

void ViennitView::mouseDoubleClickEvent(QMouseEvent *event)
{
    const QModelIndex index = indexAt(event->pos());
    if( index.isValid() ) {
        const int col = index.column();
        if( col == TositeViennit::SELITE || col == TositeViennit::TUOTTEET ) {
            naytaSelite(index.row());
            return;
        }
        if( col == TositeViennit::MATCHREASON )
            return;
        if( col == TositeViennit::TASMAYS ) {
            muokkaaTasmaysta(index.row());
            return;
        }
    }
    QTableView::mouseDoubleClickEvent(event);
}

void ViennitView::muokkaa(const QModelIndex &index)
{
    // Selite/Tuotteet/Matchreason: näytetään koko teksti (myös lukitulla tositteella)
    // Kaksoisklikkaus käsitellään mouseDoubleClickEvent:ssä; tämä polku on välilyönnille
    if( index.isValid() && (index.column() == TositeViennit::SELITE ||
                            index.column() == TositeViennit::TUOTTEET) ) {
        naytaSelite(index.row());
        return;
    }
    if( index.isValid() && index.column() == TositeViennit::MATCHREASON )
        return;
    // Täsmäys ja SM1 muokataan erikseen pilven rows-match-reitillä
    // (sallittu myös lukitulla kaudella; SM1-muutos opetetaan luokitteluun)
    if( index.isValid() && index.column() == TositeViennit::TASMAYS ) {
        muokkaaTasmaysta(index.row());
        return;
    }
    if(index.isValid() && tosite_->viennit()->muokattavissa()) {
        MuuMuokkausDlg dlg(this);
        TositeVienti vienti = tosite_->viennit()->vienti(index.row());
        dlg.muokkaa(vienti);
        if(dlg.exec() == QDialog::Accepted) {
            tosite_->viennit()->asetaVienti(index.row(), dlg.vienti());
        }
    }
}

void ViennitView::naytaSelite(int rivi)
{
    const QString selite = model()->index(rivi, TositeViennit::SELITE).data(Qt::EditRole).toString();

    // Tuotteet: json "items" tai selitteen items:-osat (TositeViennit::tuotteet)
    QStringList kaannosLista, alkuLista, muut;
    TositeViennit::tuotteet(tosite_->viennit()->vienti(rivi), &kaannosLista, &alkuLista, &muut);
    const QString kaannos = kaannosLista.join(QStringLiteral("; "));
    const QString alkuperainen = alkuLista.isEmpty() ? kaannos : alkuLista.join(QStringLiteral("; "));
    const auto riveiksi = [](const QString& tuotteet) {
        // Tuotteet erotetaan "; " -- yksi tuote riville
        return tuotteet.split(QStringLiteral("; ")).join(QLatin1Char('\n'));
    };

    QDialog dlg(this);
    dlg.setWindowTitle(tr("Selite"));
    QVBoxLayout* leiska = new QVBoxLayout(&dlg);
    auto teksti = [&dlg](const QString& sisalto) {
        QPlainTextEdit* t = new QPlainTextEdit(sisalto, &dlg);
        t->setReadOnly(true);
        t->setLineWrapMode(QPlainTextEdit::WidgetWidth);
        return t;
    };
    auto otsikko = [&dlg](const QString& nimi) {
        return new QLabel(QStringLiteral("<b>%1</b>").arg(nimi.toHtmlEscaped()), &dlg);
    };
    const QModelIndex seliteIndex = model()->index(rivi, TositeViennit::SELITE);
    QPlainTextEdit* seliteMuokkain = nullptr;
    if( kaannos.isEmpty() ) {
        seliteMuokkain = teksti(selite);
        if( tosite_->viennit()->muokattavissa() )
            seliteMuokkain->setReadOnly(false);
        leiska->addWidget(seliteMuokkain, 1);
    } else {
        QHBoxLayout* tuoteRivi = new QHBoxLayout;
        tuoteRivi->addWidget(otsikko(tr("Tuotteet")));
        tuoteRivi->addStretch();
        QComboBox* kieliValinta = new QComboBox(&dlg);
        kieliValinta->addItem(tr("Käyttöliittymän kieli"), QString());
        kieliValinta->addItem(tr("Alkuperäinen kieli"), QStringLiteral("orig"));
        for( const auto& k : ViennitView::tuoteKielet() )
            kieliValinta->addItem(k.second, k.first);
        const int nykyinen = kieliValinta->findData(TositeViennit::tuoteNayttoKieli());
        kieliValinta->setCurrentIndex(nykyinen >= 0 ? nykyinen : 0);
        tuoteRivi->addWidget(kieliValinta);
        leiska->addLayout(tuoteRivi);
        const TositeVienti vienti = tosite_->viennit()->vienti(rivi);
        auto tuotteetKielella = [vienti](const QString& valinta) {
            QStringList k, a;
            TositeViennit::tuotteet(vienti, &k, &a, nullptr, valinta.isNull() ? QStringLiteral("") : valinta);
            return k.join(QStringLiteral("; "));
        };
        QPlainTextEdit* tuoteTeksti = teksti(riveiksi(tuotteetKielella(kieliValinta->currentData().toString())));
        leiska->addWidget(tuoteTeksti, 1);
        connect(kieliValinta, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [=](int) {
            tuoteTeksti->setPlainText(riveiksi(tuotteetKielella(kieliValinta->currentData().toString())));
        });
        leiska->addWidget(otsikko(tr("Muut tiedot")));
        leiska->addWidget(teksti(muut.join(QLatin1Char('\n'))), 1);
    }
    const bool muokattava = seliteMuokkain && !seliteMuokkain->isReadOnly();
    QDialogButtonBox* napit = new QDialogButtonBox(
        muokattava ? (QDialogButtonBox::Ok | QDialogButtonBox::Cancel) : QDialogButtonBox::Close, &dlg);
    connect(napit, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(napit, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    leiska->addWidget(napit);
    dlg.resize(760, 480);
    if( dlg.exec() == QDialog::Accepted && muokattava ) {
        const QString uusi = seliteMuokkain->toPlainText();
        if( uusi != selite )
            model()->setData(seliteIndex, uusi, Qt::EditRole);
    }
}


void ViennitView::naytaTuotteet(QWidget *parent, const QVariantList &items)
{
    const QVariantMap rivi{{QStringLiteral("items"), items}};
    auto teksti = [rivi](const QString& valinta) {
        QStringList nimet;
        TositeViennit::tuotteet(rivi, &nimet, nullptr, nullptr, valinta.isNull() ? QStringLiteral("") : valinta);
        return nimet.join(QLatin1Char('\n'));
    };

    QDialog dlg(parent);
    dlg.setWindowTitle(tr("Tuotteet"));
    QVBoxLayout* leiska = new QVBoxLayout(&dlg);
    QHBoxLayout* kieliRivi = new QHBoxLayout;
    kieliRivi->addStretch();
    QComboBox* kieli = new QComboBox(&dlg);
    kieli->addItem(tr("Käyttöliittymän kieli"), QString());
    kieli->addItem(tr("Alkuperäinen kieli"), QStringLiteral("orig"));
    for( const auto& k : tuoteKielet() )
        kieli->addItem(k.second, k.first);
    const int nykyinen = kieli->findData(TositeViennit::tuoteNayttoKieli());
    kieli->setCurrentIndex(nykyinen >= 0 ? nykyinen : 0);
    kieliRivi->addWidget(kieli);
    leiska->addLayout(kieliRivi);
    QPlainTextEdit* lista = new QPlainTextEdit(teksti(kieli->currentData().toString()), &dlg);
    lista->setReadOnly(true);
    leiska->addWidget(lista, 1);
    connect(kieli, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [=](int) {
        lista->setPlainText(teksti(kieli->currentData().toString()));
    });
    QDialogButtonBox* napit = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    connect(napit, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    leiska->addWidget(napit);
    dlg.resize(520, 380);
    dlg.exec();
}

void ViennitView::avaaTasmays()
{
    if( !tosite_ || !tosite_->viennit()->rowCount())
        return;
    int rivi = currentIndex().isValid() ? currentIndex().row() : -1;
    if( rivi < 0 ) {
        for( int i = 0; i < tosite_->viennit()->rowCount(); ++i ) {
            const TositeVienti v = tosite_->viennit()->vienti(i);
            if( v.debetEuro() || v.kreditEuro() ) { rivi = i; break; }
        }
    }
    muokkaaTasmaysta( rivi < 0 ? 0 : rivi );
}

void ViennitView::muokkaaTasmaysta(int rivi)
{
    const TositeVienti vienti = tosite_->viennit()->vienti(rivi);
    if( !tosite_->id() || !vienti.id() ) {
        QMessageBox::information(this, tr("Täsmäytys"),
                                 tr("Tallenna tosite ennen täsmäytyksen muokkaamista."));
        return;
    }
    if( tosite_->muutettu() ) {
        QMessageBox::information(this, tr("Täsmäytys"),
                                 tr("Tositteessa on tallentamattomia muutoksia. Tallenna tai peru ne ensin."));
        return;
    }

    // Täsmäytys tehdään tositeryhmittäin (票据): samat abkDoc-arvot, tai koko
    // tosite kun abkDoc puuttuu tai on "-" (sama sääntö kuin pilvessä; arvoa
    // ei trimmata). Täsmäytyskoodia ei kirjoiteta käsin.
    auto ryhmaTunnus = [](const TositeVienti& v) {
        const QString d = v.abkDoc();
        return d == QLatin1String("-") ? QString() : d;
    };
    const QString ryhma = ryhmaTunnus(vienti);
    const int tositeId = tosite_->id();

    // Tarkistettava asiakirja: ensin mahdollisuus kuitata se tarkistetuksi
    if( TositeViennit::abkTila(vienti) == QLatin1String("review")) {
        QMessageBox kysymys(QMessageBox::Question, tr("Tarkistettava"),
                            TositeViennit::abkTilaVihje(vienti) + QStringLiteral("\n\n")
                            + tr("Onko tämä asiakirja tarkistettu?"), QMessageBox::NoButton, this);
        QPushButton* kuittaa = kysymys.addButton(tr("Tarkistettu"), QMessageBox::AcceptRole);
        QPushButton* tasmays = kysymys.addButton(tr("Täsmäytys..."), QMessageBox::ActionRole);
        kysymys.addButton(QMessageBox::Cancel);
        kysymys.exec();
        if( kysymys.clickedButton() == kuittaa) {
            KpKysely* kysely = kpk(QStringLiteral("/tositteet/%1/review-confirm").arg(tositeId), KpKysely::POST);
            if( !kysely) return;
            QPointer<Tosite> tosite(tosite_);
            const QString doc = vienti.abkDoc().isEmpty() ? QStringLiteral("-") : vienti.abkDoc();
            connect(kysely, &KpKysely::vastaus, this, [tosite, tositeId, doc](QVariant*) {
                // Vain kuitatun asiakirjan rivit päivitetään, koko tositetta ei ladata
                if( tosite && tosite->id() == tositeId)
                    tosite->kuittaaTarkistus(doc);
            });
            connect(kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys) {
                QMessageBox::critical(this, tr("Tarkistettava"),
                                      tr("Kuittaus epäonnistui.\n%1 %2").arg(koodi).arg(selitys));
            });
            kysely->kysy(QVariantMap{{"docs", QStringList{doc}}});
            return;
        }
        if( kysymys.clickedButton() != tasmays)
            return;
    }
    QList<TositeVienti> ryhmanRivit;
    QVariantList ryhmanTiedot;
    qlonglong ryhmaSnt = 0;
    QStringList koodit;
    QStringList kumppanit;
    QString syy;
    int sm1Rivit = 0, rahaRivit = 0;
    qlonglong debetSnt = 0, kreditSnt = 0;
    for( const TositeVienti& v : tosite_->viennit()->viennit()) {
        if( ryhmaTunnus(v) != ryhma ) continue;
        ryhmanRivit.append(v);
        ryhmanTiedot.append(QVariantMap(v));
        const QString kumppani = v.kumppaniNimi().trimmed();
        if (!kumppani.isEmpty() && !kumppanit.contains(kumppani))
            kumppanit.append(kumppani);
        if( v.value("specialMarker1").toString().trimmed().compare(QStringLiteral("SM1"), Qt::CaseInsensitive) != 0 ) {
            debetSnt += v.debetEuro().cents();
            kreditSnt += v.kreditEuro().cents();
        }
        for( const QString& k : v.value("matchCode").toString().split(" || ", Qt::SkipEmptyParts))
            if( !koodit.contains(k.trimmed())) koodit.append(k.trimmed());
        if( syy.isEmpty()) syy = TositeViennit::tasmaysSyyTeksti(v);
        // Pilven sääntö: ryhmä ohitetaan vain, jos KAIKKI sen rivit ovat SM1
        rahaRivit++;
        if( v.value("specialMarker1").toString().trimmed().compare(QStringLiteral("SM1"), Qt::CaseInsensitive) == 0)
            sm1Rivit++;
    }
    const bool kaikkiSm1 = rahaRivit > 0 && sm1Rivit == rahaRivit;
    if (kumppanit.isEmpty() && ryhma.isEmpty()) {
        const QString kumppani = tosite_->kumppaninimi().trimmed();
        if (!kumppani.isEmpty())
            kumppanit.append(kumppani);
    }
    const MatchSide omaPuoli = matchGroupSide(ryhmanTiedot, ryhma, tosite_->tyyppi());
    // Bank rows are offered every non-bank group; all other rows are offered bank groups
    const bool omaPankki = omaPuoli == MatchSide::Bank;
    const auto kelpaa = [omaPankki](MatchSide puoli) {
        return omaPankki ? puoli != MatchSide::Bank : puoli == MatchSide::Bank;
    };
    // Ryhmän summa kuten pilvessä: ei-SM1-rivien debet- ja kreditsummasta suurempi
    ryhmaSnt = qMax(debetSnt, kreditSnt);

    QDialog dlg(this);
    dlg.setWindowTitle(tr("Täsmäytys"));
    QVBoxLayout* leiska = new QVBoxLayout(&dlg);
    leiska->addWidget(new QLabel(tr("Ryhmä: %1")
                                 .arg(ryhma.isEmpty() ? tr("koko tosite") : ryhma), &dlg));
    if (!kumppanit.isEmpty()) {
        QLabel* kumppaniLabel = new QLabel(tr("Kumppani") + QStringLiteral(": ") +
                                          kumppanit.join(QStringLiteral(" / ")), &dlg);
        kumppaniLabel->setTextFormat(Qt::PlainText);
        kumppaniLabel->setWordWrap(true);
        leiska->addWidget(kumppaniLabel);
    }

    // SM1 koko ryhmälle; sekaryhmä näytetään osittain valittuna
    QCheckBox* sm1 = new QCheckBox(tr("Tälle riville ei tehdä pankkitäsmäytystä"), &dlg);
    const Qt::CheckState sm1Alku = kaikkiSm1 ? Qt::Checked : (sm1Rivit > 0 ? Qt::PartiallyChecked : Qt::Unchecked);
    sm1->setTristate(sm1Alku == Qt::PartiallyChecked);
    sm1->setCheckState(sm1Alku);
    leiska->addWidget(sm1);

    // Batch: apply SM1 to all same-counterparty items in the unmatched queue
    const QString batchKumppani = kumppanit.isEmpty() ? QString() : kumppanit.first();
    int batchKumppaniId = 0;      // Kumppani.id of that counterparty, if known
    for( const TositeVienti& v : ryhmanRivit )
        if( v.kumppaniNimi().trimmed() == batchKumppani && v.kumppaniId() > 0 ) { batchKumppaniId = v.kumppaniId(); break; }
    QCheckBox* batchSm1 = new QCheckBox(tr("Merkitse kaikki saman kumppanin täsmäämättömät täsmäytysjonossa ei täsmäytettäviksi"), &dlg);
    batchSm1->setVisible(!batchKumppani.isEmpty());
    batchSm1->setEnabled(!batchKumppani.isEmpty() && sm1Alku != Qt::Checked);
    leiska->addWidget(batchSm1);

    leiska->addWidget(new QLabel(tr("Täsmäytyskoodi"), &dlg));
    QLineEdit* koodi = new QLineEdit(koodit.join(QStringLiteral(" || ")), &dlg);
    koodi->setReadOnly(true);
    leiska->addWidget(koodi);
    QLabel* syyLabel = nullptr;
    if( !syy.isEmpty()) {
        // Format document: reason into human-readable form
        QString syyNaytto = syy;
        if( syy.startsWith(QLatin1String("document:")) ) {
            QStringList osat;
            for( const QString& kv : syy.mid(9).split(QLatin1Char(',')) ) {
                if( kv.startsWith(QLatin1String("partner=")) )
                    osat << kv.mid(8);
                else if( kv.startsWith(QLatin1String("doc=")) )
                    osat << (tr("Tosite") + QStringLiteral(" ") + kv.mid(4));
            }
            if( !osat.isEmpty() ) syyNaytto = osat.join(QStringLiteral(", "));
        }
        syyLabel = new QLabel(tr("Täsmäytyksen peruste") + QStringLiteral(": ") + syyNaytto, &dlg);
        syyLabel->setWordWrap(true);
        syyLabel->setToolTip(syy);
        leiska->addWidget(syyLabel);
    }

    // Vastapuoli: pankkitositteella näytetään täsmätyt laskut/kuitit, muilla
    // täsmätty pankkitapahtuma (GET /match/counterpart, pilvi ratkaisee koodin)
    QString vastaKoodi;
    for( const QString& k : std::as_const(koodit) )
        if( !k.trimmed().isEmpty() ) { vastaKoodi = k.trimmed(); break; }
    if( !vastaKoodi.isEmpty() && tositeId > 0 ) {
        QLabel* vastaOtsikko = new QLabel(omaPankki ? tr("Täsmätyt tositteet") : tr("Täsmätty pankkitapahtuma"), &dlg);
        QFont lihava = vastaOtsikko->font(); lihava.setBold(true);
        vastaOtsikko->setFont(lihava);
        leiska->addWidget(vastaOtsikko);
        QTreeWidget* vastaPuu = new QTreeWidget(&dlg);
        vastaPuu->setColumnCount(5);
        vastaPuu->setHeaderLabels({ tr("Vastapuoli"), tr("Tili"), tr("Debet"), tr("Kredit"), tr("Täsmäytyksen peruste") });
        vastaPuu->setRootIsDecorated(true);
        vastaPuu->setMinimumHeight(140);
        vastaPuu->setUniformRowHeights(true);
        QTreeWidgetItem* latautuu = new QTreeWidgetItem(vastaPuu, { tr("Ladataan...") });
        Q_UNUSED(latautuu)
        leiska->addWidget(vastaPuu);
        QPushButton* avaaNappi = new QPushButton(QIcon(":/pic/lucide/file-text.svg"), tr("Avaa tosite"), &dlg);
        avaaNappi->setEnabled(false);
        QHBoxLayout* avaaRivi = new QHBoxLayout;
        avaaRivi->addStretch();
        avaaRivi->addWidget(avaaNappi);
        leiska->addLayout(avaaRivi);

        auto valittuTosite = [vastaPuu]() -> int {
            QTreeWidgetItem* i = vastaPuu->currentItem();
            while( i && i->parent() ) i = i->parent();
            return i ? i->data(0, Qt::UserRole).toInt() : 0;
        };
        connect(vastaPuu, &QTreeWidget::currentItemChanged, &dlg, [avaaNappi, valittuTosite] {
            avaaNappi->setEnabled(valittuTosite() > 0);
        });
        // Modaalinen dialogi estäisi uuden ikkunan käytön: suljetaan ensin,
        // avataan tosite vasta kun dialogi on poissa
        auto avaa = [&dlg, valittuTosite] {
            const int id = valittuTosite();
            if( id <= 0 ) return;
            QTimer::singleShot(0, qApp, [id] {
                LisaIkkuna* ikkuna = new LisaIkkuna;
                ikkuna->kirjaa(id, -1, QList<int>(), KirjausSivu::PALATAAN_AINA);     // naytaTosite() loisi toisen ikkunan
            });
            dlg.reject();
        };
        connect(avaaNappi, &QPushButton::clicked, &dlg, avaa);
        connect(vastaPuu, &QTreeWidget::itemDoubleClicked, &dlg, avaa);

        QPointer<QTreeWidget> puuP(vastaPuu);
        QPointer<QLabel> syyP(syyLabel);
        QPointer<QDialog> vastaDlg(&dlg);
        KpKysely* vastaKysely = kpk(QStringLiteral("/match/counterpart"));
        vastaKysely->lisaaAttribuutti(QStringLiteral("tosite"), tositeId);
        vastaKysely->lisaaAttribuutti(QStringLiteral("koodi"), vastaKoodi);
        connect(vastaKysely, &KpKysely::vastaus, &dlg, [puuP, syyP, vastaDlg, leiska](QVariant* data) {
            if( !puuP ) return;
            const QVariantMap vastaus = data ? data->toMap() : QVariantMap();
            puuP->clear();
            const QString teksti = vastaus.value("matchReasonText").toString();
            if( !teksti.isEmpty() ) {
                const QString kuka = vastaus.value("matchedByUser").toString();
                const QDateTime milloin = QDateTime::fromString(vastaus.value("matchedAt").toString(), Qt::ISODate);
                QString lisa;
                if( !kuka.isEmpty() || milloin.isValid() )
                    lisa = QStringLiteral(" (") + QStringList{ kuka, milloin.isValid() ? QLocale().toString(milloin.toLocalTime(), QLocale::ShortFormat) : QString() }
                            .filter(QRegularExpression(QStringLiteral("\\S"))).join(QStringLiteral(", ")) + QStringLiteral(")");
                if( syyP )
                    syyP->setText(tr("Täsmäytyksen peruste") + QStringLiteral(": ") + teksti + lisa);
                else if( vastaDlg ) {
                    QLabel* uusi = new QLabel(tr("Täsmäytyksen peruste") + QStringLiteral(": ") + teksti + lisa, vastaDlg);
                    uusi->setWordWrap(true);
                    leiska->insertWidget(leiska->indexOf(puuP) - 1, uusi);
                }
            }
            const QVariantList vastapuolet = vastaus.value("counterparts").toList();
            if( vastapuolet.isEmpty() ) {
                new QTreeWidgetItem(puuP, { tr("Ei täsmättyä vastapuolta") });
                return;
            }
            for( const QVariant& vv : vastapuolet ) {
                const QVariantMap v = vv.toMap();
                const QDate pvm = QDate::fromString(v.value("pvm").toString(), Qt::ISODate);
                const QString tunnus = v.value("tunnus").toString();
                const QString kumppani = v.value("kumppani").toMap().value("nimi").toString();
                // Tosite omalle rivilleen: tunnus · päivä · täsmätty summa
                const bool rajattu = v.value("restricted").toBool();
                QStringList otsikko{ tunnus.isEmpty() ? QString() : tr("Tosite %1").arg(tunnus),
                                     pvm.isValid() ? pvm.toString(QStringLiteral("d.M.yyyy")) : QString(),
                                     tr("Täsmätty %1").arg(Euro::fromVariant(v.value("matchedAmount")).display(true)) };
                if( rajattu ) otsikko << tr("Luonnos tai poistettu tosite");
                otsikko.removeAll(QString());
                QTreeWidgetItem* ylarivi = new QTreeWidgetItem(puuP);
                ylarivi->setText(0, otsikko.join(QStringLiteral(" · ")));
                ylarivi->setData(0, Qt::UserRole, rajattu ? 0 : v.value("tosite").toInt());
                QFont ylaFontti = ylarivi->font(0); ylaFontti.setBold(true);
                ylarivi->setFont(0, ylaFontti);
                // Peruste tositteen riville (vastapuolikohtainen, muuten koko ryhmän)
                QString peruste = v.value("matchReasonText").toString();
                if( peruste.isEmpty() ) peruste = vastaus.value("matchReasonText").toString();
                // Lyhyt muoto täsmänneistä kriteereistä: "Automaattinen: viite + summa"
                const QString kuka = (v.value("matchedBy").toString().isEmpty() ? vastaus.value("matchedBy") : v.value("matchedBy")).toString();
                QVariantList kriteerit = v.value("criteria").toList();
                if( kriteerit.isEmpty() ) kriteerit = vastaus.value("criteria").toList();
                QStringList osat;
                for( const QVariant& kv : std::as_const(kriteerit) ) {
                    const QVariantMap k = kv.toMap();
                    if( !k.value("ok").toBool() ) continue;
                    const QString avain = k.value("key").toString();
                    if( avain == QLatin1String("reference") ) osat << tr("viite");
                    else if( avain == QLatin1String("amount") ) osat << tr("summa");
                    else if( avain == QLatin1String("date") ) osat << tr("päivä");
                    else if( avain == QLatin1String("partner") ) osat << tr("nimi");
                    else if( avain == QLatin1String("iban") ) osat << tr("IBAN");
                }
                QString lyhyt;
                if( kuka == QLatin1String("manual") )
                    lyhyt = tr("Käsin yhdistetty");
                else if( !osat.isEmpty() )
                    lyhyt = tr("Automaattinen: %1").arg(osat.join(QStringLiteral(" + ")));
                else
                    lyhyt = peruste;
                ylarivi->setText(4, lyhyt);
                ylarivi->setToolTip(4, peruste);
                if( rajattu )
                    continue;
                for( const QVariant& rv : v.value("rows").toList() ) {
                    const QVariantMap r = rv.toMap();
                    QTreeWidgetItem* ri = new QTreeWidgetItem(ylarivi);
                    ri->setText(0, kumppani);       // vastapuolen nimi rivin alussa
                    ri->setText(1, QStringLiteral("%1 %2").arg(r.value("tili").toString(), r.value("tiliNimi").toString()).trimmed());
                    const Euro debet = Euro::fromVariant(r.value("debet"));
                    const Euro kredit = Euro::fromVariant(r.value("kredit"));
                    if( debet ) ri->setText(2, debet.display(true));
                    if( kredit ) ri->setText(3, kredit.display(true));
                    ri->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
                    ri->setTextAlignment(3, Qt::AlignRight | Qt::AlignVCenter);
                }
                ylarivi->setExpanded(true);
            }
            for( int c = 0; c < 4; c++ ) puuP->resizeColumnToContents(c);
            if( puuP->topLevelItemCount() == 1 )
                puuP->setCurrentItem(puuP->topLevelItem(0));
        });
        connect(vastaKysely, &KpKysely::virhe, &dlg, [puuP](int, const QString& selitys, QVariant vastaus) {
            if( !puuP ) return;
            puuP->clear();
            const QVariantMap m = vastaus.toMap();
            QString viesti = m.value("message").toString();
            if( viesti.isEmpty() ) viesti = selitys;
            if( viesti.isEmpty() ) viesti = Kielet::jarjestelmaIlmoitus(m.value("code").toString());
            new QTreeWidgetItem(puuP, { tr("Vastapuolta ei voitu ladata: %1").arg(viesti) });
        });
        vastaKysely->kysy();
    }

    QDialogButtonBox* napit = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dlg);
    QPushButton* tallennaNappi = napit->button(QDialogButtonBox::Save);
    tallennaNappi->setEnabled(false);      // vain SM1-muutokselle

    QPointer<Tosite> tosite(tosite_);
    // Lataus vain jos sama tosite on yhä auki eikä siinä ole uusia muutoksia
    auto lataaUudelleen = [tosite, tositeId] {
        if( tosite && tosite->id() == tositeId && !tosite->muutettu())
            tosite->lataa(tositeId);
    };
    auto virheTeksti = [this](const QVariant& vastaus, const QString& selitys) {
        const QVariantMap m = vastaus.toMap();
        const QString koodi = m.value("code", m.value("errorCode")).toString().toLower();
        if( koodi == QLatin1String("match_amounts_differ"))
            return tr("Summat eivät täsmää (%1 / %2).")
                    .arg(Euro::fromCents(m.value("aCents").toLongLong()).display(),
                         Euro::fromCents(m.value("bCents").toLongLong()).display());
        if( koodi == QLatin1String("match_group_already_matched"))
            return tr("Ryhmä on jo täsmätty.");
        if( koodi == QLatin1String("match_code_not_manual"))
            return tr("Automaattista täsmäytystä ei voi purkaa.");
        if( koodi == QLatin1String("match_settle_failed"))
            return tr("Laskun kuittaus maksetuksi epäonnistui, mitään ei tallennettu.");
        if( koodi == QLatin1String("match_unlink_closed_period"))
            return tr("Purku koskisi lukittua kautta, eikä sitä voi tehdä.");
        return selitys;
    };
    // Pyynnön ajaksi kaikki toiminnot pois, ettei kahta muutosta lähde rinnakkain
    QList<QWidget*> toiminnot { sm1, batchSm1, tallennaNappi, napit->button(QDialogButtonBox::Cancel) };
    auto kiire = std::make_shared<bool>(false);
    auto kiireinen = [&toiminnot, kiire, sm1, sm1Alku, tallennaNappi](bool k) {
        *kiire = k;
        for( QWidget* w : toiminnot ) if( w ) w->setEnabled(!k);
        // Tallenna vain jos SM1-valinta todella muuttui
        if( !k )
            tallennaNappi->setEnabled(sm1->checkState() != sm1Alku && sm1->checkState() != Qt::PartiallyChecked);
    };
    // Esc ja ikkunan sulkeminen eivät hylkää ikkunaa kesken pyynnön
    dlg.installEventFilter(new KiireSuodin(kiire, &dlg));

    QTreeWidget* lista = nullptr;

    // Maksettu lasku (avoin erä kuitattu) on täsmätty ilman koodia:
    // ei tarjota uutta täsmäytystä (sama sääntö kuin pilven matchStatus)
    const bool maksettu = koodit.isEmpty() && tosite_->viennit()->ryhmaTasmatty(vienti);
    QStringList kasinKoodit;
    for( const QString& k : koodit)
        if( k.startsWith(QLatin1String("B:manual-")))
            kasinKoodit.append(k);

    if( maksettu ) {
        QLabel* maksettuLabel = new QLabel(tr("Lasku on maksettu, joten se on täsmätty."), &dlg);
        maksettuLabel->setWordWrap(true);
        leiska->addWidget(maksettuLabel);
    } else if( !koodit.isEmpty()) {
        // Jo täsmätty: vain purku. Koodit puretaan peräkkäin; osittaisen
        // onnistumisen jälkeenkin tosite ladataan uudelleen.
        QPushButton* puraNappi = new QPushButton(QIcon(":/pic/lucide/unlink-red.svg"), tr("Pura täsmäytys"), &dlg);
        leiska->addWidget(puraNappi, 0, Qt::AlignLeft);
        toiminnot.append(puraNappi);
        connect(puraNappi, &QPushButton::clicked, &dlg, [&dlg, koodit, lataaUudelleen, virheTeksti, kiireinen, this] {
            kiireinen(true);
            auto jono = std::make_shared<QStringList>(koodit);
            auto onnistui = std::make_shared<bool>(false);
            auto seuraava = std::make_shared<std::function<void()>>();
            std::weak_ptr<std::function<void()>> heikko = seuraava;   // ei viittaussykliä
            QPointer<QDialog> dlgP(&dlg);
            *seuraava = [jono, onnistui, heikko, dlgP, lataaUudelleen, virheTeksti, kiireinen, this] {
                if( jono->isEmpty()) {
                    lataaUudelleen();
                    if( dlgP ) dlgP->accept();
                    return;
                }
                auto vahva = heikko.lock();   // pidetään elossa pyynnön ajan
                KpKysely* kysely = kpk(QStringLiteral("/match/unlink"), KpKysely::POST);
                connect(kysely, &KpKysely::vastaus, this, [jono, onnistui, vahva](QVariant*) {
                    jono->removeFirst();
                    *onnistui = true;
                    if( vahva && *vahva ) (*vahva)();
                });
                connect(kysely, &KpKysely::virhe, this, [onnistui, dlgP, lataaUudelleen, virheTeksti, kiireinen, this](int, const QString& selitys, QVariant vastaus) {
                    if( *onnistui ) lataaUudelleen();
                    QMessageBox::warning(this, tr("Täsmäytys"), tr("Täsmäytys epäonnistui: %1").arg(virheTeksti(vastaus, selitys)));
                    if( dlgP ) {
                        if( *onnistui ) dlgP->accept();
                        else kiireinen(false);
                    }
                });
                kysely->kysy(QVariantMap{{"matchCode", jono->first()}});
            };
            (*seuraava)();
        });
    } else if( !kaikkiSm1 ) {
        // Ehdokkaat: kuukauden täsmäämättömät ryhmät pilvestä
        leiska->addWidget(new QLabel(tr("Valitse täsmäytettävät tositteet"), &dlg));
        QHBoxLayout* kuuRivi = new QHBoxLayout();
        kuuRivi->addWidget(new QLabel(tr("Kuukausi"), &dlg));
        // Month holder stays hidden; the user steps with arrows or picks from a calendar
        const QDate alkuPvm = vienti.pvm().isValid() ? vienti.pvm() : QDate::currentDate();
        QDateEdit* kuukausi = new QDateEdit(QDate(alkuPvm.year(), alkuPvm.month(), 1), &dlg);
        kuukausi->setVisible(false);
        QToolButton* edellinenKk = new QToolButton(&dlg);
        edellinenKk->setIcon(QIcon(QStringLiteral(":/pic/lucide/chevron-left.svg")));
        KuukausiValitsin* kuuNappi = new KuukausiValitsin(&dlg);
        kuuNappi->asetaKuukausi(kuukausi->date());
        QToolButton* seuraavaKk = new QToolButton(&dlg);
        seuraavaKk->setIcon(QIcon(QStringLiteral(":/pic/lucide/chevron-right.svg")));
        connect(kuuNappi, &KuukausiValitsin::kuukausiVaihtui, &dlg, [kuukausi](const QDate& kk) { kuukausi->setDate(kk); });
        connect(kuukausi, &QDateEdit::dateChanged, &dlg, [kuuNappi](const QDate& pvm) { kuuNappi->asetaKuukausi(pvm); });
        connect(edellinenKk, &QToolButton::clicked, &dlg, [kuukausi] { kuukausi->setDate(kuukausi->date().addMonths(-1)); });
        connect(seuraavaKk, &QToolButton::clicked, &dlg, [kuukausi] { kuukausi->setDate(kuukausi->date().addMonths(1)); });
        kuuRivi->addWidget(edellinenKk);
        kuuRivi->addWidget(kuuNappi);
        kuuRivi->addWidget(seuraavaKk);
        kuuRivi->addStretch(1);
        leiska->addLayout(kuuRivi);
        QLabel* ohje = new QLabel(tr("Näytetään vain täsmäämättömät. Sama summa ensin."), &dlg);
        ohje->setWordWrap(true);
        leiska->addWidget(ohje);

        lista = new QTreeWidget(&dlg);
        lista->setHeaderLabels({ tr("Pvm"), tr("Tosite"), tr("Tili"), tr("Kumppani"), tr("Selite"), tr("Summa") });
        lista->setRootIsDecorated(true);
        lista->header()->setSectionResizeMode(4, QHeaderView::Stretch);
        leiska->addWidget(lista, 1);

        QHBoxLayout* alaRivi = new QHBoxLayout();
        QLabel* valittuLabel = new QLabel(&dlg);
        QLabel* erotusLabel = new QLabel(&dlg);
        alaRivi->addWidget(valittuLabel);
        alaRivi->addSpacing(20);
        alaRivi->addWidget(erotusLabel);
        alaRivi->addStretch();
        QPushButton* tasmaaNappi = new QPushButton(QIcon(":/pic/lucide/link.svg"), tr("Täsmäytä"), &dlg);
        tasmaaNappi->setEnabled(false);
        alaRivi->addWidget(tasmaaNappi);
        leiska->addLayout(alaRivi);
        toiminnot.append(lista);
        toiminnot.append(edellinenKk);
        toiminnot.append(kuuNappi);
        toiminnot.append(seuraavaKk);

        auto valitut = [lista](QStringList* esikatselu = nullptr) {
            QVariantList b;
            qlonglong summa = 0;
            for( QTreeWidgetItemIterator it(lista); *it; ++it)
                if( ((*it)->flags() & Qt::ItemIsUserCheckable) && (*it)->checkState(0) == Qt::Checked) {
                    b.append(QVariantMap{{"tositeId", (*it)->data(0, Qt::UserRole).toInt()},
                                         {"group", (*it)->data(0, Qt::UserRole + 1).toString()}});
                    summa += (*it)->data(0, Qt::UserRole + 2).toLongLong();
                    if (esikatselu) {
                        const QString kumppani = (*it)->text(3).trimmed();
                        const QString tunnus = (*it)->text(1);
                        esikatselu->append(kumppani.isEmpty() ? tunnus
                                           : QStringLiteral("%1 · %2").arg(tunnus, kumppani));
                    }
                }
            return qMakePair(b, summa);
        };
        // Täsmäytys ja SM1 eivät lähde yhtä aikaa: valinnat sulkevat toisensa
        auto paivitaValinta = [valitut, valittuLabel, erotusLabel, koodi, tasmaaNappi, sm1, sm1Alku, ryhmaSnt, lista, kiire, this] {
            QStringList esikatselu;
            const auto v = valitut(&esikatselu);
            koodi->setText(esikatselu.join(QStringLiteral(" + ")));
            valittuLabel->setText(tr("Valittu %1 / tarvitaan %2")
                                  .arg(Euro::fromCents(v.second).display(), Euro::fromCents(ryhmaSnt).display()));
            erotusLabel->setText(tr("Erotus: %1").arg(Euro::fromCents(v.second - ryhmaSnt).display(true)));
            if( *kiire ) {      // pyyntö kesken: ei avata ohjaimia uudelleen
                tasmaaNappi->setEnabled(false);
                sm1->setEnabled(false);
                lista->setEnabled(false);
                return;
            }
            const bool sm1Muuttunut = sm1->checkState() != sm1Alku;
            tasmaaNappi->setEnabled(!v.first.isEmpty() && !sm1Muuttunut);
            sm1->setEnabled(v.first.isEmpty());
            lista->setEnabled(!sm1Muuttunut);
        };
        connect(lista, &QTreeWidget::itemChanged, &dlg, [paivitaValinta](QTreeWidgetItem*, int) { paivitaValinta(); });
        connect(sm1, &QCheckBox::checkStateChanged, &dlg, [paivitaValinta](Qt::CheckState) { paivitaValinta(); });

        // Vain viimeisimmän kuukausihaun vastaus näytetään
        auto hakuNro = std::make_shared<int>(0);
        QPointer<QTreeWidget> listaP(lista);
        auto lataaKuukausi = [listaP, kuukausi, ryhma, tositeId, ryhmaSnt, kelpaa, omaPankki, paivitaValinta, hakuNro, this] {
            if( !listaP ) return;
            const int nro = ++(*hakuNro);
            listaP->clear();
            paivitaValinta();
            QTreeWidgetItem* odota = new QTreeWidgetItem(listaP.data(), { tr("Ladataan…") });
            odota->setFlags(Qt::NoItemFlags);
            KpKysely* kysely = kpk(QStringLiteral("/match/unmatched"));
            kysely->lisaaAttribuutti("month", kuukausi->date().toString(QStringLiteral("yyyy-MM")));
            kysely->lisaaAttribuutti("side", omaPankki ? QStringLiteral("document") : QStringLiteral("bank"));
            connect(kysely, &KpKysely::vastaus, this, [listaP, ryhma, tositeId, ryhmaSnt, kelpaa, paivitaValinta, hakuNro, nro, this](QVariant* data) {
                if( !listaP || nro != *hakuNro ) return;
                auto nayta = [listaP, ryhmaSnt, paivitaValinta, hakuNro, nro](QList<QVariantMap> rivit, const QString& virhe) {
                    if( !listaP || nro != *hakuNro ) return;
                    QTreeWidget* lista = listaP;
                    {
                        QSignalBlocker esto(lista);
                        lista->clear();
                        if (!virhe.isEmpty()) {
                            QTreeWidgetItem* item = new QTreeWidgetItem(lista, {virhe});
                            item->setFlags(Qt::NoItemFlags);
                        }
                        std::stable_sort(rivit.begin(), rivit.end(), [ryhmaSnt](const QVariantMap& a, const QVariantMap& b) {
                            const bool sa = a.value("amountCents").toLongLong() == ryhmaSnt;
                            const bool sb = b.value("amountCents").toLongLong() == ryhmaSnt;
                            if( sa != sb ) return sa;
                            return a.value("date").toString() < b.value("date").toString();
                        });
                        // CSV-tosite (nimetyt ryhmät) kootaan yhden yläotsikon alle
                        QMap<int, QTreeWidgetItem*> ylat;
                        for( const QVariantMap& m : rivit) {
                            const int tid = m.value("tositeId").toInt();
                            const QString g = m.value("group").toString();
                            const qlonglong snt = m.value("amountCents").toLongLong();
                            const QStringList sarakkeet = {
                                QDate::fromString(m.value("date").toString(), Qt::ISODate).toString(QStringLiteral("dd.MM.yyyy")),
                                g.isEmpty() ? QStringLiteral("#%1").arg(tid) : QStringLiteral("#%1 / %2").arg(tid).arg(g),
                                m.value("account").toInt() ? kp()->tilit()->tiliNumerolla(m.value("account").toInt()).nimiNumero()
                                                           : QString(),
                                m.value("counterparty").toString(),
                                m.value("description").toString(),
                                Euro::fromCents(snt).display() };
                            QTreeWidgetItem* item;
                            if( g.isEmpty()) {
                                item = new QTreeWidgetItem(lista, sarakkeet);
                            } else {
                                QTreeWidgetItem* yla = ylat.value(tid);
                                if( !yla ) {
                                    yla = new QTreeWidgetItem(lista, { QString(), QStringLiteral("#%1").arg(tid) });
                                    yla->setFlags(Qt::ItemIsEnabled);
                                    ylat.insert(tid, yla);
                                }
                                item = new QTreeWidgetItem(yla, sarakkeet);
                            }
                            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
                            item->setCheckState(0, Qt::Unchecked);
                            item->setData(0, Qt::UserRole, tid);
                            item->setData(0, Qt::UserRole + 1, g);
                            item->setData(0, Qt::UserRole + 2, snt);
                            item->setTextAlignment(5, Qt::AlignRight | Qt::AlignVCenter);
                            if( snt == ryhmaSnt ) {
                                QFont f = item->font(5); f.setBold(true); item->setFont(5, f);
                            }
                        }
                        for( QTreeWidgetItem* yla : ylat ) yla->setExpanded(true);
                        for( int i = 0; i < lista->columnCount(); i++ )
                            if( i != 4 ) lista->resizeColumnToContents(i);
                    }
                    paivitaValinta();
                };
                const QVariantList ryhmat = data->toMap().contains(QStringLiteral("groups"))
                        ? data->toMap().value(QStringLiteral("groups")).toList() : data->toList();
                QMap<int, QList<QVariantMap>> tarkista;
                struct Ehdokkaat {
                    QList<QVariantMap> rivit;
                    int kesken = 0;
                    QString virhe;
                };
                auto ehdokkaat = std::make_shared<Ehdokkaat>();
                for (const auto& ehdokas : ryhmat) {
                    const auto m = ehdokas.toMap();
                    const int tid = m.value("tositeId").toInt();
                    const QString g = m.value("group").toString();
                    if (tid <= 0 || (tid == tositeId && g == ryhma))
                        continue;
                    const auto puoli = matchSide(m, g, m.value("voucherType", m.value("tyyppi", -1)).toInt());
                    if (puoli != MatchSide::Unknown && kelpaa(puoli))
                        ehdokkaat->rivit.append(m);
                    else if (puoli == MatchSide::Unknown)
                        tarkista[tid].append(m);
                }
                ehdokkaat->kesken = tarkista.size();
                if (tarkista.isEmpty()) {
                    nayta(ehdokkaat->rivit, {});
                    return;
                }
                auto valmis = [ehdokkaat, nayta] {
                    if (--ehdokkaat->kesken == 0)
                        nayta(ehdokkaat->rivit, ehdokkaat->virhe);
                };
                for (auto it = tarkista.cbegin(); it != tarkista.cend(); ++it) {
                    KpKysely* tositeKysely = kpk(QStringLiteral("/tositteet/%1").arg(it.key()));
                    connect(tositeKysely, &KpKysely::vastaus, this, [ehdokkaat, valmis, kelpaa, rivit = it.value()](QVariant* data) {
                        const auto tosite = data->toMap();
                        const auto viennit = tosite.value("viennit").toList();
                        const int tyyppi = tosite.value("tyyppi", -1).toInt();
                        for (const auto& rivi : rivit) {
                            if (kelpaa(matchGroupSide(viennit, rivi.value("group").toString(), tyyppi)))
                                ehdokkaat->rivit.append(rivi);
                        }
                        valmis();
                    });
                    connect(tositeKysely, &KpKysely::virhe, this, [ehdokkaat, valmis](int, const QString& selitys, QVariant) {
                        ehdokkaat->virhe = selitys;
                        valmis();
                    });
                    tositeKysely->kysy();
                }
            });
            connect(kysely, &KpKysely::virhe, this, [listaP, hakuNro, nro](int, const QString& selitys, QVariant) {
                if( !listaP || nro != *hakuNro ) return;
                listaP->clear();
                QTreeWidgetItem* v = new QTreeWidgetItem(listaP.data(), { selitys });
                v->setFlags(Qt::NoItemFlags);
            });
            kysely->kysy();
        };
        connect(kuukausi, &QDateEdit::dateChanged, &dlg, [lataaKuukausi](const QDate&) { lataaKuukausi(); });
        lataaKuukausi();

        // Täsmäytys: ikkuna pysyy auki vastaukseen asti, virheen jälkeen voi valita uudelleen
        toiminnot.append(tasmaaNappi);
        connect(tasmaaNappi, &QPushButton::clicked, &dlg, [&dlg, valitut, ryhma, ryhmaSnt, tositeId, lataaUudelleen, virheTeksti, kiireinen, paivitaValinta, this] {
            const auto valinta = valitut();
            const QVariantList& b = valinta.first;
            if( b.isEmpty()) return;
            if (valinta.second != ryhmaSnt) {
                QMessageBox::information(&dlg, tr("Täsmäytys"),
                    tr("Summat eivät täsmää (%1 / %2).")
                        .arg(Euro::fromCents(valinta.second).display(true), Euro::fromCents(ryhmaSnt).display(true)));
                return;
            }
            kiireinen(true);
            QPointer<QDialog> dlgP(&dlg);
            KpKysely* kysely = kpk(QStringLiteral("/match/link"), KpKysely::POST);
            const int valittuja = b.count();
            connect(kysely, &KpKysely::vastaus, this, [this, dlgP, lataaUudelleen, valittuja](QVariant* data) {
                lataaUudelleen();
                if( dlgP ) dlgP->accept();
                // Pilvi kuittaa laskun maksetuksi vain yksi maksu - yksi lasku -tapauksessa
                const QVariant kuitattu = data ? data->toMap().value("invoiceSettled") : QVariant();
                const QString peruste = data ? data->toMap().value("settleReason").toString() : QString();
                if( kuitattu.isValid() && !kuitattu.isNull() && !kuitattu.toBool())
                    QMessageBox::information(this, tr("Täsmäytys"),
                        peruste == QLatin1String("closed_period")
                        ? tr("Täsmäytetty, mutta laskua ei merkitty maksetuksi, koska se koskee lukittua kautta.")
                        : tr("Laskua ei voitu merkitä maksetuksi automaattisesti. Merkitse se maksetuksi käsin."));
                else if( (!kuitattu.isValid() || kuitattu.isNull()) && valittuja > 1 &&
                         peruste != QLatin1String("nothing_to_settle") )
                    QMessageBox::information(this, tr("Täsmäytys"),
                        tr("Yksi maksu usealle laskulle: laskuja ei merkitty maksetuiksi automaattisesti."));
            });
            connect(kysely, &KpKysely::virhe, this, [this, dlgP, virheTeksti, kiireinen, paivitaValinta](int, const QString& selitys, QVariant vastaus) {
                QMessageBox::warning(this, tr("Täsmäytys"), tr("Täsmäytys epäonnistui: %1").arg(virheTeksti(vastaus, selitys)));
                if( dlgP ) { kiireinen(false); paivitaValinta(); }
            });
            kysely->kysy(QVariantMap{{"a", QVariantList{QVariantMap{{"tositeId", tositeId}, {"group", ryhma}}}},
                                     {"b", b}});
        });
    }

    // Tallenna = vain SM1-muutos; käytössä vain kun valinta on muuttunut
    connect(sm1, &QCheckBox::checkStateChanged, &dlg, [sm1, sm1Alku, tallennaNappi, batchSm1, batchKumppani](Qt::CheckState) {
        const bool muuttunut = sm1->checkState() != sm1Alku && sm1->checkState() != Qt::PartiallyChecked;
        tallennaNappi->setEnabled(muuttunut);
        // Batch only makes sense when setting SM1 (not clearing) and counterparty known
        const bool settingSm1 = muuttunut && sm1->checkState() == Qt::Checked;
        batchSm1->setEnabled(!batchKumppani.isEmpty() && settingSm1);
        if( !settingSm1 ) batchSm1->setChecked(false);
    });
    connect(batchSm1, &QCheckBox::checkStateChanged, &dlg, [batchSm1, batchKumppani](Qt::CheckState state) {
        if( state != Qt::Checked ) return;
        const int ret = QMessageBox::question(
            nullptr,
            ViennitView::tr("Eräajo – ei pankkitäsmäytystä"),
            ViennitView::tr("Kaikki täsmäytysjonon täsmäämättömät tositteet, joiden kumppani on \"%1\", asetetaan tilaan \"ei täsmäytetä\".\n\nJatketaanko?")
                .arg(batchKumppani),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if( ret != QMessageBox::Yes )
            batchSm1->setChecked(false);
    });
    connect(napit, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    connect(napit, &QDialogButtonBox::accepted, &dlg, [&dlg, sm1, batchSm1, batchKumppani, batchKumppaniId, ryhmanRivit, tositeId, tosite, kiireinen, this] {
        kiireinen(true);
        QVariantList muutokset;
        const bool paalle = sm1->checkState() == Qt::Checked;
        for( const TositeVienti& v : ryhmanRivit)
            muutokset.append(QVariantMap{{"rowId", v.id()},
                                         {"specialMarker1", paalle ? QStringLiteral("SM1") : QString()}});
        QPointer<QDialog> dlgP(&dlg);
        const bool doBatch = batchSm1->isChecked() && paalle && !batchKumppani.isEmpty();

        KpKysely* kysely = kpk(QStringLiteral("/tositteet/%1/rows-match").arg(tositeId), KpKysely::PATCH);
        if( !kysely ) { kiireinen(false); return; }
        connect(kysely, &KpKysely::vastaus, this, [tosite, tositeId, dlgP, doBatch, batchKumppani, batchKumppaniId, this](QVariant* data) {
            if( tosite && data && tosite->id() == tositeId && !tosite->muutettu())
                tosite->lataa(data->toMap());
            if( !doBatch ) {
                if( dlgP ) dlgP->accept();
                return;
            }
            // Whole matching queue in one atomic server call: every unmatched group
            // of this counterparty (all months, both sides) is set to "not reconciled"
            QVariantMap pyynto;
            if( batchKumppaniId > 0 )
                pyynto.insert(QStringLiteral("counterpartyId"), batchKumppaniId);
            else
                pyynto.insert(QStringLiteral("counterparty"), batchKumppani);
            KpKysely* sm1Era = kpk(QStringLiteral("/match/sm1-batch"), KpKysely::POST);
            if( !sm1Era ) { if( dlgP ) dlgP->accept(); return; }
            connect(sm1Era, &KpKysely::vastaus, this, [dlgP](QVariant* tulos) {
                const int n = tulos ? tulos->toMap().value(QStringLiteral("marked")).toInt() : 0;
                emit kp()->onni(tr("%n ryhmää merkittiin ei täsmäytettäviksi", nullptr, n));
                if( dlgP ) dlgP->accept();
            });
            connect(sm1Era, &KpKysely::virhe, this, [this, dlgP](int koodi, const QString& selitys, QVariant) {
                QMessageBox::warning(this, tr("Täsmäytys"),
                                     tr("Saman kumppanin muita ryhmiä ei voitu merkitä (%1): %2").arg(koodi).arg(selitys));
                if( dlgP ) dlgP->accept();
            });
            sm1Era->kysy(pyynto);
        });
        connect(kysely, &KpKysely::virhe, this, [this, dlgP, kiireinen](int koodi, const QString& selitys, QVariant) {
            QMessageBox::warning(this, tr("Täsmäytys"),
                                 tr("Täsmäytyksen tallennus epäonnistui (%1): %2").arg(koodi).arg(selitys));
            if( dlgP ) kiireinen(false);
        });
        kysely->kysy(QVariantMap{{"rows", muutokset}});
    });
    leiska->addWidget(napit);
    dlg.resize(lista ? 900 : 560, lista ? 600 : 260);
    dlg.exec();
}
