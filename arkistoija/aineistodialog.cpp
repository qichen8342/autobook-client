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
#include <QScreen>
#include "aineistodialog.h"
#include "ui_aineistodialog.h"

#include "db/kirjanpito.h"
#include <QSettings>
#include <QFileDialog>

#include <QPdfWriter>
#include <QPainter>
#include <QApplication>
#include <QDesktopServices>
#include <QProgressDialog>
#include <QDebug>
#include <QRegularExpression>
#include <QMessageBox>

#include <QDir>
#include <QPdfDocument>
#include <QBuffer>
#include <QIcon>
#include <QSet>
#include <QPageLayout>
#include <QPageSize>

#include "raportti/raportinlaatija.h"
#include "db/tositetyyppimodel.h"
#include "tilinpaatoseditori/tilinpaatostulostaja.h"
#include "naytin/liitetulostaja.h"

// 为了根据模板支持的语言填充“报表语言”下拉
#include <QJsonDocument>
#include <QVariantMap>
#include "kieli/kielet.h"

AineistoDialog::AineistoDialog(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::AineistoDialog),
    pdfDoc_{new QPdfDocument(this)},
    puskuri_{new QBuffer(this)}
{
    ui->setupUi(this);
    // Tilikaudet täytetään itse, jotta mallin päivitys ei tyhjennä valintaa
    for( int i = 0; i < kp()->tilikaudet()->rowCount(); i++) {
        const Tilikausi kausi = kp()->tilikaudet()->tilikausiIndeksilla(i);
        ui->tilikausiCombo->addItem( kausi.kausivaliTekstina() );
        ui->tilikausiCombo->setItemData( i, kausi.alkaa(), TilikausiModel::AlkaaRooli );
        ui->tilikausiCombo->setItemData( i, kausi.paattyy(), TilikausiModel::PaattyyRooli );
    }

    lataaDialogi();

    connect(ui->tilikausiCombo, &QComboBox::currentTextChanged, this, &AineistoDialog::paivitaNimi);

    // Ikkuna mahtuu näytön käytettävissä olevaan alueeseen (painikkeet näkyvissä)
    if( QScreen* naytto = screen()) {
        const QRect alue = naytto->availableGeometry();
        setMaximumHeight(alue.height() * 9 / 10);
    }
    connect(ui->tiedostoNappi, &QPushButton::clicked, this, &AineistoDialog::vaihdaNimi);
    connect(ui->buttonBox, &QDialogButtonBox::helpRequested, [] { kp()->ohje("tilikaudet/aineisto/"); });

    connect(pdfDoc_, &QPdfDocument::statusChanged, this, &AineistoDialog::pdfTilaVaihtuu);
}

AineistoDialog::~AineistoDialog()
{
    delete ui;
}

void AineistoDialog::changeEvent(QEvent *event)
{
    QDialog::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        ui->retranslateUi(this);
        paivitaKieliCombo();
        paivitaNimi();
    }
}

void AineistoDialog::paivitaKieliCombo()
{
    // 始终列出全部支持的语言（旧账本模板可能缺少部分语言，缺的部分显示为芬兰语）
    const QString prefer = !kieli_.isEmpty() ? kieli_ : Kielet::instanssi()->nykyinen();

    ui->kieliCombo->clear();
    for (const Kieli& kieli : Kielet::instanssi()->kielet()) {
        ui->kieliCombo->addItem(QIcon(kieli.lippu()), kieli.nimi(), kieli.lyhenne());
    }
    int idx = ui->kieliCombo->findData(prefer);
    if (idx < 0) idx = ui->kieliCombo->findData(QStringLiteral("fi"));
    if (idx < 0) idx = 0;
    if (idx >= 0) ui->kieliCombo->setCurrentIndex(idx);
}

void AineistoDialog::aineisto(const QDate &pvm, const QString &kieli)
{
    ui->tilikausiCombo->setCurrentIndex(ui->tilikausiCombo->findData(kp()->tilikaudet()->tilikausiPaivalle(pvm).alkaa(), TilikausiModel::AlkaaRooli));
    paivitaNimi();

    // 如果外部指定报表语言，则在下拉中对齐到该语言
    if (!kieli.isEmpty()) {
        kieli_ = kieli;
        paivitaKieliCombo();
        ui->kieliCombo->setCurrentIndex(ui->kieliCombo->findData(kieli_));
    }

    show();
}

