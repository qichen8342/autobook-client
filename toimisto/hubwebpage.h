#ifndef HUBWEBPAGE_H
#define HUBWEBPAGE_H

#include <QWebEnginePage>
#include "webdialogit.h"

class QWebEngineDownloadRequest;
class QTimer;

class HubWebPage : public QWebEnginePage
{
    Q_OBJECT
public:
    explicit HubWebPage(QObject *parent = nullptr);
    // kitsas:-linkki (kirjanpidon vaihto / tukikirjautuminen)
    void kasitteleKitsasLinkki(const QUrl& url);

signals:
    void toimistoLinkki(const QString& id);
    // kitsas:tosite:<id> -- palkkakonsolin linkki avaa tositteen
    void tositeLinkki(int tositeId);
    // kitsas:reload -- palvelimen virhesivun "Lataa uudelleen" (uusi token)
    void uudelleenlatausPyynto();
    // Kirjanpito vaihdettiin konsolin kitsas:-linkistä
    void kirjanpitoVaihdettu();
    // kitsas:load:<id> -- kirjanpito ladataan, mutta konsoli jää näkyviin
    void kirjanpitoLadataanKonsolissa();

protected:
    void supportLogin(const QString& cloudId);
    void login(const QString& cloudId, bool pysyKonsolissa = false);

    WEBDIALOGIT_OVERRIDES
    bool acceptNavigationRequest(const QUrl &url, NavigationType type, bool isMainFrame) override;
    void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel level, const QString& message,
                                  int lineNumber, const QString& sourceID) override;
    void openLinkInNewWindow(QWebEngineNewWindowRequest &request);
    void downloadRequested(QWebEngineDownloadRequest* download);
    void downloadFinished();
    // Konsolille tieto, mikä kirjanpito on todella ladattu
    void ilmoitaLadattu();

    QTimer* latausAjastin_ = nullptr;
    QString odottavaLataus_;

};

#endif // HUBWEBPAGE_H
