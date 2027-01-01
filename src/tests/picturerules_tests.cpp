#include "picturerules.h"
#include "ptzsnapshot.h"

#include <gtest/gtest.h>

#include <QDate>
#include <QTime>

namespace {

PictureConn cameraConn(const QString &ip, const QString &recIp, int recChannel, const QString &name)
{
    PictureConn c;
    c.ip = ip;
    c.recIp = recIp;
    c.recChannel = recChannel;
    c.name = name;
    return c;
}

PictureConn nvrConn(const QString &ip, const QString &name, int channel, const QString &channelName)
{
    PictureConn c;
    c.ip = ip;
    c.recIp = ip;
    c.recorderMode = true;
    c.name = name;
    c.channelNames.append(qMakePair(channel, channelName));
    return c;
}

} // namespace

TEST(PictureRules, FiresForTheTickedKindAndCamera)
{
    const QString json = QStringLiteral(
        "[{\"from\":\"192.0.0.99#3\",\"to\":\"192.0.0.99#8\",\"kinds\":[\"Line crossing\",\"Intrusion\"]}]");
    const QVector<PictureRule> rules = parsePictureRules(json);
    ASSERT_EQ(rules.size(), 1);
    EXPECT_EQ(pictureRuleTargets(rules, QStringLiteral("192.0.0.99#3"), QStringLiteral("Line crossing")),
              QStringList({QStringLiteral("192.0.0.99#8")}));
    EXPECT_EQ(pictureRuleTargets(rules, QStringLiteral("192.0.0.99#3"), QStringLiteral("Intrusion")),
              QStringList({QStringLiteral("192.0.0.99#8")}));
    EXPECT_TRUE(pictureRuleTargets(rules, QStringLiteral("192.0.0.99#3"), QStringLiteral("Motion")).isEmpty());
    EXPECT_TRUE(pictureRuleTargets(rules, QStringLiteral("192.0.0.99#4"), QStringLiteral("Line crossing")).isEmpty());
}

TEST(PictureRules, AZoneTickMatchesOnlyThatZone)
{
    const QString json = QStringLiteral(
        "[{\"from\":\"192.0.0.99#15\",\"to\":[\"192.168.20.90#1\"],"
        "\"kinds\":[\"Region entrance zone 1\",\"Line crossing zone 2\"]}]");
    const QVector<PictureRule> rules = parsePictureRules(json);
    ASSERT_EQ(rules.size(), 1);
    EXPECT_EQ(pictureRuleTargets(rules, QStringLiteral("192.0.0.99#15"), QStringLiteral("Region entrance"), 1),
              QStringList({QStringLiteral("192.168.20.90#1")}));
    EXPECT_TRUE(pictureRuleTargets(rules, QStringLiteral("192.0.0.99#15"), QStringLiteral("Region entrance"), 3).isEmpty());
    EXPECT_TRUE(pictureRuleTargets(rules, QStringLiteral("192.0.0.99#15"), QStringLiteral("Region entrance")).isEmpty());
    EXPECT_EQ(pictureRuleTargets(rules, QStringLiteral("192.0.0.99#15"), QStringLiteral("Line crossing"), 2),
              QStringList({QStringLiteral("192.168.20.90#1")}));
    EXPECT_TRUE(pictureRuleTargets(rules, QStringLiteral("192.0.0.99#15"), QStringLiteral("Line crossing"), 1).isEmpty());
    EXPECT_EQ(pictureRuleZoneNumber(QStringLiteral("box 0.1/0.2/0.3/0.4 zone 2 poly 0.1/0.2")), 2);
    EXPECT_EQ(pictureRuleZoneNumber(QStringLiteral("box 0.1/0.2/0.3/0.4")), 0);
    EXPECT_EQ(pictureRuleQuietKind(rules, QStringLiteral("192.0.0.99#15"), QStringLiteral("Line crossing"), 2,
                                   QStringLiteral("192.168.20.90#1"), &PictureRule::to, true),
              QStringLiteral("Line crossing zone 2"));
}

