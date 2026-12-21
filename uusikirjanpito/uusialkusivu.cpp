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

#include "uusialkusivu.h"
#include "debugtrace.h"

#include "ui_uusialoitus.h"
#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"
#include "tilaus/planmodel.h"
#include "toimisto/tilausikkuna.h"
#include "uusikirjanpito/uusivelho.h"

#include <QEvent>    // 处理 LanguageChange 事件
#include <QTimer>    // 兜底刷新用（可选）

UusiAlkuSivu::UusiAlkuSivu() :
    ui(new Ui::UusiAloitus)
{
    ui->setupUi(this);

    // 🔑 确保首次显示时就按当前语言绘制 .ui 中的所有文本
    ui->retranslateUi(this);

    setTitle(tr("Tervetuloa!"));  // 向导页标题

    registerField("pilveen", ui->pilveenRadio);

    // 登录状态变化时刷新说明
    connect(kp()->pilvi(), &PilviModel::kirjauduttu,
            this, &UusiAlkuSivu::paivitaKirjautuminen);

    // 打开订阅页面
    connect(ui->tilausNappi, &QPushButton::clicked, this,
            [this]() {
                TilausIkkuna::avaa(window());
            });

    // 🟢 首次加载时立即刷新动态内容（说明文字、按钮状态等）
    initializePage();

    // （可选）兜底刷新，防止翻译器稍后才加载时界面未立即更新
    QTimer::singleShot(0, this, [this]{ ui->retranslateUi(this); });
}

void UusiAlkuSivu::paivitaKirjautuminen()
{
    if (wizard()->currentPage() == this && wizard()->isVisible())
        initializePage();
}

void UusiAlkuSivu::initializePage()
{
    // 是否允许保存到云端
    ui->pilveenRadio->setEnabled(
        kp()->pilvi()->kayttajaPilvessa() &&
        (kp()->pilvi()->kayttaja().planId() ||
         kp()->pilvi()->kayttaja().cloudCount() < kp()->pilvi()->kayttaja().capacity()));

    if (!kp()->pilvi()->kayttajaPilvessa()) {
        ui->pilviInfo->setText(tr("Käyttääksesi pilveä luo ensin käyttäjätunnus "
                                  "tai kirjaudu sisään."));
    } else if (kp()->pilvi()->kayttaja().cloudCount() >= kp()->pilvi()->kayttaja().capacity()) {
        if (kp()->pilvi()->kayttaja().planId()) {
            ui->pilviInfo->setText(
                tr("Kirjanpidon tallentamisesta pilveen veloitetaan %1/kk")
                    .arg(kp()->pilvi()->kayttaja().extraMonthly().display()));
        } else {
            ui->pilviInfo->setText(
                tr("Luodaksesi enemmän kirjanpitoja pilveen sinun "
                   "on ensin tehtävä AutoBookin tilaus."));
        }
    } else if (!kp()->pilvi()->kayttaja().planId() &&
               kp()->pilvi()->kayttaja().trialActive()) {
        ui->pilviInfo->setText(
            tr("Maksuttoman kokeilujaksosi ajan sinulla voi olla yksi pilveen tallennettu kirjanpito. "
               "Ellet tee maksullista tilausta, poistetaan tämä kirjanpito kokeilujaksosi päätyttyä."));
    }

    if (kp()->pilvi()->kayttaja().planId())
        ui->tilausNappi->setText(tr("Päivitä tilauksesi"));

    if (ui->pilveenRadio->isEnabled())
        ui->pilveenRadio->setChecked(true);
    else
        ui->koneelleRadio->setChecked(true);

    // Tilauspainike piilotettu uuden kirjanpidon ohjatusta toiminnosta;
    // tilaus hoidetaan aloitussivun "Tilaus"-painikkeesta
    ui->tilausNappi->setVisible(false);
}

bool UusiAlkuSivu::validatePage()
{
    if (!ui->pilveenRadio->isChecked())
        return true;

    // Pilvi: velho päättyy tuloksella PILVI_TULOS, ja aloitussivu avaa
    // pilven "uusi kirjanpito" -verkkolomakkeen omana ikkunanaan. Lomaketta
    // ei avata velhon päälle: sisäkkäinen ikkuna sulkeutui ja jätti
    // pääikkunan lukituksi.
    QDialog* velho = wizard();      // QWizard::done on suojattu, QDialog::done julkinen
    QMetaObject::invokeMethod(velho, [velho] { velho->done(UusiVelho::PILVI_TULOS); },
                              Qt::QueuedConnection);
    return false;
}

// 语言切换时刷新 .ui 文本、标题与动态说明
void UusiAlkuSivu::changeEvent(QEvent *e)
{
    QWizardPage::changeEvent(e);
    if (e->type() == QEvent::LanguageChange) {
        ui->retranslateUi(this);   // 刷新 .ui 内所有可翻译控件
        setTitle(tr("Tervetuloa!")); // 重新设置向导页标题
        initializePage();            // 让运行期 setText(tr(...)) 的控件也更新语言
    }
}

void UusiAlkuSivu::asetaPilveen(bool pilveen)
{
    if( pilveen )
        ui->pilveenRadio->setChecked(true);
    else
        ui->koneelleRadio->setChecked(true);
}
