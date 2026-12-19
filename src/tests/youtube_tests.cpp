#include "ffmpeglog.h"
#include "youtube.h"
#include "youtubeframe.h"

extern "C" {
#include <libavutil/log.h>
}

#include <fcntl.h>
#include <unistd.h>

#include <string>

#include <gtest/gtest.h>

namespace {

YouTubeChannel findId(const QVector<YouTubeChannel> &list, const QString &id)
{
    const int at = youtubeIndexOf(list, id);
    EXPECT_GE(at, 0);
    if (at < 0)
        return {};
    return list.at(at);
}

} // namespace

TEST(YouTube, LiveAndWatchAddressesAreKept)
{
    EXPECT_EQ(youtubeNormalize(QStringLiteral("https://www.youtube.com/@SkyNews/live")),
              QStringLiteral("https://www.youtube.com/@SkyNews/live"));
    EXPECT_EQ(youtubeNormalize(QStringLiteral("http://youtube.com/@NBCNews/live/")),
              QStringLiteral("https://www.youtube.com/@NBCNews/live"));
    EXPECT_EQ(youtubeNormalize(QStringLiteral("https://www.youtube.com/watch?v=abcdefghijk&list=PLunused")),
              QStringLiteral("https://www.youtube.com/watch?v=abcdefghijk"));
    EXPECT_EQ(youtubeNormalize(QStringLiteral("https://youtu.be/abcdefghijk")),
              QStringLiteral("https://youtu.be/abcdefghijk"));
    EXPECT_EQ(youtubeNormalize(QStringLiteral("https://www.youtube.com/live/abcdefghijk")),
              QStringLiteral("https://www.youtube.com/live/abcdefghijk"));
    EXPECT_EQ(youtubeNormalize(QStringLiteral("https://www.youtube.com/embed/abcdefghijk")),
              QStringLiteral("https://www.youtube.com/embed/abcdefghijk"));
    EXPECT_EQ(youtubeNormalize(QStringLiteral("https://www.youtube.com/channel/UCexample/live")),
              QStringLiteral("https://www.youtube.com/channel/UCexample/live"));
}

TEST(YouTube, PlaylistsAndChannelHomesAreRefused)
{
    EXPECT_TRUE(youtubeNormalize(QStringLiteral("https://www.youtube.com/playlist?list=PLunused")).isEmpty());
    EXPECT_TRUE(youtubeNormalize(QStringLiteral("https://www.youtube.com/@SkyNews")).isEmpty());
    EXPECT_TRUE(youtubeNormalize(QStringLiteral("https://www.youtube.com/@SkyNews/streams")).isEmpty());
    EXPECT_TRUE(youtubeNormalize(QStringLiteral("https://www.youtube.com/results?search_query=news")).isEmpty());
    EXPECT_TRUE(youtubeNormalize(QStringLiteral("https://www.youtube.com/shorts/abcdefghijk")).isEmpty());
    EXPECT_TRUE(youtubeNormalize(QStringLiteral("https://example.com/watch?v=abcdefghijk")).isEmpty());
    EXPECT_FALSE(youtubeIsPage(QStringLiteral("https://example.com/live.m3u8")));
    EXPECT_TRUE(youtubeIsPage(QStringLiteral("https://www.youtube.com/@SkyNews/live")));
}

TEST(YouTube, FirstMediaLineIsThePicture)
{
    const QString output = QStringLiteral(
        "WARNING: something\n"
        "https://rr3---sn.googlevideo.com/videoplayback?id=1\n"
        "https://rr3---sn.googlevideo.com/audio\n");
    EXPECT_EQ(youtubeMediaLine(output),
              QStringLiteral("https://rr3---sn.googlevideo.com/videoplayback?id=1"));
    EXPECT_TRUE(youtubeMediaLine(QStringLiteral("WARNING: only\n")).isEmpty());
    EXPECT_EQ(youtubeErrorLine(QStringLiteral("WARNING: skip\nERROR: private video\n")),
              QStringLiteral("ERROR: private video"));
    EXPECT_EQ(youtubeErrorLine(QStringLiteral("")),
              QStringLiteral("yt-dlp could not find a picture."));
}

