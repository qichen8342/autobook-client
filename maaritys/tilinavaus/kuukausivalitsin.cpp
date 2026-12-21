#include "kuukausivalitsin.h"
#include "kieli/kielet.h"

#include <QMenu>
#include <QWidgetAction>
#include <QLabel>
#include <QGridLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLocale>
#include <QEvent>

namespace {
// Kuukausien nimet käyttöliittymän kielellä (ei järjestelmän localea)
QLocale uiLocale()
{
    const QString kieli = Kielet::instanssi()->uiKieli();
    return QLocale(kieli == QStringLiteral("zh") ? QStringLiteral("zh_CN") : kieli);
}
}

KuukausiValitsin::KuukausiValitsin(QWidget* parent)
    : QToolButton(parent)
{
    setPopupMode(QToolButton::InstantPopup);
    setToolButtonStyle(Qt::ToolButtonTextOnly);
    setMinimumWidth(140);

    valikko_ = new QMenu(this);
    QWidget* paneeli = new QWidget(valikko_);
    QVBoxLayout* pystyy = new QVBoxLayout(paneeli);
    pystyy->setContentsMargins(8, 8, 8, 8);

    QHBoxLayout* otsikko = new QHBoxLayout;
    QPushButton* edellinen = new QPushButton(QStringLiteral("◀"), paneeli);
    QPushButton* seuraava = new QPushButton(QStringLiteral("▶"), paneeli);
    for( QPushButton* nappi : {edellinen, seuraava}) {
        nappi->setFlat(true);
        nappi->setFixedWidth(32);
    }
    vuosiLabel_ = new QLabel(paneeli);
    vuosiLabel_->setAlignment(Qt::AlignCenter);
    QFont lihava = vuosiLabel_->font();
    lihava.setBold(true);
    vuosiLabel_->setFont(lihava);
    otsikko->addWidget(edellinen);
    otsikko->addWidget(vuosiLabel_, 1);
    otsikko->addWidget(seuraava);
    pystyy->addLayout(otsikko);

    ruudukko_ = new QGridLayout;
    ruudukko_->setSpacing(4);
    for( int kk = 1; kk <= 12; ++kk ) {
        QPushButton* nappi = new QPushButton(paneeli);
        nappi->setCheckable(true);
        nappi->setMinimumSize(64, 32);
        connect(nappi, &QPushButton::clicked, this, [this, kk] {
            const QDate valittu(naytettavaVuosi_, kk, 1);
            valikko_->close();
            if( valittu != kuukausi_ ) {
                kuukausi_ = valittu;
                paivitaTeksti();
                emit kuukausiVaihtui(kuukausi_);
            }
        });
        ruudukko_->addWidget(nappi, (kk - 1) / 4, (kk - 1) % 4);
    }
    pystyy->addLayout(ruudukko_);

    connect(edellinen, &QPushButton::clicked, this, [this] { naytettavaVuosi_--; paivitaRuudukko(); });
    connect(seuraava, &QPushButton::clicked, this, [this] { naytettavaVuosi_++; paivitaRuudukko(); });

    QWidgetAction* toiminto = new QWidgetAction(valikko_);
    toiminto->setDefaultWidget(paneeli);
    valikko_->addAction(toiminto);
    connect(valikko_, &QMenu::aboutToShow, this, [this] {
        naytettavaVuosi_ = (kuukausi_.isValid() ? kuukausi_ : QDate::currentDate()).year();
        paivitaRuudukko();
    });
    setMenu(valikko_);
    paivitaTeksti();
}

QDate KuukausiValitsin::alku(const QDate& pvm) const
{
    return pvm.isValid() ? QDate(pvm.year(), pvm.month(), 1) : QDate();
}

void KuukausiValitsin::asetaKuukausi(const QDate& pvm)
{
    QDate uusi = alku(pvm);
    if( uusi.isValid() && min_.isValid() && uusi < min_ ) uusi = min_;
    if( uusi.isValid() && max_.isValid() && uusi > max_ ) uusi = max_;
    if( uusi == kuukausi_ )
        return;
    kuukausi_ = uusi;
    paivitaTeksti();
    emit kuukausiVaihtui(kuukausi_);
}

void KuukausiValitsin::asetaVali(const QDate& min, const QDate& max)
{
    min_ = alku(min);
    max_ = alku(max);
    if( kuukausi_.isValid() )
        asetaKuukausi(kuukausi_);
}

void KuukausiValitsin::paivitaTeksti()
{
    // Esim. "2026年4月" / "huhtikuu 2026"
    if( !kuukausi_.isValid() )
        setText(QStringLiteral("-"));
    else if( Kielet::instanssi()->uiKieli() == QStringLiteral("zh") )
        setText(QStringLiteral("%1年%2月").arg(kuukausi_.year()).arg(kuukausi_.month()));
    else
        setText(uiLocale().standaloneMonthName(kuukausi_.month()) + QStringLiteral(" ") + QString::number(kuukausi_.year()));
}

void KuukausiValitsin::paivitaRuudukko()
{
    vuosiLabel_->setText(QString::number(naytettavaVuosi_));
    const QLocale locale = uiLocale();
    const bool kiina = Kielet::instanssi()->uiKieli() == QStringLiteral("zh");
    for( int kk = 1; kk <= 12; ++kk ) {
        QPushButton* nappi = qobject_cast<QPushButton*>(ruudukko_->itemAtPosition((kk - 1) / 4, (kk - 1) % 4)->widget());
        const QDate pvm(naytettavaVuosi_, kk, 1);
        nappi->setText(kiina ? QStringLiteral("%1月").arg(kk) : locale.standaloneMonthName(kk, QLocale::ShortFormat));
        nappi->setEnabled((!min_.isValid() || pvm >= min_) && (!max_.isValid() || pvm <= max_));
        nappi->setChecked(pvm == kuukausi_);
    }
}

void KuukausiValitsin::changeEvent(QEvent* e)
{
    QToolButton::changeEvent(e);
    if( e->type() == QEvent::LanguageChange )
        paivitaTeksti();
}