void AineistoDialog::accept()
{
    QDialog::accept();

    tallennaDialogi();

    virhe_ = false;
    virheSyy_.clear();
    liiteJono_.clear();

    progress = new QProgressDialog(tr("Muodostetaan aineistoa. Tämä voi kestää useamman minuutin."), tr("Peruuta"), 0, 200, qApp->activeWindow());
    progress->setWindowModality(Qt::WindowModal);
    progress->setMinimumDuration(10);
    // Peruutus lopettaa muodostamisen kaikissa vaiheissa (raportit, tositteet,
    // liitteet). painter == nullptr tarkoittaa, ettei mitään enää tehdä.
    connect(progress, &QProgressDialog::canceled, this, &AineistoDialog::peruuta);
    tilauskesken_ = true;
    tositelistaPyydetty_ = false;
    saapuneet_.clear();

    // 报表语言来自下拉（报表语言），与 UI 语言解耦
    kieli_ = ui->kieliCombo->currentData().toString();
    tilikausi_ = kp()->tilikaudet()->tilikausiPaivalle(ui->tilikausiCombo->currentData(TilikausiModel::AlkaaRooli).toDate());

    QPdfWriter *writer = new QPdfWriter(ui->tiedostoEdit->text());
    writer->setPdfVersion(QPagedPaintDevice::PdfVersion_A1b);
    writer->setTitle(tulkkaa("Kirjanpitoaineisto %1", kieli_).arg(tilikausi_.kausivaliTekstina()));
    writer->setCreator(QString("%1 %2").arg(qApp->applicationName(), qApp->applicationVersion()));
    writer->setPageSize(QPageSize(QPageSize::A4));
    writer->setResolution(ui->dpiSlider->value());

    writer->setPageMargins(QMarginsF(20, 10, 10, 10), QPageLayout::Millimeter);

    painter = new QPainter(writer);
    device = writer;
    if (!painter->isActive()) {
        asetaVirhe(tr("PDF-tiedostoa %1 ei voitu avata kirjoittamista varten.").arg(ui->tiedostoEdit->text()));
        valmis();
        return;
    }

    painter->setFont(([&]{ QFont __f = QApplication::font(); __f.setPointSize(8); return __f; }()));
    rivinkorkeus_ = painter->fontMetrics().height();

    tilaaRaportit();
    jatkaTositelistaan();
}

void AineistoDialog::lataaDialogi()
{
    ui->raportitGroup->setChecked(kp()->settings()->value("AineistoRaportit", true).toBool());
    ui->taseCheck->setChecked(kp()->settings()->value("AineistoTase", true).toBool());
    ui->tuloslaskelmaCheck->setChecked(kp()->settings()->value("AineistoTulos", true).toBool());
    ui->erittelyCheck->setChecked(kp()->settings()->value("AineistoErittely", true).toBool());
    ui->paivakirjaCheck->setChecked(kp()->settings()->value("AineistoPaivakirja", true).toBool());
    ui->paakirjaCheck->setChecked(kp()->settings()->value("AineistoPaakirja", true).toBool());
    ui->myyntilaskutCheck->setChecked(kp()->settings()->value("AineistoMyynti", true).toBool());
    ui->ostolaskutCheck->setChecked(kp()->settings()->value("AineistoOstot", true).toBool());
    ui->tositeluetteloCheck->setChecked(kp()->settings()->value("AineistoLuettelo", true).toBool());

    int tluettelo = kp()->settings()->value("AineistoTililuetteloTaso", 2).toInt();
    ui->tililuetteloGroup->setChecked(kp()->settings()->value("AineistoTililuettelo", true).toBool());
    ui->kaikkitlRadio->setChecked(tluettelo == 3);
    ui->laajuustlRadio->setChecked(tluettelo == 2);
    ui->kirjauksettlRadio->setChecked(tluettelo == 1);

    ui->tiedotGrop->setChecked(kp()->settings()->value("AineistoTiedot", true).toBool());
    ui->muistiinpanotCheck->setChecked(kp()->settings()->value("AineistoMuistiinpanot", true).toBool());
    ui->tilioinnitCheck->setChecked(kp()->settings()->value("AineistoTilioinnit", true).toBool());
    ui->kaikkiCheck->setChecked(kp()->settings()->value("AineistoKaikkitositteet", true).toBool());
    ui->liitteetGroup->setChecked(kp()->settings()->value("AineistoLiitteet", true).toBool());

    // 初始化“报表语言”下拉（显示名随 UI 语言，数据保存语言码）
    paivitaKieliCombo();
}

