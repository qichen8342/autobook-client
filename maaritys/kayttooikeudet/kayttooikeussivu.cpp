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
#include "kayttooikeussivu.h"
#include "ui_kayttooikeudet.h"
#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"
#include "kutsudialog.h"
#include "testing/integrationtesthooks.h"
#include <QSortFilterProxyModel>
#include <QMessageBox>
#include <QHBoxLayout>
#include <QGroupBox>
#include <algorithm>

#include "ui_oikeuswidget.h"

KayttoOikeusSivu::KayttoOikeusSivu() :
    ui(new Ui::KayttoOikeudet),
    oikeusUi{new Ui::OikeusWidget},
    model(new KayttooikeusModel(this))
{
    ui->setupUi(this);
    oikeusUi->setupUi(ui->oikeusWidget);
    // Lomakkeen kaksi saraketta olivat kiinteissä 181 px laatikoissa: muilla kielillä
    // kuin suomeksi valintaruutujen tekstit katkesivat. Asetellaan sarakkeet layoutiin,
    // jolloin leveys seuraa tekstiä ja vierityspalkki ilmestyy tarvittaessa.
    {
        QHBoxLayout* sarakkeet = new QHBoxLayout(oikeusUi->scrollAreaWidgetContents);
        sarakkeet->addWidget(oikeusUi->layoutWidget, 0, Qt::AlignTop);
        sarakkeet->addWidget(oikeusUi->layoutWidget1, 0, Qt::AlignTop);
        sarakkeet->addStretch();
        oikeusUi->scrollArea->setWidgetResizable(true);
        // Lomakkeessa ruuduilla ja ryhmillä on kiinteät enimmäisleveydet: vapautetaan
        for( QWidget* w : oikeusUi->scrollAreaWidgetContents->findChildren<QWidget*>())
            w->setMaximumWidth(QWIDGETSIZE_MAX);
        // Osa ryhmistä on aseteltu absoluuttisilla koordinaateilla (ei layoutia):
        // annetaan niille pystylayout alkuperäisessä järjestyksessä.
        for( QGroupBox* ryhma : oikeusUi->scrollAreaWidgetContents->findChildren<QGroupBox*>()) {
            if( ryhma->layout()) continue;
            QList<QWidget*> lapset = ryhma->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly);
            std::sort(lapset.begin(), lapset.end(), [](QWidget* a, QWidget* b) { return a->y() < b->y(); });
            QVBoxLayout* pysty = new QVBoxLayout(ryhma);
            for( QWidget* w : lapset) pysty->addWidget(w);
        }
    }
    // Laskujen kierto (hyväksyntä) ei ole AutoBookissa käytössä: oikeusryhmä piilotetaan
    oikeusUi->groupBox_6->hide();

    ui->oikeusWidget->alusta();

    QSortFilterProxyModel *proxy = new QSortFilterProxyModel(this);
    proxy->setSourceModel(model);
    proxy->setSortRole(Qt::DisplayRole);

    ui->view->setModel(proxy);


    connect( ui->view, &QListView::clicked, this, &KayttoOikeusSivu::naytaValittu );
    connect( model, &KayttooikeusModel::modelReset, this, &KayttoOikeusSivu::malliNollattu);
    connect( ui->lisaysEdit, &QLineEdit::textEdited, this, &KayttoOikeusSivu::tarkastaNimi);
    connect( ui->lisaysEdit, &QLineEdit::returnPressed, this, &KayttoOikeusSivu::lisaaKayttaja);
    connect( ui->lisaysNappi, &QPushButton::clicked, this, &KayttoOikeusSivu::lisaaKayttaja);
    connect( ui->tallennaNappi, &QPushButton::clicked, this, &KayttoOikeusSivu::tallennaOikeudet);
    connect( ui->kaikkiNappi, &QPushButton::clicked, this, &KayttoOikeusSivu::kaikkiOikeudet);
    connect( ui->poistaNappi, &QPushButton::clicked, this, &KayttoOikeusSivu::poistaOikeudet);
    connect( ui->kutsuButton, &QPushButton::clicked, this, &KayttoOikeusSivu::kutsu);
    connect( ui->uusikutsuBtn, &QPushButton::clicked, this, &KayttoOikeusSivu::uusiKutsu);

    connect( ui->oikeusWidget, &OikeusWidget::muokattu, this, &KayttoOikeusSivu::tarkastaMuokattu);

    // .ui-tiedoston paikkatekstit eivät kuulu näkyviin ennen kuin käyttäjä on valittu
    ui->nimiLabel->clear();
    ui->emailLabel->clear();
}

KayttoOikeusSivu::~KayttoOikeusSivu()
{
    delete ui;
    delete oikeusUi;
}

