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
#include "kielet.h"

#include <QFile>
#include <QFontDatabase>
#include <QJsonDocument>

#include <QDebug>
#include <QApplication>
#include <QSettings>
#include <QLocale>
#include <QCoreApplication>
#include <QTimer>
#include <QCalendarWidget>
#include <QHeaderView>
#include <QAbstractItemModel>
#include <QEvent>

namespace {

QStringList supportedUiLanguageCodes()
{
    return {
        QStringLiteral("fi"),
        QStringLiteral("sv"),
        QStringLiteral("en"),
        QStringLiteral("zh"),
        QStringLiteral("ru"),
        QStringLiteral("et"),
        QStringLiteral("tr"),
        QStringLiteral("fa"),
        QStringLiteral("th"),
        QStringLiteral("es"),
        QStringLiteral("vi"),
        QStringLiteral("uk"),
        QStringLiteral("ar")
    };
}

QString normalizeUiLanguageCode(const QString& language)
{
    const QString normalized = language.trimmed().toLower();
    if( normalized.startsWith("zh") ) {
        return "zh";
    }
    if( normalized.startsWith("sv") ) {
        return "sv";
    }
    if( normalized.startsWith("en") ) {
        return "en";
    }
    if( normalized.startsWith("ru") ) {
        return "ru";
    }
    if( normalized.startsWith("et") ) {
        return "et";
    }
    if( normalized.startsWith("tr") ) {
        return "tr";
    }
    if( normalized.startsWith("fa") ) {
        return "fa";
    }
    if( normalized.startsWith("th") ) {
        return "th";
    }
    if( normalized.startsWith("es") ) {
        return "es";
    }
    if( normalized.startsWith("vi") ) {
        return "vi";
    }
    if( normalized.startsWith("uk") ) {
        return "uk";
    }
    if( normalized.startsWith("ar") ) {
        return "ar";
    }
    return "fi";
}

QStringList translatorLanguageCandidates(const QString& language)
{
    if( language == "zh" ) {
        return { "zh_CN" };
    }
    return { language };
}

QStringList contentLanguageCandidates(const QString& language)
{
    if( language == "zh" ) {
        return { "zh", "zh_CN" };
    }
    return { language };
}

QString firstMatchingLanguageCode(const QStringList& availableCodes, const QString& preferredLanguage)
{
    for( const QString& candidate : contentLanguageCandidates(preferredLanguage) ) {
        if( availableCodes.contains(candidate) ) {
            return candidate;
        }
    }
    return QString();
}

Monikielinen cleanFallbackLanguageNames(const QString& code);

Monikielinen mergedFallbackLanguageNames(const QString& code, const QVariant& value)
{
    Monikielinen names(value);
    const Monikielinen fallback = cleanFallbackLanguageNames(code);
    for( const QString& language : { QStringLiteral("fi"),
                                     QStringLiteral("sv"),
                                     QStringLiteral("en"),
                                     QStringLiteral("zh"),
                                     QStringLiteral("ru"),
                                     QStringLiteral("et"),
                                     QStringLiteral("tr"),
                                     QStringLiteral("fa"),
                                     QStringLiteral("th"),
                                     QStringLiteral("es"),
                                     QStringLiteral("vi"),
                                     QStringLiteral("uk"),
                                     QStringLiteral("ar") } ) {
        if( names.kaannos(language).isEmpty() ) {
            names.aseta(fallback.kaannos(language), language);
        }
    }
    return names;
}

bool loadTranslatorWithCandidates(QTranslator& translator, const QString& prefix, const QString& language, const QString& trDir)
{
    for( const QString& candidate : translatorLanguageCandidates(language) ) {
        if( translator.load(prefix + "_" + candidate + ".qm", trDir) ||
            translator.load(prefix + "_" + candidate + ".qm", ":/tr/")) {
            return true;
        }
    }
    return false;
}

QVariantMap fallbackLanguageNameMap(const QString& code)
{
    QVariantMap names;
    if( code == "zh" ) {
        names.insert("fi", QStringLiteral("kiina"));
        names.insert("sv", QStringLiteral("kinesiska"));
        names.insert("en", QStringLiteral("Chinese"));
        names.insert("zh", QStringLiteral("中文"));
        names.insert("ru", QStringLiteral("китайский"));
        names.insert("et", QStringLiteral("hiina"));
        names.insert("tr", QStringLiteral("Çince"));
        names.insert("fa", QStringLiteral("چینی"));
        names.insert("th", QStringLiteral("จีน"));
        names.insert("es", QStringLiteral("chino"));
        names.insert("vi", QStringLiteral("tiếng Trung"));
        names.insert("ar", QStringLiteral("الصينية"));
    } else if( code == "en" ) {
        names.insert("fi", QStringLiteral("englanti"));
        names.insert("sv", QStringLiteral("engelska"));
        names.insert("en", QStringLiteral("English"));
        names.insert("zh", QStringLiteral("英语"));
        names.insert("ru", QStringLiteral("английский"));
        names.insert("et", QStringLiteral("inglise"));
        names.insert("tr", QStringLiteral("İngilizce"));
        names.insert("fa", QStringLiteral("انگلیسی"));
        names.insert("th", QStringLiteral("อังกฤษ"));
        names.insert("es", QStringLiteral("inglés"));
        names.insert("vi", QStringLiteral("tiếng Anh"));
        names.insert("ar", QStringLiteral("الإنجليزية"));
    } else if( code == "sv" ) {
        names.insert("fi", QStringLiteral("ruotsi"));
        names.insert("sv", QStringLiteral("svenska"));
        names.insert("en", QStringLiteral("Swedish"));
        names.insert("zh", QStringLiteral("瑞典语"));
        names.insert("ru", QStringLiteral("шведский"));
        names.insert("et", QStringLiteral("rootsi"));
        names.insert("tr", QStringLiteral("İsveççe"));
        names.insert("fa", QStringLiteral("سوئدی"));
        names.insert("th", QStringLiteral("สวีเดน"));
        names.insert("es", QStringLiteral("sueco"));
        names.insert("vi", QStringLiteral("tiếng Thụy Điển"));
        names.insert("ar", QStringLiteral("السويدية"));
    } else if( code == "ru" ) {
        names.insert("fi", QStringLiteral("venäjä"));
        names.insert("sv", QStringLiteral("ryska"));
        names.insert("en", QStringLiteral("Russian"));
        names.insert("zh", QStringLiteral("俄语"));
        names.insert("ru", QStringLiteral("русский"));
        names.insert("et", QStringLiteral("vene"));
        names.insert("tr", QStringLiteral("Rusça"));
        names.insert("fa", QStringLiteral("روسی"));
        names.insert("th", QStringLiteral("รัสเซีย"));
        names.insert("es", QStringLiteral("ruso"));
        names.insert("vi", QStringLiteral("tiếng Nga"));
        names.insert("ar", QStringLiteral("الروسية"));
    } else if( code == "et" ) {
        names.insert("fi", QStringLiteral("viro"));
        names.insert("sv", QStringLiteral("estniska"));
        names.insert("en", QStringLiteral("Estonian"));
        names.insert("zh", QStringLiteral("爱沙尼亚语"));
        names.insert("ru", QStringLiteral("эстонский"));
        names.insert("et", QStringLiteral("eesti"));
        names.insert("tr", QStringLiteral("Estonca"));
        names.insert("fa", QStringLiteral("استونیایی"));
        names.insert("th", QStringLiteral("เอสโตเนีย"));
        names.insert("es", QStringLiteral("estonio"));
        names.insert("vi", QStringLiteral("tiếng Estonia"));
        names.insert("ar", QStringLiteral("الإستونية"));
    } else if( code == "tr" ) {
        names.insert("fi", QStringLiteral("turkki"));
        names.insert("sv", QStringLiteral("turkiska"));
        names.insert("en", QStringLiteral("Turkish"));
        names.insert("zh", QStringLiteral("土耳其语"));
        names.insert("ru", QStringLiteral("турецкий"));
        names.insert("et", QStringLiteral("türgi"));
        names.insert("tr", QStringLiteral("Türkçe"));
        names.insert("fa", QStringLiteral("ترکی"));
        names.insert("th", QStringLiteral("ตุรกี"));
        names.insert("es", QStringLiteral("turco"));
        names.insert("vi", QStringLiteral("tiếng Thổ Nhĩ Kỳ"));
        names.insert("ar", QStringLiteral("التركية"));
    } else if( code == "fa" ) {
        names.insert("fi", QStringLiteral("persia"));
        names.insert("sv", QStringLiteral("persiska"));
        names.insert("en", QStringLiteral("Persian"));
        names.insert("zh", QStringLiteral("波斯语"));
        names.insert("ru", QStringLiteral("персидский"));
        names.insert("et", QStringLiteral("pärsia"));
        names.insert("tr", QStringLiteral("Farsça"));
        names.insert("fa", QStringLiteral("فارسی"));
        names.insert("th", QStringLiteral("เปอร์เซีย"));
        names.insert("es", QStringLiteral("persa"));
        names.insert("vi", QStringLiteral("tiếng Ba Tư"));
        names.insert("ar", QStringLiteral("الفارسية"));
    } else if( code == "th" ) {
        names.insert("fi", QStringLiteral("thai"));
        names.insert("sv", QStringLiteral("thailändska"));
        names.insert("en", QStringLiteral("Thai"));
        names.insert("zh", QStringLiteral("泰语"));
        names.insert("ru", QStringLiteral("тайский"));
        names.insert("et", QStringLiteral("tai"));
        names.insert("tr", QStringLiteral("Tayca"));
        names.insert("fa", QStringLiteral("تایلندی"));
        names.insert("th", QStringLiteral("ไทย"));
        names.insert("es", QStringLiteral("tailandés"));
        names.insert("vi", QStringLiteral("tiếng Thái"));
        names.insert("ar", QStringLiteral("التايلاندية"));
    } else if( code == "es" ) {
        names.insert("fi", QStringLiteral("espanja"));
        names.insert("sv", QStringLiteral("spanska"));
        names.insert("en", QStringLiteral("Spanish"));
        names.insert("zh", QStringLiteral("西班牙语"));
        names.insert("ru", QStringLiteral("испанский"));
        names.insert("et", QStringLiteral("hispaania"));
        names.insert("tr", QStringLiteral("İspanyolca"));
        names.insert("fa", QStringLiteral("اسپانیایی"));
        names.insert("th", QStringLiteral("สเปน"));
        names.insert("es", QStringLiteral("español"));
        names.insert("vi", QStringLiteral("tiếng Tây Ban Nha"));
        names.insert("ar", QStringLiteral("الإسبانية"));
    } else if( code == "uk" ) {
        names.insert("fi", QStringLiteral("ukraina"));
        names.insert("sv", QStringLiteral("ukrainska"));
        names.insert("en", QStringLiteral("Ukrainian"));
        names.insert("zh", QStringLiteral("乌克兰语"));
        names.insert("ru", QStringLiteral("украинский"));
        names.insert("et", QStringLiteral("ukraina"));
        names.insert("tr", QStringLiteral("Ukraynaca"));
        names.insert("fa", QStringLiteral("اوکراینی"));
        names.insert("th", QStringLiteral("ยูเครน"));
        names.insert("es", QStringLiteral("ucraniano"));
        names.insert("vi", QStringLiteral("tiếng Ukraina"));
        names.insert("uk", QStringLiteral("Українська"));
        names.insert("ar", QStringLiteral("الأوكرانية"));
    } else if( code == "vi" ) {
        names.insert("fi", QStringLiteral("vietnam"));
        names.insert("sv", QStringLiteral("vietnamesiska"));
        names.insert("en", QStringLiteral("Vietnamese"));
        names.insert("zh", QStringLiteral("越南语"));
        names.insert("ru", QStringLiteral("вьетнамский"));
        names.insert("et", QStringLiteral("vietnami"));
        names.insert("tr", QStringLiteral("Vietnamca"));
        names.insert("fa", QStringLiteral("ویتنامی"));
        names.insert("th", QStringLiteral("เวียดนาม"));
        names.insert("es", QStringLiteral("vietnamita"));
        names.insert("vi", QStringLiteral("Tiếng Việt"));
        names.insert("ar", QStringLiteral("الفيتنامية"));
    } else if( code == "ar" ) {
        names.insert("fi", QStringLiteral("arabia"));
        names.insert("sv", QStringLiteral("arabiska"));
        names.insert("en", QStringLiteral("Arabic"));
        names.insert("zh", QStringLiteral("阿拉伯语"));
        names.insert("ru", QStringLiteral("арабский"));
        names.insert("et", QStringLiteral("araabia"));
        names.insert("tr", QStringLiteral("Arapça"));
        names.insert("fa", QStringLiteral("عربی"));
        names.insert("th", QStringLiteral("อาหรับ"));
        names.insert("es", QStringLiteral("árabe"));
        names.insert("vi", QStringLiteral("tiếng Ả Rập"));
        names.insert("uk", QStringLiteral("арабська"));
        names.insert("ar", QStringLiteral("العربية"));
    } else {
        names.insert("fi", QStringLiteral("suomi"));        names.insert("sv", QStringLiteral("finska"));
        names.insert("en", QStringLiteral("Finnish"));
        names.insert("zh", QStringLiteral("芬兰语"));
        names.insert("ru", QStringLiteral("финский"));
        names.insert("et", QStringLiteral("soome"));
        names.insert("tr", QStringLiteral("Fince"));
        names.insert("fa", QStringLiteral("فنلاندی"));
        names.insert("th", QStringLiteral("ฟินแลนด์"));
        names.insert("es", QStringLiteral("finés"));
        names.insert("vi", QStringLiteral("tiếng Phần Lan"));
        names.insert("ar", QStringLiteral("الفنلندية"));
    }
    static const QMap<QString, QString> ukrainianNames = {
        {"fi", QStringLiteral("фінська")}, {"sv", QStringLiteral("шведська")},
        {"en", QStringLiteral("англійська")}, {"zh", QStringLiteral("китайська")},
        {"ru", QStringLiteral("російська")}, {"et", QStringLiteral("естонська")},
        {"tr", QStringLiteral("турецька")}, {"fa", QStringLiteral("перська")},
        {"th", QStringLiteral("тайська")}, {"es", QStringLiteral("іспанська")},
        {"vi", QStringLiteral("в'єтнамська")}, {"uk", QStringLiteral("Українська")},
        {"ar", QStringLiteral("арабська")}
    };
    names.insert("uk", ukrainianNames.value(code));
    return names;
}

Monikielinen fallbackLanguageNames(const QString& code)
{
    return Monikielinen(fallbackLanguageNameMap(code));
}

Monikielinen cleanFallbackLanguageNames(const QString& code)
{
    return Monikielinen(fallbackLanguageNameMap(code));
}

}

