/*
   Copyright (C) 2026 AutoBook Oy
   GPLv3 or later.
*/
#include "tervetuloasivu.h"
#include "opensourcelisenssidialogi.h"

#include "kieli/kielet.h"
#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>

#include <QApplication>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QFrame>
#include <QIcon>
#include <QDesktopServices>
#include <QUrl>
#include <QResizeEvent>
#include <QShowEvent>

namespace {

struct HomeTexts {
    QString eyebrow, title, subtitle, heroDesc, newBtn, helpBtn;
    QString k1t, k1b, k2t, k2b, k3t, k3b;
    QString aiT, aiB, licT, licB, licBtn, wwwBtn, footer;
};

HomeTexts homeTexts(const QString& k)
{
    HomeTexts t;
    if( k.startsWith("zh") ) {
        t.eyebrow = "AUTOBOOK 客户端"; t.title = "欢迎使用 AutoBook";
        t.subtitle = "AI 驱动的本地财务客户端";
        t.heroDesc = "AutoBook 客户端连接 AutoBook 云端 AI 财务系统，可协助处理发票、收据、工资单、银行流水及其他财务资料。系统会生成可核对的分类、匹配和会计处理建议。<br><br><span style=\"color:#108364; font-weight:600;\">每个账套均享 45 天免费试用期。首次使用请联系客服 info@autobook.fi，我们将为您的账套建立专属大数据模型。</span>";
        t.newBtn = "新建账簿"; t.helpBtn = "使用帮助";
        t.k1t = "智能识别"; t.k1b = "自动识别和整理多语言发票、收据、工资单、银行流水及其他财务资料。";
        t.k2t = "灵活兼容"; t.k2b = "处理结果可用于 AutoBook，并支持导入 Kitsas、Procountor、Talenom 和 Netvisor 等财务系统。";
        t.k3t = "结果可核对"; t.k3b = "在记账、申报或付款前查看原始来源、匹配依据、警告信息和异常项目。";
        t.aiT = "请核对 AI 生成结果";
        t.aiB = "本服务使用大语言模型代理技术，回答和处理结果基于当前账套数据生成。请在记账、申报、付款或提交数据前核对关键信息。";
        t.licT = "开源与许可";
        t.licB = "基于 Kitsas 开源会计软件修改，依据 GPLv3 发布，完整声明与源码获取方式见开源许可。";
        t.licBtn = "查看开源许可"; t.wwwBtn = "访问 AutoBook.fi"; t.footer = "AutoBook 客户端 · AutoBook Oy";
    } else if( k.startsWith("uk") ) {
        t.eyebrow = "КЛІЄНТ АВТОБРОЮВАННЯ"; t.title = "Ласкаво просимо до AutoBook";
        t.subtitle = "Місцевий фінансовий клієнт на основі AI";
        t.heroDesc = "Клієнт AutoBook підключається до хмарної фінансової системи AutoBook AI і допомагає обробляти рахунки-фактури, квитанції, платіжні відомості, банківські виписки та інші фінансові матеріали. Він створює пропозиції щодо класифікації, зіставлення та обліку, які можна переглядати.<br><br><span style=\"color:#108364; font-weight:600;\">З кожним набором книг доступна 45-денна безкоштовна пробна версія. Для першого використання зв’яжіться з нами за адресою info@autobook.fi, і ми створимо спеціальну модель великих даних для ваших книг.</span>";
        t.newBtn = "Нова книга"; t.helpBtn = "Довідка";
        t.k1t = "Розумне розпізнавання"; t.k1b = "Автоматично розпізнає та систематизує багатомовні рахунки-фактури, квитанції, платіжні відомості, банківські виписки та інші фінансові матеріали.";
        t.k2t = "Гнучка сумісність"; t.k2b = "Результати можна використовувати в AutoBook та імпортувати в такі системи, як Kitsas, Procountor, Talenom і Netvisor.";
        t.k3t = "Перевірені результати"; t.k3b = "Перевірте першоджерело, основу відповідності, попередження та аномалії перед публікацією, подачею чи оплатою.";
        t.aiT = "Будь ласка, перевірте результати, згенеровані ШІ";
        t.aiB = "Цей сервіс використовує технологію агента великої мовної моделі; відповіді та результати генеруються на основі даних вашої поточної книги. Будь ласка, перевірте ключову інформацію, перш ніж публікувати, подавати, оплачувати або надсилати дані.";
        t.licT = "Відкритий код і ліцензія";
        t.licB = "Цей клієнт змінено та розширено з бухгалтерського програмного забезпечення Kitsas з відкритим кодом і випущено під GNU General Public License Version 3 (GPLv3). Перегляньте ліцензію з відкритим вихідним кодом, щоб отримати повне повідомлення про авторські права, деталі модифікації та те, як отримати вихідний код.";
        t.licBtn = "Переглянути ліцензію з відкритим кодом"; t.wwwBtn = "Відвідайте AutoBook.fi"; t.footer = "Клієнт AutoBook · AutoBook Oy";
    } else if( k.startsWith("en") ) {
        t.eyebrow = "AUTOBOOK CLIENT"; t.title = "Welcome to AutoBook";
        t.subtitle = "AI-powered local financial client";
        t.heroDesc = "The AutoBook client connects to the AutoBook cloud AI financial system and helps process invoices, receipts, payslips, bank statements and other financial material. It produces reviewable classification, matching and accounting suggestions.<br><br><span style=\"color:#108364; font-weight:600;\">Every set of books comes with a 45-day free trial. For first-time use, please contact us at info@autobook.fi and we will build a dedicated big-data model for your books.</span>";
        t.newBtn = "New ledger"; t.helpBtn = "Help";
        t.k1t = "Smart recognition"; t.k1b = "Automatically recognises and organises multilingual invoices, receipts, payslips, bank statements and other financial material.";
        t.k2t = "Flexible compatibility"; t.k2b = "Results can be used in AutoBook and imported into systems such as Kitsas, Procountor, Talenom and Netvisor.";
        t.k3t = "Reviewable results"; t.k3b = "Check the original source, matching basis, warnings and anomalies before posting, filing or paying.";
        t.aiT = "Please verify AI-generated results";
        t.aiB = "This service uses large language model agent technology; answers and results are generated from your current book's data. Please verify key information before posting, filing, paying or submitting data.";
        t.licT = "Open source & licence";
        t.licB = "This client is modified and extended from the Kitsas open-source accounting software and released under the GNU General Public License Version 3 (GPLv3). See the open-source licence for the full copyright notice, modification details and how to obtain the source code.";
        t.licBtn = "View open-source licence"; t.wwwBtn = "Visit AutoBook.fi"; t.footer = "AutoBook client · AutoBook Oy";
    } else if( k.startsWith("sv") ) {
        t.eyebrow = "AUTOBOOK-KLIENT"; t.title = "Välkommen till AutoBook";
        t.subtitle = "AI-driven lokal ekonomiklient";
        t.heroDesc = "AutoBook-klienten ansluter till AutoBooks moln-AI-ekonomisystem och hjälper till att behandla fakturor, kvitton, lönespecifikationer, kontoutdrag och annat ekonomiskt material. Den ger granskningsbara förslag på klassificering, matchning och bokföring.<br><br><span style=\"color:#108364; font-weight:600;\">Varje bokföring får en kostnadsfri provperiod på 45 dagar. Kontakta oss på info@autobook.fi vid första användningen, så bygger vi en skräddarsydd stordatamodell för din bokföring.</span>";
        t.newBtn = "Ny bokföring"; t.helpBtn = "Hjälp";
        t.k1t = "Smart igenkänning"; t.k1b = "Känner automatiskt igen och ordnar flerspråkiga fakturor, kvitton, lönespecifikationer, kontoutdrag och annat material.";
        t.k2t = "Flexibel kompatibilitet"; t.k2b = "Resultaten kan användas i AutoBook och importeras till system som Kitsas, Procountor, Talenom och Netvisor.";
        t.k3t = "Granskningsbara resultat"; t.k3b = "Se ursprungskälla, matchningsgrund, varningar och avvikelser före bokföring, deklaration eller betalning.";
        t.aiT = "Kontrollera AI-genererade resultat";
        t.aiB = "Tjänsten använder agentteknik baserad på stora språkmodeller; svar och resultat genereras utifrån den aktuella bokföringens data. Kontrollera viktig information innan du bokför, deklarerar, betalar eller skickar data.";
        t.licT = "Öppen källkod & licens";
        t.licB = "Klienten är modifierad och utökad från bokföringsprogrammet Kitsas med öppen källkod och ges ut under GNU General Public License Version 3 (GPLv3). Se licensen för fullständig upphovsrätt, ändringar och källkod.";
        t.licBtn = "Visa öppen källkod-licens"; t.wwwBtn = "Besök AutoBook.fi"; t.footer = "AutoBook-klient · AutoBook Oy";
    } else if( k.startsWith("ru") ) {
        t.eyebrow = "КЛИЕНТ AUTOBOOK"; t.title = "Добро пожаловать в AutoBook";
        t.subtitle = "Локальный финансовый клиент на базе ИИ";
        t.heroDesc = "Клиент AutoBook подключается к облачной ИИ-системе финансового учёта AutoBook и помогает обрабатывать счета, чеки, расчётные листки, банковские выписки и другие финансовые материалы, формируя проверяемые предложения по классификации, сопоставлению и учёту.<br><br><span style=\"color:#108364; font-weight:600;\">Каждая книга учёта получает 45-дневный бесплатный пробный период. При первом использовании напишите нам на info@autobook.fi — мы создадим для вашей книги индивидуальную модель больших данных.</span>";
        t.newBtn = "Новая книга"; t.helpBtn = "Справка";
        t.k1t = "Умное распознавание"; t.k1b = "Автоматически распознаёт и упорядочивает многоязычные счета, чеки, расчётные листки, банковские выписки и другие материалы.";
        t.k2t = "Гибкая совместимость"; t.k2b = "Результаты можно использовать в AutoBook и импортировать в такие системы, как Kitsas, Procountor, Talenom и Netvisor.";
        t.k3t = "Проверяемые результаты"; t.k3b = "Проверьте исходный документ, основание сопоставления, предупреждения и аномалии перед проводкой, подачей или оплатой.";
        t.aiT = "Проверяйте результаты, созданные ИИ";
        t.aiB = "Сервис использует технологию агентов на основе больших языковых моделей; ответы и результаты формируются на основе данных текущей книги. Проверяйте ключевую информацию перед проводкой, подачей, оплатой или отправкой данных.";
        t.licT = "Открытый код и лицензия";
        t.licB = "Клиент изменён и расширен на основе бухгалтерского ПО Kitsas с открытым исходным кодом и распространяется по GNU General Public License Version 3 (GPLv3). Полное уведомление об авторских правах, описание изменений и способ получения исходного кода см. в лицензии.";
        t.licBtn = "Открыть лицензию"; t.wwwBtn = "Открыть AutoBook.fi"; t.footer = "Клиент AutoBook · AutoBook Oy";
    } else if( k.startsWith("et") ) {
        t.eyebrow = "AUTOBOOKI KLIENT"; t.title = "Tere tulemast AutoBooki";
        t.subtitle = "Tehisintellektil põhinev kohalik finantsklient";
        t.heroDesc = "AutoBooki klient ühendub AutoBooki pilve-tehisintellekti finantssüsteemiga ning aitab töödelda arveid, tšekke, palgalehti, pangaväljavõtteid ja muid finantsmaterjale, luues kontrollitavaid liigitus-, sobitus- ja raamatupidamissoovitusi.<br><br><span style=\"color:#108364; font-weight:600;\">Igal raamatupidamisel on 45-päevane tasuta prooviperiood. Esmakordsel kasutamisel kirjutage meile aadressil info@autobook.fi ja loome teie raamatupidamise jaoks personaalse suurandmete mudeli.</span>";
        t.newBtn = "Uus raamatupidamine"; t.helpBtn = "Abi";
        t.k1t = "Nutikas tuvastus"; t.k1b = "Tuvastab ja korrastab automaatselt mitmekeelseid arveid, tšekke, palgalehti, pangaväljavõtteid ja muid materjale.";
        t.k2t = "Paindlik ühilduvus"; t.k2b = "Tulemusi saab kasutada AutoBookis ja importida süsteemidesse nagu Kitsas, Procountor, Talenom ja Netvisor.";
        t.k3t = "Kontrollitavad tulemused"; t.k3b = "Vaata algallikat, sobitamise alust, hoiatusi ja erandeid enne kirjendamist, esitamist või maksmist.";
        t.aiT = "Kontrolli tehisintellekti loodud tulemusi";
        t.aiB = "Teenus kasutab suurte keelemudelite agenditehnoloogiat; vastused ja tulemused luuakse praeguse raamatupidamise andmete põhjal. Kontrolli olulist teavet enne kirjendamist, esitamist, maksmist või andmete saatmist.";
        t.licT = "Avatud lähtekood ja litsents";
        t.licB = "Klient on muudetud ja laiendatud avatud lähtekoodiga raamatupidamistarkvarast Kitsas ning avaldatud GNU General Public License Version 3 (GPLv3) alusel. Täieliku autoriõiguse teate, muudatuste ja lähtekoodi saamise leiad litsentsist.";
        t.licBtn = "Vaata litsentsi"; t.wwwBtn = "Ava AutoBook.fi"; t.footer = "AutoBooki klient · AutoBook Oy";
    } else if( k.startsWith("tr") ) {
        t.eyebrow = "AUTOBOOK İSTEMCİSİ"; t.title = "AutoBook'a hoş geldiniz";
        t.subtitle = "Yapay zekâ destekli yerel finans istemcisi";
        t.heroDesc = "AutoBook istemcisi, AutoBook bulut yapay zekâ finans sistemine bağlanır ve faturaları, fişleri, maaş bordrolarını, banka hesap özetlerini ve diğer mali belgeleri işlemeye yardımcı olur; doğrulanabilir sınıflandırma, eşleştirme ve muhasebe önerileri üretir.<br><br><span style=\"color:#108364; font-weight:600;\">Her defter 45 günlük ücretsiz deneme süresiyle gelir. İlk kullanımda info@autobook.fi adresinden bize ulaşın; defteriniz için özel bir büyük veri modeli oluşturalım.</span>";
        t.newBtn = "Yeni defter"; t.helpBtn = "Yardım";
        t.k1t = "Akıllı tanıma"; t.k1b = "Çok dilli faturaları, fişleri, maaş bordrolarını, banka hesap özetlerini ve diğer belgeleri otomatik olarak tanır ve düzenler.";
        t.k2t = "Esnek uyumluluk"; t.k2b = "Sonuçlar AutoBook'ta kullanılabilir ve Kitsas, Procountor, Talenom ve Netvisor gibi sistemlere aktarılabilir.";
        t.k3t = "Doğrulanabilir sonuçlar"; t.k3b = "Kaydetmeden, bildirmeden veya ödemeden önce kaynağı, eşleştirme dayanağını, uyarıları ve anormallikleri görün.";
        t.aiT = "Lütfen yapay zekâ sonuçlarını doğrulayın";
        t.aiB = "Bu hizmet büyük dil modeli aracı teknolojisini kullanır; yanıtlar ve sonuçlar mevcut defter verilerinize göre üretilir. Kaydetmeden, bildirmeden, ödemeden veya veri göndermeden önce önemli bilgileri doğrulayın.";
        t.licT = "Açık kaynak ve lisans";
        t.licB = "Bu istemci, açık kaynaklı muhasebe yazılımı Kitsas temel alınarak değiştirilmiş ve genişletilmiştir; GNU General Public License Version 3 (GPLv3) kapsamında yayımlanmıştır. Tam telif bildirimi, değişiklikler ve kaynak kodu için lisansa bakın.";
        t.licBtn = "Lisansı görüntüle"; t.wwwBtn = "AutoBook.fi'yi ziyaret et"; t.footer = "AutoBook istemcisi · AutoBook Oy";
    } else if( k.startsWith("fa") ) {
        t.eyebrow = "کلاینت AUTOBOOK"; t.title = "به AutoBook خوش آمدید";
        t.subtitle = "مشتری مالی محلی مبتنی بر هوش مصنوعی";
        t.heroDesc = "مشتری AutoBook به سامانه مالی هوش مصنوعی ابری AutoBook متصل می‌شود و به پردازش فاکتورها، رسیدها، فیش‌های حقوقی، صورتحساب‌های بانکی و سایر مدارک مالی کمک می‌کند. این سامانه پیشنهادهای قابل‌بررسی برای طبقه‌بندی، تطبیق و حسابداری تولید می‌کند.<br><br><span style=\"color:#108364; font-weight:600;\">هر مجموعه دفاتر شامل ۴۵ روز آزمایش رایگان است. برای اولین استفاده، لطفاً با info@autobook.fi تماس بگیرید تا مدل کلان‌داده اختصاصی دفاتر شما ساخته شود.</span>";
        t.newBtn = "دفتر جدید"; t.helpBtn = "راهنما";
        t.k1t = "تشخیص هوشمند"; t.k1b = "فاکتورها، رسیدها، فیش‌های حقوقی، صورتحساب‌های بانکی و سایر مدارک چندزبانه را به‌طور خودکار تشخیص داده و سازمان‌دهی می‌کند.";
        t.k2t = "سازگاری انعطاف‌پذیر"; t.k2b = "نتایج را می‌توان در AutoBook استفاده کرد و به سامانه‌هایی مانند Kitsas، Procountor، Talenom و Netvisor وارد کرد.";
        t.k3t = "نتایج قابل‌بررسی"; t.k3b = "پیش از ثبت، ارسال یا پرداخت، منبع اصلی، مبنای تطبیق، هشدارها و موارد غیرعادی را بررسی کنید.";
        t.aiT = "لطفاً نتایج تولیدشده توسط هوش مصنوعی را بررسی کنید";
        t.aiB = "این سرویس از فناوری عامل مدل زبانی بزرگ استفاده می‌کند؛ پاسخ‌ها و نتایج بر اساس داده‌های دفتر فعلی شما تولید می‌شوند. لطفاً پیش از ثبت، ارسال، پرداخت یا فرستادن داده‌ها، اطلاعات کلیدی را بررسی کنید.";
        t.licT = "متن‌باز و مجوز";
        t.licB = "این کلاینت از نرم‌افزار حسابداری متن‌باز Kitsas اصلاح و گسترش یافته و تحت مجوز عمومی همگانی گنو نسخه ۳ (GPLv3) منتشر شده است. برای اعلامیه کامل حق نشر، جزئیات تغییرات و نحوه دریافت کد منبع، به مجوز متن‌باز مراجعه کنید.";
        t.licBtn = "مشاهده مجوز متن‌باز"; t.wwwBtn = "مراجعه به AutoBook.fi"; t.footer = "کلاینت AutoBook · AutoBook Oy";
    } else if( k.startsWith("es") ) {
        t.eyebrow = "CLIENTE DE AUTOBOOK"; t.title = "Te damos la bienvenida a AutoBook";
        t.subtitle = "Cliente local de gestión financiera con IA";
        t.heroDesc = "El cliente de AutoBook se conecta al sistema financiero con IA en la nube de AutoBook y ayuda a procesar facturas, recibos, nóminas, extractos bancarios y otro material financiero. Genera propuestas revisables de clasificación, conciliación y contabilización.<br><br><span style=\"color:#108364; font-weight:600;\">Cada contabilidad incluye un periodo de prueba gratuito de 45 días. La primera vez, escríbenos a info@autobook.fi y crearemos un modelo de big data específico para tu contabilidad.</span>";
        t.newBtn = "Nueva contabilidad"; t.helpBtn = "Ayuda";
        t.k1t = "Reconocimiento inteligente"; t.k1b = "Reconoce y organiza automáticamente facturas, recibos, nóminas, extractos bancarios y otro material multilingüe.";
        t.k2t = "Compatibilidad flexible"; t.k2b = "Los resultados se pueden usar en AutoBook e importar a sistemas como Kitsas, Procountor, Talenom y Netvisor.";
        t.k3t = "Resultados revisables"; t.k3b = "Consulta el documento original, la base de la conciliación, las advertencias y las anomalías antes de contabilizar, declarar o pagar.";
        t.aiT = "Verifica los resultados generados por la IA";
        t.aiB = "El servicio usa tecnología de agentes basada en grandes modelos de lenguaje; las respuestas y los resultados se generan a partir de los datos de tu contabilidad actual. Verifica la información clave antes de contabilizar, declarar, pagar o enviar datos.";
        t.licT = "Código abierto y licencia";
        t.licB = "El cliente está modificado y ampliado a partir del software de contabilidad de código abierto Kitsas y se publica bajo la GNU General Public License Version 3 (GPLv3). Consulta la licencia para ver el aviso completo de copyright, los detalles de las modificaciones y cómo obtener el código fuente.";
        t.licBtn = "Ver la licencia de código abierto"; t.wwwBtn = "Visitar AutoBook.fi"; t.footer = "Cliente de AutoBook · AutoBook Oy";
    } else if( k.startsWith("th") ) {
        t.eyebrow = "ไคลเอนต์ AUTOBOOK"; t.title = "ยินดีต้อนรับสู่ AutoBook";
        t.subtitle = "ไคลเอนต์การเงินในเครื่องขับเคลื่อนด้วย AI";
        t.heroDesc = "ไคลเอนต์ AutoBook เชื่อมต่อกับระบบการเงินอัจฉริยะบนคลาวด์ของ AutoBook และช่วยประมวลผลใบแจ้งหนี้ ใบเสร็จ สลิปเงินเดือน รายการเดินบัญชี และเอกสารทางการเงินอื่น ๆ พร้อมสร้างข้อเสนอแนะการจัดหมวดหมู่ การจับคู่ และการบันทึกบัญชีที่ตรวจสอบได้<br><br><span style=\"color:#108364; font-weight:600;\">บัญชีทุกชุดมีระยะเวลาทดลองใช้ฟรี 45 วัน สำหรับการใช้งานครั้งแรก โปรดติดต่อเราที่ info@autobook.fi เพื่อสร้างโมเดลข้อมูลขนาดใหญ่เฉพาะสำหรับบัญชีของคุณ</span>";
        t.newBtn = "สร้างบัญชีใหม่"; t.helpBtn = "ความช่วยเหลือ";
        t.k1t = "การจดจำอัจฉริยะ"; t.k1b = "จดจำและจัดระเบียบใบแจ้งหนี้ ใบเสร็จ สลิปเงินเดือน รายการเดินบัญชี และเอกสารหลายภาษาโดยอัตโนมัติ";
        t.k2t = "ความเข้ากันได้ที่ยืดหยุ่น"; t.k2b = "ผลลัพธ์สามารถใช้ใน AutoBook และนำเข้าสู่ระบบต่าง ๆ เช่น Kitsas, Procountor, Talenom และ Netvisor";
        t.k3t = "ผลลัพธ์ที่ตรวจสอบได้"; t.k3b = "ตรวจสอบแหล่งที่มาเดิม พื้นฐานการจับคู่ คำเตือน และความผิดปกติก่อนลงบัญชี ยื่นแบบ หรือชำระเงิน";
        t.aiT = "โปรดตรวจสอบผลลัพธ์ที่สร้างโดย AI";
        t.aiB = "บริการนี้ใช้เทคโนโลยีเอเจนต์แบบจำลองภาษาขนาดใหญ่ คำตอบและผลลัพธ์สร้างขึ้นจากข้อมูลบัญชีปัจจุบันของคุณ โปรดตรวจสอบข้อมูลสำคัญก่อนลงบัญชี ยื่นแบบ ชำระเงิน หรือส่งข้อมูล";
        t.licT = "โอเพนซอร์สและใบอนุญาต";
        t.licB = "ไคลเอนต์นี้ดัดแปลงและขยายมาจากซอฟต์แวร์บัญชีโอเพนซอร์ส Kitsas และเผยแพร่ภายใต้ GNU General Public License เวอร์ชัน 3 (GPLv3) ดูประกาศลิขสิทธิ์ฉบับเต็ม รายละเอียดการแก้ไข และวิธีรับซอร์สโค้ดได้ที่ใบอนุญาตโอเพนซอร์ส";
        t.licBtn = "ดูใบอนุญาตโอเพนซอร์ส"; t.wwwBtn = "เยี่ยมชม AutoBook.fi"; t.footer = "ไคลเอนต์ AutoBook · AutoBook Oy";
    } else if( k.startsWith("vi") ) {
        t.eyebrow = "MÁY KHÁCH AUTOBOOK"; t.title = "Chào mừng đến với AutoBook";
        t.subtitle = "Máy khách tài chính cục bộ ứng dụng AI";
        t.heroDesc = "Máy khách AutoBook kết nối với hệ thống tài chính thông minh trên đám mây của AutoBook, giúp xử lý hóa đơn, biên lai, phiếu lương, sao kê ngân hàng và các chứng từ tài chính khác, đồng thời tạo các gợi ý phân loại, đối chiếu và ghi sổ có thể kiểm tra được.<br><br><span style=\"color:#108364; font-weight:600;\">Mỗi sổ kế toán có 45 ngày dùng thử miễn phí. Khi dùng lần đầu, vui lòng liên hệ info@autobook.fi để chúng tôi xây dựng mô hình dữ liệu lớn riêng cho sổ kế toán của bạn.</span>";
        t.newBtn = "Tạo sổ kế toán mới"; t.helpBtn = "Trợ giúp";
        t.k1t = "Nhận dạng thông minh"; t.k1b = "Tự động nhận dạng và sắp xếp hóa đơn, biên lai, phiếu lương, sao kê ngân hàng và chứng từ đa ngôn ngữ";
        t.k2t = "Tương thích linh hoạt"; t.k2b = "Kết quả có thể dùng trong AutoBook và nhập vào các hệ thống như Kitsas, Procountor, Talenom và Netvisor";
        t.k3t = "Kết quả có thể kiểm tra"; t.k3b = "Kiểm tra nguồn gốc, cơ sở đối chiếu, cảnh báo và điểm bất thường trước khi ghi sổ, khai báo hoặc thanh toán";
        t.aiT = "Hãy kiểm tra kết quả do AI tạo ra";
        t.aiB = "Dịch vụ dùng công nghệ tác tử mô hình ngôn ngữ lớn. Câu trả lời và kết quả được tạo dựa trên dữ liệu kế toán hiện tại của bạn. Hãy kiểm tra thông tin quan trọng trước khi ghi sổ, khai báo, thanh toán hoặc gửi dữ liệu.";
        t.licT = "Mã nguồn mở và giấy phép";
        t.licB = "Máy khách này được sửa đổi và mở rộng từ phần mềm kế toán mã nguồn mở Kitsas và được phát hành theo Giấy phép Công cộng GNU phiên bản 3 (GPLv3). Xem thông báo bản quyền đầy đủ, chi tiết sửa đổi và cách lấy mã nguồn trong mục giấy phép mã nguồn mở.";
        t.licBtn = "Xem giấy phép mã nguồn mở"; t.wwwBtn = "Truy cập AutoBook.fi"; t.footer = "Máy khách AutoBook · AutoBook Oy";
    } else {        t.eyebrow = "AUTOBOOK-ASIAKAS"; t.title = "Tervetuloa AutoBookiin";
        t.subtitle = "Tekoälyavusteinen paikallinen taloushallinnon asiakasohjelma";
        t.heroDesc = "AutoBook-asiakasohjelma yhdistää AutoBookin pilvitekoälyn taloushallintojärjestelmään ja auttaa käsittelemään laskuja, kuitteja, palkkalaskelmia, tiliotteita ja muuta taloudellista aineistoa. Se tuottaa tarkastettavia luokittelu-, täsmäytys- ja kirjausehdotuksia.<br><br><span style=\"color:#108364; font-weight:600;\">Jokainen kirjanpito saa 45 päivän maksuttoman kokeilujakson. Ota ensimmäisellä käyttökerralla yhteyttä osoitteeseen info@autobook.fi, niin rakennamme kirjanpidollesi oman big data -mallin.</span>";
        t.newBtn = "Uusi kirjanpito"; t.helpBtn = "Ohje";
        t.k1t = "Älykäs tunnistus"; t.k1b = "Tunnistaa ja järjestää automaattisesti monikieliset laskut, kuitit, palkkalaskelmat, tiliotteet ja muun aineiston.";
        t.k2t = "Joustava yhteensopivuus"; t.k2b = "Tuloksia voi käyttää AutoBookissa ja tuoda järjestelmiin, kuten Kitsas, Procountor, Talenom ja Netvisor.";
        t.k3t = "Tarkastettavat tulokset"; t.k3b = "Katso alkuperäinen lähde, täsmäytysperuste, varoitukset ja poikkeamat ennen kirjaamista, ilmoittamista tai maksamista.";
        t.aiT = "Tarkista tekoälyn tuottamat tulokset";
        t.aiB = "Palvelu käyttää suurten kielimallien agenttiteknologiaa; vastaukset ja tulokset perustuvat nykyisen kirjanpidon tietoihin. Tarkista keskeiset tiedot ennen kirjaamista, ilmoittamista, maksamista tai tietojen lähettämistä.";
        t.licT = "Avoin lähdekoodi ja lisenssi";
        t.licB = "Asiakasohjelma on muokattu ja laajennettu avoimen lähdekoodin kirjanpito-ohjelmisto Kitsaasta ja julkaistu GNU General Public License Version 3 (GPLv3) -lisenssillä. Täydellinen tekijänoikeusilmoitus, muutokset ja lähdekoodin saanti löytyvät lisenssistä.";
        t.licBtn = "Näytä lisenssi"; t.wwwBtn = "Avaa AutoBook.fi"; t.footer = "AutoBook-asiakas · AutoBook Oy";
    }
    return t;
}

// "Detailed tutorials: search YouTube for the AutoBook channel", with the
// channel name linked to a YouTube search. Rich text; opens externally.
QString youtubeVihje(const QString& k, const QString& url)
{
    const QString a = QStringLiteral("<a href=\"%1\" style=\"color:#108364; text-decoration:none;\">AutoBook</a>").arg(url);
    if( k.startsWith("zh") ) return QStringLiteral("详细教程：在 YouTube 搜索 %1 频道。").arg(a);
    if( k.startsWith("en") ) return QStringLiteral("Detailed tutorials: search YouTube for the %1 channel.").arg(a);
    if( k.startsWith("sv") ) return QStringLiteral("Detaljerade guider: sök på YouTube efter %1-kanalen.").arg(a);
    if( k.startsWith("ru") ) return QStringLiteral("Подробные руководства: найдите на YouTube канал %1.").arg(a);
    if( k.startsWith("et") ) return QStringLiteral("Üksikasjalikud juhendid: otsi YouTube'ist %1-kanalit.").arg(a);
    if( k.startsWith("tr") ) return QStringLiteral("Ayrıntılı eğitimler: YouTube'da %1 kanalını arayın.").arg(a);
    if( k.startsWith("fa") ) return QStringLiteral("آموزش‌های کامل: کانال %1 را در یوتیوب جستجو کنید.").arg(a);
    if( k.startsWith("es") ) return QStringLiteral("Tutoriales detallados: busca en YouTube el canal %1.").arg(a);
    return QStringLiteral("Yksityiskohtaiset ohjeet: hae YouTubesta %1-kanava.").arg(a);
}

// Builds one feature card frame. Title/body labels are returned via out-params
// so the caller can update their text on language change.
QFrame* luoKortti(QWidget* parent, const QString& objName, const QString& iconPath,
                  const QString& iconBg, QLabel** titleOut, QLabel** bodyOut)
{
    auto* card = new QFrame(parent);
    card->setObjectName(objName);
    card->setAttribute(Qt::WA_StyledBackground, true);
    card->setMinimumHeight(142);
    card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    auto* lay = new QVBoxLayout(card);
    lay->setContentsMargins(20, 20, 20, 20);
    lay->setSpacing(0);

    auto* iconBox = new QFrame(card);
    iconBox->setFixedSize(34, 34);
    iconBox->setAttribute(Qt::WA_StyledBackground, true);
    iconBox->setStyleSheet(QStringLiteral("background:%1; border:none; border-radius:8px;").arg(iconBg));
    auto* iconLay = new QHBoxLayout(iconBox);
    iconLay->setContentsMargins(8, 8, 8, 8);
    auto* iconLbl = new QLabel(iconBox);
    iconLbl->setFixedSize(18, 18);
    iconLbl->setPixmap(QIcon(iconPath).pixmap(18, 18));
    iconLbl->setAlignment(Qt::AlignCenter);
    iconLbl->setAccessibleName(QString());
    iconLay->addWidget(iconLbl);

    auto* title = new QLabel(card);
    title->setObjectName(QStringLiteral("featureTitleLabel"));
    title->setWordWrap(false);
    auto* body = new QLabel(card);
    body->setObjectName(QStringLiteral("featureBodyLabel"));
    body->setWordWrap(true);
    body->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    body->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);

