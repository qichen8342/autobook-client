#include "eranselvitysviennit.h"

#include "db/kirjanpito.h"
#include "db/tositetyyppimodel.h"
#include "raportti/selitesiivous.h"
#include "kieli/kielet.h"
#include <QPalette>

EranSelvitysViennit::EranSelvitysViennit(const QDate& alkuPvm, const QDate& loppuPvm, QObject *parent)
    : QAbstractTableModel(parent),
      alkuPvm_{ alkuPvm },
      loppuPvm_{ loppuPvm }
{
}

QVariant EranSelvitysViennit::headerData(int section, Qt::Orientation orientation, int role) const
{
    if( orientation == Qt::Horizontal && role == Qt::DisplayRole) {
        switch (section) {
        case PVM: return tr("Päivämäärä");
        case TOSITE: return tr("Tosite");
        case KUMPPANI: return tr("Asiakas/Toimittaja");
        case SELITE: return tr("Selite");
        case DEBET: return tr("Debet");
        case KREDIT: return tr("Kredit");
        }
    }
    return QVariant();
}

int EranSelvitysViennit::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return data_.count();
}

int EranSelvitysViennit::columnCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return 6;
}

QVariant EranSelvitysViennit::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= data_.count())
        return QVariant();

    QVariantMap map = data_.at(index.row()).toMap();

    if( role == Qt::DisplayRole || role == Qt::EditRole) {
        switch (index.column()) {
        case PVM:
            return role == Qt::DisplayRole ?
                map.value("pvm").toDate().toString("dd.MM.yyyy") :
                map.value("pvm").toDate().toString("yyyy-MM-dd");
        case TOSITE:
        {
            QVariantMap tositeMap = map.value("tosite").toMap();
            return tositeMap.value("sarja").toString() + tositeMap.value("tunniste").toString();
        }
        case SELITE:
            return katkaiseNayttoon(siivoaSelite(map.value("selite").toString(), map.value("kumppani").toMap().value("nimi").toString(),
                                 map.value("specialMarker1").toString(), Kielet::instanssi()->uiKieli()));
        case KUMPPANI:
            return map.value("kumppani").toMap().value("nimi").toString();
        case DEBET:
            return Euro(map.value("debet").toString()).display(false);
        case KREDIT:
            return Euro(map.value("kredit").toString()).display(false);
        }
    } else if( role == Qt::TextAlignmentRole && index.column() >= DEBET) {
        return Qt::AlignRight;
    } else if( role == TositeIdRooli) {
        return map.value("tosite").toMap().value("id").toInt();
    } else if( role == Qt::DecorationRole && index.column() == PVM) {
        const QDate pvm = map.value("pvm").toDate();
        if( pvm.isValid() && pvm <= kp()->tilitpaatetty())
            return QIcon(":/pic/lucide/lock-gray.svg");
        else
            return QIcon(":/pic/tyhja.png");
    } else if( role == Qt::DecorationRole && index.column() == TOSITE) {
        const int tositeTyyppi = map.value("tosite").toMap().value("tyyppi").toInt();
        return kp()->tositeTyypit()->kuvake(tositeTyyppi);
    } else if( role == Qt::DecorationRole && index.column() == SELITE &&
               map.value("specialMarker1").toString().trimmed().compare("SM1", Qt::CaseInsensitive) == 0) {
        // Taustajarjestelma (ABK) on merkinnyt tamman viennin niin, ettei
        // sita oteta mukaan automaattiseen pankkitiliotteen kohdistukseen --
        // vain nayttoa varten, ei muuteta mitaan.
        return QIcon(":/pic/lucide/lock-gray.svg");
    } else if( role == Qt::ToolTipRole && index.column() == SELITE &&
               map.value("specialMarker1").toString().trimmed().compare("SM1", Qt::CaseInsensitive) == 0) {
        return tr("Tämä vienti on merkitty niin, ettei sitä oteta mukaan automaattiseen pankin tiliotteen kohdistukseen.");
    } else if( role == Qt::BackgroundRole) {
        const QDate pvm = map.value("pvm").toDate();
        if( pvm < alkuPvm_ || pvm > loppuPvm_)
            return QPalette().brush(QPalette::AlternateBase);
    } else if( role == VientiMapRooli) {
        return map;
    } else if( role == PvmRooli) {
        return map.value("pvm").toDate();
    } else if( role == VientiIdRooli) {
        return map.value("id").toInt();
    }

    return QVariant();
}

void EranSelvitysViennit::load(int tili, int eraid)
{
    KpKysely* kysely = kpk("/viennit");
    kysely->lisaaAttribuutti("tili", tili);
    kysely->lisaaAttribuutti("era", eraid);
    connect( kysely, &KpKysely::vastaus, this, &EranSelvitysViennit::dataSaapuu);
    connect( kysely, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
        qWarning() << "EranSelvitysViennit: vientien haku epäonnistui" << koodi << selitys;
    });
    kysely->kysy();
}

void EranSelvitysViennit::clear()
{
    beginResetModel();
    data_.clear();
    endResetModel();
}

void EranSelvitysViennit::dataSaapuu(QVariant *data)
{
    beginResetModel();
    data_ = data->toList();
    endResetModel();
}
