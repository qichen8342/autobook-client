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

#ifndef KITUPIIKKIIKKUNA_H
#define KITUPIIKKIIKKUNA_H

#include <QMainWindow>
#include <QMap>
#include <QVector>
#include <QStack>

class QStackedWidget;
class QLabel;
class QAction;
class QActionGroup;
class QToolBar;
class AloitusSivu;
class SelausWg;
class KiertoSivu;
class RaporttiSivu;
class MaaritysSivu;
class ArkistoSivu;
class LaskuSivu;
class AlvSivu;
class OnniWidget;
class HubToimistoSivu;

class QDateEdit;
class QDockWidget;

class TallennettuWidget;
class AssistantControlClient;
class AiAvustaja;
class AssistantInfoPipeServer;
class IntegrationTestUiAutomation;

#include "db/tilikausi.h"
#include "kitupiikkisivu.h"
#include "db/kirjanpito.h"

#include "pilvi/pilvikayttaja.h"
#include "kirjaus/kirjaussivu.h"

/**
 * @brief Ohjelmiston pääikkuna
 *
 * Pääikkunassa on vasemmalla työkalurivi, josta toimintosivu valitaan
 *
 */
class KitupiikkiIkkuna : public QMainWindow
{
    Q_OBJECT

    friend class IntegrationTestUiAutomation;
    friend class TestBlackbox;

public:
    KitupiikkiIkkuna(QWidget *parent = nullptr);
    ~KitupiikkiIkkuna();

    enum Sivu { ALOITUSSIVU, KIRJAUSSIVU, SELAUSSIVU, KIERTOSIVU, LASKUTUSSIVU, TULOSTESIVU, ARKISTOSIVU, ALVSIVU, MAARITYSSIVU, HUBTOIMISTOSIVU, MAJAVASIVU, SALARYSIVU, SYSTEMSIVU, SIVUT_LOPPU    };

signals:

public slots:
    /**
     * @brief Vaihtaa näytettävän sivun
     * @param mikasivu Mikä sivu näytetään (enum)
     */
    void valitseSivu(int mikasivu, bool paluu = false, bool siirry=true);
    void sovitaSivupalkki(int korkeus = 0);

    void paivitaAktiivisuudet(bool resetToHome = true);

    void palaaSivulta();

    void selaaTilia(int tilinumero, const Tilikausi &tilikausi);

    void uusiKirjausIkkuna();
    void uusiSelausIkkuna();
    void uusiLasku();
    void naytaToimisto(const QString& id);    

    void naytaTallennettu(int tunnus, const QDate& paiva, const QString& sarja, int tila);

public:
    IntegrationTestUiAutomation* integrationUiAutomation() const { return integrationUiAutomation_; }

    // Re-applies the sidebar's own instance-level stylesheet using the
    // current theme's accent color (falls back to the AutoBook brand navy
    // for "Oletus"/no theme). A widget-instance stylesheet always wins over
    // qApp->setStyleSheet(), which is why the sidebar previously stayed
    // navy regardless of the selected color theme -- called from
    // UlkoasuMaaritys::vaihdaTeema()/sovellaTallennettuTeema() via the
    // static instanssi__ pointer below, since those live in a different,
    // unrelated widget with no direct reference to the main window.
    void paivitaSivupalkinVari();

    // Accessors used by settings sub-widgets that need to jump to a
    // different main-window page (e.g. VeroMaaritys linking to Perusvalinnat
    // or to the customer register) via the static instanssi__ pointer below,
    // mirroring the existing paivitaSivupalkinVari() access pattern.
    MaaritysSivu* maaritysSivu() const { return maarityssivu; }
    LaskuSivu* laskutusSivu() const { return laskutussivu; }

    static KitupiikkiIkkuna* instanssi__;

protected slots:
    void aktivoiSivu(QAction* aktio);
    void naytaTosite(int tositeid, QList<int> lista = QList<int>(), KirjausSivu::Takaisinpaluu paluu = KirjausSivu::PALATAAN_AINA);
    void ktpKasky(const QString &kasky);

