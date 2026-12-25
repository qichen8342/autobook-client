  #include "veromaaritys.h"
#include "kieli/kielet.h"
#include "ui_veromaaritys.h"

#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"
#include "pilvi/avattupilvi.h"

#include "alv/verovarmennetila.h"
#include "alv/alvkausimuutos.h"
#include <QMessageBox>
#include "alv/varmennedialog.h"

#include <QTimer>
#include <QMessageBox>

#include <QRegularExpressionValidator>

#include "ui_maksuperusteinen.h"
#include <QDateEdit>
#include <memory>
#include "db/asetusmodel.h"

#include "alv/alvilmoitustenmodel.h"
#include "alv/alvkaudet.h"

#include "kitupiikkiikkuna.h"
#include "maaritys/maarityssivu.h"
#include "laskutus/laskusivu.h"
#include "tools/kpdateedit.h"
#include "db/tilimodel.h"
#include "db/tilikausimodel.h"
#include "model/euro.h"
#include <QGroupBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QSpinBox>
#include <QComboBox>
#include <QSet>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include "validator/ibanvalidator.h"
#include "db/kpkysely.h"
#include "tools/tilicombo.h"

namespace {
// Verohallinnon saajatili: tyhjä tai suomalainen IBAN (FI + 16 numeroa, välilyönnit
// sallittu) tarkistussummineen. Keskeneräinen kirjoitus = Intermediate (ei tallennu).
class SuomiIbanValidator : public QValidator {
public:
    using QValidator::QValidator;
    State validate(QString& syote, int&) const override {
        const QString puhdas = QString(syote).remove(QLatin1Char(' ')).toUpper();
        if( puhdas.isEmpty() )
            return Acceptable;
        static const QRegularExpression osittainen(QStringLiteral("^F?$|^FI\\d{0,16}$"));
        if( !osittainen.match(puhdas).hasMatch() )
            return Invalid;
        if( puhdas.length() < 18 )
            return Intermediate;
        return IbanValidator::kelpaako(puhdas) ? Acceptable : Intermediate;
    }
};
}

VeroMaaritys::VeroMaaritys() :
    ui{new Ui::VeroMaaritys},
    // Sama olio jota myös AlvIlmoitusDialog / EuMyyntiYhteenvetoDialogi
    // käyttävät varmenteen kelpoisuuden tarkastukseen (ks.
    // AlvIlmoitustenModel::varmenneTila()). Jos tälle sivulle luotaisiin oma
    // erillinen VeroVarmenneTila, sen päivitys ei koskaan näkyisi noissa
    // ilmoitusdialogeissa, ja ne jäisivät näyttämään vanhentunutta "varmenne
    // ei käytössä" -tilaa vaikka tämä sivu juuri hakikin tuoreen "OK"-tilan.
    tila(kp()->alvIlmoitukset()->varmenneTila())
{
    ui->setupUi(this);

    connect( ui->uusiVarmenneNappi, &QPushButton::clicked, this, &VeroMaaritys::lisaaVarmenne);
    connect( ui->poistaVarmenneNappi, &QPushButton::clicked, this, &VeroMaaritys::poistaVarmenne);
    connect( tila, &VeroVarmenneTila::paivitetty, this, &VeroMaaritys::tilaPaivitetty);

    connect( ui->maksuALVNappi, &QPushButton::clicked, this, &VeroMaaritys::maksuAlv);
    // AlvMaksutilinKautta hallitaan taustalla (päätös 2026-12-13): kytkin
    // piilossa, eikä tämä sivu lue tai kirjoita asetusta (ei Asetus-ominaisuutta)
    ui->maksutili->hide();
    // Maksuperusteinen alv vain pilvikirjanpidoille (päätös 2026-12-13): pilvi
    // hoitaa täydennykset. Paikallisessa kirjanpidossa kytkin piilotetaan;
    // olemassa olevat asetukset toimivat edelleen.
    // Päätös 2026-12-22: kytkin piilotetaan kaikilta (myös pilvi), jotta sitä ei
    // oteta käyttöön vahingossa; yhdelläkään kirjanpidolla se ei ole käytössä.
    ui->formLayout_3->setRowVisible(ui->label_6, false);
    connect( ui->ohitaLukkoCheck, &QCheckBox::clicked, this, &VeroMaaritys::alvLukkoPurku);

    ui->kausiCombo->addItem(tr("Kuukausi"),1);
    ui->kausiCombo->addItem(tr("Neljännesvuosi"),3);
    ui->kausiCombo->addItem(tr("Vuosi"), 12);

    connect( ui->kausiCombo, &QComboBox::currentTextChanged, this, &VeroMaaritys::ilmoitaMuokattu);
    connect( ui->kausiCombo, &QComboBox::currentTextChanged, this, &VeroMaaritys::paivitaOhjeteksti);
    connect( ui->lineEdit_2, &QLineEdit::textChanged, this, &VeroMaaritys::paivitaOhjeteksti);
    connect( ui->puhelinEdit, &QLineEdit::textChanged, this, &VeroMaaritys::paivitaOhjeteksti);

    connect( ui->ilmoitusOhjeLabel, &QLabel::linkActivated, this, &VeroMaaritys::avaaLinkki);

    ui->puhelinEdit->setValidator(new QRegularExpressionValidator(QRegularExpression("\\+\\d+")));

    // Sähköisen ilmoittamisen tila ja edellytykset samassa laatikossa
    // ylimpänä (päätös 2026-12-15); varmenteen tieto täytetään kun se saapuu
    ui->varmenneInfo->clear();
    luoEnnakkovero();

    // "Hae Verohallinnosta" tuloverojen viitteen perään (GET /info/refs, "173" =
    // yhteisön tulovero / ennakkovero; pilvi korvaa yleisviitteellä 178)
    {
        QWidget* rivi = new QWidget(this);
        QHBoxLayout* h = new QHBoxLayout(rivi);
        h->setContentsMargins(0, 0, 0, 0);
        delete ui->formLayout->replaceWidget(ui->tuloveroviiteEdit, rivi);   // vanha layout-alkio
        h->addWidget(ui->tuloveroviiteEdit, 1);
        haeViiteNappi_ = new QPushButton(rivi);
        haeViiteNappi_->setObjectName("haeViiteNappi");
        h->addWidget(haeViiteNappi_);
        connect( haeViiteNappi_, &QPushButton::clicked, this, &VeroMaaritys::haeViiteVerohallinnosta);
    }
    // Oma-aloitteisten verojen viite (alv ym.): "Hae Verohallinnosta", Oy ja Tmi
    // (GET /info/refs: "178" yleisviite, muuten "172"; tmi ei saa 178:aa)
    {
        QWidget* rivi = new QWidget(this);
        QHBoxLayout* h = new QHBoxLayout(rivi);
        h->setContentsMargins(0, 0, 0, 0);
        delete ui->formLayout->replaceWidget(ui->omaehtoistenviiteEdit, rivi);
        h->addWidget(ui->omaehtoistenviiteEdit, 1);
        haeOmaViiteNappi_ = new QPushButton(rivi);
        haeOmaViiteNappi_->setObjectName("haeOmaViiteNappi");
        h->addWidget(haeOmaViiteNappi_);
        connect( haeOmaViiteNappi_, &QPushButton::clicked, this, &VeroMaaritys::haeOmaViiteVerohallinnosta);
    }

    paivitaOhjeteksti();
}