TEST(PictureRules, ZoneTicksNarrowTheEvent)
{
    const QString json = QStringLiteral(
        "[{\"from\":\"192.0.0.99#15\",\"to\":[\"192.168.20.90#1\"],"
        "\"kinds\":[\"Region entrance\",\"Region entrance zone 1\"]}]");
    const QVector<PictureRule> rules = parsePictureRules(json);
    EXPECT_EQ(pictureRuleTargets(rules, QStringLiteral("192.0.0.99#15"), QStringLiteral("Region entrance"), 1),
              QStringList({QStringLiteral("192.168.20.90#1")}));
    EXPECT_TRUE(pictureRuleTargets(rules, QStringLiteral("192.0.0.99#15"), QStringLiteral("Region entrance"), 2).isEmpty());
    EXPECT_EQ(pictureRuleQuietKind(rules, QStringLiteral("192.0.0.99#15"), QStringLiteral("Region entrance"), 1,
                                   QStringLiteral("192.168.20.90#1"), &PictureRule::to, true),
              QStringLiteral("Region entrance zone 1"));
}

TEST(PictureRules, AKindWithNoZoneStillMatchesEveryZone)
{
    const QString json = QStringLiteral(
        "[{\"from\":\"192.0.0.99#15\",\"to\":[\"192.168.20.90#1\"],\"kinds\":[\"Region entrance\"]}]");
    const QVector<PictureRule> rules = parsePictureRules(json);
    EXPECT_EQ(pictureRuleTargets(rules, QStringLiteral("192.0.0.99#15"), QStringLiteral("Region entrance"), 1),
              QStringList({QStringLiteral("192.168.20.90#1")}));
    EXPECT_EQ(pictureRuleTargets(rules, QStringLiteral("192.0.0.99#15"), QStringLiteral("Region entrance"), 4),
              QStringList({QStringLiteral("192.168.20.90#1")}));
    EXPECT_EQ(pictureRuleQuietKind(rules, QStringLiteral("192.0.0.99#15"), QStringLiteral("Region entrance"), 3,
                                   QStringLiteral("192.168.20.90#1"), &PictureRule::to, true),
              QStringLiteral("Region entrance"));
}

TEST(PictureRules, OnePicturePerCameraForTheWholeRule)
{
    const QString json = QStringLiteral(
        "[{\"from\":\"192.0.0.99#12\",\"to\":[\"192.168.20.90#1\",\"192.0.0.99#14\"],"
        "\"audio\":[\"192.0.0.99#2\"],\"flash\":[\"192.0.0.99#2\"],"
        "\"kinds\":[\"Line crossing zone 1\",\"Line crossing zone 2\",\"Region entrance zone 1\"]},"
        "{\"from\":\"192.0.0.99#15\",\"to\":[\"192.168.20.90#1\"],"
        "\"kinds\":[\"Line crossing zone 1\",\"Intrusion zone 2\"]}]");
    const QVector<PictureRule> rules = parsePictureRules(json);
    const QString high = QStringLiteral("192.168.20.90#1");
    const QString other = QStringLiteral("192.0.0.99#14");
    const QStringList zone1 = pictureRulePictureGates(rules, QStringLiteral("192.0.0.99#12"),
                                                      QStringLiteral("Line crossing"), 1, high);
    const QStringList zone2 = pictureRulePictureGates(rules, QStringLiteral("192.0.0.99#12"),
                                                      QStringLiteral("Line crossing"), 2, high);
    const QStringList entrance = pictureRulePictureGates(rules, QStringLiteral("192.0.0.99#12"),
                                                         QStringLiteral("Region entrance"), 1, high);
    ASSERT_EQ(zone1.size(), 1);
    EXPECT_EQ(zone2, zone1);
    EXPECT_EQ(entrance, zone1);
    EXPECT_TRUE(pictureRulePictureGates(rules, QStringLiteral("192.0.0.99#12"),
                                        QStringLiteral("Region entrance"), 3, high).isEmpty());
    const QStringList secondCamera = pictureRulePictureGates(rules, QStringLiteral("192.0.0.99#12"),
                                                             QStringLiteral("Line crossing"), 1, other);
    ASSERT_EQ(secondCamera.size(), 1);
    EXPECT_NE(secondCamera, zone1);
    const QStringList otherRule = pictureRulePictureGates(rules, QStringLiteral("192.0.0.99#15"),
                                                          QStringLiteral("Line crossing"), 1, high);
    ASSERT_EQ(otherRule.size(), 1);
    EXPECT_NE(otherRule, zone1);
    EXPECT_EQ(pictureRuleQuietKind(rules, QStringLiteral("192.0.0.99#12"), QStringLiteral("Line crossing"), 1,
                                   QStringLiteral("192.0.0.99#2"), &PictureRule::audio, false),
              QStringLiteral("Line crossing zone 1"));
    EXPECT_EQ(pictureRuleQuietKind(rules, QStringLiteral("192.0.0.99#12"), QStringLiteral("Line crossing"), 2,
                                   QStringLiteral("192.0.0.99#2"), &PictureRule::flash, false),
              QStringLiteral("Line crossing zone 2"));
}

