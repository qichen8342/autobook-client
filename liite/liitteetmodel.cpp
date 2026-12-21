#include "liitteetmodel.h"
#include "db/kirjanpito.h"
#include "db/kpkysely.h"
#include "liite/cacheliite.h"
#include "liite/liitecache.h"

#include "model/tosite.h"
#include "pilvi/pilvimodel.h"
#include "tuonti/csvtuonti.h"

#include "tuonti/pdf/pdftiedosto.h"
#include "tuonti/pdf/tuontiinfo.h"

#include "db/tositetyyppimodel.h"

#include "tuonti/csvtuonti.h"
#include "tuonti/titotuonti.h"
#include "tuonti/tesseracttuonti.h"
#include "tuonti/palkkafituonti.h"
#include "pilvi/pilvikysely.h"

#include <QBuffer>
#include <QImage>
#include <QVector>
#include <QByteArray>
#include <QFile>
#include <QDir>
#include <QMessageBox>
#include <QPdfDocument>
#include <QSettings>
#include <QMimeData>
#include <QUrl>
#include <QTextDocument>
#include <QPdfWriter>

#include <QTimer>
#include <utility>

LiitteetModel::LiitteetModel(QObject *parent)
    : QAbstractListModel(parent),
      puskuri_{new QBuffer()},
      pdfDoc_{new QPdfDocument(this)}
{
    connect( kp()->liiteCache(), &LiiteCache::liiteHaettu,
             this, &LiitteetModel::valimuistiLiite);
    // The cache is shared by every voucher: forward only errors for this
    // model's own attachments (otherwise e.g. the hidden recurring-invoice
    // voucher reported "Toistuvien laskujen luominen epäonnistui" whenever
    // any attachment anywhere failed to load).
    connect( kp()->liiteCache(), &LiiteCache::hakuVirhe, this, [this](int virhe, int liiteId) {
        for( const auto* liite : std::as_const(liitteet_))
            if( liite->id() == liiteId) {
                // A failed attachment is "done": otherwise the voucher never
                // finishes loading and e.g. its delete action stays disabled.
                virheelliset_.insert(liiteId);
                emit hakuVirhe(virhe, liiteId);
                tarkastaKaikkiLiitteet();
                return;
            }
    });
    connect( pdfDoc_, &QPdfDocument::statusChanged,
             this, &LiitteetModel::pdfTilaVaihtui);

}

void LiitteetModel::virheJalkeenTuontiVirhe(KpKysely *kysely)
{
    connect( kysely, &KpKysely::virhe, this, [this](int, const QString& selitys, QVariant) {
        emit this->tuontiVirhe(selitys);
    });
}

LiitteetModel::~LiitteetModel()
{
    for(auto ptr: liitteet_)
        delete ptr;
    liitteet_.clear();
}

int LiitteetModel::rowCount(const QModelIndex &parent) const
{
    // For list models only the root node (an invalid parent) should return the list's size. For all
    // other (valid) parents, rowCount() should return 0 so that it does not become a tree model.
    if (parent.isValid())
        return 0;

    // FIXME: Implement me!
    return liitteet_.count();
}

QVariant LiitteetModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= liitteet_.count())
        return QVariant();

    // FIXME: Implement me!
    const Liite* liite = liitteet_.at(index.row());

    switch( role ) {
        case Qt::DisplayRole:
            if(liite->nimi().isEmpty())
                return liite->rooli();
            else
                return liite->nimi();
        case Qt::DecorationRole:
            if( liite->thumb().isNull() )
                return QIcon(":/pic/lucide/file-text.svg");
            else
                return liite->thumb();
        case SisaltoRooli:
        if( liite->dataPtr() )
            return *liite->dataPtr();
        else
            return QByteArray();
        case NimiRooli:
            return liite->nimi();
        case TyyppiRooli:
            return liite->tyyppi();
        case RooliRooli:
            return liite->rooli();
        case IdRooli:
            return liite->id();
    }

    return QVariant();
}

Qt::ItemFlags LiitteetModel::flags(const QModelIndex &index) const
{
    return QAbstractListModel::flags(index) | Qt::ItemIsDropEnabled;
}

#include <algorithm>

