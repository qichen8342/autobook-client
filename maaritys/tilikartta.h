#ifndef MAARITYS_TILIKARTTA_H
#define MAARITYS_TILIKARTTA_H

#include <QObject>
#include <QHash>
#include <QString>
#include "kieli/monikielinen.h"

class Tilikartta : public QObject {
    Q_OBJECT
public:
    static Tilikartta* instanssi();

    QString nimiFor(int tiliNumero, const QString& lang) const;
    QString nimiFor(int tiliNumero) const;  // 声明即可，实现在 .cpp

public slots:
    void rebuildIndex();
    void clear();

signals:
    void nimiKarttaPaivittyi();

private:
    explicit Tilikartta(QObject* parent = nullptr);
    void ensureBuilt() const;

private:
    mutable bool built_ = false;
    mutable QHash<int, Monikielinen> tiliNimet_;
};

#endif // MAARITYS_TILIKARTTA_H