TEST(PictureRules, PlaybackUsesTheEventSecond)
{
    const QDateTime event = QDateTime::fromString(QStringLiteral("2026-12-26T15:38:10-09:00"), Qt::ISODate);
    ASSERT_TRUE(event.isValid());
    const QDateTime start = event.toLocalTime().addSecs(-pictureRulePlaybackLeadSeconds());
    const QDateTime end = start.addSecs(pictureRulePlaybackSpanSeconds());
    const QString form = QStringLiteral("yyyyMMdd'T'HHmmss'Z'");
    const QString stamp = QStringLiteral("starttime=%1&endtime=%2").arg(start.toString(form), end.toString(form));
    EXPECT_EQ(pictureRulePlaybackPath(1, event), QStringLiteral("/Streaming/tracks/101?") + stamp);
    EXPECT_EQ(pictureRulePlaybackPath(2, event), QStringLiteral("/Streaming/tracks/201?") + stamp);
    if (QDateTime::currentDateTime().offsetFromUtc() != 0)
        EXPECT_NE(stamp, QStringLiteral("starttime=20261227T003809Z&endtime=20261227T003813Z"));
    EXPECT_EQ(pictureRuleKeptFrameMs(), QVector<int>({0, 300, 600, 900}));
    EXPECT_TRUE(pictureRulePlaybackPath(0, event).isEmpty());
    EXPECT_TRUE(pictureRulePlaybackPath(1, QDateTime()).isEmpty());
}

TEST(PictureRules, OtherKeepsTheEventSecond)
{
    const QDateTime event = QDateTime::fromString(QStringLiteral("2026-12-26T15:38:10-09:00"), Qt::ISODate);
    ASSERT_TRUE(event.isValid());
    EXPECT_EQ(pictureRulePlaybackLeadSecondsFor(false), 0);
    EXPECT_EQ(pictureRuleKeptFrameMsFor(false), QVector<int>({0}));
    const QDateTime start = event.toLocalTime();
    const QDateTime end = start.addSecs(pictureRulePlaybackSpanSeconds());
    const QString form = QStringLiteral("yyyyMMdd'T'HHmmss'Z'");
    const QString stamp = QStringLiteral("starttime=%1&endtime=%2").arg(start.toString(form), end.toString(form));
    EXPECT_EQ(pictureRulePlaybackPath(14, event, 0), QStringLiteral("/Streaming/tracks/1401?") + stamp);
    EXPECT_EQ(pictureRulePlaybackLeadSecondsFor(true), pictureRulePlaybackLeadSeconds());
    EXPECT_EQ(pictureRuleKeptFrameMsFor(true), pictureRuleKeptFrameMs());
    EXPECT_EQ(pictureRulePlaybackPath(14, event, pictureRulePlaybackLeadSecondsFor(true)),
              pictureRulePlaybackPath(14, event));
}

TEST(PictureRules, PlaybackWaitsUntilTheFileCanBeRead)
{
    const qint64 eventSecs = 1700000000;
    const qint64 eventMs = eventSecs * 1000;
    EXPECT_EQ(pictureRulePlaybackDelayMs(eventSecs, eventMs), 60000);
    EXPECT_EQ(pictureRulePlaybackDelayMs(eventSecs, eventMs + 59999), 1);
    EXPECT_EQ(pictureRulePlaybackDelayMs(eventSecs, eventMs + 60000), 0);
    EXPECT_EQ(pictureRulePlaybackDelayMs(eventSecs, eventMs + 80000), 0);
    EXPECT_EQ(pictureRulePlaybackDelayMs(eventSecs + 100, eventMs), 75000);
    EXPECT_EQ(pictureRulePlaybackDelayMs(0, eventMs), 0);
}

TEST(PictureRules, PlaybackContinuesAfterTheWindowOpens)
{
    EXPECT_TRUE(pictureRulePlaybackMayOpen(true, false, false));
    EXPECT_TRUE(pictureRulePlaybackMayOpen(false, true, true));
    EXPECT_FALSE(pictureRulePlaybackMayOpen(false, false, true));
    EXPECT_FALSE(pictureRulePlaybackMayOpen(false, true, false));
    EXPECT_FALSE(pictureRulePlaybackMayOpen(false, false, false));
}

