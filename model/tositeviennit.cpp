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
#include "tositeviennit.h"
#include "kieli/kielet.h"
#include <QSettings>
#include <QRegularExpression>

#include <QDate>
#include "db/tili.h"
#include "db/tositetyyppimodel.h"
#include "db/verotyyppimodel.h"
#include "db/kirjanpito.h"
#include "tosite.h"
#include "alv/alvilmoitustenmodel.h"

#include <QDebug>
#include <QBrush>
#include <QPalette>
#include <utility>

namespace {
// Väliaikainen kytkin: "puuttuva täsmäytys" -varoitusta ei vielä näytetä,
// koska pilven matchCode/specialMarker1-tiedot eivät vielä ole täydentyneet
// vanhoille tuoduille tositteille (ks. keskustelu täsmäytys-agentin kanssa).
// Käännä trueksi kun pilven täydennys on tehty.
bool naytaTasmaysVaroitukset() {
    return false;
}
}

TositeViennit::TositeViennit(QObject *parent)
    : QAbstractTableModel(parent)
{
    // tasmaysAjettu()-välimuisti tyhjäksi aina kun rivit muuttuvat
    auto nollaa = [this] { tasmaysAjettuMuisti_ = -1; ryhmaTilaMuisti_.clear(); };
    connect(this, &QAbstractItemModel::modelReset, this, nollaa);
    connect(this, &QAbstractItemModel::dataChanged, this, nollaa);
    connect(this, &QAbstractItemModel::rowsInserted, this, nollaa);
    connect(this, &QAbstractItemModel::rowsRemoved, this, nollaa);
}

QVariant TositeViennit::headerData(int section, Qt::Orientation orientation, int role) const
{
    if( role == Qt::TextAlignmentRole)
        return QVariant( Qt::AlignCenter | Qt::AlignVCenter);
    else if( role != Qt::DisplayRole )
        return QVariant();
    else if( orientation == Qt::Horizontal)
    {
        switch (section)
        {
            case PVM:
                return tr("Pvm");
            case TILI:
                return tr("Tili");
            case DEBET :
                return tr("Debet");
            case KREDIT:
                return tr("Kredit");
            case KOHDENNUS :
                return tr("Kohdennus");
            case ALV:
                return tr("Alv");
            case KUMPPANI:
                return tr("Asiakas/Toimittaja");
            case SELITE:
                return tr("Selite");
            case TASMAYS:
                return tr("Täsmäytys");
            case MATCHREASON:
                return tr("Syy");
            case LUOKKA:
                return tr("Tositteen laji");
            case TUOTTEET: {
                const QString valinta = tuoteNayttoKieli();
                if( valinta == QLatin1String("orig") )
                    return tr("Tuotteet") + QStringLiteral(" (") + tr("Alkuperäinen") + QStringLiteral(")");
                if( !valinta.isEmpty() )
                    return tr("Tuotteet") + QStringLiteral(" (") + valinta.toUpper() + QStringLiteral(")");
                return tr("Tuotteet");
            }
        }
    }
    return QVariant( section + 1);
}


int TositeViennit::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return viennit_.count();
}

int TositeViennit::columnCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return LUOKKA + 1;
}

