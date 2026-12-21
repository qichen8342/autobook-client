/*
   Copyright (C) 2026 AutoBook Oy
   GPLv3 or later.
*/
#include "opensourcelisenssidialogi.h"

#include "kieli/kielet.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QTextBrowser>
#include <QPushButton>
#include <QFrame>

namespace {

// Full, unabridged copyright + GPLv3 notice, per UI language. This is the legal
// text that used to live on the start page; the welcome page now shows only a
// summary and opens this dialog for the complete text.
QString lisenssiOtsikko(const QString& k)
{
    if( k.startsWith("zh") ) return QStringLiteral("AutoBook 开源许可与版权声明");
    if( k.startsWith("sv") ) return QStringLiteral("AutoBook öppen källkod och upphovsrätt");
    if( k.startsWith("uk") ) return QStringLiteral("AutoBook з відкритим кодом і повідомлення про авторські права");
    if( k.startsWith("en") ) return QStringLiteral("AutoBook open source & copyright notice");
    if( k.startsWith("ru") ) return QStringLiteral("AutoBook: открытый код и авторские права");
    if( k.startsWith("et") ) return QStringLiteral("AutoBooki avatud lähtekood ja autoriõigus");
    if( k.startsWith("tr") ) return QStringLiteral("AutoBook açık kaynak ve telif hakkı bildirimi");
    if( k.startsWith("fa") ) return QStringLiteral("متن‌باز و اعلامیه حق نشر AutoBook");
    if( k.startsWith("es") ) return QStringLiteral("AutoBook: código abierto y aviso de copyright");
    if( k.startsWith("th") ) return QStringLiteral("ประกาศโอเพนซอร์สและลิขสิทธิ์ของ AutoBook");
    if( k.startsWith("vi") ) return QStringLiteral("AutoBook: mã nguồn mở và thông báo bản quyền");
    return QStringLiteral("AutoBookin avoin lähdekoodi ja tekijänoikeudet");
}

QString suljeTeksti(const QString& k)
{
    if( k.startsWith("zh") ) return QStringLiteral("关闭");
    if( k.startsWith("sv") ) return QStringLiteral("Stäng");
    if( k.startsWith("uk") ) return QStringLiteral("Закрити");
    if( k.startsWith("en") ) return QStringLiteral("Close");
    if( k.startsWith("ru") ) return QStringLiteral("Закрыть");
    if( k.startsWith("et") ) return QStringLiteral("Sulge");
    if( k.startsWith("tr") ) return QStringLiteral("Kapat");
    if( k.startsWith("fa") ) return QStringLiteral("بستن");
    if( k.startsWith("es") ) return QStringLiteral("Cerrar");
    if( k.startsWith("th") ) return QStringLiteral("ปิด");
    if( k.startsWith("vi") ) return QStringLiteral("Đóng");
    return QStringLiteral("Sulje");
}

// The licence notice and disclaimer are shown in English only, for every UI
// language: one authoritative text instead of translations that could drift.
QString lisenssiHtml(const QString& /*k*/)
{
    return QStringLiteral(
        "<h3>1. Origin of the software</h3>"
        "<p>The AutoBook client is local software that runs together with the AutoBook cloud-based AI financial system. It has been developed by modifying, extending and customising Kitsas, the open-source accounting software created by Arto Hyvättinen and Kitsas Oy. The multilingual chart of accounts and entry names have been translated from the Finnish standard chart of accounts; in the event of any ambiguity between a translation and the original Finnish text, the Finnish original prevails.</p>"
        "<h3>2. Copyright</h3>"
        "<p>The copyright of the original software and code belongs to its original authors. AutoBook Oy holds the copyright to the new features, modifications, system integration and other code it has developed itself.</p>"
        "<h3>3. GNU GPLv3</h3>"
        "<p>This software is released under the GNU General Public License Version 3 (GPLv3). You may run, copy, modify and redistribute it under the terms of the GPLv3. Nothing in this notice adds restrictions to, or overrides, the GPLv3; in case of conflict, the GPLv3 prevails.</p>"
        "<p>The complete corresponding source code of this version is available at <a href=\"https://github.com/qichen8342/autobook-client\">https://github.com/qichen8342/autobook-client</a>.</p>"
        "<h3>4. Trademarks</h3>"
        "<p>The GPLv3 does not grant rights to the names or trademarks of AutoBook Oy or Kitsas Oy. This version is not released, endorsed or supported by Kitsas Oy.</p>"
        "<h3>5. Full licence</h3>"
        "<p>See the full <a href=\"ohje:/lisenssi\">GNU General Public License Version 3</a> text.</p>"
        "<h3>6. Third-party components</h3>"
        "<p>AutoBook includes the following third-party components, each under its own licence. The licence texts are in the <i>licenses</i> folder of the installation (THIRD-PARTY-NOTICES.txt).</p>"
        "<ul>"
        "<li>Qt 6.8.3 &ndash; GNU LGPL v3 (dynamically linked; the Qt DLLs may be replaced). Source: <a href=\"https://download.qt.io/archive/qt/6.8/6.8.3/single/\">download.qt.io</a>. Qt WebEngine includes Chromium and its third-party components.</li>"
        "<li>OpenSSL 3 &ndash; Apache License 2.0</li>"
        "<li>OpenJPEG &ndash; BSD 2-Clause</li>"
        "<li>WinSparkle &ndash; MIT</li>"
        "<li>Lucide icons &ndash; ISC</li>"
        "<li>GNU FreeFont (FreeSans, FreeMono) &ndash; GNU GPL v3 with font exception</li>"
        "</ul>"
        "<h3>7. No warranty</h3>"
        "<p>This program is distributed WITHOUT ANY WARRANTY, to the extent permitted by applicable law, without even the implied warranty of merchantability or fitness for a particular purpose.</p>"
        "<h3>8. Cloud service disclaimer</h3>"
        "<p>Account classifications, matching results, accounting suggestions and other output generated with AI are drafts for the user's review and do not constitute accounting, tax or legal advice. The user remains responsible for the accuracy and legal compliance of the final bookkeeping, filings and tax payments; statutory obligations are not transferred by using AutoBook. This does not exclude or limit any liability AutoBook Oy has for its own breach of contract, lack of reasonable care or breach of law, nor any rights the user has under mandatory law.</p>"
        "<p>Customer data is processed using Google Cloud and other disclosed service providers in accordance with the GDPR. Users are advised to back up their data regularly. Use of the cloud service is governed by the AutoBook Terms of Service.</p>");
}

} // namespace

