#include "eumyyntiyhteenvetodialogi.h"
#include "alvilmoitusdialog.h"
#include "ui_alvilmoitusdialog.h"
#include "db/kirjanpito.h"
#include "naytin/naytinikkuna.h"

#include "alvilmoitustenmodel.h"
#include "alvkaudet.h"
#include "verovarmennetila.h"
#include "veroilmoitusvirhe.h"
#include "model/tosite.h"
#include "liite/liitteetmodel.h"
#include "db/tositetyyppimodel.h"
#include "pilvi/pilvimodel.h"

#include <QRegularExpressionValidator>

#include <QDate>
#include <QPushButton>
#include <QMessageBox>
#include <QGuiApplication>
#include <QList>
#include <QMargins>
#include <QRect>
#include <QScreen>

namespace {
QStringList ilmoitusEiKaytossaSyyt()
{
    QStringList syyt;

    if( !kp()->pilvi() || kp()->pilvi()->service("vero").trimmed().isEmpty() ) {
        syyt << EuMyyntiYhteenvetoDialogi::tr("Pilven veroilmoituspalvelua ei ole liitetty tähän kirjanpitoon.");
    }

    if( !kp()->asetukset()->onko(AsetusModel::AlvVelvollinen) ) {
        syyt << EuMyyntiYhteenvetoDialogi::tr("Kirjanpitoa ei ole merkitty arvonlisäverovelvolliseksi.");
    }

    const int alvKausi = kp()->asetukset()->luku(AsetusModel::AlvKausi);
    if( alvKausi != 1 && alvKausi != 3 && alvKausi != 12 ) {
        syyt << EuMyyntiYhteenvetoDialogi::tr("ALV-verokausi puuttuu tai on virheellinen.");
    }

    if( !kp()->asetukset()->pvm(AsetusModel::AlvAlkaa).isValid() ) {
        syyt << EuMyyntiYhteenvetoDialogi::tr("ALV:n alkamispäivä puuttuu.");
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
        syyt << EuMyyntiYhteenvetoDialogi::tr("Verottajan valtuus tai veroasioinnin tiedot eivät ole vielä voimassa.");
    } else if( virhekoodi == "VAT101" ) {
        syyt << EuMyyntiYhteenvetoDialogi::tr("Yritystä ei ole merkitty ALV-rekisteriin.");
    } else if( virhekoodi == "1103" ) {
        syyt << EuMyyntiYhteenvetoDialogi::tr("Y-tunnus on virheellinen tai puuttuu.");
    } else if( virhekoodi == "1005" ) {
        syyt << EuMyyntiYhteenvetoDialogi::tr("ALV-kausia ei saatu haettua Verohallinnolta juuri nyt.");
    } else if( !virhekoodi.isEmpty() ) {
        syyt << EuMyyntiYhteenvetoDialogi::tr("ALV-kausien haku epäonnistui (virhekoodi %1).").arg(virhekoodi);
    }

    syyt.removeDuplicates();
    return syyt;
}

QString ilmoitusEiKaytossaTeksti()
{
    const QStringList syyt = ilmoitusEiKaytossaSyyt();
    if( !syyt.isEmpty() ) {
        QStringList rivit;
        rivit << EuMyyntiYhteenvetoDialogi::tr("Sähköinen ilmoittaminen ei ole vielä käytettävissä.");
        for( const QString& syy : syyt ) {
            rivit << QString::fromUtf8("• %1").arg(syy);
        }
        return rivit.join('\n');
    }

    return EuMyyntiYhteenvetoDialogi::tr(
        "Kun varmenne, valtuutus ja verotiedot on otettu käyttöön, sähköistä ilmoittamista voi käyttää.\n"
        "Jos ilmoittaminen ei vielä onnistu, syynä on yleensä varmenteen voimaantulo, valtuuden päivittyminen tai verottajan rajapinnan tilanne.\n"
        "Odota hetki ja avaa tämä ikkuna uudelleen.");
}

}

