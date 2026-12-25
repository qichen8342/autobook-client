/*
   Copyright (C) 2017 Arto Hyvättinen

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

#include <QSqlQuery>

#include <QDebug>
#include <QSqlError>

#include "db/yhteysmodel.h"
#include "sqlite/sqlitemodel.h"
#include "sqlite/routes/tositeroute.h"

#include "tositeselausmodel.h"
#include "db/kirjanpito.h"

#include "db/kpkysely.h"
#include "db/tositetyyppimodel.h"
#include "kieli/kielet.h"

#include "model/tosite.h"
#include "tositeselausproxymodel.h"

#include <algorithm>
#include <QJsonDocument>
#include <QJsonValue>

#include <QPalette>
#include <utility>
#include "model/tositeviennit.h"

TositeSelausModel::TositeSelausModel(QObject *parent) :
    QAbstractTableModel(parent)
{

}

int TositeSelausModel::rowCount(const QModelIndex & /* parent */) const
{
    return rivit_.count();
}

int TositeSelausModel::columnCount(const QModelIndex & /* parent */) const
{
    return 8;
}

QVariant TositeSelausModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if( role == Qt::TextAlignmentRole)
        return QVariant( Qt::AlignCenter | Qt::AlignVCenter);
    else if( role != Qt::DisplayRole)
        return QVariant();
    else if( orientation == Qt::Horizontal)
    {
        switch (section) {
        case TUNNISTE:
            if( tila_ < KIRJANPIDOSSA)
                return tr("Tila");
            else
                return tr("Tosite");
        case PVM:
            return tr("Pvm");
        case TOSITETYYPPI:
            return tr("Laji");
        case SUMMA:
            return tr("Summa");
        case ASIAKASTOIMITTAJA:
            return tr("Asiakas/Toimittaja");
        case TUOTTEET:
            return tr("Tuotteet");
        case TASMAYS:
            return tr("Täsmäytys");
        case OTSIKKO:
            return tr("Otsikko");
        }
    }
    return QVariant( section + 1);
}

QVariant TositeSelausModel::data(const QModelIndex &index, int role) const
{

    if( !index.isValid() || index.row() < 0 || index.row() >= rivit_.count())
        return QVariant();

    bool alternateColor = index.row() % 2 == 1;

    return rivit_.at(index.row()).data(index.column(), role, tila_, alternateColor);
}

QList<int> TositeSelausModel::tyyppiLista() const
{
    QList<int> lista = kaytetytTyypit_.values();
    std::sort( lista.begin(), lista.end() );
    return lista;
}

QStringList TositeSelausModel::sarjaLista() const
{
    QList<QString> lista = kaytetytSarjat_.values();
    std::sort( lista.begin(), lista.end());
    return lista;
}


void TositeSelausModel::lataa(const QDate &alkaa, const QDate &loppuu, int tila)
{
    tila_ = tila;
    samakausi_ = kp()->tilikausiPaivalle(alkaa).alkaa() == kp()->tilikausiPaivalle(loppuu).alkaa();

    if( kp()->yhteysModel())
    {
        SQLiteModel* sqlite = qobject_cast<SQLiteModel*>( kp()->yhteysModel() );
        if( sqlite ) {
            lataaSqlite(sqlite, alkaa, loppuu);
        } else if(!ladataan_ && kp()->yhteysModel()->onkoOikeutta(YhteysModel::TOSITE_SELAUS | YhteysModel::RAPORTIT | YhteysModel::TILINPAATOS) ){
            KpKysely *kysely = kpk("/tositteet");
            kysely->lisaaAttribuutti("alkupvm", alkaa);
            kysely->lisaaAttribuutti("loppupvm", loppuu);
            if( tila == LUONNOKSET )
                kysely->lisaaAttribuutti("luonnos", QString());
            else if( tila == SAAPUNEET)
                kysely->lisaaAttribuutti("saapuneet", QString());
            else if( tila == POISTETUT)
                kysely->lisaaAttribuutti("poistetut", QString());

            connect( kysely, &KpKysely::vastaus, this, &TositeSelausModel::tietoSaapuu);
            connect(kysely, &KpKysely::virhe, this, &TositeSelausModel::latausVirhe);
            ladataan_ = true;
            kysely->kysy();
        }
    }
}

