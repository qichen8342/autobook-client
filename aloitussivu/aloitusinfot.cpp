#include "aloitusinfot.h"
#include <utility>
#include <QCoreApplication>

AloitusInfot::AloitusInfot()
{

}

QString AloitusInfot::toHtml() const
{
    QString txt;
    if( tarkistettu_.isValid() && !infot_.isEmpty())
        txt.append("<div class=abnote>" +
                   QCoreApplication::translate("Kirjanpito", "Uutiset tarkistettu %1")
                       .arg(tarkistettu_.toLocalTime().toString("dd.MM.yyyy hh:mm")) +
                   "</div>");
    for( const auto& info : std::as_const(infot_)) {
        txt.append(info.toHtml());
    }
    return txt;
}

void AloitusInfot::info(const QString &luokka, const QString &otsikko, const QString &teksti, const QString &linkki, const QString kuva, const QString ohjelinkki, const QString& id)
{
    infot_.append( AloitusInfo(luokka, otsikko, teksti, linkki, kuva, ohjelinkki, id));
}

void AloitusInfot::clear()
{
    infot_.clear();
    tarkistettu_ = QDateTime();
}

void AloitusInfot::poistaNotify(const QString& notifyId)
{
    for(int i=0; i < infot_.count(); i++) {
        if( infot_.at(i).notifyId() == notifyId) {
            infot_.removeAt(i);
            return;
        }
    }
}

void AloitusInfot::asetaInfot(const QVariantList &data)
{
    infot_.clear();
    for(const auto& item : std::as_const(data)) {
        infot_.append(AloitusInfo(item.toMap()));
    }
}
