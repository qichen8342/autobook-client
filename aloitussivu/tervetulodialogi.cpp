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
#include "tervetulodialogi.h"

#include "ui_tervetuloa.h"

#include "kieli/kielet.h"
#include "loginservice.h"
#include "debugtrace.h"

#include <QApplication>
#include <QComboBox>
#include <QAbstractItemView>
#include <QGraphicsColorizeEffect>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QAbstractAnimation>
#include <QEasingCurve>
#include <QLabel>
#include <QPixmap>
#include <QImage>
#include <QPainter>
#include <QLinearGradient>
#include <QResizeEvent>
#include <QColor>
#include <QLineEdit>
#include <QPushButton>
#include <QIcon>
#include <QSize>
#include <QDir>
#include <QFile>
#include <QFileInfoList>
#include <QFrame>
#include <QLayout>
#include <QRandomGenerator>
#include <QShowEvent>
#include <QTextStream>
#include <QTimer>

namespace {
QString withLineHeight(const QString& text, int percent)
{
    return QStringLiteral("<div style=\"line-height:%1%;\">%2</div>")
        .arg(percent)
        .arg(text.toHtmlEscaped().replace(QStringLiteral("\n"), QStringLiteral("<br/>")));
}

// Marketing slogan shown on the brand panel, per UI language. Switched live
// whenever the language dropdown changes (paivitaKieliTekstit runs on change).
QString mainoslause(const QString& kieli)
{
    if( kieli.startsWith(QStringLiteral("zh")) ) return QStringLiteral("记账这件事让AI来做");
    if( kieli.startsWith(QStringLiteral("sv")) ) return QStringLiteral("Låt AI sköta bokföringen");
    if( kieli.startsWith(QStringLiteral("uk")) ) return QStringLiteral("Нехай штучний інтелект займається бухгалтерією");
    if( kieli.startsWith(QStringLiteral("en")) ) return QStringLiteral("Let AI handle the bookkeeping");
    if( kieli.startsWith(QStringLiteral("ru")) ) return QStringLiteral("Пусть ИИ ведёт бухгалтерию");
    if( kieli.startsWith(QStringLiteral("tr")) ) return QStringLiteral("Muhasebeyi yapay zekâya bırakın");
    if( kieli.startsWith(QStringLiteral("et")) ) return QStringLiteral("Lase tehisintellektil raamatupidamine üle võtta");
    if( kieli.startsWith(QStringLiteral("fa")) ) return QStringLiteral("کار حسابداری را به هوش مصنوعی بسپارید");
    if( kieli.startsWith(QStringLiteral("th")) ) return QStringLiteral("ให้ AI จัดการงานบัญชีให้คุณ");
    if( kieli.startsWith(QStringLiteral("vi")) ) return QStringLiteral("Để AI lo công việc kế toán cho bạn");
    if( kieli.startsWith(QStringLiteral("es")) ) return QStringLiteral("Deja que la IA lleve la contabilidad");
    return QStringLiteral("Anna tekoälyn hoitaa kirjanpito"); // fi
}

QString heroTeksti(const QString& kieli)
{
    if( kieli.startsWith(QStringLiteral("zh")) ) return QStringLiteral("三重校验保证，您只负责最终的审核。");
    if( kieli.startsWith(QStringLiteral("sv")) ) return QStringLiteral("Trippelkontrollerat för noggrannhet – du sköter bara den slutliga granskningen.");
    if( kieli.startsWith(QStringLiteral("uk")) ) return QStringLiteral("Тричі перевірено на точність — ви лише виконуєте остаточний огляд.");
    if( kieli.startsWith(QStringLiteral("en")) ) return QStringLiteral("Triple-checked for accuracy — you just handle the final review.");
    if( kieli.startsWith(QStringLiteral("ru")) ) return QStringLiteral("Тройная проверка точности — вам остаётся только окончательное утверждение.");
    if( kieli.startsWith(QStringLiteral("tr")) ) return QStringLiteral("Doğruluk için üç kez kontrol edilir — siz sadece son incelemeyi yaparsınız.");
    if( kieli.startsWith(QStringLiteral("et")) ) return QStringLiteral("Täpsuse tagab kolmekordne kontroll – teie ülesanne on vaid lõplik ülevaatus.");
    if( kieli.startsWith(QStringLiteral("fa")) ) return QStringLiteral("برای دقت، سه بار بررسی می‌شود — شما فقط بازبینی نهایی را انجام می‌دهید.");
    if( kieli.startsWith(QStringLiteral("th")) ) return QStringLiteral("ตรวจสอบสามชั้นเพื่อความแม่นยำ คุณแค่รับผิดชอบการตรวจสอบขั้นสุดท้าย");
    if( kieli.startsWith(QStringLiteral("vi")) ) return QStringLiteral("Kiểm tra ba lớp để đảm bảo chính xác — bạn chỉ cần duyệt lần cuối.");
    if( kieli.startsWith(QStringLiteral("es")) ) return QStringLiteral("Verificado por triplicado para mayor precisión: tú solo te encargas de la revisión final.");
    return QStringLiteral("Kolminkertainen tarkistus takaa tarkkuuden – sinä hoidat vain lopullisen tarkastuksen.");
}

QString featureOneTitle(const QString& kieli)
{
    if( kieli.startsWith(QStringLiteral("zh")) ) return QStringLiteral("过账前先审核");
    if( kieli.startsWith(QStringLiteral("sv")) ) return QStringLiteral("Granska före bokföring");
    if( kieli.startsWith(QStringLiteral("uk")) ) return QStringLiteral("Перевірте перед проведенням");
    if( kieli.startsWith(QStringLiteral("en")) ) return QStringLiteral("Review before posting");
    if( kieli.startsWith(QStringLiteral("ru")) ) return QStringLiteral("Проверка перед проводкой");
    if( kieli.startsWith(QStringLiteral("tr")) ) return QStringLiteral("Kayıttan önce gözden geçirin");
    if( kieli.startsWith(QStringLiteral("et")) ) return QStringLiteral("Kontrolli enne kandmist");
    if( kieli.startsWith(QStringLiteral("fa")) ) return QStringLiteral("بازبینی پیش از ثبت");
    if( kieli.startsWith(QStringLiteral("th")) ) return QStringLiteral("ตรวจสอบก่อนลงบัญชี");
    if( kieli.startsWith(QStringLiteral("vi")) ) return QStringLiteral("Xem lại trước khi ghi sổ");
    if( kieli.startsWith(QStringLiteral("es")) ) return QStringLiteral("Revisa antes de contabilizar");
    return QStringLiteral("Tarkista ennen kirjausta");
}

QString featureOneText(const QString& kieli)
{
    if( kieli.startsWith(QStringLiteral("zh")) ) return QStringLiteral("在最终确认前查看分类、匹配和建议。");
    if( kieli.startsWith(QStringLiteral("sv")) ) return QStringLiteral("Se klassificeringar, matchningar och förslag innan något bokförs slutligt.");
    if( kieli.startsWith(QStringLiteral("uk")) ) return QStringLiteral("Перегляньте класифікації, збіги та пропозиції, перш ніж щось буде завершено.");
    if( kieli.startsWith(QStringLiteral("en")) ) return QStringLiteral("See classifications, matches, and suggestions before anything is finalized.");
    if( kieli.startsWith(QStringLiteral("ru")) ) return QStringLiteral("Проверьте классификации, совпадения и рекомендации до окончательного подтверждения.");
    if( kieli.startsWith(QStringLiteral("tr")) ) return QStringLiteral("Herhangi bir şey kesinleşmeden önce sınıflandırmaları, eşleşmeleri ve önerileri görün.");
    if( kieli.startsWith(QStringLiteral("et")) ) return QStringLiteral("Vaadake klassifitseerimisi, vasteid ja soovitusi enne lõplikku kinnitamist.");
    if( kieli.startsWith(QStringLiteral("fa")) ) return QStringLiteral("پیش از نهایی‌شدن، دسته‌بندی‌ها، تطبیق‌ها و پیشنهادها را ببینید.");
    if( kieli.startsWith(QStringLiteral("th")) ) return QStringLiteral("ดูการจัดหมวดหมู่ การจับคู่ และคำแนะนำก่อนสรุปผล");
    if( kieli.startsWith(QStringLiteral("vi")) ) return QStringLiteral("Xem phân loại, đối chiếu và gợi ý trước khi mọi thứ được chốt.");
    if( kieli.startsWith(QStringLiteral("es")) ) return QStringLiteral("Consulta las clasificaciones, las conciliaciones y las sugerencias antes de que nada sea definitivo.");
    return QStringLiteral("Näe luokittelut, täsmäytykset ja ehdotukset ennen lopullista vahvistusta.");
}

QString featureTwoTitle(const QString& kieli)
{
    if( kieli.startsWith(QStringLiteral("zh")) ) return QStringLiteral("更少的手动流程");
    if( kieli.startsWith(QStringLiteral("sv")) ) return QStringLiteral("Mindre manuellt rutinjobb");
    if( kieli.startsWith(QStringLiteral("uk")) ) return QStringLiteral("Менше ручної роботи");
    if( kieli.startsWith(QStringLiteral("en")) ) return QStringLiteral("Less manual routine");
    if( kieli.startsWith(QStringLiteral("ru")) ) return QStringLiteral("Меньше ручной рутины");
    if( kieli.startsWith(QStringLiteral("tr")) ) return QStringLiteral("Daha az manuel rutin");
    if( kieli.startsWith(QStringLiteral("et")) ) return QStringLiteral("Vähem käsitsi rutiini");
    if( kieli.startsWith(QStringLiteral("fa")) ) return QStringLiteral("کارهای دستی کمتر");
    if( kieli.startsWith(QStringLiteral("th")) ) return QStringLiteral("งานประจำที่ต้องทำมือน้อยลง");
    if( kieli.startsWith(QStringLiteral("vi")) ) return QStringLiteral("Ít việc thủ công lặp lại hơn");
    if( kieli.startsWith(QStringLiteral("es")) ) return QStringLiteral("Menos rutina manual");
    return QStringLiteral("Vähemmän manuaalista rutiinia");
}

QString featureTwoText(const QString& kieli)
{
    if( kieli.startsWith(QStringLiteral("zh")) ) return QStringLiteral("减少重复的记账步骤，把精力集中在真正重要的例外事项上。");
    if( kieli.startsWith(QStringLiteral("sv")) ) return QStringLiteral("Minska återkommande bokföringssteg och fokusera på undantagen som faktiskt kräver bedömning.");
    if( kieli.startsWith(QStringLiteral("uk")) ) return QStringLiteral("Зменшіть повторювані етапи бухгалтерського обліку та зосередьтеся на важливих винятках.");
    if( kieli.startsWith(QStringLiteral("en")) ) return QStringLiteral("Reduce repetitive bookkeeping steps and keep focus on the exceptions that matter.");
    if( kieli.startsWith(QStringLiteral("ru")) ) return QStringLiteral("Сократите повторяющиеся шаги учета и сосредоточьтесь на действительно важных исключениях.");
    if( kieli.startsWith(QStringLiteral("tr")) ) return QStringLiteral("Tekrarlayan muhasebe adımlarını azaltın ve gerçekten önemli istisnalara odaklanın.");
    if( kieli.startsWith(QStringLiteral("et")) ) return QStringLiteral("Vähendage korduvaid raamatupidamissamme ja keskenduge eranditele, mis päriselt loevad.");
    if( kieli.startsWith(QStringLiteral("fa")) ) return QStringLiteral("مراحل تکراری حسابداری را کاهش دهید و روی استثناهایی تمرکز کنید که واقعاً اهمیت دارند.");
    if( kieli.startsWith(QStringLiteral("th")) ) return QStringLiteral("ลดขั้นตอนบัญชีที่ทำซ้ำ และมุ่งเน้นเฉพาะข้อยกเว้นที่สำคัญจริงๆ");
    if( kieli.startsWith(QStringLiteral("vi")) ) return QStringLiteral("Giảm các bước kế toán lặp lại và tập trung vào những ngoại lệ thực sự quan trọng.");
    if( kieli.startsWith(QStringLiteral("es")) ) return QStringLiteral("Reduce los pasos repetitivos de la contabilidad y céntrate en las excepciones que de verdad importan.");
    return QStringLiteral("Vähennä toistuvia kirjanpidon vaiheita ja keskity poikkeuksiin, joilla on oikeasti merkitystä.");
}

// "AI POWERED BOOKKEEPING" eyebrow tag, per UI language.
QString brandTaglineTeksti(const QString& kieli)
{
    if( kieli.startsWith(QStringLiteral("zh")) ) return QStringLiteral("AI 驱动的记账");
    if( kieli.startsWith(QStringLiteral("sv")) ) return QStringLiteral("AI-DRIVEN BOKFÖRING");
    if( kieli.startsWith(QStringLiteral("uk")) ) return QStringLiteral("БУХГАЛТЕРІЯ НА ШІ");
    if( kieli.startsWith(QStringLiteral("en")) ) return QStringLiteral("AI POWERED BOOKKEEPING");
    if( kieli.startsWith(QStringLiteral("ru")) ) return QStringLiteral("БУХГАЛТЕРИЯ НА БАЗЕ ИИ");
    if( kieli.startsWith(QStringLiteral("tr")) ) return QStringLiteral("YAPAY ZEKÂ DESTEKLİ MUHASEBE");
    if( kieli.startsWith(QStringLiteral("et")) ) return QStringLiteral("TEHISINTELLEKTIL PÕHINEV RAAMATUPIDAMINE");
    if( kieli.startsWith(QStringLiteral("fa")) ) return QStringLiteral("حسابداری مبتنی بر هوش مصنوعی");
    if( kieli.startsWith(QStringLiteral("th")) ) return QStringLiteral("บัญชีขับเคลื่อนด้วย AI");
    if( kieli.startsWith(QStringLiteral("vi")) ) return QStringLiteral("KẾ TOÁN VỚI SỰ HỖ TRỢ CỦA AI");
    if( kieli.startsWith(QStringLiteral("es")) ) return QStringLiteral("CONTABILIDAD ASISTIDA POR IA");
    return QStringLiteral("TEKOÄLYAVUSTEINEN KIRJANPITO");
}

// "SECURE SIGN IN" eyebrow tag, per UI language.
QString loginEyebrowTeksti(const QString& kieli)
{
    if( kieli.startsWith(QStringLiteral("zh")) ) return QStringLiteral("安全登录");
    if( kieli.startsWith(QStringLiteral("sv")) ) return QStringLiteral("SÄKER INLOGGNING");
    if( kieli.startsWith(QStringLiteral("uk")) ) return QStringLiteral("БЕЗПЕЧНИЙ ВХІД");
    if( kieli.startsWith(QStringLiteral("en")) ) return QStringLiteral("SECURE SIGN IN");
    if( kieli.startsWith(QStringLiteral("ru")) ) return QStringLiteral("БЕЗОПАСНЫЙ ВХОД");
    if( kieli.startsWith(QStringLiteral("tr")) ) return QStringLiteral("GÜVENLİ GİRİŞ");
    if( kieli.startsWith(QStringLiteral("et")) ) return QStringLiteral("TURVALINE SISSELOGIMINE");
    if( kieli.startsWith(QStringLiteral("fa")) ) return QStringLiteral("ورود امن");
    if( kieli.startsWith(QStringLiteral("th")) ) return QStringLiteral("เข้าสู่ระบบอย่างปลอดภัย");
    if( kieli.startsWith(QStringLiteral("vi")) ) return QStringLiteral("ĐĂNG NHẬP AN TOÀN");
    if( kieli.startsWith(QStringLiteral("es")) ) return QStringLiteral("INICIO DE SESIÓN SEGURO");
    return QStringLiteral("TURVALLINEN KIRJAUTUMINEN");
}

// Login-card helper text below the Google button, per UI language.
QString loginHintTeksti(const QString& kieli)
{
    if( kieli.startsWith(QStringLiteral("zh")) ) return QStringLiteral("使用您的 Google 账号打开工作区，并继续同步记账数据。");
    if( kieli.startsWith(QStringLiteral("sv")) ) return QStringLiteral("Använd ditt Google-konto för att öppna din arbetsyta och fortsätta med synkroniserad bokföringsdata.");
    if( kieli.startsWith(QStringLiteral("uk")) ) return QStringLiteral("Використовуйте свій обліковий запис Google, щоб відкрити робочий простір і продовжити синхронізацію бухгалтерських даних.");
    if( kieli.startsWith(QStringLiteral("en")) ) return QStringLiteral("Use your Google account to open your workspace and continue with synchronized bookkeeping data.");
    if( kieli.startsWith(QStringLiteral("ru")) ) return QStringLiteral("Используйте аккаунт Google, чтобы открыть рабочее пространство и продолжить работу с синхронизированными данными учета.");
    if( kieli.startsWith(QStringLiteral("tr")) ) return QStringLiteral("Çalışma alanınızı açmak ve senkronize muhasebe verileriyle devam etmek için Google hesabınızı kullanın.");
    if( kieli.startsWith(QStringLiteral("et")) ) return QStringLiteral("Kasutage oma Google'i kontot töölaua avamiseks ja sünkroonitud raamatupidamisandmetega jätkamiseks.");
    if( kieli.startsWith(QStringLiteral("fa")) ) return QStringLiteral("برای باز کردن فضای کاری و ادامه کار با داده‌های حسابداری همگام‌سازی‌شده، از حساب Google خود استفاده کنید.");
    if( kieli.startsWith(QStringLiteral("th")) ) return QStringLiteral("ใช้บัญชี Google ของคุณเพื่อเปิดพื้นที่ทำงานและใช้งานข้อมูลบัญชีที่ซิงค์ไว้ต่อไป");
    if( kieli.startsWith(QStringLiteral("vi")) ) return QStringLiteral("Dùng tài khoản Google của bạn để mở không gian làm việc và tiếp tục với dữ liệu kế toán đã đồng bộ.");
    if( kieli.startsWith(QStringLiteral("es")) ) return QStringLiteral("Usa tu cuenta de Google para abrir tu espacio de trabajo y continuar con los datos de contabilidad sincronizados.");
    return QStringLiteral("Kirjaudu Google-tililläsi avataksesi työtilasi ja jatkaaksesi synkronoidun kirjanpitodatan parissa.");
}

// "Login with Google Account", per UI language.
QString googleNappiTeksti(const QString& kieli)
{
    if( kieli.startsWith(QStringLiteral("zh")) ) return QStringLiteral("使用 Google 账号登录");
    if( kieli.startsWith(QStringLiteral("sv")) ) return QStringLiteral("Logga in med Google-konto");
    if( kieli.startsWith(QStringLiteral("uk")) ) return QStringLiteral("Увійдіть за допомогою облікового запису Google");
    if( kieli.startsWith(QStringLiteral("en")) ) return QStringLiteral("Login with Google Account");
    if( kieli.startsWith(QStringLiteral("ru")) ) return QStringLiteral("Войти через Google-аккаунт");
    if( kieli.startsWith(QStringLiteral("tr")) ) return QStringLiteral("Google hesabıyla giriş yap");
    if( kieli.startsWith(QStringLiteral("et")) ) return QStringLiteral("Logi sisse Google'i kontoga");
    if( kieli.startsWith(QStringLiteral("fa")) ) return QStringLiteral("ورود با حساب Google");
    if( kieli.startsWith(QStringLiteral("th")) ) return QStringLiteral("เข้าสู่ระบบด้วยบัญชี Google");
    if( kieli.startsWith(QStringLiteral("vi")) ) return QStringLiteral("Đăng nhập bằng tài khoản Google");
    if( kieli.startsWith(QStringLiteral("es")) ) return QStringLiteral("Iniciar sesión con una cuenta de Google");
    return QStringLiteral("Kirjaudu Google-tilillä"); // fi
}

// titleLabel/subtitleLabel ("Tervetuloa" / "Kirjaudu Google-tililläsi
// jatkaaksesi" in tervetuloa.ui) go through plain tr(), but no .ts file has
// ever had a <context><name>TervetuloDlg</name>...</context> entry for
// them -- the only "Tervetuloa" translation units on record belong to the
// unrelated Aloitus context (aloitus.ui), so retranslateUi() always falls
// through to the raw Finnish source text regardless of the selected
// language. Every other string on this dialog already has its own explicit
// kieli-based function wired into paivitaKieliTekstit() specifically to
// avoid this exact tr()-context trap; these two just hadn't been ported
// over yet.
QString tervetuloaOtsikkoTeksti(const QString& kieli)
{
    if( kieli.startsWith(QStringLiteral("zh")) ) return QStringLiteral("欢迎");
    if( kieli.startsWith(QStringLiteral("sv")) ) return QStringLiteral("Välkommen");
    if( kieli.startsWith(QStringLiteral("uk")) ) return QStringLiteral("Ласкаво просимо");
    if( kieli.startsWith(QStringLiteral("en")) ) return QStringLiteral("Welcome");
    if( kieli.startsWith(QStringLiteral("ru")) ) return QStringLiteral("Добро пожаловать");
    if( kieli.startsWith(QStringLiteral("tr")) ) return QStringLiteral("Hoş geldiniz");
    if( kieli.startsWith(QStringLiteral("et")) ) return QStringLiteral("Tere tulemast");
    if( kieli.startsWith(QStringLiteral("fa")) ) return QStringLiteral("خوش آمدید");
    if( kieli.startsWith(QStringLiteral("th")) ) return QStringLiteral("ยินดีต้อนรับ");
    if( kieli.startsWith(QStringLiteral("vi")) ) return QStringLiteral("Chào mừng");
    if( kieli.startsWith(QStringLiteral("es")) ) return QStringLiteral("Bienvenida");
    return QStringLiteral("Tervetuloa"); // fi
}

QString tervetuloaAlaotsikkoTeksti(const QString& kieli)
{
    if( kieli.startsWith(QStringLiteral("zh")) ) return QStringLiteral("使用您的 Google 账号登录以继续");
    if( kieli.startsWith(QStringLiteral("sv")) ) return QStringLiteral("Logga in med ditt Google-konto för att fortsätta");
    if( kieli.startsWith(QStringLiteral("uk")) ) return QStringLiteral("Щоб продовжити, увійдіть у свій обліковий запис Google");
    if( kieli.startsWith(QStringLiteral("en")) ) return QStringLiteral("Sign in with your Google account to continue");
    if( kieli.startsWith(QStringLiteral("ru")) ) return QStringLiteral("Войдите с помощью аккаунта Google, чтобы продолжить");
    if( kieli.startsWith(QStringLiteral("tr")) ) return QStringLiteral("Devam etmek için Google hesabınızla giriş yapın");
    if( kieli.startsWith(QStringLiteral("et")) ) return QStringLiteral("Jätkamiseks logige sisse oma Google'i kontoga");
    if( kieli.startsWith(QStringLiteral("fa")) ) return QStringLiteral("برای ادامه با حساب Google خود وارد شوید");
    if( kieli.startsWith(QStringLiteral("th")) ) return QStringLiteral("เข้าสู่ระบบด้วยบัญชี Google ของคุณเพื่อดำเนินการต่อ");
    if( kieli.startsWith(QStringLiteral("vi")) ) return QStringLiteral("Đăng nhập bằng tài khoản Google của bạn để tiếp tục");
    if( kieli.startsWith(QStringLiteral("es")) ) return QStringLiteral("Inicia sesión con tu cuenta de Google para continuar");
    return QStringLiteral("Kirjaudu Google-tililläsi jatkaaksesi"); // fi
}

// Window-title text, per UI language.
QString otsikkoTeksti(const QString& kieli)
{
    if( kieli.startsWith(QStringLiteral("zh")) ) return QStringLiteral("登录");
    if( kieli.startsWith(QStringLiteral("sv")) ) return QStringLiteral("Logga in");
    if( kieli.startsWith(QStringLiteral("uk")) ) return QStringLiteral("Увійдіть");
    if( kieli.startsWith(QStringLiteral("en")) ) return QStringLiteral("Sign in");
    if( kieli.startsWith(QStringLiteral("ru")) ) return QStringLiteral("Вход");
    if( kieli.startsWith(QStringLiteral("tr")) ) return QStringLiteral("Giriş");
    if( kieli.startsWith(QStringLiteral("et")) ) return QStringLiteral("Logi sisse");
    if( kieli.startsWith(QStringLiteral("fa")) ) return QStringLiteral("ورود");
    if( kieli.startsWith(QStringLiteral("th")) ) return QStringLiteral("เข้าสู่ระบบ");
    if( kieli.startsWith(QStringLiteral("vi")) ) return QStringLiteral("Đăng nhập");
    if( kieli.startsWith(QStringLiteral("es")) ) return QStringLiteral("Iniciar sesión");
    return QStringLiteral("Kirjaudu"); // fi
}
}

