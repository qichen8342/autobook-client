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
#include <QBoxLayout>
#include <QLabel>
#include "palkkaapuri.h"
#include "ui_palkkaapuri.h"
#include <QSet>
#include "db/kirjanpito.h"
#include "model/tositevienti.h"
#include "model/tositeviennit.h"
#include "model/tosite.h"
#include "model/euro.h"

#include <QJsonDocument>
#include <QVariant>

PalkkaApuri::PalkkaApuri(QWidget *parent, Tosite *tosite) :
    ApuriWidget(parent, tosite),
    ui(new Ui::PalkkaApuri)
{
    ui->setupUi(this);

    for( KpEuroEdit *euro : findChildren<KpEuroEdit*>() )
        connect( euro, &KpEuroEdit::sntMuuttui, this, &PalkkaApuri::tositteelle);
    connect( ui->tiliCombo, &TiliCombo::currentTextChanged, this, &PalkkaApuri::tositteelle);
    connect( tosite, &Tosite::otsikkoMuuttui, this, &PalkkaApuri::tositteelle);
    connect( tosite, &Tosite::pvmMuuttui, this, &PalkkaApuri::tositteelle);
    connect( ui->kohdennusCombo, &KohdennusCombo::currentTextChanged, this, &PalkkaApuri::tositteelle);
    connect( tosite, &Tosite::pvmMuuttui, ui->kohdennusCombo, &KohdennusCombo::suodataPaivalla);

    // Luetaan palkkakoodit
    palkkatilit_ = QJsonDocument::fromJson( kp()->asetukset()->asetus(AsetusModel::Palkkatilit).toUtf8() ).toVariant().toMap();

    // Huomautus riveistä, joita ei voitu sijoittaa lomakkeen kenttiin
    kohdistusLabel_ = new QLabel(this);
    kohdistusLabel_->setWordWrap(true);
    // Näkyy oranssina myös vain luku -tilassa (koko apuri on silloin disabled)
    kohdistusLabel_->setStyleSheet(QStringLiteral("QLabel, QLabel:disabled { color: #b45309; }"));
    kohdistusLabel_->hide();
    if( QBoxLayout* vasen = qobject_cast<QBoxLayout*>(ui->verticalLayout) )
        vasen->addWidget(kohdistusLabel_);
}

QString PalkkaApuri::paatteleKoodi(const TositeVienti &vienti, int vastatili) const
{
    // Rivi ilman palkkakoodia (palkkamoduulin tosite): päätellään koodi
    // palkkatilien asetuksista tilin ja puolen (debet/kredit) perusteella
    if( !vienti.palkkakoodi().isEmpty() )
        return vienti.palkkakoodi();
    static const QStringList debetKoodit = { "PA","PI","LK","LS","LU","KM","PR","AT","SV" };
    static const QStringList kreditKoodit = { "EP","EL","TV","AY","UO","LV","SB" };
    const bool debet = vienti.debetEuro() != Euro::Zero;
    QStringList ehdokkaat;
    for( const QString& koodi : debet ? debetKoodit : kreditKoodit )
        if( palkkatilit_.value(koodi).toInt() == vienti.tili() && vienti.tili() )
            ehdokkaat << koodi;
    // Vain yksiselitteinen tili: samalla tilillä useampi koodi (esim. EP ja SB)
    // -> ei arvata, rivi näytetään luettelossa
    if( ehdokkaat.count() == 1 )
        return ehdokkaat.first();
    if( !ehdokkaat.isEmpty() )
        return QString();
    // Maksettava nettopalkka: kredit vastatilille
    if( !debet && vienti.tili() == vastatili )
        return QStringLiteral("MP");
    return QString();
}

PalkkaApuri::~PalkkaApuri()
{
    delete ui;
}

void PalkkaApuri::otaFokus()
{
    ui->palkkaEdit->setFocus();
}

