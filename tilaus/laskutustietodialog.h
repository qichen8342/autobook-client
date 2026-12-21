#ifndef LASKUTUSTIETODIALOG_H
#define LASKUTUSTIETODIALOG_H

#include <QDialog>

namespace Ui {
    class TilausYhteys;
}

class QDialogButtonBox;
class KpKysely;

class LaskutustietoDialog : public QDialog
{
    Q_OBJECT
public:
    LaskutustietoDialog(QWidget* parent = nullptr);
    ~LaskutustietoDialog();

    void accept() override;

protected:
    void haeTiedot();
    void tiedotSaapuu(QVariant* data);

    void maksutapaVaihtui();

    void tallenna();
    void tallennettu();

    // Humble-object seam: the real implementation pops a QMessageBox, which
    // would hang a headless test waiting for a click that never comes. A
    // test subclass overrides this to record the call instead of showing UI.
    virtual void naytaVirhe(const QString& otsikko, const QString& viesti);
    void virheJalkeenNaytaVirhe(KpKysely* kysely, const QString& otsikko);

protected:
    Ui::TilausYhteys* ui;
    QDialogButtonBox *box;
};

#endif // LASKUTUSTIETODIALOG_H
