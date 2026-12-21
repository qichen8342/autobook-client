#include "pdfrenderview.h"
#include "liite/liitteetmodel.h"
#include "qevent.h"
#include "qmimedata.h"
#include <QGraphicsPixmapItem>
#include <QGraphicsRectItem>
#include <QScrollBar>

PdfRenderView::PdfRenderView(QWidget *parent) :
    QGraphicsView(parent)
{
    setScene(new QGraphicsScene(this));
    // Koon muutos piirretään uudelleen vasta, kun koko on hetken pysynyt samana
    resizeTimer_.setSingleShot(true);
    resizeTimer_.setInterval(150);
    connect( &resizeTimer_, &QTimer::timeout, this, [this] {
        // Ei piirretä uudelleen, jos näkymän koko on sama kuin edellisessä piirrossa
        if( doc_ && viewport()->size() != piirtoKoko_) statusChanged( doc_->status());
    });
    // Sivut piirretään yksi kerrallaan, jotta käyttöliittymä ei jumiudu
    sivuTimer_.setSingleShot(true);
    sivuTimer_.setInterval(0);
    connect( &sivuTimer_, &QTimer::timeout, this, &PdfRenderView::piirraSeuraava);
    // Pitkässä asiakirjassa vieritys tuo uudet sivut näkyviin
    connect( verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { if( laiska_) sivuTimer_.start(); });
}

QPdfDocument *PdfRenderView::document()
{
    return doc_;
}

void PdfRenderView::setZoom(QPdfView::ZoomMode mode, qreal factor)
{
    zoomMode_ = mode;
    zoomFactor_ = factor;
    if( doc_) statusChanged( doc_->status());
}

void PdfRenderView::setDocument(QPdfDocument *document)
{
    if( doc_ == document) return;
    if( doc_) disconnect( doc_, nullptr, this, nullptr);
    sivuTimer_.stop();
    resizeTimer_.stop();
    sivut_.clear();
    seuraava_ = 0;
    scene()->clear();
    doc_ = document;
    if( !doc_) return;
    connect( doc_, &QPdfDocument::statusChanged, this, &PdfRenderView::statusChanged);
    if( doc_->status() == QPdfDocument::Status::Ready)
        statusChanged( doc_->status());
}

QSize PdfRenderView::sivunKoko(int page) const
{
    const QSizeF pointSize = doc_->pagePointSize(page);
    if( zoomMode_ == QPdfView::ZoomMode::FitInView )
        return pointSize.toSize().scaled( viewport()->width() - 20, viewport()->height() - 20, Qt::KeepAspectRatio );
    if( zoomMode_ == QPdfView::ZoomMode::FitToWidth) {
        const int areaWidth = viewport()->width() - 20;
        if( pointSize.width() <= 0) return QSize(areaWidth, areaWidth);
        return QSize( areaWidth, pointSize.height() / pointSize.width() * areaWidth );
    }
    return pointSize.toSize() * zoomFactor_;
}

void PdfRenderView::statusChanged(QPdfDocument::Status status)
{
    if( status == QPdfDocument::Status::Unloading) return;

    sivuTimer_.stop();
    sivut_.clear();
    seuraava_ = 0;
    scene()->setBackgroundBrush(QBrush(Qt::gray));
    scene()->clear();
    if( !doc_ ) return;

    if( status == QPdfDocument::Status::Ready) {
        piirtoKoko_ = viewport()->size();
        // Ensin tyhjät sivupohjat oikean kokoisina (nopeaa), sitten kuvat
        double ypos = 0;
        double leveys = 1.0;
        for(int page = 0; page < doc_->pageCount(); page++) {
            const QSize size = sivunKoko(page);
            scene()->addRect(0, ypos, size.width(), size.height(), QPen(QBrush(Qt::black), 2.00), QBrush(Qt::white) );
            sivut_.append( Sivu{ ypos, size } );
            ypos += size.height() + 10.0;
            leveys = std::max(leveys, 1.0 * size.width());
        }
        scene()->setSceneRect(0, 0, leveys, ypos );
        laiska_ = sivut_.count() > LaiskaRaja;
        piirretty_ = QVector<bool>(sivut_.count(), false);
        // Ensimmäinen sivu heti, loput yksi kerrallaan ajastimella
        piirraSeuraava();
    }
}

void PdfRenderView::piirraSeuraava()
{
    if( !doc_ || doc_->status() != QPdfDocument::Status::Ready || sivut_.isEmpty())
        return;

    int page = -1;
    if( !laiska_ ) {
        // Lyhyt asiakirja: kaikki sivut järjestyksessä
        if( seuraava_ < sivut_.count())
            page = seuraava_++;
    } else {
        // Pitkä asiakirja: vain näkyvät sivut ja yksi näkymän korkeus molemmin puolin
        const QRectF nakyva = mapToScene(viewport()->rect()).boundingRect();
        const QRectF alue = nakyva.adjusted(0, -nakyva.height(), 0, nakyva.height());
        for(int i = 0; i < sivut_.count(); i++) {
            if( !piirretty_.at(i) &&
                alue.intersects(QRectF(0, sivut_.at(i).y, sivut_.at(i).koko.width(), sivut_.at(i).koko.height())) ) {
                page = i;
                break;
            }
        }
    }
    if( page < 0) return;

    piirretty_[page] = true;
    const Sivu& sivu = sivut_.at(page);
    QPdfDocumentRenderOptions options;
    options.setRenderFlags( QPdfDocumentRenderOptions::RenderFlag::Annotations);
    const QImage image = doc_->render(page, sivu.koko, options);
    QGraphicsPixmapItem *item = scene()->addPixmap( QPixmap::fromImage(image) );
    item->setY( sivu.y );

    sivuTimer_.start();   // jatkuu kunnes ei ole enää piirrettäviä sivuja
}

void PdfRenderView::dragEnterEvent(QDragEnterEvent *event)
{
    event->ignore();
}

void PdfRenderView::dragMoveEvent(QDragMoveEvent *event)
{
    event->ignore();
}

void PdfRenderView::dropEvent(QDropEvent *event)
{
    event->ignore();
}

void PdfRenderView::resizeEvent(QResizeEvent * event)
{
    QGraphicsView::resizeEvent(event);
    if( doc_ && zoomMode_ != QPdfView::ZoomMode::Custom) resizeTimer_.start();
}
