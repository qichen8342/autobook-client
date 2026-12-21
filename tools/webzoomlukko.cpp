#include "webzoomlukko.h"

#include <QWebEngineView>
#include <QWebEnginePage>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>

void lukitseZoom(QWebEngineView *view)
{
    if( !view || !view->page())
        return;

    // Chromium zoomaa Ctrl+rullalla ja Ctrl +/-/0 -näppäimillä; kosketuslevyn
    // nipistys tulee Windowsissa Ctrl+rullana. Estetään ne sivulla itsellään,
    // jolloin esto toimii kaikissa kehyksissä ja jokaisella sivulatauksella.
    QWebEngineScript skripti;
    skripti.setName(QStringLiteral("autobook-zoomlukko"));
    skripti.setInjectionPoint(QWebEngineScript::DocumentCreation);
    skripti.setWorldId(QWebEngineScript::ApplicationWorld);
    skripti.setRunsOnSubFrames(true);
    skripti.setSourceCode(QStringLiteral(
        "(function(){"
        "window.addEventListener('wheel',function(e){if(e.ctrlKey)e.preventDefault();},{passive:false,capture:true});"
        "window.addEventListener('keydown',function(e){"
        "if((e.ctrlKey||e.metaKey)&&['+','-','=','0','_'].indexOf(e.key)>=0)e.preventDefault();"
        "},true);"
        "window.addEventListener('gesturestart',function(e){e.preventDefault();},{passive:false});"
        "})();"));
    view->page()->scripts().insert(skripti);

    // Korjataan zoom vain latauksen jälkeen; setZoomFactor ennen sivulatausta
    // voi laukaista Qt6WebEnginen sisäisen assertin
    QObject::connect(view, &QWebEngineView::loadFinished, view, [view] {
        if( view->zoomFactor() != 1.0)
            view->setZoomFactor(1.0);
    });
}
