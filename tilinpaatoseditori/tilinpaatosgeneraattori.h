#ifndef TILINPAATOSGENERAATTORI_H
#define TILINPAATOSGENERAATTORI_H

#include <QObject>
#include "db/tilikausi.h"

class TilinpaatosGeneraattori : public QObject
{
    Q_OBJECT
public:
    explicit TilinpaatosGeneraattori(const Tilikausi& tilikausi, QObject *parent = nullptr);
    void generoi();

    QString html() const;
    QStringList raportit() const;

    enum SaldoTyyppi { Nykyinen, NykyinenAlku, Edellinen, EdellinenAlku};
protected:
    void tilaaSaldot();
    void tilaaSaldo(SaldoTyyppi tyyppi);
    // Split out of tilaaSaldo() so a test can exercise the failure path
    // directly with a fake KpKysely instead of triggering a real network
    // request.
    void virheJalkeenSaldo(class KpKysely* kysely);
    void saldotSaapuu(SaldoTyyppi tyyppi, QVariant* data);
    void jatka();

    // Overridable so a test can verify the failure path (counter decrement +
    // jatka() re-check) without a real QMessageBox blocking on a click that
    // never comes.
    virtual void naytaVirhe(const QString& otsikko, const QString& viesti);

    void tekstiRivi(const QString& rivi);

    bool ehto(const QString ehto);
    bool kyssariTesti(const QString& ehto);
    void atRivi(const QString& rivi);
    QString henkilostoTaulukko(const QString& teksti);
    Euro laskenta(const QString& kaava);

signals:
    void valmis();


protected:
    class TilinSaldot {
    public:
        explicit TilinSaldot();

        void setSaldo(TilinpaatosGeneraattori::SaldoTyyppi tyyppi, Euro saldo);
        Euro saldo(const QString& tyyppi) const;

    protected:
        Euro saldo_;
        Euro alkusaldo_;
        Euro edellinen_;
        Euro edellinenAlku_;
    };

protected:
    Tilikausi tilikausi_;

    QMap<QString, TilinSaldot> saldot_;
    QMap<QString, Euro> muuttujat_;
    int tilattuja_ = 0;

    QStringList raportit_;
    QString html_;

    static QRegularExpression tunnisteRe__;
    static QRegularExpression raporttiRe__;
    static QRegularExpression kaavaRe__;
    static QRegularExpression ehtoRe__;
};

#endif // TILINPAATOSGENERAATTORI_H
