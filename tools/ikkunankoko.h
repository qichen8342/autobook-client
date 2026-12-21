#ifndef IKKUNANKOKO_H
#define IKKUNANKOKO_H

#include <QWidget>
#include <QScreen>
#include <QtGlobal>

/**
 * Lomakemaisen ikkunan (kiinteä sisältö: kenttiä, nappeja) koko sisällön mukaan.
 *
 * - Korkeus lasketaan aina sisällöstä: .ui-tiedoston suunnittelukokoa tai
 *   aiemmin tallennettua korkeutta ei käytetä, koska ne jättivät tyhjää tilaa
 *   ja painoivat painikkeet näytön alareunan alle.
 * - Leveys pidetään välillä minLeveys..maxLeveys (tallennettu leveys säilyy,
 *   jos se on välillä).
 * - Koko ikkuna pysyy näytön käytettävissä olevan alueen sisällä (90 %).
 * - Ikkuna keskitetään pääikkunan päälle (ei tallennettua sijaintia).
 *
 * Kutsu setupUi():n (ja mahdollisen restoreGeometry():n) jälkeen.
 * Taulukko- ja dokumenttinäkymille (käyttäjä venyttää ikkunaa nähdäkseen
 * enemmän) tätä ei käytetä: niille tallennettu koko on hyödyllinen.
 */
inline void sovitaSisaltoon(QWidget* ikkuna, int minLeveys = 560, int maxLeveys = 900)
{
    if( !ikkuna )
        return;
    QScreen* naytto = ikkuna->parentWidget() ? ikkuna->parentWidget()->screen() : ikkuna->screen();
    if( !naytto )
        return;
    const QRect alue = naytto->availableGeometry();
    const int ylaraja = qMin(maxLeveys, alue.width() * 9 / 10);
    const int leveys = qBound(qMin(minLeveys, ylaraja), qMax(ikkuna->width(), ikkuna->sizeHint().width()), ylaraja);
    const int korkeusLeveydelle = ikkuna->hasHeightForWidth() ? ikkuna->heightForWidth(leveys) : -1;
    const int korkeus = qMin(korkeusLeveydelle > 0 ? korkeusLeveydelle : ikkuna->sizeHint().height(),
                             alue.height() * 9 / 10);
    ikkuna->resize(leveys, korkeus);

    // Aina keskelle pääikkunaa (tai näyttöä): tallennettu sijainti ei seuraa
    // pääikkunaa, joten ikkuna avautui sivuun. Lopuksi pidetään näytöllä.
    QWidget* emo = ikkuna->parentWidget() ? ikkuna->parentWidget()->window() : nullptr;
    const QRect kohde = emo && emo->isVisible() ? emo->frameGeometry() : alue;
    QRect uusi(QPoint(0, 0), ikkuna->frameGeometry().size());
    uusi.moveCenter(kohde.center());
    if( uusi.right() > alue.right() ) uusi.moveRight(alue.right());
    if( uusi.left() < alue.left() ) uusi.moveLeft(alue.left());
    if( uusi.bottom() > alue.bottom() ) uusi.moveBottom(alue.bottom());
    if( uusi.top() < alue.top() ) uusi.moveTop(alue.top());
    ikkuna->move(uusi.topLeft());
}

#endif // IKKUNANKOKO_H
