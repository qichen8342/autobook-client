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
#include "luotunnusdialogi.h"
#include "ui_luotunnusdialogi.h"

#include <QPushButton>
#include <QRegularExpression>
#include <QTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QEvent>                 // ★ 语言切换事件

#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"

LuoTunnusDialogi::LuoTunnusDialogi(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::LuoTunnusDialogi)
{
    ui->setupUi(this);

    // ★ 确保首次显示就按当前语言重绘 .ui 中的富文本/标签
    ui->retranslateUi(this);

    ui->ehtoBox->button(QDialogButtonBox::Ok)->setEnabled(false);
    connect(ui->ehdotCheck, &QCheckBox::clicked, this,
            [this](bool onko){ this->ui->ehtoBox->button(QDialogButtonBox::Ok)->setEnabled(onko); });
    connect(ui->ehtoBox, &QDialogButtonBox::helpRequested, this,
            [] { kp()->ohje("aloittaminen/tilaus/tunnus/"); });
    connect(ui->ehtoBox->button(QDialogButtonBox::Ok), &QPushButton::clicked, this,
            [this]{ this->ui->stackedWidget->setCurrentIndex(OSOITE); });

    ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(false);
    connect(ui->buttonBox, &QDialogButtonBox::helpRequested,
            [] { kp()->ohje("aloittaminen/tilaus/tunnus/"); });
    connect(ui->osoiteEdit, &QLineEdit::textEdited, this, &LuoTunnusDialogi::tarkastaEmail);
}

LuoTunnusDialogi::~LuoTunnusDialogi()
{
    delete ui;
}

void LuoTunnusDialogi::accept()
{
    QVariantMap map;

    map.insert("email", ui->osoiteEdit->text());
    map.insert("name", ui->nimiEdit->text());
    map.insert("channel", "desktop");
    QNetworkAccessManager *mng = kp()->networkManager();
    const QByteArray agent = QString(qApp->applicationName() + " " + qApp->applicationVersion()).toUtf8();

    ui->stackedWidget->setCurrentIndex(ODOTA);

    // Ask the server for the current terms version and record that the user
    // accepted exactly that version (the checkbox on the previous page).
    QNetworkRequest versioPyynto(QUrl(kp()->pilvi()->pilviLoginOsoite() + "/v1/terms"));
    versioPyynto.setRawHeader("User-Agent", agent);
    QNetworkReply* versio = mng->get(versioPyynto);
    connect(versio, &QNetworkReply::finished, this, [this, versio, map, mng, agent]() mutable {
        versio->deleteLater();
        QString termsVersion = QJsonDocument::fromJson(versio->readAll()).object().value("termsVersion").toString();
        if( termsVersion.isEmpty())
            termsVersion = QStringLiteral("2026-11-27");
        map.insert("terms", QVariantMap{ {"version", termsVersion}, {"accepted", true} });

        QNetworkRequest request(QUrl(kp()->pilvi()->pilviLoginOsoite() + "/users"));
        request.setRawHeader("Content-Type","application/json");
        request.setRawHeader("User-Agent", agent);
        QNetworkReply *reply = mng->post(request, QJsonDocument::fromVariant(map).toJson(QJsonDocument::Compact));
        connect(reply, &QNetworkReply::finished, this, &LuoTunnusDialogi::rekisterointiLahti);
    });
}

void LuoTunnusDialogi::tarkastaEmail()
{
    QRegularExpression emailRe(R"(^[A-Z0-9a-z._%+-]+@[A-Za-z0-9.-]+[.][A-Za-z]{2,64}$)");
    ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(emailRe.match(ui->osoiteEdit->text()).hasMatch());
}

void LuoTunnusDialogi::rekisterointiLahti()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply*>(sender());
    reply->deleteLater();
    if (reply->error()) {
        ui->onniViesti->setText(
            tr("Rekisteröinnin lähettäminen palvelimelle epäonnistui "
               "tietoliikennevirheen %1 takia.\n\n"
               "Yritä myöhemmin uudelleen").arg(reply->error()));
    } else {
        ui->onniViesti->setText(tr("Sinulle on lähetetty osoitteeseen %1 sähköpostiviesti, "
                                   "jossa olevalla linkillä pääset viimeistelemään käyttäjätunnuksen luomisen ja "
                                   "asettamaan itsellesi salasanan.\n\n").arg(ui->osoiteEdit->text()));
    }
    ui->stackedWidget->setCurrentIndex(VALMIS);
}

// ★ 语言切换时，刷新 .ui 内所有可翻译控件（含 HTML 富文本）
void LuoTunnusDialogi::changeEvent(QEvent *e)
{
    QDialog::changeEvent(e);
    if (e->type() == QEvent::LanguageChange) {
        ui->retranslateUi(this);
    }
}
