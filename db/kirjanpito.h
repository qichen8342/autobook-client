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

/**
 * @dir db
 * @brief Tietokantaan (kirjanpidon hakemistoon) liittyvät luokat
 *
 */

#ifndef KIRJANPITO_H
#define KIRJANPITO_H

#include <QObject>
#include <QMap>
#include <QDir>
#include <QDate>
#include <QTemporaryDir>
#include <QStringList>

class QComboBox;

#include "tilikausi.h"
#include "asetusmodel.h"
#include "tilikausimodel.h"
#include "kohdennusmodel.h"
#include "verotyyppimodel.h"
#include "tilityyppimodel.h"
#include "tilimodel.h"
#include "laskutus/tuotemodel.h"
#include "kpkysely.h"
#include "kitsasinterface.h"
#include "tuonti/pdf/tuontiinfo.h"

class QPrinter;
class QSettings;
class PilviModel;
class SQLiteModel;
class YhteysModel;
class TositeTyyppiModel;
class RyhmatModel;
class AlvIlmoitustenModel;
class KiertoModel;
class QNetworkAccessManager;
class VakioViiteModel;
class RaporttiValinnat;
class LiiteCache;

/**
 * @brief Kirjanpidon käsittely
 *
 * Tämä on ohjelman "ydinluokka" joka huolehtii tietokannan ja mallien hallinnasta.
 */
class Kirjanpito : public QObject, public KitsasInterface
{
    Q_OBJECT

public:
    Kirjanpito(const QString& portableDir = QString());
    ~Kirjanpito();

    enum Onni { Onnistui = 0, Verkkovirhe = 2, Stop=3, Haetaan = 4, Ladattu = 5 };

    QString kirjanpitoPolku();
    bool onkoHarjoitus() const override { return asetukset()->onko("Harjoitus"); }
    virtual QDate paivamaara() const override;
    QDate tilitpaatetty() const override { return asetukset()->pvm("TilitPaatetty"); }
    Tilikausi tilikausiPaivalle(const QDate &paiva) const;

    AsetusModel *asetukset() const override { return asetusModel_; }
    TiliModel *tilit() const override { return tiliModel_; }
    TilikausiModel *tilikaudet() const override { return tilikaudetModel_; }
    KohdennusModel *kohdennukset() const override { return kohdennukset_; }
    VerotyyppiModel *alvTyypit() const override { return veroTyypit_; }
    virtual TositeTyyppiModel *tositeTyypit() const override { return  tositeTyypit_; }
    TilityyppiModel *tiliTyypit() const { return tiliTyypit_; }
    ToiminimiModel* toiminimet() const override { return toiminimiModel_; }
    BannerModel * bannerit() const override { return bannerit_; }
    LiiteCache* liiteCache() const override { return liiteCache_; }
    Tuonti::TuontiInfo& tuontiInfo() { return tuontiInfo_; }

    TuoteModel *tuotteet() const override { return tuotteet_; }
    RyhmatModel *ryhmat() const override { return ryhmat_; }
    AlvIlmoitustenModel *alvIlmoitukset() const override { return alvIlmoitukset_; }
    KiertoModel *kierrot() const override { return kiertoModel_; }

    [[deprecated]] QSqlDatabase *tietokanta()  { return &tietokanta_; }
    QPrinter *printer() { return printer_; }

    void ohje(const QString& ohjesivu = QString());
    static void asetaOhjeOsoite(const QString& ohjeOsoite);
    // Palvelimen ilmoittama ohjeosoite; oletuksena pilvipalvelun /docs
    static QString ohjeOsoite();
    static void avaaUrl(const QUrl &url);

    QString tilapainen(QString nimi) const;
    bool onkoAlvVelvollinen(const QDate& paiva) const override;
    bool onkoMaksuperusteinenAlv(const QDate& paiva) const override;
    bool pilviHoitaaMaksuperusteen() const override;

    QImage logo() const override { return logo_; }
    void asetaLogo(const QImage& logo);

    QSettings* settings() const override { return settings_; }
    YhteysModel* yhteysModel() override { return yhteysModel_; }
    bool onkoPilvessa() const override;

    [[deprecated]] QString tositeTunnus(int tunniste, const QDate& pvm, bool vertailu = false);
    QString tositeTunnus(int tunniste, const QDate& pvm, const QString& sarja, bool samakausi = false, bool vertailu = false) const override;

    void yhteysAvattu(YhteysModel *model);