void VeroMaaritys::haeEnnakkoveroVerohallinnosta()
{
    // GET /info/prepayment-from-vero?year=YYYY: vuosimäärä ja avoimet erät.
    // Täytetään varovasti: vuosimäärä aina, eräpäivä avoimista eristä; erien
    // määrää ja ensimmäistä erää ei arvata (voivat poiketa 12:sta).
    const int vuosi = ennakkoveroAlkaa_->date().isValid() ? ennakkoveroAlkaa_->date().year()
                                                          : kp()->paivamaara().year();
    KpKysely* haku = kpk(QStringLiteral("/info/prepayment-from-vero"));
    if( !haku )
        return;
    haku->lisaaAttribuutti("year", vuosi);
    haeEnnakkoNappi_->setEnabled(false);
    // Vanha vastaus ei saa korvata käyttäjän välissä tekemiä muutoksia
    const int kierros = latausKierros_;
    const double summaEnnen = ennakkoveroSumma_->value();
    const int paivaEnnen = ennakkoveroEraPaiva_->value();
    connect( haku, &KpKysely::vastaus, this, [this, kierros, summaEnnen, paivaEnnen, vuosi](QVariant* data) {
        haeEnnakkoNappi_->setEnabled(true);
        const int vuosiNyt = ennakkoveroAlkaa_->date().isValid() ? ennakkoveroAlkaa_->date().year() : kp()->paivamaara().year();
        // Hylätään, jos sivu ladattu uudelleen, kytkin suljettu tai käyttäjä muutti kenttiä
        if( kierros != latausKierros_ || !ennakkoveroGroup_->isChecked() ||
            !qFuzzyCompare(summaEnnen + 1.0, ennakkoveroSumma_->value() + 1.0) ||
            paivaEnnen != ennakkoveroEraPaiva_->value() || vuosi != vuosiNyt )
            return;
        const QVariantMap v = data ? data->toMap() : QVariantMap();
        const QString syy = v.value("reason").toString();
        const qlonglong sentit = v.value("annualCents").toLongLong();
        if( !syy.isEmpty() || sentit <= 0 ) {
            QString teksti;
            if( syy == QLatin1String("sole_trader") ) teksti = tr("Elinkeinonharjoittajan ennakkoveroa ei haeta – syötä tiedot ennakkoveropäätöksestä.");
            else if( syy == QLatin1String("business_id_missing") ) teksti = tr("Y-tunnus puuttuu perustiedoista.");
            else if( syy == QLatin1String("test_book") ) teksti = tr("Harjoituskirjanpidolle ei haeta tietoja Verohallinnosta.");
            else if( syy == QLatin1String("no_mandate") ) teksti = tr("Suomi.fi-valtuutus puuttuu.");
            else if( syy == QLatin1String("vero_error") ) teksti = tr("Verohallinnon palvelu ei vastannut. Yritä myöhemmin uudelleen.");
            else teksti = tr("Ennakkoveroa ei saatu Verohallinnosta.") + (syy.isEmpty() ? QString() : QStringLiteral(" ") + Kielet::jarjestelmaIlmoitus(syy));
            QMessageBox::information(this, tr("Ennakkovero"), teksti);
            return;
        }
        ennakkoveroSumma_->setValue(sentit / 100.0);
        // Eräpäivä avoimista eristä, jos kaikilla sama kuukauden päivä
        const QVariantList avoimet = v.value("openInstallments").toList();
        QSet<int> paivat;
        QDate seuraava;
        for( const QVariant& e : avoimet ) {
            const QDate pvm = QDate::fromString(e.toMap().value("dueDate").toString(), Qt::ISODate);
            if( !pvm.isValid() ) continue;
            paivat.insert(pvm.day());
            if( !seuraava.isValid() || pvm < seuraava ) seuraava = pvm;
        }
        if( paivat.size() == 1 && *paivat.begin() >= 1 && *paivat.begin() <= 28 )
            ennakkoveroEraPaiva_->setValue(*paivat.begin());
        ilmoitaMuokattu();
        paivitaEnnakkoveroTekstit();

        QString teksti = tr("Ennakkovero %1: %2.").arg(v.value("taxYear").toString(),
                                                       Euro::fromCents(sentit).display());
        const QDate paatos = QDate::fromString(v.value("decisionDate").toString(), Qt::ISODate);
        if( paatos.isValid() )
            teksti += QStringLiteral(" ") + tr("Päätös %1.").arg(paatos.toString("dd.MM.yyyy"));
        if( seuraava.isValid() )
            teksti += QStringLiteral("\n") + tr("Avoimia eriä %1, seuraava eräpäivä %2.").arg(avoimet.count()).arg(seuraava.toString("dd.MM.yyyy"));
        teksti += QStringLiteral("\n\n") + tr("Tarkista erien määrä ja ensimmäinen erä ennakkoveropäätöksestä ja tallenna.");
        QMessageBox::information(this, tr("Ennakkovero"), teksti);
    });
    connect( haku, &KpKysely::virhe, this, [this, kierros] {
        haeEnnakkoNappi_->setEnabled(true);
        if( kierros != latausKierros_ ) return;
        QMessageBox::information(this, tr("Ennakkovero"), tr("Ennakkoveroa ei saatu Verohallinnosta."));
    });
    haku->kysy();
}

void VeroMaaritys::haeOmaViiteVerohallinnosta()
{
    KpKysely* haku = kpk(QStringLiteral("/info/refs"));
    if( !haku )
        return;
    haeOmaViiteNappi_->setEnabled(false);
    const int kierros = latausKierros_;
    const QString ennen = ui->omaehtoistenviiteEdit->text();
    connect( haku, &KpKysely::vastaus, this, [this, kierros, ennen](QVariant* data) {
        haeOmaViiteNappi_->setEnabled(true);
        if( kierros != latausKierros_ || ui->omaehtoistenviiteEdit->text() != ennen )
            return;     // sivu ladattu uudelleen tai käyttäjä muutti kenttää
        const QVariantMap viitteet = data ? data->toMap() : QVariantMap();
        if( viitteet.value("reason").toString() == QLatin1String("vero_error") ) {
            QMessageBox::information(this, tr("Oma-aloitteisten verojen viite"),
                tr("Verohallinnon palvelu ei vastannut. Yritä myöhemmin uudelleen."));
            return;
        }
        QString viite = viitteet.value("178").toString();
        if( viite.isEmpty() )
            viite = viitteet.value("172").toString();
        viite = viite.remove(QLatin1Char(' ')).toUpper();
        if( viite.isEmpty() ) {
            QMessageBox::information(this, tr("Oma-aloitteisten verojen viite"),
                tr("Viitettä ei saatu Verohallinnosta. Tarkista Suomi.fi-valtuutus tai syötä viite itse OmaVerosta."));
            return;
        }
        QString ryhmitelty;
        for( int i = 0; i < viite.length(); i += 4 )
            ryhmitelty += (i ? QStringLiteral(" ") : QString()) + viite.mid(i, 4);
        ui->omaehtoistenviiteEdit->setText(ryhmitelty);
        ilmoitaMuokattu();
    });
    connect( haku, &KpKysely::virhe, this, [this, kierros] {
        haeOmaViiteNappi_->setEnabled(true);
        if( kierros != latausKierros_ ) return;
        QMessageBox::information(this, tr("Oma-aloitteisten verojen viite"),
            tr("Viitettä ei saatu Verohallinnosta. Tarkista Suomi.fi-valtuutus tai syötä viite itse OmaVerosta."));
    });
    haku->kysy();
}

