#include "naytaliitewidget.h"
#include "liite/uusiliitewidget.h"
#include "liite/liitteetmodel.h"
#include "liite/pdftuontidialogi.h"
#include "pilvi/pilvikysely.h"
#include "pilvi/pilvimodel.h"

#include "kuvaliitewidget.h"
#include "tuonti/csvtuonti.h"

#include <QStackedWidget>
#include <QTabBar>
#include <QHBoxLayout>
#include <QLabel>

#include <QPdfDocument>
#include <QPdfView>
#include <QBuffer>
#include <QTextEdit>
#include <QSet>
#include <QTextBrowser>
#include <QCryptographicHash>

#include <QMimeData>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QPrintDialog>
#include <QPrinter>
#include <QSettings>
#include <QFileInfo>
#include <QFileDialog>
#include <QFile>
#include <QMessageBox>
#include <QDesktopServices>

#include <QMenu>
#include <QTimer>
#include <QDialog>
#include <QPainter>
#include <QVBoxLayout>
#include <QMouseEvent>
#include <QScreen>
#include <QScrollArea>
#include <QRegularExpression>

#include "db/kirjanpito.h"
#include "pdfrenderview.h"


namespace {

/**
 * @brief Pystysuuntainen välilehtipalkki, jonka välilehdet kutistuvat mahtumaan
 *        käytettävissä olevaan korkeuteen (ei vierityspainikkeita)
 */
class LiiteTabBar : public QTabBar
{
public:
    explicit LiiteTabBar(QWidget* parent = nullptr) : QTabBar(parent)
    {
        setShape(QTabBar::TriangularWest);
        setExpanding(false);
        setUsesScrollButtons(true);   // näkyvät vain jos välilehdet eivät mahdu minimikokoonkaan
        setElideMode(Qt::ElideMiddle);
        setSizePolicy(QSizePolicy(QSizePolicy::Preferred, QSizePolicy::Ignored));
    }

    QSize tabSizeHint(int index) const override
    {
        QSize koko = QTabBar::tabSizeHint(index);
        if( count() > 0 && height() > 0) {
            const int osuus = qMax( 48, height() / count() );
            if( koko.height() > osuus)
                koko.setHeight(osuus);
        }
        return koko;
    }

    QSize minimumTabSizeHint(int index) const override
    {
        QSize koko = QTabBar::minimumTabSizeHint(index);
        koko.setHeight(qMin(koko.height(), 48));
        return koko;
    }

    QSize minimumSizeHint() const override
    {
        return QSize( QTabBar::minimumSizeHint().width(), 48);
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QTabBar::paintEvent(event);
        // Valittu välilehti korostetaan korostusvärillä
        const int valittu = currentIndex();
        if( valittu < 0 || count() < 2) return;
        const QRect r = tabRect(valittu);
        QPainter painter(this);
        QColor tausta = palette().color(QPalette::Highlight);
        tausta.setAlpha(45);
        painter.fillRect(r.adjusted(0,2,-1,-2), tausta);
        painter.fillRect(QRect(r.left(), r.top() + 2, 4, r.height() - 4), palette().color(QPalette::Highlight));
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QTabBar::resizeEvent(event);
        if( height() != edellinenKorkeus_ && count() > 0) {
            edellinenKorkeus_ = height();
            setTabText(0, tabText(0));  // pakottaa välilehtien uudelleenasettelun
        }
    }

private:
    int edellinenKorkeus_ = -1;
};

}

NaytaLiiteWidget::NaytaLiiteWidget(QWidget *parent)
    : QWidget{parent},
      uusiLiiteWidget_{ new UusiLiiteWidget(this)}
{
    setup();
    alustaAktionit();

    connect( uusiLiiteWidget_, &UusiLiiteWidget::lataaPohja, this, &NaytaLiiteWidget::lataaPohja);

    setAcceptDrops(true);
}

