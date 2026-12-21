#include "varastonmuutos.h"

#include "db/kirjanpito.h"
#include "db/tilikausimodel.h"
#include "db/tositetyyppimodel.h"
#include "model/tosite.h"
#include "model/tositevienti.h"
#include "model/tositeviennit.h"
#include "model/euro.h"

#include <QScreen>
#include <QTableWidget>
#include <QHeaderView>
#include <QDoubleSpinBox>
#include <QDialogButtonBox>
#include <QVBoxLayout>
#include <QLabel>
#include <QGroupBox>
#include <QPushButton>
#include <QMessageBox>
#include <QFileDialog>
#include <QDir>
#include "raportti/raportinkirjoittaja.h"
#include <QFile>
#include <QPageSize>
#include <QTextDocument>
#include <QDesktopServices>
#include <QUrl>
#include <QTranslator>
#include <QCoreApplication>
#include <QApplication>
#include <QHBoxLayout>
#include "kieli/kielet.h"
#include "kieli/kielicombo.h"

namespace {
enum Sarake { TILI, EDELLINEN, KIRJANPITO, INVENTAARIO, MUUTOS };
const char* TOSITEAVAIN = "varastonmuutos";
}

Varastonmuutos::Varastonmuutos(const Tilikausi &kausi, QWidget *parent)
    : QDialog(parent), kausi_(kausi)
{
    setWindowTitle(tr("Varastojen muutos %1").arg(kausi.kausivaliTekstina()) + QStringLiteral(" – ") + kp()->asetukset()->nimi());
    setAttribute(Qt::WA_DeleteOnClose);
    resize(1120, 460);

    info_ = new QLabel(this);
    info_->setWordWrap(true);
    info_->setTextFormat(Qt::RichText);

    taulu_ = new QTableWidget(0, 5, this);
    taulu_->setHorizontalHeaderLabels({ tr("Tili"), tr("Edellinen tilikausi"), tr("Kirjanpidossa"),
                                        tr("Inventaario"), tr("Muutos") });
    taulu_->horizontalHeader()->setSectionResizeMode(TILI, QHeaderView::Stretch);
    taulu_->verticalHeader()->hide();
    taulu_->setSelectionMode(QAbstractItemView::NoSelection);
    taulu_->setEditTriggers(QAbstractItemView::NoEditTriggers);

    napit_ = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    napit_->button(QDialogButtonBox::Ok)->setText(tr("Kirjaa varastojen muutos"));
    napit_->button(QDialogButtonBox::Ok)->setEnabled(false);
    connect(napit_, &QDialogButtonBox::accepted, this, &Varastonmuutos::kirjaa);
    connect(napit_, &QDialogButtonBox::rejected, this, &QDialog::reject);

    QPushButton* laske = napit_->addButton(tr("Laske erotus"), QDialogButtonBox::ActionRole);
    connect(laske, &QPushButton::clicked, this, &Varastonmuutos::laskeErotus);
    QPushButton* pdf = napit_->addButton(tr("Tallenna PDF..."), QDialogButtonBox::ActionRole);
    connect(pdf, &QPushButton::clicked, this, &Varastonmuutos::tallennaPdf);
    // PDF:n kieli valitaan erikseen, oletuksena käyttöliittymän kieli
    kieliCombo_ = new KieliCombo(this);
    kieliCombo_->setAffectUi(false);
    kieliCombo_->valitse(Kielet::normalizeLang2(Kielet::instanssi()->nykyinen()));

    erotus_ = new QLabel(this);
    erotus_->setWordWrap(true);
    erotus_->setTextFormat(Qt::RichText);

    // Suomen inventointi- ja arvostussäännöt (käyttöliittymän kielellä)
    QGroupBox* saannot = new QGroupBox(tr("Inventoinnin säännöt (Suomi)"), this);
    QLabel* saannotTeksti = new QLabel(saannot);
    saannotTeksti->setWordWrap(true);
    saannotTeksti->setTextFormat(Qt::RichText);
    QStringList kohdat = {
        tr("Inventoi varasto tilikauden viimeisenä päivänä tai mahdollisimman lähellä sitä: laske määrät ja hinnoittele ne."),
        tr("Arvosta hankintamenoon (ilman arvonlisäveroa) tai sitä alempaan todennäköiseen luovutushintaan tai jälleenhankintahintaan (alimman arvon periaate, KPL 5:6 § ja EVL 14 §)."),
        tr("Verotuksessa hankintameno määritetään FIFO-periaatteella (ensin hankitut katsotaan myydyiksi ensin), ellei todellista hankintamenoa yksilöidä; keskihinta- ja LIFO-menetelmä eivät ole verotuksessa sallittuja (EVL 14 § 2 mom.)."),
        tr("Mukaan: kaikki yrityksen omistamat tavarat, myös matkalla olevat. Ei mukaan: jo myydyt mutta vielä varastossa olevat eikä toisten omistamat tavarat (esim. konsignaatio)."),
        tr("Vanhentuneet, rikkoutuneet tai epäkurantit tavarat arvostetaan alempaan arvoon."),
        tr("Säilytä inventaariolista ja laskelmat tase-erittelyn liitteenä vähintään 10 vuotta (KPL 2:10 §)."),
        tr("Ohje on yleisluontoinen. Epäselvissä tapauksissa kysy tilitoimistolta.") };
    for( QString& k : kohdat) k = k.toHtmlEscaped();
    saannotTeksti->setText(QStringLiteral("<ul style=\"margin-left:-20px\"><li>") + kohdat.join(QStringLiteral("</li><li>")) + QStringLiteral("</li></ul>"));
    QVBoxLayout* saannotLeiska = new QVBoxLayout(saannot);
    saannotLeiska->addWidget(saannotTeksti);

    QVBoxLayout* l = new QVBoxLayout(this);
    l->addWidget(info_);
    l->addWidget(taulu_);
    l->addWidget(erotus_);
    l->addWidget(saannot);
    QHBoxLayout* kieliRivi = new QHBoxLayout;
    kieliRivi->addStretch();
    kieliRivi->addWidget(new QLabel(tr("PDF:n kieli"), this));
    kieliRivi->addWidget(kieliCombo_);
    l->addLayout(kieliRivi);
    l->addWidget(napit_);

    // Lukittuun tilikauteen ei kirjata; tilikauden avaaminen (lukituksen
    // poisto) sallii muutoksen taas automaattisesti. Saldot haetaan silti,
    // jotta luettelon voi katsoa ja tallentaa PDF:ksi.
    if( kp()->tilitpaatetty() >= kausi_.paattyy())
        lukitus_ = tr("Tilikausi on lukittu. Varastoja ei voi enää muuttaa.");
    else if( kausi_.paattyy().year() < QDate::currentDate().year() - 2)
        lukitus_ = tr("Vain kolmen viimeisen vuoden varastoja voi muuttaa");

    // Tilikauden aiempi varastonmuutostosite ladataan, jotta muutos tehdään
    // siihen eikä uutta tositetta synny
    odotetaan_ = 3;
    tositeId_ = kausi_.luku(TOSITEAVAIN);
    if( tositeId_)
        lataaTosite(tositeId_);
    else
        etsiIrrallinen();
    haeSaldot();
}

