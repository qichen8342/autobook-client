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

#include <QSqlQuery>
#include "tools/webzoomlukko.h"
#include <QDebug>
#include <QPrinter>
#include <QPainter>

#include <QPushButton>
#include <QTextDocument>
#include <QMessageBox>
#include <QScreen>
#include <QGuiApplication>
#include <QList>
#include <QWebEngineView>
#include <QMargins>
#include <QRect>
#include "alvilmoitusdialog.h"
#include "ui_alvilmoitusdialog.h"

#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"

#include "naytin/naytinikkuna.h"

#include "alvlaskelma.h"
#include "alvilmoitustenmodel.h"
#include "alvkaudet.h"
#include "verovarmennetila.h"

#include <QRegularExpressionValidator>
#include <QMessageBox>
#include <QLineEdit>
#include <QPointer>

namespace {
QStringList ilmoitusEiKaytossaSyyt()
{
    QStringList syyt;

    if( !kp()->pilvi() || kp()->pilvi()->service("vero").trimmed().isEmpty() ) {
        syyt << AlvIlmoitusDialog::tr("Pilven veroilmoituspalvelua ei ole liitetty tähän kirjanpitoon.");
    }

    if( !kp()->asetukset()->onko(AsetusModel::AlvVelvollinen) ) {
        syyt << AlvIlmoitusDialog::tr("Kirjanpitoa ei ole merkitty arvonlisäverovelvolliseksi.");
    }

    const int alvKausi = kp()->asetukset()->luku(AsetusModel::AlvKausi);
    if( alvKausi != 1 && alvKausi != 3 && alvKausi != 12 ) {
        syyt << AlvIlmoitusDialog::tr("ALV-verokausi puuttuu tai on virheellinen.");
    }

    if( !kp()->asetukset()->pvm(AsetusModel::AlvAlkaa).isValid() ) {
        syyt << AlvIlmoitusDialog::tr("ALV:n alkamispäivä puuttuu.");
    }

    VeroVarmenneTila* varmenne = kp()->alvIlmoitukset()->varmenneTila();
    const QString varmenneOhje = varmenne ? varmenne->information().trimmed() : QString();
    if( !varmenneOhje.isEmpty() ) {
        syyt << varmenneOhje;
    } else if( varmenne && !varmenne->isValid() ) {
        const QString tila = varmenne->toString().trimmed();
        if( !tila.isEmpty() ) {
            syyt << tila;
        }
    }

    const QString virhekoodi = kp()->alvIlmoitukset()->kaudet()->virhe().trimmed();
    if( virhekoodi == "1040" ) {
        syyt << AlvIlmoitusDialog::tr("Verottajan valtuus tai veroasioinnin tiedot eivät ole vielä voimassa.");
    } else if( virhekoodi == "VAT101" ) {
        syyt << AlvIlmoitusDialog::tr("Yritystä ei ole merkitty ALV-rekisteriin.");
    } else if( virhekoodi == "1103" ) {
        syyt << AlvIlmoitusDialog::tr("Y-tunnus on virheellinen tai puuttuu.");
    } else if( virhekoodi == "1005" ) {
        syyt << AlvIlmoitusDialog::tr("ALV-kausia ei saatu haettua Verohallinnolta juuri nyt.");
    } else if( !virhekoodi.isEmpty() ) {
        syyt << AlvIlmoitusDialog::tr("ALV-kausien haku epäonnistui (virhekoodi %1).").arg(virhekoodi);
    }

    syyt.removeDuplicates();
    return syyt;
}

QString ilmoitusEiKaytossaTeksti()
{
    const QStringList syyt = ilmoitusEiKaytossaSyyt();
    if( !syyt.isEmpty() ) {
        QStringList rivit;
        rivit << AlvIlmoitusDialog::tr("Sähköinen ilmoittaminen ei ole vielä käytettävissä.");
        for( const QString& syy : syyt ) {
            rivit << QString::fromUtf8("• %1").arg(syy);
        }
        return rivit.join('\n');
    }

    return AlvIlmoitusDialog::tr(
        "Kun varmenne, valtuutus ja verotiedot on otettu käyttöön, sähköistä ilmoittamista voi käyttää.\n"
        "Jos ilmoittaminen ei vielä onnistu, syynä on yleensä varmenteen voimaantulo, valtuuden päivittyminen tai verottajan rajapinnan tilanne.\n"
        "Odota hetki ja avaa tämä ikkuna uudelleen.");
}
}

