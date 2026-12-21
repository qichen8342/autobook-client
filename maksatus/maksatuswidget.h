
#ifndef MAKSATUSWIDGET_H
#define MAKSATUSWIDGET_H

#include <QWidget>

namespace Ui {
class Maksatus;
}

class Tosite;
class MaksutModel;
class KpKysely;

class MaksatusWidget : public QWidget
{
    Q_OBJECT
public:
    MaksatusWidget(Tosite* tosite, QWidget *parent = nullptr);
    ~MaksatusWidget();

    void reload();

signals:

protected:
    // Humble-object seam: the real implementation pops a QMessageBox, which
    // would hang a headless test waiting for a click that never comes. A
    // test subclass overrides this to record the call instead of showing UI.
    virtual void naytaVirhe(const QString& otsikko, const QString& viesti);

private:
    void uusiMaksu();
    void itemClicked(const QModelIndex& item);

    void rejectPayment();
    void virheJalkeenNaytaVirhe(KpKysely* kysely, const QString& otsikko);

    // The actual POST + double-submit-guard logic from uusiMaksu(), split out
    // so a test can drive it directly without going through the real modal
    // UusiMaksuDialog::exec().
    void lahetaUusiMaksu(const QVariant& data);

    // The vastaus()/virhe() connects for the POST above, split out further so
    // a test can install them on a fake KpKysely (no real network round-trip)
    // and verify uusiNappi is re-enabled on failure, not just on success.
    void virheJalkeenUusiMaksu(KpKysely* kysely);

    friend class TestMaksatusWidget;

    Ui::Maksatus* ui;
    MaksutModel* model_;
    Tosite* tosite_;

};

#endif // MAKSATUSWIDGET_H