Kielet::Kielet(const QString &tiedostonnimi)
{
    QFile file(tiedostonnimi);
    file.open(QIODevice::ReadOnly);
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    QVariant var = doc.toVariant();
    QVariantMap map = var.toMap();

    QMapIterator<QString,QVariant> iter(map);
    while( iter.hasNext() ) {
        iter.next();
        kaannokset_.insert(iter.key(), QMap<QString,QString>());
        QMapIterator<QString,QVariant> kiter(iter.value().toMap());
        while( kiter.hasNext()) {
            kiter.next();
            kaannokset_[iter.key()].insert(kiter.key(), kiter.value().toString());
        }
    }
    QStringList systeemiKielet = QLocale::system().uiLanguages();
    QString systeemiKieli = "fi";
    for( const QString& lang : systeemiKielet ) {
        const QString normalized = normalizeUiLanguageCode(lang);
        if( normalized != "fi" ) {
            systeemiKieli = normalized;
            break;
        }
    }
    QSettings settings;
    QString valintaKieli = settings.value("uiKieli").toString();

    valitseUiKieli(valintaKieli.isEmpty() ? systeemiKieli : valintaKieli );

    qApp->installTranslator(&appTranslator_);
    qApp->installTranslator(&qtBaseTranslator_);

    // Calendar popups get the UI-language locale, see eventFilter()
    qApp->installEventFilter(this);

    // Persian (fa) is the only right-to-left UI language. Set this once here,
    // at startup before any window exists -- NOT inside valitseUiKieli(),
    // which also runs on a live mid-session switch. setLayoutDirection()
    // broadcasts a LayoutDirectionChange event to every top-level widget,
    // the same kind of application-wide broadcast that installTranslator()/
    // removeTranslator() used to send (see valitseUiKieli()) and that caused
    // the heap corruption this file already works around: a nested
    // QMessageBox::exec() flooded with change events while the widget that
    // triggered the switch was mid-destruction. A live switch already only
    // takes effect after the user restarts (see UlkoasuMaaritys::vaihdaKieli),
    // so layout direction should do the same -- apply on next launch, never
    // broadcast into a running session.
    qApp->setLayoutDirection((uiKieli_ == "fa" || uiKieli_ == "ar") ? Qt::RightToLeft : Qt::LeftToRight);
}