void TositeSelausModel::tietoSaapuu(QVariant *var)
{
    beginResetModel();
    kaytetytTyypit_.clear();
    kaytetytSarjat_.clear();
    QVariantList lista = var->toList();

    rivit_.clear();
    rivit_.reserve(lista.count());

    for( const auto& item : std::as_const( lista )) {
        QVariantMap map = item.toMap();
        TositeSelausRivi rivi(map, samakausi_);
        rivit_.append(rivi);
        kaytetytTyypit_.insert( rivi.getTyyppi() );
        if( !rivi.getSarja().isEmpty() )
            kaytetytSarjat_.insert( rivi.getSarja() );
    }

    endResetModel();
    ladataan_ = false;
}

void TositeSelausModel::latausVirhe()
{
    ladataan_ = false;
}

void TositeSelausModel::lataaSqlite(SQLiteModel *sqlite, const QDate &alkaa, const QDate &loppuu)
{
    QStringList ehdot;
    if( tila_ == LUONNOKSET )
        ehdot.append( QString("( tosite.tila >= %1 and tosite.tila < %2 )").arg(Tosite::LUONNOS).arg(Tosite::KIRJANPIDOSSA) );
    else if( tila_ == SAAPUNEET)
        ehdot.append( QString("( tosite.tila > %1 and tosite.tila < %2 )").arg(Tosite::MALLIPOHJA).arg(Tosite::LUONNOS) );
    else if( tila_ == POISTETUT)
        ehdot.append("tosite.tila = 0");
    else
        ehdot.append( QString("tosite.tila >= %1").arg(Tosite::KIRJANPIDOSSA));

    ehdot.append( QString("tosite.pvm >= '%1'").arg( alkaa.toString(Qt::ISODate) ));
    ehdot.append( QString("tosite.pvm <= '%1'").arg( loppuu.toString(Qt::ISODate)));

    QString kysymys = "SELECT tosite.id AS id, tosite.pvm AS pvm, tyyppi, tila, tunniste, otsikko, kumppani.nimi as kumppani, "
                      "tosite.sarja as sarja, liitteita, summa, Tosite.json AS json"
                      " FROM Tosite LEFT OUTER JOIN Kumppani on tosite.kumppani=kumppani.id  "
                      " LEFT OUTER JOIN (SELECT tosite, COUNT(id) AS liitteita FROM Liite GROUP BY tosite) AS lq ON tosite.id=lq.tosite "
                      " LEFT OUTER JOIN (SELECT tosite, SUM(debetsnt) AS summa FROM Vienti GROUP BY tosite) as sq ON tosite.id=sq.tosite "
                      "WHERE ";
    kysymys.append( ehdot.join(" AND "));

    beginResetModel();
    kaytetytTyypit_.clear();
    kaytetytSarjat_.clear();

    rivit_.clear();

    QSqlQuery kysely(sqlite->tietokanta());
    kysely.exec(kysymys);
    while(kysely.next()) {
        TositeSelausRivi rivi(kysely, samakausi_);
        rivit_.append(rivi);
        kaytetytTyypit_.insert( rivi.getTyyppi() );
        if( !rivi.getSarja().isEmpty() )
            kaytetytSarjat_.insert( rivi.getSarja() );
    }

    endResetModel();
}