void VeroMaaritys::haeViiteVerohallinnosta()
{
    KpKysely* haku = kpk(QStringLiteral("/info/refs"));
    if( !haku )
        return;
    haeViiteNappi_->setEnabled(false);
    const int kierros = latausKierros_;
    const QString ennen = ui->tuloveroviiteEdit->text();
    connect( haku, &KpKysely::vastaus, this, [this, kierros, ennen](QVariant* data) {
        haeViiteNappi_->setEnabled(true);
        if( kierros != latausKierros_ || ui->tuloveroviiteEdit->text() != ennen )
            return;     // sivu ladattu uudelleen tai käyttäjä muutti kenttää
        if( data && data->toMap().value("reason").toString() == QLatin1String("vero_error") ) {
            QMessageBox::information(this, tr("Tuloverojen viite"),
                tr("Verohallinnon palvelu ei vastannut. Yritä myöhemmin uudelleen."));
            return;
        }
        const QString viite = data ? data->toMap().value("173").toString().remove(QLatin1Char(' ')).toUpper() : QString();
        if( viite.isEmpty() ) {
            QMessageBox::information(this, tr("Tuloverojen viite"),
                tr("Viitettä ei saatu Verohallinnosta. Tarkista Suomi.fi-valtuutus tai syötä viite itse OmaVerosta."));
            return;
        }
        // Näytetään neljän merkin ryhminä, kuten OmaVerossa
        QString ryhmitelty;
        for( int i = 0; i < viite.length(); i += 4 )
            ryhmitelty += (i ? QStringLiteral(" ") : QString()) + viite.mid(i, 4);
        ui->tuloveroviiteEdit->setText(ryhmitelty);
        ilmoitaMuokattu();
        paivitaEnnakkoveroTekstit();
    });
    connect( haku, &KpKysely::virhe, this, [this, kierros] {
        haeViiteNappi_->setEnabled(true);
        if( kierros != latausKierros_ ) return;
        QMessageBox::information(this, tr("Tuloverojen viite"),
            tr("Viitettä ei saatu Verohallinnosta. Tarkista Suomi.fi-valtuutus tai syötä viite itse OmaVerosta."));
    });
    haku->kysy();
}

void VeroMaaritys::luoEnnakkovero()
{
    // Yhteisön ennakkovero (päätös 2026-12-14): pilvi muodostaa kunkin kuukauden
    // 1. päivänä saapuneisiin laskuihin laskun kuun erästä (eräpäivä tavallisesti 23.).
    // Asetukset tallentuvat Asetus-ominaisuuksien kautta (TallentavaMaaritysWidget).
    ennakkoveroGroup_ = new QGroupBox(this);
    ennakkoveroGroup_->setObjectName("ennakkoveroGroup");
    ennakkoveroGroup_->setCheckable(true);
    ennakkoveroGroup_->setProperty("Asetus", QStringLiteral("EnnakkoveroKaytossa"));

    QFormLayout* lomake = new QFormLayout(ennakkoveroGroup_);

    ennakkoveroSumma_ = new QDoubleSpinBox(ennakkoveroGroup_);
    ennakkoveroSumma_->setObjectName("ennakkoveroSumma");
    ennakkoveroSumma_->setRange(0, 99999999.99);
    ennakkoveroSumma_->setDecimals(2);
    ennakkoveroSumma_->setSuffix(QStringLiteral(" €"));
    ennakkoveroSumma_->setGroupSeparatorShown(true);
    ennakkoveroSumma_->setProperty("Asetus", QStringLiteral("EnnakkoveroVuosimaara"));

    // Eriä: vain Verohallinnon käyttämät määrät (päätös 2026-12-14), oletus 12.
    // Oy: 2 (tilikauden 3. ja 9. kk) tai 12. Tmi: 2, 3, 6 tai 12.
    const bool tmiLuonti = kp()->asetukset()->asetus(AsetusModel::Muoto) == QLatin1String("tmi");
    ennakkoveroEria_ = new QComboBox(ennakkoveroGroup_);
    ennakkoveroEria_->setObjectName("ennakkoveroEria");
    const QList<int> erat = tmiLuonti ? QList<int>{2, 3, 6, 12} : QList<int>{2, 12};
    for( int i : erat )
        ennakkoveroEria_->addItem(QString::number(i), QString::number(i));
    ennakkoveroEria_->setCurrentIndex(ennakkoveroEria_->count() - 1);   // 12
    ennakkoveroEria_->setProperty("Asetus", QStringLiteral("EnnakkoveroEria"));
    ennakkoveroEria_->setProperty("Oletus", QStringLiteral("12"));

    ennakkoveroEraPaiva_ = new QSpinBox(ennakkoveroGroup_);
    ennakkoveroEraPaiva_->setObjectName("ennakkoveroEraPaiva");
    ennakkoveroEraPaiva_->setRange(1, 28);
    ennakkoveroEraPaiva_->setProperty("Asetus", QStringLiteral("EnnakkoveroEraPaiva"));

    ennakkoveroAlkaa_ = new QDateEdit(ennakkoveroGroup_);
    ennakkoveroAlkaa_->setObjectName("ennakkoveroAlkaa");
    // Ennakkoveron vuoden alku: Oy = tilikauden ensimmäinen kuukausi (kk/vvvv),
    // Tmi = verovuosi (vain vuosi, tallennetaan 1.1.)
    ennakkoveroAlkaa_->setDisplayFormat(tmiLuonti ? QStringLiteral("yyyy") : QStringLiteral("MM/yyyy"));
    ennakkoveroAlkaa_->setProperty("Asetus", QStringLiteral("EnnakkoveroEnsimmainen"));
    connect( ennakkoveroAlkaa_, &QDateEdit::dateChanged, ennakkoveroAlkaa_, [this, tmiLuonti](const QDate& pvm) {
        if( !pvm.isValid() ) return;
        const QDate alku = tmiLuonti ? QDate(pvm.year(), 1, 1) : QDate(pvm.year(), pvm.month(), 1);
        if( alku != pvm )
            ennakkoveroAlkaa_->setDate(alku);
    });

    // Ohjeet: kytkin (Verohallinnon omat e-laskut -> kahdesti) ja milloin tietoja käytetään
    ennakkoveroOhje_ = new QLabel(ennakkoveroGroup_);
    ennakkoveroOhje_->setObjectName("ennakkoveroOhje");
    ennakkoveroOhje_->setWordWrap(true);

    // Verohallinnon saajatili: oma (FI + 16 numeroa) tai tyhjä = AutoBookin oletus.
    // Tallennetaan välilyönnittä; virheellistä ei tallenneta (validaattori).
    ennakkoveroIban_ = new QLineEdit(ennakkoveroGroup_);
    ennakkoveroIban_->setObjectName("ennakkoveroIban");
    ennakkoveroIban_->setProperty("Asetus", QStringLiteral("EnnakkoveroIban"));
    ennakkoveroIban_->setValidator(new SuomiIbanValidator(ennakkoveroIban_));
    connect( ennakkoveroIban_, &QLineEdit::editingFinished, ennakkoveroIban_, [this] {
        const QString puhdas = ennakkoveroIban_->text().remove(QLatin1Char(' ')).toUpper();
        if( puhdas != ennakkoveroIban_->text() )
            ennakkoveroIban_->setText(puhdas);
    });
    connect( ennakkoveroIban_, &QLineEdit::textChanged, this, &VeroMaaritys::paivitaEnnakkoveroTekstit);
    ennakkoveroIbanOletus_ = new QPushButton(ennakkoveroGroup_);
    ennakkoveroIbanOletus_->setObjectName("ennakkoveroIbanOletus");
    connect( ennakkoveroIbanOletus_, &QPushButton::clicked, this, [this] {
        ennakkoveroIban_->clear();
        ilmoitaMuokattu();
    });
    QHBoxLayout* ibanRivi = new QHBoxLayout;
    ibanRivi->addWidget(ennakkoveroIban_, 1);
    ibanRivi->addWidget(ennakkoveroIbanOletus_);
    ennakkoveroIbanLabel_ = new QLabel(ennakkoveroGroup_);

    // Elinkeinonharjoittaja: yksityisnostojen tili (Yksityisnostotili) näkyy harmaana,
    // ei muokattavissa eikä tallenneta (vakiotilit kiinteät, päätös 2026-12-15).
    yksityisnostoCombo_ = new TiliCombo(ennakkoveroGroup_);
    yksityisnostoCombo_->setObjectName("yksityisnostoCombo");
    yksityisnostoCombo_->setProperty("Asetus", QStringLiteral("Yksityisnostotili"));
    yksityisnostoCombo_->setProperty("Tilit", QStringLiteral("B.*"));
    yksityisnostoLabel_ = new QLabel(ennakkoveroGroup_);

    ennakkoveroSummaLabel_ = new QLabel(ennakkoveroGroup_);
    ennakkoveroEriaLabel_ = new QLabel(ennakkoveroGroup_);
    ennakkoveroEraPaivaLabel_ = new QLabel(ennakkoveroGroup_);
    ennakkoveroAlkaaLabel_ = new QLabel(ennakkoveroGroup_);
    ennakkoveroInfo_ = new QLabel(ennakkoveroGroup_);
    ennakkoveroInfo_->setWordWrap(true);

    lomake->addRow(ennakkoveroOhje_);
    lomake->addRow(ennakkoveroSummaLabel_, ennakkoveroSumma_);
    lomake->addRow(ennakkoveroEriaLabel_, ennakkoveroEria_);
    lomake->addRow(ennakkoveroEraPaivaLabel_, ennakkoveroEraPaiva_);
    lomake->addRow(ennakkoveroAlkaaLabel_, ennakkoveroAlkaa_);
    lomake->addRow(ennakkoveroIbanLabel_, ibanRivi);
    lomake->addRow(yksityisnostoLabel_, yksityisnostoCombo_);

    // Oy: "Hae Verohallinnosta" täyttää vuosimäärän (ja eräpäivän), käyttäjä tarkistaa ja tallentaa
    haeEnnakkoNappi_ = new QPushButton(ennakkoveroGroup_);
    haeEnnakkoNappi_->setObjectName("haeEnnakkoNappi");
    connect( haeEnnakkoNappi_, &QPushButton::clicked, this, &VeroMaaritys::haeEnnakkoveroVerohallinnosta);
    lomake->addRow(haeEnnakkoNappi_);
    lomake->addRow(ennakkoveroInfo_);

    // Varmenteen entiselle paikalle (ennen alareunan väliä)
    ui->verticalLayout_3->insertWidget(ui->verticalLayout_3->count() - 1, ennakkoveroGroup_);

    connect( ennakkoveroSumma_, &QDoubleSpinBox::valueChanged, this, &VeroMaaritys::paivitaEnnakkoveroTekstit);
    connect( ennakkoveroGroup_, &QGroupBox::toggled, this, &VeroMaaritys::paivitaEnnakkoveroTekstit);
    connect( ennakkoveroEria_, &QComboBox::currentIndexChanged, this, &VeroMaaritys::paivitaEnnakkoveroTekstit);
    connect( ennakkoveroEraPaiva_, &QSpinBox::valueChanged, this, &VeroMaaritys::paivitaEnnakkoveroTekstit);
    connect( ui->tuloveroviiteEdit, &QLineEdit::textChanged, this, &VeroMaaritys::paivitaEnnakkoveroTekstit);
    paivitaEnnakkoveroTekstit();
}

