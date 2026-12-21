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

#include "kieli/kielet.h"
#include "raportti/raporttirivi.h"
#include <QSqlQuery>

#include "alvilmoitustenmodel.h"
#include "db/kirjanpito.h"

#include "verovarmennetila.h"
#include "alvkaudet.h"

#include "pilvi/pilvimodel.h"
#include <utility>
#include <algorithm>
#include <QTimeZone>
#include <QColor>
#include <QFont>

AlvIlmoitustenModel::AlvIlmoitustenModel(QObject *parent)
    : QAbstractTableModel(parent),
      varmenneTila_{new VeroVarmenneTila(this)},
      kaudet_{new AlvKaudet(this)}
{
    connect( varmenneTila_, &VeroVarmenneTila::kaytossa, kaudet_, &AlvKaudet::haeKaudet);
    connect( kaudet_, &AlvKaudet::haettu, this, &AlvIlmoitustenModel::kaudetPaivitetetty);
}

int AlvIlmoitustenModel::rowCount(const QModelIndex &/*parent*/) const
{
    return rivit_.count();
}

const AlvIlmoitustenModel::AlvIlmoitusTieto& AlvIlmoitustenModel::rivinTieto(int rivi) const
{
    const int i = rivit_.at(rivi);
    return i >= 0 ? ilmoitukset_.at(i) : vainVerolla_.at(-i - 1);
}

void AlvIlmoitustenModel::rakennaRivit()
{
    // Periods filed with the Tax Administration but without any AutoBook
    // calculation used to vanish from the list (the period picker said
    // "filed", yet the list had no row). Not counted in onkoIlmoitettu()
    // or any other check: these rows are display-only.
    vainVerolla_.clear();
    QDate raja;
    for( const QDate& pvm : { kp()->asetukset()->pvm("TilinavausPvm"), kp()->asetukset()->pvm("SiirtosaldoPvm"),
                              kp()->asetukset()->pvm("AlvAlkaa").isValid() ? kp()->asetukset()->pvm("AlvAlkaa").addDays(-1) : QDate() })
        if( pvm.isValid() && ( !raja.isValid() || pvm > raja))
            raja = pvm;
    for( const AlvKausi& kausi : kaudet_->kaudet()) {
        const bool verolla = kausi.vaihe() == AlvKausi::ILMOITETTU ||
                             kausi.tila() == AlvKausi::KASITELTY || kausi.tila() == AlvKausi::KASITTELYSSA;
        if( !verolla || !kausi.loppupvm().isValid() || viimeisinPaivalle(kausi.loppupvm()))
            continue;
        if( raja.isValid() && kausi.loppupvm() <= raja)
            continue;       // before the switch to AutoBook: belongs to the previous system
        vainVerolla_.append(AlvIlmoitusTieto(kausi.alkupvm(), kausi.loppupvm()));
    }

    rivit_.clear();
    for( int i = 0; i < ilmoitukset_.count(); ++i) rivit_.append(i);
    for( int i = 0; i < vainVerolla_.count(); ++i) rivit_.append(-i - 1);
    // Newest period first, within a period newest return first
    std::stable_sort(rivit_.begin(), rivit_.end(), [this](int a, int b) {
        const AlvIlmoitusTieto& ta = a >= 0 ? ilmoitukset_.at(a) : vainVerolla_.at(-a - 1);
        const AlvIlmoitusTieto& tb = b >= 0 ? ilmoitukset_.at(b) : vainVerolla_.at(-b - 1);
        if( ta.paattyy() != tb.paattyy())
            return ta.paattyy() > tb.paattyy();
        return ta.tositeId() > tb.tositeId();
    });
}

int AlvIlmoitustenModel::columnCount(const QModelIndex &/*parent*/) const
{
    return 6;
}

QVariant AlvIlmoitustenModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if( role == Qt::TextAlignmentRole)
    {
            return QVariant( Qt::AlignCenter | Qt::AlignVCenter);
    }
    else if( orientation == Qt::Horizontal && role == Qt::DisplayRole)
    {
        switch (section) {
        case ALKAA:
            return tr("Alkaa");
        case PAATTYY:
            return tr("Päättyy");
        case ERAPVM:
            return tr("Eräpäivä");
        case VERO:
            return tr("Maksettava vero");
        case TILA:
            return tr("Ilmoituksen tila");
        case VEROTARKISTUS:
            return tr("Verohallinnon tiedot");
        }
    }
    return QVariant();
}