TEST(PictureRules, PlaybackKeepsAskingUntilTheFileOpens)
{
    const qint64 eventSecs = 1700000000;
    const qint64 eventMs = eventSecs * 1000;
    EXPECT_EQ(pictureRulePlaybackGiveUpSeconds(), 180);
    EXPECT_EQ(pictureRulePlaybackRetryMs(eventSecs, eventMs + 60000, 0), 30000);
    EXPECT_EQ(pictureRulePlaybackRetryMs(eventSecs, eventMs + 170000, 0), 10000);
    EXPECT_EQ(pictureRulePlaybackRetryMs(eventSecs, eventMs + 180000, 0), 0);
    EXPECT_EQ(pictureRulePlaybackRetryMs(eventSecs, eventMs + 240000, 0), 0);
    EXPECT_EQ(pictureRulePlaybackRetryMs(eventSecs, eventMs + 60000, 7), 30000);
    EXPECT_EQ(pictureRulePlaybackRetryMs(eventSecs, eventMs + 60000, 8), 0);
    EXPECT_EQ(pictureRulePlaybackRetryMs(0, eventMs, 0), 0);
}

TEST(PictureRules, RecordingComesFromTheNvrChannel)
{
    PictureConn nvr = nvrConn(QStringLiteral("192.0.0.99"), QStringLiteral("NVR"), 14, QStringLiteral("PTZ"));
    nvr.user = QStringLiteral("admin");
    nvr.pass = QStringLiteral("nvr-pass");
    PictureConn other = nvrConn(QStringLiteral("192.0.0.50"), QStringLiteral("Other"), 3, QStringLiteral("Yard"));
    other.user = QStringLiteral("admin");
    other.pass = QStringLiteral("other-pass");
    PictureConn ptz = cameraConn(QStringLiteral("192.0.0.115"), QStringLiteral("192.0.0.99"), 14, QStringLiteral("PTZ"));
    ptz.user = QStringLiteral("admin");
    ptz.pass = QStringLiteral("cam-pass");
    PictureLens closeup;
    closeup.local = 1;
    closeup.nvrChannel = 14;
    closeup.name = QStringLiteral("PTZ");
    PictureLens wide;
    wide.local = 2;
    wide.nvrChannel = 15;
    wide.name = QStringLiteral("PTZ Fixed");
    ptz.lenses.append(closeup);
    ptz.lenses.append(wide);
    PictureConn own = cameraConn(QStringLiteral("192.168.20.90"), QStringLiteral("192.168.20.90"), 1, QStringLiteral("High PTZ"));
    own.user = QStringLiteral("admin");
    own.pass = QStringLiteral("own-pass");

    const QVector<PictureConn> conns = {nvr, other, ptz, own};
    const PicturePlayback ch14 = resolvePicturePlayback(conns, QStringLiteral("192.0.0.99#14"));
    EXPECT_TRUE(ch14.ok);
    EXPECT_EQ(ch14.ip, QStringLiteral("192.0.0.99"));
    EXPECT_EQ(ch14.channel, 14);
    EXPECT_EQ(ch14.pass, QStringLiteral("nvr-pass"));
    const PicturePlayback ch15 = resolvePicturePlayback(conns, QStringLiteral("192.0.0.99#15"));
    EXPECT_TRUE(ch15.ok);
    EXPECT_EQ(ch15.ip, QStringLiteral("192.0.0.99"));
    EXPECT_EQ(ch15.channel, 15);
    EXPECT_EQ(ch15.pass, QStringLiteral("nvr-pass"));
    const PicturePlayback ch2 = resolvePicturePlayback(conns, QStringLiteral("192.0.0.99#2"));
    EXPECT_TRUE(ch2.ok);
    EXPECT_EQ(ch2.ip, QStringLiteral("192.0.0.99"));
    EXPECT_EQ(ch2.channel, 2);
    const PicturePlayback yard = resolvePicturePlayback(conns, QStringLiteral("192.0.0.50#3"));
    EXPECT_TRUE(yard.ok);
    EXPECT_EQ(yard.ip, QStringLiteral("192.0.0.50"));
    EXPECT_EQ(yard.channel, 3);
    EXPECT_EQ(yard.pass, QStringLiteral("other-pass"));

    const PicturePlayback cameraNamed = resolvePicturePlayback(conns, QStringLiteral("192.0.0.115#1"));
    EXPECT_TRUE(cameraNamed.ok);
    EXPECT_EQ(cameraNamed.ip, QStringLiteral("192.0.0.115"));
    EXPECT_EQ(cameraNamed.channel, 1);
    EXPECT_EQ(cameraNamed.pass, QStringLiteral("cam-pass"));
    const PicturePlayback standalone = resolvePicturePlayback(conns, QStringLiteral("192.168.20.90#1"));
    EXPECT_TRUE(standalone.ok);
    EXPECT_EQ(standalone.ip, QStringLiteral("192.168.20.90"));
    EXPECT_EQ(standalone.channel, 1);
    EXPECT_EQ(standalone.pass, QStringLiteral("own-pass"));

    const PicturePlayback fromCamera = resolvePicturePlayback({ptz}, QStringLiteral("192.0.0.99#14"));
    EXPECT_TRUE(fromCamera.ok);
    EXPECT_EQ(fromCamera.ip, QStringLiteral("192.0.0.99"));
    EXPECT_EQ(fromCamera.channel, 14);
    EXPECT_EQ(fromCamera.pass, QStringLiteral("cam-pass"));
    EXPECT_FALSE(resolvePicturePlayback({}, QStringLiteral("192.0.0.99#14")).ok);
}

