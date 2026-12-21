/*
   Copyright (C) 2019 Arto Hyvättinen
   GPL v3 or later
*/
#ifndef LASKUALVCOMBO_H
#define LASKUALVCOMBO_H

#include <QComboBox>
#include <QDate>
#include "kitsas.h"      // 提供 AlvKoodi::Koodi 与 kp()

class QEvent;

class LaskuAlvCombo : public QComboBox
{
    Q_OBJECT
public:
    // 枚举顺序需与 .cpp 使用一致
    enum AsiakasVeroLaji { KAIKKI, EU, KOTIMAA, YKSITYINEN };
    Q_ENUM(AsiakasVeroLaji)

    explicit LaskuAlvCombo(QWidget* parent = nullptr);

    // 初始化：构建条目并设置默认/回填选择
    void alusta(AsiakasVeroLaji asiakasVerolaji = KAIKKI,
                int  alvkoodi = AlvKoodi::EIALV,
                bool ennakkolasku = false,
                const QDate& pvm = QDate());

    // 回填指定 ALV（种类 + 税率）
    void aseta(int alvkoodi, double alvprosentti = 0.0);

    // 读取当前选择
    int    veroKoodi() const;     // AlvKoodi::Koodi
    double veroProsentti() const; // 以百分数形式（如 24.0 / 25.5）

protected:
    // 语言切换时自动重建条目，保持当前选择
    void changeEvent(QEvent* e) override;

private:
    // 统一构建下拉条目（.cpp 中已实现）
    void buildItems(AsiakasVeroLaji asiakasVerolaji,
                    bool ennakkolasku,
                    const QDate& pvm);
};

#endif // LASKUALVCOMBO_H
