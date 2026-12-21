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
#include "vakioviitedlg.h"
#include "ui_vakioviitedlg.h"
#include "db/kirjanpito.h"
#include <QMessageBox>

#include <QRegularExpression>
#include <QPushButton>
#include <QSettings>
#include <QRegularExpressionValidator>

#include "validator/viitevalidator.h"
#include "vakioviitemodel.h"
#include "db/verotyyppimodel.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>

VakioViiteDlg::VakioViiteDlg(VakioViiteModel *model, QWidget *parent) :
    QDialog(parent),
    model_(model),
    ui(new Ui::VakioViiteDlg)
{
    ui->setupUi(this);

    ui->tiliEdit->suodataTyypilla("C.*");
    ui->kohdennusCombo->valitseNaytettavat(KohdennusProxyModel::KOHDENNUKSET_PROJEKTIT);
    connect( ui->buttonBox, &QDialogButtonBox::helpRequested, [] { kp()->ohje("laskutus/vakioviitteet");} );
    ui->viiteEdit->setValidator(new QRegularExpressionValidator(QRegularExpression("^[1-9]\\d{3,6}")));

    ui->varoKuva->hide();
    ui->varoLabel->hide();

    bool onkoKohdennuksia = kp()->kohdennukset()->kohdennuksia();
    ui->kohdennusLabel->setVisible(onkoKohdennuksia);
    ui->kohdennusCombo->setVisible(onkoKohdennuksia);
    ui->kohdennusCombo->suodataValilla( kp()->paivamaara().addYears(-1), kp()->paivamaara() );

    luoAlvKentat();
}

void VakioViiteDlg::luoAlvKentat()
{
    alvCombo_ = new QComboBox(this);
    alvCombo_->setModel( kp()->alvTyypit() );
    alvSpin_ = new QDoubleSpinBox(this);
    alvSpin_->setDecimals(1);
    alvSpin_->setRange(0.0, 100.0);
    alvSpin_->setSuffix(" %");
    alvProsenttiLabel_ = new QLabel(tr("Alv-prosentti"), this);

    ui->formLayout->addRow(tr("Alv"), alvCombo_);
    ui->formLayout->addRow(alvProsenttiLabel_, alvSpin_);

    connect( alvCombo_, &QComboBox::currentIndexChanged, this, &VakioViiteDlg::paivitaProsenttiNakyvyys);
    // Tilin vaihtuessa alv tulee uuden tilin oletuksista
    connect( ui->tiliEdit, &QLineEdit::textChanged, this, &VakioViiteDlg::tililtaAlv);

    // Arvonlisäverottomalle kirjanpidolle alv-kenttiä ei tarvita
    const bool alvVelvollinen = kp()->onkoAlvVelvollinen(kp()->paivamaara());
    alvCombo_->setVisible(alvVelvollinen);
    ui->formLayout->labelForField(alvCombo_)->setVisible(alvVelvollinen);
    paivitaProsenttiNakyvyys();
}

void VakioViiteDlg::asetaAlv(int koodi, double prosentti)
{
    const int indeksi = alvCombo_->findData(koodi, VerotyyppiModel::KoodiRooli);
    alvCombo_->setCurrentIndex( indeksi < 0 ? 0 : indeksi );
    alvSpin_->setValue( vakioAlv(prosentti, kp()->paivamaara()) );
    paivitaProsenttiNakyvyys();
}

void VakioViiteDlg::tililtaAlv()
{
    Tili* tili = kp()->tilit()->tili( ui->tiliEdit->valittuTilinumero() );
    if( tili )
        asetaAlv( tili->alvlaji(), tili->alvprosentti() );
}

void VakioViiteDlg::paivitaProsenttiNakyvyys()
{
    const bool prosentillinen = !alvCombo_->isHidden() &&
            !alvCombo_->currentData(VerotyyppiModel::NollaLajiRooli).toBool();
    alvSpin_->setVisible(prosentillinen);
    alvProsenttiLabel_->setVisible(prosentillinen);
}

VakioViiteDlg::~VakioViiteDlg()
{
    delete ui;
}