void KayttoOikeusSivu::changeEvent(QEvent *event)
{
    MaaritysWidget::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        // retranslateUi palauttaisi .ui-tiedoston paikkatekstit ("Nimi", "osoite@fi");
        // säilytetään valitun käyttäjän tiedot tai tyhjä, jottei teksti vilku
        const QString nimi = ui->nimiLabel->text();
        const QString email = ui->emailLabel->text();
        ui->retranslateUi(this);
        ui->nimiLabel->setText(nykyisenEmail_.isEmpty() ? QString() : nimi);
        ui->emailLabel->setText(nykyisenEmail_.isEmpty() ? QString() : email);
    }
}

bool KayttoOikeusSivu::nollaa()
{
    model->paivita();
    return true;
}

void KayttoOikeusSivu::naytaValittu(const QModelIndex &index)
{
    ui->nimiLabel->setText( index.data(KayttooikeusModel::NimiRooli).toString());
    ui->emailLabel->setText(index.data(KayttooikeusModel::EmailRooli).toString());

    QStringList oikeusLista = index.data(KayttooikeusModel::OikeusRooli).toStringList();
    omistaja_ = oikeusLista.contains("Om");


    ui->omistajaLabel->setVisible(omistaja_);

    ui->poistaNappi->setDisabled(omistaja_);
    ui->uusikutsuBtn->setVisible( !index.data(KayttooikeusModel::VahvistettuRooli).toBool() );

    ui->oikeusWidget->aseta( oikeusLista );
    nykyisenEmail_ = ui->emailLabel->text();
    tarkastaMuokattu();
}

void KayttoOikeusSivu::malliNollattu()
{
    if (!model->rowCount()) {
        ui->nimiLabel->clear();
        ui->emailLabel->clear();
        ui->omistajaLabel->setVisible(false);
        ui->poistaNappi->setEnabled(false);
        ui->uusikutsuBtn->setVisible(false);
        ui->oikeusWidget->eimitaan();
        nykyisenEmail_.clear();
        tarkastaMuokattu();
        return;
    }

    QModelIndex valittava = model->index(0);
    for(int i=0; i<model->rowCount();i++) {
        if( model->index(i).data(KayttooikeusModel::EmailRooli).toString() == nykyisenEmail_) {
            valittava = model->index(i);
            break;
        }
    }
    ui->view->selectionModel()->select(valittava, QItemSelectionModel::SelectCurrent);
    naytaValittu(valittava);
}

void KayttoOikeusSivu::tarkastaNimi()
{
    if (IntegrationTestHooks::mode() &&
        (!kp()->pilvi() || kp()->pilvi()->pilviLoginOsoite().trimmed().isEmpty())) {
        ui->lisaysNappi->setEnabled(false);
        ui->kutsuButton->setEnabled(false);
        return;
    }

    ui->lisaysNappi->setEnabled(false);
    ui->lisaysNappi->setToolTip(QString());
    ui->kutsuButton->setEnabled(false);
    ui->kutsuButton->setToolTip(QString());

    QRegularExpression emailRe(R"(^.*@.*\.\w+$)");
    // Kirjautuminen tapahtuu Google-tilillä: muulle osoitteelle annettu
    // oikeus olisi käyttökelvoton
    if( emailRe.match( ui->lisaysEdit->text()).hasMatch() && !KutsuDialog::onkoGoogleOsoite(ui->lisaysEdit->text()) ) {
        ui->lisaysNappi->setToolTip(KutsuDialog::googleVaatimus());
        ui->kutsuButton->setToolTip(KutsuDialog::googleVaatimus());
    } else if( emailRe.match( ui->lisaysEdit->text()).hasMatch() ) {
        ui->lisaysNappi->setToolTip(tr("Haetaan tietoja..."));
        ui->kutsuButton->setToolTip(tr("Haetaan tietoja..."));
        KpKysely* kysely = kpk( QString("%1/users/%2")
                                .arg(kp()->pilvi()->pilviLoginOsoite(), ui->lisaysEdit->text()));
        connect(kysely, &KpKysely::vastaus, this, [this] (QVariant* data) {
            const bool loytyi = !data->toMap().isEmpty();
            // Palvelin luo Gmail-osoitteelle tunnuksen lisättäessä, joten
            // lisäys onnistuu myös vielä kirjautumattomalle
            this->ui->lisaysNappi->setEnabled( true );
            this->ui->lisaysNappi->setToolTip( loytyi ? QString() :
                tr("Käyttäjä ei ole vielä kirjautunut AutoBookiin. Kirjanpito näkyy hänelle, kun hän kirjautuu tällä Google-tilillä."));
            this->ui->kutsuButton->setEnabled( !loytyi );
            this->ui->kutsuButton->setToolTip( loytyi ?
                tr("Käyttäjällä on jo AutoBook-tunnus - käytä Lisää-painiketta.") : QString());
            haettuNimi_ = data->toMap().value("name").toString();
        });
        connect(kysely, &KpKysely::virhe, this, [this] (int virhe) {
            const bool voiKutsua = virhe == 203;
            this->ui->kutsuButton->setEnabled( voiKutsua );
            // 203 = käyttäjää ei ole vielä: lisäys luo tunnuksen
            this->ui->lisaysNappi->setEnabled( voiKutsua );
            this->ui->kutsuButton->setToolTip( voiKutsua ? QString() :
                tr("Käyttäjätietojen hakeminen epäonnistui. Tarkista verkkoyhteys ja yritä uudelleen."));
            this->ui->lisaysNappi->setToolTip( voiKutsua
                ? tr("Käyttäjä ei ole vielä kirjautunut AutoBookiin. Kirjanpito näkyy hänelle, kun hän kirjautuu tällä Google-tilillä.")
                : tr("Käyttäjätietojen hakeminen epäonnistui. Tarkista verkkoyhteys ja yritä uudelleen."));
        });
        kysely->kysy();
    } else if( !ui->lisaysEdit->text().isEmpty() ) {
        ui->lisaysNappi->setToolTip(tr("Anna kelvollinen sähköpostiosoite."));
        ui->kutsuButton->setToolTip(tr("Anna kelvollinen sähköpostiosoite."));
    }
}