void LiitteetModel::lataa(const QVariantList &data)
{
    beginResetModel();

    clear();
    naytettavaIndeksi_ = -1;

    for(const auto& item : std::as_const(data)) {
        const QVariantMap& map = item.toMap();
        liitteet_.append(new Liite(this, map));
    }
    // PDFs first (e.g. an e-invoice's image before its XML), order otherwise kept
    std::stable_partition(liitteet_.begin(), liitteet_.end(),
                          [](Liite* l) { return l->tyyppi() == QLatin1String("application/pdf"); });

    endResetModel();

    // TODO: Parhaimman näytettävän tunnistus
    if( interaktiivinen_) {
        if(liitteet_.isEmpty()) {
            nayta(-1);
        } else {
            nayta(0);
        }
    }

    tarkastaKaikkiLiitteet();
}

void LiitteetModel::clear()
{
    beginResetModel();
    for(auto item: liitteet_)
        delete item;
    liitteet_.clear();
    virheelliset_.clear();
    endResetModel();
    nayta(-1);
}

void LiitteetModel::asetaInteraktiiviseksi(bool onko)
{
    interaktiivinen_ = onko;
}

int LiitteetModel::lisayspaikka(Liite *liite) const
{
    // A PDF goes after the existing PDFs, anything else to the end
    if( liite->tyyppi() != QLatin1String("application/pdf"))
        return liitteet_.count();
    int i = 0;
    while( i < liitteet_.count() && liitteet_.at(i)->tyyppi() == QLatin1String("application/pdf"))
        ++i;
    return i;
}

bool LiitteetModel::lisaa(QByteArray liite, const QString &tiedostonnimi, const QString &rooli)
{
    QByteArray sisalto = esikasittely(liite, tiedostonnimi);
    if( sisalto.isNull())
        return false;

    // Tarkastus ja esikäsittely

    Liite* uusiLiite = new Liite(this, sisalto, tiedostonnimi, rooli);
    const int paikka = lisayspaikka(uusiLiite);
    beginInsertRows(QModelIndex(), paikka, paikka);
    liitteet_.insert(paikka, uusiLiite);
    endInsertRows();

    nayta( paikka );

    return true;
}

bool LiitteetModel::kysytaankoPdf() const
{
    const Tosite* tosite = qobject_cast<Tosite*>(parent());
    return interaktiivinen_ && tosite && !tosite->id()
            && tosite->tyyppi() == TositeTyyppi::TUONTI
            && qobject_cast<PilviModel*>(kp()->yhteysModel());
}

QList<LiitteetModel::PdfTiedosto> LiitteetModel::otaOdottavatPdf()
{
    return std::exchange(odottavatPdf_, {});
}

qint64 LiitteetModel::lisaaLiitteiksi(const QList<PdfTiedosto> &tiedostot)
{
    qint64 tavut = 0;
    ohitaPdfKysymys_ = true;
    for( const PdfTiedosto& tiedosto : tiedostot )
        if( lisaaHeti(tiedosto.second, tiedosto.first) )
            tavut += tiedosto.second.size();
    ohitaPdfKysymys_ = false;
    return tavut;
}

