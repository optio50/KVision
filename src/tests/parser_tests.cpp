#include "eventalert.h"
#include "eventlog.h"
#include "eventstream.h"
#include "statuslogin.h"
#include "nvrstatusschedule.h"
#include "devicetalk.h"
#include "talkauth.h"
#include "zoneauth.h"
#include "facebuffer.h"
#include "windowlock.h"
#include "headlessevents.h"
#include "eventservice.h"
#include "downloadclip.h"
#include "singleinstance.h"
#include "diagnosepass.h"
#include "loginguard.h"
#include "stallwatch.h"
#include "hikvisionvca.h"
#include "vcaparse.h"

#include <gtest/gtest.h>

#include <QByteArray>
#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QLocale>
#include <QTemporaryDir>
#include <QTime>

#include <cstring>

namespace {

const QDateTime kNow(QDate(2026, 11, 23), QTime(12, 0, 30), Qt::LocalTime);
const QString kFresh = QStringLiteral("2026-11-23T12:00:25"); // 5 seconds before kNow
const QString kLate = QStringLiteral("2026-11-23T12:00:20");  // 10 seconds before kNow

const QSet<QString> kKinds = {
    QStringLiteral("motion"),
    QStringLiteral("line"),
    QStringLiteral("intrusion"),
    QStringLiteral("enter"),
    QStringLiteral("exit"),
    QStringLiteral("face"),
};
const QSet<QString> kTargets = {
    QStringLiteral("human"),
    QStringLiteral("vehicle"),
    QStringLiteral("animal"),
    QStringLiteral("other"),
};

QString alertXml(const QString &type, const QString &state, const QString &when, const QString &extra = QString())
{
    return QStringLiteral(
               "<EventNotificationAlert><eventType>%1</eventType><eventState>%2</eventState>"
               "<dateTime>%3</dateTime><channelID>3</channelID>%4</EventNotificationAlert>")
        .arg(type, state, when, extra);
}

void putU32(unsigned char *p, quint32 value)
{
    std::memcpy(p, &value, 4);
}

void putF32(unsigned char *p, float value)
{
    std::memcpy(p, &value, 4);
}

void putBox(unsigned char *rec, quint32 id, float x, float y, float w, float h)
{
    putU32(rec, id);
    rec[4] = 1; // class byte, not read by the walker
    putF32(rec + 8, x);
    putF32(rec + 12, y);
    putF32(rec + 16, w);
    putF32(rec + 20, h);
}

} // namespace

TEST(LoginGuard, RefusesOnlyThePasswordThatFailed)
{
    LoginGuard::instance().clear();
    EXPECT_FALSE(LoginGuard::instance().isRefused(QStringLiteral("192.168.1.10"), QStringLiteral("admin"),
                                                  QStringLiteral("wrong")));
    LoginGuard::instance().refuse(QStringLiteral("192.168.1.10"), QStringLiteral("admin"), QStringLiteral("wrong"));
    EXPECT_TRUE(LoginGuard::instance().isRefused(QStringLiteral("192.168.1.10"), QStringLiteral("admin"),
                                                 QStringLiteral("wrong")));
    EXPECT_FALSE(LoginGuard::instance().isRefused(QStringLiteral("192.168.1.10"), QStringLiteral("admin"),
                                                  QStringLiteral("right")));
    EXPECT_FALSE(LoginGuard::instance().isRefused(QStringLiteral("192.168.1.10"), QStringLiteral("other"),
                                                  QStringLiteral("wrong")));
    EXPECT_FALSE(LoginGuard::instance().isRefused(QStringLiteral("192.168.1.11"), QStringLiteral("admin"),
                                                  QStringLiteral("wrong")));

    LoginGuard::instance().refuse(QStringLiteral("192.168.1.10"), QStringLiteral("admin"), QStringLiteral("right"));
    EXPECT_FALSE(LoginGuard::instance().isRefused(QStringLiteral("192.168.1.10"), QStringLiteral("admin"),
                                                  QStringLiteral("wrong")));
    EXPECT_TRUE(LoginGuard::instance().isRefused(QStringLiteral("192.168.1.10"), QStringLiteral("admin"),
                                                 QStringLiteral("right")));
    LoginGuard::instance().clear();
    EXPECT_FALSE(LoginGuard::instance().isRefused(QStringLiteral("192.168.1.10"), QStringLiteral("admin"),
                                                  QStringLiteral("right")));
}

TEST(LoginGuard, NormalizesTheHost)
{
    LoginGuard::instance().clear();
    LoginGuard::instance().refuse(QStringLiteral("http://192.168.1.10:80/ISAPI/Streaming/channels"),
                                  QStringLiteral(" admin "), QStringLiteral("secret"));
    EXPECT_TRUE(LoginGuard::instance().isRefused(QStringLiteral("https://192.168.1.10/"), QStringLiteral("admin"),
                                                 QStringLiteral("secret")));
    EXPECT_TRUE(LoginGuard::instance().isRefused(QStringLiteral("192.168.1.10:8000"), QStringLiteral("admin"),
                                                 QStringLiteral("secret")));
    EXPECT_FALSE(LoginGuard::instance().isRefused(QString(), QStringLiteral("admin"), QStringLiteral("secret")));
    EXPECT_FALSE(LoginGuard::instance().isRefused(QStringLiteral("192.168.1.10"), QString(), QStringLiteral("secret")));
    EXPECT_FALSE(LoginGuard::instance().isRefused(QStringLiteral("192.168.1.10"), QStringLiteral("admin"), QString()));
    LoginGuard::instance().refuse(QString(), QStringLiteral("admin"), QStringLiteral("secret"));
    LoginGuard::instance().refuse(QStringLiteral("192.168.1.10"), QString(), QStringLiteral("secret"));
    LoginGuard::instance().refuse(QStringLiteral("192.168.1.10"), QStringLiteral("admin"), QString());
    EXPECT_TRUE(LoginGuard::instance().isRefused(QStringLiteral("192.168.1.10"), QStringLiteral("admin"),
                                                 QStringLiteral("secret")));
    LoginGuard::instance().clear();
}

TEST(LoginGuard, Http403DoesNotRefuseTheLogin)
{
    EXPECT_TRUE(LoginGuard::isHttpAuthRefusal(401));
    EXPECT_FALSE(LoginGuard::isHttpAuthRefusal(403));
    EXPECT_FALSE(LoginGuard::isHttpAuthRefusal(404));
    EXPECT_FALSE(LoginGuard::isHttpAuthRefusal(200));
    EXPECT_FALSE(LoginGuard::isHttpAuthRefusal(0));
}

TEST(WindowLock, DoesNotOpenSettingsUntilTheOldWindowIsGone)
{
    // The previous window still holds the lock. Ten seconds does not make that go away.
    EXPECT_FALSE(windowMayOpenSettings(false, true, false, false));
    EXPECT_TRUE(lifeLockWaitGaveUp(false, 10000));

    // The lock is ours, so the settings file may be opened.
    EXPECT_TRUE(windowMayOpenSettings(true, true, false, false));
    EXPECT_FALSE(lifeLockWaitGaveUp(true, 0));

    // Single-instance mode off, an auxiliary window, and the background logger do not wait.
    EXPECT_TRUE(windowMayOpenSettings(false, false, false, false));
    EXPECT_TRUE(windowMayOpenSettings(false, true, true, false));
    EXPECT_TRUE(windowMayOpenSettings(false, true, false, true));
}

TEST(WindowLock, DoesNotOpenEventStreamsWithoutTheLock)
{
    // One hundred milliseconds without the lock is a give-up.
    EXPECT_TRUE(eventLockWaitGaveUp(false, 100));
    EXPECT_FALSE(eventLockWaitGaveUp(true, 0));

    // A normal window opens detection streams only after it holds the lock.
    EXPECT_FALSE(windowMayOpenEventStreams(false, false));
    EXPECT_TRUE(windowMayOpenEventStreams(true, false));

    // An auxiliary window does not take this lock.
    EXPECT_TRUE(windowMayOpenEventStreams(false, true));
}

TEST(SingleInstance, ObeysTheConfigFile)
{
    const QStringList program = {QStringLiteral("kvision")};
    EXPECT_EQ(startupConfigPath(program, QStringLiteral("/home/chromebox/.config"), QStringLiteral("KVision"),
                                 QStringLiteral("KVision")),
              QStringLiteral("/home/chromebox/.config/KVision/KVision.conf"));

    EXPECT_EQ(startupConfigPath(program + QStringList{QStringLiteral("--config"), QStringLiteral("other.conf")},
                                 QStringLiteral("/tmp"), QStringLiteral("KVision"), QStringLiteral("KVision")),
              QStringLiteral("other.conf"));
    EXPECT_EQ(startupConfigPath(program + QStringList{QStringLiteral("-c"), QStringLiteral("other.conf")},
                                 QStringLiteral("/tmp"), QStringLiteral("KVision"), QStringLiteral("KVision")),
              QStringLiteral("other.conf"));
    EXPECT_EQ(startupConfigPath(program + QStringList{QStringLiteral("--config=other.conf")}, QStringLiteral("/tmp"),
                                 QStringLiteral("KVision"), QStringLiteral("KVision")),
              QStringLiteral("other.conf"));
    // The first match wins.
    EXPECT_EQ(startupConfigPath(program + QStringList{QStringLiteral("--config"), QStringLiteral("first.conf"),
                                                       QStringLiteral("--config"), QStringLiteral("second.conf")},
                                 QStringLiteral("/tmp"), QStringLiteral("KVision"), QStringLiteral("KVision")),
              QStringLiteral("first.conf"));

    const QString same = singleInstanceSocketName(QStringLiteral("kvision"), 1000, QStringLiteral("/tmp/a.conf"));
    EXPECT_EQ(same, singleInstanceSocketName(QStringLiteral("kvision"), 1000, QStringLiteral("/tmp/a.conf")));
    EXPECT_NE(same, singleInstanceSocketName(QStringLiteral("kvision"), 1000, QStringLiteral("/tmp/b.conf")));
    EXPECT_NE(same, singleInstanceSocketName(QStringLiteral("kvision"), 1001, QStringLiteral("/tmp/a.conf")));
    EXPECT_TRUE(same.startsWith(QStringLiteral("kvision-kvision-socket-1000-")));
    EXPECT_EQ(same.mid(same.lastIndexOf(QLatin1Char('-')) + 1).size(), 16);

    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString offPath = dir.filePath(QStringLiteral("off.conf"));
    const QString onPath = dir.filePath(QStringLiteral("on.conf"));
    const QString barePath = dir.filePath(QStringLiteral("bare.conf"));
    QFile off(offPath);
    ASSERT_TRUE(off.open(QIODevice::WriteOnly));
    off.write("[General]\nsingleApplication=false\n");
    off.close();
    QFile on(onPath);
    ASSERT_TRUE(on.open(QIODevice::WriteOnly));
    on.write("[General]\nsingleApplication=true\n");
    on.close();
    QFile bare(barePath);
    ASSERT_TRUE(bare.open(QIODevice::WriteOnly));
    bare.write("[General]\nlogDetectionEvents=false\n");
    bare.close();

    EXPECT_FALSE(readSingleApplication(offPath));
    EXPECT_TRUE(readSingleApplication(onPath));
    EXPECT_TRUE(readSingleApplication(barePath));
    EXPECT_FALSE(readSingleApplication(offPath));
}

