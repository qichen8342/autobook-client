/*
   Copyright (C) 2026 AutoBook Oy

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
#include "palautedialogi.h"

#include "db/kirjanpito.h"
#include "db/kpkysely.h"
#include "db/asetusmodel.h"
#include "pilvi/pilvimodel.h"
#include "kieli/kielet.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QListWidget>
#include <QPushButton>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QVariantList>
#include <QJsonDocument>
#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QKeyEvent>
#include <QStandardPaths>
#include <QDir>
#include <QDateTime>

PalauteDialogi::PalauteDialogi(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Palaute"));
    resize(480, 420);

    auto* paalayout = new QVBoxLayout(this);

    ohjeLabel_ = new QLabel(
        tr("Kuvaile kohtaamasi ongelma, esimerkiksi: tiliöinnin automaattinen "
           "tilin valinta on väärä, jokin tosite käyttäytyy oudosti, "
           "raportin luvut eivät täsmää. Kerro mahdollisimman tarkasti mistä "
           "tositteesta/tapahtumasta on kyse ja mitä odotit tapahtuvaksi -- "
           "näin pääsemme kiinni ongelmaan nopeammin."),
        this);
    ohjeLabel_->setWordWrap(true);
    paalayout->addWidget(ohjeLabel_);

    kuvausEdit_ = new QPlainTextEdit(this);
    kuvausEdit_->setPlaceholderText(
        tr("Esim.: Toukokuun 2024 kuitti ruokakaupasta luokiteltiin "
           "automaattisesti tilille \"Toimistotarvikkeet\", mutta sen "
           "pitäisi olla \"Matkakulut\"...\n\n") +
        tr("Vinkki: voit liittää näyttökuvan suoraan Ctrl+V:llä."));
    kuvausEdit_->installEventFilter(this);
    paalayout->addWidget(kuvausEdit_, 1);

    auto* liiteOtsikko = new QLabel(
        tr("Liitteet (voit myös liittää näyttökuvan suoraan Ctrl+V:llä yllä olevaan kenttään):"),
        this);
    liiteOtsikko->setWordWrap(true);
    paalayout->addWidget(liiteOtsikko);

    liiteLista_ = new QListWidget(this);
    liiteLista_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    liiteLista_->setMaximumHeight(100);
    paalayout->addWidget(liiteLista_);

    auto* liiteNappiLayout = new QHBoxLayout();
    lisaaLiiteNappi_ = new QPushButton(QIcon(":/pic/line/paperclip.svg"), tr("Lisää liite"), this);
    poistaLiiteNappi_ = new QPushButton(tr("Poista valitut"), this);
    poistaLiiteNappi_->setEnabled(false);
    liiteNappiLayout->addWidget(lisaaLiiteNappi_);
    liiteNappiLayout->addWidget(poistaLiiteNappi_);
    liiteNappiLayout->addStretch();
    paalayout->addLayout(liiteNappiLayout);

    auto* nappiLayout = new QHBoxLayout();
    nappiLayout->addStretch();
    peruNappi_ = new QPushButton(tr("Peru"), this);
    lahetaNappi_ = new QPushButton(tr("Lähetä"), this);
    lahetaNappi_->setDefault(true);
    lahetaNappi_->setEnabled(false);
    nappiLayout->addWidget(peruNappi_);
    nappiLayout->addWidget(lahetaNappi_);
    paalayout->addLayout(nappiLayout);

    connect(lisaaLiiteNappi_, &QPushButton::clicked, this, &PalauteDialogi::lisaaLiite);
    connect(poistaLiiteNappi_, &QPushButton::clicked, this, &PalauteDialogi::poistaValitutLiitteet);
    connect(liiteLista_, &QListWidget::itemSelectionChanged, this, [this] {
        poistaLiiteNappi_->setEnabled( !liiteLista_->selectedItems().isEmpty());
    });
    connect(kuvausEdit_, &QPlainTextEdit::textChanged, this, &PalauteDialogi::paivitaLahetaNappi);
    connect(peruNappi_, &QPushButton::clicked, this, &QDialog::reject);
    connect(lahetaNappi_, &QPushButton::clicked, this, &PalauteDialogi::laheta);
}

void PalauteDialogi::paivitaLahetaNappi()
{
    lahetaNappi_->setEnabled( !kuvausEdit_->toPlainText().trimmed().isEmpty());
}

bool PalauteDialogi::eventFilter(QObject* kohde, QEvent* tapahtuma)
{
    if( kohde == kuvausEdit_ && tapahtuma->type() == QEvent::KeyPress) {
        auto* nappitapahtuma = static_cast<QKeyEvent*>(tapahtuma);
        if( nappitapahtuma->matches(QKeySequence::Paste)) {
            const QClipboard* leikepoyta = QGuiApplication::clipboard();
            if( leikepoyta->mimeData() && leikepoyta->mimeData()->hasImage()) {
                lisaaLeikepoydanKuva();
                return true; // ei normaalia tekstiliitosta -- kuva ei ole tekstiä
            }
        }
    }
    return QDialog::eventFilter(kohde, tapahtuma);
}

void PalauteDialogi::lisaaLeikepoydanKuva()
{
    const QImage kuva = QGuiApplication::clipboard()->image();
    if( kuva.isNull())
        return;

    const QString tallennushakemisto = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    const QString tiedostonimi = QString("palaute-naytonkaappaus-%1-%2.png")
            .arg(QDateTime::currentDateTime().toString("yyyyMMdd-hhmmss"))
            .arg(++liitetynKuvanJuokseva_);
    const QString polku = QDir(tallennushakemisto).filePath(tiedostonimi);

    if( !kuva.save(polku, "PNG")) {
        QMessageBox::warning(this, tr("Palaute"),
            tr("Leikepöydän kuvan tallennus epäonnistui."));
        return;
    }

    liitePolut_.append(polku);
    liiteLista_->addItem( tr("Näyttökuva (liitetty leikepöydältä)"));
}

void PalauteDialogi::lisaaLiite()
{
    const QStringList polut = QFileDialog::getOpenFileNames(
        this, tr("Valitse liitteet"), QString(),
        tr("Kuvat ja PDF-tiedostot (*.png *.jpg *.jpeg *.pdf);;Kaikki tiedostot (*)"));
    for( const QString& polku : polut) {
        if( !liitePolut_.contains(polku)) {
            liitePolut_.append(polku);
            liiteLista_->addItem( QFileInfo(polku).fileName());
        }
    }
}

void PalauteDialogi::poistaValitutLiitteet()
{
    const QList<QListWidgetItem*> valitut = liiteLista_->selectedItems();
    for( QListWidgetItem* item : valitut) {
        const int rivi = liiteLista_->row(item);
        liitePolut_.removeAt(rivi);
        delete liiteLista_->takeItem(rivi);
    }
}

void PalauteDialogi::laheta()
{
    const QString kuvaus = kuvausEdit_->toPlainText().trimmed();
    if( kuvaus.isEmpty())
        return;

    QVariantList liitteet;
    qint64 base64Koko = 0;
    for( const QString& polku : std::as_const(liitePolut_)) {
        QFile tiedosto(polku);
        if( !tiedosto.open(QIODevice::ReadOnly))
            continue;
        const QByteArray base64 = tiedosto.readAll().toBase64();
        QVariantMap liite;
        liite.insert("nimi", QFileInfo(polku).fileName());
        liite.insert("data", QString::fromLatin1(base64));
        liitteet.append(liite);
        base64Koko += base64.size();
        tiedosto.close();
    }

    // Palvelin hylkää yli 15 Mt:n liitteet (413) -- base64 kasvattaa kokoa
    // n. kolmanneksella, joten tarkistetaan lähetettävän (base64) datan koko,
    // ei tiedostojen alkuperäistä kokoa, jotta tämä tarkistus ei anna
    // virheellistä "OK" juuri rajan tuntumassa.
    constexpr qint64 LIITTEIDEN_ENIMMAISKOKO = 15LL * 1024 * 1024;
    if( base64Koko > LIITTEIDEN_ENIMMAISKOKO) {
        QMessageBox::warning(this, tr("Palaute"),
            tr("Liitteiden yhteiskoko ylittää sallitun enimmäiskoon (15 Mt). "
               "Poista joitakin liitteitä tai pienennä niitä."));
        return;
    }

    QVariantMap payload;
    payload.insert("kuvaus", kuvaus);
    payload.insert("liitteet", liitteet);

    // Taustatiedot -- asiakas ei täytä näitä itse, kerätään automaattisesti.
    if( kp()->pilvi() && kp()->pilvi()->pilvi()) {
        payload.insert("cloudId", kp()->pilvi()->pilvi().id());
        payload.insert("yritys", kp()->pilvi()->pilvi().nimi());
    }
    if( kp()->pilvi() && kp()->pilvi()->kayttaja())
        payload.insert("sahkoposti", kp()->pilvi()->kayttaja().email());
    const QString puhelin = kp()->asetukset()->asetus(AsetusModel::VeroYhteysPuhelin);
    if( !puhelin.isEmpty())
        payload.insert("puhelin", puhelin);
    payload.insert("kieli", Kielet::instanssi() ? Kielet::instanssi()->nykyinen() : QString());

    lahetaNappi_->setEnabled(false);
    lahetaNappi_->setText(tr("Lähetetään..."));

    KpKysely* kysely = kpk(QStringLiteral("/palaute"), KpKysely::POST);
    connect(kysely, &KpKysely::vastaus, this, [this] (QVariant*) {
        QMessageBox::information(this, tr("Palaute"),
            tr("Kiitos palautteesta! Olemme vastaanottaneet viestisi ja käsittelemme sen pian."));
        accept();
    });
    connect(kysely, &KpKysely::virhe, this, [this] (int, const QString& selite, const QVariant&) {
        QMessageBox::critical(this, tr("Palaute"),
            tr("Palautteen lähetys epäonnistui: %1").arg(selite));
        lahetaNappi_->setEnabled(true);
        lahetaNappi_->setText(tr("Lähetä"));
    });
    kysely->kysy(payload);
}