TEST(YouTube, NewsDefaultsIncludeSkyAndATickSurvivesReload)
{
    const QVector<YouTubeChannel> fresh = youtubeBuiltins();
    ASSERT_EQ(fresh.size(), 11);
    EXPECT_EQ(findId(fresh, QStringLiteral("sky")).name, QStringLiteral("Sky News"));
    EXPECT_EQ(findId(fresh, QStringLiteral("sky")).url, QStringLiteral("https://www.youtube.com/@SkyNews/live"));
    EXPECT_EQ(findId(fresh, QStringLiteral("aljazeera")).name, QStringLiteral("Al Jazeera English"));
    EXPECT_EQ(findId(fresh, QStringLiteral("dw")).name, QStringLiteral("DW News"));
    EXPECT_EQ(findId(fresh, QStringLiteral("france24")).name, QStringLiteral("France 24 English"));
    EXPECT_TRUE(findId(fresh, QStringLiteral("nbc")).enabled);

    QVector<YouTubeChannel> edited = fresh;
    ASSERT_TRUE(youtubeSetEnabled(edited, QStringLiteral("sky"), false));
    EXPECT_FALSE(youtubeRemove(edited, QStringLiteral("sky")));
    EXPECT_EQ(edited.size(), 11);

    const QVector<YouTubeChannel> loaded = youtubeApplySaved(youtubeSaveJson(edited));
    EXPECT_FALSE(findId(loaded, QStringLiteral("sky")).enabled);
    EXPECT_TRUE(findId(loaded, QStringLiteral("nbc")).enabled);
    EXPECT_TRUE(findId(loaded, QStringLiteral("france24")).enabled);
    EXPECT_TRUE(findId(loaded, QStringLiteral("ntd")).enabled);
    EXPECT_TRUE(findId(loaded, QStringLiteral("rav")).enabled);
    EXPECT_EQ(findId(loaded, QStringLiteral("rav")).url, youtubeRavFeed());
    EXPECT_EQ(findId(loaded, QStringLiteral("oan")).url, youtubeOanMaster());
    EXPECT_EQ(findId(loaded, QStringLiteral("oan-klowd")).url, youtubeOanKlowd());
    EXPECT_EQ(loaded.size(), 11);

    const QVector<YouTubeChannel> menu = youtubeMenu(loaded);
    EXPECT_EQ(menu.size(), 10);
    const QStringList groups = youtubeGroups(loaded);
    EXPECT_EQ(groups.at(0), QStringLiteral("News"));
    EXPECT_EQ(groups.at(1), QStringLiteral("Classic TV"));
    EXPECT_EQ(groups.at(2), QStringLiteral("Movies"));
}

TEST(YouTube, AUserChannelCanBeRemovedAndADuplicateIsRefused)
{
    QVector<YouTubeChannel> list = youtubeBuiltins();
    EXPECT_EQ(youtubeAdd(list, QStringLiteral("  "), QStringLiteral("News"),
                         QStringLiteral("https://www.youtube.com/@Example/live"), QStringLiteral("u-1")),
              QStringLiteral("Type a name."));
    EXPECT_EQ(youtubeAdd(list, QStringLiteral("Example"), QStringLiteral("News"),
                         QStringLiteral("https://www.youtube.com/@SkyNews/live"), QStringLiteral("u-1")),
              QStringLiteral("That channel is already in the list."));
    EXPECT_TRUE(youtubeAdd(list, QStringLiteral("Example"), QStringLiteral("Classic TV"),
                           QStringLiteral("https://www.youtube.com/@Example/live"), QStringLiteral("u-1")).isEmpty());
    EXPECT_EQ(list.size(), 12);
    EXPECT_FALSE(list.last().builtin);
    EXPECT_TRUE(list.last().enabled);

    const QVector<YouTubeChannel> loaded = youtubeApplySaved(youtubeSaveJson(list));
    EXPECT_EQ(findId(loaded, QStringLiteral("u-1")).name, QStringLiteral("Example"));
    EXPECT_EQ(findId(loaded, QStringLiteral("u-1")).group, QStringLiteral("Classic TV"));
    EXPECT_TRUE(youtubeRemove(list, QStringLiteral("u-1")));
    EXPECT_EQ(list.size(), 11);
    EXPECT_FALSE(youtubeRemove(list, QStringLiteral("u-1")));

    const QByteArray junk = QByteArrayLiteral("[{\"id\":\"not-a-builtin\",\"builtin\":true,\"enabled\":false}]");
    EXPECT_EQ(youtubeApplySaved(junk).size(), 11);
    EXPECT_TRUE(findId(youtubeApplySaved(junk), QStringLiteral("sky")).enabled);
}

TEST(YouTube, NtdPlaysThe480PictureFromThePlaylist)
{
    const YouTubeChannel ntd = findId(youtubeBuiltins(), QStringLiteral("ntd"));
    EXPECT_EQ(ntd.name, QStringLiteral("NTD"));
    EXPECT_EQ(ntd.group, QStringLiteral("News"));
    EXPECT_EQ(ntd.url, youtubeNtdMaster());
    EXPECT_TRUE(ntd.enabled);
    EXPECT_TRUE(ntd.builtin);
    EXPECT_TRUE(youtubeIsDirectStream(ntd.url));
    EXPECT_TRUE(youtubeIsDirectStream(QStringLiteral("  ") + ntd.url + QStringLiteral("/")));
    EXPECT_FALSE(youtubeIsPage(ntd.url));
    EXPECT_FALSE(youtubeIsDirectStream(QStringLiteral("https://www.youtube.com/@SkyNews/live")));
    EXPECT_FALSE(youtubeIsDirectStream(QStringLiteral("https://example.com/live.m3u8")));
    EXPECT_EQ(youtubeDirectBitrate(), 2000000);
    QVector<YouTubeChannel> list = youtubeBuiltins();
    EXPECT_FALSE(youtubeRemove(list, QStringLiteral("ntd")));
    EXPECT_EQ(list.size(), 11);
}

