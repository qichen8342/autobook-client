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

#include "tilityyppimodel.h"
#include "kieli/kielet.h"
#include <QObject>

TiliTyyppi::TiliTyyppi(int otsikkotaso)
    : luonne_( TiliLaji::OTSIKKO), otsikkotaso_(otsikkotaso)
{
    tyyppikoodi_ = QString("H%1").arg(otsikkotaso);
    // Säilytetään suomenkielinen avain sellaisenaan -- kuvaus() kääntää sen
    // vasta kutsuhetkellä nykyiselle sisältökielelle (ks. kuvaus()).
    kuvaus_ = QStringLiteral("Otsikko %1").arg(otsikkotaso);
}

TiliTyyppi::TiliTyyppi(QString tyyppikoodi, QString kuvaus, TiliLaji::TiliLuonne luonne, bool uniikki)
    : tyyppikoodi_(tyyppikoodi), kuvaus_(kuvaus), luonne_(luonne), otsikkotaso_(0), uniikki_(uniikki)
{
}

QString TiliTyyppi::kuvaus() const
{
    return Kielet::instanssi() ? Kielet::instanssi()->kaanna(kuvaus_) : kuvaus_;
}

bool TiliTyyppi::onko(TiliLaji::TiliLuonne luonnetta) const
{
    return ( luonne_ & luonnetta ) == luonnetta;
}

