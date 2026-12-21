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

#include "debugtrace.h"
#include <QDialog>
#include <QSettings>
#include <QDesktopServices>
#include <QUrl>
#include <QProgressDialog>
#include <QSqlQuery>
#include <QMessageBox>
#include <QFileDialog>
#include <QDirIterator>
#include <QDebug>

#include <fstream>
#include <iostream>

#include "arkistosivu.h"
#include "kieli/kielet.h"
#include "db/kirjanpito.h"
#include "uusitilikausidlg.h"

#include "ui_lukitsetilikausi.h"

#include "ui_arkistonvienti.h"

#include "arkistoija/arkistoija.h"
#include "tilinpaatoseditori/tilinpaatoseditori.h"
#include "tilinpaatoseditori/tpaloitus.h"

#include "tilinpaattaja.h"
#include "poistaja.h"
#include "varastonmuutos.h"
#include "db/tilikausimodel.h"
#include <QPushButton>
#include <QBoxLayout>
#include <QLabel>
#include "kitupiikkiikkuna.h"
#include <memory>

#include "tararkisto.h"
#include "naytin/naytinikkuna.h"

#include "budjettidlg.h"
#include "db/yhteysmodel.h"

#include "uudelleennumerointi.h"
#include "tilikausimuokkausdlg.h"

#include "arkistoija/aineistodialog.h"
#include "jaksottaja.h"
#include "tuloverodialog.h"

#ifdef USE_ZIPLIB
#include <zip.h>
#endif

ArkistoSivu::ArkistoSivu()
{
    ui = new Ui::TilikausiMaaritykset;
    ui->setupUi(this);

    ui->view->setModel( kp()->tilikaudet() );
    ui->view->hideColumn(TilikausiModel::LYHENNE);

    connect( ui->uusiNappi, SIGNAL(clicked(bool)), this, SLOT(uusiTilikausi()));
    connect( ui->aineistoNappi, &QPushButton::clicked, this, &ArkistoSivu::aineisto);
    connect( ui->arkistoNappi, SIGNAL(clicked(bool)), this, SLOT(arkisto()));
    connect( ui->vieNappi, SIGNAL(clicked(bool)), this, SLOT(vieArkisto()));
    connect( ui->tilinpaatosNappi, SIGNAL(clicked(bool)), this, SLOT(tilinpaatos()));
    connect( ui->muokkaaNappi, SIGNAL(clicked(bool)), this, SLOT(muokkaa()));
    connect( ui->budjettiNappi, &QPushButton::clicked, this, &ArkistoSivu::budjetti);
    connect( ui->numeroiButton, &QPushButton::clicked, this, &ArkistoSivu::uudellenNumerointi);
    connect( kp()->tilikaudet(), &TilikausiModel::modelReset, this, [this] {  if(this->ui->view->model()) this->ui->view->selectRow( ui->view->model()->rowCount()-1 );});

    connect( ui->view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &ArkistoSivu::nykyinenVaihtuuPaivitaNapit );    

    // Poistot ja varastonmuutos suoraan sivulta (ennen vain tilinpäätösikkunassa)
    poistoNappi_ = new QPushButton(QIcon(":/pic/lucide/hammer.svg"), tr("Poistot..."), this);
    varastoNappi_ = new QPushButton(QIcon(":/pic/lucide/package.svg"), tr("Varastojen muutos..."), this);
    // Jaksotukset ja tulovero samaan riviin (tilinpäätösikkunassa vain tila)
    jaksoNappi_ = new QPushButton(QIcon(":/pic/lucide/calendar-days.svg"), tr("Jaksotukset..."), this);
    veroNappi_ = new QPushButton(QIcon(":/pic/vero.png"), tr("Tulovero..."), this);
    // Tilinpäätöstoimet omalle rivilleen: yhdellä rivillä 11 painiketta ei mahdu
    // 1280 px leveyteen millään kielellä (tekstit katkesivat jo englanniksi).
    {
        QHBoxLayout* toimet = new QHBoxLayout;
        toimet->addStretch();
        toimet->addWidget(jaksoNappi_);
        toimet->addWidget(veroNappi_);
        toimet->addWidget(poistoNappi_);
        toimet->addWidget(varastoNappi_);
        ui->horizontalLayout->removeWidget(ui->budjettiNappi);
        ui->horizontalLayout->removeWidget(ui->tilinpaatosNappi);
        toimet->addWidget(ui->budjettiNappi);
        toimet->addWidget(ui->tilinpaatosNappi);
        int rivi = ui->verticalLayout->count() - 1;
        for( int i = 0; i < ui->verticalLayout->count(); ++i)
            if( ui->verticalLayout->itemAt(i)->layout() == ui->horizontalLayout) rivi = i;
        ui->verticalLayout->insertLayout(rivi + 1, toimet);
    }
    connect( jaksoNappi_, &QPushButton::clicked, this, &ArkistoSivu::jaksotukset);
    connect( veroNappi_, &QPushButton::clicked, this, &ArkistoSivu::tulovero);
    connect( poistoNappi_, &QPushButton::clicked, this, &ArkistoSivu::poistot);
    connect( varastoNappi_, &QPushButton::clicked, this, &ArkistoSivu::varastonmuutos);

    // Siirtokuukauden lukitus: vain tieto + linkki Tilinavaus-asetuksiin
    siirtoInfo_ = new QLabel(this);
    siirtoInfo_->setTextFormat(Qt::RichText);
    siirtoInfo_->setWordWrap(true);
    ui->verticalLayout->insertWidget(0, siirtoInfo_);
    connect( siirtoInfo_, &QLabel::linkActivated, this, [] {
        if( KitupiikkiIkkuna::instanssi__ )
            QMetaObject::invokeMethod(KitupiikkiIkkuna::instanssi__, "ktpKasky", Q_ARG(QString, QStringLiteral("maaritys/tilinavaus")));
    });
    connect( kp()->asetukset(), &AsetusModel::asetusMuuttui, this, &ArkistoSivu::paivitaSiirtoInfo);
    paivitaSiirtoInfo();

    // Käyttöliittymän kielen vaihto lennossa: .ui-tekstit ja koodissa luodut painikkeet
    connect( Kielet::instanssi(), &Kielet::uiKieliVaihtui, this, [this] {
        ui->retranslateUi(this);
        poistoNappi_->setText(tr("Poistot..."));
        varastoNappi_->setText(tr("Varastojen muutos..."));
        jaksoNappi_->setText(tr("Jaksotukset..."));
        veroNappi_->setText(tr("Tulovero..."));
        paivitaSiirtoInfo();
        nykyinenVaihtuuPaivitaNapit();
    });
}