void VeroMaaritys::paivitaEnnakkoveroTekstit()
{
    if( !ennakkoveroGroup_ )
        return;
    // Elinkeinonharjoittajan (tmi) ennakkovero on yrittäjän henkilökohtainen vero:
    // kirjataan yksityisnostoksi (Yksityisnostotili), ei 9900:lle (päätös 2026-12-14)
    const bool tmi = kp()->asetukset()->asetus(AsetusModel::Muoto) == QLatin1String("tmi");
    ennakkoveroGroup_->setTitle(tmi ? tr("Ennakkovero (yrittäjän henkilökohtainen ennakkovero)")
                                    : tr("Ennakkovero (yhteisön ennakkovero)"));
    ennakkoveroSummaLabel_->setText(tr("Ennakkovero vuodessa"));
    ennakkoveroEriaLabel_->setText(tr("Eriä"));
    ennakkoveroEraPaivaLabel_->setText(tr("Eräpäivä (kuun päivä)"));
    ennakkoveroAlkaaLabel_->setText(tmi ? tr("Verovuosi") : tr("Tilikauden ensimmäinen kuukausi"));
    ennakkoveroOhje_->setText(
        tr("Tietoja käytetään vain, kun ennakkoveroa ei voida lukea Verohallinnosta."));
    // Tuloverojen viitteen otsikko kirjanpidon muodon mukaan
    ui->label->setText(tmi ? tr("Yrittäjän henkilökohtaisen ennakkoveron viite")
                           : tr("Yhteisön tuloveron viite"));
    ennakkoveroIbanLabel_->setText(tr("Verohallinnon tili"));
    yksityisnostoLabel_->setText(tr("Yksityisnostojen tili"));
    // Vain elinkeinonharjoittajalle; muilla ei näytetä eikä tallenneta
    if( QFormLayout* lomake = qobject_cast<QFormLayout*>(ennakkoveroGroup_->layout()) )
        lomake->setRowVisible(yksityisnostoCombo_, tmi);
    // Kytkin pois: ryhmän kenttiä ei tallenneta eikä lasketa muutoksiksi (oletukset
    // eivät kirjoitu kirjanpitoon). Yksityisnostotili vain elinkeinonharjoittajalle.
    const bool kaytossa = ennakkoveroGroup_->isChecked();
    for( QWidget* w : ennakkoveroGroup_->findChildren<QWidget*>() )
        if( !w->property("Asetus").toString().isEmpty() )
            w->setProperty("VainLuku", !kaytossa);
    // Yksityisnostojen tili on vakio-tilikartan osa, eikä käyttäjä voi vaihtaa sitä.
    // Näytetään kenttä silti asetuksissa, jotta kirjaussääntö on näkyvä.
    yksityisnostoCombo_->setProperty("VainLuku", true);
    yksityisnostoCombo_->setEnabled(false);
    haeEnnakkoNappi_->setText(tr("Hae ennakkovero Verohallinnosta"));
    haeEnnakkoNappi_->setVisible( kp()->pilvi() && kp()->pilvi()->pilvi() && !tmi );
    if( haeViiteNappi_ ) {
        haeViiteNappi_->setText(tr("Hae Verohallinnosta"));
        // Vain pilvikirjanpidossa (palvelin hakee Verohallinnon rajapinnasta).
        // Ei elinkeinonharjoittajalle: yleisviite (178) ei käy, ja palvelin korvaa
        // puuttuvan 173:n sillä; yrittäjä syöttää ennakkoveropäätöksen viitteen itse.
        haeViiteNappi_->setVisible( kp()->pilvi() && kp()->pilvi()->pilvi() && !tmi );
    }
    if( haeOmaViiteNappi_ ) {
        haeOmaViiteNappi_->setText(tr("Hae Verohallinnosta"));
        haeOmaViiteNappi_->setVisible( kp()->pilvi() && kp()->pilvi()->pilvi() );
    }
    // Oletustili harmaana paikkamerkkinä (ei arvona: muuten tallentuisi kirjanpidon omaksi)
    if( oletusIban_.isEmpty() )
        ennakkoveroIban_->setPlaceholderText(tr("Tyhjä = AutoBookin oletustili"));
    else {
        QString ryhmitelty;
        for( int i = 0; i < oletusIban_.length(); i += 4 )
            ryhmitelty += (i ? QStringLiteral(" ") : QString()) + oletusIban_.mid(i, 4);
        ennakkoveroIban_->setPlaceholderText(tr("%1 (AutoBookin oletus)").arg(ryhmitelty));
    }
    ennakkoveroIbanOletus_->setText(tr("Palauta oletus"));
    // Kelpaamaton tilinumero punaisella (ei tallennu)
    const QString iban = ennakkoveroIban_->text().remove(QLatin1Char(' '));
    const bool kelpaa = iban.isEmpty() || (iban.length() == 18 && IbanValidator::kelpaako(iban));
    ennakkoveroIban_->setStyleSheet(kelpaa ? QString() : QStringLiteral("color:#b91c1c"));
    ennakkoveroIban_->setToolTip(kelpaa ? QString() : tr("Tilinumeron on oltava suomalainen IBAN (FI + 16 numeroa)."));

    // Alaosan ohje: miten laskut muodostuvat + kahdesti saapumisen varoitus
    // (kirjaustili-, erä- ja viiterivit poistettu, päätös 2026-12-15)
    ennakkoveroInfo_->setText(
        tr("Kunkin kuukauden 1. päivänä saapuneisiin laskuihin muodostuu lasku saman kuun ennakkoveroerästä "
           "(esim. \"Ennakkovero 2027, erä 3/12\", eräpäivä %1.). Lasku hyväksytään ja maksetaan kuten muutkin laskut.")
            .arg(ennakkoveroEraPaiva_->value())
        + QStringLiteral("\n")
        + tr("Jos saat jo Verohallinnon omat ennakkoveron e-laskut, pidä tämä pois päältä – muuten sama erä tulee kahdesti."));
}