void Varastonmuutos::lataaTosite(int id)
{
    tositeId_ = id;
    tosite_ = new Tosite(this);
    connect(tosite_, &Tosite::ladattu, this, &Varastonmuutos::tositeLadattu);
    connect(tosite_, &Tosite::latausvirhe, this, [this](int) {
        // Tosite on poistettu muualla: aloitetaan uudella
        tositeId_ = 0;
        tosite_->deleteLater();
        tosite_ = nullptr;
        if( ++saapuneet_ == odotetaan_) taytaTaulukko();
    });
    tosite_->lataa(id);
}

void Varastonmuutos::etsiIrrallinen()
{
    // Jos tosite tallentui, mutta tunnisteen kirjoitus tilikaudelle keskeytyi,
    // tilikauden lopussa on varastonmuutostosite ilman viittausta. Se otetaan
    // käyttöön, jotta toista tositetta ei synny (otsikko millä tahansa kielellä).
    KpKysely* kysely = kpk(QStringLiteral("/tositteet"));
    if( !kysely) { ++saapuneet_; return; }
    kysely->lisaaAttribuutti("alkupvm", kausi_.paattyy());
    kysely->lisaaAttribuutti("loppupvm", kausi_.paattyy());
    connect(kysely, &KpKysely::vastaus, this, [this](QVariant* data) {
        QStringList otsikot;
        for( const QString& kieli : {"fi", "sv", "en", "es", "et", "fa", "ru", "th", "tr", "vi", "zh"})
            otsikot << kaanna(kieli, QT_TR_NOOP("Varastojen muutos %1")).arg(kausi_.kausivaliTekstina());
        for( const QVariant& rivi : data->toList()) {
            const QVariantMap map = rivi.toMap();
            // Vanhat versiot tallensivat tyypillä MUU
            const int tyyppi = map.value("tyyppi").toInt();
            if( (tyyppi == TositeTyyppi::MUU || tyyppi == TositeTyyppi::VARASTONMUUTOS) &&
                map.value("tila").toInt() >= Tosite::KIRJANPIDOSSA &&
                otsikot.contains(map.value("otsikko").toString())) {
                const int id = map.value("id").toInt();
                qWarning() << "Varastonmuutos: otetaan käyttöön irrallinen tosite" << id;
                tallennaTunniste(id);
                lataaTosite(id);
                return;
            }
        }
        if( ++saapuneet_ == odotetaan_) taytaTaulukko();
    });
    connect(kysely, &KpKysely::virhe, this, [this](int, const QString&) {
        if( ++saapuneet_ == odotetaan_) taytaTaulukko();
    });
    kysely->kysy();
}

