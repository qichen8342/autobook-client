/*
   Copyright (C) 2019 Arto Hyvättinen
   This program is free software under GPL v3 or later.
*/
#ifndef TILIOTEALVCOMBO_H
#define TILIOTEALVCOMBO_H

#include <QComboBox>
#include <QDate>

// kitsas.h 内已有 AlvKoodi::Koodi 定义与 kp()
#include "kitsas.h"

class TilioteAlvCombo : public QComboBox
{
    Q_OBJECT
public:
    explicit TilioteAlvCombo(QWidget* parent = nullptr);

    void aseta(int koodi);  // 按“组合编码”或纯代码选中
    int  koodi() const;     // 返回当前项的“组合编码”（见 cpp 注释）

    void alustaTulolle(const QDate& pvm);
    void alustaMenolle(const QDate& pvm);

protected:
    // ！！！关键：签名必须是 AlvKoodi::Koodi
    void lisaa(AlvKoodi::Koodi koodi, int sadasosaProsentti = 0, const QString& teksti = QString());

private slots:
    void refreshTexts();     // UI 语言切换后刷新
};

#endif // TILIOTEALVCOMBO_H