bool LiitteetModel::lisaaHeti(QByteArray liite, const QString &polku)
{
    // Uuden tuontitositteen pdf: käyttäjä valitsee, lähetetäänkö se pilveen
    // tunnistettavaksi vai liitteeksi. Samalla kertaa lisätyt kysytään yhdessä.
    // Kirjattavien kansion tiedosto liitetään suoraan: se siirtyy pois kansiosta
    // vasta tositteen tallennuksessa.
    const QString inbox = kp()->settings()->value( kp()->asetukset()->uid() + "/KirjattavienKansio" ).toString();
    const bool inboxista = !inbox.isEmpty() && !polku.isEmpty()
            && QFileInfo(polku).absolutePath().compare( QDir(inbox).absolutePath(), Qt::CaseInsensitive ) == 0;
    if( !ohitaPdfKysymys_ && liite.startsWith("%PDF") && kysytaankoPdf() && !inboxista ) {
        odottavatPdf_.append({polku, liite});
        if( odottavatPdf_.size() == 1 )
            QTimer::singleShot(0, this, &LiitteetModel::pdfOdottaaValintaa);
        return true;
    }

//    qDebug() << "Lisays " << QDateTime::currentDateTime().toString("hh:mm:ss.zzz");

    // Tarkastus ja esikäsittely
    QFileInfo info(polku);
    QByteArray sisalto = esikasittely(liite, info.fileName());
    if( sisalto.isNull())
        return false;

    Liite* uusiLiite = new Liite(this, sisalto, polku);
    if( uusiLiite->tyyppi() == "application/octet-stream" && !sisalto.startsWith("Laatija:;")) {
        if(QMessageBox::question(nullptr, tr("Liitetiedoston tyyppiä ei tueta"),
                              tr("Tätä liitetiedostoa ei voi välttämättä näyttää AutoBookilla eikä sisällyttää arkistoon.\n"
                                 "Haluatko silti lisätä tämän tiedoston?"),
                                 QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::No) != QMessageBox::Yes) {
            delete uusiLiite;
            return false;
        }
    }

    // Tallennus
    const int paikka = lisayspaikka(uusiLiite);
    beginInsertRows(QModelIndex(), paikka, paikka);
    liitteet_.insert(paikka, uusiLiite);
    endInsertRows();

    Tosite* tosite = qobject_cast<Tosite*>(parent());
    Q_ASSERT(tosite);

    // Myyntilaskun liitteestä ei tuoda tietoja: laskudialogi ei käytä
    // tuontia, ja OCR vain hidastaisi liittämistä
    const bool myyntilasku = tosite->tyyppi() >= TositeTyyppi::MYYNTILASKU && tosite->tyyppi() < TositeTyyppi::SIIRTO;
    bool tuoTiedot = liitteet_.count() == 1 && !tosite->tilioterivi() && !myyntilasku;
    bool tallennusOcr = tuoTiedot && qobject_cast<PilviModel*>(kp()->yhteysModel())
                        && ( uusiLiite->tyyppi() == "application/pdf" ||
                             ( (uusiLiite->tyyppi() == "image/jpeg" || uusiLiite->tyyppi() == "image/png")
                               && kp()->settings()->value("OCR", true).toBool())) ;

    uusiLiite->liita(tallennusOcr);

    // Tuonti
    if( tuoTiedot && !tallennusOcr) {
        if( uusiLiite->tyyppi() == "application/pdf") {
            // Tehdään pdf-tuonti heti kun on ladattuna
            pdfTuontiIndeksi_ = paikka;
        } else {
            tuoLiite(uusiLiite->tyyppi(), liite);
        }
    }

    nayta( paikka );
    return true;

}

bool LiitteetModel::lisaaHetiTiedosto(const QString &polku)
{
    QByteArray ba;
    QFile tiedosto(polku);
    if( !tiedosto.open(QIODevice::ReadOnly) )
    {
        QMessageBox::critical(nullptr, tr("Tiedostovirhe"),
                              tr("Tiedoston %1 avaaminen epäonnistui \n%2").arg(polku, tiedosto.errorString()));
        return false;
    }

    ba = tiedosto.readAll();
    tiedosto.close();
    return lisaaHeti( ba, polku );
}

int LiitteetModel::tallennettaviaLiitteita() const
{
    int lkm = 0;
    for( const auto ptr : liitteet_) {
        if( ptr->tila() == Liite::TALLENNETTAVA) {
            lkm++;
        }
    }
    return lkm;
}

void LiitteetModel::tallennaLiitteet(int tositeId)
{
    if( !tallennettaviaLiitteita()) {
        emit liitteetTallennettu();
    } else {
        for(auto ptr : liitteet_) {
            if( ptr->tila() == Liite::TALLENNETTAVA) {
                ptr->tallenna(tositeId);
            }
        }
    }
}

void LiitteetModel::poistaInboxistaLisattyjenTiedostot()
{
    const QString inbox = kp()->settings()->value( kp()->asetukset()->uid() + "/KirjattavienKansio" ).toString();
    if( inbox.isEmpty()) return;

    const bool siirto = kp()->settings()->value( kp()->asetukset()->uid() + "/KirjattavienSiirto" ).toBool();
    const QString siirtoKansio = siirto ? kp()->settings()->value( kp()->asetukset()->uid() + "/KirjattavienSiirtoKansio" ).toString() : QString();

    for(auto ptr: liitteet_) {
        if( ptr->tila() == Liite::LIITETTY && ptr->polku().startsWith(inbox)) {
            ptr->poistaInboxistaLisattyTiedosto(siirtoKansio);
        }
    }
}

