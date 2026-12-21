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
#include "asiakastoimittajadlg.h"
#include "ui_asiakastoimittajadlg.h"

#include "maamodel.h"
#include "postinumerot.h"
#include "asiakastoimittajalistamodel.h"

#include "ibandelegaatti.h"
#include "validator/ytunnusvalidator.h"
#include "model/lasku.h"
#include "db/kirjanpito.h"
#include "laskutus/ryhmalasku/kielidelegaatti.h"
#include "maaritys/verkkolasku/verkkolaskumaaritys.h"
#include "pilvi/pilvikysely.h"

#include <QListWidgetItem>
#include <QInputDialog>

#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QPushButton>
#include <QMessageBox>
#include <utility>

AsiakasToimittajaDlg::AsiakasToimittajaDlg(QWidget *parent) :
    QDialog (parent),
    ui(new Ui::AsiakasToimittajaDlg)
{
    ui->setupUi(this);
    ui->yEdit->setValidator(new YTunnusValidator(false, this));

    ui->osastoLabel->hide();
    ui->osastoLista->hide();


    connect( ui->postinumeroEdit, &QLineEdit::textChanged, this, &AsiakasToimittajaDlg::haeToimipaikka);
    connect( ui->maaCombo, &QComboBox::currentTextChanged, this, &AsiakasToimittajaDlg::maaMuuttui);
    connect( ui->tilitLista, &QListWidget::itemChanged, this, &AsiakasToimittajaDlg::tarkastaTilit);

    connect( ui->yEdit, &QLineEdit::textEdited, this, &AsiakasToimittajaDlg::haeYTunnarilla);
    // Y-tunnus vaihtui: haulla toiselle yritykselle täytetty osoite ja
    // ehdokaslista eivät enää koske tätä yritystä
    // textChanged: myös ohjelman setText (esim. yrityshaku) laukaisee tarkistuksen
    connect( ui->yEdit, &QLineEdit::textChanged, this, [this](const QString& teksti) {
        if( teksti.trimmed().isEmpty())
            ++hakuKierros_;   // kesken oleva osoitehaku ei enää koske tätä
        if( !lookupY_.isEmpty() && teksti.trimmed() != lookupY_) {
            ui->ovtEdit->clear();
            ui->valittajaEdit->clear();
            ui->osastoLista->clear();
            lookupY_.clear();
        }
    });

    connect( ui->nimiEdit, &QLineEdit::textChanged, this, &AsiakasToimittajaDlg::nimiMuuttuu);
    connect( ui->emailEdit, &QLineEdit::textChanged, this, &AsiakasToimittajaDlg::taydennaLaskutavat);
    connect( ui->osoiteEdit, &QPlainTextEdit::textChanged, this, &AsiakasToimittajaDlg::taydennaLaskutavat);
    connect( ui->postinumeroEdit, &QLineEdit::textChanged, this, &AsiakasToimittajaDlg::taydennaLaskutavat);
    connect( ui->kaupunkiEdit, &QLineEdit::textChanged, this, &AsiakasToimittajaDlg::taydennaLaskutavat);
    connect( ui->ovtEdit, &QLineEdit::editingFinished, this, &AsiakasToimittajaDlg::taydennaLaskutavat);
    connect( ui->valittajaEdit, &QLineEdit::editingFinished, this, &AsiakasToimittajaDlg::taydennaLaskutavat);
    connect( ui->osastoLista, &QListWidget::itemClicked, this, &AsiakasToimittajaDlg::osastoValittu);

    connect( ui->haeNappi, &QPushButton::clicked, this, &AsiakasToimittajaDlg::haeNimella);
    connect( ui->buttonBox, &QDialogButtonBox::helpRequested, [] { kp()->ohje("/laskutus/rekisteri"); });

    ui->tilitLista->setItemDelegate( new IbanDelegaatti(this) );
    ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(false);

    alustaKielet();
    taydennaLaskutavat();
}

AsiakasToimittajaDlg::~AsiakasToimittajaDlg()
{
    delete ui;
}

