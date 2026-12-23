#include "backupkey.h"
#include "backuplogin.h"
#include "backupnotice.h"
#include "firmwaresearch.h"
#include "curlconfig.h"
#include "downloadlogin.h"
#include "facebuffer.h"
#include "loginguard.h"
#include "overlaylogin.h"
#include "recordersecrets.h"
#include "settingsseal.h"
#include "smartsearch.h"
#include "spanauth.h"
#include "ptzsnapshot.h"
#include "talkauth.h"
#include "hikvisionsearchtime.h"
#include "timelineauth.h"
#include "pictureenhance.h"
#include "playbackstorage.h"

#include <gtest/gtest.h>

#include <cmath>

#include <QDate>
#include <QDateTime>
#include <QRect>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>

namespace {

bool touchFile(const QString &path)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write("x");
    file.close();
    return true;
}

bool touchExe(const QString &path)
{
    return touchFile(path)
        && QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
}

bool ownerOnly(const QString &path)
{
    const QFileDevice::Permissions p = QFile::permissions(path);
    return (p & QFileDevice::ReadOwner) && (p & QFileDevice::WriteOwner)
        && !(p & QFileDevice::ReadGroup) && !(p & QFileDevice::ReadOther)
        && !(p & QFileDevice::WriteGroup) && !(p & QFileDevice::WriteOther);
}

QString overlayTestRecorder(const QString &camera)
{
    return camera == QLatin1String("10.0.0.4") ? QStringLiteral("10.0.0.99") : QString();
}

QString readAll(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(file.readAll());
}

} // namespace

TEST(CurlAuth, PasswordIsNotAnArgument)
{
    const QString password = QStringLiteral("s3cret-value");
    const CurlConfigRequest request = planCurlConfig(QStringLiteral("admin"), password,
                                                     QStringLiteral("http://10.0.0.1/ISAPI/System/deviceInfo"),
                                                     QStringLiteral("GET"), 4, QString(), QByteArray(), QString(),
                                                     QString(), QString());
    const QString joined = request.args.join(QLatin1Char('\n'));
    EXPECT_FALSE(joined.contains(password));
    EXPECT_FALSE(request.args.contains(QStringLiteral("-u")));
    EXPECT_TRUE(request.stdinConfig.contains(password.toUtf8()));
    EXPECT_FALSE(request.args.last().contains(password));
}

TEST(CurlAuth, ManagerGetMatchesTheExistingDocument)
{
    const CurlConfigRequest request = planCurlConfig(QStringLiteral("alice"), QStringLiteral("secret"),
                                                     QStringLiteral("http://10.0.0.5/ISAPI/System/deviceInfo"),
                                                     QStringLiteral("GET"), 4, QString(), QByteArray(), QString(),
                                                     QString(), QString());
    const QStringList expect = {
        QStringLiteral("-s"), QStringLiteral("-k"), QStringLiteral("--anyauth"),
        QStringLiteral("-K"), QStringLiteral("-"),
        QStringLiteral("--max-time"), QStringLiteral("4"),
        QStringLiteral("-w"), QStringLiteral("\n__HTTP__%{http_code}"),
        QStringLiteral("http://10.0.0.5/ISAPI/System/deviceInfo")
    };
    EXPECT_EQ(request.args, expect);
    EXPECT_EQ(QString::fromUtf8(request.stdinConfig), QStringLiteral("user = \"alice:secret\"\n"));
    EXPECT_FALSE(request.args.contains(QStringLiteral("-X")));
}

TEST(CurlAuth, PutBodyIsNotAnArgument)
{
    const QByteArray body("{\"n\":1}");
    const QString header = QStringLiteral("secretkey: fixture-export-key");
    const CurlConfigRequest request = planCurlConfig(QStringLiteral("u"), QStringLiteral("pw"),
                                                     QStringLiteral("http://10.1.1.1/put"),
                                                     QStringLiteral("PUT"), 4, QStringLiteral("/tmp/kvision-body.json"),
                                                     QByteArray(), QStringLiteral("application/json"), QString(), header);
    const QString joined = request.args.join(QLatin1Char('\n'));
    EXPECT_FALSE(joined.contains(QStringLiteral("pw")));
    EXPECT_FALSE(joined.contains(QStringLiteral("fixture-export-key")));
    EXPECT_FALSE(joined.contains(QStringLiteral("/tmp/kvision-body.json")));
    EXPECT_FALSE(joined.contains(QString::fromUtf8(body)));
    EXPECT_FALSE(request.args.contains(QStringLiteral("-d")));
    EXPECT_FALSE(request.args.contains(QStringLiteral("--data-binary")));
    EXPECT_FALSE(request.args.last().contains(QStringLiteral("secretkey")));
    EXPECT_TRUE(request.stdinConfig.contains("fixture-export-key"));
    EXPECT_TRUE(request.stdinConfig.contains("/tmp/kvision-body.json"));

    const CurlConfigRequest inlinePut = planCurlConfig(QStringLiteral("u"), QStringLiteral("pw"),
                                                       QStringLiteral("http://10.1.1.1/put"),
                                                       QStringLiteral("PUT"), 4, QString(), body,
                                                       QStringLiteral("application/json"), QString(), QString());
    EXPECT_FALSE(inlinePut.args.join(QLatin1Char('\n')).contains(QString::fromUtf8(body)));
    EXPECT_TRUE(inlinePut.stdinConfig.contains("data-binary"));
    EXPECT_TRUE(inlinePut.stdinConfig.contains(curlConfigQuoted(QString::fromUtf8(body)).toUtf8()));
}

TEST(SmartSearch, DoesNotAskOtherChannelsAfter401)
{
    EXPECT_FALSE(smartSearchFansOut(SmartAsk::Refused));
    EXPECT_EQ(classifySmartHttp(401, QByteArray("notSupport"), false), SmartAsk::Refused);
    EXPECT_FALSE(smartSearchFansOut(classifySmartHttp(401, QByteArray("notSupport"), false)));
}

TEST(SmartSearch, DoesNotTryASecondPasswordAfter401)
{
    EXPECT_FALSE(smartSearchMayTrySavedPassword(SmartAsk::Refused));
    EXPECT_FALSE(smartSearchMayTrySavedPassword(classifySmartHttp(401, QByteArray("Unauthorized"), true)));
    EXPECT_TRUE(smartSearchMayTrySavedPassword(SmartAsk::None));
}

TEST(SmartSearch, StillFansOutWhenTheRecorderDoesNotSupportAllCameras)
{
    EXPECT_TRUE(smartSearchFansOut(SmartAsk::Unsupported));
    EXPECT_TRUE(smartSearchFansOut(SmartAsk::None));
    EXPECT_FALSE(smartSearchFansOut(SmartAsk::Answered));
    EXPECT_EQ(classifySmartHttp(200, QByteArray("Invalid Operation"), false), SmartAsk::Unsupported);
}

TEST(SmartSearch, CropKeepsAMarginAroundTheTarget)
{
    const QRect image(0, 0, 1000, 500);
    const QRect box(100, 100, 100, 80);
    const QRect grown = expandSmartTarget(image, box);
    EXPECT_EQ(grown, QRect(50, 60, 200, 160));

    const QRect edge = expandSmartTarget(image, QRect(0, 0, 100, 80));
    EXPECT_EQ(edge.x(), 0);
    EXPECT_EQ(edge.y(), 0);
    EXPECT_EQ(edge.width(), 150);
    EXPECT_EQ(edge.height(), 120);

    EXPECT_FALSE(expandSmartTarget(image, QRect(0, 0, 4, 4)).isValid());
}

