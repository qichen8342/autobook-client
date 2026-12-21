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
#include "laskunuusinta.h"

#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"

#include "model/tosite.h"
#include "model/tositerivi.h"
#include "model/tositerivit.h"
#include "laskutus/tuotemodel.h"
#include "laskutus/laskudlg/rivivientigeneroija.h"
#include "rekisteri/maamodel.h"
#include "debugtrace.h"
#include <QMessageBox>
#include <utility>

LaskunUusinta::LaskunUusinta(QObject *parent) : QObject(parent),
    tosite_{new Tosite(this)}
{    
    connect( &timer_, &QTimer::timeout, this, &LaskunUusinta::uusiLaskut);
    connect( tosite_, &Tosite::ladattu, this, &LaskunUusinta::uusittavaLadattu);
    connect( tosite_, &Tosite::latausvirhe, this, [this](int virhe) {
        if( !busy_ )
            return;     // not renewing anything: not our error
        keskeytaVirheeseen(QString("recurring invoice source load failed code=%1").arg(virhe));
    });

}

void LaskunUusinta::uusiLaskut()
{
    debugTrace("LaskunUusinta::uusiLaskut entered");
    timer_.stop();

    if( qobject_cast<PilviModel*>(kp()->yhteysModel()) &&
        kp()->yhteysModel()->onkoOikeutta( YhteysModel::LASKU_LAATIMINEN ) && !busy_) {
        debugTrace("LaskunUusinta::uusiLaskut requesting recurring invoices");
        KpKysely *kysely = kpk("/myyntilaskut");
        kysely->lisaaAttribuutti("uusittavat", kp()->paivamaara());
        connect( kysely, &KpKysely::vastaus, this, &LaskunUusinta::listaSaapuu);
        virheJalkeenUudelleenyrita(kysely);
        kysely->kysy();
    } else {
        debugTrace(QString("LaskunUusinta::uusiLaskut skipped pilvi=%1 oikeus=%2 busy=%3")
                   .arg(qobject_cast<PilviModel*>(kp()->yhteysModel()) != nullptr)
                   .arg(kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN))
                   .arg(busy_));
    }
}

void LaskunUusinta::virheJalkeenUudelleenyrita(KpKysely *kysely)
{
    // Without this, a failed query here silently stops recurring-invoice
    // renewal forever: the timer is already stopped above, so an explicit
    // recurring-invoice run must retry its own transient failures.
    connect( kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
        qWarning() << "LaskunUusinta: uusittavien laskujen haku epäonnistui" << koodi << selitys;
        debugTrace(QString("LaskunUusinta scan failed code=%1 message=%2").arg(koodi).arg(selitys));
        timer_.start(3000);
    });
}

void LaskunUusinta::listaSaapuu(QVariant *lista)
{
    QVariantList laskut = lista->toList();
    qDebug() << laskut.count() << " uusittavaa laskua ";
    debugTrace(QString("LaskunUusinta::listaSaapuu count=%1").arg(laskut.count()));

    if( laskut.count() &&
        (!kp()->tilikaudet()->onkoTilikautta( kp()->paivamaara())
            || kp()->tilitpaatetty() >= kp()->paivamaara() ) ) {
        debugTrace("LaskunUusinta stopped: no open fiscal period for current date");
        QMessageBox::warning(nullptr, tr("Laskuja ei voitu uusia"),
            tr("Toistuvia laskuja ei voitu uusia, koska nykyiselle päivälle ei ole avointa tilikautta.\n"
               "Avaa tilikausi ja käynnistä ohjelma uudelleen, jotta laskut voidaan uusia."));
        return;
    }


    for(const auto& item : std::as_const( laskut )) {
        jono_.enqueue( item.toMap().value("id").toInt() );
    }
    if( !jono_.isEmpty() && !busy_) {
        emit kp()->onni(tr("Luodaan toistuvia laskuja"), Kirjanpito::Haetaan);
        busy_ = true;
        uusiSeuraava();
    }
}

