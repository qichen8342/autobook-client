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

#include "model/tositeviennit.h"
#include "selausmodel.h"

#include <QSqlQuery>
#include <QSqlError>
#include "db/kirjanpito.h"
#include "db/tositetyyppimodel.h"
#include "tositeselausmodel.h"

#include "model/eramap.h"
#include "raportti/selitesiivous.h"

#include "sqlite/sqlitemodel.h"
#include <QDebug>
#include <QPalette>
#include <utility>

// ★ 新增：按当前 UI 语言取科目名 & 监听语言切换
#include "kieli/kielet.h"
#include "maaritys/tilikartta.h"

SelausModel::SelausModel(QObject *parent) :
    QAbstractTableModel(parent)
{
    // ★ 语言切换后，轻量刷新“科目名称”这一列与表头文本，避免重建模型引发卡顿/循环
    if (Kielet::instanssi()) {
        connect(Kielet::instanssi(), &Kielet::kieliVaihtui,
                this, [this](const QString&) {
                    const int rows = rowCount(QModelIndex());
                    if (rows > 0) {
                        emit dataChanged(index(0, TILI),
                                         index(rows - 1, TILI),
                                         { Qt::DisplayRole });
                    }
                    const int cols = columnCount(QModelIndex());
                    if (cols > 0) {
                        emit headerDataChanged(Qt::Horizontal, 0, cols - 1);
                    }
                });
    }
}

int SelausModel::rowCount(const QModelIndex & /* parent */) const
{
    return rivit_.count();
}

QString SelausModel::tyyppiNimi(int tyyppi)
{
    switch(tyyppi) {
    case TositeTyyppi::MENO:
    case TositeTyyppi::SAAPUNUTVERKKOLASKU:    return tr("Menot");
    case TositeTyyppi::TULO:
    case TositeTyyppi::MYYNTILASKU:
    case TositeTyyppi::HYVITYSLASKU:
    case TositeTyyppi::MAKSUMUISTUTUS:         return tr("Myynti");
    case TositeTyyppi::KULULASKU:              return tr("Kulukorvaus");
    case TositeTyyppi::SIIRTO:
    case TositeTyyppi::MUISTIO:                return tr("Oikaisu");
    case TositeTyyppi::PALKKA:
    case TositeTyyppi::TUONTI:                 return tr("Palkat");
    case TositeTyyppi::PANKKITUONTI:
    case TositeTyyppi::TILIOTE:                return tr("Tiliote");
    default:                                   return QString();
    }
}

int SelausModel::columnCount(const QModelIndex & /* parent */) const
{
    return 13;
}

QVariant SelausModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if( role == Qt::TextAlignmentRole)
        return QVariant( Qt::AlignCenter | Qt::AlignVCenter);
    else if( role != Qt::DisplayRole)
        return QVariant();
    else if( orientation == Qt::Horizontal )
    {
        switch (section)
        {
        case TOSITE:
            return tr("Tosite");
        case PVM :
            return tr("Pvm");
        case TYYPPI:
            return tr("Laji");
        case TILI:
            return tr("Tili");
        case DEBET :
            return tr("Debet");
        case KREDIT:
            return tr("Kredit");
        case ALV:
            return tr("Alv");
        case KOHDENNUS:
            return tr("Kohdennus");
        case KUMPPANI:
            return tr("Asiakas/Toimittaja");
        case MATCHREASON:
            return tr("Syy");
        case SELITE:
            return tr("Selite");
        case TUOTTEET:
            return tr("Tuotteet");
        case TASMAYS:
            return tr("Täsmäytys");
        }
    }

    return QVariant( section + 1  );
}

QVariant SelausModel::data(const QModelIndex &index, int role) const
{
    if( !index.isValid() || index.row() < 0 || index.row() >= rivit_.count())
        return QVariant();

    return rivit_.at(index.row()).data(index.column(), role, index.row() % 2 == 1);
}

