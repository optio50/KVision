#include "hikvisioncamerainfo.h"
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
#include "cliprank.h"
#include "cliprank.h"
#include "phonelayout.h"
#include "pictureindex.h"
#include "picturepath.h"
#include "picturerules.h"
#include "playbackstorage.h"
#include "eventlog.h"
#include "recorddays.h"
#include "scrollstep.h"

#include <gtest/gtest.h>

#include <cmath>

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QLocale>
#include <QRect>
#include <QSet>
#include <QSize>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QUrl>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>
#include <QVariant>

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

TEST(PictureEnhance, UpscaylPercentIsAWholeNumber)
{
    EXPECT_EQ(upscaylProgressPercent(QStringLiteral("0.00%")), 0);
    EXPECT_EQ(upscaylProgressPercent(QStringLiteral("  8.33%\r")), 8);
    EXPECT_EQ(upscaylProgressPercent(QStringLiteral("12.50%")), 13);
    EXPECT_EQ(upscaylProgressPercent(QStringLiteral("100.00%")), 100);
    EXPECT_EQ(upscaylProgressPercent(QStringLiteral("Upscayled Successfully!")), -1);
    EXPECT_EQ(upscaylProgressPercent(QStringLiteral("12.50")), -1);
    EXPECT_EQ(upscaylProgressPercent(QStringLiteral("150%")), -1);
    EXPECT_EQ(upscaylProgressPercent(QString()), -1);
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

TEST(PictureEnhance, WindowCropIsTheVisiblePart)
{
    const EnhanceCrop crop = viewCrop(1000, 500, 0.25, 0.0, 0.5, 0.4);
    ASSERT_TRUE(crop.ok);
    EXPECT_EQ(crop.x, 250);
    EXPECT_EQ(crop.y, 0);
    EXPECT_GE(crop.w, 500);
    EXPECT_LE(crop.w, 501);
    EXPECT_GE(crop.h, 200);
    EXPECT_LE(crop.h, 201);

    const EnhanceCrop edge = viewCrop(1000, 500, -0.2, 0.0, 0.3, 0.1);
    ASSERT_TRUE(edge.ok);
    EXPECT_EQ(edge.x, 0);
    EXPECT_EQ(edge.w, 100);

    const EnhanceCrop tiny = viewCrop(1000, 500, 0.0, 0.0, 0.008, 0.008);
    ASSERT_TRUE(tiny.ok);
    EXPECT_GT(tiny.w, 0);
    EXPECT_LT(tiny.w, 16);
    EXPECT_LT(tiny.h, 16);

    int w = 0;
    int h = 0;
    EXPECT_TRUE(viewOutputSize(900, 500, &w, &h));
    EXPECT_EQ(w, 900);
    EXPECT_EQ(h, 500);
    EXPECT_TRUE(viewOutputSize(9000, 50, &w, &h));
    EXPECT_EQ(w, 4096);
    EXPECT_EQ(h, 50);
    EXPECT_FALSE(viewOutputSize(0, 10, &w, &h));

    const QImage part = cropPicture(QImage(100, 40, QImage::Format_RGB32), 0.5, 0.0, 0.5, 1.0);
    ASSERT_FALSE(part.isNull());
    EXPECT_GE(part.width(), 49);
    EXPECT_LE(part.width(), 51);
    EXPECT_EQ(part.height(), 40);

    const QImage fitted = scaleToView(QImage(40, 20, QImage::Format_RGB32), 10, 8);
    ASSERT_FALSE(fitted.isNull());
    EXPECT_EQ(fitted.width(), 10);
    EXPECT_EQ(fitted.height(), 8);
}

TEST(PictureEnhance, EnhancedViewKeepsThePictureSize)
{
    int w = 0;
    int h = 0;
    EXPECT_TRUE(enhancedViewSize(704, 378, &w, &h));
    EXPECT_EQ(w, 704);
    EXPECT_EQ(h, 378);
    EXPECT_TRUE(enhancedViewSize(1904, 924, &w, &h));
    EXPECT_EQ(w, 1904);
    EXPECT_EQ(h, 924);
    EXPECT_TRUE(enhancedViewSize(8000, 4000, &w, &h));
    EXPECT_EQ(w, 4096);
    EXPECT_EQ(h, 2048);
    EXPECT_FALSE(enhancedViewSize(0, 10, &w, &h));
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

TEST(ClipRank, CloserPictureComesFirst)
{
    const QVector<ClipScore> scores = {
        {true, 0.2},
        {true, 0.9},
        {true, 0.4},
    };
    const QVector<int> order = orderByScore(scores);
    ASSERT_EQ(order.size(), 3);
    EXPECT_EQ(order.at(0), 1);
    EXPECT_EQ(order.at(1), 2);
    EXPECT_EQ(order.at(2), 0);
}

TEST(ClipRank, APictureWithoutAScoreStaysLast)
{
    const QVector<ClipScore> scores = {
        {false, 0},
        {true, 0.1},
        {true, 0.1},
    };
    const QVector<int> order = orderByScore(scores);
    ASSERT_EQ(order.size(), 3);
    EXPECT_EQ(order.at(0), 1);
    EXPECT_EQ(order.at(1), 2);
    EXPECT_EQ(order.at(2), 0);
}

TEST(ClipRank, TheVectorIsReadFromTheReply)
{
    bool ok = false;
    const QVector<float> wrapped = clipVectorFromPredict("{\"clip\":\"[0.6,0.8]\",\"imageHeight\":2}", &ok);
    EXPECT_TRUE(ok);
    ASSERT_EQ(wrapped.size(), 2);
    EXPECT_FLOAT_EQ(wrapped.at(0), 0.6f);
    EXPECT_FLOAT_EQ(wrapped.at(1), 0.8f);

    ok = false;
    const QVector<float> plain = clipVectorFromPredict("{\"clip\":[1,0]}", &ok);
    EXPECT_TRUE(ok);
    ASSERT_EQ(plain.size(), 2);
    EXPECT_FLOAT_EQ(plain.at(0), 1.f);

    ok = true;
    EXPECT_TRUE(clipVectorFromPredict("{\"imageHeight\":1}", &ok).isEmpty());
    EXPECT_FALSE(ok);

    const QVector<float> same = {0.6f, 0.8f};
    EXPECT_NEAR(clipCosine(same, same), 1.0, 0.0001);
    EXPECT_TRUE(std::isnan(clipCosine(same, QVector<float>())));
}

TEST(ClipRank, ASavedPictureScoresANewSentence)
{
    if (!QCoreApplication::instance()) {
        static int argc = 1;
        static char arg0[] = "kvision_tests";
        static char *argv[] = {arg0, nullptr};
        new QCoreApplication(argc, argv);
    }
    ClipRank rank;
    QVector<float> saved;
    EXPECT_FALSE(rank.pictureVector(QStringLiteral("/no-such.jpg"), &saved));
    EXPECT_FALSE(rank.rememberPicture(QString(), QVector<float>{1.f, 0.f}));
    EXPECT_FALSE(rank.rememberPicture(QStringLiteral("/shirt.jpg"), {}));
    ASSERT_TRUE(rank.rememberPicture(QStringLiteral("/shirt.jpg"), QVector<float>{1.f, 0.f}));

    ASSERT_TRUE(rank.pictureVector(QStringLiteral("/shirt.jpg"), &saved));
    const QVector<float> sameWords = {1.f, 0.f};
    const QVector<float> otherWords = {0.f, 1.f};
    EXPECT_NEAR(clipCosine(saved, sameWords), 1.0, 0.0001);
    EXPECT_LT(clipCosine(saved, otherWords), clipCosine(saved, sameWords));

    rank.cancel();
    ASSERT_TRUE(rank.pictureVector(QStringLiteral("/shirt.jpg"), &saved));
    rank.discard();
    EXPECT_FALSE(rank.pictureVector(QStringLiteral("/shirt.jpg"), &saved));
}

TEST(PictureIndex, NextPassIsFifteenMinutes)
{
    EXPECT_EQ(kPictureIndexFirstWaitMs, 60 * 1000);
    EXPECT_EQ(kPictureIndexGapMs, 15 * 60 * 1000);
    EXPECT_EQ(kPictureIndexPassCap, 200);
    EXPECT_EQ(pictureIndexWaitMs(true), kPictureIndexFirstWaitMs);
    EXPECT_EQ(pictureIndexWaitMs(false), kPictureIndexGapMs);
}

TEST(PictureIndex, APassWaitsWhileThePictureServiceIsInUse)
{
    EXPECT_TRUE(pictureIndexPassMayStart(false, false, false));
    EXPECT_FALSE(pictureIndexPassMayStart(true, false, false));
    EXPECT_FALSE(pictureIndexPassMayStart(false, true, false));
    EXPECT_FALSE(pictureIndexPassMayStart(false, false, true));
}

TEST(PictureIndex, APassTakesTheNewestTwoHundred)
{
    QVector<PicturePassChoice> files;
    for (int i = 1; i <= 250; ++i) {
        PicturePassChoice choice;
        choice.name = QStringLiteral("cam_%1-motion.jpg").arg(i);
        choice.timeMs = i;
        choice.needsWhole = true;
        files.append(choice);
    }
    PicturePassChoice done;
    done.name = QStringLiteral("done.jpg");
    done.timeMs = 9999;
    files.append(done);
    PicturePassChoice cropOnly;
    cropOnly.name = QStringLiteral("crop.jpg");
    cropOnly.timeMs = 240;
    cropOnly.needsCrop = true;
    files.append(cropOnly);

    const QVector<PicturePassChoice> pass = pictureIndexPassFiles(files, kPictureIndexPassCap);
    ASSERT_EQ(pass.size(), kPictureIndexPassCap);
    EXPECT_EQ(pass.first().timeMs, 250);
    EXPECT_EQ(pass.last().timeMs, 52);
    bool sawCrop = false;
    bool sawDone = false;
    for (const PicturePassChoice &choice : pass) {
        if (choice.name == QStringLiteral("crop.jpg"))
            sawCrop = true;
        if (choice.name == QStringLiteral("done.jpg"))
            sawDone = true;
        EXPECT_GE(choice.timeMs, 52);
    }
    EXPECT_TRUE(sawCrop);
    EXPECT_FALSE(sawDone);

    const QVector<PicturePassChoice> all = pictureIndexPassFiles(files, 0);
    EXPECT_EQ(all.size(), 251);
    EXPECT_EQ(all.first().timeMs, 250);
    EXPECT_EQ(all.last().timeMs, 1);
}

TEST(PictureIndex, TheGapLineNamesTheWaitingPictures)
{
    const QDateTime early(QDate(2026, 12, 24), QTime(11, 4), Qt::LocalTime);
    const QDateTime late(QDate(2026, 12, 24), QTime(14, 10), Qt::LocalTime);
    SavedPictureGap gap;
    gap.count = 428;
    gap.earliestMs = early.toMSecsSinceEpoch();
    gap.latestMs = late.toMSecsSinceEpoch();
    EXPECT_EQ(savedPictureGapLine(gap),
              QStringLiteral("428 pictures from 11:04 AM to 2:10 PM are not in this search yet."));
    EXPECT_EQ(savedSearchGapLine(true, gap), savedPictureGapLine(gap));
    EXPECT_TRUE(savedSearchGapLine(false, gap).isEmpty());

    gap.count = 1;
    gap.latestMs = gap.earliestMs;
    EXPECT_EQ(savedPictureGapLine(gap),
              QStringLiteral("1 picture at 11:04 AM is not in this search yet."));

    const QDateTime night(QDate(2026, 12, 24), QTime(23, 40), Qt::LocalTime);
    const QDateTime morning(QDate(2026, 12, 25), QTime(0, 10), Qt::LocalTime);
    gap.count = 2;
    gap.earliestMs = night.toMSecsSinceEpoch();
    gap.latestMs = morning.toMSecsSinceEpoch();
    EXPECT_EQ(savedPictureGapLine(gap),
              QStringLiteral("2 pictures from Dec 24, 11:40 PM to Dec 25, 12:10 AM are not in this search yet."));

    const qint64 outside = early.addDays(-2).toMSecsSinceEpoch();
    const SavedPictureGap counted = savedPictureGap(
        {outside, early.toMSecsSinceEpoch(), late.toMSecsSinceEpoch()},
        early.toMSecsSinceEpoch(), late.addSecs(60).toMSecsSinceEpoch());
    EXPECT_EQ(counted.count, 2);
    EXPECT_EQ(counted.earliestMs, early.toMSecsSinceEpoch());
    EXPECT_EQ(counted.latestMs, late.toMSecsSinceEpoch());
    EXPECT_TRUE(savedPictureGapLine(SavedPictureGap()).isEmpty());
}

TEST(ClipRank, FindFinishesWhileAPicturePassRuns)
{
    const SavedSearchClose during = savedSearchClose(true);
    EXPECT_FALSE(during.finding);
    EXPECT_FALSE(during.lookAgain);
    const SavedSearchClose idle = savedSearchClose(false);
    EXPECT_FALSE(idle.finding);
    EXPECT_FALSE(idle.lookAgain);
}

TEST(ClipRank, FindDescribesAtMostTwoHundred)
{
    QStringList paths;
    paths.reserve(250);
    for (int i = 1; i <= 250; ++i)
        paths.append(QStringLiteral("/tmp/cam_%1-motion.jpg").arg(1700000000LL + i));
    const QStringList order = savedSearchDescribeOrder(paths, 0, 0, true, kPictureIndexPassCap);
    ASSERT_EQ(order.size(), 200);
    EXPECT_EQ(order.first(), QStringLiteral("/tmp/cam_1700000250-motion.jpg"));
    EXPECT_EQ(order.last(), QStringLiteral("/tmp/cam_1700000051-motion.jpg"));
    EXPECT_TRUE(savedSearchDescribeOrder(paths, 0, 0, false, kPictureIndexPassCap).isEmpty());
}

TEST(PictureIndex, FindDescribesNewestFirstInsideTheChosenDays)
{
    const qint64 older = 1700001000LL * 1000;
    const qint64 middle = 1700002000LL * 1000;
    const qint64 newer = 1700003000LL * 1000;
    const QString olderPath = QStringLiteral("/tmp/cam_%1-motion.jpg").arg(older / 1000);
    const QString middlePath = QStringLiteral("/tmp/cam_%1-motion.jpg").arg(middle / 1000);
    const QString newerPath = QStringLiteral("/tmp/cam_%1-motion.jpg").arg(newer / 1000);
    const QStringList order = savedSearchDescribeOrder(
        {olderPath, middlePath, newerPath}, middle, newer + 1000, true, kPictureIndexPassCap);
    ASSERT_EQ(order.size(), 2);
    EXPECT_EQ(order.at(0), newerPath);
    EXPECT_EQ(order.at(1), middlePath);
    EXPECT_TRUE(savedSearchDescribeOrder({newerPath}, middle, newer + 1000, false, kPictureIndexPassCap).isEmpty());
}

TEST(PictureIndex, KeysNameThePictureFindWillRank)
{
    EXPECT_EQ(pictureFileKey(QStringLiteral("gate.jpg"), false), QStringLiteral("file:gate.jpg"));
    EXPECT_EQ(pictureFileKey(QStringLiteral("gate.jpg"), true), QStringLiteral("file:gate.jpg#crop"));
    EXPECT_TRUE(pictureFileKey(QStringLiteral("../gate.jpg"), false).isEmpty());
    EXPECT_EQ(pictureNvrKey(QStringLiteral("10.0.0.2"), 3, 50, QStringLiteral("human"), false),
              QStringLiteral("nvr:10.0.0.2:3:50:human"));
    EXPECT_EQ(pictureNvrKey(QStringLiteral("10.0.0.2"), 3, 50, QStringLiteral("human"), true),
              QStringLiteral("nvr:10.0.0.2:3:50:human#crop"));
    EXPECT_TRUE(pictureNvrKey(QString(), 3, 50, QStringLiteral("human"), false).isEmpty());
}

TEST(PictureIndex, DescriptionsRoundTrip)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    QHash<QString, QVector<float>> rows;
    rows.insert(QStringLiteral("file:gate.jpg"), QVector<float>{0.25f, -1.5f});
    rows.insert(QStringLiteral("nvr:10.0.0.2:1:10:face#crop"), QVector<float>{1.f, 0.f});
    const QString path = dir.filePath(QStringLiteral("picture-index.dat"));
    ASSERT_TRUE(pictureIndexWrite(path, rows));
    QHash<QString, QVector<float>> back;
    ASSERT_TRUE(pictureIndexRead(path, &back));
    ASSERT_EQ(back.size(), 2);
    ASSERT_EQ(back.value(QStringLiteral("file:gate.jpg")).size(), 2);
    EXPECT_FLOAT_EQ(back.value(QStringLiteral("file:gate.jpg")).at(0), 0.25f);
    EXPECT_FLOAT_EQ(back.value(QStringLiteral("file:gate.jpg")).at(1), -1.5f);
    EXPECT_TRUE(pictureIndexRead(dir.filePath(QStringLiteral("missing.dat")), &back) == false);
}

TEST(PictureIndex, ADifferentModelIsLeftUnread)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("picture-index.dat"));
    {
        QFile file(path);
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        QDataStream out(&file);
        out.setVersion(QDataStream::Qt_5_15);
        out << quint32(0x4b565049);
        out << qint32(1);
        out << quint32(1);
        out << QStringLiteral("file:gate.jpg");
        out << quint32(1);
        out << 0.5f;
    }
    QHash<QString, QVector<float>> rows;
    EXPECT_FALSE(pictureIndexRead(path, &rows));
    EXPECT_TRUE(rows.isEmpty());
    {
        QFile file(path);
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        QDataStream out(&file);
        out.setVersion(QDataStream::Qt_5_15);
        out << quint32(0x4b565049);
        out << qint32(2);
        out << QStringLiteral("ViT-B-32__openai");
        out << quint32(1);
        out << QStringLiteral("file:gate.jpg");
        out << quint32(1);
        out << 0.5f;
    }
    EXPECT_FALSE(pictureIndexRead(path, &rows));
    EXPECT_TRUE(rows.isEmpty());
    EXPECT_EQ(pictureIndexModel(), QStringLiteral("ViT-B-16-SigLIP2__webli"));
}

