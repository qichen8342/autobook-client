/*
   Copyright (C) 2017,2018 Arto Hyvättinen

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
#include <QSqlQuery>
#include <QRegularExpression>
#include <QSqlError>
#include <QColor>
#include <QDebug>
#include <QFont>
#include <QIcon>

#include <QMessageBox>

#include "tilimodel.h"
#include "tili.h"
#include "tilityyppimodel.h"
#include "kirjanpito.h"
#include "kieli/kielet.h"

#include "laskutus/iban.h"
#include <utility>


#include "maaritys/tilikartta.h"          // ✅ 多语言科目名来源
#include <QLocale>



// ✅ 辅助函数：返回当前语言的科目名称

// 顶部自由函数版本，建议这样写
static QString localizedNameFor(const Tili* tili) {
    if (!tili) return {};
    const QString lang = Kielet::instanssi() ? Kielet::instanssi()->nykyinen() : QStringLiteral("fi");
    // Tilin oma, tililuettelosta synkronoitu nimi on ainoa lähde -- todellista
    // kirjanpidon tiliä ei koskaan korvata vakiotilikartan yleisellä
    // selityksellä samalle numerolle. Alkuperäisessä Kitupiikissä tätä
    // vakiotilikartta-varajärjestelmää ei ollut lainkaan.
    QString name = tili->nimi(lang);
    if (name.isEmpty()) name = tili->nimi(QStringLiteral("fi"));
    if (name.isEmpty()) name = tili->nimi(QStringLiteral("en"));
    return name;
}




TiliModel::TiliModel(QObject *parent)
    : QAbstractTableModel(parent)
{
    if (Kielet::instanssi()) {
        connect(Kielet::instanssi(), &Kielet::kieliVaihtui, this, [this]() {
            const int rows = rowCount(QModelIndex());      // ✅ 传 QModelIndex()
            const int cols = columnCount(QModelIndex());   // ✅ 传 QModelIndex()

            if (rows > 0 && cols > 0) {
                emit dataChanged(index(0, 0),
                                 index(rows - 1, cols - 1),
                                 { Qt::DisplayRole, NimiRooli, NroNimiRooli });
            }
            if (cols > 0) {
                emit headerDataChanged(Qt::Horizontal, 0, cols - 1);
            }
        });
    }

}



TiliModel::~TiliModel()
{
    tyhjenna();
}

int TiliModel::rowCount(const QModelIndex & /* parent */) const
{
    return tiliLista_.count();
}

int TiliModel::columnCount(const QModelIndex & /* parent */) const
{
    return 6;
}

QVariant TiliModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role == Qt::TextAlignmentRole)
        return QVariant(Qt::AlignCenter | Qt::AlignVCenter);
    else if (orientation == Qt::Horizontal && role == Qt::DisplayRole)
    {
        switch (section)
        {
        case NRONIMI: return tr("Numero ja nimi");
        case NUMERO:  return tr("Numero");
        case NIMI:    return tr("Nimi");
        case TYYPPI:  return tr("Tilityyppi");
        case ALV:     return tr("Alv");
        case SALDO:   return tr("Saldo");
        }
    }
    return QVariant();
}

