#ifndef RAPORTTIWEBNAYTIN_H
#define RAPORTTIWEBNAYTIN_H

#include <QDialog>

class QWebEngineView;

// Kokeellinen, täysin erillinen esikatseluikkuna: näyttää raportin html()-
// sisällön suoraan QWebEngineView'ssa (täysi CSS-tuki: reunaviivat, pyöristykset,
// varjot, joustavat sarakeleveydet) sen sijaan että se ensin muunnettaisiin
// PDF:ksi QTextDocumentin kautta (RaportinKirjoittaja::pdfHtml()).
// Puhtaasti lisäävä: ei koske tulostusta, vientiä eikä mitään muuta polkua --
// pelkkä rinnakkainen esikatseluvaihtoehto vertailua varten.
class RaporttiWebNaytin : public QDialog
{
    Q_OBJECT
public:
    explicit RaporttiWebNaytin(const QString& html, QWidget *parent = nullptr);

private:
    QWebEngineView *view_;
};

#endif // RAPORTTIWEBNAYTIN_H
