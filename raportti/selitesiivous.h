#ifndef SELITESIIVOUS_H
#define SELITESIIVOUS_H

#include <QString>
#include <QStringList>
#include <QCoreApplication>

/**
 * @brief Poistaa vientien selitteesta ulkopuolisen tuonti-/tiliointi-
 * jarjestelman (nk. ABK) sinne jattamat tekniset segmentit (mm. PASS/FAIL-
 * tulokset, validointiraportit, ABK_DUPMETA[...]-tunnisteen ja koneellisen
 * tarkistuksen avainsanat), jotka eivat ole kayttajalle tarkoitettua
 * tekstia -- mutta jattaa pankin tiliotteelta tulleen kohdistustiedon
 * ("Pankki: ...") ja kaiken muun (esim. "Vähennettävä ALV xx %",
 * "Verohallinnon palautuksen korko") paikalleen.
 *
 * Tama on TARKOITUKSELLA "musta lista", ei "valkoinen lista": kasin
 * kirjoitetut, kumppanittomat selitteet (esim. palkka-, jaksotus- ja
 * verokirjaukset paivakirjassa/paakirjassa) EIVAT saa hukkua, koska niissa
 * selite on usein ainoa kuvaava teksti koko viennille. Selite, jossa ei ole
 * yhtaan tunnistettua teknista segmenttia, palautuu koskemattomana.
 *
 * Selite on koottu " | "-erottimella peratyista segmenteista. Tekninen
 * kohdistustieto ("Pankki: ...") on tyypillisesti lisatty aivan loppuun
 * teknisten segmenttien JALKEEN, joten koko loppuosaa ei voi vain katkaista
 * pois -- siksi selite pilkotaan segmentteihin, jokainen segmentti
 * tarkistetaan erikseen mustaa listaa vasten, ja vain tunnetut segmentit
 * poistetaan; loput (mukaan lukien "Pankki: ...") liitetaan takaisin yhteen.
 *
 * Lahde/tarkistuslista (taustajarjestelman ilmoittama, syyskuu 2026):
 * A. PASS|/FAIL|-alkuiset (tai pelkka "PASS"/"FAIL") segmentit --
 *    tuonnin luokittelutulos + mahdolliset DUPLICATE/kumppani/tuotenimet.
 * B. Tositteen/dokumentin validointisegmentti ("<otsikko>:<tulos>,
 *    differenssi=0.00, virherivit=0"), otsikko kielesta riippuen.
 * C. Tilin validointisegmentti (vain vanhassa datassa), otsikko kielesta
 *    riippuen.
 * D. ABK_DUPMETA[...]-tunniste (laskujen tuplatarkistukseen ja
 *    pankkitiliotteiden kohdistukseen kaytetty -- katso HUOM alla).
 * E. Koneellisen tarkistuksen avainsanasegmentit -- TAsmalleen taustan
 *    ilmoittama 26 avainta (tai "*_bill_settlement"-paatteinen avain),
 *    segmentin koko sisaltona tai "avain:lisatieto"-muodossa. EI yleista
 *    regexia, jottei kasin kirjoitettu alaviivainen sana (esim. "test_entry")
 *    tule vahingossa poistetuksi.
 *
 * Lisaksi: CSV-tuonnin lisaama toistuva "<kumppani> : "-etuliite (sama nimi
 * kuin kumppani-sarakkeessa, F:\cloud\routes\addons_ui.py:639) poistetaan
 * VAIN kun se on selitteen alussa ja sita seuraa valittomasti PASS|/FAIL|
 * -- muissa tapauksissa etuliitetta ei kosketa, koska emme voi olla varmoja
 * ettei se ole osa aitoa, kasin kirjoitettua selitetta.
 *
 * HUOM: tama funktio on tarkoitettu VAIN nayttoarvoihin (raportit, mallien
 * Qt::DisplayRole tms.) -- alkuperaista, siivoamatonta selitetta pitaa
 * kayttaa edelleen kaikkialla missa dataa tallennetaan, muokataan,
 * lahetetaan tai viedaan (esim. mallien MapRooli/eraMap()-tyyppiset "raaka
 * data" -kanavat): ABK_DUPMETA-sisaltoa kaytetaan taustajarjestelmassa mm.
 * laskujen tuplatarkistukseen ja pankkitiliotteiden kohdistukseen, eika
 * sita siksi saa poistaa tietokannasta tai viennista/exportista.
 *
 * Laajenna listoja sita mukaa kun taustajarjestelma ilmoittaa uusista
 * selitteeseen kirjoitettavista merkinnoista.
 *
 * @param selite Alkuperainen, siivoamaton selite.
 * @param kumppani Vientiin liittyvan kumppanin nimi (valinnainen). Annetaan
 * jotta CSV-tuonnin toistava "<kumppani> : "-etuliite voidaan tunnistaa ja
 * poistaa kun se edeltaa valittomasti PASS|/FAIL|-segmenttia.
 * @param specialMarker1 Vientikohtainen "ABK_MK1"/"specialMarker1"-lippu
 * (taustajarjestelman ilmoittama, arvo "SM1" tai tyhja/puuttuu) -- kun
 * arvo on "SM1", vienti on merkitty niin, ettei sita oteta mukaan
 * automaattiseen pankin tiliotteen kohdistukseen. Jotta jokaisesta
 * viennille nayteta merkinta kun lippu on asetettu (omana segmenttinaan).
 * Useimmilla vienneilla ei ole "Pankki: ..."-tietoa eika tata lippua --
 * se on normaalia (esim. kulukirjaus, alv-vienti, kasin tehty tosite),
 * eika kumpaakaan silloin lisata.
 */
