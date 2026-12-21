#ifndef VEROVARMENNETILA_H
#define VEROVARMENNETILA_H

#include <QObject>
#include <QDateTime>

class VeroVarmenneTila : public QObject
{
    Q_OBJECT
public:
    explicit VeroVarmenneTila(QObject *parent = nullptr);

    void paivita();
    void tyhjenna();

    void set(const QVariantMap& map);
    QString toString() const;

    QString status() const { return status_;}
    QString errorCode() const { return errorCode_;}
    QDateTime statusTime() const { return statusTime_;}
    bool isValid() const { return status_ == "OK" || status_ == "OF";}
    QString statusText() const { return statusText_;}
    QString errorText() const { return errorText_;}
    QString hintText() const { return hintText_;}
    // Palvelin päättelee ympäristön sidotusta varmenteesta: testivarmenteella
    // kirjanpito on testiympäristössä ja vain luku -tilassa
    bool testiYmparisto() const { return environment_ == QStringLiteral("test"); }

    QString information() const;

signals:
    void paivitetty();
    void kaytossa();

protected:
    void tilaSaapuu(QVariant* data);

protected:
    QString status_;
    QString errorCode_;
    QDateTime statusTime_;
    QString officeName_;
    QString officeBid_;
    QString statusText_;
    QString errorText_;
    QString hintText_;
    QString environment_;
};

#endif // VEROVARMENNETILA_H