void Kielet::alustaKielet(const QString &kaannostiedostonnimi)
{
    instanssi__ = new Kielet(kaannostiedostonnimi);    
}

Kielet *Kielet::instanssi()
{
    return instanssi__;
}

Kielet::~Kielet()
{

}

void Kielet::asetaKielet(const QString &json)
{
    kielet_.clear();
    QVariantMap map = QJsonDocument::fromJson(json.toUtf8()).toVariant().toMap();
    QMapIterator<QString,QVariant> iter(map);
    QStringList presentCodes;
    while(iter.hasNext()) {
        iter.next();
        const QString code = normalizeUiLanguageCode(iter.key());
        kielet_.append(qMakePair(code, mergedFallbackLanguageNames(code, iter.value())));
        presentCodes.append(code);
    }

    // Older books may still ship only the original content-language set.
    // Keep the full desktop language list selectable so bundled fallbacks work
    // even before the active book itself has been re-saved with new translations.
    for( const QString& code : supportedUiLanguageCodes() ) {
        if( !presentCodes.contains(code) ) {
            if( code == QStringLiteral("fi") ) {
                kielet_.prepend(qMakePair(code, cleanFallbackLanguageNames(code)));
            } else {
                kielet_.append(qMakePair(code, cleanFallbackLanguageNames(code)));
            }
        }
    }
}