TEST(PictureRules, DoesNotAskTheSameCameraTwiceOrItself)
{
    const QString json = QStringLiteral(
        "[{\"from\":\"10.0.0.1#1\",\"to\":\"10.0.0.1#2\",\"kinds\":[\"Face detection\"]},"
        "{\"from\":\"10.0.0.1#1\",\"to\":\"10.0.0.1#2\",\"kinds\":[\"Face detection\"]},"
        "{\"from\":\"10.0.0.1#1\",\"to\":\"10.0.0.1#1\",\"kinds\":[\"Face detection\"]},"
        "{\"from\":\"10.0.0.1#1\",\"to\":\"10.0.0.1#9\",\"kinds\":[\"Motion\"]}]");
    const QVector<PictureRule> rules = parsePictureRules(json);
    EXPECT_EQ(pictureRuleTargets(rules, QStringLiteral("10.0.0.1#1"), QStringLiteral("Face detection")),
              QStringList({QStringLiteral("10.0.0.1#2")}));
    EXPECT_EQ(pictureRuleTargets(rules, QStringLiteral("10.0.0.1#1"), QStringLiteral("Smart motion")),
              QStringList({QStringLiteral("10.0.0.1#9")}));
    EXPECT_EQ(pictureRuleTargets(rules, QStringLiteral("10.0.0.1#1"), QStringLiteral("Plain motion")),
              QStringList({QStringLiteral("10.0.0.1#9")}));
    EXPECT_TRUE(pictureRuleTargets(rules, QStringLiteral("10.0.0.1#1"), QStringLiteral("Motion")).isEmpty());
}

TEST(PictureRules, EmptyListAndBadJsonAskNobody)
{
    EXPECT_TRUE(parsePictureRules(QStringLiteral("[]")).isEmpty());
    EXPECT_TRUE(parsePictureRules(QStringLiteral("not json")).isEmpty());
    EXPECT_TRUE(pictureRuleTargets(parsePictureRules(QString()), QStringLiteral("10.0.0.1#1"),
                                   QStringLiteral("Line crossing")).isEmpty());
}

TEST(PictureRules, ARepeatInsideTenSecondsWaits)
{
    EXPECT_TRUE(pictureAskDue(0, 10000, 10000));
    EXPECT_FALSE(pictureAskDue(1000, 10999, 10000));
    EXPECT_TRUE(pictureAskDue(1000, 11000, 10000));
}

TEST(PictureRules, EventKeyMatchesTheLogLine)
{
    // A recorder report uses the channel in the report.
    EXPECT_EQ(pictureEventKey(QStringLiteral("192.0.0.99"), QStringLiteral("192.0.0.99"), true, 8, 0, 0),
              QStringLiteral("192.0.0.99#8"));
    // A camera behind the recorder uses the lens's recorder channel, not the lens number.
    EXPECT_EQ(pictureEventKey(QStringLiteral("192.0.0.99"), QStringLiteral("192.0.0.50"), false, 1, 3, 8),
              QStringLiteral("192.0.0.99#8"));
    // A camera that is its own recorder uses the channel on that camera.
    EXPECT_EQ(pictureEventKey(QStringLiteral("192.0.0.50"), QStringLiteral("192.0.0.50"), false, 2, 1, 0),
              QStringLiteral("192.0.0.50#2"));
    EXPECT_TRUE(pictureEventKey(QString(), QStringLiteral("192.0.0.50"), false, 1, 1, 0).isEmpty());
}