AlvIlmoitusDialog::AlvIlmoitusDialog(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::AlvIlmoitusDialog)
{
    setAttribute(Qt::WA_DeleteOnClose);
    ui->setupUi(this);
    connect(ui->buttonBox, &QDialogButtonBox::helpRequested, [] { kp()->ohje("alv/ilmoitus/");});

    ui->puhelinEdit->setValidator(new QRegularExpressionValidator(QRegularExpression("\\+\\d+")));

    connect( ui->yhteysEdit, &QLineEdit::textEdited, this, &AlvIlmoitusDialog::tarkastaKelpo);
    connect( ui->puhelinEdit, &QLineEdit::textEdited, this, &AlvIlmoitusDialog::tarkastaKelpo);
    connect( ui->ilmoitaGroup, &QGroupBox::toggled, this, &AlvIlmoitusDialog::tarkastaKelpo);

    connect( ui->alaLvEdit, &KpEuroEdit::textEdited, this, &AlvIlmoitusDialog::paivitaHuojennus);
    connect( ui->alaVeroEdit, &KpEuroEdit::textEdited, this, &AlvIlmoitusDialog::paivitaHuojennus);


    ui->korjausCombo->addItem(tr("Laskuvirhe"), "CLC");
    ui->korjausCombo->addItem(tr("Oikeuskäytännön muutos"),"LGL");
    ui->korjausCombo->addItem(tr("Verotarkastuksessa saatu ohjaus"),"TXA");
    ui->korjausCombo->addItem(tr("Laintulkintavirhe"), "LAW");
}

AlvIlmoitusDialog::~AlvIlmoitusDialog()
{
    delete ui;
}

void AlvIlmoitusDialog::changeEvent(QEvent *event)
{
    QDialog::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        ui->retranslateUi(this);
        paivitaKorjausSyyt();
        paivitaHuojennus();
        paivitaIlmoitusSaatavuus(ui->ilmoitaGroup->isEnabled());
        tarkastaKelpo();
    }
}

void AlvIlmoitusDialog::paivitaKorjausSyyt()
{
    const QVariant currentCode = ui->korjausCombo->currentData();
    ui->korjausCombo->clear();
    ui->korjausCombo->addItem(tr("Laskuvirhe"), "CLC");
    ui->korjausCombo->addItem(tr("Oikeuskäytännön muutos"), "LGL");
    ui->korjausCombo->addItem(tr("Verotarkastuksessa saatu ohjaus"), "TXA");
    ui->korjausCombo->addItem(tr("Laintulkintavirhe"), "LAW");
    const int index = ui->korjausCombo->findData(currentCode);
    if( index >= 0 ) {
        ui->korjausCombo->setCurrentIndex(index);
    }
}

void AlvIlmoitusDialog::asetaLahetys(bool lahetys, const QString& korjausKoodi)
{
    lahetys_ = lahetys;
    korjausKoodi_ = lahetys ? korjausKoodi : QString();
}

void AlvIlmoitusDialog::paivitaIlmoitusSaatavuus(bool ilmoitusKaytossa)
{
    // Lähetys verottajalle vain ALV-sivun "Lähetä sähköisesti" -napin kautta
    // (lahetys_). Uutta laskelmaa laadittaessa dialogi vain tallentaa
    // alv-laskelman paikallisesti.
    const bool lahetetaan = lahetys_ && ilmoitusKaytossa;
    ui->ilmoitaGroup->setVisible( lahetetaan );
    ui->ilmoitaGroup->setEnabled( lahetetaan );
    ui->ilmoitaGroup->setChecked( lahetetaan );
    ui->ilmoitaItseLabel->setVisible( lahetys_ && !ilmoitusKaytossa );
    ui->ilmoitaGroup->setToolTip( QString() );

    if( lahetetaan )
        taytaYhteystiedot(ui->yhteysEdit, ui->puhelinEdit, [this] { tarkastaKelpo(); });
}

