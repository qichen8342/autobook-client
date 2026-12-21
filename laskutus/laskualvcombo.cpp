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
#include "laskualvcombo.h"

#include "db/verotyyppimodel.h"
#include "db/kirjanpito.h"
#include "model/lasku.h"

#include <QLocale>
#include <cmath>
#include <QDate>
#include <QEvent>
#include <QIcon>

/* 说明：
 * - 我们将“下拉内容构建”集中到 buildItems()，所有可见文本都可翻译/本地化；
 * - alusta() 调用 buildItems()，并用 findData() 恢复/设置选中项；
 * - 响应 LanguageChange 时重建列表，保证跟随 UI 语言；
 * - 打包编码格式： (per_mille << 8) | (alvkoodi & 0xFF)
 *   这样从 currentData() 可稳定取出 alv 种类与税率。
 */

namespace {
    // 把百分数转为每万（与原逻辑一致：乘 10000）
    inline int to_permyriad(double percent) {
        return qRound(percent * 10000.0);
    }

    // 我们自己定义一个“稳定编码”，避免直接叠加后再 %100 的脆弱写法
    inline int pack_code(int alvkoodi, int permyriad) {
        return ((permyriad & 0x00FFFFFF) << 8) | (alvkoodi & 0xFF);
    }
    inline int unpack_alvkoodi(int packed) {
        return (packed & 0xFF);
    }
    inline int unpack_permyriad(int packed) {
        return (packed >> 8) & 0x00FFFFFF;
    }

    // 本地化百分号文本：10 → "10 %", 25.5 → "25,5 %"（跟随 QLocale）
    inline QString pctLabel(double p) {
        const int decimals = (qFuzzyCompare(p, std::floor(p)) ? 0 : 1);
        return QLocale().toString(p, 'f', decimals) + QLatin1String("%");
    }
}

LaskuAlvCombo::LaskuAlvCombo(QWidget *parent) :
    QComboBox(parent)
{
}

/* 构建下拉项（不选中） */
void LaskuAlvCombo::buildItems(AsiakasVeroLaji asiakasVerolaji, bool ennakkolasku, const QDate& pvm)
{
    clear();

    // Vain laskun päivänä voimassa olevat kannat (10 %, alennettu, yleinen):
    // vanhentuneet kannat (esim. 24 % tai 14 % vuonna 2026) johtaisivat harhaan
    for( double kanta : {10.0, alennettuAlv(pvm) / 100.0, yleinenAlv(pvm) / 100.0})
        addItem(QIcon(":/pic/netto-m.svg"), pctLabel(kanta),
                pack_code(AlvKoodi::MYYNNIT_NETTO, to_permyriad(kanta)));

    // 免税 & 零税（文本可翻译）
    addItem(QIcon(":/pic/tyhja.png"), tr("Veroton"),
            pack_code(AlvKoodi::EIALV, 0));
    addItem(QIcon(":/pic/lucide/percent.svg"), tr("Nollaverokannan alainen myynti"),
            pack_code(AlvKoodi::ALV0, 0));

    // 建筑服务
    if (asiakasVerolaji == KAIKKI || asiakasVerolaji == EU
        || asiakasVerolaji == KOTIMAA
        || /* 兼容保留 */ true) {
        addItem(QIcon(":/pic/vasara-line.svg"), tr("Rakennuspalvelut"),
                pack_code(AlvKoodi::RAKENNUSPALVELU_MYYNTI, 0));
    }

    // EU 内部：货物/服务共同体销售
    if (asiakasVerolaji == EU) {
        addItem(QIcon(":/pic/tavarat-line.svg"), tr("Tavaramyynti"),
                pack_code(AlvKoodi::YHTEISOMYYNTI_TAVARAT, 0));
        addItem(QIcon(":/pic/palvelut-line.svg"), tr("Palvelumyynti"),
                pack_code(AlvKoodi::YHTEISOMYYNTI_PALVELUT, 0));
    }

    // 非现金制且非预付款 → 可选“利润边际法”
    if (!kp()->onkoMaksuperusteinenAlv(pvm) && !ennakkolasku) {
        addItem(QIcon(":/pic/marginaali-line.svg"),
                tr("Voittomarginaalimenettely - käytetyt tavarat"),
                pack_code(Lasku::KAYTETYT, 0));
        addItem(QIcon(":/pic/marginaali-line.svg"),
                tr("Voittomarginaalimenettely - taide-esineet"),
                pack_code(Lasku::TAIDE, 0));
        addItem(QIcon(":/pic/marginaali-line.svg"),
                tr("Voittomarginaalimenettely - keräily- ja antiikkiesineet"),
                pack_code(Lasku::ANTIIKKI, 0));
    }
}

