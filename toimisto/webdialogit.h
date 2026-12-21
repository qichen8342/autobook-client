#ifndef WEBDIALOGIT_H
#define WEBDIALOGIT_H

#include <QInputDialog>
#include <QMessageBox>
#include <QUrl>
#include <QWidget>

// QWebEnginePage's default JavaScript dialogs use the full page URL as the
// window title. Cloud pages carry the auth token in the query string, so the
// title becomes enormous and leaks the token. These replacements show only
// the host instead.
namespace WebDialogit {

inline QString otsikko(const QUrl& origin)
{
    const QString host = origin.host();
    return host.isEmpty() ? QStringLiteral("AutoBook") : host;
}

inline void alert(const QUrl& origin, const QString& msg)
{
    QMessageBox::information(nullptr, otsikko(origin), msg);
}

inline bool confirm(const QUrl& origin, const QString& msg)
{
    return QMessageBox::question(nullptr, otsikko(origin), msg,
                                 QMessageBox::Ok | QMessageBox::Cancel) == QMessageBox::Ok;
}

inline bool prompt(const QUrl& origin, const QString& msg, const QString& defaultValue, QString* result)
{
    bool ok = false;
    const QString text = QInputDialog::getText(nullptr, otsikko(origin), msg,
                                               QLineEdit::Normal, defaultValue, &ok);
    if (ok && result)
        *result = text;
    return ok;
}

}

#define WEBDIALOGIT_OVERRIDES \
    void javaScriptAlert(const QUrl& origin, const QString& msg) override \
    { WebDialogit::alert(origin, msg); } \
    bool javaScriptConfirm(const QUrl& origin, const QString& msg) override \
    { return WebDialogit::confirm(origin, msg); } \
    bool javaScriptPrompt(const QUrl& origin, const QString& msg, const QString& defaultValue, QString* result) override \
    { return WebDialogit::prompt(origin, msg, defaultValue, result); }

#endif // WEBDIALOGIT_H
