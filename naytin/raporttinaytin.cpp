/*
   Copyright (C) 2018 Arto Hyvättinen

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program. If not, see <http://www.gnu.org/licenses/>.
*/
#include "raporttinaytin.h"
#include "kieli/kielet.h"

#include <QPainter>
#include <QPrinter>
#include <QFont>
#include <QPdfDocument>
#include <QBuffer>
#include <QCoreApplication>
#include <QPointer>
#include <QDebug>
#include <QStackedWidget>
#include <QPdfView>
#include <QPdfPageNavigator>
#include <QPrintPreviewWidget>

namespace {
// Code-level switch, not a user setting -- lets this be flipped back to
// false in one place without touching call sites if the Chromium-rendered
// path turns up a problem the QPainter engine didn't have. See the
// conversation that added this: reports now default to the WebEngine
// (Chromium) renderer for on-screen preview, save-to-file and PDF export,
// since it doesn't have QTextDocument's mid-word-wrap bug in narrow
// elastic columns. Actual physical printing (tulosta() below) is
// untouched -- still the old hand-drawn QPainter engine.
bool kaytaWebEngineRenderointia() {
    return true;
}
}

Naytin::RaporttiNaytin::RaporttiNaytin(RaportinKirjoittaja raportti, QWidget *parent)
    : PrintPreviewNaytin (parent),
      raportti_(raportti)
{    
}

Naytin::RaporttiNaytin::~RaporttiNaytin()
{
}

QString Naytin::RaporttiNaytin::otsikko() const
{
    return raportti_.otsikko();
}

QString Naytin::RaporttiNaytin::otsikkoEnglanniksi() const
{
    QString nimi = Kielet::instanssi()->kaannaTekstista(raportti_.otsikko(), "en");
    if( !raportti_.kausiteksti().isEmpty())
        nimi += " " + raportti_.kausiteksti();
    return nimi;
}

bool Naytin::RaporttiNaytin::csvMuoto() const
{
    return raportti_.csvKaytossa();
}

QByteArray Naytin::RaporttiNaytin::csv() const
{
    return raportti_.csv();
}

QByteArray Naytin::RaporttiNaytin::data() const
{
    QPageLayout leiska( printer_->pageLayout() );
    if( kaytaWebEngineRenderointia() )
        return raportti_.pdfWebEngine( false, &leiska, onkoRaidat());
    return raportti_.pdf( onkoRaidat(), false, &leiska);
}

QString Naytin::RaporttiNaytin::html() const
{
    return raportti_.html();
}

QByteArray Naytin::RaporttiNaytin::dataHtml() const
{
    QPageLayout leiska( printer_->pageLayout() );
    return raportti_.pdfHtml( false, &leiska);
}


void Naytin::RaporttiNaytin::tulosta(QPrinter *printer) const
{

    if( raportti_.riveja()) {
        if( kaytaWebEngineRenderointia() ) {
            // Chromium can't print into QPrintPreviewWidget's preview device
            // (tulostaWebEngine() leaves the preview blank), so the preview
            // draws the same PDF pdfWebEngine() produces, page by page.
            if( esikatseluPdf_.isEmpty()) {
                if( !esikatseluKaynnissa_) {
                    esikatseluKaynnissa_ = true;
                    QPointer<const RaporttiNaytin> itse(this);
                    const QPageLayout leiska = printer->pageLayout();
                    const bool raidat = onkoRaidat();
                    auto kokonainen = [itse, leiska, raidat]() {
                        if( !itse)
                            return;
                        itse->raportti_.pdfWebEngineAsync(leiska, raidat,
                            [itse](const QByteArray& data) {
                                if( !itse)
                                    return;
                                itse->esikatseluPdf_ = data;
                                itse->osittainen_ = false;
                                itse->esikatseluKaynnissa_ = false;
                                itse->naytaPdf();
                            });
                    };
                    // Pitkä raportti (esim. koko vuoden päiväkirja): ensin
                    // alku nopeasti näkyviin, sitten koko raportti taustalla.
                    // Lyhyt raportti muodostetaan suoraan kokonaan.
                    constexpr int alunRivit = 300;
                    if( raportti_.riveja() > alunRivit * 2 ) {
                        const RaportinKirjoittaja alku = raportti_.alku(alunRivit,
                            tr("Ladataan loput raportista..."));
                        alku.pdfWebEngineAsync(leiska, raidat,
                            [itse, kokonainen](const QByteArray& data) {
                                if( !itse)
                                    return;
                                itse->esikatseluPdf_ = data;
                                itse->osittainen_ = true;
                                itse->naytaPdf();
                                kokonainen();
                            });
                    } else {
                        kokonainen();
                    }
                }
                // Not blank while Chromium renders in the background --
                // a plain centered message so the preview doesn't look
                // frozen/broken during the (one-time, cached afterwards)
                // generation.
                QPainter lataaMaalari(printer);
                QFont lataaFontti = lataaMaalari.font();
                lataaFontti.setPointSizeF(lataaFontti.pointSizeF() * 2.0);
                lataaMaalari.setFont(lataaFontti);
                // Sivun yläosaan, josta raportin sisältökin alkaa: keskellä
                // sivua viesti jäi usein näkymän ulkopuolelle
                QRect alue = lataaMaalari.viewport();
                alue.setTop(alue.top() + lataaMaalari.fontMetrics().height() * 2);
                QString viesti = tr("Ladataan raporttia...");
                // Iso raportti (esim. koko vuoden päiväkirja) vie hetken:
                // kerrotaan se, ettei käyttäjä luule ohjelman jumittuneen
                if( raportti_.riveja() > 600 )
                    viesti += QStringLiteral("\n\n") +
                        tr("Raportti on laaja (%1 riviä), joten sen muodostaminen voi kestää jonkin aikaa. Ensimmäiset sivut tulevat näkyviin muutamassa sekunnissa.")
                            .arg(raportti_.riveja());
                lataaMaalari.drawText(alue, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, viesti);
                return;
            }
            QBuffer puskuri;
            QByteArray kopio = esikatseluPdf_;
            puskuri.setBuffer(&kopio);
            puskuri.open(QIODevice::ReadOnly);
            QPdfDocument doc;
            doc.load(&puskuri);
            while( doc.status() == QPdfDocument::Status::Loading)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);

            QPainter painter(printer);
            const QRect alue( painter.viewport());
            // Esikatselutulostin on usein 1200 dpi: koko sivun kuva olisi
            // ~500 Mt, ja esikatselu säilyttää kaikki sivut, joten pitkä
            // raportti (esim. koko vuoden päiväkirja) jumitti ohjelman
            // gigatavujen muistinkulutukseen. 200 dpi riittää näytölle ja
            // tulostukseen; kuva skaalataan sivun alueelle.
            const qreal dpi = qMin<qreal>(printer->resolution(), 200.0);
            for( int sivu = 0; sivu < doc.pageCount(); ++sivu) {
                if( sivu > 0)
                    printer->newPage();
                const QSizeF pt = doc.pagePointSize(sivu);
                const QSize koko( qRound(pt.width() * dpi / 72.0), qRound(pt.height() * dpi / 72.0));
                painter.drawImage(alue, doc.render(sivu, koko));
            }
            return;
        }
        QPainter painter(printer);
        raportti_.tulosta(printer, &painter, onkoRaidat());
    }
}

