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
#include "tilicombo.h"
#include "db/kirjanpito.h"

#include <QSortFilterProxyModel>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QDebug>
#include "kieli/kielet.h"   // 监听语言切换，刷新显示文本（按“值”恢复，防止索引错位）

TiliCombo::TiliCombo(QWidget *parent) :
    QComboBox (parent)
{
    proxyTila_ = new QSortFilterProxyModel(this);
    proxyTila_->setSourceModel( kp()->tilit() );
    proxyTila_->setFilterRole(TiliModel::TilaRooli);
    proxyTila_->setFilterRegularExpression(QRegularExpression("[12]"));

    proxyTyyppi_ = new QSortFilterProxyModel(this);
    proxyTyyppi_->setSourceModel( proxyTila_ );
    proxyTyyppi_->setFilterRole(TiliModel::TyyppiRooli);
    proxyTyyppi_->setFilterRegularExpression(QRegularExpression("[ABCD].*"));

    setModel( proxyTyyppi_ );

    connect(this, &TiliCombo::currentTextChanged, this, &TiliCombo::vaihtui);
    connect(proxyTyyppi_, &QSortFilterProxyModel::modelReset, this, &TiliCombo::valitseEka);

    // === 更稳的强制刷新：语言切换时，按“账户号(NroRooli)”恢复同一项 ===
    if (Kielet::instanssi()) {
        connect(Kielet::instanssi(), &Kielet::kieliVaihtui, this, [this](const QString&){
            // 1) 记住当前"业务主键"（账户号），而不是易变的索引
            const QVariant currentKey = currentData(TiliModel::NroRooli);

            // 2) 估阻断信号必须在 invalidate() 之前构造 -- muuten proxyn
            // invalidate() itse jo ehtii laukaista currentTextChanged():in
            // (koska näkyvä teksti vaihtuu) ennen kuin blocker on edes
            // olemassa, ja TiliCombo::vaihtui() -> tiliValittu() merkitsee
            // asetussivun turhaan "muokatuksi" pelkän kielenvaihdon takia.
            QSignalBlocker blocker(this); // 不触发业务信号

            // 3) 让代理重评估（过滤/排序/显示文本将按新语言更新）
            if (proxyTyyppi_) proxyTyyppi_->invalidate();

            // 4) 按“值”找回同一项，避免错位；若找不到，明确设定策略
            if (currentKey.isValid()) {
                const int newIdx = findData(currentKey, TiliModel::NroRooli);
                if (newIdx >= 0) {
                    setCurrentIndex(newIdx);
                } else {
                    // 原项被过滤掉了（或不再可见）：按需选择不选或第一项
                    setCurrentIndex(-1);
                    // 也可换成：setCurrentIndex(0);
                }
            } else {
                // 原本没选中，保持不选
                setCurrentIndex(-1);
            }

            // 4) 请求重绘，确保可见文本立即更新
            update();
        });
    }
}

void TiliCombo::suodataTyypilla(const QString &regexp, bool naytaKaikki)
{
    if (naytaKaikki)
        proxyTila_->setFilterFixedString("");

    proxyTyyppi_->setFilterRole(TiliModel::TyyppiRooli);
    proxyTyyppi_->setFilterRegularExpression(QRegularExpression(regexp));
    if (currentIndex() < 0)
        setCurrentIndex(0);
}

int TiliCombo::valittuTilinumero() const
{
    return currentData(TiliModel::NroRooli).toInt();
}

void TiliCombo::valitseTili(int tilinumero)
{
    const int indeksi = findData(tilinumero, TiliModel::NroRooli);
    setCurrentIndex(indeksi);
}

void TiliCombo::vaihtui()
{
    emit tiliValittu(valittuTilinumero());
}

void TiliCombo::valitseEka()
{
    setCurrentIndex(0);
}