OpenSourceLisenssiDialogi::OpenSourceLisenssiDialogi(QWidget* parent) :
    QDialog(parent)
{
    const QString kieli = Kielet::instanssi() ? Kielet::instanssi()->uiKieli() : QStringLiteral("fi");

    setWindowTitle( lisenssiOtsikko(kieli) );
    resize(760, 620);
    setMinimumSize(640, 480);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(16);

    auto* otsikko = new QLabel(lisenssiOtsikko(kieli), this);
    otsikko->setStyleSheet(QStringLiteral("font-size: 22px; font-weight: 700; color: #101828;"));
    otsikko->setWordWrap(true);
    layout->addWidget(otsikko);

    auto* selain = new QTextBrowser(this);
    selain->setOpenExternalLinks(true);
    selain->setReadOnly(true);
    selain->setFrameShape(QFrame::StyledPanel);
    selain->setStyleSheet(QStringLiteral(
        "QTextBrowser { background: #ffffff; border: 1px solid #E4E7EC; border-radius: 8px;"
        " padding: 6px; color: #344054; font-size: 14px; }"));
    selain->setHtml(lisenssiHtml(kieli));
    layout->addWidget(selain, 1);

    auto* napit = new QHBoxLayout();
    napit->addStretch();
    auto* sulje = new QPushButton(suljeTeksti(kieli), this);
    sulje->setMinimumSize(88, 38);
    sulje->setDefault(true);
    sulje->setStyleSheet(QStringLiteral(
        "QPushButton { background: #2563EB; color: #fff; border: none; border-radius: 8px;"
        " padding: 0 18px; font-size: 14px; font-weight: 600; }"
        "QPushButton:hover { background: #1D4ED8; }"
        "QPushButton:pressed { background: #1E40AF; }"));
    connect(sulje, &QPushButton::clicked, this, &QDialog::accept);
    napit->addWidget(sulje);
    layout->addLayout(napit);
}
