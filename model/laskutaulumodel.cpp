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
#include <QSet>
#include "laskutaulumodel.h"

#include "db/kirjanpito.h"
#include "laskutus/ryhmalasku/toimitustapadelegaatti.h"
#include "db/yhteysmodel.h"

#include "model/tosite.h"
#include "model/lasku.h"
#include "db/tositetyyppimodel.h"
#include "raportti/selitesiivous.h"
#include "kieli/kielet.h"

#include "maksatus/maksatusitem.h"
#include "maksatus/maksutmodel.h"

LaskuTauluModel::LaskuTauluModel(QObject *parent)
    : QAbstractTableModel(parent)
{
    connect( kp(), &Kirjanpito::kirjanpitoaMuokattu, this, &LaskuTauluModel::paivitaNakyma);
}

QVariant LaskuTauluModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if( role == Qt::TextAlignmentRole)
        return QVariant( Qt::AlignCenter);
    else if( role == Qt::DisplayRole && orientation == Qt::Horizontal)
    {
        switch (section) {
        case NUMERO: return tr("Numero");
        case PVM: return tr("Laskun pvm");
        case ERAPVM: return tr("Eräpvm");
        case SUMMA: return tr("Summa");
        case LAHETYSTAPA: return tr("Lähetystapa");
        case MAKSAMATTA: return tr("Maksamatta");
        case ASIAKASTOIMITTAJA:
            if( ostoja_)
                return tr("Toimittaja");
            return tr("Asiakas");
        case OTSIKKO:
            return tr("Selite");
        }
    }
    return QVariant();
}

int LaskuTauluModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return lista_.count();
}

int LaskuTauluModel::columnCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return 8;
}

namespace {
// Pilven merkintä "älä yritä pankkitäsmäytystä"
bool onkoSM1(const QVariantMap& map)
{
    return map.value("specialMarker1").toString().trimmed().compare(QStringLiteral("SM1"), Qt::CaseInsensitive) == 0;
}
}

QString LaskuTauluModel::sarakeVihje(const QVariantMap &map, int sarake) const
{
    if( sarake == OTSIKKO && onkoSM1(map) )
        return tr("Tälle laskulle ei tehdä pankkitäsmäytystä");
    if( sarake == ERAPVM && !map.value("maksettuMerkitty").toString().isEmpty()
        && map.value("avoin").toDouble() > 1e-5 )
        return tr("Merkitty maksetuksi %1, maksu ei vielä tiliotteella")
                .arg(map.value("maksettuMerkitty").toDate().toString("d.M.yyyy"));
    if( (sarake == SUMMA || sarake == ASIAKASTOIMITTAJA) && map.contains("maksutili") ) {
        // Käteinen / henkilön maksama: millä tilillä maksu on
        const QVariant nimiArvo = map.value("maksutilinimi");
        QString nimi;
        if( nimiArvo.typeId() == QMetaType::QVariantMap ) {
            const QVariantMap kielet = nimiArvo.toMap();
            const QString kieli = Kielet::instanssi() ? Kielet::instanssi()->uiKieli() : QString();
            nimi = kielet.value(kieli).toString();
            if( nimi.isEmpty() ) nimi = kielet.value(kieli.left(2)).toString();
            if( nimi.isEmpty() ) nimi = kielet.value(QStringLiteral("fi")).toString();
        } else {
            nimi = nimiArvo.toString();
        }
        return tr("Maksettu tililtä %1 %2").arg(map.value("maksutili").toString(), nimi).trimmed();
    }
    if( sarake == MAKSAMATTA && map.contains("maksutila")) {
        const QString& tilaStr = map.value("maksutila").toString();
        return MaksutModel::tilaTeksti( MaksatusItem::strToTila(tilaStr) );
    }
    return QString();
}

