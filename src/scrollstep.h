#ifndef SCROLLSTEP_H
#define SCROLLSTEP_H

#include <QString>

// One wheel notch moves this many pixels times the desktop "lines" setting.
// The distance is the whole movement. Nothing is added after it.
static const int kScrollLinePx = 24;

struct ScrollDelta {
    double x = 0;
    double y = 0;
};

// Added to contentX and contentY. A positive wheel (away from the user) returns
// a negative value, so the page moves back toward the start.
inline ScrollDelta scrollContentDelta(int pixelX, int pixelY, int angleX, int angleY, int scrollLines)
{
    const bool pixels = pixelX != 0 || pixelY != 0;
    if (pixels)
        return {double(-pixelX), double(-pixelY)};
    const double step = scrollLines * kScrollLinePx;
    return {-(angleX / 120.0) * step, -(angleY / 120.0) * step};
}

// Keeps a scroll position between the start and the end of the content.
inline double scrollClamp(double pos, double delta, double top, double bottom)
{
    const double next = pos + delta;
    if (next < top)
        return top;
    if (next > bottom)
        return bottom;
    return next;
}

// The anchor a manual heading gets. Punctuation is dropped, spaces become hyphens.
inline QString manualAnchor(const QString &title)
{
    QString out;
    bool dash = false;
    const QString lower = title.toLower();
    for (int i = 0; i < lower.size(); ++i) {
        const QChar c = lower.at(i);
        if (c.isDigit() || (c >= QLatin1Char('a') && c <= QLatin1Char('z'))) {
            out.append(c);
            dash = false;
            continue;
        }
        if (!out.isEmpty() && !dash && (c.isSpace() || c == QLatin1Char('-'))) {
            out.append(QLatin1Char('-'));
            dash = true;
        }
    }
    if (out.endsWith(QLatin1Char('-')))
        out.chop(1);
    return out;
}

#endif