void AineistoDialog::tallennaDialogi()
{
    kp()->settings()->setValue("AineistoRaportit", ui->raportitGroup->isChecked());
    kp()->settings()->setValue("AineistoTase", ui->taseCheck->isChecked());
    kp()->settings()->setValue("AineistoTulos", ui->tuloslaskelmaCheck->isChecked());
    kp()->settings()->setValue("AineistoErittely", ui->erittelyCheck->isChecked());
    kp()->settings()->setValue("AineistoPaivakirja", ui->paivakirjaCheck->isChecked());
    kp()->settings()->setValue("AineistoPaakirja", ui->paakirjaCheck->isChecked());
    kp()->settings()->setValue("AineistoMyynti", ui->myyntilaskutCheck->isChecked());
    kp()->settings()->setValue("AineistoOstot", ui->ostolaskutCheck->isChecked());
    kp()->settings()->setValue("AineistoLuettelo", ui->tositeluetteloCheck->isChecked());

    kp()->settings()->setValue("AineistoTililuetteloTaso", ui->kaikkitlRadio->isChecked() ? 3 : (ui->kirjauksettlRadio->isChecked() ? 1 : 2));
    kp()->settings()->setValue("AineistoTililuettelo", ui->tililuetteloGroup->isChecked());
    kp()->settings()->setValue("AineistoTiedot", ui->tiedotGrop->isChecked());
    kp()->settings()->setValue("AineistoMuistiinpanot", ui->muistiinpanotCheck->isChecked());
    kp()->settings()->setValue("AineistoTilioinnit", ui->tilioinnitCheck->isChecked());
    kp()->settings()->setValue("AineistoKaikkitositteet", ui->kaikkiCheck->isChecked());
    kp()->settings()->setValue("AineistoLiitteet", ui->liitteetGroup->isChecked());
}

void AineistoDialog::paivitaNimi()
{
    if (!nimivaihdettu_) {
        QDir hakemisto;
        QString arkistopolku = kp()->settings()->value("arkistopolku/" + kp()->asetukset()->asetus(AsetusModel::UID)).toString();
        if (!arkistopolku.isEmpty() && QFile::exists(arkistopolku))
            hakemisto.cd(arkistopolku);
        QString nimi = kp()->asetukset()->asetus(AsetusModel::OrganisaatioNimi);
        nimi.replace(QRegularExpression("\\W", QRegularExpression::UseUnicodePropertiesOption), "");
        Tilikausi kausi = kp()->tilikaudet()->tilikausiPaivalle(ui->tilikausiCombo->currentData(TilikausiModel::AlkaaRooli).toDate());
        ui->tiedostoEdit->setText(hakemisto.absoluteFilePath(QString("%1-%2.pdf").arg(nimi, kausi.pitkakausitunnus())));
    }
}

void AineistoDialog::vaihdaNimi()
{
    QString nimi = QFileDialog::getSaveFileName(this, tr("Tallenna aineisto tiedostoon"),
                                                ui->tiedostoEdit->text(), tr("Pdf-tiedosto (*.pdf)"));
    if (!nimi.isEmpty())
        ui->tiedostoEdit->setText(nimi);
}