TervetuloDialogi::TervetuloDialogi() :
    ui(new Ui::TervetuloDlg)
{
    ui->setupUi(this);

    // Show the AutoBook program icon (dark hexagon) in the title bar.
    setWindowIcon(QIcon(QStringLiteral(":/pic/autobook-desktop-window-icon.png")));

    // Line icons inside the input fields.
    ui->emailEdit->addAction(QIcon(":/pic/panel/mail.svg"), QLineEdit::LeadingPosition);
    ui->salaEdit->addAction(QIcon(":/pic/panel/key-round.svg"), QLineEdit::LeadingPosition);

    lataaTaustakuvat();
    if( !taustakuvat_.isEmpty() ) {
        // Pysyvä pohjakerros: näyttää aina väritetyn (skaalaaTaustakuva())
        // pikselikartan, koska tyyliohjeen border-image ei osaa käsitellä
        // valmiiksi renderöityä kuvaa, vain tiedostopolkua. Aivan pohjimmainen
        // lapsi, dialogin oman (vara)liukuväritaustan päällä.
        taustaPohja_ = new QLabel(this);
        taustaPohja_->setScaledContents(true);
        taustaPohja_->setAttribute(Qt::WA_TransparentForMouseEvents);
        taustaPohja_->setGeometry(rect());

        // Overlay used only for the cross-fade (see ristihaivytaTaustakuva).
        // Sits above taustaPohja_, below every input widget. Transparent to
        // clicks.
        taustaHaivytys_ = new QLabel(this);
        taustaHaivytys_->setScaledContents(true);
        taustaHaivytys_->setAttribute(Qt::WA_TransparentForMouseEvents);
        taustaHaivytys_->setGeometry(rect());
        taustaHaivytys_->hide();

        // lower() asettaa aina pinon pohjimmaiseksi: viimeisenä kutsuttu jää
        // alimmaksi, joten taustaPohja_ madalletaan vasta taustaHaivytys_:n
        // jälkeen -- lopputulos: taustaPohja_ pohjalla, taustaHaivytys_ sen
        // päällä, muut lapset vielä ylempänä.
        taustaHaivytys_->lower();
        taustaPohja_->lower();

        const int index = QRandomGenerator::global()->bounded(taustakuvat_.size());
        naytaTaustakuva(index);
        if( taustakuvat_.size() > 1 ) {
            QTimer* taustaAjastin = new QTimer(this);
            taustaAjastin->setInterval(8000);
            connect(taustaAjastin, &QTimer::timeout, this, &TervetuloDialogi::vaihdaSeuraavaTaustakuva);
            taustaAjastin->start();
        }
    }

    connect( ui->googleButton, &QPushButton::clicked, this, [this]() {
        login_->googleLogin();
    });

    rakennaKielivalinta();

    ui->palvelinvirheLabel->setVisible(false);

    // Reuse the app's real login service (email+password -> backend). The
    // (hidden) salaLabel/salasanaButton widgets are passed only to satisfy the
    // service's widget contract.
    login_ = new LoginService(this);
    login_->setDeferCloudOpen(true);
    login_->registerWidgets( ui->emailEdit, ui->salaEdit,
                             ui->palvelinvirheLabel, ui->muistaCheck,
                             ui->loginButton, ui->salasanaButton, ui->salaLabel );
    connect( login_, &LoginService::logged, this, [this](const PilviKayttaja&) {
        kirjautui_ = true;
        accept();
    });

    // "Quit" -> close the login box; main() exits the program on reject.
    connect( ui->poistuNappi, &QPushButton::clicked, this, &QDialog::reject );
    connect( ui->minimoiNappi, &QPushButton::clicked, this, &QDialog::showMinimized );

    // Dual-column landing layout: left side carries the product story, right
    // side carries the actual sign-in action.
    ui->midRow->setContentsMargins(0, 24, 0, 24);
    ui->midRow->setSpacing(34);
    // setStretchFactor(widget) instead of setStretch(index): cardDivider sits
    // between heroPanel and loginCard, so the raw indices used before its
    // introduction no longer point at the right items.
    ui->midRow->setStretchFactor(ui->heroPanel, 5);
    ui->midRow->setStretchFactor(ui->loginCard, 3);
    ui->midRow->setAlignment(ui->loginCard, Qt::AlignVCenter);
    ui->midRow->setAlignment(ui->heroPanel, Qt::AlignTop);
    ui->loginCard->setMinimumWidth(430);
    ui->loginCard->setMaximumWidth(470);
    ui->cardLayout->setContentsMargins(34, 36, 34, 34);
    ui->cardLayout->setSpacing(14);
    ui->googleButton->setMinimumHeight(58);
    ui->featureOne->hide();
    ui->featureTwo->hide();
    ui->subtitleLabel->hide();

    // Google-only login: the email/password widgets exist only to satisfy the
    // login-service contract and must never be shown. registerWidgets() reveals
    // the password field when a password is remembered, so force everything the
    // clean card should not contain hidden here, after registration.
    ui->muistaCheck->setChecked(true); // Google sign-in is remembered by default
    const QList<QWidget*> piilotettavat = {
        ui->emailEdit, ui->salaEdit, ui->loginButton,
        ui->emailOtsikko, ui->salaOtsikko, ui->salaLabel,
        ui->salasanaButton, ui->valikkoonCheck,
        ui->muistaCheck
    };
    for( QWidget* w : piilotettavat ) {
        w->hide();
    }

    paivitaKieliTekstit();

    // The Google-sign-in page should occupy the whole screen instead of
    // behaving like a centered dialog-sized container. No native title bar:
    // the page carries its own minimise (minimoiNappi) and close (poistuNappi).
    setWindowFlag(Qt::FramelessWindowHint);
    setSizeGripEnabled(false);
    setWindowState(windowState() | Qt::WindowMaximized);

    startLoginCountdown();
}

