/*
   Copyright (C) 2019 Arto Hyvättinen
   GPLv3
*/
#ifndef TILIKARTTAPAIVITYS_H
#define TILIKARTTAPAIVITYS_H

#include "maarityswidget.h"
#include "ui_tilikarttapaivitys.h"

#include <QVariantMap>
#include <QDate>

class QMessageBox;
class QDialog;
namespace Ui { class PaivitetaanDlg; }

class TilikarttaPaivitys : public MaaritysWidget
{
    Q_OBJECT
public:
    explicit TilikarttaPaivitys(QWidget *parent = nullptr);

    bool nollaa() override;
    bool naytetaankoTallennus() override { return false; }

    static QDate paivitysPvm();
    static bool onkoPaivitettavaa();

public slots:
    void paivita();

private slots:
    void paivitetty();                 // ✅ 完成更新后的回调（重建索引 & 刷新UI）
    void paivitysEpaonnistui(int virhe, const QString& viesti);

protected:
    void changeEvent(QEvent* event) override;
    Ui::TilikarttaPaivitys *ui;

    // 读取更新包（例如 JSON 文件）用
    static QVariantMap lataaPaivitys(const QString& polku);

    // ✅ 重建 tilikartta 的“账号→多语言名称”内存索引，并通知界面刷新
    void rebuildTilikarttaIndex() const;

    QDialog *odotaDlg = nullptr;
    Ui::PaivitetaanDlg *odotaUi = nullptr;
};

#endif // TILIKARTTAPAIVITYS_H
