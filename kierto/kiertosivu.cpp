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
#include "kiertosivu.h"
#include "ui_kiertosivu.h"

#include "kiertoselausmodel.h"
#include "db/kirjanpito.h"
#include "db/yhteysmodel.h"
#include "tools/kpdateedit.h"

#include <QSortFilterProxyModel>
#include <QStyledItemDelegate>
#include <QApplication>
#include <QPainter>
#include <QLineEdit>
#include <QLabel>
#include <QHBoxLayout>
#include <QComboBox>
#include <QLocale>
#include <QPushButton>
#include <QCheckBox>
#include "model/tosite.h"
#include "kirjaus/viennitview.h"

#include <QShortcut>
#include <QMessageBox>

namespace {

// Kaikki-välilehden suodatus: päivämääräväli ja vapaa haku
// (toimittaja, otsikko, laskun numero)
class KiertoSuodatin : public QSortFilterProxyModel
{
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;

    void asetaPaivat(const QDate& alkaa, const QDate& loppuu) { alkaa_ = alkaa; loppuu_ = loppuu; invalidateFilter(); }
    void asetaHaku(const QString& haku) { haku_ = haku.simplified(); invalidateFilter(); }
    enum Kasittely { KASITTELEMATTOMAT, KASITELLYT, KAIKKI_TILAT, EI_KASITELLYT };
    void asetaKasittely(int kasittely) { kasittely_ = kasittely; invalidateFilter(); }
    void kaytossa(bool onko) { kaytossa_ = onko; invalidateFilter(); }

protected:
    bool filterAcceptsRow(int rivi, const QModelIndex& vanhempi) const override
    {
        if( !kaytossa_ )
            return true;
        const QAbstractItemModel* m = sourceModel();
        // Käsitelty = kirjattu kirjanpitoon (tai pidemmälle)
        const int tila = m->index(rivi, 0, vanhempi).data(KiertoSelausModel::TilaRooli).toInt();
        if( kasittely_ == EI_KASITELLYT && tila != Tosite::POISTETTU ) return false;
        if( kasittely_ == KASITTELEMATTOMAT && ( tila >= Tosite::KIRJANPIDOSSA || tila == Tosite::POISTETTU )) return false;
        if( kasittely_ == KASITELLYT && tila < Tosite::KIRJANPIDOSSA ) return false;
        const QDate pvm = m->index(rivi, KiertoSelausModel::PVM, vanhempi).data(Qt::DisplayRole).toDate();
        if( alkaa_.isValid() && pvm.isValid() && pvm < alkaa_ ) return false;
        if( loppuu_.isValid() && pvm.isValid() && pvm > loppuu_ ) return false;
        if( haku_.isEmpty())
            return true;
        for( int sarake : {KiertoSelausModel::KUMPPANI, KiertoSelausModel::TUOTTEET, KiertoSelausModel::OTSIKKO})
            if( m->index(rivi, sarake, vanhempi).data().toString().simplified().contains(haku_, Qt::CaseInsensitive))
                return true;
        return false;
    }

private:
    QDate alkaa_;
    QDate loppuu_;
    QString haku_;
    int kasittely_ = KAIKKI_TILAT;
    bool kaytossa_ = false;
};

// Pelkän kuvakkeen sisältävä solu: kuvake keskelle (oletuksena se on vasemmalla)
class KeskitettyKuvakeDelegaatti : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        if( !opt.text.isEmpty() || opt.icon.isNull() ) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        // Tausta ja valinta ilman kuvaketta, kuvake itse solun keskelle
        const QIcon kuvake = opt.icon;
        opt.icon = QIcon();
        opt.features &= ~QStyleOptionViewItem::HasDecoration;
        const QWidget* widget = opt.widget;
        QStyle* tyyli = widget ? widget->style() : QApplication::style();
        tyyli->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);

        const QSize koko = option.decorationSize;
        QRect alue(QPoint(0, 0), koko);
        alue.moveCenter(option.rect.center());
        kuvake.paint(painter, alue, Qt::AlignCenter,
                     (opt.state & QStyle::State_Enabled) ? QIcon::Normal : QIcon::Disabled);
    }
};

}