void TervetuloDialogi::rakennaKielivalinta()
{
    // Seven UI languages in a top-right dropdown. Each item carries its code as
    // item data and shows the flag + language name. Pre-selects the persisted
    // language so it is remembered across launches.
    const QString nykyinen = Kielet::instanssi()->uiKieli();
    ui->kieliCombo->blockSignals(true);
    ui->kieliCombo->clear();
    for( const Kieli& kieli : Kielet::instanssi()->uiKielet() ) {
        ui->kieliCombo->addItem( QIcon(kieli.lippu()), Kielet::kieliOmallaKielella(kieli.lyhenne()), kieli.lyhenne() );
        if( kieli.lyhenne() == nykyinen ) {
            ui->kieliCombo->setCurrentIndex( ui->kieliCombo->count() - 1 );
        }
    }
    ui->kieliCombo->blockSignals(false);
    // Popup container keeps the default (white) palette above and below the
    // list; paint it the same dark colour as the list.
    if( QWidget* popup = ui->kieliCombo->view()->parentWidget() ) {
        popup->setStyleSheet("background: #26282b; border: none; margin: 0; padding: 0;");
        popup->setContentsMargins(0, 0, 0, 0);
    }
    connect( ui->kieliCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
             this, [this](int){ kieliVaihtui(); } );
}