void SelausModel::lataaSqlite(SQLiteModel* sqlite, const QDate &alkaa, const QDate &loppuu, int tili)
{

    QString tilistr = tili > 0 ? QString(" AND tili=%1").arg(tili) : "";

    QString kysymys = QString("SELECT vienti.id AS id, vienti.pvm as pvm, vienti.tili as tili, debetsnt, kreditsnt, alvprosentti, alvkoodi, "
                    "selite, vienti.kohdennus as kohdennus, eraid, vienti.tosite as tosite_id, tosite.pvm as tosite_pvm, tosite.tunniste as tosite_tunniste,"
                    "tosite.tyyppi as tosite_tyyppi, tosite.sarja as tosite_sarja, "
                    "kumppani.nimi as kumppani_nimi, liitteita "
                    "FROM Vienti JOIN Tosite ON Vienti.tosite=Tosite.id "
                    "LEFT OUTER JOIN Kumppani ON Vienti.kumppani=kumppani.id "
                    "LEFT OUTER JOIN (SELECT tosite, COUNT(id) AS liitteita FROM Liite GROUP BY tosite) AS lq ON Tosite.id=lq.tosite "
                    "WHERE tila >= 100 AND Vienti.pvm BETWEEN '%1' AND '%2' %3 ORDER BY pvm")
            .arg(alkaa.toString(Qt::ISODate), loppuu.toString(Qt::ISODate), tilistr);

    beginResetModel();

    kaytetytTilit_.clear();
    rivit_.clear();

    QSqlQuery kysely( sqlite->tietokanta() );
    kysely.exec(kysymys);

    bool merkkauksia = kp()->kohdennukset()->merkkauksia();

    while(kysely.next()) {
        SelausRivi rivi(kysely, samakausi_, sqlite, merkkauksia);
        rivit_.append(rivi);
        kaytetytTilit_.insert(rivi.getTili());
    }

    endResetModel();

}

int SelausModel::tili(int rivi) const
{
    return rivit_[rivi].getTili();
}

QString SelausModel::etsiTeksti(int rivi) const
{
    return rivit_[rivi].getEtsi();
}

QList<int> SelausModel::tiliLista() const
{
    QList<int> lista = kaytetytTilit_.values();
    std::sort(lista.begin(), lista.end());
    return lista;
}

void SelausModel::lataa(const QDate &alkaa, const QDate &loppuu, int tili)
{
    samakausi_ = kp()->tilikausiPaivalle(alkaa).alkaa() == kp()->tilikausiPaivalle(loppuu).alkaa();
    tiliselaus_ = tili;

    if( kp()->yhteysModel()) {

        SQLiteModel* sqlite = qobject_cast<SQLiteModel*>( kp()->yhteysModel() );
        if( sqlite ) {
            lataaSqlite(sqlite, alkaa, loppuu, tili);
        } else if( !ladataan_ && kp()->yhteysModel()->onkoOikeutta(YhteysModel::TOSITE_SELAUS | YhteysModel::RAPORTIT | YhteysModel::TILINPAATOS)){
            KpKysely *kysely = kpk("/viennit");
            if(kysely) {
                kysely->lisaaAttribuutti("alkupvm", alkaa);
                kysely->lisaaAttribuutti("loppupvm", loppuu);
                if(tili > -1)
                    kysely->lisaaAttribuutti("tili", tili);
                connect( kysely, &KpKysely::vastaus, this, &SelausModel::tietoSaapuu);
                connect( kysely, &KpKysely::virhe, this, &SelausModel::latausVirhe);
                ladataan_ = true;

                kysely->kysy();
            }
        }
    }
    return;
}