QString AsiakasToimittajaDlg::yToAlv(QString ytunnus)
{
    if( YTunnusValidator::kelpaako(ytunnus))
        return ytunnus.remove('-').insert(0,"FI");
    return QString();
}

QString AsiakasToimittajaDlg::alvToY(QString alvtunnus)
{
    if( !alvtunnus.startsWith("FI"))
        return QString();

    alvtunnus.remove(0,2);
    alvtunnus.insert(7,'-');
    return alvtunnus;
}

void AsiakasToimittajaDlg::muokkaa(int id)
{
    lataa(id);

}

void AsiakasToimittajaDlg::uusi(const QString &nimi)
{
    tauluun();    
    ui->nimiEdit->setText(nimi);    
    ui->maksuaikaSpin->setValue(kp()->asetukset()->luku("LaskuMaksuaika", 14));
    show();
}

void AsiakasToimittajaDlg::ytunnuksella(const QString &ytunnus)
{
    tauluun();
    ui->yEdit->setText(ytunnus);
    haeYTunnarilla();    
}

void AsiakasToimittajaDlg::lataa(int id)
{
    KpKysely* haku = kpk( QString("/kumppanit/%1").arg(id));
    connect( haku, &KpKysely::vastaus,  this, &AsiakasToimittajaDlg::dataSaapuu);
    // Without this, a failed fetch leaves ladataan_ stuck at true forever
    // (it's only cleared from dataSaapuu()'s success path), permanently
    // disabling the OVT/Y-tunnus auto-fill checks below.
    connect( haku, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
        ladataan_ = false;
        QMessageBox::critical(this, tr("Tietojen hakeminen epäonnistui"), tr("%1 %2").arg(koodi).arg(selitys));
    });
    haku->kysy();
}

void AsiakasToimittajaDlg::tauluun(QVariantMap map)
{
    ladataan_ = true;

    id_ = map.value("id").toInt();

    ui->nimiEdit->setText( map.value("nimi").toString()  );
    ui->maaCombo->setModel( new MaaModel(this));
    QString maa = map.value("maa","fi").toString();

    ui->maaCombo->setCurrentIndex( ui->maaCombo->findData(maa, MaaModel::KoodiRooli));

    if( maa == "fi")
        ui->yEdit->setText( alvToY( map.value("alvtunnus").toString() ));
    else
        ui->alvEdit->setText( map.value("alvtunnus").toString() );
    maaMuuttui();

    ui->emailEdit->setText( map.value("email").toString() );
    ui->osoiteEdit->setPlainText( map.value("osoite").toString() );
    ui->postinumeroEdit->setText( map.value("postinumero").toString());
    ui->kaupunkiEdit->setText( map.value("kaupunki").toString());
    ui->osavaltioEdit->setText(map.value("osavaltio").toString());
    ui->puhelinEdit->setText(map.value("puhelin").toString());

    ui->ovtEdit->setText( map.value("ovt").toString());
    ui->valittajaEdit->setText(map.value("operaattori").toString());

    ui->tilitLista->clear();
    for(const auto& tili : map.value("iban").toList() ) {
        QListWidgetItem* item = new QListWidgetItem(tili.toString());
        item->setFlags( item->flags() | Qt::ItemIsEditable );
        ui->tilitLista->insertItem(0, item);
    }

    ui->ryhmatWidget->valitseRyhmat( map.value("ryhmat").toList() );

    taydennaLaskutavat();

    if( map.contains("kieli"))
        ui->kieliCombo->setCurrentIndex( ui->kieliCombo->findData( map.value("kieli")) );
    if( map.contains("laskutapa"))
        ui->laskutapaCombo->setCurrentIndex( ui->laskutapaCombo->findData( map.value("laskutapa")));
    ui->lisatietoEdit->setPlainText( map.value("lisatiedot").toString());

    if( map.contains("maksuaika")) {
        ui->maksuaikaCheck->setChecked(true);
        ui->maksuaikaSpin->setEnabled(true);
        ui->maksuaikaSpin->setValue(map.value("maksuaika").toInt());
    } else {
        ui->maksuaikaCheck->setChecked(false);
        ui->maksuaikaSpin->setEnabled(false);
        ui->maksuaikaSpin->setValue(kp()->asetukset()->luku("LaskuMaksuaika", 14));
    }

    tarkastaTilit();
    naytaVerkkolasku();
    maventalookup();

    ladataan_ = false;
}

