#ifndef KUUKAUSIVALITSIN_H
#define KUUKAUSIVALITSIN_H

#include <QToolButton>
#include <QDate>

class QMenu;
class QLabel;
class QGridLayout;

/**
 * @brief Kuukauden valinta ruudukosta (vuosi ◀ ▶ + 4x3 kuukautta)
 *
 * Sallitun välin ulkopuoliset kuukaudet näytetään harmaana.
 * Arvo on aina kuukauden ensimmäinen päivä.
 */
class KuukausiValitsin : public QToolButton
{
    Q_OBJECT
public:
    explicit KuukausiValitsin(QWidget* parent = nullptr);

    QDate kuukausi() const { return kuukausi_; }
    void asetaKuukausi(const QDate& pvm);
    void asetaVali(const QDate& min, const QDate& max);

signals:
    void kuukausiVaihtui(const QDate& kuukausi);

protected:
    void changeEvent(QEvent* e) override;

private:
    void paivitaTeksti();
    void paivitaRuudukko();
    QDate alku(const QDate& pvm) const;

    QMenu* valikko_ = nullptr;
    QLabel* vuosiLabel_ = nullptr;
    QGridLayout* ruudukko_ = nullptr;
    QDate kuukausi_;
    QDate min_;
    QDate max_;
    int naytettavaVuosi_ = 0;
};

#endif // KUUKAUSIVALITSIN_H
