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
#include "laskulistawidget.h"
#include "ui_laskulistawidget.h"

#include "model/laskutaulumodel.h"

#include "toimittaja/laskuntoimittaja.h"

#include "db/kirjanpito.h"
#include "lisaikkuna.h"
#include "kirjaus/kirjaussivu.h"
#include "naytin/naytinikkuna.h"
#include "laskudlg/uusimaksumuistutusdialogi.h"

#include "raportti/raportinkirjoittaja.h"
#include "naytin/naytinikkuna.h"
#include "db/yhteysmodel.h"

#include "laskuproxymodel.h"
#include "laskutuontidialogi.h"
#include "laskudlg/laskudialogitehdas.h"
#include "laskudlg/kantalaskudialogi.h"
#include "model/lasku.h"

#include "alv/alvilmoitustenmodel.h"

#include <QDebug>
#include <QMessageBox>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QPair>
#include <QLabel>
#include <QHBoxLayout>
#include <utility>

LaskulistaWidget::LaskulistaWidget(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::LaskulistaWidget),
    laskut_(new LaskuTauluModel(this)),
    proxy_(new LaskuProxyModel(this))

{
    ui->setupUi(this);

    // Tilavälilehdet omalle rivilleen päivämäärien ja haun yläpuolelle: samalla rivillä
    // viisi välilehteä ei mahtunut useimmilla kielillä (ensimmäinen vieritettiin piiloon).
    ui->horizontalLayout->removeWidget(ui->tabs);
    {
        // Tabs row: status tabs on the left, totals of the listed invoices on the right
        QHBoxLayout* rivi = new QHBoxLayout();
        rivi->addWidget(ui->tabs);
        rivi->addStretch();
        tilastoLabel_ = new QLabel(this);
        rivi->addWidget(tilastoLabel_);
        ui->verticalLayout->insertLayout(0, rivi);
    }
    ui->tabs->setExpanding(false);

    ui->tabs->addTab(QIcon(":/pic/lucide/circle-check-green.svg"),tr("&Kirjanpidossa"));
    ui->tabs->addTab(QIcon(":/pic/lucide/circle-yellow.svg"),tr("&Avoimet"));
    ui->tabs->addTab(QIcon(":/pic/lucide/circle-red.svg"),tr("&Erääntyneet"));
    ui->tabs->setCurrentIndex(1);   // Oletuksena avoimet
    paivitaValilehdet();

    proxy_->setSourceModel( laskut_ );
    ui->view->setModel( proxy_ );

    connect( ui->viiteEdit, &QLineEdit::textEdited,
             proxy_, &LaskuProxyModel::suodataNumerolla);

    sidoPvmVali(ui->alkupvm, ui->loppupvm);

    // Same date navigation as the Browse page: previous / this month / next.
    // Arrows step by the current range (a month -> month, otherwise its length).
    edellinenNappi_ = new QPushButton(QIcon(":/pic/lucide/chevron-left.svg"), QString(), this);
    kuukausiNappi_ = new QPushButton(QIcon(":/pic/lucide/calendar-days.svg"), QString(), this);
    seuraavaNappi_ = new QPushButton(QIcon(":/pic/lucide/chevron-right.svg"), QString(), this);
    {
        const int alkuIndeksi = ui->horizontalLayout->indexOf(ui->alkupvm);
        ui->horizontalLayout->insertWidget(alkuIndeksi, kuukausiNappi_);
        ui->horizontalLayout->insertWidget(alkuIndeksi, edellinenNappi_);
        ui->horizontalLayout->insertWidget(ui->horizontalLayout->indexOf(ui->loppupvm) + 1, seuraavaNappi_);
    }
    connect( edellinenNappi_, &QPushButton::clicked, this, [this] { siirraPvmVali(false); });
    connect( seuraavaNappi_, &QPushButton::clicked, this, [this] { siirraPvmVali(true); });
    connect( kuukausiNappi_, &QPushButton::clicked, this, [this] {
        const QDate pvm = kp()->paivamaara();
        ui->alkupvm->setDate(QDate(pvm.year(), pvm.month(), 1));
        ui->loppupvm->setDate(QDate(pvm.year(), pvm.month(), pvm.daysInMonth()));
    });
    paivitaNuolienTekstit();
    connect( ui->alkupvm, &KpDateEdit::dateChanged, this, &LaskulistaWidget::paivita);
    connect( ui->loppupvm, &KpDateEdit::dateChanged, this, &LaskulistaWidget::paivita);
    connect( ui->tabs, &QTabBar::currentChanged, this, &LaskulistaWidget::paivita);

    nayta( MYYNTI );

    connect( kp(), &Kirjanpito::tietokantaVaihtui, this, &LaskulistaWidget::alusta );

    connect( ui->naytaNappi, &QPushButton::clicked, this, &LaskulistaWidget::naytaLasku);
    connect( ui->kopioiNappi, &QPushButton::clicked, this, &LaskulistaWidget::kopioi);
    connect( ui->lahetaNappi, &QPushButton::clicked, this, &LaskulistaWidget::laheta);

    connect( ui->uusiNappi, &QPushButton::clicked, this, [this] {this->uusilasku(false);});
    connect( ui->ryhmalaskuNappi, &QPushButton::clicked, this, [this] {this->uusilasku(true);});
    connect( ui->tuoNappi, &QPushButton::clicked, this, [this] {
        LaskuTuontiDialogi* dlg = new LaskuTuontiDialogi(this);
        connect( dlg, &LaskuTuontiDialogi::tuotu, this, [this](const QDate& alku, const QDate& loppu) {
            // Laajennetaan päivämääräväliä, jotta tuodut luonnokset näkyvät listassa
            if( alku.isValid() && alku < ui->alkupvm->date())
                ui->alkupvm->setDate(alku);
            if( loppu.isValid() && loppu > ui->loppupvm->date())
                ui->loppupvm->setDate(loppu);
            {
                // Yksi päivitys välilehden vaihdolle (päivämäärämuutokset päivittävät itse)
                QSignalBlocker esto(ui->tabs);
                ui->tabs->setCurrentIndex(LUONNOKSET);
            }
            paivita();
        });
        dlg->open();
    });

    connect( ui->muokkaaNappi, &QPushButton::clicked, this, &LaskulistaWidget::muokkaa);    
    connect( ui->poistaNappi, &QPushButton::clicked, this, &LaskulistaWidget::poista);

    connect( ui->hyvitysNappi, &QPushButton::clicked, this, &LaskulistaWidget::hyvita);
    connect( ui->muistutusNappi, &QPushButton::clicked, this, &LaskulistaWidget::muistuta);

    connect( ui->view, &QTableView::doubleClicked, this, &LaskulistaWidget::muokkaa);

    connect( ui->view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &LaskulistaWidget::paivitaNapit);
    connect( ui->view->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &LaskulistaWidget::paivitaNapit);
    connect( ui->view, &QTableView::clicked, this, &LaskulistaWidget::paivitaNapit);
    connect( ui->vainlaskuNappi, &QPushButton::toggled, proxy_, &LaskuProxyModel::suodataLaskut);

    connect( ui->tulostaButton, &QPushButton::clicked, this, &LaskulistaWidget::raportti);

    connect( laskut_, &QAbstractTableModel::modelReset, this, [this] { ui->view->resizeColumnToContents(LaskuTauluModel::ASIAKASTOIMITTAJA); } );
    connect( proxy_, &QAbstractItemModel::modelReset, this, &LaskulistaWidget::paivitaTilasto);
    connect( proxy_, &QAbstractItemModel::layoutChanged, this, &LaskulistaWidget::paivitaTilasto);
    connect( proxy_, &QAbstractItemModel::rowsInserted, this, &LaskulistaWidget::paivitaTilasto);
    connect( proxy_, &QAbstractItemModel::rowsRemoved, this, &LaskulistaWidget::paivitaTilasto);

    ui->muistutusNappi->hide();
}

