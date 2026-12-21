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
#include "tosite.h"

#include "model/eramap.h"
#include "tositeviennit.h"
#include "tositeloki.h"
#include "tositerivit.h"

#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"
#include "db/tositetyyppimodel.h"
#include "alv/alvilmoitustenmodel.h"

#include "laskutus/tulostus/laskuntulostaja.h"

#include "liite/liitteetmodel.h"

#include <QJsonDocument>
#include <QDebug>
#include <QTimer>
#include <QMessageBox>
#include <QApplication>
#include <QUuid>

Tosite::Tosite(QObject *parent) :
    QObject(parent),
    viennit_(new TositeViennit(this)),
    liitteet_{ new LiitteetModel(this) },
    loki_( new TositeLoki(this)),
    rivit_( new TositeRivit(this))
{
    connect( viennit_, &TositeViennit::dataChanged, this, &Tosite::tarkasta );
    connect( viennit_, &TositeViennit::rowsInserted, this, &Tosite::tarkasta );
    connect( viennit_, &TositeViennit::rowsRemoved, this, &Tosite::tarkasta );
    connect( viennit_, &TositeViennit::modelReset, this, &Tosite::tarkasta );    
    connect( liitteet(), &LiitteetModel::liitteetTallennettu, this, &Tosite::liitteetTallennettu, Qt::QueuedConnection);
    connect( liitteet(), &LiitteetModel::kaikkiLiitteetHaettu, this, &Tosite::ladattu, Qt::QueuedConnection);
    connect( liitteet(), &LiitteetModel::hakuVirhe, this, &Tosite::latausvirhe);
}


QVariant Tosite::data(int kentta) const
{
    return data_.value( avaimet__.at(kentta) );
}

void Tosite::setData(int kentta, QVariant arvo)
{

    if( data_.value( avaimet__.at(kentta)) == arvo ||
         (data_.value( avaimet__.at(kentta)).toString() == arvo.toString() &&
        !data_.value( avaimet__.at(kentta)).toString().isEmpty()) ) {
        return;
    }

    // Jos päivämäärä muuttuu toiselle kaudelle, vaihdetaan tositteen tunnistetta
    if( kentta == PVM &&
        kp()->tilikaudet()->tilikausiPaivalle(arvo.toDate()).alkaa() != kp()->tilikaudet()->tilikausiPaivalle( data_.value( avaimet__.at(PVM) ).toDate() ).alkaa())
        setData( Tosite::TUNNISTE, QVariant() );

    if( ((arvo.toString().isEmpty() || arvo.toString()=="0") && arvo.typeId() != QMetaType::QVariantMap  && arvo.typeId() != QMetaType::QVariantList) ||
        ( arvo.typeId() == QMetaType::Int  && arvo.toInt() == 0) )
        data_.remove( avaimet__.at(kentta) );
    else
        data_.insert( avaimet__.at(kentta), arvo );

    if( kentta == PVM)
        emit pvmMuuttui( arvo.toDate() );
    else if( kentta == OTSIKKO )
        emit otsikkoMuuttui( arvo.toString() );
    else if( kentta == TUNNISTE)
        emit tunnisteMuuttui( arvo.toInt());
    else if( kentta == SARJA)
        emit sarjaMuuttui( arvo.toString());
    else if( kentta == TYYPPI)
        emit tyyppiMuuttui( arvo.toInt());
    else if( kentta == LISATIEDOT)
        emit kommenttiMuuttui( arvo.toString());
    else if( kentta == ERAPVM)
        emit eraPvmMuuttui( arvo.toDate());
    else if( kentta == VIITE)
        emit viiteMuuttui( arvo.toString());

    tarkasta();
}

QString Tosite::tilateksti(int tila)
{
    switch (tila) {
    case POISTETTU: return tulkkaa("Poistettu");
    case HYLATTY: return tulkkaa("Hylätty");
    case SAAPUNUT: return tulkkaa("Saapunut");
    case TARKASTETTU: return tulkkaa("Tarkastettu");
    case HYVAKSYTTY: return tulkkaa("Hyväksytty");
    case LUONNOS: return tulkkaa("Luonnos");
    case VALMISLASKU: return tulkkaa("Lähettämättä");
    case KIRJANPIDOSSA: return tulkkaa("Kirjanpidossa");
    case LAHETETAAN: return tulkkaa("Lähetetään");
    case LAHETETTYLASKU: return tulkkaa("Lähetetty");
    case MUISTUTETTU: return tulkkaa("Muistutettu");
    case TOIMITETTULASKU: return tulkkaa("Toimitettu");
    case AVATTULASKU: return tulkkaa("Avattu");
    case LAHETYSVIRHE: return tulkkaa("Epäonnistui");
    }
    return QString();
}

QIcon Tosite::tilakuva(int tila)
{
    switch (tila) {
    case POISTETTU: return QIcon(":/pic/lucide/trash-2.svg");
    case HYLATTY: return QIcon(":/pic/lucide/x.svg");
    case SAAPUNUT: return QIcon(":/pic/lucide/inbox.svg");
    case TARKASTETTU: return QIcon(":/pixaby/tarkastettu.svg");
    case HYVAKSYTTY: return QIcon(":/pixaby/hyvaksytty.svg");
    case LUONNOS: return QIcon(":/pic/lucide/circle-lightgray.svg");
    case VALMISLASKU: return QIcon(":/pic/lucide/circle-yellow.svg");
    case KIRJANPIDOSSA: return QIcon(":/pic/lucide/circle-check-green.svg");
    case LAHETETAAN: return QIcon(":/pic/lucide/triangle-alert-amber.svg");
    case LAHETETTYLASKU: return QIcon(":/pic/lucide/mail.svg");
    case MUISTUTETTU: return QIcon(":/pic/lucide/mail-x-red.svg");
    case TOIMITETTULASKU: return QIcon(":/pic/lucide/mail-check-green.svg");
    case AVATTULASKU: return QIcon(":/pic/lucide/mail-open.svg");
    case LAHETYSVIRHE: return QIcon(":/pic/lucide/mail-x-red.svg");
    }
    return QIcon(":/pic/tyhja.png");
}

