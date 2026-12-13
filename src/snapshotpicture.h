#ifndef SNAPSHOTPICTURE_H
#define SNAPSHOTPICTURE_H

#include <QByteArray>
#include <QFile>
#include <QRegularExpression>
#include <QString>

// The camera's main stream is the id ending in 01. Channel 1 is 101, channel 17 is 1701.
// A known stream id is used as given.
inline int mainStreamPictureChannel(int channel, int streamId)
{
    if (streamId > 0)
        return streamId;
    if (channel < 1)
        channel = 1;
    return channel * 100 + 1;
}

// One recorder channel's camera, taken from the recorder's camera list.
// The list is known when the document has a camera entry. A channel that is
// not in that list leaves the camera address empty.
inline bool snapshotProxyCamera(const QString &xml, int channel, QString *cameraIp, int *cameraChannel)
{
    if (cameraIp)
        cameraIp->clear();
    if (cameraChannel)
        *cameraChannel = 1;
    if (!xml.contains(QStringLiteral("InputProxyChannel")))
        return false;
    const QRegularExpression blockRx(QStringLiteral("<InputProxyChannel[^>]*>([\\s\\S]*?)</InputProxyChannel>"));
    const QRegularExpression idRx(QStringLiteral("<id>(\\d+)</id>"));
    const QRegularExpression ipRx(QStringLiteral("<ipAddress>([^<]+)</ipAddress>"));
    const QRegularExpression srcRx(QStringLiteral("<srcInputPort>(\\d+)</srcInputPort>"));
    auto it = blockRx.globalMatch(xml);
    while (it.hasNext()) {
        const QString block = it.next().captured(1);
        if (idRx.match(block).captured(1).toInt() != channel)
            continue;
        if (cameraIp)
            *cameraIp = ipRx.match(block).captured(1).trimmed();
        const int source = srcRx.match(block).captured(1).toInt();
        if (cameraChannel && source > 0)
            *cameraChannel = source;
        break;
    }
    return true;
}

// Who the toolbar snapshot asks. A recorder channel asks the camera behind it.
// The recorder's own capture is not used for that channel. A device with no
// camera list is the camera, so it is asked itself.
struct SnapshotAsk {
    QString host;
    int httpPort = 80;
    int streamId = 0;
};

inline SnapshotAsk snapshotPictureAsk(const QString &askedHost, int askedPort,
                                      bool cameraListKnown, const QString &cameraIp, int cameraChannel,
                                      int channel, int streamId)
{
    SnapshotAsk ask;
    if (cameraListKnown) {
        const QString camera = cameraIp.trimmed();
        if (camera.isEmpty())
            return ask;
        ask.host = camera;
        ask.httpPort = 80;
        const int source = cameraChannel > 0 ? cameraChannel : 1;
        ask.streamId = source * 100 + 1;
        return ask;
    }
    ask.host = askedHost.trimmed();
    ask.httpPort = askedPort > 0 ? askedPort : 80;
    ask.streamId = mainStreamPictureChannel(channel, streamId);
    return ask;
}

inline QString mainStreamPicturePath(int channel, int streamId)
{
    return QStringLiteral("/ISAPI/Streaming/channels/%1/picture").arg(mainStreamPictureChannel(channel, streamId));
}

// A camera JPEG starts with FF D8 FF and is larger than an error page.
inline bool snapshotPictureIsJpeg(const QByteArray &body)
{
    return body.size() >= 1000 && body.size() >= 3 && body.left(3) == QByteArray("\xff\xd8\xff", 3);
}

// Writes the JPEG only when it is a real picture. A refusal page is not saved.
inline bool writeSnapshotJpeg(const QString &path, const QByteArray &jpeg)
{
    if (path.isEmpty() || !snapshotPictureIsJpeg(jpeg))
        return false;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    const qint64 wrote = file.write(jpeg);
    file.close();
    if (wrote != jpeg.size()) {
        file.remove();
        return false;
    }
    return true;
}

#endif
