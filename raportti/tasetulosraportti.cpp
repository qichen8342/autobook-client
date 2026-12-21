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
#include "tasetulosraportti.h"
#include "db/kirjanpito.h"
#include "kieli/kielet.h"
#include "kieli/kieli.h"   // 使用 Kieli::lippu() 获取正确的国旗图标

#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>
#include <QStringListModel>
#include <QDebug>
#include <QMessageBox>
#include <utility>
#include <QIcon>

#include "raportti/report_key_names.h"

namespace {

// 取模板“人类可读名称”，按给定语言优先，回退 zh -> fi -> en -> 键名
// 取模板“人类可读名称”，按优先级：报表语言 → UI 语言 → 数据语言 → fi → en → 键名
// 需要在本文件顶部确保：#include "report_key_names.h" 以及已有的 kielet/asetukset 相关 include

// tasetulosraportti.cpp 顶部要有：#include "raportti/report_key_names.h"

static QString localizedMuotoName(const QString& muotoKey, const QString& /*lang*/)
{
    // 1) 先把 key 规范化：去掉结尾的 /muoto 或 /nimi
    QString baseKey = muotoKey;
    if (baseKey.endsWith(QStringLiteral("/muoto")))
        baseKey.chop(6);  // 去掉 "/muoto"
    else if (baseKey.endsWith(QStringLiteral("/nimi")))
        baseKey.chop(5);  // 去掉 "/nimi"

    // 2) 直接从 ReportKeyNames 表里找显示名（里面已经用 trC() 可翻译）
    return ReportKeyNames::displayName(baseKey);
}




} // namespace

