#include "uusiliitewidget.h"

#include "ui_tositewg.h"
#include <QFileDialog>
#include "liitteetmodel.h"
#include "kirjaus/mallipohjamodel.h"

#include <QMimeData>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QClipboard>
#include <QShortcut>
#include <QBuffer>
#include <QFileInfo>
#include <QImage>
#include <QUrl>

UusiLiiteWidget::UusiLiiteWidget(QWidget *parent)
    : QWidget{parent},
      ui(new Ui::TositeWg)
{
    ui->setupUi(this);

    connect( ui->valitseTiedostoNappi, &QToolButton::clicked, this, &UusiLiiteWidget::valitseTiedosto);

    ui->malliView->setModel(MallipohjaModel::instanssi());
    connect( MallipohjaModel::instanssi(), &MallipohjaModel::modelReset, this, &UusiLiiteWidget::nollaaPohjat);

    // Kuvan liittäminen leikepöydältä Ctrl+V:llä (ei omaa painiketta).
    // Tekstikentät käsittelevät Ctrl+V:n itse ShortcutOverride-tapahtumassa,
    // joten tekstin liittäminen kenttiin toimii edelleen.
    QShortcut* liita = new QShortcut(QKeySequence::Paste, this);
    liita->setContext(Qt::WindowShortcut);
    connect( liita, &QShortcut::activated, this, &UusiLiiteWidget::leikepoydalta);

    connect(ui->malliView, &QListView::clicked, this, [this] (const QModelIndex& index)
        {emit this->lataaPohja(index.data(Qt::UserRole).toInt());});

    nollaaPohjat();
}

UusiLiiteWidget::~UusiLiiteWidget()
{
    delete ui;
}

void UusiLiiteWidget::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        ui->retranslateUi(this);
    }
}

void UusiLiiteWidget::setModel(LiitteetModel *model)
{
    model_ = model;
}

void UusiLiiteWidget::naytaPohja(bool naytetaanko)
{
    naytaPohja_ = naytetaanko;
    nollaaPohjat();
}

void UusiLiiteWidget::valitseTiedosto()
{
    QStringList polku = QFileDialog::getOpenFileNames(this, tr("Valitse tosite"),QString(),tr("Pdf-tiedostot (*.pdf);;Kuvat (*.png *.jpg);;Csv-tiedosto (*.csv);;Kaikki tiedostot (*)"));
    for(const auto& p : polku)
    {
        model_->lisaaHetiTiedosto(p);
    }
}

void UusiLiiteWidget::nollaaPohjat()
{
    ui->pohjaGroup->setVisible( naytaPohja_ && ui->malliView->model()->rowCount() );
}

void UusiLiiteWidget::leikepoydalta()
{
    // mimeData() voi olla nullptr, jos alustalla ei ole leikepöytää
    const QMimeData* data = qApp->clipboard()->mimeData();
    if( !data || !model_ )
        return;

    // 1) Resurssienhallinnassa kopioidut tiedostot: kuten raahattaessa ja
    //    tiedostovalinnassa, kaikki paikalliset tiedostot kelpaavat
    if( data->hasUrls()) {
        for( const QUrl& url : data->urls()) {
            const QFileInfo tieto( url.toLocalFile() );
            if( url.isLocalFile() && tieto.isFile())
                model_->lisaaHetiTiedosto( tieto.absoluteFilePath() );
        }
        return;
    }

    // 2) Kuva (esim. kuvakaappaus)
    if( data->formats().contains("image/jpg"))
        model_->lisaaHeti(data->data("image/jpg"), tr("liite.jpg") );
    else if( data->formats().contains("image/png"))
        model_->lisaaHeti(data->data("image/png"), tr("liite.png") );
    else if( data->hasImage()) {
        QByteArray png;
        QBuffer puskuri(&png);
        puskuri.open(QIODevice::WriteOnly);
        qvariant_cast<QImage>(data->imageData()).save(&puskuri, "PNG");
        if( !png.isEmpty())
            model_->lisaaHeti(png, tr("liite.png"));
    }
    // 3) Taulukko-ohjelmasta kopioitu csv
    else if( data->formats().contains("text/csv"))
        model_->lisaaHeti(data->data("text/csv"), tr("liite.csv"));

}