void ArkistoSivu::paivitaSiirtoInfo()
{
    const QDate siirtoPvm = kp()->asetukset()->pvm("SiirtosaldoPvm");
    const bool lukittu = kp()->asetukset()->onko("SiirtoLukitus") && siirtoPvm.isValid();
    siirtoInfo_->setVisible(lukittu);
    if( lukittu )
        siirtoInfo_->setText(tr("Siirtokuukausi %1, sitä edeltävät kuukaudet on lukittu.").arg(siirtoPvm.addDays(1).toString("MM/yyyy"))
                             + QStringLiteral(" <a href=\"tilinavaus\">") + tr("Muuta") + QStringLiteral("</a>"));
}

Tilikausi ArkistoSivu::valittuKausi() const
{
    return kp()->tilikaudet()->tilikausiIndeksilla( ui->view->currentIndex().row() );
}

void ArkistoSivu::poistot()
{
    if( !ui->view->currentIndex().isValid()) return;
    const Tilikausi kausi = valittuKausi();
    // Poistolaskelma näytetään aina; jos kirjata ei voi, syy näkyy ikkunassa
    auto data = std::make_shared<QVariantMap>();
    auto saldot = std::make_shared<QVariantMap>();
    auto saapuneet = std::make_shared<int>(0);
    auto valmis = [this, kausi, data, saldot, saapuneet] {
        if( ++(*saapuneet) < 2) return;
        const QVariant poistot = data->value("poistot");
        QString esto;
        if( kp()->tilitpaatetty() >= kausi.paattyy())
            esto = tr("Tilikausi on lukittu. Poistoja ei voi enää kirjata.");
        else if( poistot.toString() == QStringLiteral("kirjattu"))
            esto = tr("Tilikauden poistot on jo kirjattu.");
        Poistaja* poistaja = new Poistaja(this);
        connect( poistaja, &Poistaja::poistettu, kp()->tilikaudet(), &TilikausiModel::paivita);
        poistaja->teepoistot(kausi, esto.isEmpty() ? poistot.toList() : QVariantList(), *saldot, esto);
    };
    auto virhe = [this](int koodi, const QString& selitys, QVariant) {
        QMessageBox::critical(this, tr("Tilikauden tietojen hakeminen epäonnistui"), tr("%1 %2").arg(koodi).arg(selitys));
    };

    KpKysely* kysely = kpk(QString("/tilikaudet/%1").arg(kausi.paattyy().toString(Qt::ISODate)));
    connect( kysely, &KpKysely::vastaus, this, [data, valmis](QVariant* d) { *data = d->toMap(); valmis(); });
    connect( kysely, &KpKysely::virhe, this, virhe);
    kysely->kysy();


    KpKysely* saldoKysely = kpk(QStringLiteral("/saldot"));
    saldoKysely->lisaaAttribuutti("pvm", kausi.paattyy());
    connect( saldoKysely, &KpKysely::vastaus, this, [saldot, valmis](QVariant* d) { *saldot = d->toMap(); valmis(); });
    connect( saldoKysely, &KpKysely::virhe, this, virhe);
    saldoKysely->kysy();
}
void ArkistoSivu::jaksotukset()
{
    if( !ui->view->currentIndex().isValid()) return;
    const Tilikausi kausi = valittuKausi();
    KpKysely* kysely = kpk(QString("/tilikaudet/%1").arg(kausi.paattyy().toString(Qt::ISODate)));
    connect( kysely, &KpKysely::vastaus, this, [this, kausi](QVariant* d) {
        const QVariantMap data = d->toMap();
        const QVariantList lista = data.value("jaksotukset").toList();
        if( data.value("jaksotukset").toString() == QLatin1String("kirjattu") ) {
            QMessageBox::information(this, tr("Jaksotukset"), tr("Tilikauden jaksotukset on jo kirjattu."));
            return;
        }
        if( lista.isEmpty() && !data.contains("verosaaminen") ) {
            QMessageBox::information(this, tr("Jaksotukset"), tr("Tilikaudella ei ole jaksotettavaa."));
            return;
        }
        if( kp()->tilikaudet()->kirjanpitoLoppuu() == kausi.paattyy() ) {
            QMessageBox::information(this, tr("Jaksotukset"), tr("Uusi tilikausi avattava ennen jaksotusten tekemistä"));
            return;
        }
        Jaksottaja* jaksottaja = new Jaksottaja(this);
        connect( jaksottaja, &Jaksottaja::jaksotettu, kp()->tilikaudet(), &TilikausiModel::paivita);
        jaksottaja->teeJaksotukset(kausi, lista, data.value("verosaaminen").toDouble());
    });
    connect( kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
        QMessageBox::critical(this, tr("Tilikauden tietojen hakeminen epäonnistui"), tr("%1 %2").arg(koodi).arg(selitys));
    });
    kysely->kysy();
}

