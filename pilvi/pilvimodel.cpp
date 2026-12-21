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
#include "pilvimodel.h"
#include "kieli/kielet.h"
#include "db/kirjanpito.h"
#include "pilvikysely.h"
#include "paivitysinfo.h"
#include "debugtrace.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QMessageBox>
#include <QSslSocket>
#include <QApplication>
#include <QImage>

#include <QDebug>
#include <QTimer>
#include <QFile>
#include <QNetworkReply>
#include <QApplication>
#include <QProgressDialog>
#include <QSplashScreen>
#include <QMainWindow>

#include "uusikirjanpito/uusivelho.h"
#include "aloitussivu/kirjanpitodelegaatti.h"

namespace {
QWidget* visibleDialogParent()
{
    const QWidgetList windows = qApp->topLevelWidgets();
    for( QWidget* widget : windows ) {
        if( widget && widget->isVisible() && qobject_cast<QMainWindow*>(widget) )
            return widget;
    }

    QWidget* active = qApp->activeWindow();
    if( active && active->isVisible() && !qobject_cast<QSplashScreen*>(active) )
        return active;

    for( QWidget* widget : windows ) {
        if( widget && widget->isVisible() && !qobject_cast<QSplashScreen*>(widget) )
            return widget;
    }
    return nullptr;
}

}

PilviModel::PilviModel(QObject *parent, const QString &token) :
    YhteysModel (parent),
    kayttajaToken_(token),
    paivitysInfo_{new PaivitysInfo(this)}
{
    // Tokenilla alustettaessa ollaan PilveenSiirron yksityisessä kirjoituspilvessä
    if( token.isEmpty() ) {
        timer_ = new QTimer(this);
        connect(timer_, &QTimer::timeout, this, &PilviModel::tarkistaKirjautuminen);
        connect( kp(), &Kirjanpito::perusAsetusMuuttui, this, [this] { QTimer::singleShot(1500, this, &PilviModel::nimiMuuttui); });
        ilmoitusTimer_ = new QTimer(this);
        connect( ilmoitusTimer_, &QTimer::timeout, this, &PilviModel::haeIlmoitusPaivitys);
    }
}

int PilviModel::rowCount(const QModelIndex & /* parent */) const
{
    return pilvet_.count();
}

QVariant PilviModel::data(const QModelIndex &index, int role) const
{
    if( !index.isValid() || index.row() < 0 || index.row() >= pilvet_.count())
        return QVariant();

    const ListanPilvi& pilvi = pilvet_.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NimiRooli:
        return pilvi.nimi();
    case IdRooli:
        return pilvi.id();
    case KirjanpitoDelegaatti::LogoRooli:
        if( !pilvi.ready())
            return QIcon(":/pic/lucide/plus.svg");
        return pilvi.logo();
    case KirjanpitoDelegaatti::HarjoitusRooli:
        return pilvi.kokeilu();
    case KirjanpitoDelegaatti::AlustettuRooli:
        return pilvi.ready();
    case KirjanpitoDelegaatti::BadgesRooli:
        return pilvi.badges().badges();
    default:
        return QVariant();
    }
}



QString PilviModel::pilviLoginOsoite()
{
    return pilviLoginOsoite__;
}

void PilviModel::uusiPilvi(const QVariant &initials)
{
    if( progressDialog_ )
        return;    // Edellinen avaus-/luontipyyntö on vielä kesken

    startProgress();
    luontiKaynnissa_ = true;
    progressDialog_ = new QProgressDialog( tr("Kirjanpitoa luodaan..."), tr("Keskeytä"), 0, 100, visibleDialogParent());
    progressDialog_->setWindowModality(Qt::WindowModal);
    connect( progressDialog_, &QProgressDialog::canceled, this, &PilviModel::keskeytaLataus);
    progressDialog_->setValue(5);
    progressDialog_->setMinimumDuration(10);

    const int generation = ++openGeneration_;
    PilviKysely* kysely = new PilviKysely(this, KpKysely::POST, pilviLoginOsoite() + "/clouds");
    connect( kysely, &PilviKysely::vastaus, this, [this, generation](QVariant* data) {
        if( generation != openGeneration_ ) return;    // Käyttäjä ehti perua
        this->pilviLisatty(data);
    });
    connect( kysely, &PilviKysely::virhe, this, [this, generation](int koodi, const QString& viesti) {
        if( generation != openGeneration_ ) return;
        this->virheUudenPilvenLuomisessa(koodi, viesti);
    });
    // Käyttöliittymän kieli: palvelin lähettää tervetuloviestin ja Driven
    // jakoviestin tällä kielellä (puuttuva tai tuntematon -> englanti)
    QVariantMap pyynto = initials.toMap();
    pyynto.insert("lang", Kielet::instanssi()->uiKieli());
    kysely->kysy(pyynto);
}