TaseTulosRaportti::TaseTulosRaportti(const QString &raportinTyyppi, bool kuukausittain, QWidget *parent) :
    RaporttiWidget (parent),
    ui( new Ui::MuokattavaRaportti ),
    tyyppi_(raportinTyyppi),
    kuukausittain_(kuukausittain)
{
    ui->setupUi( raporttiWidget );

    // 初始化顺序：先语言，后格式（格式名依赖语言）
    paivitaKielet();
    paivitaMuodot();
    muotoVaihdettu();
    kieliVaihdettu();

    connect(ui->muotoCombo,
            QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &TaseTulosRaportti::muotoVaihdettu);
    connect(ui->kieliCombo,
            QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &TaseTulosRaportti::kieliVaihdettu);

    if( tyyppi_ == "projektit") {
        ui->kohdennusCheck->setVisible( kp()->kohdennukset()->kustannuspaikkoja() );
        ui->kohdennusCombo->setVisible( kp()->kohdennukset()->kustannuspaikkoja());
        ui->kohdennusCheck->setText( tr("Kustannuspaikalla"));
        ui->kohdennusCombo->valitseNaytettavat(KohdennusProxyModel::KUSTANNUSPAIKAT);
    }
    else if( tyyppi_ == "tase" || tyyppi_ == "kohdennus" || ( !kp()->kohdennukset()->kohdennuksia() && !kp()->kohdennukset()->merkkauksia() ))
    {
        ui->kohdennusCheck->setVisible(false);
        ui->kohdennusCombo->setVisible(false);
    } else {
        ui->kohdennusCombo->valitseNaytettavat(KohdennusProxyModel::KAIKKI);
    }

    QStringList tyyppiLista;
    tyyppiLista << tr("Toteutunut") << tr("Budjetti") << tr("Budjettiero €") << tr("Toteutunut %");
    auto *tyyppiListaModel = new QStringListModel(this);
    tyyppiListaModel->setStringList(tyyppiLista);

    ui->tyyppi1->setModel(tyyppiListaModel);
    ui->tyyppi2->setModel(tyyppiListaModel);
    ui->tyyppi3->setModel(tyyppiListaModel);
    ui->tyyppi4->setModel(tyyppiListaModel);

    // Jos alkupäivämäärä on tilikauden aloittava, päivitetään myös päättymispäivä tilikauden päättäväksi
    connect( ui->alkaa1Date, &KpDateEdit::dateChanged, this, [this](const QDate& date){
        if( kp()->tilikaudet()->tilikausiPaivalle(date).alkaa() == date)
            this->ui->loppuu1Date->setDate( kp()->tilikaudet()->tilikausiPaivalle(date).paattyy() );
    });
    connect( ui->alkaa2Date, &KpDateEdit::dateChanged, this, [this](const QDate& date){
        if( kp()->tilikaudet()->tilikausiPaivalle(date).alkaa() == date)
            this->ui->loppuu2Date->setDate( kp()->tilikaudet()->tilikausiPaivalle(date).paattyy() );
    });
    connect( ui->alkaa3Date, &KpDateEdit::dateChanged, this, [this](const QDate& date){
        if( kp()->tilikaudet()->tilikausiPaivalle(date).alkaa() == date)
            this->ui->loppuu3Date->setDate( kp()->tilikaudet()->tilikausiPaivalle(date).paattyy() );
    });
    connect( ui->alkaa4Date, &KpDateEdit::dateChanged, this, [this](const QDate& date){
        if( kp()->tilikaudet()->tilikausiPaivalle(date).alkaa() == date)
            this->ui->loppuu4Date->setDate( kp()->tilikaudet()->tilikausiPaivalle(date).paattyy() );
    });
    sidoPvmVali(ui->alkaa1Date, ui->loppuu1Date);
    sidoPvmVali(ui->alkaa2Date, ui->loppuu2Date);
    sidoPvmVali(ui->alkaa3Date, ui->loppuu3Date);
    sidoPvmVali(ui->alkaa4Date, ui->loppuu4Date);
    sidoPvmVali(ui->alkuEdit, ui->loppuEdit);

    for(QObject* widget : ui->pvmKehys->children()) {
        if (auto *date = qobject_cast<KpDateEdit*>(widget))
            connect(date, &KpDateEdit::dateChanged, this, &TaseTulosRaportti::paivitaKohdennusPaivat);
        else if (auto *box = qobject_cast<QCheckBox*>(widget))
            connect(box, &QCheckBox::toggled, this, &TaseTulosRaportti::paivitaKohdennusPaivat);
    }
	connect(Kielet::instanssi(), &Kielet::kieliVaihtui, this, [this](const QString&){
		paivitaKielet();
		paivitaMuodot();   // 关键：重建“报表格式”下拉，文字才会换
	});

    paivitaUi();
}


void TaseTulosRaportti::tallenna()
{
    aseta(RaporttiValinnat::Tyyppi, tyyppi_);
    aseta(RaporttiValinnat::Kuukausittain, kuukausittain_);
    aseta(RaporttiValinnat::RaportinMuoto, ui->muotoCombo->currentData().toString()); // 键名
    aseta(RaporttiValinnat::Kieli, Kielet::normalizeLang2(ui->kieliCombo->currentData().toString()));         // 语言码
    aseta(RaporttiValinnat::TulostaErittely, ui->erittelyCheck->isChecked());

    aseta(RaporttiValinnat::AlkuPvm, ui->alkuEdit->date());
    aseta(RaporttiValinnat::LoppuPvm, ui->loppuEdit->date());
    aseta(RaporttiValinnat::KuukaudetYhteensa, ui->summaCheck->isChecked());
    aseta(RaporttiValinnat::Jaksotettu, ui->jaksotusCheck->isChecked());

    aseta(RaporttiValinnat::Kohdennuksella,
          ui->kohdennusCheck->isVisible() && ui->kohdennusCheck->isChecked() &&
          !ui->kohdennusCombo->currentText().isEmpty() ? ui->kohdennusCombo->kohdennus() : -1);

    kp()->raporttiValinnat()->tyhjennaSarakkeet();
    lisaaSarake(true, ui->alkaa1Date->date(), ui->loppuu1Date->date(), ui->tyyppi1->currentIndex());
    lisaaSarake(ui->sarake2Box->isChecked(), ui->alkaa2Date->date(), ui->loppuu2Date->date(), ui->tyyppi2->currentIndex());
    lisaaSarake(ui->sarake3Box->isChecked(), ui->alkaa3Date->date(), ui->loppuu3Date->date(), ui->tyyppi3->currentIndex());
    lisaaSarake(ui->sarake4Box->isChecked(), ui->alkaa4Date->date(), ui->loppuu4Date->date(), ui->tyyppi4->currentIndex());
}

