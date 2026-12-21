#ifndef ALVKAUSIMUUTOS_H
#define ALVKAUSIMUUTOS_H

#include <QDate>

class AsetusModel;

/**
 * @brief Arvonlisäveron verokauden (1, 3 tai 12 kk) muutoksen säännöt
 *
 * Verohallinnon ohje (vero.fi, "Verokauden muutos"):
 *  - pidempi kausi alkaa hakemista seuraavan kalenterivuoden alusta
 *  - lyhyempi kausi alkaa hakemista seuraavan lyhyemmän kauden alusta
 *  - kautta on noudatettava vähintään vuoden ajan
 *  - ratkaisee aina Verohallinnon päätös
 *
 * Kun kaudet saadaan Verohallinnolta, kausi otetaan sieltä eikä käyttäjä voi
 * muuttaa sitä. Muutoin muutos tallennetaan odottamaan voimaantuloaan.
 */
namespace AlvKausiMuutos {

// Asetusavaimet odottavalle muutokselle ja viimeisimmälle muutokselle
extern const char* ODOTTAVA;         // uusi kauden pituus kuukausina
extern const char* ODOTTAVA_ALKAA;   // päivä, jolloin odottava muutos tulee voimaan
extern const char* MUUTETTU;         // päivä, jolloin kautta viimeksi muutettiin

/** Päivä, jolloin muutos nykyisestä uuteen tulee voimaan (tanaan = hakupäivä).
 *  Virheellinen päivä, jos kausi ei muutu tai pituus on tuntematon. */
QDate voimaantulo(int nykyinen, int uusi, const QDate& tanaan);

/** Onko edellisestä muutoksesta alle 12 kuukautta (Verohallinnon vähimmäisaika). */
bool alleVuosiEdellisesta(const QDate& muutettu, const QDate& tanaan);

/** Ottaa odottavan muutoksen käyttöön, kun sen voimaantulopäivä on tullut.
 *  Palauttaa true, jos asetusta muutettiin. */
bool sovellaOdottava(AsetusModel* asetukset, const QDate& tanaan);

/** Kauden pituus kuukausina Verohallinnon kaudesta (AlvKausi::KaudenPituus),
 *  0 jos ei tiedossa. */
int kuukausina(int kaudenPituus);

/** Asettaa kauden pituuden Verohallinnon tiedon mukaiseksi ja poistaa
 *  odottavan muutoksen. Palauttaa aiemman asetuksen, jos se muuttui,
 *  muuten 0 (ei muutosta tai Verohallinnon kausi ei tiedossa). */
int synkronoi(AsetusModel* asetukset, int verottajaltaKk);

/** Kauden pituuden nimi (1, 3, 12 kk). */
QString nimi(int kk);

}

#endif // ALVKAUSIMUUTOS_H