namespace {
// Puhelinnumero kansainväliseen muotoon (+358...), jonka validaattori "\+\d+"
// hyväksyy; tunnistamaton muoto -> tyhjä
QString kansainvalinenPuhelin(const QString& numero)
{
    QString n;
    for( const QChar& c : numero.trimmed())
        if( c.isDigit() || c == QLatin1Char('+')) n.append(c);
    if( n.startsWith(QLatin1String("00"))) n = QLatin1Char('+') + n.mid(2);
    else if( n.startsWith(QLatin1Char('0'))) n = QLatin1String("+358") + n.mid(1);
    static const QRegularExpression kelpo(QStringLiteral("^\\+\\d{6,}$"));
    return kelpo.match(n).hasMatch() ? n : QString();
}

bool tyhjaYhteys(const QLineEdit* e)
{
    const QString t = e->text().trimmed();
    return t.isEmpty() || t == QLatin1String("+358");
}

void taytaTyhja(QLineEdit* e, const QString& arvo)
{
    if( e && tyhjaYhteys(e) && !arvo.trimmed().isEmpty())
        e->setText(arvo.trimmed());
}
}

void AlvIlmoitusDialog::taytaYhteystiedot(QLineEdit *nimi, QLineEdit *puhelin, std::function<void ()> muuttui)
{
    taytaTyhja(nimi, kp()->asetukset()->asetus(AsetusModel::VeroYhteysHenkilo));
    taytaTyhja(puhelin, kansainvalinenPuhelin(kp()->asetukset()->asetus(AsetusModel::VeroYhteysPuhelin)));
    taytaTyhja(puhelin, kansainvalinenPuhelin(kp()->asetukset()->asetus(AsetusModel::Puhelin)));
    // Validaattori "\+\d+" hylkää numeron ilman +-merkkiä: tyhjä kenttä alustetaan +358
    if( puhelin->text().trimmed().isEmpty())
        puhelin->setText(QStringLiteral("+358"));
    if( muuttui ) muuttui();

    if( !tyhjaYhteys(nimi) && !tyhjaYhteys(puhelin))
        return;
    // Pilven oletusyhteystieto (palvelin ilman reittiä -> virhe ohitetaan)
    KpKysely* kysely = kpk(QStringLiteral("/alv/default-contact"));
    if( !kysely )
        return;
    QPointer<QLineEdit> pNimi(nimi), pPuhelin(puhelin);
    QObject::connect( kysely, &KpKysely::vastaus, nimi, [pNimi, pPuhelin, muuttui] (QVariant* data) {
        QVariantMap map = data ? data->toMap() : QVariantMap();
        if( map.contains(QStringLiteral("contact")))
            map = map.value(QStringLiteral("contact")).toMap();
        if( pNimi ) taytaTyhja(pNimi, map.value(QStringLiteral("person")).toString());
        if( pPuhelin ) taytaTyhja(pPuhelin, kansainvalinenPuhelin(map.value(QStringLiteral("phone")).toString()));
        if( muuttui && pNimi && pPuhelin ) muuttui();
    });
    kysely->kysy();
}