void TaseTulosRaportti::muotoVaihtui()
{
    const QString raportti = ui->muotoCombo->currentData().toString();
    const QString kaava = kp()->asetukset()->asetus(raportti);
    if( kaava.isEmpty()) {
        kaava_.clear();
        return;
    }
    kaava_ = kaava;
}

void TaseTulosRaportti::paivitaKielet()
{
    // Raportin kieli seuraa aina käyttöliittymän kieltä, ei aiemmin tallennettua
    // RaporttiValinnat::Kieli-asetusta (joka muuten jäisi "jumiin" ensimmäiseen valintaan).
    QString nykykieli = Kielet::normalizeLang2(Kielet::instanssi()->nykyinen());
    if( nykykieli.isEmpty())
        nykykieli = Kielet::normalizeLang2(ui->kieliCombo->currentData().toString());
    if( nykykieli.isEmpty())
        nykykieli = Kielet::normalizeLang2(arvo(RaporttiValinnat::Kieli).toString());

    ui->kieliCombo->clear();

    // Kaikki tuetut kielet näytetään aina, vaikka kirjanpitoon tallennettu
    // (vanhempi) raporttikaava ei sisältäisi niitä kaikkia: puuttuvat
    // käännökset näkyvät tällöin suomeksi.
    const QList<Kieli> supportedLanguages = Kielet::instanssi()->kielet();
    for( const Kieli& kieli : supportedLanguages ) {
        ui->kieliCombo->addItem(QIcon(kieli.lippu()), kieli.nimi(), kieli.lyhenne());
    }

    if( ui->kieliCombo->count() == 0 ) {
        const QString fallbackLanguage = Kielet::instanssi() ? Kielet::normalizeLang2(Kielet::instanssi()->nykyinen()) : QStringLiteral("fi");
        ui->kieliCombo->addItem(QIcon(Kieli(fallbackLanguage, QString()).lippu()),
                                Kielet::kieliOmallaKielella(fallbackLanguage),
                                fallbackLanguage);
        ui->kieliCombo->setCurrentIndex(0);
        return;
    }

    int kieliIndeksi = ui->kieliCombo->findData( nykykieli );
    if( kieliIndeksi < 0 ) {
        kieliIndeksi = ui->kieliCombo->findData(Kielet::normalizeLang2(Kielet::instanssi()->uiKieli()));
    }
    if( kieliIndeksi > -1)
        ui->kieliCombo->setCurrentIndex( kieliIndeksi );
}

void TaseTulosRaportti::paivitaMuodot()
{
    paivitetaan_ = true;

    QStringList muodot;
    if(tyyppi_ == "tase" )
        muodot = ReportKeyNames::reportKeys(QStringLiteral("tase/"));
    else
        muodot = ReportKeyNames::reportKeys(QStringLiteral("tulos/"));

    const QString oletusmuoto = (tyyppi_ == "tase") ? QStringLiteral("tase/yleinen")
                                                     : QStringLiteral("tulos/yleinen");
    // The combo is built purely from whatever "tase/"/"tulos/"-prefixed
    // settings keys the book already has -- normally seeded at book
    // creation, but a book that never got that seed (older cloud books,
    // at least) has none at all, leaving this dropdown completely empty
    // and unusable rather than just missing the custom formats. The
    // built-in "yleinen" (general) format doesn't need any stored
    // definition to work -- laatijantasetulos.cpp already falls back to
    // it by name -- so guarantee it's always offered here too.
    if( !muodot.contains(oletusmuoto) )
        muodot.prepend(oletusmuoto);

    QString nykymuoto = ui->muotoCombo->currentData().toString();
    if( nykymuoto.isEmpty())
        nykymuoto = oletusmuoto;

    muotoVaihtui();

    QString kieli = Kielet::normalizeLang2(ui->kieliCombo->currentData().toString());
    if (kieli.isEmpty())
        kieli = Kielet::normalizeLang2(Kielet::instanssi()->nykyinen());

    ui->muotoCombo->clear();

    for (const auto& muoto : std::as_const(muodot)) {
        const QString name = localizedMuotoName(muoto, kieli);
        ui->muotoCombo->addItem(name, muoto);
    }

    const int idx = ui->muotoCombo->findData(nykymuoto);
    if (idx >= 0) ui->muotoCombo->setCurrentIndex(idx);

    paivitetaan_ = false;
}

