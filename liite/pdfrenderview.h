#ifndef PDFRENDERVIEW_H
#define PDFRENDERVIEW_H

#include <QGraphicsView>
#include <QPdfDocument>
#include <QGraphicsScene>
#include <QPdfView>
#include <QTimer>
#include <QList>

class LiitteetModel;

class PdfRenderView : public QGraphicsView
{
    Q_OBJECT
public:
    PdfRenderView(QWidget* parent = nullptr);
    QPdfDocument *document();    

    void setZoom(QPdfView::ZoomMode mode, qreal factor);
    void setDocument(QPdfDocument *document);

protected:
    void statusChanged(QPdfDocument::Status status);

    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

    void resizeEvent(QResizeEvent* event) override;

    QSize sivunKoko(int page) const;
    void piirraSeuraava();

protected:
    QPdfDocument* doc_ = nullptr;
    QPdfView::ZoomMode zoomMode_ = QPdfView::ZoomMode::FitToWidth;
    qreal zoomFactor_ = 1.00;

    struct Sivu { double y; QSize koko; };
    QList<Sivu> sivut_;
    int seuraava_ = 0;
    QSize piirtoKoko_;

    // Yli tämän sivumäärän asiakirjassa piirretään vain näkyvät sivut
    static constexpr int LaiskaRaja = 10;
    bool laiska_ = false;
    QVector<bool> piirretty_;
    QTimer resizeTimer_;
    QTimer sivuTimer_;


};

#endif // PDFRENDERVIEW_H