TEST(SmartSearch, SevenDaysKeepsMondayThroughSunday)
{
    const QDate monday(2026, 12, 14);
    const QDate sunday(2026, 12, 20);
    EXPECT_EQ(smartSearchStartDay(monday, sunday), monday);
    EXPECT_FALSE(smartSearchSpanShortened(monday, sunday));

    const QDate weekEarlier(2026, 12, 13);
    EXPECT_EQ(smartSearchStartDay(weekEarlier, sunday), monday);
    EXPECT_TRUE(smartSearchSpanShortened(weekEarlier, sunday));
    EXPECT_EQ(smartSearchStartDay(sunday, weekEarlier), monday);
}

TEST(SmartSearch, ABatchKeepsEveryRecordersPictures)
{
    EXPECT_TRUE(smartSearchKeepsFolder(QStringLiteral("kvision-smart-5"), 6, 5));
    EXPECT_TRUE(smartSearchKeepsFolder(QStringLiteral("kvision-smart-6"), 6, 5));
    EXPECT_FALSE(smartSearchKeepsFolder(QStringLiteral("kvision-smart-4"), 6, 5));
    EXPECT_TRUE(smartSearchKeepsFolder(QStringLiteral("kvision-smart-5"), 5, 0));
    EXPECT_TRUE(smartSearchKeepsFolder(QStringLiteral("kvision-smart-4"), 5, 0));
    EXPECT_FALSE(smartSearchKeepsFolder(QStringLiteral("kvision-smart-3"), 5, 0));
}

TEST(PictureEnhance, CropStaysInsideThePicture)
{
    const EnhanceCrop mid = enhanceCrop(200, 100, 0.4, 0.2, 0.2, 0.4);
    EXPECT_TRUE(mid.ok);
    EXPECT_GE(mid.x, 0);
    EXPECT_GE(mid.y, 0);
    EXPECT_LE(mid.x + mid.w, 200);
    EXPECT_LE(mid.y + mid.h, 100);
    EXPECT_GT(mid.w, 40);
    EXPECT_GT(mid.h, 40);
    EXPECT_LT(mid.x, 80);
    EXPECT_LT(mid.y, 20);

    const EnhanceCrop corner = enhanceCrop(100, 100, 0.0, 0.0, 0.05, 0.05);
    EXPECT_TRUE(corner.ok);
    EXPECT_GE(corner.x, 0);
    EXPECT_GE(corner.y, 0);
    EXPECT_LE(corner.x + corner.w, 100);
    EXPECT_LE(corner.y + corner.h, 100);
    EXPECT_GE(corner.w, 16);
    EXPECT_GE(corner.h, 16);

    EXPECT_FALSE(enhanceCrop(100, 100, 0.2, 0.2, 0.0, 0.2).ok);
    EXPECT_FALSE(enhanceCrop(100, 100, 0.0, 0.0, std::nan(""), 0.2).ok);
}

TEST(PictureEnhance, DarkFrameIsNotWashed)
{
    const int n = 48 * 48;
    std::vector<uint8_t> pix(static_cast<size_t>(n * 3), 18);
    enhanceRgb(pix.data(), pix.data(), 48, 48);
    const int mid = (24 * 48 + 24) * 3;
    EXPECT_NEAR(pix[static_cast<size_t>(mid)], 18, 2);
    EXPECT_NEAR(pix[static_cast<size_t>(mid + 1)], 18, 2);
    EXPECT_NEAR(pix[static_cast<size_t>(mid + 2)], 18, 2);
}

TEST(PictureEnhance, AnEdgeGetsClearer)
{
    const int w = 64;
    const int h = 64;
    std::vector<uint8_t> pix(static_cast<size_t>(w * h * 3));
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint8_t v = x < 32 ? 60 : 100;
            const size_t i = static_cast<size_t>((y * w + x) * 3);
            pix[i] = pix[i + 1] = pix[i + 2] = v;
        }
    }
    enhanceRgb(pix.data(), pix.data(), w, h);
    const int y = 32;
    const int dark = pix[static_cast<size_t>((y * w + 30) * 3)];
    const int light = pix[static_cast<size_t>((y * w + 34) * 3)];
    const int far = pix[static_cast<size_t>((y * w + 8) * 3)];
    EXPECT_GT(light - dark, 40);
    EXPECT_NEAR(far, 60, 8);
}

TEST(PictureEnhance, ColorIsLeftAlone)
{
    const int n = 48 * 48;
    std::vector<uint8_t> pix(static_cast<size_t>(n * 3));
    for (int i = 0; i < n; ++i) {
        pix[static_cast<size_t>(i * 3)] = 40;
        pix[static_cast<size_t>(i * 3 + 1)] = 20;
        pix[static_cast<size_t>(i * 3 + 2)] = 55;
    }
    enhanceRgb(pix.data(), pix.data(), 48, 48);
    const int mid = (24 * 48 + 24) * 3;
    EXPECT_NEAR(pix[static_cast<size_t>(mid)], 40, 2);
    EXPECT_NEAR(pix[static_cast<size_t>(mid + 1)], 20, 2);
    EXPECT_NEAR(pix[static_cast<size_t>(mid + 2)], 55, 2);
}

TEST(PictureEnhance, ClippedWhiteStaysWhite)
{
    const int n = 48 * 48;
    std::vector<uint8_t> pix(static_cast<size_t>(n * 3), 255);
    enhanceRgb(pix.data(), pix.data(), 48, 48);
    const int mid = (24 * 48 + 24) * 3;
    EXPECT_EQ(pix[static_cast<size_t>(mid)], 255);
    EXPECT_EQ(pix[static_cast<size_t>(mid + 1)], 255);
    EXPECT_EQ(pix[static_cast<size_t>(mid + 2)], 255);
}

TEST(PictureEnhance, UpscaylUsesTheStandardPhotoModelAtFour)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString home = dir.filePath(QStringLiteral("home"));
    const QString app = dir.filePath(QStringLiteral("app"));
    const QString pathBin = dir.filePath(QStringLiteral("path/upscayl-bin"));
    const QString shareBin = home + QStringLiteral("/.local/share/kvision/upscayl/upscayl-bin");
    ASSERT_TRUE(touchExe(pathBin));
    ASSERT_TRUE(touchExe(shareBin));
    ASSERT_TRUE(touchExe(app + QStringLiteral("/upscayl-bin")));
    const QString models = dir.filePath(QStringLiteral("path/models"));
    ASSERT_TRUE(touchFile(models + QStringLiteral("/upscayl-standard-4x.param")));
    ASSERT_TRUE(touchFile(models + QStringLiteral("/upscayl-standard-4x.bin")));
    ASSERT_TRUE(touchFile(models + QStringLiteral("/digital-art-4x.param")));
    ASSERT_TRUE(touchFile(models + QStringLiteral("/digital-art-4x.bin")));

    const QString src = QStringLiteral("/pictures/photo.jpg");
    const QString dest = QStringLiteral("/pictures/photo_enhanced.jpg");
    const UpscaylCommand cmd = upscaylCommand(src, dest, pathBin, app, home);
    ASSERT_TRUE(cmd.ok());
    EXPECT_EQ(cmd.binary, QFileInfo(pathBin).absoluteFilePath());
    const int in = cmd.arguments.indexOf(QStringLiteral("-i"));
    const int out = cmd.arguments.indexOf(QStringLiteral("-o"));
    const int modelDir = cmd.arguments.indexOf(QStringLiteral("-m"));
    const int name = cmd.arguments.indexOf(QStringLiteral("-n"));
    const int scale = cmd.arguments.indexOf(QStringLiteral("-s"));
    const int format = cmd.arguments.indexOf(QStringLiteral("-f"));
    ASSERT_GE(in, 0);
    ASSERT_GE(out, 0);
    ASSERT_GE(modelDir, 0);
    ASSERT_GE(name, 0);
    ASSERT_GE(scale, 0);
    ASSERT_GE(format, 0);
    EXPECT_EQ(cmd.arguments.at(in + 1), src);
    EXPECT_EQ(cmd.arguments.at(out + 1), dest);
    EXPECT_EQ(cmd.arguments.at(modelDir + 1), QFileInfo(models).absoluteFilePath());
    EXPECT_EQ(cmd.arguments.at(name + 1), QStringLiteral("upscayl-standard-4x"));
    EXPECT_EQ(cmd.arguments.at(scale + 1), QStringLiteral("4"));
    EXPECT_EQ(cmd.arguments.at(format + 1), QStringLiteral("jpg"));
    EXPECT_FALSE(cmd.arguments.contains(QStringLiteral("digital-art-4x")));
    EXPECT_FALSE(cmd.arguments.contains(QStringLiteral("realesrgan-x4plus")));
}