QVariant AlvIlmoitustenModel::data(const QModelIndex &index, int role) const
{
    if( !index.isValid())
    {
        return QVariant();
    }

    if( index.row() >= rivit_.count())
        return QVariant();
    const AlvIlmoitusTieto tieto = rivinTieto(index.row());

    if( vainVerollaRivi(index.row()) ) {
        // Filed elsewhere: dates, status text and the Tax Administration figures only
        const QVariantMap check = veroCheckKausi_.value(tieto.paattyy());
        if( role == Qt::DisplayRole ) {
            switch (index.column()) {
            case ALKAA: return tieto.alkaa();
            case PAATTYY: return tieto.paattyy();
            case ERAPVM: return erapaiva(tieto.paattyy());
            case VERO: return QString();
            case TILA: {
                const QString info = kaudet_->kausi(tieto.paattyy()).tilaInfo();
                const QString t = tr("Ei laskelmaa AutoBookissa");
                return info.isEmpty() ? t : t + QStringLiteral(" · ") + info;
            }
            case VEROTARKISTUS:
                if( !check.value("veroTotal").isNull())
                    return Euro::fromDouble(check.value("veroTotal").toDouble()).display();
                return check.value("message").toString();
            }
        } else if( role == Qt::ToolTipRole )
            return tr("Verohallinnon kausitiedoissa tämä kausi on merkitty ilmoitetuksi, mutta AutoBookissa sille ei ole laskelmaa. "
                      "Tee kaudelle laskelma, niin sitä voi verrata Verohallinnon tietoihin.")
                   + ( check.isEmpty() ? QString() : QStringLiteral("\n\n") + veroCheckTyokaluvihje(check));
        else if( role == Qt::DecorationRole && index.column() == TILA )
            return QIcon(":/pic/lucide/circle-alert-amber.svg");
        else if( role == Qt::ForegroundRole && index.column() == TILA )
            return QColor(Qt::gray);
        else if( role == Qt::TextAlignmentRole )
            return QVariant( Qt::AlignLeft | Qt::AlignVCenter);
        else if( role == TositeIdRooli ) return 0;
        else if( role == PaattyyRooli ) return tieto.paattyy();
        else if( role == AlkaaRooli ) return tieto.alkaa();
        else if( role == EraPvmRooli ) return erapaiva(tieto.paattyy());
        else if( role == LahetettyRooli || role == KorvattuRooli || role == PoikkeaaRooli || role == KorjattavanaRooli )
            return false;
        else if( role == VeroCheckRooli ) return check;
        else if( role == FilingIdRooli ) return 0;
        else if( role == MapRooli ) return QVariantMap();
        return QVariant();
    }

    if( role == Qt::DisplayRole )
    {
        switch (index.column()) {
        case ALKAA:
            return tieto.alkaa();
        case PAATTYY:
            return tieto.paattyy();
        case ERAPVM:
            return erapaiva( tieto.paattyy() );
        case VERO:
            return tieto.maksettava().display();
        case TILA: {
                AlvKausi kausi = kaudet_->kausi(tieto.paattyy());
                // Erotellaan sähköisesti lähetetty ilmoitus pelkästä kirjatusta
                // laskelmasta -- molemmat lukitsevat kauden
                // Kellonaika mukaan, jotta saman päivän korjaukset erottuvat
                QString lahetys = tieto.lahetetty()
                        ? tr("Lähetetty Verohallintoon %1").arg(aikaleima(tieto.apiPvm())).trimmed()
                        : tr("Vain laskelma, ei lähetetty sähköisesti");
                const QString versio = versioTeksti(tieto);
                if( !versio.isEmpty())
                    lahetys = versio + QStringLiteral(" · ") + lahetys;
                else if( tieto.korjaus())
                    lahetys = tr("Korjaus (erotus)") + QStringLiteral(" · ") + lahetys;

                // Jos samalle kaudelle on tehty myöhempi korjaus, tämä rivi
                // ei enää ole voimassa -- kerrotaan käyttäjälle, jotta vanhaa
                // lukua ei luulla lopulliseksi.
                const AlvIlmoitusTieto* korvaava = korvaavaKorjaus(tieto);
                if( korvaava ) {
                    const QDateTime korvaavaPvm = korvaava->lahetetty() ? korvaava->apiPvm() : korvaava->ilmoitettu();
                    lahetys = lahetys + QStringLiteral(" · ") +
                            tr("Korvattu korjauksella %1").arg(aikaleima(korvaavaPvm));
                } else if( tieto.poikkeaa() ) {
                    // Palvelin laskee tämän vain kauden viimeisimmälle
                    // ilmoitukselle, kun kausi ei ole korjattavana.
                    lahetys = tr("Kirjanpito muuttunut, tarvitaan korjausilmoitus") +
                            ( tieto.poikkeavatKentat().isEmpty() ? QString()
                              : QStringLiteral(" (") + tieto.poikkeavatKentat().join(", ") + QStringLiteral(")") ) +
                            QStringLiteral(" · ") + lahetys;
                } else if( tieto.korjattavana() ) {
                    // Kausi avattu korjattavaksi: tositteita voi muokata, kunnes
                    // korvaava ilmoitus lähetetään tai korjaus perutaan.
                    lahetys = tr("Korjattavana") + QStringLiteral(" · ") + lahetys;
                }

                QString info;
                if( kausi.tila() == AlvKausi::PUUTTUVA && tieto.ilmoitettu().isValid() && !tieto.lahetetty()) {
                    info = tr("Ilmoitettu %1").arg(tieto.ilmoitettu().toString("dd.MM.yyyy"));
                } else {
                    info = kausi.tilaInfo();
                }
                return info.isEmpty() ? lahetys : lahetys + QStringLiteral(" · ") + info;
            }
        case VEROTARKISTUS: {
                // Palvelin vertaa myös kaudet, joita ei ole lähetetty
                // AutoBookista (esim. annettu OmaVerossa), jos Verohallinnolta
                // saadaan kauden tiedot. Lähettämättömälle ilman tulosta ei
                // näytetä "ei tarkistettu" -tekstiä.
                const QVariantMap check = veroCheck(tieto);
                // Korvattua ilmoitusta ei enää verrata (palvelin merkitsee
                // sen superseded, jos sillä on filing-rivi; muuten tyhjä)
                if( check.isEmpty())
                    return tieto.lahetetty() && !korvaavaKorjaus(tieto) ? tr("Ei vielä tarkistettu") : QString();
                // Verohallinnon ilmoittama maksettava vero (kenttä 308), kun
                // Verohallinnolla on kauden ilmoitus; napsautus avaa PDF:n.
                // Palvelimen valmiiksi lokalisoitu viesti on työkaluvihjeessä.
                // Poikkeavat kentät samalle riville summan perään, kukin
                // erotuksineen (Verohallinto - kirjanpito), esim.
                // "-138,18 € · 307 kenttä -4,58 € · 308 kenttä +0,44 €"
                // Kenttä 308 (maksettava vero) on itse kokonaissumma, ei erillinen
                // poikkeama: se näytetään summan erotuksena, ja syiksi listataan
                // vain muut poikkeavat kentät. Aiemmin 308 oli listassa muiden
                // rinnalla, ja erotukset näyttivät "ei täsmäävän" summaan.
                auto merkki = [](const Euro& e) {
                    return (e.cents() > 0 ? QStringLiteral("+") : QString()) + e.display();
                };
                // Verokannat kauden alkupäivän mukaan: yleinen 24 % -> 25,5 %
                // 1.9.2024, alennettu 14 % -> 13,5 % 1.1.2026.
                const QDate kaudenAlku = tieto.alkaa();
                auto kentanNimi = [kaudenAlku](const QString& kentta) {
                    if( kentta == QStringLiteral("301"))
                        return kaudenAlku < QDate(2024, 9, 1) ? tr("vero 24 %") : tr("vero 25,5 %");
                    if( kentta == QStringLiteral("302"))
                        return kaudenAlku < QDate(2026, 1, 1) ? tr("vero 14 %") : tr("vero 13,5 %");
                    if( kentta == QStringLiteral("303")) return tr("vero 10 %");
                    if( kentta == QStringLiteral("307")) return tr("vähennettävä vero");
                    return QString();
                };
                QStringList syyt;
                QString summa;
                QString kokonaisero;
                for( const QVariant& v : check.value("differences").toList()) {
                    const QVariantMap ero = v.toMap();
                    const QString kentta = ero.value("field").toString();
                    const Euro vero = Euro::fromDouble(ero.value("vero").toDouble());
                    bool numero = false;
                    kentta.toInt(&numero);
                    if( !numero) {
                        syyt << kentta;     // esim. periodMonths: ei euromäärää
                        continue;
                    }
                    const Euro e = vero - Euro::fromDouble(ero.value("ours").toDouble());
                    if( kentta == QStringLiteral("308")) {
                        summa = vero.display();
                        kokonaisero = merkki(e);
                        continue;
                    }
                    const QString nimi = kentanNimi(kentta);
                    syyt << (nimi.isEmpty() ? tr("kenttä %1 %2").arg(kentta, merkki(e))
                                            : tr("%1 %2 %3").arg(kentta, nimi, merkki(e)));
                }
                if( !check.value("veroTotal").isNull())
                    summa = Euro::fromDouble(check.value("veroTotal").toDouble()).display();
                if( !summa.isEmpty()) {
                    if( check.value("status").toString() != QStringLiteral("mismatch"))
                        return summa;
                    QString teksti = summa;
                    if( !kokonaisero.isEmpty())
                        teksti += QStringLiteral(" ") + tr("(ero %1)").arg(kokonaisero);
                    if( !syyt.isEmpty())
                        teksti += QStringLiteral(" · ") + tr("syy: %1").arg(syyt.join(QStringLiteral(", ")));
                    return teksti;
                }
                // Palvelin muotoilee viestin valmiiksi käyttöliittymän kielellä
                // (X-UI-Language), joten sitä ei käännetä täällä
                return check.value("message").toString();
            }
        }
    }
    else if( index.column() == VEROTARKISTUS &&
             ( tieto.lahetetty() || !veroCheck(tieto).isEmpty()) &&
             ( role == Qt::ForegroundRole || role == Qt::ToolTipRole || role == Qt::FontRole)) {
        const QVariantMap check = veroCheck(tieto);
        const QString status = check.value("status").toString();
        if( role == Qt::ToolTipRole)
            return veroCheckTyokaluvihje(check);
        // not_received = AutoBookin mukaan lähetetty, mutta Verohallinnolla
        // ei odotusajan jälkeenkään ole kauden ilmoitusta (lähetys hävisi)
        const bool punainen = status == QStringLiteral("mismatch") || status == QStringLiteral("not_received");
        if( role == Qt::FontRole) {
            if( !punainen)
                return QVariant();
            QFont fontti;
            fontti.setBold(true);
            return fontti;
        }
        if( punainen)
            return QColor(0xc0, 0x39, 0x2b);
        if( status == QStringLiteral("match"))
            return QColor(0x1e, 0x84, 0x49);
        if( status == QStringLiteral("no_mandate"))
            return QColor(0xb7, 0x95, 0x0b);
        // pending, network, vero_error ja tarkistamaton
        return QColor(Qt::gray);
    }
    else if( role == Qt::TextAlignmentRole)
    {
        if( index.column()==VERO)
            return QVariant(Qt::AlignRight | Qt::AlignVCenter);
        else
            return QVariant( Qt::AlignLeft | Qt::AlignVCenter);

    }
    else if( role == TositeIdRooli )
        return tieto.tositeId();
    else if( role == PaattyyRooli)
        return  tieto.paattyy();
    else if( role == EraPvmRooli)
        return erapaiva( tieto.paattyy() );
    else if( role == AlkaaRooli)
        return tieto.alkaa();
    else if( role == MapRooli)
        return tieto.map();
    else if( role == LahetettyRooli)
        return tieto.lahetetty();
    else if( role == KorvattuRooli)
        return korvaavaKorjaus(tieto) != nullptr;
    else if( role == PoikkeaaRooli)
        return tieto.poikkeaa();
    else if( role == VeroCheckRooli)
        return veroCheck(tieto);
    else if( role == FilingIdRooli)
        return tieto.lahetetty() ? filingIdApiId_.value(veroCheckAvain(tieto.apiId(), tieto.paattyy())) : 0;
    else if( role == KorjattavanaRooli)
        return tieto.korjattavana() && korvaavaKorjaus(tieto) == nullptr;
    else if( role == Qt::DecorationRole && index.column() == TILA) {
        AlvKausi kausi = kaudet_->kausi(tieto.paattyy());

        if( tieto.poikkeaa() && !korvaavaKorjaus(tieto)) return QIcon(":/pic/lucide/triangle-alert-amber.svg");
        if( kausi.tila() == AlvKausi::KASITELTY) return QIcon(":/pic/lucide/circle-check-green.svg");
        else if( kausi.tila() == AlvKausi::KASITTELYSSA) return QIcon(":/pic/lucide/circle-yellow.svg");
        else if( kausi.tila() == AlvKausi::PUUTTUVA && tieto.ilmoitettu().isValid()) return QIcon(":/pic/lucide/circle-yellow.svg");
        else if( kausi.tila() == AlvKausi::PUUTTUVA && kausi.erapvm() < QDate::currentDate() ) return QIcon(":/pic/lucide/circle-red.svg");
        else return QIcon(":/pic/tyhja.png");
    }

    return QVariant();

}

