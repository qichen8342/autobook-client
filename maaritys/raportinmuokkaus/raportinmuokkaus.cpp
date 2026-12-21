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
#include "raportinmuokkaus.h"
#include "ui_raportinmuokkaus.h"
#include "raporttimuokkausmodel.h"
#include "db/kirjanpito.h"

#include "ui_raporttinimikedialogi.h"
#include "raportinmuokkausdialogi.h"

#include <QJsonDocument>
#include <QDialog>
#include <QHeaderView>
#include <QInputDialog>
#include <QComboBox>
#include <QLabel>
#include <QFile>
#include <QVariantMap>
#include <utility>

#include <QEvent>

#include "kieli/kielet.h"
#include "raportti/report_key_names.h"

namespace
{

// 从 asetukset()->asetus(key) 的 JSON 里提取一个「人类可读」名称。
// 语言优先级：当前数据语言 -> fi -> en -> zh -> 用 key 兜底。

// 在 QComboBox 里通过 itemData(Qt::UserRole) 查找索引（用于恢复选中）
static int findIndexByData(QComboBox* box, const QString& key)
{
    for (int i = 0; i < box->count(); ++i) {
        if (box->itemData(i).toString() == key)
            return i;
    }
    return -1;
}

} // namespace

RaportinMuokkaus::RaportinMuokkaus(QWidget *parent)
    : MaaritysWidget(parent),
      ui(new Ui::RaportinMuokkaus),
      model_(new RaporttiMuokkausModel(this))
{
    ui->setupUi(this);

    // Selite: mihin valittu raporttimalli sopii (yrityksen kokorajat, KPL 1:4 a §)
    selite_ = new QLabel(this);
    selite_->setWordWrap(true);
    selite_->setTextFormat(Qt::RichText);
    selite_->setStyleSheet(QStringLiteral("QLabel { background: palette(alternate-base); border: 1px solid palette(mid); border-radius: 4px; padding: 6px; }"));
    ui->verticalLayout->addWidget(selite_);
    ui->view->setModel(model_);
    ui->view->horizontalHeader()->setSectionResizeMode(RaporttiMuokkausModel::TEKSTI, QHeaderView::Stretch);

    // 用索引变化信号（基于 itemData 的键名来加载）
    connect(ui->raporttiCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int){
                const QString key = ui->raporttiCombo->currentData().toString();
                lataa(key);
            });

    connect(ui->nimikeNappi,       &QPushButton::clicked, this, &RaportinMuokkaus::muokkaaNimikkeet);
    connect(ui->muokkaaNappi,      &QPushButton::clicked, this, &RaportinMuokkaus::muokkaa);
    connect(ui->lisaaEnnenNappi,   &QPushButton::clicked, this, &RaportinMuokkaus::lisaaEnnen);
    connect(ui->lisaaJalkeenNappi, &QPushButton::clicked, this, &RaportinMuokkaus::lisaaJalkeen);
    connect(ui->poistaNappi,       &QPushButton::clicked, this, &RaportinMuokkaus::poista);
    connect(ui->kopioiNappi,       &QPushButton::clicked, this, &RaportinMuokkaus::kopioiRaportti);
    connect(ui->view->selectionModel(), &QItemSelectionModel::currentChanged, this, &RaportinMuokkaus::paivitaNapit);
    connect(ui->view, &QTableView::doubleClicked, this, &RaportinMuokkaus::muokkaa);

    // 语言切换时，模型数据使用新的显示语言
    connect(Kielet::instanssi(), &Kielet::kieliVaihtui, this, [this]{
        if (model_) {
            const int r = model_->rowCount();
            const int c = model_->columnCount();
            if (r > 0 && c > 0) {
                emit model_->dataChanged(model_->index(0, 0),
                                         model_->index(r - 1, c - 1),
                                         { Qt::DisplayRole });
            }
            emit model_->headerDataChanged(Qt::Horizontal, 0, c - 1);
        }
    });

    // 首次进入时填充一次（避免外部忘记调用 nollaa）
    nollaa();
}

bool RaportinMuokkaus::nollaa()
{
    // 记住当前选中的键名，刷新后尽量恢复
    const QString oldKey = ui->raporttiCombo->currentData().toString();

    // 避免多次触发 currentIndexChanged
    const bool blocked = ui->raporttiCombo->blockSignals(true);

    ui->raporttiCombo->clear();
    // Vain raportit: "tase/PMA/nimi" -tyyppiset nimikäännökset eivät ole raportteja
    QStringList lista = ReportKeyNames::reportKeys(QStringLiteral("tase/"));
    lista.append(ReportKeyNames::reportKeys(QStringLiteral("tulos/")));

    // 显示本地化标签（含“资产负债表 / 利润表”前缀，避免两个“通用”无法区分），真实键名存到 item data 里
    for (const auto& key : std::as_const(lista)) {
        ui->raporttiCombo->addItem(ReportKeyNames::displayName(key), key);
    }

    // 恢复原选择，否则选到第一项
    int idx = findIndexByData(ui->raporttiCombo, oldKey);
    if (idx < 0 && ui->raporttiCombo->count() > 0)
        idx = 0;
    if (idx >= 0)
        ui->raporttiCombo->setCurrentIndex(idx);

    ui->raporttiCombo->blockSignals(blocked);

    // 手动加载一次，确保只触发一次 lataa()
    const QString key = ui->raporttiCombo->currentData().toString();
    if (!key.isEmpty())
        lataa(key);

    paivitaNapit(QModelIndex());
    return true;
}

