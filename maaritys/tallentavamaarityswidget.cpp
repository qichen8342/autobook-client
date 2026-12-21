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
#include "tallentavamaarityswidget.h"
#include "kieli/monikielinen.h"
#include "kieli/kielet.h"

#include <QLineEdit>
#include <QAbstractButton>
#include <QComboBox>
#include <QSpinBox>
#include <QTextEdit>
#include <QDateEdit>
#include <QDoubleSpinBox>
#include <QPlainTextEdit>
#include <QGroupBox>
#include <QLabel>
#include "tools/kpdateedit.h"
#include "tools/tilicombo.h"
#include "tools/checkcombo.h"
#include "tools/varinvalinta.h"
#include "db/kirjanpito.h"

#include <QJsonDocument>
#include <QVariant>
#include "validator/viitevalidator.h"

#include <QDebug>
#include <QTimer>
#include <QFormLayout>
#include <QMessageBox>
#include <QPointer>
#include "db/kpkysely.h"
#include "debugtrace.h"

TallentavaMaaritysWidget::TallentavaMaaritysWidget(const QString &ohjesivu, QWidget *parent)
    : MaaritysWidget (parent), ohjesivu_(ohjesivu)
{

}

bool TallentavaMaaritysWidget::nollaa()
{
    // Yleiskäyttöinen sivun otsikko: mikä tahansa TallentavaMaaritysWidget-
    // pohjainen .ui voi lisätä QLabel-lapsen, jolla on custom-propertyna
    // "Otsikko" = suomenkielinen avainteksti. Tämä on käyttöliittymän
    // rakenteellista tekstiä (kuten vierellä olevat ryhmälaatikoiden
    // otsikot "Kirjattaessa" jne., jotka kääntyvät .ts-järjestelmän kautta
    // KÄYTTÖLIITTYMÄN kielelle) -- ei tilikartan SISÄLTÖkieltä, joka ohjaa
    // vain itse tilien nimiä. Siksi kaanna():lle annetaan explisiittisesti
    // uiKieli(), ei oletusarvoista sisältökieltä.
    for(QLabel *label : findChildren<QLabel*>() ) {
        const QString otsikkoAvain = label->property("Otsikko").toString();
        if( !otsikkoAvain.isEmpty() && Kielet::instanssi()) {
            label->setText( kp()->kaanna(otsikkoAvain, Kielet::instanssi()->uiKieli()) );
        }
    }
    // Samalla "Otsikko"-mekanismilla myös valintaruudut/-painikkeet (esim.
    // "Tulot"/"Menot"-checkboxit), joilla on samasta syystä ollut ohuesti
    // tai ei-lainkaan kääntyvä .ts-teksti.
    for(QAbstractButton *nappi : findChildren<QAbstractButton*>() ) {
        const QString otsikkoAvain = nappi->property("Otsikko").toString();
        if( !otsikkoAvain.isEmpty() && Kielet::instanssi()) {
            nappi->setText( kp()->kaanna(otsikkoAvain, Kielet::instanssi()->uiKieli()) );
        }
    }

    for(QWidget *widget : findChildren<QWidget*>() ) {
        if( !widget->property("Kaytossa").toString().isEmpty()) {
            widget->setEnabled( kp()->asetukset()->onko( widget->property("Kaytossa").toString() ) );
        }


        QString asetusavain = widget->property("Asetus").toString();

        if( asetusavain.isEmpty())
            continue;

        KpDateEdit* kpdate = qobject_cast<KpDateEdit*>(widget);
        if( kpdate) {
            if( !kp()->asetukset()->onko(asetusavain))
                kpdate->setNull();
            else
                kpdate->setDate( kp()->asetukset()->pvm(asetusavain));
            continue;
        }

        QLineEdit *edit = qobject_cast<QLineEdit*>(widget);
        if( edit ) {
            edit->setText( kp()->asetukset()->asetus(asetusavain) );
            if( widget->property("Validator")=="Viite")
                edit->setValidator(new ViiteValidator);
            connect( edit, &QLineEdit::textEdited, this, &TallentavaMaaritysWidget::ilmoitaMuokattu );
            continue;
        }

        QAbstractButton *box = qobject_cast<QAbstractButton*>(widget);
        if( box ) {
            box->setChecked( kp()->asetukset()->onko(asetusavain) );
            connect( box, &QAbstractButton::clicked, this, &TallentavaMaaritysWidget::ilmoitaMuokattu);
        }

        TiliCombo *tcombo = qobject_cast<TiliCombo*>(widget);
        if( tcombo ) {
            QString tilisuodatin = widget->property("Tilit").toString();
            tcombo->suodataTyypilla(tilisuodatin);
            tcombo->valitseTili( kp()->asetukset()->luku(asetusavain) );
            // Tallennetaan mitä comboon todella jäi valituksi (suodatin on
            // voinut estää tallennetun tilin valitsemisen), jotta
            // onkoMuokattu() vertaa oikeaan lähtötilanteeseen eikä väärin
            // perustein luule käyttäjän muokanneen mitään heti latauksen
            // jälkeen.
            widget->setProperty("__AsetusLahtoarvo", tcombo->valittuTilinumero());
            connect( tcombo, &TiliCombo::tiliValittu, this, &TallentavaMaaritysWidget::ilmoitaMuokattu);
            continue;
        }

        CheckCombo *ccombo = qobject_cast<CheckCombo*>(widget);
        if( ccombo ) {
            ccombo->clear();
            if( ccombo->property("Ibanit").toBool()) {
                // Alustetaan ibanluettelolla
                for(int i=0; i < kp()->tilit()->rowCount(); i++) {
                    Tili* tili = kp()->tilit()->tiliPIndeksilla(i);
                    QString iban = tili->str("iban");
                    if( tili->tila() && !iban.isEmpty()) {
                        ccombo->addItem(QString("%1 %2").arg(tili->nimi(), iban),
                                        iban,
                                        Qt::Unchecked);
                    }
                    if( !ccombo->count() )
                        ccombo->setPlaceholderText( ccombo->property("TyhjaTeksti").toString() );
                }
                QVariantList valitut;
                for(auto &iban : kp()->asetukset()->asetus(asetusavain).split(','))
                    valitut.append(iban);
                ccombo->setSelectedItems(valitut);
                QTimer::singleShot(50, ccombo, &CheckCombo::updateText);

            }
            connect( ccombo, &CheckCombo::valintaMuuttui, this, &TallentavaMaaritysWidget::ilmoitaMuokattu);
        }

        QComboBox *combo = qobject_cast<QComboBox*>(widget);
        if( combo ) {

            // Haetaan combon vaihtoehdot
            QString vaihtoehdot = widget->property("Vaihtoehdot").toString();
            if( !vaihtoehdot.isEmpty() ) {
                bool liput = widget->property("Liput").isValid();
                combo->clear();
                QVariantMap vemap = QJsonDocument::fromJson( kp()->asetukset()->asetus(vaihtoehdot).toUtf8() ).toVariant().toMap();
                QMapIterator<QString,QVariant> viter(vemap);
                while( viter.hasNext()) {
                    viter.next();
                    Monikielinen kielet(viter.value());
                    if(liput)
                        combo->addItem(QIcon(Kieli(viter.key(), QString()).lippu()), kielet.teksti(), viter.key() );
                    else
                        combo->addItem(kielet.teksti(), viter.key());
                }
            }

            combo->setCurrentIndex( combo->findData( kp()->asetukset()->asetus(asetusavain, widget->property("Oletus").toString()) ) );
            connect( combo, &QComboBox::currentTextChanged, this, &TallentavaMaaritysWidget::ilmoitaMuokattu);
            continue;
        }

        QSpinBox *spin = qobject_cast<QSpinBox*>(widget);
        if( spin ) {
            spin->setValue( kp()->asetukset()->luku(asetusavain) );
            connect( spin, SIGNAL(valueChanged(int)), this, SLOT(ilmoitaMuokattu()));
            continue;
        }

        QDoubleSpinBox *dspin = qobject_cast<QDoubleSpinBox*>(widget);
        if( dspin ) {
            dspin->setValue( kp()->asetukset()->asetus(asetusavain).toDouble() );
            connect( dspin, SIGNAL(valueChanged(double)), this, SLOT(ilmoitaMuokattu()));
            continue;
        }

        QTextEdit *tedit = qobject_cast<QTextEdit*>(widget);
        if( tedit ) {
            tedit->setPlainText( kp()->asetukset()->asetus(asetusavain) );
            connect( tedit, &QTextEdit::textChanged, this, &TallentavaMaaritysWidget::ilmoitaMuokattu);
            continue;
        }

        QPlainTextEdit *ptedit = qobject_cast<QPlainTextEdit*>(widget);
        if( ptedit ) {
            ptedit->setPlainText( kp()->asetukset()->asetus(asetusavain) );
            connect( ptedit, &QPlainTextEdit::textChanged, this, &TallentavaMaaritysWidget::ilmoitaMuokattu);
            continue;
        }

        QDateEdit* tdate = qobject_cast<QDateEdit*>(widget);
        if( tdate) {
            tdate->setDate( kp()->asetukset()->pvm(asetusavain));
            connect( tdate, &QDateEdit::dateChanged, this, &TallentavaMaaritysWidget::ilmoitaMuokattu);
            continue;
        }

        QGroupBox *pgroup = qobject_cast<QGroupBox*>(widget);
        if( pgroup ) {
            if( pgroup->isCheckable()) {
                pgroup->setChecked( kp()->asetukset()->onko(asetusavain) );
                connect( pgroup, &QGroupBox::toggled, this, &TallentavaMaaritysWidget::ilmoitaMuokattu);
            }
            continue;
        }

        VarinValinta *variv = qobject_cast<VarinValinta*>(widget);
        if( variv ) {
            const QString& valittu = kp()->asetukset()->asetus(asetusavain);
            const QString& oletus = widget->property("Oletus").toString();
            variv->setColor( valittu.isEmpty() ? oletus : valittu );
            connect( variv, &VarinValinta::variVaihtui, this, &TallentavaMaaritysWidget::ilmoitaMuokattu);
            continue;
        }

    }
    alustettu_ = true;
    merkitseLahtotila();

    return true;
}