QVariant TiliModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return QVariant();

    Tili* tili = tiliLista_.value(index.row());
    if (!tili)
        return QVariant();

    if (role == NroRooli)
        return QVariant(tili->numero());
    else if (role == NimiRooli)
        return QVariant(localizedNameFor(tili));       // ✅ 改
    else if (role == NroNimiRooli)
        return QStringLiteral("%1 %2").arg(tili->numero()).arg(localizedNameFor(tili)); // ✅ 改
    else if (role == OtsikkotasoRooli)
        return tili->otsikkotaso();
    else if (role == TyyppiRooli)
        return QVariant(tili->tyyppiKoodi());
    else if (role == TilaRooli)
        return tili->tila();
    else if (role == OhjeRooli)
        return tili->ohje();
    else if (role == Qt::DisplayRole || role == Qt::EditRole)
    {
        switch (index.column())
        {
        case NRONIMI:
            if (tili->onko(TiliLaji::PANKKITILI))
                return QStringLiteral("%1 %2").arg(tili->numero()).arg(tili->iban().valeilla());
            return QStringLiteral("%1 %2").arg(tili->numero()).arg(localizedNameFor(tili)); // ✅ 改

        case NUMERO:
            if (tili->otsikkotaso())
                return QString();
            return QVariant(tili->numero());

        case NIMI: {
            QString sisennys;
            for (int i = 0; i < tili->otsikkotaso() - 1; i++)
                sisennys += "  ";
            return sisennys + localizedNameFor(tili);  // ✅ 改
        }

        case TYYPPI:
            if (tili->otsikkotaso())
                return QString();
            return QVariant(kp()->tiliTyypit()->tyyppiKoodilla(tili->tyyppiKoodi()).kuvaus());

        case ALV: {
            double vero = tili->alvprosentti();
            if (vero == 24.0)
                return QString("%1 %").arg(yleinenAlv(kp()->paivamaara()) / 100.0, 0, 'f', 1);
            else if (vero > 1e-5)
                return QVariant(QString("%1 %").arg(vero, 0, 'f', 1));
            return QVariant();
        }

        case SALDO:
            if (saldot_.contains(tili->numero()))
                return QString("%L1").arg(saldot_.value(tili->numero()), 0, 'f', 2);
            return QString();
        }
    }

    else if (role == Qt::DecorationRole && index.column() == NIMI)
    {
        if (tili->tila() == 0)
            return piilotetut_.contains(tili->numero()) ? QIcon(":/pic/lucide/eye-off.svg") : QIcon(":/pic/lucide/circle-off-lightgray.svg");
        else if (tili->tila() == 2)
            return QIcon(":/pic/lucide/star-yellow.svg");
        else
            return naytettavat_.contains(tili->numero()) ? QIcon(":/pic/lucide/circle-check-green.svg") : QIcon(":/pic/tyhja.png");
    }
    else if (role == Qt::DecorationRole && index.column() == ALV)
    {
        return kp()->alvTyypit()->kuvakeKoodilla(tili->luku("alvlaji"));
    }
    else if (role == Qt::DecorationRole && index.column() == NUMERO)
    {
        if (!tili->ohje().isEmpty())
            return QIcon(":/pic/lucide/info.svg");
        else
            return QIcon(":/pic/tyhja.png");
    }

    else if (role == Qt::FontRole)
    {
        QFont fontti;
        if (tili->otsikkotaso())
            fontti.setBold(true);
        return QVariant(fontti);
    }
    else if (role == LajitteluRooli)
    {
        if (tili->otsikkotaso())
            return QString("%1/%2").arg(tili->numero()).arg(tili->otsikkotaso(), 2, 10, QChar('0'));
        else
            return QString("%1/XX").arg(tili->numero());
    }
    else if (role == SaldoRooli)
    {
        return saldot_.value(tili->numero());
    }
    else if (role == TilaValintaRooli)
    {
        if (piilotetut_.contains(tili->numero()))
            return Tili::TILI_PIILOSSA;
        else if (naytettavat_.contains(tili->numero()))
            return Tili::TILI_KAYTOSSA;
        else if (suosikit_.contains(tili->numero()))
            return Tili::TILI_SUOSIKKI;
        else return Tili::TILI_NORMAALI;
    }
    else if (role == Qt::ForegroundRole)
    {
        if (!tili->tila())
            return QColor(Qt::darkGray);
    }

    return QVariant();
}


// ✅ 其余部分保持原样 ============================

Tili *TiliModel::lisaaTili(int numero, int otsikkotaso)
{
    int i;
    QString nrostr = QString::number(numero);
    Tili *edellinenotsikko = nullptr;
    for(i=0; i<rowCount()-1; i++) {
        Tili* tili = tiliPIndeksilla(i);
        if( QString::number(tili->numero()) > nrostr || ( tili->numero() == numero && tili->otsikkotaso() > otsikkotaso)  ) {
            if(i) i--;
            break;
        }
        if( tili->otsikkotaso() && ( !otsikkotaso || tili->otsikkotaso() < otsikkotaso))
            edellinenotsikko = tili;
    }
    Tili* tili = new Tili();
    tili->asetaNumero(numero);
    tili->asetaOtsikko(edellinenotsikko);
    if( otsikkotaso)
        tili->asetaTyyppi(QString("H%1").arg(otsikkotaso));

    beginInsertRows(QModelIndex(), i, i);
    tiliLista_.insert(i, tili);

    if( !otsikkotaso)
        nroHash_.insert(numero, tili);

    endInsertRows();
    return tili;
}

