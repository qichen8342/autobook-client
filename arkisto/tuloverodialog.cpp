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
#include "tuloverodialog.h"
#include "ui_tuloverodialog.h"

#include "db/kirjanpito.h"
#include "model/tosite.h"
#include "model/tositevienti.h"
#include "model/tositeviennit.h"
#include "liite/liitteetmodel.h"
#include "db/tositetyyppimodel.h"
#include <QPushButton>
#include <QMessageBox>
#include <QSettings>
#include "tools/ikkunankoko.h"

TuloveroDialog::TuloveroDialog(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::TuloveroDialog)
{
    ui->setupUi(this);   


    // Täsmällinen kuvaus siitä, milloin laskelma on oikea ja mitä tarkistaa
    ui->label_10->setTextFormat(Qt::RichText);
    ui->label_10->setWordWrap(true);
    paivitaOhje();

    connect( ui->tuloEdit, &KpEuroEdit::textEdited, this, &TuloveroDialog::paivitaTulos);
    connect( ui->vahennysEdit, &KpEuroEdit::textEdited, this, &TuloveroDialog::paivitaTulos);
    connect( ui->puoliVahennysEdit, &KpEuroEdit::textEdited, this, &TuloveroDialog::paivitaTulos);

    connect( ui->tulosEdit, &KpEuroEdit::textEdited, this, &TuloveroDialog::paivitaLopullinenTulos);
    connect( ui->tappioEdit, &KpEuroEdit::textEdited, this, &TuloveroDialog::paivitaLopullinenTulos);

    connect( ui->loppuTulosEdit, &KpEuroEdit::textEdited, this, &TuloveroDialog::paivitaVero);

    connect( ui->veroEdit, &KpEuroEdit::textEdited, this, &TuloveroDialog::paivitaJaannos);
    connect( ui->maksetutEdit, &KpEuroEdit::textEdited, this, &TuloveroDialog::paivitaJaannos);

    connect( ui->buttonBox, &QDialogButtonBox::helpRequested, [] { kp()->ohje("tilikaudet/tilinpaatos/tulovero/");});

    setAttribute(Qt::WA_DeleteOnClose);

    restoreGeometry( kp()->settings()->value("TuloveroDialog").toByteArray() );

    // Korkeus aina sisällön mukaan (ei tallennettua tai .ui-tiedoston 709 px:n
    // korkeutta, joka jätti tyhjää tilaa ja painoi painikkeet näytön alle)
    sovitaSisaltoon(this, 560, 800);
}

QString TuloveroDialog::verotettavaOtsikko() const
{
    if( lahde_ == QLatin1String("6B") )
        return tr("Verotettava tulo (6B)");
    if( lahde_ == QLatin1String("6B-luonnos") )
        return tr("Verotettava tulo (6B-luonnos)");
    if( !lahde_.isEmpty() )
        return tr("Verotettava tulo (%1)").arg(lahde_);    // tuntematon lähde näytetään
    return QString();
}

void TuloveroDialog::paivitaOhje()
{
    if( !lahde_.isEmpty() ) {
        // Verotettava tulo veroilmoitukselta: kulurivit piiloon, oma otsikko ja huomautus
        const bool luonnos = lahde_ == QLatin1String("6B-luonnos");
        // Vanhentunut veroilmoitus: selvä varoitus, kirjaamista ei estetä
        QString varoitus;
        if( vanhentunut_ ) {
            QString teksti = tr("Kirjanpitoa on muutettu veroilmoituksen (luonnoksen) tallentamisen jälkeen – päivitä veroilmoitus ennen tuloveron kirjaamista.");
            if( lahdeAika_.isValid() )
                teksti += QStringLiteral(" ") + tr("Veroilmoitus tallennettu %1.").arg(lahdeAika_.toLocalTime().toString("dd.MM.yyyy hh:mm"));
            varoitus = QStringLiteral("<p style='color:#b91c1c'><b>&#9888; %1</b></p>").arg(teksti.toHtmlEscaped());
        }
        ui->label_10->setText( varoitus + QStringLiteral("<p>%1</p>").arg(
            (luonnos
             ? tr("Verotettava tulo on otettu tallennetusta, vielä lähettämättömästä veroilmoituksen (6B) luonnoksesta. Tarkista luku ennen kirjaamista.")
             : tr("Verotettava tulo on otettu annetusta veroilmoituksesta (6B)."))
            .toHtmlEscaped() + QStringLiteral("</p><p>") +
            tr("Tarkista itse: aiempien vuosien vahvistetut tappiot (OmaVero, verotuspäätös) kenttään \"Vähennettävä aiempi tappio\" ja tilikauden aikana maksetut ennakkoverot kenttään \"Maksetut ennakkoverot\".").toHtmlEscaped()));
        ui->label_3->setText( verotettavaOtsikko() );
        for( QWidget* w : {static_cast<QWidget*>(ui->label_2), static_cast<QWidget*>(ui->vahennysEdit),
                           static_cast<QWidget*>(ui->label_8), static_cast<QWidget*>(ui->puoliVahennysEdit)} )
            w->hide();
        return;
    }
    ui->label_10->setText(
        QStringLiteral("<p>%1</p><ul style='margin-left:-20px'><li>%2</li><li>%3</li><li>%4</li><li>%5</li></ul><p>%6</p>")
            .arg(tr("Ohjelman laskelma on oikea vain, jos:").toHtmlEscaped(),
                 tr("kaikki tulot ovat veronalaisia (ei verovapaita tuloja, kuten osinkoja)").toHtmlEscaped(),
                 tr("kaikki kulut ovat täysin vähennyskelpoisia, edustuskulut 50 %").toHtmlEscaped(),
                 tr("vähennyskelvottomia kuluja ei ole (sakot, viivästysmaksut, veronlisäykset, viivekorot, vähennyskelvottomat poistot)").toHtmlEscaped(),
                 tr("kirjanpidon poistot eivät ylitä verotuksen enimmäispoistoja").toHtmlEscaped(),
                 tr("Tarkista itse: aiempien vuosien vahvistetut tappiot (OmaVero, verotuspäätös) kenttään \"Vähennettävä aiempi tappio\" ja tilikauden aikana maksetut ennakkoverot kenttään \"Maksetut ennakkoverot\".").toHtmlEscaped()));
}

