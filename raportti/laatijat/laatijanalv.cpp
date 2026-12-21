#include "laatijanalv.h"

#include "alv/alvlaskelma.h"

LaatijanAlv::LaatijanAlv(RaportinLaatija *laatija, const RaporttiValinnat &valinnat)
    : LaatijanRaportti(laatija, valinnat)
{

}

void LaatijanAlv::laadi()
{
    laskelma = new AlvLaskelma(this, kielikoodi());
    connect( laskelma, &AlvLaskelma::valmis, this, &LaatijanAlv::laadittu);
    connect( laskelma, &AlvLaskelma::laskuVirhe, this, [this](const QString&) {
        // Without this, a failed query inside laske() would never call
        // valmis(), leaving the caller's wait cursor stuck forever.
        if( laskelma ) {
            delete laskelma;
            laskelma = nullptr;
        }
        tyhja();
    });
    laskelma->laske( valinnat().arvo(RaporttiValinnat::AlvAlkuPvm).toDate(),
                     valinnat().arvo(RaporttiValinnat::AlvLoppuPvm).toDate());
}

void LaatijanAlv::laadittu(RaportinKirjoittaja kirjoittaja)
{
    rk = kirjoittaja;
    if( laskelma )
        delete laskelma;
    laskelma = nullptr;
    valmis();
}