void AlvIlmoitusDialog::accept()
{
    // Verottajalle lähetettyä ilmoitusta ei voi perua: korjaus tehdään aina
    // uudella korvaavalla ilmoituksella, joka korvaa aiemman kokonaan.
    // Kysytään ennen kuin laskelmaa muutetaan, jotta peruminen jättää
    // dialogin ennalleen.
    if( ui->ilmoitaGroup->isChecked() ) {
        const bool korvaava = !korjausKoodi_.isEmpty();
        const QString otsikko = korvaava
                ? tr("Lähetä korvaava alv-ilmoitus verottajalle")
                : tr("Lähetä alv-ilmoitus verottajalle");
        const QString teksti = korvaava
                ? tr("Tämä korvaava ilmoitus korvaa kauden aiemman alv-ilmoituksen kokonaan. "
                     "Lähetettyä ilmoitusta ei voi perua.\n\n"
                     "Lähetetäänkö korvaava ilmoitus verottajalle?")
                : tr("Lähetettyä alv-ilmoitusta ei voi perua. Jos ilmoitusta täytyy myöhemmin korjata, "
                     "samalle kaudelle annetaan uusi korvaava ilmoitus, joka korvaa aiemman ilmoituksen kokonaan.\n\n"
                     "Lähetetäänkö ilmoitus verottajalle?");
        if( QMessageBox::question(this, otsikko, teksti,
                                  QMessageBox::Yes | QMessageBox::Cancel,
                                  QMessageBox::Cancel) != QMessageBox::Yes ) {
            return;
        }
    }

    kp()->asetukset()->aseta(AsetusModel::VeroYhteysHenkilo, ui->yhteysEdit->text());
    kp()->asetukset()->aseta(AsetusModel::VeroYhteysPuhelin, ui->puhelinEdit->text());

    bool huojennusRuksattu = ui->alarajaGroup->isChecked();

    // Korjataan huojennukseen syötetyt lukemat. Jos ei ruksattu, nollat
    laskelma_->korjaaHuojennus( huojennusRuksattu ? ui->alaLvEdit->euro() : Euro::Zero,
                                huojennusRuksattu ? ui->alaVeroEdit->euro() : Euro::Zero);
    laskelma_->kirjoitaLaskelma();

    // laskuVirhe on kytkettävä ennen kirjaaVerot()/kirjaaHuojennus()-kutsuja,
    // koska ne emittoivat sen synkronisesti jos joku roolitili (esim.
    // VerovelkaTili) puuttuu asetuksista -- taustalla ei enää arvata tiliä
    // tililuettelon tyyppimerkinnän perusteella, koska backend on ainoa
    // totuuden lähde roolitilien osoittamiselle.
    connect( laskelma_, &AlvLaskelma::laskuVirhe, this, [this](const QString& selitys) {
        QMessageBox::critical(this, tr("Arvonlisäveroilmoitusta ei voida tallentaa"), selitys);
    });

    laskelma_->kirjaaVerot();
    laskelma_->kirjaaHuojennus();

    if( laskelma_->onkoRoolitiliVirheita() ) {
        // Puuttuva roolitili on jo ilmoitettu käyttäjälle laskuVirhe():n
        // kautta yllä -- ei jatketa tositteen kirjoittamiseen/tallennukseen
        // puutteellisilla tiedoilla.
        return;
    }

    laskelma_->valmisteleTosite();

    connect( laskelma_, &AlvLaskelma::tallennettu, this, &AlvIlmoitusDialog::laskemaTallennettu);
    connect( laskelma_, &AlvLaskelma::ilmoitusVirhe, this, &AlvIlmoitusDialog::ilmoitusVirhe);
    connect( laskelma_, &AlvLaskelma::tallennusVirhe, this, &AlvIlmoitusDialog::tallennusVirhe);


    // odotusKursori(true) must be set before tallenna()/ilmoitaJaTallenna(),
    // since either can complete synchronously and emit tallennettu()/
    // ilmoitusVirhe() right away; those handlers call odotusKursori(false),
    // which would otherwise run before the matching true and leave the
    // wait cursor stuck on.
    kp()->odotusKursori(true);
    ui->buttonBox->setEnabled(false);

    if( ui->ilmoitaGroup->isChecked() ) {
        laskelma_->ilmoitaJaTallenna( korjausKoodi_ );
    } else {
        laskelma_->tallennaLaskelma();
    }

    qApp->processEvents();
}

void AlvIlmoitusDialog::reject()
{
    laskelma_->deleteLater();
    laskelma_ = nullptr;
    QDialog::reject();
}


void AlvIlmoitusDialog::otsikko(const QString &teksti)
{
    RaporttiRivi rivi;
    kirjoittaja->lisaaRivi();
    rivi.lisaa(teksti);
    rivi.lihavoi();
    kirjoittaja->lisaaRivi(rivi);
}

void AlvIlmoitusDialog::luku(const QString &nimike, qlonglong senttia, bool viiva)
{
    RaporttiRivi rivi;
    rivi.lisaa(nimike);
    rivi.lisaa( senttia ,true);
    if( viiva )
        rivi.viivaYlle(true);
    kirjoittaja->lisaaRivi(rivi);
}

