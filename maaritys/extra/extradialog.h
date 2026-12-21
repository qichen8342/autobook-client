/*
   Copyright (C) 2019 Arto Hyvättinen
   GPLv3 or later
*/
#ifndef EXTRADIALOG_H
#define EXTRADIALOG_H

#include <QDialog>

class QFormLayout;
class QLabel;
class ExtraDialogPrivate;

class ExtraDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ExtraDialog(QWidget* parent = nullptr);
    ~ExtraDialog() override;

    // 由调用方传入：对话框标题、字段定义(map["fields"])、已有值
    void init(const QString& title, const QVariantMap& map, const QVariantMap& values);

	// 新增：向后兼容旧调用点（values 为空）
	void init(const QString& title, const QVariantMap& map);
	
	
    QVariantMap values();  // 读取用户输入

protected:
    void changeEvent(QEvent* e) override;   // 语言切换时刷新可见文本

private:
    QFormLayout* initFields(const QVariantList& fields, const QVariantMap& values);

private:
    ExtraDialogPrivate* d = nullptr;  // PIMPL：保存原始多语言与布局指针
    // 这三个是页眉/简介/页脚 Label，语言切换时要更新
    QLabel* headerLabel_ = nullptr;
    QLabel* introLabel_  = nullptr;
    QLabel* footerLabel_ = nullptr;
};

#endif // EXTRADIALOG_H