void TaseTulosRaportti::paivitaKohdennusPaivat()
{
    QDate pienin = ui->alkaa1Date->date();
    QDate isoin = ui->loppuu1Date->date();

    if( ui->sarake2Box->isChecked() && ui->alkaa2Date->date() < pienin) pienin = ui->alkaa2Date->date();
    if( ui->sarake3Box->isChecked() && ui->alkaa3Date->date() < pienin) pienin = ui->alkaa3Date->date();
    if( ui->sarake4Box->isChecked() && ui->alkaa4Date->date() < pienin) pienin = ui->alkaa4Date->date();
    if( ui->sarake2Box->isChecked() && ui->loppuu2Date->date() > isoin) isoin = ui->loppuu2Date->date();
    if( ui->sarake3Box->isChecked() && ui->loppuu3Date->date() > isoin) isoin = ui->loppuu3Date->date();
    if( ui->sarake4Box->isChecked() && ui->loppuu4Date->date() > isoin) isoin = ui->loppuu4Date->date();

    ui->kohdennusCombo->suodataValilla(pienin, isoin);
}

void TaseTulosRaportti::muotoVaihdettu()
{
    if(paivitetaan_) return;

    paivitetaan_ = true;
    muotoVaihtui();
    paivitaKielet();
    paivitetaan_ = false;
}

void TaseTulosRaportti::kieliVaihdettu()
{
    if(paivitetaan_) return;
    paivitetaan_ = true;

    paivitaMuodot();

    paivitetaan_ = false;
}