    lay->addWidget(iconBox, 0, Qt::AlignLeft);
    lay->addSpacing(14);
    lay->addWidget(title);
    lay->addSpacing(7);
    lay->addWidget(body);
    lay->addStretch();

    *titleOut = title;
    *bodyOut = body;
    return card;
}

const char* HOME_QSS_TEMPLATE = R"QSS(
QWidget#homeViewport { background-color: #F5F7FA; }
QWidget#contentContainer { background-color: transparent; }
QFrame#heroCard, QFrame#recognitionCard, QFrame#compatibilityCard, QFrame#reviewCard {
    background-color: #FFFFFF; border: 1px solid #E4E7EC; border-radius: 12px;
}
QFrame#aiNoticeCard { background-color: #FFFAEB; border: 1px solid #FEC84B; border-radius: 10px; }
QFrame#licenseCard  { background-color: #F8FAFC; border: 1px solid #E4E7EC; border-radius: 10px; }
QLabel#heroEyebrowLabel { color:#108364; font-size:13px; font-weight:%2; background:transparent; }
QLabel#heroTitleLabel   { color:#123d35; font-size:40px; font-weight:%1; background:transparent; }
QLabel#heroSubtitleLabel{ color:#344054; font-size:17px; font-weight:500; background:transparent; }
QLabel#heroDescriptionLabel { color:#667085; font-size:15px; font-weight:400; background:transparent; }
QLabel#featureTitleLabel { color:#101828; font-size:16px; font-weight:%2; background:transparent; }
QLabel#featureBodyLabel  { color:#667085; font-size:14px; font-weight:400; background:transparent; }
QLabel#aiNoticeTitle { color:#7A2E0E; font-size:15px; font-weight:%2; background:transparent; }
QLabel#aiNoticeText  { color:#854A0E; font-size:14px; font-weight:400; background:transparent; }
QLabel#licenseTitle       { color:#344054; font-size:15px; font-weight:%2; background:transparent; }
QLabel#licenseDescription { color:#667085; font-size:13px; font-weight:400; background:transparent; }
QLabel#homeFooterLabel { color:#98A2B3; font-size:12px; font-weight:400; background:transparent; }
QPushButton#newLedgerButton {
    min-width:112px; min-height:40px; max-height:40px; padding-left:18px; padding-right:18px;
    color:#FFFFFF; background-color:#108364; border:none; border-radius:8px; font-size:14px; font-weight:%2;
}
QPushButton#newLedgerButton:hover { background-color:#0d6f57; }
QPushButton#newLedgerButton:pressed { background-color:#0a5a47; }
QPushButton#newLedgerButton:disabled { color:#FFFFFF; background-color:#a7d3c5; }
QPushButton#helpButton {
    min-width:104px; min-height:40px; max-height:40px; padding-left:16px; padding-right:16px;
    color:#344054; background-color:#FFFFFF; border:1px solid #D0D5DD; border-radius:8px; font-size:14px; font-weight:%2;
}
QPushButton#helpButton:hover { background-color:#F9FAFB; border-color:#B8C0CC; }
QPushButton#helpButton:pressed { background-color:#F2F4F7; }
QPushButton#openLicenseButton, QPushButton#openWebsiteButton {
    min-height:28px; padding:0px; color:#108364; background-color:transparent; border:none;
    font-size:13px; font-weight:%2; text-align:left;
}
QPushButton#openLicenseButton:hover, QPushButton#openWebsiteButton:hover { color:#0d6f57; text-decoration:underline; }
QPushButton#openLicenseButton:pressed, QPushButton#openWebsiteButton:pressed { color:#0a5a47; }
)QSS";