TEST(DiagnosePassword, IsNotTakenFromTheCommandLine)
{
    // Live and archive expect address, channel, and user. A fourth word is the old password argument.
    EXPECT_TRUE(diagnoseExtraPositional(4, 3));
    EXPECT_EQ(diagnosePasswordSource(true, true, true, true), DiagnosePasswordSource::Refuse);
    EXPECT_FALSE(diagnoseExtraPositional(3, 3));
    EXPECT_EQ(diagnosePasswordSource(false, false, false, true), DiagnosePasswordSource::Prompt);

    // Compression expects address and user.
    EXPECT_TRUE(diagnoseExtraPositional(3, 2));
    EXPECT_FALSE(diagnoseExtraPositional(2, 2));

    EXPECT_TRUE(diagnosePasswordFileAllowed(0600));
    EXPECT_TRUE(diagnosePasswordFileAllowed(0400));
    EXPECT_FALSE(diagnosePasswordFileAllowed(0644));
    EXPECT_FALSE(diagnosePasswordFileAllowed(0660));
    EXPECT_FALSE(diagnosePasswordFileAllowed(0000));

    EXPECT_EQ(diagnosePasswordSource(false, true, true, false), DiagnosePasswordSource::File);
    EXPECT_EQ(diagnosePasswordSource(true, true, true, true), DiagnosePasswordSource::Refuse);
    EXPECT_EQ(diagnosePasswordSource(false, true, false, true), DiagnosePasswordSource::Refuse);
    EXPECT_EQ(diagnosePasswordSource(false, false, false, false), DiagnosePasswordSource::Refuse);

    char arg0[] = "diagnose_live";
    char arg1[] = "192.0.0.1";
    char arg2[] = "1";
    char arg3[] = "admin";
    char arg4[] = "secret";
    char *withPassword[] = {arg0, arg1, arg2, arg3, arg4};
    const DiagnoseLaunch refused = diagnoseParseArgs(5, withPassword);
    EXPECT_TRUE(diagnoseExtraPositional(static_cast<int>(refused.positionals.size()), 3));

    char *withoutPassword[] = {arg0, arg1, arg2, arg3};
    const DiagnoseLaunch accepted = diagnoseParseArgs(4, withoutPassword);
    EXPECT_FALSE(diagnoseExtraPositional(static_cast<int>(accepted.positionals.size()), 3));
    EXPECT_EQ(accepted.positionals.size(), 3u);
}

TEST(HeadlessLogger, AReplacedBuildIsTheDeletedLink)
{
    EXPECT_TRUE(EventService::executablePathWasReplaced(QStringLiteral("/home/chromebox/KVision/build/kvision (deleted)")));
    EXPECT_FALSE(EventService::executablePathWasReplaced(QStringLiteral("/home/chromebox/KVision/build/kvision")));
    EXPECT_FALSE(EventService::executablePathWasReplaced(QStringLiteral("deleted")));
}

TEST(DownloadClip, SeveralPartsAreJoinedAndOneIsNot)
{
    EXPECT_FALSE(downloadPartsShouldJoin(0));
    EXPECT_FALSE(downloadPartsShouldJoin(1));
    EXPECT_TRUE(downloadPartsShouldJoin(2));
    EXPECT_EQ(downloadConcatList({QStringLiteral("/tmp/a.mp4"), QStringLiteral("/tmp/it's b.mp4")}),
              QStringLiteral("file '/tmp/a.mp4'\nfile '/tmp/it\\'s b.mp4'\n"));
}

TEST(DownloadClip, AQuietFewKilobytesIsNotFinished)
{
    EXPECT_TRUE(downloadClipFinished(100, 100000, 0));
    EXPECT_TRUE(downloadClipFinished(90, 5000, 3));
    EXPECT_FALSE(downloadClipFinished(20, 5000, 5));
    EXPECT_FALSE(downloadClipFinished(100, 0, 0));
    EXPECT_FALSE(downloadClipFinished(200, 100000, 5));
    EXPECT_FALSE(downloadClipFinished(-1, 100000, 5));
}

TEST(HeadlessLogger, AStartDoesNotWaitForTheLoggerToBeReady)
{
    EXPECT_EQ(EventService::backgroundServiceJobArgs(false),
              (QStringList{QStringLiteral("start"), QStringLiteral("--no-block")}));
    EXPECT_EQ(EventService::backgroundServiceJobArgs(true),
              (QStringList{QStringLiteral("restart"), QStringLiteral("--no-block")}));
}

TEST(HeadlessLogger, ALoggerThatIsStillStartingIsNotDown)
{
    EXPECT_TRUE(EventService::backgroundServiceIsStarting(QStringLiteral("activating")));
    EXPECT_TRUE(EventService::backgroundServiceIsStarting(QStringLiteral(" reloading ")));
    EXPECT_FALSE(EventService::backgroundServiceIsStarting(QStringLiteral("active")));
    EXPECT_FALSE(EventService::backgroundServiceIsStarting(QStringLiteral("inactive")));
    EXPECT_FALSE(EventService::backgroundServiceIsStarting(QStringLiteral("failed")));
    EXPECT_FALSE(EventService::backgroundServiceIsStarting(QString()));
}

TEST(HeadlessLogger, DoesNotOpenStreamsTheFirstLoggerHolds)
{
    // No lock of its own. Seeing no window is not enough.
    EXPECT_FALSE(headlessMayOpenEventStreams(false, false));

    // This process holds the logger lock, and no window is running.
    EXPECT_TRUE(headlessMayOpenEventStreams(true, false));

    // A window is running. The lock does not keep the streams open.
    EXPECT_FALSE(headlessMayOpenEventStreams(true, true));
    EXPECT_FALSE(headlessMayOpenEventStreams(false, true));
}

TEST(FaceBuffer, KeepsALargeFacePictureOnce)
{
    const int jsonEnd = 380;
    const int jpegStart = jsonEnd;
    const int size = jpegStart + kFaceBufferCap + 250000;
    const int oldDrop = size - kFaceBufferCap / 2;
    // The old cut lands inside the JPEG and throws away its start marker.
    EXPECT_GT(oldDrop, jpegStart);

    QByteArray picture("\xff\xd8\xff", 3);
    picture.append(QByteArray(kFaceBufferCap, 'x'));
    QByteArray buffer("FACE");
    buffer.append(picture);
    bool unfinished = false;
    const int cut = buffer.size() - kFaceBufferCap / 2;
    EXPECT_EQ(jpegSpanningCut(buffer, cut, &unfinished), 4);
    EXPECT_TRUE(unfinished);

    const FaceBufferTrim kept = trimFaceParseBuffer(size, jpegStart, 0, jsonEnd, jpegStart, true, true);
    EXPECT_EQ(kept.dropPrefix, 0);
    EXPECT_EQ(kept.truncateTo, -1);
    EXPECT_GE(kept.faceJsonScanned, jsonEnd);
    EXPECT_EQ(kept.facePicFrom, jpegStart);
    EXPECT_TRUE(kept.pendingFace);
    EXPECT_GT(size - kept.dropPrefix, kFaceBufferCap);

    // A capture already in the kept half is not scanned again when finished bytes are dropped.
    const int bulky = kFaceBufferCap + 200000;
    const int dropFinished = bulky - kFaceBufferCap / 2;
    const int captureEnd = dropFinished + 1000;
    const FaceBufferTrim shifted = trimFaceParseBuffer(bulky, -1, 0, captureEnd, 0, true, false);
    EXPECT_EQ(shifted.dropPrefix, dropFinished);
    EXPECT_GE(shifted.faceJsonScanned, captureEnd - shifted.dropPrefix);
    EXPECT_GT(shifted.faceJsonScanned, 0);
    EXPECT_TRUE(shifted.pendingFace);

    // A picture that never ends is dropped at 8 MB. The capture in front of it stays logged once.
    const int runaway = kFaceBufferHardCap + 1;
    const FaceBufferTrim givenUp = trimFaceParseBuffer(runaway, jpegStart, 0, jsonEnd, jpegStart, true, true);
    EXPECT_EQ(givenUp.truncateTo, jpegStart);
    EXPECT_GE(givenUp.faceJsonScanned, jsonEnd);
    EXPECT_TRUE(givenUp.pendingFace);
    EXPECT_EQ(givenUp.dropPrefix, 0);
}