TositeSelausRivi::TositeSelausRivi(const QVariantMap &data, bool samakausi)
{
    tositeId = data.value("id").toInt();
    tila = data.value("tila").toInt();
    pvm = data.value("pvm").toDate();
    tositeTyyppi = data.value("tyyppi").toInt();
    sarja = data.value("sarja").toString();
    tositeTunniste = kp()->tositeTunnus(data.value("tunniste").toInt(),
                                        data.value("pvm").toDate(),
                                        sarja,
                                        samakausi);
    vertailuTunniste = kp()->tositeTunnus(data.value("tunniste").toInt(),
                                          data.value("pvm").toDate(),
                                          data.value("sarja").toString(),
                                          samakausi,
                                          true);
    otsikko = data.value("otsikko").toString();
    kumppani = data.value("kumppani").toString();
    summa = data.value("summa").toString();
    liitteita = data.value("liitteita").toInt();
    huomio = data.value("huomio").toBool();
    tilioimatta = data.value("tilioimatta").toInt();
    sahkoposti = data.value("maventaid").toString().startsWith(QLatin1String("mail-"))
            || data.value("lahde").toString() == QLatin1String("email");
    tuotteet = data.value("items").toList();
    tuotteitaYhteensa = qMax(tuotteet.count(), data.value("itemsCount").toInt());
    tasmaysTila = data.value("matchStatus").toString();
    if( data.contains("abkStatus"))
        abkMerkinta = QVariantMap{{"abkStatus", data.value("abkStatus")}, {"abkStatusReason", data.value("abkStatusReason")}};
    tarkistettavia = data.value("reviewCount").toInt();   // puuttuu vanhalta palvelimelta -> 0
    has9999Warning = data.value("has9999Warning").toBool();
    hasBalanceWarning = data.value("hasBalanceWarning").toBool();
    hasTemporaryAccount = data.value("hasTemporaryAccount").toBool();
    hasElsewhereAccount = data.value("hasElsewhereAccount").toBool();
    const QVariantMap laskut = data.value("matchCounts").toMap();
    tasmattyja = laskut.value("matched").toInt();
    tasmattavia = laskut.value("total").toInt();
    ohitettuja = laskut.value("skipped").toInt();
    etsiTeksti = tositeTunniste + " " + kumppani + " " + otsikko;
    if( !tuotteet.isEmpty()) {
        QStringList nimet, alkup;
        TositeViennit::tuotteet(QVariantMap{{"items", tuotteet}}, &nimet, &alkup);
        etsiTeksti += " " + nimet.join(' ') + " " + alkup.join(' ');
    }
}

TositeSelausRivi::TositeSelausRivi(QSqlQuery &data, bool samakausi)
{
    tositeId = data.value("id").toInt();
    tila = data.value("tila").toInt();
    pvm = data.value("pvm").toDate();
    tositeTyyppi = data.value("tyyppi").toInt();
    sarja = data.value("sarja").toString();
    tositeTunniste = kp()->tositeTunnus(data.value("tunniste").toInt(),
                                        data.value("pvm").toDate(),
                                        sarja,
                                        samakausi);
    vertailuTunniste = kp()->tositeTunnus(data.value("tunniste").toInt(),
                                          data.value("pvm").toDate(),
                                          data.value("sarja").toString(),
                                          samakausi,
                                          true);
    otsikko = data.value("otsikko").toString();
    kumppani = data.value("kumppani").toString();
    summa = data.value("summa").toLongLong();
    liitteita = data.value("liitteita").toInt();
    QJsonDocument json = QJsonDocument::fromJson(data.value("json").toByteArray());
    huomio = json["huomio"].toBool();
    etsiTeksti = tositeTunniste + " " + kumppani + " " + otsikko;

}

