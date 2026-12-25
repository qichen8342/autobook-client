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
#include "tositetyyppimodel.h"
#include "db/kirjanpito.h"

#include <QJsonDocument>
#include <QObject>              // QT_TR_NOOP
#include <QCoreApplication>     // QCoreApplication::translate
#include "kieli/kielet.h"

// ---------------------- 小工具：用固定 context 做 tr ----------------------
static inline QString trTypeKey(const QString& key)
{
    // context 选用本类名，已用 QT_TR_NOOP 标注源文案，lupdate 会提取
    // Voucher types are dynamic model data. Their translations live in
    // tulkki.json, which covers every supported UI language.
    if( Kielet* kielet = Kielet::instanssi() ) {
        const QString translated = kielet->kaanna(key, kielet->uiKieli());
        if( translated != key || kielet->uiKieli() == QStringLiteral("fi") )
            return translated;
    }

    return QCoreApplication::translate("TositeTyyppiModel", key.toUtf8().constData());
}

// ---------------------- 数据结构 ----------------------

TositeTyyppiTietue::TositeTyyppiTietue(TositeTyyppi::Tyyppi uKoodi,
                                       const QString &uNimi,
                                       const QString &uKuvake,
                                       bool uLisattavissa)
    : koodi(uKoodi)
    , nimi(uNimi)                                // 存“源文案键”（芬兰语原文）
    // Linjatyyliset kuvakkeet annetaan polkuna päätteineen (esim. "lucide/x.svg")
    , kuvake(QIcon(QStringLiteral(":/pic/") + uKuvake + (uKuvake.contains('.') ? QString() : QStringLiteral(".png"))))
    , lisattavissa(uLisattavissa)
{
}

// ---------------------- Model 实现 ----------------------

TositeTyyppiModel::TositeTyyppiModel(QObject *parent)
    : QAbstractListModel(parent)
{
    auto S = [](const char* s){ return QString::fromUtf8(s); };

    // 用 QT_TR_NOOP 标注所有键，保证 .ts 可提取
    lisaa(TositeTyyppi::MENO,                   S(QT_TR_NOOP("Meno")),                   "lucide/arrow-down-to-line.svg");
    lisaa(TositeTyyppi::TULO,                   S(QT_TR_NOOP("Tulo")),                   "lucide/arrow-up-from-line.svg");

    lisaa(TositeTyyppi::KULULASKU,              S(QT_TR_NOOP("Kululasku")),              "lucide/receipt.svg", true);
    lisaa(TositeTyyppi::SAAPUNUTVERKKOLASKU,    S(QT_TR_NOOP("Saapunut verkkolasku")),   "lucide/e-invoice-blue.svg", false);   // tulee vain automaattisesti (Finvoice/sähköposti), ei käsin

    lisaa(TositeTyyppi::MYYNTILASKU,            S(QT_TR_NOOP("Myyntilasku")),            "lucide/file-text.svg", false);
    lisaa(TositeTyyppi::HYVITYSLASKU,           S(QT_TR_NOOP("Hyvityslasku")),           "lucide/file-text.svg", false);
    lisaa(TositeTyyppi::MAKSUMUISTUTUS,         S(QT_TR_NOOP("Maksumuistutus")),         "lucide/file-text.svg", false);

    lisaa(TositeTyyppi::SIIRTO,                 S(QT_TR_NOOP("Siirto")),                 "lucide/move-right.svg");
    lisaa(TositeTyyppi::TILIOTE,                S(QT_TR_NOOP("Tiliote")),                "lucide/banknote.svg");
    // Palkka, muistio ja liitetieto eivät näy uuden tositteen tyyppivalinnassa
    // (palkat kirjataan Palkat-sivulta); olemassa olevat tositteet toimivat ennallaan
    lisaa(TositeTyyppi::PALKKA,                 S(QT_TR_NOOP("Palkka")),                 "lucide/user.svg", false);
    lisaa(TositeTyyppi::MUISTIO,                S(QT_TR_NOOP("Muistio")),                "lucide/message-square.svg", false);
    lisaa(TositeTyyppi::LIITETIETO,             S(QT_TR_NOOP("Liitetieto")),             "lucide/paperclip.svg", false);

    lisaa(TositeTyyppi::TUONTI,                 S(QT_TR_NOOP("Tuonti")),                 "lucide/file-up.svg", true);
    lisaa(TositeTyyppi::PANKKITUONTI,           S(QT_TR_NOOP("Pankkituonti")),           "lucide/file-up.svg", false);  // tiliotteet tulevat suoraan pankista, ei käsin (päätös 2026-12-22)
    lisaa(TositeTyyppi::MUUALLA,                S(QT_TR_NOOP("Muualla kirjattu")),       "lucide/tag.svg", true);
    lisaa(TositeTyyppi::MUU,                    S(QT_TR_NOOP("Muu")),                    "lucide/package.svg");

    lisaa(TositeTyyppi::TILINAVAUS,             S(QT_TR_NOOP("Tilinavaus")),             "lucide/coins.svg", false);
    lisaa(TositeTyyppi::SIIRTOSALDO,            S(QT_TR_NOOP("Siirtosaldot")),           "lucide/coins.svg", false);
    lisaa(TositeTyyppi::ALVLASKELMA,            S(QT_TR_NOOP("Alv-laskelma")),           "lucide/sigma.svg", false);
    lisaa(TositeTyyppi::YHTEENVETOILMOITUS,     S(QT_TR_NOOP("Yhteenvetoilmoitus")),     "lucide/sigma.svg", false);
    lisaa(TositeTyyppi::POISTOLASKELMA,         S(QT_TR_NOOP("Poistolaskelma")),         "lucide/archive.svg", false);
    lisaa(TositeTyyppi::JAKSOTUS,               S(QT_TR_NOOP("Jaksotus")),               "lucide/calendar.svg", false);
    lisaa(TositeTyyppi::TULOVERO,               S(QT_TR_NOOP("Tulovero")),               "lucide/sigma.svg", false);
    lisaa(TositeTyyppi::VARASTONMUUTOS,         S(QT_TR_NOOP("Varastojen muutos")),      "lucide/warehouse.svg", false);

    lisaa(TositeTyyppi::YKSITYISTILIEN_PAATTAMINEN,
                                             S(QT_TR_NOOP("Yksityistilien päättäminen")), "lucide/settings.svg", false);

    // 语言切换时刷新视图文本 -- trTypeKey() above looks up Kielet::uiKieli(),
    // so a pure UI-language switch (no chart-language change) needs its own
    // refresh trigger too, not just kieliVaihtui (chart/content language).
    if (Kielet::instanssi()) {
        auto paivitaTekstit = [this]{
            if (rowCount() > 0)
                emit dataChanged(index(0,0), index(rowCount()-1, 0), {Qt::DisplayRole});
            else {
                beginResetModel();
                endResetModel();
            }
        };
        connect(Kielet::instanssi(), &Kielet::kieliVaihtui, this, paivitaTekstit);
        connect(Kielet::instanssi(), &Kielet::uiKieliVaihtui, this, paivitaTekstit);
    }
}