TEST(PictureEnhance, UpscaylUsesTheCopyBesideTheUserDataFolder)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString home = dir.filePath(QStringLiteral("home"));
    const QString share = home + QStringLiteral("/.local/share/kvision/upscayl");
    ASSERT_TRUE(touchExe(share + QStringLiteral("/upscayl-bin")));
    ASSERT_TRUE(touchFile(share + QStringLiteral("/models/upscayl-standard-4x.param")));
    ASSERT_TRUE(touchFile(share + QStringLiteral("/models/upscayl-standard-4x.bin")));
    const UpscaylCommand cmd = upscaylCommand(QStringLiteral("a.jpg"), QStringLiteral("a_enhanced.jpg"),
                                              QString(), dir.filePath(QStringLiteral("app")), home);
    ASSERT_TRUE(cmd.ok());
    EXPECT_EQ(cmd.binary, QFileInfo(share + QStringLiteral("/upscayl-bin")).absoluteFilePath());
    const int modelDir = cmd.arguments.indexOf(QStringLiteral("-m"));
    ASSERT_GE(modelDir, 0);
    EXPECT_EQ(cmd.arguments.at(modelDir + 1), QFileInfo(share + QStringLiteral("/models")).absoluteFilePath());
}

TEST(PictureEnhance, MissingUpscaylSaysSo)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const UpscaylCommand cmd = upscaylCommand(QStringLiteral("a.jpg"), QStringLiteral("a_enhanced.jpg"),
                                              QString(), dir.path(), dir.path());
    EXPECT_FALSE(cmd.ok());
    EXPECT_TRUE(cmd.binary.isEmpty());
    EXPECT_EQ(cmd.reason, QStringLiteral("Upscayl is not installed."));
}

TEST(PictureEnhance, EnhancedCopyCanBeDiscarded)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString camera = dir.filePath(QStringLiteral("photo.jpg"));
    const QString copy = dir.filePath(QStringLiteral("photo_enhanced.jpg"));
    ASSERT_TRUE(touchFile(camera));
    ASSERT_TRUE(touchFile(copy));
    EXPECT_TRUE(discardEnhancedFile(copy));
    EXPECT_FALSE(QFileInfo::exists(copy));
    EXPECT_TRUE(QFileInfo::exists(camera));
    EXPECT_FALSE(discardEnhancedFile(camera));
    EXPECT_TRUE(QFileInfo::exists(camera));
    EXPECT_FALSE(discardEnhancedFile(dir.filePath(QStringLiteral("../photo_enhanced.jpg"))));
    EXPECT_TRUE(discardEnhancedFile(dir.filePath(QStringLiteral("missing_enhanced.jpg"))));
}

TEST(PictureEnhance, MissingPhotoModelSaysSo)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString home = dir.filePath(QStringLiteral("home"));
    const QString share = home + QStringLiteral("/.local/share/kvision/upscayl");
    ASSERT_TRUE(touchExe(share + QStringLiteral("/upscayl-bin")));
    ASSERT_TRUE(touchFile(share + QStringLiteral("/models/digital-art-4x.param")));
    ASSERT_TRUE(touchFile(share + QStringLiteral("/models/digital-art-4x.bin")));
    const UpscaylCommand cmd = upscaylCommand(QStringLiteral("a.jpg"), QStringLiteral("a_enhanced.jpg"),
                                              QString(), QString(), home);
    EXPECT_FALSE(cmd.ok());
    EXPECT_TRUE(cmd.binary.isEmpty());
    EXPECT_EQ(cmd.reason, QStringLiteral("The Upscayl photo model is not installed."));
}

TEST(PictureEnhance, HighFidelityAndFastCanBeChosen)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString home = dir.filePath(QStringLiteral("home"));
    const QString share = home + QStringLiteral("/.local/share/kvision/upscayl");
    ASSERT_TRUE(touchExe(share + QStringLiteral("/upscayl-bin")));
    ASSERT_TRUE(touchFile(share + QStringLiteral("/models/high-fidelity-4x.param")));
    ASSERT_TRUE(touchFile(share + QStringLiteral("/models/high-fidelity-4x.bin")));
    ASSERT_TRUE(touchFile(share + QStringLiteral("/models/upscayl-lite-4x.param")));
    ASSERT_TRUE(touchFile(share + QStringLiteral("/models/upscayl-lite-4x.bin")));
    ASSERT_TRUE(touchFile(share + QStringLiteral("/models/digital-art-4x.param")));
    ASSERT_TRUE(touchFile(share + QStringLiteral("/models/digital-art-4x.bin")));

    const UpscaylCommand fidelity = upscaylCommand(QStringLiteral("a.jpg"), QStringLiteral("a_fidelity_enhanced.jpg"),
                                                   QString(), QString(), home, QStringLiteral("high-fidelity-4x"));
    ASSERT_TRUE(fidelity.ok());
    const int fidelityName = fidelity.arguments.indexOf(QStringLiteral("-n"));
    const int fidelityScale = fidelity.arguments.indexOf(QStringLiteral("-s"));
    ASSERT_GE(fidelityName, 0);
    ASSERT_GE(fidelityScale, 0);
    EXPECT_EQ(fidelity.arguments.at(fidelityName + 1), QStringLiteral("high-fidelity-4x"));
    EXPECT_EQ(fidelity.arguments.at(fidelityScale + 1), QStringLiteral("4"));

    const UpscaylCommand fast = upscaylCommand(QStringLiteral("a.jpg"), QStringLiteral("a_fast_enhanced.jpg"),
                                               QString(), QString(), home, QStringLiteral("upscayl-lite-4x"));
    ASSERT_TRUE(fast.ok());
    const int fastName = fast.arguments.indexOf(QStringLiteral("-n"));
    ASSERT_GE(fastName, 0);
    EXPECT_EQ(fast.arguments.at(fastName + 1), QStringLiteral("upscayl-lite-4x"));

    EXPECT_FALSE(upscaylKnownModel(QStringLiteral("digital-art-4x")));
    const UpscaylCommand drawing = upscaylCommand(QStringLiteral("a.jpg"), QStringLiteral("a_enhanced.jpg"),
                                                  QString(), QString(), home, QStringLiteral("digital-art-4x"));
    EXPECT_FALSE(drawing.ok());
    EXPECT_FALSE(drawing.arguments.contains(QStringLiteral("digital-art-4x")));
}

TEST(PlaybackStorage, NoCardAndNoRemoteStopsTheSearch)
{
    const QByteArray emptyCard = QByteArray(
        "<hddList><hdd><hddType>SD</hddType><status>notexist</status><capacity>0</capacity></hdd></hddList>");
    const QByteArray offlineCard = QByteArray(
        "<hddList><hdd><hddType>SD</hddType><status>offline</status><capacity>0</capacity></hdd></hddList>");
    const QByteArray noSlots = QByteArray("<hddList></hddList>");
    const QByteArray blankNas = QByteArray(
        "<nasList><nas><ipAddress>0.0.0.0</ipAddress><status>offline</status></nas></nasList>");
    const QByteArray cloudOff = QByteArray("<CloudStorage><enabled>false</enabled></CloudStorage>");

    EXPECT_EQ(playbackStorageDecision(playbackDisks(200, emptyCard), playbackNas(200, blankNas), playbackCloud(200, cloudOff)),
              PlaybackStorage::None);
    EXPECT_EQ(playbackStorageDecision(playbackDisks(200, offlineCard), playbackNas(404, QByteArray()), playbackCloud(404, QByteArray())),
              PlaybackStorage::None);
    EXPECT_EQ(playbackStorageDecision(playbackDisks(200, noSlots), playbackNas(200, blankNas), playbackCloud(200, cloudOff)),
              PlaybackStorage::None);
}

