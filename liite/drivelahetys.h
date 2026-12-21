#ifndef DRIVELAHETYS_H
#define DRIVELAHETYS_H

#include <QObject>
#include <QByteArray>
#include <QPointer>
#include <QTimer>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;

/**
 * @brief Lähettää yhden tiedoston suoraan Google Driveen kertakäyttöiseen
 *        (resumable upload) osoitteeseen
 *
 * Osoite saadaan palvelimelta, eikä tämä luokka käsittele mitään tunnuksia.
 * Katkennut lähetys jatkuu siitä, mihin asti Google on tiedoston saanut.
 */
class DriveLahetys : public QObject
{
    Q_OBJECT
public:
    DriveLahetys(QNetworkAccessManager* manageri, const QUrl& osoite,
                 const QByteArray& data, QObject* parent = nullptr);
    ~DriveLahetys() override;

    /// jatka = kysytään ensin Googlelta, paljonko tiedostosta on jo perillä
    void aloita(bool jatka = false);
    /// Keskeyttää ja peruu lähetyksen myös Googlen päässä
    void peru();

    // Testejä varten
    void asetaViiveet(int uudelleenMs, int jumiMs) { viiveMs_ = uudelleenMs; jumiMs_ = jumiMs; }

signals:
    void edistyi(qint64 lahetetty);
    void katkesi();
    void valmis();
    /// http = 0, kun verkkoyhteys ei palautunut
    void virhe(int http);

private:
    QNetworkRequest pyynto() const;
    void laheta(qint64 alku);
    void kysyTila();
    void seuraa(QNetworkReply* reply);
    void vastaus(QNetworkReply* reply);
    void yritaUudelleen(int http);

    static constexpr int kMaxYritykset = 8;

    QNetworkAccessManager* manageri_;
    QUrl osoite_;
    QByteArray data_;
    QPointer<QNetworkReply> reply_;
    QTimer vahti_;      // katkaisee pyynnön, joka ei etene
    QTimer viive_;      // odotus ennen uutta yritystä
    qint64 perilla_ = 0;
    int yritykset_ = 0;
    int viiveMs_ = 1000;
    int jumiMs_ = 90000;
};

#endif // DRIVELAHETYS_H
