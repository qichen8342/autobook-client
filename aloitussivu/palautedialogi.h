/*
   Copyright (C) 2026 AutoBook Oy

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
#ifndef PALAUTEDIALOGI_H
#define PALAUTEDIALOGI_H

#include <QDialog>
#include <QStringList>

class QPlainTextEdit;
class QListWidget;
class QPushButton;
class QLabel;

/**
 * @brief Asiakkaan vapaamuotoisen palautteen lähetysdialogi.
 *
 * Avataan piilotetusta "Tietoja"-napista (ks. AloitusSivu), joka on
 * uudelleenkäytetty palautenapiksi käyttäjän pyynnöstä. Kuvauskenttä
 * mainitsee nimenomaisesti tiliöinnin automaattisen tilinvalinnan yhtenä
 * esimerkkiongelmana, koska se oli tämän ominaisuuden alkuperäinen aihe.
 *
 * Lähettää POST /palaute: kuvaus + liitteet (base64) + taustalle kerätyt
 * tunnistetiedot (pilven id, yrityksen nimi, yhteyssähköposti, puhelin) --
 * asiakas ei täytä näitä itse. Taustajärjestelmä kääntää kuvauksen
 * (mille tahansa raportointikielelle kirjoitetun) kiinaksi ja lähettää
 * info@autobook.fi (palvelin lähettää, vastaanottaja määritetään palvelimella)-osoitteeseen.
 *
 * Kuvauskentässä Ctrl+V liittää leikepöydän kuvan (esim. näyttökuva) suoraan
 * liitteeksi tekstin sekaan liittämisen sijaan -- yleinen tapa raportoida
 * ongelma on ottaa kuvakaappaus ja liittää se suoraan, ilman että sitä
 * tarvitsee ensin tallentaa levylle "Lisää liite" -nappia varten.
 */
class PalauteDialogi : public QDialog
{
    Q_OBJECT
public:
    explicit PalauteDialogi(QWidget *parent = nullptr);

protected:
    bool eventFilter(QObject* kohde, QEvent* tapahtuma) override;

private slots:
    void lisaaLiite();
    void poistaValitutLiitteet();
    void laheta();

private:
    void paivitaLahetaNappi();
    void lisaaLeikepoydanKuva();

    QLabel* ohjeLabel_;
    QPlainTextEdit* kuvausEdit_;
    QListWidget* liiteLista_;
    QPushButton* lisaaLiiteNappi_;
    QPushButton* poistaLiiteNappi_;
    QPushButton* lahetaNappi_;
    QPushButton* peruNappi_;

    QStringList liitePolut_;
    int liitetynKuvanJuokseva_ = 0;
};

#endif // PALAUTEDIALOGI_H