void Kielet::valitseKieli(const QString &kieli)
{
    if( kieli.isEmpty() ) {
        const QString matchingUiLanguage = firstMatchingLanguageCode(kieliKoodit(), uiKieli());
        if( !matchingUiLanguage.isEmpty() ) {
            nykykieli_ = matchingUiLanguage;
        } else {
            nykykieli_ = kieliKoodit().value(0);
        }
    } else {
        const QString matchingRequestedLanguage = firstMatchingLanguageCode(kieliKoodit(), normalizeUiLanguageCode(kieli));
        nykykieli_ = matchingRequestedLanguage.isEmpty() ? kieliKoodit().value(0) : matchingRequestedLanguage;
    }

    emit kieliVaihtui(nykykieli_);
}

void Kielet::valitseUiKieli(const QString &kieli)
{
    uiKieli_ = normalizeUiLanguageCode(kieli);

    // appTranslator_/qtBaseTranslator_ stay installed once (see constructor);
    // only their content is reloaded here, synchronously and without ever
    // touching installTranslator()/removeTranslator() on this call stack.
    // Those two calls are what actually broadcast QEvent::LanguageChange to
    // every top-level widget in the application -- see
    // broadcastUiKieliVaihtui() below for why that broadcast has to happen
    // on its own, later turn of the event loop instead of here.
    const QString trDir = QCoreApplication::applicationDirPath() + "/tr";
    loadTranslatorWithCandidates(appTranslator_, "kitsas", uiKieli_, trDir);
    loadTranslatorWithCandidates(qtBaseTranslator_, "qtbase", uiKieli_, trDir);

    QSettings settings;
    settings.setValue("uiKieli", uiKieli_);

    // DO NOT make this follow uiKieli_ / the selected UI language. The
    // books are always Finnish-accounting books, and every numeric input
    // field (euro amounts, dates, ...) parses/formats through QLocale --
    // e.g. zh_CN uses '.' as the decimal separator where fi_FI uses ',',
    // so a locale that tracked the UI language would silently change how
    // the same typed number is interpreted the moment someone switches the
    // interface language, corrupting values the user already entered.
    // Language (QTranslator, above) and region are intentionally
    // decoupled: only the UI text changes, the locale always stays Finland.
    QLocale::setDefault(QLocale(QLocale::Finnish, QLocale::Finland));

    // The actual live-retranslate broadcast (installTranslator()/
    // removeTranslator(), which is what sends QEvent::LanguageChange to
    // every top-level widget, plus emitting uiKieliVaihtui()) used to run
    // right here, synchronously. That flooded the nested event processing
    // still on the stack from whatever UI action triggered the switch (e.g.
    // uiKieliCombo's own currentTextChanged) with retranslate/changeEvent
    // work across dozens of unrelated widgets -- one of those synchronous
    // reactions destroyed the very widget that was still running this
    // function, so it went on to dereference freed memory (confirmed access
    // violation reading a 0xF0F0F0F0 page-heap free-fill pointer). Posting
    // the broadcast instead, via a zero-delay QTimer, defers it to its own,
    // later turn of the event loop: by the time it runs, the call that
    // requested the switch has already returned and unwound off the stack,
    // so nothing there can be reading freed memory anymore even if a
    // listener destroys/rebuilds a widget in reaction. kieliPyyntoNro_ is
    // bumped on every call and captured by value, so if the user switches
    // languages again before the pending broadcast fires, only the latest
    // request's broadcast actually runs -- the stale one is a no-op.
    const int pyyntoNro = ++kieliPyyntoNro_;
    QTimer::singleShot(0, this, [this, pyyntoNro]() { broadcastUiKieliVaihtui(pyyntoNro); });
}