namespace {
// Kentän nimi käyttäjälle: lomakkeen otsikko tai buddy-label, muuten objektinimi
QString kentanNimi(QWidget* kentta)
{
    if( QWidget* vanhempi = kentta->parentWidget()) {
        if( QFormLayout* lomake = qobject_cast<QFormLayout*>(vanhempi->layout())) {
            if( QLabel* otsikko = qobject_cast<QLabel*>(lomake->labelForField(kentta)))
                return otsikko->text().remove(QLatin1Char('&')).remove(QLatin1Char(':')).trimmed();
        }
        for( QLabel* label : vanhempi->findChildren<QLabel*>()) {
            if( label->buddy() == kentta)
                return label->text().remove(QLatin1Char('&')).remove(QLatin1Char(':')).trimmed();
        }
    }
    if( !kentta->accessibleName().isEmpty())
        return kentta->accessibleName();
    return kentta->objectName();
}
}

bool TallentavaMaaritysWidget::tallenna()
{
    // Virheellinen kenttä: ennen ohitettiin hiljaa ja ilmoitettiin silti
    // "Asetukset tallennettu" -> muutos katosi. Nyt kerrotaan ja keskeytetään.
    // Tyhjä kenttä hyväksytään aina (tyhjennys tallentuu).
    for(QLineEdit *edit : findChildren<QLineEdit*>() ) {
        const QString asetusavain = edit->property("Asetus").toString();
        if( asetusavain.isEmpty() || edit->property("VainLuku").toBool() ||
            !edit->isEnabled() || !edit->isVisibleTo(this) )
            continue;
        if( edit->text().trimmed().isEmpty() || edit->hasAcceptableInput() )
            continue;
        QMessageBox::warning(this, tr("Asetuksia ei tallennettu"),
            tr("Kentän \"%1\" arvo \"%2\" ei ole kelvollinen. Korjaa tai tyhjennä kenttä ja tallenna uudelleen.")
                .arg(kentanNimi(edit), edit->text()));
        edit->setFocus();
        edit->selectAll();
        return false;
    }

    QVariantMap asetukset;

    for(QWidget *widget : findChildren<QWidget*>() ) {
        QString asetusavain = widget->property("Asetus").toString();

        // VainLuku: näytetään, mutta ei koskaan kirjoiteta (taustalla hallittu)
        if( asetusavain.isEmpty() || widget->property("VainLuku").toBool())
            continue;

        KpDateEdit* kpdate = qobject_cast<KpDateEdit*>(widget);
        if( kpdate) {
            if( kpdate->date().isValid())
                asetukset.insert(asetusavain, kpdate->date());
            else
                asetukset.insert(asetusavain, QVariant());
            continue;
        }

        QLineEdit *edit = qobject_cast<QLineEdit*>(widget);
        if( edit ) {
            // Piilotettu/poistettu käytöstä oleva virheellinen kenttä ohitetaan
            // kuten ennen; tyhjä tallennetaan tyhjänä
            if( edit->text().trimmed().isEmpty() || edit->hasAcceptableInput())
                asetukset.insert(asetusavain, edit->text().trimmed());
            continue;
        }

        QAbstractButton *box = qobject_cast<QAbstractButton*>(widget);
        if( box ) {
            if( box->isChecked())
                asetukset.insert(asetusavain, "ON");
            else
                asetukset.insert(asetusavain, QVariant());
            continue;
        }

        TiliCombo *tcombo = qobject_cast<TiliCombo*>(widget);
        if( tcombo ) {
            asetukset.insert(asetusavain, tcombo->valittuTilinumero());
            widget->setProperty("__AsetusLahtoarvo", tcombo->valittuTilinumero());
            continue;
        }

        CheckCombo *ccombo = qobject_cast<CheckCombo*>(widget);
        if( ccombo )
        {
            QStringList lista;
            for(auto &item : ccombo->selectedDatas())
                lista.append(item.toString());
            asetukset.insert(asetusavain, lista.join(','));
            continue;
        }

        QComboBox *combo = qobject_cast<QComboBox*>(widget);
        if( combo ) {
            asetukset.insert(asetusavain, combo->currentData());
            continue;
        }

        QSpinBox *spin = qobject_cast<QSpinBox*>(widget);
        if( spin ) {
            asetukset.insert(asetusavain, spin->value());
            continue;
        }

        QTextEdit *tedit = qobject_cast<QTextEdit*>(widget);
        if( tedit ) {
            asetukset.insert( asetusavain, tedit->toPlainText());
            continue;
        }

        QPlainTextEdit *ptedit = qobject_cast<QPlainTextEdit*>(widget);
        if( ptedit ) {
            asetukset.insert( asetusavain, ptedit->toPlainText());
            continue;
        }

        QDoubleSpinBox *dspin = qobject_cast<QDoubleSpinBox*>(widget);
        if( dspin ) {
            asetukset.insert(asetusavain, QString::number( dspin->value(),'f',2 ));
            continue;
        }

        QDateEdit* tdate = qobject_cast<QDateEdit*>(widget);
        if( tdate) {
            asetukset.insert(asetusavain, tdate->date());
            continue;
        }

        QGroupBox* pgroup = qobject_cast<QGroupBox*>(widget);
        if( pgroup) {
            if( pgroup->isCheckable())
                asetukset.insert(asetusavain, pgroup->isChecked() ? "ON" : "EI");
        }

        VarinValinta *variv = qobject_cast<VarinValinta*>(widget);
        if( variv ) {
            asetukset.insert(asetusavain, variv->color());
            continue;
        }
    }
    // Ilmoitus vasta palvelimen vastauksesta: aiemmin "tallennettu" näytettiin
    // heti, vaikka palvelin hylkäsi muutoksen, ja arvot palasivat vanhoiksi
    // seuraavassa latauksessa ilman mitään ilmoitusta.
    // Lähetetään vain muuttuneet asetukset. Koko sivun lähettäminen kirjoitti
    // käyttäjän koskemattomatkin kentät tällä koneella ladatuilla (mahdollisesti
    // vanhentuneilla) arvoilla ja kumosi toisella koneella samaan aikaan
    // tallennetut muutokset (havaittu 2026-12-19: kaksi konetta, sama kirjanpito).
    QVariantMap muuttuneet;
    for( auto it = asetukset.constBegin(); it != asetukset.constEnd(); ++it ) {
        const bool oliOlemassa = kp()->asetukset()->avaimet().contains(it.key());
        const QString vanha = kp()->asetukset()->asetus(it.key());
        const QVariant& uusi = it.value();
        QString uusiTeksti;
        if( uusi.typeId() == QMetaType::QDate )
            uusiTeksti = uusi.toDate().toString(Qt::ISODate);
        else
            uusiTeksti = uusi.toString();
        const bool sama = uusi.isNull() ? !oliOlemassa : (oliOlemassa && vanha == uusiTeksti);
        if( !sama )
            muuttuneet.insert(it.key(), uusi);
    }
    debugTrace(QString("SAVE %1 changed=%2").arg(metaObject()->className(), QStringList(muuttuneet.keys()).join(QLatin1Char(','))));
    merkitseLahtotila();
    if( muuttuneet.isEmpty() ) {
        emit tallennaKaytossa(false);
        emit kp()->onni(tr("Asetukset tallennettu"), Kirjanpito::Onnistui);
        return true;
    }
    KpKysely* kysely = kp()->asetukset()->aseta(muuttuneet, false);
    emit tallennaKaytossa(false);
    if( kysely ) {
        QPointer<TallentavaMaaritysWidget> sivu(this);
        connect( kysely, &KpKysely::vastaus, this, [] {
            emit kp()->onni(tr("Asetukset tallennettu"), Kirjanpito::Onnistui);
        });
        connect( kysely, &KpKysely::virhe, this, [sivu](int koodi, const QString& selitys) {
            if( !sivu ) return;
            QMessageBox::warning(sivu, tr("Asetuksia ei tallennettu"),
                tr("Palvelin ei tallentanut muutoksia (%1). Sivulla näytetään taas tallennetut arvot – tee muutokset uudelleen ja tallenna.")
                    .arg(selitys.isEmpty() ? QString::number(koodi) : selitys));
            sivu->nollaa();
            emit sivu->tallennaKaytossa(sivu->onkoMuokattu());
        });
    }
    return true;
}