TEST(YouTube, OanOffersTheAntennaFeedAndTheKlowdFeed)
{
    const YouTubeChannel oan = findId(youtubeBuiltins(), QStringLiteral("oan"));
    EXPECT_EQ(oan.name, QStringLiteral("OAN Amagi"));
    EXPECT_EQ(oan.group, QStringLiteral("News"));
    EXPECT_EQ(youtubeMenuFolder(oan), QStringLiteral("OAN"));
    EXPECT_EQ(youtubeMenuChoice(oan), QStringLiteral("Amagi"));
    EXPECT_EQ(oan.url, youtubeOanMaster());
    EXPECT_TRUE(oan.enabled);
    EXPECT_TRUE(oan.builtin);
    EXPECT_TRUE(youtubeIsDirectStream(oan.url));
    EXPECT_TRUE(youtubeIsDirectStream(QStringLiteral("  ") + oan.url + QStringLiteral("/")));
    EXPECT_FALSE(youtubeIsPage(oan.url));
    EXPECT_FALSE(youtubeIsNewsFeed(oan.url));

    const YouTubeChannel klowd = findId(youtubeBuiltins(), QStringLiteral("oan-klowd"));
    EXPECT_EQ(klowd.name, QStringLiteral("OAN Klowd"));
    EXPECT_EQ(klowd.group, QStringLiteral("News"));
    EXPECT_EQ(youtubeMenuFolder(klowd), QStringLiteral("OAN"));
    EXPECT_EQ(youtubeMenuChoice(klowd), QStringLiteral("Klowd"));
    EXPECT_TRUE(youtubeMenuFolder(findId(youtubeBuiltins(), QStringLiteral("ntd"))).isEmpty());
    EXPECT_EQ(klowd.url, youtubeOanKlowd());
    EXPECT_TRUE(klowd.enabled);
    EXPECT_TRUE(klowd.builtin);
    EXPECT_TRUE(youtubeIsDirectStream(klowd.url));
    EXPECT_TRUE(youtubeIsDirectStream(QStringLiteral("  ") + klowd.url + QStringLiteral("/")));
    EXPECT_FALSE(youtubeIsPage(klowd.url));
    EXPECT_FALSE(youtubeIsNewsFeed(klowd.url));
    EXPECT_NE(oan.url, klowd.url);

    QVector<YouTubeChannel> list = youtubeBuiltins();
    EXPECT_FALSE(youtubeRemove(list, QStringLiteral("oan")));
    EXPECT_FALSE(youtubeRemove(list, QStringLiteral("oan-klowd")));

    const QByteArray replaced = QByteArrayLiteral(
        "[{\"id\":\"oan\",\"url\":\"https://example.com/live.m3u8\",\"enabled\":false},"
        "{\"id\":\"oan-klowd\",\"url\":\"https://example.com/other.m3u8\",\"enabled\":true}]");
    const QVector<YouTubeChannel> saved = youtubeApplySaved(replaced);
    EXPECT_EQ(findId(saved, QStringLiteral("oan")).url, youtubeOanMaster());
    EXPECT_FALSE(findId(saved, QStringLiteral("oan")).enabled);
    EXPECT_EQ(findId(saved, QStringLiteral("oan-klowd")).url, youtubeOanKlowd());
    EXPECT_TRUE(findId(saved, QStringLiteral("oan-klowd")).enabled);
}