QDate Tosite::pvm() const
{
    return data(PVM).toDate();
}

void Tosite::asetaOtsikko(const QString &otsikko)
{
    setData(OTSIKKO, otsikko.trimmed());
}

void Tosite::asetaTyyppi(int tyyppi)
{
    // asetaSarja( kp()->tositeTyypit()->sarja( tyyppi , viennit()->rowCount() && kp()->tilit()->tiliNumerolla(viennit()->vienti(0).tili() ).onko(TiliLaji::KATEINEN)));
    setData(TYYPPI, tyyppi);
}

void Tosite::asetaPvm(const QDate &paivamaara)
{
    if( pvm() != paivamaara) {
        for(int i=0; i < viennit_->rowCount(); i++) {
            if( viennit_->vienti(i).pvm() == pvm()) {
                TositeVienti vienti = viennit_->vienti(i);
                vienti.setPvm(paivamaara);
                viennit_->asetaVienti(i, vienti);
            }
        }
        setData(PVM, paivamaara);
    }
}

void Tosite::asetaKommentti(const QString &kommentti)
{
    // setData poistaa tyhjän arvon, ilmoittaa muutoksesta (Muistiinpanot-
    // välilehti ja siirtoapurin kenttä pysyvät samana) ja päivittää tilan
    if( kommentti.isEmpty() && !data_.contains(avaimet__.at(LISATIEDOT)))
        return;
    setData(LISATIEDOT, kommentti);
}

void Tosite::asetaSarja(const QString &sarja)
{
    setData(SARJA, sarja);
}

void Tosite::asetaLaskupvm(const QDate &pvm)
{
    if( pvm.isValid())
        data_.insert(avaimet__.at(LASKUPVM), pvm);
    else
        data_.remove(avaimet__.at(LASKUPVM));
}

void Tosite::asetaKumppani(int id)
{
    if(id>0) {
        QVariantMap kmap;
        kmap.insert("id",id);
        setData(KUMPPANI, kmap);
    } else {
        data_.remove(avaimet__.at(KUMPPANI));
    }
}

void Tosite::asetaKumppani(const QString &nimi)
{
    if(nimi.isEmpty()) {
        data_.remove(avaimet__.at(KUMPPANI));
    } else {
        QVariantMap kmap;
        kmap.insert("nimi", nimi);
        setData(KUMPPANI, kmap);
    }
}

void Tosite::asetaKumppani(const QVariantMap &map)
{
    // Varmistetaan, että kumppanin id on käyvässä muodossa eli kokonaisluku
    QVariantMap kopio(map);
    if( kopio.contains("id"))
        kopio["id"] = kopio.value("id").toInt();
    setData(KUMPPANI, kopio);
}

void Tosite::asetaHuomio(bool onko)
{
    if(onko)
        data_.insert(avaimet__.at(HUOMIO), true);
    else
        data_.remove(avaimet__.at(HUOMIO));
    emit huomioMuuttui(onko);
    tarkasta();
}

void Tosite::asetaTilioterivi(int rivi)
{
    setData(TILIOTERIVI, rivi);
}

void Tosite::pohjaksi(const QDate &paiva, const QString &uusiotsikko, bool sailytaerat)
{
    int siirto = pvm().daysTo(paiva);

    viennit_->pohjaksi(paiva, otsikko(), uusiotsikko, sailytaerat);    
    liitteet_->clear();
    loki_->lataa(QVariantList());

    setData(ID, 0);   
    asetaTila(0);
    setData(TUNNISTE, 0);    
    asetaOtsikko(uusiotsikko);
    asetaPvm(paiva);
    asetaLaskupvm(paiva);
    if( erapvm().isValid())
        asetaErapvm(erapvm().addDays(siirto));
    emit ladattu();
}

void Tosite::asetaLaskuNumero(const QString &laskunumero)
{
    lasku_.setNumero(laskunumero);
    tarkasta();
}

QString Tosite::laskuNumero() const
{
    return lasku_.numero();
}

void Tosite::lataa(int tositeid)
{
    KpKysely *kysely = kpk(QString("/tositteet/%1").arg(tositeid));
    connect(kysely, &KpKysely::vastaus, this, &Tosite::lataaData);
    connect(kysely, &KpKysely::virhe, this, &Tosite::latausvirhe);
    kysely->kysy();
}