void LaskunUusinta::uusiSeuraava()
{

    if( jono_.isEmpty()) {
        debugTrace("LaskunUusinta queue finished");
        emit kp()->onni(tr("Toistuvat laskut luotu Lähtevät-välilehdelle."));
        emit kp()->kirjanpitoaMuokattu();
        busy_ = false;
    } else {
        int id = jono_.dequeue();
        debugTrace(QString("LaskunUusinta loading source invoice id=%1 remaining=%2").arg(id).arg(jono_.count()));
        tosite_->lataa(id);
    }
}

void LaskunUusinta::uusittavaLadattu()
{
    qDebug() << " Uusittava tosite " << tosite_->id() << " ladattu ";
    debugTrace(QString("LaskunUusinta source invoice loaded id=%1 busy=%2").arg(tosite_->id()).arg(busy_));
    if( !tosite_->id() || !busy_) return;

    uusi_ = new Tosite(this);
    uusi_->lataa( tosite_->tallennettava() );
    const Lasku& lasku = tosite_->constLasku();

    uusi_->setData(Tosite::ID, 0);
    uusi_->lasku().setNumero(QString());

    if( lasku.valvonta() != Lasku::ASIAKAS && lasku.valvonta() != Lasku::VAKIOVIITE && lasku.valvonta() != Lasku::HUONEISTO) {
        uusi_->asetaViite(QString());
        uusi_->lasku().setViite(QString());
    }

    uusi_->asetaPvm( kp()->paivamaara() );
    uusi_->asetaLaskupvm( kp()->paivamaara() );
    uusi_->lasku().setLaskunpaiva( kp()->paivamaara() );
    uusi_->lasku().setToimituspvm( lasku.jaksopvm().addDays(1) );
    QDate jaksonpaiva = lasku.jaksopvm().addMonths( lasku.toistoJaksoPituus() );
    if( lasku.jaksopvm().day() == lasku.jaksopvm().daysInMonth()) {
        // #1206 Tasakuukaudet kun jakso kuukauden loppuun (riippumatta kuukauden pituudesta)
        jaksonpaiva.setDate( jaksonpaiva.year(), jaksonpaiva.month(), jaksonpaiva.daysInMonth() );
    }
    uusi_->lasku().setJaksopvm( jaksonpaiva );

    if( uusi_->lasku().jaksopvm() <= lasku.toistoLoppuu() ||
            !lasku.toistoLoppuu().isValid() ) {
        const QDate vanhaToistoPvm = lasku.toistoPvm();
        const int paivaa = lasku.jaksopvm().daysTo(vanhaToistoPvm);
        const QDate uusiToisto = uusi_->lasku().jaksopvm().addDays( paivaa );
        uusi_->lasku().setToisto( uusiToisto, lasku.toistoJaksoPituus(),
                                  lasku.toistoHinnastonMukaan(), lasku.toistoLoppuu());
    } else {
        uusi_->lasku().lopetaToisto();
    }

    uusi_->lasku().setViivastyskorko( kp()->asetukset()->asetus(AsetusModel::LaskuPeruskorko).toDouble() + 7.0 );
    if( lasku.erapvm().isValid()) {
        QDate erapvm = Lasku::oikaiseErapaiva( kp()->paivamaara().addDays( lasku.laskunpaiva().daysTo(lasku.erapvm()) ) );
        uusi_->asetaErapvm(erapvm);
        uusi_->lasku().setErapaiva( erapvm );
    }

    paivitaYleinenAlv( uusi_->lasku().jaksopvm() );
    paivitaHinnat();

    RiviVientiGeneroija riviGeneroija(kp());
    riviGeneroija.generoiViennit(uusi_, Kitsas::UUSI_ERA);

    if( tosite_->kumppani() ) {
        KpKysely* asiakasHaku = kpk(QString("/kumppanit/%1").arg(tosite_->kumppani()));
        connect( asiakasHaku, &KpKysely::vastaus, this, &LaskunUusinta::asiakasSaapuu);
        connect( asiakasHaku, &KpKysely::virhe, this, &LaskunUusinta::jatkaTallentamaan);
        asiakasHaku->kysy();
    } else {
        jatkaTallentamaan();
    }
}

void LaskunUusinta::paivitaHinnat()
{
    for(int i=0; i < uusi_->rivit()->rowCount(); i++) {
        const TositeRivi& rivi = uusi_->rivit()->rivi(i);
        if( !rivi.tuote())
            continue;

        const Tuote& tuote = kp()->tuotteet()->tuote( rivi.tuote() );
        if( qAbs(tuote.ahinta()) > 1e-5)
            uusi_->rivit()->setData( tosite_->rivit()->index(i, TositeRivit::AHINTA),
                                       tuote.ahinta());
    }
}