TEST(YouTube, RealAmericasVoiceReadsTheFeed)
{
    const YouTubeChannel rav = findId(youtubeBuiltins(), QStringLiteral("rav"));
    EXPECT_EQ(rav.name, QStringLiteral("Real America's Voice"));
    EXPECT_EQ(rav.group, QStringLiteral("News"));
    EXPECT_EQ(rav.url, youtubeRavFeed());
    EXPECT_TRUE(rav.enabled);
    EXPECT_TRUE(rav.builtin);
    EXPECT_TRUE(youtubeIsNewsFeed(rav.url));
    EXPECT_TRUE(youtubeIsNewsFeed(QStringLiteral("  ") + rav.url + QStringLiteral("/")));
    EXPECT_TRUE(youtubeIsDirectStream(rav.url));
    EXPECT_FALSE(youtubeIsPage(rav.url));
    EXPECT_FALSE(youtubeIsNewsFeed(youtubeNtdMaster()));
    QVector<YouTubeChannel> list = youtubeBuiltins();
    EXPECT_FALSE(youtubeRemove(list, QStringLiteral("rav")));

    const QByteArray kept = QByteArrayLiteral(
        "{\"ttl\":1797124194,\"url\":\"https://api.p1.media/api/projects/5ac62a8225e1b/livefeed/main-stream.m3u8?device_type_slug=web&token=fresh\"}");
    EXPECT_EQ(youtubeNewsPlaylist(kept),
              QStringLiteral("https://api.p1.media/api/projects/5ac62a8225e1b/livefeed/main-stream.m3u8?device_type_slug=web&token=fresh"));
    EXPECT_TRUE(youtubeNewsPlaylist(QByteArrayLiteral("{\"url\":\"http://api.p1.media/api/projects/5ac62a8225e1b/livefeed/main-stream.m3u8?token=fresh&device_type_slug=web\"}")).isEmpty());
    EXPECT_TRUE(youtubeNewsPlaylist(QByteArrayLiteral("{\"url\":\"https://example.com/live.m3u8?token=fresh&device_type_slug=web\"}")).isEmpty());
    EXPECT_TRUE(youtubeNewsPlaylist(QByteArrayLiteral("{\"url\":\"https://api.p1.media/api/projects/5ac62a8225e1b/livefeed/main-stream.m3u8\"}")).isEmpty());
    EXPECT_TRUE(youtubeNewsPlaylist(QByteArrayLiteral("not json")).isEmpty());

    const qint64 now = 1700000000;
    EXPECT_EQ(youtubeNewsRenewAfterMs(QByteArrayLiteral("{\"ttl\":1700003600}"), now), 3510000);
    EXPECT_EQ(youtubeNewsRenewAfterMs(QByteArrayLiteral("{\"ttl\":1700000100}"), now), 45 * 60 * 1000);
    EXPECT_EQ(youtubeNewsRenewAfterMs(QByteArrayLiteral("{}"), now), 45 * 60 * 1000);
    EXPECT_EQ(youtubeNewsRenewAfterMs(QByteArrayLiteral("[]"), now), 45 * 60 * 1000);

    const QByteArray replaced = QByteArrayLiteral(
        "[{\"id\":\"rav\",\"url\":\"https://example.com/live.m3u8\",\"enabled\":false}]");
    const YouTubeChannel saved = findId(youtubeApplySaved(replaced), QStringLiteral("rav"));
    EXPECT_EQ(saved.url, youtubeRavFeed());
    EXPECT_FALSE(saved.enabled);
}

TEST(YouTube, AVideosTabListsTwentyFiveAtATime)
{
    EXPECT_EQ(youtubeNormalize(QStringLiteral("https://www.youtube.com/@NHL/videos")),
              QStringLiteral("https://www.youtube.com/@NHL/videos"));
    EXPECT_EQ(youtubeNormalize(QStringLiteral("https://www.youtube.com/@NHL/Videos/")),
              QStringLiteral("https://www.youtube.com/@NHL/videos"));
    EXPECT_EQ(youtubeNormalize(QStringLiteral("https://youtube.com/channel/UCexample/videos?view=0")),
              QStringLiteral("https://www.youtube.com/channel/UCexample/videos"));
    EXPECT_TRUE(youtubeIsVideoSection(QStringLiteral("https://www.youtube.com/@NHL/videos")));
    EXPECT_FALSE(youtubeIsVideoSection(QStringLiteral("https://www.youtube.com/@NHL/live")));
    EXPECT_FALSE(youtubeIsVideoSection(QStringLiteral("https://www.youtube.com/watch?v=abcdefghijk")));
    EXPECT_TRUE(youtubeNormalize(QStringLiteral("https://www.youtube.com/@NHL")).isEmpty());
    EXPECT_TRUE(youtubeNormalize(QStringLiteral("https://www.youtube.com/@NHL/shorts")).isEmpty());
    EXPECT_EQ(youtubeVideoPageSize, 25);
    EXPECT_TRUE(youtubeVideoPageContinues(25));
    EXPECT_FALSE(youtubeVideoPageContinues(24));

    const QString output = QStringLiteral(
        "bbbbbbbbbbb\tFirst highlight\n"
        "WARNING: skip\n"
        "not a row\n"
        "bad id\tNope\n"
        "abcdefghijk\t\n");
    const QVector<YouTubeListedVideo> videos = youtubeParseVideoList(output);
    ASSERT_EQ(videos.size(), 2);
    EXPECT_EQ(videos.at(0).id, QStringLiteral("bbbbbbbbbbb"));
    EXPECT_EQ(videos.at(0).title, QStringLiteral("First highlight"));
    EXPECT_EQ(videos.at(0).watchUrl, QStringLiteral("https://www.youtube.com/watch?v=bbbbbbbbbbb"));
    EXPECT_EQ(videos.at(1).title, QStringLiteral("abcdefghijk"));
    EXPECT_EQ(videos.at(1).watchUrl, QStringLiteral("https://www.youtube.com/watch?v=abcdefghijk"));

    QVector<YouTubeChannel> list = youtubeBuiltins();
    EXPECT_TRUE(youtubeAdd(list, QStringLiteral("NHL"), QStringLiteral("Sports"),
                           QStringLiteral("https://www.youtube.com/@NHL/videos"), QStringLiteral("u-nhl")).isEmpty());
    EXPECT_EQ(list.last().url, QStringLiteral("https://www.youtube.com/@NHL/videos"));
    EXPECT_TRUE(youtubeIsVideoSection(list.last().url));
    EXPECT_EQ(youtubeAdd(list, QStringLiteral("Home"), QStringLiteral("Sports"),
                         QStringLiteral("https://www.youtube.com/@NHL"), QStringLiteral("u-home")),
              QStringLiteral("That is not a YouTube video, live link, or videos tab."));
}