void Tosite::lataa(const QVariantMap &map)
{
    resetointiKaynnissa_ = true;
    tallennusKaynnissa_ = false;
    laskuTallennusKaynnissa_ = false;
    data_ = map;
    tallennettu_.clear();

    // Kun poistettu tunniste palautetaan, ei sillä voi olla tunnistetta
    // jotta ei mene päällekkäin
    palautettava_ = tila() == Tila::POISTETTU;
    if( palautettava_) {
        data_.remove("tunniste");
        tallennettu_.insert("palautettu",QVariant());
    }

    QVariantList vientilista = data_.take("viennit").toList();

    loki()->lataa( data_.take("loki").toList());      

    rivit()->lataa( data_.take("rivit").toList());
    lasku_ = Lasku( data_.take("lasku").toMap());


    if( data(TILA).toInt() == MALLIPOHJA) {
        // Mallipohjasta avattaessa vaihdetaan päivämääräksi nykyinen
        if( erapvm().isValid()) {
            int maksuaika = pvm().daysTo(erapvm());
            asetaErapvm( kp()->paivamaara().addDays(maksuaika));
        }
        asetaPvm( kp()->paivamaara() );
        asetaLaskupvm( kp()->paivamaara() );
        for(int i=0; i < vientilista.count(); i++)
        {
            TositeVienti vienti = vientilista.at(i).toMap();
            vienti.setPvm( kp()->paivamaara() );
            if( vienti.eraId() == vienti.id() ) {
                vienti.setEra(-1);
            }
            vienti.setId(0);
            vientilista[i] = vienti;
        }
    }
    viennit()->asetaViennit( vientilista );
    liitteet()->lataa( data_.take("liitteet").toList());

    emit tyyppiMuuttui( tyyppi());


    emit pvmMuuttui( pvm() );
    emit otsikkoMuuttui( otsikko() );
    emit sarjaMuuttui( sarja() );
    emit tunnisteMuuttui( tunniste() );
    emit kommenttiMuuttui( kommentti());
    emit huomioMuuttui( huomio());
    emit matchCodeMuuttui( matchCode());

    if( tila() != Tila::POISTETTU) {
        tallennettu_ = tallennettava();
    }


    resetointiKaynnissa_ = false;
    QTimer::singleShot(100, this, &Tosite::tarkasta);

    /*
     QTimer::singleShot(100, this, &Tosite::latausValmis);
    if( tila() != Tila::POISTETTU) {
        QTimer::singleShot(250, this, &Tosite::laitaTalteen);
    }
    */

    kp()->odotusKursori(false);
}

void Tosite::lataaData(QVariant *variant)
{
    lataa( variant->toMap());
}

void Tosite::tallennaLasku(int tilaan)
{
    if( laskuTallennusKaynnissa_)
        return;
    laskuTallennusKaynnissa_ = true;

    asetaTila( tilaan );

    // Deleted sales invoice in the cloud: restore it to a draft first (its
    // entries were removed on delete), then the normal PUT writes them back.
    if( palautettava_ && id() && qobject_cast<PilviModel*>(kp()->yhteysModel())) {
        KpKysely* palautus = kpk( QString("/tositteet/%1/tila").arg( id() ), KpKysely::PATCH);
        connect(palautus, &KpKysely::vastaus, this, [this](QVariant* vastaus) {
            paivitaVersio(vastaus);
            palautettava_ = false;
            lahetaLasku();
        });
        connect(palautus, &KpKysely::virhe, this, &Tosite::tallennaLaskuVirhe);
        palautus->kysy(QVariantMap{ {"tila", static_cast<int>(LUONNOS)} });
        return;
    }
    lahetaLasku();
}

void Tosite::lahetaLasku()
{
    KpKysely* kysely;
    if( !id() )
        kysely = kpk( "/tositteet/", KpKysely::POST);
    else
        kysely = kpk( QString("/tositteet/%1").arg( id() ), KpKysely::PUT);

    connect(kysely, &KpKysely::vastaus, this, &Tosite::tallennaLaskuliite  );
    connect(kysely, &KpKysely::virhe, this, &Tosite::tallennaLaskuVirhe);

    QVariantMap payload = tallennettava();
    if( !id() ) {
        if( createIdempotencyKey_.isEmpty() )
            createIdempotencyKey_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
        payload.insert("idempotencyKey", createIdempotencyKey_);
    }
    kysely->kysy(payload);
}