TEST(PictureIndex, SavedModelNameIsUsed)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString config = dir.path();
    ASSERT_TRUE(QDir().mkpath(config + QStringLiteral("/logs")));
    EXPECT_EQ(pictureIndexModelIn(config), pictureIndexModel());

    QFile choice(config + QStringLiteral("/picture-model"));
    ASSERT_TRUE(choice.open(QIODevice::WriteOnly));
    choice.write("not a model\n");
    choice.close();
    EXPECT_EQ(pictureIndexModelIn(config), pictureIndexModel());

    ASSERT_TRUE(choice.open(QIODevice::WriteOnly | QIODevice::Truncate));
    choice.write("../ViT\n");
    choice.close();
    EXPECT_EQ(pictureIndexModelIn(config), pictureIndexModel());

    ASSERT_TRUE(choice.open(QIODevice::WriteOnly | QIODevice::Truncate));
    choice.write("ViT-B-32-SigLIP2-256__webli\n");
    choice.close();
    EXPECT_EQ(pictureIndexModelIn(config), QStringLiteral("ViT-B-32-SigLIP2-256__webli"));

    QHash<QString, QVector<float>> rows;
    rows.insert(QStringLiteral("file:gate.jpg"), QVector<float>{0.5f});
    const QString index = config + QStringLiteral("/logs/picture-index.dat");
    ASSERT_TRUE(pictureIndexWrite(index, rows));
    QHash<QString, QVector<float>> back;
    ASSERT_TRUE(pictureIndexRead(index, &back));
    EXPECT_FLOAT_EQ(back.value(QStringLiteral("file:gate.jpg")).at(0), 0.5f);

    ASSERT_TRUE(choice.open(QIODevice::WriteOnly | QIODevice::Truncate));
    choice.write("ViT-L-16-SigLIP2-256__webli\n");
    choice.close();
    EXPECT_FALSE(pictureIndexRead(index, &back));
    EXPECT_EQ(pictureIndexModel(), QStringLiteral("ViT-B-16-SigLIP2__webli"));
}

TEST(PictureIndex, RectangleCardIsNotASavedPicture)
{
    const QVector<SavedSearchView> both = savedSearchViews(true, 0.2, true, 0.9);
    ASSERT_EQ(both.size(), 2);
    EXPECT_FALSE(both.at(0).rectangle);
    EXPECT_DOUBLE_EQ(both.at(0).score, 0.2);
    EXPECT_TRUE(both.at(1).rectangle);
    EXPECT_DOUBLE_EQ(both.at(1).score, 0.9);
    EXPECT_EQ(savedSearchViews(true, 0.4, false, 0.0).size(), 1);
    EXPECT_TRUE(savedSearchViews(false, 0.0, true, 0.1).at(0).rectangle);
    EXPECT_TRUE(savedSearchViews(false, 0.0, false, 0.0).isEmpty());

    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString config = dir.path();
    const QString line = QStringLiteral(
        "10 Nov 2026 08:52:24, Human detected, Motion, Gate, 10.0.0.17, recorder 10.0.0.2 ch 17, box 0.10/0.10/0.40/0.40, via NVR");
    QDateTime when = QLocale::c().toDateTime(QStringLiteral("10 Nov 2026 08:52:24"), QStringLiteral("dd MMM yyyy HH:mm:ss"));
    when.setTimeSpec(Qt::LocalTime);
    ASSERT_TRUE(when.isValid());
    const QString picture = savedPicturePath(config, QStringLiteral("10.0.0.17"), when.toSecsSinceEpoch(), 0,
                                             QStringLiteral("Motion"));
    ASSERT_TRUE(QDir().mkpath(QFileInfo(picture).absolutePath()));
    QImage image(400, 300, QImage::Format_RGB32);
    image.fill(Qt::blue);
    ASSERT_TRUE(image.save(picture, "JPEG", 85));
    const qint64 originalSize = QFileInfo(picture).size();
    QFile log(config + QStringLiteral("/logs/Detection.log"));
    ASSERT_TRUE(log.open(QIODevice::WriteOnly));
    log.write(line.toUtf8());
    log.close();

    PictureIndex index;
    index.setConfigFile(config + QStringLiteral("/KVision.conf"));
    const QUrl url(index.rectangleUrl(picture));
    ASSERT_TRUE(url.isLocalFile());
    const QString cut = url.toLocalFile();
    EXPECT_TRUE(cut.contains(QStringLiteral("kvision-rectangles")));
    EXPECT_FALSE(QFileInfo(cut).absoluteFilePath().startsWith(QFileInfo(picture).absolutePath()));
    EXPECT_EQ(QFileInfo(picture).size(), originalSize);
    QImage shown(cut);
    ASSERT_FALSE(shown.isNull());
    EXPECT_LT(shown.width(), 400);
    EXPECT_LT(shown.height(), 300);
}

