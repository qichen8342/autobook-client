#include "debugtrace.h"
#include "pvmraporttiwidget.h"

#include "ui_paivakirja.h"
#include "db/kirjanpito.h"
#include "eranselvittaja/eranselvitys.h"
#include "pilvi/pilvimodel.h"

#include "kieli/kielet.h"
#include <QComboBox>


PvmRaporttiWidget::PvmRaporttiWidget(const QString &tyyppi) :
    RaporttiWidget(nullptr), tyyppi_(tyyppi)
{
    ui = new Ui::Paivakirja;
    ui->setupUi(raporttiWidget);
	if (ui->kieliCombo) ui->kieliCombo->setProperty("affectUi", false);

    if( tyyppi_ == QLatin1String("myynti") ) {
        // Lasketaan laskutositteiden liikevaihtoviennneistä: mukana ovat sekä
        // AutoBookilla laaditut että tuodut laskut, kukin vain kerran
        ryhmittelyCombo_ = new QComboBox(raporttiWidget);
        ryhmittelyCombo_->addItem(tr("Tulotili"), QStringLiteral("tili"));
        ryhmittelyCombo_->addItem(tr("Asiakas"), QStringLiteral("asiakas"));
        const int i = ryhmittelyCombo_->findData(kp()->raporttiValinnat()->arvo(RaporttiValinnat::MyyntiRyhmittely).toString());
        ryhmittelyCombo_->setCurrentIndex(i > -1 ? i : 0);
        ui->formLayout->addRow(tr("Ryhmittely"), ryhmittelyCombo_);
    }


    lataa();
    piilotaTarpeettomat();
}

PvmRaporttiWidget::~PvmRaporttiWidget()
{
    delete ui;
}

void PvmRaporttiWidget::lataa()
{
    ui->alkupvm->setDate( kp()->raporttiValinnat()->arvo(RaporttiValinnat::AlkuPvm).toDate() );
    ui->loppupvm->setDate( kp()->raporttiValinnat()->arvo(RaporttiValinnat::LoppuPvm).toDate() );
    sidoPvmVali(ui->alkupvm, ui->loppupvm);

    ui->ryhmittelelajeittainCheck->setChecked( kp()->raporttiValinnat()->onko(RaporttiValinnat::RyhmitteleTositelajit) );
    ui->tulostakohdennuksetCheck->setChecked( kp()->raporttiValinnat()->onko(RaporttiValinnat::TulostaKohdennus) );
    ui->tulostasummat->setChecked( kp()->raporttiValinnat()->onko(RaporttiValinnat::TulostaSummarivit));
    ui->kumppaniCheck->setChecked( kp()->raporttiValinnat()->onko(RaporttiValinnat::TulostaKumppani));
    ui->eriPaivatCheck->setChecked( kp()->raporttiValinnat()->onko(RaporttiValinnat::ErittelePaivat));
    ui->piilotaNollaCheck->setChecked( kp()->raporttiValinnat()->onko(RaporttiValinnat::PiilotaNollasaldot) );
    ui->erittelemattomatCheck->setChecked( kp()->raporttiValinnat()->onko(RaporttiValinnat::ErittelemattomienViennit) );
    ui->alvCheck->setChecked( kp()->raporttiValinnat()->onko(RaporttiValinnat::NaytaAlvProsentti) );

    ui->kohdennusCombo->valitseNaytettavat(KohdennusProxyModel::KAIKKI);
    paivita();

    if( !kp()->kohdennukset()->kohdennuksia()) {
        ui->kohdennusCheck->setVisible(false);
        ui->kohdennusCombo->setVisible(false);
    } else {        
        int kohdennus = kp()->raporttiValinnat()->arvo(RaporttiValinnat::Kohdennuksella).toInt();
        ui->kohdennusCheck->setChecked(kohdennus > -1);
        if( kohdennus > -1)
            ui->kohdennusCombo->valitseKohdennus(kohdennus);
    }

    // Always default to the current UI language, not whatever was saved
    // from a previous report -- otherwise this combo (and the report it
    // generates) stays stuck on that old language forever. Same fix as
    // TaseTulosRaportti::paivitaKielet(); the user can still pick a
    // different language here before generating if they want to.
    {
        QString kieli = Kielet::instanssi() ? Kielet::normalizeLang2(Kielet::instanssi()->nykyinen()) : QString();
        if (kieli.isEmpty())
            kieli = Kielet::normalizeLang2(kp()->raporttiValinnat()->arvo(RaporttiValinnat::Kieli).toString());
        ui->kieliCombo->valitse(kieli);
    }
	
	
	
	
    connect( ui->alkupvm, &KpDateEdit::dateChanged, this, &PvmRaporttiWidget::paivita);
    connect( ui->loppupvm, &KpDateEdit::dateChanged, this, &PvmRaporttiWidget::paivita);

    connect( ui->selvittelyNappi, &QPushButton::clicked, this, &PvmRaporttiWidget::taseSelvittely);

}

void PvmRaporttiWidget::paivita()
{
    ui->kohdennusCombo->suodataValilla( ui->alkupvm->date(), ui->loppupvm->date() );


    KpKysely *kysely = kpk("/saldot");
    if( !kysely )
        return;
    kysely->lisaaAttribuutti("alkupvm", ui->alkupvm->date());
    kysely->lisaaAttribuutti("pvm", ui->loppupvm->date());
    connect(kysely, &KpKysely::vastaus, this, &PvmRaporttiWidget::tiliListaSaapuu);
    connect(kysely, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
        qWarning() << "PvmRaporttiWidget: saldojen haku epäonnistui" << koodi << selitys;
    });
    kysely->kysy();
}