void Varastonmuutos::tallennaTunniste(int id)
{
    Tilikausi kausi = kp()->tilikaudet()->tilikausiPaivalle(kausi_.paattyy());
    if( kausi.luku(TOSITEAVAIN) != id) {
        // Palvelin yhdistää avaimet vanhaan jsoniin, joten pois jätetty avain
        // jäisi voimaan: poistettu tosite merkitään nollalla
        kausi.set(TOSITEAVAIN, id);
        kausi.tallenna(kausi.alkaa());
    }
}

int Varastonmuutos::muutostili(int varastotili)
{
    // Yritystilikartta: vaihto-omaisuustili -> tuloslaskelman varastonmuutos.
    // Sama jako kuin vuosi-ilmoituksen (6B) kentissä: 150x->411, 151x->412,
    // 152x->413, 153x->414, 154x->417; muutostilit 4400-4420 -> 359,
    // 3600/3610 tuottoina.
    switch (varastotili) {
    case 1501: return 4400;    // Aineet ja tarvikkeet
    case 1511: return 3610;    // Keskeneräiset tuotteet
    case 1521: return 3600;    // Valmiit tuotteet
    case 1531:
    case 1533: return 4410;    // Tavarat
    case 1541:
    case 1543:
    case 1549: return 4420;    // Muu vaihto-omaisuus
    default: return 0;
    }
}

QList<int> Varastonmuutos::varastotilit()
{
    QList<int> lista;
    for( int t : {1501, 1511, 1521, 1531, 1533, 1541, 1543, 1549}) {
        if( kp()->tilit()->tili(t) && kp()->tilit()->tili(muutostili(t)))
            lista << t;
    }
    return lista;
}

void Varastonmuutos::haeSaldot()
{
    for( bool alku : {true, false}) {
        KpKysely* kysely = kpk(QStringLiteral("/saldot"));
        if( !kysely) return;
        kysely->lisaaAttribuutti("pvm", alku ? kausi_.alkaa().addDays(-1) : kausi_.paattyy());
        connect(kysely, &KpKysely::vastaus, this, [this, alku](QVariant* data) { saldotSaapuu(data, alku); });
        connect(kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys) {
            info_->setText(tr("Saldojen hakeminen epäonnistui: %1 %2").arg(koodi).arg(selitys));
        });
        kysely->kysy();
    }
}

void Varastonmuutos::saldotSaapuu(QVariant *data, bool alku)
{
    (alku ? alkuSaldot_ : loppuSaldot_) = data->toMap();
    if( ++saapuneet_ == odotetaan_)
        taytaTaulukko();
}