TuloveroDialog::~TuloveroDialog()
{
    kp()->settings()->setValue("TuloveroDialog", saveGeometry());

    delete ui;
}

void TuloveroDialog::alusta(const QVariantMap &verolaskelma, const Tilikausi &tilikausi)
{
    tilikausi_ = tilikausi;

    ui->tuloEdit->setEuro( verolaskelma.value("tulo").toString());

    ui->vahennysEdit->setEuro(  verolaskelma.value("taysivahennys").toString() );
    ui->puoliVahennysEdit->setEuro( verolaskelma.value("puolivahennys").toString());
    ui->maksetutEdit->setEuro( verolaskelma.value("ennakko").toString());

    lahde_ = verolaskelma.value("lahde").toString();
    vanhentunut_ = !lahde_.isEmpty() && verolaskelma.value("vanhentunut").toBool();
    lahdeAika_ = QDateTime::fromString(verolaskelma.value("lahdeAika").toString(), Qt::ISODate);
    paivitaOhje();

    paivitaTulos();

}

void TuloveroDialog::accept()
{
    if( !ui->jaaveroaEdit->asCents()) {

        QMessageBox::information(this, tr("Tuloveron kirjaaminen"),
                                 tr("Ennakkovero täsmää täysin tuloveroon, eikä tuloveroa jää "
                                    "myöhemmin tilitettäväksi.\n"
                                    "Tallenna veroilmoituksesi osaksi kirjanpitoa."));
        QDialog::accept();
        return;
    }

    ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(false);

    Tosite* tosite = new Tosite(this);
    tosite->asetaTyyppi(TositeTyyppi::TULOVERO);
    tosite->asetaPvm( tilikausi_.paattyy());
    tosite->asetaOtsikko(tr("Tuloveron jaksotus tilikaudelta %1").arg(tilikausi_.kausivaliTekstina()));
    tosite->asetaSarja( kp()->tositeTyypit()->sarja( TositeTyyppi::TULOVERO ) ) ;

    QString selite = tr("Tuloveron jaksotus tilikaudelta %1").arg(tilikausi_.kausivaliTekstina());

    TositeVienti jaksovienti;
    jaksovienti.setPvm(tilikausi_.paattyy());
    jaksovienti.setTili(kp()->asetukset()->luku("Tuloverojaksotustili", 9940));
    if( ui->jaaveroaEdit->asCents() > 0)
        jaksovienti.setDebet(ui->jaaveroaEdit->asCents());
    else
        jaksovienti.setKredit(0 - ui->jaaveroaEdit->asCents());
    jaksovienti.setJaksoalkaa( tilikausi_.alkaa() );
    jaksovienti.setJaksoloppuu( tilikausi_.paattyy());
    jaksovienti.setJaksotustili( kp()->asetukset()->luku("Tuloverojaksotasetili", 2981) );
    jaksovienti.setSelite(selite);
    tosite->viennit()->lisaa(jaksovienti);

    TositeVienti siirtovienti;
    siirtovienti.setPvm(tilikausi_.paattyy());
    siirtovienti.setEra(-1);        // Oma tase-eränsä
    if( ui->jaaveroaEdit->asCents() > 0) {
        siirtovienti.setTili(kp()->asetukset()->luku("Tuloverosiirtovelat", 2968));
        siirtovienti.setKredit(ui->jaaveroaEdit->asCents());
    } else {
        siirtovienti.setTili(kp()->asetukset()->luku("Tuloverosiirtosaamiset", 1813));
        siirtovienti.setDebet(0 - ui->jaaveroaEdit->asCents());
    }
    siirtovienti.setSelite(selite);
    tosite->viennit()->lisaa(siirtovienti);
    tosite->liitteet()->lisaa( liite(), "verolaskelma.pdf", "verolaskelma" );


    connect( tosite, &Tosite::talletettu, this, &TuloveroDialog::kirjattu);
    tosite->tallenna();
}