void AlvIlmoitusDialog::tarkastaKelpo()
{
    bool kelpo =
            !ui->ilmoitaGroup->isChecked() ||
            ( ui->yhteysEdit->text().length() > 4 &&
            ui->puhelinEdit->text().length() > 8 );
    ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(kelpo);
}

void AlvIlmoitusDialog::paivitaHuojennus()
{
    Euro huojennus = laskelma_->huojennuksenMaara(ui->alaLvEdit->euro(), ui->alaVeroEdit->euro());
    if( huojennus ) {
        ui->maaraLabel->setText( huojennus.display(true));
    } else {
        ui->maaraLabel->setText( tr("Ei oikeuta alarajahuojennukseen"));
    }

}

void AlvIlmoitusDialog::sovitaNaytolle()
{
    QScreen* naytto = screen();
    if( !naytto && parentWidget() )
        naytto = parentWidget()->screen();
    if( !naytto )
        naytto = QGuiApplication::primaryScreen();
    if( !naytto )
        return;

    const QRect kaytettavaAlue = naytto->availableGeometry().adjusted(20, 20, -20, -20);

    const QMargins marginaalit = ui->verticalLayout_2->contentsMargins();
    int varattuKorkeus = marginaalit.top() + marginaalit.bottom();
    int nakyviaRiveja = 0;
    const QList<QWidget*> muutWidgetit = {
        ui->ylaLabel,
        ui->alarajaGroup,
        ui->ilmoitaGroup,
        ui->ilmoitaItseLabel,
        ui->buttonBox
    };
    for( QWidget* widget : muutWidgetit ) {
        if( widget->isVisible() ) {
            varattuKorkeus += widget->sizeHint().height();
            ++nakyviaRiveja;
        }
    }
    if( nakyviaRiveja > 0 )
        varattuKorkeus += ui->verticalLayout_2->spacing() * nakyviaRiveja;

    const int selaimenMaksimi = qMax(160, kaytettavaAlue.height() - varattuKorkeus);
    esikatselu()->setMinimumHeight(120);
    esikatselu()->setMaximumHeight(selaimenMaksimi);
    setMaximumHeight(kaytettavaAlue.height());

    adjustSize();
    resize(qMin(width(), kaytettavaAlue.width()), qMin(height(), kaytettavaAlue.height()));

    QRect uusiGeometria = geometry();
    if( uusiGeometria.right() > kaytettavaAlue.right() )
        uusiGeometria.moveRight(kaytettavaAlue.right());
    if( uusiGeometria.left() < kaytettavaAlue.left() )
        uusiGeometria.moveLeft(kaytettavaAlue.left());
    if( uusiGeometria.bottom() > kaytettavaAlue.bottom() )
        uusiGeometria.moveBottom(kaytettavaAlue.bottom());
    if( uusiGeometria.top() < kaytettavaAlue.top() )
        uusiGeometria.moveTop(kaytettavaAlue.top());
    setGeometry(uusiGeometria);
}

void AlvIlmoitusDialog::tallennusVirhe(const QString &koodi)
{
    kp()->odotusKursori(false);
    // Palvelin estää tallentamasta lähettämätöntä ilmoitusta kaudelle, jolta
    // on jo lähetetty ilmoitus Verohallintoon -- ei yritetä uudelleen
    const QString viesti = koodi == QStringLiteral("alv_return_unfiled_after_filed")
        ? tr("Tältä kaudelta on jo annettu ilmoitus Verohallintoon. "
             "Muutokset tehdään korjausilmoituksella.")
        : tr("Alv-laskelman tallentaminen epäonnistui (%1).").arg(koodi);
    QMessageBox::critical(this, tr("Alv-laskelman tallentaminen"), viesti);
    ui->buttonBox->setEnabled(true);
}