void ArkistoSivu::tulovero()
{
    if( !ui->view->currentIndex().isValid()) return;
    const Tilikausi kausi = valittuKausi();
    const QString muoto = kp()->asetukset()->asetus(AsetusModel::Muoto);
    if( muoto == "ay" || muoto == "ky" || muoto == "tmi" ) {
        QMessageBox::information(this, tr("Tulovero"), tr("Tuloverotus yrittäjän verotuksessa"));
        return;
    }
    KpKysely* kysely = kpk(QString("/tilikaudet/%1").arg(kausi.paattyy().toString(Qt::ISODate)));
    connect( kysely, &KpKysely::vastaus, this, [this, kausi](QVariant* d) {
        const QVariantMap data = d->toMap();
        if( data.value("tulovero").toString() == QLatin1String("kirjattu") ) {
            QMessageBox::information(this, tr("Tulovero"), tr("Tulovero on jo kirjattu."));
            return;
        }
        TuloveroDialog* dlg = new TuloveroDialog(this);
        connect( dlg, &TuloveroDialog::tallennettu, kp()->tilikaudet(), &TilikausiModel::paivita);
        dlg->alusta( data.value("tulovero").toMap(), kausi);
        dlg->show();
    });
    connect( kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
        QMessageBox::critical(this, tr("Tilikauden tietojen hakeminen epäonnistui"), tr("%1 %2").arg(koodi).arg(selitys));
    });
    kysely->kysy();
}

void ArkistoSivu::varastonmuutos()
{
    if( !ui->view->currentIndex().isValid()) return;
    Varastonmuutos* dlg = new Varastonmuutos(valittuKausi(), this);
    connect( dlg, &Varastonmuutos::kirjattu, kp()->tilikaudet(), &TilikausiModel::paivita);
    dlg->show();
}

