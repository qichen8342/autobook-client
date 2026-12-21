#include "extradialog.h"

#include <QVBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QLineEdit>
#include <QRegularExpressionValidator>
#include <QComboBox>
#include <QPlainTextEdit>
#include <QEvent>
#include <QDate>

#include "db/kirjanpito.h"
#include "tools/kpdateedit.h"
#include "kieli/monikielinen.h"
#include "db/tilinvalintaline.h"
#include "tools/tilicombo.h"

// 私有数据：保存原始多语言数据和布局，用于 LanguageChange 重建可见文本
class ExtraDialogPrivate {
public:
    QVariantList fields_;          // map["fields"]
    QVariantMap values_;           // 初始值
    QVariant   header_;            // map["header"] 原始多语言对象（QVariantMap / QString(JSON)）
    QVariant   intro_;             // map["intro"]
    QVariant   footer_;            // map["footer"]
    QFormLayout* formLayout_ = nullptr;
};

ExtraDialog::ExtraDialog(QWidget *parent)
    : QDialog(parent),
    d(new ExtraDialogPrivate)
{
}

ExtraDialog::~ExtraDialog()
{
    delete d;
}

void ExtraDialog::init(const QString &title, const QVariantMap &map, const QVariantMap &values)
{
    setWindowTitle(title);

    // 记住数据以便语言切换时刷新
    d->fields_ = map.value(QStringLiteral("fields")).toList();
    d->values_ = values;
    d->header_ = map.value(QStringLiteral("header"));
    d->intro_  = map.value(QStringLiteral("intro"));
    d->footer_ = map.value(QStringLiteral("footer"));

    auto* mainLayout = new QVBoxLayout();

    // 顶部多语言文本
    Monikielinen header(d->header_);
    Monikielinen intro(d->intro_);

    headerLabel_ = new QLabel(header.teksti());
    headerLabel_->setStyleSheet("font-weight: bold");
    introLabel_  = new QLabel(intro.teksti());
    introLabel_->setWordWrap(true);

    mainLayout->addWidget(headerLabel_);
    mainLayout->addWidget(introLabel_);

    // 创建并保存表单布局
    d->formLayout_ = initFields(d->fields_, d->values_);
    mainLayout->addLayout(d->formLayout_);

    const QString helpUrl = map.value(QStringLiteral("help")).toString();

    mainLayout->addStretch();

    // 底部多语言文本
    Monikielinen footer(d->footer_);
    footerLabel_ = new QLabel(footer.teksti());
    footerLabel_->setWordWrap(true);
    mainLayout->addWidget(footerLabel_);

    auto* bbox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Help);
    connect(bbox, &QDialogButtonBox::accepted, this, &ExtraDialog::accept);
    connect(bbox, &QDialogButtonBox::rejected, this, &ExtraDialog::reject);
    connect(bbox, &QDialogButtonBox::helpRequested, this, [helpUrl] { kp()->ohje(helpUrl);});
    mainLayout->addWidget(bbox);

    setLayout(mainLayout);
}

void ExtraDialog::init(const QString& title, const QVariantMap& map)
{
    init(title, map, QVariantMap{});  // 兼容旧调用：无初始值
}

QVariantMap ExtraDialog::values()
{
    QVariantMap data;

    for(QWidget* widget : findChildren<QWidget*>()) {
        const QString id = widget->objectName();
        if (id.isEmpty()) continue;

        if (auto* kpdate = qobject_cast<KpDateEdit*>(widget)) {
            data.insert(id, kpdate->date().toString("yyyy-MM-dd"));
            continue;
        }

        if (auto* tiliEdit = qobject_cast<TilinvalintaLine*>(widget)) {
            data.insert(id, tiliEdit->valittuTilinumero());
            continue;
        }

        if (auto* tcombo = qobject_cast<TiliCombo*>(widget)) {
            data.insert(id, tcombo->valittuTilinumero());
            continue;
        }

        if (auto* lineEdit = qobject_cast<QLineEdit*>(widget)) {
            data.insert(id, lineEdit->text());
            continue;
        }

        if (auto* combo = qobject_cast<QComboBox*>(widget)) {
            data.insert(id, combo->currentData().toString());
            continue;
        }

        if (auto* editor = qobject_cast<QPlainTextEdit*>(widget)) {
            data.insert(id, editor->toPlainText());
            continue;
        }
    }
    return data;
}