    /**
     * @brief Näyttää lyhyen ajan viestiä onnistumisesta
     * @param teksti Näytettävä teksti
     */
    void naytaOnni(const QString& teksti, Kirjanpito::Onni tyyppi = Kirjanpito::Onnistui);

    /**
     * @brief Avaa ohjeen selaimeen
     */
    void ohje();

    void siirryTositteeseen();

    /**
     * @brief Kirjaa ensimmäisen tositteen Kirjattavien kansiosta
     */
    void kirjaaKirjattavienKansiosta();

    void paivitaPossu();

protected:
    void mousePressEvent(QMouseEvent *event);
    bool eventFilter(QObject *watched, QEvent *event);
    void closeEvent(QCloseEvent* event);
    void resizeEvent(QResizeEvent* event);

protected:

    QStackedWidget *pino;
    QToolBar *toolbar;
    QActionGroup *aktioryhma;

    QAction* sivuaktiot[SIVUT_LOPPU ];
    KitupiikkiSivu* sivut[SIVUT_LOPPU ];

    QDockWidget *harjoitusDock = nullptr;
    QLabel *harjoitusTeksti_ = nullptr;
    // Näkyy, kun kirjanpitoon on sidottu testivarmenne (vain luku -tila)
    QDockWidget *testiDock_ = nullptr;
    QLabel *testiTeksti_ = nullptr;
    QDockWidget *inboxDock;

    TallennettuWidget* tallennettuWidget_;

    AloitusSivu *aloitussivu;
    KirjausSivu *kirjaussivu;
    LaskuSivu *laskutussivu;
    SelausWg *selaussivu;
    KiertoSivu* kiertosivu;
    RaporttiSivu *raporttisivu;
    MaaritysSivu *maarityssivu;
    ArkistoSivu *arkistosivu;
    AlvSivu *alvsivu;
    HubToimistoSivu* hubToimistoSivu;
    HubToimistoSivu* majavaSivu;
    HubToimistoSivu* salarySivu;
    HubToimistoSivu* systemSivu;

    KitupiikkiSivu *nykysivu;

    QStack<int> edellisetIndeksit;

    QAction* uusiKirjausAktio;
    QAction* uusiSelausAktio;
    QAction* uusiLaskuAktio;
    QAction* ohjeAktio_ = nullptr;

    OnniWidget* onni_;

    AssistantControlClient* assistantClient_ = nullptr;
    AiAvustaja* aiAvustaja_ = nullptr;
    AssistantInfoPipeServer* assistantInfoPipeServer_ = nullptr;
    IntegrationTestUiAutomation* integrationUiAutomation_ = nullptr;
    qint64 assistantProcessId_ = 0;



protected:
    QAction *lisaaSivu(const QString& nimi, const QString& kuva,
                          const QString& vihje, const QString& pikanappain, Sivu sivutunnus, KitupiikkiSivu *sivu);
    void lisaaSivut();

    void luoHarjoitusDock();
    void luoTestiDock();
    void paivitaTestiDock();
    void paivitaHarjoitusDock();
    bool hallintaSivulla() const;
    bool siirryKohdeSivulle();
    void luoInboxDock();

    void suljeIkkunat();

    void paivitaValikkoTekstit();
    void tuoJarjestelmaan(const QString& batchId);

    void toggleAssistant();
    void lahetaAssistantKomento(const QString& komento, int yrityksia);
    void suljeAssistant();

    /** Kysyy verkkosivuilta tallentamattomista tiedoista ja sulkee sitten ikkunan */
    void tarkistaVerkkosivutJaSulje();
    bool sulkuTarkistus_ = false;       ///< kysely verkkosivuille kesken
    bool sulkuTarkistettu_ = false;     ///< verkkosivut tarkistettu, saa sulkea


};

#endif // KITUPIIKKIIKKUNA_H
