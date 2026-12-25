/*
   Copyright (C) 2017 Arto Hyvättinen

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

#include <QSortFilterProxyModel>
#include <QScrollBar>
#include <QFileDialog>
#include <QMessageBox>
#include <QIntValidator>
#include <QEvent>                    // ★ 新增：用于 changeEvent
#include <QDateEdit>
#include <QCheckBox>
#include "kuukausivalitsin.h"
#include <QPointer>
#include <QJsonDocument>
#include "debugtrace.h"
#include "db/kpkysely.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QTabWidget>
#include <QAbstractItemView>

#include "tilinavaus.h"
#include "tilinavausmodel.h"
#include "avauseradlg.h"
#include "procountor/procountortuontidialog.h"
#include "testing/integrationtesthooks.h"
#include "kieli/kielet.h"           // 语言切换信号
#include "maaritys/tilikartta.h"     // ★ 清空科目模板缓存
#include "pilvi/pilvimodel.h"
#include <QPushButton>

Tilinavaus::Tilinavaus(QWidget *parent) : MaaritysWidget(parent)
{
    ui = new Ui::Tilinavaus;
    ui->setupUi(this);

    // 迁入余额不是独立的新功能页，而是在期初余额视图上扩展出来：
    // 两个 tab 共用同一套表格、导入、筛选和明细逻辑，只由 model 的 SaldoTyyppi
    // 决定读取/保存为期初余额还是迁入余额，后续维护时不要拆成两套重复流程。
    const int viewIndex = ui->verticalLayout_2->indexOf(ui->tiliView);
    ui->verticalLayout_2->removeWidget(ui->tiliView);
    saldoTabs_ = new QTabWidget(this);
    saldoTabs_->setObjectName(QStringLiteral("saldoTabs"));
    saldoTabs_->addTab(ui->tiliView, tr("Tilinavaus"));
    siirtosaldoView_ = new TilinAvausView(this, TilinavausModel::SIIRTOSALDO);
    siirtosaldoView_->setObjectName(QStringLiteral("siirtosaldoView"));
    siirtosaldoView_->setEditTriggers(QAbstractItemView::AllEditTriggers);
    siirtosaldoView_->setAlternatingRowColors(true);
    siirtosaldoView_->setSelectionMode(QAbstractItemView::NoSelection);
    saldoTabs_->addTab(siirtosaldoView_, tr("Siirtosaldot"));
    ui->verticalLayout_2->insertWidget(viewIndex, saldoTabs_);

    pvmLabel_ = new QLabel(tr("Päivä"), this);
    pvmEdit_ = new QDateEdit(this);
    pvmEdit_->setCalendarPopup(true);
    pvmEdit_->setDisplayFormat(QStringLiteral("dd.MM.yyyy"));
    ui->horizontalLayout_3->insertWidget(3, pvmLabel_);
    ui->horizontalLayout_3->insertWidget(4, pvmEdit_);
    // 迁入月份之前的期间锁定：只在迁入余额 tab 显示
    lukitusCheck_ = new QCheckBox(tr("Lukitse siirtokuukautta edeltävä aika"), this);
    lukitusCheck_->setObjectName(QStringLiteral("siirtoLukitusCheck"));
    // Siirtokuukausi valitaan ruudukosta; pvmEdit_ säilyttää arvon
    kuukausiValitsin_ = new KuukausiValitsin(this);
    kuukausiValitsin_->setObjectName(QStringLiteral("siirtoKuukausiValitsin"));
    ui->horizontalLayout_3->insertWidget(5, kuukausiValitsin_);
    connect(kuukausiValitsin_, &KuukausiValitsin::kuukausiVaihtui, pvmEdit_, &QDateEdit::setDate);
    ui->horizontalLayout_3->insertWidget(6, lukitusCheck_);
    // Väli valintaruudun tekstin ja painikkeiden väliin, ettei teksti osu nappiin
    ui->horizontalLayout_3->setSpacing(10);
    ui->horizontalLayout_3->insertSpacing(ui->horizontalLayout_3->indexOf(ui->kirjauksetNappi), 16);
    connect(lukitusCheck_, &QCheckBox::clicked, this, [this] {
        lukitusMuokattu_ = true;
        emit tallennaKaytossa(onkoMuokattu());
    });

    ui->siirryEdit->setValidator(new QIntValidator(this));

    connect(ui->henkilostoSpin, SIGNAL(valueChanged(int)), this, SLOT(hlostoMuutos()));

    connect(ui->kaikkiNappi, &QPushButton::clicked, this, &Tilinavaus::naytaPiilotetut);
    connect(ui->kirjauksetNappi, &QPushButton::clicked, this, &Tilinavaus::naytaVainKirjaukset);

    connect(ui->etsiEdit, &QLineEdit::textEdited, this, [this](const QString& teksti) {
        if( nykyinenView() )
            nykyinenView()->suodata(teksti);
    });
    connect(ui->siirryEdit, &QLineEdit::textEdited, this, &Tilinavaus::siirry);

    yhdistaView(ui->tiliView);
    yhdistaView(siirtosaldoView_);
    connect(ui->kkCheck, &QCheckBox::clicked, this, [this](bool checked) {
        if( nykyinenModel() )
            nykyinenModel()->setKuukausittain(checked);
    });
    connect(saldoTabs_, &QTabWidget::currentChanged, this, &Tilinavaus::saldoTabVaihtui);
    connect(pvmEdit_, &QDateEdit::dateChanged, this, &Tilinavaus::siirtosaldoPvmMuuttui);

    connect(ui->tuoNappi, &QPushButton::clicked, this, &Tilinavaus::tuoTiedostosta);
    // CSV-tuonti piilotettu (käyttäjän päätös): saldot syötetään tai tuodaan
    // siirtotoiminnolla. Nappi jää asetteluun nollausnapin paikan vuoksi.
    ui->tuoNappi->hide();

    // Harjoituskirjanpidossa siirron voi aloittaa alusta (palvelin poistaa
    // tilinavaus- ja siirtosaldotositteet; tavalliset tositteet säilyvät)
    nollausNappi_ = new QPushButton(QIcon(":/pic/lucide/rotate-ccw.svg"), tr("Aloita siirto alusta ..."), this);
    nollausNappi_->setObjectName(QStringLiteral("siirtoNollausNappi"));
    ui->verticalLayout->insertWidget(ui->verticalLayout->indexOf(ui->tuoNappi) + 1, nollausNappi_);
    connect(nollausNappi_, &QPushButton::clicked, this, &Tilinavaus::aloitaSiirtoAlusta);

    // Ohjeteksti rivittyy käytettävissä olevaan leveyteen, ettei se jää
    // oikean reunan painikkeiden alle. Teksti ja painikkeet (aloita alusta,
    // kuukausittain) samalle riville.
    ui->label->setWordWrap(true);
    ui->label->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    ui->label->setMinimumWidth(200);
    ui->horizontalLayout_2->removeItem(ui->horizontalSpacer_3);
    delete ui->horizontalSpacer_3;
    ui->horizontalSpacer_3 = nullptr;
    ui->horizontalLayout_2->setStretch(0, 1);
    ui->verticalLayout->removeWidget(nollausNappi_);
    ui->verticalLayout->removeWidget(ui->kkCheck);
    ui->horizontalLayout_2->addWidget(nollausNappi_, 0, Qt::AlignVCenter);
    ui->horizontalLayout_2->addWidget(ui->kkCheck, 0, Qt::AlignVCenter);

    // ★ 语言切换：先清空 Tilikartta 缓存，再刷新模型名称列（避免仍显示旧语言）
    connect(Kielet::instanssi(), &Kielet::kieliVaihtui,
            Tilikartta::instanssi(), &Tilikartta::clear);

    // ★ 刷新表格内容（重绘中文科目名）
    connect(Kielet::instanssi(), &Kielet::kieliVaihtui, this, [this]() {
        if (ui->tiliView && ui->tiliView->avausModel()) {
            ui->tiliView->avausModel()->retranslateAndNotify(); // 或者：forceReset();
        }
        if (siirtosaldoView_ && siirtosaldoView_->avausModel()) {
            siirtosaldoView_->avausModel()->retranslateAndNotify();
        }
    });

    paivitaPvmKentta();
}

Tilinavaus::~Tilinavaus()
{
    delete ui;
}

void Tilinavaus::aloitaSiirtoAlusta()
{
    const int pilviId = kp()->pilvi() ? kp()->pilvi()->pilviId() : 0;
    if( !pilviId || !kp()->asetukset()->onko("Harjoitus") )
        return;
    // Palvelin poistaa kaiken harjoitustilassa luodun (environment='test'),
    // ei vain tilinavausta: kerrotaan se suoraan
    if( QMessageBox::warning(this, tr("Aloita siirto alusta"),
                             tr("Kaikki harjoitustilassa tehty poistetaan: laskut, tositteet, asiakkaat ja toimittajat sekä liitteet. "
                                "Myös kaikki tilinavaus- ja siirtosaldotositteet poistetaan, myös ennen harjoitustilaa tehdyt. "
                                "Poistettuja tietoja ei voi palauttaa.\n\n"
                                "Muut ennen harjoitustilaa olleet tiedot säilyvät.\n\n"
                                "Haluatko aloittaa alusta?"),
                             QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes )
        return;

    nollausNappi_->setEnabled(false);
    KpKysely* kysely = kp()->pilvi()->loginKysely(QString("/clouds/%1/settings/opening-balance/reset").arg(pilviId), KpKysely::POST);
    QPointer<Tilinavaus> sivu(this);
    connect(kysely, &KpKysely::vastaus, this, [sivu](QVariant* data) {
        if( !sivu ) return;
        sivu->nollausNappi_->setEnabled(true);
        const QVariantMap m = data ? data->toMap() : QVariantMap();
        emit kp()->onni(tr("Harjoituksen tiedot on poistettu, voit aloittaa alusta.") + "\n"
                        + tr("Poistettiin %1 harjoitustositetta, %2 tilinavaus- tai siirtotositetta ja %3 tiedostoa.")
                              .arg(m.value("deletedPracticeVouchers").toInt())
                              .arg(m.value("deletedOpeningVouchers").toInt())
                              .arg(m.value("deletedFiles").toInt()));
        emit kp()->kirjanpitoaMuokattu();
        sivu->nollaa();
    });
    connect(kysely, &KpKysely::virhe, this, [sivu](int koodi, const QString& selitys) {
        if( !sivu ) return;
        sivu->nollausNappi_->setEnabled(true);
        // 403: ei harjoituskirjanpito (practice_reset_requires_practice_book) tai ei hallintaoikeutta
        QMessageBox::critical(sivu, tr("Aloita siirto alusta"),
                              koodi == 403 && selitys.contains(QLatin1String("practice"))
                                  ? tr("Siirron voi aloittaa alusta vain harjoituskirjanpidossa.")
                                  : tr("Siirron nollaus epäonnistui (%1).\n%2").arg(koodi).arg(selitys));
    });
    kysely->kysy(QVariantMap());
}

void Tilinavaus::hlostoMuutos()
{
    // Tositetta voi käyttää vain, jos ei tallentamatonta!
    emit tallennaKaytossa(onkoMuokattu());
}

void Tilinavaus::naytaPiilotetut(bool naytetaanko)
{
    if( nykyinenView() )
        nykyinenView()->naytaPiilotetut(naytetaanko);
    if (naytetaanko)
        ui->kirjauksetNappi->setChecked(false);
}

void Tilinavaus::naytaVainKirjaukset(bool naytetaanko)
{
    if( nykyinenView() )
        nykyinenView()->naytaVainKirjaukset(naytetaanko);
    if (naytetaanko)
        ui->kaikkiNappi->setChecked(false);
}

void Tilinavaus::erittely(const QModelIndex &index)
{
    if (index.isValid() && index.column() == TilinavausModel::ERITTELY) {
        TilinavausModel::Erittely tyyppi =
            static_cast<TilinavausModel::Erittely>(index.data(TilinavausModel::ErittelyRooli).toInt());
        int tili = index.data(TilinavausModel::NumeroRooli).toInt();

        const Tili tilini = kp()->tilit()->tiliNumerolla(tili);
        if (tilini.onko(TiliLaji::KAUDENTULOS))
            return; // Tulokselle ei saa syöttää saldoja!!

        QList<AvausEra> erat = nykyinenModel()->erat(tili);

        AvausEraDlg dlg(tyyppi, erat, tili, nykyinenPvm(), this);
        if (dlg.exec() == QDialog::Accepted) {
            nykyinenModel()->asetaErat(tili, dlg.erat());
        }
    }
}


void Tilinavaus::info(qlonglong vastaavaa, qlonglong vastattavaa, qlonglong tulos)
{
    emit tallennaKaytossa(onkoMuokattu());

    // ★ 用 tr() 包起来，进入翻译系统（context = Tilinavaus）
    // Taulukkona, jotta summat asettuvat allekkain kielestä riippumatta
    const auto euro = [](qlonglong sentit) {
        return QStringLiteral("%L1 €").arg(sentit / 100.0, 0, 'f', 2);
    };
    ui->infoLabel->setTextFormat(Qt::RichText);
    ui->infoLabel->setText(QStringLiteral(
        "<table cellspacing='0' cellpadding='2'>"
        "<tr><td>%1</td><td align='right' style='padding-left:16px'>%2</td>"
        "<td style='padding-left:48px'>%3</td><td align='right' style='padding-left:16px'>%4</td></tr>"
        "<tr><td>%5</td><td align='right' style='padding-left:16px'>%6</td><td></td><td></td></tr>"
        "</table>")
        .arg(tr("Vastaavaa").toHtmlEscaped(), euro(vastaavaa),
             tr("Tulos").toHtmlEscaped(), euro(tulos),
             tr("Vastattavaa").toHtmlEscaped(), euro(vastattavaa)));
    ui->poikkeusLabel->clear();
    if (vastaavaa != vastattavaa)
        ui->poikkeusLabel->setText(
            QString("%L1 €").arg((qAbs(vastaavaa - vastattavaa) / 100.0), 10, 'f', 2));
}






void Tilinavaus::siirry(const QString &minne)
{
    TilinAvausView* view = nykyinenView();
    if (!minne.isEmpty() && view) {
        for (int i = 0; i < view->model()->rowCount(); i++) {
            QModelIndex index = view->model()->index(i, 0);

            if (QString::number(index.data(TiliModel::NroRooli).toInt()).startsWith(minne) ||
                index.data(TiliModel::NimiRooli).toString().startsWith(minne)) {
                // Valitsee tämän rivin
                view->setCurrentIndex(index);
                // Ja scrollaa rivin näkyviin
                view->verticalScrollBar()->setSliderPosition(i);
                return;
            }
        }
    }
}

void Tilinavaus::saldoTabVaihtui(int /*index*/)
{
    ui->kaikkiNappi->setChecked(false);
    ui->kirjauksetNappi->setChecked(false);
    if( nykyinenView() )
        nykyinenView()->suodata(ui->etsiEdit->text());
    if( nykyinenModel() )
        ui->kkCheck->setChecked(nykyinenModel()->kuukausittain());
    paivitaPvmKentta();
    paivitaNykyinenInfo();
}