TEST(PictureRules, ShotUsesTheCamerasOwnConnection)
{
    PictureConn ptz = cameraConn(QStringLiteral("192.0.0.50"), QStringLiteral("192.0.0.99"), 8, QStringLiteral("ptz"));
    PictureLens lens;
    lens.local = 1;
    lens.nvrChannel = 8;
    lens.name = QStringLiteral("NVR PTZ");
    ptz.lenses.append(lens);
    const PictureConn nvr = nvrConn(QStringLiteral("192.0.0.99"), QStringLiteral("NVR"), 8, QStringLiteral("NVR PTZ"));
    const PictureShot own = resolvePictureShot({nvr, ptz}, QStringLiteral("192.0.0.99#8"));
    EXPECT_TRUE(own.ok);
    EXPECT_EQ(own.connectionIp, QStringLiteral("192.0.0.50"));
    EXPECT_EQ(own.channel, 1);
    EXPECT_EQ(own.name, QStringLiteral("NVR PTZ"));

    const PictureShot via = resolvePictureShot({nvr}, QStringLiteral("192.0.0.99#8"));
    EXPECT_FALSE(via.ok);

    const PictureShot other = resolvePictureShot({nvr}, QStringLiteral("192.0.0.99#4"));
    EXPECT_FALSE(other.ok);
    EXPECT_FALSE(resolvePictureShot({}, QStringLiteral("192.0.0.99#8")).ok);
}

TEST(PictureRules, AStandaloneLensUsesItsOwnChannel)
{
    PictureConn dual = cameraConn(QStringLiteral("192.0.0.7"), QStringLiteral("192.0.0.7"), 1, QStringLiteral("dual"));
    PictureLens wide;
    wide.local = 1;
    wide.nvrChannel = 1;
    wide.name = QStringLiteral("Wide");
    PictureLens closeup;
    closeup.local = 2;
    closeup.nvrChannel = 2;
    closeup.name = QStringLiteral("Close");
    dual.lenses.append(wide);
    dual.lenses.append(closeup);
    const PictureShot shot = resolvePictureShot({dual}, QStringLiteral("192.0.0.7#2"));
    EXPECT_TRUE(shot.ok);
    EXPECT_EQ(shot.connectionIp, QStringLiteral("192.0.0.7"));
    EXPECT_EQ(shot.channel, 2);
    EXPECT_EQ(shot.name, QStringLiteral("Close"));
}

TEST(PictureRules, AskedPictureLineReadsBack)
{
    AskedPictureNote n;
    n.secs = 1730000000;
    n.sourceKey = QStringLiteral("192.0.0.99#3");
    n.kind = QStringLiteral("Line crossing");
    n.path = QStringLiteral("/tmp/logs/pictures/192.0.0.50_1730000000-asked.jpg");
    n.name = QStringLiteral("NVR PTZ");
    AskedPictureNote back;
    ASSERT_TRUE(parseAskedPictureLine(askedPictureLine(n), &back));
    EXPECT_EQ(back.secs, n.secs);
    EXPECT_EQ(back.sourceKey, n.sourceKey);
    EXPECT_EQ(back.kind, n.kind);
    EXPECT_EQ(back.path, n.path);
    EXPECT_EQ(back.name, n.name);
    EXPECT_EQ(askedPictureIndexKey(back.sourceKey, back.secs, back.kind),
              QStringLiteral("192.0.0.99#3\n1730000000\nLine crossing"));
    AskedPictureNote bad;
    EXPECT_FALSE(parseAskedPictureLine(QStringLiteral("not a line"), &bad));
    EXPECT_EQ(pictureAskedKind(), QStringLiteral("Asked"));
}

TEST(PictureRules, ActionLineNamesTheCamera)
{
    const QDateTime when(QDate(2026, 12, 8), QTime(17, 53, 35));
    EXPECT_EQ(pictureRuleLogLine(when, QStringLiteral("light sent"), QStringLiteral("192.0.0.99#12"),
                                 QStringLiteral("Plain motion"), QStringLiteral("192.0.0.99#2")),
              QStringLiteral("08 Dec 2026 17:53:35\tlight sent\t192.0.0.99#12\tPlain motion\t192.0.0.99#2"));
    EXPECT_EQ(pictureRuleLogLine(when, QStringLiteral("picture\tasked"), QStringLiteral("a\nb"),
                                 QStringLiteral("Line crossing"), QStringLiteral("192.0.0.99#14")),
              QStringLiteral("08 Dec 2026 17:53:35\tpicture asked\ta b\tLine crossing\t192.0.0.99#14"));
}