QFormLayout* ExtraDialog::initFields(const QVariantList &fields, const QVariantMap &values)
{
    auto* layout = new QFormLayout();

    for (const auto& item : fields) {
        const QVariantMap map = item.toMap();

        Monikielinen label(map.value("label"));
        const QString type  = map.value("type").toString();
        const QString id    = map.value("id").toString();
        const QString value = map.contains("value")
                                  ? map.value("value").toString()
                                  : values.value(id, QString()).toString();

        QWidget* widget = nullptr;

        if (type == QLatin1String("text")) {
            auto* edit = new QLineEdit();
            if (!value.isEmpty()) edit->setText(value);
            if (map.contains("regexp"))
                edit->setValidator(new QRegularExpressionValidator(QRegularExpression(map.value("regexp").toString()), edit));
            widget = edit;

        } else if (type == QLatin1String("date")) {
            auto* edit = new KpDateEdit();
            if (!value.isEmpty()) edit->setDate(QDate::fromString(value, Qt::ISODate));
            edit->setDateRange(map.value("min", QDate()).toDate(),
                               map.value("max", QDate()).toDate());
            widget = edit;

        } else if (type == QLatin1String("select")) {
            auto* box = new QComboBox();
            const auto options = map.value("options").toList();
            box->setObjectName(id);

            // 保存原始多语言文本在 UserRole+1，显示文本在 DisplayRole
            for (const auto& citem : options) {
                const QVariantMap cMap = citem.toMap();
                Monikielinen ctext(cMap.value("text"));
                const QString visible = ctext.teksti();
                const QVariant val = cMap.value("value").toString();

                // 插入条目
                box->addItem(visible, val);
                // 存原始多语言对象在 UserRole+1（QVariantMap / JSON 字符串都可）
                const int row = box->count() - 1;
                box->setItemData(row, cMap.value("text"), Qt::UserRole + 1);
            }

            if (!value.isEmpty()) {
                const int idx = box->findData(value);
                if (idx >= 0) box->setCurrentIndex(idx);
            }
            widget = box;

        } else if (type == QLatin1String("accountline")) {
            auto* edit = new TilinvalintaLine();
            edit->asetaModel(kp()->tilit());
            if (map.contains("filter"))
                edit->suodataTyypilla(map.value("filter").toString());
            if (!value.isEmpty())
                edit->valitseTiliNumerolla(value.toInt());
            widget = edit;

        } else if (type == QLatin1String("accountcombo")) {
            auto* edit = new TiliCombo();
            if (map.contains("filter"))
                edit->suodataTyypilla(map.value("filter").toString());
            if (!value.isEmpty())
                edit->valitseTili(value.toInt());
            widget = edit;

        } else if (type == QLatin1String("textedit")) {
            auto* edit = new QPlainTextEdit();
            if (!value.isEmpty())
                edit->setPlainText(value);
            widget = edit;
        }

        if (widget) {
            widget->setObjectName(id);
            layout->addRow(label.teksti(), widget);
        }
    }

    return layout;
}

/* ---------------- 语言切换：刷新页眉/简介/页脚 + 每行 label 与 select 选项 ---------------- */
void ExtraDialog::changeEvent(QEvent* e)
{
    QDialog::changeEvent(e);
    if (e->type() != QEvent::LanguageChange || !d->formLayout_)
        return;

    // 顶部/底部文本
    if (headerLabel_) { Monikielinen m(d->header_); headerLabel_->setText(m.teksti()); }
    if (introLabel_)  { Monikielinen m(d->intro_ ); introLabel_->setText(m.teksti());  }
    if (footerLabel_) { Monikielinen m(d->footer_); footerLabel_->setText(m.teksti()); }

    // 表单行：刷新 label 与 select 的可见文本
    const int rows = d->formLayout_->rowCount();
    for (int r = 0; r < rows; ++r) {
        // 刷新 label
        if (QLayoutItem* li = d->formLayout_->itemAt(r, QFormLayout::LabelRole)) {
            if (auto* lbl = qobject_cast<QLabel*>(li->widget())) {
                if (r < d->fields_.size()) {
                    const QVariantMap field = d->fields_.at(r).toMap();
                    Monikielinen label(field.value("label"));
                    lbl->setText(label.teksti());
                }
            }
        }
        // 刷新 select 的选项文本
        if (QLayoutItem* fi = d->formLayout_->itemAt(r, QFormLayout::FieldRole)) {
            if (auto* box = qobject_cast<QComboBox*>(fi->widget())) {
                for (int i = 0; i < box->count(); ++i) {
                    const QVariant v = box->itemData(i, Qt::UserRole + 1);
                    if (!v.isNull()) {
                        Monikielinen ctext(v);
                        box->setItemText(i, ctext.teksti());
                    }
                }
            }
        }
    }
}