void TuloveroDialog::paivitaTulos()
{
    ui->tulosEdit->setCents( ui->tuloEdit->asCents() - ui->vahennysEdit->asCents() - ui->puoliVahennysEdit->asCents() / 2 );
    paivitaLopullinenTulos();
}


void TuloveroDialog::paivitaLopullinenTulos()
{
    ui->loppuTulosEdit->setEuro(ui->tulosEdit->euro() - ui->tappioEdit->euro());
    paivitaVero();    
}


void TuloveroDialog::paivitaVero()
{    

    Euro tulos = ui->loppuTulosEdit->euro();

    if( tulos > Euro::Zero)
        ui->veroEdit->setCents( tulos.cents() / 5 );    // 20 % vero
    else
        ui->veroEdit->setEuro( Euro::Zero);
    paivitaJaannos();
}

void TuloveroDialog::paivitaJaannos()
{
    ui->jaaveroaEdit->setValue( ui->veroEdit->value() - ui->maksetutEdit->value());
}

void TuloveroDialog::kirjattu()
{
    QMessageBox::information(this, tr("Tuloveron kirjaus tallennettu"),
                             tr("Tuloverot on kirjattu.\n"
                                "Säilytä veroilmoitus ja mahdolliset verolaskelmasi "
                                "kirjanpitosi yhteydessä."));
    emit tallennettu();
    QDialog::accept();
}

QByteArray TuloveroDialog::liite() const
{
    RaportinKirjoittaja rk;
    rk.asetaOtsikko( tr("Tuloverolaskelma") );
    rk.asetaKausiteksti( tilikausi_.kausivaliTekstina() );

    rk.lisaaVenyvaSarake();
    rk.lisaaEurosarake();
    rk.lisaaTyhjaRivi();

    rivi(rk, tr("Veronalainen tulo yhteensä"), ui->tuloEdit->euro());
    rk.lisaaTyhjaRivi();
    if( lahde_.isEmpty() ) {
        rivi(rk, tr("Kokonaan vähennyskelpoiset kulut"), ui->vahennysEdit->euro());
        rivi(rk, tr("Puoleksi vähennyskelpoiset kulut"), ui->puoliVahennysEdit->euro());
        rivi(rk, tr("Vähennyskelpoiset kulut yhteensä"), ui->vahennysEdit->euro() + ui->puoliVahennysEdit->euro()/2);
        rk.lisaaTyhjaRivi();
        rivi(rk, tr("Verotettava tulos"), ui->tulosEdit->euro());
    } else {
        // Veroilmoitukselta: kulurivien sijaan verotettava tulo ja lähde
        rivi(rk, verotettavaOtsikko(), ui->tulosEdit->euro());
        RaporttiRivi huom;
        huom.lisaa( lahde_ == QLatin1String("6B-luonnos")
                    ? tr("Lähde: veroilmoituksen (6B) luonnos, ei vielä lähetetty")
                    : tr("Lähde: annettu veroilmoitus (6B)"), 2 );
        rk.lisaaRivi(huom);
    }
    rivi(rk, tr("Vähennettävä aiempi tappio"), ui->tappioEdit->euro());
    rk.lisaaTyhjaRivi();
    rivi(rk, tr("Lopullinen verotettava tulos"), ui->loppuTulosEdit->euro());
    rivi(rk, tr("Tuloveron määrä"), ui->veroEdit->euro());
    rk.lisaaTyhjaRivi();
    rivi(rk, tr("Maksetut tuloverot"), ui->maksetutEdit->euro());
    rivi(rk, tr("Maksamaton tulovero"), ui->jaaveroaEdit->euro());

    return rk.pdf(false, true);
}

void TuloveroDialog::rivi(RaportinKirjoittaja &rk, const QString &teksti, const Euro &maara)
{
    RaporttiRivi rivi;
    rivi.lisaa( teksti );
    rivi.lisaa( maara, true);
    rk.lisaaRivi(rivi);
}