TEST(PictureIndex, OldAndMissingDescriptionsAreDropped)
{
    const qint64 now = QDateTime(QDate(2026, 12, 23), QTime(12, 0), Qt::UTC).toMSecsSinceEpoch();
    const qint64 recent = now - 2LL * 24 * 3600 * 1000;
    const qint64 old = now - 9LL * 24 * 3600 * 1000;
    const QString keepNvr = pictureNvrKey(QStringLiteral("10.0.0.2"), 4, recent, QStringLiteral("face"), true);
    const QString dropNvr = pictureNvrKey(QStringLiteral("10.0.0.2"), 4, old, QStringLiteral("human"), false);
    QSet<QString> names;
    names.insert(QStringLiteral("keep.jpg"));
    const QStringList drop = pictureIndexDroppedKeys(
        {QStringLiteral("file:keep.jpg"), QStringLiteral("file:keep.jpg#crop"), QStringLiteral("file:gone.jpg"), keepNvr, dropNvr},
        names, now);
    EXPECT_TRUE(drop.contains(QStringLiteral("file:gone.jpg")));
    EXPECT_FALSE(drop.contains(QStringLiteral("file:keep.jpg")));
    EXPECT_FALSE(drop.contains(QStringLiteral("file:keep.jpg#crop")));
    EXPECT_TRUE(drop.contains(dropNvr));
    EXPECT_FALSE(drop.contains(keepNvr));
}

TEST(PictureIndex, ALogLineNamesTheSavedPicture)
{
    const QString config = QStringLiteral("/tmp/kvision-index-test");
    const QString line = QStringLiteral(
        "10 Nov 2026 08:52:24, Human detected, Motion, Gate, 10.0.0.17, recorder 10.0.0.2 ch 17, box 0.10/0.20/0.30/0.40, via NVR");
    const QHash<QString, PictureBox> boxes = pictureBoxesFromLog(line, config);
    QDateTime when = QLocale::c().toDateTime(QStringLiteral("10 Nov 2026 08:52:24"), QStringLiteral("dd MMM yyyy HH:mm:ss"));
    when.setTimeSpec(Qt::LocalTime);
    ASSERT_TRUE(when.isValid());
    const QString name = QFileInfo(savedPicturePath(config, QStringLiteral("10.0.0.17"), when.toSecsSinceEpoch(), 0,
                                                    QStringLiteral("Motion"))).fileName();
    ASSERT_TRUE(boxes.contains(name));
    EXPECT_DOUBLE_EQ(boxes.value(name).x, 0.10);
    EXPECT_DOUBLE_EQ(boxes.value(name).w, 0.30);
    const QString channelName = QFileInfo(savedPicturePath(config, QStringLiteral("10.0.0.17"), when.toSecsSinceEpoch(), 17,
                                                           QStringLiteral("Motion"))).fileName();
    EXPECT_TRUE(boxes.contains(channelName));
    EXPECT_TRUE(smartFittedTarget(QSize(100, 100), 0, 0, 0.01, 0.01).isEmpty());
    EXPECT_TRUE(smartFittedTarget(QSize(1000, 1000), 0.1, 0.1, 0.2, 0.2).isValid());
}

TEST(PictureIndex, AQuietLineEveryThirtySeconds)
{
    EXPECT_TRUE(pictureIndexHeartbeat(0, 259, 16938).isEmpty());
    EXPECT_TRUE(pictureIndexHeartbeat(29999, 259, 16938).isEmpty());
    EXPECT_TRUE(pictureIndexHeartbeat(30000, 0, 16938).isEmpty());
    EXPECT_EQ(pictureIndexHeartbeat(30000, 259, 16938),
              QStringLiteral("Still describing saved pictures. Looking at picture 259 of 16938."));
    EXPECT_EQ(pictureIndexHeartbeat(60000, 260, 16938),
              QStringLiteral("Still describing saved pictures. Looking at picture 260 of 16938."));
}

TEST(PictureIndex, SavedPictureSearchUsesDescribedFilesOnly)
{
    EXPECT_EQ(indexedSavedPictureKeys({QStringLiteral("file:gate.jpg"), QStringLiteral("file:gate.jpg#crop"),
                                       QStringLiteral("nvr:10.0.0.2:1:10:human"), QStringLiteral("file:../x.jpg")}),
              QStringList({QStringLiteral("file:gate.jpg")}));
    EXPECT_EQ(savedPictureFileMs(QStringLiteral("10.0.0.17_1730000000-motion.jpg")), 1730000000000LL);
    EXPECT_EQ(savedPictureFileMs(QStringLiteral("10.0.0.17_ch2_1730000000.jpg")), 1730000000000LL);
    EXPECT_EQ(savedPictureFileMs(QStringLiteral("nope.jpg")), 0);

    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString config = dir.filePath(QStringLiteral("KVision.conf"));
    ASSERT_TRUE(QDir().mkpath(dir.filePath(QStringLiteral("logs/pictures"))));
    const QString line = QStringLiteral(
        "10 Nov 2026 08:52:24, Human detected, Motion, Gate, 10.0.0.17, recorder 10.0.0.2 ch 17, via NVR\n");
    QFile log(dir.filePath(QStringLiteral("logs/Detection.log")));
    ASSERT_TRUE(log.open(QIODevice::WriteOnly));
    log.write(line.toUtf8());
    log.close();
    QDateTime when = QLocale::c().toDateTime(QStringLiteral("10 Nov 2026 08:52:24"), QStringLiteral("dd MMM yyyy HH:mm:ss"));
    when.setTimeSpec(Qt::LocalTime);
    ASSERT_TRUE(when.isValid());
    const QString name = QFileInfo(savedPicturePath(dir.path(), QStringLiteral("10.0.0.17"), when.toSecsSinceEpoch(), 0,
                                                    QStringLiteral("Motion"))).fileName();
    QFile pic(dir.filePath(QStringLiteral("logs/pictures/") + name));
    ASSERT_TRUE(pic.open(QIODevice::WriteOnly));
    pic.write("jpeg");
    pic.close();
    const QString bare = QStringLiteral("10.0.0.17_ch17_") + QString::number(when.toSecsSinceEpoch()) + QStringLiteral(".jpg");
    QFile barePic(dir.filePath(QStringLiteral("logs/pictures/") + bare));
    ASSERT_TRUE(barePic.open(QIODevice::WriteOnly));
    barePic.write("jpeg");
    barePic.close();

    PictureIndex index;
    index.setConfigFile(config);
    ASSERT_TRUE(index.remember(QStringLiteral("file:") + name, QVector<float>{0.2f, 0.3f}));
    ASSERT_TRUE(index.remember(QStringLiteral("file:") + name + QStringLiteral("#crop"), QVector<float>{0.9f, 0.1f}));
    ASSERT_TRUE(index.remember(QStringLiteral("nvr:10.0.0.2:17:10:human"), QVector<float>{0.1f, 0.1f}));
    ASSERT_TRUE(index.remember(QStringLiteral("file:missing.jpg"), QVector<float>{0.4f, 0.4f}));
    ASSERT_TRUE(index.remember(QStringLiteral("file:") + bare, QVector<float>{0.3f, 0.2f}));
    const QVariantList hits = index.savedPictureHits();
    ASSERT_EQ(hits.size(), 2);
    QVariantMap named;
    QVariantMap unnamed;
    for (const QVariant &item : hits) {
        const QVariantMap row = item.toMap();
        if (row.value(QStringLiteral("indexKey")).toString() == QStringLiteral("file:") + name)
            named = row;
        if (row.value(QStringLiteral("indexKey")).toString() == QStringLiteral("file:") + bare)
            unnamed = row;
    }
    EXPECT_EQ(named.value(QStringLiteral("cameraName")).toString(), QStringLiteral("Gate"));
    EXPECT_EQ(named.value(QStringLiteral("kind")).toString(), QStringLiteral("human"));
    EXPECT_EQ(named.value(QStringLiteral("detail")).toString(), QStringLiteral("Motion"));
    EXPECT_EQ(named.value(QStringLiteral("recorderIp")).toString(), QStringLiteral("10.0.0.2"));
    EXPECT_EQ(named.value(QStringLiteral("channelId")).toInt(), 17);
    EXPECT_EQ(named.value(QStringLiteral("indexKey")).toString(), QStringLiteral("file:") + name);
    EXPECT_TRUE(named.value(QStringLiteral("image")).toString().endsWith(name));
    EXPECT_EQ(named.value(QStringLiteral("timeMs")).toLongLong(), when.toMSecsSinceEpoch());
    EXPECT_EQ(unnamed.value(QStringLiteral("recorderIp")).toString(), QStringLiteral("10.0.0.2"));
    EXPECT_EQ(unnamed.value(QStringLiteral("channelId")).toInt(), 17);
    EXPECT_EQ(unnamed.value(QStringLiteral("cameraName")).toString(), QStringLiteral("Gate"));
}