KiertoSivu::KiertoSivu(QWidget *parent) :
    KitupiikkiSivu(parent),
    ui(new Ui::KiertoSivu),
    model(new KiertoSelausModel(this))
{
    ui->setupUi(this);

    // Kaikki-välilehdelle päivämäärävali ja haku; työlistalla ne piilotetaan,
    // ettei käsittelemättömiä tositteita jää vahingossa näkymättömiin
    KiertoSuodatin* suodatin = new KiertoSuodatin(this);
    suodatin->setSourceModel(model);
    suodatin->setSortRole(Qt::EditRole);
    ui->view->setModel(suodatin);
    ui->view->setSortingEnabled(true);
    // Kierto-sarakkeessa on pelkkä kuvake: keskitetään se soluun
    ui->view->setItemDelegateForColumn(KiertoSelausModel::KIERTO, new KeskitettyKuvakeDelegaatti(ui->view));

    alkuEdit_ = new KpDateEdit(this);
    loppuEdit_ = new KpDateEdit(this);
    alkuEdit_->setFixedWidth(115);
    loppuEdit_->setFixedWidth(115);
    const QDate tamaPaiva = kp()->paivamaara();
    alkuEdit_->setDate(QDate(tamaPaiva.year(), tamaPaiva.month(), 1));
    loppuEdit_->setDate(QDate(tamaPaiva.year(), tamaPaiva.month(), tamaPaiva.daysInMonth()));
    hakuEdit_ = new QLineEdit(this);
    hakuEdit_->setPlaceholderText(tr("Hae toimittajalla, otsikolla tai laskun numerolla"));
    hakuEdit_->setClearButtonEnabled(true);
    viivaLabel_ = new QLabel(QStringLiteral("–"), this);
    kasittelyCombo_ = new QComboBox(this);
    kasittelyCombo_->addItem(tr("Käsittelemättömät"), KiertoSuodatin::KASITTELEMATTOMAT);
    kasittelyCombo_->addItem(tr("Käsitellyt"), KiertoSuodatin::KASITELLYT);
    kasittelyCombo_->addItem(tr("Kaikki"), KiertoSuodatin::KAIKKI_TILAT);
    kasittelyCombo_->addItem(tr("Ei käsitellyt"), KiertoSuodatin::EI_KASITELLYT);
    connect( kasittelyCombo_, &QComboBox::currentIndexChanged, suodatin, [this, suodatin] {
        suodatin->asetaKasittely( kasittelyCombo_->currentData().toInt() );
        paivitaTilasto();
    });
    kasittelyCombo_->setCurrentIndex(1);

    // Date navigation: previous and next period
    edellinenNappi_ = new QPushButton(QIcon(":/pic/lucide/chevron-left.svg"), QString(), this);
    seuraavaNappi_ = new QPushButton(QIcon(":/pic/lucide/chevron-right.svg"), QString(), this);
    connect( edellinenNappi_, &QPushButton::clicked, this, [this] { siirraPvmVali(false); });
    connect( seuraavaNappi_, &QPushButton::clicked, this, [this] { siirraPvmVali(true); });

    ui->horizontalLayout->addWidget(kasittelyCombo_);
    ui->horizontalLayout->addWidget(edellinenNappi_);
    ui->horizontalLayout->addWidget(alkuEdit_);
    ui->horizontalLayout->addWidget(viivaLabel_);
    ui->horizontalLayout->addWidget(loppuEdit_);
    ui->horizontalLayout->addWidget(seuraavaNappi_);
    // Search box only as wide as it needs to be; the stats go to the right
    hakuEdit_->setMinimumWidth(hakuEdit_->fontMetrics().horizontalAdvance(QStringLiteral("M")) * 16);
    hakuEdit_->setMaximumWidth(hakuEdit_->fontMetrics().horizontalAdvance(QStringLiteral("M")) * 22);
    ui->horizontalLayout->addWidget(hakuEdit_);
    ui->horizontalLayout->addStretch(1);
    // "Kaikki" lists everything, not processed invoices too (grey); the
    // combo above narrows it. The stats show the counts of the date range.
    model->naytaPoistetut(true);
    tilastoWidget_ = new QWidget(this);
    QHBoxLayout* tilastoLayout = new QHBoxLayout(tilastoWidget_);
    tilastoLayout->setContentsMargins(0, 0, 0, 0);
    tilastoLayout->setSpacing(6);
    const char* kuvakkeet[] = {
        ":/pic/lucide/file-text.svg", ":/pic/lucide/circle-alert-amber.svg",
        ":/pic/lucide/circle-check-big.svg", ":/pic/lucide/circle-off-lightgray.svg",
        ":/pic/lucide/euro.svg"
    };
    for( size_t i = 0; i < tilastoLuvut_.size(); ++i ) {
        QLabel* kuvake = new QLabel(tilastoWidget_);
        kuvake->setPixmap(QIcon(kuvakkeet[i]).pixmap(18, 18));
        tilastoKuvakkeet_[i] = kuvake;
        tilastoLayout->addWidget(kuvake);
        tilastoLuvut_[i] = new QLabel(tilastoWidget_);
        tilastoLayout->addWidget(tilastoLuvut_[i]);
        if( i + 1 < tilastoLuvut_.size() ) tilastoLayout->addSpacing(8);
    }
    ui->horizontalLayout->addWidget(tilastoWidget_);
    connect( model, &QAbstractItemModel::modelReset, this, &KiertoSivu::paivitaTilasto);
    connect( suodatin, &QAbstractItemModel::layoutChanged, this, &KiertoSivu::paivitaTilasto);
    connect( suodatin, &QAbstractItemModel::modelReset, this, &KiertoSivu::paivitaTilasto);
    connect( suodatin, &QAbstractItemModel::rowsInserted, this, &KiertoSivu::paivitaTilasto);
    connect( suodatin, &QAbstractItemModel::rowsRemoved, this, &KiertoSivu::paivitaTilasto);

    auto paivitaSuodatus = [this, suodatin] {
        suodatin->asetaPaivat( alkuEdit_->date(), loppuEdit_->date() );
        model->asetaPaivat( alkuEdit_->date(), loppuEdit_->date() );
    };
    connect( alkuEdit_, &KpDateEdit::dateChanged, this, paivitaSuodatus);
    connect( loppuEdit_, &KpDateEdit::dateChanged, this, paivitaSuodatus);
    connect( alkuEdit_, &KpDateEdit::dateChanged, this, &KiertoSivu::paivitaTilasto);
    connect( loppuEdit_, &KpDateEdit::dateChanged, this, &KiertoSivu::paivitaTilasto);
    connect( hakuEdit_, &QLineEdit::textChanged, suodatin, [suodatin](const QString& t) { suodatin->asetaHaku(t); });
    connect( hakuEdit_, &QLineEdit::textChanged, this, &KiertoSivu::paivitaTilasto);
    paivitaSuodatus();
    suodatin_ = suodatin;
    naytaSuodatus(false);
    ui->view->horizontalHeader()->setSectionResizeMode(KiertoSelausModel::OTSIKKO, QHeaderView::Stretch);

    ui->tab->addTab(QIcon(":/pic/lucide/inbox.svg"), QString());
    ui->tab->addTab(QIcon(":/pic/lucide/repeat-lightgray.svg"), QString());
    paivitaTabTekstit();

    connect( ui->view, &QTableView::clicked, this, &KiertoSivu::naytaTosite);
    for( const QKeySequence& nappain : {QKeySequence(Qt::Key_Return), QKeySequence(Qt::Key_Enter)}) {
        QShortcut* pikanappain = new QShortcut(nappain, ui->view, nullptr, nullptr, Qt::WidgetShortcut);
        connect( pikanappain, &QShortcut::activated, this, [this] { naytaTosite(ui->view->currentIndex()); });
    }
    connect( ui->tab, &QTabBar::currentChanged, this, &KiertoSivu::vaihdaTab);
}

