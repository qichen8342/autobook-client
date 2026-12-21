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
#ifndef AINEISTODIALOG_H
#define AINEISTODIALOG_H

#include <QDialog>
#include <QHash>
#include <QSet>
#include <QQueue>
#include <QPair>
#include <QDate>
#include <QEvent>
#include <QPdfDocument>
#include <QBuffer>
#include <QVariantList>
#include <QVariantMap>

#include "db/tilikausi.h"
#include "raportti/raportinkirjoittaja.h"
#include "raportti/raporttivalinnat.h"

class QProgressDialog;
class QPagedPaintDevice;
class QPainter;

namespace Ui {
class AineistoDialog;
}

/**
 * @brief Kirjanpitoaineiston muodostus (arkistointi) -dialogi
 *
 * Tässä hoidetaan tilikauden raporttien ja tositteiden tulostus yhdeksi PDF-aineistoksi.
 * Dialogissa voi myös valita raporttikielen, joka on erillinen käyttöliittymän kielestä.
 */
class AineistoDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AineistoDialog(QWidget *parent = nullptr);
    ~AineistoDialog() override;

    /** Käynnistää aineiston muodostuksen annetulla päivämäärällä ja raporttikielellä */
    void aineisto(const QDate& pvm, const QString& kieli = QString());

    void accept() override;

protected:
    void changeEvent(QEvent *event) override;

private:
    // ---------- 初始化与UI ----------
    void lataaDialogi();
    void tallennaDialogi();

    void paivitaNimi();
    void vaihdaNimi();

    /** 更新报表语言下拉框（语言码与图标） */
    void paivitaKieliCombo();

    // ---------- 报表与输出 ----------
    void tilaaRaportit();
    void jatkaTositelistaan();
    void tulostaRaportit();

    void tositeListaSaapuu(QVariant *data);
    void tilaaSeuraavaTosite();
    void tositeSaapuu(QVariant* data);
    void tilaaLiite();
    void tilattuLiiteSaapuu(QVariant* data, const QString& tyyppi);

    void pdfTilaVaihtuu(QPdfDocument::Status status);
    void valmis();
    void peruuta();
    QString nykyisenTositteenTunnus() const;
    void asetaVirhe(const QString& syy);

    RaporttiValinnat raportti(const QString& tyyppi) const;
    void tilaaRaportti(RaporttiValinnat& valinnat);
    void raporttiSaapuu(const RaportinKirjoittaja& kirjoittaja, const RaporttiValinnat& valinnat);

private:
    Ui::AineistoDialog *ui = nullptr;

    Tilikausi tilikausi_;                          // 当前处理的会计期间
    QVector<RaportinKirjoittaja> kirjoittajat_;    // 已生成的报表集合
    QString kieli_;                                // 当前选定的报表语言码
    bool nimivaihdettu_ = false;

    int tilattuja_ = 0;
    int valmiita_ = 0;
    bool tilauskesken_ = true;
    // Raportit + tositeluettelo kootaan PDF:ään vain kerran, vaikka
    // "kaikki valmiina" -ehto täyttyisi useammasta raporttisignaalista
    bool tositelistaPyydetty_ = false;
    // Raportit, joiden raporttiValmis on jo käsitelty (tilausjärjestysnumero)
    QSet<int> saapuneet_;

    QVariantList tositteet_;
    QVariantMap nykyTosite_;
    QQueue<QPair<int, QString>> liiteJono_;

    int sivu_ = 2;
    int tositepnt_ = 0;
    bool virhe_ = false;
    QString virheSyy_;
    bool tulostaAlatunniste_ = true;

    int rivinkorkeus_ = 0;

    QProgressDialog* progress = nullptr;
    QPagedPaintDevice *device = nullptr;
    QPainter *painter = nullptr;

    QPdfDocument* pdfDoc_ = nullptr;
    QByteArray bytes_;
    QBuffer* puskuri_ = nullptr;
};

#endif // AINEISTODIALOG_H
