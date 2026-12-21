#ifndef LASKUTUONTIDIALOGI_H
#define LASKUTUONTIDIALOGI_H

#include <QDialog>
#include <QByteArray>
#include <QVariant>
#include <QDate>

class QLabel;
class QTableWidget;
class QPushButton;

// Myyntilaskujen joukkotuonti CSV-tiedostosta luonnoksiksi.
// Palvelin (POST /myyntilaskut/tuo) jäsentää ja tarkastaa tiedoston:
// ensin ?dryRun=1 (esitarkastus, ei tallenna), sitten ?dryRun=0, joka
// tallentaa kaikki laskut yhdessä transaktiossa (kaikki tai ei mitään).
class LaskuTuontiDialogi : public QDialog
{
    Q_OBJECT
public:
    explicit LaskuTuontiDialogi(QWidget *parent = nullptr);

    void reject() override;

signals:
    // Tuotujen laskujen päivämääräväli, jotta lista voi näyttää ne
    void tuotu(const QDate& alku, const QDate& loppu);

private:
    void valitseTiedosto();
    void lataaPohja();
    void tarkasta();
    void tuo();
    void laheta(bool kokeilu);
    void naytaVastaus(const QVariantMap& vastaus);
    void naytaVirhe(const QString& selitys);
    QString virheTeksti(const QVariantMap& rivi) const;

    QLabel* tiedostoLabel_;
    QLabel* tilaLabel_;
    QTableWidget* taulu_;
    QTableWidget* laskuTaulu_;
    QLabel* huomioLabel_;
    void naytaLaskut(const QVariantList& laskut, bool tallennettu);
    void asetaVarma();
    QPushButton* tuoNappi_;
    QPushButton* valitseNappi_;

    QByteArray data_;
    QString tiedostonimi_;
    QString avain_;
    bool tarkastettuOk_ = false;
    bool epavarma_ = false;    // tuonnin tulos tuntematon (esim. verkkovirhe): avain säilytetään
    bool kaynnissa_ = false;   // pyyntö kesken: ei sulkemista eikä uutta tiedostoa
    QPushButton* peruNappi_ = nullptr;
    void asetaKaynnissa(bool kaynnissa);
};

#endif // LASKUTUONTIDIALOGI_H
