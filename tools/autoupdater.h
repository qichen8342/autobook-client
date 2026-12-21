#ifndef AUTOUPDATER_H
#define AUTOUPDATER_H

#include <QObject>

class QNetworkAccessManager;

// Ohut kääre WinSparklen ympärille. Kaikki WinSparkle-kutsut kulkevat
// tämän luokan kautta, jotta loput ohjelmasta ei tarvitse tietää
// alustakohtaisesta kirjastosta.
//
// Taustalla tapahtuva tarkistus ei näytä mitään ikkunaa -- se vain hakee
// appcast.xml:n hiljaa ja päivittää paivitysSaatavilla()-tilan. Asetussivu
// näyttää tämän napin tekstinä ("Tarkista päivitykset" / "Asenna päivitys").
// Vasta käyttäjän oma klikkaus (tarkistaPaivitykset) avaa WinSparklen oman
// ikkunan.
class AutoUpdater : public QObject
{
    Q_OBJECT
public:
    static AutoUpdater* instance();

    // Alustaa WinSparklen (kutsutaan kerran, main()-funktiosta) ja käynnistää
    // hiljaisen taustatarkistuksen.
    static void alusta();

    // Sammuttaa WinSparklen (kutsutaan ennen ohjelman sulkeutumista).
    static void lopeta();

    // Näyttää WinSparklen oman käyttöliittymän: tarkistaa päivitykset ja
    // kysyy käyttäjältä, ladataanko ja asennetaanko uusi versio. Kutsutaan
    // vain käyttäjän omasta pyynnöstä (napista), ei koskaan automaattisesti.
    static void tarkistaPaivitykset();

    // Onko taustatarkistus löytänyt käytössä olevaa uudemman version?
    bool paivitysSaatavilla() const { return paivitysSaatavilla_; }

signals:
    // Emitoituu kun paivitysSaatavilla()-tila muuttuu.
    void tilaMuuttui();

private:
    explicit AutoUpdater(QObject* parent = nullptr);
    void tarkistaTaustalla();

    QNetworkAccessManager* verkko_ = nullptr;
    bool paivitysSaatavilla_ = false;
};

#endif // AUTOUPDATER_H
