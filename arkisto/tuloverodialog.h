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
#ifndef TULOVERODIALOG_H
#define TULOVERODIALOG_H

#include <QDialog>
#include <QDateTime>
#include "db/tilikausi.h"

#include "raportti/raportinkirjoittaja.h"

namespace Ui {
class TuloveroDialog;
}

class TuloveroDialog : public QDialog
{
    Q_OBJECT

public:
    explicit TuloveroDialog(QWidget *parent = nullptr);
    ~TuloveroDialog() override;

    void alusta(const QVariantMap& verolaskelma, const Tilikausi& tilikausi);

    void accept() override;

signals:
    void tallennettu();

protected slots:
    void paivitaTulos();
    void paivitaLopullinenTulos();
    void paivitaVero();
    void paivitaJaannos();    

    void kirjattu();

public:
    QByteArray liite() const;
    /** Verotettavan tulon rivin otsikko: "(6B)" / "(6B-luonnos)", tyhjä ilman lähdettä */
    QString verotettavaOtsikko() const;
    bool vanhentunut() const { return vanhentunut_; }
protected:
    static void rivi(RaportinKirjoittaja& rk, const QString& teksti, const Euro& maara);


private:
    void paivitaOhje();
    Ui::TuloveroDialog *ui;
    Tilikausi tilikausi_;
    // tulovero.lahde: "6B" tai "6B-luonnos" (veroilmoitukselta), tyhjä = kirjanpidon arvio
    QString lahde_;
    // Kirjanpitoa muutettu veroilmoituksen (luonnoksen) tallentamisen jälkeen
    bool vanhentunut_ = false;
    QDateTime lahdeAika_;
};

#endif // TULOVERODIALOG_H