void Tosite::tallenna(int tilaan)
{
    if( tallennusKaynnissa_)
        return;
    tallennusKaynnissa_ = true;

    if( data(TILA).toInt() == MALLIPOHJA && tilaan != MALLIPOHJA) {
        // Kun mallipohjasta tallennetaan tosite, niin varmistetaan
        // että tiedot kopioituvat eikä vientejä kaapata ;)
        setData(ID, QVariant());
        // Uusi tosite mallipohjasta: edellisen tallennuksen idempotenssi-
        // avain ei saa periytyä, muuten palvelin torjuu tämän duplikaattina.
        createIdempotencyKey_.clear();
        for(int i=0; i < viennit()->rowCount(); i++) {
            TositeVienti vienti = viennit()->vienti(i);
            if( vienti.eraId() && vienti.eraId() == vienti.id())
                vienti.setEra(-1);
            vienti.setId(0);
            viennit()->asetaVienti(i, vienti);
        }
    }

    // #1348 Ellei viennillä ole selitettä, kopioituu otsikko selitteeksi
    for( int i=0; i < viennit()->rowCount(); i++) {
        TositeVienti vienti = viennit()->vienti(i);
        if( vienti.selite().isEmpty()) {
            vienti.setSelite( otsikko() );
            viennit()->asetaVienti(i, vienti);
        }

        if( !kp()->onkoAlvVelvollinen(vienti.pvm()) && (vienti.alvKoodi() != AlvKoodi::EIALV || vienti.alvProsentti() > 1e-5)) {
            if( QMessageBox::warning( nullptr, tr("Virheellinen tosite"), tr("Arvonlisäverottomaan kirjanpitoon ei pitäisi tehdä arvonlisäverollista kirjausta. \n Tallennetaanko tosite silti?"), QMessageBox::Yes | QMessageBox::No ) != QMessageBox::Yes) {
                tallennuksessaVirhe(0);
                return;
            };
        }

        Tili* tili = kp()->tilit()->tili(vienti.tili());
        if( tili && vienti.eraId() && !tili->eritellaankoTase() && !tili->onko(TiliLaji::KOHDENTAMATONALVVELKA) && !tili->onko(TiliLaji::KOHDENTAMATONALVSAATAVA) ) {
            // Varmistetaan, että erä voidaan syöttää vain sellaiselle tilille,
            // jossa tase-erittely on käytössä
            if( QMessageBox::warning( nullptr, tr("Virheellinen tosite"), tr("Tilille %1 syötetty tase-erä, vaikka tilillä ei ole tase-erittelyä. \nTallennetaanko tosite silti?").arg(tili->numero()), QMessageBox::Yes | QMessageBox::No ) != QMessageBox::Yes) {
                tallennuksessaVirhe(0);
                return;
            }
        }
        if( tili && vienti.eraId() < EraMap::EraTyyppi::Uusi && !tili->onko(TiliLaji::MYYNTISAATAVA)) {
            // v5.7.1 Asiakas- ja huoneistokohtaisia eriä voi kirjata vain myyntisaataviin, mihin ne on tarkoitettu
            if( QMessageBox::warning( nullptr, tr("Virheellinen tosite"), tr("Tilillä %1 on käytetty asiakas- tai huoneistokohtaista erittelyä, mikä on tarkoitettu ainoastaa myyntisaamisten käsittelyyn. Tällaisesta kirjauksesta muodostuu virheellinen tase.erittely. \nTallennetaanko tosite silti?").arg(tili->numero()), QMessageBox::Yes | QMessageBox::No ) != QMessageBox::Yes) {
                tallennuksessaVirhe(0);
                return;
            }
        }
    }

    // A restored received invoice ("ei käsitelty") goes back to the job list,
    // not into drafts, when it is saved without booking it.
    if( palautettava_ && tilaan == LUONNOS &&
        ( tyyppi() == TositeTyyppi::SAAPUNUTVERKKOLASKU || kierto() > 0 ))
        tilaan = SAAPUNUT;

    setData( TILA, tilaan );
    if( tilaan >= Tosite::KIRJANPIDOSSA && !viennit_->debetKreditTasmaa() &&
        tyyppi() != TositeTyyppi::TILINAVAUS && tyyppi() != TositeTyyppi::SIIRTOSALDO) {
        QMessageBox::critical(nullptr, tr("Virheellinen tosite"),
                              tr("Tositteen debet ja kredit eivät täsmää"));
        tallennuksessaVirhe(0);
        return;
    }

    // A deleted voucher ("ei käsitelty") in the cloud is first restored to
    // the job list with PATCH /tositteet/{id}/tila; the server refuses a plain
    // PUT into the books for a deleted voucher. Local books keep the old way.
    if( palautettava_ && !data(ID).isNull() && qobject_cast<PilviModel*>(kp()->yhteysModel())) {
        KpKysely* palautus = kpk( QString("/tositteet/%1/tila").arg( data(ID).toInt() ), KpKysely::PATCH);
        connect(palautus, &KpKysely::vastaus, this, [this](QVariant* vastaus) {
            // PATCH raises the optimistic-lock version: the following PUT
            // must carry the new one, or it is refused as a conflict.
            paivitaVersio(vastaus);
            palautettava_ = false;
            lahetaTallennus();
        });
        connect(palautus, &KpKysely::virhe, this, &Tosite::tallennuksessaVirhe);
        palautus->kysy(QVariantMap{ {"tila", static_cast<int>(SAAPUNUT)} });
        return;
    }
    lahetaTallennus();
}

void Tosite::paivitaVersio(QVariant *vastaus)
{
    const QVariantMap map = vastaus ? vastaus->toMap() : QVariantMap();
    if( map.contains("versio"))
        data_.insert("versio", map.value("versio"));
}

void Tosite::lahetaTallennus()
{
    KpKysely* kysely;
    if( data(ID).isNull())
        kysely = kpk( "/tositteet/", KpKysely::POST);
    else
        kysely = kpk( QString("/tositteet/%1").arg( data(ID).toInt() ), KpKysely::PUT);


    connect(kysely, &KpKysely::vastaus, this, &Tosite::tallennusValmis  );
    connect(kysely, &KpKysely::virhe, this, &Tosite::tallennuksessaVirhe);

    QVariantMap payload = tallennettava();
    if( data(ID).isNull() ) {
        if( createIdempotencyKey_.isEmpty() )
            createIdempotencyKey_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
        payload.insert("idempotencyKey", createIdempotencyKey_);
    }
    kysely->kysy(payload);

}