void AsiakasToimittajaDlg::alustaKielet()
{
    KieliDelegaatti::alustaKieliCombo(ui->kieliCombo);
}

bool AsiakasToimittajaDlg::osoiteKunnossa()
{
    const QString maa = ui->maaCombo->currentData(MaaModel::KoodiRooli).toString();
    if( maa == "fi")
        return ui->osoiteEdit->toPlainText().length() > 3 &&
               ui->postinumeroEdit->text().length() == 5 &&
               ui->kaupunkiEdit->text().length() > 1;
    else
        return ui->osoiteEdit->toPlainText().length() > 3 &&
               ui->postinumeroEdit->text().length() > 3 &&
               ui->kaupunkiEdit->text().length() > 1;
}

void AsiakasToimittajaDlg::tuonti(const QVariantMap &map)
{
    QVariantMap uusi;

    if( map.contains("alvtunnus")) {
        tauluun(map);
        accept();
        return;
    }
    else {
        uusi.insert("nimi", map.contains("nimi") ? map.value("nimi") : map.value("kumppaninimi"));
        uusi.insert("iban", map.value("iban"));
        uusi.insert("osoite", map.contains("osoite") ? map.value("osoite") : map.value("kumppaniosoite"));
        uusi.insert("postinumero", map.contains("postinumero") ? map.value("postinumero") : map.value("kumppanipostinumero"));
        tauluun( uusi );
        haeToimipaikka();
    }
    ui->yEdit->setText( map.value("kumppaniytunnus").toString());
    if( ui->yEdit->hasAcceptableInput())
        haeYTunnarilla();
    else
        show();

}

void AsiakasToimittajaDlg::lisaaRyhmaan(int ryhma)
{
    ui->ryhmatWidget->valitseRyhmat( QVariantList() << ryhma );
}

void AsiakasToimittajaDlg::haeNimella()
{
    QNetworkRequest request( QUrl("https://avoindata.prh.fi/opendata-ytj-api/v3/companies?name="+ui->nimiEdit->text()));
    QNetworkReply *reply = kp()->networkManager()->get(request);
    connect( reply, &QNetworkReply::finished, this, &AsiakasToimittajaDlg::nimellaSaapuu);
}

void AsiakasToimittajaDlg::naytaVerkkolasku()
{
    bool ytunnari = ui->maaCombo->currentData(MaaModel::KoodiRooli).toString() == "fi" &&
            ui->yEdit->hasAcceptableInput();

    ui->yensinOhjeLabel->setVisible(!ytunnari);
    ui->valittajaEdit->setEnabled(ytunnari);
    ui->ovtEdit->setEnabled(ytunnari);

    // No guessed "0037"+Y-tunnus address: only what the address register returns
    // Y-tunnus changed: a lookup still in flight belongs to the old one
    if( !haettuYtunnus_.isEmpty() && haettuYtunnus_ != ui->yEdit->text())
        ++hakuKierros_;
    // Once per Y-tunnus: an empty result must not trigger the same lookup again
    if( ytunnari && ui->ovtEdit->text().isEmpty() && !ladataan_ && haettuYtunnus_ != ui->yEdit->text()) {
        haettuYtunnus_ = ui->yEdit->text();
        maventalookup();
    }
}

