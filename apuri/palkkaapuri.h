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
#ifndef PALKKAAVUSTAJA_H
#define PALKKAAVUSTAJA_H

#include "apuriwidget.h"
#include "model/euro.h"
#include <QVariantMap>

namespace Ui {
class PalkkaApuri;
}

class PalkkaApuri : public ApuriWidget
{
    Q_OBJECT

public:
    explicit PalkkaApuri(QWidget *parent = nullptr, Tosite* tosite = nullptr);
    virtual ~PalkkaApuri() override;

    void otaFokus() override;

    /**
     * @brief Populate the form fields directly from a test-scenario payload.
     *
     * Used only by the integration-test stress harness (see
     * testing/integrationtestcontroller.cpp) to drive the same amount
     * fields a human would type in, in cents, keyed by the Finnish field
     * abbreviations already used throughout this form (palkka, palkkio,
     * lisa, loma, km, paivaraha, ateria, pidatys, elake, tvr, ay, uo,
     * luontois, sv).
     */
    void applyIntegrationPayload(const QVariantMap& fields);

protected:
    void teeReset() override;
    bool teeTositteelle() override;


    void kirjaa(QVariantList& lista, const QString& palkkakoodi,
                const Euro& debet, const Euro& kredit=0.0, const QString& selite = QString(), const QString& tallennuskoodi = QString());

private:
    Ui::PalkkaApuri *ui;
    QVariantMap palkkatilit_;
    bool eiKoodeja_ = false;
    class QLabel* kohdistusLabel_ = nullptr;   // rivit, joita ei voitu kohdistaa kenttiin
    QString paatteleKoodi(const class TositeVienti& vienti, int vastatili) const;   // imported rows without palkkakoodi: read-only form
};

#endif // PALKKAAVUSTAJA_H