LaskulistaWidget::~LaskulistaWidget()
{
    delete ui;
}

void LaskulistaWidget::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if( event->type() != QEvent::LanguageChange )
        return;

    ui->retranslateUi(this);
    paivitaNuolienTekstit();
    paivitaKateisvalilehti();       // käteisvälilehden teksti uudella kielellä
    paivitaTilasto();

    // Every tab on ui->tabs is added dynamically in the constructor/nayta()
    // (addTab()/insertTab()), never through the .ui file, so
    // ui->retranslateUi() above never touches any of them -- all of it has
    // to be reapplied here explicitly.
    paivitaValilehdet();
}

void LaskulistaWidget::paivitaValilehdet()
{
    // Myyntinäkymässä 5 välilehteä (LUONNOKSET..ERAANTYNEET); muissa 3, jolloin
    // KAIKKI/AVOIMET/ERAANTYNEET ovat indekseissä 0..2
    const bool myynti = perusValilehdet() == 5;
    const int siirto = myynti ? 0 : -KAIKKI;
    auto aseta = [this](int i, const QString& teksti, const QString& vihje) {
        if( i < 0 || i >= ui->tabs->count()) return;
        ui->tabs->setTabText(i, teksti);
        ui->tabs->setTabToolTip(i, vihje);
    };
    if( myynti ) {
        aseta(LUONNOKSET, tr("Luonnokset"), tr("Keskeneräiset laskut, joita ei ole vielä lähetetty"));
        aseta(LAHETETTAVAT, tr("Lähetettävät"), tr("Laskut, jotka odottavat lähettämistä"));
    }
    aseta(KAIKKI + siirto, myynti ? tr("&Kirjanpidossa") : tr("Kaikki"),
          tr("Kaikki kirjatut laskut, sekä maksetut että maksamattomat"));
    aseta(AVOIMET + siirto, tr("&Avoimet"), tr("Kirjatut laskut, joita ei ole vielä maksettu kokonaan"));
    aseta(ERAANTYNEET + siirto, tr("&Erääntyneet"), tr("Laskut, joiden eräpäivä on mennyt eikä niitä ole maksettu kokonaan"));
}

