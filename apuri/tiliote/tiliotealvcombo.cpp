/*
   Copyright (C) 2019 Arto Hyvättinen
   This program is free software under GPL v3 or later.
*/

#include "tiliotealvcombo.h"

#include "db/kirjanpito.h"  // kp()->alvTyypit(), kp()->kaanna()
#include "kieli/kielet.h"

#include <QDate>

TilioteAlvCombo::TilioteAlvCombo(QWidget *parent)
    : QComboBox(parent)
{
    // 防空列表（也便于某些样式）
    addItem(QString(), QVariant());

    // Taulukon solussa laatikko on kapea: avattu lista näyttää nimet kokonaan
    VerotyyppiModel::sovitaCombo(this);

    // 监听 UI 语言变化
    if (auto k = Kielet::instanssi()) {
        connect(k, &Kielet::kieliVaihtui, this, &TilioteAlvCombo::refreshTexts);
    }
}

void TilioteAlvCombo::aseta(int koodi)
{
    // UserRole      : 组合编码 combined = (int)koodi + sadasosaProsentti*100
    // UserRole + 1  : 纯类别代码（AlvKoodi::Koodi）
    int idx = findData(koodi, Qt::UserRole);
    if (idx >= 0) { setCurrentIndex(idx); return; }

    // Vanhan tositteen kanta, jota ei enää ole päivän listassa (esim. 14 %):
    // lisätään se, jotta tallennettu arvo näkyy eikä vaihdu huomaamatta
    const int puhdas = koodi % 100;
    if( koodi >= 100 && (puhdas == AlvKoodi::MYYNNIT_NETTO || puhdas == AlvKoodi::OSTOT_NETTO)) {
        lisaa(static_cast<AlvKoodi::Koodi>(puhdas), koodi / 100);
        setCurrentIndex(count() - 1);
        return;
    }

    for (int i = 0; i < count(); ++i) {
        if (itemData(i, Qt::UserRole + 1).toInt() == koodi) {
            setCurrentIndex(i);
            return;
        }
    }
}

int TilioteAlvCombo::koodi() const
{
    return currentData(Qt::UserRole).toInt();
}

void TilioteAlvCombo::alustaTulolle(const QDate& pvm)
{
    clear();
    setProperty("alv_mode", QStringLiteral("tulo"));

    // Vain päivänä voimassa olevat kannat (yleinen, alennettu, 10 %)
    lisaa(AlvKoodi::MYYNNIT_NETTO, yleinenAlv(pvm));
    lisaa(AlvKoodi::MYYNNIT_NETTO, alennettuAlv(pvm));
    lisaa(AlvKoodi::MYYNNIT_NETTO, 1000);
    lisaa(AlvKoodi::ALV0);
    lisaa(AlvKoodi::MYYNNIT_MARGINAALI, yleinenAlv(pvm));
    lisaa(AlvKoodi::YHTEISOMYYNTI_TAVARAT);
    lisaa(AlvKoodi::YHTEISOMYYNTI_PALVELUT);
    lisaa(AlvKoodi::RAKENNUSPALVELU_MYYNTI);
}

void TilioteAlvCombo::alustaMenolle(const QDate& pvm)
{
    clear();
    setProperty("alv_mode", QStringLiteral("meno"));

    lisaa(AlvKoodi::OSTOT_NETTO, yleinenAlv(pvm));
    lisaa(AlvKoodi::OSTOT_NETTO, alennettuAlv(pvm));
    lisaa(AlvKoodi::OSTOT_NETTO, 1000);
    lisaa(AlvKoodi::OSTOT_MARGINAALI, yleinenAlv(pvm));
    lisaa(AlvKoodi::YHTEISOHANKINNAT_TAVARAT, yleinenAlv(pvm));
    lisaa(AlvKoodi::YHTEISOHANKINNAT_PALVELUT, yleinenAlv(pvm));
    lisaa(AlvKoodi::RAKENNUSPALVELU_OSTO, yleinenAlv(pvm));
    lisaa(AlvKoodi::MAAHANTUONTI_PALVELUT, yleinenAlv(pvm));
}

void TilioteAlvCombo::lisaa(AlvKoodi::Koodi koodi, int sadasosaProsentti, const QString &teksti)
{
    // 组合编码（用于精准 findData）：同类不同税率可区分
    const int combined = static_cast<int>(koodi) + sadasosaProsentti * 100;

    // 基本名（由 ALV 类型映射）→ 再过 kp()->kaanna() 走 Qt 翻译
    QString title = kp()->alvTyypit()->seliteKoodilla(koodi);
    title = kp()->kaanna(title);

    // 附加百分比
    if (!teksti.isEmpty()) {
        // 显式文本（比如 "24%"）
        title = QStringLiteral("%1 (%2)").arg(title, teksti);
    } else if (sadasosaProsentti > 0) {
        const double prosentti = sadasosaProsentti / 100.0;
        title = QStringLiteral("%1 (%2%)").arg(title).arg(prosentti, 0, 'f', 1);
    }

    addItem(kp()->alvTyypit()->kuvakeKoodilla(koodi), title, combined);
    // 额外存一次纯类别代码，便于回找
    setItemData(count() - 1, static_cast<int>(koodi), Qt::UserRole + 1);
}

void TilioteAlvCombo::refreshTexts()
{
    // 记录当前选择
    const int curCombined = currentData(Qt::UserRole).toInt();
    const int curPure     = (currentIndex() >= 0) ? itemData(currentIndex(), Qt::UserRole + 1).toInt() : 0;

    // 重新初始化（保持收入/支出模式）
    const QString mode = property("alv_mode").toString();
    if (mode == QLatin1String("tulo"))
        alustaTulolle(QDate::currentDate());
    else
        alustaMenolle(QDate::currentDate());

    // 恢复选择：优先组合编码，退化到纯代码
    int idx = findData(curCombined, Qt::UserRole);
    if (idx < 0) {
        for (int i = 0; i < count(); ++i) {
            if (itemData(i, Qt::UserRole + 1).toInt() == curPure) { idx = i; break; }
        }
    }
    if (idx >= 0) setCurrentIndex(idx);
}
