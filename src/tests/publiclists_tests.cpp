#include "publiclists.h"

#include <gtest/gtest.h>

namespace {

QByteArray marylandSample()
{
    return QByteArrayLiteral(
        "{"
        "\"data\":["
        "{\"id\":\"aaa\",\"cctvIp\":\"strmr5.sha.maryland.gov\",\"description\":\"I-270 at Old Hundred\","
        "\"cameraCategories\":[\"Wash. DC\"],\"opStatus\":\"OK\",\"commMode\":\"ONLINE\"},"
        "{\"id\":\"bbb\",\"cctvIp\":\"strmr5.sha.maryland.gov\",\"description\":\"Down camera\","
        "\"cameraCategories\":[\"Baltimore\"],\"opStatus\":\"COMM_FAILURE\",\"commMode\":\"ONLINE\"},"
        "{\"id\":\"ccc\",\"cctvIp\":\"strmr5.sha.maryland.gov\",\"description\":\"Offline camera\","
        "\"cameraCategories\":[\"Annapolis\"],\"opStatus\":\"OK\",\"commMode\":\"OFFLINE\"},"
        "{\"id\":\"ddd\",\"cctvIp\":\"strmr5.sha.maryland.gov\",\"description\":\"Weak camera\","
        "\"cameraCategories\":[\"Baltimore\"],\"opStatus\":\"COMM_MARGINAL\",\"commMode\":\"ONLINE\"},"
        "{\"id\":\"eee\",\"cctvIp\":\"strmr5.sha.maryland.gov\",\"description\":\"Player page only\","
        "\"publicVideoURL\":\"https://chart.maryland.gov/Video/GetVideo/eee\","
        "\"cameraCategories\":[\"Annapolis\"],\"opStatus\":\"OK\",\"commMode\":\"ONLINE\"}"
        "]}");
}

} // namespace

TEST(PublicLists, MarylandBuildsPlaylistAndSkipsDown)
{
    const PublicListResult all = parsePublicCameraList(marylandSample(), false, QString());
    EXPECT_TRUE(all.ok);
    EXPECT_EQ(all.cameras.size(), 5);
    EXPECT_EQ(all.cameras.at(0).url, QStringLiteral("https://strmr5.sha.maryland.gov/rtplive/aaa/playlist.m3u8"));
    EXPECT_EQ(all.cameras.at(0).label, QStringLiteral("I-270 at Old Hundred"));
    EXPECT_EQ(all.cameras.at(4).url, QStringLiteral("https://strmr5.sha.maryland.gov/rtplive/eee/playlist.m3u8"));

    const PublicListResult up = parsePublicCameraList(marylandSample(), true, QString());
    EXPECT_EQ(up.cameras.size(), 3);
    EXPECT_EQ(up.cameras.at(0).label, QStringLiteral("I-270 at Old Hundred"));
    EXPECT_EQ(up.cameras.at(1).label, QStringLiteral("Weak camera"));
    EXPECT_EQ(up.cameras.at(2).label, QStringLiteral("Player page only"));
    EXPECT_EQ(up.regions.size(), 3);
}

TEST(PublicLists, RegionFilterUsesTheSamePageCount)
{
    const PublicListResult baltimore = parsePublicCameraList(marylandSample(), true, QStringLiteral("baltimore"));
    EXPECT_EQ(baltimore.cameras.size(), 1);
    EXPECT_EQ(baltimore.cameras.at(0).label, QStringLiteral("Weak camera"));
    EXPECT_EQ(publicListPageCount(baltimore.cameras.size()), 1);
    EXPECT_EQ(baltimore.regions.size(), 3);
}