TEST(PlaybackStorage, ACardOrRemoteStorageKeepsTheSearch)
{
    const QByteArray card = QByteArray(
        "<hddList><hdd><hddType>SD</hddType><status>ok</status><capacity>60906</capacity></hdd></hddList>");
    const QByteArray unformatted = QByteArray(
        "<hddList><hdd><hddType>SD</hddType><status>unformatted</status><capacity>1024</capacity></hdd></hddList>");
    const QByteArray nas = QByteArray(
        "<nasList><nas><ipAddress>192.168.1.20</ipAddress><status>offline</status></nas></nasList>");
    const QByteArray cloud = QByteArray("<CloudStorage><enabled>true</enabled></CloudStorage>");
    const QByteArray emptyCard = QByteArray(
        "<hddList><hdd><hddType>SD</hddType><status>notexist</status><capacity>0</capacity></hdd></hddList>");

    EXPECT_EQ(playbackDisks(200, card).local, StorageList::Present);
    EXPECT_EQ(playbackStorageDecision(playbackDisks(200, card), StorageList::Empty, StorageList::Empty), PlaybackStorage::Present);
    EXPECT_EQ(playbackStorageDecision(playbackDisks(200, unformatted), StorageList::Empty, StorageList::Empty), PlaybackStorage::Present);
    EXPECT_EQ(playbackStorageDecision(playbackDisks(200, emptyCard), playbackNas(200, nas), StorageList::Empty), PlaybackStorage::Present);
    EXPECT_EQ(playbackStorageDecision(playbackDisks(200, emptyCard), StorageList::Empty, playbackCloud(200, cloud)), PlaybackStorage::Present);
}

TEST(PlaybackStorage, AnUnclearAnswerStillSearches)
{
    const QByteArray emptyCard = QByteArray(
        "<hddList><hdd><status>notexist</status><capacity>0</capacity></hdd></hddList>");
    EXPECT_EQ(playbackDisks(404, QByteArray()).local, StorageList::Unread);
    EXPECT_EQ(playbackDisks(401, QByteArray()).local, StorageList::Refused);
    EXPECT_EQ(playbackStorageDecision(playbackDisks(200, emptyCard), StorageList::Unread, StorageList::Empty), PlaybackStorage::Unknown);
    EXPECT_EQ(playbackStorageDecision(playbackDisks(401, QByteArray()), StorageList::Empty, StorageList::Empty), PlaybackStorage::Refused);
    EXPECT_EQ(playbackNas(404, QByteArray()), StorageList::Empty);
    EXPECT_EQ(playbackCloud(404, QByteArray()), StorageList::Empty);
}

TEST(TimelineAuth, DoesNotSendARefusedPasswordAgain)
{
    EXPECT_TRUE(shouldSendPassword(false, false));
    EXPECT_FALSE(shouldSendPassword(true, false));
    EXPECT_FALSE(shouldSendPassword(false, true));
    EXPECT_TRUE(talkShouldSendPassword(false, false));
    EXPECT_FALSE(talkShouldSendPassword(true, false));
    EXPECT_FALSE(timelinePostsHttp(2, true));
    EXPECT_TRUE(timelinePostsHttp(2, false));
    EXPECT_FALSE(timelinePostsHttp(1, false));
}

