#ifndef ALOITUSINFO_H
#define ALOITUSINFO_H

#include <QString>
#include <QVariantMap>
#include <QDate>

class AloitusInfo
{
public:
    AloitusInfo();
    AloitusInfo(const QVariantMap& map);
    AloitusInfo(const QString& luokka, const QString& otsikko, const QString& teksti,
                const QString& linkki = QString(), const QString kuva = QString(), const QString ohjelinkki = QString(),
                const QString id = QString());
    QString toHtml() const;

    QString notifyId() const { return notifyId_;}

protected:
    QString luokka_;
    QString otsikko_;
    QString teksti_;
    QString linkki_;
    QString kuva_;
    QString ohjelinkki_;
    QString notifyId_;

    // Uusi, jäsennelty ilmoitusmuoto (raakaa, ei-escapettua tekstiä --
    // AloitusInfo tekee itse HTML-escapen ja piirtää oman korttinsa).
    // titleText_ tyhjänä -> pudotaan vanhaan title/info-pohjaiseen
    // esitystapaan (esim. käsin kirjoitetut ilmoitukset).
    QString titleText_;
    QString text_;
    QString note_;
    // Uutisen julkaisu-/päivityspäivä (palvelimen "date"), näytetään ensimmäisellä rivillä
    QDate pvm_;

    QString vanhaHtml() const;
    QString uusiHtml() const;

};

#endif // ALOITUSINFO_H