// Leventää vaakaotsikon sarakkeet, joihin otsikkoteksti ei mahdu (pitkät käännökset).
// Vain käyttäjän säädettävät sarakkeet; viimeistä venyvää tai automaattisia ei kosketa,
// eikä mitään kavenneta.
static void leveennaOtsikot(QHeaderView* otsikko)
{
    if( !otsikko || otsikko->orientation() != Qt::Horizontal || !otsikko->model() )
        return;
    const int viimeinen = otsikko->count() - 1;
    for( int i = 0; i <= viimeinen; ++i ) {
        if( otsikko->isSectionHidden(i) || otsikko->sectionResizeMode(i) != QHeaderView::Interactive )
            continue;
        if( i == viimeinen && otsikko->stretchLastSection() )
            continue;
        const QString teksti = otsikko->model()->headerData(i, Qt::Horizontal).toString();
        if( teksti.isEmpty() )
            continue;
        const int tarve = otsikko->fontMetrics().horizontalAdvance(teksti) + 16
                          + (otsikko->isSortIndicatorShown() ? 12 : 0);
        if( otsikko->sectionSize(i) < tarve )
            otsikko->resizeSection(i, tarve);
    }
}

bool Kielet::eventFilter(QObject *watched, QEvent *event)
{
    // The default locale is pinned to fi_FI for number/date parsing (see
    // valitseUiKieli()), so QCalendarWidget would show Finnish month and
    // weekday names. A calendar only displays dates, so it can safely follow
    // the UI language. Monday stays the first day of the week.
    if( event->type() == QEvent::Show ) {
        if( QHeaderView* otsikko = qobject_cast<QHeaderView*>(watched) ) {
            QTimer::singleShot(0, otsikko, [otsikko] { leveennaOtsikot(otsikko); });
            QTimer::singleShot(1500, otsikko, [otsikko] { leveennaOtsikot(otsikko); });
            // Taulukko saa usein sarakkeensa vasta tietojen saavuttua (malli nollataan):
            // tarkista myös silloin. Kytketään vain kerran otsikkoa kohden.
            if( !otsikko->property("kieletLevennys").toBool() ) {
                otsikko->setProperty("kieletLevennys", true);
                QObject::connect(otsikko, &QHeaderView::geometriesChanged, otsikko, [otsikko] {
                    QTimer::singleShot(0, otsikko, [otsikko] { leveennaOtsikot(otsikko); });
                });
                QObject::connect(otsikko, &QHeaderView::sectionCountChanged, otsikko, [otsikko] {
                    QTimer::singleShot(0, otsikko, [otsikko] { leveennaOtsikot(otsikko); });
                    QTimer::singleShot(1500, otsikko, [otsikko] { leveennaOtsikot(otsikko); });
                });
            }
        }
        if( QCalendarWidget* kalenteri = qobject_cast<QCalendarWidget*>(watched) ) {
            const QLocale uiLocale(uiKieli_);
            if( kalenteri->locale() != uiLocale ) {
                kalenteri->setLocale(uiLocale);
                kalenteri->setFirstDayOfWeek(Qt::Monday);
            }
        }
    }
    return QObject::eventFilter(watched, event);
}