TEST(PictureIndex, AskedPictureNamesTheCameraThatTookIt)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString config = dir.filePath(QStringLiteral("KVision.conf"));
    const QString pictures = dir.filePath(QStringLiteral("logs/pictures"));
    ASSERT_TRUE(QDir().mkpath(pictures));
    QDateTime when = QLocale::c().toDateTime(QStringLiteral("10 Nov 2026 08:52:24"), QStringLiteral("dd MMM yyyy HH:mm:ss"));
    when.setTimeSpec(Qt::LocalTime);
    ASSERT_TRUE(when.isValid());
    const qint64 lineSecs = when.toSecsSinceEpoch();
    const qint64 askedSecs = lineSecs + 1000;
    const qint64 bareSecs = lineSecs + 2000;
    const qint64 porchSecs = lineSecs + 3000;
    const qint64 splitSecs = lineSecs + 4000;
    const QString logText =
        QStringLiteral("10 Nov 2026 08:52:24, Human detected, Line crossing, Yard, 10.0.0.90, recorder 10.0.0.2 ch 14, via NVR\n")
        + QStringLiteral("10 Nov 2026 08:52:24, Human detected, Line crossing, Porch, 10.0.0.50, recorder 10.0.0.50 ch 1\n")
        + QStringLiteral("10 Nov 2026 08:52:24, Vehicle detected, Intrusion, Left, 10.0.0.70, recorder 10.0.0.2 ch 3\n")
        + QStringLiteral("10 Nov 2026 08:52:24, Vehicle detected, Intrusion, Right, 10.0.0.70, recorder 10.0.0.3 ch 4\n");
    QFile log(dir.filePath(QStringLiteral("logs/Detection.log")));
    ASSERT_TRUE(log.open(QIODevice::WriteOnly));
    log.write(logText.toUtf8());
    log.close();

    const QString askedName = QFileInfo(savedPicturePath(dir.path(), QStringLiteral("10.0.0.90"), askedSecs, 14,
                                                         QStringLiteral("Asked"))).fileName();
    const QString bareName = QStringLiteral("10.0.0.90_ch14_") + QString::number(bareSecs) + QStringLiteral(".jpg");
    const QString porchName = QFileInfo(savedPicturePath(dir.path(), QStringLiteral("10.0.0.50"), porchSecs, 0,
                                                         QStringLiteral("Asked"))).fileName();
    const QString splitName = QFileInfo(savedPicturePath(dir.path(), QStringLiteral("10.0.0.70"), splitSecs, 0,
                                                         QStringLiteral("Asked"))).fileName();
    const QString namedFile = QFileInfo(savedPicturePath(dir.path(), QStringLiteral("10.0.0.90"), lineSecs, 14,
                                                         QStringLiteral("Line crossing"))).fileName();
    for (const QString &name : {askedName, bareName, porchName, splitName, namedFile}) {
        QFile pic(pictures + QLatin1Char('/') + name);
        ASSERT_TRUE(pic.open(QIODevice::WriteOnly));
        pic.write("jpeg");
        pic.close();
    }

    AskedPictureNote yard;
    yard.secs = askedSecs;
    yard.sourceKey = QStringLiteral("10.0.0.2#12");
    yard.kind = QStringLiteral("Region entrance");
    yard.path = pictures + QLatin1Char('/') + askedName;
    yard.name = QStringLiteral("Yard PTZ");
    AskedPictureNote porch;
    porch.secs = porchSecs;
    porch.sourceKey = QStringLiteral("10.0.0.2#12");
    porch.kind = QStringLiteral("Region entrance");
    porch.path = pictures + QLatin1Char('/') + porchName;
    porch.name = QStringLiteral("Porch cam");
    AskedPictureNote split;
    split.secs = splitSecs;
    split.sourceKey = QStringLiteral("10.0.0.2#12");
    split.kind = QStringLiteral("Region entrance");
    split.path = pictures + QLatin1Char('/') + splitName;
    split.name = QStringLiteral("Split");
    QFile askedLog(dir.filePath(QStringLiteral("logs/asked-pictures.log")));
    ASSERT_TRUE(askedLog.open(QIODevice::WriteOnly));
    askedLog.write((askedPictureLine(yard) + QLatin1Char('\n')).toUtf8());
    askedLog.write((askedPictureLine(porch) + QLatin1Char('\n')).toUtf8());
    askedLog.write((askedPictureLine(split) + QLatin1Char('\n')).toUtf8());
    askedLog.close();

    PictureIndex index;
    index.setConfigFile(config);
    ASSERT_TRUE(index.remember(QStringLiteral("file:") + askedName, QVector<float>{0.1f, 0.2f}));
    ASSERT_TRUE(index.remember(QStringLiteral("file:") + bareName, QVector<float>{0.2f, 0.2f}));
    ASSERT_TRUE(index.remember(QStringLiteral("file:") + porchName, QVector<float>{0.3f, 0.2f}));
    ASSERT_TRUE(index.remember(QStringLiteral("file:") + splitName, QVector<float>{0.4f, 0.2f}));
    ASSERT_TRUE(index.remember(QStringLiteral("file:") + namedFile, QVector<float>{0.5f, 0.2f}));
    const QVariantList hits = index.savedPictureHits();
    ASSERT_EQ(hits.size(), 5);
    QHash<QString, QVariantMap> byKey;
    for (const QVariant &item : hits)
        byKey.insert(item.toMap().value(QStringLiteral("indexKey")).toString(), item.toMap());

    const QVariantMap askedHit = byKey.value(QStringLiteral("file:") + askedName);
    EXPECT_EQ(askedHit.value(QStringLiteral("cameraName")).toString(), QStringLiteral("Yard PTZ"));
    EXPECT_EQ(askedHit.value(QStringLiteral("detail")).toString(), QStringLiteral("Asked"));
    EXPECT_EQ(askedHit.value(QStringLiteral("recorderIp")).toString(), QStringLiteral("10.0.0.2"));
    EXPECT_EQ(askedHit.value(QStringLiteral("channelId")).toInt(), 14);
    EXPECT_EQ(askedHit.value(QStringLiteral("timeMs")).toLongLong(), askedSecs * 1000);

    const QVariantMap bareHit = byKey.value(QStringLiteral("file:") + bareName);
    EXPECT_EQ(bareHit.value(QStringLiteral("cameraName")).toString(), QStringLiteral("Yard"));
    EXPECT_EQ(bareHit.value(QStringLiteral("detail")).toString(), QString());
    EXPECT_EQ(bareHit.value(QStringLiteral("recorderIp")).toString(), QStringLiteral("10.0.0.2"));
    EXPECT_EQ(bareHit.value(QStringLiteral("channelId")).toInt(), 14);
    EXPECT_EQ(bareHit.value(QStringLiteral("timeMs")).toLongLong(), bareSecs * 1000);

    const QVariantMap porchHit = byKey.value(QStringLiteral("file:") + porchName);
    EXPECT_EQ(porchHit.value(QStringLiteral("cameraName")).toString(), QStringLiteral("Porch cam"));
    EXPECT_EQ(porchHit.value(QStringLiteral("recorderIp")).toString(), QStringLiteral("10.0.0.50"));
    EXPECT_EQ(porchHit.value(QStringLiteral("channelId")).toInt(), 1);
    EXPECT_EQ(porchHit.value(QStringLiteral("timeMs")).toLongLong(), porchSecs * 1000);

    const QVariantMap splitHit = byKey.value(QStringLiteral("file:") + splitName);
    EXPECT_TRUE(splitHit.value(QStringLiteral("recorderIp")).toString().isEmpty());
    EXPECT_EQ(splitHit.value(QStringLiteral("channelId")).toInt(), 0);
    EXPECT_EQ(splitHit.value(QStringLiteral("cameraName")).toString(), QStringLiteral("Split"));

    const QVariantMap namedHit = byKey.value(QStringLiteral("file:") + namedFile);
    EXPECT_EQ(namedHit.value(QStringLiteral("cameraName")).toString(), QStringLiteral("Yard"));
    EXPECT_EQ(namedHit.value(QStringLiteral("detail")).toString(), QStringLiteral("Line crossing"));
    EXPECT_EQ(namedHit.value(QStringLiteral("kind")).toString(), QStringLiteral("human"));
    EXPECT_EQ(namedHit.value(QStringLiteral("channelId")).toInt(), 14);
    EXPECT_EQ(namedHit.value(QStringLiteral("timeMs")).toLongLong(), when.toMSecsSinceEpoch());
}

TEST(PictureIndex, AReclassifiedLineKeepsItsBoxAndNamesTheDetector)
{
    const QString config = QStringLiteral("/tmp/kvision-index-test");
    const QString line = QStringLiteral(
        "10 Nov 2026 08:52:24, Human detected, Line crossing, Yard, 10.0.0.17, recorder 10.0.0.2 ch 17, box 0.10/0.20/0.30/0.40, reclassified, via NVR");
    const QHash<QString, PictureBox> boxes = pictureBoxesFromLog(line, config);
    QDateTime when = QLocale::c().toDateTime(QStringLiteral("10 Nov 2026 08:52:24"), QStringLiteral("dd MMM yyyy HH:mm:ss"));
    when.setTimeSpec(Qt::LocalTime);
    ASSERT_TRUE(when.isValid());
    const QString name = QFileInfo(savedPicturePath(config, QStringLiteral("10.0.0.17"), when.toSecsSinceEpoch(), 0,
                                                    QStringLiteral("Line crossing"))).fileName();
    ASSERT_TRUE(boxes.contains(name));
    EXPECT_DOUBLE_EQ(boxes.value(name).x, 0.10);
    EXPECT_DOUBLE_EQ(boxes.value(name).w, 0.30);
    const QHash<QString, SavedPictureFacts> facts = pictureFactsFromLog(line, config);
    ASSERT_TRUE(facts.contains(name));
    EXPECT_EQ(facts.value(name).kind, QStringLiteral("human"));
    EXPECT_EQ(facts.value(name).detail, QStringLiteral("Line crossing  ·  YOLO26n"));
    EXPECT_EQ(facts.value(name).channel, 17);
}

TEST(PictureIndex, AReclassifiedScoreKeepsTheBoxAndTheAddress)
{
    const QString config = QStringLiteral("/tmp/kvision-index-test");
    const QString line = QStringLiteral(
        "10 Nov 2026 08:52:24, Human detected, Line crossing, Yard, 10.0.0.17, recorder 10.0.0.2 ch 17, box 0.10/0.20/0.30/0.40, reclassified 0.8400, via NVR");
    const QHash<QString, PictureBox> boxes = pictureBoxesFromLog(line, config);
    QDateTime when = QLocale::c().toDateTime(QStringLiteral("10 Nov 2026 08:52:24"), QStringLiteral("dd MMM yyyy HH:mm:ss"));
    when.setTimeSpec(Qt::LocalTime);
    ASSERT_TRUE(when.isValid());
    const QString name = QFileInfo(savedPicturePath(config, QStringLiteral("10.0.0.17"), when.toSecsSinceEpoch(), 0,
                                                    QStringLiteral("Line crossing"))).fileName();
    ASSERT_TRUE(boxes.contains(name));
    EXPECT_DOUBLE_EQ(boxes.value(name).x, 0.10);
    EXPECT_DOUBLE_EQ(boxes.value(name).w, 0.30);
    const QHash<QString, SavedPictureFacts> facts = pictureFactsFromLog(line, config);
    ASSERT_TRUE(facts.contains(name));
    EXPECT_EQ(facts.value(name).kind, QStringLiteral("human"));
    EXPECT_EQ(facts.value(name).detail, QStringLiteral("Line crossing  ·  YOLO26n"));
    EXPECT_EQ(facts.value(name).channel, 17);
}

TEST(DetectionLog, AReclassifiedScoreBecomesAPercentage)
{
    auto peel = [](const QString &line, double *score) {
        QStringList parts = line.split(QStringLiteral(", "));
        EXPECT_TRUE(parts.last().startsWith(QStringLiteral("via ")));
        parts.removeLast();
        const bool taken = detectionLogTakeReclassified(&parts, score);
        return qMakePair(taken, parts);
    };
    double score = 0;
    const auto bare = peel(QStringLiteral(
        "10 Nov 2026 08:52:24, Human detected, Line crossing, Yard, 10.0.0.17, recorder 10.0.0.2 ch 17, box 0.10/0.20/0.30/0.40, reclassified, via NVR"),
                           &score);
    EXPECT_TRUE(bare.first);
    EXPECT_DOUBLE_EQ(score, -1);
    EXPECT_EQ(detectionLogPercent(score), -1);
    EXPECT_TRUE(bare.second.last().startsWith(QStringLiteral("box ")));
    EXPECT_EQ(bare.second.at(4), QStringLiteral("10.0.0.17"));

    const auto scored = peel(QStringLiteral(
        "10 Nov 2026 08:52:24, Human detected, Line crossing, Yard, 10.0.0.17, recorder 10.0.0.2 ch 17, box 0.10/0.20/0.30/0.40, reclassified 0.8400, via NVR"),
                             &score);
    EXPECT_TRUE(scored.first);
    EXPECT_NEAR(score, 0.84, 1e-9);
    EXPECT_EQ(detectionLogPercent(score), 84);
    EXPECT_TRUE(scored.second.last().startsWith(QStringLiteral("box ")));
    EXPECT_EQ(scored.second.at(4), QStringLiteral("10.0.0.17"));

    const auto junk = peel(QStringLiteral(
        "10 Nov 2026 08:52:24, Human detected, Line crossing, Yard, 10.0.0.17, reclassified nope, via camera"),
                           &score);
    EXPECT_TRUE(junk.first);
    EXPECT_DOUBLE_EQ(score, -1);
    EXPECT_EQ(junk.second.last(), QStringLiteral("10.0.0.17"));

    EXPECT_EQ(detectionLogReclassifiedField(0.84), QStringLiteral("reclassified 0.8400"));
    EXPECT_EQ(detectionLogReclassifiedField(-1), QStringLiteral("reclassified"));
    EXPECT_EQ(detectionLogReclassifiedField(1.5), QStringLiteral("reclassified"));
    QStringList roundTrip;
    roundTrip << QStringLiteral("10.0.0.17") << detectionLogReclassifiedField(0.845);
    EXPECT_TRUE(detectionLogTakeReclassified(&roundTrip, &score));
    EXPECT_EQ(roundTrip, QStringList() << QStringLiteral("10.0.0.17"));
    EXPECT_EQ(detectionLogPercent(score), 85);
    EXPECT_EQ(detectionLogPercent(0.20), 20);
    EXPECT_EQ(detectionLogPercent(1.0), 100);
    EXPECT_EQ(detectionLogPercent(-1), -1);
}