void Tilinavaus::siirtosaldoPvmMuuttui(const QDate& pvm)
{
    if( paivitetaanPvmKenttaa_ || !pvm.isValid() || saldoTabs_->currentWidget() != siirtosaldoView_ )
        return;

    siirtosaldoPvmMuokattu_ = true;
    if( siirtosaldoView_ && siirtosaldoView_->avausModel()->onkoSaldoja() )
        siirtosaldoView_->avausModel()->merkitseMuokatuksi();
    emit tallennaKaytossa(onkoMuokattu());
}

void Tilinavaus::tuoTiedostosta()
{
    if( nykyinenModel() ) {
        ProcountorTuontiDialog dlg(this, nykyinenModel());
        dlg.exec();
    }
}

bool Tilinavaus::nollaa()
{
    ui->tiliView->nollaa();
    siirtosaldoView_->nollaa();
    const bool hasFiscalYears = kp()->tilikaudet()->rowCount() > 0;
    ui->henkilostoSpin->setValue(hasFiscalYears ? kp()->tilikaudet()->tilikausiIndeksilla(0).henkilosto() : 0);
    ui->henkilostoSpin->setEnabled(hasFiscalYears || !IntegrationTestHooks::mode());
    siirtosaldoPvmMuokattu_ = false;
    lukitusMuokattu_ = false;
    // Näkyy aina pilvikirjanpidossa; muussa kuin harjoituskirjanpidossa harmaana,
    // jotta käyttäjä näkee, mistä toiminto löytyy
    const bool pilvessa = kp()->pilvi() && kp()->pilvi()->pilviId() > 0;
    const bool harjoitus = kp()->asetukset()->onko("Harjoitus");
    nollausNappi_->setVisible( pilvessa );
    nollausNappi_->setEnabled( harjoitus );
    nollausNappi_->setToolTip( harjoitus
        ? tr("Poistaa kaiken harjoitustilassa tehdyn (laskut, tositteet, asiakkaat, liitteet, tilinavaus ja siirtosaldot), "
             "jotta voit aloittaa alusta.")
        : tr("Siirron voi aloittaa alusta vain harjoituskirjanpidossa.") );
    paivitaPvmKentta();
    if( nykyinenModel() )
        ui->kkCheck->setChecked(nykyinenModel()->kuukausittain());
    emit tallennaKaytossa(onkoMuokattu());
    return true;
}