void TervetuloDialogi::showEvent(QShowEvent* event)
{
    debugTrace("TervetuloDialogi::showEvent entered");
    QDialog::showEvent(event);
    raise();
    activateWindow();
    QTimer::singleShot(0, this, [this]() {
        raise();
        activateWindow();
    });
    // Silent login with remembered credentials once shown; on success
    // LoginService::logged fires and the dialog accepts itself.
    if( !autoLoginYritetty_ ) {
        autoLoginYritetty_ = true;
        debugTrace("before keyLogin");
        login_->keyLogin();
        debugTrace("after keyLogin");
    }
    debugTrace("TervetuloDialogi::showEvent finished");
}

void TervetuloDialogi::accept()
{
    debugTrace("TervetuloDialogi::accept entered");
#ifdef Q_OS_LINUX
    if( ui->valikkoonCheck->isChecked())
        linuxKaynnistysValikkoon();
#endif
    // Carry the login-screen language into the rest of the app: the main window
    // and splash are created after this dialog, and valitseUiKieli reloads the
    // translator in place and persists the choice to settings.
    Kielet::instanssi()->valitseUiKieli(valittuKieli());
    QDialog::accept();
    debugTrace("TervetuloDialogi::accept finished");
}

void TervetuloDialogi::kieliVaihtui()
{
    Kielet::instanssi()->valitseUiKieli(valittuKieli());
    paivitaKieliTekstit();
}

