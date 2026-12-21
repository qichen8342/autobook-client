#include "tilinavausview.h"
#include <QSortFilterProxyModel>
#include <QHeaderView>
#include "kirjaus/eurodelegaatti.h"
#include "tilinavausmodel.h"
#include "kieli/kielet.h"
#include "testing/integrationtesthooks.h"

#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QEvent>

TilinAvausView::TilinAvausView(QWidget *parent, TilinavausModel::SaldoTyyppi saldoTyyppi) :
    QTableView{parent},
    model_(new TilinavausModel(this, saldoTyyppi)),
    proxy_(new QSortFilterProxyModel{this}),
    suodatus_(new QSortFilterProxyModel{this})
{
    proxy_->setSourceModel(model_);
    proxy_->setFilterRole(TilinavausModel::KaytossaRooli);
    proxy_->setFilterFixedString("1");
    proxy_->setSortRole(TilinavausModel::LajitteluRooli);

    suodatus_->setSourceModel(proxy_);
    suodatus_->setFilterCaseSensitivity(Qt::CaseInsensitive);

    setModel(suodatus_);

    setItemDelegateForColumn(TilinavausModel::SALDO, new EuroDelegaatti);
    horizontalHeader()->setSectionResizeMode(TilinavausModel::NIMI, QHeaderView::Stretch);
    // Otsikot (esim. "Начальное сальдо") eivät mahtuneet oletusleveyteen
    horizontalHeader()->setSectionResizeMode(TilinavausModel::SALDO, QHeaderView::ResizeToContents);
    horizontalHeader()->setSectionResizeMode(TilinavausModel::ERITTELY, QHeaderView::ResizeToContents);
}

TilinavausModel *TilinAvausView::avausModel()
{
    return model_;
}

void TilinAvausView::naytaPiilotetut(bool naytetaanko)
{
    proxy_->setFilterFixedString(naytetaanko ? "0" : "1");
}

void TilinAvausView::naytaVainKirjaukset(bool naytetaanko)
{
    proxy_->setFilterFixedString(naytetaanko ? "2" : "1");
}

void TilinAvausView::suodata(const QString &suodatusteksti)
{
    if (suodatusteksti.toInt())
        suodatus_->setFilterRole(TilinavausModel::NumeroRooli);
    else
        suodatus_->setFilterRole(TilinavausModel::NimiRooli);
    suodatus_->setFilterFixedString(suodatusteksti);
}

void TilinAvausView::nollaa()
{
    if( !IntegrationTestHooks::mode() || kp()->yhteysModel() ) {
        model_->lataa();
    } else {
        model_->forceReset();
    }
    proxy_->sort(0);
}

// tilinavausview.cpp 末尾加上（或保持已有实现与此一致）
void TilinAvausView::changeEvent(QEvent* e)
{
    QTableView::changeEvent(e);
    if (e->type() == QEvent::LanguageChange) {
        // 头部文字用 model->headerData(tr()) 每次绘制都会取，强制刷新即可
        if (horizontalHeader()) horizontalHeader()->viewport()->update();
        viewport()->update();
    }
}



QRegularExpression TilinAvausView::tiliRE__ =
    QRegularExpression(R"(\D*(\d{3,8})\W*(.+))", QRegularExpression::UseUnicodePropertiesOption);
