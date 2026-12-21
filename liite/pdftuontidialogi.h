#ifndef PDFTUONTIDIALOGI_H
#define PDFTUONTIDIALOGI_H

#include <QDialog>
#include <QElapsedTimer>
#include <QList>
#include <QPair>
#include <QTimer>
#include <QUrl>

class DriveLahetys;
class QDialogButtonBox;
class QLabel;
class QNetworkAccessManager;
class QProgressBar;
class QPushButton;
class QRadioButton;

/**
 * @brief Tuontitositteelle lisätyt pdf-tiedostot: valinta (pilveen
 *        tunnistettavaksi tai liitteeksi), OK, edistymispalkki ja
 *        automaattinen sulkeutuminen
 *
 * Mitään ei lähetetä ennen kuin käyttäjä painaa OK. Palvelimen kanssa
 * keskustelee kutsuja (NaytaLiiteWidget) signaalien kautta.
 */
class PdfTuontiDialogi : public QDialog
{
    Q_OBJECT
public:
    using Tiedosto = QPair<QString,QByteArray>;     // polku, sisältö

    /// Palvelimen käsittely hylkää tätä pidemmät pdf-tiedostot kokonaan
    static constexpr int kMaxSivut = 200;

    PdfTuontiDialogi(const QList<Tiedosto>& tiedostot, const QString& kirjanpito, QWidget* parent = nullptr);

    // Pilveen: vastaukset signaaliin osoiteTarvitaan
    void osoiteSaatu(const QUrl& osoite);
    void joLadattu();
    void epaonnistui(const QString& selitys);

    // Liitteeksi: tavuja lähetetty kaikista liitteistä yhteensä
    void liitteetEdistyi(qint64 lahetetty, qint64 yhteensa);

    void reject() override;

signals:
    void osoiteTarvitaan(const QString& nimi, const QByteArray& data);
    void lisaaLiitteiksi();
    /// uusia = montako tiedostoa lähetettiin, vanhoja = montako oli jo perillä
    void lahetettyPilveen(int uusia, int vanhoja);

private:
    void aloita();
    void kasittele();       // nykyinen tiedosto
    void seuraava();
    void valmis();
    void yritaUudelleen();
    void paivita();
    void asetaTiedot(const QString& teksti);
    QString nimi() const;
    QString lyhytNimi() const;
    bool ehkaPerilla() const;
    static QString kesto(qint64 ms);

    QList<Tiedosto> tiedostot_;
    int indeksi_ = 0;
    int uusia_ = 0;
    int vanhoja_ = 0;

    QNetworkAccessManager* manageri_;
    DriveLahetys* lahetys_ = nullptr;

    enum Tila { VALINTA, VALMISTELU, LATAA, KATKOS, VIRHE, LIITTEET, VALMIS };
    Tila tila_ = VALINTA;
    QString virhe_;

    qint64 kaikki_ = 0;         // kaikkien tiedostojen tavut
    qint64 edelliset_ = 0;      // jo valmiiden tiedostojen tavut
    qint64 lahetetty_ = 0;      // nykyisestä tiedostosta
    QElapsedTimer kello_;
    QList<QPair<qint64,qint64>> naytteet_;      // (ms, tavut) nopeuden arviointiin
    QTimer paivitys_;

    static constexpr int kPalkinLeveys = 300;
    static constexpr int kValinnanLeveys = 330;

    QLabel* nimet_;
    QWidget* valintaWidget_;
    QWidget* edistymisWidget_;
    QRadioButton* pilveen_;
    QRadioButton* liitteeksi_;
    QProgressBar* palkki_;
    QLabel* tiedot_;
    QPushButton* ok_;
    QPushButton* uudelleen_;
    QPushButton* peruuta_;
};

#endif // PDFTUONTIDIALOGI_H