void AineistoDialog::tilaaRaportit()
{
    kirjoittajat_.resize(10);

    if (ui->raportitGroup->isChecked()) {

        if (ui->taseCheck->isChecked()) {
            RaporttiValinnat tase = raportti("tase/yleinen");
            tilaaRaportti(tase);
        }

        if (ui->tuloslaskelmaCheck->isChecked()) {
            RaporttiValinnat tulos = raportti("tulos/yleinen");
            tilaaRaportti(tulos);
        }

        if (ui->erittelyCheck->isChecked()) {
            RaporttiValinnat erittely = raportti("taseerittely");
            tilaaRaportti(erittely);
        }

        if (ui->paivakirjaCheck->isChecked()) {
            RaporttiValinnat paivakirja = raportti("paivakirja");
            tilaaRaportti(paivakirja);
        }

        if (ui->paakirjaCheck->isChecked()) {
            RaporttiValinnat paakirja = raportti("paakirja");
            tilaaRaportti(paakirja);
        }
    }

    if (ui->tililuetteloGroup->isChecked()) {
        RaporttiValinnat tililuettelo = raportti("tililuettelo");
        if (ui->kaikkitlRadio->isChecked())
            tililuettelo.aseta(RaporttiValinnat::LuettelonTilit, "kaikki");
        else if (ui->laajuustlRadio->isChecked())
            tililuettelo.aseta(RaporttiValinnat::LuettelonTilit, "kaytossa");
        else
            tililuettelo.aseta(RaporttiValinnat::LuettelonTilit, "kirjatut");
        tilaaRaportti(tililuettelo);
    }

    if (ui->raportitGroup->isChecked()) {

        if (ui->myyntilaskutCheck->isChecked()) {
            RaporttiValinnat myyntiLaskuLuettelo = raportti("laskut");
            myyntiLaskuLuettelo.aseta(RaporttiValinnat::TiedostonNimi, "myyntilaskut.html");
            myyntiLaskuLuettelo.aseta(RaporttiValinnat::LaskuTyyppi, "myynti");
            myyntiLaskuLuettelo.aseta(RaporttiValinnat::VainAvoimet);
            myyntiLaskuLuettelo.aseta(RaporttiValinnat::AlkuPvm, kp()->tilikaudet()->kirjanpitoAlkaa());
            tilaaRaportti(myyntiLaskuLuettelo);
        }

        if (ui->ostolaskutCheck->isChecked()) {
            RaporttiValinnat ostoLaskuLuettelo = raportti("laskut");
            ostoLaskuLuettelo.aseta(RaporttiValinnat::TiedostonNimi, "ostolaskut.html");
            ostoLaskuLuettelo.aseta(RaporttiValinnat::LaskuTyyppi, "osto");
            ostoLaskuLuettelo.aseta(RaporttiValinnat::VainAvoimet);
            ostoLaskuLuettelo.aseta(RaporttiValinnat::AlkuPvm, kp()->tilikaudet()->kirjanpitoAlkaa());
            tilaaRaportti(ostoLaskuLuettelo);
        }

        if (ui->tositeluetteloCheck->isChecked()) {
            RaporttiValinnat tositeLuettelo = raportti("tositeluettelo");
            tositeLuettelo.aseta(RaporttiValinnat::VientiJarjestys, "tosite");
            tilaaRaportti(tositeLuettelo);
        }
    }

    progress->setMaximum(tilattuja_ * 30);
    tilauskesken_ = false;
}

void AineistoDialog::jatkaTositelistaan()
{
    if (!painter || tilauskesken_ || valmiita_ < tilattuja_)
        return;
    // Vain kerran: muuten kansilehti ja raportit tulostuivat PDF:ään toiseen
    // kertaan (kansilehti ilman sivunvaihtoa edellisen sivun päälle)
    if (tositelistaPyydetty_)
        return;
    tositelistaPyydetty_ = true;

    KpKysely *kysely = kpk("/tositteet");
    kysely->lisaaAttribuutti("alkupvm", tilikausi_.alkaa());
    kysely->lisaaAttribuutti("loppupvm", tilikausi_.paattyy());
    kysely->lisaaAttribuutti("jarjestys", "tosite");
    connect(kysely, &KpKysely::vastaus, this, &AineistoDialog::tositeListaSaapuu);
    connect(kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
        asetaVirhe(tr("Tositeluettelon hakeminen epäonnistui (%1: %2).").arg(koodi).arg(selitys));
        valmis();
    });
    kysely->kysy();
}

void AineistoDialog::tulostaRaportit()
{
    TilinpaatosTulostaja::tulostaKansilehti(painter, tulkkaa("Kirjanpitoaineisto", kieli_), tilikausi_, kieli_);
    sivu_ = 2;

    kirjoittajat_.resize(tilattuja_);
    for (auto& rk : kirjoittajat_) {
        if (!rk.riveja())
            continue;
        device->newPage();
        sivu_ += rk.tulosta(device, painter, false, sivu_);
        if (progress)
            progress->setValue(progress->value() + 5);
        qApp->processEvents();
        if (!painter)
            return;
    }
}

void AineistoDialog::tositeListaSaapuu(QVariant *data)
{
    if (!painter)
        return;
    tositteet_ = data->toList();
    if (progress)
        progress->setMaximum(tilattuja_ * 10 + tositteet_.count() + 1);
    tositepnt_ = 0;

    tulostaRaportit();
    if (!painter)
        return;
    painter->translate(0, painter->window().height() - painter->transform().dy());

    if (kp()->onkoPilvessa()) {
        tilaaSeuraavaTosite();
    } else {
        // Paikallisessa toteutuksessa puretaan välillä pinoa
        while (painter && tositepnt_ < tositteet_.count()) {
            tilaaSeuraavaTosite();
        }
        valmis();
    }
}

