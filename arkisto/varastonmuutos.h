#ifndef VARASTONMUUTOS_H
#define VARASTONMUUTOS_H

#include <QDialog>
#include <QVariantMap>

#include "db/tilikausi.h"
#include <QMap>

class QTableWidget;
class QLabel;
class QDialogButtonBox;

/**
 * @brief Varastojen muutoksen kirjaus tilinpäätöksessä
 *
 * Näyttää vaihto-omaisuustileittäin edellisen tilikauden lopun saldon,
 * kirjanpidon saldon tilikauden lopussa ja käyttäjän syöttämän
 * inventaarioarvon. Vahvistettaessa kirjataan erotus tilikauden viimeiselle
 * päivälle tasetilin ja vastaavan tuloslaskelman varastonmuutostilin välille.
 * Lukitulle tilikaudelle ei voi kirjata.
 */
class Varastonmuutos : public QDialog
{
    Q_OBJECT
public:
    explicit Varastonmuutos(const Tilikausi& kausi, QWidget* parent = nullptr);

    /** Tuloslaskelman varastonmuutostili vaihto-omaisuustilille, 0 jos ei ole */
    static int muutostili(int varastotili);
    /** Tilikartan vaihto-omaisuustilit, joille on muutostili */
    static QList<int> varastotilit();

    /** Ei näytetä: kun saldot on haettu, luettelo kirjoitetaan PDF:ksi ja olio poistuu */
    void vieListaPdf(const QString& polku, const QString& kieli);
    /** Käännös annetulla raportin kielellä (käyttöliittymän kielestä riippumatta) */
    static QString kaanna(const QString& kieli, const char* teksti, const char* konteksti = "Varastonmuutos");

signals:
    void kirjattu();
    void pdfValmis(const QString& polku);

private:
    void haeSaldot();
    void saldotSaapuu(QVariant* data, bool alku);
    void taytaTaulukko();
    void paivitaMuutokset();
    void kirjaa();
    void laskeErotus();
    void tallennaPdf();
    void kirjoitaPdf(const QString& polku, const QString& kieli);

    void lataaTosite(int id);
    void etsiIrrallinen();
    void tallennaTunniste(int id);
    void tositeLadattu();
    void tallennettu(int id);

    Tilikausi kausi_;
    QVariantMap alkuSaldot_;
    QVariantMap loppuSaldot_;
    int saapuneet_ = 0;
    int odotetaan_ = 2;

    // Tilikauden ainoa varastonmuutostosite (id tilikauden tiedoissa
    // "varastonmuutos"): muokataan aina samaa tositetta, ei lisätä uusia
    QString lukitus_;       // syy, miksi muutosta ei voi kirjata (tyhjä = voi)
    QString pdfPolku_;
    QString pdfKieli_;
    int tositeId_ = 0;
    class Tosite* tosite_ = nullptr;
    QMap<int, qlonglong> olemassa_;     // tili -> tositteen nykyinen vienti (debet-kredit)

    QTableWidget* taulu_;
    QLabel* info_;
    QLabel* erotus_;
    class KieliCombo* kieliCombo_ = nullptr;
    QDialogButtonBox* napit_;
};

#endif // VARASTONMUUTOS_H