QVariant TositeViennit::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return QVariant();

    TositeVienti rivi = vienti(index.row());

    switch (role) {
    case Qt::DisplayRole :
        switch ( index.column()) {
        case PVM:
            return rivi.value("pvm").toDate();
        case TILI:
        {
            Tili *tili = kp()->tilit()->tili( rivi.value("tili").toInt() );
            if( tili )
                return QString("%1 %2").arg(tili->numero()).arg(tili->nimi());
            return QVariant();
        }
        case DEBET:
        {
            double debet = rivi.value("debet").toDouble();
             if( debet > 1e-5 )
                return QVariant( QString("%L1 €").arg(debet,0,'f',2));
             return QVariant();
        }
        case KREDIT:
        {
            double kredit = rivi.value("kredit").toDouble();
            if( kredit > 1e-5)
                return QVariant( QString("%L1 €").arg(kredit,0,'f',2));
             return QVariant();
        }
        case ALV:
        {
            int alvkoodi = rivi.value("alvkoodi").toInt();
            if( alvkoodi == AlvKoodi::EIALV )
                return QVariant();
            else
            {
                if( alvkoodi == AlvKoodi::MAKSETTAVAALV)
                    return tr("VERO");
                else if(kp()->alvTyypit()->nollaTyyppi(alvkoodi) )
                    return QString();
                else
                    return QString("%L1 %").arg( rivi.alvProsentti(), 0, 'f', 1);
            }
        }
        case KUMPPANI:
            return rivi.value("kumppani").toMap().value("nimi").toString();
        case SELITE:
            return rivi.value("selite");
        case TASMAYS:
            return abkTilaTeksti(abkTila(rivi));
        case MATCHREASON: {
            const QString lyhyt = tasmaysSyyLyhyt(rivi.value("matchReason").toString());
            if( !lyhyt.isEmpty() ) return QVariant(lyhyt);
            if( !rivi.value("matchCode").toString().isEmpty() ) return QVariant(tr("Käsin"));
            return QVariant();
        }
        case LUOKKA: {
            QString kind = rivi.value("abkKind").toString();
            if( kind.isEmpty() && rivi.value("abkDoc").toString().startsWith(QLatin1String("BANK-IMPORT-")))
                kind = QStringLiteral("bank");
            if( role == Qt::EditRole)
                return kind + QLatin1Char('|') + rivi.value("abkRoute").toString();
            return luokkaTeksti(kind, rivi.value("abkRoute").toString());
        }
        case TUOTTEET: {
            QStringList kaannos, alkup;
            tuotteet(rivi, &kaannos, &alkup);
            return kaannos.join(QStringLiteral(", "));
        }
        case KOHDENNUS:
            QString txt;
            int kohdennus = rivi.value("kohdennus").toInt();
            if( kohdennus )
                txt.append( kp()->kohdennukset()->kohdennus(kohdennus).nimi() + " " );
            QVariantList merkkaukset = rivi.value("merkkaukset").toList();
            for( const auto& merkkaus : std::as_const( merkkaukset ))
                txt.append( kp()->kohdennukset()->kohdennus( merkkaus.toInt() ).nimi() + " " );
            if( rivi.eraId() == -1 || (rivi.eraId() == rivi.id() && rivi.eraId() > 0))
                txt.append(tr("Uusi erä"));
            else if( rivi.value("era").toMap().contains("tunniste")  )
            {
                if( rivi.value("era").toMap().value("tunniste") != rivi.value("tosite").toMap().value("tunniste") ||
                    rivi.value("era").toMap().value("pvm") != rivi.value("tosite").toMap().value("pvm")) {
                    txt.append( kp()->tositeTunnus( rivi.value("era").toMap().value("tunniste").toInt(),
                                                    rivi.value("era").toMap().value("pvm").toDate(),
                                                    rivi.value("era").toMap().value("sarja").toString()) );
                }
            } else if( rivi.era().contains("huoneisto")) {
                txt.append( rivi.era().value("huoneisto").toMap().value("nimi").toString());
            } else if( rivi.era().contains("asiakas")) {
                txt.append( rivi.era().value("asiakas").toMap().value("nimi").toString());
            } else if( rivi.eraId() == 0) {
                Tili *tili = kp()->tilit()->tili( rivi.value("tili").toInt() );
                if( tili && tili->eritellaankoTase())
                    return tr("Ei tase-erää");
            }

            return txt;

        }
        break;
    case Qt::EditRole :
        switch ( index.column())
        {
        case PVM:
            return rivi.value("pvm").toDate();
        case TILI:
            return rivi.value("tili").toInt();
        case DEBET:
            return rivi.value("debet").toDouble();
        case KREDIT:
            return rivi.value("kredit").toDouble();
        case KOHDENNUS:
            return rivi.kohdennus();
        case SELITE:
            return rivi.selite();
        case KUMPPANI:
            return rivi.kumppaniMap();
        case MATCHREASON:
            return tasmaysSyyTeksti(rivi);
        }
        break;
    case Qt::TextAlignmentRole:
        if( index.column()==KREDIT || index.column() == DEBET || index.column() == ALV)
            return QVariant(Qt::AlignRight | Qt::AlignVCenter);
        else if( index.column() == TASMAYS )
            return QVariant( Qt::AlignCenter | Qt::AlignVCenter);
        else
            return QVariant( Qt::AlignLeft | Qt::AlignVCenter);

    case Qt::DecorationRole:
        if( index.column() == ALV )
        {
            return kp()->alvTyypit()->kuvakeKoodilla( rivi.data(TositeVienti::ALVKOODI).toInt() );
        } else if( index.column() == KOHDENNUS ) {
            if( rivi.value("era").toMap().contains("huoneisto"))
                return QIcon(":/pic/lucide/building-2.svg");
            if( rivi.value("era").toMap().contains("asiakas"))
                return QIcon(":/pic/lucide/user.svg");
            if( rivi.contains("era") && rivi.value("era").toMap().value("saldo") == 0 )
                return QIcon(":/pic/lucide/check-green.svg");
            Kohdennus kohdennus = kp()->kohdennukset()->kohdennus( rivi.value("kohdennus").toInt() );
            Tili *tili = kp()->tilit()->tili( rivi.value("tili").toInt() );
            if(kohdennus.tyyppi())
                return kp()->kohdennukset()->kohdennus( rivi.value("kohdennus").toInt()).tyyppiKuvake();
            else if( rivi.contains("era"))
                return kp()->tositeTyypit()->kuvake( rivi.value("era").toMap().value("tositetyyppi").toInt() );
            else if( tili && tili->eritellaankoTase()) {
                return QIcon(":/pic/lucide/circle-alert-amber.svg");
            } else if( rivi.eraId() == -1 || (rivi.eraId() == rivi.id() && rivi.eraId() > 0)) {
                return QIcon(":/pic/lucide/plus.svg");
            } else {
                return QIcon(":/pic/tyhja.png");
            }
        } else if( index.column() == PVM)
        {
            // Väärät päivät
            QDate pvm = rivi.pvm();
            if( rivi.id() && pvm <= kp()->tilitpaatetty())
                return QIcon(":/pic/lucide/lock-gray.svg");
            else if( !pvm.isValid() || pvm <= kp()->tilitpaatetty() || pvm > kp()->tilikaudet()->kirjanpitoLoppuu() )
                return QIcon(":/pic/lucide/triangle-alert-amber.svg");
            else if( kp()->alvIlmoitukset()->onkoIlmoitettu(pvm) && rivi.alvkoodi() )
                return QIcon(":/pic/vero.png");
            // Tase-erä (vastaavaa / vastattavaa): musta tilikirja-kuvake erottaa
            // tase-rivit tuloslaskelman riveistä
            const Tili* taseTili = kp()->tilit()->tili( rivi.tili() );
            if( taseTili && taseTili->onko(TiliLaji::TASE) ) {
                const bool vaalea = QPalette().base().color().lightness() > 128;
                return QIcon( vaalea ? ":/pic/lucide/book-black.svg" : ":/pic/lucide/book-light.svg" );
            }
        } else if( index.column() == ALV && rivi.value("ehdotus").toMap().value("needs_review").toBool() ) {
            // Palvelin ei pystynyt päättelemään alv-käsittelyä varmasti
            return QIcon(":/pic/lucide/circle-alert-amber.svg");
        } else if( index.column() == TILI && rivi.value("ehdotus").toMap().value("lahde").toString() == "ai" ) {
            // Tekoälyn ehdottama tili: tarkistettava
            return QIcon(":/pic/lucide/circle-alert-amber.svg");
        } else if( index.column() == TASMAYS ) {
            // Pilven täsmäytysmoottorin löytämä osuma (Tosite/Vienti.json.matchCode) --
            // pelkkä viite, ei automaattista täsmäytyslogiikkaa asiakasohjelmassa.
            // "SM1" -- pilvi on merkinnyt rivin sellaiseksi, ettei sille edes yritetä
            // hakea täsmäytystä (esim. käteisostot, sisäiset siirrot).
            const QString tila = tasmaysTila(rivi);
            if( tila != QLatin1String("none"))
                return tasmaysKuvake(tila);
            // Alv-rivi saa saman tilan kuin tositeryhmän (票据) muut rivit:
            // täsmätään koko ryhmä kerralla. Jos ryhmän muut rivit ovat SM1,
            // myös alv-rivi näytetään "ei täsmäytetä".
            if( onkoAlvRivi(rivi) && !ryhmaTasmatty(rivi) && ryhmaTila(rivi).kaikkiSm1 )
                return tasmaysKuvake(QStringLiteral("skipped"));
            if( ryhmaTasmatty(rivi) )
                return tasmaysKuvake(QStringLiteral("matched"));
            // Rivi, jolla on rahaa mutta jolle ei ole löytynyt täsmäytystä --
            // sama sääntö riippumatta siitä onko rivi tiliotteelta vai laskulta,
            // käyttäjän on helppo nähdä omalla sarakkeellaan, mistä puuttuu tosite.
            // HUOM: toistaiseksi pois päältä (naytaTasmaysVaroitukset()), koska
            // pilven puolella matchCode/specialMarker1 ei vielä täyty vanhoille
            // tuoduille tositteille -- kaikki rivit näyttäisivät virheellisesti
            // puuttuvalta täsmäytykseltä. Otetaan käyttöön kun pilvi on valmis.
            else if( riviTasmaamaton(rivi))
                return tasmaysKuvake(QStringLiteral("unmatched"));
        }
        break;
    case Qt::ToolTipRole:
        if( index.column() == DEBET && rivi.debetSnt() )
            return Euro::fromCents(rivi.debetSnt()).display();
        if( index.column() == KREDIT && rivi.kreditSnt() )
            return Euro::fromCents(rivi.kreditSnt()).display();
        if( index.column() == TUOTTEET ) {
            QStringList kaannos, alkup;
            tuotteet(rivi, &kaannos, &alkup);
            if( !kaannos.isEmpty() )
                return kaannos.join(QLatin1Char('\n'));
            break;
        }
        if( index.column() == TASMAYS ) {
            const QString merkinta = abkTilaVihje(rivi);
            const QString koodit = rivi.value("matchCode").toString();
            if( !merkinta.isEmpty())
                return koodit.isEmpty() ? merkinta : merkinta + QStringLiteral("\n\n") + koodit.split(" || ").join("\n");
            if( koodit.isEmpty()) {
                if( rivi.value("specialMarker1").toString().trimmed().compare(QStringLiteral("SM1"), Qt::CaseInsensitive) == 0)
                    return tr("Tälle riville ei tehdä pankkitäsmäytystä");
                if( riviTasmaamaton(rivi))
                    return tr("Tälle riville ei ole löytynyt täsmäävää tiliotetapahtumaa");
                break;
            }
            const QStringList koodiLista = koodit.split(" || ");
            const QStringList syyLista = tasmaysSyyTeksti(rivi).split(" || ");
            QStringList rivit;
            for(int i=0; i < koodiLista.count(); i++) {
                QString rivi_ = koodiLista.at(i);
                if( i < syyLista.count() && !syyLista.at(i).isEmpty())
                    rivi_.append(" — " + syyLista.at(i));
                rivit.append(rivi_);
            }
            return rivit.join("\n");
        } else if( index.column() == MATCHREASON ) {
            const QString syy = tasmaysSyyTeksti(rivi);
            if( !syy.isEmpty() )
                return syy.split(QStringLiteral(" || ")).join(QStringLiteral("\n"));
            break;
        } else if( index.column() == TILI && rivi.tili() ) {
            // Tilin nimi ja mahdollinen pilven tiliöintiehdotuksen peruste
            QString teksti = kp()->tilit()->tiliNumerolla(rivi.tili()).nimiNumero();
            const QVariantMap ehdotus = rivi.value("ehdotus").toMap();
            if( !ehdotus.isEmpty()) {
                const QString lahde = ehdotus.value("lahde").toString();
                const QString peruste = ehdotus.value("peruste").toString();
                if( lahde == QLatin1String("fixed") ) {
                    // Kirjanpidon omista asetuksista (esim. ennakkovero): varma, peruste palvelimelta
                    if( !peruste.isEmpty())
                        teksti += "\n" + peruste;
                } else {
                    teksti += "\n" + ( lahde == "ai"
                                       ? tr("Tekoälyn ehdotus – tarkista")
                                       : tr("Ehdotus aiempien kirjausten perusteella") );
                    if( !peruste.isEmpty())
                        teksti += ": " + peruste;
                }
            }
            return teksti;
        } else if( index.column() == ALV && rivi.value("ehdotus").toMap().value("needs_review").toBool() ) {
            const QString syy = rivi.value("ehdotus").toMap().value("review_reason").toString();
            QString teksti = tr("Arvonlisäverokäsittely on tarkistettava");
            if( syy == QLatin1String("eu_seller_no_wording"))
                teksti += "\n" + tr("Myyjä on toisesta EU-maasta, mutta laskulla ei ole käännetyn verovelvollisuuden merkintää.");
            else if( syy == QLatin1String("scenario_country_mismatch"))
                teksti += "\n" + tr("Ehdotettu käsittely ei sovi myyjän maahan.");
            else if( syy == QLatin1String("ai_unknown"))
                teksti += "\n" + tr("Tekoäly ei pystynyt päättelemään käsittelyä.");
            else if( syy == QLatin1String("mixed_vat_categories"))
                teksti += "\n" + tr("Laskulla on useita erilaisia 0 %:n rivejä.");
            else if( syy == QLatin1String("foreign_vat_charged"))
                teksti += "\n" + tr("Ulkomainen myyjä on veloittanut arvonlisäveroa.");
            else if( syy == QLatin1String("goods_rate_check"))
                teksti += "\n" + tr("Tavaroiden yhteisöhankinta: tarkista verokanta (esim. kirjoilla ja elintarvikkeilla alennettu verokanta).");
            else if( !syy.isEmpty() )
                teksti += "\n" + tr("Syykoodi: %1").arg(syy);     // tuntematon: näytetään, ei ohiteta
            return teksti;
        } else if( index.column() == ALV && rivi.alvkoodi() ) {
            QString teksti = kp()->alvTyypit()->yhdistelmaSeliteKoodilla(rivi.alvkoodi());
            if( rivi.alvProsentti() > 1e-5 )
                teksti += QString(", %1 %").arg(rivi.alvProsentti());
            return teksti;
        } else if( index.column() == PVM && rivi.alvkoodi() && rivi.pvm() > kp()->tilitpaatetty() ) {
            // Selitys alv-lukon kuvakkeelle
            const QString ohje = kp()->alvIlmoitukset()->lukitusOhje(rivi.pvm());
            if( !ohje.isEmpty())
                return ohje;
        }
        break;
    case IdRooli:
        return rivi.id();
    case PvmRooli:
        return rivi.pvm();
    case TiliNumeroRooli:
        return rivi.tili();
    case DebetRooli:
        return rivi.debet();
    case KreditRooli:
        return rivi.kredit();
    case AlvKoodiRooli:
        return rivi.alvKoodi();
    case AlvProsenttiRooli:
        return rivi.alvProsentti();
    case KohdennusRooli:
        return rivi.kohdennus();
    case SeliteRooli:
        return rivi.selite();
    case ViiteRooli:
        return rivi.value(QStringLiteral("viite")).toString();
    case EraIdRooli:
        return rivi.eraId();
    case TaseErittelyssaRooli:
    {
        Tili tili = kp()->tilit()->tiliNumerolla( rivi.tili() );
        return tili.eritellaankoTase();
    }
    case TagiIdListaRooli:
        return rivi.data(TositeVienti::MERKKAUKSET);
    case TyyppiRooli:
        return rivi.tyyppi();
    case Qt::BackgroundRole:
        // Täsmäämätön rivi vaaleanpunaisella pohjalla -- vain kun pilven
        // täsmäytys on käsitellyt tämän tositteen (ei vanhoille tositteille)
        // DT / DX samoilla väreillä kuin tositeselauksessa (dtVari / dxVari)
        if( rivi.tili() ) {
            const QString tyyppi = kp()->tilit()->tiliNumerolla(rivi.tili()).tyyppiKoodi();
            if( tyyppi == QLatin1String("DT") ) return QBrush( dtVari() );
            if( tyyppi == QLatin1String("DX") ) return QBrush( dxVari() );
        }
        if( riviTasmaamaton(rivi) ) {
            const bool vaalea = QPalette().base().color().lightness() > 128;
            return QBrush( vaalea ? QColor(255, 226, 232) : QColor(95, 40, 52) );
        }
        break;
    case Qt::ForegroundRole:
        if( index.column() == TASMAYS && !abkTila(rivi).isEmpty())
            return abkTilaVari(abkTila(rivi));
        if( rivi.tyyppi() == TositeVienti::ALVKIRJAUS)
            return QBrush(QColor(Qt::darkGray));

    }

    return QVariant();
}

