/*
   Copyright (C) 2019 Arto Hyvättinen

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
#ifndef TERVETULODIALOGI_H
#define TERVETULODIALOGI_H

#include <QDialog>
#include <QStringList>
#include <QPointer>
#include <QPixmap>
#include <QElapsedTimer>

#include "pilvi/pilvikayttaja.h"

namespace Ui {
    class TervetuloDlg;
}

class LoginService;
class QLabel;
class QResizeEvent;
class QTimer;

class TervetuloDialogi : public QDialog
{
    Q_OBJECT
public:
    TervetuloDialogi();
    void accept() override;

    /**
     * @brief Onko käyttäjä kirjautunut sisään tässä dialogissa.
     *
     * Palauttaa false, jos dialogi suljettiin "Käytä ilman kirjautumista"
     * -napilla (paikallinen käyttö).
     */
    bool kirjautui() const { return kirjautui_; }

    // Cloud book id to open once the main window exists, if login succeeded
    // and there was a book to auto-open. 0 if none. See main.cpp: this
    // dialog runs before KitupiikkiIkkuna is constructed, so opening the
    // book here (with everything it cascades into) is deferred until the
    // main window is safely up, matching upstream's ordering.
    int pendingCloudId() const;

protected:
    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

    void rakennaKielivalinta();
    void paivitaKieliTekstit();
    void kieliVaihtui();
    void paivitaVersio();
    QString valittuKieli() const;
    void lataaTaustakuvat();
    void naytaTaustakuva(int index);
    void vaihdaSeuraavaTaustakuva();
    void ristihaivytaTaustakuva(int index);
    QPixmap skaalaaTaustakuva(const QString& polku) const;

    void linuxKaynnistysValikkoon();

    // Google-kirjautuminen lukitaan 13 sekunnin ajaksi dialogin avautumisesta:
    // edistymispalkki täyttyy 80 %:iin 10 sekunnissa ja 100 %:iin 13 sekunnissa,
    // minkä jälkeen googleButton vapautuu klikattavaksi.
    void startLoginCountdown();
    void tickLoginCountdown();

private:
    Ui::TervetuloDlg *ui;
    LoginService* login_ = nullptr;
    bool kirjautui_ = false;
    bool autoLoginYritetty_ = false;
    QStringList taustakuvat_;
    int nykyinenTaustakuva_ = -1;

    QTimer* progressTimer_ = nullptr;
    QElapsedTimer progressElapsed_;
    bool progressDone_ = false;

    // Overlay label used only for the cross-fade between two cover images:
    // it briefly holds the *incoming* picture on top of the dialog's own
    // border-image background and animates its opacity 0 -> 1, after which
    // naytaTaustakuva() swaps the real background and the overlay hides
    // again. Parented to the dialog, kept behind every input widget.
    QPointer<QLabel> taustaHaivytys_;
    bool haivytysKaynnissa_ = false;

    // Pysyvä taustakuvakerros. Käytetään QLabelia border-image-tyyliohjeen
    // sijaan, koska väritetty (skaalaaTaustakuva()) kuva pitää voida asettaa
    // valmiiksi renderöitynä pikselikarttana eikä pelkkänä tiedostopolkuna.
    QPointer<QLabel> taustaPohja_;

};

#endif // TERVETULODIALOGI_H