bool Tilinavaus::tallenna()
{
    // Tyhjät saldot (käyttäjän sääntö):
    // - ei tilinavaussaldoja -> tilinavauspäivä = kirjanpidon aloitus
    //   (ensimmäisen tilikauden alkua edeltävä päivä)
    // - ei siirtosaldoja -> siirtosaldon päivä = tilinavauspäivä
    // Näin palvelimen konsoli laskee vastuunsiirtokuukauden oikein.
    // Myös tyhjä tilinavauspäivä asetetaan kirjanpidon alkuun.
    if( (!ui->tiliView->avausModel()->onkoSaldoja() || !kp()->asetukset()->pvm("TilinavausPvm").isValid())
        && kp()->tilikaudet()->rowCount() > 0 ) {
        QDate ensimmainen;
        for( int i = 0; i < kp()->tilikaudet()->rowCount(); ++i ) {
            const QDate alkaa = kp()->tilikaudet()->tilikausiIndeksilla(i).alkaa();
            if( alkaa.isValid() && (!ensimmainen.isValid() || alkaa < ensimmainen) )
                ensimmainen = alkaa;
        }
        const QDate avaus = ensimmainen.isValid() ? ensimmainen.addDays(-1) : QDate();
        if( avaus.isValid() && kp()->asetukset()->pvm("TilinavausPvm") != avaus )
            kp()->asetukset()->aseta("TilinavausPvm", avaus);
    }
    if( !siirtosaldoView_->avausModel()->onkoSaldoja() ) {
        const QDate avaus = kp()->asetukset()->pvm("TilinavausPvm");
        if( avaus.isValid() && kp()->asetukset()->pvm("SiirtosaldoPvm") != avaus ) {
            paivitetaanPvmKenttaa_ = true;
            pvmEdit_->setDate(avaus.addDays(1));
            paivitetaanPvmKenttaa_ = false;
            if( siirtosaldoKirjausPvm() == avaus )
                siirtosaldoPvmMuokattu_ = true;
        }
    }

    // Lukitus perustuu siirtokuukauteen, joten kuukausi tallennetaan aina lukituksen mukana
    if( siirtosaldoPvmMuokattu_ || lukitusMuokattu_ )
        kp()->asetukset()->aseta("SiirtosaldoPvm", siirtosaldoKirjausPvm());

    // Siirtosaldo ja tilinavaus samalta kuukaudelta tarkoittaisivat samaa
    // ajankohtaa kahteen kertaan -- saldot kirjautuisivat päällekkäin taseeseen.
    // Emme tyhjennä käyttäjän syöttämiä siirtosaldoja automaattisesti, koska
    // hiljainen datan poisto on riskialttiimpi kuin ylimääräinen varoitus:
    // pysäytämme tallennuksen ja pyydämme käyttäjää korjaamaan kuukauden tai
    // tyhjentämään siirtosaldot itse.
    if( siirtosaldoView_->avausModel()->onkoSaldoja() ) {
        const QDate tilinavausPvm = kp()->asetukset()->pvm("TilinavausPvm");
        const QDate siirtoPvm = siirtosaldoKirjausPvm();
        if( tilinavausPvm.isValid() && siirtoPvm.isValid() &&
            tilinavausPvm.year() == siirtoPvm.year() && tilinavausPvm.month() == siirtoPvm.month() ) {
            QMessageBox::warning(this, tr("Siirtosaldo ja tilinavaus samalta kuukaudelta"),
                                  tr("Siirtosaldojen siirtokuukausi osuu samalle kuukaudelle kuin tilinavaus.\n\n"
                                     "Tämä tarkoittaisi samaa ajankohtaa kahteen kertaan, jolloin saldot "
                                     "kirjautuisivat taseeseen kahdesti.\n\n"
                                     "Vaihda siirtokuukautta tai tyhjennä siirtosaldot ennen tallentamista."));
            return false;
        }
    }

    // 保存时两个 tab 互不干扰：只保存被修改过的 model。
    // 这样客户可以只维护期初余额，也可以只维护迁入余额；两者生成不同类型的凭证。
    // #40 Model tallennetaan vain, jos sitä on muokattu
    const QList<TilinavausModel*> tallennettavat = {
        ui->tiliView->avausModel(),
        siirtosaldoView_->avausModel()
    };
    for( TilinavausModel* model : tallennettavat ) {
        if( !model->onkoMuokattu() )
            continue;

        if (model->poikkeama()) {
            if (QMessageBox::question(this, tr("Tilinavaus ei täsmää"),
                                      tr("Vastaavaa- ja Vastattavaa-määrät eivät täsmää.\n\n"
                                         "Saldo voidaan siksi tallentaa vain luonnoksena, eikä se näy "
                                         "kirjanpidon tilien saldoissa ennen kuin se on korjattu.\n\n"
                                         "Haluatko tallentaa saldon luonnoksena?"),
                                      QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) ==
                QMessageBox::Yes) {
                model->tallenna(Tosite::LUONNOS);
            } else {
                return false;
            }
        } else {
            model->tallenna(Tosite::KIRJANPIDOSSA);
        }
    }

    Tilikausi kausi =
        kp()->tilikaudet()->tilikausiPaivalle(kp()->asetukset()->pvm("TilinavausPvm"));
    kausi.set("henkilosto", ui->henkilostoSpin->value());
    kausi.tallenna();

    if( siirtosaldoPvmMuokattu_ || lukitusMuokattu_ )
        tallennaSiirtoLukitus();

    siirtosaldoPvmMuokattu_ = false;
    lukitusMuokattu_ = false;
    emit tallennaKaytossa(onkoMuokattu());

    return true;
}

