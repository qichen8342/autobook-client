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
#ifndef TOSITEVIENNIT_H
#define TOSITEVIENNIT_H

#include <QIcon>
#include <QColor>
#include <QAbstractTableModel>
#include <QHash>

#include "tositevienti.h"

class TositeViennit : public QAbstractTableModel
{
    Q_OBJECT

public:
    explicit TositeViennit(QObject *parent = nullptr);

    // Document kind and route of an imported row (abkKind / abkRoute, copied
    // from the import as-is). Edit value is "kind|route"; empty = by voucher type.
    static QString luokkaTeksti(const QString& kind, const QString& route);
    static QString lajiNimi(const QString& kind);
    // Short label for a matchReason ("Viite", "Tosite/Vastapuoli", ...)
    static QString tasmaysSyyLyhyt(const QString& matchReason);
    // Pilven käännetty täsmäytyksen syy (matchReasonText), muuten raaka matchReason
    static QString tasmaysSyyTeksti(const QVariantMap& rivi);

    enum VientiSarake
    {
        PVM, TILI, DEBET, KREDIT, KOHDENNUS, ALV, KUMPPANI, SELITE, TASMAYS, MATCHREASON, TUOTTEET, LUOKKA
    };

    enum
    {
        IdRooli = Qt::UserRole + 1,
        PvmRooli = Qt::UserRole + 2,
        TiliNumeroRooli = Qt::UserRole + 3,
        DebetRooli = Qt::UserRole + 4,
        KreditRooli = Qt::UserRole + 5,
        AlvKoodiRooli = Qt::UserRole + 6,
        AlvProsenttiRooli = Qt::UserRole + 7,
        KohdennusRooli = Qt::UserRole + 8,
        SeliteRooli = Qt::UserRole + 9,
        EraIdRooli = Qt::UserRole + 13,
        PoistoKkRooli = Qt::UserRole + 14,
        TaseErittelyssaRooli = Qt::UserRole + 15,
        TagiIdListaRooli = Qt::UserRole + 22,
        EraMapRooli = Qt::UserRole + 23,
        TyyppiRooli = Qt::UserRole + 24,
        ViiteRooli = Qt::UserRole + 25
    };

    // Rivin tuotteet: json "items" (rakenteinen) tai selitteen items:-osat.
    // kaannos = käyttöliittymän kieli -> fi -> alkuperäinen -> muu kieli,
    // alkuperainen = alkuperäiset nimet, muut = selitteen muut osat.
    // valinta: QString() = käyttäjän tallennettu valinta (tuoteNayttoKieli),
    // "" tai "ui" = käyttöliittymän kieli, "orig" = alkuperäinen, muuten kielikoodi
    static void tuotteet(const QVariantMap& rivi, QStringList* kaannos,
                         QStringList* alkuperainen, QStringList* muut = nullptr,
                         const QString& valinta = QString());
    // Tuotteet-sarakkeen näyttökieli (asetus): "" = käyttöliittymän kieli
    static QString tuoteNayttoKieli();
    // Yhteiset näyttöapurit (viennit, selaus: viennit ja tositteet)
    // Täsmäytyksen tila: "matched" / "partial" / "skipped" / "none"
    static QString tasmaysTila(const QVariantMap& rivi);
    static QIcon tasmaysKuvake(const QString& tila);
    // Automaation merkintä (json abkStatus): "not_booked" = ei kirjata,
    // "review" = tarkistettava. Yhteinen näyttö kaikille luetteloille.
    static QString abkTila(const QVariantMap& rivi);
    static QString abkTilaTeksti(const QString& tila);
    static QString abkSyyTeksti(const QString& koodi);
    static QVariant abkTilaVari(const QString& tila);
    static QString abkTilaVihje(const QVariantMap& rivi);
    // Tuotteet lyhyesti: kaksi ensimmäistä nimeä + "+N"; kaikki = koko lista
    static QString tuotteetLyhyesti(const QVariantMap& rivi, int yhteensa = 0,
                                    QStringList* kaikki = nullptr);
    static void asetaTuoteNayttoKieli(const QString& kieli);