TEST(ZoneRules, SendsAWrongPasswordOnce)
{
    // The detection stream has not been accepted, so none of the five pages go out.
    int sent = 0;
    for (int page = 0; page < 5; ++page) {
        if (zoneShouldSendPage(zoneStreamAccepted(0), false))
            ++sent;
    }
    EXPECT_EQ(sent, 0);

    // The stream accepted the login. The first page is refused, and that is the one send.
    sent = 0;
    bool refused = false;
    ASSERT_TRUE(zoneStreamAccepted(200));
    for (int page = 0; page < 5; ++page) {
        if (!zoneShouldSendPage(true, refused))
            break;
        ++sent;
        if (zonePageIsRefusal(401, false))
            refused = true;
    }
    EXPECT_EQ(sent, 1);
    EXPECT_TRUE(refused);

    // A challenge this reply already aborted is a refusal, even with no status.
    EXPECT_TRUE(zonePageIsRefusal(0, true));
    EXPECT_FALSE(zoneShouldSendPage(true, true));

    // A missing page is not a refusal. The other pages are still sent.
    sent = 0;
    refused = false;
    for (int page = 0; page < 5; ++page) {
        if (!zoneShouldSendPage(true, refused))
            break;
        ++sent;
        EXPECT_FALSE(zonePageIsRefusal(page == 0 ? 403 : 404, false));
    }
    EXPECT_EQ(sent, 5);
    EXPECT_FALSE(refused);
}

TEST(TalkAuth, DoesNotSendARefusedPasswordAgain)
{
    // First challenge, password not refused yet: send it once.
    EXPECT_TRUE(talkShouldSendPassword(false, false));
    // The camera asked again on this reply. Do not send it a second time.
    EXPECT_FALSE(talkShouldSendPassword(false, true));
    // Already refused, including when talk is opened again.
    EXPECT_FALSE(talkShouldSendPassword(true, false));
    EXPECT_FALSE(talkShouldSendPassword(true, true));
    // A 401 records the refusal. A 403 does not.
    EXPECT_TRUE(LoginGuard::isHttpAuthRefusal(401));
    EXPECT_FALSE(LoginGuard::isHttpAuthRefusal(403));
}

TEST(LoginGuard, ForgetDropsOneRecorder)
{
    LoginGuard &guard = LoginGuard::instance();
    guard.clear();
    guard.refuse(QStringLiteral("192.0.0.99"), QStringLiteral("admin"), QStringLiteral("secret"));
    guard.noteSdkLoginError(47, QStringLiteral("192.168.20.22"), QStringLiteral("admin"), QStringLiteral("secret"));
    guard.forget(QStringLiteral("192.0.0.99"), QStringLiteral("admin"));
    EXPECT_FALSE(guard.isRefused(QStringLiteral("192.0.0.99"), QStringLiteral("admin"), QStringLiteral("secret")));
    EXPECT_TRUE(guard.isRefused(QStringLiteral("192.168.20.22"), QStringLiteral("admin"), QStringLiteral("other")));
    guard.forget(QStringLiteral("192.168.20.22"), QStringLiteral("admin"));
    EXPECT_FALSE(guard.isRefused(QStringLiteral("192.168.20.22"), QStringLiteral("admin"), QStringLiteral("other")));
    guard.forget(QString(), QStringLiteral("admin"));
    guard.forget(QStringLiteral("192.0.0.99"), QString());
    guard.clear();
}

TEST(NvrStatusSchedule, ACleanCheckWaitsFiveMinutes)
{
    EXPECT_EQ(nvrStatusNextWaitMs(0), 300000);
    EXPECT_EQ(nvrStatusNextWaitMs(-1), 300000);
}

TEST(TalkCheck, AFullAnswerNeedsNoWarning)
{
    TalkFacts facts;
    facts.sdk = TalkResult::Ok;
    facts.web = TalkResult::Ok;
    facts.rtsp = TalkResult::Ok;
    EXPECT_TRUE(talkCheckWarning(facts).isEmpty());
}

TEST(TalkCheck, NothingAnswersNamesTheThreeSwitches)
{
    const QString warning = talkCheckWarning(TalkFacts());
    EXPECT_TRUE(warning.contains(QStringLiteral("HTTP")));
    EXPECT_TRUE(warning.contains(QStringLiteral("SDK Service")));
    EXPECT_TRUE(warning.contains(QStringLiteral("RTSP")));
    EXPECT_TRUE(warning.contains(QStringLiteral("Hikvision-CGI")));
    EXPECT_TRUE(warning.contains(QStringLiteral("Enhanced SDK")));
    EXPECT_FALSE(warning.contains(QStringLiteral("password")));
}

TEST(TalkCheck, ARefusedPasswordIsNotDescribedAsASwitch)
{
    TalkFacts facts;
    facts.web = TalkResult::Refused;
    facts.rtsp = TalkResult::Ok;
    const QString warning = talkCheckWarning(facts);
    EXPECT_TRUE(warning.contains(QStringLiteral("password")));
    EXPECT_FALSE(warning.contains(QStringLiteral("SDK Service")));
    EXPECT_FALSE(warning.contains(QStringLiteral("RTSP")));
}

TEST(TalkCheck, AListedSwitchSaysItIsOff)
{
    TalkFacts facts;
    facts.web = TalkResult::Ok;
    facts.rtsp = TalkResult::Ok;
    facts.services.read = true;
    facts.services.http.listed = true;
    facts.services.sdk.listed = true;
    facts.services.sdk.enabled = false;
    facts.services.rtsp.listed = true;
    const QString warning = talkCheckWarning(facts);
    EXPECT_TRUE(warning.contains(QStringLiteral("SDK Service is turned off")));
    EXPECT_TRUE(warning.contains(QStringLiteral("Enhanced SDK")));
    EXPECT_FALSE(warning.contains(QStringLiteral("RTSP is turned off")));
}

TEST(TalkCheck, RtspSpeaksWhenTheReplyStartsWithRtsp)
{
    EXPECT_TRUE(rtspServiceAnswered("RTSP/1.0 401 Unauthorized\r\n"));
    EXPECT_FALSE(rtspServiceAnswered("HTTP/1.1 200 OK\r\n"));
    EXPECT_TRUE(isapiDevicePage("<DeviceInfo><deviceName>N</deviceName><firmwareVersion>V5</firmwareVersion></DeviceInfo>"));
    EXPECT_FALSE(isapiDevicePage("<ResponseStatus><subStatusCode>notSupport</subStatusCode></ResponseStatus>"));
}

TEST(TalkCheck, EnhancedSdkIsNotTheSdkSwitch)
{
    const QString xml = QStringLiteral(
        "<AdminAccessProtocolList>"
        "<AdminAccessProtocol><protocol>HTTP</protocol><portNo>80</portNo></AdminAccessProtocol>"
        "<AdminAccessProtocol><protocol>SDK</protocol><portNo>8000</portNo><enabled>false</enabled></AdminAccessProtocol>"
        "<AdminAccessProtocol><protocol>RTSP</protocol><portNo>554</portNo><enabled>true</enabled></AdminAccessProtocol>"
        "<AdminAccessProtocol><protocol>SDK_OVER_TLS</protocol><portNo>8443</portNo><enabled>true</enabled></AdminAccessProtocol>"
        "</AdminAccessProtocolList>");
    const TalkServices services = parseAdminAccesses(xml);
    EXPECT_TRUE(services.read);
    EXPECT_TRUE(services.http.listed);
    EXPECT_TRUE(services.http.enabled);
    EXPECT_EQ(services.http.port, 80);
    EXPECT_TRUE(services.sdk.listed);
    EXPECT_FALSE(services.sdk.enabled);
    EXPECT_TRUE(services.rtsp.listed);
    EXPECT_TRUE(services.rtsp.enabled);
    EXPECT_EQ(services.rtsp.port, 554);
}

TEST(NvrStatusSchedule, AnErrorIsCheckedTwiceAtFifteenSecondsThenTheWaitGrows)
{
    EXPECT_EQ(nvrStatusNextWaitMs(1), 15000);
    EXPECT_EQ(nvrStatusNextWaitMs(2), 15000);
    EXPECT_EQ(nvrStatusNextWaitMs(3), 30000);
    EXPECT_EQ(nvrStatusNextWaitMs(4), 60000);
    EXPECT_EQ(nvrStatusNextWaitMs(5), 120000);
    EXPECT_EQ(nvrStatusNextWaitMs(6), 300000);
    EXPECT_EQ(nvrStatusNextWaitMs(20), 300000);
}

TEST(StatusLogin, CheckNowTriesARefusedLoginOnce)
{
    EXPECT_FALSE(statusMayLogin(false, true));
    EXPECT_TRUE(statusMayLogin(true, true));
    EXPECT_TRUE(statusMayLogin(false, false));
    EXPECT_TRUE(statusMayLogin(true, false));
}

TEST(LoginGuard, SdkAuthFailures)
{
    EXPECT_TRUE(LoginGuard::isSdkAuthFailure(1));
    EXPECT_TRUE(LoginGuard::isSdkAuthFailure(26));
    EXPECT_TRUE(LoginGuard::isSdkAuthFailure(153));
    EXPECT_TRUE(LoginGuard::isSdkAuthFailure(2193));
    EXPECT_FALSE(LoginGuard::isSdkAuthFailure(0));
    EXPECT_FALSE(LoginGuard::isSdkAuthFailure(7));
    EXPECT_FALSE(LoginGuard::isSdkAuthFailure(47));
    EXPECT_FALSE(LoginGuard::isSdkAuthFailure(152));
    EXPECT_FALSE(LoginGuard::isSdkAuthFailure(404));
    EXPECT_FALSE(LoginGuard::isSdkAuthFailure(2258));

    EXPECT_TRUE(LoginGuard::isSdkUnknownUser(47));
    EXPECT_TRUE(LoginGuard::isSdkUnknownUser(152));
    EXPECT_FALSE(LoginGuard::isSdkUnknownUser(1));
    EXPECT_FALSE(LoginGuard::isSdkUnknownUser(26));
    EXPECT_FALSE(LoginGuard::isSdkUnknownUser(153));
    EXPECT_FALSE(LoginGuard::isSdkUnknownUser(2193));
    EXPECT_FALSE(LoginGuard::isSdkUnknownUser(0));
    EXPECT_FALSE(LoginGuard::isSdkUnknownUser(7));
    EXPECT_FALSE(LoginGuard::isSdkUnknownUser(404));
    EXPECT_FALSE(LoginGuard::isSdkUnknownUser(2258));
}