bool TositeViennit::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if( !muokattavissa())
        return false;

    if (data(index, role) != value) {
        if( role == Qt::EditRole) {

            TositeVienti rivi = vienti(index.row());

            switch (index.column()) {

            case PVM:
                rivi.setPvm( value.toDate() );
                break;
            case TILI:
                {
                    Tili uusitili;
                    if( value.toInt())
                        uusitili = kp()->tilit()->tiliNumerolla( value.toInt());
                    rivi.setTili( uusitili.numero());
                    if( uusitili.eritellaankoTase()) {
                        rivi.setEra(-1);
                        emit dataChanged( index.sibling(index.row(), KOHDENNUS), index.sibling(index.row(), KOHDENNUS) );
                    } else
                        rivi.setEra( 0);
                    if( kp()->onkoAlvVelvollinen(rivi.pvm()) ) {
                        int alvkoodi = uusitili.arvo("alvlaji").toInt();                     
                        if( !alvkoodi || !kp()->alvIlmoitukset()->onkoIlmoitettu(rivi.pvm())) {
                            rivi.setAlvKoodi( alvkoodi );
                            const double alvProsentti = uusitili.alvprosentti();
                            rivi.setAlvProsentti( vakioAlv(alvProsentti, rivi.pvm()) );
                            emit dataChanged( index.sibling(index.row(), ALV), index.sibling(index.row(), ALV) );
                            paivitaAalv(index.row());
                        }
                    }
                    if( uusitili.luku("kohdennus")) {
                        rivi.setKohdennus(uusitili.luku("kohdennus"));
                        emit dataChanged( index.sibling(index.row(), KOHDENNUS), index.sibling(index.row(), KOHDENNUS) );
                    }


                    break;
                }
            case SELITE:
                rivi.setSelite( value.toString());
                viennit_[index.row()] = rivi;
                emit dataChanged(index, index, QVector<int>() << role);
                paivitaAalv(index.row());
                return true;
            case LUOKKA: {
                // Chosen by the user: saved with the voucher, the cloud then
                // overwrites (and locks) the matching classification memory
                const QString arvo = value.toString();
                const int erotin = arvo.indexOf(QLatin1Char('|'));
                const QString kind = (erotin < 0 ? arvo : arvo.left(erotin)).trimmed();
                const QString route = (erotin < 0 ? QString() : arvo.mid(erotin + 1)).trimmed().toUpper();
                // Chosen by the user: no longer automatic. Sent explicitly as false,
                // because the cloud merges row json (a missing key would keep "true")
                rivi.insert("abkKindAuto", false);
                // "By voucher type": empty values (not removed keys: the cloud merges row json)
                if( kind.isEmpty()) { rivi.insert("abkKind", QString()); rivi.insert("abkRoute", QString()); }
                else {
                    rivi.insert("abkKind", kind);
                    if( route.isEmpty()) rivi.remove("abkRoute"); else rivi.insert("abkRoute", route);
                }
                viennit_[index.row()] = rivi;
                emit dataChanged(index, index, QVector<int>() << role);
                return true;
            }
            case DEBET:
                if( value.toDouble() < -1e-5)
                    rivi.setKredit( 0 - value.toDouble());
                else
                    rivi.setDebet( value.toDouble() );
                viennit_[index.row()] = rivi;
                emit dataChanged(index, index.sibling(index.row(), TositeViennit::KREDIT), QVector<int>() << Qt::EditRole);
                paivitaAalv(index.row());
                return true;
            case KREDIT:
                if( value.toDouble() < -1e-5)
                    rivi.setDebet( 0 - value.toDouble());
                else
                    rivi.setKredit( value.toDouble() );
                viennit_[index.row()] = rivi;
                emit dataChanged(index.sibling(index.row(), TositeViennit::DEBET), index, QVector<int>() << Qt::EditRole);
                paivitaAalv(index.row());
                return true;
            case KUMPPANI:
                rivi.setKumppani( value.toMap() );
                paivitaAalv(index.row());
                break;
            case KOHDENNUS:
                rivi.setKohdennus( value.toInt() );
                break;
            case MATCHREASON:
                rivi.insert("matchReason", value.toString());
                viennit_[index.row()] = rivi;
                emit dataChanged(index, index, QVector<int>() << Qt::EditRole << Qt::DisplayRole);
                return true;
            default:
                return false;

            }

            viennit_[index.row()] = rivi;
        } else if( role == TositeViennit::EraMapRooli && index.column() != KUMPPANI) {
            TositeVienti rivi = vienti(index.row());
            rivi.setEra( value.toMap() );
            double avoin = value.toMap().value("avoin").toDouble();
            if( qAbs(avoin) > 1e-5 && qAbs(rivi.debet()) < 1e-5 && qAbs(rivi.kredit()) < 1e-5) {
                Tili* ptili = kp()->tilit()->tili( rivi.tili() );
                if( ptili && ptili->onko(TiliLaji::VASTAAVAA))
                    rivi.setKredit(avoin);
                else if(ptili && ptili->onko(TiliLaji::VASTATTAVAA))
                    rivi.setDebet(avoin);
            }

            viennit_[index.row()] = rivi;
            emit dataChanged(index.sibling(index.row(), TositeViennit::DEBET), index, QVector<int>() << Qt::EditRole);
            return true;
        } else if( role == TositeViennit::AlvKoodiRooli) {
            TositeVienti rivi = vienti(index.row());
            if( kp()->onkoAlvVelvollinen( rivi.pvm() )) {
                rivi.setAlvKoodi( value.toInt());
            } else {
                rivi.setAlvKoodi( AlvKoodi::EIALV );
            }
            viennit_[index.row()] = rivi;
            paivitaAalv(index.row());
            emit dataChanged(index, index, QVector<int>() << Qt::EditRole);
        } else if( role == TositeViennit::AlvProsenttiRooli) {
            TositeVienti rivi = vienti(index.row());
            if( kp()->onkoAlvVelvollinen( rivi.pvm())) {
                rivi.setAlvProsentti( value.toDouble() );
            } else {
                rivi.setAlvKoodi( AlvKoodi::EIALV);
            }
            viennit_[index.row()] = rivi;
            paivitaAalv(index.row());
            emit dataChanged(index, index, QVector<int>() << Qt::EditRole);
        } else if( role == TositeViennit::TagiIdListaRooli) {
            TositeVienti rivi = vienti(index.row());
            rivi.setMerkkaukset(value.toList());
            viennit_[index.row()] = rivi;
            emit dataChanged(index, index, QVector<int>() << Qt::EditRole);
        }
        emit dataChanged(index, index, QVector<int>() << role);
        return true;
    }
    return false;
}

QString TositeViennit::tasmaysSyyTeksti(const QVariantMap &rivi)
{
    const QString teksti = rivi.value("matchReasonText").toString();
    return teksti.isEmpty() ? rivi.value("matchReason").toString() : teksti;
}