void LaskunUusinta::paivitaYleinenAlv(const QDate &pvm)
{
    for(int i=0; i < uusi_->rivit()->rowCount(); i++) {
        const double prossa = uusi_->rivit()->rivi(i).alvProsentti();
        const double uusiProssa = vakioAlv(prossa, pvm);
        if( qAbs(uusiProssa - prossa) > 1e-6) {
            uusi_->rivit()->setData(  uusi_->rivit()->index(i, TositeRivit::ALV),
                                      uusiProssa,
                                      TositeRivit::AlvProsenttiRooli);
        }
        // Toistuvassa laskussa jos alv-velvollisuus on lakannut, niin riviä
        // ei saa luoda arvonlisäverollisena
        if( !kp()->onkoAlvVelvollinen(pvm) && uusi_->rivit()->rivi(i).alvkoodi() != AlvKoodi::EIALV) {
            const double brutto = uusi_->rivit()->rivi(i).bruttoYhteensa().toDouble();
            uusi_->rivit()->setData(  uusi_->rivit()->index(i, TositeRivit::ALV),
                                    0,
                                    TositeRivit::AlvProsenttiRooli);
            uusi_->rivit()->setData(  uusi_->rivit()->index(i, TositeRivit::ALV),
                                    AlvKoodi::EIALV,
                                    TositeRivit::AlvKoodiRooli);
            uusi_->rivit()->setData(  uusi_->rivit()->index(i, TositeRivit::YHTEENSA),
                                    brutto,
                                    Qt::EditRole);


        }
    }
}

void LaskunUusinta::asiakasSaapuu(QVariant *asiakas)
{
    // Päivitetään asiakkaan yhteystiedot
    QVariantMap map = asiakas->toMap();
    uusi_->lasku().setOsoite( MaaModel::instanssi()->muotoiltuOsoite(map) );
    uusi_->lasku().setEmail( map.value("email").toString());
    jatkaTallentamaan();
}

void LaskunUusinta::jatkaTallentamaan()
{
    connect( uusi_, &Tosite::laskuTallennettu, this, &LaskunUusinta::laskuUusittu);
    connect( uusi_, &Tosite::tallennusvirhe, this, [this](int virhe) {
        const int sourceId = tosite_ ? tosite_->id() : 0;
        keskeytaVirheeseen(QString("recurring invoice save failed sourceId=%1 code=%2").arg(sourceId).arg(virhe));
    });
    debugTrace(QString("LaskunUusinta saving renewed invoice sourceId=%1").arg(tosite_->id()));
    uusi_->tallennaLasku(Tosite::VALMISLASKU);
}

void LaskunUusinta::laskuUusittu()
{
    KpKysely *kysely = kpk(QString("/tositteet/%1").arg(tosite_->id()), KpKysely::PATCH);
    QVariantMap map;
    if( uusi_ ) {
        uusi_->deleteLater();
        uusi_ = nullptr;
    }
    map.insert("laskutoisto", QVariant());
    connect( kysely, &KpKysely::vastaus, this, &LaskunUusinta::uusiSeuraava );
    connect( kysely, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant) {
        keskeytaVirheeseen(QString("recurring invoice source update failed id=%1 code=%2 message=%3")
                           .arg(tosite_ ? tosite_->id() : 0).arg(koodi).arg(selitys));
    });
    debugTrace(QString("LaskunUusinta clearing recurrence from source invoice id=%1").arg(tosite_->id()));
    kysely->kysy(map);
}

void LaskunUusinta::keskeytaVirheeseen(const QString& kuvaus)
{
    debugTrace(QString("LaskunUusinta aborted: %1").arg(kuvaus));
    qWarning() << "LaskunUusinta keskeytyi:" << kuvaus;
    jono_.clear();
    busy_ = false;
    if( uusi_ ) {
        uusi_->deleteLater();
        uusi_ = nullptr;
    }
    emit kp()->onni(tr("Toistuvien laskujen luominen epäonnistui."), Kirjanpito::Stop);
}
