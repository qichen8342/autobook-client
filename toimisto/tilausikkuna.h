#ifndef TILAUSIKKUNA_H
#define TILAUSIKKUNA_H

#include <QDialog>

class QWebEngineView;

// Small, content-sized popup (not a full page/tab) that loads the
// /subscription-ui React app -- replaces the old native TilausWizard.
// Closes itself when the page navigates to kitsas:CLOSE_MENU (the page's
// own "×" button triggers this via window.location.href).
class TilausIkkuna : public QDialog
{
    Q_OBJECT
public:
    explicit TilausIkkuna(QWidget *parent = nullptr);
    /** Avaa ainoan, modaalisen Tilaukseni-ikkunan (tai nostaa jo avoimen esiin) */
    static void avaa(QWidget *parent = nullptr);

private:
    QWebEngineView *view_;
    bool valmis_ = false;
};

#endif // TILAUSIKKUNA_H
