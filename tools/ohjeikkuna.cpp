/*
   Copyright (C) 2026 AutoBook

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
#include "ohjeikkuna.h"
#include "tools/webzoomlukko.h"

#include "db/kirjanpito.h"
#include "kieli/kielet.h"

#include <QApplication>
#include <QDesktopServices>
#include <QEvent>
#include <QFormLayout>
#include <QToolButton>
#include <functional>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QWebEngineView>
#include <QWebEngineHistory>
#include <QHBoxLayout>

void OhjeIkkuna::nayta(const QString &sivu, QWidget *parent)
{
    const QUrl url = osoite(sivu);
    if( qApp->property("noweb").toBool()) {
        QDesktopServices::openUrl(url);
        return;
    }
    OhjeIkkuna* ikkuna = new OhjeIkkuna(url, parent);
    ikkuna->show();
    ikkuna->raise();
    ikkuna->activateWindow();
}

QUrl OhjeIkkuna::osoite(const QString &sivu)
{
    QString pohja = Kirjanpito::ohjeOsoite();
    if( !pohja.endsWith('/'))
        pohja.append('/');
    QUrl url( pohja + sivu );
    QUrlQuery kysely(url);
    // Sivu näytetään käyttöliittymän kielellä ja ilman sivuston valikoita
    kysely.addQueryItem(QStringLiteral("lang"), Kielet::instanssi()->uiKieli());
    kysely.addQueryItem(QStringLiteral("embed"), QStringLiteral("1"));
    url.setQuery(kysely);
    return url;
}

namespace {

// Pitää ?-painikkeen näkyvyyden samana kuin kentän
class NakyvyysSeuraaja : public QObject
{
public:
    NakyvyysSeuraaja(QWidget* kentta, QWidget* nappi) : QObject(nappi), nappi_(nappi) {
        kentta->installEventFilter(this);
    }
    bool eventFilter(QObject* kohde, QEvent* tapahtuma) override {
        if( tapahtuma->type() == QEvent::Show || tapahtuma->type() == QEvent::Hide )
            nappi_->setVisible( static_cast<QWidget*>(kohde)->isVisibleTo(nappi_->parentWidget()) );
        return false;
    }
private:
    QWidget* nappi_;
};

}

QToolButton *OhjeIkkuna::lisaaOhjeNappi(QWidget *kentta, const QString &sivu)
{
    return lisaaOhjeNappi(kentta, [sivu] { return sivu; });
}

QToolButton *OhjeIkkuna::lisaaOhjeNappi(QWidget *kentta, std::function<QString()> sivu)
{
    QWidget* vanhempi = kentta->parentWidget();
    QLayout* leiska = vanhempi ? vanhempi->layout() : nullptr;
    if( !leiska )
        return nullptr;

    // Kentän perässä tilaa on vähän: pieni "?" ja ohjeteksti työkaluvihjeenä
    QToolButton* nappi = new QToolButton(vanhempi);
    nappi->setText(QStringLiteral("?"));
    nappi->setToolTip(tr("Ohje"));
    nappi->setToolButtonStyle(Qt::ToolButtonTextOnly);
    // Painike vie vain oman vähimmäisleveytensä: rivin kokonaispituus ei muutu,
    // vaan kenttä kapenee painikkeen verran
    nappi->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect( nappi, &QToolButton::clicked, nappi, [sivu, nappi] { nayta(sivu(), nappi->window()); });

    // Etsitään kentän paikka (myös sisäkkäisistä asetteluista)
    std::function<bool(QLayout*)> sijoita = [&](QLayout* l) -> bool {
        if( QFormLayout* form = qobject_cast<QFormLayout*>(l)) {
            int rivi = -1;
            QFormLayout::ItemRole rooli;
            form->getWidgetPosition(kentta, &rivi, &rooli);
            if( rivi >= 0 && rooli == QFormLayout::FieldRole) {
                form->removeWidget(kentta);
                QHBoxLayout* rivileiska = new QHBoxLayout;
                rivileiska->setContentsMargins(0,0,0,0);
                rivileiska->addWidget(kentta, 1);
                rivileiska->addWidget(nappi);
                form->setLayout(rivi, QFormLayout::FieldRole, rivileiska);
                return true;
            }
        } else if( QBoxLayout* box = qobject_cast<QBoxLayout*>(l)) {
            const int indeksi = box->indexOf(kentta);
            if( indeksi >= 0 ) {
                // Kenttä ja painike omaan alilaatikkoonsa kentän venytyskertoimella,
                // jolloin muiden rivin osien leveys pysyy ennallaan
                const int venytys = box->stretch(indeksi);
                QHBoxLayout* pari = new QHBoxLayout;
                pari->setContentsMargins(0,0,0,0);
                box->removeWidget(kentta);
                pari->addWidget(kentta, 1);
                pari->addWidget(nappi);
                box->insertLayout(indeksi, pari, venytys);
                return true;
            }
        }
        for(int i = 0; i < l->count(); i++)
            if( QLayout* ali = l->itemAt(i)->layout())
                if( sijoita(ali))
                    return true;
        return false;
    };

    if( !sijoita(leiska)) {
        delete nappi;
        return nullptr;
    }
    new NakyvyysSeuraaja(kentta, nappi);
    nappi->setVisible( !kentta->isHidden() );
    return nappi;
}

OhjeIkkuna::OhjeIkkuna(const QUrl &url, QWidget *parent)
    : QDialog(parent)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Ohje"));
    resize(640, 560);

    QWebEngineView* view = new QWebEngineView(this);
    lukitseZoom(view);
    connect( view, &QWebEngineView::titleChanged, this, &QDialog::setWindowTitle);

    // Ohjesivut linkittävät toisiinsa: takaisin ja eteenpäin kuten selaimessa
    QToolButton* takaisin = new QToolButton(this);
    takaisin->setIcon(QIcon(":/pic/lucide/arrow-left.svg"));
    takaisin->setToolTip(tr("Takaisin"));
    takaisin->setAutoRaise(true);
    QToolButton* eteen = new QToolButton(this);
    eteen->setIcon(QIcon(":/pic/lucide/arrow-right.svg"));
    eteen->setToolTip(tr("Eteenpäin"));
    eteen->setAutoRaise(true);
    connect( takaisin, &QToolButton::clicked, view, &QWebEngineView::back);
    connect( eteen, &QToolButton::clicked, view, &QWebEngineView::forward);

    auto paivitaNapit = [view, takaisin, eteen] {
        takaisin->setEnabled( view->history()->canGoBack() );
        eteen->setEnabled( view->history()->canGoForward() );
    };
    connect( view, &QWebEngineView::urlChanged, this, paivitaNapit);
    connect( view, &QWebEngineView::loadFinished, this, paivitaNapit);
    paivitaNapit();

    QHBoxLayout* palkki = new QHBoxLayout;
    palkki->setContentsMargins(4,4,4,0);
    palkki->addWidget(takaisin);
    palkki->addWidget(eteen);
    palkki->addStretch();

    QVBoxLayout* leiska = new QVBoxLayout(this);
    leiska->setContentsMargins(0,0,0,0);
    leiska->setSpacing(0);
    leiska->addLayout(palkki);
    leiska->addWidget(view);

    view->load(url);
}