void AsiakasToimittajaDlg::taydennaLaskutavat()
{
    int laskutapa = ui->laskutapaCombo->currentData().toInt();
    ui->laskutapaCombo->clear();
    ui->laskutapaCombo->addItem(QIcon(":/pic/lucide/printer.svg"), tr("Tulostus"), Lasku::TULOSTETTAVA);
    if( ui->osoiteEdit->toPlainText().length() > 2 && ui->kaupunkiEdit->text().length() > 1)
        ui->laskutapaCombo->addItem(QIcon(":/pic/lucide/mail.svg"),tr("Postitus"), Lasku::POSTITUS);
    QRegularExpression emailRe(R"(^.*@.*\.\w+$)");
    const QString& spostiosoite = ui->emailEdit->text();
    if( emailRe.match( spostiosoite ).hasMatch() )
        ui->laskutapaCombo->addItem(QIcon(":/pic/lucide/mail.svg"), tr("Sähköposti"), Lasku::SAHKOPOSTI);
    if( ui->ovtEdit->text().length() > 11 && ui->valittajaEdit->text().length() > 5 ) {
        if( osoiteKunnossa()) {
            ui->laskutapaCombo->addItem(QIcon(":/pic/lucide/send.svg"), tr("Verkkolasku"), Lasku::VERKKOLASKU);
            if( kp()->asetukset()->onko("FinvoiceSuosi"))
                laskutapa = Lasku::VERKKOLASKU;
            ui->osoiteUrputus->hide();
        } else {
            ui->osoiteUrputus->show();
        }
    } else {
        ui->osoiteUrputus->show();
    }

    int indeksi = ui->laskutapaCombo->findData(laskutapa);
    if( indeksi > 0)
        ui->laskutapaCombo->setCurrentIndex(indeksi);

}

void AsiakasToimittajaDlg::maventalookup()
{
    const QString nimi = ui->nimiEdit->text().trimmed();

    if(kp()->asetukset()->luku("FinvoiceKaytossa") == VerkkolaskuMaaritys::MAVENTA && kp()->pilvi()->kayttajaPilvessa() ) {

        QString osoite = kp()->pilvi()->finvoiceOsoite() + "/lookup";

        PilviKysely *pk = new PilviKysely( kp()->pilvi(), KpKysely::GET,
                    osoite );
        pk->lisaaAttribuutti("mybid", kp()->asetukset()->ytunnus());
        if( ui->maaCombo->currentData(MaaModel::KoodiRooli).toString() == "fi" &&
                ui->yEdit->hasAcceptableInput())
            pk->lisaaAttribuutti("bid", ui->yEdit->text());
        else if( nimi.length() > 3)
            pk->lisaaAttribuutti("name", ui->nimiEdit->text());
        else
            return; // Ei edellytyksiä nimellä hakemiseen
        // Only the newest lookup may fill the fields: a reply for a previous
        // Y-tunnus/name arriving late is discarded
        const int kierros = ++hakuKierros_;
        connect( pk, &PilviKysely::vastaus, this, [this, kierros] (QVariant* data) {
            if( kierros == hakuKierros_ )
                maventalookupSaapuu(data);
        });
        connect( pk, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
            qWarning() << "AsiakasToimittajaDlg: maventa-haku epäonnistui" << koodi << selitys;
        });
        pk->kysy();
    }
}