void TervetuloDialogi::paivitaKieliTekstit()
{
    ui->retranslateUi(this);

    // Title bar, slogan and Google button all switch live with the language.
    const QString kieli = Kielet::instanssi()->uiKieli();
    setWindowTitle( otsikkoTeksti(kieli) );
    ui->titleLabel->setText( tervetuloaOtsikkoTeksti(kieli) );
    ui->subtitleLabel->clear();
    ui->brandTagline->setText( brandTaglineTeksti(kieli) );
    ui->brandQuote->setTextFormat(Qt::RichText);
    ui->brandQuote->setText( withLineHeight(mainoslause(kieli), 155) );
    ui->heroText->setTextFormat(Qt::RichText);
    ui->heroText->setText( withLineHeight(heroTeksti(kieli), 175) );
    ui->loginEyebrow->setText( loginEyebrowTeksti(kieli) );
    ui->loginHint->setText( loginHintTeksti(kieli) );
    ui->featureOneTitle->setText( featureOneTitle(kieli) );
    ui->featureOneText->setText( featureOneText(kieli) );
    ui->featureTwoTitle->setText( featureTwoTitle(kieli) );
    ui->featureTwoText->setText( featureTwoText(kieli) );
    ui->googleButton->setText( googleNappiTeksti(kieli) );

    // retranslateUi() above resets versioLabel back to its raw .ui placeholder
    // text ("Versio"), which would otherwise wipe out the actual version
    // number appended below -- so the version string must be (re)applied
    // after retranslateUi(), not before it.
    paivitaVersio();
}