TEST(LoginGuard, StopsAMissingUsernameUntilTheNameChanges)
{
    const QString host = QStringLiteral("192.168.1.10");
    LoginGuard &guard = LoginGuard::instance();
    guard.clear();

    guard.noteSdkLoginError(47, host, QStringLiteral("missing"), QStringLiteral("secret"));
    EXPECT_TRUE(guard.isRefused(host, QStringLiteral("missing"), QStringLiteral("secret")));
    EXPECT_TRUE(guard.isRefused(host, QStringLiteral("missing"), QStringLiteral("other-secret")));
    EXPECT_FALSE(guard.isRefused(host, QStringLiteral("admin"), QStringLiteral("secret")));
    EXPECT_FALSE(guard.isRefused(QStringLiteral("192.168.1.11"), QStringLiteral("missing"), QStringLiteral("secret")));

    guard.clear();
    guard.noteSdkLoginError(152, host, QStringLiteral("missing"), QStringLiteral("secret"));
    EXPECT_TRUE(guard.isRefused(host, QStringLiteral("missing"), QStringLiteral("changed")));
    EXPECT_FALSE(guard.isRefused(host, QStringLiteral("other"), QStringLiteral("changed")));

    guard.clear();
    guard.noteSdkLoginError(1, host, QStringLiteral("admin"), QStringLiteral("wrong"));
    EXPECT_TRUE(guard.isRefused(host, QStringLiteral("admin"), QStringLiteral("wrong")));
    EXPECT_FALSE(guard.isRefused(host, QStringLiteral("admin"), QStringLiteral("new")));

    guard.clear();
    guard.noteSdkLoginError(7, host, QStringLiteral("admin"), QStringLiteral("secret"));
    EXPECT_FALSE(guard.isRefused(host, QStringLiteral("admin"), QStringLiteral("secret")));
    guard.clear();
}

TEST(EventLog, DropsLinesOlderThanTheKeep)
{
    EXPECT_EQ(kEventLogKeepDays, 90);
    const QDateTime now(QDate(2026, 11, 28), QTime(12, 0, 0));
    const auto stamp = [](const QDateTime &when) {
        return QLocale::c().toString(when, QStringLiteral("dd MMM yyyy HH:mm:ss"));
    };
    const QString oldLine = stamp(now.addDays(-(kEventLogKeepDays + 1))) + QStringLiteral(", Human detected, Motion\n");
    const QString edgeLine = stamp(now.addDays(-kEventLogKeepDays)) + QStringLiteral(", Human detected, Motion\n");
    const QString freshLine = stamp(now.addDays(-1)) + QStringLiteral(", Vehicle detected, Motion\n");
    EXPECT_TRUE(eventLogLineIsStale(oldLine, now));
    EXPECT_FALSE(eventLogLineIsStale(edgeLine, now));
    EXPECT_FALSE(eventLogLineIsStale(freshLine, now));
    EXPECT_FALSE(eventLogLineIsStale(QStringLiteral("not a log line\n"), now));

    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("Detection.log"));
    {
        QFile f(path);
        ASSERT_TRUE(f.open(QIODevice::WriteOnly));
        f.write(oldLine.toUtf8());
        f.write(edgeLine.toUtf8());
        f.write(freshLine.toUtf8());
    }
    EXPECT_TRUE(trimEventLog(path, now));
    QFile back(path);
    ASSERT_TRUE(back.open(QIODevice::ReadOnly));
    const QString kept = QString::fromUtf8(back.readAll());
    EXPECT_FALSE(kept.contains(oldLine.trimmed()));
    EXPECT_TRUE(kept.contains(edgeLine.trimmed()));
    EXPECT_TRUE(kept.contains(freshLine.trimmed()));
}

TEST(EventLog, LeavesAFreshLogUntouched)
{
    const QDateTime now(QDate(2026, 11, 28), QTime(12, 0, 0));
    const QString fresh = QLocale::c().toString(now.addDays(-1), QStringLiteral("dd MMM yyyy HH:mm:ss"))
        + QStringLiteral(", Human detected, Motion\n");
    const QString oldLine = QLocale::c().toString(now.addDays(-(kEventLogKeepDays + 10)), QStringLiteral("dd MMM yyyy HH:mm:ss"))
        + QStringLiteral(", late replay\n");
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("Frames.log"));
    const QByteArray original = (fresh + oldLine).toUtf8();
    {
        QFile f(path);
        ASSERT_TRUE(f.open(QIODevice::WriteOnly));
        f.write(original);
    }
    trimEventLogIfStale(path, now);
    QFile back(path);
    ASSERT_TRUE(back.open(QIODevice::ReadOnly));
    EXPECT_EQ(back.readAll(), original);
}

TEST(EventStream, ReopensWhileSomeoneIsListening)
{
    // A tile that left, and the log is not holding the camera: leave it closed.
    EXPECT_TRUE(dropCanceledEventStream(true, 0, false));
    // The detection log is still holding it, with no tile. The stall abort must retry.
    EXPECT_FALSE(dropCanceledEventStream(true, 0, true));
    // A tile is watching. Retry, with or without the log.
    EXPECT_FALSE(dropCanceledEventStream(true, 1, false));
    EXPECT_FALSE(dropCanceledEventStream(true, 2, true));
    // The camera closed the stream itself. That is not a cancel, so it still retries.
    EXPECT_FALSE(dropCanceledEventStream(false, 0, false));
}

TEST(StatusLogin, OpensANewLoginAndKeepsTheSharedOne)
{
    // The private login is the one that failed. Drop it and log in again.
    const StatusLoginRetry priv = statusLoginRetry(true, false);
    EXPECT_TRUE(priv.logoutPrivate);
    EXPECT_FALSE(priv.logoutShared);
    EXPECT_TRUE(priv.openNewLogin);

    // Playback is holding the shared login. Leave it, and still open a new one.
    const StatusLoginRetry shared = statusLoginRetry(false, true);
    EXPECT_FALSE(shared.logoutPrivate);
    EXPECT_FALSE(shared.logoutShared);
    EXPECT_TRUE(shared.openNewLogin);

    // The same user id is stored in both. Treat it as the shared login.
    const StatusLoginRetry both = statusLoginRetry(true, true);
    EXPECT_FALSE(both.logoutPrivate);
    EXPECT_FALSE(both.logoutShared);
    EXPECT_TRUE(both.openNewLogin);

    // A successful read after the new login does not mark a multi-channel recorder offline.
    EXPECT_FALSE(markRecorderOfflineAfterStatus(true, false, false, true));
    // The new login's read failed too. A multi-channel recorder is marked offline.
    EXPECT_TRUE(markRecorderOfflineAfterStatus(false, false, false, true));
    // A one- or two-channel camera stays off that alarm, as does "not supported".
    EXPECT_FALSE(markRecorderOfflineAfterStatus(false, true, false, true));
    EXPECT_FALSE(markRecorderOfflineAfterStatus(false, false, true, true));
    EXPECT_FALSE(markRecorderOfflineAfterStatus(false, false, false, false));
}

TEST(StallWatch, LeavesAHealthyStreamAlone)
{
    const qint64 now = 200000;
    EXPECT_EQ(evaluateStall(false, kStallStatusInvalid, 0, 1, now, 0, 0), 0);
    EXPECT_EQ(evaluateStall(true, kStallStatusLoading, 1, 1, now + 60000, 0, 0), 0);
    EXPECT_EQ(evaluateStall(true, 6, now - 7999, now - 20000, now, 0, 0), 0);
    EXPECT_EQ(evaluateStall(true, 6, 0, now - 14999, now, 0, 0), 0);
    EXPECT_EQ(evaluateStall(true, 6, 0, 0, now, 0, 0), 0);
}

TEST(StallWatch, RestartsAQuietStreamAndBacksOff)
{
    const qint64 assigned = 100000;
    const qint64 now = assigned + 20000;
    EXPECT_EQ(evaluateStall(true, 6, now - 8000, assigned, now, 0, 0), 5000);
    EXPECT_EQ(evaluateStall(true, 6, 0, now - 15000, now, 0, 0), 5000);
    EXPECT_EQ(evaluateStall(true, kStallStatusEnd, now, now, now, 0, 0), 5000);
    EXPECT_EQ(evaluateStall(true, kStallStatusInvalid, now, now, now, 0, 0), 5000);

    const qint64 attempt = now;
    EXPECT_EQ(evaluateStall(true, kStallStatusInvalid, 0, assigned, attempt + 4999, 5000, attempt), 0);
    EXPECT_EQ(evaluateStall(true, kStallStatusInvalid, 0, assigned, attempt + 5000, 5000, attempt), 10000);
    EXPECT_EQ(evaluateStall(true, 6, now - 8000, assigned, attempt + 20000, 10000, attempt + 5000), 20000);
    EXPECT_EQ(evaluateStall(true, 6, now - 8000, assigned, attempt + 50000, 20000, attempt + 20000), 30000);
    EXPECT_EQ(evaluateStall(true, 6, now - 8000, assigned, attempt + 90000, 30000, attempt + 50000), 30000);
}

TEST(EventAlert, ClassifiesMotionTargets)
{
    const QString human = alertXml(QStringLiteral("VMD"), QStringLiteral("active"), kFresh,
                                   QStringLiteral("<targetType>human</targetType>"));
    const EventAlert person = classifyEventAlert(human, kKinds, kTargets, true, kNow);
    EXPECT_EQ(person.action, EventAlert::LabelledMotion);
    EXPECT_EQ(person.frame, EventAlert::Flash);
    EXPECT_EQ(person.target, QStringLiteral("human"));
    EXPECT_EQ(person.channel, 3);
    EXPECT_EQ(person.shortLabel, QStringLiteral("MOTION"));

    const QString vehicle = alertXml(QStringLiteral("VMD"), QStringLiteral("active"), kFresh,
                                     QStringLiteral("<targetType>Vehicle</targetType>"));
    EXPECT_EQ(classifyEventAlert(vehicle, kKinds, kTargets, true, kNow).target, QStringLiteral("vehicle"));

    const QString animal = alertXml(QStringLiteral("VMD"), QStringLiteral("active"), kFresh,
                                    QStringLiteral("<targetType> animal </targetType>"));
    EXPECT_EQ(classifyEventAlert(animal, kKinds, kTargets, true, kNow).target, QStringLiteral("animal"));

    const QString unknown = alertXml(QStringLiteral("VMD"), QStringLiteral("active"), kFresh,
                                     QStringLiteral("<targetType>bicycle</targetType>"));
    const EventAlert other = classifyEventAlert(unknown, kKinds, kTargets, true, kNow);
    EXPECT_EQ(other.action, EventAlert::LabelledMotion);
    EXPECT_EQ(other.target, QStringLiteral("other"));
    EXPECT_EQ(other.frame, EventAlert::Flash);

    QSet<QString> noOther = kTargets;
    noOther.remove(QStringLiteral("other"));
    EXPECT_EQ(classifyEventAlert(unknown, kKinds, noOther, true, kNow).frame, EventAlert::NoFrame);
}