void Kielet::broadcastUiKieliVaihtui(int pyyntoNro)
{
    if( pyyntoNro != kieliPyyntoNro_ )
        return;

    qApp->removeTranslator(&appTranslator_);
    qApp->installTranslator(&appTranslator_);
    qApp->removeTranslator(&qtBaseTranslator_);
    qApp->installTranslator(&qtBaseTranslator_);

    emit uiKieliVaihtui(uiKieli_);
    // Monet näkymät ja mallit (verotyypit, tositetyypit, selaus, ...) päivittävät
    // tr()-tekstinsä vain kieliVaihtui-signaalista. Tilikartan kieli ei vaihdu
    // käyttöliittymän kielen mukana (esim. ru/uk), jolloin signaalia ei muuten
    // tulisi ja tekstit jäisivät edelliselle kielelle.
    emit kieliVaihtui(nykykieli_);

    // Otsikot vaihtuivat: levennä näkyvien taulukoiden liian kapeat sarakkeet
    QTimer::singleShot(0, this, [] {
        for( QWidget* w : QApplication::allWidgets() )
            if( QHeaderView* otsikko = qobject_cast<QHeaderView*>(w); otsikko && otsikko->isVisible() )
                leveennaOtsikot(otsikko);
    });
}

QString Kielet::kaanna(const QString &avain, const QString &kieli) const
{
    const QMap<QString,QString> map  = kaannokset_.value(avain);
    if( map.contains(kieli))
        return map.value(kieli);
    if( kieli == "fi")
        return avain;
    if( map.contains(nykykieli_))
        return map.value(nykykieli_);
    return avain;
}