int LaskulistaWidget::nykyinenLaji() const
{
    const int i = ui->tabs->currentIndex();
    if( ui->tabs->tabData(i).toString() == QLatin1String("kateinen") )
        return paalehti_ == MYYNTI ? LaskuTauluModel::KATEINEN_KORTTI : LaskuTauluModel::KATEINEN_HENKILO;
    return perusValilehdet() == 5 ? i : i + 2;
}

int LaskulistaWidget::perusValilehdet() const
{
    int n = 0;
    for( int i = 0; i < ui->tabs->count(); i++)
        if( ui->tabs->tabData(i).toString() != QLatin1String("kateinen") ) n++;
    return n;
}

void LaskulistaWidget::paivitaKateisvalilehti()
{
    // Ostoissa neljäs välilehti: käteisellä tai henkilön omilla rahoilla maksetut
    int kateinen = -1;
    for( int i = 0; i < ui->tabs->count(); i++)
        if( ui->tabs->tabData(i).toString() == QLatin1String("kateinen") ) kateinen = i;
    const bool tarvitaan = paalehti_ == OSTO || paalehti_ == MYYNTI;
    const bool myynti = paalehti_ == MYYNTI;
    QSignalBlocker esto(ui->tabs);
    if( !tarvitaan && kateinen >= 0 ) {
        if( ui->tabs->currentIndex() == kateinen )
            ui->tabs->setCurrentIndex(0);
        ui->tabs->removeTab(kateinen);
        ui->view->setColumnHidden( LaskuTauluModel::MAKSAMATTA, false );
    } else if( tarvitaan && kateinen < 0 ) {
        kateinen = ui->tabs->addTab(QIcon(":/pic/lucide/banknote.svg"), QString());
        ui->tabs->setTabData(kateinen, QStringLiteral("kateinen"));
    }
    if( tarvitaan ) {
        ui->tabs->setTabText(kateinen, myynti ? tr("Käteis- ja korttimyynti") : tr("Käteinen / henkilön maksama"));
        ui->tabs->setTabToolTip(kateinen, myynti
            ? tr("Käteisellä tai kortilla maksettu myynti, jota ei täsmäytetä pankkitiliotteeseen (SM1)")
            : tr("Kulut ja kuitit, jotka on maksettu käteisellä tai henkilön omilla rahoilla (ei yrityksen pankkitililtä)"));
    }
}