int TositeTyyppiModel::rowCount(const QModelIndex & /* parent */) const
{
    return tyypit_.count();
}

QVariant TositeTyyppiModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= tyypit_.size())
        return {};

    const TositeTyyppiTietue &tietue = tyypit_.at(index.row());

    if (role == Qt::DisplayRole || role == NimiRooli)
        return trTypeKey(tietue.nimi);          // ← 用 Qt 翻译

    if (role == KoodiRooli)
        return tietue.koodi;

    if (role == Qt::DecorationRole)
        return tietue.kuvake;

    if (role == LisattavissaRooli)
        return tietue.lisattavissa;

    return {};
}

QString TositeTyyppiModel::nimi(int koodi, const QString & /*kieli*/) const
{
    // 这里直接走 Qt 翻译（跟随 UI 语言）
    return trTypeKey(map_.value(koodi).nimi);
}

QIcon TositeTyyppiModel::kuvake(int koodi) const
{
    return map_.value(koodi).kuvake;
}

QIcon TositeTyyppiModel::kuvake(int koodi, const QVariantMap &rivi) const
{
    if( koodi == TositeTyyppi::SAAPUNUTVERKKOLASKU &&
        ( rivi.value("maventaid").toString().startsWith(QLatin1String("mail-"))
          || rivi.value("lahde").toString() == QLatin1String("email") ) ) {
        static const QIcon sahkoposti(QStringLiteral(":/pic/lucide/mail.svg"));
        return sahkoposti;
    }
    return kuvake(koodi);
}

bool TositeTyyppiModel::onkolisattavissa(int koodi) const
{
    return map_.value(koodi).lisattavissa;
}

QString TositeTyyppiModel::sarja(int koodi, bool kateinen) const
{
    QVariantMap sarjamap =
        QJsonDocument::fromJson(kp()->asetukset()->asetus(AsetusModel::Tositesarjat).toUtf8())
            .toVariant()
            .toMap();

    if (kateinen && kp()->asetukset()->onko(AsetusModel::KateisSarjaan))
        return sarjamap.value(QStringLiteral("K"), QStringLiteral("K")).toString();

    if (!kp()->asetukset()->onko(AsetusModel::EriSarjaan))
        return QString();

    if (koodi >= 1000)
        return sarjamap.value(QStringLiteral("*"), QStringLiteral("JT")).toString();

    return sarjamap.value(QString::number(koodi), QStringLiteral("X")).toString();
}

void TositeTyyppiModel::lisaa(TositeTyyppi::Tyyppi koodi,
                              const QString &nimi,
                              const QString &kuvake,
                              bool lisattavissa)
{
    TositeTyyppiTietue tietue(koodi, nimi, kuvake, lisattavissa);
    tyypit_.append(tietue);
    map_.insert(koodi, tietue);
}