bool RaportinMuokkaus::onkoMuokattu()
{
    // Verrataan lataushetken tilaan: lataa() täydentää puuttuvat kielet
    // mallista, eikä se saa näkyä käyttäjälle tallentamattomana muutoksena
    return ladattu_ != data();
}

bool RaportinMuokkaus::tallenna()
{
    // 将当前编辑内容写回到对应键名
    const QString raporttiKey = ui->raporttiCombo->currentData().toString();
    if (!raporttiKey.isEmpty())
        kp()->asetukset()->aseta(raporttiKey, data());
    ladattu_ = data();
    return true;
}

void RaportinMuokkaus::paivitaSelite(const QString &raportti)
{
    QString teksti;
    if( raportti == QStringLiteral("tase/yleinen"))
        teksti = tr("Yleinen tase: täydellinen kaava. Pakollinen muille kuin pien- ja mikroyrityksille; pienyritys voi myös käyttää sitä.");
    else if( raportti.startsWith(QStringLiteral("tase/")) && raportti.contains(QStringLiteral("PMA"), Qt::CaseInsensitive))
        teksti = tr("Pien- ja mikroyrityksen tase: lyhennetty kaava (PMA). Sallittu, kun yritys on pien- tai mikroyritys.");
    else if( raportti == QStringLiteral("tulos/yleinen"))
        teksti = tr("Yleinen tuloslaskelma: täydellinen kaava. Pakollinen muille kuin pien- ja mikroyrityksille.");
    else if( raportti == QStringLiteral("tulos/pienbrutto"))
        teksti = tr("Pienyrityksen tuloslaskelma: alkaa bruttotuloksesta. Sallittu pien- ja mikroyrityksille.");
    else if( raportti == QStringLiteral("tulos/mikrobrutto"))
        teksti = tr("Mikroyrityksen lyhyt tuloslaskelma: alkaa bruttotuloksesta, vähiten eriä. Sallittu vain mikroyrityksille.");
    else
        teksti = tr("Itse muokattu tai kopioitu raporttikaava.");
    const QString rajat = tr("Mikroyritys: enintään yksi raja ylittyy kahtena peräkkäisenä tilikautena: tase 450 000 €, liikevaihto 900 000 €, 10 henkilöä. "
                             "Pienyritys: tase 7 500 000 €, liikevaihto 15 000 000 €, 50 henkilöä (KPL 1:4 a §, tilikaudet 1.1.2024 alkaen).");
    selite_->setText(QStringLiteral("<b>%1</b><br>%2").arg(teksti.toHtmlEscaped(), rajat.toHtmlEscaped()));
}

void RaportinMuokkaus::lataa(const QString &raportti)
{
    paivitaSelite(raportti);
    // raportti 现在是键名（例如 "tase/yleinen"）
    const QString str = kp()->asetukset()->asetus(raportti);
    const QVariantMap map = QJsonDocument::fromJson(str.toUtf8()).toVariant().toMap();

    // Vanhoissa kirjanpidoissa raportin ja muodon nimistä voi puuttua kieliä
    // (esim. fa, th, es): täydennetään puuttuvat vakiotilikartan mallista.
    // Käyttäjän omat nimet säilyvät, vain tyhjät täytetään.
    QVariantMap nimet = map.value(QStringLiteral("nimi")).toMap();
    QVariantMap muodot = map.value(QStringLiteral("muoto")).toMap();
    {
        static QVariantMap malli;
        if( malli.isEmpty()) {
            QFile tiedosto(QStringLiteral(":/tilikartat/yritys.kitsaskartta"));
            if( tiedosto.open(QIODevice::ReadOnly))
                malli = QJsonDocument::fromJson(tiedosto.readAll()).toVariant().toMap().value(QStringLiteral("asetukset")).toMap();
        }
        QVariant mallinRaportti = malli.value(raportti);
        if( mallinRaportti.typeId() == QMetaType::QString)
            mallinRaportti = QJsonDocument::fromJson(mallinRaportti.toString().toUtf8()).toVariant();
        const QVariantMap mr = mallinRaportti.toMap();
        auto taydenna = [](QVariantMap& kohde, const QVariantMap& lahde) {
            for( auto it = lahde.cbegin(); it != lahde.cend(); ++it)
                if( kohde.value(it.key()).toString().trimmed().isEmpty())
                    kohde.insert(it.key(), it.value());
        };
        taydenna(nimet, mr.value(QStringLiteral("nimi")).toMap());
        taydenna(muodot, mr.value(QStringLiteral("muoto")).toMap());
    }
    nimi_.aseta(QVariant(nimet));
    muoto_.aseta(QVariant(muodot));
    model_->lataa(map.value(QStringLiteral("rivit")).toList());
    ladattu_ = data();
}