void TervetuloDialogi::paivitaVersio()
{
    ui->versioLabel->setText(QStringLiteral("%1 %2").arg(tr("Versio"), qApp->applicationVersion()));
}

void TervetuloDialogi::lataaTaustakuvat()
{
    taustakuvat_.clear();

    const QDir iconDir(QCoreApplication::applicationDirPath() + "/icons");
    const QFileInfoList coverFiles = iconDir.entryInfoList(
        QStringList()
            << QStringLiteral("login-cover-*.jpg")
            << QStringLiteral("login-cover-*.jpeg")
            << QStringLiteral("login-cover-*.png"),
        QDir::Files,
        QDir::Name);
    for( const QFileInfo& tiedosto : coverFiles ) {
        taustakuvat_.append(tiedosto.absoluteFilePath());
    }

    if( taustakuvat_.isEmpty() ) {
        for( const QString& kuva : { QStringLiteral("login-cover.jpg"),
                                     QStringLiteral("login-cover.png") } ) {
            const QString polku = iconDir.absoluteFilePath(kuva);
            if( QFile::exists(polku) ) {
                taustakuvat_.append(polku);
            }
        }
    }
}

void TervetuloDialogi::naytaTaustakuva(int index)
{
    if( index < 0 || index >= taustakuvat_.size() ) {
        return;
    }

    nykyinenTaustakuva_ = index;
    if( taustaPohja_ ) {
        taustaPohja_->setGeometry(rect());
        const QPixmap kuva = skaalaaTaustakuva(taustakuvat_.at(index));
        if( !kuva.isNull() ) {
            taustaPohja_->setPixmap(kuva);
        }
    }
}