qlonglong AlvIlmoitustenModel::marginaalialijaama(const QDate &paiva, int kanta) const
{
    // Kauden viimeisin tosite (korjauksen jälkeen korjattu laskelma)
    // sisältää voimassa olevan alijäämän
    const AlvIlmoitusTieto* viimeisin = nullptr;
    for (const auto& item : std::as_const(ilmoitukset_)) {
        if( item.paattyy() != paiva)
            continue;
        if( !viimeisin || item.tositeId() > viimeisin->tositeId())
            viimeisin = &item;
    }
    if( !viimeisin)
        return 0;
    const double aj = viimeisin->marginaaliAliJaama().value(QString::number(kanta/100.0,'f',2)).toDouble();
    return qRound64(aj * 100.0);
}

QList<int> AlvIlmoitustenModel::kaudenTositteet(const QDate &paattyy) const
{
    QList<int> idt;
    for (const auto& item : std::as_const(ilmoitukset_)) {
        if( item.paattyy() == paattyy)
            idt.append(item.tositeId());
    }
    std::sort(idt.begin(), idt.end());
    return idt;
}

bool AlvIlmoitustenModel::onkoIlmoitettu(const QDate &paiva) const
{
    // Korjattavaksi avattu kausi (kauden viimeisin ilmoitus korjattavana)
    // ei lukitse tositteita -- sama sääntö kuin palvelimella.
    const AlvIlmoitusTieto* viimeisin = viimeisinPaivalle(paiva);
    return viimeisin && !viimeisin->korjattavana();
}

