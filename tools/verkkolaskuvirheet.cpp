/*
   Copyright (C) 2026 AutoBook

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
#include "verkkolaskuvirheet.h"

#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"
#include "pilvi/pilvikysely.h"
#include "tools/finvoicehaku.h"
#include "model/euro.h"

#include <QTableWidget>
#include <QHeaderView>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QVBoxLayout>
#include <QLabel>
#include <QDateTime>

VerkkolaskuVirheet::VerkkolaskuVirheet(QWidget *parent)
    : QDialog(parent),
      ytunnus_(kp()->asetukset()->ytunnus().simplified())
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Verkkolaskujen noutovirheet"));
    resize(820, 420);

    QLabel* ohje = new QLabel(tr("Näiden laskujen noutoa yritettiin useaan kertaan. "
                                 "Korjaa tarvittaessa syy (esim. tilin tase-erittely) ja yritä uudelleen."));
    ohje->setWordWrap(true);

    taulu_ = new QTableWidget(0, 5, this);
    taulu_->setHorizontalHeaderLabels({tr("Saapunut"), tr("Lähettäjä"), tr("Summa"),
                                       tr("Yrityksiä"), tr("Syy")});
    taulu_->horizontalHeader()->setStretchLastSection(true);
    taulu_->verticalHeader()->hide();
    taulu_->setSelectionBehavior(QAbstractItemView::SelectRows);
    taulu_->setEditTriggers(QAbstractItemView::NoEditTriggers);

    valitutNappi_ = new QPushButton(tr("Yritä valittuja uudelleen"));
    kaikkiNappi_ = new QPushButton(tr("Yritä kaikkia uudelleen"));
    QDialogButtonBox* napit = new QDialogButtonBox(QDialogButtonBox::Close);
    napit->addButton(valitutNappi_, QDialogButtonBox::ActionRole);
    napit->addButton(kaikkiNappi_, QDialogButtonBox::ActionRole);
    connect( napit, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect( valitutNappi_, &QPushButton::clicked, this, [this] { yritaUudelleen(false); });
    connect( kaikkiNappi_, &QPushButton::clicked, this, [this] { yritaUudelleen(true); });
    connect( taulu_, &QTableWidget::itemSelectionChanged, this, [this] {
        valitutNappi_->setEnabled( !taulu_->selectedItems().isEmpty() );
    });

    QVBoxLayout* leiska = new QVBoxLayout(this);
    leiska->addWidget(ohje);
    leiska->addWidget(taulu_);
    leiska->addWidget(napit);

    lataa();
}

void VerkkolaskuVirheet::lataa()
{
    valitutNappi_->setEnabled(false);
    kaikkiNappi_->setEnabled(false);
    PilviKysely* haku = new PilviKysely( kp()->pilvi(), PilviKysely::GET,
                                         kp()->pilvi()->finvoiceOsoite() + "/invoices/" + ytunnus_ + "/failed");
    connect( haku, &KpKysely::vastaus, this, &VerkkolaskuVirheet::listaSaapuu);
    haku->kysy();
}

void VerkkolaskuVirheet::listaSaapuu(QVariant *data)
{
    const QVariantList lista = data ? data->toList() : QVariantList();
    taulu_->setRowCount(lista.count());
    for(int i = 0; i < lista.count(); i++) {
        const QVariantMap map = lista.at(i).toMap();
        auto solu = [this, i](int sarake, const QString& teksti, Qt::Alignment tasaus = Qt::AlignLeft | Qt::AlignVCenter) {
            QTableWidgetItem* item = new QTableWidgetItem(teksti);
            item->setTextAlignment(tasaus);
            taulu_->setItem(i, sarake, item);
            return item;
        };
        solu(0, map.value("received_at").toDateTime().toLocalTime().toString("dd.MM.yyyy"))
            ->setData(Qt::UserRole, map.value("id"));
        solu(1, map.value("sender").toString());
        // Summa voi puuttua (null), jolloin solu jätetään tyhjäksi
        const QVariant summa = map.value("amount");
        solu(2, summa.isNull() ? QString() : Euro::fromDouble(summa.toDouble()).display(),
             Qt::AlignRight | Qt::AlignVCenter);
        solu(3, map.value("fail_count").toString(), Qt::AlignRight | Qt::AlignVCenter);
        solu(4, map.value("last_error").toString());
    }
    taulu_->resizeColumnsToContents();
    kaikkiNappi_->setEnabled( !lista.isEmpty() );
}

void VerkkolaskuVirheet::yritaUudelleen(bool kaikki)
{
    QList<QString> idt;
    for(int i = 0; i < taulu_->rowCount(); i++) {
        if( kaikki || taulu_->item(i, 0)->isSelected())
            idt.append( taulu_->item(i, 0)->data(Qt::UserRole).toString() );
    }
    if( idt.isEmpty())
        return;

    valitutNappi_->setEnabled(false);
    kaikkiNappi_->setEnabled(false);
    kesken_ = idt.count();
    for(const QString& id : std::as_const(idt)) {
        PilviKysely* palautus = new PilviKysely( kp()->pilvi(), PilviKysely::POST,
                                                 kp()->pilvi()->finvoiceOsoite() + "/invoices/" + ytunnus_ + "/" + id + "/retry");
        auto valmis = [this] {
            if( --kesken_ == 0) {
                // Palautetut laskut noudetaan heti, lista päivitetään
                if( FinvoiceHaku::instanssi())
                    FinvoiceHaku::instanssi()->haeUudetKayttajanPyynnosta();
                lataa();
            }
        };
        connect( palautus, &KpKysely::vastaus, this, valmis);
        connect( palautus, &KpKysely::virhe, this, valmis);
        palautus->kysy();
    }
}