TEST(PublicLists, GenericStreamsKeepAPasswordAndSkipStills)
{
    const QByteArray json = QByteArrayLiteral(
        "["
        "{\"name\":\"Kings Beach\",\"url\":\"https://user:secret@wzmedia.dot.ca.gov/path/live.m3u8\"},"
        "{\"name\":\"Still\",\"url\":\"https://example.com/snap.jpg\"},"
        "{\"name\":\"Page\",\"publicVideoURL\":\"https://chart.maryland.gov/Video/GetVideo/abc\"},"
        "{\"location\":\"Glacier Highway\",\"stream\":\"rtsp://viewer:p%40ss@511.example/live\"}"
        "]");
    const PublicListResult parsed = parsePublicCameraList(json, true, QString());
    ASSERT_EQ(parsed.cameras.size(), 2);
    EXPECT_EQ(parsed.cameras.at(0).url, QStringLiteral("https://user:secret@wzmedia.dot.ca.gov/path/live.m3u8"));
    EXPECT_EQ(parsed.cameras.at(0).label, QStringLiteral("Kings Beach"));
    EXPECT_EQ(parsed.cameras.at(1).url, QStringLiteral("rtsp://viewer:p%40ss@511.example/live"));
    EXPECT_EQ(parsed.cameras.at(1).label, QStringLiteral("Glacier Highway"));
}

TEST(PublicLists, PageCountAndJump)
{
    EXPECT_EQ(publicListPageCount(0), 0);
    EXPECT_EQ(publicListPageCount(4), 1);
    EXPECT_EQ(publicListPageCount(5), 2);
    EXPECT_EQ(publicListPageCount(553), 139);
    EXPECT_EQ(publicListPageCount(469), 118);
    EXPECT_EQ(publicListClampPage(4, 0), 0);
    EXPECT_EQ(publicListClampPage(0, 62), 1);
    EXPECT_EQ(publicListClampPage(12, 62), 12);
    EXPECT_EQ(publicListClampPage(99, 62), 62);
}

TEST(PublicLists, PageNames)
{
    QVector<PublicCamera> cameras;
    const char *labels[] = { "One", "  ", "Three", "Four", "Five" };
    for (const char *label : labels) {
        PublicCamera camera;
        camera.label = QString::fromUtf8(label);
        camera.url = QStringLiteral("https://example.test/a.m3u8");
        cameras.append(camera);
    }
    EXPECT_EQ(publicListPageNameList(cameras, 1), QStringLiteral("One\nThree\nFour"));
    EXPECT_EQ(publicListPageNameList(cameras, 2), QStringLiteral("Five"));
    EXPECT_TRUE(publicListPageNameList(cameras, 3).isEmpty());
    EXPECT_TRUE(publicListPageNameList(cameras, 0).isEmpty());
    EXPECT_TRUE(publicListPageNameList({}, 1).isEmpty());
}

TEST(PublicLists, RegionFromAnotherListMatchesNothing)
{
    const QByteArray json = QByteArrayLiteral(
        "[{\"name\":\"Baltimore camera\",\"cctvIp\":\"strmr.example\",\"id\":\"baltimore1\",\"opStatus\":\"OK\",\"cameraCategories\":[\"Baltimore\"]},"
        "{\"name\":\"Annapolis camera\",\"cctvIp\":\"strmr.example\",\"id\":\"annapolis1\",\"opStatus\":\"OK\",\"cameraCategories\":[\"Annapolis\"]}]");
    const PublicListResult filtered = parsePublicCameraList(json, true, QStringLiteral("Placer"));
    EXPECT_TRUE(filtered.cameras.isEmpty());
    EXPECT_EQ(filtered.regions.size(), 2);
    const PublicListResult all = parsePublicCameraList(json, true, QString());
    EXPECT_EQ(all.cameras.size(), 2);
}