QString TositeViennit::tasmaysSyyLyhyt(const QString &matchReason)
{
    if( matchReason.isEmpty() )
        return QString();

    // New backend formats: reference[+overpayment:NNN], scored[:fallback][+overpayment:NNN]
    if( matchReason.startsWith(QLatin1String("reference")) ) {
        QString r = tr("Viite");
        const int op = matchReason.indexOf(QLatin1String("+overpayment:"));
        if( op >= 0 )
            r += QString(" +%L1").arg(matchReason.mid(op + 13).toDouble() / 100.0, 0, 'f', 2);
        return r;
    }
    if( matchReason.startsWith(QLatin1String("scored")) ) {
        QString r = matchReason.startsWith(QLatin1String("scored:fallback")) ? tr("Summa?") : tr("Summa");
        const int op = matchReason.indexOf(QLatin1String("+overpayment:"));
        if( op >= 0 )
            r += QString(" +%L1").arg(matchReason.mid(op + 13).toDouble() / 100.0, 0, 'f', 2);
        return r;
    }

    // Structured backend formats and legacy
    const QString first = matchReason.split(QStringLiteral(" || ")).first().trimmed();
    QStringList keys;
    auto lisaa = [&keys](const QString& k) { if( !keys.contains(k) ) keys << k; };
    if( first.startsWith(QLatin1String("document")) ) {
        lisaa(tr("Tosite"));
        for( const QString& kv : first.mid(first.indexOf(QLatin1Char(':'))+1).split(QLatin1Char(',')) )
            if( kv.startsWith(QLatin1String("partner=")) && kv.size() > 8 )
                lisaa(tr("Vastapuoli"));
    } else if( first.startsWith(QLatin1String("vero_vat")) ) {
        lisaa(tr("Alv"));
    } else if( first.startsWith(QLatin1String("payroll_")) ) {
        lisaa(tr("Palkka"));
    } else if( first.startsWith(QLatin1String("manual_group_link")) ) {
        lisaa(tr("Käsin"));
    } else {
        const QString lower = first.toLower();
        // Legacy translated text: scored:fallback first (before scored)
        static const QStringList fallbackKw = {
            QStringLiteral("smart fuzzy match"), QStringLiteral("älykäs täsmäytys"),
            QStringLiteral("smart matchning"), QStringLiteral("智能模糊匹配"),
            QStringLiteral("умное сопоставление"), QStringLiteral("nutikas sobitus"),
            QStringLiteral("akıllı eşleştirme")
        };
        for( const auto& kw : fallbackKw )
            if( lower.contains(kw) ) { lisaa(tr("Summa?")); break; }

        if( keys.isEmpty() ) {
            // Legacy reference keywords (all languages)
            static const QStringList refKw = {
                QStringLiteral("same reference number"), QStringLiteral("sama viitenumero"),
                QStringLiteral("samma referensnummer"), QStringLiteral("参考号相同"),
                QStringLiteral("одинаковый номер ссылки"), QStringLiteral("sama viitenumber"),
                QStringLiteral("aynı referans numarası"), QStringLiteral("cùng số tham chiếu"),
                QStringLiteral("той самий референсний номер"),
                QStringLiteral("same last 7 reference digits"),
                QStringLiteral("viitenumeron 7 viimeistä"), QStringLiteral("samma sista 7 siffror"),
                QStringLiteral("viitenumero"), QStringLiteral("참조 번호")
            };
            for( const auto& kw : refKw )
                if( lower.contains(kw) ) { lisaa(tr("Viite")); break; }
        }

        if( keys.isEmpty() ) {
            // Legacy scored (amount/date) keywords
            static const QStringList scoredKw = {
                QStringLiteral("same amount and date"), QStringLiteral("sama summa ja päivämäärä"),
                QStringLiteral("samma belopp och datum"), QStringLiteral("金额与日期相同"),
                QStringLiteral("совпадают сумма и дата"), QStringLiteral("sama summa ja kuupäev"),
                QStringLiteral("aynı tutar ve tarih"), QStringLiteral("cùng số tiền và ngày"),
                QStringLiteral("та сама сума й дата"), QStringLiteral("unique payslip candidate"),
                QStringLiteral("yksiselitteinen palkkalaskelma"), QStringLiteral("vendor rule")
            };
            for( const auto& kw : scoredKw )
                if( lower.contains(kw) ) { lisaa(tr("Summa")); break; }
        }

        if( keys.isEmpty() ) {
            // Old PASS | ref:.. | amount:.. | party:.. structured format
            const QStringList parts = first.split(QStringLiteral(" | "));
            bool hasRef = false, hasAmount = false;
            for( const QString& part : parts ) {
                const QString p = part.trimmed().toLower();
                if( p.startsWith(QLatin1String("ref:")) )
                    hasRef = true;
                else if( p.startsWith(QLatin1String("amount:")) )
                    hasAmount = true;
                else if( p.startsWith(QLatin1String("party:")) || p.startsWith(QLatin1String("vendor:")) )
                    lisaa(tr("Vastapuoli"));
                else if( p.startsWith(QLatin1String("items:")) )
                    lisaa(tr("Tuotteet"));
                else if( p.startsWith(QLatin1String("date:")) )
                    lisaa(tr("Pvm"));
            }
            if( hasRef )    lisaa(tr("Viite"));
            if( hasAmount ) lisaa(tr("Summa"));
        }
    }
    return keys.join(QLatin1Char('/'));
}

QString TositeViennit::lajiNimi(const QString &kind)
{
    if( kind == QLatin1String("cost")) return tr("Osto");
    if( kind == QLatin1String("sale")) return tr("Myynti");
    if( kind == QLatin1String("receipt")) return tr("Kuitti");
    if( kind == QLatin1String("payslip")) return tr("Palkka");
    if( kind == QLatin1String("bank")) return tr("Pankki");
    return kind;
}

QString TositeViennit::luokkaTeksti(const QString &kind, const QString &route)
{
    if( kind.isEmpty())
        return QString();
    return route.isEmpty() ? lajiNimi(kind) : QStringLiteral("%1 · %2").arg(lajiNimi(kind), route);
}

Qt::ItemFlags TositeViennit::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;

    TositeVienti rivi = vienti(index.row());

    if( index.column() == ALV || index.column() == TUOTTEET )
        return Qt::ItemIsEnabled;
    else if( index.column() == KOHDENNUS )
    {    
        Tili tili = kp()->tilit()->tiliNumerolla(rivi.tili());
        if( !tili.onko(TiliLaji::TULOS) && !tili.onko(TiliLaji::POISTETTAVA) &&  !tili.eritellaankoTase())
            return Qt::ItemIsEnabled;
    }

    if( rivi.tyyppi() == TositeVienti::ALVKIRJAUS)
        return Qt::ItemIsEnabled;

    if( muokattavissa_ )
        return Qt::ItemIsEditable | Qt::ItemIsEnabled; // FIXME: Implement me!

    return Qt::ItemIsEnabled;
}

bool TositeViennit::insertRows(int row, int count, const QModelIndex & /* parent */)
{
    for(int i=0; i < count; i++)
        lisaaVienti(row);
    return true;
}


bool TositeViennit::removeRows(int row, int count, const QModelIndex &parent)
{
    beginRemoveRows(parent, row, row + count - 1);
    for(int i=0; i < count; i++)
        viennit_.removeAt(row);
    endRemoveRows();
    while(row < rowCount()) {
        if(viennit_.at(row).tyyppi() == TositeVienti::ALVKIRJAUS) {
            beginRemoveRows(parent, row, row);
            viennit_.removeAt(row);
            endRemoveRows();
        } else {
            break;
        }
    }
    return true;
}

TositeVienti TositeViennit::uusi(int indeksi) const
{
    TositeVienti uusi;

    Tosite* tosite = qobject_cast<Tosite*>(parent());
    uusi.setPvm( tosite->pvm() );

    if( indeksi > 0){
        indeksi--;
        TositeVienti edellinen = viennit_.value(indeksi);
        while( edellinen.tyyppi() == TositeVienti::ALVKIRJAUS) {
            // Jotta saataisiin selite ja vastatili varsinaisesta kirjauksesta
            // eikä siihen liittyvistä alv-riveistä.
            indeksi--;
            edellinen = viennit_.value(indeksi);
        }
        Tili tili = kp()->tilit()->tiliNumerolla(edellinen.tili());
        if( tili.luku("vastatili") && tosite->tyyppi() != TositeTyyppi::MUUALLA)
            uusi.setTili(tili.luku("vastatili"));
        uusi.setSelite(edellinen.selite());
        uusi.setPvm(edellinen.pvm());
        uusi.setKumppani(edellinen.kumppaniMap());
    } else {
        uusi.setSelite( tosite->otsikko());
    }

    // Pyrkii tasaamaan tilit ;)

    qlonglong dsumma = 0;
    qlonglong ksumma = 0;
    for(int i=0; i < rowCount(); i++) {
        TositeVienti tvienti = viennit_.at(i);
        dsumma += qRound64( tvienti.debet() * 100 );
        ksumma += qRound64 ( tvienti.kredit() * 100);
    }
    if( dsumma > ksumma )
        uusi.setKredit( dsumma - ksumma);
    else
        uusi.setDebet( ksumma - dsumma );

    uusi.set(TositeVienti::AALV, "+-");

    if( tosite->tyyppi() == TositeTyyppi::MUUALLA && !uusi.tili() ) {
        // 0 = tilikartassa ei ole ei kirjausta -tiliä: rivi jää ilman tiliä.
        // Luonnoksena sen voi tallentaa, mutta kirjanpitoon vienti estyy
        // (TILIPUUTTUU, kun rivillä on summa)
        uusi.setTili( kp()->tilit()->eiKirjaustaTili() );
    }

    return uusi;
}