KiertoSivu::~KiertoSivu()
{
    delete ui;
}

void KiertoSivu::changeEvent(QEvent *event)
{
    KitupiikkiSivu::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        ui->retranslateUi(this);
        paivitaTabTekstit();
    }
}

void KiertoSivu::paivitaTabTekstit()
{
    // ui->tab's two entries are added dynamically in the constructor above,
    // not through Designer, so ui->retranslateUi(this) never touches them --
    // they need their own explicit refresh on every LanguageChange.
    ui->tab->setTabText(TYOLISTA, tr("Työlista"));
    ui->tab->setTabText(KAIKKI, tr("Kaikki"));
    if( kasittelyCombo_ && kasittelyCombo_->count() == 4) {
        kasittelyCombo_->setItemText(0, tr("Käsittelemättömät"));
        kasittelyCombo_->setItemText(1, tr("Käsitellyt"));
        kasittelyCombo_->setItemText(2, tr("Kaikki"));
        kasittelyCombo_->setItemText(3, tr("Ei käsitellyt"));
    }
    if( edellinenNappi_) {
        edellinenNappi_->setToolTip(tr("Edellinen jakso"));
        seuraavaNappi_->setToolTip(tr("Seuraava jakso"));
    }
    if( tilastoWidget_ ) {
        const QString vihjeet[] = {tr("Kaikki"), tr("Käsittelemättömät"),
                                   tr("Käsitellyt"), tr("Ei käsitellyt"), QStringLiteral("€")};
        for( size_t i = 0; i < tilastoLuvut_.size(); ++i ) {
            tilastoKuvakkeet_[i]->setToolTip(vihjeet[i]);
            tilastoLuvut_[i]->setToolTip(vihjeet[i]);
        }
    }
    paivitaTilasto();
}