TEST(PublicLists, CaltransAnd511Views)
{
    const QByteArray caltrans = QByteArrayLiteral(
        "{\"data\":[{\"cctv\":{\"inService\":\"true\",\"location\":{\"locationName\":\"Kings Beach\",\"nearbyPlace\":\"Tahoe\",\"district\":\"3\",\"route\":\"SR-28\"},"
        "\"imageData\":{\"streamingVideoURL\":\"https://wzmedia.dot.ca.gov/D3/Kings.stream/playlist.m3u8\"}}},"
        "{\"cctv\":{\"inService\":\"false\",\"location\":{\"locationName\":\"Closed\"},"
        "\"imageData\":{\"streamingVideoURL\":\"https://wzmedia.dot.ca.gov/D3/Closed.stream/playlist.m3u8\"}}},"
        "{\"cctv\":{\"inService\":\"true\",\"location\":{\"locationName\":\"No video\"},"
        "\"imageData\":{\"streamingVideoURL\":\"Not Reported\"}}}]}");
    const PublicListResult california = parsePublicCameraList(caltrans, true, QString());
    ASSERT_EQ(california.cameras.size(), 1);
    EXPECT_EQ(california.cameras.at(0).label, QStringLiteral("Kings Beach Tahoe"));
    EXPECT_EQ(california.cameras.at(0).url, QStringLiteral("https://wzmedia.dot.ca.gov/D3/Kings.stream/playlist.m3u8"));
    EXPECT_EQ(california.cameras.at(0).region, QStringLiteral("3"));

    const QByteArray views = QByteArrayLiteral(
        "[{\"Location\":\"I-20 at Monkhouse\",\"Roadway\":\"I-20\",\"Views\":["
        "{\"VideoUrl\":\"https://stream.example/a/playlist.m3u8\",\"Status\":\"Enabled\",\"Description\":\"east\"},"
        "{\"VideoUrl\":\"https://stream.example/b/playlist.m3u8\",\"Status\":\"Disabled\"}"
        "]}]");
    const PublicListResult state = parsePublicCameraList(views, true, QString());
    ASSERT_EQ(state.cameras.size(), 1);
    EXPECT_EQ(state.cameras.at(0).url, QStringLiteral("https://stream.example/a/playlist.m3u8"));
    EXPECT_TRUE(state.cameras.at(0).label.contains(QStringLiteral("Monkhouse")));
}

TEST(PublicLists, DelawareAndCountryCode)
{
    const QByteArray delaware = QByteArrayLiteral(
        "{\"videoCameras\":["
        "{\"title\":\"DE 1 at Milford\",\"county\":\"Kent\",\"enabled\":true,\"status\":\"Active\","
        "\"urls\":{\"m3u8\":\"http://video.deldot.gov/live/KCAM001.stream/playlist.m3u8\","
        "\"m3u8s\":\"https://video.deldot.gov/live/KCAM001.stream/playlist.m3u8\"}},"
        "{\"title\":\"Down\",\"county\":\"Sussex\",\"status\":\"Unavailable\","
        "\"urls\":{\"m3u8s\":\"https://video.deldot.gov/live/off.stream/playlist.m3u8\"}}"
        "]}");
    const PublicListResult roads = parsePublicCameraList(delaware, true, QString());
    ASSERT_EQ(roads.cameras.size(), 1);
    EXPECT_EQ(roads.cameras.at(0).label, QStringLiteral("DE 1 at Milford"));
    EXPECT_EQ(roads.cameras.at(0).url, QStringLiteral("https://video.deldot.gov/live/KCAM001.stream/playlist.m3u8"));
    EXPECT_EQ(roads.cameras.at(0).region, QStringLiteral("Kent"));
    ASSERT_EQ(roads.regions.size(), 1);

    const QByteArray world = QByteArrayLiteral(
        "{\"type\":\"FeatureCollection\",\"features\":[{\"type\":\"Feature\",\"properties\":{"
        "\"name\":\"Agder\",\"url\":\"https://kamera.vegvesen.no/public/1029002_1/manifest.m3u8\","
        "\"country_code\":\"NO\",\"status\":\"active\"}}]}");
    const PublicListResult norway = parsePublicCameraList(world, true, QStringLiteral("NO"));
    ASSERT_EQ(norway.cameras.size(), 1);
    EXPECT_EQ(norway.cameras.at(0).label, QStringLiteral("Agder"));
    EXPECT_EQ(norway.cameras.at(0).region, QStringLiteral("NO"));
}