// font-weight:800/600 (as authored for Latin scripts) renders far heavier on
// CJK/Thai/Arabic glyphs than on Latin ones at the same numeric weight --
// those scripts carry more visual "ink" per character even at regular
// weight, so an 800-weight hero title reads as a wall of dense, stressful
// text instead of just "bold". Scale both weights down for those UI
// languages instead of using one fixed weight for every script.
bool isHeavyScriptUiLanguage(const QString& kieli)
{
    return kieli.startsWith(QStringLiteral("zh"))
        || kieli.startsWith(QStringLiteral("th"))
        || kieli.startsWith(QStringLiteral("fa"));
}

QString homeQss()
{
    const QString kieli = Kielet::instanssi() ? Kielet::instanssi()->uiKieli().trimmed().toLower()
                                              : QStringLiteral("fi");
    const int heroWeight = isHeavyScriptUiLanguage(kieli) ? 650 : 800;
    const int semiWeight = isHeavyScriptUiLanguage(kieli) ? 500 : 600;
    return QString::fromUtf8(HOME_QSS_TEMPLATE).arg(heroWeight).arg(semiWeight);
}

} // namespace

TervetuloaSivu::TervetuloaSivu(QWidget* parent) :
    QWidget(parent)
{
    rakenna();
    paivitaKieli();
    jarjestaKortit();
    haeYoutubeLinkit();
}