void AsiakasToimittajaDlg::maventalookupSaapuu(QVariant* data) {
    QVariantList list = data->toList();

    ui->osastoLista->clear();

    // Tuloksen Y-tunnus muodossa 1234567-8 (FI12345678 muunnetaan), tai tyhjä
    auto yTunnus = [this](const QVariant& var) {
        QString bid = var.toMap().value("participant").toMap().value("bid").toString().remove(' ').toUpper();
        if( bid.startsWith("FI")) bid = alvToY(bid);
        return YTunnusValidator::kelpaako(bid) ? bid : QString();
    };
    const QString annettuY = ui->yEdit->text().remove(' ');

    // Nimihaussa (Y-tunnusta ei annettu) täytetään automaattisesti vain, jos
    // kaikki tulokset kuuluvat yhdelle, tunnistetulle yritykselle
    QSet<QString> yritykset;
    bool tunnistamaton = false;
    for(const QVariant& var : std::as_const( list )) {
        const QString y = yTunnus(var);
        if( y.isEmpty()) tunnistamaton = true; else yritykset.insert(y);
    }
    const bool saaTayttaa = !annettuY.isEmpty() || (yritykset.count() == 1 && !tunnistamaton);
    // Lista ja täytetyt kentät koskevat tätä Y-tunnusta (tai ainoaa löytynyttä)
    lookupY_ = !annettuY.isEmpty() ? annettuY : (yritykset.count() == 1 ? *yritykset.cbegin() : QString());

    for(const QVariant& var : std::as_const( list )) {
        QVariantMap map=var.toMap();

        const QString& ovt = map.value("eia").toString();
        const QString& valittaja = map.value("operator").toString();

        const QVariantMap participant = map.value("participant").toMap();
        const QString bid = yTunnus(var);
        const QString& nimi = participant.value("name").toString();


        if(ovt.contains(QRegularExpression("\\D"))) {
            continue;
        }

        // Kun Y-tunnus on jo annettu, toisen (tai tuntemattoman) yrityksen
        // osoitetta ei näytetä eikä täytetä
        if( !annettuY.isEmpty() && bid != annettuY)
            continue;

        if( saaTayttaa && ui->valittajaEdit->text().isEmpty()) {
            ui->ovtEdit->setText(ovt);
            ui->valittajaEdit->setText(valittaja);
        }

        if( saaTayttaa && ui->yEdit->text().isEmpty() && !bid.isEmpty())
            ui->yEdit->setText(bid);
        if( saaTayttaa && ui->nimiEdit->text().isEmpty()) {
            ui->nimiEdit->setText(nimi);
        }

        QListWidgetItem *item = new QListWidgetItem(nimi, ui->osastoLista);
        item->setData( OVTTUNNUS, ovt );
        item->setData( VALITTAJA, valittaja);
        item->setData( YTUNNUS, bid );

        const QString nykyinenOvt = ui->ovtEdit->text();
        const QString nykyinenValittaja = ui->valittajaEdit->text();

        if( !nykyinenOvt.isEmpty() && nykyinenOvt == ovt &&
            !nykyinenValittaja.isEmpty() && nykyinenValittaja == valittaja) {
            ui->osastoLista->setCurrentItem(item);
        }

    }

    naytaVerkkolasku();
    taydennaLaskutavat();

    ui->osastoLabel->setVisible( ui->osastoLista->count() );
    ui->osastoLista->setVisible( ui->osastoLista->count() );
}

void AsiakasToimittajaDlg::osastoValittu()
{
    QListWidgetItem* item = ui->osastoLista->currentItem();
    if( item ) {
        // Osoite kuuluu valitun ehdokkaan yritykselle: sidotaan sen Y-tunnukseen
        const QString itemY = item->data(YTUNNUS).toString();
        lookupY_ = itemY;
        if( !itemY.isEmpty() && ui->yEdit->text().trimmed().isEmpty())
            ui->yEdit->setText(itemY);
        ui->ovtEdit->setText( item->data(OVTTUNNUS).toString() );
        ui->valittajaEdit->setText( item->data(VALITTAJA).toString());
        naytaVerkkolasku();
        taydennaLaskutavat();
    }
}

