/*
   Copyright (C) 2019 Arto Hyvattinen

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
#include "tositesarjamaaritys.h"
#include "db/kirjanpito.h"
#include "db/tositetyyppimodel.h"
#include "kieli/kielet.h"

#include <QEvent>
#include <QHeaderView>
#include <QJsonDocument>
#include <QSignalBlocker>

TositesarjaMaaritys::TositesarjaMaaritys() :
    ui(new Ui::Tositesarjat)
{
    ui->setupUi(this);

    connect(ui->eriSarjaan, &QRadioButton::clicked, this, &TositesarjaMaaritys::tallenna);
    connect(ui->samaRadio, &QRadioButton::clicked, this, &TositesarjaMaaritys::tallenna);
    connect(ui->kateisCheck, &QRadioButton::clicked, this, &TositesarjaMaaritys::tallenna);
    connect(ui->kateisLine, &QLineEdit::editingFinished, this, &TositesarjaMaaritys::tallenna);
    connect(ui->view, &QTableWidget::cellChanged, this, &TositesarjaMaaritys::tallenna);

    if( Kielet::instanssi() ) {
        connect(Kielet::instanssi(), &Kielet::kieliVaihtui, this, [this] { rakennaNakyma(); });
    }

    nollaa();
}

bool TositesarjaMaaritys::nollaa()
{
    ui->eriSarjaan->setChecked(kp()->asetukset()->onko(AsetusModel::EriSarjaan));
    ui->samaRadio->setChecked(!ui->eriSarjaan->isChecked());
    ui->kateisCheck->setChecked(kp()->asetukset()->onko(AsetusModel::KateisSarjaan));
    rakennaNakyma();
    return true;
}

void TositesarjaMaaritys::changeEvent(QEvent *event)
{
    MaaritysWidget::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        ui->retranslateUi(this);
        rakennaNakyma();
    }
}

void TositesarjaMaaritys::rakennaNakyma()
{
    const QSignalBlocker blocker(ui->view);

    // Keep the translated headers installed by retranslateUi().  clear() also
    // removes them, forcing a fallback through a different translation context.
    ui->view->setRowCount(0);
    if( ui->view->columnCount() != 2 ) {
        ui->view->setColumnCount(2);
        ui->retranslateUi(this);
    }

    const QVariantMap map =
        QJsonDocument::fromJson(kp()->asetukset()->asetus(AsetusModel::Tositesarjat).toUtf8())
            .toVariant().toMap();

    ui->kateisLine->setText(map.value(QStringLiteral("K")).toString());
    ui->view->setEnabled(ui->eriSarjaan->isChecked());
    ui->kateisLine->setEnabled(ui->kateisCheck->isChecked());

    int rivi = 0;
    for( int i = 0; i < kp()->tositeTyypit()->rowCount(); ++i ) {
        const int koodi = kp()->tositeTyypit()->index(i, 0).data(TositeTyyppiModel::KoodiRooli).toInt();
        if( koodi < TositeTyyppi::JARJESTELMATOSITE ) {
            ui->view->insertRow(rivi);

            auto *item0 = new QTableWidgetItem(
                kp()->tositeTyypit()->kuvake(koodi),
                kp()->tositeTyypit()->nimi(koodi)
            );
            item0->setFlags(Qt::ItemIsEnabled);
            ui->view->setItem(rivi, 0, item0);

            auto *item1 = new QTableWidgetItem(map.value(QString::number(koodi)).toString());
            item1->setData(Qt::UserRole, koodi);
            item1->setFlags(Qt::ItemIsEnabled | Qt::ItemIsEditable);
            ui->view->setItem(rivi, 1, item1);
            ++rivi;
        }
    }

    ui->view->insertRow(rivi);
    auto *itemSys0 = new QTableWidgetItem(QIcon(QStringLiteral(":/pic/lucide/settings.svg")),
                                          tr("Järjestelmätositteet"));
    itemSys0->setFlags(Qt::ItemIsEnabled);
    ui->view->setItem(rivi, 0, itemSys0);

    auto *itemSys1 = new QTableWidgetItem(map.value(QStringLiteral("*")).toString());
    itemSys1->setData(Qt::UserRole, QStringLiteral("*"));
    itemSys1->setFlags(Qt::ItemIsEnabled | Qt::ItemIsEditable);
    ui->view->setItem(rivi, 1, itemSys1);

    ui->view->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    ui->view->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
}

bool TositesarjaMaaritys::tallenna()
{
    QVariantMap asetukset;
    asetukset.insert("erisarjaan", ui->eriSarjaan->isChecked() ? "ON" : "EI");
    asetukset.insert("kateissarjaan", ui->kateisCheck->isChecked());

    if( ui->eriSarjaan->isChecked() ) {
        QVariantMap sarjamap;
        sarjamap.insert(QStringLiteral("K"), ui->kateisLine->text());
        for( int i = 0; i < ui->view->rowCount(); ++i ) {
            sarjamap.insert(ui->view->item(i, 1)->data(Qt::UserRole).toString(),
                            ui->view->item(i, 1)->data(Qt::DisplayRole));
        }
        asetukset.insert("tositesarjat", QJsonDocument::fromVariant(sarjamap).toJson());
    }

    kp()->asetukset()->aseta(asetukset);
    return true;
}