void PilviModel::virheUudenPilvenLuomisessa(int koodi, const QString &viesti)
{
    endProgress();

    QMessageBox::critical(qApp->activeWindow(),
                          tr("Kirjanpidon luominen epäonnistui"),
                          tr("Kirjanpitoa luotaessa tapahtui virhe:\n%1 %2").arg(koodi).arg(viesti));

    emit avaaminenPaattyi(false);
}

void PilviModel::startProgress()
{
    if( !progressCursorActive_ ) {
        progressCursorActive_ = true;
        kp()->odotusKursori(true);
    }
}

void PilviModel::endProgress()
{
    luontiKaynnissa_ = false;
    if(progressDialog_) {
        progressDialog_->hide();
        progressDialog_->deleteLater();
        progressDialog_ = nullptr;
    }
    if( progressCursorActive_ ) {
        progressCursorActive_ = false;
        kp()->odotusKursori(false);
    }
}

void PilviModel::alusta(int generation)
{
    debugTrace(QString("alusta entered progressDialog_=%1").arg((quintptr)progressDialog_));
    if( !nykyPilvi_) {
        endProgress();
        emit avaaminenPaattyi(false);
        return;
    }

    if(progressDialog_) progressDialog_->setValue(60);
    KpKysely *initkysely = kysely("/init");
    connect( initkysely, &KpKysely::vastaus, this, [this, generation](QVariant* reply) {
        if( generation >= 0 && generation != openGeneration_ ) return;    // Käyttäjä ehti perua tai avata toisen
        this->lataaInit(reply);
    });
    connect( initkysely, &KpKysely::virhe, this, [this, generation](int koodi, const QString& viesti) {
        if( generation >= 0 && generation != openGeneration_ ) return;
        this->virheAvaamisessa(koodi, viesti);
    });
    initkysely->kysy();
    debugTrace("alusta finished (request sent)");
}

void PilviModel::lataaInit(QVariant *reply)
{
    debugTrace(QString("lataaInit entered progressDialog_=%1").arg((quintptr)progressDialog_));
    if( !nykyPilvi_) return;    // Lataus keskeytetty

    if( progressDialog_) progressDialog_->setValue(90);

    debugTrace("lataaInit: before YhteysModel::lataaInit");
    YhteysModel::lataaInit(reply);
    debugTrace("lataaInit: after YhteysModel::lataaInit");

    if( progressDialog_ ) progressDialog_->setValue(100);
    endProgress();

    debugTrace("lataaInit: before kp()->yhteysAvattu");
    kp()->yhteysAvattu(this);
    debugTrace("lataaInit: after kp()->yhteysAvattu");

    emit avaaminenPaattyi(true);
    debugTrace("lataaInit finished");
}

void PilviModel::keskeytaLataus()
{
    ++openGeneration_;
    nykyPilvi_ = AvattuPilvi();
    endProgress();
    kp()->yhteysAvattu(nullptr);
    emit avaaminenPaattyi(false);
}

void PilviModel::haeIlmoitusPaivitys()
{
    if( kayttajaPilvessa() ) {
        KpKysely* kysely = loginKysely("/notifications");
        connect( kysely, &KpKysely::vastaus, this, &PilviModel::paivitaIlmoitukset);
        kysely->kysy();
    }
}