void LaskulistaWidget::nayta(int paalehti)
{
    paalehti_ = paalehti;
    proxy_->nollaaSuodatus();
    // Välilehtien uudelleenrakennus ilman välivaiheen kyselyitä: paivita() lopussa kerran
    QSignalBlocker valilehtiEsto(ui->tabs);

    if( paalehti == MYYNTI || paalehti == ASIAKAS) {
        if( perusValilehdet() < 5) {
            ui->tabs->insertTab(LUONNOKSET,QIcon(":/pic/lucide/circle-lightgray.svg"),tr("Luonnokset"));
            ui->tabs->insertTab(LAHETETTAVAT,QIcon(":/pic/lucide/mail.svg"),tr("Lähetettävät"));
            paivitaValilehdet();
            ui->vainlaskuNappi->setVisible(true);
            ui->lahetaNappi->setVisible(true);
            ui->kopioiNappi->setVisible(true);
        }
    } else {
        if( perusValilehdet() == 5) {
            ui->tabs->removeTab(LAHETETTAVAT);
            ui->tabs->removeTab(LUONNOKSET);
            paivitaValilehdet();
            ui->vainlaskuNappi->setVisible(false);
            ui->lahetaNappi->setVisible(false);
            ui->kopioiNappi->setVisible(false);
        }
    }

    paivitaKateisvalilehti();

    if(paalehti == HUONEISTO) {
        proxy_->suodataViiteTyypilla(ViiteNumero::HUONEISTO);
    } else if( paalehti == VAKIOVIITE) {
        proxy_->suodataViiteTyypilla(ViiteNumero::VAKIOVIITE);
    }

    paivita();
}

void LaskulistaWidget::alalehti(int alalehti)
{
    ui->tabs->setCurrentIndex(alalehti);
    paivita();
}

void LaskulistaWidget::siirraPvmVali(bool seuraava)
{
    QDate alku = ui->alkupvm->date();
    QDate loppu = ui->loppupvm->date();
    if( !alku.isValid() || !loppu.isValid())
        return;
    if( alku.day() == 1 && loppu.addDays(1).day() == 1 ) {
        // Whole months: step by the same number of months
        const int kk = (loppu.year() - alku.year()) * 12 + loppu.month() - alku.month() + 1;
        alku = alku.addMonths(seuraava ? kk : -kk);
        loppu = alku.addMonths(kk).addDays(-1);
    } else {
        const qint64 paivia = alku.daysTo(loppu) + 1;
        alku = alku.addDays(seuraava ? paivia : -paivia);
        loppu = loppu.addDays(seuraava ? paivia : -paivia);
    }
    // Set the end first when moving forward so the linked range stays valid
    if( seuraava ) { ui->loppupvm->setDate(loppu); ui->alkupvm->setDate(alku); }
    else { ui->alkupvm->setDate(alku); ui->loppupvm->setDate(loppu); }
}