inline QString siivoaSelite(const QString& selite, const QString& kumppani = QString(),
                             const QString& specialMarker1 = QString(),
                             const QString& kieli = QString())
{
    // A/B/C/D: segmentin ALKU riittaa tunnisteeksi.
    static const QStringList TEKNISET_ALUT = {
        // A
        QStringLiteral("PASS|"), QStringLiteral("FAIL|"),
        // B: tositteen/dokumentin validointi
        QStringLiteral("单据校验"),
        QStringLiteral("Document Validation"),
        QStringLiteral("Dokumenttitarkistus"),
        QStringLiteral("Dokumentvalidering"),
        QStringLiteral("Проверка документа"),
        QStringLiteral("Dokumendi valideerimine"),
        QStringLiteral("Belge doğrulaması"),
        QStringLiteral("การตรวจสอบเอกสาร"),
        // C: tilin validointi (vanha data)
        QStringLiteral("科目校验"),
        QStringLiteral("Account Validation"),
        QStringLiteral("Tilitarkistus"),
        QStringLiteral("Kontovalidering"),
        QStringLiteral("Проверка счетов"),
        QStringLiteral("Kontode valideerimine"),
        QStringLiteral("Hesap doğrulaması"),
        QStringLiteral("اعتبارسنجی حساب"),
        QStringLiteral("การตรวจสอบบัญชี"),
        // D
        QStringLiteral("ABK_DUPMETA["),
    };

    // E: taustan ilmoittamat, tasmalleen nama avaimet (segmentti == avain
    // tai segmentti alkaa "avain:"illa). "_bill_settlement"-paatteiset
    // avaimet tunnistetaan erikseen paatteesta.
    static const QStringList KONETARKISTUS_AVAIMET = {
        QStringLiteral("receipt_adjustments_assigned"),
        QStringLiteral("receipt_adjustments_collapsed"),
        QStringLiteral("receipt_adjustments_preserved"),
        QStringLiteral("receipt_same_name_merged"),
        QStringLiteral("line_amount_extraction_failed"),
        QStringLiteral("line_amount_inferred"),
        QStringLiteral("line_vat_rate_mismatch"),
        QStringLiteral("receipt_vat_groups_inferred"),
        QStringLiteral("invoice_vat_groups_inferred"),
        QStringLiteral("invoice_amount_inferred"),
        QStringLiteral("line_item_count_mismatch"),
        QStringLiteral("line_item_count_under_target"),
        QStringLiteral("receipt_visible_rows_uncovered"),
        QStringLiteral("receipt_visible_rows_resolved"),
        QStringLiteral("receipt_unresolved_product_rows"),
        QStringLiteral("receipt_unresolved_discount_rows"),
        QStringLiteral("receipt_unresolved_item_ranges"),
        QStringLiteral("invoice_vat_group_mismatch"),
        QStringLiteral("receipt_date_out_of_window"),
        QStringLiteral("reference_number_moved_from_invoice_id"),
        QStringLiteral("invoice_amount_extraction_failed"),
        QStringLiteral("invoice_amount_validation_failed"),
        QStringLiteral("invoice_vat_footer_rate_aligned"),
        QStringLiteral("missing_posting_rows_review_required"),
        QStringLiteral("support_only_receipt_non_posting"),
        QStringLiteral("ai_classification_incomplete_used_review_fallback_account"),
    };

    auto onKoneellinenTarkistus = [](const QString& segmentti) {
        for( const QString& avain : KONETARKISTUS_AVAIMET) {
            if( segmentti == avain || segmentti.startsWith(avain + QStringLiteral(":")))
                return true;
        }
        // "*_bill_settlement": paate riittaa, mahdollisen ":lisatieto"-osan
        // kanssa tai ilman.
        const QString ilmanLisatietoa = segmentti.section(QChar(':'), 0, 0);
        return ilmanLisatietoa.endsWith(QStringLiteral("_bill_settlement"));
    };

    QString kasiteltava = selite;
    // CSV-tuonnin "<kumppani> : "-etuliite, vain kun sita seuraa
    // valittomasti PASS|/FAIL|.
    if( !kumppani.isEmpty()) {
        const QString etuliite = kumppani + QStringLiteral(" : ");
        if( kasiteltava.startsWith(etuliite)) {
            const QString loppuosa = kasiteltava.mid(etuliite.length());
            if( loppuosa.startsWith(QStringLiteral("PASS|")) || loppuosa.startsWith(QStringLiteral("FAIL|")) ||
                loppuosa == QStringLiteral("PASS") || loppuosa == QStringLiteral("FAIL"))
                kasiteltava = loppuosa;
        }
    }

    // Putken rivinumeroetuliite "<numero> : ", samoin vain kun sita seuraa
    // PASS|/FAIL| (esim. "2 : PASS|Epassi|Gross").
    {
        const int erotin = kasiteltava.indexOf(QStringLiteral(" : "));
        if( erotin > 0) {
            bool numero = false;
            kasiteltava.left(erotin).toInt(&numero);
            const QString loppuosa = kasiteltava.mid(erotin + 3);
            if( numero && ( loppuosa.startsWith(QStringLiteral("PASS|")) || loppuosa.startsWith(QStringLiteral("FAIL|")) ||
                            loppuosa == QStringLiteral("PASS") || loppuosa == QStringLiteral("FAIL")))
                kasiteltava = loppuosa;
        }
    }

    // Putken tuotesegmentit: "items:<alkuperäiset>" ja valinnainen
    // "items[<kieli>]:<käännös (alkuperäinen); ...>". Selitteessä on vain
    // alkuperäinen ja yksi käännös: käännös näytetään, kun sen kieli on
    // raportin/käyttöliittymän kieli (kieli), muuten alkuperäiset (yleensä
    // suomeksi). Kielikoodit: en, es, et, fa, fi, ru, sv, th, tr, zh.
    auto samaKieli = [&kieli](const QString& koodi) {
        if( kieli.isEmpty())
            return false;
        auto perus = [](const QString& k) {
            return k.toLower().replace(QChar('_'), QChar('-')).section(QChar('-'), 0, 0);
        };
        return perus(kieli) == perus(koodi);
    };
    QString tuotteetAlkuperainen;
    QString tuotteetKielella;
    int tuotteidenPaikka = -1;

    QString tulos;
    QStringList sailytettavat;
    const QStringList segmentit = kasiteltava.split(QStringLiteral(" | "));
    for( const QString& raakaSegmentti : segmentit) {
        const QString segmentti = raakaSegmentti.trimmed();
        if( segmentti.isEmpty())
            continue;

        if( segmentti.startsWith(QStringLiteral("items:"))) {
            tuotteetAlkuperainen = segmentti.mid(6).trimmed();
            if( tuotteidenPaikka < 0) tuotteidenPaikka = sailytettavat.count();
            continue;
        }
        if( segmentti.startsWith(QStringLiteral("items["))) {
            const int loppu = segmentti.indexOf(QStringLiteral("]:"));
            if( loppu > 6 ) {
                if( samaKieli(segmentti.mid(6, loppu - 6)))
                    tuotteetKielella = segmentti.mid(loppu + 2).trimmed();
                if( tuotteidenPaikka < 0) tuotteidenPaikka = sailytettavat.count();
                continue;
            }
        }

        bool tekninen = onKoneellinenTarkistus(segmentti) ||
                        segmentti == QStringLiteral("PASS") || segmentti == QStringLiteral("FAIL");
        for( const QString& alku : TEKNISET_ALUT) {
            if( tekninen)
                break;
            tekninen = segmentti.startsWith(alku);
        }
        if( !tekninen)
            sailytettavat.append(segmentti);
    }
    const QString tuotteet = tuotteetKielella.isEmpty() ? tuotteetAlkuperainen : tuotteetKielella;
    if( !tuotteet.isEmpty())
        sailytettavat.insert(tuotteidenPaikka, tuotteet);
    tulos = sailytettavat.join(QStringLiteral(" | "));

    // Lisataan VAIN kun lippu on nimenomaan "SM1" -- useimmilla vienneilla
    // ei ole taman enempaa kuin "Pankki: ..."-tietoakaan, eika se ole virhe.
    if( specialMarker1.trimmed().compare(QStringLiteral("SM1"), Qt::CaseInsensitive) == 0) {
        const QString merkinta = QCoreApplication::translate(
                    "SeliteSiivous", "Ei oteta mukaan pankin täsmäytykseen");
        tulos = tulos.isEmpty() ? merkinta : tulos + QStringLiteral(" | ") + merkinta;
    }

    return tulos;
}