bool AlvIlmoitustenModel::onkoLahetetty(const QDate &paiva) const
{
    const int i = ilmoitusPaivalle(paiva);
    return i >= 0 && ilmoitukset_.at(i).lahetetty();
}

QString AlvIlmoitustenModel::lukitusTeksti(const QDate &paiva) const
{
    const int i = ilmoitusPaivalle(paiva);
    if( i < 0)
        return QString();
    const AlvIlmoitusTieto& tieto = ilmoitukset_.at(i);
    const QString alkaa = tieto.alkaa().toString("dd.MM.yyyy");
    const QString paattyy = tieto.paattyy().toString("dd.MM.yyyy");
    // Lyhyt teksti näkyy suoraan tositteen muokkausnäytöllä (ei vain
    // työkaluvihjeenä), joten sen on kerrottava suoraan myös KIELTO --
    // käyttäjä ei välttämättä koskaan vie hiirtä tekstin päälle nähdäkseen
    // lukitusOhje()-tekstin (löydetty käyttäjän raportoimana sekaannuksena:
    // teksti näytti vain kauden, ei sitä että kyseiselle kaudelle ei voi
    // lisätä tositteita).
    Q_UNUSED(tieto);
    return tr("Kausi %1 - %2 lukittu, ei tositteita").arg(alkaa, paattyy);
}

QString AlvIlmoitustenModel::lukitusOhje(const QDate &paiva) const
{
    const int i = ilmoitusPaivalle(paiva);
    if( i < 0)
        return QString();
    const AlvIlmoitusTieto& tieto = ilmoitukset_.at(i);
    const QString alkaa = tieto.alkaa().toString("dd.MM.yyyy");
    const QString paattyy = tieto.paattyy().toString("dd.MM.yyyy");
    if( tieto.lahetetty())
        return tr("Kausi %1 - %2 lukittu: ilmoitus annettu %3. Korjaus vain korjausilmoituksella.")
                .arg(alkaa, paattyy, tieto.apiPvm().toString("dd.MM.yyyy")).trimmed();
    return tr("Kausi %1 - %2 lukittu: alv-laskelma jo tehty. Poista se Alv-sivulta "
              "ja laske uudelleen, jos haluat lisätä tositteita.").arg(alkaa, paattyy);
}

const AlvIlmoitustenModel::AlvIlmoitusTieto* AlvIlmoitustenModel::viimeisinPaivalle(const QDate &paiva) const
{
    const AlvIlmoitusTieto* viimeisin = nullptr;
    for( const auto& item : std::as_const(ilmoitukset_)) {
        if( item.alkaa() <= paiva && item.paattyy() >= paiva &&
            ( !viimeisin || item.tositeId() > viimeisin->tositeId()))
            viimeisin = &item;
    }
    return viimeisin;
}

int AlvIlmoitustenModel::ilmoitusPaivalle(const QDate &paiva) const
{
    for( int i=0; i < ilmoitukset_.count(); i++) {
        const auto& item = ilmoitukset_.at(i);
        if( item.alkaa() <= paiva && item.paattyy() >= paiva)
            return i;
    }
    return -1;
}

