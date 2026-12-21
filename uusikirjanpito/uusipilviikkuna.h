#ifndef UUSIPILVIIKKUNA_H
#define UUSIPILVIIKKUNA_H

#include <QDialog>
#include <QString>

class QWebEngineView;

// Content-sized popup that loads the cloud-hosted "new book" web page
// (routes/clouds.py:new_book_page / templates/new_cloud_book.html),
// replacing the old multi-page UusiVelho wizard for the cloud-creation
// path only -- local file creation still goes through UusiVelho.
// Closes itself when the page navigates to kitsas:CLOSE_MENU, same
// convention as TilausIkkuna; if the page appended ?id=... (the numeric
// cloud id, same as PilviModel::paivitaLista(int) takes), that id is
// captured and reported through cloudCreated() before the dialog closes.
class UusiPilviIkkuna : public QDialog
{
    Q_OBJECT
public:
    explicit UusiPilviIkkuna(QWidget *parent = nullptr);
    // Integraatiotestit täyttävät lomakkeen JavaScriptillä
    QWebEngineView* nakyma() const { return view_; }

signals:
    void cloudCreated(int cloudId);

private:
    QWebEngineView *view_;
};

#endif // UUSIPILVIIKKUNA_H