void PilviModel::paivitaIlmoitukset(QVariant *data)
{
    QVariantMap map = data->toMap();
    QVariantList pilvet = map.value("books").toList();

    if( map.contains("notifications")) {
        QVariantList notifikaatiot = map.value("notifications").toList();
        nykyPilvi_.asetaNotifikaatiot(notifikaatiot);
    }

    QMap<int,QStringList> badgeMap;
    for(const auto& item : pilvet) {
        const QVariantMap map = item.toMap();
        badgeMap.insert(map.value("id").toInt(), map.value("badges").toStringList());
    }

    for(int i=0; i < pilvet_.count(); i++) {
        const int id = pilvet_.at(i).id();
        pilvet_[i].asetaBadget( badgeMap.value(id) );
    }
    emit dataChanged(index(0), index(pilvet_.count()-1), QList<int>() << Qt::DisplayRole);

    if(ilmoitusTimer_) {
        ilmoitusTimer_->start(15 * 60 * 1000);
    }

}

void PilviModel::paivitaPilviToken(QVariant *data)
{
    AvattuPilvi pilvi(*data);
    nykyPilvi_ = pilvi;
}



void PilviModel::avaaPilvesta(int pilviId, bool siirrossa)
{
    debugTrace(QString("avaaPilvesta entered id=%1").arg(pilviId));
    if( !siirrossa && progressDialog_ && !luontiKaynnissa_ ) {
        debugTrace("avaaPilvesta ignored because another open is in progress");
        return;
    }
    // Juuri luodun kirjanpidon avaus käyttää luonnin edistymisikkunaa
    luontiKaynnissa_ = false;
    if(!siirrossa && !progressDialog_) {
        startProgress();
        progressDialog_ = new QProgressDialog( tr("Kirjanpitoa avataan..."), tr("Keskeytä"), 0, 100, visibleDialogParent());
        progressDialog_->setWindowModality(Qt::WindowModal);
        connect( progressDialog_, &QProgressDialog::canceled, this, &PilviModel::keskeytaLataus);
        progressDialog_->setMinimumDuration(100);
    }
    if(progressDialog_) progressDialog_->setValue(40);

    // Autentikoidaan ensin
    const int generation = ++openGeneration_;
    KpKysely* kysymys = kysely( QString("%1/auth/%2").arg(pilviLoginOsoite()).arg(pilviId));
    connect( kysymys, &KpKysely::vastaus, this, [this, siirrossa, generation](QVariant* data) {
        if( generation != openGeneration_ ) return;    // Käyttäjä ehti perua
        this->alustaPilvi(data, siirrossa, generation);
    });
    connect( kysymys, &KpKysely::virhe, this, [this, generation](int koodi, const QString& viesti) {
        if( generation != openGeneration_ ) return;    // Käyttäjä ehti perua tai avata toisen
        this->virheAvaamisessa(koodi, viesti);
    });
    kysymys->kysy();
    debugTrace("avaaPilvesta finished (request sent)");
}

KpKysely *PilviModel::kysely(const QString &polku, KpKysely::Metodi metodi)
{
    return new PilviKysely( this, metodi, polku);
}

KpKysely *PilviModel::loginKysely(const QString &polku, KpKysely::Metodi metodi)
{
    return new PilviKysely( this, metodi, pilviLoginOsoite() + polku);
}

void PilviModel::sulje()
{
    nykyPilvi_ = AvattuPilvi();
    if( ilmoitusTimer_) {
        ilmoitusTimer_->stop();
    }
}

void PilviModel::poistaNykyinenPilvi()
{
    if( !pilvi() )
        return;

    QString polku = QString("%1/clouds/%2").arg(pilviLoginOsoite()).arg( pilvi().id() );
    PilviKysely *poisto = new PilviKysely(this, KpKysely::DELETE, polku);
    connect( poisto, &KpKysely::vastaus, this, &PilviModel::poistettu);
    // Palvelin päättää, saako kirjanpidon poistaa (vain harjoituskirjanpito)
    connect( poisto, &KpKysely::virhe, this, [this](int koodi, const QString& selitys, QVariant vastaus) {
        // Ensisijaisesti palvelimen virhekoodi (esim. only_practice_clouds_may_be_deleted):
        // AloitusSivu näyttää sen perusteella käännetyn selityksen
        const QVariantMap map = vastaus.toMap();
        QString virhe = map.value("code").toString();
        if( virhe.isEmpty())
            virhe = map.value("error").toString();
        emit poistoEpaonnistui( virhe.isEmpty() ? QString::number(koodi) + " " + selitys : virhe );
    });
    poisto->kysy();
}