void LaskulistaWidget::paivitaTilasto()
{
    if( !tilastoLabel_ )
        return;
    const int laji = nykyinenLaji();
    // One row per receivable/payable entry: an invoice with two such entries
    // shows twice. Count invoices once (by voucher); sum each open item
    // (era) once. Credit notes come as negative rows and reduce the totals.
    QSet<int> tositteet;
    QSet<QPair<int,int>> erat;
    qlonglong summa = 0, avoin = 0;
    for( int i = 0; i < proxy_->rowCount(); i++) {
        const QModelIndex rivi = proxy_->index(i, 0);
        const int tosite = rivi.data(LaskuTauluModel::TositeIdRooli).toInt();
        const int era = rivi.data(LaskuTauluModel::EraIdRooli).toInt();
        tositteet.insert(tosite ? tosite : -1 - i);
        const QPair<int,int> avain(tosite, era ? era : -1 - i);
        if( erat.contains(avain))
            continue;
        erat.insert(avain);
        summa += proxy_->index(i, LaskuTauluModel::SUMMA).data(Qt::EditRole).toLongLong();
        avoin += proxy_->index(i, LaskuTauluModel::MAKSAMATTA).data(Qt::EditRole).toLongLong();
    }
    // Purchases: count payable items, since an imported voucher may bundle
    // several invoices (each its own era). Sales: count vouchers, since one
    // sales invoice can have several receivable entries.
    const bool ostot = paalehti_ == OSTO || paalehti_ == TOIMITTAJA;
    const int kpl = ostot ? erat.count() : tositteet.count();
    const QString yhteensa = Euro(summa).display(true);
    // Käteinen / henkilön maksama: avoin vain, jos maksutilillä on erä
    bool avoimia = false;
    for( int i = 0; i < proxy_->rowCount() && !avoimia; i++)
        {
        const QVariant a = proxy_->index(i, 0).data(LaskuTauluModel::AvoinnaRooli);
        avoimia = !a.isNull() && a.toDouble() > 0.0;
    }
    const bool kateislehti = laji == LaskuTauluModel::KATEINEN_HENKILO || laji == LaskuTauluModel::KATEINEN_KORTTI;
    if( kateislehti )
        ui->view->setColumnHidden( LaskuTauluModel::MAKSAMATTA, !avoimia );
    if( laji < KAIKKI || (kateislehti && !avoimia) )     // drafts / to be sent / no open items
        tilastoLabel_->setText(tr("%1 laskua · yhteensä %2").arg(kpl).arg(yhteensa));
    else
        tilastoLabel_->setText(tr("%1 laskua · yhteensä %2 · maksettu %3 · avoinna %4")
                               .arg(kpl).arg(yhteensa)
                               .arg(Euro(summa - avoin).display(true))
                               .arg(Euro(avoin).display(true)));
}

void LaskulistaWidget::paivitaNuolienTekstit()
{
    edellinenNappi_->setToolTip(tr("Edellinen jakso"));
    seuraavaNappi_->setToolTip(tr("Seuraava jakso"));
    kuukausiNappi_->setToolTip(tr("Tämä kuukausi"));
}

void LaskulistaWidget::paivita()
{
    int laji = nykyinenLaji();

    // Open and overdue invoices are always listed in full: a date range
    // would hide older unpaid invoices. The date controls are for the others.
    const bool pvmKaytossa = laji != AVOIMET && laji != ERAANTYNEET;      // käteinen/henkilö: aikaväli käytössä
    for( QWidget* w : std::initializer_list<QWidget*>{ui->alkupvm, ui->loppupvm, edellinenNappi_, kuukausiNappi_, seuraavaNappi_})
        if( w ) w->setEnabled(pvmKaytossa);

//    ui->view->setColumnHidden( LaskuTauluModel::NUMERO,  laji < KAIKKI);
    ui->view->setColumnHidden( LaskuTauluModel::MAKSAMATTA, laji < KAIKKI);
    ui->view->setColumnHidden( LaskuTauluModel::LAHETYSTAPA, laji >= KAIKKI );

    laskut_->paivita( paalehti_ == OSTO || paalehti_  == TOIMITTAJA,
                      laji,
                      // No date range at all: the server filters by invoice date
                      // when one is sent, which would drop older unpaid invoices
                      pvmKaytossa ? ui->alkupvm->date() : QDate(),
                      pvmKaytossa ? ui->loppupvm->date() : QDate() );

    paivitaNapit();
}

void LaskulistaWidget::suodataAsiakas(const QString &nimi, int asiakas)
{
    if(asiakas) {
        proxy_->suodataKumppani(asiakas);
    } else {
        proxy_->suodataTekstilla(nimi);
        asiakas_ = 0;
    }
}

void LaskulistaWidget::suodataViite(const QString &viite)
{
    proxy_->suodataViittella(viite);
}

