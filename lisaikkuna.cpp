/*
   Copyright (C) 2018 Arto Hyvättinen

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

#include "lisaikkuna.h"

#include "kirjaus/kirjaussivu.h"
#include "kirjaus/kirjauswg.h"
#include "selaus/selauswg.h"

#include "db/kirjanpito.h"

#include <QShortcut>
#include <QSettings>
#include <QScreen>
#include <QGuiApplication>

LisaIkkuna::LisaIkkuna(QWidget *parent) : QMainWindow(parent)
{
    setAttribute(Qt::WA_DeleteOnClose);
    connect( kp(), SIGNAL(tietokantaVaihtui()), this, SLOT(close()));

    // Tallennettu koko voi olla kutistunut käyttökelvottomaksi (tai puuttua):
    // silloin avataan järkevän kokoisena näytön keskelle
    const bool palautettu = restoreGeometry(  kp()->settings()->value("LisaIkkuna").toByteArray() );
    if( !palautettu || width() < 800 || height() < 500 ) {
        if( QScreen* naytto = QGuiApplication::primaryScreen() ) {
            const QRect alue = naytto->availableGeometry();
            resize( alue.width() * 3 / 4, alue.height() * 3 / 4 );
            move( alue.center() - rect().center() );
        }
    }

    new QShortcut( QKeySequence(Qt::Key_F1), this, SLOT(ohje()));
}

LisaIkkuna::~LisaIkkuna()
{
    kp()->settings()->setValue("LisaIkkuna", saveGeometry());
}

KirjausSivu* LisaIkkuna::kirjaa(int tositeId, int tyyppi, QList<int> selauslista, KirjausSivu::Takaisinpaluu paluu)
{
    KirjausSivu *sivu = new KirjausSivu(nullptr);
    setCentralWidget( sivu );
    show();
    sivu->kirjausWg()->nollaaTietokannanvaihtuessa();
    sivu->siirrySivulle();    
    sivu->naytaTosite(tositeId, tyyppi, selauslista, paluu);

    connect( sivu, &KirjausSivu::palaaEdelliselleSivulle, this, &KirjausSivu::close);

    ohjesivu = sivu->ohjeSivunNimi();

    setWindowTitle(tr("%1 - Kirjaus").arg(kp()->asetukset()->nimi()));

    return sivu;
}

void LisaIkkuna::selaa()
{
    SelausWg *sivu = new SelausWg();
    sivu->alusta();
    setCentralWidget(sivu);
    sivu->siirrySivulle();
    show();

    ohjesivu = sivu->ohjeSivunNimi();
    connect( sivu, &SelausWg::tositeValittu, this, &LisaIkkuna::naytaTosite);

    setWindowTitle(tr("%1 - Selaus").arg(kp()->asetukset()->nimi()));
    new QShortcut( QKeySequence(Qt::Key_Escape), this, SLOT(close()));
}

KirjausSivu* LisaIkkuna::naytaTosite(int tositeId, QList<int> selausLista, KirjausSivu::Takaisinpaluu paluu)
{
    LisaIkkuna *uusi = new LisaIkkuna;
    return uusi->kirjaa(tositeId, -1, selausLista, paluu);
}

void LisaIkkuna::ohje()
{
    kp()->ohje( ohjesivu );
}