bool TallentavaMaaritysWidget::onkoMuokattu()
{
    if( !alustettu_)
        return false;


    for(QWidget *widget : findChildren<QWidget*>() ) {
        QString asetusavain = widget->property("Asetus").toString();

        if( asetusavain.isEmpty() || widget->property("VainLuku").toBool())
            continue;

        // Verrataan lataushetken näyttöarvoon: sivun itse täyttämät oletukset
        // (esim. puuttuvan asetuksen oletusarvo) eivät ole käyttäjän muutoksia
        const QVariant lahto = widget->property("__Lahtotila");
        if( lahto.isValid() ) {
            if( nayttoarvo(widget) != lahto.toString() )
                return true;
            continue;
        }

        KpDateEdit* kpdate = qobject_cast<KpDateEdit*>(widget);
        if( kpdate) {
            // Tyhjä päivä on muutos vain, jos asetuksessa on päivämäärä (tallennus poistaa sen)
            if( kpdate->date().isValid() ? kpdate->date() != kp()->asetukset()->pvm(asetusavain) : kp()->asetukset()->onko(asetusavain))
                return true;
            continue;
        }


        QLineEdit *edit = qobject_cast<QLineEdit*>(widget);
        if( edit ) {
            if( kp()->asetukset()->asetus(asetusavain) != edit->text().trimmed())
                return true;
            continue;
        }

        QAbstractButton *box = qobject_cast<QAbstractButton*>(widget);
        if( box ) {
            if( kp()->asetukset()->onko(asetusavain) != box->isChecked()  )
                return true;
            continue;
        }

        TiliCombo *tcombo = qobject_cast<TiliCombo*>(widget);
        if( tcombo ) {
            if( tcombo->valittuTilinumero() != widget->property("__AsetusLahtoarvo").toInt())
                return true;
            continue;
        }

        CheckCombo *ccombo = qobject_cast<CheckCombo*>(widget);
        if( ccombo )
        {
            QStringList lista;
            for(auto &item : ccombo->selectedDatas())
                lista.append(item.toString());
            if( kp()->asetukset()->asetus(asetusavain) != lista.join(','))
                return true;
            continue;
        }

        QComboBox *combo = qobject_cast<QComboBox*>(widget);
        if( combo ) {
            if( kp()->asetukset()->asetus(asetusavain) != combo->currentData().toString())
                return true;
            continue;
        }

        QSpinBox *spin = qobject_cast<QSpinBox*>(widget);
        if( spin ) {
            // Puuttuva asetus luetaan nollana, mutta kenttä näyttää minimiarvonsa:
            // verrataan siihen arvoon, jonka kenttä latauksessa sai
            if( qBound(spin->minimum(), kp()->asetukset()->luku(asetusavain), spin->maximum()) != spin->value() )
                return true;
            continue;
        }

        QTextEdit *tedit = qobject_cast<QTextEdit*>(widget);
        if( tedit ) {
            if( kp()->asetukset()->asetus(asetusavain) != tedit->toPlainText() )
                return true;
            continue;
        }

        QPlainTextEdit *ptedit = qobject_cast<QPlainTextEdit*>(widget);
        if( ptedit ) {
            if( kp()->asetukset()->asetus(asetusavain) != ptedit->toPlainText() )
                return true;
            continue;
        }

        QDoubleSpinBox *dspin = qobject_cast<QDoubleSpinBox*>(widget);
        if( dspin ) {
            if( qAbs(kp()->asetukset()->asetus(asetusavain).toDouble() - dspin->value() ) > 1e-3 )
                return true;
            continue;
        }

        QDateEdit* tdate = qobject_cast<QDateEdit*>(widget);
        if( tdate) {
            if( tdate->date() != kp()->asetukset()->pvm(asetusavain))
                return true;
            continue;
        }

        QGroupBox *pgroup = qobject_cast<QGroupBox*>(widget);
        if( pgroup) {
            if( kp()->asetukset()->onko(asetusavain) != pgroup->isChecked())
                return true;
            continue;
        }

        VarinValinta *variv = qobject_cast<VarinValinta*>(widget);
        if( variv ) {
            if( kp()->asetukset()->asetus(asetusavain) != variv->color() )
                return true;
            continue;
        }

    }    
    return false;
}