void VakioViiteDlg::muokkaa(const QVariantMap &map)
{    
    ui->viiteEdit->setText(map.value("viite").toString());
    ui->viiteEdit->setReadOnly(true);
    ui->numerointiGroup->setVisible(false);

    ui->otsikkoEdit->setText(map.value("otsikko").toString());
    ui->tiliEdit->valitseTiliNumerolla(map.value("tili").toInt());
    ui->kohdennusCombo->valitseKohdennus(map.value("kohdennus").toInt());
    // Vanhoissa vakioviitteissä ei ole omaa alvia: näytetään tilin oletus
    if( map.contains("alvkoodi"))
        asetaAlv( map.value("alvkoodi").toInt(), map.value("alvprosentti").toDouble());
    else
        tililtaAlv();
    exec();
}

void VakioViiteDlg::uusi()
{
    ui->kohdennusCombo->setCurrentIndex(
                ui->kohdennusCombo->findData(0, KohdennusModel::IdRooli));
    ui->tiliEdit->valitseTiliNumerolla(kp()->asetukset()->luku("OletusMyyntitili"));
    ui->viiteEdit->setText(model_->seuraava());

    ui->valitseRadio->setChecked( kp()->settings()->value("NumeroiVakioviiteItse").toBool() );
    ui->viiteEdit->setEnabled( ui->valitseRadio->isChecked() );


    connect( ui->viiteEdit, &QLineEdit::textChanged, this, &VakioViiteDlg::tarkasta );
    connect( ui->valitseRadio, &QRadioButton::toggled, ui->viiteEdit, &QLineEdit::setEnabled);
    connect( ui->valitseRadio, &QRadioButton::toggled, this, &VakioViiteDlg::tarkasta);

    exec();
}

void VakioViiteDlg::tarkasta()
{
    bool onkoviitejo = model_->onkoViitetta(ui->viiteEdit->text());

    bool kelpo =
            ui->seuraavaRadio->isChecked() || (
            ViiteValidator::kelpaako(ui->viiteEdit->text()) &&
            !onkoviitejo );

    bool varoita = ui->valitseRadio->isChecked() && onkoviitejo;
    ui->varoKuva->setVisible(varoita);
    ui->varoLabel->setVisible(varoita);

    ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(kelpo);
}

void VakioViiteDlg::accept()
{
    QVariantMap map;

    map.insert("otsikko", ui->otsikkoEdit->text());
    map.insert("tili", ui->tiliEdit->valittuTilinumero());
    map.insert("kohdennus", ui->kohdennusCombo->kohdennus());
    if( !alvCombo_->isHidden()) {
        map.insert("alvkoodi", alvCombo_->currentData(VerotyyppiModel::KoodiRooli).toInt());
        map.insert("alvprosentti", !alvSpin_->isHidden() ? alvSpin_->value() : 0.0);
    } else {
        map.insert("alvkoodi", 0);      // AlvKoodi::EIALV
        map.insert("alvprosentti", 0.0);
    }

    KpKysely *kysely = ui->valitseRadio->isChecked() || !ui->numerointiGroup->isVisible() ? kpk(QString("/vakioviitteet/%1").arg(ui->viiteEdit->text()), KpKysely::PUT) :
                                                    kpk("/vakioviitteet", KpKysely::POST);
    connect( kysely, &KpKysely::vastaus, this, &VakioViiteDlg::tallennettu );
    virheJalkeenNaytaVirhe(kysely);
    kysely->kysy(map);

    if(ui->numerointiGroup->isVisible())
        kp()->settings()->setValue("NumeroiVakioviiteItse", ui->valitseRadio->isChecked());
}

void VakioViiteDlg::naytaVirhe(const QString &otsikko, const QString &viesti)
{
    QMessageBox::critical(this, otsikko, viesti);
}

void VakioViiteDlg::virheJalkeenNaytaVirhe(KpKysely *kysely)
{
    connect( kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
        naytaVirhe(tr("Tallennus epäonnistui"),
                   tr("Vakioviitteen tallentaminen epäonnistui.\n%1 %2").arg(koodi).arg(selitys));
    });
}

void VakioViiteDlg::tallennettu()
{
    QDialog::accept();
}