TEST(EventAlert, PlainMotionKeepsOrFlashes)
{
    const QString plain = alertXml(QStringLiteral("VMD"), QStringLiteral("active"), kFresh);
    const EventAlert flash = classifyEventAlert(plain, kKinds, kTargets, true, kNow);
    EXPECT_EQ(flash.action, EventAlert::PlainMotion);
    EXPECT_EQ(flash.target, QStringLiteral("other"));
    EXPECT_EQ(flash.logKind, QStringLiteral("Motion"));
    EXPECT_EQ(flash.frame, EventAlert::Flash);

    EXPECT_EQ(classifyEventAlert(plain, kKinds, kTargets, false, kNow).frame, EventAlert::Keep);

    QSet<QString> noMotion = kKinds;
    noMotion.remove(QStringLiteral("motion"));
    EXPECT_EQ(classifyEventAlert(plain, noMotion, kTargets, true, kNow).frame, EventAlert::NoFrame);
}

TEST(ZoneRule, ShortAlertKeepsTheConfiguredRegion)
{
    // A driveway region-entrance rule: seven corners, Y counted up from the bottom. The alert names
    // only the first four, already counted down from the top. Closing those four is the small shape.
    const QString xml = QStringLiteral(
        "<RegionEntrance><normalizedScreenWidth>1000</normalizedScreenWidth>"
        "<normalizedScreenHeight>1000</normalizedScreenHeight>"
        "<RegionEntranceRegion><id>1</id><RegionCoordinatesList>"
        "<RegionCoordinates><positionX>82</positionX><positionY>736</positionY></RegionCoordinates>"
        "<RegionCoordinates><positionX>382</positionX><positionY>876</positionY></RegionCoordinates>"
        "<RegionCoordinates><positionX>353</positionX><positionY>910</positionY></RegionCoordinates>"
        "<RegionCoordinates><positionX>424</positionX><positionY>923</positionY></RegionCoordinates>"
        "<RegionCoordinates><positionX>745</positionX><positionY>882</positionY></RegionCoordinates>"
        "<RegionCoordinates><positionX>505</positionX><positionY>789</positionY></RegionCoordinates>"
        "<RegionCoordinates><positionX>45</positionX><positionY>604</positionY></RegionCoordinates>"
        "</RegionCoordinatesList></RegionEntranceRegion>"
        "<RegionEntranceRegion><id>2</id><RegionCoordinatesList>"
        "<RegionCoordinates><positionX>0</positionX><positionY>0</positionY></RegionCoordinates>"
        "</RegionCoordinatesList></RegionEntranceRegion>"
        "<LineItem><id>4</id><CoordinatesList>"
        "<Coordinates><positionX>373</positionX><positionY>1000</positionY></Coordinates>"
        "<Coordinates><positionX>448</positionX><positionY>823</positionY></Coordinates>"
        "</CoordinatesList></LineItem>"
        "</RegionEntrance>");
    const QVector<ZonePolygon> zones = zonePolygonsFromRule(xml);
    ASSERT_EQ(zones.size(), 2);
    EXPECT_EQ(zones.at(0).id, 1);
    ASSERT_EQ(zones.at(0).points.size(), 14);
    EXPECT_NEAR(zones.at(0).points.at(0), 0.082, 1e-9);
    EXPECT_NEAR(zones.at(0).points.at(1), 0.264, 1e-9);
    EXPECT_NEAR(zones.at(0).points.at(8), 0.745, 1e-9);
    EXPECT_NEAR(zones.at(0).points.at(9), 0.118, 1e-9);
    EXPECT_NEAR(zones.at(0).points.at(12), 0.045, 1e-9);
    EXPECT_NEAR(zones.at(0).points.at(13), 0.396, 1e-9);
    EXPECT_EQ(zones.at(1).id, 4);
    ASSERT_EQ(zones.at(1).points.size(), 4);
    EXPECT_NEAR(zones.at(1).points.at(1), 0.0, 1e-9);
    EXPECT_NEAR(zones.at(1).points.at(3), 0.177, 1e-9);

    QVector<double> alert;
    for (int i = 0; i < 8; ++i)
        alert << zones.at(0).points.at(i);
    const QVector<double> full = completedZone(alert, zones.at(0).points);
    EXPECT_EQ(full.size(), 14);
    EXPECT_EQ(completedZone(zones.at(0).points, zones.at(0).points).size(), 14);
    QVector<double> redrawn = alert;
    redrawn[0] = 0.5;
    EXPECT_EQ(completedZone(redrawn, zones.at(0).points).size(), alert.size());
}

TEST(ZoneRule, SavedShapesKeepAreasAndLinesOnce)
{
    // A saved intrusion area and a saved line. Y in the document is up from the bottom.
    // An all-zero area is empty. The same line listed twice is drawn once, and it is not closed.
    const QString area = QStringLiteral(
        "<FieldDetection><normalizedScreenWidth>1000</normalizedScreenWidth>"
        "<normalizedScreenHeight>1000</normalizedScreenHeight>"
        "<FieldDetectionRegion><id>1</id><RegionCoordinatesList>"
        "<RegionCoordinates><positionX>100</positionX><positionY>1000</positionY></RegionCoordinates>"
        "<RegionCoordinates><positionX>900</positionX><positionY>1000</positionY></RegionCoordinates>"
        "<RegionCoordinates><positionX>900</positionX><positionY>0</positionY></RegionCoordinates>"
        "<RegionCoordinates><positionX>100</positionX><positionY>0</positionY></RegionCoordinates>"
        "</RegionCoordinatesList></FieldDetectionRegion>"
        "<FieldDetectionRegion><id>2</id><RegionCoordinatesList>"
        "<RegionCoordinates><positionX>0</positionX><positionY>0</positionY></RegionCoordinates>"
        "<RegionCoordinates><positionX>0</positionX><positionY>0</positionY></RegionCoordinates>"
        "<RegionCoordinates><positionX>0</positionX><positionY>0</positionY></RegionCoordinates>"
        "<RegionCoordinates><positionX>0</positionX><positionY>0</positionY></RegionCoordinates>"
        "</RegionCoordinatesList></FieldDetectionRegion>"
        "</FieldDetection>");
    const QString line = QStringLiteral(
        "<LineDetection><normalizedScreenWidth>1000</normalizedScreenWidth>"
        "<normalizedScreenHeight>1000</normalizedScreenHeight>"
        "<LineItem><id>1</id><CoordinatesList>"
        "<Coordinates><positionX>200</positionX><positionY>800</positionY></Coordinates>"
        "<Coordinates><positionX>800</positionX><positionY>200</positionY></Coordinates>"
        "</CoordinatesList></LineItem>"
        "</LineDetection>");
    const QVector<SavedVcaShape> shapes = savedVcaShapes(QStringList{area, line, line});
    ASSERT_EQ(shapes.size(), 2);
    EXPECT_TRUE(shapes.at(0).polygon);
    ASSERT_EQ(shapes.at(0).points.size(), 4);
    EXPECT_NEAR(shapes.at(0).points.at(0).x(), 0.1, 1e-9);
    EXPECT_NEAR(shapes.at(0).points.at(0).y(), 0.0, 1e-9);
    EXPECT_NEAR(shapes.at(0).points.at(3).x(), 0.1, 1e-9);
    EXPECT_NEAR(shapes.at(0).points.at(3).y(), 1.0, 1e-9);
    EXPECT_FALSE(shapes.at(1).polygon);
    ASSERT_EQ(shapes.at(1).points.size(), 2);
    EXPECT_NEAR(shapes.at(1).points.at(0).x(), 0.2, 1e-9);
    EXPECT_NEAR(shapes.at(1).points.at(0).y(), 0.2, 1e-9);
    EXPECT_NEAR(shapes.at(1).points.at(1).x(), 0.8, 1e-9);
    EXPECT_NEAR(shapes.at(1).points.at(1).y(), 0.8, 1e-9);
}

TEST(EventAlert, SmartEventsFlashOnlyWhenActiveAndOnTime)
{
    struct Sample {
        const char *type;
        const char *kind;
        const char *label;
    };
    const Sample samples[] = {
        {"linedetection", "Line crossing", "LINE"},
        {"fielddetection", "Intrusion", "INTRUSION"},
        {"regionEntrance", "Region entrance", "ENTER"},
        {"regionExiting", "Region exit", "EXIT"},
    };
    for (const Sample &sample : samples) {
        const QString body = alertXml(QString::fromLatin1(sample.type), QStringLiteral("active"), kFresh,
                                      QStringLiteral("<detectionTarget>human</detectionTarget>"));
        const EventAlert alert = classifyEventAlert(body, kKinds, kTargets, true, kNow);
        EXPECT_EQ(alert.action, EventAlert::Smart);
        EXPECT_TRUE(alert.active);
        EXPECT_EQ(alert.frame, EventAlert::Flash);
        EXPECT_EQ(alert.logKind, QString::fromLatin1(sample.kind));
        EXPECT_EQ(alert.shortLabel, QString::fromLatin1(sample.label));
        EXPECT_EQ(alert.target, QStringLiteral("human"));
    }

    const QString line = alertXml(QStringLiteral("linedetection"), QStringLiteral("inactive"), kFresh,
                                  QStringLiteral("<detectionTarget>human</detectionTarget>"));
    const EventAlert inactive = classifyEventAlert(line, kKinds, kTargets, true, kNow);
    EXPECT_EQ(inactive.action, EventAlert::Smart);
    EXPECT_FALSE(inactive.active);
    EXPECT_EQ(inactive.frame, EventAlert::NoFrame);

    const QString late = alertXml(QStringLiteral("linedetection"), QStringLiteral("active"), kLate,
                                  QStringLiteral("<detectionTarget>human</detectionTarget>"));
    const EventAlert replay = classifyEventAlert(late, kKinds, kTargets, true, kNow);
    EXPECT_EQ(replay.action, EventAlert::Smart);
    EXPECT_TRUE(replay.active);
    EXPECT_EQ(replay.frame, EventAlert::NoFrame);

    const QString emptyTarget = alertXml(QStringLiteral("linedetection"), QStringLiteral("active"), kFresh,
                                         QStringLiteral("<detectionTarget></detectionTarget>"));
    const EventAlert empty = classifyEventAlert(emptyTarget, kKinds, kTargets, true, kNow);
    EXPECT_TRUE(empty.target.isEmpty());
    EXPECT_EQ(empty.frame, EventAlert::Flash);
}