ArkistoSivu::~ArkistoSivu()
{    
    delete ui;
}

void ArkistoSivu::siirrySivulle()
{
    if( !kp()->yhteysModel())
        return;

    kp()->tilikaudet()->paivita();
    paivitaSiirtoInfo();
    ui->view->resizeColumnsToContents();

    for(int i=0; i < 6; i++)
        ui->view->setColumnWidth( i, (ui->view->width()-10) / 7);
    ui->view->horizontalHeader()->setStretchLastSection(true);

    // Pyritään valitsemaan tilikausi, jolle laaditaan seuraavaksi tilinpäätös
    ui->view->selectRow( ui->view->model()->rowCount(QModelIndex()) - 1);
    for(int i=0; i < kp()->tilikaudet()->rowCount(QModelIndex()); i++) {
        if( kp()->tilikaudet()->tilikausiIndeksilla(i).tilinpaatoksenTila() < Tilikausi::VAHVISTETTU) {
            ui->view->selectRow(i);
            break;
        }
    }
    ui->uusiNappi->setVisible( kp()->yhteysModel()->onkoOikeutta(YhteysModel::ASETUKSET) );
    ui->muokkaaNappi->setVisible( kp()->yhteysModel()->onkoOikeutta(YhteysModel::ASETUKSET) );
    ui->tilinpaatosNappi->setVisible( kp()->yhteysModel()->onkoOikeutta(YhteysModel::TILINPAATOS));
    // Budjetti muokataan raporttisivulla (Budjettivertailu-raportin "Muokkaa budjettia..."),
    // koska se ei liity kirjanpitoon vaan suunnitelma–toteuma-vertailuun
    ui->budjettiNappi->setVisible(false);
    ui->numeroiButton->setVisible( kp()->yhteysModel()->onkoOikeutta(YhteysModel::ASETUKSET));
}

void ArkistoSivu::uusiTilikausi()
{
    UusiTilikausiDlg dlg;
    dlg.exec();
}

void ArkistoSivu::aineisto()
{
    if( ui->view->currentIndex().isValid())
    {
        AineistoDialog *aineisto = new AineistoDialog();
        Tilikausi kausi = kp()->tilikaudet()->tilikausiIndeksilla( ui->view->currentIndex().row() );        
        aineisto->aineisto(kausi.alkaa());
    }
}

void ArkistoSivu::arkisto()
{
    if( ui->view->currentIndex().isValid())
    {
        Tilikausi kausi = kp()->tilikaudet()->tilikausiIndeksilla( ui->view->currentIndex().row() );
        QString arkistotiedosto = kausi.uusiArkistopolku() + "/index.html";

        // Tehdään arkisto, jos se on päivittämisen tarpeessa
        if( !kausi.arkistoitu().isValid() || kausi.arkistoitu() < kausi.viimeinenPaivitys() || !QFile::exists(arkistotiedosto))
        {
            Arkistoija* arkistoija = new Arkistoija(kausi, this);
            connect( arkistoija, &Arkistoija::arkistoValmis, [] (const QString& polku) { Kirjanpito::avaaUrl( QUrl::fromLocalFile( polku + "/index.html" )); } );
            arkistoija->arkistoi();
        } else {
            Kirjanpito::avaaUrl( QUrl::fromLocalFile(  arkistotiedosto ));
        }

    }
}

void ArkistoSivu::vieArkisto()
{
    if( !ui->view->currentIndex().isValid())
        return;

    Tilikausi kausi = kp()->tilikaudet()->tilikausiIndeksilla( ui->view->currentIndex().row() );
    QString arkistotiedosto = kausi.uusiArkistopolku() + "/index.html";


    // Tehdään arkisto, jos se on päivittämisen tarpeessa
    if( !kausi.arkistoitu().isValid() || kausi.arkistoitu() < kausi.viimeinenPaivitys() || !QFile::exists(arkistotiedosto))
    {
        Arkistoija* arkistoija = new Arkistoija(kausi, this);
        connect( arkistoija, &Arkistoija::arkistoValmis, this, &ArkistoSivu::jatkaVientia );
        arkistoija->arkistoi();
    } else {
        jatkaVientia( kausi.arkistopolku() );
    }

}

