/*
   Copyright (C) 2018 Arto Hyvättinen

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
#include "report_key_names.h"
#include "arkisto/budjettidlg.h"
#include "db/yhteysmodel.h"
#include <QPushButton>
#include <QHBoxLayout>
#include <QFormLayout>
#include "budjettivertailu.h"
#include "db/kirjanpito.h"
#include "db/tilikausimodel.h"
#include <QComboBox>
#include <QJsonDocument>
#include "kieli/kielet.h"
#include <utility>

Budjettivertailu::Budjettivertailu() :
    RaporttiWidget(nullptr)
{
    ui = new Ui::Budjettivertailu;
    ui->setupUi(raporttiWidget);
	if (ui->kieliCombo) ui->kieliCombo->setProperty("affectUi", false);


    // Tilikaudet täytetään itse, jotta mallin päivitys ei tyhjennä valintaa
    for( int i = 0; i < kp()->tilikaudet()->rowCount(); i++) {
        const Tilikausi kausi = kp()->tilikaudet()->tilikausiIndeksilla(i);
        ui->kausiCombo->addItem( kausi.kausivaliTekstina() );
        ui->kausiCombo->setItemData( i, kausi.alkaa(), TilikausiModel::AlkaaRooli );
        ui->kausiCombo->setItemData( i, kausi.paattyy(), TilikausiModel::PaattyyRooli );
    }

    lataa();

    // Budjetin muokkaus raporttisivulta (ennen tilikausisivulla): sama tilikausi
    // kuin vertailussa valittu
    if( kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::BUDJETTI) ) {
        QPushButton* muokkaaNappi = new QPushButton(QIcon(":/pic/lucide/pencil.svg"), tr("Muokkaa budjettia..."), raporttiWidget);
        QHBoxLayout* kausiRivi = new QHBoxLayout;
        int rivi = -1; QFormLayout::ItemRole rooli;
        ui->formLayout->getWidgetPosition(ui->kausiCombo, &rivi, &rooli);
        ui->formLayout->removeWidget(ui->kausiCombo);
        kausiRivi->addWidget(ui->kausiCombo, 1);
        kausiRivi->addWidget(muokkaaNappi);
        ui->formLayout->setLayout(rivi, QFormLayout::FieldRole, kausiRivi);
        connect( muokkaaNappi, &QPushButton::clicked, this, [this] {
            BudjettiDlg* dlg = new BudjettiDlg(raporttiWidget);
            dlg->setAttribute(Qt::WA_DeleteOnClose);
            dlg->show();
            dlg->lataa( ui->kausiCombo->currentData(TilikausiModel::AlkaaRooli).toDate() );
        });
    }

    if( kp()->kohdennukset()->kohdennuksia())
    {
        ui->kohdennusCombo->setModelColumn( KohdennusModel::NIMI);
        ui->kohdennusCombo->valitseNaytettavat(KohdennusProxyModel::KOHDENNUKSET_PROJEKTIT);
        connect(ui->kausiCombo, &QComboBox::currentTextChanged, this, &Budjettivertailu::paivitaKausi);
    }
    else
    {
        ui->kohdennusCheck->setVisible(false);
        ui->kohdennusCombo->setVisible(false);
    }

    paivitaMuodot();
    paivitaKielet();
    paivitaKausi();

}

Budjettivertailu::~Budjettivertailu()
{
    delete ui;
}


void Budjettivertailu::paivitaMuodot()
{
    QStringList muodot = ReportKeyNames::reportKeys(QStringLiteral("tulos/"));

    ui->muotoCombo->clear();
    int nykyinen = ui->muotoCombo->currentIndex() > -1 ? ui->muotoCombo->currentIndex() : 0;    

    for( const auto& muoto : std::as_const( muodot )) {
        QString kaava = kp()->asetukset()->asetus(muoto);
        QJsonDocument doc = QJsonDocument::fromJson( kaava.toUtf8() );        
        Monikielinen muotoKielinen(doc.toVariant().toMap().value("muoto"));
        // teksti(): puuttuva kieli -> varakieli, ei tyhjää riviä
        ui->muotoCombo->addItem( muotoKielinen.teksti(ui->kieliCombo->kieli()), muoto );
    }

    ui->muotoCombo->setCurrentIndex(nykyinen);


}

void Budjettivertailu::paivitaKielet()
{
    QString raportti = ui->muotoCombo->currentData().toString();
    QString kaava = kp()->asetukset()->asetus(raportti);

    if( kaava == kaava_ || kaava.isEmpty())
        return;
    kaava_ = kaava;

    ui->kieliCombo->clear();

    // Kaikki tuetut kielet aina valittavissa, ks. TaseTulosRaportti::paivitaKielet()
    const QList<Kieli> supportedLanguages = Kielet::instanssi()->kielet();
    for( const Kieli& kieli : supportedLanguages ) {
        ui->kieliCombo->addItem(QIcon(kieli.lippu()), kieli.nimi(), kieli.lyhenne());
    }
    int currentIndex = ui->kieliCombo->findData(Kielet::instanssi()->nykyinen());
    if( currentIndex < 0 ) {
        currentIndex = ui->kieliCombo->findData(Kielet::instanssi()->uiKieli());
    }
    if( currentIndex < 0 && ui->kieliCombo->count() > 0 ) {
        currentIndex = 0;
    }
    if( currentIndex >= 0 ) {
        ui->kieliCombo->setCurrentIndex(currentIndex);
    }
}

void Budjettivertailu::paivitaKausi()
{
    Tilikausi kausi = kp()->tilikaudet()->tilikausiPaivalle( ui->kausiCombo->currentData(TilikausiModel::AlkaaRooli).toDate() );
    ui->kohdennusCombo->suodataValilla(kausi.alkaa(), kausi.paattyy());
}

void Budjettivertailu::lataa()
{
    ui->kausiCombo->setCurrentIndex( ui->kausiCombo->findData( kp()->tilikaudet()->tilikausiPaivalle( arvo(RaporttiValinnat::AlkuPvm).toDate() ).alkaa(), TilikausiModel::AlkaaRooli ) );
    const int kohdennus = arvo(RaporttiValinnat::Kohdennuksella).toInt();
    ui->kohdennusCheck->setChecked( kohdennus > -1 );
    ui->kohdennusCombo->valitseKohdennus( kohdennus > -1 ? kohdennus : 0 );
    ui->erittelyCheck->setChecked( arvo(RaporttiValinnat::TulostaErittely).toBool());
}

void Budjettivertailu::tallenna()
{
    Tilikausi kausi = kp()->tilikaudet()->tilikausiPaivalle( ui->kausiCombo->currentData(TilikausiModel::AlkaaRooli).toDate() );
    aseta(RaporttiValinnat::AlkuPvm, kausi.alkaa());
    aseta(RaporttiValinnat::LoppuPvm, kausi.paattyy());
    aseta(RaporttiValinnat::Kohdennuksella, ui->kohdennusCheck->isChecked() && !ui->kohdennusCombo->currentText().isEmpty() ? ui->kohdennusCombo->kohdennus() :  -1);
    aseta(RaporttiValinnat::Tyyppi, "tulos");
    aseta(RaporttiValinnat::RaportinMuoto, ui->muotoCombo->currentData().toString());
    aseta(RaporttiValinnat::TulostaErittely, ui->erittelyCheck->isChecked());
    aseta(RaporttiValinnat::Kieli, Kielet::normalizeLang2(ui->kieliCombo->currentData().toString()));

    kp()->raporttiValinnat()->tyhjennaSarakkeet();
    kp()->raporttiValinnat()->lisaaSarake(RaporttiValintaSarake(kausi.alkaa(), kausi.paattyy(), RaporttiValintaSarake::Budjetti));
    kp()->raporttiValinnat()->lisaaSarake(RaporttiValintaSarake(kausi.alkaa(), kausi.paattyy(), RaporttiValintaSarake::Toteutunut));
    kp()->raporttiValinnat()->lisaaSarake(RaporttiValintaSarake(kausi.alkaa(), kausi.paattyy(), RaporttiValintaSarake::BudjettiEro));
    kp()->raporttiValinnat()->lisaaSarake(RaporttiValintaSarake(kausi.alkaa(), kausi.paattyy(), RaporttiValintaSarake::ToteumaProsentti));

}