TEST(EventAlert, FaceCaptureJsonKeepsTheFaceRect)
{
    const QString json = QStringLiteral(
        "{\"eventType\":\"faceCapture\",\"eventState\":\"active\",\"dateTime\":\"2026-11-27T02:13:51-09:00\","
        "\"channelID\":1,\"faceCapture\":[{\"faces\":[{\"faceRect\":{\"x\":0.912,\"y\":0.061,\"width\":0.075,\"height\":0.132}}]}]}");
    const QByteArray wrapped = QByteArray("----boundary\r\n") + json.toUtf8() + QByteArray("\r\n--boundary");
    const QVector<FaceCaptureEvent> faces = splitFaceCaptures(QString::fromLatin1(wrapped));
    ASSERT_EQ(faces.size(), 1);
    EXPECT_TRUE(faces.at(0).active);
    EXPECT_EQ(faces.at(0).channel, 1);
    EXPECT_EQ(faces.at(0).cameraTime, QStringLiteral("2026-11-27T02:13:51-09:00"));
    EXPECT_TRUE(faces.at(0).hasRect);
    EXPECT_NEAR(faces.at(0).x, 0.912, 0.0001);
    EXPECT_NEAR(faces.at(0).h, 0.132, 0.0001);
    EXPECT_TRUE(faces.at(0).sceneUrl.isEmpty());
    EXPECT_TRUE(faces.at(0).faceUrl.isEmpty());
    EXPECT_TRUE(splitFaceCaptures(json.left(40)).isEmpty());

    const QString linked = QStringLiteral(
        "{\"eventType\":\"faceCapture\",\"eventState\":\"active\",\"dateTime\":\"2026-11-27T03:36:39-09:00\","
        "\"channelID\":17,\"faceCapture\":[{\"targetAttrs\":{\"bkgUrl\":\"http://10.0.0.2/picture/wide?name=a&amp;size=10\"},"
        "\"faces\":[{\"faceRect\":{\"x\":0.570,\"y\":0.268,\"width\":0.040,\"height\":0.068},"
        "\"URL\":\"http://10.0.0.2/picture/face?name=b&size=9\"}]}]}");
    const QVector<FaceCaptureEvent> nvr = splitFaceCaptures(linked);
    ASSERT_EQ(nvr.size(), 1);
    EXPECT_EQ(nvr.at(0).channel, 17);
    EXPECT_EQ(nvr.at(0).sceneUrl, QStringLiteral("http://10.0.0.2/picture/wide?name=a&size=10"));
    EXPECT_EQ(nvr.at(0).faceUrl, QStringLiteral("http://10.0.0.2/picture/face?name=b&size=9"));

    const QByteArray facePic = QByteArray("Content-ID: faceImage\r\n\r\n") + QByteArray("\xff\xd8\xff") + QByteArray(20, '\x11') + QByteArray("\xff\xd9");
    const QByteArray scenePic = QByteArray("Content-ID: backgroundImage\r\n\r\n") + QByteArray("\xff\xd8\xff") + QByteArray(30, '\x22') + QByteArray("\xff\xd9");
    const QVector<FaceJpeg> pics = faceCaptureJpegs(facePic + scenePic + QByteArray("\xff\xd8\xff"));
    ASSERT_EQ(pics.size(), 2);
    EXPECT_TRUE(pics.at(0).face);
    EXPECT_FALSE(pics.at(0).background);
    EXPECT_TRUE(pics.at(1).background);
    EXPECT_EQ(pics.at(0).end - pics.at(0).start, 25);
}

TEST(EventAlert, FaceAndUnknownTypesDoNotFlash)
{
    const QString face = alertXml(QStringLiteral("facedetection"), QStringLiteral("active"), kFresh);
    const EventAlert faceAlert = classifyEventAlert(face, kKinds, kTargets, true, kNow);
    EXPECT_EQ(faceAlert.action, EventAlert::Face);
    EXPECT_EQ(faceAlert.logKind, QStringLiteral("Face detection"));
    EXPECT_EQ(faceAlert.shortLabel, QStringLiteral("FACE"));
    EXPECT_EQ(faceAlert.frame, EventAlert::NoFrame);

    const QString other = alertXml(QStringLiteral("videoloss"), QStringLiteral("active"), kFresh);
    const EventAlert otherAlert = classifyEventAlert(other, kKinds, kTargets, true, kNow);
    EXPECT_EQ(otherAlert.action, EventAlert::Other);
    EXPECT_EQ(otherAlert.frame, EventAlert::NoFrame);
    EXPECT_EQ(otherAlert.type, QStringLiteral("videoloss"));
}

TEST(EventAlert, LateMeansTenSeconds)
{
    EXPECT_FALSE(eventReportIsLate(QString(), kNow));
    EXPECT_FALSE(eventReportIsLate(QStringLiteral("not-a-time"), kNow));
    EXPECT_FALSE(eventReportIsLate(QStringLiteral("2026-11-23T12:00:21"), kNow));
    EXPECT_TRUE(eventReportIsLate(kLate, kNow));
    const QString labelled = alertXml(QStringLiteral("VMD"), QStringLiteral("active"), kLate,
                                      QStringLiteral("<targetType>human</targetType>"));
    EXPECT_EQ(classifyEventAlert(labelled, kKinds, kTargets, true, kNow).frame, EventAlert::NoFrame);
}

TEST(EventAlert, ZeroByteBetweenAlertsDoesNotHideTheSecond)
{
    const QByteArray first = alertXml(QStringLiteral("VMD"), QStringLiteral("active"), kFresh,
                                      QStringLiteral("<targetType>human</targetType>"))
                                 .toLatin1();
    const QByteArray second = alertXml(QStringLiteral("fielddetection"), QStringLiteral("active"), kFresh,
                                       QStringLiteral("<detectionTarget>vehicle</detectionTarget>"))
                                  .toLatin1();
    QByteArray buffer = first;
    buffer.append('\0');
    buffer.append(second);

    // QString::fromLatin1(QByteArray) stops at the first zero, which is how a picture used to hide
    // the next alert. The length has to be passed in.
    EXPECT_EQ(splitEventAlerts(QString::fromLatin1(buffer)).size(), 1);

    const QString text = QString::fromLatin1(buffer.constData(), buffer.size());
    const QVector<EventAlertSpan> spans = splitEventAlerts(text);
    ASSERT_EQ(spans.size(), 2);
    EXPECT_TRUE(spans[0].body.contains(QStringLiteral("VMD")));
    EXPECT_TRUE(spans[1].body.contains(QStringLiteral("fielddetection")));
    EXPECT_GT(spans[1].start, first.size());
    const EventAlert intrusion = classifyEventAlert(spans[1].body, kKinds, kTargets, true, kNow);
    EXPECT_EQ(intrusion.action, EventAlert::Smart);
    EXPECT_EQ(intrusion.target, QStringLiteral("vehicle"));
    EXPECT_EQ(intrusion.frame, EventAlert::Flash);
}

TEST(EventAlert, TextSpansLeaveThePictureOut)
{
    const QByteArray first = alertXml(QStringLiteral("VMD"), QStringLiteral("active"), kFresh,
                                      QStringLiteral("<targetType>human</targetType>"))
                                 .toLatin1();
    const QByteArray second = alertXml(QStringLiteral("fielddetection"), QStringLiteral("active"), kFresh,
                                       QStringLiteral("<detectionTarget>vehicle</detectionTarget>"))
                                  .toLatin1();
    QByteArray jpeg("\xff\xd8\xff", 3);
    jpeg.append(QByteArray(5000, '\0'));
    jpeg.append("<EventNotificationAlert>not an alert");
    jpeg.append("\xff\xd9", 2);

    QByteArray buffer = first;
    buffer.append(jpeg);
    buffer.append('\0');
    buffer.append(second);

    const QVector<AlertTextSpan> spans = alertTextSpans(buffer);
    ASSERT_EQ(spans.size(), 2);
    EXPECT_EQ(spans[0].start, 0);
    EXPECT_EQ(spans[0].end, first.size());
    EXPECT_EQ(spans[1].start, first.size() + jpeg.size());
    EXPECT_EQ(spans[1].end, buffer.size());
    const int textBytes = (spans[0].end - spans[0].start) + (spans[1].end - spans[1].start);
    EXPECT_LT(textBytes, jpeg.size());

    QVector<EventAlertSpan> found;
    for (const AlertTextSpan &span : spans) {
        const QString text = QString::fromLatin1(buffer.constData() + span.start, span.end - span.start);
        for (EventAlertSpan ev : splitEventAlerts(text)) {
            ev.start += span.start;
            ev.end += span.start;
            found.append(ev);
        }
    }
    ASSERT_EQ(found.size(), 2);
    EXPECT_TRUE(found[0].body.contains(QStringLiteral("VMD")));
    EXPECT_TRUE(found[1].body.contains(QStringLiteral("fielddetection")));
    EXPECT_GT(found[1].start, first.size() + jpeg.size() - 1);
}

