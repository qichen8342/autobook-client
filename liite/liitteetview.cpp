#include "liitteetview.h"

#include "liitteetmodel.h"

#include <QStyle>

LiitteetView::LiitteetView(QWidget* parent) :
    QListView(parent)
{
    // Tasainen ruudukko: aina neljä liitettä rivillä, tiedostonimi kuvakkeen alla
    setMovement(QListView::Static);
    setFlow(QListView::LeftToRight);
    setWrapping(true);
    setResizeMode(QListView::Adjust);
    setUniformItemSizes(true);
    setWordWrap(true);
    setTextElideMode(Qt::ElideMiddle);
}

void LiitteetView::resizeEvent(QResizeEvent *event)
{
    QListView::resizeEvent(event);
    paivitaRuudukko();
}

void LiitteetView::paivitaRuudukko()
{
    const int sarakkeita = 4;
    // Vierityspalkin leveys varataan aina, jotta palkin ilmestyminen ei muuta ruutujen kokoa
    const int kaytettava = width() - 2 * frameWidth() - style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, this);
    const int leveys = qMax(48, kaytettava / sarakkeita);

    // Kuvake ei saa olla ruutua leveämpi; teksti mahtuu kahdelle riville
    const int kuva = qMax(16, qMin(128, leveys - 16));
    setIconSize(QSize(kuva, kuva));
    setGridSize(QSize(leveys, kuva + 2 * fontMetrics().lineSpacing() + 16));
}

void LiitteetView::setLiitteetModel(LiitteetModel *model)
{
    model_ = model;
    setModel(model);

    connect( model, &LiitteetModel::valittuVaihtui, this, &LiitteetView::valitse);
    connect( selectionModel(), &QItemSelectionModel::currentChanged, this, &LiitteetView::valintaMuuttui );

    setDropIndicatorShown(true);

}

void LiitteetView::valitse(int indeksi)
{
    setCurrentIndex( model_->index(indeksi,0) );
}

void LiitteetView::valintaMuuttui(const QModelIndex &uusi)
{
    model_->nayta(uusi.row());
}
