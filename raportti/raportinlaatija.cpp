

#include "raportinlaatija.h"

#include "raporttivalinnat.h"
#include "raportinkirjoittaja.h"

#include "laatijat/laatijanraportti.h"
#include "laatijat/laatijanpaivakirja.h"
#include "laatijat/laatijanpaakirja.h"
#include "laatijat/laatijantositeluettelo.h"
#include "laatijat/laatijantaseerittely.h"
#include "laatijat/laatijanmyynti.h"
#include "laatijat/laatijanlaskut.h"
#include "laatijat/laatijantilikartta.h"
#include "laatijat/laatijantasetulos.h"
#include "laatijat/laatijanalv.h"
#include "laatijat/laatijankuukausiraportti.h"

#include "kieli/kielet.h"
#include "db/kirjanpito.h"


RaportinLaatija::RaportinLaatija(QObject *parent)
    : QObject(parent)
{
}

void RaportinLaatija::laadi(const RaporttiValinnat &valinnat)
{
    // ① 缓存报表语言：优先报表选项 → 空则回退当前语言
    kielikoodi_ = Kielet::normalizeLang2(valinnat.arvo(RaporttiValinnat::Kieli).toString());
    if (kielikoodi_.isEmpty())
        kielikoodi_ = Kielet::instanssi() ? Kielet::normalizeLang2(Kielet::instanssi()->nykyinen()) : QString();

    LaatijanRaportti* raportti = nullptr;
    const QString tyyppi = valinnat.arvo(RaporttiValinnat::Tyyppi).toString();

    if (tyyppi == "paivakirja")
        raportti = new LaatijanPaivakirja(this, valinnat);
    else if (tyyppi == "paakirja")
        raportti = new LaatijanPaakirja(this, valinnat);
    else if (tyyppi == "tositeluettelo")
        raportti = new LaatijanTositeLuettelo(this, valinnat);
    else if (tyyppi == "taseerittely")
        raportti = new LaatijanTaseErittely(this, valinnat);
    else if (tyyppi == "myynti")
        raportti = new LaatijanMyynti(this, valinnat);
    else if (tyyppi == "laskut")
        raportti = new LaatijanLaskut(this, valinnat);
    else if (tyyppi == "tililuettelo")
        raportti = new LaatijanTilikartta(this, valinnat);
    else if (tyyppi == "alv")
        raportti = new LaatijanAlv(this, valinnat);
    else if (valinnat.onko(RaporttiValinnat::Kuukausittain))
        raportti = new LaatijanKuukausiRaportti(this, valinnat);
    else
        raportti = new LaatijanTaseTulos(this, valinnat);

    raportti->laadi();
}

void RaportinLaatija::valmis(LaatijanRaportti *raportti)
{
    emit raporttiValmis(raportti->raportinKirjoittaja(), raportti->valinnat());
    raportti->deleteLater();
}

void RaportinLaatija::tyhja(LaatijanRaportti *raportti)
{
    emit tyhjaRaportti(raportti->valinnat());
    raportti->deleteLater();
}

QString RaportinLaatija::kaanna(const QString &avain) const
{
    return kp()->kaanna(avain, kielikoodi_);
}
