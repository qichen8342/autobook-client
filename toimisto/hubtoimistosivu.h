#ifndef HUBTOIMISTOSIVU_H
#define HUBTOIMISTOSIVU_H

#include <kitupiikkisivu.h>
#include <functional>

class QWebEngineView;

class HubToimistoSivu : public KitupiikkiSivu
{
    Q_OBJECT
public:
    enum Jarjestelma { ADMIN, MAJAVA, SALARY, SYSTEM };

    HubToimistoSivu(QWidget *parent, Jarjestelma jarjestelma = ADMIN);

    void siirrySivulle() override;

    void alustaSivu();
    void naytaSivu();

    void alusta();

    /** Onko konsolisivu ladattu, eli voiko siinä olla tallentamatonta */
    bool sivuLadattu() const;
    /** Kysyy verkkosivulta (window.autobookHasUnsaved), onko siinä
     *  tallentamattomia tietoja. Sivu, joka ei tue kyselyä, vastaa false. */
    void kysyTallentamatta(const std::function<void(bool)>& vastaus);

public slots:
    void naytaToimisto(const QString& id);

signals:
    void toimistoLinkki(const QString& id);
    void tositeLinkki(int tositeId);
    void jarjestelmaTuontiPyynto(const QString& batchId);
    void suljePyynto();
    void aloitusPyynto();

protected:
    QWebEngineView* view_ = nullptr;
    Jarjestelma jarjestelma_;
    // Minkä kirjanpidon ja kielen konsoli on viimeksi ladattu: ADMIN-sivua ei
    // ladata uudelleen joka siirtymällä (latausruutu + tyhjä taulukko välkkyi)
    QString ladattuAvain_;
    // Järjestelmäkonsoli ladataan alusta kirjanpidon vaihdon jälkeen
    bool lataaUudelleen_ = false;
    QString latausAvain() const;
    bool poistuttuKotisivulta() const;
    bool pysyKonsolissa_ = false;
};

#endif // HUBTOIMISTOSIVU_H