TEST(PictureIndex, OldSavedPictureSaysTheLogIsGone)
{
    EXPECT_EQ(kEventLogKeepDays, 90);
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString pictures = dir.filePath(QStringLiteral("logs/pictures"));
    ASSERT_TRUE(QDir().mkpath(pictures));
    const auto wholeSecond = [](const QDateTime &when) {
        return QDateTime(when.date(), QTime(when.time().hour(), when.time().minute(), when.time().second()));
    };
    const QDateTime now = QDateTime::currentDateTime();
    const QDateTime oldWhen = wholeSecond(now.addDays(-(kEventLogKeepDays + 10)));
    const QDateTime gapWhen = wholeSecond(now.addDays(-40));
    const QDateTime recentWhen = wholeSecond(now.addDays(-2));
    const QDateTime keptWhen = wholeSecond(now.addDays(-(kEventLogKeepDays + 20)));
    const QDateTime logStart = wholeSecond(now.addDays(-5));
    const QString oldName = QFileInfo(savedPicturePath(dir.path(), QStringLiteral("10.0.0.41"), oldWhen.toSecsSinceEpoch(), 0,
                                                       QStringLiteral("Intrusion"))).fileName();
    const QString gapName = QFileInfo(savedPicturePath(dir.path(), QStringLiteral("10.0.0.41"), gapWhen.toSecsSinceEpoch(), 0,
                                                       QStringLiteral("Line crossing"))).fileName();
    const QString recentName = QFileInfo(savedPicturePath(dir.path(), QStringLiteral("10.0.0.41"), recentWhen.toSecsSinceEpoch(), 0,
                                                          QStringLiteral("Intrusion"))).fileName();
    const QString keptName = QFileInfo(savedPicturePath(dir.path(), QStringLiteral("10.0.0.40"), keptWhen.toSecsSinceEpoch(), 0,
                                                        QStringLiteral("Line crossing"))).fileName();
    for (const QString &name : {oldName, gapName, recentName, keptName}) {
        QFile pic(pictures + QLatin1Char('/') + name);
        ASSERT_TRUE(pic.open(QIODevice::WriteOnly));
        pic.write("jpeg");
        pic.close();
    }
    const QString line = QLocale::c().toString(logStart, QStringLiteral("dd MMM yyyy HH:mm:ss"))
            + QStringLiteral(", Human detected, Motion, Gate, 10.0.0.42, recorder 10.0.0.2 ch 2\n")
            + QLocale::c().toString(keptWhen, QStringLiteral("dd MMM yyyy HH:mm:ss"))
            + QStringLiteral(", Human detected, Line crossing, Porch, 10.0.0.40, recorder 10.0.0.2 ch 1\n");
    QFile log(dir.filePath(QStringLiteral("logs/Detection.log")));
    ASSERT_TRUE(log.open(QIODevice::WriteOnly));
    log.write(line.toUtf8());
    log.close();

    PictureIndex index;
    index.setConfigFile(dir.filePath(QStringLiteral("KVision.conf")));
    ASSERT_TRUE(index.remember(QStringLiteral("file:") + oldName, QVector<float>{0.1f, 0.2f}));
    ASSERT_TRUE(index.remember(QStringLiteral("file:") + gapName, QVector<float>{0.15f, 0.2f}));
    ASSERT_TRUE(index.remember(QStringLiteral("file:") + recentName, QVector<float>{0.2f, 0.2f}));
    ASSERT_TRUE(index.remember(QStringLiteral("file:") + keptName, QVector<float>{0.3f, 0.2f}));
    const QVariantList hits = index.savedPictureHits();
    ASSERT_EQ(hits.size(), 4);
    QHash<QString, QVariantMap> byKey;
    for (const QVariant &item : hits)
        byKey.insert(item.toMap().value(QStringLiteral("indexKey")).toString(), item.toMap());

    const QVariantMap oldHit = byKey.value(QStringLiteral("file:") + oldName);
    EXPECT_EQ(oldHit.value(QStringLiteral("logNote")).toString(),
              QStringLiteral("This file is older than 90 days. Picture only, no video. No event line describes it."));
    EXPECT_TRUE(oldHit.value(QStringLiteral("recorderIp")).toString().isEmpty());
    EXPECT_EQ(oldHit.value(QStringLiteral("timeMs")).toLongLong(), oldWhen.toMSecsSinceEpoch());

    const QVariantMap gapHit = byKey.value(QStringLiteral("file:") + gapName);
    EXPECT_EQ(gapHit.value(QStringLiteral("logNote")).toString(),
              QStringLiteral("No event line describes this picture. Picture only, no video."));

    const QVariantMap recentHit = byKey.value(QStringLiteral("file:") + recentName);
    EXPECT_TRUE(recentHit.value(QStringLiteral("logNote")).toString().isEmpty());

    const QVariantMap keptHit = byKey.value(QStringLiteral("file:") + keptName);
    EXPECT_TRUE(keptHit.value(QStringLiteral("logNote")).toString().isEmpty());
    EXPECT_EQ(keptHit.value(QStringLiteral("cameraName")).toString(), QStringLiteral("Porch"));
    EXPECT_EQ(keptHit.value(QStringLiteral("channelId")).toInt(), 1);
    EXPECT_EQ(keptHit.value(QStringLiteral("recorderIp")).toString(), QStringLiteral("10.0.0.2"));
}

TEST(ScrollStep, WheelMovesOnlyTheDistanceAsked)
{
    const ScrollDelta notch = scrollContentDelta(0, 0, 0, 120, 3);
    EXPECT_DOUBLE_EQ(notch.y, -72);
    EXPECT_DOUBLE_EQ(notch.x, 0);
    const ScrollDelta back = scrollContentDelta(0, 0, 0, -120, 3);
    EXPECT_DOUBLE_EQ(back.y, 72);
    const ScrollDelta trackpad = scrollContentDelta(0, 12, 0, 120, 3);
    EXPECT_DOUBLE_EQ(trackpad.y, -12);
    EXPECT_DOUBLE_EQ(scrollClamp(100, 50, 0, 500), 150);
    EXPECT_DOUBLE_EQ(scrollClamp(0, -30, 0, 500), 0);
    EXPECT_DOUBLE_EQ(scrollClamp(480, 50, 0, 500), 500);
}

TEST(ScrollStep, ManualGotoUsesTheHeading)
{
    EXPECT_EQ(manualAnchor(QStringLiteral("1. Description of Button Actions")),
              QStringLiteral("1-description-of-button-actions"));
    EXPECT_EQ(manualAnchor(QStringLiteral("2. Installation and Launching")),
              QStringLiteral("2-installation-and-launching"));
    EXPECT_EQ(manualAnchor(QStringLiteral("3. Managing NVR/DVR Recorders")),
              QStringLiteral("3-managing-nvrdvr-recorders"));
    EXPECT_EQ(manualAnchor(QStringLiteral("4. Live View and Viewport Overlays")),
              QStringLiteral("4-live-view-and-viewport-overlays"));
    EXPECT_EQ(manualAnchor(QStringLiteral("5. Screen Layouts, Presets, and Toolbar")),
              QStringLiteral("5-screen-layouts-presets-and-toolbar"));
    EXPECT_EQ(manualAnchor(QStringLiteral("6. System Statistics Panel (System Stats)")),
              QStringLiteral("6-system-statistics-panel-system-stats"));
    EXPECT_EQ(manualAnchor(QStringLiteral("7. Playback Archive Player")),
              QStringLiteral("7-playback-archive-player"));
    EXPECT_EQ(manualAnchor(QStringLiteral("8. Downloading Recordings (Downloader)")),
              QStringLiteral("8-downloading-recordings-downloader"));
    EXPECT_EQ(manualAnchor(QStringLiteral("9. Advanced Settings and Customization in Options Window")),
              QStringLiteral("9-advanced-settings-and-customization-in-options-window"));
    EXPECT_EQ(manualAnchor(QStringLiteral("10. Keyboard Shortcuts and Mouse Controls")),
              QStringLiteral("10-keyboard-shortcuts-and-mouse-controls"));
    EXPECT_EQ(manualAnchor(QStringLiteral("11. Taking Snapshots and Path Configuration")),
              QStringLiteral("11-taking-snapshots-and-path-configuration"));
    EXPECT_EQ(manualAnchor(QStringLiteral("12. The Right-Click Menu and Quick Tools")),
              QStringLiteral("12-the-right-click-menu-and-quick-tools"));
    EXPECT_EQ(manualAnchor(QStringLiteral("13. Detection Events: Frames, Log and Pictures")),
              QStringLiteral("13-detection-events-frames-log-and-pictures"));
    EXPECT_EQ(manualAnchor(QStringLiteral("14. Camera Tools (Backup, Clock, Firmware, Reboot)")),
              QStringLiteral("14-camera-tools-backup-clock-firmware-reboot"));
    EXPECT_EQ(manualAnchor(QStringLiteral("15. Watch TV")),
              QStringLiteral("15-watch-tv"));
    EXPECT_EQ(manualAnchor(QStringLiteral("Table of Contents")),
              QStringLiteral("table-of-contents"));
}

TEST(RecordDays, MonthSummaryNamesTheRecordedDays)
{
    bool recognized = false;
    const QByteArray body =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<trackDailyDistribution>"
        "<dayList>"
        "<day><id>1</id><dayOfMonth>1</dayOfMonth><record>true</record></day>"
        "<day><id>2</id><dayOfMonth>2</dayOfMonth><record>false</record></day>"
        "<day><id>15</id><record>1</record></day>"
        "</dayList>"
        "</trackDailyDistribution>";
    EXPECT_EQ(recordDaysFromDistribution(body, &recognized), QVector<int>({1, 15}));
    EXPECT_TRUE(recognized);

    recognized = false;
    const QByteArray empty =
        "<trackDailyDistribution><dayList></dayList></trackDailyDistribution>";
    EXPECT_TRUE(recordDaysFromDistribution(empty, &recognized).isEmpty());
    EXPECT_TRUE(recognized);

    recognized = true;
    EXPECT_TRUE(recordDaysFromDistribution("not a calendar", &recognized).isEmpty());
    EXPECT_FALSE(recognized);
}

TEST(ClipRank, SavedSearchScoresOnlyTheChosenDays)
{
    EXPECT_EQ(rankSavedPictures(nullptr, {}, 0, 0).status, SavedRankStatus::NoneDescribed);

    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString config = dir.filePath(QStringLiteral("KVision.conf"));
    ASSERT_TRUE(QDir().mkpath(dir.filePath(QStringLiteral("logs/pictures"))));
    QDateTime when = QLocale::c().toDateTime(QStringLiteral("10 Nov 2026 08:52:24"), QStringLiteral("dd MMM yyyy HH:mm:ss"));
    when.setTimeSpec(Qt::LocalTime);
    ASSERT_TRUE(when.isValid());
    const qint64 whenMs = when.toMSecsSinceEpoch();
    QFile log(dir.filePath(QStringLiteral("logs/Detection.log")));
    ASSERT_TRUE(log.open(QIODevice::WriteOnly));
    log.write(QStringLiteral("10 Nov 2026 08:52:24, Human detected, Motion, Gate, 10.0.0.17, recorder 10.0.0.2 ch 17, via NVR\n").toUtf8());
    log.close();
    const QString name = QFileInfo(savedPicturePath(dir.path(), QStringLiteral("10.0.0.17"), when.toSecsSinceEpoch(), 0,
                                                    QStringLiteral("Motion"))).fileName();
    QFile pic(dir.filePath(QStringLiteral("logs/pictures/") + name));
    ASSERT_TRUE(pic.open(QIODevice::WriteOnly));
    pic.write("jpeg");
    pic.close();

    PictureIndex index;
    index.setConfigFile(config);
    ASSERT_TRUE(index.remember(QStringLiteral("file:") + name, QVector<float>{1.f, 0.f}));
    const QVector<float> text{1.f, 0.f};
    const SavedRankResult all = rankSavedPictures(&index, text, 0, 0);
    EXPECT_EQ(all.status, SavedRankStatus::Ready);
    ASSERT_EQ(all.hits.size(), 1);
    EXPECT_EQ(all.hits.at(0).toMap().value(QStringLiteral("indexKey")).toString(), QStringLiteral("file:") + name);

    const SavedRankResult inside = rankSavedPictures(&index, text, whenMs, whenMs + 1);
    EXPECT_EQ(inside.status, SavedRankStatus::Ready);
    EXPECT_EQ(inside.hits.size(), 1);
    EXPECT_EQ(rankSavedPictures(&index, text, whenMs + 1, 0).status, SavedRankStatus::NoneInDays);
    EXPECT_EQ(rankSavedPictures(&index, text, 0, whenMs).status, SavedRankStatus::NoneInDays);
    EXPECT_EQ(rankSavedPictures(&index, QVector<float>{1.f, 0.f, 0.f}, 0, 0).status, SavedRankStatus::NoneScored);
}