bool Tilinavaus::onkoMuokattu()
{
    if( kp()->tilikaudet()->rowCount() <= 0 ) {
        return ui->tiliView->avausModel()->onkoMuokattu() ||
               siirtosaldoView_->avausModel()->onkoMuokattu() ||
               siirtosaldoPvmMuokattu_ || lukitusMuokattu_;
    }

    return ui->tiliView->avausModel()->onkoMuokattu() ||
           siirtosaldoView_->avausModel()->onkoMuokattu() ||
           siirtosaldoPvmMuokattu_ || lukitusMuokattu_ ||
           ui->henkilostoSpin->value() != kp()->tilikaudet()->viiteIndeksilla(0).henkilosto();
}

TilinAvausView* Tilinavaus::nykyinenView() const
{
    return qobject_cast<TilinAvausView*>(saldoTabs_ ? saldoTabs_->currentWidget() : ui->tiliView);
}

TilinavausModel* Tilinavaus::nykyinenModel() const
{
    TilinAvausView* view = nykyinenView();
    return view ? view->avausModel() : nullptr;
}

QDate Tilinavaus::nykyinenPvm() const
{
    if( saldoTabs_ && saldoTabs_->currentWidget() == siirtosaldoView_ )
        return siirtosaldoKirjausPvm();
    return ui->tiliView->avausModel()->tositePvm();
}

