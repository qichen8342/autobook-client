/*
   Copyright (C) 2017 Arto Hyvattinen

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

#include <QListWidget>
#include <QStackedWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QPushButton>
#include <QMessageBox>
#include <QPointer>
#include <QTimer>

#include "db/yhteysmodel.h"
#include "pilvi/pilvimodel.h"
#include "maarityssivu.h"
#include "debugtrace.h"
#include "testing/integrationtesthooks.h"

#include "ulkoasumaaritys.h"
#include "perusvalinnat.h"
#include "liitemaaritys.h"
#include "tilinavaus/tilinavaus.h"
#include "tilikarttamuokkaus.h"
#include "kohdennusmuokkaus.h"
#include "raportinmuokkaus/raportinmuokkaus.h"
#include "liitetietokaavamuokkaus.h"
#include "emailmaaritys.h"
#include "inboxmaaritys.h"
#include "tilikarttapaivitys.h"
#include "maksutapasivu.h"
#include "tositesarjamaaritys.h"
#include "kayttooikeudet/kayttooikeussivu.h"
#include "verkkolasku/verkkolaskumaaritys.h"
#include "../kierto/kiertomaaritys.h"
#include "palkkatilimaaritys.h"
#include "laskumaaritys.h"
#include "laskutekstit/laskutekstimaaritys.h"
#include "toiminimimaaritys.h"
#include "bannermaaritys.h"
#include "minamaaritys.h"
#include "veromaaritys.h"
#include "extra/lisapalvelutmaaritys.h"

#include "db/kirjanpito.h"
#include "kieli/kielet.h"

#include "ui_oletustilimaaritys.h"

#include <QDebug>
#include <QFontMetrics>
#include <QSizePolicy>
#include <QStringList>

namespace {

QString financialStatementTemplateText()
{
    const QString language = Kielet::instanssi() ? Kielet::instanssi()->uiKieli() : QStringLiteral("fi");
    if( language == QStringLiteral("sv") ) return QStringLiteral("Bokslutsmall");
    if( language == QStringLiteral("en") ) return QStringLiteral("Financial Statement Template");
    if( language == QStringLiteral("zh") ) return QStringLiteral("\u8d22\u52a1\u62a5\u8868\u6a21\u677f");
    if( language == QStringLiteral("ru") ) return QStringLiteral("\u0428\u0430\u0431\u043b\u043e\u043d \u0444\u0438\u043d\u0430\u043d\u0441\u043e\u0432\u043e\u0439 \u043e\u0442\u0447\u0435\u0442\u043d\u043e\u0441\u0442\u0438");
    if( language == QStringLiteral("et") ) return QStringLiteral("Finantsaruande mall");
    if( language == QStringLiteral("tr") ) return QStringLiteral("Finansal tablo \u015fablonu");
    if( language == QStringLiteral("fa") ) return QStringLiteral("\u0627\u0644\u06af\u0648\u06cc \u0635\u0648\u0631\u062a\u200c\u0647\u0627\u06cc \u0645\u0627\u0644\u06cc");
    if( language == QStringLiteral("th") ) return QStringLiteral("\u0e23\u0e39\u0e1b\u0e41\u0e1a\u0e1a\u0e07\u0e1a\u0e01\u0e32\u0e23\u0e40\u0e07\u0e34\u0e19");
    if( language == QStringLiteral("vi") ) return QStringLiteral("Mẫu báo cáo tài chính");
    if( language == QStringLiteral("uk") ) return QStringLiteral("Шаблон фінансової звітності");
    return QStringLiteral("Tilinp\u00e4\u00e4t\u00f6ksen malli");
}

constexpr int kSettingsLabelMaxWidth = 114;

// Splits off one line at a time instead of a single split, so labels that
// need three or more lines (long English/Russian/Thai strings) wrap fully
// instead of leaving a still-too-wide second line that bleeds into the
// neighbouring grid column.
QString wrappedSettingsLabel(const QString& text, const QFont& font)
{
    const QFontMetrics metrics(font);
    QStringList lines;
    QString remaining = text;
    while( metrics.horizontalAdvance(remaining) > kSettingsLabelMaxWidth ) {
        int lastSpace = -1;
        int splitAt = remaining.size();
        for( int index = 1; index < remaining.size(); ++index ) {
            if( remaining.at(index).isSpace() )
                lastSpace = index;
            if( metrics.horizontalAdvance(remaining.left(index + 1)) > kSettingsLabelMaxWidth ) {
                splitAt = lastSpace > 0 ? lastSpace : index;
                break;
            }
        }
        lines << remaining.left(splitAt).trimmed();
        remaining = remaining.mid(splitAt).trimmed();
        if( remaining.isEmpty() )
            break;
    }
    if( !remaining.isEmpty() )
        lines << remaining;
    return lines.join(QLatin1Char('\n'));
}

int wrappedSettingsLabelLineCount(const QString& wrappedText)
{
    return wrappedText.count(QLatin1Char('\n')) + 1;
}

void wrapSettingsLabels(QListWidget* list, bool refreshRawText = false)
{
    // Ei UserRole + 1: se on sivun nimi (SIVUNNIMI), jolla ktp:/maaritys/<nimi>
    // -linkit etsivät sivun -- sen ylikirjoitus rikkoi kaikki suorat linkit
    constexpr int rawTextRole = Qt::UserRole + 3;
    int maxLines = 1;
    for( int row = 0; row < list->count(); ++row ) {
        QListWidgetItem* menuItem = list->item(row);
        const QString rawText = refreshRawText || menuItem->data(rawTextRole).toString().isEmpty()
                ? menuItem->text() : menuItem->data(rawTextRole).toString();
        menuItem->setData(rawTextRole, rawText);
        const QString wrapped = wrappedSettingsLabel(rawText, list->font());
        menuItem->setText(wrapped);
        maxLines = qMax(maxLines, wrappedSettingsLabelLineCount(wrapped));
    }

    // Grid height must fit the icon plus every wrapped line, or long labels
    // (3+ lines in English/Russian/Thai) visually overflow into the row below.
    const QFontMetrics metrics(list->font());
    const int textHeight = maxLines * metrics.lineSpacing();
    const int gridHeight = list->iconSize().height() + textHeight + 12;
    list->setGridSize(QSize(list->gridSize().width(), gridHeight));
    list->setStyleSheet(QStringLiteral("QListWidget::item { min-height: %1px; }").arg(gridHeight - 2));
}

}

MaaritysSivu::MaaritysSivu() :
    KitupiikkiSivu(nullptr), nykyinen(nullptr), nykyItem(nullptr)
{
    lista = new QListWidget;
    // The navigation must scroll inside its own viewport.  Its item count must
    // never increase the minimum height of the whole settings page.
    lista->setMinimumHeight(0);
    lista->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    lista->setViewMode(QListView::IconMode);
    lista->setFlow(QListView::LeftToRight);
    lista->setWrapping(true);
    lista->setResizeMode(QListView::Adjust);
    lista->setMovement(QListView::Static);
    lista->setWordWrap(true);
    lista->setTextElideMode(Qt::ElideNone);
    lista->setGridSize(QSize(120, 46));
    lista->setIconSize(QSize(18, 18));
    QFont listFont = lista->font();
    listFont.setPointSizeF(qMax(8.0, listFont.pointSizeF() * 0.9));
    lista->setFont(listFont);

    lisaaSivu(tr("Minä"), MINA, "mina", QIcon(":/pic/settings/mina.svg"));
    lisaaSivu(tr("Käyttöliittymä"), ULKOASU, "kayttoliittyma", QIcon(":/pic/settings/kayttoliittyma.svg"));
    lisaaSivu(tr("Perusvalinnat"), PERUSVALINNAT, "perusvalinnat", QIcon(":/pic/settings/perusvalinnat.svg"), "perus");
    lisaaSivu(tr("Yhteystiedot ja toiminimet"), YHTEYSTIEDOT, "yhteystiedot", QIcon(":/pic/settings/yhteystiedot.svg"), "yhteys");
    lisaaSivu(tr("Liitteiden käsittely"), LIITTEET, "liitteet", QIcon(":/pic/settings/liitteet.svg"), "liitteet");
    lisaaSivu(tr("Käyttöoikeudet"), KAYTTOOIKEUDET, "kayttooikeudet", QIcon(":/pic/settings/kayttooikeudet.svg"), "oikeudet");
    lisaaSivu(tr("Tililuettelo"), TILIKARTTA, "tililuettelo", QIcon(":/pic/settings/tililuettelo.svg"), "tilit");
    lisaaSivu(tr("Kohdennukset"), KOHDENNUS, "kohdennukset", QIcon(":/pic/settings/kohdennukset.svg"), "kohdennukset");
    lisaaSivu(tr("Tilinavaus"), TILINAVAUS, "tilinavaus", QIcon(":/pic/settings/tilinavaus.svg"), "tilinavaus");
    lisaaSivu(tr("Laskutus"), LASKUTUS, "laskutus", QIcon(":/pic/settings/laskutus.svg"));
    lisaaSivu(tr("Laskujen tekstit"), LASKUTEKSTIT, "laskutekstit", QIcon(":/pic/settings/laskutekstit.svg"), "laskutekstit");
    lisaaSivu(tr("Laskujen bannerit"), BANNERIT, "bannerit", QIcon(":/pic/settings/bannerit.svg"), "bannerit");
    lisaaSivu(tr("Oletustilit"), OLETUSTILIT, "oletustilit", QIcon(":/pic/settings/oletustilit.svg"));
    lisaaSivu(tr("Maksutavat"), MAKSUTAVAT, "maksutavat", QIcon(":/pic/settings/maksutavat.svg"), "maksutavat");
    lisaaSivu(tr("Tositesarjat"), TOSITESARJAT, "tositesarjat", QIcon(":/pic/settings/tositesarjat.svg"), "tositesarjat");
    lisaaSivu(tr("Sähköpostin lähetys"), SAHKOPOSTI, "sahkoposti", QIcon(":/pic/settings/sahkoposti.svg"));
    // "Laskujen kierto" (KIERTO) and "Kirjattavien kansio" (INBOX) hidden
    // from the settings menu at the user's request -- same pattern as
    // LIITETIETOKAAVA below, just never calling lisaaSivu() for them.
    lisaaSivu(tr("Verkkolasku"), VERKKOLASKU, "verkkolaskut", QIcon(":/pic/settings/verkkolasku.svg"), "verkkolasku");
    lisaaSivu(tr("Verot"), VERO, "veronmaksu", QIcon(":/pic/settings/vero.svg"), "vero");
    lisaaSivu(tr("Palkkakirjaustilit"), PALKKAKIRJAUS, "palkkatilit", QIcon(":/pic/settings/palkkatilit.svg"));
    lisaaSivu(tr("Raportit"), RAPORTIT, "raportit", QIcon(":/pic/settings/raportit.svg"));
    // "Tilinpäätöksen malli" (LIITETIETOKAAVA) piilotettu asetusvalikosta --
    // raakaa markdown-pohjaista raporttimallin muokkausta ei haluta näyttää
    // loppukäyttäjälle, riski rikkoa raportin tulostus vahingossa.
    lisaaSivu(tr("Tilikartan päivitys"), PAIVITYS, "paivitys", QIcon(":/pic/settings/paivitys.svg"), "paivita");
    lisaaSivu(tr("Lisäpalvelut"), LISAPALVELUT, "lisapalvelut", QIcon(":/pic/settings/lisapalvelut.svg"), "ekstrat");

    if( auto* sivu = item(LIITETIETOKAAVA) )
        sivu->setText(financialStatementTemplateText());
    wrapSettingsLabels(lista, true);

    connect(lista, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) { this->valitseSivu(item); });

    QHBoxLayout *leiska = new QHBoxLayout;
    leiska->addWidget(lista, 0);
    lista->setSizePolicy(QSizePolicy(QSizePolicy::Fixed, QSizePolicy::Ignored));

    sivuleiska = new QVBoxLayout;
    leiska->addLayout(sivuleiska, 1);

    // Individual settings forms have different minimum widths.  Keep them
    // reachable on smaller windows instead of allowing the parent layout to
    // clip the form beyond the right edge.
    sisaltoSkrolli = new QScrollArea;
    sisaltoSkrolli->setWidgetResizable(true);
    sisaltoSkrolli->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sisaltoSkrolli->setFrameShape(QFrame::NoFrame);
    sivuleiska->addWidget(sisaltoSkrolli, 1);

    perunappi = new QPushButton(QIcon(":/pic/lucide/x.svg"), tr("Peru"));
    tallennanappi = new QPushButton(QIcon(":/pic/lucide/check-green.svg"), tr("Tallenna"));
    tallennanappi->setShortcut(QKeySequence(QKeySequence::Save));

    toimintoAlue = new QWidget;
    QHBoxLayout *nappiLeiska = new QHBoxLayout(toimintoAlue);
    nappiLeiska->addStretch();
    nappiLeiska->addWidget(tallennanappi);
    nappiLeiska->addWidget(perunappi);

    sivuleiska->addWidget(toimintoAlue);

    setLayout(leiska);
    setMinimumHeight(0);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);

    connect(perunappi, SIGNAL(clicked(bool)), this, SLOT(peru()));
    connect(tallennanappi, SIGNAL(clicked(bool)), this, SLOT(tallenna()));
    connect(kp(), SIGNAL(tilikausiPaatetty()), this, SLOT(paivitaNakyvat()));
    connect(kp(), &Kirjanpito::perusAsetusMuuttui, this, &MaaritysSivu::paivitaNakyvat);
}

void MaaritysSivu::changeEvent(QEvent *event)
{
    KitupiikkiSivu::changeEvent(event);
    if( event->type() == QEvent::LanguageChange ) {
        paivitaTekstit();
        if( nykyinen ) {
            nykyinen->nollaa();
            tallennanappi->setEnabled(nykyinen->onkoMuokattu());
        }
    }
}

void MaaritysSivu::siirrySivulle()
{
    debugTrace("MaaritysSivu siirrySivulle");
    paivitaNakyvat();

    if( lista->currentItem() && !lista->currentItem()->isHidden() )
        valitseSivu(lista->currentItem());
    else
        valitseSivu(lista->item(0)->isHidden() ? lista->item(1) : lista->item(0));
}

bool MaaritysSivu::poistuSivulta(int)
{
    if( nykyinen && nykyinen->onkoMuokattu()) {
        if( QMessageBox::question(this, tr("AutoBook"), tr("Asetuksia on muutettu. Poistutko sivulta tallentamatta tekemiäsi muutoksia?")) != QMessageBox::Yes) {
            nykyItem->setSelected(true);
            lista->setCurrentItem(nykyItem);
            return false;
        }
    }

    if( nykyinen ) {
        nykyinen->deleteLater();
        nykyinen = nullptr;
    }

    return true;
}

QString MaaritysSivu::ohjeSivunNimi()
{
    if( nykyItem )
        return nykyItem->data(OHJEOSOITE).toString();
    return QString();
}

void MaaritysSivu::peru()
{
    if( nykyinen ) {
        if( nykyinen->onkoMuokattu()) {
            if( QMessageBox::question(this, tr("AutoBook"), tr("Asetuksia on muutettu. Poistutko sivulta tallentamatta tekemiäsi muutoksia?")) != QMessageBox::Yes)
                return;
        }

        nykyinen->nollaa();
        tallennanappi->setEnabled(nykyinen->onkoMuokattu());
    }
}

void MaaritysSivu::tallenna()
{
    if( nykyinen )
        nykyinen->tallenna();
    if( nykyinen )
        tallennanappi->setEnabled(nykyinen->onkoMuokattu());
    paivitaNakyvat();
}

void MaaritysSivu::valitseSivu(QListWidgetItem *item)
{
    if( !item )
        return;
    debugTrace(QString("MaaritysSivu valitseSivu sivu=%1 nimi=%2").arg(item->data(Qt::UserRole).toInt()).arg(item->data(Qt::UserRole+1).toString()));

    const bool skipUnsavedPromptForTests =
            IntegrationTestHooks::mode() &&
            (IntegrationTestHooks::settingsSweepRequested() ||
             !IntegrationTestHooks::settingsLanguageStressPath().trimmed().isEmpty());

    if( nykyinen ) {
        if( !skipUnsavedPromptForTests && nykyinen->onkoMuokattu() ) {
            if( QMessageBox::question(this, tr("AutoBook"), tr("Asetuksia on muutettu. Poistutko sivulta tallentamatta tekemiäsi muutoksia?")) != QMessageBox::Yes) {
                lista->selectionModel()->select(lista->model()->index(nykyItem->data(Qt::UserRole).toInt(), 0), QItemSelectionModel::SelectCurrent);
                return;
            }
        }

        sisaltoSkrolli->takeWidget();
        // deleteLater(), ei delete(): edellisen sivun purkaminen (kymmeniä
        // TiliCombo-kenttiä pahimmillaan) ei enää viivytä uuden sivun
        // rakentamisen alkamista -- purku tapahtuu myöhemmin taustalla.
        nykyinen->deleteLater();
        nykyinen = nullptr;
    }

    const int sivu = item->data(Qt::UserRole).toInt();

    if( sivu == MINA )
        nykyinen = new MinaMaaritys;
    else if( sivu == ULKOASU )
        nykyinen = new UlkoasuMaaritys;
    else if( sivu == PERUSVALINNAT )
        nykyinen = new Perusvalinnat;
    else if( sivu == YHTEYSTIEDOT )
        nykyinen = new ToiminimiMaaritys;
    else if( sivu == LIITTEET )
        nykyinen = new LiiteMaaritys;
    else if( sivu == TILINAVAUS )
        nykyinen = new Tilinavaus;
    else if( sivu == TILIKARTTA )
        nykyinen = new TilikarttaMuokkaus;
    else if( sivu == KOHDENNUS )
        nykyinen = new KohdennusMuokkaus;
    else if( sivu == RAPORTIT )
        nykyinen = new RaportinMuokkaus;
    else if( sivu == LIITETIETOKAAVA )
        nykyinen = new LiitetietokaavaMuokkaus;
    else if( sivu == LASKUTUS )
        nykyinen = new LaskuMaaritys;
    else if( sivu == LASKUTEKSTIT )
        nykyinen = new LaskuTekstiMaaritys;
    else if( sivu == BANNERIT )
        nykyinen = new BannerMaaritys;
    else if( sivu == OLETUSTILIT ) {
        nykyinen = new TallentavaMaaritysWidget;
        Ui::OletusTiliMaaritys *ui = new Ui::OletusTiliMaaritys;
        ui->setupUi(nykyinen);
    } else if( sivu == VERO )
        nykyinen = new VeroMaaritys;
    else if( sivu == MAKSUTAVAT )
        nykyinen = new MaksutapaSivu;
    else if( sivu == TOSITESARJAT )
        nykyinen = new TositesarjaMaaritys;
    else if( sivu == SAHKOPOSTI )
        nykyinen = new EmailMaaritys;
    else if( sivu == INBOX )
        nykyinen = new InboxMaaritys;
    else if( sivu == VERKKOLASKU )
        nykyinen = new VerkkolaskuMaaritys;
    else if( sivu == PAIVITYS )
        nykyinen = new TilikarttaPaivitys;
    else if( sivu == KAYTTOOIKEUDET )
        nykyinen = new KayttoOikeusSivu;
    else if( sivu == KIERTO )
        nykyinen = new KiertoMaaritys;
    else if( sivu == PALKKAKIRJAUS )
        nykyinen = new PalkkatiliMaaritys;
    else if( sivu == LISAPALVELUT )
        nykyinen = new LisaPalvelutMaaritys;
    else
        nykyinen = new Perusvalinnat;

    // The settings shell owns the available width.  Let each form's layout
    // reflow into that width; only vertical overflow is part of the UX.
    nykyinen->setMinimumWidth(0);
    nykyinen->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    sisaltoSkrolli->setWidget(nykyinen);
    // Force an immediate layout pass so the new form reflows to the shell's
    // width before nollaa() runs, without qApp->processEvents(): that used
    // to drain the whole event queue (pending network replies, deleteLater
    // cleanups) synchronously mid-switch, causing a visible hitch when the
    // user changed pages quickly.
    if( QLayout* asettelu = nykyinen->layout() )
        asettelu->activate();

    item->setSelected(true);
    // Myös nykyinen rivi: siirrySivulle() avaa currentItem()-sivun, ja
    // ktp:/maaritys/<sivu>-linkissä se ajetaan vasta tämän jälkeen -- muuten
    // valinta näkyisi tällä sivulla mutta sisältö palaisi ensimmäiseen sivuun
    lista->setCurrentItem(item);
    nykyItem = item;

    // Sivu ehtii ehtii näkyä heti tyhjänä/vajaana -- itse täyttö (nollaa(),
    // joka sivuilla joissa on paljon TiliCombo-kenttiä suodattaa jokaisen
    // combon koko tilikartan läpi, ja voi kestää havaittavan hetken) siirtyy
    // seuraavaan tapahtumasilmukan kierrokseen. Jos käyttäjä ehtii vaihtaa
    // sivua uudelleen ennen sitä, guard != nykyinen ja täyttö ohitetaan
    // kokonaan -- edellisen sivun kesken jäänyt työ ei enää tuhlaa aikaa.
    QPointer<MaaritysWidget> guard(nykyinen);
    QTimer::singleShot(0, this, [this, guard]() {
        if( !guard || guard != nykyinen )
            return;

        guard->nollaa();

        const bool naytaToiminnot = guard->naytetaankoTallennus();
        toimintoAlue->setVisible(naytaToiminnot);
        perunappi->setVisible(naytaToiminnot);
        tallennanappi->setVisible(naytaToiminnot);
        tallennanappi->setEnabled(guard->onkoMuokattu());

        connect(guard, SIGNAL(tallennaKaytossa(bool)), tallennanappi, SLOT(setEnabled(bool)));

        // Haetaan tuoreet asetukset palvelimelta: toisella koneella tehdyt
        // muutokset näkyvät ilman uudelleenkirjautumista, eikä tallennus
        // perustu vanhaan välimuistiin. Ladataan sivu uudelleen vain, jos
        // jokin muuttui eikä käyttäjä ole jo alkanut muokata.
        kp()->asetukset()->haePalvelimelta(guard, [this, guard](bool onnistui, bool muuttui) {
            if( !onnistui || !muuttui || !guard || guard != nykyinen || guard->onkoMuokattu() )
                return;
            guard->nollaa();
            tallennanappi->setEnabled(guard->onkoMuokattu());
        });
    });
}

void MaaritysSivu::valitseSivu(const QString& otsikko)
{
    debugTrace(QString("MaaritysSivu valitseSivu(nimi) %1 found=%2").arg(otsikko).arg(item(otsikko) != nullptr));
    valitseSivu(item(otsikko));
}

void MaaritysSivu::paivitaNakyvat()
{
    if( IntegrationTestHooks::mode() &&
            (IntegrationTestHooks::settingsSweepRequested() ||
             !IntegrationTestHooks::settingsLanguageStressPath().trimmed().isEmpty()) ) {
        for( int row = 0; row < lista->count(); ++row ) {
            if( auto* settingsItem = lista->item(row) )
                settingsItem->setHidden(false);
        }
        // Sähköpostiasetukset pysyvät piilossa myös testeissä
        item(SAHKOPOSTI)->setHidden(true);
        return;
    }

    const QList<int> perusvalinnoilla = QList<int>() << PERUSVALINNAT << YHTEYSTIEDOT << LIITTEET << KOHDENNUS
                                                     << LASKUTUS << LASKUTEKSTIT << BANNERIT << SAHKOPOSTI << VERKKOLASKU;
    const QList<int> taydetOikeudet = QList<int>() << TILIKARTTA << TILINAVAUS << OLETUSTILIT << KAYTTOOIKEUDET << MAKSUTAVAT
                                                   << TOSITESARJAT << VERO << PALKKAKIRJAUS << RAPORTIT << LISAPALVELUT << VERO << PAIVITYS;
    for( const auto& valinta : perusvalinnoilla )
        item(valinta)->setHidden(!kp()->yhteysModel() || !kp()->yhteysModel()->onkoOikeutta(YhteysModel::PERUSASETUKSET));
    for( const auto& valinta : taydetOikeudet )
        item(valinta)->setHidden(!kp()->yhteysModel() || !kp()->yhteysModel()->onkoOikeutta(YhteysModel::ASETUKSET));

    // Tilit ja tiliasetukset: asiakas näkee kohdat harmaana, vain
    // tilitoimiston kirjanpitäjä voi muuttaa niitä
    const bool tilitAuki = kp()->tilitHallittavissa();
    for( int valinta : QList<int>{TILIKARTTA, OLETUSTILIT, MAKSUTAVAT, VERO, PALKKAKIRJAUS} ) {
        QListWidgetItem* it = item(valinta);
        if( !it ) continue;
        it->setFlags( tilitAuki ? (it->flags() | Qt::ItemIsEnabled) : (it->flags() & ~Qt::ItemIsEnabled) );
        it->setToolTip( tilitAuki ? QString() : tr("Tilien asetukset hoitaa tilitoimisto"));
    }

    item(MINA)->setHidden(!kp()->pilvi()->kayttaja());
    item(TILINAVAUS)->setHidden(kp()->asetukset()->luku("Tilinavaus") == 0 || kp()->tilitpaatetty() > kp()->asetukset()->pvm("TilinavausPvm") ||
                                !kp()->yhteysModel() || !kp()->yhteysModel()->onkoOikeutta(YhteysModel::ASETUKSET) ||
                                !kp()->tilikaudet()->tilikausiPaivalle(kp()->asetukset()->pvm("TilinavausPvm")).alkaa().isValid());
    item(PAIVITYS)->setHidden(!TilikarttaPaivitys::onkoPaivitettavaa() || !kp()->yhteysModel() || !kp()->yhteysModel()->onkoOikeutta(YhteysModel::ASETUKSET));
    item(KAYTTOOIKEUDET)->setHidden(!kp()->yhteysModel() || !kp()->yhteysModel()->onkoOikeutta(YhteysModel::KAYTTOOIKEUDET));
    item(LIITTEET)->setHidden(false);
    // Sähköpostin lähetysasetukset (SMTP-palvelin, salasana jne.) piilotettu
    // käyttäjältä kokonaan -- yrityksen sähköposti konfiguroidaan jatkossa
    // vain web-puolen asetussivulla, ei kahdessa paikassa. Itse lähetyspolku
    // (laskutus/toimittaja/sahkopostitoimittaja.cpp) on ennallaan.
    item(SAHKOPOSTI)->setHidden(true);
    // Verkkolasku (Maventa) näkyy perusasetusoikeuksilla, ks. perusvalinnoilla

    item(LASKUTUS)->setHidden(!kp()->yhteysModel() || !kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN | YhteysModel::LASKU_LAHETTAMINEN));
    item(LASKUTEKSTIT)->setHidden(!kp()->yhteysModel() || !kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN | YhteysModel::LASKU_LAHETTAMINEN));
    item(BANNERIT)->setHidden(!kp()->yhteysModel() || !kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN | YhteysModel::LASKU_LAHETTAMINEN));

    PilviModel *pilvi = qobject_cast<PilviModel*>(kp()->yhteysModel());

    item(LISAPALVELUT)->setHidden(!pilvi || !kp()->pilvi()->pilvi().aktiivinen()
                                  || pilvi->onkoOikeutta(YhteysModel::LISAOSA_KAYTTO));
}

void MaaritysSivu::paivitaTekstit()
{
    // Every item's text below gets set twice in a row: once here with the
    // raw translated label, then again inside wrapSettingsLabels() with the
    // word-wrapped version. QListView repaints incrementally as items
    // change, so without batching this the viewport can paint a visible
    // in-between frame with the unwrapped (wider, single-line) labels
    // before the wrap pass corrects it -- the "icons flash out of alignment
    // then snap into place" symptom on language switch. Freezing repaints
    // for this whole retranslate+rewrap sequence means only the final,
    // already-wrapped layout ever reaches the screen.
    lista->setUpdatesEnabled(false);
    struct ReenableUpdates {
        QListWidget* lista;
        ~ReenableUpdates() { lista->setUpdatesEnabled(true); }
    } reenableUpdates{lista};

    perunappi->setText(tr("Peru"));
    tallennanappi->setText(tr("Tallenna"));

    if( auto* sivu = item(MINA) ) sivu->setText(tr("Minä"));
    if( auto* sivu = item(ULKOASU) ) sivu->setText(tr("Käyttöliittymä"));
    if( auto* sivu = item(PERUSVALINNAT) ) sivu->setText(tr("Perusvalinnat"));
    if( auto* sivu = item(YHTEYSTIEDOT) ) sivu->setText(tr("Yhteystiedot ja toiminimet"));
    if( auto* sivu = item(LIITTEET) ) sivu->setText(tr("Liitteiden käsittely"));
    if( auto* sivu = item(KAYTTOOIKEUDET) ) sivu->setText(tr("Käyttöoikeudet"));
    if( auto* sivu = item(TILIKARTTA) ) sivu->setText(tr("Tililuettelo"));
    if( auto* sivu = item(KOHDENNUS) ) sivu->setText(tr("Kohdennukset"));
    if( auto* sivu = item(TILINAVAUS) ) sivu->setText(tr("Tilinavaus"));
    if( auto* sivu = item(LASKUTUS) ) sivu->setText(tr("Laskutus"));
    if( auto* sivu = item(LASKUTEKSTIT) ) sivu->setText(tr("Laskujen tekstit"));
    if( auto* sivu = item(BANNERIT) ) sivu->setText(tr("Laskujen bannerit"));
    if( auto* sivu = item(OLETUSTILIT) ) sivu->setText(tr("Oletustilit"));
    if( auto* sivu = item(MAKSUTAVAT) ) sivu->setText(tr("Maksutavat"));
    if( auto* sivu = item(TOSITESARJAT) ) sivu->setText(tr("Tositesarjat"));
    if( auto* sivu = item(SAHKOPOSTI) ) sivu->setText(tr("Sähköpostin lähetys"));
    if( auto* sivu = item(KIERTO) ) sivu->setText(tr("Laskujen kierto"));
    if( auto* sivu = item(VERKKOLASKU) ) sivu->setText(tr("Verkkolasku"));
    if( auto* sivu = item(INBOX) ) sivu->setText(tr("Kirjattavien kansio"));
    if( auto* sivu = item(VERO) ) sivu->setText(tr("Verot"));
    if( auto* sivu = item(PALKKAKIRJAUS) ) sivu->setText(tr("Palkkakirjaustilit"));
    if( auto* sivu = item(RAPORTIT) ) sivu->setText(tr("Raportit"));
    if( auto* sivu = item(LIITETIETOKAAVA) ) sivu->setText(tr("Tilinpäätöksen malli"));
    if( auto* sivu = item(PAIVITYS) ) sivu->setText(tr("Tilikartan päivitys"));
    if( auto* sivu = item(LISAPALVELUT) ) sivu->setText(tr("Lisäpalvelut"));
    if( auto* sivu = item(LIITETIETOKAAVA) )
        sivu->setText(financialStatementTemplateText());
    wrapSettingsLabels(lista, true);
}

void MaaritysSivu::lisaaSivu(const QString &otsikko, MaaritysSivu::Sivut sivu, const QString &ohjesivu, const QIcon &kuvake, const QString& nimi)
{
    QListWidgetItem *item = new QListWidgetItem();
    item->setText(otsikko);
    item->setIcon(kuvake);
    item->setData(SIVUTUNNISTE, QVariant(sivu));
    item->setData(SIVUNNIMI, nimi.isEmpty() ? otsikko : nimi);
    item->setData(OHJEOSOITE, "asetukset/" + ohjesivu);
    lista->addItem(item);
}

QListWidgetItem *MaaritysSivu::item(const QString nimi)
{
    for( int i = 0; i < lista->count(); i++ ) {
        QListWidgetItem *item = lista->item(i);
        if( item->data(Qt::UserRole + 1).toString() == nimi )
            return item;
    }
    return nullptr;
}

QListWidgetItem *MaaritysSivu::item(int sivu)
{
    for( int i = 0; i < lista->count(); i++ ) {
        QListWidgetItem *item = lista->item(i);
        if( item->data(Qt::UserRole).toInt() == sivu )
            return item;
    }
    return nullptr;
}
