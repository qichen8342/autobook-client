#include <algorithm>
#include "debugtrace.h"
#include "aloitusbrowser.h"


#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"
#include "pilvi/paivitysinfo.h"
#include "maaritys/tilikarttapaivitys.h"
#include "alv/alvilmoitustenmodel.h"
#include "sqlite/sqlitemodel.h"
#include "kieli/kielet.h"
#include "pilvi/pilvikysely.h"
#include <QUrlQuery>
#include "versio.h"
#include <QRegularExpression>
#include <QSettings>
#include "alv/alvkaudet.h"

namespace {

// Wraps welcome-page body HTML in the same document skeleton the resource files
// use, including the <INFO> placeholder (replaced with cloud tips) and the CSS.
QString tervetuloaKehys(const QString& body)
{
    return QStringLiteral(
        "<html><meta charset=\"utf-8\"><head>"
        "<link rel=\"stylesheet\" type=\"text/css\" href=\"qrc:/aloitus/aloitus.css\"></head><body>\n"
        "<INFO>\n") + body +
        QStringLiteral("\n<hr>\n<div class=linkki><a href=\"https://AutoBook.fi\">https://AutoBook.fi</a></div>\n"
        "</body></html>");
}

// Unified welcome page shown to every user (Pro and standard alike), embedded
// as C++ literals in all ten UI languages. Kept here rather than in the Qt
// resource files so the copy can be maintained without recompiling the
// font-heavy qrc (which OOMs the compiler on this low-memory machine). The
// <INFO> cloud-announcement placeholder and the CSS come from tervetuloaKehys().
QString tervetuloaBody(const QString& kieli)
{
    if( kieli.startsWith("sv") ) return tervetuloaKehys(QString::fromUtf8(R"HTML(
<h1>Välkommen att använda AutoBook-klientprogrammet!</h1>
<p>AutoBook-klienten är en lokal programvara som körs tillsammans med AutoBooks molnbaserade AI-ekonomisystem. Den har utvecklats genom att modifiera, utöka och anpassa Kitsas, det bokföringsprogram med öppen källkod som utvecklats av Arto Hyvättinen och Kitsas Oy.</p>
<p>Upphovsrätten till den ursprungliga programvaran och den ursprungliga koden tillhör dess ursprungliga upphovsmän. AutoBook Oy innehar enligt lag upphovsrätten till de nya funktioner, ändringar, systemintegration och annan egen kod som företaget självständigt har utvecklat.</p>
<p>AutoBooks moln-AI-system använder en databehandlingsarkitektur som är relativt oberoende av det enskilda klientprogrammet och kan känna igen, klassificera och behandla fakturor, kvitton, lönespecifikationer, kontoutdrag och annat ekonomiskt material. Utöver AutoBook-klienten kan användarna även, utifrån sina faktiska behov, importera eller använda de data som systemet genererar tillsammans med andra ekonomiprogram såsom Procountor, Talenom, Netvisor och Kitsas.</p>
<p>Systemet stöder ekonomiskt material på flera språk och i olika dataformat, men de exakta funktionerna, datakompatibiliteten och importresultaten beror på de gränssnitt, dataformat och versioner som respektive ekonomiprogram tillhandahåller.</p>
<p>Denna programvara ges ut under <a href="ohje:/lisenssi">GNU General Public License Version 3</a> (GPLv3). Du får köra, kopiera, modifiera och vidaredistribuera denna programvara enligt villkoren i GPLv3.</p>
<p>När du kopierar, modifierar eller vidaredistribuerar denna programvara eller dess modifierade versioner ska du behålla relevanta upphovsrätts- och licensmeddelanden, tillhandahålla motsvarande källkod eller ett effektivt sätt för mottagarna att få tillgång till den enligt GPLv3, samt tydligt ange de ändringar du gjort i programvaran.</p>
<p>Den fullständiga källkoden för denna version finns på <a href="https://github.com/qichen8342/autobook-client">https://github.com/qichen8342/autobook-client</a>.</p>
<p>En modifierad version ska också tydligt ange att den inte är officiellt utgiven av Kitsas Oy och att Kitsas Oy inte tillhandahåller support eller tar något ansvar för den modifierade versionen. Kitsas Oy:s namn eller kännetecken får inte utan tillstånd användas på ett sätt som kan vilseleda användarna att tro att den modifierade versionen är utgiven, godkänd eller stödd av Kitsas Oy.</p>
<p>För fullständiga rättigheter och skyldigheter gällande användning, kopiering, modifiering och vidaredistribution av denna programvara, se den GNU General Public License Version 3-text som medföljer programvaran.</p>)HTML"));

    if( kieli.startsWith("uk") ) return tervetuloaKehys(QString::fromUtf8(R"HTML(
<h1>Ласкаво просимо до клієнтського програмного забезпечення AutoBook!</h1>
<p>Клієнт AutoBook — це локальне програмне забезпечення, яке працює разом із хмарною фінансовою системою штучного інтелекту AutoBook. Він був розроблений шляхом модифікації, розширення та налаштування Kitsas, бухгалтерського програмного забезпечення з відкритим кодом, створеного Arto Hyvättinen і Kitsas Oy.</p>
<p>Авторські права на оригінальне програмне забезпечення та оригінальний код належать їх оригінальним авторам. AutoBook Oy зберігає авторські права, як це передбачено законом, на нові функції, модифікації, системну інтеграцію та інший оригінальний код, який вона самостійно розробила.</p>
<p>Хмарна система штучного інтелекту AutoBook використовує архітектуру обробки даних, яка є відносно незалежною від будь-якого конкретного клієнтського програмного забезпечення, і може розпізнавати, класифікувати та обробляти рахунки-фактури, квитанції, платіжні відомості, банківські виписки та інші фінансові матеріали. Окрім клієнта AutoBook, користувачі також можуть, відповідно до своїх фактичних бізнес-потреб, імпортувати або використовувати дані, створені системою, разом з іншим фінансовим програмним забезпеченням, таким як Procountor, Talenom, Netvisor і Kitsas.</p>
<p>Система підтримує фінансові матеріали кількома мовами та в різних форматах даних, але точна функціональність, сумісність даних і результати імпорту залежать від інтерфейсів, форматів даних і версій, наданих відповідним фінансовим програмним забезпеченням.</p>
<p>Це програмне забезпечення випущено згідно загальнодоступної ліцензії <a href="ohje:/lisenssi">GNU версії 3</a> (GPLv3). Ви можете запускати, копіювати, змінювати та поширювати це програмне забезпечення згідно з умовами GPLv3.</p>
<p>Копіюючи, модифікуючи чи розповсюджуючи це програмне забезпечення або його модифіковані версії, ви повинні зберегти відповідні повідомлення про авторські права та ліцензії, надати відповідний вихідний код або ефективний спосіб для одержувачів отримати його, як того вимагає GPLv3, і чітко вказати зміни, які ви внесли до програмного забезпечення.</p>
<p>Повний вихідний код цієї версії доступний за адресою <a href="https://github.com/qichen8342/autobook-client">https://github.com/qichen8342/autobook-client</a>.</p>
Модифікована версія <p>A також має чітко вказувати, що вона не була офіційно випущена компанією Kitsas Oy і що Kitsas Oy не надає підтримки та не несе відповідальності за таку модифіковану версію. Ім’я або знаки Kitsas Oy не можна використовувати без дозволу в будь-який спосіб, який може ввести користувачів в оману, змусивши повірити, що модифікована версія випущена, схвалена або підтримується Kitsas Oy.</p>
<p>Щоб отримати всі права та обов’язки щодо використання, копіювання, модифікації та розповсюдження цього програмного забезпечення, будь ласка, зверніться до тексту GNU General Public License Version 3, який надається разом із цим програмним забезпеченням.</p>)HTML"));

    if( kieli.startsWith("en") ) return tervetuloaKehys(QString::fromUtf8(R"HTML(
<h1>Welcome to the AutoBook client software!</h1>
<p>The AutoBook client is local software that runs together with the AutoBook cloud-based AI financial system. It has been developed by modifying, extending and customising Kitsas, the open-source accounting software created by Arto Hyvättinen and Kitsas Oy.</p>
<p>The copyright of the original software and original code belongs to its original authors. AutoBook Oy holds the copyright, as provided by law, to the new features, modifications, system integration and other original code it has independently developed.</p>
<p>The AutoBook cloud AI system uses a data-processing architecture that is relatively independent of any particular client software, and can recognise, classify and process invoices, receipts, payslips, bank statements and other financial material. In addition to the AutoBook client, users may also, according to their actual business needs, import or use the data produced by the system together with other financial software such as Procountor, Talenom, Netvisor and Kitsas.</p>
<p>The system supports financial material in multiple languages and various data formats, but the exact functionality, data compatibility and import results depend on the interfaces, data formats and versions provided by the financial software in question.</p>
<p>This software is released under the <a href="ohje:/lisenssi">GNU General Public License Version 3</a> (GPLv3). You may run, copy, modify and redistribute this software under the terms of the GPLv3.</p>
<p>When copying, modifying or redistributing this software or its modified versions, you must retain the relevant copyright and license notices, provide the corresponding source code or an effective way for recipients to obtain it as required by the GPLv3, and clearly indicate the modifications you have made to the software.</p>
<p>The complete source code of this version is available at <a href="https://github.com/qichen8342/autobook-client">https://github.com/qichen8342/autobook-client</a>.</p>
<p>A modified version must also clearly state that it is not officially released by Kitsas Oy, and that Kitsas Oy provides no support and assumes no liability for that modified version. The name or marks of Kitsas Oy may not be used without authorisation in any way that could mislead users into believing that the modified version is released, endorsed or supported by Kitsas Oy.</p>
<p>For the complete rights and obligations regarding the use, copying, modification and redistribution of this software, please refer to the GNU General Public License Version 3 text provided together with this software.</p>)HTML"));

    if( kieli.startsWith("zh") ) return tervetuloaKehys(QString::fromUtf8(R"HTML(
<h1>欢迎使用 AutoBook 客户端软件！</h1>
<p>AutoBook 客户端是用于配合 AutoBook 云端 AI 财务系统运行的本地客户端软件。本软件基于 Arto Hyvättinen 与 Kitsas Oy 开发的开源会计软件 Kitsas 进行修改、扩展和定制开发。</p>
<p>原始软件及原始代码的著作权归其原著作权人所有；AutoBook Oy 对其独立开发的新增功能、修改内容、系统集成及其他原创代码依法享有著作权。</p>
<p>AutoBook 云端 AI 系统采用相对独立于具体客户端软件的底层数据处理架构，可对发票、收据、工资单、银行流水及其他财务资料进行识别、分类和处理。除 AutoBook 客户端外，用户也可以根据实际业务需求，将系统生成的数据导入或配合 Procountor、Talenom、Netvisor、Kitsas 等其他财务软件使用。</p>
<p>系统支持多语言财务资料及多种数据格式，但具体功能、数据兼容性和导入效果取决于相关财务软件所提供的接口、数据格式及版本。</p>
<p>本软件依据 <a href="ohje:/lisenssi">GNU General Public License Version 3</a>（GPLv3）发布。您可以按照 GPLv3 的条款运行、复制、修改和再分发本软件。</p>
<p>在复制、修改或再分发本软件及其修改版本时，您应当保留相关著作权声明和许可证声明，提供相应的源代码，或者按照 GPLv3 的要求向接收者提供取得相应源代码的有效方式，并明确标示您对软件所作的修改。</p>
<p>本版本的完整源代码可在此获取：<a href="https://github.com/qichen8342/autobook-client">https://github.com/qichen8342/autobook-client</a></p>
<p>修改版本还应明确说明其并非由 Kitsas Oy 官方发布，且 Kitsas Oy 不对该修改版本提供支持或承担责任。未经授权，不得以可能使用户误认为修改版本由 Kitsas Oy 发布、认可或支持的方式使用 Kitsas Oy 的名称或标识。</p>
<p>有关本软件使用、复制、修改和再分发的完整权利与义务，请参阅随本软件一同提供的 GNU General Public License Version 3 许可证文本。</p>)HTML"));

    if( kieli.startsWith("ru") ) return tervetuloaKehys(QString::fromUtf8(R"HTML(
<h1>Добро пожаловать в клиентское программное обеспечение AutoBook!</h1>
<p>Клиент AutoBook — это локальное программное обеспечение, работающее совместно с облачной ИИ-системой финансового учёта AutoBook. Оно разработано путём изменения, расширения и адаптации Kitsas — бухгалтерского программного обеспечения с открытым исходным кодом, созданного Arto Hyvättinen и Kitsas Oy.</p>
<p>Авторские права на исходное программное обеспечение и исходный код принадлежат их первоначальным авторам. Компания AutoBook Oy обладает предусмотренными законом авторскими правами на самостоятельно разработанные ею новые функции, изменения, системную интеграцию и иной оригинальный код.</p>
<p>Облачная ИИ-система AutoBook использует архитектуру обработки данных, относительно независимую от конкретного клиентского программного обеспечения, и способна распознавать, классифицировать и обрабатывать счета, чеки, расчётные листки, банковские выписки и другие финансовые материалы. Помимо клиента AutoBook, пользователи также могут, исходя из своих реальных потребностей, импортировать или использовать создаваемые системой данные вместе с другим финансовым программным обеспечением, таким как Procountor, Talenom, Netvisor и Kitsas.</p>
<p>Система поддерживает финансовые материалы на нескольких языках и в различных форматах данных, однако конкретные функции, совместимость данных и результаты импорта зависят от интерфейсов, форматов данных и версий, предоставляемых соответствующим финансовым программным обеспечением.</p>
<p>Данное программное обеспечение распространяется на условиях <a href="ohje:/lisenssi">GNU General Public License Version 3</a> (GPLv3). Вы можете запускать, копировать, изменять и распространять это программное обеспечение в соответствии с условиями GPLv3.</p>
<p>При копировании, изменении или распространении данного программного обеспечения или его изменённых версий вы обязаны сохранять соответствующие уведомления об авторских правах и лицензии, предоставлять соответствующий исходный код или, как того требует GPLv3, действенный способ его получения для получателей, а также чётко указывать внесённые вами изменения.</p>
<p>Полный исходный код этой версии доступен по адресу <a href="https://github.com/qichen8342/autobook-client">https://github.com/qichen8342/autobook-client</a>.</p>
<p>Изменённая версия должна также чётко указывать, что она не является официально выпущенной компанией Kitsas Oy и что Kitsas Oy не предоставляет поддержку и не несёт ответственности за такую изменённую версию. Название или знаки Kitsas Oy не могут без разрешения использоваться таким образом, который может ввести пользователей в заблуждение относительно того, что изменённая версия выпущена, одобрена или поддерживается Kitsas Oy.</p>
<p>Полные права и обязанности, касающиеся использования, копирования, изменения и распространения данного программного обеспечения, изложены в тексте лицензии GNU General Public License Version 3, поставляемом вместе с программным обеспечением.</p>)HTML"));

    if( kieli.startsWith("et") ) return tervetuloaKehys(QString::fromUtf8(R"HTML(
<h1>Tere tulemast kasutama AutoBooki klienttarkvara!</h1>
<p>AutoBooki klient on kohalik tarkvara, mis töötab koos AutoBooki pilvepõhise tehisintellektil põhineva finantssüsteemiga. See on välja töötatud, muutes, laiendades ja kohandades Kitsast — Arto Hyvättineni ja Kitsas Oy loodud avatud lähtekoodiga raamatupidamistarkvara.</p>
<p>Algse tarkvara ja algse koodi autoriõigus kuulub selle algsetele autoritele. AutoBook Oy-l on seaduse kohaselt autoriõigus tema iseseisvalt välja töötatud uutele funktsioonidele, muudatustele, süsteemiintegratsioonile ja muule algupärasele koodile.</p>
<p>AutoBooki pilve-tehisintellekti süsteem kasutab andmetöötlusarhitektuuri, mis on konkreetsest klienttarkvarast suhteliselt sõltumatu, ning suudab tuvastada, liigitada ja töödelda arveid, tšekke, palgalehti, pangaväljavõtteid ja muid finantsmaterjale. Lisaks AutoBooki kliendile võivad kasutajad vastavalt oma tegelikele vajadustele importida süsteemi loodud andmeid või kasutada neid koos muu finantstarkvaraga, näiteks Procountor, Talenom, Netvisor ja Kitsas.</p>
<p>Süsteem toetab mitmekeelset finantsmaterjali ja mitmesuguseid andmevorminguid, kuid täpsed funktsioonid, andmete ühilduvus ja importimise tulemused sõltuvad vastava finantstarkvara pakutavatest liidestest, andmevormingutest ja versioonidest.</p>
<p>See tarkvara avaldatakse <a href="ohje:/lisenssi">GNU General Public License Version 3</a> (GPLv3) litsentsi alusel. Sa võid seda tarkvara käitada, kopeerida, muuta ja edasi levitada GPLv3 tingimuste kohaselt.</p>
<p>Selle tarkvara või selle muudetud versioonide kopeerimisel, muutmisel või edasilevitamisel pead säilitama asjakohased autoriõiguse- ja litsentsiteated, esitama vastava lähtekoodi või GPLv3 nõutud tõhusa viisi selle saamiseks vastuvõtjatele ning selgelt märkima tarkvarasse tehtud muudatused.</p>
<p>Selle versiooni täielik lähtekood on saadaval aadressil <a href="https://github.com/qichen8342/autobook-client">https://github.com/qichen8342/autobook-client</a>.</p>
<p>Muudetud versioon peab ka selgelt märkima, et see ei ole Kitsas Oy ametlikult avaldatud ning et Kitsas Oy ei paku sellele muudetud versioonile tuge ega võta selle eest vastutust. Kitsas Oy nime või tunnuseid ei tohi ilma loata kasutada viisil, mis võib panna kasutajaid uskuma, et muudetud versiooni on avaldanud, heaks kiitnud või seda toetab Kitsas Oy.</p>
<p>Selle tarkvara kasutamise, kopeerimise, muutmise ja edasilevitamise täielikud õigused ja kohustused on esitatud tarkvaraga kaasas olevas GNU General Public License Version 3 litsentsitekstis.</p>)HTML"));

    if( kieli.startsWith("tr") ) return tervetuloaKehys(QString::fromUtf8(R"HTML(
<h1>AutoBook istemci yazılımını kullanmaya hoş geldiniz!</h1>
<p>AutoBook istemcisi, AutoBook bulut tabanlı yapay zekâ finans sistemiyle birlikte çalışan yerel bir yazılımdır. Arto Hyvättinen ve Kitsas Oy tarafından geliştirilen açık kaynaklı muhasebe yazılımı Kitsas'ın değiştirilmesi, genişletilmesi ve özelleştirilmesiyle geliştirilmiştir.</p>
<p>Özgün yazılımın ve özgün kodun telif hakkı, özgün hak sahiplerine aittir. AutoBook Oy, bağımsız olarak geliştirdiği yeni özellikler, değişiklikler, sistem entegrasyonu ve diğer özgün kod üzerinde yasa gereği telif hakkına sahiptir.</p>
<p>AutoBook bulut yapay zekâ sistemi, belirli bir istemci yazılımından göreceli olarak bağımsız bir veri işleme mimarisi kullanır ve faturaları, fişleri, maaş bordrolarını, banka hesap özetlerini ve diğer mali belgeleri tanıyabilir, sınıflandırabilir ve işleyebilir. AutoBook istemcisinin yanı sıra kullanıcılar, gerçek iş ihtiyaçlarına göre sistemin ürettiği verileri Procountor, Talenom, Netvisor ve Kitsas gibi diğer finans yazılımlarına aktarabilir veya bunlarla birlikte kullanabilir.</p>
<p>Sistem, çok dilli mali belgeleri ve çeşitli veri biçimlerini destekler; ancak kesin işlevler, veri uyumluluğu ve içe aktarma sonuçları, ilgili finans yazılımının sağladığı arayüzlere, veri biçimlerine ve sürümlere bağlıdır.</p>
<p>Bu yazılım, <a href="ohje:/lisenssi">GNU General Public License Version 3</a> (GPLv3) kapsamında yayımlanmıştır. Bu yazılımı GPLv3 koşulları uyarınca çalıştırabilir, kopyalayabilir, değiştirebilir ve yeniden dağıtabilirsiniz.</p>
<p>Bu yazılımı veya değiştirilmiş sürümlerini kopyalarken, değiştirirken veya yeniden dağıtırken ilgili telif hakkı ve lisans bildirimlerini korumalı, ilgili kaynak kodunu veya GPLv3'ün gerektirdiği şekilde alıcıların bu koda erişmesi için etkili bir yol sağlamalı ve yazılımda yaptığınız değişiklikleri açıkça belirtmelisiniz.</p>
<p>Bu sürümün eksiksiz kaynak kodu şu adreste mevcuttur: <a href="https://github.com/qichen8342/autobook-client">https://github.com/qichen8342/autobook-client</a></p>
<p>Değiştirilmiş bir sürüm ayrıca Kitsas Oy tarafından resmî olarak yayımlanmadığını ve Kitsas Oy'un bu değiştirilmiş sürüm için destek sağlamadığını ve sorumluluk üstlenmediğini açıkça belirtmelidir. Kitsas Oy'un adı veya işaretleri, kullanıcıların değiştirilmiş sürümün Kitsas Oy tarafından yayımlandığı, onaylandığı veya desteklendiği yönünde yanılmasına yol açabilecek şekilde izinsiz kullanılamaz.</p>
<p>Bu yazılımın kullanımı, kopyalanması, değiştirilmesi ve yeniden dağıtımına ilişkin tüm hak ve yükümlülükler için lütfen yazılımla birlikte sağlanan GNU General Public License Version 3 metnine bakın.</p>)HTML"));

    if( kieli.startsWith("fa") ) return tervetuloaKehys(QString::fromUtf8(R"HTML(
<h1>به نرم‌افزار کلاینت AutoBook خوش آمدید!</h1>
<p>کلاینت AutoBook نرم‌افزاری محلی است که همراه با سامانه مالی هوش مصنوعی ابری AutoBook اجرا می‌شود. این نرم‌افزار با اصلاح، گسترش و سفارشی‌سازی Kitsas، نرم‌افزار حسابداری متن‌باز ساخته‌شده توسط Arto Hyvättinen و شرکت Kitsas Oy، توسعه یافته است.</p>
<p>حق نشر نرم‌افزار و کد اصلی متعلق به پدیدآورندگان اصلی آن است. شرکت AutoBook Oy طبق قانون دارای حق نشر ویژگی‌های جدید، تغییرات، یکپارچه‌سازی سیستم و سایر کدهای اصیلی است که به‌طور مستقل توسعه داده است.</p>
<p>سامانه هوش مصنوعی ابری AutoBook از معماری پردازش داده‌ای نسبتاً مستقل از هر کلاینت خاصی استفاده می‌کند و می‌تواند فاکتورها، رسیدها، فیش‌های حقوقی، صورتحساب‌های بانکی و سایر مدارک مالی را شناسایی، طبقه‌بندی و پردازش کند. علاوه بر کلاینت AutoBook، کاربران می‌توانند بر اساس نیازهای واقعی کسب‌وکار خود، داده‌های تولیدشده توسط سامانه را به نرم‌افزارهای مالی دیگری مانند Procountor، Talenom، Netvisor و Kitsas وارد کرده یا همراه با آن‌ها استفاده کنند.</p>
<p>این سامانه از مدارک مالی چندزبانه و قالب‌های داده مختلف پشتیبانی می‌کند، اما عملکرد دقیق، سازگاری داده و نتایج درون‌ریزی به رابط‌ها، قالب‌های داده و نسخه‌های ارائه‌شده توسط نرم‌افزار مالی مربوطه بستگی دارد.</p>
<p>این نرم‌افزار تحت <a href="ohje:/lisenssi">مجوز عمومی همگانی گنو نسخه ۳</a> (GPLv3) منتشر می‌شود. شما می‌توانید این نرم‌افزار را طبق شرایط GPLv3 اجرا، کپی، اصلاح و بازتوزیع کنید.</p>
<p>هنگام کپی، اصلاح یا بازتوزیع این نرم‌افزار یا نسخه‌های اصلاح‌شده آن، باید اعلامیه‌های حق نشر و مجوز مربوطه را حفظ کنید، کد منبع مربوطه یا روشی مؤثر برای دریافت‌کنندگان جهت دسترسی به آن مطابق با GPLv3 فراهم کنید و تغییراتی را که در نرم‌افزار ایجاد کرده‌اید به‌روشنی مشخص کنید.</p>
<p>کد منبع کامل این نسخه در این نشانی در دسترس است: <a href="https://github.com/qichen8342/autobook-client">https://github.com/qichen8342/autobook-client</a></p>
<p>نسخه اصلاح‌شده همچنین باید به‌روشنی بیان کند که به‌طور رسمی توسط Kitsas Oy منتشر نشده و Kitsas Oy پشتیبانی یا مسئولیتی در قبال آن نسخه اصلاح‌شده ندارد. نام یا نشان‌های Kitsas Oy نباید بدون اجازه به شیوه‌ای استفاده شود که کاربران را گمراه کند و تصور کنند نسخه اصلاح‌شده توسط Kitsas Oy منتشر، تأیید یا پشتیبانی می‌شود.</p>
<p>برای حقوق و تعهدات کامل مربوط به استفاده، کپی، اصلاح و بازتوزیع این نرم‌افزار، لطفاً به متن مجوز عمومی همگانی گنو نسخه ۳ که همراه این نرم‌افزار ارائه شده مراجعه کنید.</p>)HTML"));

    if( kieli.startsWith("es") ) return tervetuloaKehys(QString::fromUtf8(R"HTML(
<h1>¡Bienvenido al software cliente de AutoBook!</h1>
<p>El cliente de AutoBook es un software local que se ejecuta junto con el sistema financiero con IA en la nube de AutoBook. Se ha desarrollado modificando, ampliando y personalizando Kitsas, el software de contabilidad de código abierto creado por Arto Hyvättinen y Kitsas Oy.</p>
<p>El copyright del software y del código originales pertenece a sus autores originales. AutoBook Oy posee, conforme a la ley, el copyright de las nuevas funciones, las modificaciones, la integración con el sistema y el demás código original que ha desarrollado de forma independiente.</p>
<p>El sistema de IA en la nube de AutoBook utiliza una arquitectura de procesamiento de datos relativamente independiente de cualquier software cliente concreto, y puede reconocer, clasificar y procesar facturas, recibos, nóminas, extractos bancarios y otro material financiero. Además del cliente de AutoBook, los usuarios también pueden, según sus necesidades reales, importar o utilizar los datos generados por el sistema junto con otro software financiero, como Procountor, Talenom, Netvisor y Kitsas.</p>
<p>El sistema admite material financiero en varios idiomas y en distintos formatos de datos, pero la funcionalidad exacta, la compatibilidad de los datos y los resultados de la importación dependen de las interfaces, los formatos de datos y las versiones que proporcione el software financiero en cuestión.</p>
<p>Este software se publica bajo la <a href="ohje:/lisenssi">GNU General Public License Version 3</a> (GPLv3). Puedes ejecutar, copiar, modificar y redistribuir este software según los términos de la GPLv3.</p>
<p>Al copiar, modificar o redistribuir este software o sus versiones modificadas, debes conservar los avisos de copyright y de licencia correspondientes, proporcionar el código fuente correspondiente o un medio eficaz para que los destinatarios lo obtengan conforme exige la GPLv3, e indicar claramente las modificaciones que hayas realizado en el software.</p>
<p>El código fuente completo de esta versión está disponible en <a href="https://github.com/qichen8342/autobook-client">https://github.com/qichen8342/autobook-client</a>.</p>
<p>Una versión modificada también debe indicar claramente que no ha sido publicada oficialmente por Kitsas Oy y que Kitsas Oy no ofrece soporte ni asume responsabilidad alguna por dicha versión modificada. El nombre o las marcas de Kitsas Oy no pueden usarse sin autorización de ninguna forma que pueda inducir a los usuarios a creer que la versión modificada está publicada, respaldada o soportada por Kitsas Oy.</p>
<p>Para conocer los derechos y obligaciones completos sobre el uso, la copia, la modificación y la redistribución de este software, consulta el texto de la GNU General Public License Version 3 que se proporciona junto con el software.</p>)HTML"));

    if( kieli.startsWith("vi") ) return tervetuloaKehys(QString::fromUtf8(R"HTML(
<h1>Chào mừng đến với phần mềm máy khách AutoBook!</h1>
<p>Máy khách AutoBook là phần mềm cục bộ hoạt động cùng hệ thống tài chính thông minh trên đám mây của AutoBook. Phần mềm được phát triển bằng cách cải tiến, mở rộng và tùy chỉnh Kitsas, phần mềm kế toán mã nguồn mở do Arto Hyvättinen và Kitsas Oy phát triển.</p>
<p>Bản quyền đối với phần mềm và mã nguồn gốc thuộc về các tác giả ban đầu. AutoBook Oy nắm giữ bản quyền theo luật định đối với các tính năng mới, sửa đổi, tích hợp và mã nguồn khác do mình tự phát triển.</p>
<p>Hệ thống AI trên đám mây của AutoBook dùng kiến trúc xử lý dữ liệu tương đối độc lập với bất kỳ phần mềm máy khách cụ thể nào, và có thể nhận dạng, phân loại và xử lý hóa đơn, biên lai, phiếu lương, sao kê ngân hàng cùng các chứng từ tài chính khác. Ngoài máy khách AutoBook, người dùng còn có thể nhập hoặc sử dụng dữ liệu do hệ thống tạo ra cùng các phần mềm tài chính khác như Procountor, Talenom, Netvisor và Kitsas, tùy theo nhu cầu kinh doanh thực tế.</p>
<p>Hệ thống hỗ trợ chứng từ tài chính đa ngôn ngữ và nhiều định dạng dữ liệu, nhưng chức năng cụ thể, khả năng tương thích dữ liệu và kết quả nhập phụ thuộc vào giao diện, định dạng dữ liệu và phiên bản mà từng phần mềm tài chính cung cấp.</p>
<p>Phần mềm này được phát hành theo <a href="ohje:/lisenssi">Giấy phép Công cộng GNU phiên bản 3</a> (GPLv3). Bạn có thể sử dụng, sao chép, sửa đổi và phân phối lại phần mềm theo các điều kiện của GPLv3.</p>
<p>Khi sao chép, sửa đổi hoặc phân phối lại phần mềm này hay phiên bản đã sửa đổi, bạn phải giữ nguyên các thông báo bản quyền và giấy phép liên quan, cung cấp mã nguồn tương ứng hoặc cách thức hiệu quả để người nhận có được mã nguồn theo yêu cầu của GPLv3, và ghi rõ những thay đổi bạn đã thực hiện.</p>
<p>Mã nguồn đầy đủ của phiên bản này có tại <a href="https://github.com/qichen8342/autobook-client">https://github.com/qichen8342/autobook-client</a>.</p>
<p>Phiên bản đã sửa đổi cũng phải ghi rõ rằng phiên bản đó không do Kitsas Oy chính thức phát hành, và Kitsas Oy không hỗ trợ hay chịu trách nhiệm đối với phiên bản đó. Không được sử dụng tên hoặc nhãn hiệu của Kitsas Oy khi chưa được phép theo cách có thể khiến người dùng hiểu nhầm rằng phiên bản đã sửa đổi được Kitsas Oy phát hành, chứng nhận hoặc hỗ trợ.</p>
<p>Về toàn bộ quyền và nghĩa vụ liên quan đến việc sử dụng, sao chép, sửa đổi và phân phối lại phần mềm này, vui lòng xem toàn văn Giấy phép Công cộng GNU phiên bản 3 đi kèm phần mềm.</p>)HTML"));    if( kieli.startsWith("th") ) return tervetuloaKehys(QString::fromUtf8(R"HTML(
<h1>ยินดีต้อนรับสู่ซอฟต์แวร์ไคลเอนต์ AutoBook!</h1>
<p>ไคลเอนต์ AutoBook เป็นซอฟต์แวร์ในเครื่องที่ทำงานร่วมกับระบบการเงินอัจฉริยะบนคลาวด์ของ AutoBook ซอฟต์แวร์นี้พัฒนาโดยการปรับปรุง ขยาย และปรับแต่ง Kitsas ซึ่งเป็นซอฟต์แวร์บัญชีโอเพนซอร์สที่พัฒนาโดย Arto Hyvättinen และ Kitsas Oy</p>
<p>ลิขสิทธิ์ของซอฟต์แวร์และโค้ดต้นฉบับเป็นของผู้สร้างสรรค์ดั้งเดิม AutoBook Oy ถือลิขสิทธิ์ตามกฎหมายในฟีเจอร์ใหม่ การแก้ไข การผสานระบบ และโค้ดต้นฉบับอื่น ๆ ที่พัฒนาขึ้นเอง</p>
<p>ระบบ AI บนคลาวด์ของ AutoBook ใช้สถาปัตยกรรมการประมวลผลข้อมูลที่ค่อนข้างเป็นอิสระจากซอฟต์แวร์ไคลเอนต์ตัวใดตัวหนึ่ง และสามารถจดจำ จัดหมวดหมู่ และประมวลผลใบแจ้งหนี้ ใบเสร็จ สลิปเงินเดือน รายการเดินบัญชี และเอกสารทางการเงินอื่น ๆ ได้ นอกจากไคลเอนต์ AutoBook แล้ว ผู้ใช้ยังสามารถนำเข้าหรือใช้ข้อมูลที่ระบบสร้างขึ้นร่วมกับซอฟต์แวร์การเงินอื่น เช่น Procountor, Talenom, Netvisor และ Kitsas ได้ตามความต้องการทางธุรกิจจริง</p>
<p>ระบบรองรับเอกสารทางการเงินหลายภาษาและรูปแบบข้อมูลที่หลากหลาย แต่ฟังก์ชันที่แน่นอน ความเข้ากันได้ของข้อมูล และผลลัพธ์การนำเข้าขึ้นอยู่กับอินเทอร์เฟซ รูปแบบข้อมูล และเวอร์ชันที่ซอฟต์แวร์การเงินนั้น ๆ มีให้</p>
<p>ซอฟต์แวร์นี้เผยแพร่ภายใต้ <a href="ohje:/lisenssi">GNU General Public License Version 3</a> (GPLv3) คุณสามารถใช้งาน คัดลอก แก้ไข และเผยแพร่ซอฟต์แวร์นี้ต่อได้ตามเงื่อนไขของ GPLv3</p>
<p>เมื่อคัดลอก แก้ไข หรือเผยแพร่ซอฟต์แวร์นี้หรือฉบับที่แก้ไขแล้วต่อ คุณต้องคงประกาศลิขสิทธิ์และสัญญาอนุญาตที่เกี่ยวข้องไว้ จัดหาโค้ดต้นฉบับที่สอดคล้องกันหรือวิธีที่มีประสิทธิผลให้ผู้รับได้รับโค้ดดังกล่าวตามที่ GPLv3 กำหนด และระบุการเปลี่ยนแปลงที่คุณทำในซอฟต์แวร์อย่างชัดเจน</p>
<p>ซอร์สโค้ดฉบับสมบูรณ์ของเวอร์ชันนี้ดาวน์โหลดได้ที่ <a href="https://github.com/qichen8342/autobook-client">https://github.com/qichen8342/autobook-client</a></p>
<p>ฉบับที่แก้ไขแล้วต้องระบุอย่างชัดเจนด้วยว่าไม่ได้เผยแพร่อย่างเป็นทางการโดย Kitsas Oy และ Kitsas Oy ไม่ได้ให้การสนับสนุนหรือรับผิดชอบต่อฉบับที่แก้ไขนั้น ห้ามใช้ชื่อหรือเครื่องหมายของ Kitsas Oy โดยไม่ได้รับอนุญาตในลักษณะที่อาจทำให้ผู้ใช้เข้าใจผิดว่าฉบับที่แก้ไขนั้นเผยแพร่ รับรอง หรือได้รับการสนับสนุนจาก Kitsas Oy</p>
<p>สำหรับสิทธิและหน้าที่ทั้งหมดเกี่ยวกับการใช้ คัดลอก แก้ไข และเผยแพร่ซอฟต์แวร์นี้ต่อ โปรดดูข้อความ GNU General Public License Version 3 ฉบับเต็มที่มาพร้อมกับซอฟต์แวร์นี้</p>)HTML"));

    return tervetuloaKehys(QString::fromUtf8(R"HTML(
<h1>Tervetuloa käyttämään AutoBook-asiakasohjelmaa!</h1>
<p>AutoBook-asiakasohjelma on paikallinen ohjelmisto, joka toimii yhdessä AutoBookin pilvipohjaisen tekoälytaloushallintojärjestelmän kanssa. Se on kehitetty muokkaamalla, laajentamalla ja räätälöimällä Kitsasta, Arto Hyvättisen ja Kitsas Oy:n kehittämää avoimen lähdekoodin kirjanpito-ohjelmistoa.</p>
<p>Alkuperäisen ohjelmiston ja alkuperäisen koodin tekijänoikeudet kuuluvat niiden alkuperäisille tekijöille. AutoBook Oy:llä on lain mukainen tekijänoikeus itse kehittämiinsä uusiin ominaisuuksiin, muutoksiin, järjestelmäintegraatioon ja muuhun omaan koodiinsa.</p>
<p>AutoBookin pilvitekoälyjärjestelmä käyttää tietojenkäsittelyarkkitehtuuria, joka on suhteellisen riippumaton yksittäisestä asiakasohjelmasta, ja se voi tunnistaa, luokitella ja käsitellä laskuja, kuitteja, palkkalaskelmia, tiliotteita ja muuta taloudellista aineistoa. AutoBook-asiakasohjelman lisäksi käyttäjät voivat myös tarpeidensa mukaan tuoda järjestelmän tuottamaa tietoa tai käyttää sitä muiden taloushallinto-ohjelmistojen, kuten Procountorin, Talenomin, Netvisorin ja Kitsaan, kanssa.</p>
<p>Järjestelmä tukee monikielistä taloudellista aineistoa ja useita tietomuotoja, mutta tarkat toiminnot, tietojen yhteensopivuus ja tuonnin tulokset riippuvat kyseisen taloushallinto-ohjelmiston tarjoamista rajapinnoista, tietomuodoista ja versioista.</p>
<p>Tämä ohjelmisto julkaistaan <a href="ohje:/lisenssi">GNU General Public License Version 3</a> -lisenssin (GPLv3) ehdoin. Voit käyttää, kopioida, muokata ja levittää tätä ohjelmistoa GPLv3:n ehtojen mukaisesti.</p>
<p>Kopioidessasi, muokatessasi tai levittäessäsi tätä ohjelmistoa tai sen muokattuja versioita sinun tulee säilyttää asiaankuuluvat tekijänoikeus- ja lisenssimerkinnät, toimittaa vastaava lähdekoodi tai GPLv3:n edellyttämä tehokas tapa sen hankkimiseksi vastaanottajille sekä merkitä selkeästi ohjelmistoon tekemäsi muutokset.</p>
<p>Tämän version täydellinen lähdekoodi on saatavilla osoitteessa <a href="https://github.com/qichen8342/autobook-client">https://github.com/qichen8342/autobook-client</a>.</p>
<p>Muokatun version on myös selkeästi ilmoitettava, ettei sitä ole virallisesti julkaissut Kitsas Oy ja ettei Kitsas Oy tarjoa tukea eikä ota vastuuta kyseisestä muokatusta versiosta. Kitsas Oy:n nimeä tai tunnuksia ei saa ilman lupaa käyttää tavalla, joka voisi johtaa käyttäjät uskomaan, että muokatun version on julkaissut, hyväksynyt tai sitä tukee Kitsas Oy.</p>
<p>Tämän ohjelmiston käyttöä, kopiointia, muokkaamista ja levittämistä koskevat täydelliset oikeudet ja velvollisuudet on esitetty ohjelmiston mukana toimitetussa GNU General Public License Version 3 -lisenssitekstissä.</p>)HTML"));
}

}

AloitusBrowser::AloitusBrowser(QWidget* parent) :
    QTextBrowser(parent)
{
    setOpenLinks(false);
    // Keep the home page a stable width: wrap content to the widget width and
    // never show a horizontal scrollbar, so wide content (e.g. the balance
    // table) can't force the document wider and make the layout visibly jump
    // when navigating to the page.
    setLineWrapMode(QTextEdit::WidgetWidth);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    saldoAjastin_ = new QTimer(this);
    saldoAjastin_->setSingleShot(true);
    saldoAjastin_->setInterval(30);
    connect( saldoAjastin_, &QTimer::timeout, this, &AloitusBrowser::paivitaSaldot);
    piirtoAjastin_ = new QTimer(this);
    piirtoAjastin_->setSingleShot(true);
    piirtoAjastin_->setInterval(30);
    connect( piirtoAjastin_, &QTimer::timeout, this, &AloitusBrowser::piirraNyt);

    connect( kp()->pilvi()->paivitysInfo(), &PaivitysInfo::infoSaapunut, this, &AloitusBrowser::naytaPaivitetty );
    connect( kp()->alvIlmoitukset()->kaudet(), &AlvKaudet::haettu, this, &AloitusBrowser::paivita);
    connect( kp()->alvIlmoitukset(), &AlvIlmoitustenModel::veroCheckPaivitetty, this, &AloitusBrowser::paivita);
}

void AloitusBrowser::paivita()
{
    piirtoAjastin_->start();
}

void AloitusBrowser::piirraNyt()
{
    if( kp()->yhteysModel()) {
        paivitaAvattu();
    } else {
        naytaTervetuloa();
    }
}

void AloitusBrowser::haSaldot(const QDate &saldoPvm)
{
    saldoPvm_ = saldoPvm;
    saldoAjastin_->start();     // peräkkäiset pyynnöt -> yksi haku
}

void AloitusBrowser::asetaTilioimatta(int tilioimatta)
{
    tilioimatta_ = tilioimatta;
    naytaPaivitetty();
}

void AloitusBrowser::asetaVerkkolaskuVirheita(int virheita)
{
    if( verkkolaskuVirheita_ == virheita)
        return;
    verkkolaskuVirheita_ = virheita;
    naytaPaivitetty();
}

void AloitusBrowser::paivitaVerkkolaskuVinkki()
{
    // Palvelin on yrittänyt noutaa nämä laskut 5 kertaa onnistumatta
    if( verkkolaskuVirheita_ ) {
        vinkkaa("verkkolaskuvirheet", tr("%1 verkkolaskun nouto epäonnistui").arg(verkkolaskuVirheita_),
                tr("Laskuja yritettiin noutaa useaan kertaan. Katso syy ja yritä uudelleen."),
                "ktp:/verkkolaskuvirheet", "line/alert.svg");
    }
}

void AloitusBrowser::naytaPaivitetty()
{
    piirtoAjastin_->start();     // peräkkäiset pyynnöt -> yksi piirto
}

void AloitusBrowser::paivitaAvattu()
{

    QString txt("<html><head><link rel=\"stylesheet\" type=\"text/css\" href=\"qrc:/aloitus/aloitus.css\"></head><body>");

    if( !kp()->yhteysModel()->oikeudet()) {
        eiOikeuttaUrputus();
        txt.append( vinkit_.toHtml() );
    } else {
        paivitaVinkit();
        if( !qApp->property("demo").toBool())
            txt.append( kp()->pilvi()->paivitysInfo()->toHtml() );

        const int saldoja = saldot_.count();
        if( saldoja == 0) {
            txt.append("<h1>" + tr("Avataan kirjanpitoa...") + "</h1>");
        } else if( saldoja < 3) {
            txt.append( vinkit_.toHtml() );
            txt.append( kp()->pilvi()->pilvi().toHtml() );
            txt.append(memo());
        } else {
            txt.append( vinkit_.toHtml() );
            txt.append( kp()->pilvi()->pilvi().toHtml() );
            txt.append( memo());
            txt.append( saldoTaulu() );
        }
    }

    setHtml( txt + "</body></html");

}

void AloitusBrowser::vinkkaa(const QString &luokka, const QString &otsikko, const QString &teksti, const QString &linkki, const QString kuva, const QString ohjelinkki)
{
    vinkit_.info(luokka, otsikko, teksti, linkki, kuva, ohjelinkki);
}

void AloitusBrowser::paivitaVinkit()
{
    const bool demotila = qApp->property("demo").toBool();

    vinkit_.clear();

    paivitaVarmuuskopioVinkki();
    if(!demotila) paivitaTestiVinkki();

    paivitaTiliointiVinkki();
    paivitaVerkkolaskuVinkki();
    paivitaExtraVinkki();
    paivitaVerotonValitus();
    paivitaPaivitysVinkki();
    paivitaAlvVinkki();
    paivitaPalkkaVinkki();
    paivitaAloitusVinkit();
    paivitaTilikausiVinkki();
    paivitaTilinpaatosVinkki();
}

void AloitusBrowser::eiOikeuttaUrputus()
{
    vinkit_.clear();
    paivitaTestiVinkki();
    vinkkaa("virhe", tr("Kirjanpito ei ole käytettävissä"),
                tr("Sinulla ei ole kirjanpidon avaamiseen tarvittavia oikeuksia tai kirjanpidon omistajan käyttöoikeus ei ole voimassa.") + "<br>" +
                tr("Ole tarvittaessa yhteydessä AutoBookin Helpdeskiin."),
            "",
            "line/ban.svg");
}

void AloitusBrowser::paivitaTestiVinkki()
{
    if( kp()->pilvi()->pilviLoginOsoite() != KITSAS_API) {
        vinkkaa("testaus", tr("Testauspalvelin käytössä"), tr("Käytä vain kehitys- ja testauskäytössä!"), QString(), "panel/circle-alert.svg");
    }
    if( QString(KITSAS_VERSIO).contains("-") ) {
        vinkkaa("testaus", tr("Kehitysversio käytössä"), tr("Käytössäsi on AutoBookin kehitysversio, jota ei välttämättä ole vielä testattu kattavasti."), QString(), "line/wrench.svg");
    }
}

void AloitusBrowser::paivitaTiliointiVinkki()
{
    if( tilioimatta_ ) {
        vinkkaa("tilioimatta",tr("Tiliöinti on kesken %1 tositteessa.").arg(tilioimatta_),
                tr("Tositteissa on kirjaamattomia vientejä."),
                            "ktp:/huomio", "line/alert.svg");
    }

}


void AloitusBrowser::paivitaVarmuuskopioVinkki()
{
    SQLiteModel *sqlite = qobject_cast<SQLiteModel*>(kp()->yhteysModel());
    QRegularExpression reku("(\\d{2})(\\d{2})(\\d{2})\\.(?:abk|kitsas)$");
    if( sqlite && sqlite->tiedostopolku().contains(reku) ) {
        QRegularExpressionMatch matsi = reku.match(sqlite->tiedostopolku());
        vinkkaa("varoitus", tr("Varmuuskopio käytössä?"),
                     tr("Tämä tiedosto on todennäköisesti kirjanpitosi varmuuskopio päivämäärällä %1<br>"
                     "Tähän tiedostoon tehdyt muutokset eivät tallennu varsinaiseen kirjanpitoosi.")
                      .arg( QString("<b>%1.%2.20%3</b>" ).arg(matsi.captured(3), matsi.captured(2), matsi.captured(1)) ),
                            "","line/save.svg","aloittaminen/tietokone/#varoitus-varmuuskopion-käsittelemisestä");
    } else if ( sqlite &&  kp()->settings()->value("PilveenSiirretyt").toString().contains( kp()->asetukset()->uid() ) ) {
        vinkkaa("info", tr("Paikallinen kirjanpito käytössä"),
                            tr("Käytössäsi on omalle tietokoneellesi tallennettu kirjanpito. Muutokset eivät tallennu AutoBookin pilveen.</p>"
                                "<p>Pilvessä olevan kirjanpitosi voit avata Pilvi-välilehdeltä."),
                            "", "line/laptop.svg") ;
    } else if( sqlite ) {
        vinkkaa("local", tr("Muista varmuuskopiointi"),
                tr("Kirjanpito on tallennettu omalle tietokoneellesi.") + "<br/>" +  tr("Muista tehdä säännöllisesti varmuuskopioita ja säilyttää niitä turvallisessa paikassa."),
                "", "line/hard-drive.svg");
    }

}

void AloitusBrowser::paivitaVerotonValitus()
{
    if( qobject_cast<PilviModel*>(kp()->yhteysModel()) && !kp()->pilvi()->pilvi().vat() && kp()->onkoAlvVelvollinen(kp()->paivamaara())) {
        vinkkaa("varoitus", tr("Tilaus on tarkoitettu arvonlisäverottomaan toimintaan."),
                            tr("Pilvikirjanpidon omistajalla on tilaus, jota ei ole tarkoitettu arvonlisäverolliseen toimintaan. "
                               "Arvonlisäilmoitukseen liittyviä toimintoja ei siksi ole käytössä tälle kirjanpidolle."),
                            "", "line/euro.svg");

    }

}

void AloitusBrowser::paivitaPaivitysVinkki()
{
    if( TilikarttaPaivitys::onkoPaivitettavaa() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::ASETUKSET) )
    {
        vinkkaa("info", tr("Päivitä tilikartta"),
                            tr("Tilikartasta saatavilla uudempi versio %1.")
                            .arg(TilikarttaPaivitys::paivitysPvm().toString("dd.MM.yyyy")),
                            "ktp:/maaritys/paivita", "line/refresh.svg","asetukset/paivitys/");

    }

}

void AloitusBrowser::paivitaAloitusVinkit()
{
    bool edellistenTulos = false;
    for(const auto& saldo: saldot_) {
        if( saldo.tili() && saldo.tili()->onko(TiliLaji::EDELLISTENTULOS) && saldo.saldo()) {
            edellistenTulos = true;
            break;
        }
    }


    // Ensin tietokannan alkutoimiin
    if( saldot_.count() && saldot_.count() < 3)
    {
        QString t("<ol><li> <a href=ktp:/maaritys/perus>" + tr("Tarkista perusvalinnat ja arvonlisäverovelvollisuus") + "</a> <a href='ohje:/asetukset/perusvalinnat'>(" + tr("Ohje") +")</a></li>");
        t.append("<li> <a href=ktp:/maaritys/yhteys>" + tr("Tarkista yhteystiedot ja logo") + "</a> <a href='ohje:/asetukset/yhteystiedot'>(" + tr("Ohje") +")</a></li>");
        t.append("<li> <a href=ktp:/maaritys/tilit>" + tr("Tutustu tilikarttaan ja tee tarpeelliset muutokset") +  "</a> <a href='ohje:/asetukset/tililuettelo/'>(" + tr("Ohje") + ")</a></li>");
        t.append("<li> <a href=ktp:/maaritys/kohdennukset>" + tr("Lisää tarvitsemasi kohdennukset") + "</a> <a href='ohje:/asetukset/kohdennukset/'>(" + tr("Ohje") + ")</a></li>");
        if( kp()->asetukset()->luku("Tilinavaus")==2 && !edellistenTulos)
            t.append("<li><a href=ktp:/maaritys/tilinavaus>" + tr("Tee tilinavaus") + "</a> <a href='ohje:/asetukset/tilinavaus/'>(" + tr("Ohje") + ")</a></li>");
        t.append("<li><a href=ktp:/kirjaa>" + tr("Voit aloittaa kirjausten tekemisen") +"</a> <a href='ohje:/kirjaus'>("+ tr("Ohje") + ")</a></li></ol>");

        vinkkaa("vinkki", tr("Kirjanpidon aloittaminen"),t,
                            "", "line/list-ordered.svg");

    }
    else if( !edellistenTulos && kp()->asetukset()->luku("Tilinavaus")==2 && kp()->asetukset()->pvm("TilinavausPvm") >= kp()->tilitpaatetty() &&
             kp()->yhteysModel()->onkoOikeutta(YhteysModel::ASETUKSET))
        vinkkaa("vinkki", tr("Tee tilinavaus"),
                            tr("Syötä viimeisimmältä tilinpäätökseltä tilien "
                               "avaavat saldot %1 järjestelmään.").arg(kp()->asetukset()->pvm("TilinavausPvm").toString("dd.MM.yyyy")),
                            "ktp:/maaritys/tilinavaus", "sidebar/banknote.svg", "asetukset/tilinavaus");

}

void AloitusBrowser::paivitaAlvVinkki()
{
    if( !kp()->asetukset()->onko(AsetusModel::AlvVelvollinen) ||
        !kp()->yhteysModel()->onkoOikeutta(YhteysModel::ALV_ILMOITUS))
        return;

    // Verottajan kausilistan puuttuvat ilmoitukset (esim. vain laskettu, ei
    // lähetetty): myöhässä olevista varoitus, pian erääntyvistä muistutus.
    // Uusin puuttuva kausi käsitellään alempana tavalliseen tapaan.
    // Myöhässä olevat kaudet kootaan yhdeksi kortiksi (naytaAlvMyohassa).
    QList<AlvMyohassa> myohassa;
    {
        const QDate tanaan = kp()->paivamaara();
        for(const auto& kausi : kp()->alvIlmoitukset()->kaudet()->kaudet()) {
            if( kausi.tila() != AlvKausi::PUUTTUVA || !kausi.erapvm().isValid() ||
                kausi.loppupvm() >= tanaan )
                continue;
            // Verohallinnolla on jo kauden ilmoitus (esim. annettu OmaVerossa),
            // vaikka kausilista ei sitä vielä näytä: ei muistuteta.
            if( kp()->alvIlmoitukset()->verollaIlmoitus(kausi.loppupvm()))
                continue;
            const qlonglong paivia = tanaan.daysTo(kausi.erapvm());
            if( paivia < 0) {
                myohassa.append({kausi.alkupvm(), kausi.loppupvm(), kausi.erapvm()});
            } else {   // kausi päättynyt, ilmoitus vielä antamatta
                vinkkaa("vinkki", tr("Tee arvonlisäverotilitys"),
                        tr("Arvonlisäveroilmoitus kaudelta %1 - %2 on annettava %3 mennessä.")
                        .arg(kausi.alkupvm().toString("dd.MM.yyyy"), kausi.loppupvm().toString("dd.MM.yyyy"), kausi.erapvm().toString("dd.MM.yyyy")),
                        "ktp:/alvilmoitus", "line/percent.svg");
            }
        }
        // Verottajan lista kattaa jo kaiken; alempi laskenta toistaisi saman
        if( !kp()->alvIlmoitukset()->kaudet()->kaudet().isEmpty()) {
            naytaAlvMyohassa(myohassa);
            return;
        }
    }

    QDate kausiAlkaa = kp()->alvIlmoitukset()->viimeinenIlmoitus().addDays(1) ;

    // Jos alv-velvollisuus on jo päättynyt
    if( !kp()->onkoAlvVelvollinen(kausiAlkaa) )
        return;

    // Korjataan tähän verottajalta tuleva ilmoitustieto
    for(const auto& kausi : kp()->alvIlmoitukset()->kaudet()->kaudet()) {
        if( kausi.alkupvm() >= kausiAlkaa && kausi.tila() == AlvKausi::KASITELTY) {
            kausiAlkaa = kausi.loppupvm().addDays(1);
        }
    }

    // Sitten tarvitsee laskea loppupäivä ja eräpäivä
    QDate loppuPvm;
    QDate eraPvm;

    const auto& kausi = kp()->alvIlmoitukset()->kaudet()->kausi(kausiAlkaa);
    if( kausi.tila() == AlvKausi::PUUTTUVA && kp()->alvIlmoitukset()->verollaIlmoitus(kausi.loppupvm()))
        return;
    if(kausi.tila() == AlvKausi::PUUTTUVA) {
        // Saadaan ilmoituksen kausi ja eräpäivä verottajalta
        loppuPvm = kausi.loppupvm();
        eraPvm = kausi.erapvm();
    } else if( !kp()->alvIlmoitukset()->kaudet()->kaudet().isEmpty() ) {
        // Jos ollaan saatu verottajalta kausilista, jossa ei ole puuttuvaa kautta,
        // niin silloinhan ilmoitus on jo annettu
        return;
    } else {
        const int kaudenPituus = kp()->asetukset()->luku(AsetusModel::AlvKausi);
        QDate laskennallinenalkupaiva = kausiAlkaa;

        if( kaudenPituus == 1)
            laskennallinenalkupaiva = QDate( kausiAlkaa.year(), kausiAlkaa.month(), 1);
        else if( kaudenPituus == 3) {
            int kk = kausiAlkaa.month();
            if( kk < 4)
                kk = 1;
            else if( kk < 7)
                kk = 4;
            else if( kk < 10)
                kk = 7;
            else
                kk = 10;
            laskennallinenalkupaiva = QDate( kausiAlkaa.year(), kk, 1);
        } else if( kaudenPituus == 12)
            laskennallinenalkupaiva = QDate( kausiAlkaa.year(), 1, 1);

        loppuPvm = laskennallinenalkupaiva.addMonths( kaudenPituus ).addDays(-1);
        eraPvm = kp()->alvIlmoitukset()->erapaiva(loppuPvm);
    }

    qlonglong paivaaIlmoitukseen = kp()->paivamaara().daysTo( eraPvm );
    if( paivaaIlmoitukseen < 0)
    {
        myohassa.append({kausiAlkaa, loppuPvm, eraPvm});
        naytaAlvMyohassa(myohassa);
    }
    else if( loppuPvm.isValid() && loppuPvm < kp()->paivamaara())   // muistutus heti kauden päätyttyä
    {
        vinkkaa("vinkki", tr("Tee arvonlisäverotilitys"),
                          tr("Arvonlisäveroilmoitus kaudelta %1 - %2 on annettava %3 mennessä.")
                              .arg(kausiAlkaa.toString("dd.MM.yyyy"),loppuPvm.toString("dd.MM.yyyy"),eraPvm.toString("dd.MM.yyyy")),
                "ktp:/alvilmoitus", "line/percent.svg");
    }

}


// Kaikki myöhässä olevat ALV-kaudet yhdessä kortissa. Ruksilla käyttäjä
// kuittaa näytetyt kaudet (tallennetaan kirjanpidon asetuksiin
// AloitusPiilotetutAlv, kauden loppupäivä ISO-muodossa): kuitattu kausi ei
// enää näy, mutta uusi myöhästyvä kausi tuo kortin takaisin.
void AloitusBrowser::naytaAlvMyohassa(const QList<AlvMyohassa> &kaudet)
{
    const QStringList piilotetut = kp()->asetukset()->lista(QStringLiteral("AloitusPiilotetutAlv"));
    QList<AlvMyohassa> naytettavat;
    QStringList avaimet;
    for(const auto& k : kaudet) {
        const QString avain = k.loppu.toString(Qt::ISODate);
        if( piilotetut.contains(avain) || avaimet.contains(avain))
            continue;
        naytettavat.append(k);
        avaimet.append(avain);
    }
    if( naytettavat.isEmpty())
        return;

    std::sort(naytettavat.begin(), naytettavat.end(),
              [](const AlvMyohassa& a, const AlvMyohassa& b) { return a.loppu < b.loppu; });

    QString teksti;
    if( naytettavat.count() == 1) {
        const auto& k = naytettavat.first();
        teksti = tr("Arvonlisäveroilmoitus kaudelta %1 - %2 olisi pitänyt antaa %3 mennessä.")
                     .arg(k.alku.toString("dd.MM.yyyy"), k.loppu.toString("dd.MM.yyyy"), k.era.toString("dd.MM.yyyy"));
    } else {
        teksti = tr("Arvonlisäveroilmoitus puuttuu %1 kaudelta:").arg(naytettavat.count());
        teksti.append("<ul>");
        for(const auto& k : naytettavat)
            teksti.append("<li>" + tr("%1 - %2, eräpäivä %3")
                          .arg(k.alku.toString("dd.MM.yyyy"), k.loppu.toString("dd.MM.yyyy"), k.era.toString("dd.MM.yyyy")) + "</li>");
        teksti.append("</ul>");
    }
    vinkit_.info("varoitus", tr("Arvonlisäveroilmoitus myöhässä"), teksti,
                 "ktp:/alvilmoitus", "line/percent.svg", QString(),
                 QStringLiteral("piilota:alv:") + avaimet.join(','));
}

void AloitusBrowser::haePalkkaTila()
{
    PilviModel* pilvi = kp()->pilvi();
    if( !pilvi || pilvi->pilvi().id() <= 0)
        return;
    const QString avain = QStringLiteral("%1|%2").arg(pilvi->pilvi().id())
                              .arg(kp()->paivamaara().toString(Qt::ISODate));
    if( avain == palkkaTilaAvain_)
        return;                 // haettu tänään tai haku kesken
    palkkaTilaAvain_ = avain;
    palkkaTilaSaatu_ = false;
    palkkaTila_.clear();

    QUrl url(pilvi->service(QStringLiteral("payroll")));
    if( !url.isValid() || url.isEmpty())
        return;
    url.setPath(QStringLiteral("/api/palkat/filing-status"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("cloud_id"), QString::number(pilvi->pilvi().id()));
    url.setQuery(query);    // months oletuksena: edellinen + kuluva kuukausi

    auto* kysely = new PilviKysely(pilvi, KpKysely::GET, url.toString());
    connect( kysely, &KpKysely::vastaus, this, [this, avain](QVariant* vastaus) {
        if( avain != palkkaTilaAvain_) return;      // kirjanpito vaihtui välissä
        const QVariantList kuukaudet = vastaus ? vastaus->toMap().value("months").toList() : QVariantList();
        if( kuukaudet.isEmpty()) return;
        palkkaTila_ = kuukaudet;
        palkkaTilaSaatu_ = true;
        naytaPaivitetty();
    });
    // Virhe (esim. palvelin ei vielä tue rajapintaa): jätetään kalenterimuistutus
    kysely->kysy();
}

void AloitusBrowser::paivitaPalkkaVinkki()
{
    // Tulorekisteri: palkat ilmoitetaan 5 päivän kuluessa maksusta, ja
    // työnantajan erillisilmoitus tai ilmoitus palkanmaksun tauosta
    // (nollailmoitus) edelliseltä kuukaudelta kuun 5. päivään mennessä.
    // Asiakasohjelma ei näe palvelimen palkkailmoituksia, joten tämä on
    // muistutus: aina kuluva ja edellinen kuukausi määräpäivineen.
    if( !kp()->asetukset()->onko(QStringLiteral("PalkkaIlmoitusVelvollinen")))
        return;

    haePalkkaTila();

    if( palkkaTilaSaatu_ ) {
        // Todellinen tila palvelimelta: muistutetaan vain puuttuvista
        for( const QVariant& v : std::as_const(palkkaTila_)) {
            const QVariantMap kk = v.toMap();
            const QString tila = kk.value("status").toString();
            if( tila != QLatin1String("missing") && tila != QLatin1String("no_pay_missing"))
                continue;
            const QDate kuukausi = QDate::fromString(kk.value("month").toString() + "-01", "yyyy-MM-dd");
            const QDate maarapaiva = QDate::fromString(kk.value("due_date").toString(), "yyyy-MM-dd");
            const bool myohassa = kk.value("overdue").toBool();
            const QString teksti = tila == QLatin1String("missing")
                ? tr("Kuukauden %1 palkkoja ei ole ilmoitettu tulorekisteriin. Määräpäivä %2.")
                : tr("Kuukaudelta %1 ei ole maksettu palkkoja eikä annettu ilmoitusta palkanmaksun tauosta. Määräpäivä %2.");
            vinkkaa( myohassa ? "varoitus" : "vinkki",
                     myohassa ? tr("Tulorekisteri-ilmoitus myöhässä") : tr("Tulorekisteri-ilmoitukset"),
                     teksti.arg(kuukausi.toString("MM/yyyy"), maarapaiva.toString("dd.MM.yyyy")),
                     QString(), "line/percent.svg");
        }
        return;
    }

    const QDate tanaan = kp()->paivamaara();
    const QDate kuluva(tanaan.year(), tanaan.month(), 1);
    const QDate edellinen = kuluva.addMonths(-1);
    const QDate edellisenMaarapaiva = kuluva.addDays(4);              // 5. päivä tässä kuussa
    const QDate kuluvanMaarapaiva = kuluva.addMonths(1).addDays(4);   // 5. päivä ensi kuussa

    vinkkaa( tanaan <= edellisenMaarapaiva ? "varoitus" : "vinkki",
            tr("Tulorekisteri-ilmoitukset"),
            tr("Tarkista, että kuukausilta %1 ja %2 on annettu tulorekisteriin työnantajan "
               "erillisilmoitus tai, jos palkkoja ei maksettu, ilmoitus palkanmaksun tauosta "
               "(määräpäivät %3 ja %4).")
            .arg(edellinen.toString("MM/yyyy"), kuluva.toString("MM/yyyy"),
                 edellisenMaarapaiva.toString("dd.MM.yyyy"), kuluvanMaarapaiva.toString("dd.MM.yyyy")),
            QString(), "line/percent.svg");
}


void AloitusBrowser::paivitaTilikausiVinkki()
{
    if( kp()->paivamaara().daysTo(kp()->tilikaudet()->kirjanpitoLoppuu()) < 30 && kp()->yhteysModel()->onkoOikeutta(YhteysModel::ASETUKSET))
    {
        vinkkaa("vinkki", tr("Aloita uusi tilikausi"),
                            tr("Tilikausi päättyy %1, jonka jälkeiselle ajalle ei voi tehdä kirjauksia ennen kuin uusi tilikausi aloitetaan.</p>"
                               "<p>Voit tehdä kirjauksia myös aiempaan tilikauteen, kunnes se on päätetty.").arg( kp()->tilikaudet()->kirjanpitoLoppuu().toString("dd.MM.yyyy") ),
                            "ktp:/uusitilikausi", "line/archive.svg","tilikaudet/uusi/");

    }

}

void AloitusBrowser::paivitaTilinpaatosVinkki()
{
    // Tilinpäätöksen laatiminen
    if( kp()->yhteysModel()->onkoOikeutta(YhteysModel::TILINPAATOS)) {
        for(int i=0; i<kp()->tilikaudet()->rowCount(QModelIndex()); i++)
        {
            Tilikausi kausi = kp()->tilikaudet()->tilikausiIndeksilla(i);
            if( kausi.paattyy().daysTo(kp()->paivamaara()) > 1 &&
                                       kausi.paattyy().daysTo( kp()->paivamaara()) < 5 * 30
                    && ( kausi.tilinpaatoksenTila() == Tilikausi::ALOITTAMATTA || kausi.tilinpaatoksenTila() == Tilikausi::KESKEN) )
            {
                vinkkaa("vinkki", tr("Aika laatia tilinpäätös tilikaudelle %1").arg(kausi.kausivaliTekstina()),
                                    kausi.tilinpaatoksenTila() == Tilikausi::ALOITTAMATTA ?
                                         tr("Tee loppuun kaikki tilikaudelle kuuluvat kirjaukset ja laadi sen jälkeen tilinpäätös")
                                       : tr("Viimeistele ja vahvista tilinpäätös"),
                                    "ktp:/tilinpaatos", "line/landmark.svg","tilikaudet/tilinpaatos/");
            }
        }
    }

}

void AloitusBrowser::paivitaExtraVinkki()
{
    if( qobject_cast<PilviModel*>( kp()->yhteysModel() ) == nullptr ) return;

    for(const int indeksi : kp()->pilvi()->pilvi().extrat()) {
        const PilviExtra extra = kp()->pilvi()->pilvi().extra(indeksi);
        const QVariantMap top = extra.status().value("top").toMap();

        if( top.isEmpty()) continue;

        const Monikielinen otsikko(top.value("title").toMap());
        const Monikielinen teksti(top.value("text").toMap());

        vinkkaa( top.value("class").toString(),
                 otsikko.teksti(), teksti.teksti(),
                 top.contains("link") ? top.value("link").toString() : "ktp:/maaritys/ekstrat",
                 top.value("image").toString(),
                 top.value("doc").toString() );

    }
}

void AloitusBrowser::paivitaSaldot()
{
    KpKysely *kysely = kpk("/saldot");
    if( kysely && saldoPvm_.isValid()) {
        const int hakuNro = ++saldoHakuNro_;
        saldotHaetaan_ = true;
        naytaPaivitetty();

        kysely->lisaaAttribuutti("pvm", saldoPvm_);
        connect( kysely, &KpKysely::vastaus, this, [this, hakuNro](QVariant* data) {
            if( hakuNro == saldoHakuNro_ )
                saldotSaapuu(data);
        });
        connect( kysely, &KpKysely::virhe, this, [this, hakuNro](int koodi, const QString& selitys, QVariant) {
            qWarning() << "AloitusBrowser: saldojen haku epäonnistui" << koodi << selitys;
            if( hakuNro == saldoHakuNro_ ) {
                saldotHaetaan_ = false;
                naytaPaivitetty();
            }
        });
        kysely->kysy();
    }

}

void AloitusBrowser::saldotSaapuu(QVariant *data)
{
    QVariantMap map = data->toMap();
    saldotHaetaan_ = false;
    saldot_.clear();

    QMapIterator<QString,QVariant> iter(map);
    while( iter.hasNext()) {
        iter.next();
        saldot_.append(SaldoTieto(iter.key(), iter.value().toString()));
    }

    Euro vastaavaa;
    Euro vastattavaa;
    for(const auto& saldo : qAsConst(saldot_)) {
        const QString numero = QString::number( saldo.tilinumero());
        if( numero.startsWith('1') ) vastattavaa += saldo.saldo();
        else if(  numero.startsWith('2') || numero == '0' ) vastaavaa += saldo.saldo();
    }
    if( vastaavaa != vastattavaa ) {
        haeVirheRivit();
    } else {
        virheRivitHaettu_ = false;
        virheRivit_.clear();
    }

    naytaPaivitetty();
}

void AloitusBrowser::haeVirheRivit()
{
    KpKysely *kysely = kpk("/saldot/virheet");
    if( kysely ) {
        connect( kysely, &KpKysely::vastaus, this, &AloitusBrowser::virheRivitSaapuvat);
        connect( kysely, &KpKysely::virhe, this, [](int koodi, const QString& selitys, QVariant) {
            qWarning() << "AloitusBrowser: taseen virherivien haku epäonnistui" << koodi << selitys;
        });
        kysely->kysy();
    }
}

void AloitusBrowser::virheRivitSaapuvat(QVariant *data)
{
    const QVariantMap map = data->toMap();
    virheRivit_ = map.value("rows").toList();
    virheRivitHaettu_ = true;
    naytaPaivitetty();
}

QString AloitusBrowser::saldoTaulu()
{
    QString txt;

    Tilikausi tilikausi = kp()->tilikaudet()->tilikausiPaivalle( saldoPvm_ );

    // Tarkastaa täsmäävätkö saldot
    Euro vastaavaa;
    Euro vastattavaa;
    for(const auto& saldo : qAsConst(saldot_)) {
        const QString numero = QString::number( saldo.tilinumero());
        if( numero.startsWith('1') ) vastattavaa += saldo.saldo();
        else if(  numero.startsWith('2') || numero == '0' ) vastaavaa += saldo.saldo();
    }

    if( vastaavaa != vastattavaa) {
        const Euro erotus = vastaavaa - vastattavaa;
        txt.append("<table class=eitasmaa width='780'><tr><td width=90><img src=qrc:/pic/lucide/octagon-x-red.svg width=80 height=80></td><td width=90% class=content><p><b>");
        txt.append(tr("Tase ei täsmää"));
        txt.append("</b></p><p>");
        txt.append(
            tr("Kirjanpidon debet- ja kredit-kirjaukset eivät täsmää. Tase ei ole tasapainossa.") + "<br/>" +
            tr("Erotus on %1 €.").arg(erotus.display(true))
            );

        if( virheRivitHaettu_ && !virheRivit_.isEmpty() ) {
            txt.append("</p><p>");
            txt.append(kp()->kaanna("Todennäköinen syy: seuraavilta tositeriveiltä puuttuu tili:"));
            txt.append("</p><table width='100%' class=virherivit border=1 cellspacing=0 cellpadding=3>");
            txt.append(QString("<tr><th>%1</th><th>%2</th><th>%3</th><th>%4</th><th>%5</th></tr>")
                           .arg(kp()->kaanna("Tosite"), kp()->kaanna("Pvm"), kp()->kaanna("Selite"), kp()->kaanna("Debet"), kp()->kaanna("Kredit")));
            for(const QVariant& riviVar : virheRivit_) {
                const QVariantMap rivi = riviVar.toMap();
                txt.append(QString("<tr><td>%1 / %2</td><td>%3</td><td>%4</td><td align=right>%5</td><td align=right>%6</td></tr>")
                               .arg(rivi.value("tositeId").toString(),
                                    rivi.value("rivi").toString(),
                                    rivi.value("pvm").toString(),
                                    rivi.value("selite").toString().toHtmlEscaped(),
                                    rivi.value("debetEur").toString(),
                                    rivi.value("kreditEur").toString()));
            }
            txt.append("</table><p>");
        } else if( !virheRivitHaettu_ ) {
            txt.append("</p><p>");
            txt.append(kp()->kaanna("Todennäköisin syy on tosite, jolta puuttuu tili joltain riviltä, tai jolla on virheellinen summa. "
                               "Tarkista viimeksi tallennetut tositteet."));
        } else {
            txt.append("</p><p>");
        }

        txt.append(
            tr("Tämä on vakava virhe ja tarkoittaa aina, ettei kirjanpito ole kunnossa!")
            );
        txt.append("</td></tr></table>");
    }


    txt.append(tr("<p><h2 class=kausi>Tilikausi %1 - %2 </h1>").arg(tilikausi.alkaa().toString("dd.MM.yyyy"))
             .arg(tilikausi.paattyy().toString("dd.MM.yyyy")));


    txt.append("<table width='780' class=saldot>");

    int rivi=0;
    QString edellinen = "0";
    Euro tulossaldo;
    Euro osasumma;

    // Vastaavaa- ja Vastattavaa-osioiden loppuun yhteensä-rivi
    auto yhteensaRivi = [&txt, &osasumma](QChar osio) {
        if( osio != '1' && osio != '2') return;
        txt.append( QString("<tr class=tulosrivi><td>%1</td><td class=euro>%2</td></tr>")
                    .arg(osio == '1' ? tr("Vastaavaa yhteensä") : tr("Vastattavaa yhteensä"))
                    .arg(osasumma.display(true)) );
        osasumma = Euro();
    };

    for(const auto& saldo : qAsConst(saldot_)) {

        if( saldo.tili() == 0 and saldo.saldo()) {
            txt.append( QString("<tr class=nollatili><td><a class=nollatililinkki href=\"ktp:/huomio\">Tiliöimättä</a></td><td class=euro>%1</td></tr>")
                           .arg(saldo.saldo().display(true)) );

        }

        const Tili* tili = saldo.tili();
        if( !tili) continue;
        if( tili->onko(TiliLaji::KAUDENTULOS) ) tulossaldo = saldo.saldo();
        const QString tiliteksti = QString::number( tili->numero() );

        if( tiliteksti.at(0) != edellinen.at(0))
            yhteensaRivi( edellinen.at(0) );
        osasumma += saldo.saldo();

        if( tiliteksti.at(0) == '1' && edellinen.at(0) != '1')
            txt.append("<tr class=saldootsikko><td colspan=2 class=saldootsikko><br/>" + tr("Vastaavaa") + "</td></tr>");
        if( tiliteksti.at(0) == '2' && edellinen.at(0) != '2')
            txt.append("<tr class=saldootsikko><td colspan=2 class=saldootsikko><br/>" + tr("Vastattavaa") + "</td></tr>");
        if( tiliteksti.at(0) > '2' && edellinen.at(0) <= '2')
            txt.append("<tr class=saldootsikko><td colspan=2 class=saldootsikko><br/>" + tr("Tuloslaskelma") + "</td></tr>");
        edellinen = tiliteksti;

        txt.append( QString("<tr class=%4><td class=tili><a class=tililinkki href=\"selaa:%1\">%2</a></td><td class=euro>%3</td></tr>")
                    .arg(tili->numero())
                    .arg(tili->nimiNumero().toHtmlEscaped())
                    .arg(saldo.saldo().display(true))
                    .arg(rivi++ % 2 == 1 ? "tumma" : "vaalea"));
    }
    yhteensaRivi( edellinen.at(0) );


    txt.append( QString("<tr class=tulosrivi><td><br/>" + tr("Tilikauden tulos") + "</td><td class=euro><br/>%1</td></tr>")
                .arg(saldotHaetaan_ ? tr("Lasketaan...") : tulossaldo.display(true)) );
    txt.append("</table>");

    return txt;

}

QString AloitusBrowser::memo() const
{
    QString muistiinpanot = kp()->asetukset()->asetus("Muistiinpanot");
    if( muistiinpanot.isEmpty())
        return QString();

    return "<table class=memo width='780'><tr><td>" + muistiinpanot.toHtmlEscaped() + "</td></tr></table>";
}


void AloitusBrowser::naytaTervetuloa()
{
    const QString kieli = Kielet::instanssi() ? Kielet::instanssi()->uiKieli().trimmed().toLower() : QStringLiteral("fi");
    QString teksti = tervetuloaBody(kieli);

    vinkit_.clear();
    paivitaTestiVinkki();

    if( !qApp->property("demo").toBool())
        teksti.replace("<INFO>", kp()->pilvi()->paivitysInfo()->toHtml() + vinkit_.toHtml() );

    setHtml( teksti );
}


AloitusBrowser::SaldoTieto::SaldoTieto()
{

}

AloitusBrowser::SaldoTieto::SaldoTieto(const QString &tilinumero, const QString &saldo) :
    tilinumero_{ tilinumero.toInt() }, saldo_{ saldo }
{

}

Tili *AloitusBrowser::SaldoTieto::tili() const
{
    return kp()->tilit()->tili(tilinumero_);
}

Euro AloitusBrowser::SaldoTieto::saldo() const
{
    return saldo_;
}

int AloitusBrowser::SaldoTieto::tilinumero() const
{
    return tilinumero_;
}
