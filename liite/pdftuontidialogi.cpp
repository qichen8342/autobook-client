#include "pdftuontidialogi.h"
#include "drivelahetys.h"

#include <QBuffer>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QLabel>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QPdfDocument>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

PdfTuontiDialogi::PdfTuontiDialogi(const QList<Tiedosto> &tiedostot, const QString &kirjanpito, QWidget *parent)
    : QDialog(parent), tiedostot_(tiedostot), manageri_(new QNetworkAccessManager(this))
{
    setWindowTitle(tr("Pdf-tiedostojen tuonti") + " – " + kirjanpito);

    QStringList nimet;
    for( const Tiedosto& tiedosto : tiedostot_) {
        kaikki_ += tiedosto.second.size();
        if( nimet.size() < 4 )
            nimet << fontMetrics().elidedText(QFileInfo(tiedosto.first).fileName(), Qt::ElideMiddle, kValinnanLeveys - 4);
    }
    QString luettelo = nimet.join('\n');
    if( tiedostot_.size() > nimet.size() )
        luettelo += "\n… +" + QString::number(tiedostot_.size() - nimet.size());
    nimet_ = new QLabel(luettelo);
    nimet_->setTextFormat(Qt::PlainText);
    nimet_->setFixedWidth(kValinnanLeveys);

    const auto selite = [](const QString& teksti) {
        QLabel* label = new QLabel(teksti);
        label->setWordWrap(true);
        label->setIndent(24);
        label->setStyleSheet("color: #666666;");
        return label;
    };
    pilveen_ = new QRadioButton(tr("Lähetä pilveen tunnistettavaksi"));
    pilveen_->setChecked(true);
    liitteeksi_ = new QRadioButton(tr("Lähetä pilveen liitteeksi"));

    valintaWidget_ = new QWidget;
    QVBoxLayout* valinnat = new QVBoxLayout(valintaWidget_);
    valinnat->setContentsMargins(0,4,0,4);
    valinnat->setSpacing(2);
    valinnat->addWidget(pilveen_);
    valinnat->addWidget(selite(tr("AutoBook kirjaa laskun automaattisesti omaksi tositteekseen.")));
    valinnat->addSpacing(6);
    valinnat->addWidget(liitteeksi_);
    valinnat->addWidget(selite(tr("Tiedosto lisätään tähän tositteeseen.")));

    palkki_ = new QProgressBar;
    palkki_->setRange(0, 1000);
    palkki_->setTextVisible(false);
    palkki_->setFixedSize(kPalkinLeveys, 10);
    tiedot_ = new QLabel;
    tiedot_->setTextFormat(Qt::PlainText);
    tiedot_->setWordWrap(true);
    tiedot_->setFixedWidth(kPalkinLeveys);
    edistymisWidget_ = new QWidget;
    QVBoxLayout* edistyminen = new QVBoxLayout(edistymisWidget_);
    edistyminen->setContentsMargins(0,0,0,0);
    edistyminen->setSpacing(6);
    edistyminen->addWidget(tiedot_);
    edistyminen->addWidget(palkki_);
    edistymisWidget_->hide();

    QDialogButtonBox* napit = new QDialogButtonBox;
    ok_ = napit->addButton(tr("OK"), QDialogButtonBox::AcceptRole);
    uudelleen_ = napit->addButton(tr("Yritä uudelleen"), QDialogButtonBox::ActionRole);
    uudelleen_->hide();
    peruuta_ = napit->addButton(tr("Peruuta"), QDialogButtonBox::RejectRole);
    ok_->setDefault(true);

    QVBoxLayout* leiska = new QVBoxLayout(this);
    // Ikkuna on aina sisältönsä kokoinen: edistymisen ajaksi se pienenee
    leiska->setSizeConstraint(QLayout::SetFixedSize);
    leiska->addWidget(nimet_);
    leiska->addWidget(valintaWidget_);
    leiska->addWidget(edistymisWidget_);
    leiska->addWidget(napit);

    connect( ok_, &QPushButton::clicked, this, &PdfTuontiDialogi::aloita);
    connect( uudelleen_, &QPushButton::clicked, this, &PdfTuontiDialogi::yritaUudelleen);
    connect( peruuta_, &QPushButton::clicked, this, &PdfTuontiDialogi::reject);

    // Kulunut aika etenee, vaikka tavuja ei juuri nyt liiku
    paivitys_.setInterval(500);
    connect( &paivitys_, &QTimer::timeout, this, &PdfTuontiDialogi::paivita);
}