QString TervetuloaSivu::youtubeUrl() const
{
    const QString kieli = Kielet::instanssi() ? Kielet::instanssi()->uiKieli().trimmed().toLower()
                                              : QStringLiteral("fi");
    for( const QString& koodi : { QStringLiteral("zh"), QStringLiteral("sv"), QStringLiteral("en"),
                                  QStringLiteral("ru"), QStringLiteral("et"), QStringLiteral("tr"),
                                  QStringLiteral("fa"), QStringLiteral("fi") } ) {
        if( kieli.startsWith(koodi) ) {
            const QString url = youtubeLinkit_.value(koodi).toString();
            if( !url.isEmpty() ) return url;
            break;
        }
    }
    const QString oletus = youtubeLinkit_.value(QStringLiteral("default")).toString();
    return oletus.isEmpty()
        ? QStringLiteral("https://www.youtube.com/results?search_query=AutoBook")
        : oletus;
}

void TervetuloaSivu::haeYoutubeLinkit()
{
    // Per-language YouTube links are configured in a private GCS JSON and served
    // by the public /updateinfo endpoint (same channel as the start-page
    // announcements) as a "youtube" object { lang: url, ... }. Editable without
    // rebuilding the client; on any failure the hint falls back to a search.
    //
    // This request also doubles as an early wake-up ping for the cloud
    // backend: this page is the first thing shown when no book is open, i.e.
    // right before the user logs in, and the backend Cloud Run service runs
    // with minScale=0 (scales to zero when idle). Firing this request here
    // -- well before the user finishes typing credentials and hits Kirjaudu
    // -- gives the container a head start on its cold start, so the actual
    // /auth/login call is more likely to hit an already-warm instance. Do
    // not remove this call without adding an explicit wake-up ping in its
    // place.
    if( !kp() || !kp()->networkManager() ) return;
    const QString base = kp()->pilvi() ? kp()->pilvi()->pilviLoginOsoite() : QString();
    if( base.isEmpty() ) return;
    QNetworkRequest pyynto{ QUrl(base + QStringLiteral("/updateinfo")) };
    QNetworkReply* reply = kp()->networkManager()->get(pyynto);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if( reply->error() == QNetworkReply::NoError ) {
            const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            const QJsonValue yt = doc.isObject() ? doc.object().value(QStringLiteral("youtube")) : QJsonValue();
            if( yt.isObject() ) {
                youtubeLinkit_ = yt.toObject().toVariantMap();
                if( youtubeHint_ )
                    paivitaKieli();   // refresh the hint with the fetched links
            }
        }
        reply->deleteLater();
    });
}