void TervetuloDialogi::vaihdaSeuraavaTaustakuva()
{
    if( taustakuvat_.size() < 2 ) {
        return;
    }

    const int seuraava = (nykyinenTaustakuva_ + 1) % taustakuvat_.size();
    ristihaivytaTaustakuva(seuraava);
}

QPixmap TervetuloDialogi::skaalaaTaustakuva(const QString& polku) const
{
    QPixmap kuva(polku);
    if( kuva.isNull() || size().isEmpty() ) {
        return kuva;
    }
    // border-image ... stretch stretch fills the dialog ignoring aspect
    // ratio; match that so the incoming picture lines up with the outgoing
    // one during the cross-fade instead of jumping.
    const QPixmap skaalattu = kuva.scaled(size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

    // Lähdekuvat ovat kirjavia stock-valokuvia eri lähteistä. Yhtenäistetään
    // ne pehmeäksi, pohjoismaiseksi ilmeeksi: kevyt desaturointi, kylmä
    // harmaansininen sävytys (sama perhe kuin dialogin oma liukuväritausta)
    // ja hienovarainen reunavinjetti tekstin luettavuuden vuoksi.
    QPixmap tulos = skaalattu;
    QPainter p(&tulos);

    QImage harmaa = skaalattu.toImage().convertToFormat(QImage::Format_Grayscale8)
                        .convertToFormat(QImage::Format_ARGB32);
    p.setOpacity(0.32);
    p.drawImage(0, 0, harmaa);
    p.setOpacity(1.0);

    p.setCompositionMode(QPainter::CompositionMode_Multiply);
    p.fillRect(tulos.rect(), QColor(152, 170, 198));
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);

    QLinearGradient vinjetti(0, 0, 0, tulos.height());
    vinjetti.setColorAt(0.0, QColor(19, 29, 51, 55));
    vinjetti.setColorAt(0.5, QColor(19, 29, 51, 8));
    vinjetti.setColorAt(1.0, QColor(19, 29, 51, 65));
    p.fillRect(tulos.rect(), vinjetti);

    p.end();
    return tulos;
}