QString Kielet::kaannaTekstista(const QString &teksti, const QString &kohdekieli) const
{
    if( teksti.isEmpty())
        return teksti;

    if( kaannokset_.contains(teksti)) {
        const QMap<QString,QString>& map = kaannokset_.value(teksti);
        return map.value(kohdekieli, teksti);
    }

    for( auto iter = kaannokset_.constBegin(); iter != kaannokset_.constEnd(); ++iter) {
        if( iter.value().value(nykykieli_) == teksti )
            return iter.value().value(kohdekieli, teksti);
    }

    return teksti;
}

QList<Kieli> Kielet::kielet() const
{
    QList<Kieli> palautettava;
    for(auto const & kieli : kielet_) {
        palautettava.append(Kieli(kieli.first, kieli.second.teksti(uiKieli_)) );
    }
    return palautettava;
}

QList<Kieli> Kielet::uiKielet() const
{
    QList<Kieli> palautettava;
    const QString displayLanguage = uiKieli_.isEmpty() ? QStringLiteral("fi") : uiKieli_;
    for( const QString& code : supportedUiLanguageCodes() ) {
        palautettava.append(Kieli(code, cleanFallbackLanguageNames(code).teksti(displayLanguage)));
    }
    return palautettava;
}

QStringList Kielet::kieliKoodit() const
{
    QStringList koodit;
    for(auto const & kieli : kielet_) {
        koodit.append(kieli.first);
    }
    return koodit;
}