void Tosite::tarkasta()
{
    if( resetointiKaynnissa_)
        return;


    const QVariantMap& talteen = tallennettava();

    QByteArray tallennettavaArray = QJsonDocument::fromVariant(talteen).toJson(QJsonDocument::Compact);
    QByteArray tallennettuArray = QJsonDocument::fromVariant(tallennettu_).toJson(QJsonDocument::Compact);

    const bool muokattu = tallennettavaArray != tallennettuArray;
    const bool liitteita = liitteet_->tallennettaviaLiitteita() || !liitteet_->liitettavat().isEmpty();

    qDebug() << "U " << tallennettavaArray;
    qDebug() << "V " << tallennettuArray;
    muutettu_ = !tallennettu_.isEmpty() && (muokattu || liitteita);


    int virheet = 0;    
    if( !pvm().isValid())
        virheet |= PVMPUUTTUU;
    if( pvm() < kp()->tilikaudet()->kirjanpitoAlkaa() ||
        pvm() > kp()->tilikaudet()->kirjanpitoLoppuu())
        virheet |= EIAVOINTAKUTTA;
    else if( pvm() <= kp()->tilitpaatetty())
        virheet |= PVMLUKITTU;

    Euro debet;
    Euro kredit;

    QMap<QDate, Euro> pvmLaskenta;


    for(const auto& vienti : viennit()->viennit() ) {
        QDate pvm = vienti.pvm();

        const bool isDX = vienti.tili() &&
                          kp()->tilit()->tiliNumerolla(vienti.tili()).tyyppiKoodi() == QLatin1String("DX");
        if( !isDX ) {
            debet += vienti.debetEuro();
            kredit += vienti.kreditEuro();
        }

        if( !kp()->tilit()->tili(vienti.tili()) && (vienti.debetEuro() || vienti.kreditEuro()) )
            virheet |= Tosite::TILIPUUTTUU;
        if( vienti.alvKoodi() && kp()->alvIlmoitukset()->onkoIlmoitettu(pvm) && tyyppi() != TositeTyyppi::ALVLASKELMA)
            virheet |= Tosite::PVMALV;
        if( !vienti.pvm().isValid())
            virheet |= Tosite::PVMPUUTTUU;

        if( vienti.pvm() > kp()->tilikaudet()->kirjanpitoLoppuu() ||
                vienti.pvm() < kp()->tilikaudet()->kirjanpitoAlkaa())
            virheet |= Tosite::EIAVOINTAKUTTA;
        else if( vienti.pvm() <= kp()->tilitpaatetty())
            virheet |= Tosite::PVMLUKITTU;

        if( !isDX ) {
            const Euro pvmEnnen = pvmLaskenta.value(pvm, Euro::Zero);
            const Euro pvmJalkeen = pvmEnnen + vienti.debetEuro() - vienti.kreditEuro();
            pvmLaskenta.insert( pvm , pvmJalkeen );
        }

    }
    if( debet != kredit)
        virheet |= Tosite::EITASMAA;

    // Valvotaaan debet ja kredit myös päivittäin
    QMapIterator<QDate, Euro> pIter(pvmLaskenta);
    while( pIter.hasNext()) {
        pIter.next();
        if( pIter.value()) {
            virheet |= Tosite::EITASMAAPVM;
            qDebug() << "D/K EI TÄSMÄÄ: PVM " << pIter.key().toString("dd.MM.yyyy") << " SALDO " << pIter.value().display(true);
            break;
        }
    }



    emit tilaTieto(muutettu_, virheet, debet, kredit);

}

void Tosite::nollaa(const QDate &pvm, int tyyppi)
{

    resetointiKaynnissa_ = true;
    tallennusKaynnissa_ = false;
    laskuTallennusKaynnissa_ = false;
    createIdempotencyKey_.clear();

    data_.clear();
    viennit_->asetaViennit(QVariantList());
    liitteet()->clear();    
    rivit_->clear();
    lasku_.clear();
    loki_->clear();

    asetaPvm(pvm);
    asetaTyyppi(tyyppi);

    emit ladattu();

    tallennettu_ = tallennettava();

    emit tyyppiMuuttui( this->tyyppi());
    emit pvmMuuttui( this->pvm() );
    emit otsikkoMuuttui( otsikko() );
    emit tunnisteMuuttui( tunniste() );
    emit sarjaMuuttui( sarja() );
    emit kommenttiMuuttui( kommentti());
    emit huomioMuuttui(huomio());
    emit matchCodeMuuttui( matchCode());

    resetointiKaynnissa_ = false;
    tarkasta();

}