void LiitteetModel::nayta(int indeksi)
{
    if( indeksi >= liitteet_.count() )
        indeksi = -1;

    naytettavaIndeksi_ = indeksi;
    puskuri_->close();

    emit valittuVaihtui(indeksi);

    if( indeksi > -1) {
        if( liitteet_.at(indeksi)->kaytettavissa()) {
            naytaKayttajalle();
        }
    }
}

QModelIndex LiitteetModel::naytettava() const
{
    if( naytettavaIndeksi_ < 0)
        return QModelIndex();
    else
        return index(naytettavaIndeksi_,0);
}

bool LiitteetModel::tallennetaanko() const
{
    for(const auto ptr : liitteet_) {
        if( ptr->tila() == Liite::LIITETAAN) return true;
    }
    return false;
}

QVariantList LiitteetModel::liitettavat() const
{
    QVariantList lista;
    for(const auto ptr: liitteet_) {
        if( ptr->tila() == Liite::LIITETTY) {
            lista.append(ptr->id());
        }
    }
    return lista;
}

void LiitteetModel::poista(int indeksi)
{

    beginRemoveRows(QModelIndex(),indeksi, indeksi);
    Liite* liite = liitteet_.takeAt(indeksi);
    endRemoveRows();

    liite->poista();
    delete liite;
}

QByteArray *LiitteetModel::sisalto()
{
    if( naytettavaIndeksi_ < 0)
        return nullptr;
    QByteArray* data = liitteet_.at(naytettavaIndeksi_)->dataPtr();
    return data;
}

void LiitteetModel::liitteenTilaVaihtui(Liite::LiiteTila uusiTila)
{
    if( uusiTila == Liite::TALLENNETTU && !tallennettaviaLiitteita()) {
        emit liitteetTallennettu();
    }

    if( tallennetaanko() != tallennetaanko_) {
        tallennetaanko_ = !tallennetaanko_;
        emit liitettaTallennetaan(tallennetaanko_);
    }
}

void LiitteetModel::ocr(const QVariantMap &data)
{
    // Palvelin ilmoittaa tulkinnan epäonnistumisesta kentällä ocrError; liite on
    // silti tallennettu. Tilaamaton palvelu ei ole käyttäjälle virhe.
    const QString ocrVirhe = data.value("ocrError").toString();
    if( !ocrVirhe.isEmpty() ) {
        const QString viesti = data.value("ocrMessage").toString();
        if( ocrVirhe != "subscription_inactive" && !viesti.isEmpty() )
            emit tuontiVirhe(viesti);
        return;
    }

    emit tuonti(data);
}

bool LiitteetModel::canDropMimeData(const QMimeData *data, Qt::DropAction action, int /*row*/, int /*column*/, const QModelIndex &/*parent*/) const
{
    if( action == Qt::IgnoreAction)
        return true;

    return data->hasUrls() || data->formats().contains("image/jpg") || data->formats().contains("image/png");
}

bool LiitteetModel::dropMimeData(const QMimeData *data, Qt::DropAction action, int /*row*/, int /*column*/, const QModelIndex &/*parent*/)
{
    if( action == Qt::IgnoreAction)
        return true;

    int lisatty = 0;
    // Liitetiedosto pudotettu
    if( data->hasUrls())
    {
        QList<QUrl> urlit = data->urls();
        for(const auto& url : std::as_const( urlit ))
        {
            if( url.isLocalFile())
            {
                QFileInfo info( url.toLocalFile());
                lisaaHetiTiedosto(info.absoluteFilePath());
                lisatty++;
            }
        }
    }
    if( lisatty)
        return true;

    if( !lisatty && data->formats().contains("image/jpg"))
    {
        lisaaHeti( data->data("image/jpg"), tr("liite.jpg") );
        return true;
    }
    else if(!lisatty && data->formats().contains("image/png"))
    {
        lisaaHeti( data->data("image/png"), tr("liite.png") );
        return true;
    }

    return false;
}


