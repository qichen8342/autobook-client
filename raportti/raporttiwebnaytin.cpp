#include "raporttiwebnaytin.h"
#include "tools/webzoomlukko.h"

#include <QWebEngineView>
#include <QVBoxLayout>

RaporttiWebNaytin::RaporttiWebNaytin(const QString& html, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("HTML-moottori (kokeellinen)"));
    resize(900, 700);

    view_ = new QWebEngineView(this);
    lukitseZoom(view_);
    view_->setHtml(html);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(view_);
}