void KiertoSivu::siirrySivulle()
{
    if( !kp()->yhteysModel())
        return;
    if( !kp()->yhteysModel()->onkoOikeutta(YhteysModel::KIERTO_SELAAMINEN)) {
        ui->tab->setCurrentIndex(TYOLISTA);
        ui->tab->setTabEnabled(KAIKKI, false);
        model->naytaKaikki(false);
    } else {
        ui->tab->setTabEnabled(KAIKKI, true);       
    }
    model->lataa();
}

void KiertoSivu::naytaTuotteet(const QModelIndex &index)
{
    const QVariantList tuotteet = index.data(KiertoSelausModel::TuotteetRooli).toList();
    if( !tuotteet.isEmpty() ) {
        ++tuotePyynto_;
        ViennitView::naytaTuotteet(this, tuotteet);
        return;
    }

    // Kirjatun tositteen listavastaus ei sisällä tuotteita: hae koko tosite
    // samalla tavalla kuin selaussivun tuotesaraketta napsautettaessa.
    KpKysely* kysely = kpk(QString("/tositteet/%1").arg(index.data(KiertoSelausModel::IdRooli).toInt()));
    if( !kysely ) return;
    const int pyynto = ++tuotePyynto_;
    connect( kysely, &KpKysely::vastaus, this, [this, pyynto](QVariant* data) {
        if( pyynto != tuotePyynto_ ) return;
        QVariantList items;
        for( const QVariant& v : data->toMap().value("viennit").toList() )
            for( const QVariant& item : v.toMap().value("items").toList() )
                if( !items.contains(item) ) items.append(item);
        ViennitView::naytaTuotteet(this, items);
    });
    connect( kysely, &KpKysely::virhe, this, [this, pyynto](int, const QString& selitys, QVariant) {
        if( pyynto == tuotePyynto_ )
            QMessageBox::warning(this, ViennitView::tr("Tuotteet"), selitys);
    });
    kysely->kysy();
}

void KiertoSivu::naytaTosite(const QModelIndex &index)
{
    if( index.isValid() && index.column() == KiertoSelausModel::TUOTTEET ) {
        naytaTuotteet(index);
        return;
    }
    if( index.isValid()) {
        ++tuotePyynto_;
        QList<int> lista;
        for(int i=0; i < index.model()->rowCount(); i++) {
            lista.append( index.sibling(i,0).data(KiertoSelausModel::IdRooli).toInt() );
        }

        emit tositeValittu( index.data(KiertoSelausModel::IdRooli).toInt(), lista, KirjausSivu::PALATAAN_AINA);
    }
}

