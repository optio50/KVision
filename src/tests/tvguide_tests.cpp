#include "tvguide.h"

#include <gtest/gtest.h>

namespace {

QByteArray sampleGuide()
{
    return QByteArrayLiteral(
        "{"
        "\"channel\":{\"item\":["
        "{\"callsign\":\"ABC\",\"title\":\"ABC News Live\",\"number\":\"2\","
        "\"guid\":{\"value\":\"99951517\"},\"genre\":[{\"value\":\"News\"}],"
        "\"properties\":{\"is_live\":\"true\"}},"
        "{\"callsign\":\"MOV-DRM\",\"title\":\"Locked Movies\",\"number\":3,"
        "\"guid\":{\"value\":\"111\"},\"genre\":[{\"value\":\"Movies\"}],"
        "\"properties\":{\"is_live\":\"true\"}},"
        "{\"callsign\":\"OLD\",\"title\":\"Not Live\",\"number\":4,"
        "\"guid\":{\"value\":\"222\"},\"genre\":\"Classic TV\","
        "\"properties\":{\"is_live\":\"false\"}},"
        "{\"callsign\":\"FOOD\",\"title\":\"Food Net\",\"number\":9,"
        "\"guid\":{\"value\":\"333\"},\"genre\":[{\"value\":\"Food\"}],"
        "\"properties\":{\"is_live\":\"true\"}},"
        "{\"callsign\":\"GARD\",\"title\":\"Garden\",\"number\":1,"
        "\"guid\":{\"value\":444},\"genre\":[{\"value\":\"Gardening\"}],"
        "\"properties\":{\"is_live\":\"true\"}},"
        "{\"callsign\":\"CMSDRM-CMS\",\"title\":\"Other Lock\",\"number\":8,"
        "\"guid\":{\"value\":\"555\"},\"genre\":[{\"value\":\"Movies\"}],"
        "\"properties\":{\"is_live\":true}}"
        "]}}");
}

} // namespace

TEST(TvGuide, ListKeepsLiveChannelsAndSkipsLockedOnes)
{
    const TvGuideList list = parseTvGuideList(sampleGuide());
    ASSERT_TRUE(list.ok);
    ASSERT_EQ(list.channels.size(), 3);
    EXPECT_EQ(list.channels.at(0).id, QStringLiteral("99951517"));
    EXPECT_EQ(list.channels.at(0).name, QStringLiteral("ABC News Live"));
    EXPECT_EQ(list.channels.at(0).genre, QStringLiteral("News"));
    EXPECT_EQ(list.channels.at(0).number, 2);
    EXPECT_EQ(list.channels.at(1).name, QStringLiteral("Food Net"));
    EXPECT_EQ(list.channels.at(2).id, QStringLiteral("444"));
    EXPECT_EQ(list.channels.at(2).genre, QStringLiteral("Gardening"));

    const QStringList categories = tvGuideCategories(list.channels);
    ASSERT_EQ(categories.size(), 3);
    EXPECT_EQ(categories.at(0), QStringLiteral("News"));
    EXPECT_EQ(categories.at(1), QStringLiteral("Food"));
    EXPECT_EQ(categories.at(2), QStringLiteral("Gardening"));
}

TEST(TvGuide, BackupListIsUsedOnlyAfterThePrimary)
{
    const QUrl primary = tvGuideChannelListUrl(tvGuidePrimaryListId());
    const QUrl backup = tvGuideChannelListUrl(tvGuideBackupListId());
    EXPECT_TRUE(primary.toString().contains(QStringLiteral("/10006.json")));
    EXPECT_TRUE(primary.toString().contains(QStringLiteral("geoId=us")));
    EXPECT_FALSE(primary.toString().contains(QStringLiteral("10032")));
    EXPECT_EQ(backup.toString(),
              QStringLiteral("https://android-tv-mds.xumo.com/v2/channels/list/10032.json"));
    EXPECT_TRUE(tvGuideNowNextUrl(tvGuidePrimaryListId()).toString().contains(QStringLiteral("/10006/")));
    EXPECT_TRUE(tvGuideNowNextUrl(tvGuideBackupListId()).toString().contains(QStringLiteral("/10032/")));
    EXPECT_TRUE(tvGuideNowNextUrl(QStringLiteral("nope")).toString().contains(QStringLiteral("/10006/")));
}

TEST(TvGuide, EmptyAndBrokenGuidesDoNotCountAsRead)
{
    EXPECT_FALSE(parseTvGuideList(QByteArrayLiteral("[]")).ok);
    EXPECT_FALSE(parseTvGuideList(QByteArray()).ok);
    const TvGuideList empty = parseTvGuideList(QByteArrayLiteral("{\"channel\":{\"item\":[]}}"));
    EXPECT_TRUE(empty.ok);
    EXPECT_TRUE(empty.channels.isEmpty());
}