void AsiakasToimittajaDlg::dataTauluun(const QVariant &data)
{
    qDebug() << data;


    QVariantMap tieto = data.toMap().value("companies").toList().value(0).toMap();

    QVariantList nimiLista = tieto.value("names").toList();
    for(const QVariant& nimiVar : std::as_const(nimiLista)) {
        const QVariantMap& nimiMap = nimiVar.toMap();
        if(!nimiMap.contains("endDate")) {
            ui->nimiEdit->setText( nimiMap.value("name").toString() );
        }
    }

    ui->yEdit->setText(tieto.value("businessId").toMap().value("value").toString());

    QVariantList osoitteet = tieto.value("addresses").toList();
    for(const auto& item : std::as_const( osoitteet )) {
        QVariantMap osoite = item.toMap();
        if( osoite.value("type").toInt() == 1 )
            continue;
        if( osoite.value("postOfficeBox").toString().length() > 0)
            ui->osoiteEdit->setPlainText("PL " + osoite.value("postOfficeBox").toString());
        else {
            const QString addr =
                ( osoite.value("co").toString().length() > 0 ? osoite.value("co").toString() + "\n" : "") +
                osoite.value("street").toString() + " " +
                osoite.value("buildingNumber").toString() + " " +
                osoite.value("entrance").toString() + " " +
                osoite.value("apartmentNumber").toString() +
                osoite.value("apartmentIdSuffix").toString();
            ui->osoiteEdit->setPlainText(addr);
        }

        ui->postinumeroEdit->setText( osoite.value("postCode").toString() );

        const auto& postOfficeList = osoite.value("postOffices").toList();
        for(const auto& officeItem : std::as_const(postOfficeList)  ) {
            const auto& officeMap = officeItem.toMap();
            if( officeMap.value("languageCode").toString() == "1")
                ui->kaupunkiEdit->setText(officeMap.value("city").toString());
        }
        break;
    }
}

void AsiakasToimittajaDlg::tarkastaTilit()
{
    bool tyhjat = false;
    for(int i=0; i < ui->tilitLista->count(); i++)
        if( ui->tilitLista->item(i)->data(Qt::EditRole).toString().isEmpty())
            tyhjat = true;

    if( !tyhjat) {
        QListWidgetItem* item = new QListWidgetItem("", ui->tilitLista);
        item->setFlags( item->flags() | Qt::ItemIsEditable );
    }
}

void AsiakasToimittajaDlg::maaMuuttui()
{
    QString maa = ui->maaCombo->currentData(MaaModel::KoodiRooli).toString();   
    QString alvReg = ui->maaCombo->currentData(MaaModel::AlvRegExpRooli).toString();

    ui->yLabel->setVisible( maa == "fi");
    ui->yEdit->setVisible( maa == "fi");    

    ui->alvlabel->setVisible( maa != "fi" && !alvReg.isEmpty());
    ui->alvEdit->setVisible( maa != "fi" && !alvReg.isEmpty());

    ui->osavaltioLabel->setVisible( maa != "fi");
    ui->osavaltioEdit->setVisible( maa != "fi");

    if(ui->alvEdit->isVisible() && ui->alvEdit->text().length() < 3)
        ui->alvEdit->setText( alvReg.left(2) );
    ui->alvEdit->setValidator( new QRegularExpressionValidator(QRegularExpression( alvReg ), this) );
}

void AsiakasToimittajaDlg::haeToimipaikka()
{
    QString toimipaikka = Postinumerot::toimipaikka( ui->postinumeroEdit->text() );
    if( !toimipaikka.isEmpty() && ui->maaCombo->currentData(MaaModel::KoodiRooli).toString() == "fi")
        ui->kaupunkiEdit->setText(toimipaikka);
}

void AsiakasToimittajaDlg::nimiMuuttuu()
{
    const QString& nimi = ui->nimiEdit->text().trimmed();
    ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled( !nimi.isEmpty() );
}

