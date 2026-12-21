#include "drivelahetys.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

#include <cstring>

namespace {

/**
 * Lähetettävä osuus peräkkäislaitteena, jota ei voi kelata alkuun. Muuten Qt
 * lähettäisi katkenneen pyynnön itse uudelleen ensimmäisestä tavusta alkaen,
 * eikä jatkaisi siitä, mihin Google on tiedoston saanut.
 */
class Lahde : public QIODevice
{
public:
    Lahde(const QByteArray& data, qint64 alku) : data_(data), kohta_(alku)
    {
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    }
    bool isSequential() const override { return true; }
    bool reset() override { return false; }
    bool atEnd() const override { return kohta_ >= data_.size(); }
    qint64 bytesAvailable() const override { return data_.size() - kohta_; }

protected:
    qint64 readData(char* kohde, qint64 enintaan) override
    {
        const qint64 maara = qMin<qint64>(enintaan, data_.size() - kohta_);
        if( maara <= 0 ) return enintaan > 0 ? -1 : 0;
        std::memcpy(kohde, data_.constData() + kohta_, size_t(maara));
        kohta_ += maara;
        return maara;
    }
    qint64 writeData(const char*, qint64) override { return -1; }

private:
    const QByteArray data_;
    qint64 kohta_;
};

}

DriveLahetys::DriveLahetys(QNetworkAccessManager *manageri, const QUrl &osoite,
                           const QByteArray &data, QObject *parent)
    : QObject(parent), manageri_(manageri), osoite_(osoite), data_(data)
{
    vahti_.setSingleShot(true);
    viive_.setSingleShot(true);
    connect( &vahti_, &QTimer::timeout, this, [this] { if( reply_ ) reply_->abort(); });
    connect( &viive_, &QTimer::timeout, this, &DriveLahetys::kysyTila);
}

DriveLahetys::~DriveLahetys()
{
    if( reply_ ) {
        reply_->disconnect(this);
        reply_->abort();
        reply_->deleteLater();
    }
}

void DriveLahetys::aloita(bool jatka)
{
    yritykset_ = 0;
    if( jatka )
        kysyTila();
    else
        laheta(0);
}

void DriveLahetys::peru()
{
    vahti_.stop();
    viive_.stop();
    if( reply_ ) {
        reply_->disconnect(this);
        reply_->abort();
        reply_->deleteLater();
        reply_ = nullptr;
    }
    QNetworkReply* poisto = manageri_->deleteResource( pyynto() );
    connect( poisto, &QNetworkReply::finished, poisto, &QObject::deleteLater);
}

QNetworkRequest DriveLahetys::pyynto() const
{
    QNetworkRequest request(osoite_);
    // 308 on tässä protokollassa "jatka", ei uudelleenohjaus
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    return request;
}

void DriveLahetys::laheta(qint64 alku)
{
    perilla_ = alku;
    const qint64 koko = data_.size();

    QNetworkRequest request = pyynto();
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/pdf");
    if( alku > 0 )
        request.setRawHeader("Content-Range", QString("bytes %1-%2/%3").arg(alku).arg(koko - 1).arg(koko).toLatin1());

    request.setHeader(QNetworkRequest::ContentLengthHeader, koko - alku);
    request.setAttribute(QNetworkRequest::DoNotBufferUploadDataAttribute, true);

    Lahde* lahde = new Lahde(data_, alku);
    QNetworkReply* reply = manageri_->put(request, lahde);
    lahde->setParent(reply);
    connect( reply, &QNetworkReply::uploadProgress, this, [this, alku](qint64 lahetetty, qint64 yhteensa) {
        if( yhteensa <= 0 ) return;     // keskeytys ilmoittaa 0/0
        vahti_.start(jumiMs_);
        emit edistyi( qMin<qint64>(alku + lahetetty, data_.size()) );
    });
    seuraa(reply);
}

void DriveLahetys::kysyTila()
{
    QNetworkRequest request = pyynto();
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/pdf");
    request.setRawHeader("Content-Range", QString("bytes */%1").arg(data_.size()).toLatin1());
    seuraa( manageri_->put(request, QByteArray()) );
}

void DriveLahetys::seuraa(QNetworkReply *reply)
{
    reply_ = reply;
    vahti_.start(jumiMs_);
    connect( reply, &QNetworkReply::finished, this, [this, reply] { vastaus(reply); });
}

void DriveLahetys::vastaus(QNetworkReply *reply)
{
    vahti_.stop();
    reply->deleteLater();
    reply_ = nullptr;

    const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if( http == 200 || http == 201 ) {
        // Vasta tämä tarkoittaa, että tiedosto on Drivessa
        if( reply->error() == QNetworkReply::NoError ) {
            emit edistyi(data_.size());
            emit valmis();
        } else {
            yritaUudelleen(0);
        }
    } else if( http == 308 ) {
        // Range: bytes=0-N kertoo viimeisen perille tulleen tavun
        const QByteArray range = reply->rawHeader("Range");
        const qint64 alku = range.contains('-') ? range.mid(range.lastIndexOf('-') + 1).toLongLong() + 1 : 0;
        if( alku > perilla_ ) {
            yritykset_ = 0;
        } else if( ++yritykset_ > kMaxYritykset ) {
            emit virhe(http);
            return;
        }
        emit edistyi(alku);
        if( alku >= data_.size() )
            yritaUudelleen(http);
        else
            laheta(alku);
    } else if( http == 0 || http == 408 || http == 429 || http >= 500 ) {
        yritaUudelleen(http);
    } else {
        emit virhe(http);
    }
}

void DriveLahetys::yritaUudelleen(int http)
{
    if( ++yritykset_ > kMaxYritykset ) {
        emit virhe(http);
        return;
    }
    emit katkesi();
    viive_.start( qMin(viiveMs_ * (1 << (yritykset_ - 1)), 30 * viiveMs_) );
}