void TervetuloaSivu::rakenna()
{
    setStyleSheet(homeQss());

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    scroll_ = new QScrollArea(this);
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    root->addWidget(scroll_);

    auto* viewport = new QWidget();
    viewport->setObjectName(QStringLiteral("homeViewport"));
    scroll_->setWidget(viewport);

    auto* pageCenter = new QHBoxLayout(viewport);
    pageCenter->setContentsMargins(32, 32, 32, 36);
    pageCenter->setSpacing(0);
    pageCenter->addStretch();

    auto* content = new QWidget(viewport);
    content->setObjectName(QStringLiteral("contentContainer"));
    content->setMinimumWidth(640);
    content->setMaximumWidth(920);
    pageCenter->addWidget(content, 0);
    pageCenter->addStretch();

    auto* col = new QVBoxLayout(content);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(16);
    // Matching stretch below (after the footer) centers the whole block
    // vertically when the window is taller than the content; on a short
    // window both stretches collapse to 0 and it just scrolls as before.
    col->addStretch();

    // ---- Hero ----
    auto* hero = new QFrame(content);
    hero->setObjectName(QStringLiteral("heroCard"));
    hero->setAttribute(Qt::WA_StyledBackground, true);
    hero->setMinimumHeight(196);
    auto* heroLay = new QVBoxLayout(hero);
    heroLay->setContentsMargins(32, 30, 32, 32);
    heroLay->setSpacing(0);
    eyebrow_ = new QLabel(hero); eyebrow_->setObjectName("heroEyebrowLabel");
    title_ = new QLabel(hero); title_->setObjectName("heroTitleLabel");
    subtitle_ = new QLabel(hero); subtitle_->setObjectName("heroSubtitleLabel");
    heroDesc_ = new QLabel(hero); heroDesc_->setObjectName("heroDescriptionLabel");
    heroDesc_->setWordWrap(true);
    heroDesc_->setTextFormat(Qt::RichText);
    heroDesc_->setMaximumWidth(760);
    heroDesc_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    heroLay->addWidget(eyebrow_);
    heroLay->addSpacing(8);
    heroLay->addWidget(title_);
    heroLay->addSpacing(10);
    heroLay->addWidget(subtitle_);
    heroLay->addSpacing(18);
    heroLay->addWidget(heroDesc_);
    heroLay->addSpacing(20);
    // "New ledger"/"Help" buttons intentionally removed here -- they
    // duplicated the "新建账簿"/"备注" bar at the bottom of the page and the
    // "打开账簿" button in the cloud panel; one set of entry points is enough.
    youtubeHint_ = new QLabel(hero);
    youtubeHint_->setObjectName("heroDescriptionLabel");
    youtubeHint_->setTextFormat(Qt::RichText);
    youtubeHint_->setOpenExternalLinks(true);
    youtubeHint_->setWordWrap(true);
    heroLay->addWidget(youtubeHint_);
    col->addWidget(hero);

    // (Feature cards and the AI-notice card intentionally omitted per design.)

    // ---- Footer ----
    footer_ = new QLabel(content);
    footer_->setObjectName("homeFooterLabel");
    footer_->setAlignment(Qt::AlignHCenter);
    col->addWidget(footer_);

    // Kept as plain text links rather than a dedicated card -- the GPLv3
    // notice must stay reachable (opens the full text in
    // OpenSourceLisenssiDialogi) but isn't something worth competing with
    // the hero content for the user's attention on first launch.
    footerLinks_ = new QLabel(content);
    footerLinks_->setObjectName("homeFooterLinksLabel");
    footerLinks_->setAlignment(Qt::AlignHCenter);
    footerLinks_->setTextFormat(Qt::RichText);
    footerLinks_->setOpenExternalLinks(false);
    col->addSpacing(4);
    col->addWidget(footerLinks_);
    col->addStretch();

    // Connections
    connect(footerLinks_, &QLabel::linkActivated, this, [this](const QString&) {
        OpenSourceLisenssiDialogi dlg(this);
        dlg.exec();
    });
}

