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

#include "verotyyppimodel.h"

#include "db/kirjanpito.h"

#include "kieli/kielet.h"

#include <QComboBox>
#include <QAbstractItemView>
#include <QScrollBar>
#include <QTimer>   // 为了监听语言变化


VeroTyyppi::VeroTyyppi(AlvKoodi::Koodi uKoodi, const QString &uSelite, const QString &uKuvake, bool uNollalaji)
    : koodi(uKoodi), selite(uSelite), kuvake( QIcon(uKuvake)), nollalaji(uNollalaji)
{

}

VerotyyppiModel::VerotyyppiModel(QObject *parent)
    : QAbstractListModel(parent)
{
    buildTypes();  // 首次填充

    // 语言改变 => 重新生成（tr() 会用新的翻译）
    if (auto *K = Kielet::instanssi()) {
        connect(K, &Kielet::kieliVaihtui, this, [this](const QString&){
            beginResetModel();
            tyypit.clear();
            buildTypes();
            endResetModel();
        });
    }
}

// 新增：把原来构造函数中的 append 全部搬到这里，并把文字包进 tr()
void VerotyyppiModel::buildTypes()
{
    tyypit.append( VeroTyyppi(AlvKoodi::EIALV,                  tr("Veroton"),                                ":/pic/tyhja.png", true));
    tyypit.append( VeroTyyppi(AlvKoodi::MYYNNIT_NETTO,          tr("Verollinen myynti (netto)"),              ":/pic/netto-m.svg"));
    tyypit.append( VeroTyyppi(AlvKoodi::OSTOT_NETTO,            tr("Verollinen osto (netto)"),                ":/pic/netto-s.svg"));
    tyypit.append( VeroTyyppi(AlvKoodi::MAKSUPERUSTEINEN_MYYNTI,tr("Verollinen myynti (maksuperusteinen alv)"),":/pic/lucide/euro.svg"));
    tyypit.append( VeroTyyppi(AlvKoodi::MAKSUPERUSTEINEN_OSTO,  tr("Verollinen osto (maksuperusteinen alv)"),  ":/pic/lucide/euro.svg"));
    tyypit.append( VeroTyyppi(AlvKoodi::ENNAKKOLASKU_MYYNTI,    tr("Ennakkolasku (myynti)"),                  ":/pic/lucide/receipt.svg"));
    tyypit.append( VeroTyyppi(AlvKoodi::MYYNNIT_BRUTTO,         tr("Verollinen myynti (brutto)"),             ":/pic/brutto-m.svg"));
    tyypit.append( VeroTyyppi(AlvKoodi::OSTOT_BRUTTO,           tr("Verollinen osto (brutto)"),               ":/pic/brutto-s.svg"));
    tyypit.append( VeroTyyppi(AlvKoodi::ALV0,                   tr("Nollaverokannan alainen myynti"),         ":/pic/lucide/percent.svg", true));
    tyypit.append( VeroTyyppi(AlvKoodi::MYYNNIT_MARGINAALI,     tr("Voittomarginaalijärjestelmä, myynti"),    ":/pic/marginaali-line.svg"));
    tyypit.append( VeroTyyppi(AlvKoodi::OSTOT_MARGINAALI,       tr("Voittomarginaalijärjestelmä, osto"),      ":/pic/marginaali-line.svg"));
    tyypit.append( VeroTyyppi(AlvKoodi::YHTEISOMYYNTI_TAVARAT,  tr("Tavaroiden yhteisömyynti"),               ":/pic/tavarat-line.svg", true));
    tyypit.append( VeroTyyppi(AlvKoodi::YHTEISOMYYNTI_PALVELUT, tr("Palveluiden yhteisömyynti"),              ":/pic/palvelut-line.svg", true));
    tyypit.append( VeroTyyppi(AlvKoodi::YHTEISOHANKINNAT_TAVARAT,tr("Tavaroiden yhteisöhankinnat"),            ":/pic/tavarat-line.svg"));
    tyypit.append( VeroTyyppi(AlvKoodi::YHTEISOHANKINNAT_PALVELUT,tr("Palveluiden yhteisöhankinnat"),          ":/pic/palvelut-line.svg"));
    tyypit.append( VeroTyyppi(AlvKoodi::MAAHANTUONTI,           tr("Tavaroiden maahantuonti EU:n ulkopuolelta"),":/pic/laiva-line.svg"));
    tyypit.append( VeroTyyppi(AlvKoodi::MAAHANTUONTI_VERO,      tr("Tavaroiden maahantuonti, veron kirjaus"), ":/pic/laiva-line.svg"));
    tyypit.append( VeroTyyppi(AlvKoodi::MAAHANTUONTI_PALVELUT,  tr("Palveluostot EU:n ulkopuolelta"),         ":/pic/globe-line.svg"));
    tyypit.append( VeroTyyppi(AlvKoodi::RAKENNUSPALVELU_MYYNTI, tr("Rakennuspalveluiden myynti"),             ":/pic/vasara-line.svg", true));
    tyypit.append( VeroTyyppi(AlvKoodi::RAKENNUSPALVELU_OSTO,   tr("Rakennuspalveluiden osto"),               ":/pic/vasara-line.svg"));
    tyypit.append( VeroTyyppi(AlvKoodi::MAKSETTAVAALV,          tr("Maksettavan arvonlisäveron tilitys"),     ":/pic/vero.png", true));
    tyypit.append( VeroTyyppi(AlvKoodi::TILITYS,                tr("Tekninen kirjaus"),                       ":/pic/vero.png", true));
    tyypit.append( VeroTyyppi(AlvKoodi::VAHENNYSKELVOTON,       tr("Vähennyskelvottoman oston veron osuus"),  ":/pic/vero.png", true));
}