    // Header:
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    // Basic functionality:
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    // Editable:
    bool setData(const QModelIndex &index, const QVariant &value,
                 int role = Qt::EditRole) override;

    Qt::ItemFlags flags(const QModelIndex& index) const override;

    // Add data:
    bool insertRows(int row, int count, const QModelIndex &parent = QModelIndex()) override;

    // Remove data:
    bool removeRows(int row, int count, const QModelIndex &parent = QModelIndex()) override;

    TositeVienti uusi(int indeksi) const;
    QModelIndex lisaaVienti(int indeksi);
    TositeVienti kopioiTiliointi(int rivi) const;
    void liitaTiliointi(int rivi, const TositeVienti& lahde);


    TositeVienti vienti(int indeksi) const;
    void asetaVienti(int indeksi, const TositeVienti& vienti);
    // Poistaa tarkistusmerkinnän (abkStatus=review) asiakirjan riveiltä; "-" = rivit ilman abkDoc:ia
    static bool poistaTarkistus(QVariantMap& rivi, const QString& doc);
    /// Yhteiset taustavärit: DT (selvitettävät, violetti) ja DX (muualla kirjattu, sininen)
    static QColor dtVari();
    static QColor dxVari();
    void kuittaaTarkistus(const QString& doc);

    void lisaa(const TositeVienti& vienti);

    void asetaViennit(QVariantList viennit);
    void asetaViennit(QList<TositeVienti> viennit);
    void tyhjenna();
    void pohjaksi(const QDate& pvm, const QString& vanhaOtsikko, const QString& uusiOtsikko, bool sailytaErat = false);

    QList<TositeVienti> viennit() const { return viennit_;}
    // Onko pilven täsmäytys käsitellyt tämän tositteen (jollain rivillä
    // matchCode tai SM1): vain silloin täsmäämätön rivi merkitään
    bool tasmaysAjettu() const;
    // Täsmäys tositteen (票据) ryhmän tasolla: ryhmä = samat abkDoc-rivit.
    // Ryhmä on täsmätty, jos jollain sen rivillä on matchCode (esim. pankin
    // 1910-vastarivi ei itse kanna koodia).
    bool ryhmaTasmatty(const TositeVienti& rivi) const;
    // Kuuluuko ryhmä täsmäytykseen (pankki-/käteisrivi, myyntisaatava- tai
    // ostovelkarivi, laskun vastarivi 102/202 tai jo täsmäytyskoodi) --
    // sama sääntö kuin pilven matchStatus-koosteessa
    bool ryhmaTasmattava(const TositeVienti& rivi) const;
    // Rivi näytetään täsmäämättömänä (vaaleanpunainen + katkennut linkki)
    bool riviTasmaamaton(const TositeVienti& rivi) const;
    // Alv-rivi (vero) ei koskaan kuulu täsmäytykseen
    static bool onkoAlvRivi(const TositeVienti& v);
private:
    struct RyhmaTila { bool tasmattava = false; bool tasmatty = false; bool kaikkiSm1 = false; };
    RyhmaTila ryhmaTila(const TositeVienti& rivi) const;
    mutable int tasmaysAjettuMuisti_ = -1;   // -1 = laskematta
    mutable QHash<QString,RyhmaTila> ryhmaTilaMuisti_;
public:
    QVariantList tallennettavat() const;

    void asetaMuokattavissa(bool muokattavissa);
    bool muokattavissa() const { return muokattavissa_;}

    QString alvTarkastus() const;
    bool onkoKaanteistaAlvia() const;

    void paivitaAalv(int rivi);
    Euro summa() const;
    bool debetKreditTasmaa() const;

private:
    static void tuotteetKielella(const QVariantMap& rivi, const QString& kieli, QStringList* kaannos,
                                 QStringList* alkuperainen, QStringList* muut);
    QList<TositeVienti> viennit_;
    bool muokattavissa_ = true;

};

#endif // TOSITEVIENNIT_H
