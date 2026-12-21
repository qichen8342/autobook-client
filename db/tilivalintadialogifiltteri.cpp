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

#include "tilivalintadialogifiltteri.h"
#include "db/tilimodel.h"
#include "kieli/kielet.h"

#include <QAbstractItemModel>
#include <QModelIndex>
#include <QRegularExpression>
#include <QtMath>

TilivalintaDialogiFiltteri::TilivalintaDialogiFiltteri(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    // 语言切换时，多语言名称会变化；这里重做一次过滤并刷新
    if (Kielet::instanssi()) {
        connect(Kielet::instanssi(), &Kielet::kieliVaihtui, this, [this](const QString &) {
            doFiltering();
            invalidate();
        });
    }
}



void TilivalintaDialogiFiltteri::suodataTyypilla(const QString &tilityyppi)
{
    tyyppiSuodatus_ = QRegularExpression(tilityyppi);
    doFiltering();
    invalidate();
}

void TilivalintaDialogiFiltteri::suodataTekstilla(const QString &teksti)
{
    // 优先当作编号前缀匹配；无法转 int 时按名称子串匹配
    if (teksti.toInt()) {
        numeroSuodatus_ = teksti;
        nimiSuodatus_.clear();
    } else {
        numeroSuodatus_.clear();
        nimiSuodatus_ = teksti;
    }
    doFiltering();
    invalidate();
}

void TilivalintaDialogiFiltteri::suodataTilalla(int tila)
{
    tilaSuodatus_ = tila;
    doFiltering();
    invalidate();
}

void TilivalintaDialogiFiltteri::naytaOtsikot(bool nayta)
{
    otsikot_ = nayta;
    doFiltering();
    invalidate();
}

void TilivalintaDialogiFiltteri::doFiltering()
{
    if (!sourceModel())
        return;

    int tasolle = 0;
    suodatusSet_.clear();

    // 自底向上扫描：先决定普通行，再决定需要显示的各级标题
    for (int i = sourceModel()->rowCount() - 1; i >= 0; --i) {
        QModelIndex sourceIndex = sourceModel()->index(i, 0);

        const int otsikkotaso = sourceIndex.data(TiliModel::OtsikkotasoRooli).toInt();
        if (otsikkotaso) {
            // 标题行：如果需要显示标题，且其子层级中已有命中，则包含之
            if (otsikot_ && tasolle > otsikkotaso) {
                tasolle = otsikkotaso;
                suodatusSet_.insert(i);
            }
            continue;
        }

        // 普通科目标的过滤条件
        // 1) 编号前缀
        if (!numeroSuodatus_.isEmpty() &&
            !sourceIndex.data(TiliModel::NroRooli).toString().startsWith(numeroSuodatus_)) {
            continue;
        }

        // 2) 名称包含（使用 NimiRooli：已由上层 Model 提供多语言名）
        if (!nimiSuodatus_.isEmpty() &&
            !sourceIndex.data(TiliModel::NimiRooli).toString().contains(nimiSuodatus_, Qt::CaseInsensitive)) {
            continue;
        }

        // 3) 使用状态、收藏、已记账（余额非零）
        const int tila = sourceIndex.data(TiliModel::TilaRooli).toInt();
        if (tilaSuodatus_ == KAYTOSSA && tila < Tili::TILI_KAYTOSSA)
            continue;
        if (tilaSuodatus_ == SUOSIKIT && tila < Tili::TILI_SUOSIKKI)
            continue;
        if (tilaSuodatus_ == KIRJATTU && qAbs(sourceIndex.data(TiliModel::SaldoRooli).toDouble()) < 1e-5)
            continue;

        // 4) 按类型正则过滤
        if (tilaSuodatus_ != KAIKKI && tyyppiSuodatus_.isValid() &&
            !tyyppiSuodatus_.match(sourceIndex.data(TiliModel::TyyppiRooli).toString()).hasMatch()) {
            continue;
        }

        // 通过所有条件：记录此行，并把“需要标题层级”的阈值拉满
        tasolle = 255;
        suodatusSet_.insert(i);
    }

    invalidateFilter();
}

bool TilivalintaDialogiFiltteri::filterAcceptsRow(int source_row, const QModelIndex &/*source_parent*/) const
{
    // 仅接受预先计算过的行（包含标题与普通项目）
    return suodatusSet_.contains(source_row);
}