// 其余函数：tallenna(), poistaRivi(), lataa(), asetaSuosio(), haeSaldot(), saldotSaapuu(),
// tyhjenna(), paivitaTilat() 保持不变，直接使用你原来的内容即可。



void TiliModel::tallenna(Tili* tili)
{
    int indeksi = tiliLista_.indexOf(tili);

    KpKysely* kysely = kpk( tili->otsikkotaso() ?
                                QString("/tilit/%1/%2").arg(tili->numero()).arg(tili->otsikkotaso())
                              : QString("/tilit/%1").arg(tili->numero()),
                            KpKysely::PUT);
    connect( kysely, &KpKysely::vastaus, this,
             [this,indeksi] () { emit this->dataChanged(this->index(indeksi,0), this->index(indeksi,SALDO));
                                 });
    connect( kysely, &KpKysely::virhe, this,
             [this](int, const QString& selitys) { naytaVirhe(tr("Virhe tallentamisessa"), tr("Tilin tallentaminen epäonnistui.\n%1").arg(selitys)); } );

    kysely->kysy( tili->data() );

}


void TiliModel::poistaRivi(int riviIndeksi)
{
    beginRemoveRows( QModelIndex(), riviIndeksi, riviIndeksi);
    Tili* tili = tiliPIndeksilla(riviIndeksi);
    if( !tili->otsikkotaso())
        nroHash_.remove( tili->numero() );
    tiliLista_.removeAt(riviIndeksi);

    KpKysely* kysely = kpk( tili->otsikkotaso() ?
                                QString("/tilit/%1/%2").arg(tili->numero()).arg(tili->otsikkotaso())
                              : QString("/tilit/%1").arg(tili->numero()),
                            KpKysely::DELETE);
    // The row above is already removed from the local model regardless of
    // what the server says; without this, a failed delete leaves the local
    // and server state silently out of sync (the account looks gone here
    // but still exists on the server) with no indication to the user.
    const QString tilinNimi = tili->nimiNumero();
    virheJalkeenPoisto(kysely, tilinNimi);
    kysely->kysy();
    delete tili;

    endRemoveRows();
}

void TiliModel::virheJalkeenPoisto(KpKysely *kysely, const QString &tilinNimi)
{
    connect( kysely, &KpKysely::virhe, this, [this, tilinNimi](int koodi, const QString& selitys, QVariant) {
        naytaVirhe(tr("Tilin poistaminen epäonnistui"),
                   tr("Tilin %1 poistaminen epäonnistui.\n%2 %3\n\n"
                      "Tili saattaa silti olla olemassa palvelimella.").arg(tilinNimi).arg(koodi).arg(selitys));
    });
}

void TiliModel::naytaVirhe(const QString &otsikko, const QString &viesti)
{
    QMessageBox::critical(nullptr, otsikko, viesti);
}


Tili *TiliModel::tili(const QString &tilinumero) const
{
    return tili( tilinumero.toInt());
}

Tili *TiliModel::tili(int numero) const
{
    return nroHash_.value(numero);
}

Tili TiliModel::tiliNumerolla(int numero, int otsikkotaso) const
{
    for(auto tili : tiliLista_)
        if( tili->numero()==numero && tili->otsikkotaso() == otsikkotaso)
            return *tili;
    return Tili();
}

Tili TiliModel::tiliIbanilla(const QString &iban) const
{
    // Tiliotteen IBAN voi sisältää välilyöntejä (TITO) tai pieniä kirjaimia:
    // verrataan samalla avaimella kuin pilvi (välilyönnit pois, isot kirjaimet)
    static const QRegularExpression tyhja(QStringLiteral("\\s"),
        QRegularExpression::UseUnicodePropertiesOption);
    const QString haettava = QString(iban).remove(tyhja).toUpper();
    if( haettava.isEmpty())
        return Tili();
    for(Tili* tili: tiliLista_)
    {
        if( tili->str("iban").remove(tyhja).toUpper() == haettava)
            return *tili;
    }
    return Tili();
}