void Tosite::tallennusValmis(QVariant *variant)
{    
    QVariantMap map = variant->toMap();

    // The cloud saves vouchers with type conflicts but reports them
    // ("tyyppiVaroitukset"): tell the user which rows to check (no popup)
    const QVariantList varoitukset = map.value("tyyppiVaroitukset").toList();
    if( !varoitukset.isEmpty()) {
        QStringList rivit;
        for( const QVariant& v : varoitukset ) {
            const QVariantMap w = v.toMap();
            const QString koodi = w.value("conflict").toString();
            QString syy;
            if( koodi == QLatin1String("payable_in_sales_voucher")) syy = tr("ostovelka myyntitositteella");
            else if( koodi == QLatin1String("receivable_in_purchase_voucher")) syy = tr("myyntisaaminen ostotositteella");
            else if( koodi == QLatin1String("payable_row_kind_mismatch")) syy = tr("ostovelan rivin laji ei ole osto");
            else if( koodi == QLatin1String("receivable_row_kind_mismatch")) syy = tr("myyntisaamisen rivin laji ei ole myynti");
            else syy = koodi;
            rivit << tr("rivi %1: %2").arg(w.value("rivi").toInt()).arg(syy);
        }
        emit kp()->onni(tr("Tallennettu, mutta tarkista: %1").arg(rivit.join(QStringLiteral("; "))), Kirjanpito::Stop);
    } else if( const int siirretty = map.value("paymentsFollowedAccount").toInt(); siirretty > 0 ) {
        // Invoice row moved to another receivable/payable account: the cloud
        // moved its linked bank payments along in the same save
        emit kp()->onni(tr("%n pankkimaksu(a) siirrettiin uudelle tilille", nullptr, siirretty));
    }

    setData(ID, map.value( avaimet__.at(ID) ).toInt() );
    setData(TUNNISTE, map.value( avaimet__.at(TUNNISTE)).toInt());
    asetaSarja(map.value(avaimet__.at(SARJA)).toString());

    // Optimistinen lukitus: GET palauttaa "versio", joka kulkee data_:ssa
    // takaisin PUT:n mukana. Tallennus kasvattaa sitä, joten seuraavaan
    // tallennukseen otetaan vastauksen uusi arvo. Jos vastauksessa ei ole
    // versiota, vanha poistetaan (ei tarkistusta) eikä sitä lähetetä
    // vanhentuneena, mikä antaisi aiheettoman 409-virheen.
    if( map.contains("versio"))
        data_.insert("versio", map.value("versio"));
    else
        data_.remove("versio");

    if( map.contains("warning9999"))
        data_.insert("warning9999", map.value("warning9999"));
    else
        data_.remove("warning9999");

    if( map.contains("warningBalance"))
        data_.insert("warningBalance", map.value("warningBalance"));
    else
        data_.remove("warningBalance");

    // Tallennus onnistui: tämä idempotenssiavain on nyt käytetty. Jos samaa
    // Tosite-oliota käytetään uudelleen, seuraava tallennus saa oman avaimensa.
    createIdempotencyKey_.clear();

    if( liitteet()->tallennettaviaLiitteita())
        liitteet()->tallennaLiitteet( data(ID).toInt() );
    else {
        liitteet()->poistaInboxistaLisattyjenTiedostot();
        muutettu_ = false;
        emit talletettu( id(), tunniste(), pvm(),
                         sarja(), tositetila());
        emit kp()->kirjanpitoaMuokattu();
    }
    tallennusKaynnissa_ = false;
}

void Tosite::tallennuksessaVirhe(int virhe, const QString& selitys, QVariant vastaus)
{
    Q_UNUSED(selitys)
    // Virhekoodi kentässä "code" tai (palkkareitit) "errorCode"
    QString koodi = vastaus.toMap().value("code").toString();
    if( koodi.isEmpty() )
        koodi = vastaus.toMap().value("errorCode").toString();
    emit tallennusVirheDetail(virhe, koodi, vastaus);
    emit tallennusvirhe(virhe);
    tallennusKaynnissa_ = false;
}

void Tosite::liitteetTallennettu()
{
    emit talletettu( id(), tunniste(), pvm(), sarja(), tositetila());
}

void Tosite::laitaTalteen()
{
    if (!resetointiKaynnissa_)
        tallennettu_ = tallennettava();
    tarkasta();
}

void Tosite::kuittaaTarkistus(const QString &doc)
{
    const bool oliMuokattu = muutettu();
    // Ei välitilaa, jossa tosite näyttäisi hetken muokatulta
    const bool resetointi = resetointiKaynnissa_;
    resetointiKaynnissa_ = true;
    viennit_->kuittaaTarkistus(doc);
    resetointiKaynnissa_ = resetointi;
    if( !oliMuokattu && !tallennettu_.isEmpty()) {
        // Muita muutoksia ei ollut: nykytila on tallennettu tila
        tallennettu_ = tallennettava();
    } else {
        QVariantList tallennetut = tallennettu_.value("viennit").toList();
        for( int i = 0; i < tallennetut.count(); i++) {
            QVariantMap rivi = tallennetut.at(i).toMap();
            if( TositeViennit::poistaTarkistus(rivi, doc))
                tallennetut[i] = rivi;
        }
        tallennettu_.insert("viennit", tallennetut);
    }
    tarkasta();
}

void Tosite::latausValmis()
{
    resetointiKaynnissa_ = false;
    tarkasta();
}

void Tosite::tallennaLaskuVirhe(int virhe, const QString& /*selitys*/, QVariant /*vastaus*/)
{
    laskuTallennusKaynnissa_ = false;
    emit tallennusvirhe(virhe);
}

void Tosite::tallennaLaskuliite(QVariant *data)
{
    laskuTallennusKaynnissa_ = false;
    lataaData(data);
    createIdempotencyKey_.clear();
    QVariantMap map = tallennettava();
    map.insert("liitteet", data->toMap().value("liitteet").toList());

    LaskunTulostaja* tulostaja = new LaskunTulostaja(kp());
    connect(tulostaja, &LaskunTulostaja::laskuLiiteTallennettu, kp(),
            [this, map] { emit this->laskuTallennettu(map); }, Qt::QueuedConnection );
    // Without this a failed PDF upload left the caller (LaskunToimittaja)
    // waiting forever: neither laskuTallennettu nor tallennusvirhe was emitted.
    connect(tulostaja, &LaskunTulostaja::laskuLiitteenTallennusEpaonnistui, this,
            [this](QVariantMap, int koodi, QString selitys) {
                qWarning() << "Laskun liitteen tallennus epäonnistui" << id() << koodi << selitys;
                emit this->tallennusvirhe(koodi);
            }, Qt::QueuedConnection );
    tulostaja->tallennaLaskuLiite(*this);
}