void LiitteetModel::valimuistiLiite(int liiteId)
{
    bool oma = false;
    for(int i=0; i < liitteet_.count(); i++) {
        if( liitteet_.at(i)->id() == liiteId) {
            oma = true;
            emit dataChanged( createIndex(i,0), createIndex(i,0), QVector<int>() << Qt::DecorationRole );
            if( i == naytettavaIndeksi_ ) {
                naytaKayttajalle();
            }
        }
    }
    // Another voucher's attachment: not a reason to report "all loaded"
    if( oma )
        tarkastaKaikkiLiitteet();
}

void LiitteetModel::naytaKayttajalle()
{
    if(interaktiivinen_ && naytettavaIndeksi_ > -1 && naytettavaIndeksi_ < liitteet_.count()) {
        QByteArray* data = liitteet_.at(naytettavaIndeksi_)->dataPtr();
        if( !data) return;

        // Katkennut PDF (ei loppumerkkiä) kaataa pdfiumin: näytetään sisältönä
        if( data->startsWith("%PDF") && data->contains("%%EOF")) {
//            qDebug() << "Lataus " << QDateTime::currentDateTime().toString("hh:mm:ss.zzz");

            puskuri_->close();
            puskuri_->setBuffer(data);
            puskuri_->open(QIODevice::ReadOnly);
            pdfDoc_->load(puskuri_);
            emit naytaPdf();
        } else {
            emit naytaSisalto();
        }
    }
}

void LiitteetModel::pdfTilaVaihtui(QPdfDocument::Status status)
{
//    qDebug() << "Tila  " << QDateTime::currentDateTime().toString("hh:mm:ss.zzz");
    qApp->processEvents();  // Jotta saadaan latausnäkymä
    if( status == QPdfDocument::Status::Ready && naytettavaIndeksi_ == pdfTuontiIndeksi_) {
        Tuonti::PdfTiedosto pdfTuonti(pdfDoc_);
//        qDebug() << "Luettu " << QDateTime::currentDateTime().toString("hh:mm:ss.zzz");
        QVariantMap tuotu = pdfTuonti.tuo( kp()->tuontiInfo() );
//        qDebug() << "Tuotu: " << QDateTime::currentDateTime().toString("hh:mm:ss.zzz");
        pdfTuontiIndeksi_ = -1;
        if( tuotu.value("tyyppi").toInt() == TositeTyyppi::TILIOTE) {
            KpKysely *kysely = kpk("/tuontitulkki", KpKysely::POST);
            connect( kysely, &KpKysely::vastaus, this, [this] (QVariant* var) { emit this->tuonti(var->toMap()); });
            virheJalkeenTuontiVirhe(kysely);
            kysely->kysy(tuotu);
        } else {
            emit this->tuonti( tuotu);
        }
    }
}