TEST(YouTube, ADeadYouTubePictureIsAskedForAgain)
{
    const QString page = QStringLiteral("https://www.youtube.com/@SkyNews/live");
    EXPECT_EQ(youtubeRetry(page, true, false), YouTubeRetry::Resolve);
    EXPECT_EQ(youtubeRetry(page, false, true), YouTubeRetry::Resolve);
    EXPECT_EQ(youtubeRetry(page, false, false), YouTubeRetry::Leave);
    EXPECT_EQ(youtubeRetry(QStringLiteral("rtsp://camera/stream"), true, true), YouTubeRetry::Leave);
    EXPECT_FALSE(youtubeOrdinaryHttpsStaysStopped(page, true));
    EXPECT_TRUE(youtubeOrdinaryHttpsStaysStopped(QStringLiteral("https://example.com/page"), true));
    EXPECT_FALSE(youtubeOrdinaryHttpsStaysStopped(QStringLiteral("https://example.com/page"), false));
    EXPECT_FALSE(youtubeOrdinaryHttpsStaysStopped(QStringLiteral("rtsp://camera/stream"), true));
}

TEST(YouTube, PictureSizeChoosesACombinedStream)
{
    EXPECT_EQ(youtubeQualityTarget(0), 480);
    EXPECT_EQ(youtubeQualityTarget(360), 360);
    EXPECT_EQ(youtubeQualityTarget(480), 480);
    EXPECT_EQ(youtubeQualityTarget(720), 720);

    // 398 is a 720p picture with no sound. 249 is the sound passed to mpv when it is offered.
    // 240 and 480 are the same distance from a 360 request, so the shorter picture wins.
    const QByteArray json = QByteArrayLiteral(
        "{"
        "\"formats\":["
        "{\"format_id\":\"sb0\",\"vcodec\":\"images\",\"acodec\":\"none\",\"url\":\"https://example.com/board\"},"
        "{\"format_id\":\"249\",\"height\":null,\"vcodec\":\"none\",\"acodec\":\"opus\",\"abr\":48,\"url\":\"https://example.com/249\"},"
        "{\"format_id\":\"140\",\"height\":null,\"vcodec\":\"none\",\"acodec\":\"mp4a.40.2\",\"abr\":129.4,\"url\":\"https://example.com/140\"},"
        "{\"format_id\":\"160\",\"height\":240,\"vcodec\":\"avc1\",\"acodec\":\"none\",\"url\":\"https://example.com/240\"},"
        "{\"format_id\":\"135\",\"height\":480,\"vcodec\":\"avc1\",\"acodec\":\"none\",\"url\":\"https://example.com/480\"},"
        "{\"format_id\":\"244\",\"height\":480,\"vcodec\":\"vp9\",\"acodec\":\"none\",\"url\":\"https://example.com/244\"},"
        "{\"format_id\":\"397\",\"height\":480,\"vcodec\":\"av01\",\"acodec\":\"none\",\"url\":\"https://example.com/397\"},"
        "{\"format_id\":\"298\",\"height\":720,\"vcodec\":\"avc1\",\"acodec\":\"none\",\"url\":\"https://example.com/298\"},"
        "{\"format_id\":\"398\",\"height\":720,\"vcodec\":\"av01\",\"acodec\":\"none\",\"url\":\"https://example.com/398\"}"
        "]}");
    const QVector<YouTubeListedFormat> formats = youtubeFormatsFromJson(json);
    EXPECT_EQ(formats.size(), 8);

    const YouTubePicture low = youtubePickPicture(formats, 360);
    EXPECT_EQ(low.videoId, QStringLiteral("160"));
    EXPECT_EQ(low.videoUrl, QStringLiteral("https://example.com/240"));
    EXPECT_EQ(low.height, 240);
    EXPECT_EQ(low.audioId, QStringLiteral("249"));
    EXPECT_EQ(youtubeStreamSpec(low.videoId, low.audioId), QStringLiteral("160+249"));

    const YouTubePicture med = youtubePickPicture(formats, 480);
    EXPECT_EQ(med.videoId, QStringLiteral("397"));
    EXPECT_EQ(med.height, 480);
    EXPECT_EQ(med.audioId, QStringLiteral("249"));
    EXPECT_EQ(youtubeStreamSpec(med.videoId, med.audioId), QStringLiteral("397+249"));
    EXPECT_EQ(youtubeMpvRawOptions(youtubeStreamSpec(med.videoId, med.audioId)),
              QStringLiteral("ignore-config=,no-playlist=,format=397+249"));

    const YouTubePicture high = youtubePickPicture(formats, 720);
    EXPECT_EQ(high.videoId, QStringLiteral("398"));
    EXPECT_EQ(high.videoUrl, QStringLiteral("https://example.com/398"));
    EXPECT_EQ(high.height, 720);
    EXPECT_EQ(high.audioId, QStringLiteral("249"));
    EXPECT_EQ(youtubeStreamSpec(high.videoId, high.audioId), QStringLiteral("398+249"));

    const QByteArray combined = QByteArrayLiteral(
        "{\"formats\":[{\"format_id\":\"18\",\"height\":360,\"vcodec\":\"avc1\",\"acodec\":\"mp4a.40.2\","
        "\"url\":\"https://example.com/18\"}]}");
    const YouTubePicture only = youtubePickPicture(youtubeFormatsFromJson(combined), 720);
    EXPECT_EQ(only.videoId, QStringLiteral("18"));
    EXPECT_EQ(only.videoUrl, QStringLiteral("https://example.com/18"));
    EXPECT_EQ(only.height, 360);
    EXPECT_TRUE(only.audioId.isEmpty());
    EXPECT_EQ(youtubeStreamSpec(only.videoId, only.audioId), QStringLiteral("18"));

    // A live HLS list leaves the sound codec empty. 234 is the later sound row.
    const QByteArray live = QByteArrayLiteral(
        "{"
        "\"formats\":["
        "{\"format_id\":\"233\",\"vcodec\":\"none\",\"url\":\"https://example.com/233\"},"
        "{\"format_id\":\"234\",\"vcodec\":\"none\",\"url\":\"https://example.com/234\"},"
        "{\"format_id\":\"230\",\"height\":360,\"vcodec\":\"avc1\",\"acodec\":\"none\",\"url\":\"https://example.com/230\"},"
        "{\"format_id\":\"231\",\"height\":480,\"vcodec\":\"avc1\",\"acodec\":\"none\",\"url\":\"https://example.com/231\"},"
        "{\"format_id\":\"311\",\"height\":720,\"vcodec\":\"avc1\",\"acodec\":\"none\",\"url\":\"https://example.com/311\"}"
        "]}");
    const YouTubePicture liveMed = youtubePickPicture(youtubeFormatsFromJson(live), 480);
    EXPECT_EQ(liveMed.videoId, QStringLiteral("231"));
    EXPECT_EQ(liveMed.audioId, QStringLiteral("234"));
    EXPECT_EQ(youtubeStreamSpec(liveMed.videoId, liveMed.audioId), QStringLiteral("231+234"));
}

