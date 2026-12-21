#ifndef TUOTEKAANNOKSET_H
#define TUOTEKAANNOKSET_H

#include <QObject>
#include <QHash>
#include <QStringList>
#include <QVariantMap>

/**
 * @brief Myyntilaskun tuotenimien käännökset kirjanpidon raporttikielelle
 *
 * Laskun rivien nimet käännetään taustalla pilven reitillä
 * POST /tositteet/items/translate (ilman lang-kenttää = raporttikieli).
 * Tulokset välimuistiin; vientejä muodostettaessa käännös luetaan
 * välimuistista synkronisesti. Jos käännös ei ole vielä saapunut tai pyyntö
 * epäonnistui, tuote tallennetaan pelkällä alkuperäisellä nimellä --
 * tallennusta ei koskaan estetä.
 */
class TuoteKaannokset : public QObject
{
    Q_OBJECT
public:
    static TuoteKaannokset* instanssi();

    /** Pyydetään käännös nimille, joita ei ole vielä välimuistissa */
    void pyyda(const QStringList& nimet);

    /**
     * @brief Vientin json.items -objekti {orig, lang, tr:{kieli: nimi}}
     * @param nimi Laskulle tulostuva nimi (orig)
     * @param kieli Laskun kieli (lang)
     * @param tuoteId Tuoterekisterin tuote, 0 = vapaa rivi
     *
     * Tuotteen omat kielikohtaiset nimet ovat etusijalla (käyttäjän
     * kirjoittamia, maksuttomia). Konekäännös vain raporttikielelle, jos
     * tuotteella ei ole sillä kielellä nimeä. Jos nimeä on muokattu laskulla
     * (ei vastaa tuotteen nimeä laskun kielellä), tuotteen nimiä ei käytetä.
     */
    QVariantMap tuote(const QString& nimi, const QString& kieli = QString(), int tuoteId = 0) const;

    /** Tarvitseeko rivi konekäännöksen (raporttikieli tuntematon -> kyllä) */
    bool tarvitseeKaannoksen(const QString& nimi, const QString& kieli, int tuoteId) const;

    /** Raporttikieli, jos jo tiedossa pilven vastauksesta */
    QString raporttikieli() const { return kieli_; }

    /** Pilven vastaus {lang, names[]} pyydettyjen nimien järjestyksessä */
    void kasitteleVastaus(const QStringList& pyydetyt, const QVariantMap& vastaus);

    /** Testejä varten: käännöksen asettaminen suoraan */
    void asetaKaannos(const QString& kieli, const QString& nimi, const QString& kaannos);

private:
    explicit TuoteKaannokset(QObject* parent = nullptr);
    QVariantMap omatNimet(const QString& nimi, const QString& kieli, int tuoteId) const;
    bool kieliPyydetty_ = false;

    QString kieli_;                         // raporttikieli (vastauksesta)
    QHash<QString, QString> kaannokset_;    // nimi -> käännös
    QHash<QString, bool> pyydetyt_;
};

#endif // TUOTEKAANNOKSET_H