TEST(ClipRank, APictureRanksTheCloserPictureFirst)
{
    EXPECT_FALSE(savedLikeProbe(nullptr, QStringLiteral("file:a"), false, nullptr));

    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString config = dir.filePath(QStringLiteral("KVision.conf"));
    ASSERT_TRUE(QDir().mkpath(dir.filePath(QStringLiteral("logs/pictures"))));
    QDateTime when = QLocale::c().toDateTime(QStringLiteral("10 Nov 2026 08:52:24"), QStringLiteral("dd MMM yyyy HH:mm:ss"));
    when.setTimeSpec(Qt::LocalTime);
    ASSERT_TRUE(when.isValid());
    const qint64 nearSecs = when.toSecsSinceEpoch();
    const QString nearName = QFileInfo(savedPicturePath(dir.path(), QStringLiteral("10.0.0.17"), nearSecs, 0,
                                                        QStringLiteral("Motion"))).fileName();
    const QString farName = QFileInfo(savedPicturePath(dir.path(), QStringLiteral("10.0.0.18"), nearSecs + 60, 0,
                                                       QStringLiteral("Motion"))).fileName();
    QFile nearPic(dir.filePath(QStringLiteral("logs/pictures/") + nearName));
    ASSERT_TRUE(nearPic.open(QIODevice::WriteOnly));
    nearPic.write("jpeg");
    nearPic.close();
    QFile farPic(dir.filePath(QStringLiteral("logs/pictures/") + farName));
    ASSERT_TRUE(farPic.open(QIODevice::WriteOnly));
    farPic.write("jpeg");
    farPic.close();
    QFile log(dir.filePath(QStringLiteral("logs/Detection.log")));
    ASSERT_TRUE(log.open(QIODevice::WriteOnly));
    log.write("10 Nov 2026 08:52:24, Human detected, Motion, Gate, 10.0.0.17, recorder 10.0.0.2 ch 17, via NVR\n");
    log.write("10 Nov 2026 08:53:24, Human detected, Motion, Yard, 10.0.0.18, recorder 10.0.0.2 ch 18, via NVR\n");
    log.close();

    PictureIndex index;
    index.setConfigFile(config);
    const QString nearKey = QStringLiteral("file:") + nearName;
    const QString farKey = QStringLiteral("file:") + farName;
    ASSERT_TRUE(index.remember(nearKey, QVector<float>{1.f, 0.f}));
    ASSERT_TRUE(index.remember(nearKey + QStringLiteral("#crop"), QVector<float>{0.f, 1.f}));
    ASSERT_TRUE(index.remember(farKey, QVector<float>{0.2f, 0.8f}));

    QVector<float> probe;
    ASSERT_TRUE(savedLikeProbe(&index, nearKey, false, &probe));
    EXPECT_EQ(probe, (QVector<float>{1.f, 0.f}));
    EXPECT_TRUE(savedLikeProbe(&index, nearKey, false, nullptr));
    ASSERT_TRUE(savedLikeProbe(&index, nearKey, true, &probe));
    EXPECT_EQ(probe, (QVector<float>{0.f, 1.f}));
    ASSERT_TRUE(savedLikeProbe(&index, farKey, true, &probe));
    EXPECT_EQ(probe, (QVector<float>{0.2f, 0.8f}));
    EXPECT_FALSE(savedLikeProbe(&index, QStringLiteral("file:missing"), false, &probe));
    EXPECT_FALSE(savedLikeProbe(&index, QString(), true, &probe));

    const SavedRankResult whole = rankSavedPictures(&index, QVector<float>{1.f, 0.f}, 0, 0);
    EXPECT_EQ(whole.status, SavedRankStatus::Ready);
    ASSERT_GE(whole.hits.size(), 2);
    EXPECT_EQ(whole.hits.at(0).toMap().value(QStringLiteral("indexKey")).toString(), nearKey);
    EXPECT_FALSE(whole.hits.at(0).toMap().value(QStringLiteral("showRectangle")).toBool());
    EXPECT_EQ(whole.hits.at(1).toMap().value(QStringLiteral("indexKey")).toString(), farKey);

    const SavedRankResult crop = rankSavedPictures(&index, QVector<float>{0.f, 1.f}, 0, 0);
    EXPECT_EQ(crop.status, SavedRankStatus::Ready);
    QVariantList cropHits = crop.hits;
    pinSavedLikeChoice(&cropHits, nearKey, true);
    ASSERT_GE(cropHits.size(), 3);
    EXPECT_EQ(cropHits.at(0).toMap().value(QStringLiteral("indexKey")).toString(), nearKey);
    EXPECT_TRUE(cropHits.at(0).toMap().value(QStringLiteral("showRectangle")).toBool());
    EXPECT_EQ(cropHits.at(1).toMap().value(QStringLiteral("indexKey")).toString(), farKey);
    EXPECT_EQ(cropHits.at(2).toMap().value(QStringLiteral("indexKey")).toString(), nearKey);
    EXPECT_FALSE(cropHits.at(2).toMap().value(QStringLiteral("showRectangle")).toBool());

    QVariantList ties;
    QVariantMap otherRect;
    otherRect.insert(QStringLiteral("indexKey"), farKey);
    otherRect.insert(QStringLiteral("showRectangle"), true);
    QVariantMap chosenRect;
    chosenRect.insert(QStringLiteral("indexKey"), nearKey);
    chosenRect.insert(QStringLiteral("showRectangle"), true);
    ties.append(otherRect);
    ties.append(chosenRect);
    pinSavedLikeChoice(&ties, nearKey, true);
    EXPECT_EQ(ties.at(0).toMap().value(QStringLiteral("indexKey")).toString(), nearKey);
    EXPECT_TRUE(ties.at(0).toMap().value(QStringLiteral("showRectangle")).toBool());
    EXPECT_EQ(ties.at(1).toMap().value(QStringLiteral("indexKey")).toString(), farKey);

    QVariantList sameFile;
    sameFile.append(chosenRect);
    QVariantMap chosenWhole;
    chosenWhole.insert(QStringLiteral("indexKey"), nearKey);
    chosenWhole.insert(QStringLiteral("showRectangle"), false);
    sameFile.append(chosenWhole);
    pinSavedLikeChoice(&sameFile, nearKey, false);
    EXPECT_FALSE(sameFile.at(0).toMap().value(QStringLiteral("showRectangle")).toBool());
    EXPECT_TRUE(sameFile.at(1).toMap().value(QStringLiteral("showRectangle")).toBool());
    pinSavedLikeChoice(&sameFile, nearKey + QStringLiteral("#crop"), true);
    EXPECT_TRUE(sameFile.at(0).toMap().value(QStringLiteral("showRectangle")).toBool());
}

TEST(ClipRank, PastDaysDoNotIndexNewPictures)
{
    const qint64 day = 86400000LL;
    const qint64 today = 1000000000000LL;
    const qint64 tomorrow = today + day;
    const qint64 yesterday = today - day;
    EXPECT_TRUE(savedSearchIndexesNewPictures(0, 0, today, tomorrow));
    EXPECT_TRUE(savedSearchIndexesNewPictures(today, tomorrow, today, tomorrow));
    EXPECT_TRUE(savedSearchIndexesNewPictures(today, 0, today, tomorrow));
    EXPECT_TRUE(savedSearchIndexesNewPictures(0, tomorrow, today, tomorrow));
    EXPECT_TRUE(savedSearchIndexesNewPictures(yesterday, 0, today, tomorrow));
    EXPECT_TRUE(savedSearchIndexesNewPictures(yesterday, tomorrow, today, tomorrow));
    EXPECT_FALSE(savedSearchIndexesNewPictures(yesterday, today, today, tomorrow));
    EXPECT_FALSE(savedSearchIndexesNewPictures(0, today, today, tomorrow));
    EXPECT_FALSE(savedSearchIndexesNewPictures(yesterday - day, yesterday, today, tomorrow));
    EXPECT_FALSE(savedSearchIndexesNewPictures(tomorrow, tomorrow + day, today, tomorrow));
    EXPECT_TRUE(savedSearchIndexesNewPictures(yesterday, today, 0, tomorrow));
    EXPECT_TRUE(savedSearchIndexesNewPictures(yesterday, today, today, today));
}

TEST(ClipRank, SavedSearchKeepsTheChosenDays)
{
    EXPECT_TRUE(savedHitInRange(0, 0, 0));
    EXPECT_TRUE(savedHitInRange(50, 0, 0));
    EXPECT_FALSE(savedHitInRange(0, 10, 0));
    EXPECT_FALSE(savedHitInRange(0, 0, 10));
    EXPECT_TRUE(savedHitInRange(10, 10, 20));
    EXPECT_TRUE(savedHitInRange(19, 10, 20));
    EXPECT_FALSE(savedHitInRange(20, 10, 20));
    EXPECT_FALSE(savedHitInRange(9, 10, 20));
    EXPECT_TRUE(savedHitInRange(50, 10, 0));
    EXPECT_FALSE(savedHitInRange(9, 10, 0));
    EXPECT_TRUE(savedHitInRange(19, 0, 20));
    EXPECT_FALSE(savedHitInRange(20, 0, 20));
}

TEST(PictureIndex, SavedPictureDaysFollowThePictureTime)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString config = dir.filePath(QStringLiteral("KVision.conf"));
    const QString pictures = dir.filePath(QStringLiteral("logs/pictures"));
    ASSERT_TRUE(QDir().mkpath(pictures));
    QDateTime when = QLocale::c().toDateTime(QStringLiteral("10 Nov 2026 08:52:24"), QStringLiteral("dd MMM yyyy HH:mm:ss"));
    when.setTimeSpec(Qt::LocalTime);
    ASSERT_TRUE(when.isValid());
    const QDateTime next = when.addDays(1);
    QFile log(dir.filePath(QStringLiteral("logs/Detection.log")));
    ASSERT_TRUE(log.open(QIODevice::WriteOnly));
    log.write(QStringLiteral("10 Nov 2026 08:52:24, Human detected, Motion, Gate, 10.0.0.17, recorder 10.0.0.2 ch 17, via NVR\n").toUtf8());
    log.close();
    const QString named = QFileInfo(savedPicturePath(dir.path(), QStringLiteral("10.0.0.17"), when.toSecsSinceEpoch(), 0,
                                                     QStringLiteral("Motion"))).fileName();
    const QString later = QStringLiteral("10.0.0.17_") + QString::number(next.toSecsSinceEpoch()) + QStringLiteral("-motion.jpg");
    for (const QString &name : {named, later, QStringLiteral("nope.jpg"), QStringLiteral("fresh.jpg")}) {
        QFile pic(pictures + QLatin1Char('/') + name);
        ASSERT_TRUE(pic.open(QIODevice::WriteOnly));
        pic.write("jpeg");
        pic.close();
    }
    PictureIndex index;
    index.setConfigFile(config);
    ASSERT_TRUE(index.remember(QStringLiteral("file:") + named, QVector<float>{0.2f, 0.3f}));
    ASSERT_TRUE(index.remember(QStringLiteral("file:") + named + QStringLiteral("#crop"), QVector<float>{0.9f, 0.1f}));
    ASSERT_TRUE(index.remember(QStringLiteral("file:") + later, QVector<float>{0.1f, 0.4f}));
    ASSERT_TRUE(index.remember(QStringLiteral("file:nope.jpg"), QVector<float>{0.2f, 0.2f}));
    const QString first = when.date().toString(QStringLiteral("yyyy-MM-dd"));
    const QString second = next.date().toString(QStringLiteral("yyyy-MM-dd"));
    EXPECT_EQ(index.savedPictureDays(), QStringList({first, second}));
}

