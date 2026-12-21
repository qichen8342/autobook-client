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
#include "palkkatilimaaritys.h"
#include "db/kirjanpito.h"
#include "tools/tilicombo.h"
#include <QJsonDocument>
#include <QDebug>
#include <QMap>
#include "ui_palkkatilimaaritys.h"
#include "kieli/kielet.h"
#include <QLabel>
#include <QGridLayout>   // ⭐ 监听语言切换

PalkkatiliMaaritys::PalkkatiliMaaritys()
{
    ui = new Ui::PalkkatiliMaaritys;
    ui->setupUi(this);
    // Pitkät tilien nimet (muut kielet kuin suomi) rivitetään eikä katkaista
    for( QLabel* label : findChildren<QLabel*>())
        label->setWordWrap(true);

    // Kululaskujen velka työntekijöille (KV): oma tili, ei jaeta
    // nettopalkan tai muiden käyttöjen kanssa. Pilvi ja kululaskut lukevat
    // saman palkkatilit.KV-asetuksen.
    {
        QLabel* kvLabel = new QLabel(tr("Kululaskujen velka työntekijöille"), this);
        kvLabel->setObjectName(QStringLiteral("label_kv"));
        TiliCombo* kv = new TiliCombo(this);
        kv->setObjectName(QStringLiteral("comboBox_kv"));
        kv->setProperty("pkoodi", QStringLiteral("KV"));
        kv->setEnabled(false);
        kv->setToolTip(ui->comboBox_6->toolTip());
        kvLabel->setBuddy(kv);
        const int rivi = ui->gridLayout_3->rowCount();
        ui->gridLayout_3->addWidget(kvLabel, rivi, 0);
        ui->gridLayout_3->addWidget(kv, rivi, 1);
    }

    // ⭐ 语言切换时：1) 重新翻译静态 UI；2) 强制刷新每个下拉框的可见文本
    if (Kielet::instanssi()) {
        connect(Kielet::instanssi(), &Kielet::kieliVaihtui, this, [this](const QString&){
            // 重新翻译界面静态文本（标签、分组标题等）
            ui->retranslateUi(this);
            // 对每个工资科目下拉框，轻触发一次当前索引，促使其重绘当前可见项
            const auto combos = findChildren<TiliCombo*>();
            for (TiliCombo* tcombo : combos) {
                int idx = tcombo->currentIndex();
                if (idx >= 0) tcombo->setCurrentIndex(idx);
            }
        });
    }
}

void PalkkatiliMaaritys::changeEvent(QEvent *event)
{
    MaaritysWidget::changeEvent(event);
    if( event->type() != QEvent::LanguageChange )
        return;
    // Mirrors the kieliVaihtui handler above -- that one only fires on a
    // chart/content-language change, not a pure UI-language switch.
    ui->retranslateUi(this);
    if( QLabel* kvLabel = findChild<QLabel*>(QStringLiteral("label_kv")))
        kvLabel->setText(tr("Kululaskujen velka työntekijöille"));
    if( TiliCombo* kv = findChild<TiliCombo*>(QStringLiteral("comboBox_kv")))
        kv->setToolTip(ui->comboBox_6->toolTip());
    const auto combos = findChildren<TiliCombo*>();
    for (TiliCombo* tcombo : combos) {
        int idx = tcombo->currentIndex();
        if (idx >= 0) tcombo->setCurrentIndex(idx);
    }
}

namespace {
// Kunkin palkkatilikentän luonteen mukainen tilityyppisuodatin (kulu/velka/saatava/tuotto)
QString pkoodinTyyppisuodatin(const QString& koodi)
{
    static const QMap<QString,QString> kartta{
        // Palkat-ryhmä
        {"PA","D.*"}, {"PI","D.*"}, {"LK","D.*"}, {"LS","D.*"}, {"LU","D.*"},
        {"LV","D.*"}, {"LJ","D.*"}, {"LL","B.*"},
        // Korvaukset
        {"KM","D.*"}, {"PR","D.*"}, {"AT","D.*"}, {"YM","D.*"},
        // Kululaskujen velka työntekijöille
        {"KV","B.*"},
        // Kelan sairauspäivärahakorvaus
        {"KR","A.*"}, {"KO","[CD].*"},
        // Työntekijöiden maksut (pidätykset, velkaa sivulliselle)
        {"EP","B.*"}, {"EL","B.*"}, {"TV","B.*"}, {"AY","B.*"}, {"UO","B.*"},
        // Sairausvakuutusmaksu
        {"SV","D.*"}, {"SB","B.*"},
        // Työnantajan velat
        {"TE","B.*"}, {"UE","B.*"}, {"AE","B.*"}, {"GL","B.*"},
        // Työnantajan kulut
        {"ET","D.*"}, {"TT","D.*"}, {"PT","D.*"}, {"GT","D.*"}
    };
    return kartta.value(koodi, "[ABCD].*");
}
}

bool PalkkatiliMaaritys::nollaa()
{
    QVariantMap palkkatilit = QJsonDocument::fromJson( kp()->asetukset()->asetus(AsetusModel::Palkkatilit).toUtf8() ).toVariant().toMap();

    for( TiliCombo* tcombo : findChildren<TiliCombo*>() )  {
        QString koodi = tcombo->property("pkoodi").toString();
        int tili = palkkatilit.value(koodi).toInt();
        tcombo->suodataTyypilla(pkoodinTyyppisuodatin(koodi),true);
        tcombo->valitseTili(tili);
        connect( tcombo, &TiliCombo::tiliValittu, this, &PalkkatiliMaaritys::ilmoitaMuokattu);
    }
    lahtotilanne_ = taulu();
    return true;
}

bool PalkkatiliMaaritys::tallenna()
{
    lahtotilanne_ = taulu();
    QString asetus = QString::fromUtf8(QJsonDocument::fromVariant(lahtotilanne_).toJson(QJsonDocument::Compact));
    kp()->asetukset()->aseta("palkkatilit", asetus);
    emit tallennaKaytossa(false);
    return true;
}

bool PalkkatiliMaaritys::onkoMuokattu()
{
    QString asetus = QString::fromUtf8(QJsonDocument::fromVariant(taulu()).toJson(QJsonDocument::Compact));
    QString verrokki = QString::fromUtf8(QJsonDocument::fromVariant(lahtotilanne_).toJson(QJsonDocument::Compact));
    return asetus != verrokki;
}

QVariantMap PalkkatiliMaaritys::taulu() const
{
    QVariantMap tilit;
    for( TiliCombo* tcombo : findChildren<TiliCombo*>() )  {
        QString koodi = tcombo->property("pkoodi").toString();
        tilit.insert(koodi, tcombo->valittuTilinumero());
    }
    return tilit;
}

void PalkkatiliMaaritys::ilmoitaMuokattu()
{
    emit tallennaKaytossa(onkoMuokattu());
}
