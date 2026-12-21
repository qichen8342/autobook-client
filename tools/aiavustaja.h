#ifndef AIAVUSTAJA_H
#define AIAVUSTAJA_H

#include <QObject>
#include <QVariantMap>
#include <QDateTime>
#include <QPoint>
#include <QPointer>
#include <functional>

class QWebEngineView;
class QNetworkAccessManager;
class QNetworkReply;
class QWidget;

/**
 * @brief AI-avustaja AutoBookin sisällä (korvaa erillisen Electron-ohjelman)
 *
 * Kaksi kehyksetöntä, läpinäkyvää ja aina päällimmäisenä olevaa ikkunaa:
 * kelluva pallo ja keskustelupaneeli. Ikkunoissa näytetään samat
 * autobook-assistant/src/renderer -sivut kuin Electron-versiossa, ja
 * sivuille tarjotaan sama window.assistant -rajapinta QWebChannelin kautta.
 */
class AiAvustaja : public QObject
{
    Q_OBJECT
public:
    explicit AiAvustaja(QWidget* paaikkuna);
    ~AiAvustaja() override;

    // Electron-version ohjauskomennot (show/hide/toggle/quit/language)
    void nayta();
    void piilota();
    void vaihda();
    void lopeta();
    void asetaKieli(const QString& kieli);

    // Sivujen window.assistant -kutsut: tunnus > 0 odottaa vastausta
    Q_INVOKABLE void kutsu(int tunnus, const QString& nimi, const QVariant& arg);

    // Nykyisen näkymän ohjesivu (esim. "laskutus/ryhmat"), lähetetään
    // kysymyksen mukana ui_context-tietona ohjetietokannan hakua varten
    void asetaSivunNimi(std::function<QString()> sivunNimi) { sivunNimi_ = sivunNimi; }

signals:
    void vastaus(int tunnus, const QVariant& tulos);
    void kieliVaihtui(const QString& kieli);

private:
    void luoIkkunat();
    QWebEngineView* luoIkkuna(const QString& sivu, const QSize& koko, const QPoint& paikka);

    void vastaa(int tunnus, const QVariant& tulos);
    QVariantMap tokenTiedot() const;
    QVariantMap kayttajaTiedot() const;
    bool pilviKirjanpito() const;
    bool paikallinenKirjanpito() const;
    QString pohjaOsoite() const;

    void tarkastaToken(int tunnus);
    void haeKrediitit(int tunnus);
    void kysy(int tunnus, const QVariantMap& data);
    void lahetaKysymys(int tunnus, const QVariantMap& runko, bool uusittu);
    void keskustelut(int tunnus, const QString& nimi, const QVariant& arg);
    void lataaTiedosto(int tunnus, const QVariantMap& kuvaus);
    QVariantMap ohjeKonteksti() const;
    void haeOhjeista(int tunnus, const QString& kysymys);
    void ohjeVastaus(int tunnus, const QString& kysymys);
    QVariantMap kaappaa() const;
    void nollaaKeskustelu();
    void itsetesti();

    static QString normalisoiKieli(const QString& kieli);

    QPointer<QWidget> paaikkuna_;
    QWebEngineView* pallo_ = nullptr;
    QWebEngineView* paneeli_ = nullptr;
    QNetworkAccessManager* verkko_;

    QString kieli_ = QStringLiteral("fi");
    std::function<QString()> sivunNimi_;
    QPoint raahausSiirtyma_;
    QPoint raahausAlku_;
    bool raahataan_ = false;

    // Keskustelu elää vain ohjelman muistissa, kuten Electron-versiossa
    QVariantList historia_;
    QString keskusteluId_ = QStringLiteral("new");
    int keskustelunPilvi_ = 0;

    QString jarjestelmaKehote_;
    int kehotteenPilvi_ = 0;
    QDateTime kehoteHaettu_;
};

#endif // AIAVUSTAJA_H