TEST(PictureIndex, FindNamesPicturesTheNightIndexHasNotDescribed)
{
    EXPECT_TRUE(savedFindCatchUpNote(0, 0).isEmpty());
    EXPECT_TRUE(savedFindCatchUpNote(12, 12).isEmpty());
    EXPECT_EQ(savedFindCatchUpNote(0, 12),
              QStringLiteral("Checking for new pictures and adding them to the database."));
    EXPECT_EQ(savedFindCatchUpNote(2, 12),
              QStringLiteral("Adding picture 2 of 12 to the database."));
    EXPECT_FALSE(savedFindCatchUpNote(2, 300).contains(QStringLiteral("More than 300")));
    EXPECT_EQ(savedFindCatchUpNote(0, 301),
              QStringLiteral("More than 300 new pictures. 301 to add to the database."));
    EXPECT_EQ(savedFindCatchUpNote(4, 840),
              QStringLiteral("More than 300 new pictures. Adding picture 4 of 840 to the database."));
    EXPECT_TRUE(savedFindCatchUpNote(840, 840).isEmpty());

    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString pictures = dir.filePath(QStringLiteral("logs/pictures"));
    ASSERT_TRUE(QDir().mkpath(pictures));
    const QString named = pictures + QStringLiteral("/named.jpg");
    const QString fresh = pictures + QStringLiteral("/fresh.jpg");
    QFile a(named);
    ASSERT_TRUE(a.open(QIODevice::WriteOnly));
    a.write("jpeg");
    a.close();
    QFile b(fresh);
    ASSERT_TRUE(b.open(QIODevice::WriteOnly));
    b.write("jpeg");
    b.close();
    PictureIndex index;
    index.setConfigFile(dir.filePath(QStringLiteral("KVision.conf")));
    ASSERT_TRUE(index.remember(QStringLiteral("file:named.jpg"), QVector<float>{0.1f, 0.2f}));
    const QStringList missing = index.undescribedPicturePaths();
    ASSERT_EQ(missing.size(), 1);
    EXPECT_EQ(QFileInfo(missing.at(0)).fileName(), QStringLiteral("fresh.jpg"));
}

TEST(PictureIndex, ThePictureServicePortIsRecognised)
{
    const QString line = QStringLiteral(
        "   0: 0100007F:0BBB 00000000:0000 0A 00000000:00000000 00:00000000 00000000     0        0 12345 1 0000000000000000 100 0 0 10 0\n");
    EXPECT_EQ(pictureServiceInode(line), QStringLiteral("12345"));
    EXPECT_TRUE(pictureServiceInode(QStringLiteral(
        "   0: 0100007F:0050 00000000:0000 0A 00000000:00000000 00:00000000 00000000 0 0 99 1")).isEmpty());
    EXPECT_TRUE(pictureServiceInode(QStringLiteral(
        "   1: 0100007F:0BBB 00000000:0000 01 00000000:00000000 00:00000000 00000000 0 0 99 1")).isEmpty());
}

TEST(PictureIndex, ClosingTheSearchKeepsTheSavedDescriptions)
{
    if (!QCoreApplication::instance()) {
        static int argc = 1;
        static char arg0[] = "kvision_tests";
        static char *argv[] = {arg0, nullptr};
        new QCoreApplication(argc, argv);
    }
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    PictureIndex index;
    index.setConfigFile(dir.filePath(QStringLiteral("KVision.conf")));
    ASSERT_TRUE(index.remember(QStringLiteral("file:gate.jpg"), QVector<float>{0.5f, 0.5f}));
    ASSERT_TRUE(index.save());
    ClipRank rank;
    rank.setPictureIndex(&index);
    ASSERT_TRUE(rank.rememberPicture(QStringLiteral("/tmp/smart.jpg"), QVector<float>{1.f, 0.f}));
    rank.discard();
    QVector<float> saved;
    EXPECT_FALSE(rank.pictureVector(QStringLiteral("/tmp/smart.jpg"), &saved));
    ASSERT_TRUE(index.vectorFor(QStringLiteral("file:gate.jpg"), &saved));
    EXPECT_FLOAT_EQ(saved.at(0), 0.5f);
    QHash<QString, QVector<float>> rows;
    ASSERT_TRUE(pictureIndexRead(dir.filePath(QStringLiteral("logs/picture-index.dat")), &rows));
    EXPECT_TRUE(rows.contains(QStringLiteral("file:gate.jpg")));
}

TEST(PictureIndex, ABuildPercentageStaysOnOneLine)
{
    QStringList lines;
    QString pending;
    bool carriage = false;
    foldAppOutput(&lines, &pending, &carriage,
                  QStringLiteral("Building.\n"
                                 "[  1%] Compiling a.cpp\n"
                                 "[  2%] Compiling b.cpp\n"
                                 "[100%] Built target kvision\n"
                                 "Done.\n"));
    EXPECT_EQ(appOutputText(lines, pending),
              QStringLiteral("Building.\n[100%] Built target kvision\nDone."));

    lines.clear();
    pending.clear();
    carriage = false;
    foldAppOutput(&lines, &pending, &carriage,
                  QStringLiteral("[ 10%] Compiling a.cpp\nwarning: x\n[ 11%] Compiling b.cpp\n"));
    EXPECT_EQ(appOutputText(lines, pending),
              QStringLiteral("[ 10%] Compiling a.cpp\nwarning: x\n[ 11%] Compiling b.cpp"));

    lines.clear();
    pending.clear();
    carriage = false;
    foldAppOutput(&lines, &pending, &carriage, QStringLiteral("Receiving objects:  10%"));
    EXPECT_EQ(appOutputText(lines, pending), QStringLiteral("Receiving objects:  10%"));
    foldAppOutput(&lines, &pending, &carriage, QStringLiteral("\rReceiving objects:  40%\n"));
    EXPECT_TRUE(pending.isEmpty());
    EXPECT_EQ(appOutputText(lines, pending), QStringLiteral("Receiving objects:  40%"));

    lines.clear();
    pending.clear();
    carriage = false;
    foldAppOutput(&lines, &pending, &carriage,
                  QStringLiteral("[1/3] Compiling a.cpp\n[2/3] Compiling b.cpp\n[3/3] Linking kvision\n"));
    EXPECT_EQ(appOutputText(lines, pending), QStringLiteral("[3/3] Linking kvision"));

    lines.clear();
    pending.clear();
    carriage = false;
    foldAppOutput(&lines, &pending, &carriage, QStringLiteral("Note.\r\nNext.\n"));
    EXPECT_EQ(appOutputText(lines, pending), QStringLiteral("Note.\nNext."));
}

TEST(PtzSnapshot, SnapshotDoesNotWaitForAStoredPicture)
{
    EXPECT_FALSE(kvisionSnapshotWaits(0, kMaxPictureDownloads, false));
    EXPECT_FALSE(kvisionSnapshotWaits(1, kMaxPictureDownloads, false));
    EXPECT_TRUE(kvisionSnapshotWaits(kMaxPictureDownloads, kMaxPictureDownloads, false));
    EXPECT_FALSE(kvisionSnapshotWaits(kMaxPictureDownloads, kMaxPictureDownloads, true));
}

TEST(PhoneLayouts, OnlyThePhoneGroupIsOffered)
{
    PhoneLayoutRow yard;
    yard.uid = QStringLiteral("yardlayout01");
    yard.name = QStringLiteral("Yard");
    yard.group = QStringLiteral("  Phone / Tablet  ");
    yard.columns = 2;
    yard.rows = 2;
    yard.onScreen = true;

    PhoneLayoutRow other = yard;
    other.uid = QStringLiteral("otherlayout1");
    other.name = QStringLiteral("All cameras");
    other.group = QStringLiteral("Night");
    other.onScreen = false;

    PhoneLayoutRow bar = yard;
    bar.uid = QStringLiteral("toolbarlayout");
    bar.name = QStringLiteral("On the bar");
    bar.group = QString();
    bar.onScreen = false;

    PhoneLayoutRow tight = yard;
    tight.uid = QStringLiteral("tightlayout1");
    tight.group = QStringLiteral("Phone/Tablet");

    PhoneLayoutRow hidden = yard;
    hidden.uid = QStringLiteral("hiddenlayout");
    hidden.visible = false;

    PhoneLayoutRow scratch = yard;
    scratch.uid = QStringLiteral("scratchlayout");
    scratch.scratch = true;

    EXPECT_TRUE(phoneLayoutOffered(yard));
    EXPECT_FALSE(phoneLayoutOffered(other));
    EXPECT_FALSE(phoneLayoutOffered(bar));
    EXPECT_FALSE(phoneLayoutOffered(tight));
    EXPECT_FALSE(phoneLayoutOffered(hidden));
    EXPECT_FALSE(phoneLayoutOffered(scratch));
    EXPECT_EQ(phoneLayoutGroupName(), QStringLiteral("Phone / Tablet"));
}

TEST(PhoneLayouts, TheListLeavesOutCameraAddresses)
{
    const QString secret = QStringLiteral("rtsp://user:cam-secret@192.0.2.10/stream");
    QVariantMap map;
    map.insert(QStringLiteral("uid"), QStringLiteral("yardlayout01"));
    map.insert(QStringLiteral("name"), QStringLiteral("Yard"));
    map.insert(QStringLiteral("group"), QStringLiteral("Phone / Tablet"));
    map.insert(QStringLiteral("columns"), 2);
    map.insert(QStringLiteral("rows"), 2);
    map.insert(QStringLiteral("visible"), true);
    map.insert(QStringLiteral("url"), secret);
    map.insert(QStringLiteral("onScreen"), false);

    const PhoneLayoutRow row = phoneLayoutRowFromMap(map, QStringLiteral("yardlayout01"));
    EXPECT_TRUE(row.onScreen);
    const QVector<PhoneLayoutRow> rows{row};
    const QByteArray json = phoneLayoutJson(rows);
    EXPECT_FALSE(json.contains("url"));
    EXPECT_FALSE(json.contains("cam-secret"));
    EXPECT_FALSE(json.contains("rtsp"));
    EXPECT_TRUE(json.contains("\"name\":\"Yard\""));
    EXPECT_TRUE(json.contains("\"onScreen\":true"));

    const QString page = phonePage(rows);
    EXPECT_TRUE(page.contains(QStringLiteral("Yard")));
    EXPECT_TRUE(page.contains(QStringLiteral("play('yardlayout01')")));
    EXPECT_FALSE(page.contains(QStringLiteral("cam-secret")));
    EXPECT_FALSE(page.contains(QStringLiteral("rtsp")));

    const PhoneHttpReply listed = phoneHttpReply(QStringLiteral("GET"),
                                                  QStringLiteral("/layouts?password=cam-secret"),
                                                  true, rows);
    EXPECT_EQ(listed.status, 200);
    EXPECT_FALSE(listed.body.contains("cam-secret"));
    EXPECT_FALSE(phoneHttpMessage(listed).contains("cam-secret"));
}