QVariant LaskuTauluModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= lista_.count())
        return QVariant();

    QVariantMap map = lista_.at(index.row()).toMap();

    switch (role) {
        case Qt::DisplayRole:
        case Qt::EditRole:
        {
            switch (index.column())
            {
            case NUMERO:
                // Ostolaskun oma (toimittajan) laskunumero, kun pilvi sen tietää
                if( !map.value("laskunumero").toString().isEmpty())
                    return map.value("laskunumero");
                if( !map.value("numero").toString().isEmpty()) {
                    if( role == Qt::EditRole)
                        return QString(" %1").arg(map.value("numero").toString(), 20, '0');
                    return map.value("numero").toDouble() > 1e-5 ? QString::number(map.value("numero").toDouble(),'f',0) : map.value("numero");
                } else if(!map.value("viite").toString().isEmpty())
                    return map.value("viite");
                else if(map.value("tunniste").toInt()){
                    return kp()->tositeTunnus(map.value("tunniste").toInt(),
                                              map.value("tositepvm").toDate(),
                                              map.value("sarja").toString(),
                                              false);
                } else {
                    return QVariant();
                }
            case PVM:
                return map.value("pvm").toDate();
            case ERAPVM:
                return map.value("erapvm").toDate();
            case SUMMA:
                if( role == Qt::DisplayRole)
                {
                    return Euro::fromVariant(map.value("summa")).display(false);
                }
                else
                {
                    return Euro::fromVariant(map.value("summa")).cents();;
                }
            case MAKSAMATTA:
                if( role == Qt::DisplayRole)
                {
                   Euro avoin = Euro::fromVariant(map.value("avoin"));
                   return avoin.display(false);
                }
                else {
                   Euro avoin = Euro::fromVariant(map.value("avoin"));
                   return avoin.cents();
                }
            case LAHETYSTAPA:
            {
                return ToimitustapaDelegaatti::toimitustapa(map.value("laskutapa").toInt());
            }
            case ASIAKASTOIMITTAJA: {
                const QString nimi = ostoja_ ? map.value("toimittaja").toString() : map.value("asiakas").toString();
                // Ilman kumppania: pilven rivitekstistä poimima nimi
                return nimi.isEmpty() ? map.value("kumppaninimi").toString() : nimi;
            }
            case OTSIKKO:
            {
                QString kumppani = ostoja_ ? map.value("toimittaja").toString() : map.value("asiakas").toString();
                // Tuonnin tekniset merkinnät (PASS|..., tarkistustulokset,
                // ABK_DUPMETA) pois näytöstä, kuten raporteissa
                const QString kieli = Kielet::instanssi() ? Kielet::instanssi()->uiKieli() : QString();
                // Täsmäytyksen ohitusmerkintä (SM1) näytetään kuvakkeena ja
                // työkaluvihjeenä, ei selitteen perässä (se syrjäytti oikean selitteen)
                QString selite = siivoaSelite(map.value("selite").toString(), kumppani,
                                              QString(), kieli);
                if( kumppani == selite)
                    return QVariant();
                return katkaiseNayttoon(selite);
            }
            default:
                return QVariant();
            }
        }
    case Qt::TextAlignmentRole:
            if( index.column() == SUMMA || index.column() == MAKSAMATTA )
                return QVariant( Qt::AlignRight | Qt::AlignVCenter);
        return QVariant();
    case Qt::ForegroundRole:
            if( index.column() == ERAPVM )
                // Marked paid by the user (payment not yet on a bank statement):
                // not overdue, same rule as the Overdue tab's filter
                if( kp()->paivamaara().daysTo( map.value("erapvm").toDate() ) < 0 && map.value("avoin").toDouble() > 1e-5
                    && map.value("maksettuMerkitty").toString().isEmpty() ) {
                    const int tila = map.value("tila").toInt();
                    if( (tila == Tosite::LAHETETAAN || tila == Tosite::LAHETYSVIRHE) && QPalette().base().color().lightness() < 128 ) {
                        return QPalette().brightText().color();
                    }
                    // Oranssilla varoitusrivillä kirkas punainen ei erotu: tumma
                    // punainen vaaleassa teemassa, vaalea punainen tummassa
                    if( !map.value("warningCode").toString().isEmpty() && !(tila == Tosite::LAHETETAAN || tila == Tosite::LAHETYSVIRHE) )
                        return QBrush( QPalette().base().color().lightness() > 128 ? QColor(153, 27, 27) : QColor(254, 202, 202) );
                    return QBrush(QColor(Qt::red));
                }
            return QVariant();
    case AvoinnaRooli:
        return map.value("avoin");
    case EraIdRooli:
        return map.value("eraid");
    case LaskuPvmRooli:
        return map.value("pvm");
    case AsiakasToimittajaNimiRooli:
        return ostoja_ ? map.value("toimittaja") : map.value("asiakas");
    case TiliRooli:
        return map.value("tili");
    case ViiteRooli :
        return map.value("viite");
    case AsiakasToimittajaIdRooli:
        return ostoja_ ? map.value("toimittajaid") : map.value("asiakasid");
    case KumppaniMapRooli: {
        QVariantMap kumppani;
        kumppani.insert("id", ostoja_ ? map.value("toimittajaid") : map.value("asiakasid"));
        kumppani.insert("nimi", ostoja_ ? map.value("toimittaja") : map.value("asiakas"));
        return kumppani;
    }
    case TositeIdRooli:
        return map.value("tosite");
    case TyyppiRooli:
        return map.value("tyyppi");
    case TunnisteRooli:
        return map.value("tunniste");
    case SarjaRooli:
        return map.value("sarja");
    case EraMapRooli: {
            QVariantMap era;
            era.insert("id", map.value("eraid"));
            era.insert("pvm", map.value("pvm"));
            era.insert("tunniste", map.value("tunniste"));
            era.insert("sarja", map.value("sarja"));
            era.insert("saldo", map.value("avoin"));
            era.insert("tositetyyppi", map.value("tyyppi"));
            return era;
        }
    case NumeroRooli:
        return map.value("numero");
    case Qt::DecorationRole: {
        if( index.column() == NUMERO) {
                int tila = map.value("tila").toInt();
                if( tila == Tosite::LAHETETAAN)
                    return QIcon(":/pic/lucide/mail.svg");
                else if(tila == Tosite::LAHETYSVIRHE)
                    return QIcon(":/pic/lucide/mail-x-red.svg");
                else if(tila == Tosite::TOIMITETTULASKU)
                    return QIcon(":/pic/lucide/mail-check-green.svg");
                else if( tila == Tosite::AVATTULASKU)
                    return QIcon(":/pic/lucide/mail-open.svg");

                switch (map.value("tyyppi").toInt()) {
                case TositeTyyppi::MYYNTILASKU:                    
                    if( map.value("maksutapa").toInt() == Lasku::KATEINEN )
                        return QIcon(":/pic/lucide/coins.svg");
                    else if( map.value("maksutapa").toInt() == Lasku::KORTTIMAKSU )
                        return QIcon(":/pic/lucide/credit-card.svg");
                    else if( map.value("maksutapa").toInt() == Lasku::ENNAKKOLASKU)
                        return QIcon(":/pic/lucide/receipt-text.svg");
                    else if( map.value("maksutapa").toInt() == Lasku::SUORITEPERUSTE)
                        return QIcon(":/pic/lucide/circle-check-big.svg");
                    else if( map.value("maksutapa").toInt() == Lasku::KUUKAUSITTAINEN)
                        return QIcon(":/pic/lucide/moon.svg");
                    else if( map.value("valvonta").toInt() == Lasku::ASIAKAS)
                        return QIcon(":/pic/lucide/user.svg");
                    else if( map.value("valvonta").toInt() == Lasku::VAKIOVIITE)
                        return QIcon(":/pic/lucide/barcode.svg");
                    else if( map.value("valvonta").toInt() == Lasku::HUONEISTO)
                        return QIcon(":/pic/lucide/building-2.svg");
                    else if(map.value("valvonta").toInt() == Lasku::VALVOMATON)
                        return QIcon(":/pic/lucide/circle-off-lightgray.svg");
                    return QIcon(":/pic/lucide/receipt.svg");
                case TositeTyyppi::HYVITYSLASKU:
                    return QIcon(":/pic/lucide/trash-2-red.svg");
                case TositeTyyppi::MAKSUMUISTUTUS:
                    return QIcon(":/pic/lucide/mail-x-red.svg");
                }
                return kp()->tositeTyypit()->kuvake(map.value("tyyppi").toInt());

            } else if( index.column() == LAHETYSTAPA) {
                return ToimitustapaDelegaatti::icon(map.value("laskutapa").toInt());
            } else if( index.column() == ERAPVM) {
                if( map.value("tila").toInt() == Tosite::MUISTUTETTU)
                    return QIcon(":/pic/lucide/mail-x-red.svg");
                else
                    return QIcon(":/pic/tyhja.png");
            } else if( index.column() == PVM) {
                if( map.value("toistopvm").isNull())
                    return QIcon(":/pic/tyhja.png");
                else
                    return QIcon(":/pic/lucide/refresh-cw.svg");
            } else if( index.column() == MAKSAMATTA && map.contains("maksutila")) {
                const QString& tilaStr = map.value("maksutila").toString();
                return MaksutModel::tilaIcon( MaksatusItem::strToTila(tilaStr) );
            } else if( index.column() == OTSIKKO && onkoSM1(map) ) {
                return QIcon(":/pic/lucide/info-lightgray.svg");
            }
        }
        return QVariant();
    case Qt::ToolTipRole: {
        // Pilven rivivaroitus (esim. sm1_open_item) koko rivillä, käännetty teksti;
        // sarakkeen oma vihje (SM1, maksettu-merkintä, maksun tila) säilyy perässä
        QString varoitus;
        if( !map.value("warningCode").toString().isEmpty() ) {
            varoitus = map.value("warningText").toString();
            if( varoitus.isEmpty() )
                varoitus = Kielet::jarjestelmaIlmoitus(map.value("warningCode").toString());
        }
        const QString oma = sarakeVihje(map, index.column());
        if( !varoitus.isEmpty() )
            return oma.isEmpty() ? varoitus : varoitus + QStringLiteral("\n\n") + oma;
        return oma.isEmpty() ? QVariant() : QVariant(oma);
    }
    case EraPvmRooli:
        return map.value("erapvm").toDate();
    case LaskutustapaRooli:
        return map.value("laskutapa");
    case SeliteRooli:
        return map.value("selite");
    case TilaRooli:
        return ostoja_ ? Tosite::KIRJANPIDOSSA : map.value("tila");
    case SummaRooli:
        return map.value("summa");
    case OtsikkoRooli:
        return map.value("otsikko");
    case OstoLaskutTieto:
        return ostoja_;
    case MaksutapaRooli:
        return map.value("maksutapa").toInt();
    case MapRooli:
        return map;
    case Qt::BackgroundRole:
    {
        const int tila = map.value("tila").toInt();
        if( tila == Tosite::LAHETETAAN || tila == Tosite::LAHETYSVIRHE ) {
            const bool alternateColor = index.row() % 2 == 1;
            if( QPalette().base().color().lightness() > 128) {
                return alternateColor ? QBrush(QColor(255, 200, 77)) : QBrush(QColor(255,209,102));
            } else {
                return alternateColor ? QBrush(QColor(204, 41, 0)) : QBrush(QColor(255,51,0));
            }

        }
        // Pilven rivivaroitus: oranssi tausta, myös tummassa teemassa luettava
        if( !map.value("warningCode").toString().isEmpty() ) {
            const bool vaalea = QPalette().base().color().lightness() > 128;
            const bool alternateColor = index.row() % 2 == 1;
            if( vaalea )
                return alternateColor ? QBrush(QColor(254, 215, 170)) : QBrush(QColor(255, 228, 196));
            return alternateColor ? QBrush(QColor(124, 45, 18)) : QBrush(QColor(154, 52, 18));
        }
        return QVariant();
    }
    default:
        return QVariant();
    }
}