const AlvIlmoitustenModel::AlvIlmoitusTieto* AlvIlmoitustenModel::korvaavaKorjaus(const AlvIlmoitusTieto &tieto) const
{
    // Jos kaudelle on useita korjauksia, palautetaan vain viimeisin
    // (suurin tositeId).
    const AlvIlmoitusTieto* korvaava = nullptr;
    for( const auto& muu : std::as_const(ilmoitukset_)) {
        if( muu.paattyy() == tieto.paattyy() && muu.korjaus() &&
            muu.tositeId() > tieto.tositeId() &&
            ( !korvaava || muu.tositeId() > korvaava->tositeId()))
            korvaava = &muu;
    }
    return korvaava;
}

QString AlvIlmoitustenModel::versioTeksti(const AlvIlmoitusTieto &tieto) const
{
    // Kauden ilmoitukset tallennusjärjestyksessä (tositeId kasvaa)
    QList<const AlvIlmoitusTieto*> kauden;
    for( const auto& muu : std::as_const(ilmoitukset_))
        if( muu.paattyy() == tieto.paattyy())
            kauden.append(&muu);
    if( kauden.count() < 2)
        return QString();
    std::sort(kauden.begin(), kauden.end(), [](const AlvIlmoitusTieto* a, const AlvIlmoitusTieto* b) {
        return a->tositeId() < b->tositeId();
    });

    // Korjaukseksi lasketaan myös vanhemmat tositteet, joista "korjaus"-kenttä
    // puuttuu: kauden myöhempi Verohallintoon lähetetty ilmoitus on korjaus.
    int korjauksia = 0;
    for( int i = 0; i < kauden.count(); i++) {
        const AlvIlmoitusTieto* t = kauden.at(i);
        const bool onKorjaus = t->korjaus() || ( i > 0 && t->lahetetty());
        if( onKorjaus)
            korjauksia++;
        if( t->tositeId() != tieto.tositeId())
            continue;
        if( onKorjaus)
            return tr("Korjaus %1 (erotus)").arg(korjauksia);
        if( i == 0)
            return tr("Alkuperäinen ilmoitus");
        return tr("Uusi laskelma");
    }
    return QString();
}

QString AlvIlmoitustenModel::aikaleima(const QDateTime &aika)
{
    if( !aika.isValid())
        return QString();
    // Ilman aikavyöhykettä tallennettu aika on Verohallinnon (Suomen) aikaa
    QDateTime tulkittu = aika;
    if( aika.timeSpec() == Qt::LocalTime)
        tulkittu = QDateTime(aika.date(), aika.time(), QTimeZone("Europe/Helsinki"));
    return tulkittu.toLocalTime().toString("dd.MM.yyyy hh:mm");
}

bool AlvIlmoitustenModel::kaudellaLahetetty(const QDate &paattyy) const
{
    for( const auto& item : std::as_const(ilmoitukset_)) {
        if( item.paattyy() == paattyy && item.lahetetty())
            return true;
    }
    return false;
}

QVariantList AlvIlmoitustenModel::poikkeavat() const
{
    QVariantList lista;
    for( const auto& item : std::as_const(ilmoitukset_)) {
        if( !item.poikkeaa() || item.korjattavana() || korvaavaKorjaus(item))
            continue;
        QVariantMap rivi;
        rivi.insert("id", item.tositeId());
        rivi.insert("alkaa", item.alkaa());
        rivi.insert("paattyy", item.paattyy());
        rivi.insert("kentat", item.poikkeavatKentat());
        rivi.insert("lahetetty", item.lahetetty());
        lista.append(rivi);
    }
    return lista;
}

QDate AlvIlmoitustenModel::viimeinenIlmoitus() const
{
    QDate viimeinen = kp()->asetukset()->pvm("AlvAlkaa", kp()->tilitpaatetty()).addDays(-1);
    for(const auto& item : std::as_const(ilmoitukset_)) {
        if( item.paattyy() > viimeinen)
            viimeinen = item.paattyy();
    }
    return viimeinen;
}

QDate AlvIlmoitustenModel::erapaiva(const QDate &loppupaiva) const
{
    // Haetaan ensisijaisesti verohallinnon ilmoituksen mukaisesti ;)
    AlvKausi alvkausi = kaudet_->kausi(loppupaiva);
    if( alvkausi.erapvm().isValid())
        return alvkausi.erapvm();

    QDate erapvm = loppupaiva.addDays(1).addMonths(1).addDays(11);

    if( kp()->asetukset()->luku("AlvKausi") == 12 )
        erapvm = loppupaiva.addMonths(2);

    // Ei eräpäivää viikonloppuun
    while( erapvm.dayOfWeek() > 5)
        erapvm = erapvm.addDays(1);

    return erapvm;
}

void AlvIlmoitustenModel::lataa()
{
    KpKysely *kysely = kpk("/alv");
    if( !kysely)
        return;

    kaudet_->tyhjenna();
    connect( kysely, &KpKysely::vastaus, this, &AlvIlmoitustenModel::dataSaapuu);
    connect( kysely, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
        qWarning() << "AlvIlmoitustenModel: alv-ilmoitusten haku epäonnistui" << koodi << selitys;
    });
    kysely->kysy();

    // Verohallinnon vastaanottamat, mutta kirjanpitoon kirjaamattomaksi jääneet
    // ilmoitukset (esim. yhteys katkesi kuittauksen ja tallennuksen välissä).
    KpKysely *historiaKysely = kpk("/alv/history");
    if( historiaKysely) {
        connect( historiaKysely, &KpKysely::vastaus, this, &AlvIlmoitustenModel::historiaSaapuu);
        connect( historiaKysely, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
            qWarning() << "AlvIlmoitustenModel: alv-historian haku epäonnistui" << koodi << selitys;
        });
        historiaKysely->kysy();
    }

    // Verohallinnon varmenteen tila haetaan enää vain veroasetussivulla
    // (maaritys/veromaaritys.cpp), ei enää automaattisesti tässä joka kerta
    // kun kirjanpito avataan. Palvelin tarkastaa varmenteen joka tapauksessa
    // itse ALV-ilmoitusta lähetettäessä, joten tämä oli vain käyttöliittymän
    // ennakkotieto -- ei turvatarkastus.
    varmenneTila_->tyhjenna();
}