/**
 * @brief Katkaisee pitkan nayttoarvon "..."-paatteella. Pankin tiliotteelta
 * tuodut selitteet voivat olla satoja merkkeja pitkia, yhteen riviin
 * liitettyja tapahtumaerittelyja (ei rivinvaihtoja) -- nama tukkivat
 * raportin rivin kokonaan luettavuuden kustannuksella.
 *
 * TARKOITUKSELLA ERILLINEN siivoaSelite():sta: tata kutsutaan vasta
 * lopullisen nayttoarvon (esim. yhdistaKumppaniJaSelite():n tuloksen)
 * paalla, ei koskaan siivoaSelite():n sisalla -- siivoaSelite() palauttaa
 * aina taydellisen siivotun selitteen, jota kaytetaan myos mm. testeissa
 * tarkan sisallon vertailuun.
 */
inline QString katkaiseNayttoon(const QString& teksti, int enimmaispituus = 80)
{
    if( teksti.length() <= enimmaispituus)
        return teksti;
    return teksti.left(enimmaispituus).trimmed() + QStringLiteral("...");
}

/**
 * @brief Yhdistaa kumppanin nimen ja (jo siivotun) selitteen yhdeksi
 * nayttoarvoksi "Kumppani: selite" -muodossa, kumppanin nimi aina
 * ensimmaisena -- ilman tata kumppani ja selite korvasivat toisensa
 * (tyhja selite -> pelkka kumppani, muuten pelkka selite), jolloin
 * esim. pankista tuodun viennin selitteen takana oleva vastapuoli jai
 * kayttajalta nakymattomiin aina kun viennilla oli muutakin selitetta.
 *
 * Ei toisteta kumppanin nimea jos se on jo sama kuin selite (tai selite
 * tyhja, tai kumppani tyhja) -- vain yksi kappale samaa tietoa riville.
 *
 * @param kumppani Vientiin liittyvan kumppanin nimi (voi olla tyhja).
 * @param selite Nayttoon tarkoitettu, jo siivoaSelite():lla kasitelty selite.
 */
inline QString yhdistaKumppaniJaSelite(const QString& kumppani, const QString& selite)
{
    if( kumppani.isEmpty() || kumppani == selite)
        return selite;
    if( selite.isEmpty())
        return kumppani;
    return kumppani + QStringLiteral(": ") + selite;
}

#endif // SELITESIIVOUS_H
