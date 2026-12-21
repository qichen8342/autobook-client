#pragma once

#include <QTableView>
#include <QRegularExpression>
#include <QSortFilterProxyModel>
#include <QEvent>
#include "tilinavausmodel.h"

class TilinavausModel;

class TilinAvausView : public QTableView
{
    Q_OBJECT
public:
    explicit TilinAvausView(QWidget* parent = nullptr,
                            TilinavausModel::SaldoTyyppi saldoTyyppi = TilinavausModel::TILINAVAUS);

    TilinavausModel* avausModel();

public slots:
    void naytaPiilotetut(bool naytetaanko);
    void naytaVainKirjaukset(bool naytetaanko);
    void suodata(const QString& suodatusteksti);
    void nollaa();

protected:
    void changeEvent(QEvent* e) override;   // 关键：补上声明，配合 .cpp 的实现

private:
    TilinavausModel* model_ = nullptr;
    QSortFilterProxyModel* proxy_ = nullptr;
    QSortFilterProxyModel* suodatus_ = nullptr;

    static QRegularExpression tiliRE__;
};