TEST(PictureRules, ASecondFaceShotKeepsTheFirstFile)
{
    const QString first = QStringLiteral("/tmp/logs/pictures/192.0.0.4_1700000000-facedetection.jpg");
    EXPECT_EQ(indexedPicturePath(first, 1), first);
    EXPECT_EQ(indexedPicturePath(first, 2),
              QStringLiteral("/tmp/logs/pictures/192.0.0.4_1700000000-facedetection-2.jpg"));
    EXPECT_EQ(indexedPicturePath(QStringLiteral("nope"), 2), QStringLiteral("nope"));
}

TEST(PictureRules, ARuleNamesTheLightCamera)
{
    const QString json = QStringLiteral(
        "[{\"from\":\"192.0.0.99#12\",\"to\":[\"192.0.0.99#14\"],\"flash\":[\"192.0.0.99#2\"],\"kinds\":[\"Plain motion\"]}]");
    const QVector<PictureRule> rules = parsePictureRules(json);
    EXPECT_TRUE(pictureRuleMentions(rules, QStringLiteral("192.0.0.99#12")));
    EXPECT_TRUE(pictureRuleMentions(rules, QStringLiteral("192.0.0.99#2")));
    EXPECT_TRUE(pictureRuleMentions(rules, QStringLiteral("192.0.0.99#14")));
    EXPECT_FALSE(pictureRuleMentions(rules, QStringLiteral("192.0.0.99#3")));
}

TEST(PictureRules, OneRowAsksEveryTickedCamera)
{
    const QString json = QStringLiteral(
        "[{\"from\":\"192.0.0.99#3\",\"to\":[\"192.0.0.99#8\",\"192.0.0.99#14\",\"192.0.0.99#3\"],\"kinds\":[\"Line crossing\"]}]");
    const QVector<PictureRule> rules = parsePictureRules(json);
    ASSERT_EQ(rules.size(), 1);
    EXPECT_EQ(pictureRuleTargets(rules, QStringLiteral("192.0.0.99#3"), QStringLiteral("Line crossing")),
              (QStringList{QStringLiteral("192.0.0.99#8"), QStringLiteral("192.0.0.99#14")}));
}

TEST(PictureRules, AudioAndFlashStaySeparate)
{
    const QString json = QStringLiteral(
        "[{\"from\":\"192.0.0.99#3\",\"to\":[\"192.0.0.99#8\"],\"audio\":[\"192.0.0.99#3\",\"192.0.0.99#8\"],"
        "\"flash\":[\"192.0.0.99#14\"],\"kinds\":[\"Line crossing\"]}]");
    const QVector<PictureRule> rules = parsePictureRules(json);
    EXPECT_EQ(pictureRuleTargets(rules, QStringLiteral("192.0.0.99#3"), QStringLiteral("Line crossing")),
              QStringList({QStringLiteral("192.0.0.99#8")}));
    EXPECT_EQ(pictureRuleAudio(rules, QStringLiteral("192.0.0.99#3"), QStringLiteral("Line crossing")),
              (QStringList{QStringLiteral("192.0.0.99#3"), QStringLiteral("192.0.0.99#8")}));
    EXPECT_EQ(pictureRuleFlash(rules, QStringLiteral("192.0.0.99#3"), QStringLiteral("Line crossing")),
              QStringList({QStringLiteral("192.0.0.99#14")}));
    EXPECT_TRUE(pictureRuleAudio(rules, QStringLiteral("192.0.0.99#3"), QStringLiteral("Motion")).isEmpty());
}

TEST(PictureRules, FlashOnlyRowStillNamesTheLight)
{
    const QString json = QStringLiteral(
        "[{\"from\":\"192.168.20.137#1\",\"to\":[],\"audio\":[],\"flash\":[\"192.168.20.137#1\"],\"kinds\":[\"Line crossing\"]}]");
    const QVector<PictureRule> rules = parsePictureRules(json);
    ASSERT_EQ(rules.size(), 1);
    EXPECT_TRUE(pictureRuleTargets(rules, QStringLiteral("192.168.20.137#1"), QStringLiteral("Line crossing")).isEmpty());
    EXPECT_TRUE(pictureRuleAudio(rules, QStringLiteral("192.168.20.137#1"), QStringLiteral("Line crossing")).isEmpty());
    EXPECT_EQ(pictureRuleFlash(rules, QStringLiteral("192.168.20.137#1"), QStringLiteral("Line crossing")),
              QStringList({QStringLiteral("192.168.20.137#1")}));
}

