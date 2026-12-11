#include "overlaytrend.h"

#include <gtest/gtest.h>

static double fahrenheitToCelsius(double fahrenheit)
{
    return (fahrenheit - 32.0) * 5.0 / 9.0;
}

TEST(OverlayTrend, HalfADegreeSetsTheArrow)
{
    const double base = fahrenheitToCelsius(40.0);
    EXPECT_EQ(QString(), overlayTrendMark(base, false, fahrenheitToCelsius(41.0), QStringLiteral("F")));
    EXPECT_EQ(QString(QChar(0x2191)), overlayTrendMark(base, true, fahrenheitToCelsius(40.5), QStringLiteral("F")));
    EXPECT_EQ(QString(), overlayTrendMark(base, true, fahrenheitToCelsius(40.49), QStringLiteral("F")));
    EXPECT_EQ(QString(QChar(0x2193)), overlayTrendMark(base, true, fahrenheitToCelsius(39.5), QStringLiteral("f")));
    EXPECT_EQ(QString(), overlayTrendMark(base, true, fahrenheitToCelsius(39.6), QStringLiteral("F")));

    EXPECT_EQ(QString(QChar(0x2191)), overlayTrendMark(20.0, true, 20.5, QStringLiteral("C")));
    EXPECT_EQ(QString(), overlayTrendMark(20.0, true, 20.49, QStringLiteral("C")));
    EXPECT_EQ(QString(QChar(0x2193)), overlayTrendMark(20.0, true, 19.5, QStringLiteral("C")));
}

TEST(OverlayTrend, ArrowFollowsTheNumberUnlessTheTextPlacesIt)
{
    EXPECT_EQ(QStringLiteral("Outside 212 F"),
              overlayFormatText(100, QStringLiteral("Outside {temp} {unit}"), QStringLiteral("F"), 0, QString()));
    const QString up = QString(QChar(0x2191));
    EXPECT_EQ(QStringLiteral("Outside 212") + up + QStringLiteral(" F"),
              overlayFormatText(100, QStringLiteral("Outside {temp} {unit}"), QStringLiteral("F"), 0, up));
    EXPECT_EQ(QStringLiteral("Outside ") + up + QStringLiteral("212 F"),
              overlayFormatText(100, QStringLiteral("Outside {trend}{temp} {unit}"), QStringLiteral("F"), 0, up));
    EXPECT_EQ(QStringLiteral("32 F"),
              overlayFormatText(0, QString(), QStringLiteral("F"), 0, QString()));
}