QDate Tilinavaus::siirtosaldoKirjausPvm() const
{
    const QDate kuukausi = pvmEdit_->date();
    if( !kuukausi.isValid() )
        return QDate();
    return QDate(kuukausi.year(), kuukausi.month(), 1).addDays(-1);
}

QDate Tilinavaus::siirtosaldoKuukausiPvm(const QDate& kirjausPvm) const
{
    if( !kirjausPvm.isValid() )
        return QDate();
    const QDate kuukausi = kirjausPvm.addDays(1);
    return QDate(kuukausi.year(), kuukausi.month(), 1);
}

QDate Tilinavaus::siirtosaldoVarhaisinKuukausi() const
{
    // Siirtosaldon kirjauspäivä (kuukautta edeltävän kuukauden viimeinen päivä)
    // ei saa osua jo tilitpäätettyyn ajanjaksoon -- palvelin hylkäisi kirjauksen
    // joka tapauksessa, mutta estetään käyttäjää valitsemasta sitä jo UI:ssa.
    const QDate tilitpaatetty = lukitusIlmanSiirtoa();
    if( !tilitpaatetty.isValid() )
        return QDate();

    const QDate seuraavaPaiva = tilitpaatetty.addDays(1);
    const QDate seuraavanKuunLoppu = QDate(seuraavaPaiva.year(), seuraavaPaiva.month(), seuraavaPaiva.daysInMonth());
    return seuraavanKuunLoppu.addDays(1);
}