void ArkistoSivu::jatkaVientia(const QString& polku)
{

#ifdef USE_ZIPLIB

    QDialog dlg;
    Ui::ArkistonVienti dlgUi;
    dlgUi.setupUi(&dlg);

    if(dlg.exec() == QDialog::Rejected)
        return;
    if( dlgUi.hakemistoRadio->isChecked())
    {
        vieHakemistoon( polku );
    }
    else if( dlgUi.zipButton->isChecked())
    {
        if( !teeZip(polku))
            QMessageBox::critical(this, tr("Arkiston viennissä virhe"),
                                  tr("Arkiston vienti epäonnistui.") );
    }

#else
    vieHakemistoon(polku);
#endif
}

void ArkistoSivu::tilinpaatos()
{
    // Uusi tilinpäättäjään perustuva
    if( ui->view->currentIndex().isValid())
    {
        Tilikausi kausi = kp()->tilikaudet()->tilikausiIndeksilla( ui->view->currentIndex().row() );

        if( kausi.tilinpaatoksenTila() == Tilikausi::VAHVISTETTU && kp()->tilitpaatetty() >= kausi.paattyy() )
        {        
            NaytinIkkuna::naytaLiite(0, QString("TP_%1").arg(kausi.paattyy().toString(Qt::ISODate)) );
        }
        else if( kausi.virhe()) {
            QMessageBox::critical(this,
                                  tr("Kirjanpito virheellinen"),
                                  tr("Tase ei täsmää.\n"
                                     "Tilinpäätöstä ei voi tehdä ennen kuin virhe on korjattu.") );
        } else
        {
            TilinPaattaja *paattaja = new TilinPaattaja(kausi, this, parentWidget() );
            connect( paattaja, SIGNAL(lukittu(Tilikausi)), this, SLOT(teeArkisto(Tilikausi)));
            paattaja->show();
        }
    }

}

void ArkistoSivu::tilinpaatosKasky()
{
    ui->view->setCurrentIndex( ui->view->model()->index( kp()->tilikaudet()->indeksiPaivalle( kp()->paivamaara().addMonths(-4) ),0) );
    tilinpaatos();
}

void ArkistoSivu::nykyinenVaihtuuPaivitaNapit()
{
    int indeksi = ui->view->selectionModel()->selectedRows().value(0).row();

    if( indeksi > -1)
    {
        Tilikausi kausi = kp()->tilikaudet()->tilikausiIndeksilla( indeksi );        
        // Tilikaudelle voi tehdä tilinpäätöksen, jos se ei ole tilinavaus
        bool paatettava = kausi.tilinpaatoksenTila() != Tilikausi::EILAADITATILINAVAUKSELLE && ( kausi.tase() || kausi.viimeinenPaivitys().isValid() );
        ui->tilinpaatosNappi->setEnabled( paatettava );

        ui->arkistoNappi->setEnabled( paatettava );
        ui->vieNappi->setEnabled( paatettava );
        ui->aineistoNappi->setEnabled( paatettava );
        ui->numeroiButton->setEnabled( kausi.alkaa() > kp()->tilitpaatetty() );
        poistoNappi_->setEnabled( kausi.tilinpaatoksenTila() != Tilikausi::EILAADITATILINAVAUKSELLE );
        varastoNappi_->setEnabled( kausi.tilinpaatoksenTila() != Tilikausi::EILAADITATILINAVAUKSELLE );
        // Jaksotukset ja tulovero vain lukitsemattomalle kaudelle
        const bool avoin = kausi.tilinpaatoksenTila() != Tilikausi::EILAADITATILINAVAUKSELLE
                           && kp()->tilitpaatetty() < kausi.paattyy();
        jaksoNappi_->setEnabled( avoin );
        veroNappi_->setEnabled( avoin );
        ui->muokkaaNappi->setEnabled( true );
    }
    else
    {
        ui->tilinpaatosNappi->setEnabled(false);
        ui->arkistoNappi->setEnabled(false);
        ui->muokkaaNappi->setEnabled(false);
        ui->aineistoNappi->setEnabled(false);
        ui->numeroiButton->setEnabled(false);
        poistoNappi_->setEnabled(false);
        varastoNappi_->setEnabled(false);
        jaksoNappi_->setEnabled(false);
        veroNappi_->setEnabled(false);
    }
}

void ArkistoSivu::teeArkisto(Tilikausi kausi)
{
    Arkistoija* arkistoija = new Arkistoija(kausi, this);
    arkistoija->arkistoi();
}