void SelausModel::tietoSaapuu(QVariant *var)
{

    beginResetModel();
    kaytetytTilit_.clear();

    QVariantList lista = var->toList();
    rivit_.clear();

    for(const auto& item : std::as_const( lista ))
    {
        QVariantMap map = item.toMap();
        SelausRivi rivi(map, samakausi_);
        rivit_.append(rivi);
        kaytetytTilit_.insert(rivi.getTili());
    }

    endResetModel();
    ladataan_ = false;
}

void SelausModel::latausVirhe()
{
    ladataan_ = false;
}

SelausRivi::SelausRivi(const QVariantMap &data, bool samakausi)
{
    QVariantMap tosite = data.value("tosite").toMap();

    vientiId = data.value("id").toInt();
    tositeId = tosite.value("id").toInt();
    tositeTunnus = kp()->tositeTunnus(tosite.value("tunniste").toInt(),
                                      tosite.value("pvm").toDate(),
                                      tosite.value("sarja").toString(),
                                      samakausi);
    vertailuTunnus = kp()->tositeTunnus(tosite.value("tunniste").toInt(),
                                        tosite.value("pvm").toDate(),
                                        tosite.value("sarja").toString(),
                                        samakausi,
                                        true);
    pvm = data.value("pvm").toDate();
    tositeTyyppi = tosite.value("tyyppi").toInt();
    tili = data.value("tili").toInt();
    debet = data.value("debet").toString();
    kredit = data.value("kredit").toString();
    alvKoodi = data.value("alvkoodi").toInt();
    alvProsentti = data.value("alvprosentti").toDouble();
    kumppani = data.value("kumppani").toMap().value("nimi").toString();
    selite = katkaiseNayttoon(siivoaSelite(data.value("selite").toString(), kumppani, QString(), Kielet::instanssi()->uiKieli()));
    liitteita = data.value("liitteita").toInt();
    tasmaysKoodi = data.value("matchCode").toString();
    tasmaysSyy = data.value("matchReason").toString();
    tasmaysSyyTeksti = TositeViennit::tasmaysSyyTeksti(data);
    if( data.contains("abkStatus"))
        abkMerkinta = QVariantMap{{"abkStatus", data.value("abkStatus")}, {"abkStatusReason", data.value("abkStatusReason")}};
    eiTasmaysta = data.value("specialMarker1").toString().trimmed().compare(QStringLiteral("SM1"), Qt::CaseInsensitive) == 0;
    if( data.contains("items"))
        tuoteRivi.insert("items", data.value("items"));
    tuoteRivi.insert("selite", data.value("selite"));

    etsi = tositeTunnus + " " + kumppani + " " + selite;

    Kohdennus kohdennusObj =  kp()->kohdennukset()->kohdennus( data.value("kohdennus").toInt() );
    kohdennustyyppi = kohdennusObj.tyyppi();
    kohdennuskuvake = kohdennusObj.tyyppiKuvake();

    if(kohdennustyyppi)
       kohdennus = kohdennusObj.nimi();

    if( data.contains("merkkaukset")) {
        QStringList tagit;
        for( const auto& merkkausVar : data.value("merkkaukset").toList()) {
            tagit.append( kp()->kohdennukset()->kohdennus(merkkausVar.toInt()).nimi() );
        }
        if( !kohdennus.isEmpty())
            kohdennus.append(" ");
        kohdennus.append( tagit.join(", "));
    }
    EraMap era = data.value("era").toMap();
    if( era.eratyyppi() == EraMap::Lasku) {
        kohdennuskuvake = era.saldo() ? kp()->tositeTyypit()->kuvake( era.tositetyyppi() ) : QIcon(":/pic/lucide/check-green.svg");
        if( era.id() != data.value("id").toInt()) {
           if(!kohdennus.isEmpty())
                kohdennus.append(" ");
            kohdennus.append( kp()->tositeTunnus(era.tunniste(),
                                                 era.pvm(),
                                                 era.sarja(),
                                                 kp()->tilikaudet()->tilikausiPaivalle(era.pvm()).alkaa() == kp()->tilikaudet()->tilikausiPaivalle(pvm).alkaa() ));
        }
    } else if( era.eratyyppi() == EraMap::Asiakas) {
        kohdennuskuvake = QIcon(":/pic/lucide/user.svg");
    } else if( era.eratyyppi() == EraMap::Huoneisto) {
        kohdennuskuvake = QIcon(":/pic/lucide/building-2.svg");
        if(!kohdennus.isEmpty())
             kohdennus.append(" ");
        kohdennus.append(era.huoneistoNimi());
    }
}

