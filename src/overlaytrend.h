#ifndef OVERLAYTREND_H
#define OVERLAYTREND_H

#include <QString>

// The arrow for an MQTT temperature. previousCelsius and celsius are the broker's
// Celsius readings. The half-degree step is in the unit written on the camera.
// No previous reading, or a smaller move, leaves the arrow off.
inline QString overlayTrendMark(double previousCelsius, bool hasPrevious, double celsius, const QString &unit)
{
    if (!hasPrevious)
        return QString();
    const bool fahrenheit = unit.compare(QLatin1String("F"), Qt::CaseInsensitive) == 0;
    const auto shown = [fahrenheit](double c) {
        return fahrenheit ? c * 9.0 / 5.0 + 32.0 : c;
    };
    const double delta = shown(celsius) - shown(previousCelsius);
    if (delta >= 0.5 - 1e-9)
        return QString(QChar(0x2191));
    if (delta <= -0.5 + 1e-9)
        return QString(QChar(0x2193));
    return QString();
}

// {temp} and {unit} are filled as before. {trend} is the arrow when the text asks
// for it. A text with no {trend} gets that arrow immediately after the number.
inline QString overlayFormatText(double celsius, const QString &templ, const QString &unit, int decimals, const QString &trend)
{
    const bool fahrenheit = unit.compare(QLatin1String("F"), Qt::CaseInsensitive) == 0;
    const double shown = fahrenheit ? celsius * 9.0 / 5.0 + 32.0 : celsius;
    QString num = QString::number(shown, 'f', qBound(0, decimals, 3));
    if (num.startsWith(QLatin1String("-0")) && num.toDouble() == 0.0)
        num = num.mid(1);
    QString text = templ.isEmpty() ? QStringLiteral("{temp} {unit}") : templ;
    const bool placed = text.contains(QStringLiteral("{trend}"));
    text.replace(QStringLiteral("{trend}"), trend);
    text.replace(QStringLiteral("{temp}"), placed ? num : num + trend);
    text.replace(QStringLiteral("{unit}"), fahrenheit ? QStringLiteral("F") : QStringLiteral("C"));
    return text;
}

#endif