TEST(PhoneLayouts, APhoneCanPlayALayoutThatIsNotOnTheScreen)
{
    PhoneLayoutRow row;
    row.uid = QStringLiteral("yardlayout01");
    row.name = QStringLiteral("Yard");
    row.group = phoneLayoutGroupName();
    row.columns = 3;
    row.rows = 3;
    row.onScreen = false;
    PhoneLayoutRow gate = row;
    gate.uid = QStringLiteral("gatelayout01");
    gate.name = QStringLiteral("Gate");
    gate.onScreen = true;
    const QVector<PhoneLayoutRow> rows{row, gate};

    const PhoneHttpReply waiting = phoneHttpReply(QStringLiteral("GET"),
                                                   QStringLiteral("/watch/yardlayout01"),
                                                   true, rows);
    EXPECT_EQ(waiting.status, 200);
    EXPECT_TRUE(waiting.stream);
    EXPECT_EQ(waiting.streamUid, QStringLiteral("yardlayout01"));

    const QString page = phonePage(rows);
    EXPECT_TRUE(page.contains(QStringLiteral("play('yardlayout01')")));
    EXPECT_TRUE(page.contains(QStringLiteral("play('gatelayout01')")));
    EXPECT_TRUE(page.contains(QStringLiteral("Not on the screen")));
    EXPECT_TRUE(page.contains(QStringLiteral("On the screen")));
    EXPECT_TRUE(page.contains(QStringLiteral("controls autoplay muted playsinline")));
    EXPECT_TRUE(page.contains(QStringLiteral("width:100%;background:#000;")));
    EXPECT_TRUE(page.contains(QStringLiteral("phonePinch")));
    EXPECT_FALSE(page.contains(QStringLiteral("touch-action:none")));
    EXPECT_FALSE(page.contains(QStringLiteral("already watching")));

    const PhoneHttpReply open = phoneHttpReply(QStringLiteral("GET"),
                                                QStringLiteral("/watch/yardlayout01?x=cam-secret"),
                                                true, rows);
    EXPECT_TRUE(open.stream);
    EXPECT_EQ(open.streamUid, QStringLiteral("yardlayout01"));
    EXPECT_FALSE(phoneHttpMessage(open).contains("cam-secret"));

    const PhoneHttpReply again = phoneHttpReply(QStringLiteral("GET"),
                                                 QStringLiteral("/watch/gatelayout01"),
                                                 true, rows);
    EXPECT_TRUE(again.stream);
    EXPECT_EQ(again.streamUid, QStringLiteral("gatelayout01"));
}

TEST(PhoneLayouts, APublicAddressIsRefused)
{
    EXPECT_TRUE(phonePeerIsLan(QHostAddress(QStringLiteral("192.168.20.40"))));
    EXPECT_TRUE(phonePeerIsLan(QHostAddress(QStringLiteral("10.1.2.3"))));
    EXPECT_TRUE(phonePeerIsLan(QHostAddress(QStringLiteral("172.16.5.5"))));
    EXPECT_TRUE(phonePeerIsLan(QHostAddress(QStringLiteral("127.0.0.1"))));
    EXPECT_FALSE(phonePeerIsLan(QHostAddress(QStringLiteral("172.15.5.5"))));
    EXPECT_FALSE(phonePeerIsLan(QHostAddress(QStringLiteral("172.32.0.1"))));
    EXPECT_FALSE(phonePeerIsLan(QHostAddress(QStringLiteral("8.8.8.8"))));
    EXPECT_FALSE(phonePeerIsLan(QHostAddress(QStringLiteral("192.0.2.10"))));

    PhoneLayoutRow row;
    row.uid = QStringLiteral("yardlayout01");
    row.name = QStringLiteral("Yard");
    row.group = phoneLayoutGroupName();
    row.onScreen = true;
    const PhoneHttpReply refused = phoneHttpReply(QStringLiteral("GET"), QStringLiteral("/layouts"),
                                                   false, QVector<PhoneLayoutRow>{row});
    EXPECT_EQ(refused.status, 403);
    EXPECT_TRUE(refused.body.isEmpty());
}

TEST(PhoneLayouts, TheIntelNodeIsNotTheDisplayCard)
{
    const QVector<PhoneDriCard> cards{
        {QStringLiteral("/dev/dri/renderD129"), QStringLiteral("0x1002\n")},
        {QStringLiteral("/dev/dri/card0"), QStringLiteral("0x8086\n")},
        {QStringLiteral("/dev/dri/renderD128"), QStringLiteral("0x8086\n")}
    };
    EXPECT_EQ(phoneIntelRenderNode(cards), QStringLiteral("/dev/dri/renderD128"));
    EXPECT_TRUE(phoneIntelRenderNode(QVector<PhoneDriCard>{
                    {QStringLiteral("/dev/dri/renderD129"), QStringLiteral("0x1002")}}).isEmpty());
}

TEST(PhoneLayouts, IntelEncodeWritesAMovieHeaderWhenTheChipIsThere)
{
    if (!QCoreApplication::instance()) {
        static int argc = 1;
        static char arg0[] = "kvision_tests";
        static char *argv[] = {arg0, nullptr};
        new QCoreApplication(argc, argv);
    }
    const QString node = phoneIntelRenderNodeOnThisMachine();
    const int probe = phoneEncodeProbe();
    if (node.isEmpty())
        EXPECT_EQ(probe, 0);
    else
        EXPECT_EQ(probe, 1);
}

TEST(DetectionZones, EnabledOrDrawnZonesAreNamed)
{
    const QByteArray intrusion =
        "<FieldDetection><enabled>true</enabled>"
        "<FieldDetectionRegion><id>3</id><enabled>false</enabled>"
        "<RegionCoordinatesList>"
        "<RegionCoordinates><positionX>10</positionX><positionY>20</positionY></RegionCoordinates>"
        "</RegionCoordinatesList></FieldDetectionRegion>"
        "<FieldDetectionRegion><id>1</id><enabled>true</enabled>"
        "<RegionCoordinatesList>"
        "<RegionCoordinates><positionX>0</positionX><positionY>0</positionY></RegionCoordinates>"
        "</RegionCoordinatesList></FieldDetectionRegion>"
        "<FieldDetectionRegion><id>2</id><enabled>false</enabled>"
        "<RegionCoordinatesList>"
        "<RegionCoordinates><positionX>0</positionX><positionY>0</positionY></RegionCoordinates>"
        "</RegionCoordinatesList></FieldDetectionRegion>"
        "</FieldDetection>";
    EXPECT_EQ(detectionZoneText(intrusion), QStringLiteral("zones: 1, 3"));

    const QByteArray line =
        "<LineDetection><enabled>true</enabled>"
        "<LineItem><id>4</id><enabled>true</enabled>"
        "<CoordinatesList>"
        "<Coordinates><positionX>0</positionX><positionY>0</positionY></Coordinates>"
        "</CoordinatesList></LineItem>"
        "<LineItem><id>2</id><enabled>false</enabled>"
        "<CoordinatesList>"
        "<Coordinates><positionX>5</positionX><positionY>0</positionY></Coordinates>"
        "</CoordinatesList></LineItem>"
        "</LineDetection>";
    EXPECT_EQ(detectionZoneText(line), QStringLiteral("zones: 2, 4"));

    const QByteArray entrance =
        "<RegionEntrance><enabled>true</enabled>"
        "<RegionEntranceRegion><id>1</id><enabled>false</enabled>"
        "<RegionCoordinatesList>"
        "<RegionCoordinates><positionX>0</positionX><positionY>0</positionY></RegionCoordinates>"
        "</RegionCoordinatesList></RegionEntranceRegion>"
        "</RegionEntrance>";
    EXPECT_EQ(detectionZoneText(entrance), QStringLiteral("zones: none"));

    const QByteArray motionGrid =
        "<MotionDetection><enabled>true</enabled><gridMap>0000f000</gridMap></MotionDetection>";
    EXPECT_EQ(detectionZoneText(motionGrid), QStringLiteral("zones: drawn"));
    const QByteArray motionEmpty =
        "<MotionDetection><enabled>false</enabled><gridMap>0000</gridMap></MotionDetection>";
    EXPECT_EQ(detectionZoneText(motionEmpty), QStringLiteral("zones: none"));

    const QByteArray motionRegions =
        "<MotionDetection><enabled>true</enabled>"
        "<MotionDetectionRegion><id>2</id><enabled>true</enabled><gridMap>0000</gridMap></MotionDetectionRegion>"
        "<MotionDetectionRegion><id>1</id><enabled>false</enabled><gridMap>0000</gridMap></MotionDetectionRegion>"
        "</MotionDetection>";
    EXPECT_EQ(detectionZoneText(motionRegions), QStringLiteral("zones: 2"));
    const QList<int> intrusionIds = detectionZoneIds(intrusion);
    ASSERT_EQ(intrusionIds.size(), 2);
    EXPECT_EQ(intrusionIds.at(0), 1);
    EXPECT_EQ(intrusionIds.at(1), 3);
}

TEST(RuleZoneTarget, FollowsThePlaceTheEventsComeFrom)
{
    const QString recorders = QStringLiteral(
        "[{\"ip\":\"192.0.0.50\",\"httpPort\":80,\"cameras\":[{\"channelId\":1}]},"
        "{\"ip\":\"192.0.0.115\",\"cameras\":[{\"channelId\":1},{\"channelId\":2}]},"
        "{\"ip\":\"192.0.0.99:80\",\"httpPort\":81,\"cameras\":["
        "{\"channelId\":12},{\"channelId\":14},{\"channelId\":15}]}]");
    const RuleZoneTarget own = ruleZoneTarget(recorders, QStringLiteral("192.0.0.50#1"),
                                              QStringLiteral("recorder"), QStringLiteral("{}"));
    EXPECT_EQ(own.place, QStringLiteral("camera"));
    EXPECT_EQ(own.ip, QStringLiteral("192.0.0.50"));
    EXPECT_EQ(own.channel, 1);
    EXPECT_FALSE(own.needsProxy);

    const RuleZoneTarget lens = ruleZoneTarget(recorders, QStringLiteral("192.0.0.115#2"),
                                               QStringLiteral("camera"), QString());
    EXPECT_EQ(lens.place, QStringLiteral("camera"));
    EXPECT_EQ(lens.channel, 2);
    EXPECT_FALSE(lens.needsProxy);

    const RuleZoneTarget nvr = ruleZoneTarget(recorders, QStringLiteral("192.0.0.99#14"),
                                              QStringLiteral("recorder"), QString());
    EXPECT_EQ(nvr.place, QStringLiteral("recorder"));
    EXPECT_EQ(nvr.ip, QStringLiteral("192.0.0.99"));
    EXPECT_EQ(nvr.port, 81);
    EXPECT_EQ(nvr.channel, 14);
    EXPECT_FALSE(nvr.needsProxy);

    const RuleZoneTarget behind = ruleZoneTarget(recorders, QStringLiteral("192.0.0.99#14"),
                                                 QStringLiteral("camera"), QString());
    EXPECT_TRUE(behind.needsProxy);
    EXPECT_EQ(behind.recorderChannel, 14);
    EXPECT_TRUE(behind.place.isEmpty());

    const RuleZoneTarget mixed = ruleZoneTarget(
        recorders, QStringLiteral("192.0.0.99#12"), QStringLiteral("camera"),
        QStringLiteral("{\"192.0.0.99#12\":\"recorder\"}"));
    EXPECT_EQ(mixed.place, QStringLiteral("recorder"));
    EXPECT_EQ(mixed.channel, 12);

    const RuleZoneTarget other = ruleZoneTarget(
        recorders, QStringLiteral("192.0.0.99#15"), QStringLiteral("camera"),
        QStringLiteral("{\"192.0.0.99#12\":\"recorder\"}"));
    EXPECT_TRUE(other.needsProxy);

    const RuleZoneTarget found = ruleZoneTargetFromProxy(behind, QStringLiteral("192.0.0.150"), 2);
    EXPECT_EQ(found.place, QStringLiteral("camera"));
    EXPECT_EQ(found.ip, QStringLiteral("192.0.0.150"));
    EXPECT_EQ(found.port, 80);
    EXPECT_EQ(found.channel, 2);
    EXPECT_FALSE(found.needsProxy);

    const RuleZoneTarget missing = ruleZoneTargetFromProxy(behind, QString(), 0);
    EXPECT_TRUE(missing.place.isEmpty());
    EXPECT_FALSE(missing.needsProxy);

    EXPECT_TRUE(ruleZoneTarget(recorders, QStringLiteral("10.0.0.9#1"), QStringLiteral("camera"), QString()).place.isEmpty());
}