QString PilviModel::token() const
{
    if( pilvi() )
        return pilvi().token();
    else
        return kayttajaToken_;
}

QString PilviModel::service(const QString &serviceName) const
{
    const QString cloudService = nykyPilvi_.service(serviceName);
    if( !cloudService.isEmpty()) return cloudService;

    const QString userService = kayttaja_.service(serviceName);
    if( !userService.isEmpty()) return userService;

    const QString infoService = paivitysInfo_->service(serviceName);
    if( !infoService.isEmpty()) return infoService;

    return QString();
}


void PilviModel::asetaPilviLoginOsoite(const QString &osoite)
{
    pilviLoginOsoite__ = osoite;
}

bool PilviModel::tilausvoimassa() const
{
    return  kayttaja_.planId() || kayttaja_.trialPeriod().isValid() ||
            nykyPilvi_.planId() || nykyPilvi_.trial_period() ;
}

void PilviModel::asetaAlias(const QString &alias)
{
    nykyPilvi_.asetaAlias(alias);
}

void PilviModel::poistaNotify(const QString& id)
{
    nykyPilvi_.poistaNotify(id);
}


void PilviModel::kirjauduUlos()
{    

    if( kp()->settings()->contains("AuthKey") ) {
            // Logouttaamalla poistetaan kyseinen avain myös palvelinpuolelta
            const QStringList keyData = kp()->settings()->value("AuthKey").toString().split(",");
            QVariantMap payload;
            payload.insert("keyid", keyData.value(0));
            KpKysely* kysymys = loginKysely("/logout", KpKysely::POST);
            kysymys->kysy(payload);
            kp()->settings()->remove("AuthKey");
    }

    nykyPilvi_ = AvattuPilvi();
    kayttaja_ = PilviKayttaja();

    kayttajaToken_.clear();
    tokenUusittu_ = QDateTime();        
    timer_->stop();
    ilmoitusTimer_->stop();

    beginResetModel();
    pilvet_.clear();
    endResetModel();

    kp()->yhteysAvattu(nullptr);
    emit kirjauduttu(PilviKayttaja());
}

void PilviModel::paivitaLista(int avaaPilvi)
{
    avaaPilvi_ = avaaPilvi;
    KpKysely* kysymys = kysely( pilviLoginOsoite() + "/auth/" );
    connect( kysymys, &KpKysely::vastaus, this, [this] (QVariant* data) { this->kirjautuminen(data->toMap()); } );
    connect( kysymys, &KpKysely::virhe, this, [this](int koodi, const QString& viesti) {
        // Vain oikea tunnistautumisvirhe kirjaa ulos; tilapäinen verkkovirhe ei saa
        // katkaista käyttäjän istuntoa tai jättää avaus-/luontivirtaa roikkumaan.
        if( koodi == QNetworkReply::AuthenticationRequiredError || koodi == QNetworkReply::ContentAccessDenied) {
            kirjauduUlos();
            return;
        }
        qWarning() << "Pilvilistan päivitys epäonnistui" << koodi << viesti;
        if( avaaPilvi_ ) {
            endProgress();
            emit avaaminenPaattyi(false);
        }
    });
    kysymys->kysy();
}

void PilviModel::nimiMuuttui()
{
    paivitaLista();
}