VeroMaaritys::~VeroMaaritys()
{
    delete ui;
}

void VeroMaaritys::changeEvent(QEvent *event)
{
    TallentavaMaaritysWidget::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        ui->retranslateUi(this);
        paivitaEnnakkoveroTekstit();
    }
}

bool VeroMaaritys::nollaa()
{

    // Voimaan tullut odottava kausimuutos otetaan ensin käyttöön
    AlvKausiMuutos::sovellaOdottava(kp()->asetukset(), QDate::currentDate());

    // Kun kaudet saadaan Verohallinnolta, kauden pituus otetaan sieltä eikä
    // käyttäjä voi muuttaa sitä (ratkaisee Verohallinnon päätös; muutos
    // haetaan OmaVerossa). Asetus pidetään samana, jotta palvelin ei hylkää
    // ilmoitusta (VAT_PERIOD_SETTINGS_MISMATCH).
    kausiVerottajalta_ = 0;
    // Vain Verohallinnon vahvistamat kaudet lukitsevat pituuden; asetuksista
    // johdetut (Source "settings") jättävät valinnan käyttäjälle
    {
        const AlvKausi nyt = kp()->alvIlmoitukset()->kaudet()->kausi(QDate::currentDate());
        if( nyt.alkupvm().isValid() && nyt.verottajalta())
            kausiVerottajalta_ = AlvKausiMuutos::kuukausina(nyt.pituus());
    }
    AlvKausiMuutos::synkronoi(kp()->asetukset(), kausiVerottajalta_);
    // Kun alv tilitetään Maksettava alv -tilin kautta (AlvMaksutilinKautta,
    // palvelimen oletus), maksettava ja palautettava kirjataan samalle tilille
    // eikä palautusvalinnalla ole vaikutusta: piilotetaan koko ryhmä, ettei
    // näkyvä valinta johda harhaan.
    ui->alvKirjausGroup->setVisible( !( kp()->asetukset()->onko("AlvMaksutilinKautta") &&
                                        kp()->asetukset()->luku("AlvMaksettava") ) );
    ui->kausiLabel->setVisible(true);
    ui->kausiCombo->setVisible(true);
    ui->kausiCombo->setEnabled(kausiVerottajalta_ == 0);
    ui->kausiCombo->setToolTip(kausiVerottajalta_
        ? tr("Verokausi saadaan Verohallinnolta. Muutosta haetaan OmaVerossa, ja se tulee voimaan Verohallinnon päätöksen mukaan.")
        : QString());

    // 5.7 Himmennetään alv-valintoja jos ei alv-velvollinen
    bool alvVelvollinen = kp()->asetukset()->onko(AsetusModel::AlvVelvollinen);
    ui->alvGroup->setEnabled(alvVelvollinen);
    // Alv-kirjausten tilit hallitaan taustalla (päätös 2026-12-13): näytetään,
    // mutta ei voi muuttaa eikä sivu kirjoita niitä (VainLuku)
    ui->alvKirjausGroup->setEnabled(false);
    for( QWidget* w : ui->alvKirjausGroup->findChildren<QWidget*>() )
        if( !w->property("Asetus").toString().isEmpty() )
            w->setProperty("VainLuku", true);
    ui->alvLukkoGroup->setEnabled(alvVelvollinen);

    if( kp()->pilvi()->pilvi())
        tila->paivita();

    paivitaMaksuAlvTieto();
    ui->kausiCombo->setCurrentIndex( ui->kausiCombo->findData( kp()->asetukset()->asetus(AsetusModel::AlvKausi) ) );

    paivitaOhjeteksti();

    const bool tulos = TallentavaMaaritysWidget::nollaa();

    // Verohallinnon oletustili pilvestä (GET /info/vero-default-iban -> {"iban": "FI…"})
    ++latausKierros_;
    oletusIban_.clear();    // ei vanhaa oletusta uudelleenlatauksessa
    if( ennakkoveroGroup_ && kp()->pilvi() && kp()->pilvi()->pilvi() ) {
        if( KpKysely* haku = kpk(QStringLiteral("/info/vero-default-iban")) ) {
            const int kierros = latausKierros_;
            connect( haku, &KpKysely::vastaus, this, [this, kierros](QVariant* data) {
                if( kierros != latausKierros_ ) return;
                oletusIban_ = data ? data->toMap().value("iban").toString().remove(QLatin1Char(' ')).toUpper() : QString();
                paivitaEnnakkoveroTekstit();
            });
            haku->kysy();   // vanha palvelin (404): paikkamerkki "Tyhjä = oletus"
        }
    }

    // Ennakkoveron oletukset, jos asetusta ei vielä ole (12 erää, eräpäivä 23.)
    if( ennakkoveroGroup_ ) {
        // Tallennettu määrä, jota ei enää tarjota (esim. 1 tai Oy:llä 6): säilytetään se
        // valikossa, ettei tallennus muuta erämäärää huomaamatta; puuttuva -> 12
        if( ennakkoveroEria_->currentIndex() < 0 ) {
            const QString tallennettu = kp()->asetukset()->asetus("EnnakkoveroEria");
            if( tallennettu.toInt() > 0 ) {
                ennakkoveroEria_->addItem(tallennettu, tallennettu);
                ennakkoveroEria_->setCurrentIndex(ennakkoveroEria_->count() - 1);
            } else
                ennakkoveroEria_->setCurrentIndex(ennakkoveroEria_->findData(QStringLiteral("12")));
        }
        if( !kp()->asetukset()->onko("EnnakkoveroEraPaiva") ) ennakkoveroEraPaiva_->setValue(23);
        // Yksityisnostojen tili näytetään (harmaana): tallennettu asetus, muuten mallin vakio 2365
        if( !kp()->asetukset()->luku("Yksityisnostotili") &&
            kp()->tilit()->tiliNumerolla(2365).onkoValidi() )
            yksityisnostoCombo_->valitseTili(2365);
        if( !kp()->asetukset()->pvm("EnnakkoveroEnsimmainen").isValid() ) {
            const QDate alku = kp()->tilikaudet()->tilikausiPaivalle(kp()->paivamaara()).alkaa();
            ennakkoveroAlkaa_->setDate( alku.isValid() ? QDate(alku.year(), alku.month(), 1)
                                                       : QDate(kp()->paivamaara().year(), 1, 1));
        }
        paivitaEnnakkoveroTekstit();
    }

    // Puhelinnumerokenttää suojaa validaattori "\+\d+", joka hylkää jokaisen
    // näppäimen jos kenttä on tyhjä ja käyttäjä kirjoittaa numeron ennen
    // +-merkkiä -- tuntuu käyttäjästä siltä että kirjoitus "ei toimi" (sama
    // bugi kuin AlvIlmoitusDialog::puhelinEdit:ssä). Alustetaan siksi +358
    // uudelle, vielä tyhjälle kentälle.
    if( ui->puhelinEdit->text().isEmpty())
        ui->puhelinEdit->setText("+358");
    // Sivun omat oletukset eivät ole käyttäjän muutoksia
    merkitseLahtotila();

    return tulos;
}