void Varastonmuutos::tositeLadattu()
{
    olemassa_.clear();
    if( tosite_->data(Tosite::TILA).toInt() < Tosite::KIRJANPIDOSSA) {
        // Poistettu tai luonnos: ei pohjaksi, kirjataan uusi tosite
        tositeId_ = 0;
        tosite_->deleteLater();
        tosite_ = nullptr;
        if( ++saapuneet_ == odotetaan_) taytaTaulukko();
        return;
    }
    for( const TositeVienti& v : tosite_->viennit()->viennit()) {
        olemassa_[v.tili()] += v.debetEuro().cents() - v.kreditEuro().cents();
    }
    if( ++saapuneet_ == odotetaan_)
        taytaTaulukko();
}

void Varastonmuutos::taytaTaulukko()
{
    const QList<int> tilit = varastotilit();
    taulu_->setRowCount(tilit.count());
    qlonglong edellinenYhteensa = 0;
    for( int r = 0; r < tilit.count(); r++) {
        const int t = tilit.at(r);
        Tili* tili = kp()->tilit()->tili(t);
        const Euro alku(alkuSaldot_.value(QString::number(t)).toString());
        const Euro loppu(loppuSaldot_.value(QString::number(t)).toString());
        // Kirjanpidon saldo ilman tämän tilikauden varastonmuutostositetta:
        // muutos lasketaan aina tätä vasten, joten tositetta muokattaessa
        // aiempaa kirjausta ei lasketa kahdesti
        const qlonglong perus = loppu.cents() - olemassa_.value(t);
        edellinenYhteensa += alku.cents();

        // Tili ja sen kiinteä varastonmuutostili näkyviin (vakiotilikartta, käyttöliittymän kielellä)
        Tili* vastatili = kp()->tilit()->tili(muutostili(t));
        auto* nimi = new QTableWidgetItem(tili->nimiNumero());
        nimi->setToolTip(tr("Muutos kirjataan tilille %1").arg(vastatili->nimiNumero()));
        nimi->setText(tili->nimiNumero() + QStringLiteral("\n→ ") + vastatili->nimiNumero());
        nimi->setData(Qt::UserRole, t);
        taulu_->setItem(r, TILI, nimi);
        auto* a = new QTableWidgetItem(alku.display());
        a->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        QFont lihava = a->font();
        lihava.setBold(true);
        a->setFont(lihava);
        a->setData(Qt::UserRole, alku.cents());
        taulu_->setItem(r, EDELLINEN, a);
        auto* k = new QTableWidgetItem(Euro(perus).display());
        k->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        k->setData(Qt::UserRole, perus);
        taulu_->setItem(r, KIRJANPITO, k);

        auto* inv = new QDoubleSpinBox(taulu_);
        inv->setRange(-1e10, 1e10);
        inv->setDecimals(2);
        inv->setSuffix(QStringLiteral(" €"));
        inv->setValue(loppu.cents() / 100.0);    // nykyinen arvo, aiempi kirjaus mukana
        inv->setReadOnly(!lukitus_.isEmpty());
        connect(inv, &QDoubleSpinBox::valueChanged, this, &Varastonmuutos::paivitaMuutokset);
        taulu_->setCellWidget(r, INVENTAARIO, inv);

        auto* m = new QTableWidgetItem;
        m->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        taulu_->setItem(r, MUUTOS, m);
    }

    taulu_->resizeRowsToContents();
    // Kaikki rivit näkyviin ilman vierityspalkkia; ikkuna kasvaa sisällön mukaan
    {
        int korkeus = taulu_->horizontalHeader()->height() + 2 * taulu_->frameWidth();
        for( int r = 0; r < taulu_->rowCount(); r++)
            korkeus += taulu_->rowHeight(r);
        taulu_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        taulu_->setMinimumHeight(korkeus);
        taulu_->setMaximumHeight(korkeus);
        // Leveä ikkuna (tilit ja säännöt näkyvät kokonaan), korkeus sisällön mukaan,
        // kuitenkin näytön käytettävissä olevan alueen sisällä
        const QRect alue = screen() ? screen()->availableGeometry() : QRect(0, 0, 1280, 720);
        const int leveys = qMin(1120, alue.width() * 9 / 10);
        resize(leveys, qMin(heightForWidth(leveys) > 0 ? heightForWidth(leveys) : sizeHint().height(),
                             alue.height() * 9 / 10));
        move(alue.center() - rect().center());
    }

    // Edellisen tilikauden varasto näkyvästi: inventaarion tärkein vertailukohta
    QString teksti = QStringLiteral("<p><b>") +
            tr("Edellisen tilikauden päättyessä (%1) varasto oli yhteensä %2.")
                .arg(kausi_.alkaa().addDays(-1).toString("dd.MM.yyyy"), Euro(edellinenYhteensa).display()) +
            QStringLiteral("</b></p><p>") +
            tr("Syötä inventaarion mukainen varaston arvo tilikauden lopussa. "
               "Erotus kirjanpidon saldoon kirjataan %1 tasetilin ja "
               "varastojen muutos -tilin välille.").arg(kausi_.paattyy().toString("dd.MM.yyyy")) +
            QStringLiteral("</p>");
    if( tositeId_)
        teksti += QStringLiteral("<p>") + tr("Tilikaudelle on jo kirjattu varastojen muutos. Muutokset tallennetaan samaan tositteeseen.") + QStringLiteral("</p>");
    if( tilit.isEmpty())
        teksti = tr("Tilikartassa ei ole vaihto-omaisuustilejä, joille olisi varastojen muutos -tili.");
    if( !lukitus_.isEmpty())
        teksti = QStringLiteral("<p><b>%1</b></p>").arg(lukitus_.toHtmlEscaped()) + teksti;
    info_->setText(teksti);
    paivitaMuutokset();

    // Vuoden raporttien vienti: luettelo suoraan tiedostoon ilman dialogia
    if( !pdfPolku_.isEmpty()) {
        kirjoitaPdf(pdfPolku_, pdfKieli_);
        emit pdfValmis(pdfPolku_);
        deleteLater();
    }
}