QString Kielet::nykyinen() const
{
    return nykykieli_;
}

QString Kielet::uiKieli() const
{
    return uiKieli_;
}

QString Kielet::normalizedUiLanguageCode(const QString& language)
{
    return normalizeUiLanguageCode(language);
}

QString Kielet::kieliOmallaKielella(const QString& koodi)
{
    // Endonyms for the interface-language dropdowns. Kept independent of the
    // current UI language so every such picker reads identically.
    const QString c = normalizeUiLanguageCode(koodi);
    if( c == QStringLiteral("fi") ) return QStringLiteral("Suomi");
    if( c == QStringLiteral("sv") ) return QStringLiteral("Svenska");
    if( c == QStringLiteral("en") ) return QStringLiteral("English");
    if( c == QStringLiteral("zh") ) return QStringLiteral("中文");
    if( c == QStringLiteral("ru") ) return QStringLiteral("Русский");
    if( c == QStringLiteral("et") ) return QStringLiteral("Eesti");
    if( c == QStringLiteral("tr") ) return QStringLiteral("Türkçe");
    if( c == QStringLiteral("fa") ) return QStringLiteral("فارسی");
    if( c == QStringLiteral("th") ) return QStringLiteral("ไทย");
    if( c == QStringLiteral("es") ) return QStringLiteral("Español");
    if( c == QStringLiteral("vi") ) return QStringLiteral("Tiếng Việt");
    if( c == QStringLiteral("uk") ) return QStringLiteral("Українська");
    if( c == QStringLiteral("ar") ) return QStringLiteral("العربية");
    return koodi;
}

QString Kielet::normalizeLang2(const QString& language)
{
    return language.trimmed().left(2).toLower();
}

QString Kielet::jarjestelmaIlmoitus(const QString &koodi)
{
    return koodi.trimmed().isEmpty() ? tr("Järjestelmäilmoitus")
                                     : tr("Järjestelmäilmoitus (koodi: %1)").arg(koodi.trimmed());
}

QString Kielet::preferredSansFamily()
{
    const QString uiLanguage = instanssi() ? instanssi()->uiKieli() : QString();
    const QStringList families = QFontDatabase().families();

    if( uiLanguage.startsWith("zh") ) {
        const QStringList prefer = {
            "Noto Sans CJK SC",
            "Microsoft YaHei",
            "WenQuanYi Micro Hei",
            "Source Han Sans SC"
        };
        for( const QString& fam : prefer ) {
            if( families.contains(fam) )
                return fam;
        }
    }

    if( uiLanguage.startsWith("th") ) {
        const QStringList prefer = {
            "Noto Sans Thai",
            "Leelawadee UI",
            "Leelawadee",
            "Tahoma"
        };
        for( const QString& fam : prefer ) {
            if( families.contains(fam) )
                return fam;
        }
    }

    return "FreeSans";
}

Kielet* Kielet::instanssi__ = nullptr;