TEST(YouTube, FormatsButtonListsPicturesAndPlaysTheChosenId)
{
    EXPECT_EQ(youtubeFormatButton(1280, 60, QStringLiteral("AV1")), QStringLiteral("1280p60 AV1"));
    EXPECT_EQ(youtubeFormatLabel(720, 60, QStringLiteral("AV1"), 1615), QStringLiteral("720p60 AV1 1.6M"));
    EXPECT_EQ(youtubeFormatLabel(480, 30, QStringLiteral("AV1"), 555), QStringLiteral("480p AV1 555k"));
    EXPECT_EQ(youtubeCodecName(QStringLiteral("av01.0.08M.08")), QStringLiteral("AV1"));
    EXPECT_EQ(youtubeCodecName(QStringLiteral("vp09.00.40.08")), QStringLiteral("VP9"));
    EXPECT_EQ(youtubeCodecName(QStringLiteral("avc1.4D4020")), QStringLiteral("AVC"));

    const QByteArray json = QByteArrayLiteral(
        "{"
        "\"formats\":["
        "{\"format_id\":\"249\",\"vcodec\":\"none\",\"acodec\":\"opus\",\"abr\":49,\"url\":\"https://example.com/249\"},"
        "{\"format_id\":\"397\",\"height\":480,\"fps\":30,\"tbr\":555,\"vcodec\":\"av01.0.04M.08\",\"acodec\":\"none\",\"protocol\":\"https\",\"url\":\"https://example.com/397\"},"
        "{\"format_id\":\"398\",\"height\":720,\"fps\":59.94,\"tbr\":1615.2,\"vcodec\":\"av01.0.08M.08\",\"acodec\":\"none\",\"protocol\":\"https\",\"url\":\"https://example.com/398\"},"
        "{\"format_id\":\"398m\",\"height\":720,\"fps\":60,\"tbr\":1615,\"vcodec\":\"av01\",\"acodec\":\"none\",\"protocol\":\"m3u8_native\",\"url\":\"https://example.com/398m\"},"
        "{\"format_id\":\"299\",\"height\":1080,\"fps\":60,\"tbr\":5747,\"vcodec\":\"avc1.64002A\",\"acodec\":\"none\",\"protocol\":\"https\",\"url\":\"https://example.com/299\"}"
        "]}");
    const QVector<YouTubeListedFormat> formats = youtubeFormatsFromJson(json);
    const QVector<YouTubeVideoChoice> choices = youtubeVideoChoices(formats);
    ASSERT_EQ(choices.size(), 3);
    EXPECT_EQ(choices.at(0).id, QStringLiteral("299"));
    EXPECT_EQ(choices.at(0).label, QStringLiteral("1080p60 AVC 5.7M"));
    EXPECT_EQ(choices.at(1).id, QStringLiteral("398"));
    EXPECT_EQ(choices.at(1).button, QStringLiteral("720p60 AV1"));
    EXPECT_EQ(choices.at(1).label, QStringLiteral("720p60 AV1 1.6M"));
    EXPECT_EQ(choices.at(2).id, QStringLiteral("397"));
    EXPECT_EQ(choices.at(2).button, QStringLiteral("480p AV1"));

    const YouTubePicture chosen = youtubePictureById(formats, QStringLiteral("398"));
    EXPECT_EQ(chosen.videoId, QStringLiteral("398"));
    EXPECT_EQ(chosen.audioId, QStringLiteral("249"));
    EXPECT_EQ(youtubeStreamSpec(chosen.videoId, chosen.audioId), QStringLiteral("398+249"));
    EXPECT_TRUE(youtubePictureById(formats, QStringLiteral("missing")).videoId.isEmpty());

    const QByteArray manifests = QByteArrayLiteral(
        "{\"formats\":[{\"format_id\":\"96\",\"height\":1080,\"fps\":30,\"vcodec\":\"avc1\",\"acodec\":\"none\","
        "\"protocol\":\"m3u8_native\",\"url\":\"https://example.com/96\"}]}");
    const QVector<YouTubeVideoChoice> onlyManifest = youtubeVideoChoices(youtubeFormatsFromJson(manifests));
    ASSERT_EQ(onlyManifest.size(), 1);
    EXPECT_EQ(onlyManifest.at(0).id, QStringLiteral("96"));
}