TEST(HikvisionSearchTime, LocalClockKeepsItsHour)
{
    const QDateTime local(QDate(2026, 12, 14), QTime(20, 56, 18), Qt::LocalTime);
    EXPECT_EQ(hikvisionSearchStamp(local), QStringLiteral("2026-12-14T20:56:18Z"));
    const QDateTime midnight(QDate(2026, 12, 14), QTime(0, 0, 0), Qt::LocalTime);
    EXPECT_EQ(hikvisionSearchStamp(midnight), QStringLiteral("2026-12-14T00:00:00Z"));
    if (midnight.offsetFromUtc() != 0)
        EXPECT_NE(hikvisionSearchStamp(midnight), midnight.toUTC().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss")) + QLatin1Char('Z'));

    const QDateTime fromZ = hikvisionSearchWallTime(QStringLiteral("2026-12-14T20:56:18Z"));
    EXPECT_TRUE(fromZ.isValid());
    EXPECT_EQ(fromZ.timeSpec(), Qt::LocalTime);
    EXPECT_EQ(fromZ.time(), QTime(20, 56, 18));
    EXPECT_EQ(fromZ.toMSecsSinceEpoch(), local.toMSecsSinceEpoch());

    const QDateTime fromOffset = hikvisionSearchWallTime(QStringLiteral("2026-12-14T20:56:36-09:00"));
    EXPECT_EQ(fromOffset.time(), QTime(20, 56, 36));
    EXPECT_EQ(fromOffset.timeSpec(), Qt::LocalTime);
    EXPECT_FALSE(hikvisionSearchWallTime(QStringLiteral("not-a-time")).isValid());
}

TEST(HikvisionSearchTime, NextPageStopsWhenItDoesNotMove)
{
    EXPECT_EQ(hikvisionSearchNextPosition(0, 40, true, true), 40);
    EXPECT_EQ(hikvisionSearchNextPosition(41, 32, false, true), -1);
    EXPECT_EQ(hikvisionSearchNextPosition(0, 40, true, false), -1);
    EXPECT_EQ(hikvisionSearchNextPosition(41, 40, true, false), -1);
    EXPECT_EQ(hikvisionSearchNextPosition(1, 0, true, true), -1);

    const QDateTime end(QDate(2026, 12, 14), QTime(23, 59, 59), Qt::LocalTime);
    const QDateTime again = hikvisionSearchContinueFrom(QDateTime(QDate(2026, 12, 14), QTime(1, 11, 54), Qt::LocalTime).toMSecsSinceEpoch(), end, QDateTime());
    EXPECT_TRUE(again.isValid());
    EXPECT_EQ(again.time(), QTime(1, 11, 55));
    EXPECT_FALSE(hikvisionSearchContinueFrom(again.toMSecsSinceEpoch() - 1000, end, again).isValid());
    EXPECT_FALSE(hikvisionSearchContinueFrom(0, end, QDateTime()).isValid());
}

TEST(TimelineAuth, RefusalDoesNotStartTheSdkSearch)
{
    EXPECT_FALSE(timelineStartsSdk(true, 0));
    EXPECT_FALSE(timelineStartsSdk(false, 401));
    EXPECT_FALSE(timelineStartsSdk(true, 401));
    EXPECT_TRUE(timelineStartsSdk(false, 0));
    EXPECT_TRUE(timelineStartsSdk(false, 200));
}

TEST(RecordingSpan, DoesNotAskTheNextChannelAfter401)
{
    EXPECT_FALSE(spanAsksAnotherChannel(401, false));
    EXPECT_FALSE(spanAsksAnotherChannel(0, true));
    EXPECT_TRUE(spanAsksAnotherChannel(200, false));
    EXPECT_TRUE(spanAsksAnotherChannel(0, false));
}

TEST(DownloadLogin, SecondRowDoesNotLogIn)
{
    DownloadAttempt same;
    same.present = true;
    same.sameUser = true;
    same.samePassword = true;
    same.succeeded = true;
    same.refCount = 1;
    EXPECT_EQ(downloadAcquireDecision(false, same), DownloadAcquire::Reuse);

    DownloadAttempt failed = same;
    failed.succeeded = false;
    EXPECT_EQ(downloadAcquireDecision(false, failed), DownloadAcquire::Blocked);
    EXPECT_EQ(downloadAcquireDecision(true, DownloadAttempt()), DownloadAcquire::Blocked);

    DownloadAttempt corrected;
    corrected.present = false;
    EXPECT_EQ(downloadAcquireDecision(false, corrected), DownloadAcquire::Login);

    DownloadAttempt stillHeld = same;
    stillHeld.samePassword = false;
    stillHeld.succeeded = false;
    stillHeld.refCount = 1;
    EXPECT_EQ(downloadAcquireDecision(false, stillHeld), DownloadAcquire::Blocked);
}

TEST(DownloadLogin, SearchReleasesWhenAbandoned)
{
    DownloadHold hold;
    hold.userId = 5;
    hold.abandon = true;
    EXPECT_EQ(downloadHoldOnSearchExit(&hold, false), DownloadHoldEnd::SearchReleases);
    EXPECT_TRUE(hold.released);
    EXPECT_EQ(downloadHoldOnDestroy(&hold), DownloadHoldEnd::GuiOwns);
}

TEST(DownloadLogin, DestructorReleasesAHandoffTheLambdaNeverRan)
{
    DownloadHold hold;
    hold.userId = 5;
    hold.handedOff = true;
    EXPECT_EQ(downloadHoldOnDestroy(&hold), DownloadHoldEnd::DestructorReleases);
    EXPECT_TRUE(hold.released);
    EXPECT_LT(hold.userId, 0);
}

TEST(DownloadLogin, ReleasesOnce)
{
    DownloadHold abandoned;
    abandoned.userId = 5;
    EXPECT_EQ(downloadHoldOnSearchExit(&abandoned, true), DownloadHoldEnd::SearchReleases);
    EXPECT_EQ(downloadHoldOnDestroy(&abandoned), DownloadHoldEnd::GuiOwns);
    EXPECT_EQ(downloadHoldOnLambda(&abandoned), DownloadHoldEnd::GuiOwns);

    DownloadHold handed;
    handed.userId = 7;
    EXPECT_EQ(downloadHoldOnSearchExit(&handed, false), DownloadHoldEnd::GuiOwns);
    EXPECT_TRUE(handed.handedOff);
    EXPECT_EQ(downloadHoldOnStop(&handed, false), DownloadHoldEnd::SearchReleases);
    EXPECT_EQ(downloadHoldOnLambda(&handed), DownloadHoldEnd::GuiOwns);
    EXPECT_EQ(downloadHoldOnDestroy(&handed), DownloadHoldEnd::GuiOwns);

    DownloadHold owned;
    owned.userId = 9;
    owned.handedOff = true;
    EXPECT_EQ(downloadHoldOnLambda(&owned), DownloadHoldEnd::GuiOwns);
    EXPECT_LT(owned.userId, 0);
    EXPECT_EQ(downloadHoldOnStop(&owned, true), DownloadHoldEnd::GuiOwns);
}

TEST(BackupKey, LegacySidecarSelectsTheHistoricalKey)
{
    EXPECT_EQ(backupKeyIdFor(false, QString()), BackupKeyId::Legacy);
    EXPECT_EQ(backupKeyIdFor(true, QStringLiteral("legacy")), BackupKeyId::Legacy);
    EXPECT_EQ(backupKeyIdFor(true, QString()), BackupKeyId::Legacy);
}

TEST(BackupKey, NewSidecarSelectsTheInstallKey)
{
    EXPECT_EQ(backupKeyIdFor(true, QStringLiteral("install")), BackupKeyId::Install);
}

TEST(BackupKey, KeyIsNotACurlArgument)
{
    const QString fixture = QStringLiteral("fixture-export-key");
    const QString url = QStringLiteral("http://10.1.1.1/ISAPI/System/configurationData?secretkey=") + fixture;
    const CurlConfigRequest request = planCurlConfig(QStringLiteral("admin"), QStringLiteral("pw"), url,
                                                     QStringLiteral("GET"), 90, QString(), QByteArray(), QString(),
                                                     QStringLiteral("/tmp/kvision-export.cfg"), QString(), true);
    const QString args = request.args.join(QLatin1Char('\n'));
    EXPECT_FALSE(args.contains(fixture));
    EXPECT_FALSE(args.contains(QStringLiteral("secretkey")));
    EXPECT_FALSE(args.contains(url));
    EXPECT_TRUE(request.stdinConfig.contains("url = \""));
    EXPECT_TRUE(request.stdinConfig.contains("secretkey="));
    EXPECT_TRUE(request.stdinConfig.contains(fixture.toUtf8()));
    EXPECT_FALSE(request.stdinConfig.contains("KVision"));

    const CurlConfigRequest put = planCurlConfig(QStringLiteral("admin"), QStringLiteral("pw"), url,
                                                 QStringLiteral("PUT"), 120, QStringLiteral("/tmp/kvision-export.cfg"),
                                                 QByteArray(), QStringLiteral("application/octet-stream"), QString(),
                                                 QString(), true);
    EXPECT_FALSE(put.args.join(QLatin1Char('\n')).contains(fixture));
    EXPECT_FALSE(put.args.contains(QStringLiteral("http://10.1.1.1/ISAPI/System/configurationData?secretkey=") + fixture));
    EXPECT_TRUE(put.stdinConfig.contains(fixture.toUtf8()));
}

TEST(FaceBuffer, KeepsAFinishedPictureArrivingWithItsJson)
{
    const QByteArray json("{\"eventType\":\"faceCapture\",\"faceCapture\":[{\"faceRect\":{\"height\":0.2}}]}");
    QByteArray jpeg("\xff\xd8\xff", 3);
    jpeg.append(QByteArray(kFaceBufferCap, 'x'));
    jpeg.append("\xff\xd9", 2);
    const QByteArray buffer = json + jpeg;
    ASSERT_GT(buffer.size(), kFaceBufferCap);

    bool unfinished = false;
    const int cut = buffer.size() - kFaceBufferCap / 2;
    const int protect = jpegSpanningCut(buffer, cut, &unfinished);
    EXPECT_FALSE(unfinished);
    EXPECT_GE(protect, json.size());
    const int kept = finishedFaceProtect(protect, unfinished, false, false, 0, buffer);
    EXPECT_EQ(kept, protect);

    const FaceBufferTrim trim = trimFaceParseBuffer(buffer.size(), kept, 0, 0, 0, false, false);
    EXPECT_EQ(trim.dropPrefix, 0);
    EXPECT_EQ(trim.truncateTo, -1);

    const int alreadyParsed = finishedFaceProtect(protect, false, false, false, json.size(), buffer);
    EXPECT_EQ(alreadyParsed, -1);
    EXPECT_EQ(finishedFaceProtect(protect, true, false, false, 0, buffer), protect);
}

TEST(SettingsSecrets, CameraLoginIsNotInTheConf)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString conf = dir.filePath(QStringLiteral("KVision.conf"));
    {
        QSettings settings(conf, QSettings::IniFormat);
        settings.beginGroup(QStringLiteral("CameraLogins"));
        settings.setValue(QStringLiteral("10.0.0.8"),
                          QStringLiteral("{\"user\":\"admin\",\"pass\":\"unit-cam-secret\"}"));
        settings.endGroup();
        settings.sync();
    }
    ASSERT_TRUE(prepareSettingsOnStartup(conf));
    const QString text = readAll(conf);
    EXPECT_FALSE(text.contains(QStringLiteral("unit-cam-secret")));
    EXPECT_FALSE(text.contains(QStringLiteral("CameraLogins")));
    QString user;
    QString pass;
    EXPECT_TRUE(RecorderSecrets::takeCameraLogin(conf, QStringLiteral("10.0.0.8"), &user, &pass));
    EXPECT_EQ(user, QStringLiteral("admin"));
    EXPECT_EQ(pass, QStringLiteral("unit-cam-secret"));
}