SelausRivi::SelausRivi(QSqlQuery &data, bool samakausi, SQLiteModel *sqlite, bool merkkauksia)
{
    vientiId = data.value("id").toInt();
    tositeId = data.value("tosite_id").toInt();
    tositeTunnus = kp()->tositeTunnus(data.value("tosite_tunniste").toInt(),
                                      data.value("tosite_pvm").toDate(),
                                      data.value("tosite_sarja").toString(),
                                      samakausi);
    vertailuTunnus = kp()->tositeTunnus(data.value("tosite_tunniste").toInt(),
                                        data.value("tosite_pvm").toDate(),
                                        data.value("tosite_sarja").toString(),
                                        samakausi,
                                        true);
    pvm = data.value("pvm").toDate();
    tositeTyyppi = data.value("tosite_tyyppi").toInt();
    tili = data.value("tili").toInt();
    debet = data.value("debetsnt").toLongLong();
    kredit = data.value("kreditsnt").toLongLong();
    alvKoodi = data.value("alvkoodi").toInt();
    alvProsentti = data.value("alvprosentti").toDouble();
    kumppani = data.value("kumppani_nimi").toString();
    selite = katkaiseNayttoon(siivoaSelite(data.value("selite").toString(), kumppani, QString(), Kielet::instanssi()->uiKieli()));
    liitteita = data.value("liitteita").toInt();

    etsi = tositeTunnus + " " + kumppani + " " + selite;

    Kohdennus kohdennusObj = kp()->kohdennukset()->kohdennus(data.value("kohdennus").toInt());
    kohdennustyyppi = kohdennusObj.tyyppi();
    kohdennuskuvake = kohdennusObj.tyyppiKuvake();
    if(kohdennustyyppi)
       kohdennus = kohdennusObj.nimi();

    QSqlQuery apukysely( sqlite->tietokanta());
    if(merkkauksia) {

        apukysely.exec(QString("SELECT kohdennus FROM Merkkaus WHERE vienti=%1").arg(vientiId));
        QStringList tagit;
        while( apukysely.next()) {
            tagit.append( kp()->kohdennukset()->kohdennus(apukysely.value(0).toInt()).nimi() );
        }
        if( !tagit.isEmpty()) {
            if(!kohdennus.isEmpty())
                kohdennus.append(" ");
            kohdennus.append(tagit.join(", "));
        }
    }

    int eraid = data.value("eraid").toInt();
    if( eraid) {

        if( eraid != vientiId) {
            apukysely.exec(QString("SELECT Tosite.tyyppi, Tosite.tunniste, Tosite.sarja, Tosite.pvm AS pvm FROM Vienti JOIN Tosite ON Vienti.tosite=Tosite.id WHERE Vienti.id=%1").arg(eraid));
            if(apukysely.next()) {
                if(!kohdennus.isEmpty())
                    kohdennus.append(" ");
                kohdennuskuvake = kp()->tositeTyypit()->kuvake(apukysely.value("tyyppi").toInt());
                kohdennus.append( kp()->tositeTunnus(apukysely.value("tunniste").toInt(),
                                                     apukysely.value("pvm").toDate(),
                                                     apukysely.value("sarja").toString(),
                                                     kp()->tilikaudet()->tilikausiPaivalle(apukysely.value("pvm").toDate()).alkaa() == kp()->tilikaudet()->tilikausiPaivalle(pvm).alkaa() ));
            }
        }

        // Tarkistetaan saldo, onko maksettu
        apukysely.exec(QString("SELECT SUM(debetsnt), SUM(kreditsnt) FROM Vienti JOIN Tosite ON Vienti.tosite=Tosite.id WHERE eraid=%1 AND Tosite.tila >= 100").arg(eraid));
        if(apukysely.next() && apukysely.value(0).toLongLong() == apukysely.value(1).toLongLong())
            kohdennuskuvake = QIcon(":/pic/lucide/check-green.svg");
    }
}