TEST(YouTube, FrameSlotHandsTheWallAFinishedPicture)
{
    YoutubeFrameSlots pictures;
    EXPECT_NE(pictures.shown, pictures.drawing);
    const int firstDraw = pictures.drawing;
    pictures.publish();
    EXPECT_EQ(pictures.shown, firstDraw);
    EXPECT_NE(pictures.shown, pictures.drawing);
    pictures.publish();
    EXPECT_EQ(pictures.drawing, firstDraw);
    EXPECT_NE(pictures.shown, pictures.drawing);
}

TEST(YouTube, TheTileShowsTheMpvPictureWithoutBlending)
{
    EXPECT_TRUE(youtubePictureSampleIsExact());
}

TEST(YouTube, ABlankFrameDoesNotReplaceThePicture)
{
    const unsigned char black[4] = {0, 0, 0, 255};
    const unsigned char mixed[8] = {0, 0, 0, 255, 40, 10, 10, 255};
    EXPECT_TRUE(youtubeFrameIsBlank(black, 1));
    EXPECT_FALSE(youtubeFrameIsBlank(mixed, 2));
    EXPECT_FALSE(youtubeFrameIsBlank(nullptr, 4));
    EXPECT_FALSE(youtubeFrameIsBlank(black, 0));
}

TEST(YouTube, APlayingPictureIsRedrawnOnTheDisplayRefresh)
{
    EXPECT_TRUE(youtubeRedrawOnRefresh(true, false, false, false));
    EXPECT_FALSE(youtubeRedrawOnRefresh(true, true, false, false));
    EXPECT_FALSE(youtubeRedrawOnRefresh(true, false, true, false));
    EXPECT_FALSE(youtubeRedrawOnRefresh(false, false, false, false));
    EXPECT_FALSE(youtubeRedrawOnRefresh(true, false, false, true));
}

TEST(YouTube, ACopyIsShownOnlyAtTheTileSize)
{
    EXPECT_TRUE(youtubePictureMatchesTile(960, 540, 960, 540));
    EXPECT_FALSE(youtubePictureMatchesTile(960, 540, 1280, 720));
    EXPECT_FALSE(youtubePictureMatchesTile(1280, 720, 960, 540));
    EXPECT_FALSE(youtubePictureMatchesTile(8, 8, 8, 8));
}