TilityyppiModel::TilityyppiModel(QObject *parent)
    : QAbstractListModel(parent)
{
    // Suomenkieliset avaimet säilytetään sellaisenaan -- kuvaus() kääntää ne
    // vasta kutsuhetkellä nykyiselle SISÄLTÖkielelle (kp()->kaanna(), samoin
    // kuin tilien nimet), ei käyttöliittymän kielelle. Aiemmin tässä oli
    // QObject::tr(), joka käännettiin kertaalleen mallin rakennushetkellä --
    // teksti jäi jumiin siihen kieleen eikä päivittynyt myöhemmin tehdyn
    // kielenvaihdon (kummankaan, käyttöliittymän tai sisältökielen) mukana.
    lisaa(TiliTyyppi("A",   QStringLiteral("Vastaavaa"),                                   TiliLaji::VASTAAVAA));
    lisaa(TiliTyyppi("APM", QStringLiteral("Poistokelpoinen omaisuus menojäännöspoisto"),  TiliLaji::MENOJAANNOSPOISTO));
    lisaa(TiliTyyppi("APT", QStringLiteral("Poistokelpoinen omaisuus tasapoistolla"),      TiliLaji::TASAERAPOISTO));
    lisaa(TiliTyyppi("AS",  QStringLiteral("Saatavaa"),                                    TiliLaji::SAATAVA));
    lisaa(TiliTyyppi("AO",  QStringLiteral("Myyntisaatavat"),                              TiliLaji::MYYNTISAATAVA));
    lisaa(TiliTyyppi("AJ",  QStringLiteral("Siirtosaamiset"),                              TiliLaji::SIIRTOSAATAVA));
    lisaa(TiliTyyppi("AL",  QStringLiteral("Arvonlisäverosaatava"),                        TiliLaji::ALVSAATAVA, true));
    lisaa(TiliTyyppi("ALM", QStringLiteral("Maksuperusteisen alv:n kohdentamaton saatava"),TiliLaji::KOHDENTAMATONALVSAATAVA, true));
    lisaa(TiliTyyppi("AV",  QStringLiteral("Verosaatava"),                                 TiliLaji::VEROSAATAVA, true));
    lisaa(TiliTyyppi("ARK", QStringLiteral("Käteisvarat"),                                 TiliLaji::KATEINEN));
    lisaa(TiliTyyppi("ARP", QStringLiteral("Pankkitili"),                                  TiliLaji::PANKKITILI));

    lisaa(TiliTyyppi("B",   QStringLiteral("Vastattavaa"),                                 TiliLaji::VASTATTAVAA));
    lisaa(TiliTyyppi("BE",  QStringLiteral("Edellisten tilikausien voitto/tappio"),        TiliLaji::EDELLISTENTULOS, true));
    lisaa(TiliTyyppi("T",   QStringLiteral("Tilikauden tulos"),                            TiliLaji::KAUDENTULOS, true));
    lisaa(TiliTyyppi("BS",  QStringLiteral("Velat"),                                       TiliLaji::VELKA));
    lisaa(TiliTyyppi("BSP", QStringLiteral("Luottotili"),                                  TiliLaji::VELKATILI));
    lisaa(TiliTyyppi("BO",  QStringLiteral("Ostovelat"),                                   TiliLaji::OSTOVELKA));
    lisaa(TiliTyyppi("BJ",  QStringLiteral("Siirtovelat"),                                 TiliLaji::SIIRTOVELKA));
    lisaa(TiliTyyppi("BL",  QStringLiteral("Arvonlisäverovelka"),                          TiliLaji::ALVVELKA, true));
    lisaa(TiliTyyppi("BLM", QStringLiteral("Maksuperusteisen alv:n kohdentamaton velka"),  TiliLaji::KOHDENTAMATONALVVELKA, true));
    lisaa(TiliTyyppi("BV",  QStringLiteral("Verovelka"),                                   TiliLaji::VEROVELKA, true));
    lisaa(TiliTyyppi("BY",  QStringLiteral("Yksityistilit"),                               TiliLaji::VASTATTAVAA));

    lisaa(TiliTyyppi("C",   QStringLiteral("Tulot"),                                       TiliLaji::TULO));
    lisaa(TiliTyyppi("CL",  QStringLiteral("Liikevaihtotulo (myynti)"),                    TiliLaji::LVTULO));
    lisaa(TiliTyyppi("CZ",  QStringLiteral("Verottomat tulot"),                            TiliLaji::TULO));
    lisaa(TiliTyyppi("CLZ", QStringLiteral("Veroton myynti"),                              TiliLaji::LVTULO));

    lisaa(TiliTyyppi("D",   QStringLiteral("Menot"),                                       TiliLaji::MENO));
    lisaa(TiliTyyppi("DP",  QStringLiteral("Poistot"),                                     TiliLaji::POISTO));
    lisaa(TiliTyyppi("DZ",  QStringLiteral("Vähennyskelvottomat menot"),                   TiliLaji::MENO));
    lisaa(TiliTyyppi("DH",  QStringLiteral("Puoliksi vähennyskelpoiset menot"),            TiliLaji::MENO));
    lisaa(TiliTyyppi("DPZ", QStringLiteral("Vähennyskelvottomat poistot"),                 TiliLaji::POISTO));

    lisaa(TiliTyyppi("DVE", QStringLiteral("Ennakkoverot"),                                TiliLaji::MENO));
    lisaa(TiliTyyppi("DT",  QStringLiteral("Väliaikainen tili"),                           TiliLaji::MENO));
    lisaa(TiliTyyppi("DX",  QStringLiteral("Kirjattu muualla"),                            TiliLaji::MENO));
}

int TilityyppiModel::rowCount(const QModelIndex & /* parent */) const
{
    return tyypit.count();
}

QVariant TilityyppiModel::data(const QModelIndex &index, int role) const
{
    if( !index.isValid())
        return QVariant();

    TiliTyyppi tyyppi = tyypit.value( index.row());

    if( role == KuvausRooli || role == Qt::DisplayRole)
        return tyyppi.kuvaus();
    else if( role == KoodiRooli )
        return tyyppi.koodi();
    else if( role == LuonneRooli )
        return tyyppi.luonne();
    else if( role == UniikkiRooli)
        return tyyppi.onkoUniikki();

    return QVariant();
}

TiliTyyppi TilityyppiModel::tyyppiKoodilla(const QString& koodi)
{
    if( koodi.startsWith('H'))
    {
        // Otsikko
        return TiliTyyppi( koodi.mid(1).toInt());
    }

    foreach (TiliTyyppi tyyppi, tyypit) {
        if( tyyppi.koodi() == koodi )
            return tyyppi;
    }
    return TiliTyyppi(koodi);
}

void TilityyppiModel::lisaa(const TiliTyyppi& tyyppi)
{
    tyypit.append(tyyppi);
}