TEST(EventAlert, UnfinishedPictureIsNotText)
{
    QByteArray buffer = alertXml(QStringLiteral("linedetection"), QStringLiteral("active"), kFresh).toLatin1();
    const int textEnd = buffer.size();
    buffer.append("\xff\xd8\xff", 3);
    buffer.append(QByteArray(8000, 'x'));

    const QVector<AlertTextSpan> spans = alertTextSpans(buffer);
    ASSERT_EQ(spans.size(), 1);
    EXPECT_EQ(spans[0].start, 0);
    EXPECT_EQ(spans[0].end, textEnd);
}

TEST(VcaParse, OlderRuleGapOfFourKeepsARuleThatStartsWithZero)
{
    unsigned char packet[36];
    std::memset(packet, 0, sizeof packet);
    packet[22] = 2;
    packet[24] = 0x11;
    packet[25] = 0x22;
    packet[30] = 0x00;
    packet[31] = 0x10;

    const QVector<VcaSpan> four = ruleBodySpans(packet, 36, 4);
    ASSERT_EQ(four.size(), 2);
    EXPECT_EQ(four[0].begin, 24);
    EXPECT_EQ(four[0].end, 26);
    EXPECT_EQ(four[1].begin, 30);
    EXPECT_EQ(four[1].end, 32);

    const QVector<VcaSpan> five = ruleBodySpans(packet, 36, 5);
    ASSERT_EQ(five.size(), 1);
    EXPECT_EQ(five[0].begin, 24);
    EXPECT_EQ(five[0].end, 26);

    EXPECT_TRUE(ruleBodySpans(nullptr, 36, 4).isEmpty());
    EXPECT_TRUE(ruleBodySpans(packet, 23, 4).isEmpty());
    EXPECT_TRUE(ruleBodySpans(packet, 36, 0).isEmpty());
}

TEST(VcaParse, PanoZoneDropsTheLeftoverSeparatorZero)
{
    // Channel 12 on the recorder: two lines, then five zeros, then an area (40 20).
    const unsigned char packet[] = {
        0x00, 0x03, 0x00, 0x13, 0x00, 0x03, 0x80, 0x00, 0x00, 0xff, 0x00, 0x00, 0xff, 0xff, 0x23, 0x24,
        0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x03, 0x80, 0x00, 0x10, 0x01, 0xcc, 0x8a, 0x95, 0x80, 0xcc,
        0x8a, 0x80, 0xa3, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x02, 0xcd, 0x0d, 0x95, 0x3f, 0xcd, 0x0d,
        0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x20, 0x05, 0xc7, 0xce, 0x8f, 0xbe, 0xc8, 0xb3, 0xb8,
        0xb3, 0xee, 0x13, 0xb8, 0xb3, 0xd1, 0x88, 0x92, 0x2c, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0x03
    };
    const QVector<VcaSpan> four = ruleBodySpans(packet, int(sizeof packet), 4);
    ASSERT_EQ(four.size(), 3);
    EXPECT_EQ(four[0].begin, 24);
    EXPECT_EQ(packet[four[0].begin], 0x00);
    EXPECT_EQ(packet[four[0].begin + 1], 0x10);
    EXPECT_EQ(four[1].begin, 39);
    EXPECT_EQ(packet[four[1].begin], 0x00);
    EXPECT_EQ(packet[four[1].begin + 1], 0x10);
    EXPECT_EQ(four[2].begin, 54);
    EXPECT_EQ(packet[four[2].begin], 0x40);
    EXPECT_EQ(packet[four[2].begin + 1], 0x20);
    EXPECT_EQ(four[2].end, 73);

    const QVector<VcaSpan> five = ruleBodySpans(packet, int(sizeof packet), 5);
    EXPECT_LT(five.size(), four.size());
}

TEST(VcaParse, PanoLongZoneDropsTheLeftoverSeparatorZero)
{
    // The same recorder packet after the area grew to nine corners. The area marker is
    // 40 48, then five zeros are not used: four zeros, one leftover zero, then 40 48.
    // A four-corner area later in the packet is 40 20 and already started on its marker.
    const unsigned char packet[] = {
        0x00, 0x03, 0x00, 0x1d, 0x00, 0x03, 0x80, 0x00, 0x00, 0xff, 0x00, 0x00, 0xff, 0xff, 0x23, 0x24,
        0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x10, 0x01, 0xcc, 0x8a, 0x95, 0x80, 0xcc,
        0x8a, 0x80, 0xa3, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x02, 0xcd, 0x0d, 0x95, 0x3f, 0xcd, 0x0d,
        0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x48, 0x05, 0xc7, 0xce, 0x8f, 0xbe, 0xc4, 0xfd, 0x9e,
        0x97, 0xae, 0x76, 0x9e, 0x97, 0xa7, 0xce, 0xaf, 0xbe, 0xb4, 0x9b, 0xb4, 0x18, 0xa0, 0x82, 0xf6,
        0xc7, 0xe8, 0xd4, 0xfc, 0x48, 0xee, 0x13, 0xb8, 0xd4, 0xd1, 0x88, 0x92, 0x2c, 0x00, 0x00, 0x00,
        0x00, 0x40, 0x20, 0x06, 0xb1, 0xa9, 0xc1, 0xca, 0xee, 0x13, 0xc2, 0x0b, 0xee, 0x96, 0xee, 0xb7,
        0xa1, 0xeb, 0xf3, 0x11, 0x00, 0x00, 0x00, 0x00
    };
    const QVector<VcaSpan> four = ruleBodySpans(packet, int(sizeof packet), 4);
    ASSERT_EQ(four.size(), 4);
    EXPECT_EQ(packet[four[0].begin], 0x00);
    EXPECT_EQ(packet[four[0].begin + 1], 0x10);
    EXPECT_EQ(packet[four[1].begin], 0x00);
    EXPECT_EQ(packet[four[1].begin + 1], 0x10);
    EXPECT_EQ(four[2].begin, 54);
    EXPECT_EQ(packet[four[2].begin], 0x40);
    EXPECT_EQ(packet[four[2].begin + 1], 0x48);
    EXPECT_EQ(four[3].begin, 97);
    EXPECT_EQ(packet[four[3].begin], 0x40);
    EXPECT_EQ(packet[four[3].begin + 1], 0x20);
}

TEST(VcaParse, G3RuleStartsAndKeptRules)
{
    unsigned char packet[80];
    std::memset(packet, 0, sizeof packet);
    packet[10] = 0x00;
    packet[11] = 0x10; // before the search window
    packet[24] = 0x00;
    packet[25] = 0x10;
    packet[30] = 0x40;
    packet[31] = 0x20;
    packet[40] = 0x40;
    packet[41] = 0x30;
    packet[50] = 0x40;
    packet[51] = 0x38;
    packet[60] = 0x40;
    packet[61] = 0x21;
    packet[70] = 0x00;
    packet[71] = 0x11;

    const QVector<int> starts = g3RuleStarts(packet, 80);
    ASSERT_EQ(starts.size(), 4);
    EXPECT_EQ(starts[0], 24);
    EXPECT_EQ(starts[1], 30);
    EXPECT_EQ(starts[2], 40);
    EXPECT_EQ(starts[3], 50);
    EXPECT_TRUE(g3RuleStarts(nullptr, 80).isEmpty());

    VcaRule first;
    first.id = 1;
    first.polygon = false;
    first.points = {QPointF(0.0, 0.0), QPointF(1.0, 0.0)};
    VcaRule second;
    second.id = 2;
    second.polygon = true;
    second.points = {QPointF(0.0, 0.0), QPointF(1.0, 0.0), QPointF(0.0, 1.0)};
    QVector<VcaRule> rules;
    rules.append(first);
    rules.append(second);

    VcaRule updated = first;
    updated.points = {QPointF(0.1, 0.2), QPointF(0.9, 0.2)};
    QVector<VcaRule> got;
    got.append(updated);
    EXPECT_TRUE(mergeKeptRules(&rules, got));
    ASSERT_EQ(rules.size(), 2);
    EXPECT_EQ(rules[0].id, 1u);
    ASSERT_EQ(rules[0].points.size(), 2);
    EXPECT_NEAR(rules[0].points[0].x(), 0.1, 0.0001);
    EXPECT_EQ(rules[1].id, 2u);
    EXPECT_FALSE(mergeKeptRules(&rules, got));

    VcaRule added;
    added.id = 3;
    added.points = {QPointF(0.2, 0.2)};
    got.append(added);
    EXPECT_TRUE(mergeKeptRules(&rules, got));
    ASSERT_EQ(rules.size(), 3);
    EXPECT_EQ(rules[2].id, 3u);
    EXPECT_FALSE(mergeKeptRules(nullptr, got));
}

TEST(VcaParse, TargetListSkipsZeroIdAndBoxesOutsideThePicture)
{
    unsigned char packet[128];
    std::memset(packet, 0, sizeof packet);
    packet[0] = 0x00;
    packet[1] = 0x14;
    packet[26] = 3;
    putBox(packet + 36, 1, 0.1f, 0.2f, 0.3f, 0.4f);
    putBox(packet + 68, 0, 0.1f, 0.1f, 0.2f, 0.2f);
    putBox(packet + 100, 2, 0.8f, 0.1f, 0.5f, 0.1f);

    QVector<VcaTargetBox> boxes;
    boxes.append(VcaTargetBox());
    ASSERT_TRUE(decodeG3Targets(packet, 128, &boxes));
    ASSERT_EQ(boxes.size(), 1);
    EXPECT_EQ(boxes[0].id, 1u);
    EXPECT_NEAR(boxes[0].x, 0.1f, 0.0001f);
    EXPECT_NEAR(boxes[0].y, 0.2f, 0.0001f);
    EXPECT_NEAR(boxes[0].w, 0.3f, 0.0001f);
    EXPECT_NEAR(boxes[0].h, 0.4f, 0.0001f);
    EXPECT_EQ(boxes[0].type, 1);

    EXPECT_FALSE(decodeG3Targets(packet, 60, &boxes));
    EXPECT_TRUE(boxes.isEmpty());
    packet[1] = 0x00;
    EXPECT_FALSE(decodeG3Targets(packet, 128, &boxes));
    EXPECT_TRUE(boxes.isEmpty());
    EXPECT_FALSE(decodeG3Targets(nullptr, 128, &boxes));
    EXPECT_FALSE(decodeG3Targets(packet, 128, nullptr));
}