void AlvIlmoitusDialog::ilmoitusVirhe(const QString &koodi, const QString &viesti)
{
    kp()->odotusKursori(false);
    // Palvelin ei lähettänyt ilmoitusta, koska kausi ei vastaa kirjanpidon
    // alv-kauden asetusta: kyse ei ole Verohallinnon hylkäyksestä
    if( koodi == QStringLiteral("VAT_PERIOD_SETTINGS_MISMATCH")) {
        QMessageBox::warning(this, tr("Alv-kausi ei vastaa asetuksia"), viesti);
        ui->buttonBox->setEnabled(true);
        return;
    }
    // Edellinen yritys tältä kaudelta jäi ilman Verohallinnon vastausta: ei
    // lähetetä uudelleen sokkona, vaan käyttäjä tarkistaa ensin OmaVerosta
    if( koodi == QStringLiteral("OUTCOME_UNKNOWN_CONFIRM_REQUIRED")) {
        QMessageBox kysymys(QMessageBox::Warning, tr("Edellisen ilmoituksen tila ei ole tiedossa"),
            tr("Tämän kauden edellinen alv-ilmoitus lähetettiin, mutta Verohallinnolta ei saatu vastausta. "
               "Ilmoitus on voinut mennä perille.\n\n"
               "Tarkista OmaVerosta, onko kauden ilmoitus vastaanotettu. Lähetä uudelleen vain, "
               "jos ilmoitusta ei ole vastaanotettu, ettei kautta ilmoiteta kahdesti."),
            QMessageBox::NoButton, this);
        QPushButton* laheta = kysymys.addButton(tr("Ei vastaanotettu, lähetä uudelleen"), QMessageBox::AcceptRole);
        kysymys.addButton(tr("Tarkistan ensin"), QMessageBox::RejectRole);
        kysymys.exec();
        if( kysymys.clickedButton() == laheta && laskelma_ ) {
            kp()->odotusKursori(true);
            laskelma_->ilmoitaJaTallenna( korjausKoodi_, true );
            return;
        }
        ui->buttonBox->setEnabled(true);
        return;
    }
    if( koodi == QStringLiteral("VAT_PERIOD_RANGE_MISMATCH")) {
        QMessageBox::warning(this, tr("Alv-kausi ei vastaa asetuksia"),
            tr("Ilmoitettavan aikavälin pitää olla asetusten mukainen koko alv-kausi. "
               "Tarkista alv-kausi asetuksista ja valitse kausi alv-sivun kausivalinnasta."));
        ui->buttonBox->setEnabled(true);
        return;
    }
    QMessageBox::critical(this, tr("Virhe ilmoittamisessa"),
                          tr("Alv-ilmoituksen toimittaminen verottajalle epäonnistui.\n") +
                          QString("%1\n(%2)").arg( viesti, koodi ) );
    ui->buttonBox->setEnabled(true);
}


QWidget *AlvIlmoitusDialog::esikatselu() const
{
    return esikatselu_ ? esikatselu_ : static_cast<QWidget*>(ui->ilmoitusBrowser);
}

