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
#ifndef UUSIALKUSIVU_H
#define UUSIALKUSIVU_H

#include <QWizardPage>
#include <QEvent>          // 为 changeEvent 声明所需

namespace Ui {
class UusiAloitus;
}

class UusiAlkuSivu : public QWizardPage
{
    Q_OBJECT
public:
    UusiAlkuSivu();
    // Tallennuspaikka ilman sivun näyttämistä. setField("pilveen", false) ei
    // toimi: valintaryhmän valittua painiketta ei voi poistaa valinnasta,
    // vaan toinen painike on valittava.
    void asetaPilveen(bool pilveen);

protected slots:
    void paivitaKirjautuminen();

protected:
    void initializePage() override;
    // Cloud creation is handled entirely by UusiPilviIkkuna's web page now
    // (see aloitussivu/aloitussivu.cpp:uusiTietokanta comment) -- if
    // "pilveen" is chosen, this opens that dialog instead of letting the
    // wizard continue into its old cloud-path pages, and closes the whole
    // wizard once the web page reports success.
    bool validatePage() override;
    void changeEvent(QEvent* e) override;  // ← 新增：语言切换时刷新 .ui 文本
    Ui::UusiAloitus *ui;
};

#endif // UUSIALKUSIVU_H