TEST(SettingsSecrets, CamPassIsNotInTheConf)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString conf = dir.filePath(QStringLiteral("KVision.conf"));
    {
        QSettings settings(conf, QSettings::IniFormat);
        settings.setValue(QStringLiteral("overlayText"),
                          QStringLiteral("{\"version\":2,\"pass\":\"broker-left-alone\",\"entries\":[{\"camera\":\"Front\",\"camChannel\":1,\"slot\":0,\"camPass\":\"unit-overlay-secret\"}]}"));
        settings.sync();
    }
    ASSERT_TRUE(prepareSettingsOnStartup(conf));
    const QString text = readAll(conf);
    EXPECT_FALSE(text.contains(QStringLiteral("unit-overlay-secret")));
    EXPECT_FALSE(text.contains(QStringLiteral("camPass")));
    EXPECT_TRUE(text.contains(QStringLiteral("broker-left-alone")));
    const QString stored = QSettings(conf, QSettings::IniFormat).value(QStringLiteral("overlayText")).toString();
    const QString opened = RecorderSecrets::openOverlay(stored, conf);
    EXPECT_TRUE(opened.contains(QStringLiteral("unit-overlay-secret")));
    EXPECT_TRUE(opened.contains(QStringLiteral("broker-left-alone")));
}

TEST(SettingsSecrets, MigrationRunsBeforeTheDailyCopy)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString conf = dir.filePath(QStringLiteral("KVision.conf"));
    const QString daily = dir.filePath(QStringLiteral("KVision.conf.daily-2020-01-01"));
    const QByteArray clear = QByteArray("[CameraLogins]\n10.0.0.8={\"user\":\"admin\",\"pass\":\"unit-daily-secret\"}\n");
    {
        QFile file(conf);
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        file.write(clear);
    }
    {
        QFile file(daily);
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        file.write(clear);
    }
    ASSERT_TRUE(prepareSettingsOnStartup(conf));
    EXPECT_FALSE(readAll(conf).contains(QStringLiteral("unit-daily-secret")));
    EXPECT_FALSE(readAll(daily).contains(QStringLiteral("unit-daily-secret")));
    const QString today = dir.filePath(QStringLiteral("KVision.conf.daily-") + QDate::currentDate().toString(Qt::ISODate));
    if (QFile::exists(today))
        EXPECT_FALSE(readAll(today).contains(QStringLiteral("unit-daily-secret")));
    QString user;
    QString pass;
    EXPECT_TRUE(RecorderSecrets::takeCameraLogin(conf, QStringLiteral("10.0.0.8"), &user, &pass));
    EXPECT_EQ(pass, QStringLiteral("unit-daily-secret"));
}

TEST(SettingsSecrets, NewFileAndDailyCopyAreOwnerOnly)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString conf = dir.filePath(QStringLiteral("KVision.conf"));
    {
        QSettings settings(conf, QSettings::IniFormat);
        settings.setValue(QStringLiteral("kept"), QStringLiteral("yes"));
        settings.sync();
    }
    ASSERT_TRUE(prepareSettingsOnStartup(conf));
    EXPECT_TRUE(ownerOnly(conf));
    EXPECT_TRUE(ownerOnly(conf + QStringLiteral(".bak")));
    const QString today = dir.filePath(QStringLiteral("KVision.conf.daily-") + QDate::currentDate().toString(Qt::ISODate));
    ASSERT_TRUE(QFile::exists(today));
    EXPECT_TRUE(ownerOnly(today));
}

TEST(SettingsSecrets, QSettingsReadsAMode600File)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString conf = dir.filePath(QStringLiteral("KVision.conf"));
    {
        QSettings settings(conf, QSettings::IniFormat);
        settings.setValue(QStringLiteral("kept"), QStringLiteral("yes"));
        settings.sync();
    }
    restrictConfigFile(conf);
    EXPECT_TRUE(ownerOnly(conf));
    QSettings again(conf, QSettings::IniFormat);
    EXPECT_EQ(again.value(QStringLiteral("kept")).toString(), QStringLiteral("yes"));
}

TEST(SettingsSecrets, CfgBackupIsUntouched)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString conf = dir.filePath(QStringLiteral("KVision.conf"));
    {
        QSettings settings(conf, QSettings::IniFormat);
        settings.setValue(QStringLiteral("kept"), QStringLiteral("yes"));
        settings.sync();
    }
    const QString cfgDir = dir.filePath(QStringLiteral("backups"));
    QDir().mkpath(cfgDir);
    const QString cfg = cfgDir + QStringLiteral("/cam.cfg");
    {
        QFile file(cfg);
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        file.write("CFG-MARKER-LEAVE-ME");
    }
    ASSERT_TRUE(prepareSettingsOnStartup(conf));
    EXPECT_EQ(readAll(cfg), QStringLiteral("CFG-MARKER-LEAVE-ME"));
}

TEST(OverlayText, OpenPutsCamPassBack)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString conf = dir.filePath(QStringLiteral("KVision.conf"));
    const QString live = QStringLiteral("{\"version\":2,\"pass\":\"broker-left-alone\",\"entries\":[{\"camera\":\"Front\",\"camChannel\":2,\"slot\":1,\"camPass\":\"unit-overlay-secret\",\"enabled\":true}]}");
    const QString sealed = RecorderSecrets::sealOverlay(live, conf);
    ASSERT_FALSE(sealed.isEmpty());
    EXPECT_FALSE(sealed.contains(QStringLiteral("camPass")));
    EXPECT_FALSE(sealed.contains(QStringLiteral("unit-overlay-secret")));
    EXPECT_TRUE(sealed.contains(QStringLiteral("broker-left-alone")));
    const QString opened = RecorderSecrets::openOverlay(sealed, conf);
    EXPECT_TRUE(opened.contains(QStringLiteral("unit-overlay-secret")));
    EXPECT_TRUE(opened.contains(QStringLiteral("broker-left-alone")));
    const QString again = RecorderSecrets::sealOverlay(sealed, conf);
    EXPECT_FALSE(again.contains(QStringLiteral("camPass")));
    EXPECT_TRUE(RecorderSecrets::openOverlay(again, conf).contains(QStringLiteral("unit-overlay-secret")));
}

TEST(OverlayLogin, SealedListGetsItsCameraPasswordBack)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString conf = dir.filePath(QStringLiteral("KVision.conf"));
    const QString live = QStringLiteral("{\"version\":2,\"pass\":\"broker-left-alone\",\"entries\":[{\"camera\":\"10.0.0.8\",\"camChannel\":1,\"slot\":1,\"camUser\":\"admin\",\"camPass\":\"unit-overlay-secret\",\"enabled\":true}]}");
    const QString sealed = RecorderSecrets::sealOverlay(live, conf);
    ASSERT_FALSE(sealed.contains(QStringLiteral("camPass")));
    const QString ready = overlayWithLogins(sealed, conf);
    EXPECT_TRUE(ready.contains(QStringLiteral("unit-overlay-secret")));
    EXPECT_TRUE(ready.contains(QStringLiteral("broker-left-alone")));
    EXPECT_FALSE(ready.contains(QStringLiteral("\"camPass\":\"\"")));
}