void LaskuTauluModel::lataaAvoimetMaksettavat(bool ostoja)
{
    paivita(ostoja, MAKSETTAVAT );
}

void LaskuTauluModel::paivita(bool ostoja, int valinta, QDate mista, QDate mihin)
{
    ostoja_ = ostoja;
    valinta_ = valinta;
    mista_ = mista;
    mihin_ = mihin;
    paivitaNakyma();
}

void LaskuTauluModel::paivitaNakyma()
{
    if( !kp()->yhteysModel() || !kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_SELAUS | YhteysModel::TOSITE_LUONNOS | YhteysModel::TOSITE_MUOKKAUS))
        return;


    KpKysely *kysely = nullptr;

    if( ostoja_ )
        kysely = kpk("/ostolaskut");
    else
        kysely = kpk("/myyntilaskut");

    if( mista_.isValid())
        kysely->lisaaAttribuutti("alkupvm", mista_);

    if( mihin_.isValid())
        kysely->lisaaAttribuutti("loppupvm", mihin_);

    if( valinta_ == AVOIMET)
        kysely->lisaaAttribuutti("avoin",QString());
    else if(valinta_ == MAKSETTAVAT)
        kysely->lisaaAttribuutti("avoin","maksut");
    else if( valinta_ == ERAANTYNEET) {
        kysely->lisaaAttribuutti("eraantynyt");
        kysely->lisaaAttribuutti("eraloppupvm", kp()->paivamaara() );
    }
    else if( valinta_ == LUONNOS)
        kysely->lisaaAttribuutti("luonnos");
    else if( valinta_ == KATEINEN_HENKILO)
        // Käteisellä tai henkilön omilla rahoilla maksetut kulut/kuitit (pilvi valitsee)
        kysely->lisaaAttribuutti("maksutapa", QStringLiteral("kateinen_tai_henkilo"));
    else if( valinta_ == KATEINEN_KORTTI)
        // Käteis- ja korttimyynti (SM1, ei pankkitäsmäytystä); pilvi valitsee
        kysely->lisaaAttribuutti("maksutapa", QStringLiteral("kateinen_tai_kortti"));
    else if( valinta_ == LAHETETTAVA)
        kysely->lisaaAttribuutti("lahetettava");

    // Vain viimeisin pyyntö kelpaa: hidas vastaus edelliseltä välilehdeltä ei saa korvata listaa
    const int pyynto = ++pyynto_;
    connect( kysely, &KpKysely::vastaus, this, [this, pyynto](QVariant* var) {
        if( pyynto == pyynto_ ) tietoSaapuu(var);
    });
    connect( kysely, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
        qWarning() << "LaskuTauluModel: laskujen haku epäonnistui" << koodi << selitys;
    });
    kysely->kysy();
}

void LaskuTauluModel::tietoSaapuu(QVariant *var)
{
    beginResetModel();
    lista_ = var->toList();
    if( valinta_ == KATEINEN_HENKILO || valinta_ == KATEINEN_KORTTI ) {
        // Sama asiakirja vain kerran (pilvi palauttaa jo yhden rivin asiakirjaa
        // kohden). Tuotu tosite voi sisältää useita asiakirjoja: avain siis
        // tosite + erä + asiakirja + laskunumero, ei pelkkä tosite.
        QSet<QString> nahdyt;
        QVariantList yksi;
        for( const QVariant& v : std::as_const(lista_) ) {
            const QVariantMap m = v.toMap();
            const int id = m.value("tosite").toInt();
            if( id ) {
                const QString avain = QStringList{ QString::number(id),
                        m.value("eraid").toString(), m.value("abkDoc").toString(),
                        m.value("abkVoucher").toString(), m.value("laskunumero").toString() }
                        .join(QChar(0x1f));
                if( nahdyt.contains(avain) ) continue;
                nahdyt.insert(avain);
            }
            yksi.append(v);
        }
        lista_ = yksi;
    }
    endResetModel();
}