void TaseTulosRaportti::paivitaUi()
{
    // Jos tehdään Raportoija::TASElaskelmaa, piilotetaan turhat tiedot!
    bool kaudet = tyyppi_ != "tase";

    ui->alkaa1Date->setVisible( kaudet );
    ui->alkaa2Date->setVisible( kaudet );
    ui->alkaa3Date->setVisible( kaudet );
    ui->alkaa4Date->setVisible( kaudet );
    ui->alkaaLabel->setVisible( kaudet );
    ui->paattyyLabel->setVisible( kaudet );

    ui->tyyppi1->setVisible( kaudet );
    ui->tyyppi2->setVisible( kaudet );
    ui->tyyppi3->setVisible( kaudet );
    ui->tyyppi4->setVisible( kaudet );

    // Sitten laitetaan valmiiksi tilikausia nykyisestä taaksepäin
    int tilikausiIndeksi = kp()->tilikaudet()->indeksiPaivalle( kp()->paivamaara() );
    // #160 Tai sitten viimeinen tilikausi
    if( tilikausiIndeksi < 0)
        tilikausiIndeksi = kp()->tilikaudet()->rowCount(QModelIndex()) - 1;

    if( tilikausiIndeksi > -1 )
    {
        ui->alkaa1Date->setDate( kp()->tilikaudet()->tilikausiIndeksilla(tilikausiIndeksi).alkaa() );
        ui->loppuu1Date->setDate( kp()->tilikaudet()->tilikausiIndeksilla(tilikausiIndeksi).paattyy() );
    }
    if( tilikausiIndeksi > 0)
    {
        ui->alkaa2Date->setDate( kp()->tilikaudet()->tilikausiIndeksilla(tilikausiIndeksi-1).alkaa() );
        ui->loppuu2Date->setDate( kp()->tilikaudet()->tilikausiIndeksilla(tilikausiIndeksi-1).paattyy() );
    }
    else if( tilikausiIndeksi > -1)
    {
        ui->alkaa2Date->setDate( kp()->tilikaudet()->tilikausiIndeksilla(tilikausiIndeksi).alkaa() );
        ui->loppuu2Date->setDate( kp()->tilikaudet()->tilikausiIndeksilla(tilikausiIndeksi).paattyy() );
    }

    ui->sarake2Box->setChecked(tilikausiIndeksi > 0);

    if( tilikausiIndeksi > 1)
    {
        ui->alkaa3Date->setDate( kp()->tilikaudet()->tilikausiIndeksilla(tilikausiIndeksi-2).alkaa() );
        ui->loppuu3Date->setDate( kp()->tilikaudet()->tilikausiIndeksilla(tilikausiIndeksi-2).paattyy() );
    }
    else if( tilikausiIndeksi > -1)
    {
        ui->alkaa3Date->setDate( kp()->tilikaudet()->tilikausiIndeksilla(tilikausiIndeksi).alkaa() );
        ui->loppuu3Date->setDate( kp()->tilikaudet()->tilikausiIndeksilla(tilikausiIndeksi).paattyy() );
    }

    ui->sarake3Box->setChecked(tilikausiIndeksi > 1);

    // Neljäs sarake oletuksena poissa käytöstä
    if( tilikausiIndeksi > -1)
    {
        ui->alkaa4Date->setDate( kp()->tilikaudet()->tilikausiIndeksilla(tilikausiIndeksi).alkaa() );
        ui->loppuu4Date->setDate( kp()->tilikaudet()->tilikausiIndeksilla(tilikausiIndeksi).paattyy() );
    }
    ui->sarake4Box->setChecked(false);

    ui->alkuEdit->setDate( kp()->raporttiValinnat()->arvo(RaporttiValinnat::AlkuPvm).toDate() );
    ui->loppuEdit->setDate( kp()->raporttiValinnat()->arvo(RaporttiValinnat::LoppuPvm).toDate() );
    ui->summaCheck->setChecked( kp()->raporttiValinnat()->arvo(RaporttiValinnat::KuukaudetYhteensa).toBool() );
    ui->jaksotusCheck->setChecked( kp()->raporttiValinnat()->onko(RaporttiValinnat::Jaksotettu) );

    ui->pvmKehys->setVisible( !kuukausittain_ );
    ui->alkuLabel->setVisible( kuukausittain_ );
    ui->alkuEdit->setVisible( kuukausittain_ );
    ui->loppuLabel->setVisible( kuukausittain_ );
    ui->loppuEdit->setVisible( kuukausittain_ );
    ui->summaCheck->setVisible( kuukausittain_ && tyyppi_ == "tulos");
    ui->jaksotusCheck->setVisible( kuukausittain_ );
}

void TaseTulosRaportti::lisaaSarake(bool kaytossa, const QDate &alku, const QDate &loppu, int valintaIndeksi)
{
    if( kaytossa ) {
        auto sarakeTyyppi = RaporttiValintaSarake::Toteutunut;
        if( valintaIndeksi == RaporttiValintaSarake::Budjetti)
            sarakeTyyppi = RaporttiValintaSarake::Budjetti;
        else if(valintaIndeksi == RaporttiValintaSarake::BudjettiEro)
            sarakeTyyppi = RaporttiValintaSarake::BudjettiEro;
        else if(valintaIndeksi == RaporttiValintaSarake::ToteumaProsentti)
            sarakeTyyppi = RaporttiValintaSarake::ToteumaProsentti;
        kp()->raporttiValinnat()->lisaaSarake(RaporttiValintaSarake(alku, loppu, sarakeTyyppi));
    }
}