void ArkistoSivu::muokkaa()
{
    Tilikausi kausi = kp()->tilikaudet()->tilikausiIndeksilla(ui->view->currentIndex().row() );

    TilikausiMuokkausDlg *muokkaus = new TilikausiMuokkausDlg(this);
    muokkaus->muokkaa(kausi);

    return;
}

void ArkistoSivu::budjetti()
{
    BudjettiDlg *dlg = new BudjettiDlg(this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->show();
    dlg->lataa( ui->view->currentIndex().data(TilikausiModel::AlkaaRooli).toDate() );
}

void ArkistoSivu::uudellenNumerointi()
{
    if( ui->view->currentIndex().isValid())
    {
        Tilikausi kausi = kp()->tilikaudet()->tilikausiIndeksilla( ui->view->currentIndex().row() );
        Uudelleennumerointi::numeroiUudelleen(kausi);
    }
}

#ifdef USE_ZIPLIB
bool ArkistoSivu::teeZip(const QString &polku)
{
    QDirIterator iter( polku,
                       QDir::Files,
                       QDirIterator::Subdirectories);
    QStringList tiedostot;

    while( iter.hasNext()) {
        tiedostot.append( iter.next());
    }


      QDir mista( polku );


    QString arkistotiedosto = QDir::root().absoluteFilePath( QString("%1.zip").arg(polku) );
    QString arkisto = QFileDialog::getSaveFileName(this, tr("Vie arkisto"), arkistotiedosto, tr("Zip-arkisto (*.zip)") );


    if( !arkisto.isEmpty() )
    {
        int virhekoodi = 0;
        zip_t* paketti = zip_open( arkisto.toStdString().c_str(), ZIP_CREATE | ZIP_TRUNCATE, &virhekoodi );

        if( !paketti)
            return false;

        QProgressDialog odota(tr("Kopioidaan arkistoa"), tr("Peruuta"),0, tiedostot.count(),this);
        int kopioitu = 0;

        for( const QString& tiedosto : tiedostot)
        {
            if( odota.wasCanceled())
                return false;

            QFileInfo info( mista.absoluteFilePath(tiedosto)) ;

            zip_source_t* lahde = zip_source_file(paketti, info.absoluteFilePath().toStdString().c_str(),
                                                  0,-1);
            if( !lahde)
                return false;
            if( zip_file_add(paketti, mista.relativeFilePath(tiedosto).toStdString().c_str(),
                             lahde, 0) < 0)
                return false;

            odota.setValue(++kopioitu);
        }
        zip_close(paketti);

        QMessageBox::information(this, tr("Arkiston vienti valmis"),
                             tr("Arkisto viety tiedostoon %1").arg(arkisto));
    }
    return true;
}
#endif

bool ArkistoSivu::vieHakemistoon(const QString &polku)
{
    QDir mista( polku );

    QDirIterator iter( mista.path(),
                       QDir::Files,
                       QDirIterator::Subdirectories);
    QStringList tiedostot;

    while( iter.hasNext()) {
        iter.next();
        tiedostot.append(  mista.relativeFilePath(iter.filePath()) );
    }

    QString hakemistoon = QFileDialog::getExistingDirectory(this, tr("Valitse hakemisto, jonne arkisto kopioidaan"),
                                                            QDir::rootPath());

    if( hakemistoon.isEmpty()) return false;

    QDir minne( hakemistoon );
    minne.mkdir("liitteet");
    minne.mkdir("static");
    minne.mkdir("tositteet");
    minne.mkdir("raportit");


    QProgressDialog odota(tr("Kopioidaan arkistoa"), tr("Peruuta"),0, tiedostot.count(),this);
    int kopioitu = 0;
    for( const QString& tiedosto : tiedostot)
    {
        if( odota.wasCanceled())
            break;
        if( !QFile::copy( mista.absoluteFilePath(tiedosto), minne.absoluteFilePath(tiedosto) ) )
        {
            QMessageBox::critical(this, tr("Kopiointi ei onnistu"), tr("Tiedoston %1 kopiointi ei onnistunut.\n Kopiointi on keskeytetty.").arg(tiedosto) );
            return false;
        }
        odota.setValue(++kopioitu);
    }

    QMessageBox::information(this, tr("Arkiston kopiointi valmis"), tr("Arkisto on kopioitu hakemistoon %1.\n"
                                                                       "Avaa selaimella hakemistossa oleva index.html-tiedosto.").arg(hakemistoon));
    return true;
}