QVariant TositeSelausRivi::data(int sarake, int role, int selaustila, bool alternateColor) const
{
    if( role == Qt::DisplayRole || role == Qt::EditRole)
    {
        switch (sarake)
        {

        case TositeSelausModel::TUNNISTE:
            if( selaustila < TositeSelausModel::KIRJANPIDOSSA) {   // Tila
                if( tila == Tosite::LAHETETAAN)
                    return TositeSelausModel::tr("Lähettäminen epäonnistui");
                else
                    return Tosite::tilateksti( tila );   // TODO Tilojen nimet
            }
            return role == Qt::EditRole ? vertailuTunniste : tositeTunniste;
        case TositeSelausModel::PVM:
            if( role == Qt::DisplayRole)
                return pvm;
            else
                return QString("%1 %2").arg( pvm.toString(Qt::ISODate) ).arg( tositeId, 8, 10, QChar('0') );

        case TositeSelausModel::TOSITETYYPPI:
            if( sahkoposti && tositeTyyppi == TositeTyyppi::SAAPUNUTVERKKOLASKU ) {
                // Sähköpostitse tullut lasku: erotetaan verkkolaskusta (kuvake = kirjekuori)
                if( Kielet* kielet = Kielet::instanssi() )
                    return kielet->kaanna(QStringLiteral("Sähköpostilasku"), kielet->uiKieli());
                return QStringLiteral("Sähköpostilasku");
            }
            return kp()->tositeTyypit()->nimi( tositeTyyppi ) ;   // TODO: Tyyppikoodien käsittely

        case TositeSelausModel::ASIAKASTOIMITTAJA:
            return kumppani;

        case TositeSelausModel::OTSIKKO:
            return otsikko;

        case TositeSelausModel::TUOTTEET:
            if( role == Qt::EditRole) {
                QStringList kaikki;
                TositeViennit::tuotteetLyhyesti(QVariantMap{{"items", tuotteet}}, tuotteitaYhteensa, &kaikki);
                return kaikki.join(", ");
            }
            return TositeViennit::tuotteetLyhyesti(QVariantMap{{"items", tuotteet}}, tuotteitaYhteensa);

        case TositeSelausModel::TASMAYS:
            if( role == Qt::EditRole)   // lajittelu
                return tasmaysTila == QLatin1String("matched") ? 3
                     : tasmaysTila == QLatin1String("partial") ? 2
                     : tasmaysTila == QLatin1String("skipped") ? 1 : 0;
            if( !TositeViennit::abkTila(abkMerkinta).isEmpty())
                return TositeViennit::abkTilaTeksti(TositeViennit::abkTila(abkMerkinta));
            if( tasmattavia + ohitettuja > 0 )
                return TositeSelausModel::tr("✗ %1 · ✓ %2 · ⊘ %3 · Yht %4")
                        .arg(avoimia()).arg(tasmattyja).arg(ohitettuja).arg(tasmattavia + ohitettuja);
            return QString();

        case TositeSelausModel::SUMMA:
            if( role == Qt::EditRole)
                return summa.cents();
            else
                return summa.display(false);
        }

    }
    else if( role == Qt::TextAlignmentRole)
    {
        if( sarake == TositeSelausModel::SUMMA )
            return QVariant( Qt::AlignRight | Qt::AlignVCenter);
        else
            return QVariant( Qt::AlignLeft | Qt::AlignVCenter );
    }
    else if( role == Qt::UserRole )
    {
        // UserRolessa on id
        return tositeId;
    } else if( role == TositeSelausModel::EtsiRooli) {
        return etsiTeksti;
    }
    else if( role == Qt::DecorationRole && sarake==TositeSelausModel::SUMMA )
    {
        if(  liitteita && !huomio)
            return QIcon(":/pic/lucide/paperclip.svg");
        else if( huomio && !liitteita)
            return QIcon(":/pic/lucide/circle-alert-amber.svg");
        else if(liitteita && huomio)
            return QIcon(":/pic/lucide/paperclip-amber.svg");
        else
            return QIcon(":/pic/tyhja.png");
    }
    else if( role == Qt::DecorationRole && sarake == TositeSelausModel::TOSITETYYPPI )
        return sahkoposti ? kp()->tositeTyypit()->kuvake( tositeTyyppi, QVariantMap{{"lahde", "email"}} )
                          : kp()->tositeTyypit()->kuvake( tositeTyyppi );
    else if( role == TositeSelausModel::TasmaysLuvutRooli && sarake == TositeSelausModel::TASMAYS ) {
        // Luvut näkyvät aina, myös kun tositteella on tarkistusmerkintä
        if( tasmattavia + ohitettuja > 0 )
            return QVariantList{ avoimia(), tasmattyja, ohitettuja, tasmattavia + ohitettuja };
        return QVariant();
    }
    else if( role == TositeSelausModel::AbkTilaRooli && sarake == TositeSelausModel::TASMAYS ) {
        const QString tila = TositeViennit::abkTila(abkMerkinta);
        if( tila.isEmpty()) return QVariant();
        const QString teksti = TositeViennit::abkTilaTeksti(tila);
        if( tila == QLatin1String("review") && tarkistettavia > 0)
            return teksti + QChar(' ') + QString::number(tarkistettavia);
        return teksti;
    }
    else if( role == Qt::DecorationRole && sarake == TositeSelausModel::TASMAYS ) {
        if( eiTasmatty()) return TositeViennit::tasmaysKuvake(QStringLiteral("unmatched"));
        if( tasmaysTila.isEmpty() || tasmaysTila == QLatin1String("none")) return QVariant();
        return TositeViennit::tasmaysKuvake(tasmaysTila);
    }
    else if( role == TositeSelausModel::TuotteitaRooli && sarake == TositeSelausModel::TUOTTEET )
        return tuotteitaYhteensa;
    else if( role == Qt::ToolTipRole && sarake == TositeSelausModel::TUOTTEET && !tuotteet.isEmpty()) {
        QStringList nimet;
        TositeViennit::tuotteetLyhyesti(QVariantMap{{"items", tuotteet}}, tuotteitaYhteensa, &nimet);
        QString teksti = nimet.join(QChar('\n'));
        if( tuotteitaYhteensa > nimet.count())
            teksti += QChar('\n') + TositeSelausModel::tr("... yhteensä %1 tuotetta").arg(tuotteitaYhteensa);
        return teksti;
    }
    else if( role == Qt::ForegroundRole && sarake == TositeSelausModel::TASMAYS && !TositeViennit::abkTila(abkMerkinta).isEmpty())
        return TositeViennit::abkTilaVari(TositeViennit::abkTila(abkMerkinta));
    else if( role == Qt::ToolTipRole && sarake == TositeSelausModel::TASMAYS && !TositeViennit::abkTila(abkMerkinta).isEmpty())
        return TositeViennit::abkTilaVihje(abkMerkinta);
    else if( role == Qt::ToolTipRole && sarake == TositeSelausModel::TASMAYS && tasmattavia + ohitettuja > 0 )
        return TositeSelausModel::tr("Täsmäämättä %1, täsmätty %2, ei täsmäytetä %3, yhteensä %4")
                .arg(avoimia()).arg(tasmattyja).arg(ohitettuja).arg(tasmattavia + ohitettuja);
    else if( role == Qt::DecorationRole && sarake == TositeSelausModel::OTSIKKO && (has9999Warning || hasBalanceWarning) )
        return QIcon(":/pic/lucide/triangle-alert-amber.svg");
    else if( role == Qt::ToolTipRole && sarake == TositeSelausModel::OTSIKKO && hasBalanceWarning )
        return TositeSelausModel::tr("Tositteen debet ja kredit eivät täsmää. Avaa tosite ja tarkista.");
    else if( role == Qt::ToolTipRole && sarake == TositeSelausModel::OTSIKKO && has9999Warning )
        return TositeSelausModel::tr("Tili %1 (Muualla kirjattu) on tässä tositteessa epätasapainossa. Avaa tosite ja tarkista.").arg(kp()->tilit()->eiKirjaustaTili());
    else if( role == Qt::DecorationRole && sarake == TositeSelausModel::TUNNISTE ) {
        if( tilioimatta )
            return QIcon(":/pic/lucide/circle-orange.svg");
        return Tosite::tilakuva(tila);
    } else if( role == TositeSelausModel::TositeTyyppiRooli)
    {
        return tositeTyyppi;
    } else if( role == TositeSelausModel::TositeSarjaRooli) {
        return sarja;
    } else if( role == Qt::ForegroundRole && tila == Tosite::HYLATTY ) {
        // Hylätty / ei kirjata (esim. palkoissa jo kirjattu vakuutuslasku)
        return QBrush(QPalette().base().color().lightness() > 128 ? QColor(200, 0, 0) : QColor(255, 110, 110));
    } else if( role == Qt::BackgroundRole && sarake == TositeSelausModel::TASMAYS && avoimia() > 0 ) {
        // Yksikin täsmäämätön rivi = tosite ei ole täsmätty: vaaleanpunainen pohja
        return QBrush( QPalette().base().color().lightness() > 128 ? QColor(255, 226, 232) : QColor(95, 40, 52) );
    } else if( role == Qt::BackgroundRole && (tilioimatta || huomio) ) {
        if( QPalette().base().color().lightness() > 128) {
            return alternateColor ? QBrush(QColor(255, 200, 77)) : QBrush(QColor(255,209,102));
        } else {
            return alternateColor ? QBrush(QColor(204, 41, 0)) : QBrush(QColor(255,51,0));
        }
    } else if( role == Qt::BackgroundRole && hasTemporaryAccount ) {
        // DT (selvitettävät): violetti, sama kuin vientirivillä
        return QBrush( TositeViennit::dtVari() );
    } else if( role == Qt::BackgroundRole && hasElsewhereAccount ) {
        return QBrush( TositeViennit::dxVari() );
    }
    return QVariant();
}
