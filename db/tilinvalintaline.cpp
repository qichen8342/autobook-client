/*
   Copyright (C) 2017 Arto Hyvättinen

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

#include "tilinvalintaline.h"
#include "tilinvalintadialogi.h"

#include <QCompleter>
#include <QSortFilterProxyModel>
#include <QDebug>
#include <QKeyEvent>
#include <QPainter>
#include <QRegularExpression>

// ✅ 需要的头：语言 & 多语言科目名
#include "kieli/kielet.h"
#include "maaritys/tilikartta.h"
#include "kirjanpito.h"
#include "db/tilimodel.h"

// ---------- 小工具：按当前语言返回科目名 ----------
static QString localizedAccountName(int numero, const Tili& fallback)
{
    const QString lang = (Kielet::instanssi() ? Kielet::instanssi()->nykyinen()
                                              : QStringLiteral("fi"));
    // Tilin oma, tililuettelosta synkronoitu nimi on ainoa lähde -- ei
    // vakiotilikartan numerohakua (ks. tilimodel.cpp:localizedNameFor
    // samasta virheestä, joka oli kopioitu useaan paikkaan).
    QString name = fallback.nimi(lang);
    if (name.isEmpty())
        name = fallback.nimi();   // viimeinen oljenkorsi: mallin oma oletuskieli
    return name;
}

static QString numberPlusLocalizedName(const Tili& tili)
{
    if (!tili.onkoValidi()) return {};
    return QStringLiteral("%1 %2").arg(tili.numero()).arg(localizedAccountName(tili.numero(), tili));
}

// ---------------------------------------------------

KantaTilinvalintaLine::KantaTilinvalintaLine(QWidget *parent)
    : QLineEdit(parent)
{
    proxyTyyppi_ = new QSortFilterProxyModel(this);
    proxyTyyppi_->setSourceModel(kp()->tilit());
    proxyTyyppi_->setFilterRole(TiliModel::TyyppiRooli);
    proxyTyyppi_->setFilterRegularExpression(QRegularExpression("[ABCD].*"));

    proxyTila_ = new QSortFilterProxyModel(this);
    proxyTila_->setSourceModel(proxyTyyppi_);
    proxyTila_->setFilterRole(TiliModel::TilaRooli);
    proxyTila_->setFilterRegularExpression(QRegularExpression("[12]"));

    QCompleter *taydennin = new QCompleter(this);
    taydennin->setCompletionColumn(TiliModel::NRONIMI);                  // ✅ “编号 名称”（名称已是多语言）
    taydennin->setModel(proxyTila_);
    taydennin->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
    taydennin->setCaseSensitivity(Qt::CaseInsensitive);
    setCompleter(taydennin);

    // ✅ 语言变化时，刷新补全与显示
    if (Kielet::instanssi()) {
        connect(Kielet::instanssi(), &Kielet::kieliVaihtui, this, [this](const QString&) {
            // 触发代理过滤重算 & 让补全视图刷新
            proxyTyyppi_->invalidate();
            proxyTila_->invalidate();

            if (auto c = completer()) {
                c->setModel(nullptr);
                c->setModel(proxyTila_);
            }

            // 如果当前文本里有“编号 名称”，把名称替换为当前语言
            const Tili t = valittuTili();
            if (t.onkoValidi()) {
                setText(numberPlusLocalizedName(t));
                setCursorPosition(0);
            }
        });
    }
}

int KantaTilinvalintaLine::valittuTilinumero() const
{
    return valittuTili().numero();
}

void KantaTilinvalintaLine::valitseTiliNumerolla(int tilinumero)
{
    if (tilinumero) {
        Tili tili = kp()->tilit()->tiliNumerolla(tilinumero);
        valitseTili(tili);
    }
}

void KantaTilinvalintaLine::valitseTili(const Tili& tili)
{
    if (tili.onkoValidi()) {
        // ✅ 显示“编号 + 当前语言名称”
        setText(numberPlusLocalizedName(tili));
        setCursorPosition(0);
    } else {
        setText(QString());
    }
}

void KantaTilinvalintaLine::valitseTili(const Tili *tili)
{
    if (tili)
        valitseTiliNumerolla(tili->numero());
    else
        setText(QString());
}

void KantaTilinvalintaLine::suodataTyypilla(const QString &regexp)
{
    proxyTyyppi_->setFilterRole(TiliModel::TyyppiRooli);
    proxyTyyppi_->setFilterRegularExpression(QRegularExpression(regexp));
}

void KantaTilinvalintaLine::paintEvent(QPaintEvent *event)
{
    QLineEdit::paintEvent(event);
    QPainter painter(this);
    painter.drawPixmap(width() - 20, height() / 2 - 8, 16, 16, QPixmap(":/pic/lucide/search.svg"));
}

void KantaTilinvalintaLine::mouseMoveEvent(QMouseEvent *event)
{
    if (event->pos().x() > width() - 22)
        setCursor(Qt::ArrowCursor);
    else
        setCursor(Qt::IBeamCursor);

    QLineEdit::mouseMoveEvent(event);
}

Tili KantaTilinvalintaLine::valittuTili() const
{
    const QString& teksti = text();
    QRegularExpression eiTekstiRe("\\D");
    int eiNumeroIndeksi = teksti.indexOf(eiTekstiRe);

    // 找不到非数字字符时，整串就是编号
    QString sana = (eiNumeroIndeksi < 0) ? teksti : teksti.left(eiNumeroIndeksi);
    if (sana.isEmpty() || !sana.at(0).isDigit())
        return Tili();

    // 若开头就是合法编号，优先按编号解析
    int numero = sana.toInt();
    Tili nrotili = kp()->tilit()->tiliNumerolla(numero);
    if (nrotili.onkoValidi())
        return nrotili;

    // 否则在可见列表里找“以编号前缀匹配且可用”的第一个
    for (int i = 0; i < proxyTila_->rowCount(QModelIndex()); i++) {
        Tili tili = kp()->tilit()->tiliNumerolla(
            proxyTila_->data(proxyTila_->index(i, 0), TiliModel::NroRooli).toInt());

        if (!tili.otsikkotaso()) {
            const QString nroTxt = QString::number(tili.numero());
            if (nroTxt.startsWith(sana) && tili.tila()) {
                return tili;
            }
        }
    }
    return Tili();
}

Tili* KantaTilinvalintaLine::tili() const
{
    return kp()->tilit()->tili(valittuTilinumero());
}

void KantaTilinvalintaLine::focusOutEvent(QFocusEvent *event)
{
    // ✅ 失焦时，用“编号 + 当前语言名称”格式化一下
    const Tili t = valittuTili();
    setText(numberPlusLocalizedName(t));
    QLineEdit::focusOutEvent(event);
}

// ---------------------------------------------------

TilinvalintaLineDelegaatille::TilinvalintaLineDelegaatille(QWidget *parent) :
    KantaTilinvalintaLine(parent)
{
}

void TilinvalintaLineDelegaatille::etsiKayttoon(bool onko)
{
    etsiKaytossa_ = onko;
}

void TilinvalintaLineDelegaatille::naytaKaikki()
{
    proxyTila_->setFilterFixedString(QString());
}

void TilinvalintaLineDelegaatille::keyPressEvent(QKeyEvent *event)
{
    if (((!event->text().isEmpty() && event->text().at(0).isLetter())
         || event->key() == Qt::Key_Space) && etsiKaytossa_) {
        alku_ = event->text();

        QString sana = text().left(text().indexOf(' '));
        if (!sana.isEmpty() && sana.at(0).isDigit() &&
            (alku_.isEmpty() || !alku_.at(0).isNumber()))
            alku_ = "*" + sana;   // *开头：对话框里预选该编号

        if (qobject_cast<QWidget*>(parent()))
            qobject_cast<QWidget*>(parent())->setFocus();
    } else {
        if (!event->text().isEmpty() && event->text().at(0).isNumber() && cursorPosition() == 0)
            clear();
        QLineEdit::keyPressEvent(event);
    }
}

// ---------------------------------------------------

TilinvalintaLine::TilinvalintaLine(QWidget *parent)
    : KantaTilinvalintaLine(parent), model_(nullptr)
{
}

void TilinvalintaLine::asetaModel(TiliModel *model)
{
    model_ = model;
    proxyTyyppi_->setSourceModel(model);
    proxyTila_->setSortRole(TiliModel::LajitteluRooli);
    proxyTila_->sort(TiliModel::NUMERO);
}

void TilinvalintaLineDelegaatille::mousePressEvent(QMouseEvent *event)
{
    if (event->pos().x() > width() - 22 && etsiKaytossa_) {
        QString sana = text().left(text().indexOf(' '));
        if (!sana.isEmpty() && sana.at(0).isDigit())
            alku_ = "*" + sana;   // 预选该编号
        else
            alku_ = " ";

        if (qobject_cast<QWidget*>(parent()))
            qobject_cast<QWidget*>(parent())->setFocus();
    } else {
        setCursorPosition(0);
    }
}

void TilinvalintaLineDelegaatille::paintEvent(QPaintEvent *event)
{
    if (etsiKaytossa_)
        KantaTilinvalintaLine::paintEvent(event);
    else
        QLineEdit::paintEvent(event);
}

void TilinvalintaLine::keyPressEvent(QKeyEvent *event)
{
    if ((!event->text().isEmpty() && event->text().at(0).isLetter())
        || event->key() == Qt::Key_Space) {

        Tili valittu;

        if (event->key() == Qt::Key_Space) {
            QString alku;
            QString sana = text().left(text().indexOf(' '));
            if (!sana.isEmpty() && sana.at(0).isDigit())
                alku = "*" + sana;

            valittu = TilinValintaDialogi::valitseTili(
                alku, proxyTyyppi_->filterRegularExpression().pattern(), model_);
        } else {
            valittu = TilinValintaDialogi::valitseTili(
                event->text(), proxyTyyppi_->filterRegularExpression().pattern(), model_);
        }

        if (valittu.numero()) {
            valitseTiliNumerolla(valittu.numero());
            emit editingFinished();
        }
    } else {
        if (!event->text().isEmpty() && event->text().at(0).isNumber() && cursorPosition() == 0)
            clear();
        KantaTilinvalintaLine::keyPressEvent(event);
    }
}

void TilinvalintaLine::mousePressEvent(QMouseEvent *event)
{
    if (event->pos().x() > width() - 22) {
        QString alku;
        QString sana = text().left(text().indexOf(' '));

        if (!sana.isEmpty() && sana.at(0).isDigit())
            alku = "*" + sana;   // 预选该编号

        Tili valittu = TilinValintaDialogi::valitseTili(
            alku, proxyTyyppi_->filterRegularExpression().pattern(), kp()->tilit());

        if (valittu.onkoValidi()) {
            valitseTili(valittu);
        }
    } else {
        setCursorPosition(0);
    }
}