bool NaytaLiiteWidget::eventFilter(QObject *watched, QEvent *event)
{
    if( event->type() == QEvent::MouseButtonDblClick && !isoNakyma_ && model_ &&
        static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton &&
        pino_->currentIndex() >= PDF) {
        QTimer::singleShot(0, this, &NaytaLiiteWidget::avaaIsoNakyma);
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void NaytaLiiteWidget::avaaIsoNakyma()
{
    if( !model_ || model_->naytettavaIndeksi() < 0) return;

    QDialog* dlg = new QDialog(this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle( model_->index(model_->naytettavaIndeksi(),0).data(LiitteetModel::NimiRooli).toString() );

    NaytaLiiteWidget* iso = new NaytaLiiteWidget(dlg);
    iso->isoNakyma_ = true;
    iso->setModel(model_);
    iso->paivitaTabit();

    QVBoxLayout* leiska = new QVBoxLayout(dlg);
    leiska->setContentsMargins(6,6,6,6);
    leiska->addWidget(iso);

    const QRect ruutu = window()->screen()->availableGeometry();
    // Kiinteä koko: ikkunaa ei voi venyttää eikä suurentaa
    dlg->setFixedSize( ruutu.width() * 8 / 10, ruutu.height() * 9 / 10 );

    // Suuri näkymä alkaa samasta tilasta kuin tämä (mallin valintaa tai PDF:ää ei ladata uudelleen)
    iso->tabBar_->setCurrentIndex( model_->naytettavaIndeksi() );
    if( pino_->currentIndex() == PDF )
        iso->pino_->setCurrentIndex(PDF);   // jaettu QPdfDocument piirtyy jo asetettaessa
    else
        iso->naytaSisalto();
    iso->zoomMode_ = zoomMode_;
    iso->zoomFactor_ = zoomFactor_;
    iso->refreshZoom();

    connect( model_, &QObject::destroyed, dlg, &QDialog::close);
    // Modaalinen: ikkuna pysyy aktiivisena ja sen takana oleva ikkuna ei saa
    // kohdistusta ennen kuin tämä suljetaan
    dlg->setWindowModality(Qt::ApplicationModal);
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
    iso->setFocus();
}

void NaytaLiiteWidget::setModel(LiitteetModel *model)
{
    model_ = model;    
    uusiLiiteWidget_->setModel(model);

    if(pdfView_)
        pdfView_->setDocument( model_->pdfDocument() );
    else if( pdfRender_)
        pdfRender_->setDocument( model_->pdfDocument() );

    connect( model, &LiitteetModel::valittuVaihtui, this, &NaytaLiiteWidget::vaihdaValittu);
    connect( model, &LiitteetModel::naytaPdf, this, &NaytaLiiteWidget::naytaPdf);
    connect( model, &LiitteetModel::naytaSisalto, this, &NaytaLiiteWidget::naytaSisalto);

    if( !isoNakyma_ )
        connect( model, &LiitteetModel::pdfOdottaaValintaa, this, &NaytaLiiteWidget::kysyPdfValinta);

    connect( model, &LiitteetModel::modelReset, this, &NaytaLiiteWidget::paivitaTabit);
    connect( model, &LiitteetModel::rowsInserted, this, &NaytaLiiteWidget::paivitaTabit);
    connect( model, &LiitteetModel::rowsRemoved, this, &NaytaLiiteWidget::paivitaTabit);

    connect( tabBar_, &QTabBar::tabBarClicked, model_, &LiitteetModel::nayta);
}

void NaytaLiiteWidget::naytaPohjat(bool naytetaanko)
{
    uusiLiiteWidget_->naytaPohja(naytetaanko);
}

void NaytaLiiteWidget::tulosta()
{
    if( pino_->currentIndex() == PDF) {
        tulostaPdf();
    } else if(pino_->currentIndex() == KUVA)
        kuvaView_->tulosta(kp()->printer());
    else if( pino_->currentIndex() == TEKSTI) {
        QPrintDialog dlg(kp()->printer(), this);
        if( dlg.exec()) {
            textView_->print(kp()->printer());
        }
    }
}

void NaytaLiiteWidget::tallenna()
{
    const QModelIndex& nykyinen = model_->index( model_->naytettavaIndeksi(),0 );
    if( !nykyinen.isValid()) return;

    const QDir polku(kp()->settings()->value(kp()->asetukset()->uid() + "/raporttipolku", QDir::homePath()).toString());
    const QString& tiedostonnimi = nykyinen.data(LiitteetModel::NimiRooli).toString();
    const QString tiedosto = QFileDialog::getSaveFileName(this, tr("Tallenna liite"), polku.absoluteFilePath(tiedostonnimi));
    if( !tiedosto.isEmpty()) {
        kp()->settings()->setValue( kp()->asetukset()->uid() + "/raporttipolku", polku.absolutePath() );

        QFile file(tiedosto);
        if( !file.open( QIODevice::WriteOnly))
        {
            QMessageBox::critical(this, tr("Tiedoston tallentaminen"),
                                  tr("Tiedostoon %1 kirjoittaminen epäonnistui.\n%2").arg(tiedosto, file.errorString()));
            return;
        }
        const QByteArray data = nykyinen.data(LiitteetModel::SisaltoRooli).toByteArray();
        if( file.write(data) != data.size() ) {
            QMessageBox::critical(this, tr("Tiedoston tallentaminen"),
                                  tr("Tiedostoon %1 kirjoittaminen epäonnistui.\n%2").arg(tiedosto, file.errorString()));
        }
    }

}

void NaytaLiiteWidget::avaa()
{
    const QModelIndex& nykyinen = model_->index( model_->naytettavaIndeksi(),0 );
    if( !nykyinen.isValid()) return;

    QByteArray data = nykyinen.data(LiitteetModel::SisaltoRooli).toByteArray();
    QString nimi = nykyinen.data(LiitteetModel::NimiRooli).toByteArray();
    // nimi tulee palvelimelta/liitteen metatiedoista, joten sitä ei saa
    // käyttää sellaisenaan tiedostopolun osana (esim. "..","/" -merkit
    // voisivat ohjata väliaikaistiedoston kirjoituksen tempDir_:n ulkopuolelle).
    QString paate = nimi.mid(nimi.lastIndexOf(".") + 1);
    paate.remove(QRegularExpression("[^A-Za-z0-9]"));
    if( paate.length() > 10)
        paate.truncate(10);
    if( !paate.isEmpty())
        paate.prepend('.');

    QString tiedostonnimi = kp()->tilapainen( QString("liite-XXXX").append(paate) );

    QFile tiedosto( tiedostonnimi);
    if( !tiedosto.open( QIODevice::WriteOnly) ) {
        QMessageBox::critical(this, tr("Tiedoston avaaminen"),
                              tr("Väliaikaistiedoston luominen epäonnistui.\n%1").arg(tiedosto.errorString()));
        return;
    }
    if( tiedosto.write(data) != data.size() ) {
        QMessageBox::critical(this, tr("Tiedoston avaaminen"),
                              tr("Väliaikaistiedoston kirjoittaminen epäonnistui.\n%1").arg(tiedosto.errorString()));
        tiedosto.close();
        return;
    }
    tiedosto.close();

    if( !QDesktopServices::openUrl( QUrl::fromLocalFile(tiedosto.fileName()) ))
        QMessageBox::critical(this, tr("Tiedoston avaaminen"), tr("%1-tiedostoja näyttävän ohjelman käynnistäminen ei onnistunut").arg( paate ) );


}

void NaytaLiiteWidget::tulostaPdf()
{
    QPdfDocument* doc = pdfView_ ? pdfView_->document() : pdfRender_->document();
    QPrinter* printer = kp()->printer();

    QPrintDialog dlg(printer, this);
    dlg.setMinMax(1, doc->pageCount() + 1);


    if( dlg.exec() ) {
        QPainter painter(printer);
        QSizeF kohde(painter.window().width(), painter.window().height());

        int sivulta = 0;
        int sivulle = doc->pageCount();

        if( dlg.printRange() == QPrintDialog::PrintRange::PageRange ) {
            sivulta = dlg.fromPage() - 1;
            sivulle = dlg.toPage() - 1;
        }

        for(int i=sivulta; i < sivulle; i++) {

            if( i > sivulta)
                printer->newPage();

            QSizeF koko = doc->pagePointSize(i);
            QPdfDocumentRenderOptions options;
            if( koko.width() > koko.height())
                options.setRotation(QPdfDocumentRenderOptions::Rotation::Clockwise90);
            QImage image = doc->render(i, kohde.toSize(), options);
            painter.drawImage(0,0,image);
        }
    }

}

void NaytaLiiteWidget::vaihdaValittu(int indeksi)
{
    if(indeksi < 0) {
        pino_->setCurrentIndex(UUSI);
    } else {
        pino_->setCurrentIndex(LATAA);
        tabBar_->setCurrentIndex(indeksi);
    }
}

void NaytaLiiteWidget::naytaPdf()
{
    pino_->setCurrentIndex( PDF );
}

void NaytaLiiteWidget::naytaSisalto()
{
    QByteArray* data = model_->sisalto();
    if( data ) {
        QImage kuva = QImage::fromData(*data);
        if(!kuva.isNull()) {
            pino_->setCurrentIndex(KUVA);
            kuvaView_->nayta(kuva);
            refreshZoom();
        } else {
            const QString teksti = Tuonti::CsvTuonti::haistettuKoodattu(*data);
            textView_->setPlainText(teksti);
            pino_->setCurrentIndex(TEKSTI);
        }
    }
}

void NaytaLiiteWidget::paivitaTabit()
{
    if( model_->rowCount() < 2) {
        tabBar_->hide();
    } else {
        while( tabBar_->count() < model_->rowCount())
            tabBar_->addTab("");
        while( tabBar_->count() > model_->rowCount())
            tabBar_->removeTab(0);
        for(int i=0; i < model_->rowCount(); i++) {
            const QString nimi = model_->index(i,0).data(Qt::DisplayRole).toString();
            tabBar_->setTabText(i, nimi);
            tabBar_->setTabToolTip(i, nimi);
        }
        tabBar_->show();
    }
}

void NaytaLiiteWidget::dragEnterEvent(QDragEnterEvent *event)
{
    if( event->mimeData()->hasUrls() )
    {
        for( const QUrl& url: event->mimeData()->urls())
        {
            if(url.isLocalFile())
                event->accept();
        }
    }

    if( event->mimeData()->formats().contains("image/jpg") ||
        event->mimeData()->formats().contains("image/png"))
        event->accept();
}

void NaytaLiiteWidget::dragMoveEvent(QDragMoveEvent *event)
{
    event->accept();
}

void NaytaLiiteWidget::dropEvent(QDropEvent *event)
{
    int lisatty = 0;
    // Liitetiedosto pudotettu
    if( event->mimeData()->hasUrls())
    {
        QList<QUrl> urlit = event->mimeData()->urls();
        foreach (QUrl url, urlit)
        {
            if( url.isLocalFile())
            {
                const QString polku = url.toLocalFile();
                if( !polku.isEmpty()) {
                    model_->lisaaHetiTiedosto(polku);
                    lisatty++;
                }
            }
        }
    }
    if( !lisatty && event->mimeData()->formats().contains("image/jpg"))
        model_->lisaaHeti(event->mimeData()->data("image/jpg"), tr("liite.jpg") );
    else if(!lisatty && event->mimeData()->formats().contains("image/png"))
        model_->lisaaHeti(event->mimeData()->data("image/png"), tr("liite.png") );

}

void NaytaLiiteWidget::scaleZoom(qreal scale)
{
    zoomFactor_ *= scale;
    zoomMode_ = QPdfView::ZoomMode::Custom;
    refreshZoom();
}

void NaytaLiiteWidget::fitZoom(QPdfView::ZoomMode mode)
{
    zoomMode_ = mode;
    refreshZoom();
}

void NaytaLiiteWidget::refreshZoom()
{
    if( pdfView_) {
        pdfView_->setZoomFactor(zoomFactor_);
        pdfView_->setZoomMode(zoomMode_);
    } else if( pdfRender_ ) {
        pdfRender_->setZoom(zoomMode_, zoomFactor_);
    }
    if( pino_->currentIndex() == KUVA) {
        kuvaView_->setZoom(zoomMode_, zoomFactor_);
    }
}

void NaytaLiiteWidget::contextMenuEvent(QContextMenuEvent *event)
{
    if( pino_->currentIndex() < PDF) return;

    QMenu valikko(this);
    if( pino_->currentIndex() != TEKSTI )
    {
        valikko.addAction(zoomAktio_);
        valikko.addAction(zoomFitAktio_);
        valikko.addAction(zoomInAktio_);
        valikko.addAction(zoomOutAktio_);
        valikko.addSeparator();
    }
    valikko.addAction(avaaAktio_);
    valikko.addAction(tulostaAktio_);
    valikko.addAction(tallennaAktio_);

    valikko.exec( event->globalPos() );
}


void NaytaLiiteWidget::setup()
{
    tabBar_ = new LiiteTabBar;

    pino_ = new QStackedWidget;
    pino_->addWidget( uusiLiiteWidget_ );

    QLabel* latausLabel = new QLabel(tr("Ladataan..."));
    latausLabel->setAlignment(Qt::AlignCenter);
    pino_->addWidget(latausLabel);

    QLabel* tyhjaLabel = new QLabel();
    pino_->addWidget(tyhjaLabel);

    if( kp()->settings()->value("PikaPdf").toBool()) {
        pdfView_ = new QPdfView();
        pino_->addWidget(pdfView_);
        pdfView_->setPageMode(QPdfView::PageMode::MultiPage);
        pdfView_->setZoomMode(QPdfView::ZoomMode::FitToWidth);
    } else {
        pdfRender_ = new PdfRenderView();
        pino_->addWidget( pdfRender_ );
    }

    kuvaView_ = new KuvaLiiteWidget(this);
    pino_->addWidget(kuvaView_);

    textView_ = new QTextBrowser(this);
//    textView_->setReadOnly(true);
    pino_->addWidget(textView_);

    // Kaksoisklikkaus esikatselussa avaa ison näkymän
    if( pdfView_ ) pdfView_->viewport()->installEventFilter(this);
    if( pdfRender_ ) pdfRender_->viewport()->installEventFilter(this);
    kuvaView_->viewport()->installEventFilter(this);
    textView_->viewport()->installEventFilter(this);

    QHBoxLayout *leiska = new QHBoxLayout;
    leiska->addWidget(tabBar_);
    leiska->addWidget(pino_);


    setLayout(leiska);
}

void NaytaLiiteWidget::kysyPdfValinta()
{
    // Sama tiedosto kahdesti on aina vahinko (ja edistyminen lasketaan polun mukaan)
    QList<LiitteetModel::PdfTiedosto> tiedostot;
    QSet<QString> polut;
    for( const auto& tiedosto : model_->otaOdottavatPdf() )
        if( tiedosto.first.isEmpty() || !polut.contains(tiedosto.first) ) {
            polut.insert(tiedosto.first);
            tiedostot.append(tiedosto);
        }
    if( tiedostot.isEmpty() ) return;
    if( !model_->kysytaankoPdf() ) {
        // Tosite vaihtui ennen kysymystä: tiedostoja ei saa hukata
        model_->lisaaLiitteiksi(tiedostot);
        return;
    }

    PdfTuontiDialogi dlg(tiedostot, kp()->asetukset()->asetus(AsetusModel::OrganisaatioNimi), this);

    connect( &dlg, &PdfTuontiDialogi::osoiteTarvitaan, this, [&dlg](const QString& nimi, const QByteArray& data)
        { haeLatausosoite(&dlg, nimi, data); });
    connect( &dlg, &PdfTuontiDialogi::lahetettyPilveen, this, [](int uusia, int vanhoja) {
        emit kp()->onni( uusia || !vanhoja ? tr("Pdf-tiedostot lähetetty pilveen tunnistettaviksi")
                                           : tr("Sama tiedosto on jo pilvessä, sitä ei lähetetty uudelleen") );
    });

    // Ikkuna sulkeutuu vasta, kun jokainen liite on lähetetty tai epäonnistunut
    // (virheestä ilmoittaa liite itse). Ensimmäinen voi valmistua jo ennen kuin
    // viimeinen on lisätty: silloin yhteensa on vielä 0.
    QMap<QString,qint64> lahetetty;
    qint64 yhteensa = 0;
    const auto edistyi = [&] {
        qint64 summa = 0;
        for( const qint64 tavut : std::as_const(lahetetty) ) summa += tavut;
        if( yhteensa ) dlg.liitteetEdistyi(qMin(summa, yhteensa), yhteensa);
    };
    connect( model_, &LiitteetModel::liitteenLahetysEdistyi, &dlg, [&](const QString& polku, qint64 tavut) {
        lahetetty.insert(polku, tavut);
        edistyi();
    });
    connect( model_, &LiitteetModel::liitteenLahetysEpaonnistui, &dlg, [&](const QString& polku) {
        for( const auto& tiedosto : tiedostot )
            if( tiedosto.first == polku ) lahetetty.insert(polku, tiedosto.second.size());
        edistyi();
    });
    connect( &dlg, &PdfTuontiDialogi::lisaaLiitteiksi, this, [&] {
        yhteensa = model_->lisaaLiitteiksi(tiedostot);
        if( yhteensa ) edistyi();
        else dlg.reject();       // syy on jo kerrottu käyttäjälle
    });

    dlg.exec();
}

void NaytaLiiteWidget::haeLatausosoite(PdfTuontiDialogi *dlg, const QString &nimi, const QByteArray &data)
{
    // Rajapinta: docs/handoff/drive_invoice_upload.md
    PilviModel* pilvi = qobject_cast<PilviModel*>(kp()->yhteysModel());
    if( !pilvi ) {
        dlg->reject();
        return;
    }
    PilviKysely* kysely = new PilviKysely(pilvi, KpKysely::POST, "/drive/invoice-uploads");
    kysely->naytaPalvelinvirheet(false);
    connect( kysely, &KpKysely::vastaus, dlg, [dlg](QVariant* vastaus) {
        const QVariantMap map = vastaus->toMap();
        const QUrl osoite( map.value("uploadUrl").toString(), QUrl::StrictMode );
        if( map.value("alreadyUploaded").toBool() )
            dlg->joLadattu();
        // Laskut lähetetään vain Googlelle
        else if( osoite.scheme() == QLatin1String("https") && osoite.host().endsWith(QLatin1String(".googleapis.com")) )
            dlg->osoiteSaatu(osoite);
        else
            dlg->epaonnistui(tr("Palvelimen antama latausosoite on virheellinen."));
    });
    connect( kysely, &KpKysely::virhe, dlg, [dlg](int, const QString& selitys, const QVariant& vastaus) {
        const int http = vastaus.toMap().value("httpStatus").toInt();
        dlg->epaonnistui( http == 404 || http == 405
                          ? tr("Palvelin ei vielä tue pdf-tiedostojen lataamista Driveen.") : selitys );
    });
    QVariantMap pyynto;
    pyynto.insert("filename", nimi);
    pyynto.insert("size", data.size());
    pyynto.insert("mimeType", "application/pdf");
    pyynto.insert("sha256", QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()));
    kysely->kysy(pyynto);
}

void NaytaLiiteWidget::alustaAktionit()
{
    zoomAktio_ = new QAction( QIcon(":/pic/lucide/move-horizontal.svg"), tr("Sovita leveyteen"),this);
    connect( zoomAktio_, &QAction::triggered, this, [this] {this->fitZoom(QPdfView::ZoomMode::FitToWidth);});

    zoomFitAktio_ = new QAction( QIcon(":/pic/lucide/maximize.svg"), tr("Sovita sivu"),this);
    connect( zoomFitAktio_, &QAction::triggered, this, [this] {this->fitZoom(QPdfView::ZoomMode::FitInView);});

    zoomInAktio_ = new QAction( QIcon(":/pic/lucide/zoom-in.svg"), tr("Suurenna"), this);
    zoomInAktio_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Plus));
    connect( zoomInAktio_, &QAction::triggered, this, [this] {this->scaleZoom(1.2);});

    zoomOutAktio_ = new QAction( QIcon(":/pic/lucide/zoom-out.svg"), tr("Pienennä"), this);
    zoomOutAktio_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Minus));
    connect( zoomOutAktio_, &QAction::triggered, this, [this] {this->scaleZoom( 1.0 / 1.2);});

    tulostaAktio_ = new QAction( QIcon(":/pic/lucide/printer.svg"), tr("Tulosta"), this);
    connect( tulostaAktio_, &QAction::triggered, this, &NaytaLiiteWidget::tulosta);

    tallennaAktio_ = new QAction( QIcon(":/pic/lucide/file-down.svg"), tr("Tallenna"), this);
    connect( tallennaAktio_, &QAction::triggered, this, &NaytaLiiteWidget::tallenna);

    avaaAktio_ = new QAction( QIcon(":/pic/lucide/file-type-2-red.svg"), tr("Avaa"), this);
    connect( avaaAktio_, &QAction::triggered, this, &NaytaLiiteWidget::avaa);

}