EuMyyntiYhteenvetoDialogi::EuMyyntiYhteenvetoDialogi(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::AlvIlmoitusDialog)

{
    setAttribute(Qt::WA_DeleteOnClose);
    ui->setupUi(this);

    connect(ui->buttonBox, &QDialogButtonBox::helpRequested, [] { kp()->ohje("alv/ilmoitus/");});
    ui->puhelinEdit->setValidator(new QRegularExpressionValidator(QRegularExpression("\\+\\d+")));
    ui->korjausLabel->hide();
    ui->korjausCombo->hide();
    ui->alarajaGroup->hide();

    QPushButton* avaa = ui->buttonBox->addButton(tr("Tulosta"), QDialogButtonBox::ApplyRole);
    avaa->setIcon(QIcon(":/pic/lucide/printer.svg"));
    connect( avaa, &QPushButton::clicked, this, [this] {NaytinIkkuna::naytaRaportti(this->rk);});

    connect( ui->yhteysEdit, &QLineEdit::textEdited, this, &EuMyyntiYhteenvetoDialogi::tarkastaKelpo);
    connect( ui->puhelinEdit, &QLineEdit::textEdited, this, &EuMyyntiYhteenvetoDialogi::tarkastaKelpo);
    connect( ui->ilmoitaGroup, &QGroupBox::toggled, this, &EuMyyntiYhteenvetoDialogi::tarkastaKelpo);
}

EuMyyntiYhteenvetoDialogi::~EuMyyntiYhteenvetoDialogi()
{
    delete ui;
}

void EuMyyntiYhteenvetoDialogi::paivitaIlmoitusSaatavuus(bool ilmoitusKaytossa)
{
    ui->ilmoitaGroup->setVisible( true );
    ui->ilmoitaGroup->setEnabled( ilmoitusKaytossa );
    ui->ilmoitaGroup->setChecked( ilmoitusKaytossa );

    const QString ohje = ilmoitusEiKaytossaTeksti();
    ui->ilmoitaItseLabel->setVisible( !ilmoitusKaytossa );
    ui->ilmoitaItseLabel->setText( ohje );
    ui->ilmoitaGroup->setToolTip( ilmoitusKaytossa ? QString() : ohje );
}

void EuMyyntiYhteenvetoDialogi::changeEvent(QEvent *event)
{
    QDialog::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        ui->retranslateUi(this);
        alusta();
        ui->ilmoitusBrowser->setHtml(rk.html());
        paivitaIlmoitusSaatavuus(ui->ilmoitaGroup->isEnabled());
        tarkastaKelpo();
    }
}

void EuMyyntiYhteenvetoDialogi::tarkastaKelpo()
{
    bool kelpo =
        !ui->ilmoitaGroup->isChecked() ||
        ( ui->yhteysEdit->text().length() > 4 &&
         ui->puhelinEdit->text().length() > 8 );
    ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(kelpo);
}

void EuMyyntiYhteenvetoDialogi::accept()
{
    ui->buttonBox->setEnabled(false);
    kp()->odotusKursori(true);

    tosite_ = new Tosite(this);

    if( ui->ilmoitaGroup->isChecked())
    {
        kp()->asetukset()->aseta(AsetusModel::VeroYhteysHenkilo, ui->yhteysEdit->text());
        kp()->asetukset()->aseta(AsetusModel::VeroYhteysPuhelin, ui->puhelinEdit->text());

        ilmoita();
    } else {
        tallennaTosite();
    }

}