TEST(OverlayLogin, RecorderPasswordFillsABlankEntry)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString conf = dir.filePath(QStringLiteral("KVision.conf"));
    ASSERT_FALSE(RecorderSecrets::sealRecorders(
        QStringLiteral("[{\"ip\":\"10.0.0.8\",\"username\":\"admin\",\"password\":\"unit-rec-secret\"}]"), conf).isEmpty());
    const QString overlay = QStringLiteral("{\"version\":2,\"entries\":[{\"camera\":\"10.0.0.8\",\"camChannel\":1,\"slot\":1,\"camUser\":\"admin\",\"enabled\":true},{\"camera\":\"10.0.0.7\",\"camChannel\":1,\"slot\":1,\"camUser\":\"admin\",\"camPass\":\"keep-me\",\"enabled\":true}]}");
    const QString opened = RecorderSecrets::openOverlay(overlay, conf);
    const QString ready = overlayWithLogins(opened, conf);
    const QJsonArray filled = QJsonDocument::fromJson(ready.toUtf8()).object().value(QStringLiteral("entries")).toArray();
    ASSERT_EQ(filled.size(), 2);
    EXPECT_EQ(filled.at(0).toObject().value(QStringLiteral("camPass")).toString(), QStringLiteral("unit-rec-secret"));
    EXPECT_EQ(filled.at(1).toObject().value(QStringLiteral("camPass")).toString(), QStringLiteral("keep-me"));
    rememberNewOverlayLogins(opened, ready, conf);
    const QString stored = QStringLiteral("{\"version\":2,\"entries\":[{\"camera\":\"10.0.0.8\",\"camChannel\":1,\"slot\":1,\"camUser\":\"admin\",\"enabled\":true}]}");
    EXPECT_TRUE(RecorderSecrets::openOverlay(stored, conf).contains(QStringLiteral("unit-rec-secret")));
    EXPECT_EQ(RecorderSecrets::passwordFor(conf, QStringLiteral("10.0.0.8"), QStringLiteral("admin")), QStringLiteral("unit-rec-secret"));
}

TEST(OverlayLogin, ChannelCameraUsesItsRecorder)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString conf = dir.filePath(QStringLiteral("KVision.conf"));
    ASSERT_FALSE(RecorderSecrets::sealRecorders(
        QStringLiteral("[{\"ip\":\"10.0.0.99\",\"username\":\"admin\",\"password\":\"unit-nvr-secret\"}]"), conf).isEmpty());
    const QString overlay = QStringLiteral("{\"version\":2,\"entries\":[{\"camera\":\"10.0.0.4\",\"camChannel\":1,\"slot\":1,\"camUser\":\"admin\",\"enabled\":true},{\"camera\":\"10.0.0.5\",\"camChannel\":1,\"slot\":1,\"camUser\":\"admin\",\"enabled\":true}]}");
    const QString opened = RecorderSecrets::openOverlay(overlay, conf);
    const QString ready = overlayWithLogins(opened, conf, overlayTestRecorder);
    const QJsonArray filled = QJsonDocument::fromJson(ready.toUtf8()).object().value(QStringLiteral("entries")).toArray();
    ASSERT_EQ(filled.size(), 2);
    EXPECT_EQ(filled.at(0).toObject().value(QStringLiteral("camPass")).toString(), QStringLiteral("unit-nvr-secret"));
    EXPECT_TRUE(filled.at(1).toObject().value(QStringLiteral("camPass")).toString().isEmpty());
    const QString unanswered = overlayWithLogins(opened, conf, nullptr);
    const QJsonArray plain = QJsonDocument::fromJson(unanswered.toUtf8()).object().value(QStringLiteral("entries")).toArray();
    ASSERT_EQ(plain.size(), 2);
    EXPECT_TRUE(plain.at(0).toObject().value(QStringLiteral("camPass")).toString().isEmpty());
}

TEST(RecorderSecrets, SealingRecordersKeepsCameraLogins)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString conf = dir.filePath(QStringLiteral("KVision.conf"));
    ASSERT_TRUE(RecorderSecrets::putCameraLogin(conf, QStringLiteral("10.0.0.8"), QStringLiteral("admin"), QStringLiteral("unit-cam-secret")));
    const QString sealed = RecorderSecrets::sealRecorders(
        QStringLiteral("[{\"ip\":\"10.0.0.8\",\"username\":\"admin\",\"password\":\"rec-secret\"}]"), conf);
    ASSERT_FALSE(sealed.isEmpty());
    EXPECT_FALSE(sealed.contains(QStringLiteral("rec-secret")));
    QString user;
    QString pass;
    EXPECT_TRUE(RecorderSecrets::takeCameraLogin(conf, QStringLiteral("10.0.0.8"), &user, &pass));
    EXPECT_EQ(pass, QStringLiteral("unit-cam-secret"));
    EXPECT_EQ(RecorderSecrets::passwordFor(conf, QStringLiteral("10.0.0.8"), QStringLiteral("admin")), QStringLiteral("rec-secret"));
}

TEST(BackupLogin, SavedRecorderPasswordIsUsed)
{
    const BackupLogin login = backupLoginFor(QStringLiteral("admin"), QStringLiteral("recorder-secret"),
                                             false, QString(), QString());
    EXPECT_EQ(login.user, QStringLiteral("admin"));
    EXPECT_EQ(login.pass, QStringLiteral("recorder-secret"));
    EXPECT_FALSE(login.own);
}

TEST(BackupLogin, CameraLoginReplacesTheRecorderPassword)
{
    const BackupLogin login = backupLoginFor(QStringLiteral("admin"), QStringLiteral("recorder-secret"),
                                             true, QStringLiteral("cam"), QStringLiteral("camera-secret"));
    EXPECT_EQ(login.user, QStringLiteral("cam"));
    EXPECT_EQ(login.pass, QStringLiteral("camera-secret"));
    EXPECT_TRUE(login.own);
}

TEST(BackupLogin, ABlankCameraLoginDoesNotEraseTheRecorderPassword)
{
    const BackupLogin login = backupLoginFor(QStringLiteral("admin"), QStringLiteral("recorder-secret"),
                                             true, QStringLiteral("admin"), QString());
    EXPECT_EQ(login.user, QStringLiteral("admin"));
    EXPECT_EQ(login.pass, QStringLiteral("recorder-secret"));
    EXPECT_FALSE(login.own);
}

TEST(BackupNotice, CheckedModelsStayAFairBet)
{
    EXPECT_EQ(backupRestoreStanding(QStringLiteral("DS-2CD2347G2-LSU/SL"), QStringLiteral("V5.7.23")),
              BackupRestoreStanding::Proven);
    EXPECT_EQ(backupRestoreStanding(QStringLiteral("DS-2CD2347G2-LSU/SL"), QStringLiteral("V5.7.23 build 260320")),
              BackupRestoreStanding::Proven);
    EXPECT_EQ(backupRestoreStanding(QStringLiteral("DT387G2P-LSU/SL"), QStringLiteral("V5.7.20")),
              BackupRestoreStanding::Proven);
    EXPECT_EQ(backupRestoreStanding(QStringLiteral("DS-2CD2387G3-LIS2UY/SL"), QStringLiteral("V5.8.40")),
              BackupRestoreStanding::Proven);
    EXPECT_EQ(backupRestoreStanding(QStringLiteral("DS-2CD2483G2-I"), QStringLiteral("V5.7.23")),
              BackupRestoreStanding::Proven);
    EXPECT_EQ(backupRestoreStanding(QStringLiteral("DS-2CD2347G2-LSU/SL"), QStringLiteral("V5.7.230")),
              BackupRestoreStanding::Unchecked);
}