QString PdfTuontiDialogi::nimi() const
{
    QString nimi = QFileInfo(tiedostot_.value(indeksi_).first).fileName();
    // Palvelin vaatii päätteen; sisältö on jo tunnistettu pdf:ksi
    if( !nimi.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive) )
        nimi += QStringLiteral(".pdf");
    return nimi;
}

QString PdfTuontiDialogi::lyhytNimi() const
{
    const QString laskuri = tiedostot_.size() > 1
            ? QString("%1/%2 ").arg(indeksi_ + 1).arg(tiedostot_.size()) : QString();
    return tiedot_->fontMetrics().elidedText(laskuri + nimi(), Qt::ElideMiddle, kPalkinLeveys - 4);
}

void PdfTuontiDialogi::aloita()
{
    if( tila_ != VALINTA ) return;

    const QPoint keskus = geometry().center();
    nimet_->hide();
    valintaWidget_->hide();
    edistymisWidget_->show();
    ok_->hide();
    kello_.start();
    paivitys_.start();

    if( liitteeksi_->isChecked() ) {
        tila_ = LIITTEET;
        // Liitteen lähetystä ei voi keskeyttää: se jatkuu taustalla
        peruuta_->setText(tr("Sulje"));
        paivita();
    } else {
        tila_ = VALMISTELU;
        paivita();
    }
    layout()->activate();
    move( keskus - QPoint(width() / 2, height() / 2) );

    if( tila_ == LIITTEET ) {
        emit lisaaLiitteiksi();
    } else {
        kasittele();
    }
}

void PdfTuontiDialogi::kasittele()
{
    lahetetty_ = 0;
    naytteet_.clear();

    QByteArray data = tiedostot_.at(indeksi_).second;
    QBuffer puskuri(&data);
    puskuri.open(QIODevice::ReadOnly);
    QPdfDocument pdf;
    pdf.load(&puskuri);
    const int sivuja = pdf.pageCount();
    pdf.close();
    if( sivuja > kMaxSivut ) {
        epaonnistui(tr("Tiedostossa on %1 sivua. Enimmäismäärä on %2 sivua: jaa tiedosto osiin ja lisää osat erikseen.")
                        .arg(sivuja).arg(kMaxSivut));
        return;
    }

    tila_ = VALMISTELU;
    paivita();
    emit osoiteTarvitaan(nimi(), data);
}

void PdfTuontiDialogi::osoiteSaatu(const QUrl &osoite)
{
    if( tila_ != VALMISTELU ) return;

    lahetys_ = new DriveLahetys(manageri_, osoite, tiedostot_.at(indeksi_).second, this);
    connect( lahetys_, &DriveLahetys::edistyi, this, [this](qint64 lahetetty) {
        if( lahetetty < lahetetty_ || tila_ == KATKOS ) naytteet_.clear();
        tila_ = LATAA;
        lahetetty_ = lahetetty;
        paivita();
    });
    connect( lahetys_, &DriveLahetys::katkesi, this, [this] {
        tila_ = KATKOS;
        paivita();
    });
    connect( lahetys_, &DriveLahetys::valmis, this, [this] {
        ++uusia_;
        seuraava();
    });
    connect( lahetys_, &DriveLahetys::virhe, this, [this](int http) {
        // Hylätty osoite ei enää kelpaa, muuten lähetystä voi jatkaa
        if( http >= 400 && http < 500 && http != 408 && http != 429 ) {
            lahetys_->deleteLater();
            lahetys_ = nullptr;
            lahetetty_ = 0;
        }
        epaonnistui( http ? tr("Lataus Driveen epäonnistui (virhe %1).").arg(http)
                          : tr("Verkkoyhteys ei palautunut. Yritä uudelleen.") );
    });
    tila_ = LATAA;
    paivita();
    lahetys_->aloita();
}

void PdfTuontiDialogi::joLadattu()
{
    if( tila_ != VALMISTELU ) return;
    ++vanhoja_;
    seuraava();
}

void PdfTuontiDialogi::epaonnistui(const QString &selitys)
{
    tila_ = VIRHE;
    virhe_ = selitys;
    paivita();
}

void PdfTuontiDialogi::yritaUudelleen()
{
    if( tila_ != VIRHE ) return;
    if( lahetys_ ) {
        tila_ = LATAA;
        naytteet_.clear();
        paivita();
        lahetys_->aloita(true);
    } else {
        kasittele();
    }
}