bool VeroMaaritys::onkoMuokattu()
{
    return TallentavaMaaritysWidget::onkoMuokattu() ||
            kp()->asetukset()->luku(AsetusModel::AlvKausi) != ui->kausiCombo->currentData().toInt();
}

bool VeroMaaritys::tallenna()
{
    const int nykyinen = kp()->asetukset()->luku(AsetusModel::AlvKausi);
    const int uusi = ui->kausiCombo->currentData().toInt();
    if( !kausiVerottajalta_ && uusi != nykyinen ) {
        const QDate tanaan = QDate::currentDate();
        const QDate muutettu = QDate::fromString(
            kp()->asetukset()->asetus(QString::fromLatin1(AlvKausiMuutos::MUUTETTU)), Qt::ISODate);
        if( AlvKausiMuutos::alleVuosiEdellisesta(muutettu, tanaan) &&
            QMessageBox::question(this, tr("Verokauden muutos"),
                tr("Verokautta muutettiin viimeksi %1. Verohallinnon mukaan kautta on noudatettava vähintään vuoden ajan. Haluatko silti tallentaa muutoksen?")
                    .arg(muutettu.toString("dd.MM.yyyy"))) != QMessageBox::Yes ) {
            ui->kausiCombo->setCurrentIndex(ui->kausiCombo->findData(nykyinen));
            return TallentavaMaaritysWidget::tallenna();
        }
        const QDate alkaa = AlvKausiMuutos::voimaantulo(nykyinen, uusi, tanaan);
        if( alkaa.isValid()) {
            // Muutos odottaa voimaantuloaan; nykyinen kausi pysyy siihen asti
            kp()->asetukset()->aseta(QString::fromLatin1(AlvKausiMuutos::ODOTTAVA), uusi);
            kp()->asetukset()->aseta(QString::fromLatin1(AlvKausiMuutos::ODOTTAVA_ALKAA), alkaa.toString(Qt::ISODate));
            kp()->asetukset()->aseta(QString::fromLatin1(AlvKausiMuutos::MUUTETTU), tanaan.toString(Qt::ISODate));
            ui->kausiCombo->setCurrentIndex(ui->kausiCombo->findData(nykyinen));
            QMessageBox::information(this, tr("Verokauden muutos"),
                tr("Uusi verokausi (%1) tulee voimaan %2. Siihen asti ilmoitetaan nykyisellä kaudella.\n\nMuista hakea muutos myös Verohallinnolta OmaVerossa: Verohallinnon päätös ratkaisee.")
                    .arg(ui->kausiCombo->itemText(ui->kausiCombo->findData(uusi)), alkaa.toString("dd.MM.yyyy")));
        }
    }
    // Virheellinen Verohallinnon tili: ei tallenneta hiljaa vanhaa, vaan kerrotaan
    if( ennakkoveroGroup_ && ennakkoveroGroup_->isChecked() && !ennakkoveroIban_->hasAcceptableInput() ) {
        QMessageBox::warning(this, tr("Verohallinnon tili"),
            tr("Tilinumeron on oltava suomalainen IBAN (FI + 16 numeroa).") );
        ennakkoveroIban_->setFocus();
        return false;
    }
    return TallentavaMaaritysWidget::tallenna();
}

void VeroMaaritys::tilaPaivitetty()
{

    // Näytetään myös valtuutuksen tila. Testivarmenteella koko kirjanpito
    // on vain luku -tilassa, joten se kerrotaan ensimmäisenä.
    QString info = tila->information();
    if( tila->testiYmparisto())
        info = tr("Testiympäristö: kirjanpito on vain luku -tilassa.") + "\n" + info;
    ui->varmenneInfo->setText(info);

    ui->uusiVarmenneNappi->setVisible(
            tila->status() != "OK" &&
            tila->status() != "OF" &&
            tila->status() != "PG" &&
            !kp()->asetukset()->ytunnus().isEmpty());
    ui->poistaVarmenneNappi->setVisible( tila->status() == "OK");

    if( tila->isValid() && (ui->omaehtoistenviiteEdit->text().isEmpty() || ui->tuloveroviiteEdit->text().isEmpty()))
        haeViitteet();

    paivitaOhjeteksti();
}

