#include "maaritys/tilikartta.h"
#include <QFile>
#include <QJsonDocument>
#include <QVariant>
#include <QDebug>
#include "db/kirjanpito.h"
#include "db/asetusmodel.h"

Tilikartta* Tilikartta::instanssi() {
    static Tilikartta s;
    return &s;
}

Tilikartta::Tilikartta(QObject* parent) : QObject(parent) {}

QString Tilikartta::nimiFor(int tiliNumero, const QString& lang) const {
    ensureBuilt();
    const auto it = tiliNimet_.constFind(tiliNumero);
    if (it == tiliNimet_.cend()) return {};
    const Monikielinen& mk = it.value();
    QString s = mk.teksti(lang);
    if (s.isEmpty()) s = mk.teksti(QStringLiteral("fi"));
    return s;
}

void Tilikartta::rebuildIndex() {
    tiliNimet_.clear();

    const QString karttaKey = kp()->asetukset()->asetus(AsetusModel::VakioTilikartta);
    const QString polku = QString(":/tilikartat/%1.kitsaskartta").arg(karttaKey);

    QFile file(polku);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "[Tilikartta] open failed:" << polku;
        built_ = true;
        emit nimiKarttaPaivittyi();
        return;
    }

    const auto doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        qWarning() << "[Tilikartta] invalid JSON";
        built_ = true;
        emit nimiKarttaPaivittyi();
        return;
    }

    const QVariantMap root = doc.toVariant().toMap();
    const QVariantList tilit = root.value(QStringLiteral("tilit")).toList();

    for (const QVariant& v : tilit) {
        const QVariantMap m = v.toMap();
        const int numero = m.value(QStringLiteral("numero")).toInt();
        if (numero <= 0)
            continue;

        Monikielinen mk;
        const QVariant vNimi = m.value(QStringLiteral("nimi"));

        if (vNimi.canConvert<QVariantMap>()) {
            const QVariantMap nimiMap = vNimi.toMap();
            mk.aseta(nimiMap.value(QStringLiteral("fi")).toString(), QStringLiteral("fi"));
            mk.aseta(nimiMap.value(QStringLiteral("sv")).toString(), QStringLiteral("sv"));
            mk.aseta(nimiMap.value(QStringLiteral("en")).toString(), QStringLiteral("en"));
            mk.aseta(nimiMap.value(QStringLiteral("zh")).toString(), QStringLiteral("zh"));
        } else {
            // 旧版 kitsaskartta：仅单语言字符串（默认芬兰语）
            mk.aseta(vNimi.toString(), QStringLiteral("fi"));
        }

        tiliNimet_.insert(numero, mk);
    }

    built_ = true;
    emit nimiKarttaPaivittyi();
}

void Tilikartta::clear() {
    tiliNimet_.clear();
    built_ = false;
    emit nimiKarttaPaivittyi();
}

void Tilikartta::ensureBuilt() const {
    if (built_) return;
    const_cast<Tilikartta*>(this)->rebuildIndex();
}