void Varastonmuutos::vieListaPdf(const QString &polku, const QString &kieli)
{
    pdfPolku_ = polku;
    pdfKieli_ = kieli;
}

void Varastonmuutos::paivitaMuutokset()
{
    bool eroaa = false;
    for( int r = 0; r < taulu_->rowCount(); r++) {
        auto* inv = qobject_cast<QDoubleSpinBox*>(taulu_->cellWidget(r, INVENTAARIO));
        const int t = taulu_->item(r, TILI)->data(Qt::UserRole).toInt();
        const qlonglong perus = taulu_->item(r, KIRJANPITO)->data(Qt::UserRole).toLongLong();
        const qlonglong muutos = qRound64(inv->value() * 100) - perus;
        // Teksti näytetään vasta "Laske erotus" -painikkeella; muutos tyhjentää vanhan tuloksen
        taulu_->item(r, MUUTOS)->setText(QString());
        taulu_->item(r, MUUTOS)->setData(Qt::UserRole, muutos);
        // Tallennettavaa, jos poikkeaa tositteen nykyisestä kirjauksesta
        eroaa = eroaa || muutos != olemassa_.value(t);
    }
    napit_->button(QDialogButtonBox::Ok)->setEnabled(eroaa && lukitus_.isEmpty());
    if( erotus_) erotus_->clear();
}

void Varastonmuutos::laskeErotus()
{
    paivitaMuutokset();
    // Erotus tileittäin Muutos-sarakkeeseen, alle vain yhteissumma
    qlonglong yhteensa = 0;
    for( int r = 0; r < taulu_->rowCount(); r++) {
        const qlonglong muutos = taulu_->item(r, MUUTOS)->data(Qt::UserRole).toLongLong();
        yhteensa += muutos;
        taulu_->item(r, MUUTOS)->setText((muutos > 0 ? QStringLiteral("+") : QString()) + Euro(muutos).display());
    }
    erotus_->setText(QStringLiteral("<b>") +
             tr("Erotus yhteensä: %1").arg((yhteensa > 0 ? QStringLiteral("+") : QString()) + Euro(yhteensa).display()) +
             QStringLiteral("</b>"));
}

void Varastonmuutos::tallennaPdf()
{
    // Inventaarioluettelo tilinpäätösaineistoon, kielenä raportin kieli
    paivitaMuutokset();
    const QString kieli = kieliCombo_->kieli();
    const QString polku = QFileDialog::getSaveFileName(this, tr("Tallenna PDF..."),
            QDir::home().filePath(kaanna(kieli, QT_TR_NOOP("Inventaario %1.pdf")).arg(kausi_.paattyy().toString("yyyy-MM-dd"))),
            QStringLiteral("PDF (*.pdf)"));
    if( polku.isEmpty()) return;
    kirjoitaPdf(polku, kieli);
    QDesktopServices::openUrl(QUrl::fromLocalFile(polku));
}