TEST(TvGuide, PlayAddressFillsPlaceholdersAndDropsUnknownOnes)
{
    const QString filled = tvGuideFillStreamUri(QStringLiteral(
        "https://cdn.example/master.m3u8?p=[PLATFORM]&a=[APP_VERSION]&t=[timestamp]"
        "&b=[app_bundle]&m=[device_make]&d=[device_model]&l=[content_language]"
        "&lat=[IS_LAT]&i=[IFA]&s=[SESSION_ID]&dev=[DEVICE_ID]&x=[UNKNOWN]"));
    EXPECT_TRUE(filled.startsWith(QStringLiteral("https://cdn.example/master.m3u8?")));
    EXPECT_TRUE(filled.contains(QStringLiteral("p=web")));
    EXPECT_TRUE(filled.contains(QStringLiteral("a=1.0.0")));
    EXPECT_TRUE(filled.contains(QStringLiteral("b=web.xumo.com")));
    EXPECT_TRUE(filled.contains(QStringLiteral("m=KVision")));
    EXPECT_TRUE(filled.contains(QStringLiteral("l=en")));
    EXPECT_TRUE(filled.contains(QStringLiteral("lat=0")));
    EXPECT_FALSE(filled.contains(QLatin1Char('[')));
    EXPECT_FALSE(filled.contains(QLatin1Char(']')));
    EXPECT_FALSE(filled.contains(QStringLiteral("UNKNOWN")));
    EXPECT_FALSE(filled.contains(QStringLiteral("PLATFORM")));
}

TEST(TvGuide, CurrentShowAndPlaylistAreChosen)
{
    const QDateTime now = tvGuideTime(QStringLiteral("2026-06-01T00:30:00.250Z"));
    ASSERT_TRUE(now.isValid());

    const QJsonObject broadcast = QJsonDocument::fromJson(QByteArrayLiteral(
        "{"
        "\"ssaiStreamUrl\":\"https://cdn.example/master.m3u8?ads.xumo_channelId=[PLATFORM]\","
        "\"assets\":["
        "{\"id\":\"old\",\"start\":\"2026-06-01T00:00:00Z\",\"end\":\"2026-06-01T00:15:00Z\"},"
        "{\"id\":\"current\",\"start\":\"2026-06-01T00:15:00.000Z\",\"end\":\"2026-06-01T01:00:00Z\"},"
        "{\"id\":\"later\",\"start\":\"2026-06-01T01:00:00Z\",\"end\":\"2026-06-01T02:00:00Z\"}"
        "]"
        "}")).object();
    EXPECT_EQ(tvGuideCurrentAssetId(broadcast, now), QStringLiteral("current"));
    const QString play = tvGuideFillStreamUri(tvGuideBroadcastStream(broadcast));
    EXPECT_TRUE(play.contains(QStringLiteral("https://cdn.example/master.m3u8?")));
    EXPECT_TRUE(play.contains(QStringLiteral("ads.xumo_channelId=web")));
    EXPECT_FALSE(play.contains(QLatin1Char('[')));

    const QJsonObject asset = QJsonDocument::fromJson(QByteArrayLiteral(
        "{\"providers\":[{\"sources\":["
        "{\"type\":\"video/mp4\",\"uri\":\"https://cdn.example/a.mp4\"},"
        "{\"type\":\"application/x-mpegURL\",\"uri\":\"https://cdn.example/a.m3u8?x=[PLATFORM]\"}"
        "]}]}")).object();
    const QString fromAsset = tvGuideFillStreamUri(tvGuideAssetStream(asset));
    EXPECT_TRUE(fromAsset.startsWith(QStringLiteral("https://cdn.example/a.m3u8?")));
    EXPECT_TRUE(fromAsset.contains(QStringLiteral("x=web")));
    EXPECT_FALSE(fromAsset.contains(QStringLiteral(".mp4")));

    EXPECT_TRUE(tvGuideChannelIdOk(QStringLiteral("99951517")));
    EXPECT_FALSE(tvGuideChannelIdOk(QStringLiteral("99/../admin")));
    EXPECT_TRUE(tvGuideAssetIdOk(QStringLiteral("abc-123_Z")));
    EXPECT_FALSE(tvGuideAssetIdOk(QStringLiteral("a/b")));
}