TEST(PublicLists, CaliforniaPageBecomesAList)
{
    const QString page = QStringLiteral(
        "<html><script>\n"
        "var routePlace=\"SR-28 : Kings Beach\";\n"
        "var locationName=\"Hwy 28 at Hwy 267 Kings Beach\";\n"
        "var posterURL=\"https://cwwp2.dot.ca.gov/data/d3/cctv/image/x/x.jpg\";\n"
        "var videoStreamURL=\"https://wzmedia.dot.ca.gov/D3/28_JCT267_JWO_KINGS_BEACH_PLA28_EB.stream/playlist.m3u8\";\n"
        "</script></html>");
    const PublicCamera camera = publicListCameraFromHtml(page);
    EXPECT_EQ(camera.label, QStringLiteral("Hwy 28 at Hwy 267 Kings Beach"));
    EXPECT_EQ(camera.url, QStringLiteral("https://wzmedia.dot.ca.gov/D3/28_JCT267_JWO_KINGS_BEACH_PLA28_EB.stream/playlist.m3u8"));

    const QString index = QStringLiteral(
        "<table><tr>"
        "<td>SR-89</td><td>Placer</td><td>Tahoe City</td>"
        "<td><a href=\"http://cwwp2.dot.ca.gov/vm/loc/d3/hwy89atgranlibakken.htm\">Hwy 89 at Granlibakken</a></td>"
        "</tr><tr>"
        "<td>SR-91</td><td>Orange</td><td>Anaheim</td>"
        "<td><a href=\"https://dot.ca.gov/conditions-of-use\">Conditions Of Use</a></td>"
        "</tr><tr>"
        "<td>SR-91</td><td>Orange</td><td>Anaheim</td>"
        "<td><a href=\"/vm/loc/d12/sr91132harborboulevard.htm\">SR-91 : (132) Harbor Boulevard</a></td>"
        "</tr></table>");
    const QVector<PublicListLink> links = publicListCaltransLinks(index, QUrl(californiaPublicListUrl()));
    ASSERT_EQ(links.size(), 2);
    EXPECT_EQ(links.at(0).label, QStringLiteral("Hwy 89 at Granlibakken"));
    EXPECT_EQ(links.at(0).region, QStringLiteral("Placer"));
    EXPECT_TRUE(links.at(0).url.endsWith(QStringLiteral("/hwy89atgranlibakken.htm")));
    EXPECT_EQ(links.at(1).region, QStringLiteral("Orange"));

    QVector<PublicCamera> cameras;
    cameras.append(camera);
    cameras.last().region = QStringLiteral("Placer");
    const PublicListResult parsed = parsePublicCameraList(publicListCamerasToJson(cameras), true, QStringLiteral("Placer"));
    ASSERT_EQ(parsed.cameras.size(), 1);
    EXPECT_EQ(parsed.cameras.at(0).label, camera.label);
    EXPECT_EQ(parsed.cameras.at(0).region, QStringLiteral("Placer"));
}