QVariant SelausRivi::data(int sarake, int role, bool alternateColor) const
{
    if( sarake == SelausModel::MATCHREASON &&
        ( role == Qt::DisplayRole || role == Qt::EditRole || role == Qt::ToolTipRole ) ) {
        if( tasmaysSyy.isEmpty() ) return QVariant();
        if( role == Qt::ToolTipRole )
            return tasmaysSyyTeksti.split(QStringLiteral(" || ")).join(QStringLiteral("\n"));
        const QString lyhyt = TositeViennit::tasmaysSyyLyhyt(tasmaysSyy);
        return lyhyt.isEmpty() ? QVariant() : QVariant(lyhyt);
    }

    if( role == Qt::DisplayRole || role == Qt::EditRole)
    {
        switch (sarake)
        {
            case SelausModel::TOSITE:
                return role == Qt::EditRole ? vertailuTunnus : tositeTunnus;
            case SelausModel::PVM:
            if( role == Qt::DisplayRole)
                return pvm;
            else
                return QString("%1 %2").arg( pvm.toString(Qt::ISODate), vertailuTunnus );

            case SelausModel::TILI:
            {
                if( role==Qt::EditRole) {
                    return tili;
                } else if(tili) {
                    // 只用这个账套自己的科目名（按当前 UI 语言），不用
                    // Tilikartta 通用模板兜底。
                    const QString name = kp()->tilit()->nimi(tili);
                    return QString("%1 %2").arg(tili).arg(name);
                } else {
                    return QVariant();
                }

            }

            case SelausModel::DEBET:
            {
                if( role == Qt::EditRole)
                    return debet.cents();
                else
                    return debet.display(false);
            }

            case SelausModel::KREDIT:
            {

                if( role == Qt::EditRole)
                    return kredit.cents();
                else
                    return kredit.display(false);
            }

            case SelausModel::ALV:
            {
                if(alvProsentti)
                    return QString("%1 %").arg(alvProsentti,0,'f',1);
                else
                    return QString();
            }

            case SelausModel::SELITE:
                if( selite == kumppani )
                    return QVariant();
                else
                    return selite;

            case SelausModel::KUMPPANI: return kumppani;
            case SelausModel::TUOTTEET:
                if( role == Qt::EditRole) {
                    QStringList kaikki;
                    TositeViennit::tuotteetLyhyesti(tuoteRivi, 0, &kaikki);
                    return kaikki.join(", ");
                }
                return TositeViennit::tuotteetLyhyesti(tuoteRivi);

            case SelausModel::TYYPPI: return SelausModel::tyyppiNimi(tositeTyyppi);

            case SelausModel::KOHDENNUS : return kohdennus;

            case SelausModel::TASMAYS:
                // Lajittelua varten: täsmätty, ohitettu, ei tietoa
                if( role == Qt::EditRole)
                    return !tasmaysKoodi.isEmpty() ? 2 : ( eiTasmaysta ? 1 : 0 );
                if( !TositeViennit::abkTila(abkMerkinta).isEmpty())
                    return TositeViennit::abkTilaTeksti(TositeViennit::abkTila(abkMerkinta));
                return QVariant();
        }
    } else if( role == Qt::TextAlignmentRole)
    {
        if( sarake==SelausModel::KREDIT || sarake == SelausModel::DEBET || sarake == SelausModel::ALV)
            return QVariant(Qt::AlignRight | Qt::AlignVCenter);
        else
            return QVariant( Qt::AlignLeft | Qt::AlignVCenter);

    }
    else if( role == Qt::UserRole)
    {
        // UserRolena on tositeid, jotta selauksesta pääsee helposti tositteeseen
        return tositeId;
    } else if( role == SelausModel::EtsiRooli) {
        return etsi;
    }
    else if( role == Qt::DecorationRole && sarake == SelausModel::KOHDENNUS )
    {
        return QIcon(kohdennuskuvake);
    }
    else if( role == Qt::DecorationRole && sarake == SelausModel::PVM)
    {
        return kp()->tositeTyypit()->kuvake(tositeTyyppi);
    }
    else if( role == Qt::DecorationRole && sarake==SelausModel::TOSITE )
    {
        if( !tili)
            return QIcon(":/pic/lucide/circle-orange.svg");
        else if(  liitteita )
            return QIcon(":/pic/lucide/paperclip.svg");
        else
            return QIcon(":/pic/tyhja.png");
    }
    else if( role == Qt::ToolTipRole && sarake == SelausModel::TUOTTEET ) {
        QStringList kaikki;
        TositeViennit::tuotteetLyhyesti(tuoteRivi, 0, &kaikki);
        return kaikki.isEmpty() ? QVariant() : QVariant(kaikki.join(QChar('\n')));
    }
    else if( role == Qt::DecorationRole && sarake == SelausModel::TASMAYS ) {
        const QString tila = !tasmaysKoodi.isEmpty() ? QStringLiteral("matched")
                           : eiTasmaysta ? QStringLiteral("skipped") : QStringLiteral("none");
        if( tila == QLatin1String("none")) return QVariant();
        return TositeViennit::tasmaysKuvake(tila);
    }
    else if( role == Qt::ForegroundRole && sarake == SelausModel::TASMAYS && !TositeViennit::abkTila(abkMerkinta).isEmpty())
        return TositeViennit::abkTilaVari(TositeViennit::abkTila(abkMerkinta));
    else if( role == Qt::ToolTipRole && sarake == SelausModel::TASMAYS && !TositeViennit::abkTila(abkMerkinta).isEmpty())
        return TositeViennit::abkTilaVihje(abkMerkinta);
    else if( role == Qt::ToolTipRole && sarake == SelausModel::TASMAYS ) {
        if( tasmaysKoodi.isEmpty())
            return eiTasmaysta ? SelausModel::tr("Tälle riville ei tehdä pankkitäsmäytystä") : QVariant();
        const QStringList koodit = tasmaysKoodi.split(" || ");
        const QStringList syyt = tasmaysSyyTeksti.split(" || ");
        QStringList rivit;
        for( int i = 0; i < koodit.count(); i++ ) {
            QString r = koodit.at(i);
            if( i < syyt.count() && !syyt.at(i).isEmpty())
                r.append(QStringLiteral(" — ") + syyt.at(i));
            rivit << r;
        }
        return SelausModel::tr("Täsmätty tiliotetapahtumaan:") + QChar('\n') + rivit.join(QChar('\n'));
    }
    else if( role == Qt::DecorationRole && sarake==SelausModel::ALV) {
        return kp()->alvTyypit()->kuvakeKoodilla(alvKoodi);
    } else if( role == TositeSelausModel::TositeTyyppiRooli) {
        return tositeTyyppi;
    } else if(role == SelausModel::TiliRooli) {
        return tili;
    } else if(role == Qt::BackgroundRole && !tili) {
        if( QPalette().base().color().lightness() > 128) {
            return alternateColor ? QBrush(QColor(255, 200, 77)) : QBrush(QColor(255,209,102));
        } else {
            return alternateColor ? QBrush(QColor(204, 41, 0)) : QBrush(QColor(255,51,0));
        }

    }

    return QVariant();
}