TEST(PictureRules, AlarmUsesTheCamerasOwnAddress)
{
    PictureConn nvr = nvrConn(QStringLiteral("192.0.0.99"), QStringLiteral("NVR"), 14, QStringLiteral("PTZ"));
    nvr.user = QStringLiteral("admin");
    nvr.pass = QStringLiteral("nvr-pass");
    nvr.channelDevices.append(qMakePair(14, QStringLiteral("192.0.0.115")));
    PictureConn own = cameraConn(QStringLiteral("192.0.0.115"), QStringLiteral("192.0.0.99"), 14, QStringLiteral("PTZ"));
    own.user = QStringLiteral("admin");
    own.pass = QStringLiteral("cam-pass");
    own.httpPort = 80;
    const PictureAlarm shot = resolvePictureAlarm({nvr, own}, QStringLiteral("192.0.0.99#14"));
    EXPECT_TRUE(shot.ok);
    EXPECT_EQ(shot.ip, QStringLiteral("192.0.0.115"));
    EXPECT_EQ(shot.user, QStringLiteral("admin"));
    EXPECT_EQ(shot.pass, QStringLiteral("cam-pass"));
    const PictureAlarm alone = resolvePictureAlarm({nvr}, QStringLiteral("192.0.0.99#14"));
    EXPECT_TRUE(alone.ok);
    EXPECT_EQ(alone.ip, QStringLiteral("192.0.0.115"));
    EXPECT_EQ(alone.pass, QStringLiteral("nvr-pass"));
    EXPECT_FALSE(resolvePictureAlarm({nvr}, QStringLiteral("192.0.0.99#2")).ok);
}

TEST(PictureRules, AlarmUsesTheOpenCameraWhenTheRecorderIsNotListening)
{
    PictureConn yard = cameraConn(QStringLiteral("192.0.0.40"), QStringLiteral("192.0.0.99"), 2, QStringLiteral("BackYard Full"));
    yard.user = QStringLiteral("admin");
    yard.pass = QStringLiteral("cam-pass");
    yard.httpPort = 80;
    const PictureAlarm shot = resolvePictureAlarm({yard}, QStringLiteral("192.0.0.99#2"));
    EXPECT_TRUE(shot.ok);
    EXPECT_EQ(shot.ip, QStringLiteral("192.0.0.40"));
    EXPECT_EQ(shot.httpPort, 80);
    EXPECT_EQ(shot.pass, QStringLiteral("cam-pass"));
    EXPECT_FALSE(resolvePictureAlarm({yard}, QStringLiteral("192.0.0.99#12")).ok);

    PictureConn dual = cameraConn(QStringLiteral("192.0.0.66"), QStringLiteral("192.0.0.99"), 1, QStringLiteral("Cabin"));
    dual.user = QStringLiteral("admin");
    dual.pass = QStringLiteral("cam-pass");
    PictureLens second;
    second.local = 2;
    second.nvrChannel = 7;
    second.name = QStringLiteral("Cabin wide");
    dual.lenses.append(second);
    const PictureAlarm wide = resolvePictureAlarm({dual}, QStringLiteral("192.0.0.99#7"));
    EXPECT_TRUE(wide.ok);
    EXPECT_EQ(wide.ip, QStringLiteral("192.0.0.66"));
}

TEST(PictureRules, AskedSnapshotIsSentBeforeAStoredPicture)
{
    EXPECT_TRUE(kvisionSnapshotGoesFirst(pictureAskedKind()));
    EXPECT_FALSE(kvisionSnapshotGoesFirst(QStringLiteral("Motion")));
    EXPECT_FALSE(kvisionSnapshotWaits(kMaxPictureDownloads, kMaxPictureDownloads, kvisionSnapshotGoesFirst(pictureAskedKind())));
    EXPECT_TRUE(kvisionSnapshotWaits(kMaxPictureDownloads, kMaxPictureDownloads, kvisionSnapshotGoesFirst(QStringLiteral("Motion"))));
    EXPECT_TRUE(storedEventPictureWaits(true, 0, kMaxPictureDownloads));
    EXPECT_FALSE(storedEventPictureWaits(false, 1, kMaxPictureDownloads));
}
