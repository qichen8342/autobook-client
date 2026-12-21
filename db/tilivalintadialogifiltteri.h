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

#ifndef TILIVALINTADIALOGIFILTTERI_H
#define TILIVALINTADIALOGIFILTTERI_H

#include <QSortFilterProxyModel>
#include <QObject>
#include <QSet>
#include <QRegularExpression>

/**
 * @brief TilivalintaDialogiFiltteri
 * 科目选择对话框过滤器（支持多语言名称）
 *
 * 支持按编号、名称、类型、状态、余额过滤；
 * 自动响应语言切换信号，重新过滤与刷新显示。
 */
class TilivalintaDialogiFiltteri : public QSortFilterProxyModel
{
    Q_OBJECT
public:
    enum Suodatus {
        KAIKKI = 0,     ///< 全部
        KAYTOSSA = 1,   ///< 使用中
        SUOSIKIT = 2,   ///< 收藏
        KIRJATTU = 3    ///< 已记账（余额非零）
    };

    explicit TilivalintaDialogiFiltteri(QObject* parent = nullptr);
	
    // 这行让基类的 public 方法在本派生类中继续保持 public 可见
    using QSortFilterProxyModel::setSourceModel;
	
    void suodataTyypilla(const QString& tilityyppi);
    void suodataTekstilla(const QString& teksti);
    void suodataTilalla(int tila);
    void naytaOtsikot(bool nayta);

    int suodatusTila() const { return tilaSuodatus_; }

protected:
    void doFiltering();  ///< 执行过滤逻辑
    bool filterAcceptsRow(int source_row, const QModelIndex& source_parent) const override;


private:
    QString nimiSuodatus_;          ///< 名称过滤字符串
    QString numeroSuodatus_;        ///< 编号过滤字符串
    QRegularExpression tyyppiSuodatus_; ///< 类型过滤正则

    int tilaSuodatus_ = KAYTOSSA;   ///< 当前状态过滤模式
    bool otsikot_ = true;           ///< 是否显示标题行

    QSet<int> suodatusSet_;         ///< 保留行索引集合
};

#endif // TILIVALINTADIALOGIFILTTERI_H