void KayttoOikeusSivu::lisaaKayttaja()
{
    if( !ui->lisaysNappi->isEnabled())
        return;

    ui->lisaysNappi->setEnabled(false);
    nykyisenEmail_ = ui->lisaysEdit->text();
    ui->lisaysEdit->clear();
    QModelIndex uusi = model->lisaa(nykyisenEmail_, haettuNimi_);
    ui->view->clearSelection();
    ui->view->selectionModel()->select(uusi, QItemSelectionModel::SelectCurrent);
    naytaValittu(  uusi );
}

void KayttoOikeusSivu::tallennaOikeudet()
{
    KpKysely* kysely = kpk( QString("%1/permissions/%2")
                            .arg(kp()->pilvi()->pilviLoginOsoite())
                            .arg(kp()->pilvi()->pilviId()),
                            KpKysely::PATCH);
    kysely->connect(kysely, &KpKysely::vastaus, this, &KayttoOikeusSivu::tallennettu);
    connect(kysely, &KpKysely::virhe, this, [this](int virhe, const QString& selitys) {
        QMessageBox::critical(this, tr("Oikeuksien tallennus epäonnistui"),
                              tr("Käyttöoikeuksien tallentaminen epäonnistui.\n%1 %2").arg(virhe).arg(selitys));
    });

    QStringList oikeusLista = ui->oikeusWidget->oikeuslista();
    if(omistaja_) oikeusLista.append("Om");

    QVariantMap map;
    map.insert("email", ui->emailLabel->text());
    map.insert("rights", oikeusLista);
    QVariantList lista;
    lista.append(map);

    kysely->kysy(lista);
}


void KayttoOikeusSivu::tallennettu()
{
    model->paivita();
    emit kp()->onni(tr("Käyttäjän oikeudet tallennettu"));
}

void KayttoOikeusSivu::tarkastaMuokattu()
{    
    ui->tallennaNappi->setEnabled( ui->oikeusWidget->onkoMuokattu() );
    ui->poistaNappi->setEnabled( !ui->oikeusWidget->oikeudet().isEmpty() && !omistaja_  );
}

void KayttoOikeusSivu::kaikkiOikeudet()
{
    ui->oikeusWidget->kaikki();
}

void KayttoOikeusSivu::poistaOikeudet()
{
    ui->oikeusWidget->eimitaan();
}

void KayttoOikeusSivu::kutsu()
{
    QString email = KutsuDialog::kutsu(ui->lisaysEdit->text());
    if(!email.isNull()) {
        ui->lisaysEdit->clear();
        model->paivita();
    }
}

void KayttoOikeusSivu::uusiKutsu()
{
    ui->uusikutsuBtn->setEnabled(false);

    KpKysely* kysely = kpk(QString("%1/invite")
                           .arg(kp()->pilvi()->pilviLoginOsoite()),
                           KpKysely::POST);
    QVariantMap map;
    map.insert("email", ui->emailLabel->text());
    map.insert("name", ui->nimiLabel->text());

    connect(kysely, &KpKysely::vastaus, this, [this] {
        emit kp()->onni(tr("Kutsuviesti lähetetty sähköpostiin"));
        ui->uusikutsuBtn->setEnabled(true);
    });
    connect(kysely, &KpKysely::virhe, this, [this](int virhe, const QString& selitys) {
        ui->uusikutsuBtn->setEnabled(true);
        QMessageBox::critical(this, tr("Kutsun lähettäminen epäonnistui"),
                              tr("Kutsuviestin lähettäminen epäonnistui.\n%1 %2").arg(virhe).arg(selitys));
    });
    kysely->kysy(map);

}