void EuMyyntiYhteenvetoDialogi::ilmoita()
{
    QVariantMap payload(data_);
    // Korvaava ilmoitus on muodoltaan sama kuin alkuperäinen (VSRALVYV:ssä ei
    // ole korjausmerkintää), joten sisäinen merkintä ei lähde palvelimelle
    payload.remove("korjaus");

    payload.insert("person", kp()->asetukset()->asetus(AsetusModel::VeroYhteysHenkilo));
    payload.insert("phone", kp()->asetukset()->asetus(AsetusModel::VeroYhteysPuhelin));

    QString url = QString("%1/vateu").arg( kp()->pilvi()->service("vero") );
    KpKysely* kysymys = kpk(url, KpKysely::POST);
    connect( kysymys, &KpKysely::vastaus, this, &EuMyyntiYhteenvetoDialogi::ilmoitettu);
    connect( kysymys, &KpKysely::virhe, this, [this] (int koodi, const QString& selite, const QVariant& vastaus) {
        this->ilmoitusVirhe(QString::number(koodi), veroIlmoituksenVirheteksti(vastaus, selite));
    });

    kysymys->kysy(payload);
}

void EuMyyntiYhteenvetoDialogi::ilmoitettu(QVariant *data)
{
    // Tässä tallennetaan ilmoituksen tunniste jne.
    const QVariantMap map = data->toMap();
    const QString status = map.value("status").toString();

    if( status == "OK") {
        QVariantMap alvdata;
        alvdata.insert("apiid", map.value("id").toString());
        alvdata.insert("apidate", map.value("timestamp").toString());
        tosite_->setData(Tosite::ALV, alvdata);

        rk.lisaaTyhjaRivi();
        RaporttiRivi apiInfo;
        apiInfo.lisaa(tr("Ilmoitettu rajapinnan kautta"));
        apiInfo.lisaa(map.value("timestamp").toString(), 3);
        rk.lisaaRivi(apiInfo);
        RaporttiRivi apiId;
        apiId.lisaa("");
        apiId.lisaa(map.value("id").toString(),3);
        rk.lisaaRivi(apiId);

        tallennaTosite();
    } else {
        ilmoitusVirhe(map.value("ErrorCode").toString(), map.value("ErrorText").toString());
    }
}

void EuMyyntiYhteenvetoDialogi::ilmoitusVirhe(const QString &koodi, const QString &viesti)
{
    kp()->odotusKursori(false);
    QMessageBox::critical(this, tr("Virhe ilmoittamisessa"),
                          tr("Alv-ilmoituksen toimittaminen verottajalle epäonnistui.\n") +
                          QString("%1\n(%2)").arg( viesti, koodi ) );
    ui->buttonBox->setEnabled(true);
}

void EuMyyntiYhteenvetoDialogi::tallennaTosite()
{
    tosite_->asetaPvm( loppupvm_ );
    tosite_->asetaTyyppi( TositeTyyppi::YHTEENVETOILMOITUS );
    tosite_->asetaOtsikko( data_.value("korjaus").toBool()
        ? tr("Yhteisömyynnin yhteenvetoilmoituksen korjaus %1/%2").arg(loppupvm_.month()).arg(loppupvm_.year())
        : tr("Yhteisömyynnin yhteenvetoilmoitus %1/%2").arg(loppupvm_.month()).arg(loppupvm_.year()) );

    tosite_->liitteet()->lisaa( rk.pdf(false, true),
                               QString("eumyynti%2_%1.pdf").arg(loppupvm_.year()).arg(loppupvm_.month()),
                               "yhteisomyynti");

    connect( tosite_, &Tosite::talletettu, this, &EuMyyntiYhteenvetoDialogi::valmis);
    tosite_->tallenna();

}

void EuMyyntiYhteenvetoDialogi::valmis()
{
    kp()->odotusKursori(false);
    emit tallennettu();
    QDialog::accept();
}

void EuMyyntiYhteenvetoDialogi::sovitaNaytolle()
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
    ui->ilmoitusBrowser->setMinimumHeight(120);
    ui->ilmoitusBrowser->setMaximumHeight(selaimenMaksimi);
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