void AlvIlmoitusDialog::naytaLaskelma(RaportinKirjoittaja rk)
{
    laskelma_ = qobject_cast<AlvLaskelma*>( sender() );
    // Sama Chromium-renderöinti kuin raporttinäytössä ja tallennetussa
    // PDF:ssä (QTextBrowser rivitti pitkät sanat kirjain kerrallaan).
    if( !esikatselu_ ) {
        QWebEngineView* nakyma = new QWebEngineView(this);
        lukitseZoom(nakyma);
        nakyma->setMinimumSize(ui->ilmoitusBrowser->minimumSize());
        nakyma->setSizePolicy(ui->ilmoitusBrowser->sizePolicy());
        layout()->replaceWidget(ui->ilmoitusBrowser, nakyma);
        ui->ilmoitusBrowser->hide();
        esikatselu_ = nakyma;
    }
    static_cast<QWebEngineView*>(esikatselu_)->setHtml( rk.html() );

    ui->alarajaGroup->setVisible( laskelma_->huojennusAika() );
    ui->alarajaGroup->setChecked( laskelma_->huojennus());
    ui->alaLvEdit->setEuro( laskelma_->liikevaihto() );
    ui->alaVeroEdit->setEuro( laskelma_->verohuojennukseen() );
    if( laskelma_->liikevaihto()) paivitaHuojennus();

    QPushButton* avaa = ui->buttonBox->addButton(tr("Tulosta"), QDialogButtonBox::ApplyRole);
    avaa->setIcon(QIcon(":/pic/lucide/printer.svg"));
    connect( avaa, &QPushButton::clicked, [rk] {NaytinIkkuna::naytaRaportti(rk);});

    // Gate A: the certificate is usable. AlvKaudet::alvIlmoitusKaytossa() only
    // flips true once every /info/periods/<year> call has returned -- one
    // failing year (e.g. a transient Verohallinto-interface error) used to
    // leave it false even though the certificate itself is fine. Trust the
    // /cert result (VeroVarmenneTila::isValid() -> "OK"/"OF") as an equal
    // primary signal so a period-fetch hiccup no longer blocks filing.
    VeroVarmenneTila* varmenne = kp()->alvIlmoitukset()->varmenneTila();
    bool varmenneKaytossa = kp()->alvIlmoitukset()->kaudet()->alvIlmoitusKaytossa() ||
                            ( varmenne && varmenne->isValid() );

    // Gate B: practice ("harjoitus") books are blocked from electronic filing.
    // TODO(product): a practice book that has been switched to the Vero test
    // certificate + test API should be allowed to submit to the test
    // environment; that needs a test-environment flag on /cert first.
    bool ilmoitusKaytossa = varmenneKaytossa && !kp()->onkoHarjoitus();

    paivitaIlmoitusSaatavuus(ilmoitusKaytossa);

    // Korvaavan ilmoituksen syy valitaan jo ALV-sivulla ennen tätä dialogia
    // (AlvSivu::laheteSahkoisesti()), joten sitä ei kysytä uudelleen.
    ui->korjausCombo->setVisible(false);
    ui->korjausLabel->setVisible(false);
    if( !korjausKoodi_.isEmpty())
        ui->ilmoitaGroup->setTitle(tr("Lähetä korvaava alv-ilmoitus verottajalle"));
    else if( laskelma_->onNollailmoitus()) {
        ui->ilmoitaGroup->setTitle(tr("Lähetä nollailmoitus (ei toimintaa) verottajalle"));
        QLabel* nollaInfo = new QLabel(
            tr("Kaudella ei ole arvonlisäverotapahtumia, joten ilmoitus annetaan "
               "nollailmoituksena (Ei toimintaa).") + QStringLiteral("\n") +
            tr("Ilmoitus on annettava joka kaudelta myös toiminnan tauon aikana. "
               "Muista myös tulorekisterin palkkailmoitukset."), ui->ilmoitaGroup);
        nollaInfo->setWordWrap(true);
        if( auto* lomake = qobject_cast<QFormLayout*>(ui->ilmoitaGroup->layout()))
            lomake->insertRow(0, nollaInfo);
    }
    tarkastaKelpo();

    show();
    sovitaNaytolle();
}

void AlvIlmoitusDialog::laskemaTallennettu()
{
    kp()->odotusKursori(false);
    if( ui->ilmoitaGroup->isVisible() && !ui->ilmoitaGroup->isChecked()) {
        QMessageBox::information(this, tr("Arvonlisäverolaskelma tallennettu"),
                                 tr("Et valinnut ilmoittamista verottajalle rajapinnan kautta") + "\n" +
                                 tr("Huolehdi ilmoittamisesta verottajalle esimerkiksi OmaVerossa."));
    } else if( ui->ilmoitaGroup->isChecked()) {
        // Palvelin kertoo käsittelyajasta (n. 3 arkipäivää ennen kuin ilmoitus
        // näkyy OmaVerossa), jottei käyttäjä luule lähetyksen epäonnistuneen
        const QString huomautus = laskelma_->ilmoituksenHuomautus();
        if( !huomautus.isEmpty())
            QMessageBox::information(this, tr("Arvonlisäveroilmoitus annettu"), huomautus);
        else
            emit kp()->onni(tr("Arvonlisäveroilmoitus annettu"));
    } else {
        emit kp()->onni(tr("Arvonlisäverolaskelma tallennettu."));
    }

    laskelma_->deleteLater();
    QDialog::accept();
}