void AsiakasToimittajaDlg::accept()
{
    QVariantMap map;

    map.insert("nimi", ui->nimiEdit->text().trimmed());

    QString maa =  ui->maaCombo->currentData(MaaModel::KoodiRooli).toString();
    map.insert("maa", maa);

    if( maa == "fi") {
        if( !ui->yEdit->text().isEmpty())
            map.insert("alvtunnus", yToAlv( ui->yEdit->text() ));
    } else {
        if( ui->alvEdit->isVisible() && ui->alvEdit->text().length()>3 && ui->alvEdit->hasAcceptableInput())
            map.insert("alvtunnus", ui->alvEdit->text());
    }

    if( !ui->osoiteEdit->toPlainText().isEmpty())
        map.insert("osoite", ui->osoiteEdit->toPlainText());

    if( !ui->postinumeroEdit->text().isEmpty() )
        map.insert("postinumero", ui->postinumeroEdit->text());

    if( !ui->kaupunkiEdit->text().isEmpty())
        map.insert("kaupunki", ui->kaupunkiEdit->text());
    if( !ui->osavaltioEdit->text().isEmpty() && ui->osavaltioEdit->isVisible())
        map.insert("osavaltio", ui->osavaltioEdit->text());

    if( !ui->emailEdit->text().isEmpty())
        map.insert("email", ui->emailEdit->text());
    if( !ui->puhelinEdit->text().isEmpty())
        map.insert("puhelin", ui->puhelinEdit->text());

    QVariantList tililista;
    for(int i=0; i<ui->tilitLista->count(); i++)
        if( !ui->tilitLista->item(i)->data(Qt::EditRole).toString().isEmpty())
            tililista.append( ui->tilitLista->item(i)->data(Qt::EditRole) );

    map.insert("iban", tililista);
    map.insert("kieli", ui->kieliCombo->currentData().toString());
    map.insert("laskutapa", ui->laskutapaCombo->currentData().toInt());
    map.insert("lisatiedot", ui->lisatietoEdit->toPlainText());

    if( !ui->ovtEdit->text().isEmpty() )
        map.insert("ovt", ui->ovtEdit->text());
    if( !ui->valittajaEdit->text().isEmpty())
        map.insert("operaattori", ui->valittajaEdit->text());

    if( ui->maksuaikaCheck->isChecked())
        map.insert("maksuaika", ui->maksuaikaSpin->value());

    QVariantList valitutRyhmat = ui->ryhmatWidget->valitutRyhmat();
    if( !valitutRyhmat.isEmpty())
        map.insert("ryhmat", valitutRyhmat);

    // Block saving if name or business-id duplicates an existing record.
    // Applies to new records (id_==0) and to edits where the name/alvtunnus changed.
    {
        AsiakasToimittajaListaModel* malli = AsiakasToimittajaListaModel::instanssi();
        const QString nimi = map.value("nimi").toString();
        const QString tunnus = map.value("alvtunnus").toString();

        // Check Y-tunnus / alvtunnus duplicate
        if( !tunnus.isEmpty() ) {
            const int dupId = malli->idAlvTunnuksella(tunnus);
            if( dupId && dupId != id_ ) {
                const QString dupNimi = malli->nimi(dupId);
                QMessageBox::warning(this,
                    tr("Rekisterinumero on jo käytössä"),
                    tr("Rekisterinumero %1 on jo käytössä: \"%2\".\nTallentaminen estetty.").arg(tunnus, dupNimi));
                ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(true);
                return;
            }
        }

        // Check name duplicate
        if( !nimi.isEmpty() ) {
            const int dupId = malli->idNimella(nimi);
            if( dupId && dupId != id_ ) {
                QMessageBox::warning(this,
                    tr("Nimi on jo käytössä"),
                    tr("Asiakas tai toimittaja nimeltä \"%1\" on jo olemassa.\nTallentaminen estetty.").arg(nimi));
                ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(true);
                return;
            }
        }
    }

    KpKysely* kysely = nullptr;
        kysely = id_ ? kpk( QString("/kumppanit/%1").arg(id_) , KpKysely::PUT ) :
                       kpk( "/kumppanit", KpKysely::POST);

    connect(kysely, &KpKysely::vastaus, this, &AsiakasToimittajaDlg::tallennusValmis  );
    connect(kysely, &KpKysely::virhe, this, [this](int virhe, const QString& selitys) {
        kp()->odotusKursori(false);
        ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(true);
        QMessageBox::critical(this, tr("Tallennus epäonnistui"),
                              tr("Asiakas- tai toimittajatietojen tallentaminen epäonnistui.\n%1 %2").arg(virhe).arg(selitys));
    });
    // odotusKursori(true) must be set before kysy(), since kysy() can emit
    // virhe() synchronously; otherwise the matching odotusKursori(false)
    // above would run before this one, leaving the wait cursor stuck on.
    kp()->odotusKursori(true);
    ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(false);
    kysely->kysy(map);

}