void Tilinavaus::paivitaPvmKentta()
{
    paivitetaanPvmKenttaa_ = true;
    const bool siirtosaldo = saldoTabs_ && saldoTabs_->currentWidget() == siirtosaldoView_;
    // 迁入余额让客户选“迁入月份”，但凭证日期保存为该月份前一天。
    // 例如选择 04/2026，系统把启用前累计的资产负债表和利润表压缩到 31.03.2026。
    QDate pvm = siirtosaldo ? kp()->asetukset()->pvm("SiirtosaldoPvm") : kp()->asetukset()->pvm(AsetusModel::TilinAvausPvm);
    if( !pvm.isValid() )
        pvm = kp()->asetukset()->pvm(AsetusModel::TilinAvausPvm);
    if( !pvm.isValid() && kp()->tilikaudet()->rowCount() > 0 )
        pvm = kp()->tilikaudet()->tilikausiIndeksilla(0).alkaa().addDays(-1);
    pvmEdit_->setDisplayFormat(siirtosaldo ? QStringLiteral("MM.yyyy") : QStringLiteral("dd.MM.yyyy"));

    // Siirtosaldon kuukautta ei voi valita niin, että kirjauspäivä osuisi
    // jo tilitpäätettyyn ajanjaksoon -- palvelin hylkäisi tallennuksen joka
    // tapauksessa, mutta estetään väärä valinta jo tässä.
    QDate minKuukausi = siirtosaldo ? siirtosaldoVarhaisinKuukausi() : QDate();
    // Siirtokuukausi ei voi olla tulevaisuudessa (lukitsisi tapahtumattomia kuukausia)
    const QDate tanaan = QDate::currentDate();
    QDate maxKuukausi = QDate(tanaan.year(), tanaan.month(), 1);
    // Siirtokuukausi rajataan avaavalle tilikaudelle (tilinavausta seuraava kausi)
    if( siirtosaldo ) {
        const QDate avaus = kp()->asetukset()->pvm(AsetusModel::TilinAvausPvm);
        const Tilikausi avausKausi = avaus.isValid()
            ? kp()->tilikaudet()->tilikausiPaivalle(avaus.addDays(1)) : Tilikausi();
        if( avausKausi.alkaa().isValid() && avausKausi.paattyy().isValid() ) {
            const QDate alku(avausKausi.alkaa().year(), avausKausi.alkaa().month(), 1);
            const QDate loppu(avausKausi.paattyy().year(), avausKausi.paattyy().month(), 1);
            if( !minKuukausi.isValid() || minKuukausi < alku )
                minKuukausi = alku;
            if( loppu < maxKuukausi )
                maxKuukausi = loppu;
            if( maxKuukausi < minKuukausi )
                maxKuukausi = minKuukausi;
        }
    }
    pvmEdit_->setMinimumDate(minKuukausi.isValid() ? minKuukausi : QDate(1900, 1, 1));
    pvmEdit_->setMaximumDate(siirtosaldo ? maxKuukausi : QDate(9999, 12, 31));

    QDate naytettavaKuukausi = siirtosaldo ? siirtosaldoKuukausiPvm(pvm) : pvm;
    if( siirtosaldo && minKuukausi.isValid() && naytettavaKuukausi.isValid() && naytettavaKuukausi < minKuukausi )
        naytettavaKuukausi = minKuukausi;
    if( siirtosaldo && naytettavaKuukausi.isValid() && naytettavaKuukausi > pvmEdit_->maximumDate() )
        naytettavaKuukausi = pvmEdit_->maximumDate();
    pvmEdit_->setDate(naytettavaKuukausi);
    pvmEdit_->setEnabled(siirtosaldo);
    pvmEdit_->setVisible(!siirtosaldo);
    kuukausiValitsin_->setVisible(siirtosaldo);
    kuukausiValitsin_->asetaVali(pvmEdit_->minimumDate(), pvmEdit_->maximumDate());
    kuukausiValitsin_->asetaKuukausi(pvmEdit_->date());
    lukitusCheck_->setVisible(siirtosaldo);
    lukitusCheck_->setText(tr("Lukitse siirtokuukautta edeltävä aika"));
    if( !lukitusMuokattu_ )
        lukitusCheck_->setChecked(kp()->asetukset()->onko("SiirtoLukitus"));
    pvmLabel_->setText(siirtosaldo ? tr("Siirtokuukausi") : tr("Avauspäivä"));
    ui->label->setText(siirtosaldo
        ? tr("Siirtosaldoihin kirjataan käyttöönottoa edeltävän ajan taseen saldot ja tuloslaskelman kertymät. "
             "Valitse siirtokuukaudeksi kuukausi, josta alkaen kirjanpitoa jatketaan tässä ohjelmassa; saldot kirjataan sitä edeltävän kuukauden viimeiselle päivälle.")
        : tr("Tilinavaukseen kirjataan tilien avaavat saldot edellisestä tilinpäätöksestä."));
    paivitetaanPvmKenttaa_ = false;
}