void PalkkaApuri::applyIntegrationPayload(const QVariantMap& fields)
{
    auto asetaCenteina = [&fields](KpEuroEdit* edit, const char* avain) {
        bool ok = false;
        const qlonglong cents = fields.value(QString::fromUtf8(avain)).toLongLong(&ok);
        edit->setEuro( Euro( ok ? cents : 0 ) );
    };

    asetaCenteina(ui->palkkaEdit, "palkka");
    asetaCenteina(ui->palkkioEdit, "palkkio");
    asetaCenteina(ui->lisaEdit, "lisa");
    asetaCenteina(ui->lomaEdit, "loma");
    asetaCenteina(ui->kmEdit, "km");
    asetaCenteina(ui->paivarahaEdit, "paivaraha");
    asetaCenteina(ui->ateriaEdit, "ateria");
    asetaCenteina(ui->pidatysEdit, "pidatys");
    asetaCenteina(ui->elakeEdit, "elake");
    asetaCenteina(ui->tvredit, "tvr");
    asetaCenteina(ui->ayedit, "ay");
    asetaCenteina(ui->uoedit, "uo");
    asetaCenteina(ui->luontoisEdit, "luontois");
    asetaCenteina(ui->svedit, "sv");
}

void PalkkaApuri::teeReset()
{
    ui->tiliCombo->suodataTyypilla("(ARP|BS)");
    int vastatili = kp()->asetukset()->luku("PalkkaVastatili") ? kp()->asetukset()->luku("PalkkaVastatili") : kp()->tilit()->tiliTyypilla(TiliLaji::PANKKITILI).numero();
    ui->tiliCombo->valitseTili( vastatili  );


    QMap<QString,Euro> eurot;

    // Imported payroll (e.g. automatic batches) has rows without palkkakoodi:
    // the form cannot show them, and saving it would rebuild the rows as zeros.
    // Any row the form cannot represent (no code, or a code outside the form)
    // would be lost on save: read-only then.
    static const QSet<QString> lomakkeella = { "PA","PI","LK","LS","LU","LV","KM","PR","AT",
                                               "EP","EL","TV","AY","UO","SV","SB","MP" };
    bool kaikkiLomakkeella = true;
    QSet<QString> nahdyt;
    const auto kaikki = tosite()->viennit()->viennit();
    for(const auto& vienti : kaikki) {
        if( !lomakkeella.contains(vienti.palkkakoodi())) kaikkiLomakkeella = false;
        // One field per code: several rows with the same code would be merged into one on save
        if( nahdyt.contains(vienti.palkkakoodi())) kaikkiLomakkeella = false;
        nahdyt.insert(vienti.palkkakoodi());
    }
    // Storno / reversal: coded rows on the opposite side (e.g. PA on credit,
    // MP on debit). The form only builds forward vouchers -> read-only.
    static const QSet<QString> debetKoodit = { "PA","PI","LK","LS","LU","KM","PR","AT","SV" };
    static const QSet<QString> kreditKoodit = { "EP","EL","TV","AY","UO","LV","SB","MP" };
    for(const auto& vienti : kaikki) {
        const QString k = vienti.palkkakoodi();
        if( (debetKoodit.contains(k) && vienti.kreditEuro() != Euro::Zero) ||
            (kreditKoodit.contains(k) && vienti.debetEuro() != Euro::Zero) )
            kaikkiLomakkeella = false;
    }
    const bool erasta = tosite()->palkkaErasta();
    eiKoodeja_ = !kaikkiLomakkeella || erasta;
    setEnabled( !eiKoodeja_ );
    setToolTip( erasta ? tr("Tämä palkkatosite on luotu palkkamoduulissa. Muuta palkkaa palkkamoduulissa ja luo tosite uudelleen.")
              : eiKoodeja_ ? tr("Tämä palkkatosite on tuotu ilman palkkakoodeja. Tarkastele ja muokkaa sitä Viennit-välilehdellä.") : QString());

    // Päättely vain vanhoille tositteille, joissa ei ole yhtään koodia. Jos osalla
    // riveistä on koodi, koodittomat ovat tarkoituksella erillisiä (esim. lomapalkka-
    // jakson sotu-varaus) eikä niitä saa laskea kuukauden SV/ET/TT-kenttiin.
    bool joitainKoodeja = false;
    for( const auto& vienti : kaikki )
        if( !vienti.palkkakoodi().isEmpty() ) { joitainKoodeja = true; break; }
    QList<TositeVienti> kohdistamattomat;
    for(const auto& vienti : kaikki) {
        // Ilman koodia: päätellään tilistä, jotta lomake näyttää samat summat kuin viennit
        QString koodi = vienti.palkkakoodi();
        if( koodi.isEmpty() ) {
            if( !joitainKoodeja )
                koodi = paatteleKoodi(vienti, vastatili);
            if( koodi.isEmpty() ) {
                kohdistamattomat << vienti;
                continue;
            }
        }
        // Koodi, jolle lomakkeella ei ole kenttää (esim. työnantajan TyEL ET/TE,
        // työttömyysvakuutus TT/UE): näytetään luettelossa, ei pudoteta hiljaa
        if( koodi != QLatin1String("MP") && !lomakkeella.contains(koodi) ) {
            kohdistamattomat << vienti;
            continue;
        }
        // Same code may occur on several rows (e.g. MP split per employee): sum them
        eurot[koodi] += vienti.debetEuro() ? vienti.debetEuro() : vienti.kreditEuro();
        if( koodi == "MP" )
            ui->tiliCombo->valitseTili( vienti.tili() );
        if( vienti.kohdennus() != 0)
            ui->kohdennusCombo->valitseKohdennus(vienti.kohdennus());

    }

    // Ainoa kohdistamaton kredit-rivi ilman nettopalkkaa = maksettava nettopalkka
    // (palkkamoduuli voi kirjata sen palkkavelkatilille eikä vastatilille)
    if( !eurot.contains("MP") && !joitainKoodeja ) {
        int kreditRiveja = 0, indeksi = -1;
        for( int i = 0; i < kohdistamattomat.count(); i++ )
            if( kohdistamattomat.at(i).kreditEuro() != Euro::Zero && kohdistamattomat.at(i).palkkakoodi().isEmpty() ) { kreditRiveja++; indeksi = i; }
        // Vain pankki- tai eriteltävälle tasetilille (palkkavelka), ei esim.
        // määrittämättömälle työnantajamaksun velkatilille
        bool nettotili = false;
        if( kreditRiveja == 1 ) {
            const Tili* t = kp()->tilit()->tili(kohdistamattomat.at(indeksi).tili());
            nettotili = t && ( t->onko(TiliLaji::PANKKITILI) || t->eritellaankoTase() );
        }
        if( kreditRiveja == 1 && nettotili ) {
            const TositeVienti netto = kohdistamattomat.takeAt(indeksi);
            eurot["MP"] += netto.kreditEuro();
            ui->tiliCombo->valitseTili( netto.tili() );
        }
    }
    QStringList kohdistamatta;
    for( const TositeVienti& vienti : std::as_const(kohdistamattomat) ) {
        const Euro summa = vienti.debetEuro() ? vienti.debetEuro() : vienti.kreditEuro();
        kohdistamatta << QStringLiteral("%1 %2  %3%4").arg(vienti.palkkakoodi().isEmpty() ? QString::number(vienti.tili())
                                                                              : vienti.palkkakoodi() + QStringLiteral(" · ") + QString::number(vienti.tili()))
                         .arg(kp()->tilit()->tiliNumerolla(vienti.tili()).nimi(),
                              vienti.debetEuro() ? QString() : QStringLiteral("-"), summa.display(true));
    }

    // Lomakkeella ei ole SB-kenttää: tallennus kirjoittaa SB:n SV-kentästä.
    // Jos ne eroavat, tallennus muuttaisi summaa -> vain luku
    if( eurot.value("SB") != eurot.value("SV") && !eiKoodeja_ ) {
        eiKoodeja_ = true;
        setEnabled(false);
    }

    ui->palkkaEdit->setEuro(eurot.value("PA") );
    ui->palkkioEdit->setEuro(eurot.value("PI"));
    ui->lisaEdit->setEuro(eurot.value("LK"));
    ui->lomaEdit->setEuro(eurot.value("LS"));
    ui->luontoisEdit->setEuro(eurot.value("LU"));
    ui->kmEdit->setEuro(eurot.value("KM"));
    ui->paivarahaEdit->setEuro(eurot.value("PR"));
    ui->ateriaEdit->setEuro(eurot.value("AT"));
    ui->pidatysEdit->setEuro(eurot.value("EP"));
    ui->elakeEdit->setEuro(eurot.value("EL"));
    ui->tvredit->setEuro(eurot.value("TV"));
    ui->ayedit->setEuro(eurot.value("AY"));
    ui->uoedit->setEuro(eurot.value("UO"));
    ui->svedit->setEuro(eurot.value("SV"));
    ui->nettoLabel->setText( eurot.value("MP").display());
    if( kohdistusLabel_ ) {
        kohdistusLabel_->setText( kohdistamatta.isEmpty() ? QString()
            : tr("Näitä vientejä ei voitu sijoittaa lomakkeen kenttiin (katso Viennit-välilehti):") + QStringLiteral("\n") + kohdistamatta.join(QStringLiteral("\n")) );
        kohdistusLabel_->setVisible( !kohdistamatta.isEmpty() );
    }

    ui->kohdennusCombo->suodataPaivalla( tosite()->pvm() );
    ui->kohdennusLabel->setVisible( kp()->kohdennukset()->kohdennuksia() );
    ui->kohdennusCombo->setVisible( kp()->kohdennukset()->kohdennuksia());

}

