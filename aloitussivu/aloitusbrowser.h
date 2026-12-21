#ifndef ALOITUSBROWSER_H
#define ALOITUSBROWSER_H

#include <QTextBrowser>
#include <QTimer>
#include "aloitusinfot.h"
#include "model/euro.h"
#include "qdatetime.h"

class Tili;

class AloitusBrowser : public QTextBrowser
{
    Q_OBJECT
public:
    AloitusBrowser(QWidget* parent = nullptr);

    void paivita();

    void haSaldot(const QDate& saldoPvm);
    void asetaTilioimatta(int tilioimatta);
    void asetaVerkkolaskuVirheita(int virheita);

protected:
    void naytaPaivitetty();
    void paivitaAvattu();

    void vinkkaa(const QString& luokka, const QString& otsikko, const QString& teksti,
                 const QString& linkki = QString(), const QString kuva = QString(), const QString ohjelinkki = QString());

    void paivitaVinkit();
    void eiOikeuttaUrputus();

    void paivitaVarmuuskopioVinkki();
    void paivitaTestiVinkki();
    void paivitaTiliointiVinkki();
    void paivitaVerkkolaskuVinkki();
    void paivitaVerotonValitus();
    void paivitaPaivitysVinkki();
    void paivitaAloitusVinkit();
    void paivitaAlvVinkki();
    struct AlvMyohassa { QDate alku; QDate loppu; QDate era; };
    void naytaAlvMyohassa(const QList<AlvMyohassa>& kaudet);
    void paivitaPalkkaVinkki();
    void paivitaTilikausiVinkki();
    void paivitaTilinpaatosVinkki();
    void paivitaExtraVinkki();

    void paivitaSaldot();
    void saldotSaapuu(QVariant* data);
    void haeVirheRivit();
    void virheRivitSaapuvat(QVariant* data);
    QString saldoTaulu();

    QString memo() const;

    void naytaTervetuloa();    

private:
    class SaldoTieto {
    public:
        SaldoTieto();
        SaldoTieto(const QString& tilinumero, const QString& saldo);

        Tili *tili() const;
        Euro saldo() const;
        int tilinumero() const;
    private:
        int tilinumero_;
        Euro saldo_;

    };

private:
    AloitusInfot vinkit_;

    int tilioimatta_ = 0;
    int verkkolaskuVirheita_ = 0;
    int saldollisia_ = 0;

    QDate saldoPvm_;

    QList<SaldoTieto> saldot_;

    // Saldohaku on kesken: tilikauden tuloksen tilalla näytetään
    // "Lasketaan...". Hakunumerolla ohitetaan vanhentuneet vastaukset,
    // jos uusi haku on käynnistetty ennen edellisen valmistumista.
    bool saldotHaetaan_ = false;
    int saldoHakuNro_ = 0;
    // Peräkkäiset päivitys- ja saldopyynnöt (kirjanpidon avaus laukaisee niitä
    // useita) kootaan yhdeksi: yksi /saldot-haku ja yksi sivun piirto
    QTimer* saldoAjastin_ = nullptr;
    QTimer* piirtoAjastin_ = nullptr;
    void piirraNyt();

    // /saldot/virheet -haun tulos (rivit, joilta puuttuu tili ja jotka
    // aiheuttavat taseen epätasapainon). Tyhjä ennen kuin haku on
    // valmistunut tai jos tasetta ei ole todettu epätasapainoiseksi.
    bool virheRivitHaettu_ = false;
    QVariantList virheRivit_;

    // Palvelimen /api/palkat/filing-status: edellisen ja kuluvan kuukauden
    // tulorekisteri-ilmoitusten tila. Avain = pilvi-id + päivä, jotta haetaan
    // kerran päivässä per kirjanpito; epäonnistuessa näytetään kalenterimuistutus.
    QString palkkaTilaAvain_;
    bool palkkaTilaSaatu_ = false;
    QVariantList palkkaTila_;
    void haePalkkaTila();
};

#endif // ALOITUSBROWSER_H