void TervetuloaSivu::paivitaKieli()
{
    const QString kieli = Kielet::instanssi() ? Kielet::instanssi()->uiKieli() : QStringLiteral("fi");
    const HomeTexts t = homeTexts(kieli);
    eyebrow_->setText(t.eyebrow);
    title_->setText(t.title);
    subtitle_->setText(t.subtitle);
    // Wrap wrapping paragraphs with a taller line-height for readability.
    const QString viva = QStringLiteral("<div style=\"line-height:175%\">%1</div>");
    heroDesc_->setText(viva.arg(t.heroDesc));
    youtubeHint_->setText(youtubeVihje(kieli, youtubeUrl()));
    footer_->setText(t.footer);
    footerLinks_->setText(QStringLiteral("<a href=\"license\">%1</a>").arg(t.licBtn));
    footerLinks_->setAccessibleName(t.licBtn);
}

void TervetuloaSivu::jarjestaKortit()
{
    if( !korttiGrid_ ) return;
    const int leveys = scroll_ ? scroll_->viewport()->width() : width();
    const bool yksi = leveys < 760;
    if( yksi == yksiSarake_ && korttiGrid_->count() == 3 ) return;
    yksiSarake_ = yksi;

    korttiGrid_->removeWidget(kortti1_);
    korttiGrid_->removeWidget(kortti2_);
    korttiGrid_->removeWidget(kortti3_);
    if( yksi ) {
        korttiGrid_->addWidget(kortti1_, 0, 0);
        korttiGrid_->addWidget(kortti2_, 1, 0);
        korttiGrid_->addWidget(kortti3_, 2, 0);
        korttiGrid_->setColumnStretch(1, 0);
        korttiGrid_->setColumnStretch(2, 0);
    } else {
        korttiGrid_->addWidget(kortti1_, 0, 0);
        korttiGrid_->addWidget(kortti2_, 0, 1);
        korttiGrid_->addWidget(kortti3_, 0, 2);
        korttiGrid_->setColumnStretch(0, 1);
        korttiGrid_->setColumnStretch(1, 1);
        korttiGrid_->setColumnStretch(2, 1);
    }
}

void TervetuloaSivu::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    jarjestaKortit();
}

void TervetuloaSivu::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    jarjestaKortit();
}
