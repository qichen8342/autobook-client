#include "laskutuontidialogi.h"

#include "db/kirjanpito.h"
#include "db/kpkysely.h"

#include <QBrush>
#include <QColor>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QSplitter>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QUuid>
#include <QVBoxLayout>

LaskuTuontiDialogi::LaskuTuontiDialogi(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Tuo laskuja"));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(900, 560);

    QVBoxLayout* leiska = new QVBoxLayout(this);

    QLabel* ohje = new QLabel(tr("Tuo myyntilaskuja CSV-tiedostosta. Jokaisella rivillä on asiakas (nimi tai Y-tunnus), "
                                 "kirjanpidossa jo olevan tuotteen koodi ja määrä; hinta ja päivämäärä ovat vapaaehtoisia. "
                                 "Saman asiakkaan saman päivän rivit yhdistetään yhdeksi laskuksi. Laskut tallennetaan "
                                 "luonnoksiksi, ja ne numeroidaan lähetettäessä. Tiedosto tarkastetaan ensin; "
                                 "tuonti on mahdollista vain, jos kaikki rivit ovat kunnossa."), this);
    ohje->setWordWrap(true);
    leiska->addWidget(ohje);

    QHBoxLayout* rivi = new QHBoxLayout();
    valitseNappi_ = new QPushButton(QIcon(":/pic/lucide/folder-open.svg"), tr("Valitse tiedosto..."), this);
    QPushButton* pohjaNappi = new QPushButton(tr("Lataa malli"), this);
    tiedostoLabel_ = new QLabel(this);
    rivi->addWidget(valitseNappi_);
    rivi->addWidget(tiedostoLabel_, 1);
    rivi->addWidget(pohjaNappi);
    leiska->addLayout(rivi);

    huomioLabel_ = new QLabel(this);
    huomioLabel_->setWordWrap(true);
    huomioLabel_->setStyleSheet("background:#fff3cd; padding:4px;");
    huomioLabel_->hide();
    leiska->addWidget(huomioLabel_);

    // Ylhäällä laskut (summat tarkistettavaksi), alhaalla CSV-rivit
    laskuTaulu_ = new QTableWidget(0, 7, this);
    laskuTaulu_->setHorizontalHeaderLabels({tr("Lasku"), tr("Asiakas"), tr("Päivämäärä"), tr("Eräpäivä"),
                                            tr("Veroton"), tr("ALV"), tr("Yhteensä")});
    laskuTaulu_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    laskuTaulu_->verticalHeader()->setVisible(false);
    laskuTaulu_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    laskuTaulu_->setSelectionBehavior(QAbstractItemView::SelectRows);

    taulu_ = new QTableWidget(0, 5, this);
    taulu_->setHorizontalHeaderLabels({tr("Rivi"), tr("Lasku"), tr("Asiakas"), tr("Tila"), tr("Selitys")});
    taulu_->horizontalHeader()->setStretchLastSection(true);
    taulu_->verticalHeader()->setVisible(false);
    taulu_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    taulu_->setSelectionBehavior(QAbstractItemView::SelectRows);
    QSplitter* jako = new QSplitter(Qt::Vertical, this);
    jako->addWidget(laskuTaulu_);
    jako->addWidget(taulu_);
    leiska->addWidget(jako, 1);

    tilaLabel_ = new QLabel(this);
    tilaLabel_->setWordWrap(true);
    leiska->addWidget(tilaLabel_);

    QDialogButtonBox* napit = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    tuoNappi_ = napit->addButton(tr("Tuo laskut"), QDialogButtonBox::AcceptRole);
    tuoNappi_->setEnabled(false);
    peruNappi_ = napit->button(QDialogButtonBox::Cancel);
    leiska->addWidget(napit);

    connect(valitseNappi_, &QPushButton::clicked, this, &LaskuTuontiDialogi::valitseTiedosto);
    connect(pohjaNappi, &QPushButton::clicked, this, &LaskuTuontiDialogi::lataaPohja);
    connect(tuoNappi_, &QPushButton::clicked, this, &LaskuTuontiDialogi::tuo);
    connect(napit, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void LaskuTuontiDialogi::valitseTiedosto()
{
    const QString polku = QFileDialog::getOpenFileName(this, tr("Valitse CSV-tiedosto"), QString(),
                                                       tr("CSV-tiedostot (*.csv)"));
    if (polku.isEmpty())
        return;
    QFile tiedosto(polku);
    if (!tiedosto.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("Tuo laskuja"), tr("Tiedostoa %1 ei voi lukea.").arg(polku));
        return;
    }
    data_ = tiedosto.readAll();
    tiedostonimi_ = QFileInfo(polku).fileName();
    // Uusi tiedosto = uusi tuonti: vanha avain palauttaisi edellisen tiedoston tuloksen.
    // (Epävarman tuonnin jälkeen tiedostoa ei voi vaihtaa, ks. asetaKaynnissa.)
    avain_.clear();
    tiedostoLabel_->setText(tiedostonimi_);
    tarkasta();
}

void LaskuTuontiDialogi::lataaPohja()
{
    const QString polku = QFileDialog::getSaveFileName(this, tr("Tallenna malli"), tr("laskut.csv"),
                                                       tr("CSV-tiedostot (*.csv)"));
    if (polku.isEmpty())
        return;
    KpKysely* kysely = kpk("/myyntilaskut/tuo/pohja");
    connect(kysely, &KpKysely::vastaus, this, [this, polku](QVariant* vastaus) {
        QFile tiedosto(polku);
        if (!tiedosto.open(QIODevice::WriteOnly)) {
            QMessageBox::warning(this, tr("Tallenna malli"), tr("Tiedostoon %1 ei voi kirjoittaa.").arg(polku));
            return;
        }
        tiedosto.write(vastaus->toByteArray());
    });
    connect(kysely, &KpKysely::virhe, this, [this](int, const QString& selitys) {
        QMessageBox::warning(this, tr("Tallenna malli"), tr("Mallin lataus epäonnistui: %1").arg(selitys));
    });
    kysely->kysy();
}

void LaskuTuontiDialogi::tarkasta()
{
    tarkastettuOk_ = false;
    tuoNappi_->setEnabled(false);
    taulu_->setRowCount(0);
    laskuTaulu_->setRowCount(0);
    huomioLabel_->hide();
    tilaLabel_->setText(tr("Tarkastetaan..."));
    laheta(true);
}

void LaskuTuontiDialogi::tuo()
{
    if (!tarkastettuOk_)
        return;
    tuoNappi_->setEnabled(false);
    valitseNappi_->setEnabled(false);
    tilaLabel_->setText(tr("Tuodaan..."));
    laheta(false);
}

void LaskuTuontiDialogi::laheta(bool kokeilu)
{
    // Sama avain koko tämän tiedoston tuonnille: jos käyttäjä painaa uudelleen
    // verkkovirheen jälkeen, palvelin ei tallenna laskuja kahdesti.
    if (avain_.isEmpty())
        avain_ = QUuid::createUuid().toString(QUuid::WithoutBraces);

    // epavarma_ nollataan vasta, kun palvelimelta tulee varma vastaus
    asetaKaynnissa(true);
    KpKysely* kysely = kpk("/myyntilaskut/tuo", KpKysely::POST);
    kysely->lisaaAttribuutti("dryRun", kokeilu ? 1 : 0);

    QVariantMap pyynto;
    pyynto.insert("fileName", tiedostonimi_);
    pyynto.insert("csvBase64", QString::fromLatin1(data_.toBase64()));
    if (!kokeilu)
        pyynto.insert("idempotencyKey", avain_);

    connect(kysely, &KpKysely::vastaus, this, [this](QVariant* vastaus) {
        asetaVarma();
        asetaKaynnissa(false);
        naytaVastaus(vastaus->toMap());
    });
    connect(kysely, &KpKysely::virhe, this, [this, kokeilu](int, const QString& selitys, QVariant vastaus) {
        // Palvelimen koodillinen vastaus on varma: saman avaimen uusinta olisi
        // palauttanut aiemman tallennuksen, joten virhe tarkoittaa, ettei mitään tallentunut.
        if (vastaus.toMap().contains("code") || vastaus.toMap().contains("rows"))
            asetaVarma();
        asetaKaynnissa(false);
        // Virhevastauksessakin voi olla rivikohtaiset tulokset (ok=false)
        const QVariantMap kartta = vastaus.toMap();
        if (kartta.contains("rows")) {
            naytaVastaus(kartta);
        } else if (kartta.contains("missing")) {
            // Tiedostotason virhe: pakollisia sarakkeita puuttuu
            // Palvelin palauttaa sisäiset avaimet; näytetään mallin otsikot
            static const QMap<QString, QString> otsikot = {
                {"asiakas", "asiakas / ytunnus"}, {"koodi", "tuotekoodi"}, {"maara", "maara"}};
            QStringList puuttuvat;
            for (const QString& avain : kartta.value("missing").toStringList())
                puuttuvat << otsikot.value(avain, avain);
            naytaVirhe(tr("Tiedostosta puuttuu sarakkeita: %1. Lataa malli ja käytä sen otsikkoriviä.")
                       .arg(puuttuvat.join(", ")));
        } else {
            const QString viesti = kartta.contains("code") ? virheTeksti(kartta) : QString();
            if (!kokeilu && !kartta.contains("code")) {
                // Ei palvelimen vastausta (verkko, aikakatkaisu): tallentuiko vai ei, ei tiedetä.
                // Sama avain uudelleen on turvallista: palvelin ei tallenna kahdesti.
                epavarma_ = true;
                tarkastettuOk_ = true;
                tuoNappi_->setText(tr("Yritä uudelleen"));
                tuoNappi_->setEnabled(true);
                valitseNappi_->setEnabled(false);   // vain sama tiedosto samalla avaimella
                tilaLabel_->setText(tr("Yhteys katkesi tuonnin aikana (%1). Laskut ovat voineet tallentua. "
                                       "Paina \"Yritä uudelleen\": jo tallennettuja laskuja ei tallenneta toiseen kertaan.")
                                    .arg(selitys));
                return;
            }
            naytaVirhe(viesti.isEmpty() ? selitys : viesti);
        }
    });
    kysely->kysy(pyynto);
}

void LaskuTuontiDialogi::naytaVastaus(const QVariantMap &vastaus)
{
    const bool ok = vastaus.value("ok").toBool();
    const bool kokeilu = vastaus.value("dryRun").toBool();
    const QVariantList rivit = vastaus.value("rows").toList();

    // Näytetään vain sarakkeet, joissa on tietoa (palvelimen columns)
    const QMap<QString, QString> otsikot = {
        {"asiakas", tr("Asiakas")}, {"ytunnus", tr("Y-tunnus")}, {"koodi", tr("Tuotekoodi")},
        {"kpl", tr("Määrä")}, {"ahinta", tr("Yksikköhinta")}, {"pvm", tr("Päivämäärä")}};
    const bool arvot = vastaus.contains("columns");
    const QStringList sarakkeet = arvot ? vastaus.value("columns").toStringList() : QStringList("asiakas");
    QStringList otsikkorivi = {tr("Rivi"), tr("Lasku")};
    for (const QString& sarake : sarakkeet)
        otsikkorivi << otsikot.value(sarake, sarake);
    otsikkorivi << tr("Tila") << tr("Selitys");
    taulu_->clear();
    taulu_->setColumnCount(otsikkorivi.count());
    taulu_->setHorizontalHeaderLabels(otsikkorivi);
    taulu_->setRowCount(rivit.count());
    int virheita = 0;
    int varoituksia = 0;
    for (int i = 0; i < rivit.count(); ++i) {
        const QVariantMap r = rivit.at(i).toMap();
        const QString tila = r.value("status").toString();
        QString tilaTeksti;
        QColor vari;
        if (tila == QLatin1String("error")) {
            tilaTeksti = tr("Virhe");
            vari = QColor(255, 220, 220);
            ++virheita;
        } else if (tila == QLatin1String("warning")) {
            tilaTeksti = tr("Huomio");
            vari = QColor(255, 243, 205);
            ++varoituksia;
        } else {
            tilaTeksti = tr("OK");
        }
        const QVariant lasku = r.value("invoice");
        QStringList solut = {r.value("line").toString(),
                             lasku.isNull() ? QString() : lasku.toString()};
        const QVariantMap rivinArvot = r.value("values").toMap();
        for (const QString& sarake : sarakkeet)
            solut << (arvot ? rivinArvot.value(sarake) : r.value("customer")).toString();
        solut << tilaTeksti << virheTeksti(r);
        for (int s = 0; s < solut.count(); ++s) {
            QTableWidgetItem* item = new QTableWidgetItem(solut.at(s));
            if (vari.isValid())
                item->setBackground(QBrush(vari));
            taulu_->setItem(i, s, item);
        }
    }
    taulu_->resizeColumnsToContents();

    QStringList huomiot;
    const int ohitettu = vastaus.value("skippedCount").toInt();
    if (ohitettu > 0)
        huomiot << tr("Rivejä ilman määrää ohitettiin: %1").arg(ohitettu);
    const QStringList tuntemattomat = vastaus.value("unknownColumns").toStringList();
    if (!tuntemattomat.isEmpty())
        huomiot << tr("Näitä sarakkeita ei tunnistettu, eikä niitä tuoda: %1").arg(tuntemattomat.join(", "));
    if (vastaus.value("fileImportedBefore").toBool())
        huomiot << tr("Täsmälleen sama tiedosto on tuotu tähän kirjanpitoon aiemmin. "
                      "Jos tuot sen uudelleen, laskut tulevat kahteen kertaan.");
    huomioLabel_->setText(huomiot.join("\n"));
    huomioLabel_->setVisible(!huomiot.isEmpty());

    const int laskuja = vastaus.value("invoiceCount").toInt();
    valitseNappi_->setEnabled(true);
    naytaLaskut(vastaus.value("invoices").toList(), !kokeilu && ok);

    if (kokeilu) {
        tarkastettuOk_ = ok && virheita == 0;
        tuoNappi_->setEnabled(tarkastettuOk_ && laskuja > 0);
        if (tarkastettuOk_ && laskuja == 0)
            tilaLabel_->setText(tr("Tiedostossa ei ole tuotavia laskuja."));
        else if (tarkastettuOk_)
            tilaLabel_->setText(varoituksia
                ? tr("%1 laskua valmiina tuotavaksi. Tarkista keltaiset rivit ennen tuontia.").arg(laskuja)
                : tr("%1 laskua valmiina tuotavaksi.").arg(laskuja));
        else if (virheita == 0)
            tilaLabel_->setText(tr("Tiedostoa ei voi tuoda. Mitään ei ole tallennettu."));
        else
            tilaLabel_->setText(tr("Tiedostossa on %1 virheellistä riviä. Korjaa ne CSV-tiedostoon "
                                   "ja valitse tiedosto uudelleen. Mitään ei ole tallennettu.").arg(virheita));
        return;
    }

    if (ok) {
        const QVariantList luodut = vastaus.value("created").toList();
        QDate alku, loppu;
        for (const QVariant& v : luodut) {
            const QDate pvm = QDate::fromString(v.toMap().value("pvm").toString(), Qt::ISODate);
            if (!pvm.isValid()) continue;
            if (!alku.isValid() || pvm < alku) alku = pvm;
            if (!loppu.isValid() || pvm > loppu) loppu = pvm;
        }
        QMessageBox::information(this, tr("Tuo laskuja"),
                                 tr("%1 laskua tuotiin luonnoksiksi.").arg(luodut.count()));
        emit tuotu(alku, loppu);
        accept();
    } else {
        tarkastettuOk_ = false;
        tilaLabel_->setText(tr("Tuonti epäonnistui, mitään ei tallennettu. Katso virheelliset rivit."));
    }
}

QString LaskuTuontiDialogi::virheTeksti(const QVariantMap &rivi) const
{
    // Palvelimen message on vain kiinaksi tai englanniksi, joten käännetään
    // koodin perusteella; tuntematon koodi näytetään palvelimen tekstinä.
    const QString koodi = rivi.value("code").toString();
    if (koodi == QLatin1String("ok")) return QString();
    if (koodi.isEmpty()) return rivi.value("message").toString();
    static const QMap<QString, const char*> tekstit = {
        {"date_invalid", QT_TR_NOOP("Päivämäärä on virheellinen (pp.kk.vvvv).")},
        {"due_before_date", QT_TR_NOOP("Eräpäivä on ennen laskun päivämäärää.")},
        {"quantity_invalid", QT_TR_NOOP("Määrä on virheellinen.")},
        {"price_invalid", QT_TR_NOOP("Hinta on virheellinen.")},
        {"text_missing", QT_TR_NOOP("Tuotteella ei ole nimeä.")},
        {"customer_missing", QT_TR_NOOP("Asiakkaan nimi ja Y-tunnus puuttuvat.")},
        {"customer_not_found", QT_TR_NOOP("Asiakasta ei löydy. Lisää asiakas ensin.")},
        {"customer_ambiguous", QT_TR_NOOP("Samalla nimellä tai Y-tunnuksella löytyy useita asiakkaita.")},
        {"price_missing", QT_TR_NOOP("Tuotteella ei ole hintaa eikä tiedostossa ole yksikköhintaa.")},
        {"customer_mismatch", QT_TR_NOOP("Asiakkaan nimi ja Y-tunnus kuuluvat eri asiakkaille.")},
        {"product_missing", QT_TR_NOOP("Tuotekoodi puuttuu.")},
        {"product_not_found", QT_TR_NOOP("Tuotetta tällä koodilla ei löydy. Lisää tuote ensin.")},
        {"product_ambiguous", QT_TR_NOOP("Samalla koodilla on useita tuotteita.")},
        {"account_default", QT_TR_NOOP("Tuotteella ei ole tiliä, käytetään oletusmyyntitiliä.")},
        {"invoice_account_missing", QT_TR_NOOP("Laskutuksen asetuksista puuttuu tili.")},
        {"invoice_bad_vat_code", QT_TR_NOOP("Virheellinen ALV-koodi.")},
        {"invoice_bad_vat_rate", QT_TR_NOOP("Virheellinen ALV-prosentti.")},
        {"invoice_line_text_missing", QT_TR_NOOP("Laskurivin selite puuttuu.")},
        {"invoice_bad_number", QT_TR_NOOP("Virheellinen laskun numero.")},
        {"invoice_invalid", QT_TR_NOOP("Laskua ei voitu muodostaa.")},
        {"invoice_customer_missing", QT_TR_NOOP("Laskulta puuttuu asiakas.")},
        {"invoice_date_missing", QT_TR_NOOP("Laskulta puuttuu päivämäärä.")},
        {"invoice_bad_date", QT_TR_NOOP("Laskun päivämäärä on virheellinen.")},
        {"invoice_no_lines", QT_TR_NOOP("Laskulla ei ole rivejä.")},
        {"invoice_bad_discount", QT_TR_NOOP("Alennus on virheellinen.")},
        {"invoice_payment_method", QT_TR_NOOP("Maksutavalle ei ole tiliä laskutuksen asetuksissa.")},
        {"line_too_many_fields", QT_TR_NOOP("Rivillä on enemmän sarakkeita kuin otsikkorivillä. Jos erotin on pilkku, laita pilkun sisältävät luvut lainausmerkkeihin.")},
        {"import_columns_duplicate", QT_TR_NOOP("Sama sarake on tiedostossa kahdesti.")},
        {"import_key_too_long", QT_TR_NOOP("Tuonnin tunniste on liian pitkä.")},
        {"import_columns_missing", QT_TR_NOOP("Tiedostosta puuttuu pakollisia sarakkeita.")},
        {"import_file_empty", QT_TR_NOOP("Tiedostossa ei ole yhtään riviä, jolla on määrä.")},
        {"import_file_too_large", QT_TR_NOOP("Tiedosto on liian suuri (enintään 2 Mt).")},
        {"import_too_many_lines", QT_TR_NOOP("Tiedostossa on liikaa rivejä (enintään 5000).")},
        {"import_file_missing", QT_TR_NOOP("Tiedosto puuttuu.")},
        {"import_file_invalid", QT_TR_NOOP("Tiedostoa ei voi lukea CSV-tiedostona.")},
    };
    const char* teksti = tekstit.value(koodi, nullptr);
    if (!teksti) return rivi.value("message").toString();
    QString tulos = tr(teksti);
    if (koodi == QLatin1String("invoice_account_missing") && rivi.contains("setting"))
        tulos += QString(" (%1)").arg(rivi.value("setting").toString());
    if (koodi == QLatin1String("import_columns_duplicate") && rivi.contains("duplicate"))
        tulos += QString(" (%1)").arg(rivi.value("duplicate").toStringList().join(", "));
    return tulos;
}

void LaskuTuontiDialogi::naytaLaskut(const QVariantList &laskut, bool tallennettu)
{
    const QLocale lokaali;
    auto euro = [&lokaali](const QVariant& v) { return lokaali.toString(v.toDouble(), 'f', 2) + " €"; };
    auto pvm = [](const QVariant& v) {
        const QDate d = QDate::fromString(v.toString(), Qt::ISODate);
        return d.isValid() ? d.toString("dd.MM.yyyy") : v.toString();
    };
    double netto = 0, alv = 0, yhteensa = 0;
    laskuTaulu_->setRowCount(laskut.count() + (laskut.isEmpty() ? 0 : 1));
    for (int i = 0; i < laskut.count(); ++i) {
        const QVariantMap l = laskut.at(i).toMap();
        netto += l.value("net").toDouble();
        alv += l.value("vat").toDouble();
        yhteensa += l.value("total").toDouble();
        const QStringList solut = {l.value("invoice").toString(), l.value("customer").toString(),
                                   pvm(l.value("pvm")), pvm(l.value("erapvm")),
                                   euro(l.value("net")), euro(l.value("vat")), euro(l.value("total"))};
        for (int s = 0; s < solut.count(); ++s) {
            QTableWidgetItem* item = new QTableWidgetItem(solut.at(s));
            if (s >= 4) item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            laskuTaulu_->setItem(i, s, item);
        }
    }
    if (!laskut.isEmpty()) {
        const int r = laskut.count();
        const QStringList solut = {QString(), tallennettu ? tr("Tuotu %1 laskua").arg(laskut.count())
                                               : tr("%1 laskua, ei tallennettu").arg(laskut.count()), QString(), QString(),
                                   euro(netto), euro(alv), euro(yhteensa)};
        for (int s = 0; s < solut.count(); ++s) {
            QTableWidgetItem* item = new QTableWidgetItem(solut.at(s));
            QFont f = item->font(); f.setBold(true); item->setFont(f);
            if (s >= 4) item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            laskuTaulu_->setItem(r, s, item);
        }
    }
    laskuTaulu_->resizeColumnsToContents();
}

void LaskuTuontiDialogi::asetaKaynnissa(bool kaynnissa)
{
    kaynnissa_ = kaynnissa;
    valitseNappi_->setEnabled(!kaynnissa && !epavarma_);
    if (peruNappi_) peruNappi_->setEnabled(!kaynnissa);
    if (kaynnissa) tuoNappi_->setEnabled(false);
}

void LaskuTuontiDialogi::asetaVarma()
{
    epavarma_ = false;
    tuoNappi_->setText(tr("Tuo laskut"));
}

void LaskuTuontiDialogi::reject()
{
    if (epavarma_ && !kaynnissa_) {
        if (QMessageBox::question(this, tr("Tuo laskuja"),
                tr("Tuonnin tulos on epävarma: laskut ovat voineet tallentua. Jos suljet nyt, "
                   "tarkista luonnokset ennen kuin tuot tiedoston uudelleen. Suljetaanko?"))
                != QMessageBox::Yes)
            return;
        emit tuotu(QDate(), QDate());   // päivitä lista, jotta mahdolliset luonnokset näkyvät
        QDialog::reject();
        return;
    }
    // Tuonti voi tallentua palvelimella, vaikka ikkuna suljettaisiin:
    // odotetaan vastausta, jotta tulos näytetään ja lista päivitetään.
    if (kaynnissa_)
        return;
    QDialog::reject();
}

void LaskuTuontiDialogi::naytaVirhe(const QString &selitys)
{
    valitseNappi_->setEnabled(true);
    tuoNappi_->setEnabled(false);
    tarkastettuOk_ = false;
    tilaLabel_->setText(tr("Palvelinvirhe, mitään ei tallennettu: %1").arg(selitys));
}