QModelIndex TositeViennit::lisaaVienti(int indeksi)
{
    while( viennit_.value(indeksi).tyyppi() == TositeVienti::ALVKIRJAUS)
        indeksi++;

    beginInsertRows( QModelIndex(), indeksi, indeksi);
    viennit_.insert(indeksi, uusi(indeksi));
    endInsertRows();
    paivitaAalv(indeksi);
    return index(indeksi, 0);
}

namespace {
constexpr TositeVienti::Avain tiliointiKentat[] = {
    TositeVienti::TILI, TositeVienti::DEBET, TositeVienti::KREDIT,
    TositeVienti::ALVKOODI, TositeVienti::ALVPROSENTTI
};
}

TositeVienti TositeViennit::kopioiTiliointi(int rivi) const
{
    const TositeVienti lahde = vienti(rivi);
    TositeVienti kopio;
    for (const auto kentta : tiliointiKentat)
        kopio.set(kentta, lahde.data(kentta));
    return kopio;
}

void TositeViennit::liitaTiliointi(int rivi, const TositeVienti& lahde)
{
    if (!(flags(index(rivi, TILI)) & Qt::ItemIsEditable))
        return;

    TositeVienti kohde = vienti(rivi);
    if (kohde.tili() != lahde.tili()) {
        const Tili tili = kp()->tilit()->tiliNumerolla(lahde.tili());
        kohde.setEra(tili.eritellaankoTase() ? -1 : 0);
    }
    for (const auto kentta : tiliointiKentat)
        kohde.set(kentta, lahde.data(kentta));

    viennit_[rivi] = kohde;
    paivitaAalv(rivi);
    emit dataChanged(index(rivi, PVM), index(rivi, columnCount() - 1));
}

TositeVienti TositeViennit::vienti(int indeksi) const
{
    return viennit_.value(indeksi);
}

void TositeViennit::asetaVienti(int indeksi, const TositeVienti &vienti)
{
    viennit_[indeksi] = vienti;
    if( !vienti.tyyppi() )
        paivitaAalv(indeksi);

    emit dataChanged( index(indeksi, PVM), index(indeksi,SELITE) );
}

QColor TositeViennit::dtVari()
{
    const bool vaalea = QPalette().base().color().lightness() > 128;
    return vaalea ? QColor(232, 218, 255) : QColor(80, 45, 120);
}

QColor TositeViennit::dxVari()
{
    const bool vaalea = QPalette().base().color().lightness() > 128;
    return vaalea ? QColor(220, 235, 255) : QColor(30, 60, 120);
}

bool TositeViennit::poistaTarkistus(QVariantMap &rivi, const QString &doc)
{
    const QString oma = TositeVienti(rivi).abkDoc();
    const QString tunnus = oma.isEmpty() ? QStringLiteral("-") : oma;
    if( tunnus != doc || abkTila(rivi) != QLatin1String("review"))
        return false;
    rivi.remove("abkStatus");
    rivi.remove("abkStatusReason");
    return true;
}

void TositeViennit::kuittaaTarkistus(const QString &doc)
{
    for( int i = 0; i < viennit_.count(); i++) {
        QVariantMap rivi(viennit_.at(i));
        if( poistaTarkistus(rivi, doc)) {
            viennit_[i] = TositeVienti(rivi);
            emit dataChanged(index(i, 0), index(i, columnCount() - 1));
        }
    }
}

void TositeViennit::lisaa(const TositeVienti &vienti)
{
    if( viennit_.count() &&
        !viennit_.last().kreditEuro() &&
        !viennit_.last().debetEuro())
    {
        beginInsertRows(QModelIndex(), viennit_.count()-1, viennit_.count()-1);
        viennit_.insert(viennit_.count()-1, vienti);
    } else {
        beginInsertRows(QModelIndex(), viennit_.count(), viennit_.count());
        viennit_.append(vienti);
    }
    endInsertRows();
    paivitaAalv(viennit_.count() - 1);
}


void TositeViennit::asetaViennit(QVariantList viennit)
{    
    QList<TositeVienti> tlista;
    for(const auto& item : viennit) {
        TositeVienti vienti(item.toMap());
        vienti.siivoa();
        tlista.append( vienti );
    }
    asetaViennit(tlista);

}

void TositeViennit::asetaViennit(QList<TositeVienti> viennit)
{
    beginResetModel();
    viennit_ = viennit;
    // Erätietojen siivoaminen ja sijoittaminen välimuistiin
    endResetModel();
}

void TositeViennit::tyhjenna()
{
    asetaViennit(QVariantList());
}

void TositeViennit::pohjaksi(const QDate &pvm, const QString &vanhaOtsikko, const QString &uusiOtsikko, bool sailytaErat)
{
    beginResetModel();
    for(int i=0; i < viennit_.count(); i++) {
        TositeVienti tvienti =  vienti(i);
        if( !sailytaErat && tvienti.eraId() == tvienti.id())
            tvienti.setEra(-1);
        tvienti.remove("id");
        int siirto = tvienti.pvm().daysTo(pvm);
        tvienti.setPvm( pvm );
        if( tvienti.jaksoalkaa().isValid())
            tvienti.setJaksoalkaa( tvienti.jaksoalkaa().addDays(siirto) );
        if( tvienti.jaksoloppuu().isValid())
            tvienti.setJaksoloppuu( tvienti.jaksoloppuu().addDays(siirto));
        if( tvienti.selite() == vanhaOtsikko)
            tvienti.setSelite( uusiOtsikko);
        viennit_[i] = tvienti;
    }
    endResetModel();
}


QVariantList TositeViennit::tallennettavat() const
{
    QVariantList ulos;
    for( const auto& vienti : viennit_) {
        if(vienti.debet() || vienti.kredit() || (vienti.eraId() && vienti.tyyppi())) {
            TositeVienti kopio(vienti);
            kopio.siivoa();
            // siivoa() poistaa nollat, mutta pilvi säilyttää olemassa olevan
            // viennin kentän, jota pyynnössä ei ole: alv poistuisi ilman
            // näitä nollia vain näennäisesti ja vanha koodi palaisi takaisin.
            if( kopio.id()) {
                if( !kopio.contains(QStringLiteral("alvkoodi")))
                    kopio.insert(QStringLiteral("alvkoodi"), 0);
                if( !kopio.contains(QStringLiteral("alvprosentti")))
                    kopio.insert(QStringLiteral("alvprosentti"), QStringLiteral("0.00"));
                // Nollattu erärivi: ilman summia pilvi säilyttäisi vanhat summat
                if( !kopio.contains(QStringLiteral("debet")) && !kopio.contains(QStringLiteral("kredit")))
                    kopio.insert(QStringLiteral("debet"), QStringLiteral("0.00"));
            }
            ulos.append( kopio );
        }
    }
    return ulos;
}

void TositeViennit::asetaMuokattavissa(bool muokattavissa)
{
    muokattavissa_ = muokattavissa;
}

namespace {
// Yksi ALV-lajin (myynti/osto/EU-palvelu/EU-tavara/rakennuspalvelu) laskuri.
// Kokonaissumman lisäksi pidetään kirjaa "kumppani+päivä" -ryhmittäin, jotta
// käyttäjälle voidaan täsmentää MIKÄ rivi/lasku täsmäämättömyyden aiheuttaa,
// eikä vain koko tositteen yhteenlaskettua erotusta.
struct AlvLaji {
    qlonglong perusteella = 0;
    qlonglong kirjattuna = 0;
    int maara = 0;
    QMap<QPair<QString,QDate>, QPair<qlonglong,qlonglong>> ryhmat;

    void lisaaPeruste(const TositeVienti& tv, qlonglong senttia) {
        perusteella += senttia;
        maara++;
        ryhmat[qMakePair(tv.kumppaniNimi(), tv.pvm())].first += senttia;
    }
    void lisaaKirjattu(const TositeVienti& tv, qlonglong senttia) {
        kirjattuna += senttia;
        ryhmat[qMakePair(tv.kumppaniNimi(), tv.pvm())].second += senttia;
    }
};

// Listaa ne ryhmät (kumppani+päivä), joiden oma erotus ylittää viiden sentin
// rajan -- tätä pienemmät erot ovat käytännössä aina pelkkää senttien
// pyöristystä eri riveillä, eivät todellisia virheitä, joten niitä ei
// kannata näyttää. Tarkoituksella EI lasketa/näytetä koko lajin
// yhteenlaskettua "kokonaiserotusta": iso koko kauden veromäärä (esim.
// "2472,13 €") saa käyttäjän helposti luulemaan koko summan olevan
// virheellinen, vaikka todellinen ongelma olisi yhdessä rivissä muutama
// euro -- ja jos kahden rivin virheet kumoavat toisensa summassa, koko
// lajin kokonaiserotus voi jäädä huomaamatta vaikka yksittäiset rivit
// olisivat väärin. Siksi jokainen rivi tarkistetaan itsenäisesti.
QStringList ryhmienErotukset(const AlvLaji& laji) {
    QStringList rivit;
    for( auto it = laji.ryhmat.constBegin(); it != laji.ryhmat.constEnd(); ++it) {
        const qlonglong erotus = it.value().second - it.value().first;
        if( qAbs(erotus) <= 5)
            continue;
        const QString kumppani = it.key().first.isEmpty() ? TositeViennit::tr("(ei kumppania)") : it.key().first;
        const QString pvm = it.key().second.isValid() ? it.key().second.toString("dd.MM.yyyy") : QString();
        rivit.append(QStringLiteral("  %1 %2: %L3 €")
                      .arg(kumppani, pvm)
                      .arg(erotus / 100.0, 0, 'f', 2));
    }
    return rivit;
}
}