void TervetuloDialogi::ristihaivytaTaustakuva(int index)
{
    if( index < 0 || index >= taustakuvat_.size() || !taustaHaivytys_ ) {
        naytaTaustakuva(index);
        return;
    }
    // A fade is already running -- don't stack effects (that path is what
    // corrupted the heap elsewhere in this dialog's history). Just snap.
    if( haivytysKaynnissa_ ) {
        naytaTaustakuva(index);
        return;
    }

    const QPixmap uusi = skaalaaTaustakuva(taustakuvat_.at(index));
    if( uusi.isNull() ) {
        naytaTaustakuva(index);
        return;
    }

    haivytysKaynnissa_ = true;
    taustaHaivytys_->setGeometry(rect());
    taustaHaivytys_->setPixmap(uusi);
    taustaHaivytys_->lower();
    taustaPohja_->lower();
    taustaHaivytys_->show();

    QGraphicsOpacityEffect* efekti = new QGraphicsOpacityEffect(taustaHaivytys_);
    efekti->setOpacity(0.0);
    taustaHaivytys_->setGraphicsEffect(efekti);

    QPropertyAnimation* anim = new QPropertyAnimation(efekti, "opacity", this);
    anim->setDuration(700);
    anim->setStartValue(0.0);
    anim->setEndValue(1.0);
    anim->setEasingCurve(QEasingCurve::InOutQuad);
    connect(anim, &QPropertyAnimation::finished, this, [this, index]() {
        // The overlay now fully covers the old background: swap the real
        // border-image to the new picture, then hide the overlay so the
        // next fade starts from a clean state.
        naytaTaustakuva(index);
        if( taustaHaivytys_ ) {
            taustaHaivytys_->hide();
            taustaHaivytys_->setGraphicsEffect(nullptr);
            taustaHaivytys_->clear();
        }
        haivytysKaynnissa_ = false;
    });
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

void TervetuloDialogi::resizeEvent(QResizeEvent* event)
{
    QDialog::resizeEvent(event);
    if( taustaPohja_ ) {
        taustaPohja_->setGeometry(rect());
        if( nykyinenTaustakuva_ >= 0 && nykyinenTaustakuva_ < taustakuvat_.size() ) {
            const QPixmap pohja = skaalaaTaustakuva(taustakuvat_.at(nykyinenTaustakuva_));
            if( !pohja.isNull() ) {
                taustaPohja_->setPixmap(pohja);
            }
        }
    }
    if( taustaHaivytys_ ) {
        taustaHaivytys_->setGeometry(rect());
        if( haivytysKaynnissa_ && nykyinenTaustakuva_ >= 0 ) {
            const int tuleva = (nykyinenTaustakuva_ + 1) % taustakuvat_.size();
            if( tuleva >= 0 && tuleva < taustakuvat_.size() ) {
                const QPixmap uusi = skaalaaTaustakuva(taustakuvat_.at(tuleva));
                if( !uusi.isNull() ) {
                    taustaHaivytys_->setPixmap(uusi);
                }
            }
        }
    }
}

int TervetuloDialogi::pendingCloudId() const
{
    return login_ ? login_->pendingCloudId() : 0;
}

QString TervetuloDialogi::valittuKieli() const
{
    const QString koodi = ui->kieliCombo->currentData().toString();
    return koodi.isEmpty() ? Kielet::instanssi()->uiKieli() : koodi;
}

void TervetuloDialogi::linuxKaynnistysValikkoon()
{
    // Poistetaan vanha, jotta päivittyisi
    QFile::remove( QDir::home().absoluteFilePath(".local/share/applications/AutoBook.desktop") );
    // Kopioidaan kuvake
    QDir::home().mkpath( ".local/share/icons" );
    QFile::copy(":/pic/autobook-desktop-window-icon.png", QDir::home().absoluteFilePath(".local/share/icons/AutoBook.png"));

    // Lisätään mimetyyppi
    QFile mime( QDir::home().absoluteFilePath(".local/share/mime/application/kitsas.xml"));
    mime.open(QIODevice::WriteOnly | QIODevice::Truncate);
    QTextStream mout(&mime);
    mout << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n";
    mout << "<mime-type xmlns=\"http://www.freedesktop.org/standards/shared-mime-info\" type=\"application/kitsas\">\n";
    mout << "<comment xml:lang=\"en\">AutoBook accounting database</comment>\n";
    mout << "<comment xml:lang=\"fi\">AutoBookin kirjanpito</comment>\n";
    mout << "  <glob pattern=\"*.abk\"/>\n";
    mout << "  <glob pattern=\"*.kitsas\"/>\n";
    mout << "</mime-type>";
    mout.flush();
    mime.close();

    // Lisätään työpöytätiedosto
    QFile desktop( QDir::home().absoluteFilePath(".local/share/applications/AutoBook.desktop") );
    desktop.open(QIODevice::WriteOnly | QIODevice::Truncate);
    QTextStream out(&desktop);

    out << "[Desktop Entry]\nVersion=1.0\nType=Application\nName=AutoBook " << qApp->applicationVersion() << "\n";
    out << "Icon=" << QDir::home().absoluteFilePath(".local/share/icons/AutoBook.png") << "\n";
    out << "Exec=" << qApp->applicationFilePath() << "\n";
    out << "TryExec=" << qApp->applicationFilePath() << "\n";
    out << "GenericName=Kirjanpito\n";
    out << tr("Comment=Avoimen lähdekoodin kirjanpitäjä\n");
    out << "Categories=Office;Finance;Qt;\nMimeType=application/kitsas\nTerminal=false";
}

void TervetuloDialogi::startLoginCountdown()
{
    progressDone_ = false;
    ui->loginProgressBar->setValue(0);
    ui->googleButton->setEnabled(false);
    progressElapsed_.start();

    if( !progressTimer_ ) {
        progressTimer_ = new QTimer(this);
        connect(progressTimer_, &QTimer::timeout, this, &TervetuloDialogi::tickLoginCountdown);
    }
    progressTimer_->start(30);
}

void TervetuloDialogi::tickLoginCountdown()
{
    const qint64 ms = progressElapsed_.elapsed();
    int value;

    if( ms >= 13000 ) {
        value = 100;
        progressTimer_->stop();
        progressDone_ = true;
        ui->googleButton->setEnabled(true);
    } else if( ms <= 10000 ) {
        value = static_cast<int>(ms * 80 / 10000);
    } else {
        value = 80 + static_cast<int>((ms - 10000) * 20 / 3000);
    }

    ui->loginProgressBar->setValue(value);
}