TEST(VcaParse, TargetName)
{
    EXPECT_STREQ(vcaTargetName(1), "Human");
    EXPECT_STREQ(vcaTargetName(2), "Vehicle");
    EXPECT_STREQ(vcaTargetName(8), "Animal");
    EXPECT_STREQ(vcaTargetName(4), "Animal");
    EXPECT_STREQ(vcaTargetName(0), "Target");
    EXPECT_STREQ(vcaTargetName(3), "Target");

    unsigned char packet[80];
    std::memset(packet, 0, sizeof packet);
    packet[0] = 0x00;
    packet[1] = 0x14;
    packet[26] = 1;
    putBox(packet + 36, 7, 0.2f, 0.2f, 0.2f, 0.3f);
    packet[40] = 8;
    QVector<VcaTargetBox> boxes;
    ASSERT_TRUE(decodeG3Targets(packet, 80, &boxes));
    ASSERT_EQ(boxes.size(), 1);
    EXPECT_EQ(boxes[0].type, 8);
    EXPECT_STREQ(vcaTargetName(boxes[0].type), "Animal");
}

TEST(VcaParse, Scale2325KeepsBothVehicles)
{
    // NVR channel 12 substream, one private packet, two parked vehicles.
    // Linux PlayCtrl returns the first box and a second record with id 0.
    const unsigned char packet[] = {
        0x00, 0x03, 0x00, 0x10, 0x00, 0x01, 0x80, 0x00, 0x00, 0xff, 0x00, 0x00, 0xff, 0xff, 0x23, 0x25,
        0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x02, 0x81, 0x87, 0x80, 0x84, 0x38, 0x00, 0x00, 0x08, 0xbb,
        0x00, 0x0d, 0xf0, 0x1d, 0x81, 0x54, 0x05, 0x78, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x0d, 0x78, 0xc0, 0x14, 0x90, 0x0c, 0xb8, 0x05, 0x8c, 0x03, 0xf4, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0xff, 0xff, 0x03,
    };
    QVector<VcaTargetBox> boxes;
    ASSERT_TRUE(decodeIvs2325Targets(packet, int(sizeof packet), &boxes));
    ASSERT_EQ(boxes.size(), 2);
    EXPECT_EQ(boxes[0].id, 17880u);
    EXPECT_EQ(boxes[0].type, 0);
    EXPECT_EQ(boxes[1].type, 0);
    EXPECT_NEAR(boxes[0].x, 0.4640625f, 0.0002f);
    EXPECT_NEAR(boxes[0].y, 0.0537037f, 0.0002f);
    EXPECT_NEAR(boxes[0].w, 0.04375f, 0.0002f);
    EXPECT_NEAR(boxes[0].h, 0.1611111f, 0.0002f);
    EXPECT_EQ(boxes[1].id, 27590u);
    EXPECT_NEAR(boxes[1].x, 0.1708333f, 0.0002f);
    EXPECT_NEAR(boxes[1].y, 0.3759259f, 0.0002f);
    EXPECT_NEAR(boxes[1].w, 0.184375f, 0.0002f);
    EXPECT_NEAR(boxes[1].h, 0.4675926f, 0.0002f);

    unsigned char other[sizeof packet];
    std::memcpy(other, packet, sizeof packet);
    other[14] = 0x23;
    other[15] = 0x24;
    EXPECT_FALSE(decodeIvs2325Targets(other, int(sizeof other), &boxes));
    EXPECT_TRUE(boxes.isEmpty());
    EXPECT_FALSE(decodeIvs2325Targets(packet, 21, &boxes));
    EXPECT_FALSE(decodeIvs2325Targets(nullptr, int(sizeof packet), &boxes));
    EXPECT_FALSE(decodeIvs2325Targets(packet, int(sizeof packet), nullptr));
}

TEST(VcaParse, AlarmIds)
{
    unsigned char g3[40];
    std::memset(g3, 0, sizeof g3);
    g3[0] = 0x00;
    g3[1] = 0x03;
    g3[5] = 2;
    g3[14] = 0x30;
    g3[24] = 0x02;
    g3[25] = 0x46;
    g3[26] = 0x80;
    const VcaAlarmIds g3Alarm = readVcaAlarm(g3, 40);
    EXPECT_EQ(g3Alarm.layout, VcaAlarmIds::G3);
    EXPECT_EQ(g3Alarm.target, 0x1234u);
    EXPECT_EQ(g3Alarm.rule, 0u);

    g3[18] = 1;
    EXPECT_EQ(readVcaAlarm(g3, 40).layout, VcaAlarmIds::None);

    unsigned char legacy[40];
    std::memset(legacy, 0, sizeof legacy);
    legacy[0] = 0x00;
    legacy[1] = 0x03;
    legacy[5] = 2;
    legacy[19] = 7;
    legacy[27] = 0x81;
    legacy[28] = 0x23;
    const VcaAlarmIds legacyAlarm = readVcaAlarm(legacy, 40);
    EXPECT_EQ(legacyAlarm.layout, VcaAlarmIds::Legacy);
    EXPECT_EQ(legacyAlarm.rule, 7u);
    EXPECT_EQ(legacyAlarm.target, 0x0123u);

    legacy[27] = 0x01;
    EXPECT_EQ(readVcaAlarm(legacy, 40).layout, VcaAlarmIds::None);
    EXPECT_EQ(readVcaAlarm(legacy, 20).layout, VcaAlarmIds::None);
}

TEST(VcaParse, AlarmNamesTheWideTargetId)
{
    // Living-room G3, 27 Dec 2026. The alarm named 16848 and 16849.
    // The boxes were 49616 and 49617, the same ids with the high bit set.
    EXPECT_TRUE(vcaAlarmNamesTarget(16848u, 49616u));
    EXPECT_TRUE(vcaAlarmNamesTarget(16849u, 49617u));
    EXPECT_FALSE(vcaAlarmNamesTarget(16848u, 49617u));
    EXPECT_TRUE(vcaAlarmNamesTarget(0x1234u, 0x1234u));
    EXPECT_FALSE(vcaAlarmNamesTarget(0u, 49616u));
    EXPECT_FALSE(vcaAlarmNamesTarget(16848u, 0u));
    EXPECT_FALSE(vcaAlarmNamesTarget(1u, 0x8002u));
}

namespace {
QByteArray psPack()
{
    QByteArray pack(14, '\0');
    pack[2] = 1;
    pack[3] = char(0xBA);
    return pack;
}

// A PES packet with a PTS of 90000 (one second at 90 kHz).
QByteArray psPes(unsigned char id, const QByteArray &payload)
{
    const int headerDataLen = 5;
    const int pesLen = 3 + headerDataLen + payload.size();
    QByteArray out;
    out.append('\0');
    out.append('\0');
    out.append('\1');
    out.append(char(id));
    out.append(char((pesLen >> 8) & 0xff));
    out.append(char(pesLen & 0xff));
    out.append(char(0x80));
    out.append(char(0x80));
    out.append(char(headerDataLen));
    out.append(char(0x21));
    out.append(char(0x00));
    out.append(char(0x05));
    out.append(char(191));
    out.append(char(33));
    out.append(payload);
    return out;
}
}

TEST(VcaParse, ProgramStreamSkipsThePicture)
{
    QByteArray picture(6000, '\0');
    // A private packet buried in the picture must not be read as a target list.
    picture[100] = 0;
    picture[101] = 0;
    picture[102] = 1;
    picture[103] = char(0xBD);
    picture[104] = 0;
    picture[105] = 40;
    picture[106] = char(0x80);
    picture[107] = char(0x80);
    picture[108] = 5;
    picture[120] = 0x00;
    picture[121] = 0x14;

    const QByteArray realPayload = QByteArray("\x00\x14", 2) + QByteArray(40, '\x11');
    QByteArray stream = psPack();
    stream.append(psPes(0xE0, picture));
    const int privateAt = stream.size();
    stream.append(psPes(0xBD, realPayload));

    const VcaPsRead read = vcaReadProgramStream(reinterpret_cast<const unsigned char *>(stream.constData()), stream.size());
    EXPECT_EQ(read.consumed, stream.size());
    ASSERT_EQ(read.events.size(), 2);
    EXPECT_TRUE(read.events[0].video);
    EXPECT_EQ(read.events[0].pts, 90000);
    EXPECT_FALSE(read.events[1].video);
    EXPECT_EQ(read.events[1].pts, 90000);
    EXPECT_EQ(read.events[1].length, realPayload.size());
    EXPECT_GT(read.events[1].offset, privateAt);
    EXPECT_EQ(stream.mid(read.events[1].offset, 2), QByteArray("\x00\x14", 2));
}

TEST(VcaParse, UnfinishedProgramStreamPacketIsKept)
{
    const QByteArray picture(100, '\x22');
    QByteArray stream = psPack();
    stream.append(psPes(0xE0, picture));
    const int cut = stream.size();
    stream.append(psPes(0xBD, QByteArray(30, '\x33')).left(6));

    const VcaPsRead read = vcaReadProgramStream(reinterpret_cast<const unsigned char *>(stream.constData()), stream.size());
    EXPECT_EQ(read.consumed, cut);
    ASSERT_EQ(read.events.size(), 1);
    EXPECT_TRUE(read.events[0].video);
}

TEST(VcaClock, FollowsACameraClockThatRestarts)
{
    EXPECT_EQ(vcaRebasedVideoPts(-1, 1000), 1000);          // the first frame latches the base
    EXPECT_EQ(vcaRebasedVideoPts(1000, -1), 1000);          // a frame with no PTS leaves the base
    EXPECT_EQ(vcaRebasedVideoPts(5000000, 8000000), 5000000); // a later frame keeps the original base
    EXPECT_EQ(vcaRebasedVideoPts(5000000, 5000000 - 90 * 1000), 5000000); // one second behind is still the same clock
    const qint64 restarted = 5000000 - 90 * 1000 - 1;
    EXPECT_EQ(vcaRebasedVideoPts(5000000, restarted), restarted); // a step behind the latched base starts again
    EXPECT_EQ(vcaRebasedVideoPts((qint64(1) << 33) - 1000, 5000), 5000); // the 33-bit clock wrapped
}
