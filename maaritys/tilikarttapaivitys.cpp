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
#include "tilikarttapaivitys.h"

#include "uusikirjanpito/uusivelho.h"

#include "db/kirjanpito.h"
#include "db/yhteysmodel.h"
#include "db/tilimodel.h"          // ✅ 用于发 dataChanged 的角色常量
#include "pilvi/pilvimodel.h"

#include "tilikartta.h"            // ✅ 重建“账号→多语言名称”索引
#include "kieli/kielet.h"          // （可选）语言相关

#include <QDate>
#include <QFile>
#include <QJsonDocument>
#include <QMap>
#include <QMessageBox>
#include <QDebug>
#include <QDialog>
#include "ui_paivitetaandlg.h"

TilikarttaPaivitys::TilikarttaPaivitys(QWidget *parent)
    : MaaritysWidget(parent),
      ui( new Ui::TilikarttaPaivitys)
{
    ui->setupUi(this);

    connect(ui->paivitaNappi, &QPushButton::clicked,
            this, &TilikarttaPaivitys::paivita);
}

void TilikarttaPaivitys::changeEvent(QEvent *event)
{
    MaaritysWidget::changeEvent(event);
    if( event->type() == QEvent::LanguageChange )
        ui->retranslateUi(this);
}

bool TilikarttaPaivitys::nollaa()
{
    ui->karttaNimi->setText( kp()->asetukset()->asetus(AsetusModel::Tilikartta) );

    QDate nykypvm = kp()->asetukset()->pvm(AsetusModel::TilikarttaPvm);
    QDate uusipvm = paivitysPvm();

    ui->nykyPvm->setText( nykypvm.toString("dd.MM.yyyy"));
    ui->uusiPvm->setText( uusipvm.toString("dd.MM.yyyy"));

    ui->varmuusLabel->setVisible( !qobject_cast<PilviModel*>( kp()->yhteysModel() ) );

    ui->paivitaNappi->setEnabled( uusipvm > nykypvm );
    return true;
}

QDate TilikarttaPaivitys::paivitysPvm()
{
    const QString polku = ":/tilikartat/" + kp()->asetukset()->asetus(AsetusModel::VakioTilikartta) + ".kitsaskartta";
    QFile kartta(polku);
    if (kartta.open(QIODevice::ReadOnly)) {
        return QJsonDocument::fromJson(kartta.readAll())
                .toVariant().toMap()
                .value("asetukset").toMap()
                .value("TilikarttaPvm").toDate();
    }
    return QDate();
}

bool TilikarttaPaivitys::onkoPaivitettavaa()
{
    const QDate nykypvm = kp()->asetukset()->pvm("TilikarttaPvm");
    const QDate uusipvm = paivitysPvm();
    return uusipvm > nykypvm;
}

void TilikarttaPaivitys::paivita()
{
    ui->paivitaNappi->setEnabled(false);
    odotaDlg = new QDialog(this);
    odotaUi = new Ui::PaivitetaanDlg();
    odotaUi->setupUi(odotaDlg);
    odotaDlg->show();
    qApp->processEvents();

    KpKysely *kysely = kpk("/init", KpKysely::PATCH);

    connect(kysely, &KpKysely::vastaus, this, &TilikarttaPaivitys::paivitetty);
    connect(kysely, &KpKysely::virhe, this, &TilikarttaPaivitys::paivitysEpaonnistui);

    const QString polku = ":/tilikartat/" + kp()->asetukset()->asetus(AsetusModel::VakioTilikartta) + ".kitsaskartta";
    kysely->kysy(UusiVelho::kartta(polku));
}

void TilikarttaPaivitys::paivitysEpaonnistui(int virhe, const QString& viesti)
{
    if (odotaDlg) {
        odotaDlg->close();
        delete odotaUi;
        delete odotaDlg;
        odotaDlg = nullptr;
    }
    ui->paivitaNappi->setEnabled(true);
    QMessageBox::critical(this, tr("Tilikartan päivittäminen epäonnistui"),
                          tr("Tilikartan päivittäminen epäonnistui:\n%1 %2").arg(virhe).arg(viesti));
}

void TilikarttaPaivitys::paivitetty()
{
    if (odotaDlg) {
        odotaDlg->close();
        delete odotaUi;
        delete odotaDlg;
        odotaDlg = nullptr;
    }
    ui->paivitaNappi->setEnabled(true);

    // ✅ 1) 成功提示
    QMessageBox::information(this, tr("Tilikartta päivitetty"),
                             tr("Tilikartta päivitetty uuteen versioon"));

    // ✅ 2) 重新初始化后端连接/缓存（保留你原逻辑）
    kp()->yhteysModel()->alusta();
    emit kp()->perusAsetusMuuttui();

    // ✅ 3) 关键：重建“账号→多语言名称”的内存索引
    if (auto *tk = Tilikartta::instanssi()) {
        // 要求在 Tilikartta 中提供 void rebuildIndex() 槽函数，
        // 从 tilit.json / kitsaskartta 重建 QHash<int,Monikielinen>
        QMetaObject::invokeMethod(tk, "rebuildIndex", Qt::DirectConnection);

        // 若你在 Tilikartta 里声明了信号：void nimiKarttaPaivittyi();
        // 这里显式触发一下，方便其它组件（如 TiliModel）监听到并刷新。
        QMetaObject::invokeMethod(tk, "nimiKarttaPaivittyi", Qt::DirectConnection);
    }

    // ✅ 4) 兼容性保底：如果还没接 Tilikartta 的信号，直接强制刷新 TiliModel 的显示
    if (kp() && kp()->tilit()) {
        auto *model = kp()->tilit();
        const int rows = model->rowCount();
        const int cols = model->columnCount(QModelIndex());
        if (rows > 0 && cols > 0) {
            emit model->dataChanged(model->index(0, 0),
                                    model->index(rows - 1, cols - 1),
                                    { Qt::DisplayRole,
                                      TiliModel::NimiRooli,
                                      TiliModel::NroNimiRooli });
        }
    }
}

QVariantMap TilikarttaPaivitys::lataaPaivitys(const QString &polku)
{
    QVariantMap map;
    map.insert("asetukset", UusiVelho::asetukset(polku));
    QFile tilit(polku + "/tilit.json");
    if (tilit.open(QIODevice::ReadOnly)) {
        map.insert("tilit", QJsonDocument::fromJson(tilit.readAll()).toVariant());
    }
    return map;
}