void AlvIlmoitustenModel::dataSaapuu(QVariant *data)
{
    QVariantList list = data->toList();

    beginResetModel();
    ilmoitukset_.clear();

    for(const auto& item : std::as_const(list)) {
        ilmoitukset_.append(AlvIlmoitusTieto(item.toMap()));
    }
    // Uusin kausi ensin, ja kauden sisällä uusin ilmoitus/korjaus ensin
    std::stable_sort(ilmoitukset_.begin(), ilmoitukset_.end(),
                     [](const AlvIlmoitusTieto& a, const AlvIlmoitusTieto& b) {
        if( a.paattyy() != b.paattyy())
            return a.paattyy() > b.paattyy();
        return a.tositeId() > b.tositeId();
    });
    rakennaRivit();

    endResetModel();
}

void AlvIlmoitustenModel::historiaSaapuu(QVariant *data)
{
    kirjaamattomat_.clear();
    veroCheckApiId_.clear();
    veroCheckKausi_.clear();
    filingIdApiId_.clear();
    QVariantList lista = data->toList();
    // Varalla kääritty vastaus ({"rows":[...]} tms.)
    if( lista.isEmpty() && data->typeId() == QMetaType::QVariantMap) {
        const QVariantMap kaare = data->toMap();
        for( const char* avain : {"rows", "items", "history", "data"}) {
            if( kaare.value(avain).typeId() == QMetaType::QVariantList) {
                lista = kaare.value(avain).toList();
                break;
            }
        }
    }
    int tarkistettuja = 0;
    for( const auto& item : lista) {
        if( !item.toMap().value("veroCheck").toMap().isEmpty())
            tarkistettuja++;
    }
    qInfo() << "AlvIlmoitustenModel: /alv/history" << lista.count() << "riviä,"
            << tarkistettuja << "veroCheck-tulosta";
    // Kirjaamattomat: vain kauden uusin, ei korvattu (superseded) ilmoitus,
    // eikä silloin kun kaudelle on jo kirjattu yhtä uusi tai uudempi ilmoitus.
    // Muuten korjauksilla korvatut vanhat kuittaukset näkyivät toistuvina
    // "kirjaa ilmoitus" -bannereina jo kirjatulle kaudelle.
    QHash<QDate, int> kirjattuUusin;
    QHash<QDate, QVariantMap> kirjaamatonUusin;
    for( const auto& item : lista) {
        const QVariantMap map = item.toMap();
        if( map.value("kind").toString() != QStringLiteral("vat"))
            continue;
        const QDate jakso = map.value("period").toDate();
        const int filingId = map.value("filingId").toInt();
        if( map.contains("booked") && !map.value("booked").toBool()) {
            if( map.value("status").toString() != QStringLiteral("superseded") &&
                ( !kirjaamatonUusin.contains(jakso) ||
                  kirjaamatonUusin.value(jakso).value("filingId").toInt() < filingId))
                kirjaamatonUusin.insert(jakso, map);
        } else {
            kirjattuUusin.insert(jakso, qMax(kirjattuUusin.value(jakso), filingId));
        }

        // Palvelin vertaa lähetetyt ilmoitukset päivittäin Verohallinnon
        // tietoihin (GetFiledVATReturn + GetVATPeriods). null = ei vielä
        // tarkistettu, tallennetaan tyhjänä karttana.
        const QVariantMap check = map.value("veroCheck").toMap();
        // Kuittaustunnus vertaillaan normalisoituna (isot kirjaimet, ei
        // välilyöntejä): palvelin ja tosite voivat tallentaa sen eri muodossa.
        // period voi olla "yyyy-MM-dd" tai "yyyy-MM"; jälkimmäinen
        // tulkitaan kuukauden viimeiseksi päiväksi (= kausipaattyy)
        const QString periodTeksti = map.value("period").toString();
        QDate kausi = QDate::fromString(periodTeksti.left(10), Qt::ISODate);
        if( !kausi.isValid()) {
            const QDate kk = QDate::fromString(periodTeksti.left(7), QStringLiteral("yyyy-MM"));
            if( kk.isValid())
                kausi = kk.addMonths(1).addDays(-1);
        }
        // Avaimena kuittaus + kausi: pelkkä kuittaus ei ole yksilöivä (esim.
        // testipalvelimen laskuri alkoi alusta ja eri kausille tuli sama kuittaus)
        const QString apiid = map.value("apiid").toString();
        if( !apiid.trimmed().isEmpty()) {
            const QString avain = veroCheckAvain(apiid, kausi);
            veroCheckApiId_.insert(avain, check);
            // "Tarkista nyt" vain lähetetyille (submitted) ilmoituksille
            const int filingId = map.value("filingId").toInt();
            if( filingId && map.value("status").toString() == QStringLiteral("submitted"))
                filingIdApiId_.insert(avain, filingId);
        }
        if( kausi.isValid() && !veroCheckKausi_.contains(kausi))
            veroCheckKausi_.insert(kausi, check);
    }
    // Siirtoa edeltävät kaudet kuuluvat edelliseen järjestelmään: niistä ei
    // muistuteta eikä niitä kirjata AutoBookiin. Raja on myöhäisin
    // tilinavauspäivä (TilinavausPvm), siirtosaldojen päivä (SiirtosaldoPvm,
    // siirtokuukautta edeltävän kuun viimeinen päivä) ja alv:n alkua
    // edeltävä päivä.
    QDate siirtoraja;
    auto myohempi = [&siirtoraja](const QDate& pvm) {
        if( pvm.isValid() && (!siirtoraja.isValid() || pvm > siirtoraja))
            siirtoraja = pvm;
    };
    myohempi(kp()->asetukset()->pvm("TilinavausPvm"));
    myohempi(kp()->asetukset()->pvm("SiirtosaldoPvm"));
    const QDate alvAlkaa = kp()->asetukset()->pvm("AlvAlkaa");
    if( alvAlkaa.isValid())
        myohempi(alvAlkaa.addDays(-1));
    for( auto it = kirjaamatonUusin.constBegin(); it != kirjaamatonUusin.constEnd(); ++it) {
        if( siirtoraja.isValid() && it.key() <= siirtoraja)
            continue;
        if( kirjattuUusin.contains(it.key()) &&
            kirjattuUusin.value(it.key()) >= it.value().value("filingId").toInt())
            continue;
        kirjaamattomat_.append(it.value());
    }
    std::sort(kirjaamattomat_.begin(), kirjaamattomat_.end(), [](const QVariant& a, const QVariant& b) {
        return a.toMap().value("period").toDate() > b.toMap().value("period").toDate();
    });
    emit kirjaamattomatPaivitetty();
    if( rowCount() > 0)
        emit dataChanged( index(0, VEROTARKISTUS), index(rowCount()-1, VEROTARKISTUS));
    emit veroCheckPaivitetty();
}