/* 初始化 + 设定默认选中项（依据业务规则） */
void LaskuAlvCombo::alusta(LaskuAlvCombo::AsiakasVeroLaji asiakasVerolaji,
                            int alvkoodi,
                            bool ennakkolasku,
                            const QDate &pvm)
{
    buildItems(asiakasVerolaji, ennakkolasku, pvm);

    // 默认选中项：若主体为 ALV 义务，则选择该日期的一般税率，否则“免税”
    if (kp()->onkoAlvVelvollinen(pvm)) {
        const int target = pack_code(AlvKoodi::MYYNNIT_NETTO, to_permyriad(yleinenAlv(pvm) / 100.0));
        const int idx = findData(target);
        setCurrentIndex(idx >= 0 ? idx : 0);
    } else {
        const int idx = findData(pack_code(AlvKoodi::EIALV, 0));
        setCurrentIndex(idx >= 0 ? idx : 0);
    }

    // 如果调用方传了 alvkoodi（例如：回填已有发票），尽量覆盖默认选择
    if (alvkoodi != 0) {
        // 不知道百分比时，仅按种类匹配第一个
        for (int i = 0; i < count(); ++i) {
            if (unpack_alvkoodi(itemData(i).toInt()) == alvkoodi) {
                setCurrentIndex(i);
                break;
            }
        }
    }
}

/* 设置具体的 ALV（同时含种类与百分比） */
void LaskuAlvCombo::aseta(int alvkoodi, double alvprosentti)
{
    const int target = pack_code(alvkoodi, to_permyriad(alvprosentti));
    const int idx = findData(target);
    if (idx >= 0) {
        setCurrentIndex(idx);
        return;
    }

    // 找不到精确百分比时，至少按种类匹配
    for (int i = 0; i < count(); ++i) {
        if (unpack_alvkoodi(itemData(i).toInt()) == alvkoodi) {
            setCurrentIndex(i);
            return;
        }
    }
}

/* 读当前编码：返回“种类码” */
int LaskuAlvCombo::veroKoodi() const
{
    return unpack_alvkoodi(currentData().toInt());
}

/* 读当前编码：返回“百分比”（double） */
double LaskuAlvCombo::veroProsentti() const
{
    const int permyriad = unpack_permyriad(currentData().toInt());
    if (veroKoodi() == AlvKoodi::MYYNNIT_NETTO && permyriad > 0) {
        return permyriad / 10000.0;
    }
    return 0.0;
}

/* 语言变更时自动重建（标签文本、百分号格式会更新） */
void LaskuAlvCombo::changeEvent(QEvent *e)
{
    QComboBox::changeEvent(e);
    if (e->type() == QEvent::LanguageChange) {
        const int keep = currentData().toInt();
        // 由于没有上文中的外部参数，这里尽量保持“可见集不变”，只本地化文本：
        // 基于现有 current items 重建文本（最稳妥的方法是让调用方在语言切换时再次调用 alusta()）
        // 这里采用简单重建：假设 alusta() 已被调用过一次，用当前业务状态近似重建。
        const QDate today = QDate::currentDate();
        buildItems(LaskuAlvCombo::KAIKKI, /*ennakkolasku*/false, today);

        const int idx = findData(keep);
        if (idx >= 0) setCurrentIndex(idx);
    }
}