QString TositeViennit::alvTarkastus() const
{
   AlvLaji myynti, ostot, eupalvelu, eutavara, rakennus;

   for( const auto& tv : viennit_) {
       switch (tv.alvKoodi()) {
       case AlvKoodi::MYYNNIT_NETTO:
           myynti.lisaaPeruste(tv, qRound64((tv.kredit() - tv.debet()) * tv.alvProsentti()));
           break;
       case AlvKoodi::MYYNNIT_NETTO + AlvKoodi::ALVKIRJAUS:
            myynti.lisaaKirjattu(tv, qRound64((tv.kredit() - tv.debet()) * 100));
            break;
       case AlvKoodi::OSTOT_NETTO:
           ostot.lisaaPeruste(tv, qRound64((tv.debet() - tv.kredit()) * tv.alvProsentti()));
           break;
        case AlvKoodi::OSTOT_NETTO + AlvKoodi::ALVVAHENNYS:
            ostot.lisaaKirjattu(tv, qRound64((tv.debet() - tv.kredit()) * 100));
           break;
       case AlvKoodi::YHTEISOHANKINNAT_PALVELUT:
           eupalvelu.lisaaPeruste(tv, qRound64((tv.debet() - tv.kredit()) * tv.alvProsentti()));
           break;
       case AlvKoodi::YHTEISOHANKINNAT_PALVELUT + AlvKoodi::ALVKIRJAUS:
            eupalvelu.lisaaKirjattu(tv, qRound64((tv.kredit() - tv.debet()) * 100));
            break;
       case AlvKoodi::YHTEISOHANKINNAT_TAVARAT:
           eutavara.lisaaPeruste(tv, qRound64((tv.debet() - tv.kredit()) * tv.alvProsentti()));
           break;
       case AlvKoodi::YHTEISOHANKINNAT_TAVARAT + AlvKoodi::ALVKIRJAUS:
            eutavara.lisaaKirjattu(tv, qRound64((tv.kredit() - tv.debet()) * 100));
            break;
       case AlvKoodi::RAKENNUSPALVELU_OSTO:
           rakennus.lisaaPeruste(tv, qRound64((tv.debet() - tv.kredit()) * tv.alvProsentti()));
           break;
       case AlvKoodi::RAKENNUSPALVELU_OSTO + AlvKoodi::ALVKIRJAUS:
            rakennus.lisaaKirjattu(tv, qRound64((tv.kredit() - tv.debet()) * 100));
            break;

       }

   }
   QString palaute;
   // Ei näytetä koko lajin yhteenlaskettua kokonaiserotusta lainkaan --
   // vain rivikohtaiset (kumppani+päivä) erot, jotka ylittävät kahden
   // sentin rajan. Koko kauden veromäärän näyttäminen (esim. "2472,13 €")
   // sai käyttäjän luulemaan koko summan olevan virheellinen, vaikka
   // todellinen ongelma oli yhdessä rivissä. Rivikohtainen tarkistus on
   // myös tarkempi: jos kahden rivin virheet kumoaisivat toisensa
   // summassa, kokonaiserotus jäisi huomaamatta, mutta rivikohtainen
   // tarkistus löytää molemmat silti.
   auto lisaaLaji = [&palaute](const QString& otsikko, const AlvLaji& laji) {
       const QStringList rivit = ryhmienErotukset(laji);
       if( rivit.isEmpty())
           return;
       palaute.append("\n" + otsikko + "\n" + rivit.join("\n"));
   };
   // "Ei täsmää" oli liian epämääräinen -- käyttäjä ei nähnyt MITÄ kahta
   // lukua verrataan. Uusi teksti kertoo suoraan, että kirjattu vero ei
   // vastaa (kirjatusta netto-summasta ja verokannasta) laskettua veroa.
   lisaaLaji(tr("Myyntien arvonlisävero ei vastaa verokantaa:"), myynti);
   lisaaLaji(tr("Ostojen arvonlisävero ei vastaa verokantaa:"), ostot);
   lisaaLaji(tr("Palveluiden yhteisöhankintojen arvonlisävero ei vastaa verokantaa:"), eupalvelu);
   lisaaLaji(tr("Tavaroiden yhteisöhankintojen arvonlisävero ei vastaa verokantaa:"), eutavara);
   lisaaLaji(tr("Rakennuspalveluiden ostojen arvonlisävero ei vastaa verokantaa:"), rakennus);

   return palaute;
}

bool TositeViennit::onkoKaanteistaAlvia() const
{
    for( const auto& vienti : viennit_) {
        if(vienti.alvKoodi() == AlvKoodi::RAKENNUSPALVELU_MYYNTI ||
           vienti.alvKoodi() == AlvKoodi::YHTEISOMYYNTI_PALVELUT ||
           vienti.alvKoodi() == AlvKoodi::YHTEISOMYYNTI_TAVARAT)
            return true;
    }
    return false;
}

void TositeViennit::paivitaAalv(int rivi)
{
    const TositeVienti& lahde = viennit_.value(rivi);
    int alvkoodi = lahde.alvKoodi();
    double prosentti = lahde.alvProsentti();

    QString aalvtila = lahde.data(TositeVienti::AALV).toString();
    bool verorivi = aalvtila.contains("+") &&
            (alvkoodi == AlvKoodi::MYYNNIT_NETTO ||
             alvkoodi == AlvKoodi::MAKSUPERUSTEINEN_MYYNTI ||
             alvkoodi == AlvKoodi::ENNAKKOLASKU_MYYNTI ||
             alvkoodi == AlvKoodi::YHTEISOHANKINNAT_PALVELUT ||
             alvkoodi == AlvKoodi::YHTEISOHANKINNAT_TAVARAT ||
             alvkoodi == AlvKoodi::MAAHANTUONTI ||
             alvkoodi == AlvKoodi::RAKENNUSPALVELU_OSTO ||
             alvkoodi == AlvKoodi::MAAHANTUONTI_PALVELUT) &&
            prosentti > 1e-5;

    bool vahennysrivi = aalvtila.contains("-") &&
            (alvkoodi == AlvKoodi::OSTOT_NETTO ||
             alvkoodi == AlvKoodi::MAKSUPERUSTEINEN_OSTO ||
             alvkoodi == AlvKoodi::YHTEISOHANKINNAT_PALVELUT ||
             alvkoodi == AlvKoodi::YHTEISOHANKINNAT_TAVARAT ||
             alvkoodi == AlvKoodi::MAAHANTUONTI ||
             alvkoodi == AlvKoodi::RAKENNUSPALVELU_OSTO ||
             alvkoodi == AlvKoodi::MAAHANTUONTI_PALVELUT) ;

    qlonglong dsentit = qRound64( prosentti * lahde.debet() );
    qlonglong ksentit = qRound64( prosentti * lahde.kredit() );

    if( aalvtila.contains("d")) {
        if( dsentit) dsentit--;
        if( ksentit) ksentit--;
    } else if( aalvtila.contains("u")) {
        if( dsentit) dsentit++;
        if( ksentit) ksentit++;
    }

    rivi++;
    TositeVienti seuraava = viennit_.value(rivi);
    bool onjoVerorivi = seuraava.tyyppi() == TositeVienti::ALVKIRJAUS &&
            seuraava.alvKoodi() > AlvKoodi::ALVKIRJAUS &&
            seuraava.alvKoodi() < AlvKoodi::ALVVAHENNYS;

    if( verorivi) {
        TositeVienti vero;
        vero.setPvm( lahde.pvm() );         
        vero.setAlvProsentti(prosentti);
        vero.setDebet(dsentit);
        vero.setKredit(ksentit);
        vero.setKumppani(lahde.kumppaniMap());
        vero.setSelite( QString("%1 ALV %2 %").arg( lahde.selite() ).arg( prosentti,0,'f',2 ) );
        vero.setTyyppi(TositeVienti::ALVKIRJAUS);

        if( alvkoodi == AlvKoodi::MAKSUPERUSTEINEN_MYYNTI) {
            vero.setTili( kp()->tilit()->tiliTyypilla( TiliLaji::KOHDENTAMATONALVVELKA ).numero() );
            vero.setAlvKoodi( AlvKoodi::MAKSUPERUSTEINEN_MYYNTI + AlvKoodi::MAKSUPERUSTEINEN_KOHDENTAMATON );
            vero.setEra(-1);

        } else if (alvkoodi == AlvKoodi::ENNAKKOLASKU_MYYNTI) {
            vero.setTili( kp()->asetukset()->luku("LaskuEnnakkoALV") );
            vero.setAlvKoodi( AlvKoodi::ENNAKKOLASKU_MYYNTI + AlvKoodi::MAKSUPERUSTEINEN_KOHDENTAMATON );
            vero.setEra(-1);
        } else if (alvkoodi == AlvKoodi::MYYNNIT_NETTO) {
            vero.setTili( kp()->tilit()->tiliTyypilla(TiliLaji::ALVVELKA).numero() );
            vero.setAlvKoodi( AlvKoodi::MYYNNIT_NETTO + AlvKoodi::ALVKIRJAUS);
        } else {
            vero.setTili( kp()->tilit()->tiliTyypilla(TiliLaji::ALVVELKA).numero() );
            vero.setAlvKoodi( alvkoodi + AlvKoodi::ALVKIRJAUS);
            vero.setDebet( ksentit );
            vero.setKredit( dsentit );
        }

        if(!onjoVerorivi)
            insertRow(rivi);
        asetaVienti(rivi, vero);
        rivi++;     // Mahdollinen vähennysrivi tulee tämän jälkeen
    } else {
        if( onjoVerorivi)
            removeRows(rivi, 1);
    }

    seuraava = viennit_.value(rivi);
    bool onjoVahennysrivi = seuraava.tyyppi() == TositeVienti::ALVKIRJAUS &&
            seuraava.alvKoodi() > AlvKoodi::ALVVAHENNYS &&
            seuraava.alvKoodi() < AlvKoodi::MAKSETTAVAALV;

    if( vahennysrivi ) {
        TositeVienti vahennys;
        vahennys.setPvm(lahde.pvm());
        vahennys.setAlvProsentti(prosentti);
        vahennys.setDebet(dsentit);
        vahennys.setKumppani(lahde.kumppaniMap());
        vahennys.setKredit(ksentit);
        vahennys.setSelite(QString("%1 ALV-VÄHENNYS %2 %").arg(lahde.selite()).arg(prosentti,0,'f',2));
        vahennys.setTyyppi(TositeVienti::ALVKIRJAUS);

        if( alvkoodi == AlvKoodi::MAKSUPERUSTEINEN_OSTO) {
            vahennys.setTili( kp()->tilit()->tiliTyypilla( TiliLaji::KOHDENTAMATONALVSAATAVA ).numero());
            vahennys.setAlvKoodi(AlvKoodi::MAKSUPERUSTEINEN_OSTO + AlvKoodi::MAKSUPERUSTEINEN_KOHDENTAMATON);
            vahennys.setEra(-1);
        } else if( alvkoodi == AlvKoodi::OSTOT_NETTO) {
            vahennys.setTili( kp()->tilit()->tiliTyypilla( TiliLaji::ALVSAATAVA ).numero());
            vahennys.setAlvKoodi( AlvKoodi::OSTOT_NETTO + AlvKoodi::ALVVAHENNYS);
        } else {
            vahennys.setTili( kp()->tilit()->tiliTyypilla( TiliLaji::ALVSAATAVA ).numero());
            vahennys.setAlvKoodi( alvkoodi + AlvKoodi::ALVVAHENNYS);
        }

        if (!onjoVahennysrivi)
            insertRow(rivi);
        asetaVienti(rivi, vahennys);

    } else {
        if( onjoVahennysrivi)
            removeRows(rivi,1);
    }


}