void AsiakasToimittajaDlg::reject()
{
    QDialog::reject();
    ui->buttonBox->button(QDialogButtonBox::Ok)->setDefault(true);
}

void AsiakasToimittajaDlg::dataSaapuu(QVariant *data)
{     
    tauluun( data->toMap() );
    show();
}


void AsiakasToimittajaDlg::haeYTunnarilla()
{
    if( ui->yEdit->hasAcceptableInput() && !ladataan_) {
        QNetworkRequest request( QUrl("https://avoindata.prh.fi/opendata-ytj-api/v3/companies?businessId=" + ui->yEdit->text()));
        QNetworkReply *reply = kp()->networkManager()->get(request);
        connect( reply, &QNetworkReply::finished, this, &AsiakasToimittajaDlg::yTietoSaapuu);
    }
}

void AsiakasToimittajaDlg::yTietoSaapuu()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply*>( sender());
    reply->deleteLater();

    if( reply->error() != QNetworkReply::NoError) {
        if( !isVisible())
            show();
        QMessageBox::warning(this, tr("Tietojen haku epäonnistui"),
                             tr("Yritystietojen hakeminen palvelusta epäonnistui.\n%1").arg(reply->errorString()));
        naytaVerkkolasku();
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson( reply->readAll(), &parseError );
    if( parseError.error != QJsonParseError::NoError) {
        if( !isVisible())
            show();
        QMessageBox::warning(this, tr("Tietojen haku epäonnistui"),
                             tr("Yritystietojen vastaus oli virheellinen.\n%1").arg(parseError.errorString()));
        naytaVerkkolasku();
        return;
    }

    QVariant var = doc.toVariant();
    if( var.toMap().value("companies").toList().isEmpty()) {
        if( !isVisible())
            show();
        naytaVerkkolasku();
        return;
    }
    dataTauluun(var);
    naytaVerkkolasku();

    if( !isVisible() )
        accept();

}

void AsiakasToimittajaDlg::nimellaSaapuu()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply*>( sender());
    QVariant var = QJsonDocument::fromJson( reply->readAll() ).toVariant();
    reply->deleteLater();

    // Name -> Y-tunnus (trade register) -> e-invoice address by Y-tunnus.
    // A name search often returns several companies: the user picks one.
    const QVariantList yritykset = var.toMap().value("companies").toList();
    if( yritykset.length() == 1) {
        dataTauluun(var);
    } else if( yritykset.length() > 1 && ui->yEdit->text().isEmpty() ) {
        QStringList valinnat;
        for( const QVariant& y : yritykset ) {
            const QVariantMap m = y.toMap();
            QString nimi;
            for( const QVariant& n : m.value("names").toList() )
                if( !n.toMap().contains("endDate") ) { nimi = n.toMap().value("name").toString(); break; }
            if( nimi.isEmpty() )
                nimi = m.value("names").toList().value(0).toMap().value("name").toString();
            valinnat << QStringLiteral("%1  (%2)").arg(nimi, m.value("businessId").toMap().value("value").toString());
        }
        bool ok = false;
        const QString valittu = QInputDialog::getItem(this, tr("Valitse yritys"),
                tr("Nimellä löytyi useita yrityksiä. Valitse oikea, niin verkkolaskuosoite haetaan sen Y-tunnuksella:"),
                valinnat, 0, false, &ok);
        if( !ok )
            return;     // cancelled: no name-based lookup that could fill in a guess
        const int i = valinnat.indexOf(valittu);
        dataTauluun( QVariantMap{{"companies", QVariantList{ yritykset.at(i) }}} );
    }
    maventalookup();
}

void AsiakasToimittajaDlg::tallennusValmis(QVariant *data)
{
    kp()->odotusKursori(false);
    QVariantMap map = data->toMap();

    QDialog::accept();

    emit kumppaniTallennettu(map);
    emit kp()->kirjanpitoaMuokattu();
}