void PvmRaporttiWidget::piilotaTarpeettomat()
{
    ui->laatuLabel->hide();
    ui->laatuSlider->hide();
    ui->poimiGroup->hide();

    if( tyyppi() != "paivakirja" && tyyppi() != "tositeluettelo") {
        ui->jarjestysRyhma->hide();
        ui->ryhmittelelajeittainCheck->hide();
        ui->eriPaivatCheck->hide();
    }

    if( tyyppi() != "paakirja") {
        ui->tiliBox->hide();
        ui->tiliCombo->hide();
    }

    if( tyyppi() != "paivakirja" && tyyppi() != "paakirja") {
        ui->kohdennusCheck->hide();
        ui->kohdennusCombo->hide();
        ui->tulostakohdennuksetCheck->hide();
        ui->alvCheck->hide();
    }    

    if( tyyppi() != "paivakirja" && tyyppi() != "paakirja" && tyyppi() != "tositeluettelo") {
        ui->kumppaniCheck->hide();
        ui->tulostasummat->hide();        
    }

    if( tyyppi() != "paivakirja" && tyyppi() != "tositeluettelo") {
        ui->eriPaivatCheck->hide();        
    }

    const bool pilvessa = qobject_cast<PilviModel*>(kp()->yhteysModel()) != nullptr;
    if( tyyppi() != "taseerittely" || !pilvessa) {
        ui->selvittelyNappi->hide();
        ui->piilotaNollaCheck->hide();
        ui->erittelemattomatCheck->hide();
    }

    if( !kp()->asetukset()->onko(AsetusModel::AlvVelvollinen))
        ui->alvCheck->hide();   // Alv-ruksi ei käytössä jos ei alv-velvollinen
}

void PvmRaporttiWidget::taseSelvittely()
{
    EranSelvitys* selvitys = new EranSelvitys( ui->alkupvm->date(), ui->loppupvm->date() );
    selvitys->show();
}

void PvmRaporttiWidget::tallenna()
{
    kp()->raporttiValinnat()->aseta(RaporttiValinnat::AlkuPvm, ui->alkupvm->date());
    kp()->raporttiValinnat()->aseta(RaporttiValinnat::LoppuPvm, ui->loppupvm->date());

    if( ui->kohdennusCheck->isVisible() && ui->kohdennusCheck->isChecked()) {
        kp()->raporttiValinnat()->aseta(RaporttiValinnat::Kohdennuksella, ui->kohdennusCombo->kohdennus());
    } else {
        kp()->raporttiValinnat()->aseta(RaporttiValinnat::Kohdennuksella, -1);
    }

    if( ui->tositejarjestysRadio->isChecked() )
        kp()->raporttiValinnat()->aseta(RaporttiValinnat::VientiJarjestys, "tosite");
    else
        kp()->raporttiValinnat()->aseta(RaporttiValinnat::VientiJarjestys, "pvm");

    kp()->raporttiValinnat()->aseta(RaporttiValinnat::RyhmitteleTositelajit, ui->ryhmittelelajeittainCheck->isChecked());
    kp()->raporttiValinnat()->aseta(RaporttiValinnat::TulostaKohdennus, ui->tulostakohdennuksetCheck->isChecked());
    kp()->raporttiValinnat()->aseta(RaporttiValinnat::TulostaSummarivit, ui->tulostasummat->isChecked());
    kp()->raporttiValinnat()->aseta(RaporttiValinnat::TulostaKumppani, ui->kumppaniCheck->isChecked());
    kp()->raporttiValinnat()->aseta(RaporttiValinnat::ErittelePaivat, ui->eriPaivatCheck->isChecked());
	
	
//    kp()->raporttiValinnat()->aseta(RaporttiValinnat::Kieli, ui->kieliCombo->currentData().toString());
	kp()->raporttiValinnat()->aseta(
    RaporttiValinnat::Kieli,
    Kielet::normalizeLang2(ui->kieliCombo->currentData().toString())
	);
	
	
	
	
    kp()->raporttiValinnat()->aseta(RaporttiValinnat::PiilotaNollasaldot, ui->piilotaNollaCheck->isChecked());
    kp()->raporttiValinnat()->aseta(RaporttiValinnat::ErittelemattomienViennit, ui->erittelemattomatCheck->isChecked());
    kp()->raporttiValinnat()->aseta(RaporttiValinnat::NaytaAlvProsentti, ui->alvCheck->isChecked());

    if( ui->tiliBox->isChecked()) {
        kp()->raporttiValinnat()->aseta(RaporttiValinnat::Tililta, ui->tiliCombo->currentData());
    } else {
        kp()->raporttiValinnat()->aseta(RaporttiValinnat::Tililta, QVariant());
    }

    if( ryhmittelyCombo_ )
        kp()->raporttiValinnat()->aseta(RaporttiValinnat::MyyntiRyhmittely, ryhmittelyCombo_->currentData());

    kp()->raporttiValinnat()->aseta(RaporttiValinnat::Tyyppi, tyyppi());
}

void PvmRaporttiWidget::tiliListaSaapuu(QVariant *data)
{
    QVariantMap map = data->toMap();
    const int valittuTili = ui->tiliCombo->currentData().toInt();

    ui->tiliCombo->clear();
    for( const QString& tiliStr : map.keys()) {
        const Tili& tili = kp()->tilit()->tiliNumerolla( tiliStr.toInt() );
        ui->tiliCombo->addItem( tili.nimiNumero(), tili.numero() );
    }
    const int valitunIndeksi = ui->tiliCombo->findData(valittuTili);
    if( valitunIndeksi)
        ui->tiliCombo->setCurrentIndex(valitunIndeksi);

    ui->tiliCombo->model()->sort(0);
}