void VeroMaaritys::paivitaOhjeteksti()
{
    QStringList puuttuvat;

    if( !kp()->asetukset()->onko(AsetusModel::AlvVelvollinen) )
        puuttuvat << tr("kirjanpito on merkittävä <a href=\"perus\">arvonlisäverovelvolliseksi</a>");

    const int alvKausi = kp()->asetukset()->luku(AsetusModel::AlvKausi);
    if( alvKausi != 1 && alvKausi != 3 && alvKausi != 12 )
        puuttuvat << tr("ALV-kauden pituus on asetettava");

    {
        const int odottava = kp()->asetukset()->luku(QString::fromLatin1(AlvKausiMuutos::ODOTTAVA));
        const QDate alkaa = QDate::fromString(
            kp()->asetukset()->asetus(QString::fromLatin1(AlvKausiMuutos::ODOTTAVA_ALKAA)), Qt::ISODate);
        if( odottava && alkaa.isValid())
            ohjeLisa_ = tr("Odottava verokauden muutos: %1 kk alkaen %2.").arg(odottava).arg(alkaa.toString("dd.MM.yyyy"));
        else
            ohjeLisa_.clear();
    }

    if( ui->lineEdit_2->text().trimmed().isEmpty() || ui->puhelinEdit->text().trimmed().isEmpty() )
        puuttuvat << tr("tähdellä (*) merkityt yhteystiedot on täytettävä");

    if( !tila->isValid() )
        puuttuvat << tr("Verohallinnon varmenne ja valtuutus on otettava käyttöön");

    // Tilarivin kuvake: vihreä vain, kun kaikki edellytykset (myös
    // varmenne) ovat kunnossa; muuten punainen ja puutteet listana alla
    ui->okPic->setPixmap(QPixmap(puuttuvat.isEmpty()
                                 ? QStringLiteral(":/pic/lucide/check-green.svg")
                                 : QStringLiteral(":/pic/lucide/circle-x-red.svg")));

    QString teksti = QStringLiteral("<html><head/><body>");
    if( !puuttuvat.isEmpty() ) {
        teksti += "<p>" + tr("Sähköistä arvonlisäveroilmoittamista varten sinun tulee vielä hoitaa seuraavat:") + "</p><ul>";
        for( const QString& rivi : std::as_const(puuttuvat) )
            teksti += "<li>" + rivi + "</li>";
        teksti += "</ul>";
    }
    teksti += "<p style=\"color:#666666\">" + tr("Yhteisömyynnin yhteenvetoilmoitusta varten jokaisella EU-asiakkaalla on lisäksi oltava alv-tunnus asiakastiedoissa – <a href=\"rekisteri\">tarkista puuttuvat alv-tunnukset</a>.") + "</p>";
    if( kausiVerottajalta_ )
        teksti += "<p>" + tr("Verokausi saadaan Verohallinnolta. Muutosta haetaan OmaVerossa, ja se tulee voimaan Verohallinnon päätöksen mukaan.") + "</p>";
    if( !ohjeLisa_.isEmpty())
        teksti += "<p>" + ohjeLisa_.toHtmlEscaped() + "</p>";
    teksti += QStringLiteral("</body></html>");

    ui->ilmoitusOhjeLabel->setText(teksti);
}

void VeroMaaritys::haeViitteet()
{
    QString url = QString("%1/info/refs").arg(kp()->pilvi()->service("vero"));
    KpKysely* kysymys = kpk(url);
    connect(kysymys, &KpKysely::vastaus, this, &VeroMaaritys::viitteetSaapuu);
    connect(kysymys, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
        qWarning() << "VeroMaaritys: viitteiden haku epäonnistui" << koodi << selitys;
    });
    kysymys->kysy();
}

void VeroMaaritys::viitteetSaapuu(QVariant *data)
{
    QVariantMap map = data->toMap();
    if(map.isEmpty()) return;
    if( ui->omaehtoistenviiteEdit->text().isEmpty())
        ui->omaehtoistenviiteEdit->setText( map.value("172").toString() );
    if( ui->tuloveroviiteEdit->text().isEmpty())
        ui->tuloveroviiteEdit->setText(map.value("173").toString());
    tarkastaMuokkaus();
}

void VeroMaaritys::lisaaVarmenne()
{
    VarmenneDialog dlg(this);
    if( dlg.pilviVarmenne() == QDialog::Accepted) {
        QVariantMap payload;
        payload.insert("businessid", kp()->asetukset()->ytunnus());
        payload.insert("name", kp()->asetukset()->nimi());
        payload.insert("transferid", dlg.tunnus());
        payload.insert("password", dlg.salasana());
        QString url = QString("%1/cert").arg(kp()->pilvi()->service("vero"));
        KpKysely* kysymys = kpk(url, KpKysely::PUT);
        connect( kysymys, &KpKysely::vastaus, tila, &VeroVarmenneTila::paivita);
        connect( kysymys, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
            QMessageBox::critical(this, tr("Varmenteen lisääminen epäonnistui"), tr("%1 %2").arg(koodi).arg(selitys));
        });
        kysymys->kysy(payload);
        QTimer::singleShot(42000, tila, &VeroVarmenneTila::paivita);
    }
}

void VeroMaaritys::poistaVarmenne()
{
    if( QMessageBox::question(this, tr("Varmenteen poistaminen"),
                              tr("Haluatko todella poistaa verohallinnon varmenteen käytöstä?")) == QMessageBox::Yes) {
        QString url = QString("%1/cert").arg(kp()->pilvi()->service("vero"));
        KpKysely* kysymys = kpk(url, KpKysely::DELETE);
        connect( kysymys, &KpKysely::vastaus, tila, &VeroVarmenneTila::paivita);
        connect( kysymys, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
            QMessageBox::critical(this, tr("Varmenteen poistaminen epäonnistui"), tr("%1 %2").arg(koodi).arg(selitys));
        });
        kysymys->kysy();
    }
}

void VeroMaaritys::paivitaMaksuAlvTieto()
{
    QDate alkaa = kp()->asetukset()->pvm("MaksuAlvAlkaa");
    QDate loppuu = kp()->asetukset()->pvm("MaksuAlvLoppuu");

    if( !alkaa.isValid())
        ui->maksuAlvInfo->setText(tr("Ei käytössä"));
    else if( !loppuu.isValid())
        ui->maksuAlvInfo->setText(tr("Käytössä %1 alkaen").arg(alkaa.toString("dd.MM.yyyy")));
    else
        ui->maksuAlvInfo->setText( tr("%1 - %2").arg(alkaa.toString("dd.MM.yyyy"), loppuu.toString("dd.MM.yyyy")));
}

QDate VeroMaaritys::maksuAlvKaudenAlku(const QDate &pvm, int kaudenPituus)
{
    // Kauden pituus kuukausina (1, 3 tai 12); 0 = kirjanpidon asetus
    if( !pvm.isValid() )
        return pvm;
    int pituus = kaudenPituus > 0 ? kaudenPituus : kp()->asetukset()->luku(AsetusModel::AlvKausi);
    if( pituus != 3 && pituus != 12 )
        pituus = 1;
    const int kuukausi = ((pvm.month() - 1) / pituus) * pituus + 1;
    return QDate(pvm.year(), kuukausi, 1);
}

QDate VeroMaaritys::maksuAlvSeuraavaAlku(const QDate &pvm, int kaudenPituus)
{
    // Pyöristys ylöspäin: pvm itse, jos se on kauden alku, muuten seuraava kausi
    const QDate alku = maksuAlvKaudenAlku(pvm, kaudenPituus);
    if( !alku.isValid() || alku == pvm )
        return alku;
    int pituus = kaudenPituus > 0 ? kaudenPituus : kp()->asetukset()->luku(AsetusModel::AlvKausi);
    if( pituus != 3 && pituus != 12 )
        pituus = 1;
    return alku.addMonths(pituus);
}