void LaskulistaWidget::paivitaNapit()
{
    QModelIndex index = ui->view->selectionModel()->selectedRows().value(0);
    bool validi = index.isValid() && kp()->yhteysModel();

    int tyyppi = index.data(LaskuTauluModel::TyyppiRooli).toInt();
    int laskutustapa = index.data(LaskuTauluModel::LaskutustapaRooli).toInt();
    const int maksutapa = index.data(LaskuTauluModel::MaksutapaRooli).toInt();
    int tila = index.data(LaskuTauluModel::TilaRooli).toInt();

    QDate pvm = index.data(LaskuTauluModel::LaskuPvmRooli).toDate();
    bool lukittu = ( pvm <= kp()->tilitpaatetty()) || kp()->alvIlmoitukset()->onkoIlmoitettu(pvm);

    ui->lahetaNappi->setEnabled( index.isValid()
                                 && tyyppi >= TositeTyyppi::MYYNTILASKU && tyyppi <= TositeTyyppi::MAKSUMUISTUTUS &&
                                 kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAHETTAMINEN) &&
                                 pvm > kp()->tilitpaatetty()
                                );
    ui->kopioiNappi->setEnabled( index.isValid() && tyyppi == TositeTyyppi::MYYNTILASKU && kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN));

    ui->hyvitysNappi->setVisible( validi
                               && tyyppi == TositeTyyppi::MYYNTILASKU
                               && tila >= Tosite::KIRJANPIDOSSA
                               && maksutapa != Lasku::Maksutapa::ENNAKKOLASKU
                               && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN) );

    ui->naytaNappi->setEnabled( index.isValid() && kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_SELAUS));
    ui->muokkaaNappi->setEnabled( index.isValid() && !lukittu &&
                                  (laskutustapa != Lasku::TUOTULASKU ||
                                   tyyppi == TositeTyyppi::MYYNTILASKU));
    ui->muistutusNappi->setVisible( index.isValid() && (tyyppi == TositeTyyppi::MYYNTILASKU
                                                        || ( tyyppi == TositeTyyppi::MAKSUMUISTUTUS &&
                                                             laskutustapa != Lasku::TUOTULASKU))
                                    && index.data(LaskuTauluModel::EraPvmRooli).toDate() < kp()->paivamaara()
                                    && index.data(LaskuTauluModel::AvoinnaRooli).toDouble() > 1e-5
                                    && tila >= Tosite::KIRJANPIDOSSA
                                    && kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN));
    ui->ryhmalaskuNappi->setVisible(paalehti_ == MYYNTI || paalehti_ == ASIAKAS);
    // Tuonti tehdään palvelimella, joten vain pilvikirjanpidossa
    ui->tuoNappi->setVisible(paalehti_ == MYYNTI && kp()->onkoPilvessa());
    ui->tuoNappi->setEnabled( kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN));

    ui->uusiNappi->setEnabled( kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN));
    ui->ryhmalaskuNappi->setEnabled( kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN));

    if( paalehti_ == OSTO || (paalehti_ == MYYNTI && ui->tabs->currentIndex() >= LAHETETTAVAT) ) {
        if( !validi || !kp()->yhteysModel()) {
            ui->poistaNappi->setEnabled(false);
        } else if( tila < Tosite::Tila::KIRJANPIDOSSA) {
            ui->poistaNappi->setEnabled( kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN));
        } else {
            const QString summa = index.data(LaskuTauluModel::SummaRooli).toString();
            const QString avoinna = index.data(LaskuTauluModel::AvoinnaRooli).toString();
            ui->poistaNappi->setEnabled( kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAHETTAMINEN) &&
                                        !lukittu &&
                                        summa == avoinna );
        }
    } else
        // Luonnoksen voi aina poistaa
        ui->poistaNappi->setEnabled( validi && kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN));
}

void LaskulistaWidget::laheta()
{
    QModelIndexList lista = ui->view->selectionModel()->selectedRows();
    QList<int> idLista;
    for( const auto& item :  std::as_const( lista )) {
        idLista.append(item.data(LaskuTauluModel::TositeIdRooli).toInt());
    }
    if( idLista.isEmpty())
        return;
    LaskunToimittaja::toimita(idLista);
}

void LaskulistaWidget::alusta()
{
    ui->alkupvm->setDate(kp()->tilikaudet()->kirjanpitoAlkaa());
    ui->loppupvm->setDate(kp()->tilikaudet()->kirjanpitoLoppuu());
}