TEST(YouTube, ThePictureDisplayFollowsTheWindowSystem)
{
    EXPECT_EQ(youtubePicturePath("xcb"), YoutubePicturePath::X11);
    EXPECT_STREQ(youtubeHwdecName(YoutubePicturePath::X11), "vaapi-copy");
    EXPECT_FALSE(youtubePassesNativeDisplay(YoutubePicturePath::X11));
    EXPECT_FALSE(youtubePassesNativeDisplay(YoutubePicturePath::WaylandCopy));
    EXPECT_FALSE(youtubePassesNativeDisplay(YoutubePicturePath::Software));
    EXPECT_EQ(youtubePicturePath("wayland"), YoutubePicturePath::WaylandCopy);
    EXPECT_TRUE(youtubeDrawsIntoTheTile(YoutubePicturePath::WaylandCopy));
    EXPECT_TRUE(youtubeDrawsIntoTheTile(YoutubePicturePath::X11));
    EXPECT_FALSE(youtubeDrawsIntoTheTile(YoutubePicturePath::Software));
    EXPECT_STREQ(youtubeHwdecName(YoutubePicturePath::WaylandCopy), "vaapi-copy");
    EXPECT_EQ(youtubePicturePath("windows"), YoutubePicturePath::Software);
    EXPECT_EQ(youtubePicturePath(""), YoutubePicturePath::Software);
    EXPECT_EQ(youtubePicturePath(nullptr), YoutubePicturePath::Software);
    EXPECT_STREQ(youtubeHwdecName(YoutubePicturePath::Software), "no");
}

TEST(YouTube, InstalledYtDlpBeatsThePackageOnPath)
{
    const QString user = QStringLiteral("/home/user/.local/bin/yt-dlp");
    const QString installed = QStringLiteral("/home/user/.local/share/kvision/yt-dlp");
    const QString package = QStringLiteral("/usr/bin/yt-dlp");
    EXPECT_EQ(youtubeYtdlProgram(user, true, installed, true, package), user);
    EXPECT_EQ(youtubeYtdlProgram(user, false, installed, true, package), installed);
    EXPECT_EQ(youtubeYtdlProgram(user, false, installed, false, package), package);
    EXPECT_TRUE(youtubeYtdlProgram(QString(), false, QString(), false, QString()).isEmpty());
}

// FFmpeg's own logger is what remains after the YouTube player closes.
// A quiet run must put KVision's logger back, or the console fills with decoder noise.
TEST(FfmpegLog, QuietRunDropsLinesTheDefaultLoggerPrints)
{
    int pipes[2] = {-1, -1};
    ASSERT_EQ(::pipe(pipes), 0);
    const int saved = ::dup(STDERR_FILENO);
    struct RestoreStderr {
        int saved;
        int readEnd;
        ~RestoreStderr()
        {
            fflush(stderr);
            if (saved >= 0) {
                ::dup2(saved, STDERR_FILENO);
                ::close(saved);
            }
            if (readEnd >= 0)
                ::close(readEnd);
        }
    } restore{saved, pipes[0]};
    ASSERT_GE(saved, 0);
    ASSERT_EQ(::dup2(pipes[1], STDERR_FILENO), STDERR_FILENO);
    ::close(pipes[1]);

    av_log_set_callback(av_log_default_callback);
    av_log(nullptr, AV_LOG_ERROR, "Cannot load %s\n", "libcuda.so.1");
    installKvisionFfmpegLog();
    av_log(nullptr, AV_LOG_ERROR, "Cannot load %s\n", "libcuda.so.1");
    av_log(nullptr, AV_LOG_WARNING, "PPS id out of range: %d\n", 0);
    av_log(nullptr, AV_LOG_ERROR, "hardware accelerator failed to decode picture\n");
    fflush(stderr);
    ::dup2(saved, STDERR_FILENO);
    ::close(saved);
    restore.saved = -1;

    const int flags = ::fcntl(pipes[0], F_GETFL, 0);
    ::fcntl(pipes[0], F_SETFL, flags | O_NONBLOCK);
    std::string printed;
    char buffer[512];
    while (true) {
        const ssize_t got = ::read(pipes[0], buffer, sizeof(buffer));
        if (got <= 0)
            break;
        printed.append(buffer, static_cast<size_t>(got));
    }

    EXPECT_NE(printed.find("libcuda.so.1"), std::string::npos);
    EXPECT_EQ(printed.find("libcuda.so.1"), printed.rfind("libcuda.so.1"));
    EXPECT_EQ(printed.find("PPS id out of range"), std::string::npos);
    EXPECT_EQ(printed.find("hardware accelerator failed"), std::string::npos);
}