TEST(PublicLists, StatePackKeepsPlaylistsAndSkipsStills)
{
    const QByteArray json = QByteArrayLiteral(
        "{\"pack\":\"US-AL\",\"cams\":["
        "{\"name\":\"I-10 McDonald Rd\",\"stype\":\"m3u8\",\"status\":\"unknown\",\"region\":\"AL\",\"place\":\"Mobile\","
        "\"stream\":\"https://cdn3.wowza.com/live/mob-cam.stream/playlist.m3u8\"},"
        "{\"name\":\"Still\",\"stype\":\"image\",\"status\":\"unknown\","
        "\"stream\":\"https://images.example/current/preview/1.jpg\"},"
        "{\"name\":\"Closed\",\"stype\":\"m3u8\",\"status\":\"Offline\","
        "\"stream\":\"https://cdn3.wowza.com/live/closed.stream/playlist.m3u8\"}"
        "]}");
    const PublicListResult parsed = parsePublicCameraList(json, true, QString());
    ASSERT_TRUE(parsed.ok);
    ASSERT_EQ(parsed.cameras.size(), 1);
    EXPECT_EQ(parsed.cameras.at(0).label, QStringLiteral("I-10 McDonald Rd"));
    EXPECT_EQ(parsed.cameras.at(0).region, QStringLiteral("Mobile"));
    EXPECT_TRUE(parsed.cameras.at(0).url.endsWith(QStringLiteral("/playlist.m3u8")));
    ASSERT_EQ(parsed.regions.size(), 1);
    EXPECT_EQ(parsed.regions.at(0), QStringLiteral("Mobile"));
}

TEST(PublicLists, TexasPackKeepsPlaylistsAndAddsTheTicket)
{
    EXPECT_TRUE(texasPublicListUrl().endsWith(QStringLiteral("/states/TX.json")));
    const QByteArray json = QByteArrayLiteral(
        "{\"type\":\"FeatureCollection\",\"features\":["
        "{\"type\":\"Feature\",\"properties\":{\"name\":\"IH20 @ Rattlesnake Gap\",\"county\":\"Abilene\",\"roadway\":\"IH20\","
        "\"directions\":[{\"snapshot\":null,\"video\":\"https://s77.us-east-1.skyvdn.com/rtplive/TX_ABL_008/playlist.m3u8\",\"label\":\"EB\"}]}},"
        "{\"type\":\"Feature\",\"properties\":{\"name\":\"Still only\",\"county\":\"Austin\","
        "\"directions\":[{\"snapshot\":\"https://example.com/a.jpg\",\"video\":null,\"label\":\"\"}]}}"
        "]}");
    const PublicListResult parsed = parsePublicCameraList(json, true, QString());
    ASSERT_TRUE(parsed.ok);
    ASSERT_EQ(parsed.cameras.size(), 1);
    EXPECT_EQ(parsed.cameras.at(0).label, QStringLiteral("IH20 @ Rattlesnake Gap EB"));
    EXPECT_EQ(parsed.cameras.at(0).region, QStringLiteral("Abilene"));
    EXPECT_TRUE(publicListNeedsTexasTicket(parsed.cameras.at(0).url));
    EXPECT_FALSE(publicListNeedsTexasTicket(QStringLiteral("https://video.deldot.gov/live/KCAM001.stream/playlist.m3u8")));
    const QString signedUrl = publicListWithTexasTicket(parsed.cameras.at(0).url, QStringLiteral("aaa.bbb.ccc"));
    EXPECT_TRUE(signedUrl.contains(QStringLiteral("token=aaa.bbb.ccc")));
    EXPECT_FALSE(parsed.cameras.at(0).url.contains(QStringLiteral("token=")));

    const QByteArray payload = QByteArrayLiteral("{\"exp\":1893456000}");
    const QString ticket = QStringLiteral("hdr.")
        + QString::fromLatin1(payload.toBase64(QByteArray::Base64UrlEncoding))
        + QStringLiteral(".sig");
    const QDateTime now = QDateTime::fromSecsSinceEpoch(1893456000 - 100, Qt::UTC);
    EXPECT_EQ(publicListTexasTicketSecondsLeft(ticket, now), 100);
    EXPECT_EQ(publicListTexasTicketSecondsLeft(QStringLiteral("not-a-ticket"), now), -1);
}

TEST(PublicLists, ABrokenFileIsNotAList)
{
    const PublicListResult parsed = parsePublicCameraList(QByteArrayLiteral("not json"), true, QString());
    EXPECT_FALSE(parsed.ok);
    EXPECT_TRUE(parsed.cameras.isEmpty());
    EXPECT_FALSE(parsed.error.isEmpty());
}