TEST(TvGuide, LiveGuidePicksNowAndNext)
{
    const QJsonObject guide = QJsonDocument::fromJson(QByteArrayLiteral(
        "{\"results\":["
        "{\"id\":\"EP1\",\"channelId\":422,\"start\":1000,\"end\":5000},"
        "{\"id\":\"EP2\",\"channelId\":\"422\",\"start\":5000,\"end\":9000},"
        "{\"id\":\"bad/id\",\"channelId\":422,\"start\":9000,\"end\":12000},"
        "{\"id\":\"OTHER\",\"channelId\":7,\"start\":2000,\"end\":3000}"
        "]}")).object();
    const QHash<QString, TvGuideSlot> atNow = tvGuideNowAndNext(guide, 2500);
    ASSERT_TRUE(atNow.contains(QStringLiteral("422")));
    EXPECT_EQ(atNow.value(QStringLiteral("422")).nowId, QStringLiteral("EP1"));
    EXPECT_EQ(atNow.value(QStringLiteral("422")).nowStart, 1000);
    EXPECT_EQ(atNow.value(QStringLiteral("422")).nextId, QStringLiteral("EP2"));
    EXPECT_EQ(atNow.value(QStringLiteral("7")).nowId, QStringLiteral("OTHER"));
    EXPECT_TRUE(atNow.value(QStringLiteral("7")).nextId.isEmpty());

    const QHash<QString, TvGuideSlot> between = tvGuideNowAndNext(guide, 6000);
    EXPECT_EQ(between.value(QStringLiteral("422")).nowId, QStringLiteral("EP2"));
    EXPECT_TRUE(between.value(QStringLiteral("422")).nextId.isEmpty());

    EXPECT_EQ(tvGuideAssetTitle(QByteArrayLiteral("{\"title\":\" Golf Pass \"}")),
              QStringLiteral("Golf Pass"));
    EXPECT_TRUE(tvGuideAssetTitle(QByteArrayLiteral("{}")).isEmpty());
}

TEST(TvGuide, SubstreamPicksOneLighterPicture)
{
    const QString master = QStringLiteral("https://cdn.example/hls/master.m3u8?x=1");
    const int cap = tvGuideSubstreamMaxBits();
    EXPECT_EQ(cap, 2500000);

    const QByteArray ladder = QByteArrayLiteral(
        "#EXTM3U\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=7000000,RESOLUTION=1920x1080\n"
        "hi.m3u8\n"
        "#EXT-X-STREAM-INF:AVERAGE-BANDWIDTH=400000,BANDWIDTH=2000000,RESOLUTION=854x480\n"
        "mid.m3u8\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=450000,RESOLUTION=426x240\n"
        "low.m3u8\n");
    const QString mid = tvGuidePickPlayUrl(master, ladder, cap);
    EXPECT_EQ(mid, QStringLiteral("https://cdn.example/hls/mid.m3u8"));
    EXPECT_FALSE(mid.contains(QStringLiteral("x=1")));

    const QByteArray tooHeavy = QByteArrayLiteral(
        "#EXTM3U\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=7000000,RESOLUTION=1920x1080\n"
        "hi.m3u8\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=3000000,RESOLUTION=1280x720\n"
        "smaller.m3u8\n");
    EXPECT_EQ(tvGuidePickPlayUrl(master, tooHeavy, cap),
              QStringLiteral("https://cdn.example/hls/smaller.m3u8"));

    const QByteArray alreadyOne = QByteArrayLiteral(
        "#EXTM3U\n"
        "#EXT-X-TARGETDURATION:6\n"
        "#EXTINF:6.006,\n"
        "https://cdn.example/seg.ts\n");
    EXPECT_EQ(tvGuidePickPlayUrl(master, alreadyOne, cap), master);

    const QByteArray absolute = QByteArrayLiteral(
        "#EXTM3U\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=7000000,RESOLUTION=1920x1080\n"
        "hi.m3u8\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=2000000,RESOLUTION=854x480\n"
        "https://other.example/mid.m3u8?y=2\n");
    EXPECT_EQ(tvGuidePickPlayUrl(master, absolute, cap),
              QStringLiteral("https://other.example/mid.m3u8?y=2"));

    const QByteArray audioOnlyBesideHeavy = QByteArrayLiteral(
        "#EXTM3U\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=128000,CODECS=\"mp4a.40.2\"\n"
        "audio.m3u8\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=7000000,RESOLUTION=1920x1080\n"
        "hi.m3u8\n");
    EXPECT_EQ(tvGuidePickPlayUrl(master, audioOnlyBesideHeavy, cap),
              QStringLiteral("https://cdn.example/hls/hi.m3u8"));

    const QByteArray pictureWithoutResolution = QByteArrayLiteral(
        "#EXTM3U\n"
        "#EXT-X-I-FRAME-STREAM-INF:BANDWIDTH=2000000,RESOLUTION=640x360,URI=\"iframe.m3u8\"\n"
        "trap.m3u8\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=1300000,CODECS=\"avc1.64001e,mp4a.40.2\"\n"
        "picture.m3u8\n");
    EXPECT_EQ(tvGuidePickPlayUrl(master, pictureWithoutResolution, cap),
              QStringLiteral("https://cdn.example/hls/picture.m3u8"));

    EXPECT_EQ(tvGuidePickPlayUrl(master, QByteArray(), cap), master);
}