void RaportinMuokkaus::muokkaaNimikkeet()
{
    Ui::RaporttiNimikeDialogi ui;
    QDialog dlg(this);
    ui.setupUi(&dlg);

    ui.nimiView->lataa(nimi_);
    ui.muotoView->lataa(muoto_);

    connect(ui.buttonBox, &QDialogButtonBox::helpRequested, [] { kp()->ohje(QStringLiteral("asetukset/raportit/")); });

    if (dlg.exec() == QDialog::Accepted) {
        nimi_  = ui.nimiView->tekstit();
        muoto_ = ui.muotoView->tekstit();
        emit tallennaKaytossa(onkoMuokattu());
    }
}

void RaportinMuokkaus::muokkaa()
{
    const QModelIndex index = ui->view->currentIndex();
    if (index.isValid())
        model_->setData(index, RaportinmuokkausDialogi::muokkaa(index.data(Qt::EditRole).toMap()));
    ilmoitaMuokattu();
}

void RaportinMuokkaus::paivitaNapit(const QModelIndex &index)
{
    ui->muokkaaNappi->setEnabled(index.isValid());
    ui->poistaNappi->setEnabled(index.isValid());
}

void RaportinMuokkaus::ilmoitaMuokattu()
{
    emit tallennaKaytossa(onkoMuokattu());
}

void RaportinMuokkaus::kopioiRaportti()
{
    const QString uusi = QInputDialog::getText(this,
                                               tr("Raportin kopioiminen"),
                                               tr("Anna uuden raportin tunnus. \nTunnusta ei näytetä käyttäjälle"));
    if (uusi.isEmpty())
        return;

    const QString nykyinenKey = ui->raporttiCombo->currentData().toString();
    const QString alkuosa     = nykyinenKey.left(nykyinenKey.indexOf('/'));
    const QString uusiTunnus  = alkuosa + "/" + uusi;

    muoto_ = Monikielinen();
    kp()->asetukset()->aseta(uusiTunnus, data());

    // 重新加载下拉框并选中新建项
    nollaa();
    const int idx = findIndexByData(ui->raporttiCombo, uusiTunnus);
    if (idx >= 0)
        ui->raporttiCombo->setCurrentIndex(idx);

    muokkaaNimikkeet();
}

void RaportinMuokkaus::lisaaEnnen()
{
    const QModelIndex index = ui->view->currentIndex();
    const QVariantMap data  = RaportinmuokkausDialogi::uusi();
    if (!data.isEmpty()) {
        if (index.isValid())
            model_->lisaaRivi(index.row(), data);
        else
            model_->lisaaRivi(0, data);
        ilmoitaMuokattu();
    }
}

void RaportinMuokkaus::lisaaJalkeen()
{
    const QModelIndex index = ui->view->currentIndex();
    const QVariantMap data  = RaportinmuokkausDialogi::uusi();
    if (!data.isEmpty()) {
        if (index.isValid())
            model_->lisaaRivi(index.row() + 1, data);
        else
            model_->lisaaRivi(0, data);
        ilmoitaMuokattu();
    }
}

void RaportinMuokkaus::poista()
{
    const QModelIndex index = ui->view->currentIndex();
    if (index.isValid())
        model_->poistaRivi(index.row());
    ilmoitaMuokattu();
}

QString RaportinMuokkaus::data() const
{
    QVariantMap map;
    map.insert(QStringLiteral("nimi"),  nimi_.map());
    map.insert(QStringLiteral("muoto"), muoto_.map());
    map.insert(QStringLiteral("rivit"), model_->rivit());
    return QString::fromUtf8(QJsonDocument::fromVariant(map).toJson(QJsonDocument::Compact));
}

void RaportinMuokkaus::changeEvent(QEvent* e)
{
    MaaritysWidget::changeEvent(e);
    if (e->type() == QEvent::LanguageChange) {
        // 1) 让 .ui 文本（按钮/列头等）切到新语言
        ui->retranslateUi(this);
        // 2) 重新填充下拉框标签（使用当前数据语言优先级）
        nollaa(); // nollaa() 会按 itemData(键名)恢复选中，并触发 lataa()
        // 3) 模型文本（“文本/类型”列）也按新语言重绘
        if (model_) {
            const int r = model_->rowCount();
            const int c = model_->columnCount();
            if (r > 0 && c > 0) {
                emit model_->dataChanged(model_->index(0, 0),
                                         model_->index(r - 1, c - 1),
                                         { Qt::DisplayRole });
            }
            emit model_->headerDataChanged(Qt::Horizontal, 0, c - 1);
        }
    }
}