bool PalkkaApuri::teeTositteelle()
{
    if( eiKoodeja_ )
        return true;   // keep the imported rows untouched
    QVariantList viennit;

    Euro brutto = ui->palkkaEdit->euro() +
            ui->palkkioEdit->euro() +
            ui->lisaEdit->euro() +
            ui->lomaEdit->euro();

    Euro vahennykset = ui->pidatysEdit->euro() +
            ui->elakeEdit->euro() +
            ui->tvredit->euro() +
            ui->ayedit->euro() +
            ui->uoedit->euro();

    Euro korvaukset = ui->kmEdit->euro() +
            ui->paivarahaEdit->euro() +
            ui->ateriaEdit->euro();


    Euro maksettavaa = brutto + korvaukset - vahennykset;
    kirjaa( viennit, QString(), 0, maksettavaa  , "Palkat", "MP");
    ui->nettoLabel->setText(maksettavaa.display());

    kirjaa( viennit, "PA", ui->palkkaEdit->euro(), 0, "Palkat");
    kirjaa( viennit, "PI", ui->palkkioEdit->euro(), 0, "Palkkiot");
    kirjaa( viennit, "LK", ui->lisaEdit->euro(), 0, "Lisät");
    kirjaa( viennit, "LS", ui->lomaEdit->euro(), 0, "Loma-ajan ja sos.palkat");


    kirjaa( viennit, "LU", ui->luontoisEdit->euro(), 0, "Luontoisedut");
    kirjaa( viennit, "LV", 0, ui->luontoisEdit->euro());

    kirjaa( viennit, "KM", ui->kmEdit->euro(), 0, "Km-korvaukset");
    kirjaa( viennit, "PR", ui->paivarahaEdit->euro(), 0, "Päivärahat");
    kirjaa( viennit, "AT", ui->ateriaEdit->euro(), 0, "Ateriakorvaukset");

    kirjaa( viennit, "EP", 0, ui->pidatysEdit->euro(), "Ennakonpidätys");
    kirjaa( viennit, "EL", 0, ui->elakeEdit->euro(), "Työntekijöiden eläkevakuutusmaksut");
    kirjaa( viennit, "TV", 0, ui->tvredit->euro(), "Työntekijöiden TVR-maksut");
    kirjaa( viennit, "AY", 0, ui->ayedit->euro(), "Ay-jäsenmaksut");
    kirjaa( viennit, "UO", 0, ui->uoedit->euro(), "Ulosottotilitykset");

    kirjaa( viennit, "SV", ui->svedit->euro(), 0, "Sairausvakuutusmaksu");
    kirjaa( viennit, "SB", 0, ui->svedit->euro(), "Sairausvakuutusmaksu");

    // Uudelleentallennus: rivit rakennetaan uudelleen, joten vanhan rivin id
    // ja täsmäytystiedot siirretään samalle palkkakoodille. Pilvi säilyttää
    // id:llisen rivin matchCoden; ilman id:tä rivi olisi uusi ja täsmäys katoaisi.
    {
        QHash<QString, TositeVienti> vanhat;
        for( const TositeVienti& v : tosite()->viennit()->viennit())
            if( !v.palkkakoodi().isEmpty() && v.id() && !vanhat.contains(v.palkkakoodi()))
                vanhat.insert(v.palkkakoodi(), v);
        for( QVariant& item : viennit) {
            QVariantMap m = item.toMap();
            const QString koodi = m.value("palkkakoodi").toString();
            if( !vanhat.contains(koodi)) continue;
            const TositeVienti& vanha = vanhat.value(koodi);
            // Tili vaihtui -> uusi rivi: vanhan tilin erä ja täsmäys eivät siirry
            if( vanha.tili() != m.value("tili").toInt()) continue;
            m.insert("id", vanha.id());
            for( const char* avain : { "matchCode", "matchReason", "specialMarker1" })
                if( vanha.contains(avain) && !m.contains(avain))
                    m.insert(avain, vanha.value(avain));
            // Olemassa oleva erä säilyy (maksun kuittaus ei saa irrota)
            if( vanha.contains("era"))
                m.insert("era", vanha.value("era"));
            item = m;
        }
    }
    tosite()->viennit()->asetaViennit(viennit);

    kp()->asetukset()->aseta("PalkkaVastatili", ui->tiliCombo->valittuTilinumero());

    return true;
}