QString Varastonmuutos::kaanna(const QString &kieli, const char *teksti, const char *konteksti)
{
    // Raportin kieli on käyttöliittymän kielestä erillinen (kuten muissa raporteissa)
    static QMap<QString, QTranslator*> kaantajat;
    const QString koodi = Kielet::normalizeLang2(kieli);
    if( koodi.isEmpty() || koodi == QStringLiteral("fi")) return QString::fromUtf8(teksti);
    if( !kaantajat.contains(koodi)) {
        QTranslator* kaantaja = new QTranslator(qApp);
        const QString tiedosto = koodi == QStringLiteral("zh") ? QStringLiteral("kitsas_zh_CN.qm")
                                                               : QStringLiteral("kitsas_%1.qm").arg(koodi);
        if( !kaantaja->load(tiedosto, QCoreApplication::applicationDirPath() + QStringLiteral("/tr")) &&
            !kaantaja->load(tiedosto, QStringLiteral(":/tr/"))) {
            delete kaantaja;
            kaantaja = nullptr;
        }
        kaantajat.insert(koodi, kaantaja);
    }
    QTranslator* kaantaja = kaantajat.value(koodi);
    const QString tulos = kaantaja ? kaantaja->translate(konteksti, teksti) : QString();
    return tulos.isEmpty() ? QString::fromUtf8(teksti) : tulos;
}

void Varastonmuutos::kirjoitaPdf(const QString &polku, const QString &kieli)
{
    // Sama raporttipohja kuin muissa raporteissa (ylätunniste: nimi, Y-tunnus,
    // otsikko, kausi, sivunumero), kielenä valittu raportin kieli
    const QString koodi = Kielet::normalizeLang2(kieli);
    auto k = [&koodi](const char* teksti) { return kaanna(koodi, teksti); };
    auto nimike = [&k](int tili) -> QString {
        switch (tili / 10) {
        case 150: return k(QT_TR_NOOP("Aineet ja tarvikkeet"));
        case 151: return k(QT_TR_NOOP("Keskeneräiset tuotteet"));
        case 152: return k(QT_TR_NOOP("Valmiit tuotteet"));
        case 153: return k(QT_TR_NOOP("Tavarat"));
        default:  return k(QT_TR_NOOP("Muu vaihto-omaisuus"));
        }
    };

    RaportinKirjoittaja rk;
    rk.asetaKieli(koodi);
    rk.asetaOtsikko(k(QT_TR_NOOP("Inventaario %1")).arg(kausi_.paattyy().toString("dd.MM.yyyy")));
    rk.asetaKausiteksti(kausi_.kausivaliTekstina());
    rk.lisaaVenyvaSarake(60);
    rk.lisaaVenyvaSarake(100);
    rk.lisaaEurosarake();
    rk.lisaaEurosarake();

    RaporttiRivi otsake;
    otsake.lisaa(k(QT_TR_NOOP("Erä")));
    otsake.lisaa(k(QT_TR_NOOP("Tili")));
    otsake.lisaa(k(QT_TR_NOOP("Varasto %1")).arg(kausi_.alkaa().addDays(-1).toString("dd.MM.yyyy")), 1, true);
    otsake.lisaa(k(QT_TR_NOOP("Varasto %1")).arg(kausi_.paattyy().toString("dd.MM.yyyy")), 1, true);
    rk.lisaaOtsake(otsake);

    Euro edellinen, inventaario;
    for( int r = 0; r < taulu_->rowCount(); r++) {
        auto* inv = qobject_cast<QDoubleSpinBox*>(taulu_->cellWidget(r, INVENTAARIO));
        const Euro i(qRound64(inv->value() * 100));
        const Euro e(taulu_->item(r, EDELLINEN)->data(Qt::UserRole).toLongLong());
        edellinen += e;
        inventaario += i;
        const int tili = taulu_->item(r, TILI)->data(Qt::UserRole).toInt();
        RaporttiRivi rivi;
        rivi.lisaa(nimike(tili));
        rivi.lisaa(kp()->tilit()->tili(tili)->nimiNumero(koodi));
        rivi.lisaa(e, true);
        rivi.lisaa(i, true);
        rk.lisaaRivi(rivi);
    }
    RaporttiRivi summa;
    summa.lisaa(k(QT_TR_NOOP("Yhteensä")), 2);
    summa.lisaa(edellinen, true);
    summa.lisaa(inventaario, true);
    summa.lihavoi();
    summa.viivaYlle();
    rk.lisaaRivi(summa);

    rk.lisaaRivi();
    RaporttiRivi muutos;
    muutos.lisaa(k(QT_TR_NOOP("Varastojen muutos: %1 − %2 = %3"))
                 .arg(inventaario.display(), edellinen.display(), (inventaario - edellinen).display()), 4);
    muutos.lihavoi();
    rk.lisaaRivi(muutos);

    QFile tiedosto(polku);
    if( tiedosto.open(QIODevice::WriteOnly))
        tiedosto.write(rk.pdf(false, true));
}