int VerotyyppiModel::rowCount(const QModelIndex & /*parent */) const
{
    return tyypit.count();
}

QVariant VerotyyppiModel::data(const QModelIndex &index, int role) const
{
    if( !index.isValid())
        return QVariant();

    VeroTyyppi tyyppi = tyypit.value(index.row());

    if( role == Qt::DisplayRole || role == SeliteRooli)
        return kp()->kaanna(tyyppi.selite);
    else if( role == KoodiRooli)
        return tyyppi.koodi;
    else if( role == KoodiTekstiRooli )
        return QString::number(tyyppi.koodi);
    else if( role == Qt::DecorationRole)
        return tyyppi.kuvake;
    else if( role == NollaLajiRooli)
        return tyyppi.nollalaji;

    return QVariant();
}

QString VerotyyppiModel::seliteKoodilla(int koodi, const QString& kieli) const
{    

    foreach (VeroTyyppi tyyppi, tyypit)
    {
        if( tyyppi.koodi == koodi)
            return tulkkaa(tyyppi.selite, kieli);
    }
    return QString();
}

QString VerotyyppiModel::yhdistelmaSeliteKoodilla(int koodi, const QString& kieli) const
{
    if( koodi / 100 == 1)
        return tulkkaa("VERON MÄÄRÄ %1", kieli).arg( seliteKoodilla(koodi % 100, kieli) );
    else if( koodi / 100 == 2)
        return tulkkaa("VÄHENNYKSEN MÄÄRÄ %1", kieli).arg( seliteKoodilla(koodi % 100, kieli));
    else if( koodi / 100 == 4)
        return tulkkaa("KOHDENTAMATON MAKSUPERUSTEINEN %1", kieli).arg(seliteKoodilla(koodi % 100, kieli));
    else
        return seliteKoodilla( koodi , kieli);
}

QIcon VerotyyppiModel::kuvakeKoodilla(int koodi) const
{
    if( koodi < AlvKoodi::MAKSETTAVAALV)
        koodi = koodi % 100;

    foreach (VeroTyyppi tyyppi, tyypit)
    {
        if( tyyppi.koodi == koodi)
            return tyyppi.kuvake;
    }
    return QIcon();
}

bool VerotyyppiModel::nollaTyyppi(int koodi) const
{
    foreach (VeroTyyppi tyyppi, tyypit)
    {
        if( tyyppi.koodi == koodi)
            return tyyppi.nollalaji;
    }
    return false;
}

void VerotyyppiModel::sovitaCombo(QComboBox *combo, int merkkeja)
{
    if( !combo ) return;
    if( merkkeja > 0 ) {
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        combo->setMinimumContentsLength(merkkeja);
    }
    combo->view()->setTextElideMode(Qt::ElideNone);

    auto paivita = [combo] {
        QAbstractItemView* view = combo->view();
        const QFontMetrics fm(view->font());
        int leveys = 0;
        for( int i = 0; i < combo->count(); i++)
            leveys = qMax(leveys, fm.horizontalAdvance(combo->itemText(i)));
        // kuvake + reunukset + mahdollinen vierityspalkki
        leveys += combo->iconSize().width() + 4 * view->frameWidth() + 24
                + view->verticalScrollBar()->sizeHint().width();
        view->setMinimumWidth(leveys);
        combo->setToolTip(combo->currentText());
    };
    // Malli muuttuu suodatuksessa ja kielen vaihtuessa: lasketaan uudelleen
    // vasta kun muutos on valmis (yksi laskenta per tapahtumasarja)
    auto ajasta = [combo, paivita] { QTimer::singleShot(0, combo, paivita); };
    QAbstractItemModel* malli = combo->model();
    connect( malli, &QAbstractItemModel::rowsInserted, combo, ajasta);
    connect( malli, &QAbstractItemModel::rowsRemoved, combo, ajasta);
    connect( malli, &QAbstractItemModel::modelReset, combo, ajasta);
    connect( malli, &QAbstractItemModel::layoutChanged, combo, ajasta);
    connect( malli, &QAbstractItemModel::dataChanged, combo, ajasta);
    connect( combo, &QComboBox::currentIndexChanged, combo, [combo] {
        combo->setToolTip(combo->currentText()); });
    paivita();
}