QVariantMap AlvIlmoitustenModel::veroCheck(const AlvIlmoitusTieto &tieto) const
{
    if( !tieto.lahetetty()) {
        // Lähettämätön (vain laskettu) kausi: palvelimen kausikohtainen
        // vertailu, vain kauden uusimmalle laskelmalle ja vain jos kaudelta
        // ei ole AutoBookista lähetettyä ilmoitusta (sillä on oma tuloksensa).
        if( kaudellaLahetetty(tieto.paattyy()))
            return QVariantMap();
        for( const auto& muu : std::as_const(ilmoitukset_))
            if( muu.paattyy() == tieto.paattyy() && muu.tositeId() > tieto.tositeId())
                return QVariantMap();
        return veroCheckKausi_.value(tieto.paattyy());
    }
    auto it = veroCheckApiId_.constFind(veroCheckAvain(tieto.apiId(), tieto.paattyy()));
    if( it != veroCheckApiId_.constEnd())
        return it.value();
    // Varalla kauden mukaan, jos historiarivillä ei ole kuittausta. Vain
    // kauden voimassa olevalle ilmoitukselle, ettei korvatulle ilmoitukselle
    // näytetä uudemman ilmoituksen tulosta.
    if( korvaavaKorjaus(tieto))
        return QVariantMap();
    return veroCheckKausi_.value(tieto.paattyy());
}

QString AlvIlmoitustenModel::veroCheckTyokaluvihje(const QVariantMap &check)
{
    if( check.isEmpty())
        return tr("Ilmoitus verrataan Verohallinnon tietoihin automaattisesti, kun lähettämisestä on kulunut 3 päivää. "
                  "Voit tarkistaa sen heti painikkeella Tarkista Verohallinnosta.");

    QStringList rivit;
    // Yhteenveto käyttöliittymän kielellä; palvelimen viesti on tallennettu
    // tarkistushetken kielellä ja toistaisi alla olevat kenttäerot
    const QString status = check.value("status").toString();
    if( status == QStringLiteral("mismatch"))
        rivit << tr("Poikkeaa Verohallinnon tiedoista:");
    else if( status == QStringLiteral("match"))
        rivit << tr("Vastaa Verohallinnon tietoja.");
    else if( status == QStringLiteral("not_received"))
        rivit << tr("Verohallinnolla ei ole tämän kauden ilmoitusta.");
    else if( !check.value("message").toString().isEmpty())
        rivit << check.value("message").toString();
    const QVariantList erot = check.value("differences").toList();
    for( const QVariant& v : erot) {
        const QVariantMap ero = v.toMap();
        const QString kentta = ero.value("field").toString();
        const QString nimi = kentta == QStringLiteral("periodMonths")
                ? tr("Verokauden pituus (kk)")
                : tr("Kenttä %1").arg(kentta);
        const bool euro = kentta != QStringLiteral("periodMonths");
        rivit << tr("%1: Verohallinto %2, kirjanpito %3")
                 .arg(nimi,
                      euro ? Euro::fromDouble(ero.value("vero").toDouble()).display() : ero.value("vero").toString(),
                      euro ? Euro::fromDouble(ero.value("ours").toDouble()).display() : ero.value("ours").toString());
    }
    const QDateTime tarkistettu = QDateTime::fromString(check.value("checkedAt").toString(), Qt::ISODate);
    if( tarkistettu.isValid())
    {
        // Päiväys käyttöliittymän kielen mukaisessa muodossa
        const QString vanha = RaporttiRivi::raportinKieli();
        RaporttiRivi::asetaLokaali(Kielet::instanssi()->nykyinen());
        const QDateTime aika = tarkistettu.toLocalTime();
        rivit << tr("Tarkistettu %1").arg(RaporttiRivi::pvmTeksti(aika.date()) + aika.toString(QStringLiteral(" hh:mm")));
        RaporttiRivi::asetaLokaali(vanha);
    }
    return rivit.join(QStringLiteral("\n"));
}

QString AlvIlmoitustenModel::veroCheckAvain(const QString &apiid, const QDate &paattyy)
{
    return apiid.trimmed().toUpper() + QLatin1Char('|') + paattyy.toString(Qt::ISODate);
}