void PilviModel::kirjautuminen(const QVariantMap &data, int avaaPilvi)
{
    if( avaaPilvi) {
        avaaPilvi_ = avaaPilvi;
    }

    PilviKayttaja kayttaja = data.value("user");
    const bool kayttajaVaihtui = kayttaja_.id() != kayttaja.id();
    kayttaja_ = kayttaja;

    asetaPilviLista( data.value("clouds").toList());
    kayttajaToken_ = data.value("token").toString();
    tokenUusittu_ = QDateTime::currentDateTime();


    if( kayttajaVaihtui) {
        emit kirjauduttu(kayttaja_);
    }

    haeIlmoitusPaivitys();

    if( kayttaja_ && timer_ && ilmoitusTimer_) {
        // Tarkastetaan tokenin uusintatarve kerran 15 sekunnissa
        timer_->start(1000 * 15);
    }

    if(avaaPilvi_) {
        avaaPilvesta(avaaPilvi_);
        avaaPilvi_ = 0;
    } else if( nykyPilvi_) {
        // Tokenin uusinta on asynkroninen: jos käyttäjä ehtii sillä välin
        // avata toisen kirjanpidon, myöhässä saapuva vastaus EI saa
        // korvata uuden kirjanpidon tietoja (muuten kaikki seuraavat
        // pyynnöt, myös tallennukset, menisivät edelliseen kirjanpitoon --
        // havaittu tuotannossa: 10157:n avaamisen jälkeen pyynnöt menivät 10162:een).
        const int pilviId = nykyPilvi_.id();
        const int generation = openGeneration_;
        KpKysely* uusinta = kysely(QString("%1/auth/%2").arg(pilviLoginOsoite()).arg(pilviId), KpKysely::GET );
        connect( uusinta, &KpKysely::vastaus, this, [this, pilviId, generation] (QVariant* data) {
            const AvattuPilvi uusi(*data);
            if( generation != openGeneration_ || nykyPilvi_.id() != pilviId || uusi.id() != pilviId) {
                qWarning() << "PilviModel: ohitetaan vanhentunut tokenin uusinta pilvelle" << pilviId
                           << "nykyinen" << nykyPilvi_.id();
                return;
            }
            this->nykyPilvi_ = uusi;
        });
        uusinta->kysy();
    }

}



void PilviModel::pilviLisatty(QVariant *paluu)
{
    if(progressDialog_) progressDialog_->setValue(15);
    QVariantMap map = paluu->toMap();
    // Avataan uusi kirjanpito heti ja päivitetään lista rinnakkain: avaus ei
    // tarvitse listaa (aiemmin odotettiin ensin /auth/-listaa ~1 s)
    const int uusiId = map.value("id").toInt();
    paivitaLista();
    avaaPilvesta(uusiId);

}

void PilviModel::poistettu()
{
    kp()->yhteysAvattu(nullptr);
    paivitaLista();
}

void PilviModel::tarkistaKirjautuminen()
{
    // Jos viimeisestä tokenin uusimisesta on yli 12 tuntia ja ollaan kirjautuneena,
    // yritetään uusia token

    if( kayttaja_ && tokenUusittu_.isValid() && tokenUusittu_.secsTo(QDateTime::currentDateTime()) > 60 * 60 * 12 ) {
        qDebug() << "Uusitaan token ";
        tokenUusittu_ = QDateTime();        
        paivitaLista();
    }
}

void PilviModel::alustaPilvi(QVariant *data, bool siirrossa, int generation)
{
    debugTrace(QString("alustaPilvi entered progressDialog_=%1").arg((quintptr)progressDialog_));
    if( !progressDialog_ && !siirrossa) {
        progressDialog_ = new QProgressDialog( tr("Kirjanpitoa alustetaan..."), tr("Keskeytä"), 0, 100, visibleDialogParent());
        progressDialog_->setWindowModality(Qt::WindowModal);
        connect( progressDialog_, &QProgressDialog::canceled, this, &PilviModel::keskeytaLataus);
        progressDialog_->setMinimumDuration(50);
    }

    debugTrace("alustaPilvi: before setValue(30)");
    if(progressDialog_) progressDialog_->setValue(30);
    debugTrace("alustaPilvi: after setValue(30)");

    AvattuPilvi pilvi(*data);
    if( !pilvi.alustettu() ) {
        if( !(pilvi.oikeudet() & YhteysModel::ASETUKSET)) {
            // Pilveä ei ole vielä alustettu, eikä siihen ole myöskään oikeuksia
            endProgress();
            QMessageBox::information( qApp->activeWindow() , tr("Kirjanpidon avaaminen"), tr("Kirjanpitoa %1 ei ole vielä alustettu").arg(pilvi.nimi()));
            emit avaaminenPaattyi(false);
            return;
        } else {
            nykyPilvi_ = pilvi;
            UusiVelho velho(qApp->activeWindow());
            QVariantMap data = velho.alustusVelho( pilvi.ytunnus(), pilvi.nimi(), pilvi.kokeilu() );
            if( data.isEmpty()) {
                sulje();
                endProgress();
                emit avaaminenPaattyi(false);
                return;
            }

            nykyPilvi_.asetaNimi( data.value("name").toString() );
            nykyPilvi_.asetaYTunnus(data.value("businessid").toString());

            KpKysely* kyssari = kysely("/init", KpKysely::PUT);
            connect( kyssari, &KpKysely::vastaus, this, [this, generation] {
                if( generation >= 0 && generation != openGeneration_ ) return;
                this->uusiPilviAlustettu(generation);
            });
            connect( kyssari, &KpKysely::virhe, this, [this, generation](int koodi, const QString& viesti) {
                Q_UNUSED(koodi) Q_UNUSED(viesti)
                if( generation >= 0 && generation != openGeneration_ ) return;
                this->virheUudenPilvenAlustamisessa();
            });
            kyssari->kysy(data.value("init"));
        }
    } else {
        nykyPilvi_ = pilvi;
        if(siirrossa)
            emit siirtoPilviAvattu();
        else {
            alusta(generation);
        }

    }
}

