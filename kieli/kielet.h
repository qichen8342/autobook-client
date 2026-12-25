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
#ifndef KIELET_H
#define KIELET_H

#include <QObject>
#include <QHash>
#include <QTranslator>

#include "kieli.h"

#include "monikielinen.h"

/**
 * @brief Kielipalvelut
 *
 * Tämä luokka huolehtii tulkkaamisesta sekä kielen
 * vaihtamisesta.
 *
 * Kielet on ainokainen, joka pitää alustaa ohjelman
 * alkaessa komennolla alustakielet
 *
 * Monikielinen tarjoaa kielikentät (ja on riippuvainen
 * tästä luokasta)
 *
 */
class Kielet : public QObject
{    
    Q_OBJECT

private:
    Kielet(const QString& tiedostonnimi);

public:
    static void alustaKielet(const QString& kaannostiedostonnimi);
    static Kielet* instanssi();
    virtual ~Kielet();

public slots:
    void asetaKielet(const QString &json);
    void valitseKieli(const QString &kieli);
    void valitseUiKieli(const QString& kieli);


public:
    QString kaanna(const QString &avain, const QString &kieli = QString())  const;

    /**
     * @brief Kääntää jo käännetyn tekstin toiselle kielelle
     *
     * Etsii tekstiä vastaavan käännösavaimen nykykielen käännöksistä ja
     * palauttaa saman avaimen käännöksen kohdekielelle. Käytetään esim.
     * raportin nimen kääntämiseen tiedostonimeä varten riippumatta siitä,
     * millä kielellä raportti on juuri näytetty.
     */
    QString kaannaTekstista(const QString &teksti, const QString &kohdekieli) const;
    QList<Kieli> kielet() const;
    QList<Kieli> uiKielet() const;
    QStringList kieliKoodit() const;
    QString nykyinen() const;
    QString uiKieli() const;
    static QString normalizedUiLanguageCode(const QString& language);

    /**
     * @brief Strip a stored language code (e.g. "zh_CN") down to its
     * lowercase 2-letter form ("zh") for matching against KieliCombo entries.
     */
    static QString normalizeLang2(const QString& language);

    /**
     * @brief Language name in its own language (endonym), for UI-language pickers.
     *
     * Returns e.g. "Suomi", "Svenska", "中文" regardless of the currently
     * selected UI language, so every interface-language dropdown reads the same
     * and any user can recognise their own language. Unknown codes fall back to
     * the code itself.
     */
    static QString kieliOmallaKielella(const QString& koodi);

    /**
     * @brief Preferred sans-serif font family for the current UI language.
     *
     * Returns a CJK-capable family when the UI language is Chinese (falling
     * back through a preference list to whichever is actually installed),
     * otherwise the default Latin family used across invoice printing.
     */
    static QString preferredSansFamily();
    // Fallback for a server message with no translation: shows only the code
    static QString jarjestelmaIlmoitus(const QString& koodi);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    void kieliVaihtui(const QString& kieli);
    void uiKieliVaihtui(const QString& kieli);

private:
    QHash<QString,QMap<QString,QString>> kaannokset_;
    QList<QPair<QString,Monikielinen>> kielet_;
    QString nykykieli_;
    QString uiKieli_;

    QTranslator appTranslator_;
    QTranslator qtBaseTranslator_;

    /**
     * @brief Broadcasts the already-reloaded translator content to every
     * top-level widget, causing a live retranslate.
     *
     * Always invoked via QTimer::singleShot(0, ...) from valitseUiKieli(),
     * never called directly -- see the comment there for why the broadcast
     * itself must never run on the same call stack as the widget action
     * (e.g. a combo box's currentTextChanged) that triggered the switch.
     */
    void broadcastUiKieliVaihtui(int pyyntoNro);
    int kieliPyyntoNro_ = 0;

private:
    static Kielet* instanssi__;

};

#endif // KIELET_H
