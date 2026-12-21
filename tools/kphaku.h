#ifndef KPHAKU_H
#define KPHAKU_H

#include <QString>

namespace KpHaku {

// Strip all whitespace (not just trim) for loose matching ("1 234" matches "1234")
inline QString poistaValilyonnit(const QString& s)
{
    QString r;
    r.reserve(s.size());
    for (const QChar c : s)
        if (!c.isSpace()) r += c;
    return r;
}

// Returns true if kohde contains haku (case insensitive, whitespace-normalized,
// decimal separator insensitive: '.' and ',' are treated as equivalent)
inline bool osuu(const QString& haku, const QString& kohde)
{
    if (haku.isEmpty()) return true;
    const QString h = poistaValilyonnit(haku);
    const QString k = poistaValilyonnit(kohde);
    if (k.contains(h, Qt::CaseInsensitive)) return true;
    // Try alternate decimal separator
    if (h.contains(QLatin1Char('.')) || h.contains(QLatin1Char(','))) {
        QString alt = h;
        for (QChar& c : alt) {
            if (c == QLatin1Char('.')) c = QLatin1Char(',');
            else if (c == QLatin1Char(',')) c = QLatin1Char('.');
        }
        if (k.contains(alt, Qt::CaseInsensitive)) return true;
    }
    return false;
}

} // namespace KpHaku

#endif // KPHAKU_H
