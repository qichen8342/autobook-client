/*
   See license header in kielicombo.h
*/
#include "kielicombo.h"
#include "kielet.h"

#include <QIcon>
#include <QEvent>
#include <QSignalBlocker>
#include <utility>

KieliCombo::KieliCombo(QWidget *parent)
    : QComboBox(parent)
{
    // 用户手动选择 -> 处理
    connect(this, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &KieliCombo::onIndexChanged);

    // 监听全局语言变更 -> 同步当前显示项（避免来回抖动，用阻断器）
    if (auto k = Kielet::instanssi()) {
        connect(k, &Kielet::kieliVaihtui, this, [this](const QString& koodi){
            // Raportin/datan kielivalinta ei seuraa globaalia kieltä
            if (!vaikuttaaUiin()) return;
            const QSignalBlocker block(this);
            int idx = findData(koodi);
            if (idx >= 0) setCurrentIndex(idx);
        });
    }

    alusta();
}

void KieliCombo::alusta()
{
    if (m_updating) return;
    m_updating = true;

    // 重建下拉列表时阻断本控件信号，避免触发 onIndexChanged -> 语言切换 -> 再次 alusta 的循环
    const QSignalBlocker blocker(this);
    // 重建前记住当前选择：报表语言等不应在界面刷新时被重置为 UI 语言
    const QString aiempi = currentData().toString();
    clear();

    // 逐个加入可选语言（图标、显示名、多语言码）
    if (auto k = Kielet::instanssi()) {
        const auto lista = k->kielet();
        for (const auto &kieli : std::as_const(lista)) {
            addItem(QIcon(kieli.lippu()), kieli.nimi(), kieli.lyhenne());
        }
        // affectUi：选中当前 UI 语言；否则保留原选择，首次才用 UI 语言
        const QString uiCode = k->uiKieli().isEmpty() ? k->nykyinen() : k->uiKieli();
        int index = (!vaikuttaaUiin() && !aiempi.isEmpty()) ? findData(aiempi) : -1;
        if (index < 0) index = findData(uiCode);
        if (index >= 0) setCurrentIndex(index);
    }

    m_updating = false;
}

void KieliCombo::valitse(const QString &kielikoodi)
{
    const QSignalBlocker blocker(this); // 防止 setCurrentIndex 触发 onIndexChanged
    int index = findData(kielikoodi);
    if (index > -1) setCurrentIndex(index);
}

QString KieliCombo::kieli() const
{
    return currentData().toString();
}

void KieliCombo::changeEvent(QEvent *event)
{
    QComboBox::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        // UI 文本变更时重建本控件（仅刷新可见文本与当前项）
        alusta();
    }
}

void KieliCombo::onIndexChanged(int idx)
{
    if (m_updating) return;
    if (idx < 0) return;

    const QString code = itemData(idx).toString();
    if (code.isEmpty()) return;

    // 读取“是否影响 UI”的最终决定：
    // 1) 先取成员变量 m_affectUi（可通过 setAffectUi 设置）
    // 2) 如存在同名动态属性，则以动态属性为准（兼容 setProperty("affectUi", false) 的旧用法）
    const bool affect = vaikuttaaUiin();

    if (auto k = Kielet::instanssi()) {
        if (affect) {
            // 仅当确实不同才切换，避免无谓刷新
            if (code != k->uiKieli()) {
                // 新接口：切换全局 UI 语言（加载 .qm、更新 QLocale，并发出 kieliVaihtui）
                k->valitseUiKieli(code);
            }
        } else {
            // 不影响 UI：什么都不做（只保留下拉的选择，用于 JSON/数据语言）
            // 需要时你可以在外层读取 this->kieli() 并保存到设置：
            // AsetusModel::instanssi()->set("tilikarttaKieli", code);
        }
    }
}

bool KieliCombo::vaikuttaaUiin() const
{
    // 动态属性优先（兼容 setProperty("affectUi", false) 的旧用法），否则用成员变量
    const QVariant prop = property("affectUi");
    return prop.isValid() ? prop.toBool() : m_affectUi;
}