void AineistoDialog::tilaaSeuraavaTosite()
{
    if (!painter)
        return;
    if (tositepnt_ == tositteet_.count()) {
        valmis();
    } else {
        int tositeId = tositteet_.value(tositepnt_).toMap().value("id").toInt();
        tositepnt_++;

        KpKysely *tositeHaku = kpk(QString("/tositteet/%1").arg(tositeId));
        connect(tositeHaku, &KpKysely::vastaus, this, &AineistoDialog::tositeSaapuu);
        connect(tositeHaku, &KpKysely::virhe, this, [this, tositeId](int koodi, const QString& selitys, QVariant) {
            asetaVirhe(tr("Tositteen %1 tietojen hakeminen epäonnistui (%2: %3).").arg(tositeId).arg(koodi).arg(selitys));
            valmis();
        });
        tositeHaku->kysy();
    }
}

void AineistoDialog::tositeSaapuu(QVariant *data)
{
    qApp->processEvents();
    if (!painter)
        return;     // peruttu
    if (progress && progress->wasCanceled()) {
        peruuta();
        return;
    }
    if (progress) {
        progress->setValue(progress->value() + 1);
    }

    nykyTosite_ = data->toMap();

    if (ui->liitteetGroup->isChecked()) {
        QVariantList liitelista = nykyTosite_.value("liitteet").toList();
        for (auto &liite : liitelista) {
            QVariantMap liiteMap = liite.toMap();
            QString tyyppi = liiteMap.value("tyyppi").toString();
            if (tyyppi == "application/pdf" || tyyppi == "image/jpeg") {
                liiteJono_.enqueue(qMakePair(liiteMap.value("id").toInt(), tyyppi));
            }
        }
    }

    // Liitteet、muistiinpanot、täydet、kaikkien tiedot
    // Selvitetään, onko liitteitä ja onko muistiinpanoja
    // Mahtuvatko liitteet, muistiinpanot ja viennit jne.

    int tyyppi = nykyTosite_.value("tyyppi").toInt();
    // Laskuissa muistiinpanot ovat tulostettuina joten niitä ei tarvitse toistaa aineistoissa
    QString muistiinpanot =  tyyppi < TositeTyyppi::MYYNTILASKU || tyyppi > TositeTyyppi::MAKSUMUISTUTUS ?  nykyTosite_.value("info").toString() : QString();
    int vienteja = nykyTosite_.value("viennit").toList().count();
    QRectF infoRectPuolikkaalla = painter->boundingRect(0, 0, painter->window().width() / 2, painter->window().height(), Qt::TextWordWrap, muistiinpanot);

    bool tulostaErillinen = ui->tiedotGrop->isChecked() && (
        (ui->kaikkiCheck->isChecked() && liiteJono_.isEmpty()) ||
        (ui->tilioinnitCheck->isChecked() && vienteja > 6) ||
        (ui->muistiinpanotCheck->isChecked() && (infoRectPuolikkaalla.height() > rivinkorkeus_ * 7 || liiteJono_.isEmpty()) && !muistiinpanot.isEmpty())
    );

    tulostaAlatunniste_ = !tulostaErillinen && ui->tiedotGrop->isChecked();

    if (tulostaErillinen) {
        // Tulostetaan tiliöinti- ja muistiinpano-osio erikseen
        const int sivua = LiiteTulostaja::tulostaTiedot(device, painter, nykyTosite_,
                                                        sivu_ - 1, kieli_,
                                                        ui->muistiinpanotCheck->isChecked() && !muistiinpanot.isEmpty(),
                                                        ui->tilioinnitCheck->isChecked());
        sivu_ += sivua;
    }

    if (liiteJono_.isEmpty()) {
        if (kp()->onkoPilvessa()) {
            tilaaSeuraavaTosite();
        } else {
            // Paikallisella välitetään pinon kasvattamista
            return;
        }
    } else {
        tilaaLiite();
    }
}