QVariantMap Tosite::tallennettava() const
{

    QVariantMap map(data_);

    map.insert("viennit", tyyppi() == TositeTyyppi::LIITETIETO ? QVariantList() :  viennit_->tallennettavat());

    // Document kind for vouchers made in the program, so that every row carries
    // abkKind like imported ones. Taken ONLY from the explicit voucher type,
    // never inferred from text, accounts or partners. A kind written by the
    // import or chosen by the user is kept; an automatic one (abkKindAuto)
    // follows the voucher type if that is changed.
    {
        const int t = tyyppi();
        QString kind, route;
        if( t == TositeTyyppi::MENO || t == TositeTyyppi::SAAPUNUTVERKKOLASKU || t == TositeTyyppi::KULULASKU )
            kind = QStringLiteral("cost");
        else if( t == TositeTyyppi::TULO || t == TositeTyyppi::MYYNTILASKU || t == TositeTyyppi::HYVITYSLASKU
                 || t == TositeTyyppi::MAKSUMUISTUTUS )
            kind = QStringLiteral("sale");
        else if( t == TositeTyyppi::TILIOTE )
            kind = QStringLiteral("bank");
        else if( t == TositeTyyppi::PALKKA ) {
            kind = QStringLiteral("payslip");
            route = QStringLiteral("X-P");
        }
        QVariantList viennit = map.value("viennit").toList();
        for( int i = 0; i < viennit.count(); i++) {
            QVariantMap v = viennit.at(i).toMap();
            const bool automaattinen = v.value("abkKindAuto").toBool();
            if( !v.value("abkKind").toString().isEmpty() && !automaattinen )
                continue;       // from the import or chosen by the user
            // The cloud merges row json: clear with empty values, never by removing keys
            const bool oliKentta = v.contains("abkKind");
            if( oliKentta ) { v.insert("abkKind", QString()); v.insert("abkKindAuto", false); }
            if( automaattinen ) v.insert("abkRoute", QString());
            // A statement row that opens a new open item (era -1) is not a plain
            // bank row: the cloud would drop the new era of an abkKind=bank row
            if( !kind.isEmpty() && !( kind == QLatin1String("bank") && TositeVienti(v).eraId() == EraMap::Uusi )) {
                v.insert("abkKind", kind);
                v.insert("abkKindAuto", true);
                if( !route.isEmpty() && v.value("abkRoute").toString().isEmpty()) v.insert("abkRoute", route);
            }
            viennit[i] = v;
        }
        map.insert("viennit", viennit);
    }

    // Täsmäytysmerkintä myös ohjelmassa tehdyille tositteille: järjestelmän
    // tositteet (tilinavaus, siirtosaldot) ja rahaa
    // liikuttamattomat siirrot/oikaisut eivät kuulu pankkitäsmäytykseen ->
    // SM1 (näkyy "ei tarvitse täsmäyttää"). Laskut, kululaskut ja muut
    // rahaliikennettä koskevat tositteet jäävät täsmäytettäviksi.
    {
        const int t = tyyppi();
        const bool aina = t == TositeTyyppi::TILINAVAUS || t == TositeTyyppi::SIIRTOSALDO ||
                          t == TositeTyyppi::JARJESTELMATOSITE || t == TositeTyyppi::YHTEENVETOILMOITUS;
        const bool siirto = t == TositeTyyppi::SIIRTO || t == TositeTyyppi::MUU;
        // Palkka: vain maksettavan nettopalkan rivi (PalkkaVastatili, kredit)
        // täsmätään pankin palkanmaksuun; se siirretään ensimmäiseksi ja
        // muut rivit (palkkakulut, ennakonpidätys, sivukulut) saavat SM1:n.
        // Alv-laskelma (ohjelman tuottama tilitys): kuten palkka, vain maksettavan /
        // palautettavan alv:n nettorivi täsmätään Verolle maksettuun (tai
        // palautukseen); se siirretään ensimmäiseksi. Muut rivit (alv-velan ja
        // -saatavan nollaus, huojennus) saavat SM1:n. Vain uudet rivit (ei id:tä).
        if( t == TositeTyyppi::ALVLASKELMA ) {
            QVariantList viennit = map.value("viennit").toList();
            const int velka = kp()->asetukset()->luku("AlvVelkatili");
            const int saatava = kp()->asetukset()->luku("AlvSaatavatili");
            QList<int> nettotilit;
            for( const char* avain : { "AlvMaksettava", "AlvPalautettava", "VerovelkaTili", "VerosaatavaTili" }) {
                const int tili = kp()->asetukset()->luku(avain);
                if( tili && tili != velka && tili != saatava )
                    nettotilit.append(tili);
            }
            // Jos palautus kirjataan samalle tilille kuin alv-saatava (esim.
            // VerosaatavaTili = AlvSaatavatili = 1765), nettorivi on sen tilin
            // DEBET-rivi (saatavan nollaus on kredit)
            const int verosaatava = kp()->asetukset()->luku("VerosaatavaTili");
            const int palautettava = kp()->asetukset()->luku("AlvPalautettava");
            int netto = -1;
            for( int i = 0; i < viennit.count() && netto < 0; i++) {
                const QVariantMap m = viennit.at(i).toMap();
                if( m.value("alvkoodi").toInt() != AlvKoodi::TILITYS ) continue;
                const int tili = m.value("tili").toInt();
                const bool debet = m.value("debet").toDouble() > 0.0;
                if( nettotilit.contains(tili) ||
                    ( debet && tili == saatava && (tili == verosaatava || tili == palautettava)) )
                    netto = i;
            }
            if( netto > 0 )
                viennit.move(netto, 0);
            // 所有行都允许对账（SM1 由后端自动对账时决定），客户端不打排除标记
            map.insert("viennit", viennit);
        }
        if( t == TositeTyyppi::PALKKA ) {
            QVariantList viennit = map.value("viennit").toList();
            // Nettorivi tositteen omasta palkkakoodista (MP); asetus vain
            // varalla, jos tosite ei tule palkka-apurista
            int netto = -1;
            for( int i = 0; i < viennit.count() && netto < 0; i++)
                if( viennit.at(i).toMap().value("palkkakoodi").toString() == QLatin1String("MP"))
                    netto = i;
            const int vastatili = kp()->asetukset()->luku("PalkkaVastatili");
            for( int i = 0; i < viennit.count() && netto < 0; i++) {
                const QVariantMap m = viennit.at(i).toMap();
                if( vastatili && m.value("palkkakoodi").toString().isEmpty() &&
                    m.value("tili").toInt() == vastatili && m.value("kredit").toDouble() > 0.0 )
                    netto = i;
            }
            if( netto > 0 )
                viennit.move(netto, 0);
            for( int i = 0; i < viennit.count(); i++) {
                if( netto >= 0 && i == 0 ) continue;      // nettopalkka täsmätään
                QVariantMap m = viennit.at(i).toMap();
                // Vain uusi rivi (ei id:tä): tallennetun rivin SM1-valintaa ei muuteta
                if( m.value("id").toInt() ) continue;
                if( m.value("matchCode").toString().isEmpty() && m.value("specialMarker1").toString().isEmpty()) {
                    m.insert("specialMarker1", QStringLiteral("SM1"));
                    viennit[i] = m;
                }
            }
            map.insert("viennit", viennit);
        }
        // Vain uudelle tositteelle: vanhoja tositteita ei merkitä jälkikäteen
        if( (aina || siirto) && !id() ) {
            QVariantList viennit = map.value("viennit").toList();
            bool tasmattavaa = false;   // raha- tai avoimen erän rivi
            if( siirto ) {
                for( const QVariant& v : std::as_const(viennit)) {
                    const QVariantMap m = v.toMap();
                    const Tili* tili = kp()->tilit()->tili( m.value("tili").toInt() );
                    const int vt = m.value("tyyppi").toInt();
                    if( (tili && (tili->onko(TiliLaji::RAHAVARAT) || tili->onko(TiliLaji::MYYNTISAATAVA) ||
                                  tili->onko(TiliLaji::OSTOVELKA))) || vt == 102 || vt == 202 ) {
                        tasmattavaa = true;
                        break;
                    }
                }
            }
            if( aina || !tasmattavaa ) {
                for( QVariant& v : viennit) {
                    QVariantMap m = v.toMap();
                    if( m.value("matchCode").toString().isEmpty() && m.value("specialMarker1").toString().isEmpty()) {
                        m.insert("specialMarker1", QStringLiteral("SM1"));
                        v = m;
                    }
                }
                map.insert("viennit", viennit);
            }
        }
    }

    const QVariantList& rivit = rivit_->rivit();
    if(!rivit.isEmpty())
        map.insert("rivit", rivit);

    if( !lasku_.data().isEmpty())
        map.insert("lasku", lasku_.data() );


    if( map.value("otsikko").toString().isEmpty() && viennit_->rowCount())
        map.insert("otsikko", viennit_->vienti(0).selite());

    if( tyyppi() < TositeTyyppi::MENO ||
        tyyppi() >= TositeTyyppi::SIIRTO ) {
        map.remove("kumppani");
    }

    // Jos kaikilla vienneillä on sama kumppani, liitetään se tositteeseen
    if( !map.contains("kumppani") && viennit_->rowCount() ) {
        QString knimi = viennit_->vienti(0).kumppaniNimi();
        int kid = viennit_->vienti(0).kumppaniId();

        for(int i=1; i < viennit_->rowCount(); i++) {
            QString tamanKumppani = viennit_->vienti(i).kumppaniNimi();
            int tamanKumppaniId = viennit_->vienti(i).kumppaniId();
            if( ((!tamanKumppani.isEmpty() || tyyppi() == TositeTyyppi::TILIOTE  ) && tamanKumppani != knimi) ||
                (tamanKumppaniId && tamanKumppaniId != kid))
            {                
                knimi.clear();
                kid = 0;
                break;
            }
        }
        if( !knimi.isEmpty() || kid)
            map.insert("kumppani", viennit_->vienti(0).kumppaniMap() );
    }

    map.insert("liita", liitteet_->liitettavat());

    return map;
}


std::map<int,QString> Tosite::avaimet__ = {
    { ID, "id" },
    { PVM, "pvm"},
    { TYYPPI, "tyyppi"},
    { TILA, "tila"},
    { TUNNISTE, "tunniste"},
    { OTSIKKO, "otsikko"},
    { KUMPPANI, "kumppani" },
    { LISATIEDOT, "info"},
    { ALV, "alv"},
    { SARJA, "sarja"},
    { TILIOTE, "tiliote"},
    { LASKUPVM, "laskupvm"},
    { ERAPVM, "erapvm"},
    { VIITE, "viite"},
    { KIERTO, "kierto"},
    { PORTAALI, "portaali"},
    { HUOMIO, "huomio"},
    { KOMMENTTI, "kommentti"},
    { KOMMENTIT, "kommentit"},
    { TILIOTERIVI, "tilioterivi"},
    { MAVENTAID, "maventaid"},
    { MATCHCODE, "matchCode"},
    { MATCHCODEEDITED, "matchCodeEdited"}
};
