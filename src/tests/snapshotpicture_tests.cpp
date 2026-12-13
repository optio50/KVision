#include "snapshotpicture.h"

#include <QDir>
#include <QFile>

#include <gtest/gtest.h>

TEST(SnapshotPicture, MainStreamIsChannelTimesOneHundredPlusOne)
{
    EXPECT_EQ(101, mainStreamPictureChannel(1, 0));
    EXPECT_EQ(1701, mainStreamPictureChannel(17, 0));
    EXPECT_EQ(101, mainStreamPictureChannel(0, 0));
    EXPECT_EQ(101, mainStreamPictureChannel(1, 101));
    EXPECT_EQ(QStringLiteral("/ISAPI/Streaming/channels/101/picture"), mainStreamPicturePath(1, 0));
    EXPECT_EQ(QStringLiteral("/ISAPI/Streaming/channels/1701/picture"), mainStreamPicturePath(17, 0));
}

TEST(SnapshotPicture, RecorderChannelAsksTheCamera)
{
    const QString xml = QStringLiteral(
        "<InputProxyChannelList>"
        "<InputProxyChannel><id>2</id><ipAddress>10.0.0.2</ipAddress><srcInputPort>1</srcInputPort></InputProxyChannel>"
        "<InputProxyChannel><id>12</id><sourceInputPortDescriptor><ipAddress>10.0.0.8</ipAddress>"
        "<srcInputPort>1</srcInputPort><managePortNo>8000</managePortNo></sourceInputPortDescriptor></InputProxyChannel>"
        "</InputProxyChannelList>");
    QString cameraIp;
    int cameraChannel = 0;
    EXPECT_TRUE(snapshotProxyCamera(xml, 12, &cameraIp, &cameraChannel));
    EXPECT_EQ(QStringLiteral("10.0.0.8"), cameraIp);
    EXPECT_EQ(1, cameraChannel);

    const SnapshotAsk ask = snapshotPictureAsk(QStringLiteral("10.0.0.1"), 80, true, cameraIp, cameraChannel, 12, 1201);
    EXPECT_EQ(QStringLiteral("10.0.0.8"), ask.host);
    EXPECT_EQ(80, ask.httpPort);
    EXPECT_EQ(101, ask.streamId);
    EXPECT_EQ(QStringLiteral("/ISAPI/Streaming/channels/101/picture"), mainStreamPicturePath(1, ask.streamId));

    QString otherIp;
    EXPECT_TRUE(snapshotProxyCamera(xml, 2, &otherIp, &cameraChannel));
    const SnapshotAsk other = snapshotPictureAsk(QStringLiteral("10.0.0.1"), 80, true, otherIp, cameraChannel, 2, 201);
    EXPECT_EQ(QStringLiteral("10.0.0.2"), other.host);
    EXPECT_EQ(101, other.streamId);
}

TEST(SnapshotPicture, RecorderChannelWithNoCameraIsNotAsked)
{
    const QString xml = QStringLiteral(
        "<InputProxyChannel><id>2</id><ipAddress>10.0.0.2</ipAddress><srcInputPort>1</srcInputPort></InputProxyChannel>");
    QString cameraIp;
    int cameraChannel = 0;
    EXPECT_TRUE(snapshotProxyCamera(xml, 12, &cameraIp, &cameraChannel));
    EXPECT_TRUE(cameraIp.isEmpty());
    const SnapshotAsk ask = snapshotPictureAsk(QStringLiteral("10.0.0.1"), 80, true, cameraIp, cameraChannel, 12, 1201);
    EXPECT_TRUE(ask.host.isEmpty());
    EXPECT_EQ(0, ask.streamId);
}

TEST(SnapshotPicture, DeviceWithoutACameraListIsAskedItself)
{
    QString cameraIp = QStringLiteral("leftover");
    int cameraChannel = 4;
    EXPECT_FALSE(snapshotProxyCamera(QStringLiteral("<ResponseStatus><statusCode>4</statusCode></ResponseStatus>"),
                                     1, &cameraIp, &cameraChannel));
    EXPECT_TRUE(cameraIp.isEmpty());
    const SnapshotAsk ask = snapshotPictureAsk(QStringLiteral("10.0.0.51"), 80, false, cameraIp, cameraChannel, 1, 101);
    EXPECT_EQ(QStringLiteral("10.0.0.51"), ask.host);
    EXPECT_EQ(101, ask.streamId);
    const SnapshotAsk numbered = snapshotPictureAsk(QStringLiteral("10.0.0.51"), 80, false, QString(), 1, 17, 0);
    EXPECT_EQ(1701, numbered.streamId);
}

TEST(SnapshotPicture, OnlyARealJpegIsWritten)
{
    const QString path = QDir::tempPath() + QStringLiteral("/kvision-snapshot-picture-test.jpg");
    QFile::remove(path);

    QByteArray jpeg(1000, '\0');
    jpeg[0] = '\xff';
    jpeg[1] = '\xd8';
    jpeg[2] = '\xff';
    EXPECT_TRUE(snapshotPictureIsJpeg(jpeg));
    EXPECT_TRUE(writeSnapshotJpeg(path, jpeg));
    QFile written(path);
    ASSERT_TRUE(written.open(QIODevice::ReadOnly));
    EXPECT_EQ(jpeg, written.readAll());
    written.close();
    QFile::remove(path);

    QByteArray shortJpeg(100, '\0');
    shortJpeg[0] = '\xff';
    shortJpeg[1] = '\xd8';
    shortJpeg[2] = '\xff';
    EXPECT_FALSE(snapshotPictureIsJpeg(shortJpeg));
    EXPECT_FALSE(writeSnapshotJpeg(path, shortJpeg));
    EXPECT_FALSE(QFile::exists(path));

    const QByteArray page = QByteArray("<html>refused</html>");
    EXPECT_FALSE(snapshotPictureIsJpeg(page));
    EXPECT_FALSE(writeSnapshotJpeg(path, page));
    EXPECT_FALSE(QFile::exists(path));
}
