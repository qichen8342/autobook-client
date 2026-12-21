#ifndef LAATIJANRAPORTTI_H
#define LAATIJANRAPORTTI_H

#include <QObject>

#include "../raportinkirjoittaja.h"
#include "../raporttivalinnat.h"

class RaportinLaatija;
class KpKysely;


class LaatijanRaportti : public QObject
{
    Q_OBJECT
public:
    LaatijanRaportti(RaportinLaatija* laatija, const RaporttiValinnat& valinnat);

    virtual void laadi() = 0;
    virtual QString nimi() const;

    RaportinKirjoittaja raportinKirjoittaja() const { return rk;}
    RaporttiValinnat valinnat() const { return valinnat_;}


protected:
    void valmis();
    void tyhja();

    // Every KpKysely a subclass' laadi() starts must be handed here too.
    // Without this, a failed query (network error, 500, auth) never calls
    // valmis()/tyhja(), which leaves the caller's wait cursor stuck forever
    // and leaks this object (it is only deleteLater()'d from valmis()/tyhja()).
    void virheJalkeenTyhja(KpKysely* kysely);

    QString kaanna(const QString& teksti) const;
    QString kielikoodi() const { return kielikoodi_; }

    QString alvTeksti(const QVariantMap& data);

protected:
    RaportinKirjoittaja rk;
private:
    RaporttiValinnat valinnat_;
    QString kielikoodi_;
    bool valmistunut_ = false;

signals:

};

#endif // LAATIJANRAPORTTI_H