void LaskulistaWidget::uusilasku(bool ryhmalasku)
{
    if( kp()->tilitpaatetty() == kp()->tilikaudet()->kirjanpitoLoppuu() ) {
        QMessageBox::critical(this, tr("Laskua ei voi luoda"), tr("Kirjanpidossa ei ole avoinna olevaa tilikautta"));
        return;
    }

    if( paalehti_ == MYYNTI || paalehti_ == ASIAKAS ||
        paalehti_ >= VAKIOVIITE) {
        KantaLaskuDialogi *dlg = ryhmalasku ?
                    LaskuDialogiTehdas::ryhmalasku() :
                    LaskuDialogiTehdas::myyntilasku(asiakas_);
        connect( dlg, &KantaLaskuDialogi::tallennettuValmiina, this, [this] { this->ui->tabs->setCurrentIndex(LAHETETTAVAT); });
    } else {
        LisaIkkuna *lisa = new LisaIkkuna(this);
        lisa->kirjaa(-1, TositeTyyppi::MENO);
    }
}

void LaskulistaWidget::naytaVirhe(const QString &otsikko, const QString &viesti)
{
    QMessageBox::warning(this, otsikko, viesti);
}

void LaskulistaWidget::poistaSeuraava()
{
    if( poistolista_.isEmpty()) {
        paivita();
    } else {
        int tositeId = poistolista_.dequeue();

        KpKysely *kysely = kpk(QString("/tositteet/%1").arg(tositeId), KpKysely::DELETE );
        connect( kysely, &KpKysely::vastaus, this, &LaskulistaWidget::poistaSeuraava );
        // Without this, a failed delete silently stops the whole batch:
        // poistaSeuraava() never runs again, so the remaining queued items
        // are neither deleted nor reported, and a stale queue would linger
        // into the next delete batch.
        connect( kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
            poistolista_.clear();
            naytaVirhe(tr("Poistaminen epäonnistui"),
                       tr("Tositteen poistaminen epäonnistui.\n%1 %2").arg(koodi).arg(selitys));
            paivita();
        });
        kysely->kysy();
    }
}

void LaskulistaWidget::muokkaa()
{
    // Hakee laskun tiedot ja näyttää dialogin
    int tositeId = ui->view->selectionModel()->selectedRows().value(0).data(LaskuTauluModel::TositeIdRooli).toInt();
    int tyyppi = ui->view->currentIndex().data(LaskuTauluModel::TyyppiRooli).toInt();

    if( tyyppi >= TositeTyyppi::MYYNTILASKU && tyyppi <= TositeTyyppi::MAKSUMUISTUTUS) {
        LaskuDialogiTehdas::naytaLasku(tositeId);
    } else {
        // Ostot ja tuodut (esim. CSV) tositteet: viennit ensin, alkuperäinen tiedosto napista
        LisaIkkuna *lisa = new LisaIkkuna;
        if( KirjausSivu* sivu = lisa->kirjaa(tositeId, -1, QList<int>(), KirjausSivu::PALATAAN_AINA) )
            sivu->vientiNakyma();
    }
}

void LaskulistaWidget::kopioi()
{
    int tositeId = ui->view->selectionModel()->selectedRows().value(0).data(LaskuTauluModel::TositeIdRooli).toInt();
    if( tositeId ) {
        LaskuDialogiTehdas::kopioi(tositeId);
    }
}

void LaskulistaWidget::hyvita()
{   
    int tositeId = ui->view->selectionModel()->selectedRows().value(0).data(LaskuTauluModel::TositeIdRooli).toInt();
    if( tositeId ) {
        LaskuDialogiTehdas::hyvityslasku(tositeId);
    }
}

void LaskulistaWidget::muistuta()
{
    if( kp()->onkoMaksuperusteinenAlv(kp()->paivamaara())) {
        QMessageBox::critical(this, tr("Maksuperusteinen arvonlisävero"),
                              tr("AutoBookilla ei voi laatia maksumuistutuksia, kun maksuperusteinen arvonlisävero on käytössä."));
        return;
    }

    QVariantList muistutettavat;
    for(const auto& item : ui->view->selectionModel()->selectedRows()) {
        muistutettavat.append( item.data(LaskuTauluModel::MapRooli) );
    }
    UusiMaksumuistutusDialogi* dlg = new UusiMaksumuistutusDialogi(muistutettavat, this);
    dlg->kaynnista();
    QTimer::singleShot(5000, this, &LaskulistaWidget::paivita);
}

