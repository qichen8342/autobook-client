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
#include "monikielinen.h"

#include <QJsonDocument>
#include <QRegularExpression>
#include "kielet.h"

Monikielinen::Monikielinen()
{

}

Monikielinen::Monikielinen(const QVariant &var)
{
    Monikielinen::aseta(var);
}

Monikielinen::Monikielinen(const QString &str)
{
    aseta(str);
}

void Monikielinen::aseta(const QVariant &var)
{
    tekstit_.clear();
    if( !var.toMap().isEmpty() ) {
        QMapIterator<QString,QVariant> iter(var.toMap());
        while( iter.hasNext()) {
            iter.next();
            if( iter.key().isUpper()) continue;
            tekstit_.insert( iter.key(), iter.value().toString());
        }
    } else if(!var.toString().isEmpty()) {
        tekstit_.insert("fi", var.toString());
    }
}

void Monikielinen::aseta(const QString &nimi, const QString &kieli)
{
    if( nimi.isEmpty())
        tekstit_.remove(kieli);
    else
        tekstit_.insert(kieli, nimi);
}

void Monikielinen::aseta(const Monikielinen &kielinen)
{
    tekstit_ = kielinen.tekstit_;
}

void Monikielinen::aseta(const QString &str)
{
    QJsonDocument doc = QJsonDocument::fromJson( str.toUtf8() );
    if( doc.isEmpty() && !str.isEmpty()) {
        tekstit_.insert("fi", str);
    } else {
        Monikielinen::aseta( doc.toVariant());
    }
}

QString Monikielinen::teksti(const QString &kieli) const
{
    // 目标语言：优先使用参数，其次使用 UI 当前语言
    QString langFull = kieli;
    if (langFull.isEmpty() && Kielet::instanssi()) {
        langFull = Kielet::instanssi()->nykyinen();   // 例如 zh_CN / fi / en_US
    }
    const QString langBase = langFull.left(2).toLower(); // 例如 zh / fi / en

    auto pick = [&](const QString& key) -> QString {
        return tekstit_.contains(key) ? tekstit_.value(key) : QString();
    };

    // 优先匹配完整码；对 zh_CN 特判映射到 zh
    if (!langFull.isEmpty()) {
        if (langFull.compare(QStringLiteral("zh_CN"), Qt::CaseInsensitive) == 0) {
            if (const QString s = pick(QStringLiteral("zh")); !s.isEmpty()) return s;
        } else {
            if (const QString s = pick(langFull); !s.isEmpty()) return s;
        }
    }

    // 其次匹配基础码（zh / en / fi …）
    if (!langBase.isEmpty()) {
        if (const QString s = pick(langBase); !s.isEmpty()) return s;
    }

    // 常见回退：英文 → 芬兰文
    if (const QString s = pick(QStringLiteral("en")); !s.isEmpty()) return s;
    if (const QString s = pick(QStringLiteral("fi")); !s.isEmpty()) return s;

    // 某些旧数据用 "text" 字段
    if (const QString s = pick(QStringLiteral("text")); !s.isEmpty()) return s;

    // 最后兜底：返回任意一个已存在的值
    if (!tekstit_.isEmpty())
        return tekstit_.first();

    return QString();
}

QString Monikielinen::kaannos(const QString &kieli) const
{
    return tekstit_.value(kieli);
}

QVariantMap Monikielinen::map() const
{
    QVariantMap out;
    QMapIterator<QString,QString> iter(tekstit_);
    while( iter.hasNext()) {
        iter.next();
        out.insert( iter.key(), iter.value());
    }
    return out;
}

QString Monikielinen::toString() const
{
    QJsonDocument doc = QJsonDocument::fromVariant(map());
    return QString::fromUtf8(doc.toJson(QJsonDocument::Compact));
}

namespace {
QString normalisoiKieli(QString kieli)
{
    kieli = kieli.trimmed().toLower();
    if( kieli == QLatin1String("cn") || kieli.startsWith(QLatin1String("zh")) )
        return QStringLiteral("zh");
    return kieli.left(2);
}
}

bool Monikielinen::jasenna(const QString &syote, Monikielinen &kohde)
{
    // kieli="teksti" -parit puolipisteellä erotettuna; teksti voi sisältää ;-merkin
    // Eri näppäimistöjen merkit: erotin ; ； ؛(persia), sijoitus = : ： ＝,
    // lainausmerkit " “ ” „ « » ＂ 「 」 (ei heittomerkkiä ', joka esiintyy nimissä)
    static const QRegularExpression pari(QStringLiteral(
        R"re(\s*([A-Za-z]{2}(?:[_-][A-Za-z]{2})?)\s*[=:：＝]\s*["“”„«»＂「」]([^"“”„«»＂「」]*)["“”„«»＂「」]\s*[;；؛]?)re"));
    static const QRegularExpression koko(QStringLiteral(
        R"re(^(\s*[A-Za-z]{2}(?:[_-][A-Za-z]{2})?\s*[=:：＝]\s*["“”„«»＂「」][^"“”„«»＂「」]*["“”„«»＂「」]\s*[;；؛]?)+\s*$)re"));
    if( !koko.match(syote).hasMatch() )
        return false;
    auto it = pari.globalMatch(syote);
    while( it.hasNext() ) {
        const auto m = it.next();
        kohde.aseta(m.captured(2).trimmed(), normalisoiKieli(m.captured(1)));
    }
    return true;
}

QString Monikielinen::valitse(const QString &syote, const QString &kieli)
{
    Monikielinen kielet;
    if( !jasenna(syote, kielet) )
        return syote;       // tavallinen teksti kaikille kielille
    const QString k = normalisoiKieli(kieli);
    if( !kielet.kaannos(k).isEmpty() ) return kielet.kaannos(k);
    if( !kielet.kaannos("fi").isEmpty() ) return kielet.kaannos("fi");
    return kielet.tekstit_.isEmpty() ? QString() : kielet.tekstit_.first();
}
