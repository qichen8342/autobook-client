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
#ifndef KIELICOMBO_H
#define KIELICOMBO_H

#include <QComboBox>

class AbstraktiKielet;

/**
 * @brief 通用语言选择下拉
 *
 * - 默认（affectUi = false）：只改变本控件的值，用于报表语言、“数据/JSON 显示语言”等场景，
 *   不改全局 UI 语言；界面刷新时保留用户已选的语言。
 * - 设置 affectUi = true 时：用户选择会切换全局 UI 语言，并跟随全局语言变化。
 *
 * 默认值曾经是 true：报表语言下拉（如“会计资料”的报表语言）被程序设置为财报语言时，
 * 会把整个程序界面切成芬兰语，并引发 LanguageChange 连锁刷新（请求风暴、卡死）。
 */
class KieliCombo : public QComboBox
{
    Q_OBJECT
    Q_PROPERTY(bool affectUi READ affectUi WRITE setAffectUi)

public:
    explicit KieliCombo(QWidget* parent = nullptr);

    // 重新构建下拉内容（内部会使用 QSignalBlocker 在 cpp 中阻断信号）
    void alusta();

    // 选择指定语言码（如 "fi"、"en"、"zh"）
    void valitse(const QString& kielikoodi);

    // 返回当前语言码
    QString kieli() const;

    // 开关：是否影响全局 UI 语言（默认 false）
    bool affectUi() const { return m_affectUi; }
    void setAffectUi(bool on) { m_affectUi = on; }

protected:
    void changeEvent(QEvent *event) override;

private slots:
    // 监听索引变化；在 cpp 中做去抖、防递归与“未改变不切换”的判断
    void onIndexChanged(int idx);

private:
    // 防止递归/重入：在执行语言切换与重建时置 true
    bool m_updating = false;

    // 是否影响全局 UI（默认 false）
    bool m_affectUi = false;

    // affectUi 的最终值（成员变量或同名动态属性）
    bool vaikuttaaUiin() const;
};

#endif // KIELICOMBO_H
