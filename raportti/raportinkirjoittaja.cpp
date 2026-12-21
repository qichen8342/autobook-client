/*
   Copyright (C) 2017,2018 Arto Hyvättinen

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

#include <QRect>
#include <QPainter>
#include <QFile>
#include <QDir>
#include <QUrl>
#include <QFont>
#include <QPixmap>
#include <QSettings>
#include <QApplication>
#include <QBuffer>
#include <QDateTime>
#include "raportinkirjoittaja.h"

#include <QPdfWriter>
#include <QTextDocument>
#include <QPageSize>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <QEventLoop>

#include "pilvi/pilvimodel.h"
#include "db/kirjanpito.h"
#include "kieli/kielet.h"

#include <QDebug>

RaportinKirjoittaja::RaportinKirjoittaja(bool csvKaytossa) :
    csvKaytossa_( csvKaytossa)
{

}

void RaportinKirjoittaja::asetaOtsikko(const QString &otsikko)
{
    otsikko_ = otsikko;
}

void RaportinKirjoittaja::asetaKausiteksti(const QString &kausiteksti)
{
    kausiteksti_ = kausiteksti;
}

void RaportinKirjoittaja::asetaCsvKaytossa(const bool onko)
{
    csvKaytossa_ = onko;
}

void RaportinKirjoittaja::lisaaSarake(const QString &leveysteksti, RaporttiRivi::RivinKaytto kaytto)
{
    RaporttiSarake uusi;
    uusi.leveysteksti = leveysteksti;
    uusi.sarakkeenKaytto = kaytto;
    sarakkeet_.append(uusi);
}

void RaportinKirjoittaja::lisaaSarake(int leveysprosentti)
{
    RaporttiSarake uusi;
    uusi.leveysprossa = leveysprosentti;
    sarakkeet_.append(uusi);
}

void RaportinKirjoittaja::lisaaVenyvaSarake(int tekija, RaporttiRivi::RivinKaytto kaytto, const QString &leveysteksti)
{
    RaporttiSarake uusi;
    uusi.jakotekija = tekija;
    uusi.sarakkeenKaytto = kaytto;
    uusi.leveysteksti = leveysteksti;
    sarakkeet_.append(uusi);
}

void RaportinKirjoittaja::lisaaEurosarake()
{
    lisaaSarake("-9 999 999,99€XX");
}

void RaportinKirjoittaja::lisaaPvmSarake()
{
    lisaaSarake("99.99.9999XX");
}

void RaportinKirjoittaja::lisaaOtsake(const RaporttiRivi& otsikkorivi)
{
    otsakkeet_.append(otsikkorivi);
}

void RaportinKirjoittaja::lisaaRivi(const RaporttiRivi& rivi)
{
    rivit_.append(rivi);
}

void RaportinKirjoittaja::lisaaRivit(const QList<RaporttiRivi> rivit)
{
    rivit_.append(rivit);
}

void RaportinKirjoittaja::lisaaTyhjaRivi()
{
    if( rivit_.count())
        if( rivit_.last().sarakkeita() )
            rivit_.append( RaporttiRivi(RaporttiRivi::EICSV));
}

void RaportinKirjoittaja::lisaaSivunvaihto()
{
    rivit_.append(RaporttiRivi(RaporttiRivi::SIVUNVAIHTO));
}


bool RaportinKirjoittaja::mahtuukoSivulle( QPainter* painter, int sivunLeveys) const {

    int leveys = painter->fontMetrics().horizontalAdvance( "X" ) * sarakkeet_.count();

    for( int i=0; i < sarakkeet_.count(); i++)
    {

        if( !(sarakkeet_[i].sarakkeenKaytto & RaporttiRivi::PDF))
            continue;
        else if( !sarakkeet_[i].leveysteksti.isEmpty())
            leveys += painter->fontMetrics().horizontalAdvance( sarakkeet_[i].leveysteksti );
        else if( sarakkeet_[i].leveysprossa )
            leveys += sivunLeveys * sarakkeet_[i].leveysprossa / 100;
        else
            leveys += painter->fontMetrics().horizontalAdvance( "XXXXXXXXXX" );
    }
    return sivunLeveys > leveys;
}

namespace {
// Raportin numerot ja päivämäärät raportin kielellä tulostuksen ajan
struct RaportinLokaaliVahti {
    QString vanha;
    explicit RaportinLokaaliVahti(const QString& kieli) : vanha(RaporttiRivi::raportinKieli()) {
        if( !kieli.isEmpty()) RaporttiRivi::asetaLokaali(kieli);
    }
    ~RaportinLokaaliVahti() { RaporttiRivi::asetaLokaali(vanha); }
};
}

int RaportinKirjoittaja::tulosta(QPagedPaintDevice *printer, QPainter *painter, bool raidoita, int alkusivunumero, bool naytaPaivamaara) const
{
    RaportinLokaaliVahti lokaali(kieli_);
    if( rivit_.isEmpty()) {
        tulostaYlatunniste( painter,alkusivunumero, naytaPaivamaara);
        return 1;     // Ei tulostettavaa !
    }

    painter->save();

    const double mm = printer->width() * 1.00 / printer->widthMM();
    const int sivunleveys = painter->window().width();

    int pienennys = 0;
    QFont fontti;

    while( pienennys < 8) {
        fontti = QFont("FreeSans", 10 - pienennys );
        painter->setFont(fontti);
        if( mahtuukoSivulle(painter, sivunleveys)) break;
        pienennys++;
    }

    QFont koodifontti( "code128_XL", 36);
    koodifontti.setLetterSpacing(QFont::AbsoluteSpacing, 0.0);


    int rivinkorkeus = painter->fontMetrics().height();
    // The header row (otsakkeet_, drawn further below) was tight enough
    // that CJK glyphs -- taller than the Latin metrics
    // painter->fontMetrics() was sized from -- didn't fit within it.
    // Doubling just the header's row height fixes that without touching
    // detail-row spacing, which correctly stays at rivinkorkeus (or
    // taller still, per-row, if a cell's text actually wraps).
    int otsikkorivinkorkeus = rivinkorkeus * 2;
    int sivunkorkeus = painter->window().height();
    const int sisennysMetrics = painter->fontMetrics().horizontalAdvance("XX");

    // Lasketaan sarakkeiden leveydet
    QVector<int> leveydet( sarakkeet_.count() );

    int tekijayhteensa = 0; // Lasketaan jäävän tilan jako
    int jaljella = sivunleveys - sarakkeet_.count() * mm;

    for( int i=0; i < sarakkeet_.count(); i++)
    {
       int leveys = 0;

       if( !(sarakkeet_[i].sarakkeenKaytto & RaporttiRivi::PDF))
           leveys = 0;
       else if( sarakkeet_[i].jakotekija)
           tekijayhteensa += sarakkeet_[i].jakotekija;
       else if( sarakkeet_[i].leveysprossa)
            leveys = sivunleveys * sarakkeet_[i].leveysprossa / 100;
       else if( !sarakkeet_[i].leveysteksti.isEmpty())
           leveys = painter->fontMetrics().horizontalAdvance( sarakkeet_[i].leveysteksti );                  

       leveydet[i] = leveys;
       jaljella -= leveys;

    }

    // Jaetaan vielä jäljellä oleva tila
    for( int i=0; i<sarakkeet_.count(); i++)
    {
        if( sarakkeet_[i].jakotekija && tekijayhteensa)
        {
            leveydet[i] = jaljella * sarakkeet_[i].jakotekija / tekijayhteensa;
        }
    }

    if( tekijayhteensa )
        jaljella = 0;   // Koko tila käytetty venyvällä sarakkeella

    // Nyt taulukosta löytyy sarakkeiden leveydet, ja tulostaminen
    // voidaan aloittaa

    // A report with indented rows (Tase/Tuloslaskelma-style, hierarchical
    // accounts) reads as cramped at the plain transaction-list row
    // height, so the whole report -- not just the indented lines -- gets
    // the taller spacing once any row in it is indented.
    bool onkoSisennettyRaportti = false;
    foreach (const RaporttiRivi& tarkistettava, rivit_) {
        if( tarkistettava.sisennys() > 0 ) {
            onkoSisennettyRaportti = true;
            break;
        }
    }

    int sivu = 1;
    int rivilla = 0;

    foreach (RaporttiRivi rivi, rivit_)
    {
        if( !(rivi.kaytto() & RaporttiRivi::PDF))
            continue;

        if( rivi.kaytto() == RaporttiRivi::VIIVAKOODI) {
            painter->setFont(koodifontti);
        } else {
            fontti.setPointSize( rivi.pistekoko() - pienennys );
            fontti.setBold( rivi.onkoLihava() );
            painter->setFont(fontti);
        }

        // Lasketaan ensin sarakkeiden rectit
        // ja samalla lasketaan taulukkoon liput

        QVector<QRect> laatikot( rivi.sarakkeita() );
        QVector<int> liput( rivi.sarakkeita() );
        QVector<QString> tekstit( rivi.sarakkeita() );

        // Bold rows are how this engine already marks totals/summary
        // lines (e.g. "Yhteensä") -- same signal the html() engine's
        // .lihava class relies on -- so it doubles as a cheap way to
        // single those out for the same extra headroom as the header.
        // Indented (account-hierarchy) reports get every row that tall.
        int korkeinrivi = (rivi.onkoLihava() || onkoSisennettyRaportti)
                ? otsikkorivinkorkeus : rivinkorkeus;
        int x = 0;  // Missä kohtaa ollaan leveyssuunnassa
        int sarake = 0; // Missä taulukon sarakkeessa ollaan menossa

        for(int i=0; i < rivi.sarakkeita(); i++)
        {

            int sarakeleveys = 0;
            // Korjataan tarvittaessa sisennyksen verran
            if( sarake == 0) {
                sarakeleveys = 0 - rivi.sisennys() * sisennysMetrics;
                x += rivi.sisennys() * sisennysMetrics;
            }

            // ysind (Yhdistettyjen Sarakkeiden Indeksi) kelaa ne sarakkeet läpi,
            // jotka tällä riville yhdistetty toisiinsa
            for( int ysind = 0; ysind < rivi.leveysSaraketta(i); ysind++ )
            {
                sarakeleveys += leveydet.value(sarake);
                sarake++;
                if(ysind)
                    sarakeleveys += mm;
            }

            // Nyt saatu tämän sarakkeen leveys

            int lippu = Qt::TextWordWrap;
            QString teksti = rivi.teksti(i);
            if( rivi.tasattuOikealle(i))
            {
                lippu |= Qt::AlignRight;
                teksti.append("  ");
                // Ei tasata ihan oikealle vaan välilyönnin päähän
            }
            tekstit[i] = teksti;

            liput[i] = lippu;
            // Laatikoita ei asemoida korkeussuunnassa, vaan translatella liikutaan
            laatikot[i] = sarakeleveys ? painter->boundingRect( x, 0,
                                                sarakeleveys, sivunkorkeus,
                                                lippu, teksti )
                                       : QRect();

            x += sarakeleveys + mm;
            if( laatikot[i].height() > korkeinrivi )
                korkeinrivi = laatikot[i].height();
        }

        if( painter->transform().dy() > sivunkorkeus - korkeinrivi || rivi.kaytto() == RaporttiRivi::SIVUNVAIHTO)
        {
            // Sivu tulee täyteen
            printer->newPage();
            painter->resetTransform();
            sivu++;
            rivilla = 0;
        }

        // korkeinrivi can end up taller than any single column's own text
        // (header/summary rows get an explicit extra-tall korkeinrivi --
        // see otsikkorivinkorkeus above). Vertically centering the text
        // within that taller band was tried here, but it backfires for
        // the actual goal (visible breathing room before the *next*
        // section): centering pulls a header's text down toward the
        // bottom of its own band, which eats into -- rather than adds to
        // -- the gap before the row that follows it. Leaving the text
        // top-aligned puts all the extra height where it's supposed to
        // be: as trailing space after the header, i.e. the gap itself.

        if( painter->transform().dy() < 0.1 )
        {
            // Ollaan sivun alussa

            painter->setFont(QFont("FreeSans", 10 - pienennys));
            painter->setPen(Qt::black);

            // Tulostetaan ylätunniste
            if( !otsikko_.isEmpty())
                tulostaYlatunniste( painter, sivu + alkusivunumero - 1, naytaPaivamaara);

            if( !otsakkeet_.isEmpty())
                painter->translate(0, rivinkorkeus);

            // Otsikkorivit
            foreach (RaporttiRivi otsikkorivi, otsakkeet_)
            {
                if( otsikkorivi.kaytto() == RaporttiRivi::CSV)
                    continue;

                x = 0;
                sarake = 0;

                for( int i = 0; i < otsikkorivi.sarakkeita(); i++)
                {

                    // otsikkorivinkorkeus doubled this row's height for
                    // CJK headroom. Top-aligning (not centering) the text
                    // puts that extra height where it needs to be: as
                    // trailing space between the header text and the
                    // table body below it -- centering was tried and
                    // measured to shrink that gap instead of growing it,
                    // since it pulls the text toward the bottom half of
                    // its own band.
                    int lippu = 0;
                    QString teksti = otsikkorivi.teksti(i);

                    if( otsikkorivi.tasattuOikealle(i))
                    {
                        lippu |= Qt::AlignRight;
                        teksti.append("  ");
                    }
                    int sarakeleveys = 0;

                    for( int ysind = 0; ysind < otsikkorivi.leveysSaraketta(i); ysind++ )
                    {
                        sarakeleveys += leveydet[sarake];
                        sarake++;
                        if(ysind)
                            sarakeleveys += mm;
                    }

                    if( sarakeleveys)
                        painter->drawText( QRect(x,0,sarakeleveys,otsikkorivinkorkeus),
                                      lippu, teksti );

                    x += sarakeleveys + mm;
                }
                painter->translate(0, otsikkorivinkorkeus);
            } // Otsikkorivi
            if( !otsikko_.isEmpty() || !otsakkeet_.isEmpty()) {
                painter->setPen(QPen(QBrush(Qt::black),1.00));
                painter->drawLine(0,0,sivunleveys,0);
            }
        }

        // Jos raidoitus, niin raidoitetaan eli osan rivien taakse harmaata
        if( raidoita && rivilla % 6 > 2)
        {
            painter->save();
            painter->setBrush(QBrush(QColor(222,222,222)));
            painter->setPen(Qt::NoPen);
            painter->drawRect(0,0,sivunleveys, korkeinrivi);
            painter->restore();

        }

        if( rivi.kaytto() == RaporttiRivi::VIIVAKOODI) {
            painter->setFont(koodifontti);
        } else {
            fontti.setPointSize( rivi.pistekoko() - pienennys );
            fontti.setBold( rivi.onkoLihava() );
            painter->setFont(fontti);            
        }

        painter->setPen(Qt::black);

        // Sitten tulostetaan tämä varsinainen rivi
        for( int i=0; i < rivi.sarakkeita(); i++)
        {
            if( !laatikot[i].isEmpty())
                painter->drawText( laatikot[i], liput[i] , tekstit[i] );
        }
        if( rivi.onkoViivaa())  // Viivan tulostaminen rivin ylle
        {
            painter->drawLine(0,0, sivunleveys - jaljella , 0);
        }

        painter->translate(0, korkeinrivi);
        rivilla++;
    }

    painter->restore();
    return sivu;
}

QString RaportinKirjoittaja::html(bool linkit, bool raidoita) const
{
    RaportinLokaaliVahti lokaali(kieli_);
    QString txt;

    // For the repeating position:fixed page footer below.
    const QString sivunOtsikko = otsikko() + (kausiteksti().isEmpty() ? QString() : (" -- " + kausiteksti()));

    // The doctype matters: without it Chromium renders in quirks mode, where
    // tables do NOT inherit the body's font-size -- every <td> fell back to
    // the browser default (~12pt) while headings/<th> used the small sizes
    // below, so the same report mixed wildly different text sizes.
    // lang lets Chromium pick the right CJK/Thai glyphs; Farsi reports run
    // right-to-left (the stylesheet uses start/end, not left/right).
    const QString raportinKieli = !kieli_.isEmpty() ? kieli_
            : ( Kielet::instanssi() ? Kielet::normalizeLang2(Kielet::instanssi()->nykyinen()) : QString("fi") );
    txt.append(QString("<!DOCTYPE html><html lang=\"%1\"%2><head><meta charset=\"utf-8\"><title>")
               .arg( raportinKieli.toHtmlEscaped(), raportinKieli == "fa" ? QString(" dir=\"rtl\"") : QString() ));
    txt.append( otsikko() );
    txt.append("</title>"
               "<style>"
               // The font stack names a fallback per script so all ten UI
               // languages render with a proper face on plain Windows
               // installs (Segoe UI alone lacks CJK/Thai glyphs and shapes
               // Farsi wrongly). Sizes are real print points: page-level
               // CSS zoom makes Chromium paginate tables unreliably.
               // Layout modelled on mainstream Finnish accounting software's
               // printed reports: one font and one size for the whole page,
               // generous row spacing, hierarchy shown by indentation alone,
               // bold reserved for section headings and totals, no rules or
               // shading inside the table body.
               " body { font-family: Arial, Helvetica, 'Segoe UI', 'Microsoft YaHei UI', 'Microsoft YaHei', 'Leelawadee UI', 'Tahoma', sans-serif; font-size: 8pt; line-height: 1.45; color:#000; margin:0; padding-bottom:12pt; }"
               " img.logo { display: block; max-height: 24pt; max-width: 110pt; margin-bottom: 6pt; }"
               // Label/value metadata block (company, business id, report,
               // period, printed) in place of a large page title.
               " table.tiedot { margin: 0 0 14pt 0; }"
               " table.tiedot td { padding: 0.5pt 0; }"
               " table.tiedot td.nimike { font-weight: bold; width: 60%; }"
               " .lihava { font-weight: bold; } "
               " tr {vertical-align: top;}"
               " thead tr:last-child th { border-bottom: 0.75pt solid #000; }"
               // Totals are marked by bold alone; viivaYlle() only buys a
               // little extra air above the row now, no drawn rule.
               " tr.viiva td { padding-top: 5pt; }"
               " td.oikealle, th.oikealle { text-align: end; font-variant-numeric: tabular-nums; } "
               // Fixed-width columns (dates, numbers, ids -- see jakotekija==0)
               // must not wrap: with 6-7 columns on a page, the table layout
               // otherwise starves the narrowest columns first, breaking a
               // date like "17.08.2026" into "17.08.202"/"6" on two lines.
               // Elastic (venyva) text columns keep wrapping.
               " td.eijoustava, th.eijoustava { white-space: nowrap; } "
               // Elastic (venyva) columns that end up narrower than their
               // longest word (e.g. a partner name in a squeezed Selite
               // column on a many-column report) must still wrap at the
               // nearest space, not mid-word ("Ohjelmistolis"/"enssi Oy") --
               // keep-all/normal achieves this correctly under Chromium
               // (QTextDocument ignored it; see pdfWebEngine vs pdfHtml).
               " td { word-break: keep-all; overflow-wrap: normal; } "
               " th { text-align: start; font-weight: bold; padding-top: 1pt; padding-bottom: 2pt; padding-inline-end: 0.6em; padding-right: 0.6em; white-space: nowrap; }"
               " a { text-decoration: none; color: black; }"
               // Was 1em (2em before that) -- this padding sits on top of
               // each column's own computed <col width> (see the colgroup
               // block below, which measures fixed columns' leveysteksti
               // alone and doesn't know about this padding), so trimming it
               // is pure gap between columns, not lost content width. On a
               // 6-7 column report the six gaps at 1em added up to real
               // space the elastic (venyva) Selite column could've used
               // instead -- 0.6em keeps columns visibly separated but gives
               // more of the leftover width to content.
               " td { padding-inline-end: 0.6em; padding-right: 0.6em; padding-top: 1.5pt; padding-bottom: 1.5pt; }"
               " td:last-of-type, th:last-of-type { padding-inline-end: 0; padding-right: 0; }"
               " table { border-collapse: collapse; width: 100%; }"
               " thead { display: table-header-group; }"
               " tfoot { display: table-footer-group; }"
               " tr { break-inside: avoid; page-break-inside: avoid; }"
               " span.treeni { color: green; }"
               // Vaihtoehtoinen taustaraidoitus (raidoita-asetus) -- vastaa
               // tulosta()/pdf()-polun käsin piirtämää rivitystä (rivilla % 6 > 2).
               " table.raidat tbody tr:nth-child(even) td { background-color: #f7f7f8; }"
               // Repeating per-page footer -- the old QPainter engine
               // redrew title/period/"Sivu N" on every page via
               // tulostaYlatunniste(); html() had no equivalent at all
               // (only <thead> repeats natively when a table spans pages).
               // @page margin boxes (@top-left etc, the CSS Paged Media
               // mechanism made for exactly this) turned out to be a no-op
               // under Chromium's print pipeline -- unlike WeasyPrint/Prince,
               // Chromium has never implemented margin-box content
               // generation for print, confirmed by inspecting the actual
               // PDF output (nothing rendered). position:fixed IS honoured
               // per-page during Chromium pagination, so that's used
               // instead -- it repeats the title/period on every page, but
               // real page-number counters (counter(page)/counter(pages))
               // are unavailable outside a margin box, so no "Sivu N" text
               // -- would need a separate PDF post-processing pass to stamp
               // page numbers, not attempted here.
               " div.sivuotsake { position: fixed; bottom: 0; left: 0; right: 0;"
               "   font-size: 6.5pt; color: #6b7280; }"
               " p.harjoitus { margin-top: 2em; }"
               "</style>"
               "</head><body>");

    txt.append("<div class=sivuotsake>" + sivunOtsikko.toHtmlEscaped() + "</div>");

    // Logo and Y-tunnus (business id) were only ever drawn by the old
    // QPainter header (tulostaYlatunniste()) -- html() had neither until
    // now. Embedded as a data: URI since this string has no base URL/file
    // for an <img src> to resolve against.
    if( !kp()->logo().isNull() ) {
        QByteArray logoPng;
        QBuffer logoBuffer(&logoPng);
        logoBuffer.open(QIODevice::WriteOnly);
        kp()->logo().save(&logoBuffer, "PNG");
        txt.append(QString("<img class=logo src=\"data:image/png;base64,%1\">")
                   .arg(QString::fromLatin1(logoPng.toBase64())));
    }
    // Label/value metadata block instead of a large title: company,
    // business id, report name, period and print time, each on its own row.
    {
        auto tietorivi = [&txt](const QString& nimike, const QString& arvo) {
            if( arvo.isEmpty() )
                return;
            // Väli otsikon ja arvon välissä (QTextBrowser ei tue kaikkia CSS-marginaaleja)
            txt.append("<tr><td class=nimike style=\"padding-right:24px; white-space:nowrap\">" + nimike.toHtmlEscaped() + "</td><td>"
                       + arvo.toHtmlEscaped() + "</td></tr>");
        };
        const QString organisaatio = kp()->asetukset()->asetus(AsetusModel::Logonsijainti) == "VAINLOGO"
                ? QString() : kp()->asetukset()->nimi();
        txt.append("<table class=tiedot cellspacing=0 cellpadding=3 style=\"margin-bottom:16px\">");
        tietorivi( kaanna("Yrityksen nimi"), organisaatio );
        tietorivi( kaanna("Y-tunnus"), kp()->asetukset()->ytunnus() );
        if( kp()->pilvi() && !kp()->pilvi()->pilvi().displayId().isEmpty())
            tietorivi( kaanna("Kirjanpidon numero"), kp()->pilvi()->pilvi().displayId() );
        tietorivi( kaanna("Raportti"), otsikko() );
        tietorivi( kaanna("Ajanjakso"), kausiteksti() );
        tietorivi( kaanna("Tulostettu"), RaporttiRivi::pvmTeksti(QDate::currentDate()) + QDateTime::currentDateTime().toString(" hh:mm") );
        txt.append("</table>");
    }
    const int taulukonAlku = txt.length();
    qreal pienennys = 1.0;   // < 1, jos taulukko on liian leveä sivulle
    txt.append( raidoita ? "<table width=100% class=\"raidat\">" : "<table width=100%>");
    // QTextDocument's table layout otherwise splits width close to
    // equally across columns regardless of content, so a short fixed
    // column (e.g. "Numero") and a long free-text one (e.g. "Selite")
    // end up the same width -- the fixed column sits mostly empty while
    // the text column wraps every few words. A plain HTML width="NN%"
    // attribute on <col> (unlike a CSS width: style, which measured as a
    // silent no-op earlier) IS honored, matching the same old-style
    // width attribute already used on <table> above.
    //
    // The split itself mirrors tulosta()'s own column-width algorithm
    // exactly (see there, ~line 168): fixed columns get their
    // leveysteksti measured with the real body font via
    // QFontMetricsF::horizontalAdvance(), elastic (venyva) columns split
    // whatever's left over in proportion to jakotekija. Same measurement,
    // same split, just expressed as percentages of a nominal page width
    // instead of pixels of an actual QPainter device.
    {
        QFont taulukkofontti("Helvetica");
        taulukkofontti.setPointSizeF(9.5);
        QFontMetricsF fm(taulukkofontti);
        // A4 content width at the 10mm margins pdfHtml() actually prints
        // with (595.28pt page - 2*28.35pt margin); html() has no page
        // context of its own, so this is the nominal width the split is
        // computed against, same role "sivunleveys" plays in tulosta().
        const qreal sivunleveys = 538.6;

        QVector<qreal> leveydet;
        qreal tekijayhteensa = 0;
        qreal jaljella = sivunleveys;
        QVector<int> jakotekijat;

        for( const RaporttiSarake& sarake : sarakkeet_ ) {
            if( !(sarake.sarakkeenKaytto & RaporttiRivi::HTML) )
                continue;
            qreal leveys = 0;
            if( sarake.jakotekija )
                tekijayhteensa += sarake.jakotekija;
            else if( !sarake.leveysteksti.isEmpty() )
                leveys = fm.horizontalAdvance( sarake.leveysteksti );
            leveydet << leveys;
            jakotekijat << sarake.jakotekija;
            jaljella -= leveys;
        }
        // Kun kaikki valinnat ovat päällä (esim. päiväkirja kumppaneineen,
        // kohdennuksineen ja alv-prosentteineen), kiinteät sarakkeet vievät
        // koko sivun leveyden: venyville jäi negatiivinen leveys, taulukko
        // levisi sivun yli ja PDF leikkasi oikean reunan (summat) pois.
        // Venyville taataan vähimmäisleveys, ja liian leveä taulukko
        // pienennetään mahtumaan sivulle.
        const qreal venyvanMinimi = 70.0;
        int venyvia = 0;
        for( int t : jakotekijat ) if( t ) venyvia++;
        const qreal tarve = (sivunleveys - jaljella) + venyvia * venyvanMinimi;
        if( tarve > sivunleveys ) {
            const qreal kerroin = sivunleveys / tarve;
            pienennys = qMax(0.55, kerroin);
            jaljella = venyvia * venyvanMinimi;
        }
        for( int i=0; i < leveydet.size(); i++) {
            if( jakotekijat[i] && tekijayhteensa )
                leveydet[i] = qMax(venyvanMinimi, jaljella * jakotekijat[i] / tekijayhteensa);
        }

        qreal yhteensa = 0;
        for( qreal l : leveydet ) yhteensa += l;

        if( yhteensa > 0 ) {
            txt.append("<colgroup>");
            qreal kaytetty = 0;
            for( int i=0; i < leveydet.size(); i++) {
                qreal prosentti = (i == leveydet.size() - 1)
                        ? (100.0 - kaytetty)
                        : (leveydet[i] * 100.0 / yhteensa);
                kaytetty += prosentti;
                txt.append(QString("<col width=\"%1%\">").arg( qMax(1.0,prosentti) ));
            }
            txt.append("</colgroup>");
        }
    }
    if( pienennys < 0.999 ) {
        // Liian leveä taulukko: pienempi fontti, jotta kaikki sarakkeet
        // (myös oikean reunan summat) mahtuvat sivulle
        txt.insert(taulukonAlku + 6, QString(" style=\"font-size:%1%\"")
                       .arg(qRound(pienennys * 100)));
    }
    txt.append("<thead>\n");

    // Otsikkorivit
    foreach (RaporttiRivi otsikkorivi, otsakkeet_ )
    {        
        if( otsikkorivi.kaytto() == RaporttiRivi::CSV)
            continue;

        txt.append("<tr>");
        int sarakkeessa = 0;
        for(int i=0; i < otsikkorivi.sarakkeita(); i++)
        {
            if( sarakkeet_.value(sarakkeessa).sarakkeenKaytto & RaporttiRivi::HTML) {
                txt.append("<th");
                if( otsikkorivi.leveysSaraketta(i) > 1) txt.append(QString(" colspan=%1").arg( otsikkorivi.leveysSaraketta(i)));
                {
                    QStringList luokat;
                    if( otsikkorivi.tasattuOikealle(i)) luokat << "oikealle";
                    const RaporttiSarake& sarake = sarakkeet_.value(sarakkeessa);
                    if( sarake.jakotekija == 0 ) luokat << "eijoustava";
                    if( !luokat.isEmpty()) txt.append(" class=\"" + luokat.join(' ') + "\"");
                }
                // Otsikko samaan reunaan kuin sarakkeen tiedot (th on muuten keskitetty)
                txt.append(otsikkorivi.tasattuOikealle(i) ? " align=right" : " align=left");
                txt.append(">");
                txt.append( otsikkorivi.teksti(i));
                txt.append("</th>");
            }
            sarakkeessa += otsikkorivi.leveysSaraketta(i);
        }
        txt.append("</tr>\n");
    }

    txt.append("</thead>\n");
    // Rivit
    foreach (RaporttiRivi rivi, rivit_)
    {
        if( !(rivi.kaytto() & RaporttiRivi::HTML) )
            continue;

        QStringList trluokat;
        if( rivi.onkoLihava())
            trluokat << "lihava";
        if( rivi.onkoViivaa())
            trluokat << "viiva";

        if( trluokat.isEmpty())
            txt.append("<tr>");
        else
            txt.append("<tr class=\"" + trluokat.join(' ') + "\">");

        if( !rivi.sarakkeita())
            txt.append("<td>&nbsp;</td>"); // Tyhjätkin rivit näkyviin!

        int sarakkeessa = 0;
        for(int i=0; i < rivi.sarakkeita(); i++)
        {
            if( sarakkeet_.value(sarakkeessa).sarakkeenKaytto & RaporttiRivi::HTML) {

                // Vähentää colspanista näkymättömät sarakkeet
                int leveysSaraketta = rivi.leveysSaraketta(i);

                for(int li=sarakkeessa; li < sarakkeessa + rivi.leveysSaraketta(i); li++) {
                    if( !(sarakkeet_.value(li).sarakkeenKaytto & RaporttiRivi::HTML) ) {
                        leveysSaraketta--;
                    }
                }

                txt.append("<td");
                if(leveysSaraketta > 1) txt.append(QString(" colspan=%1").arg(leveysSaraketta));
                {
                    QStringList luokat;
                    if(rivi.tasattuOikealle(i)) luokat << "oikealle";
                    if( sarakkeet_.value(sarakkeessa).jakotekija == 0 ) luokat << "eijoustava";
                    if( !luokat.isEmpty()) txt.append(" class=\"" + luokat.join(' ') + "\"");
                }
                // QTextBrowser ei tunne CSS:n "text-align: end" -- align-attribuutti
                // tasaa summat samaan reunaan kuin otsikon (th align=right)
                if( rivi.tasattuOikealle(i))
                    txt.append(" align=right");
                // Indentation (sub-items under a section, e.g. Tase/Tuloslaskelma)
                // was only ever handled in the QPainter path (tulosta()) --
                // html() silently dropped it, which would have flattened every
                // indented financial-statement line back to the left margin.
                // Applied to the row's first cell only, matching tulosta()'s
                // "only column 0 shifts" behavior.
                if( i == 0 && rivi.sisennys() > 0 )
                    txt.append(QString(" style=\"padding-inline-start:%1em\"").arg(rivi.sisennys() * 1.1));
                txt.append("> ");


                if(linkit)
                {
                    if( rivi.sarake(i).linkkityyppi == RaporttiRiviSarake::TOSITE_ID)
                    {
                        // Linkki tositteeseen
                        txt.append( QString("<a href=\"../tositteet/%1.html\">").arg( rivi.sarake(i).linkkidata));
                    }
                    else if( rivi.sarake(i).linkkityyppi == RaporttiRiviSarake::TILI_NRO)
                    {
                        // Linkki tiliin
                        txt.append( QString("<a href=\"../raportit/paakirja.html#%2\">").arg( rivi.sarake(i).linkkidata));
                    }
                    else if( rivi.sarake(i).linkkityyppi == RaporttiRiviSarake::TILI_LINKKI)
                    {
                        // Nimiö dataan
                        txt.append( QString("<a name=\"%1\">").arg( rivi.sarake(i).linkkidata));
                    }
                }

                // Indentation comes from the padding-inline-start above alone; the
                // &nbsp; run that used to be added here doubled it.

                QString tekstia = rivi.teksti(i).toHtmlEscaped();


                // Jotta selitteestä ei ole kohtuuttoman pitkä ja toisaalta
                // pvm-selite katkeile, ollaan valmiita katkomaan selitettä
                if( !sarakkeet_.value(sarakkeessa).jakotekija)
                    tekstia.replace(' ', "&nbsp;");
                tekstia.replace('\n', "<br>");

                txt.append(  tekstia );

                if( linkit && rivi.sarake(i).linkkityyppi )
                    txt.append("</a>");

                // Right-aligned amounts sit flush with the column edge;
                // an empty cell still gets a &nbsp; so its row keeps height.
                if( tekstia.isEmpty() )
                    txt.append("&nbsp;");
                txt.append("</td>");
            }
            sarakkeessa += rivi.leveysSaraketta(i);
        }
        txt.append("</tr>\n");


    }
    txt.append("</table>");
    // Print time now lives in the metadata block at the top.
    if( kp()->onkoHarjoitus())
        txt.append("<p class=harjoitus><span class=treeni>" + kaanna("Kirjanpito on laadittu AutoBook-ohjelman harjoittelutilassa") + "</span></p>");

    txt.append("</body></html>\n");

    return txt;
}

QByteArray RaportinKirjoittaja::pdf(bool taustaraidat, bool tulostaA4, QPageLayout *leiska) const
{
    QByteArray array;
    QBuffer buffer(&array);
    buffer.open(QIODevice::WriteOnly);

    QPdfWriter writer(&buffer);

    writer.setPdfVersion(QPagedPaintDevice::PdfVersion_A1b);
    writer.setCreator( QString("AutoBook %1").arg( qApp->applicationVersion() ) );
    writer.setTitle( otsikko() );

    if( tulostaA4 )
        writer.setPageSize( QPageSize(QPageSize::A4) );
    else if( leiska ) {
        writer.setPageLayout(*leiska);
    } else
        writer.setPageLayout( kp()->printer()->pageLayout() );        

    QPainter painter( &writer );

    tulosta( &writer, &painter, taustaraidat );
    painter.end();

    return array;

}

QByteArray RaportinKirjoittaja::pdfHtml(bool kaytaA4, QPageLayout *leiska, bool taustaraidat) const
{
    QByteArray array;
    QBuffer buffer(&array);
    buffer.open(QIODevice::WriteOnly);

    QPdfWriter writer(&buffer);
    writer.setPdfVersion(QPagedPaintDevice::PdfVersion_A1b);
    writer.setCreator( QString("AutoBook %1").arg( qApp->applicationVersion() ) );
    writer.setTitle( otsikko() );

    // The printer/QPdfWriter default margins (~1 inch) leave a lot of
    // dead whitespace around a data-dense report; a report -- not a
    // letter -- calls for something tighter. Calling setPageMargins()
    // as a separate step after setPageSize()/setPageLayout() measured
    // as a no-op (content still landed ~22mm from the edge regardless
    // of the margins requested), so the size and margins are built into
    // a single QPageLayout and applied in one call instead.
    if( kaytaA4 )
        writer.setPageLayout( QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait,
                                           QMarginsF(10, 10, 10, 10), QPageLayout::Millimeter) );
    else if( leiska )
        writer.setPageLayout(*leiska);
    else
        writer.setPageLayout( kp()->printer()->pageLayout() );

    QTextDocument doc;
    // QTextDocument adds its own ~4px documentMargin on top of the
    // QPdfWriter page margins set above; left in place, the two stack.
    doc.setDocumentMargin(0);
    // QPdfWriter defaults to 1200 DPI; an earlier attempt set the
    // document's page size to that resolution's PIXEL count, which made
    // QTextDocument lay out for a "huge" canvas while painted at a much
    // lower logical DPI -- everything ended up squeezed into a corner.
    // Leaving page sizing to doc.print() entirely avoided that, but also
    // meant the table's "width:100%" was resolved against whatever
    // default page size QTextDocument assumes internally, not the
    // writer's actual printable area -- so the table (and the space its
    // elastic columns get) fell short of the real page width, leaving
    // dead space on the right that the margin/padding tweaks alone
    // couldn't reclaim. Telling the document its page size in POINTS
    // (matching the pt units used throughout the stylesheet, unlike the
    // earlier pixel attempt) ties "100%" to the real printable width.
    const QSizeF sivunKokoPt = writer.pageLayout().paintRect(QPageLayout::Point).size();
    doc.setPageSize(sivunKokoPt);
    doc.setHtml( html(false, taustaraidat) );
    doc.print( &writer );

    return array;
}

QByteArray RaportinKirjoittaja::pdfWebEngine(bool kaytaA4, QPageLayout *leiska, bool taustaraidat) const
{
    QPageLayout pageLayout;
    if( kaytaA4 )
        pageLayout = QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait,
                                  QMarginsF(10, 10, 10, 10), QPageLayout::Millimeter);
    else if( leiska )
        pageLayout = *leiska;
    else
        pageLayout = kp()->printer()->pageLayout();

    // Exact "Sivu N / M" page numbers were tried four ways and abandoned
    // each time:
    //  1. A hand-injected JS estimate of per-page Y offsets (see git
    //     history -- lisaaSivunumerot()), even calibrated against
    //     Chromium's own real page count, still drifted across pages
    //     (stamps landing on the wrong page, doubled up, or missing).
    //  2. Chrome DevTools Protocol's Page.printToPDF headerTemplate/
    //     footerTemplate -- the actual first-party mechanism for this,
    //     which Chromium fills in itself during its own real pagination --
    //     reached via a hand-rolled WebSocket/CDP client (see git history --
    //     cdpclient.h/.cpp -- since this project's Qt kit has no
    //     QtWebSockets module). Verified with curl, independent of any bug
    //     in that client, that this embedded Chromium's DevTools server
    //     never responds to a standards-correct WebSocket upgrade request
    //     at all (silence, not an error) -- an environment/version-specific
    //     wall, not something fixable from this side.
    //  3. A pure-CSS counter (counter-increment on <thead>, relying on it
    //     being duplicated once per physical page). Tested and disproven:
    //     the browser's print pagination visually repeats the same thead
    //     box without re-running CSS counter calculation on each copy, so
    //     every page showed "Sivu 1".
    //  4. The paged.js polyfill (implements CSS Paged Media itself in
    //     JS/DOM instead of relying on Chromium's native pagination).
    //     Loaded and ran (confirmed via qrc:/js/paged.polyfill.min.js and
    //     window.Paged both present), but calling .preview() against this
    //     page's content crashed the renderer process outright. Not worth
    //     the stability risk for a page-number footer -- not attempted
    //     further.
    // The repeating title/period footer (html { position:fixed }, see
    // html() above) still identifies a shuffled printout even without a
    // page number.

    // QWebEnginePage needs a parent-less instance kept alive for the whole
    // async round-trip (load + print) -- a local stack variable would be
    // fine here since the QEventLoop below blocks until both callbacks
    // fire, keeping this function's stack frame (and the page) alive.
    QWebEnginePage page;
    QByteArray tulos;
    // Keep the page at WebEngine's real print scale. The stylesheet uses
    // smaller point sizes directly instead of page-level CSS zoom, because
    // zoomed tables paginate inconsistently in Chromium's print pipeline.

    QEventLoop lataaSilmukka;
    QMetaObject::Connection lataaYhteys = QObject::connect(
                &page, &QWebEnginePage::loadFinished,
                &lataaSilmukka, [&lataaSilmukka](bool) { lataaSilmukka.quit(); });
    page.setHtml( html(false, taustaraidat) );
    lataaSilmukka.exec();
    QObject::disconnect(lataaYhteys);

    QEventLoop tulostusSilmukka;
    page.printToPdf( [&tulos, &tulostusSilmukka](const QByteArray& data) {
        tulos = data;
        tulostusSilmukka.quit();
    }, pageLayout);
    tulostusSilmukka.exec();

    return tulos;
}

void RaportinKirjoittaja::pdfWebEngineAsync(const QPageLayout &leiska, bool taustaraidat,
                                            std::function<void(QByteArray)> valmis) const
{
    QWebEnginePage *page = new QWebEnginePage();
    const QString sisalto = html(false, taustaraidat);
    // setHtml() hylkää yli 2 Mt:n sisällön (koko vuoden päiväkirja voi olla
    // sitä suurempi), joten iso raportti ladataan väliaikaistiedostosta
    QString tilapainen;
    if( sisalto.toUtf8().size() > 1500000 ) {
        tilapainen = QDir::temp().filePath(QStringLiteral("autobook-raportti-%1.html")
                         .arg(QDateTime::currentMSecsSinceEpoch()));
        QFile tiedosto(tilapainen);
        if( tiedosto.open(QIODevice::WriteOnly)) {
            tiedosto.write(sisalto.toUtf8());
            tiedosto.close();
        } else {
            tilapainen.clear();
        }
    }
    QObject::connect(page, &QWebEnginePage::loadFinished, page, [page, leiska, valmis, tilapainen](bool) {
        page->printToPdf([page, valmis, tilapainen](const QByteArray &data) {
            if( !tilapainen.isEmpty())
                QFile::remove(tilapainen);
            valmis(data);
            page->deleteLater();
        }, leiska);
    });
    if( tilapainen.isEmpty())
        page->setHtml(sisalto);
    else
        page->load(QUrl::fromLocalFile(tilapainen));
}

void RaportinKirjoittaja::tulostaWebEngine(QPrinter *printer, bool taustaraidat) const
{
    // QWebEnginePage has no printer-targeting print() -- that overload only
    // exists on QWebEngineView (QtWebEngineWidgets), presumably because it
    // needs the view's compositor/render-widget plumbing that a bare page
    // doesn't have. Never shown on screen; constructing + setHtml() is
    // enough for Chromium to render it offscreen, same as printToPdf().
    QWebEngineView view;
    // Same print-scale choice as pdfWebEngine(): the stylesheet carries the
    // smaller point sizes directly, without page-level CSS zoom.

    QEventLoop lataaSilmukka;
    QMetaObject::Connection lataaYhteys = QObject::connect(
                &view, &QWebEngineView::loadFinished,
                &lataaSilmukka, [&lataaSilmukka](bool) { lataaSilmukka.quit(); });
    view.setHtml( html(false, taustaraidat) );
    lataaSilmukka.exec();
    QObject::disconnect(lataaYhteys);

    QEventLoop tulostusSilmukka;
    QMetaObject::Connection tulostusYhteys = QObject::connect(
                &view, &QWebEngineView::printFinished,
                &tulostusSilmukka, [&tulostusSilmukka](bool) { tulostusSilmukka.quit(); });
    view.print( printer );
    tulostusSilmukka.exec();
    QObject::disconnect(tulostusYhteys);
}

QByteArray RaportinKirjoittaja::csv() const
{
    QChar erotin = kp()->settings()->value("CsvErotin", QChar(',')).toChar();

    QString txt;

    for( RaporttiRivi otsikko : otsakkeet_)
    {
        if( !(otsikko.kaytto() & RaporttiRivi::CSV))
            continue;

        QStringList otsakkeet;
        for(int i=0; i < otsikko.sarakkeita(); i++) {
            if( !(sarakkeet_.value(i).sarakkeenKaytto & RaporttiRivi::CSV))
                continue;
            otsakkeet.append( otsikko.csv(i));
        }
        txt.append( otsakkeet.join(erotin));
    }
    for( RaporttiRivi rivi : rivit_ )
    {
        if( !(rivi.kaytto() & RaporttiRivi::CSV))
            continue;

        if( rivi.sarakkeita() )
        {

            txt.append("\r\n");
            QStringList sarakkeet;
            for( int i=0; i < rivi.sarakkeita(); i++)
            {
                if( sarakkeet_.value(i).sarakkeenKaytto & RaporttiRivi::CSV) {
                    sarakkeet.append( rivi.csv(i));
                }
            }
            txt.append( sarakkeet.join(erotin));
        }
    }

    if( kp()->settings()->value("CsvKoodaus").toString() == "latin1")
    {
        txt.replace("€","EUR");
        return txt.toLatin1();
    }
    else
        return txt.toUtf8();
}

void RaportinKirjoittaja::tulostaYlatunniste(QPainter *painter, int sivu, bool naytaPaivamaara) const
{

    int sivunleveys = painter->window().width();
    int rivinkorkeus = painter->fontMetrics().height();

    QString nimi = kp()->asetukset()->asetus(AsetusModel::Logonsijainti) == "VAINLOGO" ?
                QString() : kp()->asetukset()->nimi();
    QString paivays = RaporttiRivi::pvmTeksti(kp()->paivamaara());

    int vasenreunus = 0;
    QRect logoRect;

    if( !kp()->logo().isNull() )
    {
        double skaala = ((double) kp()->logo().width()) / kp()->logo().height();
        double skaalattu = skaala < 5.0 ? skaala : 5.0;
        logoRect = QRect(0, 0, rivinkorkeus * 2 * skaalattu, rivinkorkeus * 2);
        painter->drawPixmap( logoRect, QPixmap::fromImage( kp()->logo() ) );
        vasenreunus = rivinkorkeus * 2 * skaalattu + painter->fontMetrics().horizontalAdvance("A");
    }

    QRectF nimiRect = painter->boundingRect( vasenreunus, 0, sivunleveys / 3 - vasenreunus, painter->viewport().height(),
                                             Qt::TextWordWrap, nimi );

    // Y-tunnus ja kirjanpidon numero samalle riville: "1234567-8 · 10157"
    QString ytunnus = kp()->asetukset()->ytunnus() ;
    const QString kirjanpitoNumero = kp()->pilvi() ? kp()->pilvi()->pilvi().displayId() : QString();
    if( !kirjanpitoNumero.isEmpty())
        ytunnus = ytunnus.isEmpty() ? kirjanpitoNumero : ytunnus + QStringLiteral(" · ") + kirjanpitoNumero;
    QRectF ytunnusRect = painter->boundingRect( vasenreunus, nimiRect.height(), sivunleveys / 3, rivinkorkeus, Qt::AlignLeft, ytunnus );

    QRectF otsikkoRect = painter->boundingRect( sivunleveys/3, 0, sivunleveys / 3, painter->viewport().height(),
                                                Qt::AlignHCenter | Qt::TextWordWrap, otsikko());
    if( ytunnusRect.right() + painter->fontMetrics().horizontalAdvance("A") > otsikkoRect.left() )
        otsikkoRect.moveTo( ytunnusRect.right() + painter->fontMetrics().horizontalAdvance("A"), 0 );


    painter->setPen(Qt::darkGray); // TEKSTI ON TUMMALLA TEEMALLA VALKOISTA ILMAN TÄTÄ
    painter->setPen(Qt::black);
    painter->drawText( nimiRect, Qt::AlignLeft | Qt::TextWordWrap, nimi );
    painter->drawText(ytunnusRect, Qt::AlignLeft, ytunnus);
    painter->drawText( otsikkoRect, Qt::AlignHCenter | Qt::TextWordWrap, otsikko());

    if( naytaPaivamaara ) {
        painter->drawText( QRect(sivunleveys*2/3, 0, sivunleveys/3, rivinkorkeus), Qt::AlignRight, paivays);
    } else if( sivu ) {
        painter->drawText(QRect(sivunleveys*2/3, 0, sivunleveys/3, rivinkorkeus), Qt::AlignRight, kaanna("Sivu %1").arg(sivu));
    }

    if( kp()->asetukset()->onko("Harjoitus") && !kp()->asetukset()->onko("Demo") )
    {
        painter->save();
        painter->setPen( QPen(Qt::green));
        painter->setFont( ([&]{ QFont __f = QApplication::font(); __f.setPointSize(14);   return __f; }()));
        painter->drawText(QRect(sivunleveys / 8 * 5,0,sivunleveys/4, rivinkorkeus*2 ), Qt::AlignHCenter | Qt::AlignVCenter, kaanna("HARJOITUS") );
        painter->restore();
    }

    painter->translate(0, nimiRect.height() > otsikkoRect.height() ? nimiRect.height() : otsikkoRect.height() );
    // A one-line gap between the title row (otsikko/name) and the period
    // row (kausiteksti) below it -- the two used to sit right on top of
    // each other, which reads as cramped with CJK titles that already
    // need more line-height elsewhere on the page.
    painter->translate(0, rivinkorkeus / 2);
    // Alempi rivi : Kausiteksti ja päivämäärä

    painter->drawText(QRect(sivunleveys/3, 0, sivunleveys/3, rivinkorkeus  ), Qt::AlignHCenter, kausiteksti_);
    if( sivu && naytaPaivamaara)    // Jos päivämäärä ylemmällä rivillä, tulee sivunumero alemmalle
        painter->drawText(QRect(sivunleveys*2/3, 0, sivunleveys/3, rivinkorkeus), Qt::AlignRight, kaanna("Sivu %1").arg(sivu));

    painter->translate(0, rivinkorkeus );

}

void RaportinKirjoittaja::asetaKieli(const QString &kieli)
{
    kieli_ = kieli;
}

QString RaportinKirjoittaja::kaanna(const QString &teksti) const
{
    return tulkkaa(teksti, kieli_);
}