QDate Tilinavaus::lukitusIlmanSiirtoa() const
{
    // Lukitus ilman siirtokuukauden lukitusta: ennen lukitsemista tallennettu
    // arvo (sisältää päätetyt tilikaudet).
    if( kp()->asetukset()->onko("SiirtoLukitus") ) {
        const QDate ennen = kp()->asetukset()->pvm("TilitPaatettyEnnenSiirtoa");
        if( ennen.isValid() )
            return ennen;
        // Pilvessä ei tallenneta aiempaa arvoa: palvelimen sääntö on
        // "tilikauden alkua edeltävä päivä", jos lukitus on siirtokuukauden
        const QDate siirto = kp()->asetukset()->pvm("SiirtosaldoPvm");
        if( siirto.isValid() && kp()->tilitpaatetty() == siirto )
            return kp()->tilikaudet()->tilikausiPaivalle(siirto).alkaa().addDays(-1);
    }
    return kp()->tilitpaatetty();
}

void Tilinavaus::tallennaSiirtoLukitus()
{
    const bool lukitse = lukitusCheck_->isChecked();
    const QDate siirtoPvm = siirtosaldoKirjausPvm();
    if( !siirtoPvm.isValid() )
        return;

    if( kp()->onkoPilvessa() ) {
        // Palvelin soveltaa säännöt (ei avaa päätettyjä kausia eikä ilmoitettuja alv-kausia)
        QVariantMap map;
        map.insert("pvm", siirtoPvm.addDays(1).toString(Qt::ISODate));
        map.insert("lukitus", lukitse);
        KpKysely* kysely = kpk("/tilikaudet/siirto", KpKysely::POST);
        // Vastaus käsitellään, vaikka sivu olisi jo suljettu
        connect(kysely, &KpKysely::vastaus, kysely, [](QVariant* vastaus) {
            debugTrace("siirto vastaus " + QString::fromUtf8(QJsonDocument::fromVariant(*vastaus).toJson(QJsonDocument::Compact)));
            kp()->asetukset()->paivitaValimuisti(vastaus->toMap());
        });
        QPointer<Tilinavaus> sivu(this);
        connect(kysely, &KpKysely::virhe, kysely, [sivu](int koodi, const QString& selitys, QVariant vastaus) {
            // problem+json: käyttäjälle tarkoitettu teksti on "detail"-kentässä
            const QVariantMap map = vastaus.toMap();
            debugTrace(QString("siirto virhe %1 %2 ").arg(koodi).arg(selitys) + QString::fromUtf8(QJsonDocument::fromVariant(vastaus).toJson(QJsonDocument::Compact)));
            QString viesti = map.value("detail").toString();
            if( viesti.isEmpty() ) viesti = map.value("message").toString();
            if( viesti.isEmpty() && !map.value("code").toString().isEmpty() )
                viesti = Kielet::jarjestelmaIlmoitus(map.value("code").toString());
            QMessageBox::critical(sivu, Tilinavaus::tr("Siirtokuukauden lukitus epäonnistui"),
                                  viesti.isEmpty() ? QString("%1 %2").arg(koodi).arg(selitys) : viesti);
            if( sivu )
                sivu->paivitaPvmKentta();
        });
        kysely->kysy(map);
        return;
    }

    // Paikallinen kirjanpito: samat säännöt kuin palvelimella
    const QDate perus = lukitusIlmanSiirtoa();
    if( lukitse ) {
        if( !kp()->asetukset()->onko("SiirtoLukitus") )
            kp()->asetukset()->aseta("TilitPaatettyEnnenSiirtoa", perus);
        kp()->asetukset()->aseta("SiirtoLukitus", true);
        // Ei koskaan aiemmaksi kuin päätetyt tilikaudet
        kp()->asetukset()->aseta("TilitPaatetty", perus.isValid() && perus > siirtoPvm ? perus : siirtoPvm);
        const QDate alvAlkaa = siirtoPvm.addDays(1);
        if( kp()->asetukset()->pvm("AlvAlkaa") < alvAlkaa )
            kp()->asetukset()->aseta("AlvAlkaa", alvAlkaa);
    } else if( kp()->asetukset()->onko("SiirtoLukitus") ) {
        // Myöhempi päättämispäivä (esim. tilinpäätös) säilyy
        if( perus.isValid() && kp()->tilitpaatetty() == siirtoPvm )
            kp()->asetukset()->aseta("TilitPaatetty", perus);
        if( kp()->asetukset()->pvm("AlvAlkaa") == siirtoPvm.addDays(1) && perus.isValid() )
            kp()->asetukset()->aseta("AlvAlkaa", perus.addDays(1));
        kp()->asetukset()->poista("SiirtoLukitus");
        kp()->asetukset()->poista("TilitPaatettyEnnenSiirtoa");
    }
}

