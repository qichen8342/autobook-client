/*
   Copyright (C) 2017 Arto Hyvättinen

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

#include <QPushButton>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QDialog>
#include <QDialogButtonBox>
#include <QTableWidget>
#include <QLabel>
#include <QLocale>
#include "debugtrace.h"
#include "selauswg.h"
#include "db/kirjanpito.h"
#include "selausmodel.h"
#include "db/tositetyyppimodel.h"

#include <QDate>
#include <QSortFilterProxyModel>
#include <QSqlQuery>
#include <QScrollBar>
#include <QKeyEvent>
#include <QMenu>
#include <QDebug>
#include <QHeaderView>
#include <QTimer>
#include <QSettings>
#include <QStyleHints>
#include <QMessageBox>
#include <QEvent>                 // ★ 新增：用于安全地处理语言变化后的重绘

#include "lisaikkuna.h"
#include "db/yhteysmodel.h"
#include "pilvi/pilvimodel.h"
#include "tositeselausmodel.h"
#include "laskutus/laskudlg/laskudialogitehdas.h"
#include "kirjaus/viennitview.h"
#include "model/tositeviennit.h"
#include <utility>
#include "kieli/kielet.h"        // ★ 新增：监听 Kielet::kieliVaihtui

#include "tools/busyguard.h"

#include <QStyledItemDelegate>
#include <QPainter>
#include <QApplication>
#include <QIcon>

namespace {

// Vientiselauksessa katkoviiva tositteiden väliin: rivin alareunaan, jos
// seuraava rivi (nykyisessä järjestyksessä) kuuluu eri tositteeseen
class TositeRajaDelegaatti : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QStyledItemDelegate::paint(painter, option, index);

        const QModelIndex seuraava = index.sibling(index.row() + 1, index.column());
        if( !seuraava.isValid() ||
            seuraava.data(Qt::UserRole).toInt() == index.data(Qt::UserRole).toInt())
            return;

        painter->save();
        QPen kyna( option.palette.color(QPalette::Mid) );
        kyna.setStyle(Qt::DashLine);
        painter->setPen(kyna);
        painter->drawLine( option.rect.bottomLeft(), option.rect.bottomRight() );
        painter->restore();
    }
};

// Tositeselauksen täsmäyssarake: samat kuvakkeet kuin muualla
// (katkennut ketju = täsmäämättä, ketju = täsmätty, harmaa miinus = ei täsmäytetä)
class TasmaysDelegaatti : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    static int leveys(const QFontMetrics& fm) {
        return 3 * 22 + fm.horizontalAdvance(QStringLiteral("99 99 99 ")) + 3 * 10
               + fm.horizontalAdvance(TositeSelausModel::tr("Yht %1").arg(999)) + 12
               + 12 + 20 + qMax(fm.horizontalAdvance(TositeViennit::abkTilaTeksti(QStringLiteral("review")) + QStringLiteral(" 99")),
                                fm.horizontalAdvance(TositeViennit::abkTilaTeksti(QStringLiteral("not_booked"))));
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        const QVariantList luvut = index.data(TositeSelausModel::TasmaysLuvutRooli).toList();
        const QString abk = index.data(TositeSelausModel::AbkTilaRooli).toString();
        if( luvut.size() != 4 && abk.isEmpty() ) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        QStyleOptionViewItem o(option);
        initStyleOption(&o, index);
        o.text.clear();
        o.icon = QIcon();
        o.features &= ~QStyleOptionViewItem::HasDecoration;
        const QWidget* w = option.widget;
        QStyle* tyyli = w ? w->style() : QApplication::style();
        tyyli->drawControl(QStyle::CE_ItemViewItem, &o, painter, w);

        painter->save();
        painter->setPen( option.palette.color( (option.state & QStyle::State_Selected)
                                               ? QPalette::HighlightedText : QPalette::Text));
        const QFontMetrics fm(option.font);
        const QRect r = option.rect.adjusted(4, 0, -4, 0);
        int x = r.left();
        const int k = 16;
        static const char* kuvat[3] = { ":/pic/lucide/unlink-red.svg", ":/pic/lucide/link.svg",
                                        ":/pic/lucide/circle-minus-gray.svg" };
        if( luvut.size() == 4 ) {
            for( int i = 0; i < 3; ++i ) {
                QIcon(QString::fromLatin1(kuvat[i])).paint(painter, QRect(x, r.center().y() - k/2, k, k));
                x += k + 4;
                const QString n = QString::number(luvut.at(i).toInt());
                painter->drawText(QRect(x, r.top(), r.right() - x, r.height()), Qt::AlignVCenter | Qt::AlignLeft, n);
                x += fm.horizontalAdvance(n) + 12;
            }
            const QString yht = TositeSelausModel::tr("Yht %1").arg(luvut.at(3).toInt());
            painter->drawText(QRect(x, r.top(), qMax(0, r.right() - x), r.height()), Qt::AlignVCenter | Qt::AlignLeft, yht);
            x += fm.horizontalAdvance(yht) + 12;
        }
        else {
            // Ei lukuja: mallin oma täsmäyskuvake (esim. matchStatus) näkyviin
            const QIcon tilaKuvake = index.data(Qt::DecorationRole).value<QIcon>();
            if( !tilaKuvake.isNull()) {
                tilaKuvake.paint(painter, QRect(x, r.center().y() - k/2, k, k));
                x += k + 8;
            }
        }
        if( !abk.isEmpty() ) {
            // Tarkistusmerkintä: huutomerkki + teksti lukujen perässä
            QIcon(QStringLiteral(":/pic/lucide/circle-alert-amber.svg")).paint(painter, QRect(x, r.center().y() - k/2, k, k));
            x += k + 4;
            if( !(option.state & QStyle::State_Selected) ) {
                const QVariant vari = index.data(Qt::ForegroundRole);
                if( vari.typeId() == QMetaType::QColor) painter->setPen(vari.value<QColor>());
                else if( vari.typeId() == QMetaType::QBrush) painter->setPen(vari.value<QBrush>().color());
            }
            painter->drawText(QRect(x, r.top(), qMax(0, r.right() - x), r.height()), Qt::AlignVCenter | Qt::AlignLeft, abk);
        }
        painter->restore();
    }
};

}

SelausWg::SelausWg(QWidget *parent) :
    KitupiikkiSivu(parent),
    ui(new Ui::SelausWg)
{
    ui->setupUi(this);

    // Add leading search icon inside the search field
    ui->etsiEdit->addAction(QIcon(QStringLiteral(":/pic/lucide/search.svg")),
                            QLineEdit::LeadingPosition);

    // Leveys seuraa sisältöä myös kielen vaihtuessa (oletus laskee leveyden vain kerran)
    ui->tiliCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);

    ui->valintaTab->addTab(QIcon(":/pic/lucide/file-text.svg"),tr("&Tositteet"));
    ui->valintaTab->addTab(QIcon(":/pic/lucide/circle-lightgray.svg"), tr("&Luonnokset"));
    ui->valintaTab->addTab(QIcon(":/pic/lucide/list.svg"),tr("&Viennit"));
    ui->valintaTab->addTab(QIcon(":/pic/lucide/circle-alert-lightgray.svg"),tr("&Huomioitavat"));
    ui->valintaTab->addTab(QIcon(":/pic/lucide/trash-2.svg"), tr("&Poistetut"));
    ui->valintaTab->addTab(QIcon(":/pic/lucide/inbox.svg"), tr("&Saapuneet"));
    // Välilehdet omalla rivillään: kaikki näkyvissä, ei vierityspainikkeita
    ui->valintaTab->setUsesScrollButtons(false);
    ui->valintaTab->setExpanding(false);

    // ★ 新增：监听语言变化 -> 立即刷新 UI 文本与下拉内容（保留当前选择）
    if (Kielet::instanssi()) {
        connect(Kielet::instanssi(), &Kielet::kieliVaihtui, this, [this]{
            // 记住当前 Tab 和筛选下拉当前选项（比保存 index 更稳妥）
            const int curTab = ui->valintaTab->currentIndex();
            const QVariant curFilterData = ui->tiliCombo->currentData();

            // 让 .ui 里的 tr() 文本重译
            ui->retranslateUi(this);

            // Tab 的文本在构造时 addTab 了，这里用 setTabText 逐个刷新
            // 注意：这些枚举（TOSITTEET...）在 .h 里已有定义
            ui->valintaTab->setTabText(TOSITTEET,   tr("&Tositteet"));
            ui->valintaTab->setTabText(LUONNOKSET,  tr("&Luonnokset"));
            ui->valintaTab->setTabText(VIENNIT,     tr("&Viennit"));
            ui->valintaTab->setTabText(HUOMIO,      tr("&Huomioitavat"));
            ui->valintaTab->setTabText(POISTETUT,   tr("&Poistetut"));
            if (ui->valintaTab->count() > SAAPUNEET) {
                ui->valintaTab->setTabText(SAAPUNEET, tr("&Saapuneet"));
            }

            // 重新生成筛选下拉框的可见文本（内部用 tr()/tulkkaa()）
            // 会根据当前 tab 决定“Kaikki tilit / Kaikki tositteet”等文本
            paivitaSuodattimet();

            // 恢复下拉原先选中的 data（data 比 index 更可靠）
            if (curFilterData.isValid()) {
                const int idx = ui->tiliCombo->findData(curFilterData);
                if (idx >= 0) ui->tiliCombo->setCurrentIndex(idx);
            }

            // 恢复 Tab
            if (curTab >= 0 && curTab < ui->valintaTab->count())
                ui->valintaTab->setCurrentIndex(curTab);

            // 让工具提示、合计栏等动态文本也切换语言
            paivita();
        });
    }

    model = new SelausModel(this);
    tositeModel = new TositeSelausModel(this);

    // Proxyä käytetään tilien tai tositelajien suodattamiseen
    selausProxy_ = new SelausProxyModel(model, this);
    tositeProxy_ = new TositeSelausProxyModel(tositeModel, this);
    connect( selausProxy_, &QSortFilterProxyModel::modelReset, this, &SelausWg::modelResetoitu);
    connect( selausProxy_, &QSortFilterProxyModel::dataChanged, this, &SelausWg::modelResetoitu);

    connect( tositeProxy_, &QSortFilterProxyModel::modelReset, this, &SelausWg::modelResetoitu);
    connect( tositeProxy_, &QSortFilterProxyModel::dataChanged, this, &SelausWg::modelResetoitu);

    ui->selausView->horizontalHeader()->setStretchLastSection(true);
    ui->selausView->verticalHeader()->hide();
    lataaKoon_ = true;
    ui->selausView->setModel(tositeProxy_);
    ui->selausView->setWordWrap(false);

    ui->selausView->sortByColumn(SelausModel::PVM, Qt::AscendingOrder);

    connect( ui->alkuEdit, SIGNAL(editingFinished()), this, SLOT(paivita()));
    connect( ui->loppuEdit, SIGNAL(editingFinished()), this, SLOT(paivita()));
    connect( ui->tiliCombo, SIGNAL(currentTextChanged(QString)), this, SLOT(suodata()));
    connect( ui->etsiEdit, &QLineEdit::textChanged, this, &SelausWg::etsi);

    connect( ui->selausView, &QTableView::clicked, this, &SelausWg::naytaTositeRivilta);

    ui->valintaTab->setCurrentIndex(0);     // Oletuksena tositteiden selaus
    connect( ui->valintaTab, SIGNAL(currentChanged(int)), this, SLOT(selaa(int)));

    connect( Kirjanpito::db(), SIGNAL(kirjanpitoaMuokattu()), this, SLOT(paivita()));
    connect( kp()->tilikaudet(), &TilikausiModel::modelReset, this, &SelausWg::alusta);
    connect( kp(), &Kirjanpito::tietokantaVaihtui, this, &SelausWg::alusta);

    connect( ui->alkuEdit, SIGNAL(dateChanged(QDate)), this, SLOT(alkuPvmMuuttui()));

    ui->selausView->installEventFilter(this);

    connect( kp(), &Kirjanpito::tilikausiAvattu, this, &SelausWg::alusta);
    connect( ui->paivitaNappi, &QPushButton::clicked, this, &SelausWg::paivita);

    // Type check (cloud books): lists vouchers whose rows contradict their
    // document type, e.g. a payable row in a sales voucher, or a supplier
    // payment booked elsewhere than the open payable (GET /tositteet/tyyppitarkistus)
    tarkistusNappi_ = new QPushButton(QIcon(":/pic/lucide/triangle-alert-amber.svg"), QString(), this);
    for( QHBoxLayout* rivi : findChildren<QHBoxLayout*>()) {
        const int i = rivi->indexOf(ui->paivitaNappi);
        if( i >= 0 ) { rivi->insertWidget(i, tarkistusNappi_); break; }
    }
    connect( tarkistusNappi_, &QPushButton::clicked, this, &SelausWg::tyyppitarkistus);

    // Refresh matching (cloud books, requires voucher-write permission Tl/Tt/Tk or Om)
    tasmayspaivitysNappi_ = new QPushButton(QIcon(":/pic/lucide/link.svg"), QString(), this);
    tasmayspaivitysNappi_->setVisible(false);
    for( QHBoxLayout* rivi : findChildren<QHBoxLayout*>()) {
        const int i = rivi->indexOf(ui->paivitaNappi);
        if( i >= 0 ) { rivi->insertWidget(i, tasmayspaivitysNappi_); break; }
    }
    connect( tasmayspaivitysNappi_, &QPushButton::clicked, this, &SelausWg::paivitaTasmays);

    connect( ui->selausView, &QTableView::customContextMenuRequested, this, &SelausWg::contextMenu);
    connect( ui->selausView->horizontalHeader(), &QHeaderView::sectionResized, this, &SelausWg::tallennaKoot);
    connect( ui->selausView->horizontalHeader(), &QHeaderView::sectionMoved, this, &SelausWg::tallennaKoot);
    connect( ui->selausView->horizontalHeader(), &QHeaderView::sortIndicatorChanged, this, &SelausWg::tallennaKoot);

    connect( ui->edellinenNappi, &QPushButton::clicked, this, [this] { this->nuoliSelaus(false); });
    connect( ui->seuraavaNappi, &QPushButton::clicked, this, [this] { this->nuoliSelaus(true);});
    connect( ui->kuukausiNappi, &QPushButton::clicked, this, &SelausWg::tamaKuukausi);
    connect( ui->tilikausiButton, &QPushButton::clicked, this, &SelausWg::tamaTilikausi);

    connect( ui->poistaNappi, &QPushButton::toggled, this, &SelausWg::poistoMoodiin);
    connect( ui->peruPoistoNappi, &QPushButton::clicked, this, &SelausWg::poistoMoodiin);
    connect( ui->teePoistoNappi, &QPushButton::clicked, this, &SelausWg::teePoisto);

//    connect( ui->huomioButton, &QPushButton::toggled, tositeProxy_, &TositeSelausProxyModel::suodataHuomio);

    ui->selausView->horizontalHeader()->setSectionsMovable(true);

    if (QPalette().base().color().lightness() < 128 ) {
        ui->poistoGroup->setStyleSheet("QGroupBox, QLabel { background-color: rgb(200, 0, 0); color: white }") ;
    } else {
        ui->poistoGroup->setStyleSheet("QGroupBox, QLabel { background-color: rgb(255, 180, 0); color: black }");
    }

}

SelausWg::~SelausWg()
{
    QDate alkupvm = ui->alkuEdit->date();
    QDate loppupvm = ui->loppuEdit->date();

    kp()->settings()->setValue("SelaaKuukausittain", alkupvm.day() == 1 && loppupvm.addDays(1).day() == 1);

    delete ui;
}

void SelausWg::alusta()
{
    if( !kp()->yhteysModel() ) {
        if( tarkistusNappi_ ) tarkistusNappi_->hide();
        if( tasmayspaivitysNappi_ ) tasmayspaivitysNappi_->hide();
        return;
    }
    // The type check is a cloud endpoint
    if( tarkistusNappi_ ) {
        tarkistusNappi_->setVisible( qobject_cast<PilviModel*>(kp()->yhteysModel()) != nullptr );
        tarkistusNappi_->setToolTip(tr("Tyyppitarkistus: tositteet, joiden rivit ovat ristiriidassa tositelajin kanssa"));
    }
    if( tasmayspaivitysNappi_ ) {
        const bool pilvi = qobject_cast<PilviModel*>(kp()->yhteysModel()) != nullptr;
        tasmayspaivitysNappi_->setVisible(pilvi);
        tasmayspaivitysNappi_->setEnabled(true);
        tasmayspaivitysNappi_->setToolTip(tr("Päivitä täsmäytys"));
    }
    QDate alku = Kirjanpito::db()->tilikaudet()->kirjanpitoAlkaa();
    QDate loppu = Kirjanpito::db()->tilikaudet()->kirjanpitoLoppuu();

    QDate pvm = kp()->db()->paivamaara();
    if( pvm > loppu)
        pvm = loppu;

    Tilikausi nytkausi = Kirjanpito::db()->tilikaudet()->tilikausiPaivalle( pvm );
    bool kuukausittain = kp()->settings()->value("SelaaKuukausittain").toBool();

    QDate nytalkaa = kuukausittain ? QDate(pvm.year(), pvm.month(), 1) : nytkausi.alkaa();
    QDate nytloppuu = kuukausittain ? QDate(pvm.year(), pvm.month(), pvm.daysInMonth() )  : nytkausi.paattyy();

    ui->alkuEdit->setDate(nytalkaa);
    ui->loppuEdit->setDate(nytloppuu);
    ui->alkuEdit->setDateRange(alku, loppu);
    ui->loppuEdit->setDateRange(alku, loppu);

    paivita();

}

void SelausWg::paivita()
{
    QDate alkupvm = ui->alkuEdit->date();
    QDate loppupvm = ui->loppuEdit->date();

    if( !alkupvm.isValid())
        alkupvm = kp()->tilikaudet()->kirjanpitoAlkaa();
    if( !loppupvm.isValid())
        loppupvm = kp()->tilikaudet()->kirjanpitoLoppuu();

    qApp->processEvents();

    if( ui->valintaTab->currentIndex() == VIENNIT )
    {

		BusyGuard guard;
 

        if(selaustili_ > -1)
            selausProxy_->suodataTililla(-1);
        model->lataa( alkupvm, loppupvm, selaustili_);
    }
    else if( ui->valintaTab->currentIndex() == SAAPUNEET) {
        BusyGuard guard;
        tositeModel->lataa( alkupvm, loppupvm, TositeSelausModel::SAAPUNEET);
    }
    else if( ui->valintaTab->currentIndex() == TOSITTEET || ui->valintaTab->currentIndex() == HUOMIO )
    {
        BusyGuard guard;
        tositeModel->lataa( alkupvm, loppupvm);
    } else if( ui->valintaTab->currentIndex() == LUONNOKSET){
        BusyGuard guard;
        tositeModel->lataa( alkupvm, loppupvm, TositeSelausModel::LUONNOKSET);
    } else if( ui->valintaTab->currentIndex() == POISTETUT) {
        BusyGuard guard;
        tositeModel->lataa( alkupvm, loppupvm, TositeSelausModel::POISTETUT);
    }
    tositeProxy_->suodataHuomio( ui->valintaTab->currentIndex() == HUOMIO );

    bool naytaSelaus = false;

    if( alkupvm.day() == 1 && loppupvm.addDays(1).day() == 1 && alkupvm.daysTo(loppupvm) < 32) {
        // Selattavana on kokonainen kuukausi
        naytaSelaus = true;
        ui->kuukausiNappi->setVisible(false);
        ui->tilikausiButton->setVisible(true);

        ui->edellinenNappi->setToolTip(tr("Edellinen kuukausi"));
        ui->seuraavaNappi->setToolTip(tr("Seuraava kuukausi"));
    } else {
        ui->kuukausiNappi->setVisible(true);

        Tilikausi tilikausi = kp()->tilikaudet()->tilikausiPaivalle(alkupvm);
        if( alkupvm == tilikausi.alkaa() && loppupvm == tilikausi.paattyy()) {
            // Selattavana on kokonainen tilikausi
            ui->tilikausiButton->setVisible(false);
            naytaSelaus = true;
            ui->edellinenNappi->setToolTip(tr("Edellinen tilikausi"));
            ui->seuraavaNappi->setToolTip(tr("Seuraava tilikausi"));
        } else {
            ui->tilikausiButton->setVisible(true);
        }
    }

    ui->edellinenNappi->setVisible(naytaSelaus);
    ui->seuraavaNappi->setVisible(naytaSelaus);
    if( naytaSelaus ) {
        ui->edellinenNappi->setEnabled( kp()->tilikaudet()->onkoTilikautta(alkupvm.addDays(-1)) );
        ui->seuraavaNappi->setEnabled( kp()->tilikaudet()->onkoTilikautta(loppupvm.addDays(1)));
    }

    // Huomio käytettävissä vain tositteita selattaessa
    // ui->huomioButton->setVisible(  ui->valintaTab->currentIndex() != VIENNIT);

    ui->poistaNappi->setVisible( ui->valintaTab->currentIndex() == TOSITTEET &&
                                kp()->yhteysModel() &&
                                kp()->yhteysModel()->onkoOikeutta(YhteysModel::TOSITE_MUOKKAUS) &&
                                ui->loppuEdit->date() > kp()->tilitpaatetty() );
    poistoMoodiin( false );

}

void SelausWg::suodata()
{
    QVariant suodatin = ui->tiliCombo->currentData();
    if( suodatin.isNull())
        return;

    if( ui->valintaTab->currentIndex() == VIENNIT) {
        if(selaustili_ > -1 && suodatin.isValid() && suodatin.toInt() != selaustili_) {
            selaustili_ = -1;
            paivita();
        } else {
            selausProxy_->suodataTililla( suodatin.toInt() );
        }
    } else {
        if( suodatin.type() == QVariant::Int )
            tositeProxy_->suodataTositetyyppi(suodatin.toInt());
        else
            tositeProxy_->suodataTositesarja(suodatin.toString());
    }

    paivitaSummat();
    saldo_ = 0;

    if( ui->valintaTab->currentIndex() == VIENNIT && suodatin.toInt() ) {

        QDate loppupvm = ui->loppuEdit->date();
        if( !loppupvm.isValid())
            loppupvm = kp()->tilikaudet()->kirjanpitoLoppuu();


        KpKysely *saldokysely = kpk("/saldot");
        saldokysely->lisaaAttribuutti("pvm",loppupvm);
        saldokysely->lisaaAttribuutti("tili", suodatin.toInt() );
        connect( saldokysely, &KpKysely::vastaus, this, &SelausWg::paivitaSummat);
        connect( saldokysely, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
            qWarning() << "SelausWg: saldon haku epäonnistui" << koodi << selitys;
        });
        saldokysely->kysy();
    }
}

void SelausWg::paivitaSuodattimet()
{
    if( ui->valintaTab->currentIndex() == VIENNIT)
    {
        if(selaustili_ > -1) {
            ui->tiliCombo->clear();
            ui->tiliCombo->addItem(QString("%1 %2").arg(selaustili_).arg(kp()->tilit()->nimi(selaustili_)), selaustili_);
            ui->tiliCombo->setCurrentText(QString("%1 %2").arg(selaustili_).arg(kp()->tilit()->nimi(selaustili_)));
            ui->tiliCombo->insertItem(0, QIcon(":/pic/lucide/list.svg"),tr("Kaikki tilit"), -1);

        } else {
            QString valittu = ui->tiliCombo->currentText();
            ui->tiliCombo->clear();
            ui->tiliCombo->insertItem(0, QIcon(":/pic/lucide/list.svg"),tr("Kaikki tilit"), -1);
            for(int tiliNro : model->tiliLista()) {
                if( tiliNro ) {
                    ui->tiliCombo->addItem(QString("%1 %2").arg(tiliNro).arg(kp()->tilit()->nimi(tiliNro)), tiliNro);
                } else {
                    ui->tiliCombo->addItem(QIcon(":/pic/lucide/circle-orange.svg"), tr("Tiliöimättä"), 0);
                }
            }
            if( !valittu.isEmpty())
                ui->tiliCombo->setCurrentText(valittu);
        }
    } else {
        QString valittu = ui->tiliCombo->currentText();
        ui->tiliCombo->clear();
        ui->tiliCombo->insertItem(0, QIcon(":/pic/lucide/list.svg"),tr("Kaikki tositteet"), -1);
        for( int tyyppikoodi : tositeModel->tyyppiLista() ) {
            ui->tiliCombo->addItem( kp()->tositeTyypit()->kuvake(tyyppikoodi), tulkkaa(kp()->tositeTyypit()->nimi(tyyppikoodi)), tyyppikoodi );
        }
        QStringList sarjat = tositeModel->sarjaLista();
        if(!sarjat.isEmpty()) {
            ui->tiliCombo->insertSeparator(ui->tiliCombo->count());
            for(const QString& sarja : std::as_const( sarjat )) {
                ui->tiliCombo->addItem( QIcon(":/pic/tyhja.png"), sarja, sarja );
            }
        }

        if( !valittu.isEmpty())
            ui->tiliCombo->setCurrentText(valittu);
    }
}

void SelausWg::paivitaSummat(QVariant *data)
{

    QAbstractItemModel* model = ui->selausView->model();

    if( ui->valintaTab->currentIndex() == VIENNIT)
    {
        Euro debetSumma = 0;
        Euro kreditSumma = 0;

        for(int i=0; i< model->rowCount(QModelIndex()); i++)
        {
            debetSumma +=  model->index(i, SelausModel::DEBET).data(Qt::EditRole).toLongLong();
            kreditSumma += model->index(i, SelausModel::KREDIT).data(Qt::EditRole).toLongLong();
        }

        if( data && data->toMap().count()) {
            saldo_ = data->toMap().first().toString();

        }

        if( saldo_ ) {
            ui->summaLabel->setText( tr("Debet %L1\tKredit %L2 \nLoppusaldo %L3\tLkm %L4")
                                        .arg( debetSumma.display(), kreditSumma.display(),saldo_.display(), QString::number(model->rowCount())));
        } else {
            ui->summaLabel->setText( tr("Debet %L1\tKredit %L2\tLkm %L3")
                                        .arg( debetSumma.display(), kreditSumma.display(), QString::number(model->rowCount())) );
        }

    } else {

        // Lasketaan summat
        Euro summa = 0;
        for(int i=0; i<model->rowCount(QModelIndex()); i++)
        {
            summa += model->index(i, TositeSelausModel::SUMMA).data(Qt::EditRole).toLongLong();
        }
        ui->summaLabel->setText( tr("Summa %1 \tLkm %L2").arg(summa.display(), QString::number(model->rowCount())));

        ui->poistaNappi->setEnabled( model->rowCount() > 0);
    }

}

QString SelausWg::tyyppitarkistusSelitys(const QVariantMap& loyto)
{
    const QString koodi = loyto.value("code").toString();
    if( koodi == QLatin1String("payable_in_sales_voucher"))
        return tr("Myyntitositteella on ostovelan rivi.");
    if( koodi == QLatin1String("receivable_in_purchase_voucher"))
        return tr("Ostotositteella on myyntisaamisen rivi.");
    if( koodi == QLatin1String("payable_row_kind_mismatch"))
        return tr("Ostovelan rivi, mutta tuonnissa rivi on merkitty muuksi kuin ostoksi.");
    if( koodi == QLatin1String("receivable_row_kind_mismatch"))
        return tr("Myyntisaamisen rivi, mutta tuonnissa rivi on merkitty muuksi kuin myynniksi.");
    if( koodi == QLatin1String("payable_payment_without_invoice"))
        return tr("Maksu on kirjattu ostovelkaan, mutta sitä ei ole kohdistettu yhteenkään laskuun. Kohdista maksu oikealle laskulle.");
    if( koodi == QLatin1String("supplier_payment_not_settling")) {
        // With era: the amount check found the open invoice. Without: the row is
        // only tagged as a supplier payment (e.g. partial payment, no exact match).
        if( loyto.value("era").toInt())
            return tr("Maksu vastaa avointa ostolaskua (sama toimittaja ja summa), mutta se on kirjattu muulle tilille eikä se kuittaa laskua. Kirjaa maksu ostovelkaan ja kohdista se laskulle.");
        return tr("Maksu on merkitty toimittajalle maksetuksi, mutta se ei kuittaa yhtään laskua. Kirjaa maksu ostovelkaan ja kohdista se oikealle laskulle.");
    }
    return koodi;
}

void SelausWg::tyyppitarkistus()
{
    KpKysely* kysely = kpk(QStringLiteral("/tositteet/tyyppitarkistus"));
    if( !kysely )
        return;
    connect( kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys) {
        QMessageBox::warning(this, tr("Tyyppitarkistus"), tr("Tarkistus epäonnistui (%1) %2").arg(koodi).arg(selitys));
    });
    connect( kysely, &KpKysely::vastaus, this, [this](QVariant* data) {
        const QVariantList loydot = data->toMap().value("loydot").toList();
        if( loydot.isEmpty()) {
            QMessageBox::information(this, tr("Tyyppitarkistus"), tr("Ristiriitoja ei löytynyt."));
            return;
        }
        QDialog* dlg = new QDialog(this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->setWindowTitle(tr("Tyyppitarkistus"));
        dlg->resize(1000, 480);
        QVBoxLayout* asettelu = new QVBoxLayout(dlg);
        QLabel* ohje = new QLabel(tr("%1 mahdollista ristiriitaa. Avaa tosite kaksoisnapsauttamalla.").arg(loydot.count()), dlg);
        asettelu->addWidget(ohje);
        QTableWidget* taulu = new QTableWidget(loydot.count(), 6, dlg);
        taulu->setHorizontalHeaderLabels({tr("Tosite"), tr("Pvm"), tr("Tili"), tr("Summa"), tr("Kumppani"), tr("Ongelma")});
        taulu->setEditTriggers(QAbstractItemView::NoEditTriggers);
        taulu->setSelectionBehavior(QAbstractItemView::SelectRows);
        taulu->verticalHeader()->hide();
        QList<int> idt;
        for( int i = 0; i < loydot.count(); i++) {
            const QVariantMap l = loydot.at(i).toMap();
            const QDate pvm = l.value("pvm").toDate();
            idt << l.value("tosite").toInt();
            const QString tunnus = kp()->tositeTunnus(l.value("tunniste").toInt(), pvm, l.value("sarja").toString(), false);
            const int tili = l.value("tili").toInt();
            QTableWidgetItem* eka = new QTableWidgetItem(tunnus);
            eka->setData(Qt::UserRole, l.value("tosite").toInt());
            taulu->setItem(i, 0, eka);
            taulu->setItem(i, 1, new QTableWidgetItem(pvm.toString("dd.MM.yyyy")));
            taulu->setItem(i, 2, new QTableWidgetItem(kp()->tilit()->tiliNumerolla(tili).nimiNumero()));
            QTableWidgetItem* summa = new QTableWidgetItem(QLocale().toString(l.value("summa").toDouble(), 'f', 2) + " €");
            summa->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            taulu->setItem(i, 3, summa);
            taulu->setItem(i, 4, new QTableWidgetItem(l.value("kumppani").toString()));
            QTableWidgetItem* ongelma = new QTableWidgetItem(tyyppitarkistusSelitys(l));
            ongelma->setToolTip(ongelma->text());
            taulu->setItem(i, 5, ongelma);
        }
        taulu->resizeColumnsToContents();
        taulu->horizontalHeader()->setStretchLastSection(true);
        asettelu->addWidget(taulu);
        QDialogButtonBox* napit = new QDialogButtonBox(QDialogButtonBox::Close, dlg);
        connect( napit, &QDialogButtonBox::rejected, dlg, &QDialog::close);
        asettelu->addWidget(napit);
        connect( taulu, &QTableWidget::cellDoubleClicked, this, [this, taulu, idt, dlg](int rivi, int) {
            const int id = taulu->item(rivi, 0)->data(Qt::UserRole).toInt();
            dlg->close();
            emit tositeValittu(id, idt, KirjausSivu::PALATAAN_AINA);
        });
        dlg->show();
    });
    kysely->kysy();
}

void SelausWg::naytaTositeRivilta(QModelIndex index)
{
    if( !index.isValid() || ui->poistoGroup->isVisible() )
        return;

    int id = index.data( Qt::UserRole).toInt();
    int tyyppi = index.data(TositeSelausModel::TositeTyyppiRooli).toInt();

    // Products cell: the list carries only the first items, so the whole
    // voucher is fetched and the items of all its entries are shown
    if( index.data(TositeSelausModel::TuotteitaRooli).toInt() > 0 ) {
        KpKysely* kysely = kpk(QString("/tositteet/%1").arg(id));
        if( !kysely )
            return;
        const int pyynto = ++tuotePyynto_;
        connect( kysely, &KpKysely::vastaus, this, [this, pyynto](QVariant* data) {
            if( pyynto != tuotePyynto_ )
                return;
            QVariantList items;
            for( const QVariant& v : data->toMap().value("viennit").toList())
                for( const QVariant& item : v.toMap().value("items").toList())
                    if( !items.contains(item))
                        items.append(item);
            ViennitView::naytaTuotteet(this, items);
        });
        connect( kysely, &KpKysely::virhe, this, [this, pyynto](int, const QString& selitys) {
            if( pyynto != tuotePyynto_ )
                return;
            QMessageBox::warning(this, tr("Tuotteet"), tr("Tuotteiden haku epäonnistui: %1").arg(selitys));
        });
        kysely->kysy();
        return;
    }

    tuotePyynto_++;
    valittu_ = id;
    skrolli_ = ui->selausView->verticalScrollBar()->sliderPosition();

    if( tyyppi >= TositeTyyppi::MYYNTILASKU && tyyppi < TositeTyyppi::SIIRTO) {
        LaskuDialogiTehdas::naytaLasku(id);
    } else {
        QList<int> lista;
        for(int i=0; i < index.model()->rowCount(); i++) {
            QModelIndex indeksi = index.sibling(i,0);
            int sId = indeksi.data(Qt::UserRole).toInt();
            if( !lista.contains(sId)) lista.append(sId);
        }

        emit tositeValittu( id, lista, KirjausSivu::PALATAAN_AINA );
    }

}

void SelausWg::selaa(int tilinumero, const Tilikausi& tilikausi)
{
    selaustili_ = tilinumero;

    // Ohjelmallisesti selaa tiettynä tilikautena tiettyä tiliä
    ui->alkuEdit->setDate( tilikausi.alkaa());
    ui->loppuEdit->setDate( tilikausi.paattyy());

    if(ui->valintaTab->currentIndex() != VIENNIT)
        ui->valintaTab->setCurrentIndex(VIENNIT);
    else
        paivita();
}

void SelausWg::naytaSaapuneet()
{
    ui->valintaTab->setCurrentIndex(SAAPUNEET);
}

void SelausWg::naytaHuomioitavat()
{
    ui->valintaTab->setCurrentIndex(HUOMIO);
    ui->alkuEdit->setDate( kp()->tilitpaatetty().addDays(1) );
    ui->loppuEdit->setDate( kp()->tilikaudet()->kirjanpitoLoppuu() );
    paivita();
}

void SelausWg::alkuPvmMuuttui()
{
    // Jos siirrytään toiseen tilikauteen...
    if( kp()->tilikaudet()->tilikausiPaivalle(  ui->alkuEdit->date()).alkaa() != kp()->tilikaudet()->tilikausiPaivalle(ui->loppuEdit->date()).alkaa() )
        ui->loppuEdit->setDate( kp()->tilikaudet()->tilikausiPaivalle( ui->alkuEdit->date() ).paattyy() );
    else if( ui->alkuEdit->date() > ui->loppuEdit->date())
        ui->loppuEdit->setDate( ui->alkuEdit->date().addMonths(1).addDays(-1) );
}

void SelausWg::selaa(int kumpi)
{
    tuotePyynto_++;
    ui->etsiEdit->clear();
    lataaKoon_=true;

    if( kumpi == VIENNIT) {
        selausProxy_->setFilterFixedString(ui->etsiEdit->text());
        ui->selausView->setModel(selausProxy_);
        if( !tositeRaja_ )
            tositeRaja_ = new TositeRajaDelegaatti(this);
        ui->selausView->setItemDelegate(tositeRaja_);
    } else {
        tositeProxy_->setFilterFixedString(ui->etsiEdit->text());
        ui->selausView->setModel(tositeProxy_);
        if( !oletusDelegaatti_ )
            oletusDelegaatti_ = new TasmaysDelegaatti(this);
        ui->selausView->setItemDelegate(oletusDelegaatti_);
    }
    QTimer::singleShot(10, this, [this] { this->lataaKoot();});
    paivita();
    ui->selausView->setFocus();
}

void SelausWg::contextMenu(const QPoint &pos)
{
    QModelIndex index = ui->selausView->indexAt(pos);
    QMenu menu;
    QAction* ikkuna = menu.addAction(QIcon(":/pic/lucide/pencil.svg"),tr("Avaa uudessa ikkunassa"));

    QAction* valittu = menu.exec(ui->selausView->mapToGlobal(pos));
    if( valittu == ikkuna) {
        int id = index.data(Qt::UserRole).toInt();
        if( id ) {
            int tyyppi = index.data(TositeSelausModel::TositeTyyppiRooli).toInt();
            if( tyyppi >= TositeTyyppi::MYYNTILASKU && tyyppi < TositeTyyppi::SIIRTO) {
                naytaTositeRivilta(index.sibling(index.row(), 0));
            } else {
                LisaIkkuna *ikkuna = new LisaIkkuna;
                ikkuna->kirjaa(id);
            }
        }
    }
    // TODO: Avaus
}

void SelausWg::siirrySivulle()
{
    // Saapuneet näytetään myös pilvessä: palvelin listaa saapuneet
    // verkkolaskut, eikä niitä muuten löytäisi selauksesta
    if( ui->valintaTab->count() == SAAPUNEET)
        ui->valintaTab->addTab(QIcon(":/pic/lucide/inbox.svg"), tr("&Saapuneet"));

    ui->valintaTab->setTabEnabled(POISTETUT, kp()->yhteysModel() &&
                                 ( kp()->yhteysModel()->onkoOikeutta(YhteysModel::TOSITE_MUOKKAUS) ||
                                   kp()->yhteysModel()->onkoOikeutta(YhteysModel::TOSITE_LUONNOS)));

    selaa( ui->valintaTab->currentIndex() );
}

void SelausWg::modelResetoitu()
{
    if( ui->selausView->model() && ui->selausView->isVisible()) {
        paivitaSummat();
        paivitaSuodattimet();
    }
    kp()->odotusKursori(false);
    QTimer::singleShot(10, this, [this] { this->palautaValinta();});

}

void SelausWg::etsi(const QString &teksti)
{
    if( ui->valintaTab->currentIndex() == VIENNIT)
        selausProxy_->etsi(teksti);
    else
        tositeProxy_->etsi(teksti);
}

void SelausWg::tallennaKoot()
{
    if( lataaKoon_)
        return;
    if( ui->valintaTab->currentIndex() == VIENNIT)
        kp()->settings()->setValue("SelausViennit2", ui->selausView->horizontalHeader()->saveState());
    else
        kp()->settings()->setValue("SelausTositteet2", ui->selausView->horizontalHeader()->saveState());
}

void SelausWg::lataaKoot()
{
    lataaKoon_ = true;
    QHeaderView* otsake = ui->selausView->horizontalHeader();
    const QString avain = (ui->valintaTab->currentIndex() == VIENNIT)
                          ? QStringLiteral("SelausViennit2")
                          : QStringLiteral("SelausTositteet2");
    const QByteArray savedState = kp()->settings()->value(avain).toByteArray();
    bool stale = true;
    if( !savedState.isEmpty() ) {
        QHeaderView tmp(Qt::Horizontal);
        tmp.setModel(ui->selausView->model());
        if( tmp.restoreState(savedState) && tmp.count() == otsake->count() ) {
            otsake->restoreState(savedState);
            stale = false;
        }
    }
    if( stale ) {
        kp()->settings()->remove(avain);
        // Header is shared by both tabs: reset to the model's own order and default widths
        for( int i = 0; i < otsake->count(); i++ ) {
            otsake->moveSection(otsake->visualIndex(i), i);
            otsake->setSectionHidden(i, false);
            otsake->setSectionResizeMode(i, QHeaderView::Interactive);
            otsake->resizeSection(i, otsake->defaultSectionSize());
        }
        otsake->setStretchLastSection(true);
    }
    if( ui->valintaTab->currentIndex() == VIENNIT )
        ui->selausView->setColumnHidden( SelausModel::ALV, !kp()->asetukset()->onko(AsetusModel::AlvVelvollinen) );
    else {
        // Reconciliation counts must fit; the stretching title column gives way
        const int tarve = TasmaysDelegaatti::leveys(ui->selausView->fontMetrics()) + 20;
        if( otsake->sectionSize(TositeSelausModel::TASMAYS) < tarve )
            otsake->resizeSection(TositeSelausModel::TASMAYS, tarve);
    }
    lataaKoon_ = false;
}

void SelausWg::nuoliSelaus(bool seuraava)
{
    QDate alku = ui->alkuEdit->date();
    QDate loppu = ui->loppuEdit->date();

    if( alku.day() == 1 && loppu.addDays(1).day() == 1 && alku.daysTo(loppu) < 32) {
        // Kuukausittain
        if( seuraava ) {
            alku = alku.addMonths(1);
            loppu = alku.addMonths(1).addDays(-1);
        } else {
            loppu = alku.addDays(-1);
            alku = alku.addMonths(-1);
        }
    } else {
        // Tilikausittain
        Tilikausi kausi = Kirjanpito::db()->tilikaudet()->tilikausiPaivalle( seuraava ? loppu.addDays(1) : alku.addDays(-1) );
        alku = kausi.alkaa();
        loppu = kausi.paattyy();
    }

    ui->alkuEdit->setDate(alku);
    ui->loppuEdit->setDate(loppu);
    paivita();
}

void SelausWg::tamaKuukausi()
{
    QDate pvm = ui->alkuEdit->date();
    ui->alkuEdit->setDate(QDate(pvm.year(), pvm.month(), 1));
    ui->loppuEdit->setDate(QDate(pvm.year(), pvm.month(), pvm.daysInMonth()));
    paivita();
}

void SelausWg::tamaTilikausi()
{
    Tilikausi tilikausi = kp()->tilikausiPaivalle(ui->alkuEdit->date());
    if(tilikausi.alkaa().isValid()) {
        ui->alkuEdit->setDate(tilikausi.alkaa());
        ui->loppuEdit->setDate(tilikausi.paattyy());
        paivita();
    }
}

void SelausWg::palautaValinta()
{
    if( ui->selausView->model() && ui->selausView->isVisible()) {

        if(valittu_) {
            for(int i=0; i < ui->selausView->model()->rowCount(); i++) {
                if( ui->selausView->model()->index(i,0).data(Qt::UserRole).toInt() == valittu_) {
                    ui->selausView->selectRow(i);
                    break;
                }
            }
        }
        if( skrolli_ > -1) {
            ui->selausView->verticalScrollBar()->setSliderPosition(skrolli_);
            skrolli_ = -1;
        }
    }
}

void SelausWg::poistoMoodiin(bool poistoon)
{
    tuotePyynto_++;
    ui->poistoGroup->setVisible(poistoon);
    ui->selausView->setSelectionMode(poistoon ? QTableView::MultiSelection : QTableView::SingleSelection);
    ui->poistaNappi->setChecked( poistoon );
    if( poistoon ) {
        ui->selausView->clearSelection();
        paivitaPoistoOhje();
        connect( ui->selausView->selectionModel(), &QItemSelectionModel::selectionChanged, this, &SelausWg::paivitaPoistoOhje);
    }

    if( !poistoon && ui->selausView->selectionModel()->selectedRows().count() > 1)
        ui->selausView->clearSelection();
}

void SelausWg::paivitaPoistoOhje()
{
    if( !ui->poistoGroup->isVisible()) return;

    QModelIndexList valitutRivit = ui->selausView->selectionModel()->selectedRows(TositeSelausModel::PVM);

    const QDate lukittuPvm = kp()->tilitpaatetty();

    for(const auto& item : valitutRivit) {
        const QDate pvm = item.data(Qt::DisplayRole).toDate();
        if( pvm <= lukittuPvm) {
            ui->poistoLabel->setText( tr("Tositteita ei voi poistaa lukitulta tilikaudelta"));
            ui->teePoistoNappi->setEnabled(false);
            return;
        }
    }

    if( valitutRivit.empty()) {
        ui->poistoLabel->setText(tr("Valitse poistettavat tositteet"));
    } else if(valitutRivit.count() == 1) {
        ui->poistoLabel->setText(tr("Yksi tosite valittu poistettavaksi"));
    } else {
        ui->poistoLabel->setText(tr("%1 tositetta valittu poistettavaksi").arg(valitutRivit.count()));
    }
    ui->teePoistoNappi->setEnabled(!valitutRivit.empty());
}

void SelausWg::teePoisto()
{
    QModelIndexList valitutRivit = ui->selausView->selectionModel()->selectedRows();
    const int poistettavia = valitutRivit.count();

    if( QMessageBox::question(this, tr("Vahvista poistaminen"),
                              poistettavia > 1 ? tr("Haluatko varmasti poistaa valitsemasi %1 tositetta?").arg(poistettavia) : tr("Haluatko varmasti poistaa valitsemasi tositteen?"),
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No
    ) != QMessageBox::Yes) {
        return;
    }

    poistoLaskuri_ += poistettavia;
    for(const auto& rivi: valitutRivit) {
        KpKysely* kysely = kpk(QString("/tositteet/%1").arg(rivi.data(TositeSelausModel::TositeIdRooli).toInt()), KpKysely::DELETE);
        connect(kysely, &KpKysely::vastaus, this, &SelausWg::poistoValmis);
        connect(kysely, &KpKysely::virhe, this, &SelausWg::poistoVirhe);
        kysely->kysy();
    }
}

void SelausWg::poistoValmis()
{
    poistoLaskuri_--;
    if( poistoLaskuri_ < 1)
        emit kp()->kirjanpitoaMuokattu();
}

void SelausWg::poistoVirhe(int virhe, const QString& selitys, QVariant vastaus)
{
    Q_UNUSED(vastaus)

    // HTTP failures previously left the voucher visible without explaining why.
    poistoValmis();
    QMessageBox::warning(
        this,
        tr("Tositteen poistaminen epaonnistui"),
        tr("Palvelin ei poistanut tositetta.\n%1").arg(
            selitys.isEmpty() ? tr("Virhekoodi: %1").arg(virhe) : selitys
        )
    );
}

bool SelausWg::eventFilter(QObject *watched, QEvent *event)
{
    if( watched == ui->selausView && event->type() == QEvent::KeyPress)
    {
        QKeyEvent *keyEvent = static_cast<QKeyEvent*>(event);
        if( keyEvent->key() == Qt::Key_Enter || keyEvent->key() == Qt::Key_Return )
            naytaTositeRivilta( ui->selausView->selectionModel()->currentIndex() );
    }
    return false;
}

void SelausWg::paivitaTasmays()
{
    if( !tasmayspaivitysNappi_ )
        return;
    tasmayspaivitysNappi_->setEnabled(false);

    KpKysely* kysely = kpk(QStringLiteral("/tositteet/matching/refresh"), KpKysely::POST);
    if( !kysely ) {
        tasmayspaivitysNappi_->setEnabled(true);
        return;
    }

    connect(kysely, &KpKysely::vastaus, this, [this](QVariant* data) {
        if( tasmayspaivitysNappi_ )
            tasmayspaivitysNappi_->setEnabled(true);
        const QVariantMap m = data ? data->toMap() : QVariantMap();
        const QString status = m.value(QStringLiteral("status")).toString();
        QString viesti;
        if( status == QLatin1String("already_running")) {
            viesti = tr("Täsmäytys on jo käynnissä, yritä myöhemmin uudelleen.");
        } else {
            const int tiedostoja = m.value(QStringLiteral("processedBankFiles")).toInt();
            const int lisatty    = m.value(QStringLiteral("matchedBankVouchers")).toInt();
            viesti = tr("Täsmäytys valmis: tarkistettu %1 pankkitiedostoa, uusia täsmäytyksiä %2.")
                        .arg(tiedostoja).arg(lisatty);
            QStringList epaonnistuneet;
            for( const QVariant& f : m.value(QStringLiteral("failedBankFiles")).toList() ) {
                const QVariantMap fm = f.toMap();
                QString syy = fm.value(QStringLiteral("reason")).toString();
                if( syy == QLatin1String("bank_file_unreadable") )
                    syy = tr("tiedostoa ei voitu lukea");
                epaonnistuneet << ( syy.isEmpty() ? fm.value(QStringLiteral("file")).toString()
                                                  : QStringLiteral("%1 (%2)").arg(fm.value(QStringLiteral("file")).toString(), syy) );
            }
            if( !epaonnistuneet.isEmpty() )
                viesti += QStringLiteral("\n\n") + tr("Näitä pankkitiedostoja ei voitu käsitellä:") +
                          QStringLiteral("\n") + epaonnistuneet.join(QLatin1Char('\n'));
        }
        QMessageBox::information(this, tr("Täsmäytyksen päivitys"), viesti);
        paivita();
    });

    // First argument is a QNetworkReply::NetworkError, not the HTTP status
    connect(kysely, &KpKysely::virhe, this, [this](int, const QString& selitys, QVariant vastaus) {
        if( tasmayspaivitysNappi_ )
            tasmayspaivitysNappi_->setEnabled(true);
        QString viesti;
        const QVariantMap m = vastaus.toMap();
        const int http = m.value(QStringLiteral("httpStatus")).toInt();
        const QString virhekoodi = m.value(QStringLiteral("code"), m.value(QStringLiteral("errorCode"))).toString().toLower();
        const QString syy = m.value(QStringLiteral("reason")).toString().toLower();
        if( virhekoodi == QLatin1String("automatic_matching_failed") ) {
            QString syyTeksti;
            if( syy == QLatin1String("result_copy_mismatch") )
                syyTeksti = tr("Täsmäytyksen tulokset eivät vastaa tallennettuja kopioita, joten ajo pysäytettiin, ettei vääriä tietoja tallenneta.");
            else if( syy == QLatin1String("timeout") )
                syyTeksti = tr("Automaattinen täsmäytys kesti liian kauan ja aikakatkaistiin.");
            else if( syy == QLatin1String("rebuild_failed") )
                syyTeksti = tr("Täsmäytysjonon uudelleenrakentaminen epäonnistui.");
            else if( syy == QLatin1String("internal_error") )
                syyTeksti = tr("Automaattisessa täsmäytyksessä tapahtui sisäinen virhe.");
            else
                syyTeksti = syy.isEmpty() ? virhekoodi : syy;
            viesti = tr("Täsmäytyksen päivitys keskeytyi: %1 Ota yhteys ylläpitoon.").arg(syyTeksti);
            if( m.value(QStringLiteral("partial")).toBool() )
                viesti += QStringLiteral("\n\n") + tr("Osa kuukausista ehdittiin käsitellä ennen keskeytystä.");
        } else if( virhekoodi == QLatin1String("automatic_matching_unavailable") ||
                   http == 503 || http == 504 )
            viesti = tr("Automaattinen täsmäytys ei ole tilapäisesti käytettävissä, yritä myöhemmin uudelleen.");
        else {
            // Server text is English: show only its machine-readable code
            QString tunnus = virhekoodi;
            if( tunnus.isEmpty() )
                tunnus = http ? QString::number(http) : selitys;
            viesti = tr("Täsmäytyksen päivitys epäonnistui, yritä myöhemmin uudelleen. (%1)").arg(tunnus);
        }
        QMessageBox::warning(this, tr("Täsmäytyksen päivitys"), viesti);
    });

    kysely->kysy();
}
