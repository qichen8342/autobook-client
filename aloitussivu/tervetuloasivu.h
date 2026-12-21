/*
   Copyright (C) 2026 AutoBook Oy
   GPLv3 or later.
*/
#ifndef TERVETULOASIVU_H
#define TERVETULOASIVU_H

#include <QWidget>
#include <QVariantMap>

class QGridLayout;
class QFrame;
class QScrollArea;
class QLabel;

/**
 * @brief Native welcome page shown on the start page when no book is open.
 *
 * Product-first layout (hero, footer) built from native Qt widgets instead
 * of a single rich-text control. The full GPLv3 / copyright text lives in
 * OpenSourceLisenssiDialogi, opened from a small text link in the footer --
 * kept low-key rather than a dedicated card, since it's a compliance detail
 * most users never need, not something worth competing for attention with
 * the hero content.
 */
class TervetuloaSivu : public QWidget
{
    Q_OBJECT
public:
    explicit TervetuloaSivu(QWidget* parent = nullptr);

    /** Rebuild all texts in the current UI language. */
    void paivitaKieli();


protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void rakenna();
    void jarjestaKortit();   ///< responsive 3-col / 1-col card layout
    void haeYoutubeLinkit();       ///< fetch per-language YouTube links from the public GCS JSON; also doubles as an early wake-up ping for a cold Cloud Run backend
    QString youtubeUrl() const;    ///< link for the current UI language (falls back to a search)

    QVariantMap youtubeLinkit_;    ///< lang code -> YouTube URL, from cloud config

    QScrollArea* scroll_ = nullptr;
    QGridLayout* korttiGrid_ = nullptr;
    QFrame* kortti1_ = nullptr;
    QFrame* kortti2_ = nullptr;
    QFrame* kortti3_ = nullptr;
    bool yksiSarake_ = false;

    // Labels/buttons that carry translatable text (rebuilt in paivitaKieli()).
    QLabel* eyebrow_ = nullptr;
    QLabel* title_ = nullptr;
    QLabel* subtitle_ = nullptr;
    QLabel* heroDesc_ = nullptr;
    QLabel* youtubeHint_ = nullptr;
    QLabel* aiTitle_ = nullptr;
    QLabel* aiBody_ = nullptr;
    QLabel* footer_ = nullptr;
    QLabel* footerLinks_ = nullptr;   ///< small "open-source licence / website" text links below footer_
    QLabel* k1title_ = nullptr; QLabel* k1body_ = nullptr;
    QLabel* k2title_ = nullptr; QLabel* k2body_ = nullptr;
    QLabel* k3title_ = nullptr; QLabel* k3body_ = nullptr;
};

#endif // TERVETULOASIVU_H