TEST(BackupNotice, ReportNamesWhatASavedFileIs)
{
    const QString facts = backupFactsParagraph();
    EXPECT_TRUE(facts.contains(QStringLiteral("backup.key")));
    EXPECT_TRUE(facts.contains(QStringLiteral("NVR")));
    EXPECT_TRUE(facts.contains(QStringLiteral("export only")));
    EXPECT_FALSE(facts.contains(QStringLiteral("Cabin")));
    EXPECT_FALSE(facts.contains(QStringLiteral("Doggie")));
    EXPECT_FALSE(facts.contains(QStringLiteral("Garage")));
    EXPECT_FALSE(facts.contains(QStringLiteral("Living")));

    const QList<BackupSavedNote> saved = {
        {QStringLiteral("North door"), QStringLiteral("DS-2CD2347G2-LSU/SL"), QStringLiteral("V5.7.23")},
        {QStringLiteral("East gate"), QStringLiteral("DS-2CD2387G2-LSU/SL"), QStringLiteral("V5.7.23")},
        {QStringLiteral("Shed"), QStringLiteral("DS-2CD2432F-IW"), QStringLiteral("V5.4.800")}
    };
    const QString report = backupOutcomeFacts(saved);
    const QString checked = report.section(QLatin1Char('\n'), 0, 0);
    const QString sibling = report.section(QLatin1Char('\n'), 1, 1);
    const QString unchecked = report.section(QLatin1Char('\n'), 2, 2);
    EXPECT_TRUE(checked.startsWith(QStringLiteral("Checked model and firmware:")));
    EXPECT_TRUE(checked.contains(QStringLiteral("North door")));
    EXPECT_TRUE(checked.contains(QStringLiteral("This camera has firmware V5.7.23")));
    EXPECT_FALSE(checked.contains(QStringLiteral("Shed")));
    EXPECT_FALSE(checked.contains(QStringLiteral("East gate")));
    EXPECT_TRUE(sibling.startsWith(QStringLiteral("Same firmware as a model that was restored")));
    EXPECT_TRUE(sibling.contains(QStringLiteral("East gate")));
    EXPECT_TRUE(unchecked.startsWith(QStringLiteral("Unchecked, export only:")));
    EXPECT_TRUE(unchecked.contains(QStringLiteral("Shed")));
    EXPECT_TRUE(unchecked.contains(QStringLiteral("This camera has firmware V5.4.800")));
    EXPECT_TRUE(report.contains(QStringLiteral("backup.key")));
}

TEST(BackupNotice, BatchListsOneCameraPerLine)
{
    const QList<BackupBatchLine> cams = {
        {QStringLiteral("North door"), QStringLiteral("10.0.0.2"), QString()},
        {QStringLiteral("East gate"), QStringLiteral("10.0.0.3"),
         QStringLiteral("no login saved for this camera (a blank password is never sent)")},
        {QStringLiteral("Shed"), QStringLiteral("10.0.0.4"), QString()}
    };
    const QStringList lines = backupBatchReport(cams).split(QStringLiteral("<br>"));
    ASSERT_EQ(lines.size(), 4);
    EXPECT_TRUE(lines.at(0).contains(QStringLiteral("backup.key")));
    EXPECT_EQ(lines.at(1), QStringLiteral("North door 10.0.0.2: successful"));
    EXPECT_EQ(lines.at(2), QStringLiteral("<font color=\"#ff3333\">East gate 10.0.0.3: no password</font>"));
    EXPECT_FALSE(lines.at(1).contains(QStringLiteral("<font")));
    EXPECT_FALSE(lines.at(3).contains(QStringLiteral("<font")));
    EXPECT_EQ(backupShortReason(QStringLiteral("login refused: enter this camera's own username and password")),
              QStringLiteral("login refused"));
    EXPECT_EQ(backupShortReason(QStringLiteral("export failed: the camera answered HTTP 400 (cfgFileSecretKeyError)")),
              QStringLiteral("export failed"));
    EXPECT_EQ(backupShortReason(QStringLiteral("cannot reach the camera")), QStringLiteral("no answer"));
    EXPECT_EQ(lines.at(3), QStringLiteral("Shed 10.0.0.4: successful"));
    EXPECT_FALSE(lines.at(1).contains(QStringLiteral("firmware")));
}

TEST(FirmwareSearch, PanoramicShortNameUsesTheDsModel)
{
    EXPECT_EQ(hikvisionFirmwareSearchTerm(QStringLiteral("DT387G2P-LSU/SL")), QStringLiteral("ds-2cd3t87g2p"));
    EXPECT_EQ(hikvisionFirmwareSearchTerm(QStringLiteral("dt387g2p-lsu/sl")), QStringLiteral("ds-2cd3t87g2p"));
    EXPECT_EQ(hikvisionFirmwareSearchTerm(QStringLiteral("DS-2CD2347G2-LSU/SL")), QStringLiteral("ds-2cd2347g2"));
    EXPECT_EQ(hikvisionFirmwareSearchTerm(QStringLiteral("DS-2CD2387G3-LIS2UY/SL")), QStringLiteral("ds-2cd2387g3"));
    EXPECT_EQ(hikvisionFirmwareSearchTerm(QString()), QString());
}

TEST(BackupNotice, FailedBatchLineEscapesTheCameraName)
{
    const QString report = backupBatchReport({
        {QStringLiteral("A<B"), QStringLiteral("10.0.0.5"), QStringLiteral("cannot reach the camera")}
    });
    EXPECT_TRUE(report.contains(QStringLiteral("<font color=\"#ff3333\">A&lt;B 10.0.0.5: no answer</font>")));
    EXPECT_FALSE(report.contains(QStringLiteral("A<B")));
}

TEST(PtzSnapshot, ParkedLensWantsOneStillWhenTheWideLensReports)
{
    const qint64 fresh = 15000;
    const qint64 moveFresh = 5000;
    const qint64 now = 100000;
    EXPECT_TRUE(ptzLensIsParked(false, false, 0, 0, now, moveFresh));
    EXPECT_TRUE(ptzChannelGetsParkedStill(1, 2));
    EXPECT_FALSE(ptzChannelGetsParkedStill(2, 1));
    EXPECT_TRUE(ptzWantParkedStill(true, 0, 0, now, fresh));
    EXPECT_FALSE(ptzWantParkedStill(true, now - 2000, 0, now, fresh));
}

TEST(PtzSnapshot, WayHomeDoesNotTakeTheParkedStill)
{
    const qint64 moveFresh = 5000;
    const qint64 now = 100000;
    const qint64 parkedAt = now - 20000;
    EXPECT_FALSE(ptzLensIsParked(false, true, now - 1000, parkedAt, now, moveFresh));
    EXPECT_FALSE(ptzLensIsParked(false, true, 0, now - 1000, now, moveFresh));
    EXPECT_FALSE(ptzWantParkedStill(false, 0, parkedAt, now, 15000));
    EXPECT_TRUE(ptzLensIsParked(false, true, 0, now - 6000, now, moveFresh));
}

TEST(PtzSnapshot, ParkedStillFromThisStayCoversTheFirstPicture)
{
    const qint64 fresh = 15000;
    const qint64 parkedAt = 50000;
    const qint64 shotAt = 80000;
    const qint64 now = 82000;
    EXPECT_TRUE(ptzParkedStillCoversFirst(shotAt, parkedAt, now, fresh));
    EXPECT_FALSE(ptzParkedStillCoversFirst(shotAt, shotAt + 1000, now, fresh));
    EXPECT_FALSE(ptzParkedStillCoversFirst(now - 16000, parkedAt, now, fresh));
    EXPECT_TRUE(ptzWantParkedStill(true, now - 16000, parkedAt, now, fresh));
}

TEST(PtzSnapshot, StoredPictureWaitsUntilTheSnapshotIsSent)
{
    EXPECT_TRUE(storedEventPictureWaits(true, 0, kMaxPictureDownloads));
    EXPECT_TRUE(storedEventPictureWaits(false, kMaxPictureDownloads, kMaxPictureDownloads));
    EXPECT_FALSE(storedEventPictureWaits(false, 1, kMaxPictureDownloads));
}

TEST(PtzSnapshot, SnapshotDoesNotWaitForAStoredPicture)
{
    EXPECT_FALSE(kvisionSnapshotWaits(0, kMaxPictureDownloads, false));
    EXPECT_FALSE(kvisionSnapshotWaits(1, kMaxPictureDownloads, false));
    EXPECT_TRUE(kvisionSnapshotWaits(kMaxPictureDownloads, kMaxPictureDownloads, false));
    EXPECT_FALSE(kvisionSnapshotWaits(kMaxPictureDownloads, kMaxPictureDownloads, true));
}