void PilviModel::uusiPilviAlustettu(int generation)
{
    QVariantMap payload;
    payload.insert("name", nykyPilvi_.nimi());
    payload.insert("trial", nykyPilvi_.kokeilu());
    payload.insert("businessid", nykyPilvi_.ytunnus());

    KpKysely* patchKysely = loginKysely(QString("/clouds/%1").arg(nykyPilvi_.id()), KpKysely::PATCH);
    connect( patchKysely, &KpKysely::vastaus, this, [this, generation] {
        if( generation >= 0 && generation != openGeneration_ ) return;
        this->paivitaLista( this->nykyPilvi_.id() );
    });
    connect( patchKysely, &KpKysely::virhe, this, [this, generation](int koodi, const QString& viesti) {
        if( generation >= 0 && generation != openGeneration_ ) return;
        qWarning() << "Pilven tietojen päivitys epäonnistui" << koodi << viesti;
        endProgress();
        QMessageBox::critical(qApp->activeWindow(), tr("Kirjanpidon alustaminen epäonnistui"),
                              tr("Kirjanpidon tietojen tallentaminen epäonnistui."));
        emit avaaminenPaattyi(false);
    });
    patchKysely->kysy(payload);
}

void PilviModel::virheUudenPilvenAlustamisessa()
{
    endProgress();
    QMessageBox::critical( qApp->activeWindow(), tr("Kirjanpidon alustaminen epäonnistui"),
                          tr("Virhe palvelimella kirjanpitoa alustettaessa") );
    emit avaaminenPaattyi(false);
}

void PilviModel::virheAvaamisessa(int virhekoodi, const QString virheviesti)
{
    const QString& viesti = avaamisVirheTeksti(virhekoodi);
    qWarning() << "Virhe " << virhekoodi << " " << virheviesti << " kirjanpitoa avattaessa " << viesti;
    endProgress();
    QMessageBox::critical( qApp->activeWindow(), tr("Kirjanpidon avaaminen epäonnistui"),
                                                 viesti );
    emit avaaminenPaattyi(false);
}

void PilviModel::asetaPilviLista(const QVariantList lista)
{
    beginResetModel();
    pilvet_.clear();
    pilvet_.reserve(lista.size());
    for(const auto &item : lista) {
        pilvet_.append(ListanPilvi(item));
    }
    endResetModel();
}

QString PilviModel::avaamisVirheTeksti(int koodi) const
{
    switch (koodi) {
    case QNetworkReply::ConnectionRefusedError:
    case QNetworkReply::TimeoutError:
    case QNetworkReply::ServiceUnavailableError:
        return tr("Tilapäinen virhe verkkoyhteydessä tai palvelimella. Tarkasta verkkoyhteys ja yritä vähän ajan kuluttua uudelleen.");
    case QNetworkReply::ContentAccessDenied:
        return tr("Kirjanpidon avaamiseen ei ole oikeutta. Tarkasta käyttöoikeus ja kirjaudu uudelleen.");
    default:
        return tr("Virhe kirjanpidon avaamisessa.");
    }
}


QString PilviModel::pilviLoginOsoite__;