TEST(TvGuide, FormatsButtonListsPictureSizes)
{
    const QString master = QStringLiteral("https://cdn.example/hls/master.m3u8?x=1");
    const QByteArray ladder = QByteArrayLiteral(
        "#EXTM3U\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=7000000,RESOLUTION=1920x1080\n"
        "hi.m3u8\n"
        "#EXT-X-STREAM-INF:AVERAGE-BANDWIDTH=400000,BANDWIDTH=2000000,RESOLUTION=854x480\n"
        "mid.m3u8\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=450000,RESOLUTION=426x240\n"
        "low.m3u8\n");
    const QVector<TvGuidePicture> pictures = tvGuidePictures(master, ladder);
    ASSERT_EQ(pictures.size(), 3);
    EXPECT_EQ(pictures.at(0).label, QStringLiteral("1080p 7.0M"));
    EXPECT_EQ(pictures.at(0).button, QStringLiteral("1080p"));
    EXPECT_EQ(pictures.at(1).label, QStringLiteral("480p 2.0M"));
    EXPECT_EQ(pictures.at(1).button, QStringLiteral("480p"));
    EXPECT_EQ(pictures.at(2).label, QStringLiteral("240p 450k"));
    EXPECT_EQ(pictures.at(2).button, QStringLiteral("240p"));
    EXPECT_TRUE(pictures.at(0).url.endsWith(QStringLiteral("/hi.m3u8")));
    EXPECT_FALSE(pictures.at(0).url.contains(QStringLiteral("x=1")));

    const QString chosen = tvGuidePickPlayUrl(master, ladder, tvGuideSubstreamMaxBits());
    QString chosenId;
    for (const TvGuidePicture &picture : pictures) {
        if (picture.url == chosen)
            chosenId = picture.id;
    }
    EXPECT_EQ(chosenId, pictures.at(1).id);

    const QByteArray skipped = QByteArrayLiteral(
        "#EXTM3U\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=128000,CODECS=\"mp4a.40.2\"\n"
        "audio.m3u8\n"
        "#EXT-X-I-FRAME-STREAM-INF:BANDWIDTH=2000000,RESOLUTION=640x360,URI=\"iframe.m3u8\"\n"
        "trap.m3u8\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=1300000,CODECS=\"avc1.64001e,mp4a.40.2\"\n"
        "picture.m3u8\n");
    const QVector<TvGuidePicture> kept = tvGuidePictures(master, skipped);
    ASSERT_EQ(kept.size(), 1);
    EXPECT_EQ(kept.at(0).button, QStringLiteral("Picture"));
    EXPECT_EQ(kept.at(0).label, QStringLiteral("Picture 1.3M"));
    EXPECT_TRUE(kept.at(0).url.endsWith(QStringLiteral("/picture.m3u8")));

    const QByteArray twins = QByteArrayLiteral(
        "#EXTM3U\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=2000000,RESOLUTION=1280x720\n"
        "a.m3u8\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=2000000,RESOLUTION=1280x720\n"
        "b.m3u8\n");
    const QVector<TvGuidePicture> same = tvGuidePictures(master, twins);
    ASSERT_EQ(same.size(), 2);
    EXPECT_NE(same.at(0).id, same.at(1).id);
    EXPECT_EQ(tvGuidePickPlayUrl(master, twins, tvGuideSubstreamMaxBits()),
              QStringLiteral("https://cdn.example/hls/b.m3u8"));

    EXPECT_TRUE(tvGuidePictures(master, QByteArray()).isEmpty());
}

TEST(TvGuide, MenuNeedsThePublicInternet)
{
    EXPECT_TRUE(tvGuideWanReachable(204));
    EXPECT_FALSE(tvGuideWanReachable(200));
    EXPECT_FALSE(tvGuideWanReachable(302));
    EXPECT_FALSE(tvGuideWanReachable(0));

    EXPECT_TRUE(tvGuideMenuVisible(true, false));
    EXPECT_FALSE(tvGuideMenuVisible(false, false));
    EXPECT_TRUE(tvGuideMenuVisible(false, true));
    EXPECT_TRUE(tvGuideMenuVisible(true, true));
}
