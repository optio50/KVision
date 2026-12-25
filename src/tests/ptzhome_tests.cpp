#include "hikvisionptzaim.h"

#include <gtest/gtest.h>

TEST(PtzCapabilities, APanTiltPageIsAPtz)
{
    EXPECT_TRUE(ptzCapabilitiesMove(200, QStringLiteral("<PTZChanelCap><AbsolutePanTiltPositionSpace/></PTZChanelCap>")));
    EXPECT_TRUE(ptzCapabilitiesMove(200, QStringLiteral("<AbsolutePanTiltPositionSpace><XRange/></AbsolutePanTiltPositionSpace>")));
    EXPECT_FALSE(ptzCapabilitiesMove(403, QStringLiteral("<PTZChanelCap/>")));
    EXPECT_FALSE(ptzCapabilitiesMove(200, QStringLiteral("<ResponseStatus><subStatusCode>notSupport</subStatusCode></ResponseStatus>")));
    EXPECT_FALSE(ptzCapabilitiesMove(0, QString()));
}

TEST(PtzPresets, NamedPresetShowsItsName)
{
    const QString xml = QStringLiteral(
        "<PTZPresetList>"
        "<PTZPreset><enabled>true</enabled><id>2</id><presetName>Gate</presetName></PTZPreset>"
        "<PTZPreset><enabled>false</enabled><id>3</id><presetName>Skip</presetName></PTZPreset>"
        "<PTZPreset><enabled>true</enabled><id>1</id><presetName></presetName></PTZPreset>"
        "<PTZPreset><id>31</id><presetName>Far</presetName></PTZPreset>"
        "<PTZPreset><enabled>true</enabled><id>4</id><presetName>4</presetName></PTZPreset>"
        "<PTZPreset><enabled>true</enabled><id>5</id><presetName>Front &amp; back</presetName></PTZPreset>"
        "</PTZPresetList>");
    const QVariantList list = ptzPresetChoices(xml);
    ASSERT_EQ(list.size(), 4);
    EXPECT_EQ(list.at(0).toMap().value(QStringLiteral("id")).toInt(), 1);
    EXPECT_EQ(list.at(0).toMap().value(QStringLiteral("label")).toString(), QStringLiteral("1"));
    EXPECT_EQ(list.at(1).toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Gate"));
    EXPECT_EQ(list.at(2).toMap().value(QStringLiteral("id")).toInt(), 4);
    EXPECT_EQ(list.at(2).toMap().value(QStringLiteral("label")).toString(), QStringLiteral("4"));
    EXPECT_EQ(list.at(3).toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Front & back"));
    const QVariantList one = ptzPresetChoices(xml, 1);
    ASSERT_EQ(one.size(), 1);
    EXPECT_EQ(one.at(0).toMap().value(QStringLiteral("id")).toInt(), 1);
}

TEST(PtzPresets, ArrowsStepThroughStoredPresets)
{
    QVariantList list;
    const auto add = [&list](int id, const char *label) {
        QVariantMap row;
        row.insert(QStringLiteral("id"), id);
        row.insert(QStringLiteral("label"), QString::fromLatin1(label));
        list.append(row);
    };
    add(1, "1");
    add(4, "Gate");
    add(5, "Front & back");

    EXPECT_TRUE(ptzPresetNeighbor(QVariantList(), 1, 1).isEmpty());
    EXPECT_TRUE(ptzPresetNeighbor(list, 1, 0).isEmpty());

    const auto idOf = [](const QVariantMap &row) { return row.value(QStringLiteral("id")).toInt(); };
    EXPECT_EQ(idOf(ptzPresetNeighbor(list, 0, 1)), 1);
    EXPECT_EQ(idOf(ptzPresetNeighbor(list, 0, -1)), 5);
    EXPECT_EQ(idOf(ptzPresetNeighbor(list, 1, 1)), 4);
    EXPECT_EQ(idOf(ptzPresetNeighbor(list, 4, 1)), 5);
    EXPECT_EQ(idOf(ptzPresetNeighbor(list, 5, 1)), 1);
    EXPECT_EQ(idOf(ptzPresetNeighbor(list, 1, -1)), 5);
    EXPECT_EQ(idOf(ptzPresetNeighbor(list, 4, -1)), 1);
    EXPECT_EQ(idOf(ptzPresetNeighbor(list, 2, 1)), 4);
    EXPECT_EQ(idOf(ptzPresetNeighbor(list, 2, -1)), 1);
    EXPECT_EQ(idOf(ptzPresetNeighbor(list, 9, 1)), 1);
    EXPECT_EQ(idOf(ptzPresetNeighbor(list, 9, -1)), 5);
    EXPECT_EQ(ptzPresetNeighbor(list, 4, 1).value(QStringLiteral("label")).toString(), QStringLiteral("Front & back"));

    QVariantList only;
    QVariantMap door;
    door.insert(QStringLiteral("id"), 3);
    door.insert(QStringLiteral("label"), QStringLiteral("Door"));
    only.append(door);
    EXPECT_EQ(idOf(ptzPresetNeighbor(only, 0, 1)), 3);
    EXPECT_EQ(idOf(ptzPresetNeighbor(only, 3, 1)), 3);
    EXPECT_EQ(idOf(ptzPresetNeighbor(only, 3, -1)), 3);
}

TEST(PtzPresets, SaveOffersTheNumberAsTheName)
{
    EXPECT_EQ(ptzPresetName(QStringLiteral("  Gate  "), 4), QStringLiteral("Gate"));
    EXPECT_EQ(ptzPresetName(QString(), 4), QStringLiteral("4"));
    EXPECT_EQ(ptzPresetName(QStringLiteral("   "), 4), QStringLiteral("4"));
    EXPECT_EQ(ptzPresetName(QStringLiteral("Front & back"), 5), QStringLiteral("Front & back"));
    EXPECT_EQ(ptzPresetName(QStringLiteral("1234567890123456789012345"), 1).size(), ptzPresetNameLimit());
    EXPECT_TRUE(ptzPresetName(QString(), 0).isEmpty());

    const QByteArray created = ptzPresetNamedXml(QString(), 4, QStringLiteral("Front & back"));
    EXPECT_TRUE(QString::fromUtf8(created).contains(QStringLiteral("<id>4</id>")));
    EXPECT_TRUE(QString::fromUtf8(created).contains(QStringLiteral("<presetName>Front &amp; back</presetName>")));
    EXPECT_FALSE(QString::fromUtf8(created).contains(QStringLiteral("AbsoluteHigh")));

    const QString existing = QStringLiteral(
        "<PTZPreset><id>4</id><presetName>Old</presetName><AbsoluteHigh><absoluteZoom>120</absoluteZoom></AbsoluteHigh></PTZPreset>");
    const QString renamed = QString::fromUtf8(ptzPresetNamedXml(existing, 4, QStringLiteral("Gate")));
    EXPECT_TRUE(renamed.contains(QStringLiteral("<presetName>Gate</presetName>")));
    EXPECT_TRUE(renamed.contains(QStringLiteral("<absoluteZoom>120</absoluteZoom>")));
    EXPECT_FALSE(renamed.contains(QStringLiteral(">Old<")));
}

TEST(PtzHome, PresetOneStoresTheView)
{
    EXPECT_EQ(1, ptzHomePreset());
    EXPECT_TRUE(ptzPresetStoresAView(ptzHomePreset()));
    EXPECT_TRUE(ptzPresetStoresAView(32));
    EXPECT_FALSE(ptzPresetStoresAView(0));
    EXPECT_FALSE(ptzPresetStoresAView(33));
    EXPECT_FALSE(ptzPresetStoresAView(34));
}