void Varastonmuutos::kirjaa()
{
    if( !lukitus_.isEmpty() || kp()->tilitpaatetty() >= kausi_.paattyy()) {
        QMessageBox::warning(this, windowTitle(), tr("Tilikausi on lukittu. Varastoja ei voi enää muuttaa."));
        return;
    }

    QList<TositeVienti> viennit;
    for( int r = 0; r < taulu_->rowCount(); r++) {
        const qlonglong muutos = taulu_->item(r, MUUTOS)->data(Qt::UserRole).toLongLong();
        if( !muutos) continue;
        const int varasto = taulu_->item(r, TILI)->data(Qt::UserRole).toInt();
        const QString selite = tr("Varaston muutos %1").arg(kp()->tilit()->tili(varasto)->nimiNumero());

        TositeVienti tase;
        tase.setPvm(kausi_.paattyy());
        tase.setTili(varasto);
        tase.setSelite(selite);
        TositeVienti tulos;
        tulos.setPvm(kausi_.paattyy());
        tulos.setTili(muutostili(varasto));
        tulos.setSelite(selite);
        // Varaston lisäys: debet varasto, kredit muutostili
        if( muutos > 0) {
            tase.setDebet(Euro(muutos));
            tulos.setKredit(Euro(muutos));
        } else {
            tase.setKredit(Euro(-muutos));
            tulos.setDebet(Euro(-muutos));
        }
        viennit << tase << tulos;
    }

    // Kaikki muutokset nollia: olemassa oleva tosite poistetaan
    if( viennit.isEmpty()) {
        if( !tositeId_) { accept(); return; }
        KpKysely* poisto = kpk(QString("/tositteet/%1").arg(tositeId_), KpKysely::DELETE);
        connect(poisto, &KpKysely::vastaus, this, [this](QVariant*) { tallennettu(0); });
        connect(poisto, &KpKysely::virhe, this, [this](int koodi, const QString& selitys) {
            QMessageBox::critical(this, windowTitle(), tr("Kirjaus epäonnistui (%1)").arg(QString("%1 %2").arg(koodi).arg(selitys)));
        });
        poisto->kysy();
        return;
    }

    Tosite* tosite = tosite_;
    if( !tosite) {
        tosite = new Tosite(this);
        tosite->asetaSarja(kp()->tositeTyypit()->sarja(TositeTyyppi::VARASTONMUUTOS));
    }
    // Oma tyyppi: palvelin sallii tämän tilinpäätöstositteen lukitulle päivälle
    tosite->asetaTyyppi(TositeTyyppi::VARASTONMUUTOS);
    tosite->asetaPvm(kausi_.paattyy());
    tosite->asetaOtsikko(tr("Varastojen muutos %1").arg(kausi_.kausivaliTekstina()));
    tosite->viennit()->asetaViennit(viennit);

    connect(tosite, &Tosite::talletettu, this, [this](int id) { tallennettu(id); });
    connect(tosite, &Tosite::tallennusvirhe, this, [this](int koodi) {
        QMessageBox::critical(this, windowTitle(), tr("Kirjaus epäonnistui (%1)").arg(koodi));
    });
    tosite->tallenna();
}

void Varastonmuutos::tallennettu(int id)
{
    // Tositteen tunniste tilikauden tietoihin, jotta seuraava muutos
    // tehdään samaan tositteeseen (0 = poistettu)
    tallennaTunniste(id);
    emit kirjattu();
    accept();
}