void LiitteetModel::tuoLiite(const QString& tyyppi, const QByteArray& sisalto)
{

    if( tyyppi == "text/csv" && sisalto.startsWith("T;") ) {
        emit tuonti( PalkkaFiTuonti::tuo(sisalto) );
    } else if( sisalto.startsWith("T00322100") || tyyppi == "text/csv" ) {
        QVariant tuotu = sisalto.startsWith("T00322100") ?
                    Tuonti::TitoTuonti::tuo(sisalto)  // Konekielinen tiliote
                  : Tuonti::CsvTuonti::tuo(sisalto);
        // Kerrotaan palvelimelle, onko kyseessä meno (100/120) vai tulo (200),
        // jotta puuttuvat tilit voidaan ehdottaa oikeaan suuntaan
        // (sama kentän nimi kuin liitteen ocr-latauksessa)
        if( Tosite* tosite = qobject_cast<Tosite*>(parent()) ) {
            QVariantMap tuotuMap = tuotu.toMap();
            if( !tuotuMap.isEmpty() ) {
                tuotuMap.insert("tositetyyppi", tosite->tyyppi());
                tuotu = tuotuMap;
            }
        }
        KpKysely* kysely = kpk("/tuontitulkki", KpKysely::POST);
        connect( kysely, &KpKysely::vastaus, this, [this] (QVariant* var)
            { emit this->tuonti(var->toMap()); });
        virheJalkeenTuontiVirhe(kysely);
        kysely->kysy(tuotu);
    } else if( (tyyppi == "image/jpeg" || tyyppi == "image/png") && kp()->settings()->value("OCR").toBool() &&
               !qobject_cast<PilviModel*>(kp()->yhteysModel()) &&
               kp()->pilvi()->tilausvoimassa()) {
        // Paikallinen kirjanpito, tekstintunnistus pilvessä
        emit ocrKaynnissa(true);
        Tuonti::TesserActTuonti *tesser = new Tuonti::TesserActTuonti(this);
        connect( tesser, &Tuonti::TesserActTuonti::tuotu, this,
                 [this] (const QVariantMap& data) { emit this->tuonti(data); emit ocrKaynnissa(false); });
        tesser->tuo(sisalto);
    }

    if(  kp()->pilvi()->tilausvoimassa() &&
            (sisalto.startsWith("<?xml version=\"1.0\" encoding=\"ISO-8859-15\"?>") ||
            (sisalto.startsWith("<SOAP-ENV:"))) &&
            sisalto.contains("<Finvoice")) {
        // Käsin lisätyn Finvoice-laskun sisällön liittäminen
        QMap<QString,QString> meta;
        meta.insert("Content-type","application/xml;charset=ISO-8859-15");

        PilviKysely* jsonk = new PilviKysely( kp()->pilvi(), KpKysely::POST,
                                              kp()->pilvi()->finvoiceOsoite() + "/tojson");
        connect( jsonk, &PilviKysely::vastaus, this,
                 [this] (QVariant* data)
                  { emit this->tuonti( data->toMap()); });
        virheJalkeenTuontiVirhe(jsonk);
        jsonk->lahetaTiedosto(sisalto, meta);
    }
}

void LiitteetModel::tarkastaKaikkiLiitteet()
{
    for( const auto ptr : liitteet_) {
        if( ptr->tila() == Liite::HAETAAN && !virheelliset_.contains(ptr->id())) {
            return;
        }
    }
    emit kaikkiLiitteetHaettu();
}

QByteArray LiitteetModel::esikasittely(QByteArray sisalto, const QString& tiedostonnimi)
{
    if( !sisalto.startsWith("%PDF") && sisalto.length() > 1024 * 100) {
    // Muunnetaan kaikki kuvatiedostot jpg-kuviksi (ei kuiteskaan pdf)
        QImage image = image.fromData(sisalto);
        if( !image.isNull()) {
            int koko = kp()->settings()->value("KuvaKoko",2048).toInt();
            if( image.width() > image.height()) {
                if( image.width() > koko) {
                    image = image.scaledToWidth(koko);
                }
            } else {
                if( image.height() > koko) {
                    image = image.scaledToHeight(koko);
                }
            }
            if( kp()->settings()->value("KuvaMustavalko").toBool()) {
                image = image.convertToFormat(QImage::Format_Grayscale8);
            }

            QByteArray array;
            QBuffer buffer(&array);
            buffer.open(QIODevice::WriteOnly);
            image.save(&buffer,"JPG", kp()->settings()->value("KuvaLaatu",40).toInt());
            buffer.close();
            if( sisalto.length() > array.length()) {
                sisalto = array;
            }
        } else if ( sisalto.left(128).contains(QByteArray("<html")) || sisalto.left(128).contains(QByteArray("<HTML")) ) {
            QTextDocument doc;
            doc.setHtml(Tuonti::CsvTuonti::haistettuKoodattu(sisalto));
            QByteArray array;
            QBuffer buffer(&array);
            buffer.open(QIODevice::WriteOnly);
            QPdfWriter writer(&buffer);
            writer.setTitle(tiedostonnimi);
            writer.setPdfVersion(QPagedPaintDevice::PdfVersion_A1b);
            writer.setPageSize(QPageSize(QPageSize::A4));

            doc.print(&writer);
            sisalto = array;

        }
    }

    if( sisalto.length() > 10 * 1024 * 1024 ) {
        QMessageBox::critical(nullptr, tr("Liitetiedosto liian suuri"),
                              tr("Liitetiedostoa ei voi lisätä kirjanpitoon, koska liite on kooltaan liian suuri.\n"
                                 "Voit lisätä enintään 10 megatavun kokoisen liitteen."));
        return QByteArray();
    }  

    return sisalto;
}



