#include "maksatuswidget.h"

#include "ui_maksatus.h"
#include "uusimaksudialog.h"
#include "maksutmodel.h"
#include "model/tositeviennit.h"
#include "model/tositevienti.h"
#include "db/kirjanpito.h"

#include "model/tosite.h"

#include <QMessageBox>

MaksatusWidget::MaksatusWidget(Tosite* tosite, QWidget *parent)
    : QWidget{parent}, ui{new Ui::Maksatus}, model_{new MaksutModel(this)}, tosite_{tosite}

{
    ui->setupUi(this);

    connect( ui->uusiNappi, &QPushButton::clicked, this, &MaksatusWidget::uusiMaksu);

    ui->maksutView->setModel(model_);
    ui->maksutView->horizontalHeader()->setSectionResizeMode(MaksutModel::REF_COLUMN, QHeaderView::Stretch);

    connect( ui->maksutView, &QTableView::clicked, this, &MaksatusWidget::itemClicked);

    connect( ui->poistaNappi, &QPushButton::clicked, this, &MaksatusWidget::rejectPayment);
    connect( model_, &MaksutModel::modelReset, ui->maksutView, &QTableView::resizeColumnsToContents);
}

void MaksatusWidget::naytaVirhe(const QString &otsikko, const QString &viesti)
{
    QMessageBox::critical(this, otsikko, viesti);
}

void MaksatusWidget::virheJalkeenNaytaVirhe(KpKysely *kysely, const QString &otsikko)
{
    connect( kysely, &KpKysely::virhe, this, [this, otsikko](int, const QString& viesti, QVariant) {
        naytaVirhe(otsikko, viesti);
    });
}

MaksatusWidget::~MaksatusWidget()
{
    delete ui;
}

void MaksatusWidget::reload()
{
    ui->poistaNappi->setEnabled(false);
    model_->load( tosite_->id() );
}

void MaksatusWidget::uusiMaksu()
{
    UusiMaksuDialog dlg(this);
    const QString& partnerName = tosite_->kumppaninimi();
    const QString& iban = tosite_->lasku().iban();
    const QString& viite = tosite_->viite();
    const QDate& erapvm = tosite_->erapvm();
    const QString& laskuNumero = tosite_->laskuNumero();

    Euro summa = Euro::Zero;

    if( tosite_->viennit()->rowCount()) {
        const TositeVienti& vasta = tosite_->viennit()->vienti(0);
        if( vasta.tyyppi() % 100 == TositeVienti::VASTAKIRJAUS) {
            summa = vasta.kreditEuro();
        }
    }

    dlg.init( partnerName, iban, viite, summa, erapvm, laskuNumero );
    if(dlg.exec() == QDialog::Accepted) {
        lahetaUusiMaksu(dlg.data());
    }
}

void MaksatusWidget::lahetaUusiMaksu(const QVariant &data)
{
    // Without this, the dialog above is already closed and modal-ness
    // no longer blocks input by the time kysy() is out but before
    // reload() comes back -- a fast double-click on uusiNappi during
    // that window would create two payment records for the same
    // invoice.
    ui->uusiNappi->setEnabled(false);
    const QString url = QString("/maksut/%1").arg(tosite_->id());
    KpKysely* kysely = kpk(url, KpKysely::POST);
    virheJalkeenUusiMaksu(kysely);
    kysely->kysy(data);
}

void MaksatusWidget::virheJalkeenUusiMaksu(KpKysely *kysely)
{
    connect( kysely, &KpKysely::vastaus, this, &MaksatusWidget::reload);
    connect( kysely, &KpKysely::vastaus, this, [this] { ui->uusiNappi->setEnabled(true); });
    virheJalkeenNaytaVirhe(kysely, tr("Maksun luominen"));
    connect( kysely, &KpKysely::virhe, this, [this](int, const QString&, QVariant) { ui->uusiNappi->setEnabled(true); });
}

void MaksatusWidget::itemClicked(const QModelIndex &item)
{
    ui->poistaNappi->setEnabled( item.data(MaksutModel::RejectableRole).toBool() );
}

void MaksatusWidget::rejectPayment()
{
    const QModelIndex& current = ui->maksutView->currentIndex();
    const QString id = current.data(MaksutModel::IdRole).toString();
    if( id.isEmpty()) return;

    const QString url = QString("/maksut/%1").arg(id);
    KpKysely* kysely = kpk(url, KpKysely::DELETE);
    connect( kysely, &KpKysely::vastaus, this, &MaksatusWidget::reload);
    virheJalkeenNaytaVirhe(kysely, tr("Maksun peruminen"));
    kysely->kysy();
}