QString TallentavaMaaritysWidget::nayttoarvo(QWidget *widget)
{
    if( KpDateEdit* d = qobject_cast<KpDateEdit*>(widget) ) return d->date().toString(Qt::ISODate);
    if( QLineEdit* e = qobject_cast<QLineEdit*>(widget) ) return e->text().trimmed();
    if( QAbstractButton* b = qobject_cast<QAbstractButton*>(widget) ) return b->isChecked() ? "1" : "0";
    if( TiliCombo* t = qobject_cast<TiliCombo*>(widget) ) return QString::number(t->valittuTilinumero());
    if( CheckCombo* c = qobject_cast<CheckCombo*>(widget) ) {
        QStringList lista;
        for(auto &item : c->selectedDatas()) lista.append(item.toString());
        return lista.join(',');
    }
    if( QComboBox* c = qobject_cast<QComboBox*>(widget) ) return c->currentData().toString();
    if( QSpinBox* sp = qobject_cast<QSpinBox*>(widget) ) return QString::number(sp->value());
    if( QTextEdit* t = qobject_cast<QTextEdit*>(widget) ) return t->toPlainText();
    if( QPlainTextEdit* t = qobject_cast<QPlainTextEdit*>(widget) ) return t->toPlainText();
    if( QDoubleSpinBox* d = qobject_cast<QDoubleSpinBox*>(widget) ) return QString::number(d->value(), 'f', 3);
    if( QDateEdit* d = qobject_cast<QDateEdit*>(widget) ) return d->date().toString(Qt::ISODate);
    if( QGroupBox* g = qobject_cast<QGroupBox*>(widget) ) return g->isChecked() ? "1" : "0";
    return QString();
}

void TallentavaMaaritysWidget::merkitseLahtotila()
{
    // Näytetyt arvot "muuttamattomiksi": kutsutaan latauksen jälkeen (myös kun
    // aliluokka täyttää oletuksia nollaa():n jälkeen) ja tallennuksen jälkeen
    for(QWidget *widget : findChildren<QWidget*>() ) {
        if( widget->property("Asetus").toString().isEmpty() )
            continue;
        widget->setProperty("__Lahtotila", nayttoarvo(widget));
    }
}

void TallentavaMaaritysWidget::ilmoitaMuokattu()
{
    emit tallennaKaytossa( onkoMuokattu());
}