Euro TositeViennit::summa() const
{
    Euro debet;
    Euro kredit;

    for(const auto& vienti : std::as_const( viennit_ )) {
        debet += vienti.debetEuro();
        kredit += vienti.kreditEuro();
    }
    return kredit > debet ? kredit : debet;
}

bool TositeViennit::debetKreditTasmaa() const
{
    Euro debet;
    Euro kredit;

    for(const auto& vienti : viennit_) {
        debet += vienti.debetEuro();
        kredit += vienti.kreditEuro();
    }
    return kredit == debet;
}



QString TositeViennit::tuoteNayttoKieli()
{
    return kp()->settings()->value(QStringLiteral("TuoteNayttoKieli")).toString();
}

void TositeViennit::asetaTuoteNayttoKieli(const QString &kieli)
{
    kp()->settings()->setValue(QStringLiteral("TuoteNayttoKieli"), kieli);
}

void TositeViennit::tuotteet(const QVariantMap &rivi, QStringList *kaannos,
                             QStringList *alkuperainen, QStringList *muut, const QString &valinta)
{
    const QString v = valinta.isNull() ? tuoteNayttoKieli() : valinta;
    const QString ui = Kielet::instanssi()->uiKieli().left(2).toLower();
    const bool alkuperaisena = v == QLatin1String("orig");
    const QString kieli = (v.isEmpty() || v == QLatin1String("ui") || alkuperaisena) ? ui : v.left(2).toLower();
    QStringList alku;
    tuotteetKielella(rivi, kieli, kaannos, alkuperainen ? alkuperainen : &alku, muut);
    if( alkuperaisena && kaannos )
        *kaannos = alkuperainen ? *alkuperainen : alku;
}

void TositeViennit::tuotteetKielella(const QVariantMap &rivi, const QString &kieli, QStringList *kaannos,
                                     QStringList *alkuperainen, QStringList *muut)
{

    // Rakenteinen kenttä: "items":[{"orig":..,"lang":..,"tr":{"zh":..}}]
    const QVariantList items = rivi.value("items").toList();
    if( !items.isEmpty() ) {
        for( const QVariant& v : items ) {
            const QVariantMap item = v.toMap();
            const QString orig = item.value("orig").toString();
            const QVariantMap tr = item.value("tr").toMap();
            const QString lang = item.value("lang").toString().left(2).toLower();
            QString nimi;
            if( lang == kieli ) nimi = orig;
            else if( tr.contains(kieli) ) nimi = tr.value(kieli).toString();
            else if( lang == QLatin1String("fi") ) nimi = orig;
            else if( !lang.isEmpty() && tr.contains(QStringLiteral("fi")) ) nimi = tr.value(QStringLiteral("fi")).toString();
            else nimi = orig;
            if( kaannos ) kaannos->append(nimi);
            if( alkuperainen ) alkuperainen->append(orig);
        }
        if( muut ) {
            for( const QString& osa : rivi.value("selite").toString().split(QLatin1Char('|')) ) {
                const QString t = osa.trimmed();
                if( !t.isEmpty() && !t.startsWith(QLatin1String("items"), Qt::CaseInsensitive) )
                    muut->append(t);
            }
        }
        return;
    }

    // Vanha muoto: selitteen "items:..." ja "items[xx]:..." -osat
    QString kielella, alkup, suomi, muu;
    static const QRegularExpression tuoteRe(QStringLiteral("^items(?:\\[([^\\]]*)\\])?\\s*:"),
                                            QRegularExpression::CaseInsensitiveOption);
    for( const QString& osa : rivi.value("selite").toString().split(QLatin1Char('|')) ) {
        const QString t = osa.trimmed();
        if( t.isEmpty() )
            continue;
        const QRegularExpressionMatch osuma = tuoteRe.match(t);
        if( !osuma.hasMatch() ) {
            if( muut ) muut->append(t);
            continue;
        }
        const QString arvo = t.mid(osuma.capturedLength()).trimmed();
        QString osanKieli = osuma.captured(1).toLower();
        if( osanKieli == QLatin1String("auto") || osanKieli == QLatin1String("orig") )
            osanKieli.clear();
        osanKieli = osanKieli.left(2);
        if( osanKieli.isEmpty() ) { if( alkup.isEmpty() ) alkup = arvo; }
        else if( osanKieli == kieli ) kielella = arvo;
        else if( osanKieli == QLatin1String("fi") ) suomi = arvo;
        else if( muu.isEmpty() ) muu = arvo;
    }
    const QString valittu = !kielella.isEmpty() ? kielella : !suomi.isEmpty() ? suomi
                          : !alkup.isEmpty() ? alkup : muu;
    const QString alkuValittu = !alkup.isEmpty() ? alkup : valittu;
    const QString erotin = QStringLiteral("; ");
    if( kaannos && !valittu.isEmpty() ) *kaannos = valittu.split(erotin);
    if( alkuperainen && !alkuValittu.isEmpty() ) *alkuperainen = alkuValittu.split(erotin);
}


QString TositeViennit::tasmaysTila(const QVariantMap &rivi)
{
    if( !rivi.value("matchCode").toString().isEmpty())
        return QStringLiteral("matched");
    if( rivi.value("specialMarker1").toString().trimmed().compare(QStringLiteral("SM1"), Qt::CaseInsensitive) == 0)
        return QStringLiteral("skipped");
    return QStringLiteral("none");
}

QIcon TositeViennit::tasmaysKuvake(const QString &tila)
{
    if( tila == QLatin1String("matched"))
        return QIcon(":/pic/lucide/link.svg");
    if( tila == QLatin1String("partial"))
        return QIcon(":/pic/lucide/unlink-red.svg");          // osittain = ei täsmätty
    if( tila == QLatin1String("skipped"))
        return QIcon(":/pic/lucide/circle-minus-gray.svg");   // ei tarvitse täsmäyttää
    if( tila == QLatin1String("unmatched"))
        return QIcon(":/pic/lucide/unlink-red.svg");          // täsmäytystä ei löytynyt
    return QIcon();
}

static QString ryhmaAvain(const TositeVienti& v)
{
    const QString d = v.abkDoc();
    return d == QLatin1String("-") ? QString() : d;
}