void AlvIlmoitustenModel::asetaVeroCheck(int filingId, const QVariantMap &check)
{
    const QString apiid = filingIdApiId_.key(filingId);
    if( apiid.isEmpty())
        return;
    veroCheckApiId_.insert(apiid, check);
    if( rowCount() > 0)
        emit dataChanged( index(0, VEROTARKISTUS), index(rowCount()-1, VEROTARKISTUS));
    emit veroCheckPaivitetty();
}

QList<QDate> AlvIlmoitustenModel::ilmoittamattomatKaudet(const QDate &alku, const QDate &loppu) const
{
    QList<QDate> lista;
    const QDate alvAlkaa = kp()->asetukset()->pvm("AlvAlkaa");
    for( const AlvKausi& kausi : kaudet_->kaudet()) {
        const QDate paattyy = kausi.loppupvm();
        if( paattyy < alku || paattyy > loppu)
            continue;
        if( alvAlkaa.isValid() && paattyy < alvAlkaa)
            continue;
        if( kausi.tila() != AlvKausi::PUUTTUVA || onkoIlmoitettu(paattyy))
            continue;
        lista.append(paattyy);
    }
    std::sort(lista.begin(), lista.end());
    return lista;
}

void AlvIlmoitustenModel::asetaKausiVeroCheck(const QDate &paattyy, const QVariantMap &check)
{
    veroCheckKausi_.insert(paattyy, check);
    if( rowCount() > 0)
        emit dataChanged( index(0, VEROTARKISTUS), index(rowCount()-1, VEROTARKISTUS));
    emit veroCheckPaivitetty();
}

QVariantList AlvIlmoitustenModel::veroRistiriidat() const
{
    QVariantList lista;
    for( const auto& item : std::as_const(ilmoitukset_)) {
        if( korvaavaKorjaus(item))
            continue;
        const QVariantMap check = veroCheck(item);
        const QString status = check.value("status").toString();
        if( status != QStringLiteral("mismatch") && status != QStringLiteral("not_received"))
            continue;
        QVariantMap rivi;
        rivi.insert("status", status);
        rivi.insert("id", item.tositeId());
        rivi.insert("alkaa", item.alkaa());
        rivi.insert("paattyy", item.paattyy());
        rivi.insert("message", check.value("message"));
        QStringList kentat;
        for( const QVariant& ero : check.value("differences").toList())
            kentat << ero.toMap().value("field").toString();
        rivi.insert("kentat", kentat);
        rivi.insert("tooltip", veroCheckTyokaluvihje(check));
        lista.append(rivi);
    }
    return lista;
}

void AlvIlmoitustenModel::kaudetPaivitetetty()
{
    // Tax Administration periods changed: rows filed elsewhere may appear or go
    beginResetModel();
    rakennaRivit();
    endResetModel();
}


AlvIlmoitustenModel::AlvIlmoitusTieto::AlvIlmoitusTieto()
{

}

AlvIlmoitustenModel::AlvIlmoitusTieto::AlvIlmoitusTieto(const QDate &alkaa, const QDate &paattyy)
    : alkaa_(alkaa), paattyy_(paattyy)
{
}

AlvIlmoitustenModel::AlvIlmoitusTieto::AlvIlmoitusTieto(const QVariantMap &data)
{
    tositeId_ = data.value("id").toInt();
    alkaa_ = data.value("kausialkaa").toDate();
    paattyy_ = data.value("kausipaattyy").toDate();
    maksettava_ = Euro::fromString(data.value("maksettava").toString());
    marginaaliAliJaama_ = data.value("marginaalialijaama").toMap();
    ilmoitettu_ = data.value("ilmoitettu").toDateTime();
    // Verohallinnon hyväksymän sähköisen ilmoituksen tunniste (AlvLaskelma::ilmoitettu)
    apiId_ = data.value("apiid").toString();
    apiPvm_ = data.value("apidate").toDateTime();
    if( !apiPvm_.isValid())
        apiPvm_ = QDateTime::fromString(data.value("apidate").toString(), Qt::ISODateWithMs);
    // Lähetetyn kauden korjauksen erotustosite (AlvLaskelma::muodostaErotus)
    korjaus_ = !data.value("korjaus").toMap().isEmpty();
    // Puuttuva kenttä = ei korjattavana (palvelin lähettää vain true-arvon)
    korjattavana_ = data.value("korjattavana").toBool();
    // Puuttuva poikkeaa-kenttä = ei tietoa / ei poikkeamaa
    poikkeaa_ = data.value("poikkeaa").toBool();
    for( const QVariant& kentta : data.value("poikkeavatKentat").toList())
        poikkeavatKentat_.append(kentta.toString());
}

QVariantMap AlvIlmoitustenModel::AlvIlmoitusTieto::map() const
{
    QVariantMap map;
    map.insert("id", tositeId_);
    map.insert("kausialkaa", alkaa_);
    map.insert("kausipaattyy", paattyy_);
    map.insert("maksettava", maksettava_.toString());
    map.insert("marginaalialijaama", marginaaliAliJaama_);
    return map;
}

bool AlvIlmoitustenModel::verollaIlmoitus(const QDate &paattyy) const
{
    auto onLuvut = [](const QVariantMap& check) {
        const QString status = check.value("status").toString();
        return !check.value("veroTotal").isNull() ||
               status == QStringLiteral("match") || status == QStringLiteral("mismatch");
    };
    if( onLuvut(veroCheckKausi_.value(paattyy)))
        return true;
    for( const auto& tieto : std::as_const(ilmoitukset_))
        if( tieto.paattyy() == paattyy && onLuvut(veroCheck(tieto)))
            return true;
    return false;
}