void AineistoDialog::tilaaLiite()
{
    if (!painter)
        return;
    if (liiteJono_.isEmpty()) {
        if (kp()->onkoPilvessa())
            tilaaSeuraavaTosite();
        else
            return;
    } else {
        QPair<int, QString> liitetieto = liiteJono_.dequeue();
        KpKysely *liiteHaku = kpk(QString("/liitteet/%1").arg(liitetieto.first));
        connect(liiteHaku, &KpKysely::vastaus, this,
                [this, liitetieto](QVariant* data) { this->tilattuLiiteSaapuu(data, liitetieto.second); });
        connect(liiteHaku, &KpKysely::virhe, this, [this, liitetieto](int koodi, const QString& selitys, QVariant) {
            asetaVirhe(tr("Tositteen %1 liitteen %2 hakeminen epäonnistui (%3: %4).")
                       .arg(nykyisenTositteenTunnus())
                       .arg(liitetieto.first)
                       .arg(koodi)
                       .arg(selitys));
            valmis();
        });
        liiteHaku->kysy();
    }
}

void AineistoDialog::tilattuLiiteSaapuu(QVariant *data, const QString &tyyppi)
{
    if (!painter)
        return;
    if (tyyppi == "application/pdf") {
        puskuri_->close();
        bytes_ = data->toByteArray();
        // Katkennut PDF (ei loppumerkkiä) kaataa pdfiumin: käsitellään virheenä
        if (!bytes_.contains("%%EOF")) {
            pdfTilaVaihtuu(QPdfDocument::Status::Error);
            return;
        }
        puskuri_->setBuffer(&bytes_);
        puskuri_->open(QIODevice::ReadOnly);
        pdfDoc_->load(puskuri_);
    } else if (tyyppi.startsWith("image")) {
        QByteArray ba = data->toByteArray();
        int sivua = LiiteTulostaja::tulostaKuvaLiite(
            device, painter, ba, nykyTosite_, tulostaAlatunniste_, sivu_ - 1, kieli_);

        if (sivua < 0)
            asetaVirhe(tr("Tositteen %1 kuvaliitettä ei voitu lukea tai tulostaa PDF-aineistoon.")
                       .arg(nykyisenTositteenTunnus()));
        else {
            sivu_ += sivua;
            tulostaAlatunniste_ = false;
        }
        tilaaLiite();
    } else {
        tilaaLiite();
    }
}

void AineistoDialog::pdfTilaVaihtuu(QPdfDocument::Status status)
{
    if (!painter)
        return;
    if (status == QPdfDocument::Status::Ready) {
        painter->setFont(([&]{ QFont __f = QApplication::font(); __f.setPointSize(8); return __f; }()));
        device->newPage();

        int rivinKorkeus = painter->fontMetrics().height();

        int pageCount = pdfDoc_->pageCount();
        for (int i = 0; i < pageCount; i++)
        {
            painter->resetTransform();
            try {
                QSizeF koko = pdfDoc_->pagePointSize(i);
                QSizeF kohde(painter->window().width(), painter->window().height() - 12 * rivinKorkeus);
                koko.scale(kohde, Qt::KeepAspectRatio);

                QPdfDocumentRenderOptions options;
                if (koko.width() > koko.height())
                    options.setRotation(QPdfDocumentRenderOptions::Rotation::Clockwise270);

                QImage image = pdfDoc_->render(i, kohde.toSize(), options);
                painter->drawImage(0, rivinKorkeus * 2, image);

                LiiteTulostaja::tulostaYlatunniste(painter, nykyTosite_, sivu_, kieli_);
                painter->translate(0, painter->window().height() - (i ? 1 : 8) * rivinKorkeus);
                sivu_++;

            } catch (std::bad_alloc&) {
                asetaVirhe(tr("Tositteen %1 PDF-liitteen sivun %2 renderöinti epäonnistui: muistin varaus epäonnistui.")
                           .arg(nykyisenTositteenTunnus())
                           .arg(i + 1));
            }

            if (tulostaAlatunniste_) {
                LiiteTulostaja::tulostaAlatunniste(painter, nykyTosite_, kieli_);
                tulostaAlatunniste_ = false;
            }

            if (i < pageCount - 1)
                device->newPage();
        }
        painter->translate(0, painter->window().height() - painter->transform().dy());
        tilaaLiite();

    } else if (status == QPdfDocument::Status::Error) {
        asetaVirhe(tr("Tositteen %1 PDF-liitettä ei voitu avata tai lukea.")
                   .arg(nykyisenTositteenTunnus()));
        tilaaLiite();
    }
}