void LaskulistaWidget::poista()
{

    const int lkm = ui->view->selectionModel()->selectedRows().count();

    if( lkm == 1) {
        QModelIndex index = ui->view->selectionModel()->selectedRows().value(0);
        int tositeId = index.data(LaskuTauluModel::TositeIdRooli).toInt();
        if( tositeId ) {
            QString viitenumero = index.data(LaskuTauluModel::ViiteRooli).toString();
            QString asiakas = index.data(LaskuTauluModel::AsiakasToimittajaNimiRooli).toString();
            if( QMessageBox::question(this, tr("Laskun poistaminen"),
                                      tr("Haluatko todella poistaa laskun%1%2? Tämä poistaa myös siihen liittyvän kirjanpitotositteen.")
                                      .arg( viitenumero.isEmpty() ? "" : tr(" viitenumerolla %1").arg(viitenumero)  )
                                      .arg( asiakas.isEmpty() ? "" : tr(" asiakkaalle %1").arg(asiakas) ) )
                    == QMessageBox::Yes) {
                poistolista_.enqueue(tositeId);
                poistaSeuraava();
            }
       }
    } else if( lkm > 1) {
        if( QMessageBox::question(this, tr("Laskujen poistaminen"),
                                  tr("Haluatko todellakin poistaa %1 laskua? Tämä poistaa myös niihin liittyvät kirjanpitotositteet.").arg(lkm))
            == QMessageBox::Yes ) {

            for(const auto& index : ui->view->selectionModel()->selectedRows()) {
                poistolista_.append( index.data(LaskuTauluModel::TositeIdRooli).toInt() );
            }
            poistaSeuraava();
        }
    }
}

void LaskulistaWidget::naytaLasku()
{
    int tositeId = ui->view->selectionModel()->selectedRows().value(0).data(LaskuTauluModel::TositeIdRooli).toInt();
    int tyyppi = ui->view->currentIndex().data(LaskuTauluModel::TyyppiRooli).toInt();
    if( tyyppi >= TositeTyyppi::MYYNTILASKU && tyyppi <= TositeTyyppi::MAKSUMUISTUTUS && tositeId) {
        NaytinIkkuna::naytaLasku(tositeId);
    } else if( tositeId) {
        LisaIkkuna *lisa = new LisaIkkuna(this);
        lisa->naytaTosite(tositeId);
    }
}

void LaskulistaWidget::raportti()
{
    QAbstractItemModel *model = ui->view->model();
    RaportinKirjoittaja rk;

    if( paalehti_ == MYYNTI || paalehti_ == ASIAKAS)
        rk.asetaOtsikko(tr("Myyntilaskut"));
    else if( paalehti_ == OSTO || paalehti_ == TOIMITTAJA)
        rk.asetaOtsikko(tr("Ostolaskut"));

    for(int i=2; i<model->columnCount(); i++)
        rk.lisaaEurosarake();
    rk.lisaaVenyvaSarake();

    RaporttiRivi otsikko;
    for(int i=0; i<model->columnCount(); i++) {
        if( i == LaskuTauluModel::LAHETYSTAPA) continue;
        otsikko.lisaa( model->headerData(i, Qt::Horizontal).toString());
    }
    rk.lisaaOtsake(otsikko);

    for(int i=0; i<model->rowCount();i++) {
        RaporttiRivi rivi;
        for(int j=0; j<model->columnCount(); j++) {
            if( j == LaskuTauluModel::LAHETYSTAPA) continue;
            QString teksti = model->index(i,j).data().toString();
            if(QDate::fromString(teksti,Qt::ISODate).isValid())
                rivi.lisaa(QDate::fromString(teksti, Qt::ISODate));
            else
                rivi.lisaa(teksti,1, teksti.contains("€"));
        }
        rk.lisaaRivi(rivi);
    }

    NaytinIkkuna::naytaRaportti(rk);
}