void EuMyyntiYhteenvetoDialogi::naytaIlmoitus(const QVariantMap &data)
{
    data_ = data;
    alusta();

    ui->ilmoitusBrowser->setHtml( rk.html() );

    // Trust the /cert result as an equal signal to the period fetch -- see
    // AlvIlmoitusDialog::naytaLaskelma for why.
    VeroVarmenneTila* varmenne = kp()->alvIlmoitukset()->varmenneTila();
    bool varmenneKaytossa = kp()->alvIlmoitukset()->kaudet()->alvIlmoitusKaytossa() ||
                            ( varmenne && varmenne->isValid() );
    bool ilmoitusKaytossa = varmenneKaytossa && !kp()->onkoHarjoitus();

    paivitaIlmoitusSaatavuus(ilmoitusKaytossa);

    ui->yhteysEdit->clear();
    ui->puhelinEdit->clear();
    AlvIlmoitusDialog::taytaYhteystiedot(ui->yhteysEdit, ui->puhelinEdit, [this] { tarkastaKelpo(); });

    tarkastaKelpo();
    show();
    sovitaNaytolle();

}

void EuMyyntiYhteenvetoDialogi::alusta()
{
    loppupvm_ = data_.value("pvm").toDate();

    const bool korjaus = data_.value("korjaus").toBool();
    ui->ylaLabel->setText( korjaus
        ? tr("Korvaava ilmoitus annetaan vain niistä asiakkaista, joiden tiedot ovat muuttuneet. Asiakas, jonka myynti on 0,00, poistetaan ilmoitukselta. Korjauksesta ei peritä myöhästymismaksua.")
        : tr("Yhteisömyynti-ilmoitus annetaan kirjanpidossa olevien tietojen mukaisesti, asiakkaan tietoihin syötettyjen alv-tunnusten mukaisesti"));

    rk.asetaKausiteksti( QString("%1 / %2").arg(loppupvm_.month()).arg(loppupvm_.year()) );
    rk.asetaOtsikko( korjaus ? tr("YHTEISÖMYYNNIN YHTEENVETOILMOITUKSEN KORJAUS")
                             : tr("YHTEISÖMYYNNIN YHTEENVETOILMOITUS"));

    rk.lisaaVenyvaSarake();
    rk.lisaaSarake("DK12345678901234567890");
    rk.lisaaEurosarake();
    rk.lisaaEurosarake();

    RaporttiRivi otsikko;
    otsikko.lisaa(tr("Asiakas"));
    otsikko.lisaa(tr("Alv-tunnus"));
    otsikko.lisaa(tr("Tavaramyynti"));
    otsikko.lisaa(tr("Palvelumyynti"));
    rk.lisaaOtsake(otsikko);

    Euro tavarasumma;
    Euro palvelusumma;

    QVariantList lista = data_.value("ilmoitus").toList();
    for(const auto& item : lista) {
        const QVariantMap map = item.toMap();
        RaporttiRivi rivi;
        Euro tavara = Euro::fromString( map.value("tavara").toString() );
        Euro palvelu = Euro::fromString( map.value("palvelu").toString() );

        const QString nimi = map.value("nimi").toString();
        rivi.lisaa( korjaus && !tavara && !palvelu
                    ? tr("%1 (poistetaan ilmoitukselta)").arg(nimi) : nimi );
        rivi.lisaa(map.value("alvtunnus").toString());

        rivi.lisaa( tavara );
        rivi.lisaa( palvelu );

        tavarasumma += tavara;
        palvelusumma += palvelu;

        rk.lisaaRivi(rivi);
    }

    rk.lisaaTyhjaRivi();
    RaporttiRivi summaRivi;

    summaRivi.lisaa(tr("Yhteensä"), 2);
    summaRivi.lisaa( tavarasumma, true);
    summaRivi.lisaa( palvelusumma,true);
    summaRivi.viivaYlle(true);

    rk.lisaaRivi( summaRivi );

}