TositeViennit::RyhmaTila TositeViennit::ryhmaTila(const TositeVienti &rivi) const
{
    const QString avain = ryhmaAvain(rivi);
    auto it = ryhmaTilaMuisti_.constFind(avain);
    if( it != ryhmaTilaMuisti_.constEnd())
        return it.value();

    RyhmaTila tila;
    int avoimiaRiveja = 0, kuitattujaRiveja = 0, sm1Riveja = 0, muitaRahaRiveja = 0;
    for( const TositeVienti& v : viennit_) {
        if( ryhmaAvain(v) != avain ) continue;
        if( v.specialMarker1().trimmed().compare(QStringLiteral("SM1"), Qt::CaseInsensitive) == 0 && !onkoAlvRivi(v) )
            sm1Riveja++;
        else if( (v.debetSnt() || v.kreditSnt()) && !onkoAlvRivi(v) )   // alv-rivi ei tee ryhmästä täsmättävää
            muitaRahaRiveja++;
    }
    const bool osittainSm1 = sm1Riveja > 0 && muitaRahaRiveja > 0;
    // Kaikki muut kuin alv-rivit SM1: koko ryhmä "ei täsmäytetä"
    tila.kaikkiSm1 = sm1Riveja > 0 && muitaRahaRiveja == 0;
    for( const TositeVienti& v : viennit_) {
        if( ryhmaAvain(v) != avain ) continue;
        if( tasmaysTila(v) == QLatin1String("matched")) {
            tila.tasmattava = true;
            tila.tasmatty = true;
            continue;
        }
        const Tili* tili = kp()->tilit()->tili(v.tili());
        // Avoin erä: myyntisaatava, ostovelka tai muu eriteltävä tase-tili
        // (esim. nettopalkka 2940 Velat työntekijöille)
        const bool avoinEra = tili && (tili->onko(TiliLaji::MYYNTISAATAVA) || tili->onko(TiliLaji::OSTOVELKA) ||
                                       (osittainSm1 && tili->eritellaankoTase()));
        if( (tili && tili->onko(TiliLaji::RAHAVARAT)) || avoinEra ||
            v.tyyppi() == 102 || v.tyyppi() == 202 )
            tila.tasmattava = true;
        // Maksettu lasku: KAIKKIEN ryhmän avoimen erän rivien saldo 0
        // (sama kuin pilvessä; rivi ilman erää = maksamaton)
        const bool avoinRivi = (avoinEra || v.tyyppi() == 102 || v.tyyppi() == 202) &&
                v.specialMarker1().trimmed().compare(QStringLiteral("SM1"), Qt::CaseInsensitive) != 0;
        if( avoinRivi ) {
            avoimiaRiveja++;
            const QVariantMap era = v.value("era").toMap();
            if( era.contains("saldo") && qAbs(era.value("saldo").toDouble()) < 0.005 )
                kuitattujaRiveja++;
        }
    }
    if( avoimiaRiveja > 0 && kuitattujaRiveja == avoimiaRiveja )
        tila.tasmatty = true;
    // Palkkatositteen tapaan osittain SM1-merkitty ryhmä: muut rivit täsmätään
    if( osittainSm1 )
        tila.tasmattava = true;
    ryhmaTilaMuisti_.insert(avain, tila);
    return tila;
}

bool TositeViennit::ryhmaTasmatty(const TositeVienti &rivi) const
{
    return ryhmaTila(rivi).tasmatty;
}

bool TositeViennit::ryhmaTasmattava(const TositeVienti &rivi) const
{
    return ryhmaTila(rivi).tasmattava;
}

bool TositeViennit::onkoAlvRivi(const TositeVienti &v)
{
    // Vientityypin alv-osa (esim. 103 = osto + alv-kirjaus, 31 = maahantuonnin vastakirjaus)
    const int alvOsa = v.tyyppi() % 100;
    if( alvOsa == TositeVienti::ALVKIRJAUS || alvOsa == TositeVienti::MAAHANTUONTIVASTAKIRJAUS )
        return true;
    const Tili* tili = kp()->tilit()->tili(v.tili());
    if( tili && (tili->onko(TiliLaji::ALVSAATAVA) || tili->onko(TiliLaji::ALVVELKA)) )
        return true;
    // Asetuksissa nimetyt alv-tilit (tilityyppi voi olla yleinen, esim. 1765 "A")
    const int nro = v.tili();
    return nro && ( nro == kp()->asetukset()->luku(QStringLiteral("AlvSaatavatili")) ||
                    nro == kp()->asetukset()->luku(QStringLiteral("AlvVelkatili")) );
}

bool TositeViennit::riviTasmaamaton(const TositeVienti &rivi) const
{
    if( tasmaysTila(rivi) != QLatin1String("none") || !(rivi.debetSnt() || rivi.kreditSnt()))
        return false;
    // Alv-rivi seuraa ryhmänsä tilaa (alla), mutta ei yksinään tee ryhmästä täsmättävää
    if( onkoAlvRivi(rivi) && ryhmaTila(rivi).kaikkiSm1 )
        return false;
    const RyhmaTila tila = ryhmaTila(rivi);
    if( tila.tasmatty )
        return false;
    // Vain täsmäytykseen kuuluva ryhmä (pankki / avoin erä / koodi);
    // tavallinen muistiotyyppinen ryhmä ei näy täsmäämättömänä
    return tila.tasmattava || naytaTasmaysVaroitukset();
}

bool TositeViennit::tasmaysAjettu() const
{
    // Vain löytynyt täsmäys (matchCode) todistaa, että pilven täsmäytys on
    // ajettu: pelkkä käsin merkitty SM1 vanhalla tositteella ei riitä
    if( tasmaysAjettuMuisti_ < 0 ) {
        tasmaysAjettuMuisti_ = 0;
        for( const TositeVienti& v : viennit_)
            if( tasmaysTila(v) == QLatin1String("matched")) {
                tasmaysAjettuMuisti_ = 1;
                break;
            }
    }
    return tasmaysAjettuMuisti_ == 1;
}

QString TositeViennit::abkTila(const QVariantMap &rivi)
{
    const QString tila = rivi.value("abkStatus").toString().trimmed().toLower();
    if( tila == QLatin1String("not_booked") || tila == QLatin1String("review"))
        return tila;
    return QString();
}

QString TositeViennit::abkTilaTeksti(const QString &tila)
{
    if( tila == QLatin1String("not_booked")) return tr("Ei kirjata");
    if( tila == QLatin1String("review")) return tr("Tarkistettava");
    return QString();
}

QString TositeViennit::abkSyyTeksti(const QString &koodi)
{
    if( koodi == QLatin1String("statutory_policy_found"))
        return tr("Lakisääteinen vakuutuslasku, jonka kulu on jo kirjattu palkoissa. Pankkimaksu kirjataan palkkojen vakuutusmaksuvelkaa vastaan.");
    if( koodi == QLatin1String("payroll_tax"))
        return tr("Palkkojen verot on jo kirjattu palkoissa. Pankkimaksu kirjataan verovelkaa vastaan.");
    if( koodi == QLatin1String("statutory_credit_note"))
        return tr("Lakisääteisen vakuutuksen hyvityslasku – tarkista kirjaus.");
    if( koodi == QLatin1String("policy_evidence_conflicts"))
        return tr("Laskun vakuutustiedot ovat ristiriidassa kirjanpidon tietojen kanssa – tarkista.");
    if( koodi == QLatin1String("vero_payment_unclear"))
        return tr("Verottajalle maksettu summa ei vastaa ohjelman laskemia palkkojen veroja ja arvonlisäveroa – tarkista kirjaus.");
    if( koodi == QLatin1String("duplicate_invoice"))
        return tr("Sama lasku on jo kirjattu – tarkista, ettei kulu tule kirjatuksi kahteen kertaan.");
    if( koodi == QLatin1String("duplicate_bank_statement"))
        return tr("Tiliotteen kaikki tapahtumat on jo kirjattu toiseen tositteeseen. Tosite tuotiin luonnokseksi – tarkista ja poista tai kirjaa.");
    if( koodi == QLatin1String("bank_statement_overlap"))
        return tr("Suurin osa tiliotteen tapahtumista on jo kirjattu, mutta mukana on uusia tapahtumia – tarkista ja käsittele.");
    if( koodi == QLatin1String("policy_lookup_failed"))
        return tr("Vakuutusnumeroa ei voitu tarkistaa – tarkista, onko maksu jo kirjattu palkoissa.");
    return koodi;
}

QVariant TositeViennit::abkTilaVari(const QString &tila)
{
    const bool vaalea = QPalette().base().color().lightness() > 128;
    if( tila == QLatin1String("not_booked"))
        return QBrush(vaalea ? QColor(200, 0, 0) : QColor(255, 110, 110));
    if( tila == QLatin1String("review"))
        return QBrush(vaalea ? QColor(204, 102, 0) : QColor(255, 170, 60));
    return QVariant();
}

QString TositeViennit::abkTilaVihje(const QVariantMap &rivi)
{
    const QString tila = abkTila(rivi);
    if( tila.isEmpty()) return QString();
    const QString syy = rivi.value("abkStatusReason").toString();
    return syy.isEmpty() ? abkTilaTeksti(tila)
                         : abkTilaTeksti(tila) + QStringLiteral(": ") + abkSyyTeksti(syy);
}

QString TositeViennit::tuotteetLyhyesti(const QVariantMap &rivi, int yhteensa, QStringList *kaikki)
{
    QStringList nimet, alkup;
    tuotteet(rivi, &nimet, &alkup);
    if( nimet.isEmpty() && alkup.isEmpty())
        return QString();
    if( nimet.isEmpty()) nimet = alkup;
    if( kaikki) *kaikki = nimet;
    QString teksti = nimet.mid(0, 2).join(", ");
    const int muita = qMax(yhteensa, int(nimet.count())) - qMin(2, int(nimet.count()));
    if( muita > 0)
        teksti += QStringLiteral(" +%1").arg(muita);
    return teksti;
}
