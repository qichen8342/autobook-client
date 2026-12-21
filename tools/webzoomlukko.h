#ifndef WEBZOOMLUKKO_H
#define WEBZOOMLUKKO_H

class QWebEngineView;

// Estää verkkosivun suurentamisen ja pienentämisen (Ctrl+rulla, Ctrl +/-/0,
// kosketuslevyn nipistys). Upotetut sivut on mitoitettu sovelluksen
// fonttikoon mukaan, ja käyttäjän zoomaus sotkee niiden asettelun.
void lukitseZoom(QWebEngineView* view);

#endif // WEBZOOMLUKKO_H