QString TiliModel::nimi(int numero) const
{
    Tili* tp = tili(numero);
    if(tp)
        return tp->nimi();
    else
        return QString();
}


Tili TiliModel::tiliTyypilla(TiliLaji::TiliLuonne tyyppi) const
{
    foreach (Tili* tili, tiliLista_) {
        if( tili->tyyppi().luonne() == tyyppi)
            return *tili;
    }
    return Tili();
}

Tili TiliModel::tiliTyypilla(const QString &tyyppikoodi) const
{
    for( Tili* tili : tiliLista_) {
       if( tili->tyyppiKoodi() == tyyppikoodi)
           return *tili;
    }
    return Tili();
}

void TiliModel::lataa(QVariantList lista)
{
    beginResetModel();
    tyhjenna();


    QVector<Tili*> otsikot(10);
    otsikot.fill(nullptr);
    int ylinotsikkotaso = 0;

    for( const auto& variant : std::as_const( lista ))
    {
        QVariantMap map = variant.toMap();

        int otsikkotaso = 0;
        Tili *tili = new Tili( map );
        int nro = map.value("numero").toInt();

        QString tyyppikoodi = map.value("tyyppi").toString();
        if( tyyppikoodi.startsWith('H')) {   // Tyyppikoodi H1 tarkoittaa 1-tason otsikkoa jne.
            otsikkotaso = tyyppikoodi.mid(1).toInt();
            otsikot[otsikkotaso] = tili;
            tili->asetaOtsikko( otsikot.at(otsikkotaso - 1) );
            ylinotsikkotaso = otsikkotaso;
        } else {
            tili->asetaOtsikko( otsikot.at(ylinotsikkotaso) );
            nroHash_.insert( nro, tili );
        }

        tiliLista_.append( tili );

    }

    piilotetut_.clear();
    suosikit_.clear();
    naytettavat_.clear();

    // Samalla ladataan piilotukset ja suosikit
    for(const auto& piilo: kp()->asetukset()->asetus(AsetusModel::Piilotilit).split(","))
        piilotetut_.insert(piilo.toInt());
    for(const auto& suosikki: kp()->asetukset()->asetus(AsetusModel::Suosikkitilit).split(","))
        suosikit_.insert(suosikki.toInt());
    for(const auto& naytettava : kp()->asetukset()->asetus(AsetusModel::Naytetaantilit).split(","))
        naytettavat_.insert(naytettava.toInt());

    paivitaTilat();

    endResetModel();
}


void TiliModel::asetaSuosio(int tili, Tili::TiliTila tila)
{
    if( !tili)
        return;

    if( tila == Tili::TILI_PIILOSSA)
        piilotetut_.insert(tili);
    else
        piilotetut_.remove(tili);

    if( tila == Tili::TILI_SUOSIKKI)
        suosikit_.insert(tili);
    else
        suosikit_.remove(tili);

    if( tila == Tili::TILI_KAYTOSSA)
        naytettavat_.insert(tili);
    else
        naytettavat_.remove(tili);

    // Tallennetaan suosiot
    QStringList piilolista;
    for( int piilossa : std::as_const(piilotetut_)) {
        piilolista.append( QString::number(piilossa) );
    }
    kp()->asetukset()->asetaLuetteloYhdistaen("piilotilit", kp()->asetukset()->asetus("piilotilit"), piilolista.join(","));

    QStringList suosikkilista;
    for( int suosiossa : std::as_const(suosikit_)) {
        suosikkilista.append( QString::number(suosiossa) );
    }
    kp()->asetukset()->asetaLuetteloYhdistaen("suosikkitilit", kp()->asetukset()->asetus("suosikkitilit"), suosikkilista.join(","));

    QStringList nayttolista;
    for(int naytetaan: std::as_const(naytettavat_))
        nayttolista.append(QString::number((naytetaan)));
    kp()->asetukset()->asetaLuetteloYhdistaen("naytetaantilit", kp()->asetukset()->asetus("naytetaantilit"), nayttolista.join(","));

    paivitaTilat();
    emit dataChanged( index(0,0), index(rowCount()-1, SALDO), QVector<int>() << TilaRooli );
}

