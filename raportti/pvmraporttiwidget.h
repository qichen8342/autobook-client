#ifndef PVMRAPORTTIWIDGET_H
#define PVMRAPORTTIWIDGET_H

#include "raporttiwidget.h"

namespace Ui {
    class Paivakirja;
}

class PvmRaporttiWidget : public RaporttiWidget
{
    Q_OBJECT
public:
    PvmRaporttiWidget(const QString& tyyppi);
    virtual ~PvmRaporttiWidget();    

    QString tyyppi() const { return tyyppi_;}
protected:
    void lataa();
    void paivita();
    void piilotaTarpeettomat();

    void taseSelvittely();

    virtual void tallenna() override;

private:
    void tiliListaSaapuu(QVariant *data);

protected:
    Ui::Paivakirja* ui;
    // Vain myyntiraportissa: ryhmittely tilin, asiakkaan tai tuotteen mukaan
    class QComboBox* ryhmittelyCombo_ = nullptr;

private:
    QString tyyppi_;
};

#endif // PVMRAPORTTIWIDGET_H
