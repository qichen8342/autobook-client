#ifndef VEROMAARITYS_H
#define VEROMAARITYS_H

#include "tallentavamaarityswidget.h"
#include <QDate>

class VeroVarmenneTila;

namespace Ui {
    class VeroMaaritys;
}

class VeroMaaritys : public TallentavaMaaritysWidget
{
    Q_OBJECT
public:
    VeroMaaritys();
    ~VeroMaaritys();

    bool nollaa() override;
    bool onkoMuokattu() override;
    bool tallenna() override;

    /** Maksuperusteisen alvin alku/loppu: alv-kauden ensimmäinen päivä
     *  (kaudenPituus kuukausina, 0 = kirjanpidon asetus) */
    static QDate maksuAlvKaudenAlku(const QDate& pvm, int kaudenPituus = 0);
    /** Sama ylöspäin pyöristäen: pvm, jos kauden alku, muuten seuraavan kauden alku */
    static QDate maksuAlvSeuraavaAlku(const QDate& pvm, int kaudenPituus = 0);

protected:
    void changeEvent(QEvent* event) override;
    void varmenneTiedotSaapuu(QVariant* data);

    void tilaPaivitetty();

    void haeViitteet();
    void viitteetSaapuu(QVariant* data);

    void lisaaVarmenne();
    void poistaVarmenne();

    void paivitaMaksuAlvTieto();
    void maksuAlv();

    void alvLukkoPurku();

    void avaaLinkki(const QString& linkki);

    // Yhteisön ennakkovero (pilvi muodostaa kuukausittaisen laskun)
    void luoEnnakkovero();
    void paivitaEnnakkoveroTekstit();
    class QGroupBox* ennakkoveroGroup_ = nullptr;
    class QDoubleSpinBox* ennakkoveroSumma_ = nullptr;
    class QComboBox* ennakkoveroEria_ = nullptr;
    class QSpinBox* ennakkoveroEraPaiva_ = nullptr;
    class QDateEdit* ennakkoveroAlkaa_ = nullptr;
    class QLabel* ennakkoveroSummaLabel_ = nullptr;
    class QLabel* ennakkoveroEriaLabel_ = nullptr;
    class QLabel* ennakkoveroEraPaivaLabel_ = nullptr;
    class QLabel* ennakkoveroAlkaaLabel_ = nullptr;
    class QLabel* ennakkoveroInfo_ = nullptr;
    class QLineEdit* ennakkoveroIban_ = nullptr;
    class QPushButton* ennakkoveroIbanOletus_ = nullptr;
    class QLabel* ennakkoveroIbanLabel_ = nullptr;
    QString oletusIban_;    // Verohallinnon oletustili (pilvi), vain näyttöön
    class QPushButton* haeViiteNappi_ = nullptr;
    class TiliCombo* yksityisnostoCombo_ = nullptr;
    class QLabel* yksityisnostoLabel_ = nullptr;
    void haeViiteVerohallinnosta();
    class QPushButton* haeEnnakkoNappi_ = nullptr;
    void haeEnnakkoveroVerohallinnosta();
    class QPushButton* haeOmaViiteNappi_ = nullptr;
    void haeOmaViiteVerohallinnosta();
    class QLabel* ennakkoveroOhje_ = nullptr;
    int latausKierros_ = 0;     // kasvaa jokaisessa nollaa(): vanhat vastaukset hylätään
    void paivitaOhjeteksti();

private:
    Ui::VeroMaaritys* ui;
    // Verohallinnolta saatu kauden pituus (kk), 0 jos ei saatavilla
    int kausiVerottajalta_ = 0;
    QString ohjeLisa_;
    VeroVarmenneTila *tila;
};

#endif // VEROMAARITYS_H