void TiliModel::haeSaldot()
{
    KpKysely *saldokysely = kpk("/saldot");
    saldokysely->lisaaAttribuutti("pvm", kp()->paivamaara());
    connect( saldokysely, &KpKysely::vastaus, this, &TiliModel::saldotSaapuu);
    saldokysely->kysy();
}


void TiliModel::saldotSaapuu(QVariant *saldot)
{
    QVariantMap map = saldot->toMap();
    QMapIterator<QString,QVariant> iter(map);
    saldot_.clear();

    while( iter.hasNext()) {
        iter.next();
        saldot_.insert( iter.key().toInt(), iter.value().toDouble() );
    }
    emit dataChanged( index(0, SALDO), index( rowCount()-1, SALDO )  );
}

void TiliModel::tyhjenna()
{
    for(Tili *tili : std::as_const(tiliLista_))
        delete tili;

    tiliLista_.clear();
    nroHash_.clear();
}

void TiliModel::paivitaTilat()
{

    int laajuus = kp()->asetukset()->luku(AsetusModel::Laajuus,3);
    QString muoto = kp()->asetukset()->asetus(AsetusModel::Muoto);

    for(Tili* tili : std::as_const(tiliLista_)) {
        if( tili->otsikkotaso()) {
            tili->asetaTila(Tili::TILI_PIILOSSA);
            continue;
        }
        int numero = tili->numero();

        if( suosikit_.contains(numero)  )
            tili->asetaTila(Tili::TILI_SUOSIKKI);
        else if( piilotetut_.contains(numero))
            tili->asetaTila(Tili::TILI_PIILOSSA);
        else if( naytettavat_.contains(numero))
            tili->asetaTila(Tili::TILI_KAYTOSSA);
        else {
            QVariantList muodot = tili->arvo("muodot").toList();
            if( laajuus >= tili->laajuus() && ( muodot.isEmpty() || muodot.contains(muoto) ))
                tili->asetaTila(Tili::TILI_KAYTOSSA);
            else
                tili->asetaTila(Tili::TILI_PIILOSSA);
        }


        // Asetetaan kaikki otsikkotasot käyttöön
        if( tili->tila() != Tili::TILI_PIILOSSA) {
            Tili *otsikko = tili->tamanOtsikko();
            while( otsikko ) {
                if( otsikko->tila() == Tili::TILI_KAYTOSSA)
                    break;
                otsikko->asetaTila(Tili::TILI_KAYTOSSA);

                otsikko = otsikko->tamanOtsikko();

            }
        }

    }
    emit dataChanged( index(0,0), index(rowCount()-1,0), QVector<int>() << TilaRooli );
}


// === 缺失实现 1: 本地化名称 ===
QString TiliModel::localizedNameFor(const Tili* tili) const
{
    // HUOM: tämä käytti aiemmin QLocale().name():ia (prosessin/käyttöjärjestelmän
    // oletuslokaali) kielen valintaan -- täysin irrallaan Kielet::instanssi()
    // ->nykyinen():stä, jota "科目表语言"-valitsin (tilikarttaKieli) ja koko
    // sisältökielen vaihtologiikka oikeasti ohjaa. Siksi kielen vaihtaminen ei
    // vaikuttanut tähän ollenkaan. Käytetään samaa lähdettä kuin tiedoston
    // yläosan vapaa funktio localizedNameFor(const Tili*).
    return ::localizedNameFor(tili);
}

// === 缺失实现 2: 语言变化时刷新视图 ===
void TiliModel::onLanguageChanged(const QString& /*lang*/)
{
    if (rowCount() <= 0) return;

    const QModelIndex first = index(0, 0);
    const QModelIndex last  = index(rowCount() - 1, columnCount({}) - 1);

    // 触发名称相关的 role 及显示文本刷新
    emit dataChanged(first, last,
                     { Qt::DisplayRole, TiliModel::NimiRooli, TiliModel::NroNimiRooli });
}