void KiertoSivu::vaihdaTab(int tab)
{
    model->naytaKaikki(tab == KAIKKI);
    naytaSuodatus(tab == KAIKKI);
}

void KiertoSivu::siirraPvmVali(bool seuraava)
{
    QDate alku = alkuEdit_->date();
    QDate loppu = loppuEdit_->date();
    if( !alku.isValid() || !loppu.isValid())
        return;
    if( alku.day() == 1 && loppu.addDays(1).day() == 1 ) {
        const int kk = (loppu.year() - alku.year()) * 12 + loppu.month() - alku.month() + 1;
        alku = alku.addMonths(seuraava ? kk : -kk);
        loppu = alku.addMonths(kk).addDays(-1);
    } else {
        const qint64 paivia = alku.daysTo(loppu) + 1;
        alku = alku.addDays(seuraava ? paivia : -paivia);
        loppu = loppu.addDays(seuraava ? paivia : -paivia);
    }
    if( seuraava ) { loppuEdit_->setDate(loppu); alkuEdit_->setDate(alku); }
    else { alkuEdit_->setDate(alku); loppuEdit_->setDate(loppu); }
}

void KiertoSivu::paivitaTilasto()
{
    if( !tilastoWidget_ )
        return;
    // Counts cover the date range and search; the amount follows the visible rows.
    int kasittelemattomat = 0, kasitellyt = 0, eiKasitellyt = 0;
    const QDate alku = alkuEdit_->date();
    const QDate loppu = loppuEdit_->date();
    const QString haku = hakuEdit_->text().simplified();
    for( int i = 0; i < model->rowCount(); i++) {
        const QDate pvm = model->index(i, KiertoSelausModel::PVM).data(Qt::DisplayRole).toDate();
        if( alku.isValid() && pvm.isValid() && pvm < alku ) continue;
        if( loppu.isValid() && pvm.isValid() && pvm > loppu ) continue;
        if( !haku.isEmpty() &&
            !model->index(i, KiertoSelausModel::KUMPPANI).data().toString().simplified().contains(haku, Qt::CaseInsensitive) &&
            !model->index(i, KiertoSelausModel::TUOTTEET).data().toString().simplified().contains(haku, Qt::CaseInsensitive) &&
            !model->index(i, KiertoSelausModel::OTSIKKO).data().toString().simplified().contains(haku, Qt::CaseInsensitive))
            continue;
        const int tila = model->index(i, 0).data(KiertoSelausModel::TilaRooli).toInt();
        if( tila == Tosite::POISTETTU ) { eiKasitellyt++; continue; }
        if( tila >= Tosite::KIRJANPIDOSSA ) kasitellyt++; else kasittelemattomat++;
    }
    double summa = 0.0;
    for( int i = 0; i < suodatin_->rowCount(); ++i )
        summa += suodatin_->index(i, KiertoSelausModel::SUMMA).data(Qt::EditRole).toDouble();
    tilastoLuvut_[0]->setText(QString::number(kasittelemattomat + kasitellyt + eiKasitellyt));
    tilastoLuvut_[1]->setText(QString::number(kasittelemattomat));
    tilastoLuvut_[2]->setText(QString::number(kasitellyt));
    tilastoLuvut_[3]->setText(QString::number(eiKasitellyt));
    tilastoLuvut_[4]->setText(QLocale().toString(summa, 'f', 2));
    tilastoWidget_->setToolTip(tr("Yhteensä %1 kpl · käsittelemättä %2 · käsitelty %3 · ei käsitelty %4 · %5 €")
                           .arg(kasittelemattomat + kasitellyt + eiKasitellyt)
                           .arg(kasittelemattomat).arg(kasitellyt).arg(eiKasitellyt)
                           .arg(QLocale().toString(summa, 'f', 2)));
}

void KiertoSivu::naytaSuodatus(bool nayta)
{
    for( QWidget* w : std::initializer_list<QWidget*>{kasittelyCombo_, edellinenNappi_, alkuEdit_, viivaLabel_, loppuEdit_, seuraavaNappi_, hakuEdit_, tilastoWidget_})
        w->setVisible(nayta);
    static_cast<KiertoSuodatin*>(suodatin_)->kaytossa(nayta);
}