void Tilinavaus::paivitaNykyinenInfo()
{
    if( nykyinenModel() )
        nykyinenModel()->paivitaInfo();
}

void Tilinavaus::yhdistaView(TilinAvausView* view)
{
    connect(view, &QTableView::activated, this, &Tilinavaus::erittely);
    connect(view, &QTableView::clicked, this, &Tilinavaus::erittely);
    connect(view->avausModel(), &TilinavausModel::tilasto, this, [this, view](const Euro& vastaavaa, const Euro& vastattavaa, const Euro& tulos) {
        if( view == nykyinenView() )
            info(vastaavaa, vastattavaa, tulos);
    });
    connect(view->avausModel(), &TilinavausModel::kuukausittainenVaihtui, this, [this, view](bool onko) {
        if( view == nykyinenView() )
            ui->kkCheck->setChecked(onko);
    });
}

// ★ 新增：响应语言切换，刷新 .ui 与“名称”列
void Tilinavaus::changeEvent(QEvent* e)
{
    MaaritysWidget::changeEvent(e);
    if (e->type() == QEvent::LanguageChange) {
        ui->retranslateUi(this);
        if (saldoTabs_) {
            saldoTabs_->setTabText(0, tr("Tilinavaus"));
            saldoTabs_->setTabText(1, tr("Siirtosaldot"));
        }
        paivitaPvmKentta();

        if (ui->tiliView && ui->tiliView->avausModel()) {
            // 首选：轻量刷新“名称”列（你在 model 里已实现）
            ui->tiliView->avausModel()->retranslateAndNotify();

            // 兜底（可选）：如某些平台/主题下仍不刷新，解开下面两行强制重置
            // auto m = ui->tiliView->model();
            // if (m) { m->beginResetModel(); m->endResetModel(); }
        }
        if (siirtosaldoView_ && siirtosaldoView_->avausModel()) {
            siirtosaldoView_->avausModel()->retranslateAndNotify();
        }
    }
}