void PdfTuontiDialogi::seuraava()
{
    if( lahetys_ ) {
        lahetys_->deleteLater();
        lahetys_ = nullptr;
    }
    edelliset_ += tiedostot_.at(indeksi_).second.size();
    lahetetty_ = 0;
    if( ++indeksi_ < tiedostot_.size() ) {
        kasittele();
    } else {
        emit lahetettyPilveen(uusia_, vanhoja_);
        valmis();
    }
}

void PdfTuontiDialogi::liitteetEdistyi(qint64 lahetetty, qint64 yhteensa)
{
    if( tila_ != LIITTEET ) return;
    kaikki_ = yhteensa;
    lahetetty_ = lahetetty;
    paivita();
    if( lahetetty >= yhteensa )
        valmis();
}

void PdfTuontiDialogi::valmis()
{
    if( tila_ == VALMIS ) return;
    tila_ = VALMIS;
    paivita();
    // Täysi palkki ehtii näkyä ennen sulkeutumista
    QTimer::singleShot(600, this, &QDialog::accept);
}

bool PdfTuontiDialogi::ehkaPerilla() const
{
    return (tila_ == LATAA || tila_ == KATKOS) && indeksi_ < tiedostot_.size()
            && lahetetty_ >= tiedostot_.at(indeksi_).second.size();
}

void PdfTuontiDialogi::reject()
{
    // Kaikki tavut on jo lähetetty: tiedosto voi olla perillä, eikä sitä voi enää perua
    if( ehkaPerilla() || tila_ == VALMIS ) return;
    if( lahetys_ )
        lahetys_->peru();
    QDialog::reject();
}

QString PdfTuontiDialogi::kesto(qint64 ms)
{
    const qint64 s = (ms + 500) / 1000;
    return QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
}

void PdfTuontiDialogi::asetaTiedot(const QString &teksti)
{
    tiedot_->setText(teksti);
    // Pitkä virheteksti rivittyy: ikkuna kasvaa heti sen mukaan
    const int korkeus = tiedot_->heightForWidth(kPalkinLeveys);
    if( korkeus == tiedot_->height() ) return;
    tiedot_->setFixedHeight(korkeus);
    edistymisWidget_->layout()->activate();
    edistymisWidget_->updateGeometry();
    layout()->activate();
}

void PdfTuontiDialogi::paivita()
{
    const qint64 tehty = edelliset_ + lahetetty_;
    palkki_->setValue( tila_ == VALMIS ? 1000 : kaikki_ > 0 ? int(tehty * 1000 / kaikki_) : 0 );
    uudelleen_->setVisible( tila_ == VIRHE );
    peruuta_->setEnabled( !ehkaPerilla() && tila_ != VALMIS );
    if( tila_ == VIRHE ) peruuta_->setText(tr("Sulje"));
    else if( tila_ != LIITTEET && tila_ != VALMIS ) peruuta_->setText(tr("Peruuta"));
    tiedot_->setStyleSheet( tila_ == VIRHE ? "color: #c0392b;" : QString() );

    // Liitteet lähtevät rinnakkain: monesta ei voi näyttää yhtä nimeä
    QString alku;
    if( indeksi_ < tiedostot_.size() && (tiedostot_.size() == 1 || tila_ != LIITTEET) )
        alku = lyhytNimi() + '\n';

    switch( tila_ ) {
    case VALINTA: return;
    case VALMISTELU: asetaTiedot(alku + tr("Valmistellaan latausta…")); return;
    case KATKOS: asetaTiedot(alku + tr("Verkkoyhteys katkesi, yritetään uudelleen…")); return;
    case VIRHE: asetaTiedot(alku + virhe_); return;
    case LATAA:
    case LIITTEET:
    case VALMIS: break;
    }

    const qint64 nyt = kello_.elapsed();
    naytteet_.append({nyt, tehty});
    while( naytteet_.size() > 2 && nyt - naytteet_.first().first > 5000 )
        naytteet_.removeFirst();
    const qint64 aika = nyt - naytteet_.first().first;
    const qint64 tavut = tehty - naytteet_.first().second;

    const QLocale lokaali;
    const auto mt = [&lokaali](qint64 t) { return lokaali.toString(t / 1048576.0, 'f', 1); };
    QString teksti = QString("%1 / %2 MB · ").arg(mt(tila_ == VALMIS ? kaikki_ : tehty), mt(kaikki_))
                   + tr("kulunut %1").arg(kesto(nyt));
    if( ehkaPerilla() )
        teksti += " · " + tr("viimeistellään…");
    else if( tila_ != VALMIS && aika >= 1000 && tavut > 0 )
        teksti += " · " + tr("jäljellä noin %1").arg(kesto((kaikki_ - tehty) * aika / tavut));
    asetaTiedot(alku + teksti);
}
