#ifndef ALVKAUDET_H
#define ALVKAUDET_H

#include <QObject>
#include <QDate>

class AlvKausi {
public:
    enum IlmoitusTila { PUUTTUVA, KASITELTY, KASITTELYSSA, ARVIOITU, ERAANTYNYT, EIKAUTTA  };
    enum KaudenPituus { KUUKAUSI, NELJANNES, VUOSI, EITIEDOSSA };
    // Palvelimen "Phase": ilmoitettu / päättynyt ja ilmoitettava / kesken
    enum Vaihe { VAIHETUNTEMATON, ILMOITETTU, ILMOITETTAVA, TULEVA };

    AlvKausi();
    AlvKausi(const QVariantMap &map);

    QDate alkupvm() const { return alkupvm_;}
    QDate loppupvm() const { return loppupvm_;}
    QDate erapvm() const { return erapvm_;}
    IlmoitusTila tila() const { return tila_;}
    KaudenPituus pituus() const { return pituus_;}
    Vaihe vaihe() const { return vaihe_;}
    // Kausi on vielä kesken (ei voi ilmoittaa ennen kauden päättymistä)
    bool tuleva() const { return vaihe_ == TULEVA; }
    // Kausi perustuu Verohallinnon tietoon (Source "vero", tai "derived"
    // ilman SourceReasonia = johdettu Verohallinnon viimeisen kauden
    // Frequencysta). "settings" ja "derived"+"vero_empty" tulevat kirjanpidon
    // asetuksista, eikä niitä ole vahvistettu Verohallinnosta.
    bool verottajalta() const { return verottajalta_; }
    QString tilaInfo() const;

protected:
    QDate alkupvm_;
    QDate loppupvm_;
    QDate erapvm_;
    IlmoitusTila tila_;
    KaudenPituus pituus_ = EITIEDOSSA;
    Vaihe vaihe_ = VAIHETUNTEMATON;
    bool verottajalta_ = false;
};


class AlvKaudet : public QObject
{
    Q_OBJECT
public:
    enum VarmenneTila { EIKAYTOSSA, OK, VIRHE };

    explicit AlvKaudet(QObject *parent = nullptr);

    void haeKaudet();
    void tyhjenna();

    AlvKausi kausi(const QDate& date) const;
    QList<AlvKausi> kaudet() const;
    bool onko();
    QString virhe() const;

    static bool descSort(const AlvKausi &a, const AlvKausi& b);
    // Vuodet, joilta kaudet haetaan (/info/periods/<vuosi>); aina äärellinen
    // Verohallinnon viitenumerot asetuksiin (korvaa käsin syötetyn)
    void haeViitteet();
    static QList<int> haettavatVuodet(const QDate& tilitPaatetty, const QDate& alvAlkaa, const QDate& tanaan);
    bool alvIlmoitusKaytossa() const { return varmenneTila == OK;}

signals:
    void haettu();

protected:
    void saapuu(QVariant* data);
    // Split out of haeKaudet() so a test can exercise the failure path
    // directly with a fake KpKysely instead of a real network request.
    void virheJalkeenHaku(class KpKysely* kysely);
    // Kauden pituusasetus Verohallinnon tiedon mukaiseksi (+ ilmoitus muutoksesta)
    void synkronoiAsetus();

    QList<AlvKausi> kaudet_;
    int haussa_ = 0;
    // Kasvaa jokaisella haeKaudet()-kutsulla; vanhan haun vastaukset ohitetaan
    int hakuEra_ = 0;

private:
    QString errorCode_;
    VarmenneTila varmenneTila = EIKAYTOSSA;

};

#endif // ALVKAUDET_H