void VeroMaaritys::maksuAlv()
{
    if( !kp()->tilit()->tiliTyypilla(TiliLaji::KOHDENTAMATONALVSAATAVA).onkoValidi() || !kp()->tilit()->tiliTyypilla(TiliLaji::KOHDENTAMATONALVVELKA).onkoValidi() )
    {
        QMessageBox::critical(nullptr, tr("Tilikartta puutteellinen"), tr("Maksuperusteiseen arvonlisäveroon tarvittavat kohdentamattoman arvonlisäverovelan ja/tai "
                                                                    "arvonlisäverosaatavien tilit puuttuvat.\n"
                                                                    "Ottaaksesi maksuperusteisen arvonlisäveron käyttöön lisää tarvittavat tilit "
                                                                    "tilikarttaasi"));
        return;
    }

    QDialog dlg;
    Ui::Maksuperusteinen ui;
    ui.setupUi(&dlg);

    QDate alkaa = kp()->asetukset()->pvm("MaksuAlvAlkaa");
    QDate loppuu = kp()->asetukset()->pvm("MaksuAlvLoppuu");

    // Vain kuukausi valitaan, ei päivää: alv-kauden ensimmäinen päivä
    // (neljännes-/vuosi-ilmoittajalla vain kauden aloittavat kuukaudet).
    // Pyöristys aina eteenpäin, ettei maksuperusteisuus ulotu jo kuluneeseen kauteen.
    // Oletuksena uudelle aloitukselle on seuraavan kuukauden alkua seuraava kausi
    if( !alkaa.isValid()) {
        const QDate seuraavaKuu = kp()->paivamaara().addMonths(1);
        alkaa = QDate(seuraavaKuu.year(), seuraavaKuu.month(), 1);
    }
    alkaa = maksuAlvSeuraavaAlku(alkaa);
    if( !loppuu.isValid())
        loppuu.setDate( kp()->tilikaudet()->kirjanpitoLoppuu().year() + 1, 1, 1 );
    loppuu = maksuAlvSeuraavaAlku(loppuu);

    const QDate minimi = maksuAlvSeuraavaAlku(kp()->tilikaudet()->kirjanpitoAlkaa());
    for( QDateEdit* edit : {ui.alkaaDate, ui.paattyyDate} ) {
        edit->setDisplayFormat(QStringLiteral("MM/yyyy"));
        edit->setMinimumDate( minimi );
        edit->setMaximumDate( QDate(2100, 1, 1) );   // ei ylivuotoa ylöspäin pyöristettäessä
    }

    ui.alkaaCheck->setChecked( kp()->asetukset()->onko("MaksuAlvAlkaa") );
    ui.alkaaDate->setEnabled( kp()->asetukset()->onko("MaksuAlvAlkaa") );
    ui.alkaaDate->setDate( alkaa );
    ui.paattyyCheck->setChecked( kp()->asetukset()->onko("MaksuAlvLoppuu"));
    ui.paattyyDate->setEnabled( kp()->asetukset()->onko("MaksuAlvLoppuu"));
    ui.paattyyDate->setDate( loppuu );

    // Kuukausinuolet hyppäävät kokonaisen kauden: suunta edellisestä arvosta.
    // Ei sidoPvmVali-sidontaa: se muutti loppupäivän alarajaa pyöristämättömällä
    // arvolla ja jumitti nuolet. Järjestys tarkistetaan tallennettaessa.
    for( QDateEdit* edit : {ui.alkaaDate, ui.paattyyDate} ) {
        auto edellinen = std::make_shared<QDate>(edit->date());
        connect( edit, &QDateEdit::dateChanged, edit, [edit, edellinen](const QDate& pvm) {
            QDate alku = pvm > *edellinen ? maksuAlvSeuraavaAlku(pvm) : maksuAlvKaudenAlku(pvm);
            if( alku < edit->minimumDate() )
                alku = maksuAlvSeuraavaAlku(edit->minimumDate());
            *edellinen = alku;
            if( alku != pvm )
                edit->setDate(alku);
        });
    }
    connect( ui.ohjeNappi, &QPushButton::clicked, [] { kp()->ohje("alv/maksuperusteinen");} );

    // Päättymisen on oltava aloituksen jälkeen; muuten valinta jää auki
    while( dlg.exec() == QDialog::Accepted)
    {
        if( ui.alkaaCheck->isChecked() && ui.paattyyCheck->isChecked() &&
            ui.paattyyDate->date() <= ui.alkaaDate->date() ) {
            QMessageBox::warning(&dlg, tr("Maksuperusteinen arvonlisävero"),
                                 tr("Päättymiskuukauden on oltava aloituskuukauden jälkeen."));
            continue;
        }
        if( ui.alkaaCheck->isChecked())
            kp()->asetukset()->aseta("MaksuAlvAlkaa", ui.alkaaDate->date());
        else
            kp()->asetukset()->poista("MaksuAlvAlkaa");

        if( ui.paattyyCheck->isChecked())
            kp()->asetukset()->aseta("MaksuAlvLoppuu", ui.paattyyDate->date());
        else
            kp()->asetukset()->poista("MaksuAlvLoppuu");
        paivitaMaksuAlvTieto();
        break;
    }
}

void VeroMaaritys::avaaLinkki(const QString &linkki)
{
    // Siirtyminen tehdään QTimer::singleShot(0, ...) -viiveellä, koska
    // MaaritysSivu::valitseSivu() poistaa (delete) tämän VeroMaaritys-olion
    // heti kun sivu vaihtuu -- jos siirtyisimme suoraan tästä (nykyisen
    // olion omasta) linkActivated-käsittelijästä, poistaisimme itsemme
    // kesken oman jäsenfunktiomme suoritusta. Käytetään kontekstiolioksi
    // pysyvää KitupiikkiIkkuna::instanssi__:a, ei this:iä, koska juuri this
    // saatetaan poistaa ennen kuin viiveellinen kutsu ehtii laueta.
    if( linkki == "perus" ) {
        QTimer::singleShot(0, KitupiikkiIkkuna::instanssi__, [] {
            if( KitupiikkiIkkuna::instanssi__ && KitupiikkiIkkuna::instanssi__->maaritysSivu() )
                KitupiikkiIkkuna::instanssi__->maaritysSivu()->valitseSivu(QStringLiteral("perus"));
        });
    } else if( linkki == "rekisteri" ) {
        QTimer::singleShot(0, KitupiikkiIkkuna::instanssi__, [] {
            if( !KitupiikkiIkkuna::instanssi__ )
                return;
            KitupiikkiIkkuna::instanssi__->valitseSivu(KitupiikkiIkkuna::LASKUTUSSIVU);
            if( auto* lasku = KitupiikkiIkkuna::instanssi__->laskutusSivu() )
                lasku->paaTab(LaskuSivu::REKISTERI);
        });
    }
}

void VeroMaaritys::alvLukkoPurku()
{
    if( ui->ohitaLukkoCheck->isChecked()) {
        if( QMessageBox::question(this, tr("Tositteiden muokkaaminen alv-ilmoituksen antamisen jälkeen"),
                                  tr("Otatko todella käyttöön tositteiden muokkaamisen alv-ilmoituksen antamisen jälkeen?\n\n"
                                  "Olet vastuussa siitä, jos tositteiden muokkaaminen edellyttää uuden alv-ilmoituksen antamista.\n\n"
                                  "Huomioi Kirjanpitolan 2. luvun 7§ 2. mom. kielto kirjanpidon sisällön muokkaamisesta sen jälkeen "
                                  "kun kirjanpidosta viranomaiselle verotusta varten annettu ilmoitus on tehty.")) != QMessageBox::Yes) {
            ui->ohitaLukkoCheck->setChecked(false);
            ilmoitaMuokattu();
        }
    }
}