QWidget *Naytin::RaporttiNaytin::widget()
{
    if( !pino_ ) {
        pino_ = new QStackedWidget();
        pino_->addWidget(widget_);              // "Ladataan raporttia..." -esikatselu
        pdfView_ = new QPdfView(pino_);
        pdfView_->setPageMode(QPdfView::PageMode::MultiPage);
        pdfView_->setZoomMode(QPdfView::ZoomMode::FitToWidth);
        pino_->addWidget(pdfView_);
        if( !esikatseluPdf_.isEmpty())
            naytaPdf();
    }
    return pino_;
}

void Naytin::RaporttiNaytin::naytaPdf() const
{
    if( !pino_ || esikatseluPdf_.isEmpty()) {
        paivita();
        return;
    }
    // Uusi dokumentti joka kerta, ja näkymään vasta kun se on luettu
    // kokonaan: QPdfDocument lukee QIODevicesta asynkronisesti, ja jos
    // näkymä sai dokumentin kesken latauksen, se asetteli vain ensimmäisen
    // sivun eikä loppuja sivuja näkynyt lainkaan.
    QBuffer* puskuri = new QBuffer(pino_);
    puskuri->setData(esikatseluPdf_);
    puskuri->open(QIODevice::ReadOnly);
    QPdfDocument* doc = new QPdfDocument(pino_);
    QPdfView* nakyma = pdfView_;
    QStackedWidget* pino = pino_;
    QObject::connect(doc, &QPdfDocument::statusChanged, doc,
        [doc, puskuri, nakyma, pino](QPdfDocument::Status tila) {
            if( tila == QPdfDocument::Status::Error) {
                doc->deleteLater();
                puskuri->deleteLater();
                return;
            }
            if( tila != QPdfDocument::Status::Ready)
                return;
            // Kun alku vaihtuu koko raporttiin, pysytään samalla sivulla
            QPdfDocument* vanha = nakyma->document();
            const bool oliAuki = pino->currentWidget() == nakyma && vanha && vanha->pageCount() > 0;
            const int sivu = oliAuki ? nakyma->pageNavigator()->currentPage() : 0;
            const QPointF kohta = oliAuki ? nakyma->pageNavigator()->currentLocation() : QPointF();
            nakyma->setDocument(doc);
            pino->setCurrentWidget(nakyma);
            if( oliAuki && sivu > 0 && sivu < doc->pageCount())
                nakyma->pageNavigator()->jump(sivu, kohta, nakyma->pageNavigator()->currentZoom());
            if( vanha && vanha != doc)
                vanha->deleteLater();
        });
    doc->load(puskuri);
}
void Naytin::RaporttiNaytin::zoomIn()
{
    if( pino_ && pino_->currentWidget() == pdfView_ ) {
        pdfView_->setZoomMode(QPdfView::ZoomMode::Custom);
        pdfView_->setZoomFactor(pdfView_->zoomFactor() * 1.25);
    } else
        PrintPreviewNaytin::zoomIn();
}

void Naytin::RaporttiNaytin::zoomOut()
{
    if( pino_ && pino_->currentWidget() == pdfView_ ) {
        pdfView_->setZoomMode(QPdfView::ZoomMode::Custom);
        pdfView_->setZoomFactor(pdfView_->zoomFactor() / 1.25);
    } else
        PrintPreviewNaytin::zoomOut();
}

void Naytin::RaporttiNaytin::zoomFit()
{
    if( pino_ && pino_->currentWidget() == pdfView_ )
        pdfView_->setZoomMode(QPdfView::ZoomMode::FitToWidth);
    else
        PrintPreviewNaytin::zoomFit();
}