void AineistoDialog::valmis()
{
    if (!painter)
        return;

    painter->end();
    if (virhe_) {
        QMessageBox::critical(nullptr, tr("Virhe aineiston muodostamisessa"),
                              tr("Tositteiden muodostamisessa aineistoksi tapahtui virhe.\n\n"
                                 "Syy: %1\n\n"
                                 "Voit kuitenkin käyttää Arkisto-toimintoa muodostaaksesi kirjanpidostasi arkiston.")
                              .arg(virheSyy_));
    } else {
        QDesktopServices::openUrl(QUrl::fromLocalFile(ui->tiedostoEdit->text()));
    }
    if (progress) {
        progress->close();
        delete progress;
        progress = nullptr;
    }
    delete painter;
    painter = nullptr;
}

void AineistoDialog::peruuta()
{
    // Käyttäjä perui: suljetaan PDF ja edistymisikkuna, myöhemmin saapuvat
    // vastaukset ohitetaan (painter == nullptr)
    if (!painter)
        return;
    painter->end();
    delete painter;
    painter = nullptr;
    if (progress) {
        progress->close();
        progress->deleteLater();
        progress = nullptr;
    }
}

QString AineistoDialog::nykyisenTositteenTunnus() const
{
    if (nykyTosite_.isEmpty())
        return tr("tuntematon tosite");

    return kp()->tositeTunnus(nykyTosite_.value("tunniste").toInt(),
                              nykyTosite_.value("pvm").toDate(),
                              nykyTosite_.value("sarja").toString(),
                              true);
}

void AineistoDialog::asetaVirhe(const QString &syy)
{
    virhe_ = true;
    if (virheSyy_.isEmpty())
        virheSyy_ = syy;
}

RaporttiValinnat AineistoDialog::raportti(const QString &tyyppi) const
{
    RaporttiValinnat valinnat(tyyppi);
    valinnat.aseta(RaporttiValinnat::Kieli, kieli_);
    valinnat.aseta(RaporttiValinnat::AlkuPvm, tilikausi_.alkaa());
    valinnat.aseta(RaporttiValinnat::LoppuPvm, tilikausi_.paattyy());
    valinnat.aseta(RaporttiValinnat::SaldoPvm, tilikausi_.paattyy());
    valinnat.aseta(RaporttiValinnat::LuetteloPvm, tilikausi_.paattyy());
    valinnat.aseta(RaporttiValinnat::TulostaKumppani);
    valinnat.aseta(RaporttiValinnat::TulostaSummarivit);
    valinnat.aseta(RaporttiValinnat::TulostaErittely);
    if (kp()->kohdennukset()->kohdennuksia())
        valinnat.aseta(RaporttiValinnat::TulostaKohdennus);

    valinnat.lisaaSarake(RaporttiValintaSarake(tilikausi_.alkaa(), tilikausi_.paattyy()));
    Tilikausi edellinen = kp()->tilikaudet()->tilikausiPaivalle(tilikausi_.alkaa().addDays(-1));
    if (edellinen.alkaa().isValid()) {
        valinnat.lisaaSarake(RaporttiValintaSarake(edellinen.alkaa(), edellinen.paattyy()));
    }

    return valinnat;
}

void AineistoDialog::tilaaRaportti(RaporttiValinnat &valinnat)
{
    valinnat.aseta(RaporttiValinnat::TilausJarjestysNumero, tilattuja_);
    tilattuja_++;
    RaportinLaatija* laatija = new RaportinLaatija(this);
    connect(laatija, &RaportinLaatija::raporttiValmis, this, &AineistoDialog::raporttiSaapuu);
    laatija->laadi(valinnat);
}

void AineistoDialog::raporttiSaapuu(const RaportinKirjoittaja &kirjoittaja, const RaporttiValinnat &valinnat)
{
    const int nro = valinnat.arvo(RaporttiValinnat::TilausJarjestysNumero).toInt();
    // Sama raportti voi ilmoittaa valmistumisestaan useammin kuin kerran
    if (saapuneet_.contains(nro))
        return;
    saapuneet_.insert(nro);
    kirjoittajat_[nro] = RaportinKirjoittaja(kirjoittaja);
    valmiita_++;
    if (!painter)
        return;
    if (progress)
        progress->setValue(progress->value() + 5);
    jatkaTositelistaan();
}