void PalkkaApuri::kirjaa(QVariantList &lista, const QString &palkkakoodi, const Euro& debet, const Euro& kredit,
                         const QString& selite, const QString& tallennuskoodi)
{
    if( debet || kredit ) {
        TositeVienti vienti;
        vienti.setPvm( tosite()->pvm() );

        if( palkkakoodi.isNull())
            vienti.setTili( ui->tiliCombo->valittuTilinumero() );
        else
            vienti.setTili( palkkatilit_.value(palkkakoodi).toInt() );
        if( debet )
            vienti.setDebet( debet );
        else if( kredit)
            vienti.setKredit( kredit );

        // Maksettava nettopalkka eriteltävälle tilille avaa oman erän, jonka
        // pankin palkanmaksu kuittaa (kuten ostovelka)
        if( palkkakoodi.isNull() && kredit ) {
            const Tili* vastatili = kp()->tilit()->tili(vienti.tili());
            if( vastatili && vastatili->eritellaankoTase())
                vienti.setEra(-1);     // Kitsas::UUSI_ERA
        }

        if( kp()->tilit()->tiliNumerolla(vienti.tili()).tyyppi().onko(TiliLaji::TULOS))
            vienti.setKohdennus(ui->kohdennusCombo->kohdennus());

        QString riviselite;
        if( !selite.isEmpty()) {
            riviselite = selite;
            if( !tosite()->otsikko().isEmpty())
                riviselite.append(" / ");
        }
        riviselite.append( tosite()->otsikko() );
        vienti.setSelite(riviselite);
        vienti.setPalkkakoodi( tallennuskoodi.isEmpty() ? palkkakoodi : tallennuskoodi );

        lista.append(vienti);
    }
}