    /**
     * @brief Kääntää tekstin tulkki.json tai .ts -tiedostojen avulla。
     * @param teksti Käännettävä teksti
     * @param kieli Kielikoodi (fi, sv, en, zh ...)
     * @return Käännetty teksti
     *
     * Tämä funktio on nyt kahdella versiolla：
     * - kaanna(const QString&)  → käyttää nykyistä Kielet::nykyinen()
     * - kaanna(const QString&, const QString&) → käytä raporttikohtaista kielikoodia
     */
    QString kaanna(const QString& teksti) const;                 // 🔹 新增简版
    QString kaanna(const QString& teksti, const QString& kieli) const override;  // 🔹 报表指定语言

    void asetaTositeSarjat(const QStringList& sarjat) { tositesarjat_ = sarjat; }
    QStringList tositeSarjat() const { return tositesarjat_; }

    VakioViiteModel* vakioViitteet() const override { return vakioviitteet_; }
    HuoneistoModel* huoneistot() const override { return huoneistot_; }
    RaporttiValinnat* raporttiValinnat() const override { return raporttiValinnat_; }

    void odotusKursori(bool on);

signals:
    void tietokantaVaihtui();
    void kirjanpitoaMuokattu();
    void perusAsetusMuuttui();
    void inboxMuuttui();
    void tilikausiPaatetty();
    void tilikausiAvattu();
    void onni(const QString& teksti, Kirjanpito::Onni onni = Onnistui);
    void tietokantavirhe(QString virheilmoitus);
    void logoMuuttui();

public slots:
    bool avaaTietokanta(const QString& tiedosto, bool ilmoitaVirheesta = true);
    bool lataaUudelleen();
    void asetaHarjoitteluPvm(const QDate& pvm);
    void logoSaapui(QVariant *reply);

protected:
    QString polkuTiedostoon_;
    QSqlDatabase tietokanta_;
    QMap<QString,QString> viimetiedostot;
    QDate harjoitusPvm;

    AsetusModel *asetusModel_;
    TiliModel *tiliModel_;
    TilikausiModel *tilikaudetModel_;
    KohdennusModel *kohdennukset_;
    VerotyyppiModel *veroTyypit_;
    TilityyppiModel *tiliTyypit_;
    TuoteModel *tuotteet_;
    RyhmatModel *ryhmat_;
    AlvIlmoitustenModel *alvIlmoitukset_;
    VakioViiteModel *vakioviitteet_;
    HuoneistoModel *huoneistot_;
    RaporttiValinnat *raporttiValinnat_;
    LiiteCache *liiteCache_ = nullptr;
    QPrinter *printer_;

    QTemporaryDir *tempDir_;
    QImage logo_;
    QSettings* settings_ = nullptr;
    QString portableDir_;
    QStringList virheloki_;
    QNetworkAccessManager* networkManager_;

    PilviModel *pilviModel_;
    SQLiteModel *sqliteModel_;
    YhteysModel *yhteysModel_;
    TositeTyyppiModel *tositeTyypit_;
    KiertoModel* kiertoModel_;
    ToiminimiModel* toiminimiModel_;
    BannerModel* bannerit_;

    QStringList tositesarjat_;
    Tuonti::TuontiInfo tuontiInfo_;
    int waitCursorDepth_ = 0;

public:
    static Kirjanpito *db();
    static void asetaInstanssi(Kirjanpito* kp);
    static QString satujono(int pituus = 10);
    QString portableDir() const { return portableDir_; }
    QNetworkAccessManager* networkManager() { return networkManager_; }
    PilviModel* pilvi() { return pilviModel_; }
    // Saako käyttäjä muuttaa tilikarttaa ja tiliasetuksia? Pilvessä vain
    // tilitoimiston kirjanpitäjä (kirjanpitokohtainen services.admin) tai
    // supervalvoja; asiakas ei (käyttäjän päätös 20.11.2026). Paikallinen
    // kirjanpito: aina.
    bool tilitHallittavissa();
    SQLiteModel* sqlite() { return sqliteModel_; }

private:
    static Kirjanpito *instanssi__;
    static QString ohjeOsoite__;
    void paivita(int versioon);
};

// 🔹 全局函数声明保持不变
Kirjanpito* kp();
KpKysely *kpk(const QString& polku = QString(), KpKysely::Metodi metodi = KpKysely::GET);
QIcon lippu(const QString& kielikoodi);
QString tulkkaa(const QString& teksti, const QString& kieli = QString());
int yleinenAlv(const QDate& pvm);
int alennettuAlv(const QDate& pvm);
double vakioAlv(double prosentti, const QDate& pvm);
// Päivänä voimassa olevat alv-kannat tekstinä ("25,50 %" ...) valintalistoille
QStringList voimassaOlevatAlvKannat(const QDate& pvm);
// Täyttää muokattavan kantavalinnan päivän kannoilla, nykyinen arvo säilyy
void asetaAlvKannat(QComboBox* combo, const QDate& pvm);

#endif // KIRJANPITO_H
