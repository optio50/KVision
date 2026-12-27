#include "pictureindex.h"

#include "cliprank.h"
#include "otherscore.h"
#include "yololivelist.h"
#include "eventlog.h"
#include "pictureenhance.h"
#include "picturepath.h"
#include "picturerules.h"
#include "smartsearch.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDataStream>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QImage>
#include <QJsonArray>
#include <QLocale>
#include <QLockFile>
#include <QMutex>
#include <QMutexLocker>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <functional>
#include <memory>
#include <utility>

namespace {

const qint64 kNvrKeepMs = 8LL * 24 * 60 * 60 * 1000;

void pictureStatus(const QString &line)
{
    fprintf(stderr, "[Picture index] %s\n", line.toLocal8Bit().constData());
    fflush(stderr);
}

void toolsStatus(const QString &line)
{
    fprintf(stderr, "[Picture tools] %s\n", line.toLocal8Bit().constData());
    fflush(stderr);
}

QString stripTerminalAnsi(const QString &in)
{
    QString out;
    out.reserve(in.size());
    for (int i = 0; i < in.size(); ++i) {
        if (in.at(i) == QChar(0x1b) && i + 1 < in.size() && in.at(i + 1) == QLatin1Char('[')) {
            i += 2;
            while (i < in.size()) {
                const QChar c = in.at(i);
                const bool letter = (c >= QLatin1Char('A') && c <= QLatin1Char('Z'))
                        || (c >= QLatin1Char('a') && c <= QLatin1Char('z'));
                if (letter)
                    break;
                ++i;
            }
            continue;
        }
        out.append(in.at(i));
    }
    return out;
}

QByteArray cropJpeg(const QByteArray &jpeg, const PictureBox &box)
{
    QImage img;
    if (!img.loadFromData(jpeg) || img.isNull())
        return QByteArray();
    const QRect fitted = smartFittedTarget(img.size(), box.x, box.y, box.w, box.h);
    if (!fitted.isValid())
        return QByteArray();
    QByteArray out;
    QBuffer buf(&out);
    if (!buf.open(QIODevice::WriteOnly))
        return QByteArray();
    if (!img.copy(fitted).save(&buf, "JPEG", 85))
        return QByteArray();
    return out;
}

QByteArray predictEntries(const QString &model)
{
    return QByteArrayLiteral("{\"clip\":{\"visual\":{\"modelName\":\"")
           + model.toUtf8() + QByteArrayLiteral("\"}}}");
}

bool postOne(QNetworkAccessManager *net, const QByteArray &jpeg, const std::shared_ptr<std::atomic<bool>> &stop,
             const QString &model, QVector<float> *vector, const std::function<void()> &whileWaiting)
{
    auto *form = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    QHttpPart entryPart;
    entryPart.setHeader(QNetworkRequest::ContentDispositionHeader,
                        QVariant(QStringLiteral("form-data; name=\"entries\"")));
    entryPart.setBody(predictEntries(model));
    form->append(entryPart);
    QHttpPart imagePart;
    imagePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                        QVariant(QStringLiteral("form-data; name=\"image\"; filename=\"picture.jpg\"")));
    imagePart.setHeader(QNetworkRequest::ContentTypeHeader, QVariant(QStringLiteral("image/jpeg")));
    imagePart.setBody(jpeg);
    form->append(imagePart);

    QNetworkRequest request(QUrl(QStringLiteral("http://127.0.0.1:3003/predict")));
    request.setTransferTimeout(180000);
    QNetworkReply *reply = net->post(request, form);
    form->setParent(reply);
    QEventLoop loop;
    QTimer poll;
    poll.setInterval(400);
    QObject::connect(&poll, &QTimer::timeout, &loop, [&]() {
        if (stop->load() && reply)
            reply->abort();
        if (whileWaiting)
            whileWaiting();
    });
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    poll.start();
    loop.exec();
    poll.stop();
    const QByteArray body = reply->readAll();
    const bool httpOk = reply->error() == QNetworkReply::NoError;
    reply->deleteLater();
    if (stop->load())
        return false;
    bool parsed = false;
    const QVector<float> got = httpOk ? clipVectorFromPredict(body, &parsed) : QVector<float>();
    if (!parsed || got.isEmpty())
        return false;
    *vector = got;
    return true;
}

bool serviceAnswers(QNetworkAccessManager *net, const std::shared_ptr<std::atomic<bool>> &stop)
{
    QNetworkRequest request(QUrl(QStringLiteral("http://127.0.0.1:3003/ping")));
    request.setTransferTimeout(3000);
    QNetworkReply *reply = net->get(request);
    QEventLoop loop;
    QTimer poll;
    poll.setInterval(400);
    QObject::connect(&poll, &QTimer::timeout, &loop, [&]() {
        if (stop->load() && reply)
            reply->abort();
    });
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    poll.start();
    loop.exec();
    poll.stop();
    const QByteArray body = reply->readAll().trimmed();
    const bool ok = reply->error() == QNetworkReply::NoError && body == "pong";
    reply->deleteLater();
    return ok && !stop->load();
}

// [ 12%] from make, or [12/400] from ninja. Other bracket lines are notes.
bool appLineIsProgress(const QString &line)
{
    if (!line.startsWith(QLatin1Char('[')))
        return false;
    int i = 1;
    while (i < line.size() && line.at(i) == QLatin1Char(' '))
        ++i;
    if (i >= line.size() || !line.at(i).isDigit())
        return false;
    while (i < line.size() && line.at(i).isDigit())
        ++i;
    if (i < line.size() && line.at(i) == QLatin1Char('%'))
        return i + 1 < line.size() && line.at(i + 1) == QLatin1Char(']');
    if (i >= line.size() || line.at(i) != QLatin1Char('/'))
        return false;
    ++i;
    if (i >= line.size() || !line.at(i).isDigit())
        return false;
    while (i < line.size() && line.at(i).isDigit())
        ++i;
    return i < line.size() && line.at(i) == QLatin1Char(']');
}

bool appLineStartsProgress(const QString &line)
{
    if (!line.startsWith(QLatin1Char('[')))
        return false;
    int i = 1;
    while (i < line.size() && line.at(i) == QLatin1Char(' '))
        ++i;
    return i < line.size() && line.at(i).isDigit();
}

void keepAppLine(QStringList *lines, const QString &raw)
{
    const QString line = stripTerminalAnsi(raw).trimmed();
    if (line.isEmpty() || !lines)
        return;
    if (!lines->isEmpty() && appLineIsProgress(line) && appLineIsProgress(lines->last()))
        lines->last() = line;
    else
        lines->append(line);
}

} // namespace

void foldAppOutput(QStringList *lines, QString *pending, bool *carriage, const QString &chunk)
{
    if (!lines || !pending || !carriage)
        return;
    for (int i = 0; i < chunk.size(); ++i) {
        const QChar c = chunk.at(i);
        if (c == QLatin1Char('\r')) {
            *carriage = true;
            continue;
        }
        if (c == QLatin1Char('\n')) {
            *carriage = false;
            keepAppLine(lines, *pending);
            pending->clear();
            continue;
        }
        if (*carriage) {
            pending->clear();
            *carriage = false;
        }
        pending->append(c);
    }
}

QString appOutputText(const QStringList &lines, const QString &pending)
{
    QStringList shown = lines;
    const QString open = stripTerminalAnsi(pending).trimmed();
    if (!open.isEmpty()) {
        if (!shown.isEmpty() && appLineStartsProgress(open) && appLineIsProgress(shown.last()))
            shown.last() = open;
        else
            shown.append(open);
    }
    return shown.join(QLatin1Char('\n'));
}

struct PictureStore {
    mutable QMutex mu;
    QHash<QString, QVector<float>> rows;
    int generation = 0;
    bool dirty = false;
    QString path;
};

QString pictureFileKey(const QString &fileName, bool crop)
{
    if (fileName.isEmpty() || fileName.contains(QLatin1Char('/')) || fileName.contains(QLatin1String("..")))
        return QString();
    return QStringLiteral("file:") + fileName + (crop ? QStringLiteral("#crop") : QString());
}

QString pictureNvrKey(const QString &ip, int channel, qint64 timeMs, const QString &kind, bool crop)
{
    if (ip.isEmpty() || timeMs <= 0 || kind.isEmpty())
        return QString();
    QString key = QStringLiteral("nvr:%1:%2:%3:%4").arg(ip).arg(channel).arg(timeMs).arg(kind);
    if (crop)
        key += QStringLiteral("#crop");
    return key;
}

int pictureIndexWaitMs(bool first)
{
    return first ? kPictureIndexFirstWaitMs : kPictureIndexGapMs;
}

bool pictureIndexPassMayStart(bool running, bool updating, bool searchBusy)
{
    return !running && !updating && !searchBusy;
}

QVector<PicturePassChoice> pictureIndexPassFiles(QVector<PicturePassChoice> files, int cap)
{
    QVector<PicturePassChoice> waiting;
    waiting.reserve(files.size());
    for (const PicturePassChoice &file : files) {
        if (file.needsWhole || file.needsCrop)
            waiting.append(file);
    }
    std::stable_sort(waiting.begin(), waiting.end(), [](const PicturePassChoice &a, const PicturePassChoice &b) {
        const bool aTimed = a.timeMs > 0;
        const bool bTimed = b.timeMs > 0;
        if (aTimed != bTimed)
            return aTimed;
        if (aTimed && a.timeMs != b.timeMs)
            return a.timeMs > b.timeMs;
        return false;
    });
    if (cap > 0 && waiting.size() > cap)
        waiting.resize(cap);
    return waiting;
}

QStringList pictureIndexDroppedKeys(const QStringList &keys, const QSet<QString> &fileNames, qint64 nowMs)
{
    QStringList drop;
    for (const QString &key : keys) {
        QString body = key;
        if (body.endsWith(QLatin1String("#crop")))
            body.chop(5);
        if (body.startsWith(QLatin1String("file:"))) {
            const QString name = body.mid(5);
            if (name.isEmpty() || !fileNames.contains(name))
                drop.append(key);
            continue;
        }
        if (!body.startsWith(QLatin1String("nvr:")))
            continue;
        const QStringList parts = body.split(QLatin1Char(':'));
        if (parts.size() < 4) {
            drop.append(key);
            continue;
        }
        bool ok = false;
        const qint64 when = parts.at(3).toLongLong(&ok);
        if (!ok || nowMs - when > kNvrKeepMs)
            drop.append(key);
    }
    return drop;
}

static bool pictureModelChar(ushort code, bool first)
{
    if (code >= 'A' && code <= 'Z')
        return true;
    if (code >= 'a' && code <= 'z')
        return true;
    if (code >= '0' && code <= '9')
        return true;
    if (first)
        return false;
    return code == '_' || code == '-';
}

static bool pictureModelNameOk(const QString &name)
{
    if (name.isEmpty() || name.size() > 128 || !pictureModelChar(name.at(0).unicode(), true))
        return false;
    for (int i = 1; i < name.size(); ++i) {
        if (!pictureModelChar(name.at(i).unicode(), false))
            return false;
    }
    return true;
}

// An index under logs/ belongs to the settings folder above it. A test file
// sitting next to picture-model uses that same folder.
static QString pictureConfigDirForIndex(const QString &indexPath)
{
    const QString folder = QFileInfo(indexPath).absolutePath();
    if (QFileInfo(folder).fileName() == QLatin1String("logs"))
        return QFileInfo(folder).absolutePath();
    return folder;
}

QString pictureIndexModelIn(const QString &configDir)
{
    QFile file(QDir(configDir).filePath(QStringLiteral("picture-model")));
    if (!file.open(QIODevice::ReadOnly))
        return pictureIndexModel();
    const QString name = QString::fromUtf8(file.readLine()).trimmed();
    if (!pictureModelNameOk(name))
        return pictureIndexModel();
    return name;
}

bool pictureIndexWrite(const QString &path, const QHash<QString, QVector<float>> &rows)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    QDataStream out(&file);
    out.setVersion(QDataStream::Qt_5_15);
    out << quint32(0x4b565049);
    out << qint32(2);
    out << pictureIndexModelIn(pictureConfigDirForIndex(path));
    out << quint32(rows.size());
    for (auto it = rows.constBegin(); it != rows.constEnd(); ++it) {
        out << it.key();
        out << quint32(it.value().size());
        for (float value : it.value())
            out << value;
    }
    if (out.status() != QDataStream::Ok)
        return false;
    return file.commit();
}

bool pictureIndexRead(const QString &path, QHash<QString, QVector<float>> *rows)
{
    rows->clear();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    QDataStream in(&file);
    in.setVersion(QDataStream::Qt_5_15);
    quint32 magic = 0;
    qint32 version = 0;
    QString model;
    quint32 count = 0;
    in >> magic >> version;
    if (in.status() != QDataStream::Ok || magic != quint32(0x4b565049) || version != 2)
        return false;
    in >> model >> count;
    if (in.status() != QDataStream::Ok || model != pictureIndexModelIn(pictureConfigDirForIndex(path)))
        return false;
    for (quint32 i = 0; i < count; ++i) {
        QString key;
        quint32 size = 0;
        in >> key >> size;
        QVector<float> vector;
        vector.reserve(int(size));
        for (quint32 n = 0; n < size; ++n) {
            float value = 0;
            in >> value;
            vector.append(value);
        }
        if (in.status() != QDataStream::Ok)
            return false;
        if (!key.isEmpty() && !vector.isEmpty())
            rows->insert(key, vector);
    }
    return true;
}

QHash<QString, PictureBox> pictureBoxesFromLog(const QString &logText, const QString &configDir)
{
    QHash<QString, PictureBox> out;
    const QRegularExpression boxRx(QStringLiteral("box ([0-9.]+)/([0-9.]+)/([0-9.]+)/([0-9.]+)"));
    const QStringList lines = logText.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        QStringList parts = raw.trimmed().split(QStringLiteral(", "));
        if (parts.isEmpty() || parts.first().isEmpty())
            continue;
        if (parts.last().startsWith(QStringLiteral("via ")))
            parts.removeLast();
        detectionLogTakeReclassified(&parts);
        QString where;
        while (!parts.isEmpty() && (parts.last().startsWith(QStringLiteral("box "))
                                    || parts.last().startsWith(QStringLiteral("zone "))
                                    || parts.last().startsWith(QStringLiteral("poly ")))) {
            if (parts.last().startsWith(QStringLiteral("box ")))
                where = parts.last();
            parts.removeLast();
        }
        if (!parts.isEmpty() && parts.last().startsWith(QStringLiteral("received ")))
            parts.removeLast();
        int channel = 0;
        if (!parts.isEmpty() && parts.last().startsWith(QStringLiteral("recorder "))) {
            const QStringList recorder = parts.takeLast().mid(9).split(QLatin1Char(' '));
            if (recorder.size() == 3 && recorder.at(1) == QLatin1String("ch"))
                channel = recorder.at(2).toInt();
        }
        if (parts.size() < 4)
            continue;
        const bool hasKind = parts.size() >= 5;
        const QString kind = hasKind ? parts.at(2) : QString();
        const QString address = parts.last();
        QDateTime when = QLocale::c().toDateTime(parts.at(0), QStringLiteral("dd MMM yyyy HH:mm:ss"));
        when.setTimeSpec(Qt::LocalTime);
        if (!when.isValid() || address.isEmpty())
            continue;
        const QRegularExpressionMatch box = boxRx.match(where);
        if (!box.hasMatch())
            continue;
        PictureBox parsed;
        parsed.x = box.captured(1).toDouble();
        parsed.y = box.captured(2).toDouble();
        parsed.w = box.captured(3).toDouble();
        parsed.h = box.captured(4).toDouble();
        if (!(parsed.w > 0.0 && parsed.h > 0.0))
            continue;
        const qint64 secs = when.toSecsSinceEpoch();
        const QStringList names = {
            QFileInfo(savedPicturePath(configDir, address, secs, 0, kind)).fileName(),
            QFileInfo(savedPicturePath(configDir, address, secs, channel, kind)).fileName()
        };
        for (const QString &name : names) {
            if (!name.isEmpty())
                out.insert(name, parsed);
        }
    }
    return out;
}

QString pictureServiceInode(const QString &line)
{
    const QStringList parts = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (parts.size() < 10)
        return QString();
    if (parts.at(1).compare(QLatin1String("0100007F:0BBB"), Qt::CaseInsensitive) != 0)
        return QString();
    if (parts.at(3).compare(QLatin1String("0A"), Qt::CaseInsensitive) != 0)
        return QString();
    return parts.at(9);
}

QString pictureIndexHeartbeat(qint64 elapsedMs, int at, int total)
{
    if (elapsedMs < 30000 || at < 1 || total < 1)
        return QString();
    return QStringLiteral("Still describing saved pictures. Looking at picture %1 of %2.").arg(at).arg(total);
}

QStringList indexedSavedPictureKeys(const QStringList &keys)
{
    QStringList out;
    for (const QString &key : keys) {
        if (!key.startsWith(QLatin1String("file:")) || key.endsWith(QLatin1String("#crop")))
            continue;
        const QString name = key.mid(5);
        if (name.isEmpty() || name.contains(QLatin1Char('/')) || name.contains(QLatin1String("..")))
            continue;
        out.append(key);
    }
    return out;
}

qint64 savedPictureFileMs(const QString &fileName)
{
    const QString stem = savedPictureStem(fileName);
    const int us = stem.lastIndexOf(QLatin1Char('_'));
    if (us < 0)
        return 0;
    bool ok = false;
    const qint64 secs = stem.mid(us + 1).toLongLong(&ok);
    if (!ok || secs <= 0)
        return 0;
    return secs * 1000;
}

QString savedPictureStem(const QString &fileName)
{
    static const QRegularExpression rx(QStringLiteral("^(.*)_(\\d{9,})(?:-[A-Za-z0-9]+)?(?:-\\d+)?\\.jpg$"),
                                       QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = rx.match(fileName);
    if (!match.hasMatch())
        return QString();
    return match.captured(1) + QLatin1Char('_') + match.captured(2);
}

struct DetectionLine {
    bool ok = false;
    QString eventName;
    QString cameraName;
    QString address;
    QString kind;
    qint64 timeMs = 0;
    qint64 secs = 0;
    QString recorderIp;
    int channel = 0;
    bool reclassified = false;
};

DetectionLine parseDetectionLine(const QString &raw)
{
    DetectionLine line;
    QStringList parts = raw.trimmed().split(QStringLiteral(", "));
    if (parts.isEmpty() || parts.first().isEmpty())
        return line;
    if (parts.last().startsWith(QStringLiteral("via ")))
        parts.removeLast();
    line.reclassified = detectionLogTakeReclassified(&parts);
    while (!parts.isEmpty() && (parts.last().startsWith(QStringLiteral("box "))
                                || parts.last().startsWith(QStringLiteral("zone "))
                                || parts.last().startsWith(QStringLiteral("poly "))))
        parts.removeLast();
    if (!parts.isEmpty() && parts.last().startsWith(QStringLiteral("received ")))
        parts.removeLast();
    if (!parts.isEmpty() && parts.last().startsWith(QStringLiteral("recorder "))) {
        const QStringList recorder = parts.takeLast().mid(9).split(QLatin1Char(' '));
        if (recorder.size() == 3 && recorder.at(1) == QLatin1String("ch")) {
            line.recorderIp = recorder.at(0);
            line.channel = recorder.at(2).toInt();
        }
    }
    if (parts.size() < 4)
        return line;
    const bool hasKind = parts.size() >= 5;
    line.eventName = hasKind ? parts.at(2) : QString();
    line.cameraName = hasKind ? parts.at(3) : parts.at(2);
    line.address = parts.last();
    const QString target = parts.at(1).toLower();
    if (target.startsWith(QLatin1String("human")))
        line.kind = QStringLiteral("human");
    else if (target.startsWith(QLatin1String("vehicle")))
        line.kind = QStringLiteral("vehicle");
    else if (target.startsWith(QLatin1String("face")))
        line.kind = QStringLiteral("face");
    else if (target.startsWith(QLatin1String("object")) || target.startsWith(QLatin1String("other"))
             || target.startsWith(QLatin1String("animal")))
        line.kind = QStringLiteral("other");
    QDateTime when = QLocale::c().toDateTime(parts.at(0), QStringLiteral("dd MMM yyyy HH:mm:ss"));
    when.setTimeSpec(Qt::LocalTime);
    if (!when.isValid() || line.address.isEmpty())
        return line;
    line.timeMs = when.toMSecsSinceEpoch();
    line.secs = when.toSecsSinceEpoch();
    line.ok = true;
    return line;
}

// The camera in the file name. Channel is 0 when the name has no _chN.
bool savedPicturePlace(const QString &fileName, QString *address, int *channel)
{
    if (!address || !channel)
        return false;
    address->clear();
    *channel = 0;
    const QString stem = savedPictureStem(fileName);
    const int us = stem.lastIndexOf(QLatin1Char('_'));
    if (us <= 0)
        return false;
    const QString head = stem.left(us);
    static const QRegularExpression chRx(QStringLiteral("^(.*)_ch(\\d+)$"));
    const QRegularExpressionMatch match = chRx.match(head);
    if (match.hasMatch()) {
        *address = match.captured(1);
        *channel = match.captured(2).toInt();
        return !address->isEmpty() && *channel > 0;
    }
    *address = head;
    return !address->isEmpty();
}

// address#channel to the recorder and the name on the newest line for that camera.
// The event on that line is not copied: it may be a different second from the picture.
QHash<QString, SavedPictureFacts> pictureCamerasFromLog(const QString &logText)
{
    QHash<QString, SavedPictureFacts> out;
    const QStringList lines = logText.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const DetectionLine line = parseDetectionLine(raw);
        if (!line.ok || line.address.isEmpty() || line.channel <= 0 || line.recorderIp.isEmpty())
            continue;
        SavedPictureFacts id;
        id.cameraName = line.cameraName;
        id.recorderIp = line.recorderIp;
        id.channel = line.channel;
        out.insert(line.address + QLatin1Char('#') + QString::number(line.channel), id);
    }
    return out;
}

QHash<QString, AskedPictureNote> askedPicturesByFile(const QString &configDir)
{
    QHash<QString, AskedPictureNote> out;
    QFile file(configDir + QStringLiteral("/logs/asked-pictures.log"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return out;
    while (!file.atEnd()) {
        AskedPictureNote note;
        const QString raw = QString::fromUtf8(file.readLine()).trimmed();
        if (!parseAskedPictureLine(raw, &note))
            continue;
        const QString name = QFileInfo(note.path).fileName();
        if (!name.isEmpty())
            out.insert(name, note);
    }
    return out;
}

// A file the detection line does not name still belongs to the camera that took it.
// The camera that asked for the picture is not the one in the file.
SavedPictureFacts factsForSavedFile(const QString &fileName, SavedPictureFacts known,
                                    const QHash<QString, SavedPictureFacts> &cameras,
                                    const QHash<QString, AskedPictureNote> &asked)
{
    if (!known.recorderIp.isEmpty() && known.channel > 0)
        return known;
    const auto askedIt = asked.constFind(fileName);
    if (askedIt != asked.constEnd()) {
        if (known.cameraName.isEmpty())
            known.cameraName = askedIt->name;
        if (known.detail.isEmpty())
            known.detail = QStringLiteral("Asked");
    }
    QString address;
    int fileChannel = 0;
    if (!savedPicturePlace(fileName, &address, &fileChannel))
        return known;
    SavedPictureFacts id;
    bool found = false;
    if (fileChannel > 0) {
        const auto it = cameras.constFind(address + QLatin1Char('#') + QString::number(fileChannel));
        if (it != cameras.constEnd()) {
            id = it.value();
            found = true;
        }
    } else {
        QVector<SavedPictureFacts> any;
        QVector<SavedPictureFacts> own;
        const QString prefix = address + QLatin1Char('#');
        for (auto it = cameras.cbegin(); it != cameras.cend(); ++it) {
            if (!it.key().startsWith(prefix))
                continue;
            any.append(it.value());
            if (it->recorderIp == address)
                own.append(it.value());
        }
        if (any.size() == 1) {
            id = any.first();
            found = true;
        } else if (own.size() == 1) {
            id = own.first();
            found = true;
        }
    }
    if (!found)
        return known;
    if (known.recorderIp.isEmpty())
        known.recorderIp = id.recorderIp;
    if (known.channel <= 0)
        known.channel = id.channel;
    if (known.cameraName.isEmpty())
        known.cameraName = id.cameraName;
    return known;
}

QHash<QString, SavedPictureFacts> pictureFactsFromLog(const QString &logText, const QString &configDir)
{
    QHash<QString, SavedPictureFacts> out;
    const QStringList lines = logText.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const DetectionLine line = parseDetectionLine(raw);
        if (!line.ok)
            continue;
        SavedPictureFacts facts;
        facts.cameraName = line.cameraName;
        facts.kind = line.kind;
        facts.detail = line.reclassified ? detectionLogReclassifiedDetail(line.eventName) : line.eventName;
        facts.timeMs = line.timeMs;
        facts.recorderIp = line.recorderIp;
        facts.channel = line.channel;
        const QStringList names = {
            QFileInfo(savedPicturePath(configDir, line.address, line.secs, 0, line.eventName)).fileName(),
            QFileInfo(savedPicturePath(configDir, line.address, line.secs, line.channel, line.eventName)).fileName()
        };
        const QStringList stems = {
            savedPictureKey(line.address, 0) + QLatin1Char('_') + QString::number(line.secs),
            line.channel > 0 ? savedPictureKey(line.address, line.channel) + QLatin1Char('_') + QString::number(line.secs)
                             : QString()
        };
        for (const QString &name : names) {
            if (!name.isEmpty())
                out.insert(name, facts);
        }
        for (const QString &stem : stems) {
            if (!stem.isEmpty())
                out.insert(stem, facts);
        }
    }
    return out;
}

namespace {

QVariantMap savedPictureHit(const QString &path, const QString &key, const SavedPictureFacts &facts)
{
    QVariantMap hit;
    hit.insert(QStringLiteral("image"), path);
    hit.insert(QStringLiteral("indexKey"), key);
    hit.insert(QStringLiteral("indexKeyFull"), key);
    qint64 timeMs = facts.timeMs;
    if (timeMs <= 0)
        timeMs = savedPictureFileMs(QFileInfo(path).fileName());
    hit.insert(QStringLiteral("timeMs"), timeMs);
    hit.insert(QStringLiteral("kind"), facts.kind);
    hit.insert(QStringLiteral("detail"), facts.detail);
    hit.insert(QStringLiteral("cameraName"), facts.cameraName);
    hit.insert(QStringLiteral("channelId"), facts.channel);
    hit.insert(QStringLiteral("recorderIp"), facts.recorderIp);
    return hit;
}

} // namespace

PictureIndex::PictureIndex(QObject *parent)
    : QObject(parent)
    , m_store(std::make_shared<PictureStore>())
    , m_stop(std::make_shared<std::atomic<bool>>(false))
{
}

PictureIndex::~PictureIndex()
{
    if (m_stop)
        m_stop->store(true);
    if (m_update)
        m_update->kill();
    const bool finished = !m_worker || m_worker->wait(3000);
    if (finished && m_lock && m_lock->isLocked())
        m_lock->unlock();
    if (finished) {
        delete m_lock;
        m_lock = nullptr;
    }
}

QString PictureIndex::modelName() const
{
    return pictureIndexModelIn(m_configDir);
}

void PictureIndex::setConfigFile(const QString &path)
{
    m_configDir = QFileInfo(path).absolutePath();
    m_store->path = m_configDir + QStringLiteral("/logs/picture-index.dat");
    QHash<QString, QVector<float>> rows;
    if (pictureIndexRead(m_store->path, &rows)) {
        QMutexLocker lock(&m_store->mu);
        m_store->rows = rows;
        m_store->dirty = false;
        m_store->generation = 0;
    }
    refreshTools();
}

void PictureIndex::setNote(const QString &text)
{
    if (m_note == text)
        return;
    m_note = text;
    emit noteChanged();
}

void PictureIndex::clearToolLog()
{
    if (m_updating)
        return;
    if (m_toolLog.isEmpty() && m_updateLines.isEmpty())
        return;
    m_toolLog.clear();
    m_updateLines.clear();
    emit toolLogChanged();
}

void PictureIndex::beginToolLog(const QString &line)
{
    m_updateLines.clear();
    rememberToolLine(line);
}

void PictureIndex::rememberToolLine(const QString &line)
{
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty())
        return;
    if (trimmed.contains(QLatin1String("PICTURE_TOOLS_NEED_PASSWORD"))) {
        m_removeSawPassword = true;
        return;
    }
    toolsStatus(trimmed);
    m_updateLines.append(trimmed);
    const QString earlier = tr("Earlier lines are not shown.");
    const int cap = 2000;
    if (m_updateLines.size() > cap) {
        while (m_updateLines.size() > cap - 1)
            m_updateLines.removeFirst();
        if (m_updateLines.isEmpty() || m_updateLines.first() != earlier)
            m_updateLines.prepend(earlier);
        while (m_updateLines.size() > cap)
            m_updateLines.removeAt(1);
    }
    const QString text = m_updateLines.join(QLatin1Char('\n'));
    if (m_toolLog == text)
        return;
    m_toolLog = text;
    emit toolLogChanged();
}

void PictureIndex::ensureBoxes()
{
    const QString path = m_configDir + QStringLiteral("/logs/Detection.log");
    const QFileInfo info(path);
    const qint64 stamp = info.isFile() ? info.lastModified().toMSecsSinceEpoch() : 0;
    if (m_boxesReady && stamp == m_boxStamp)
        return;
    m_boxStamp = stamp;
    m_boxesReady = true;
    m_boxes.clear();
    if (!info.isFile())
        return;
    QFile log(path);
    if (!log.open(QIODevice::ReadOnly))
        return;
    m_boxes = pictureBoxesFromLog(QString::fromUtf8(log.readAll()), m_configDir);
}

QString PictureIndex::rectangleUrl(const QString &path)
{
    const QFileInfo info(path);
    if (!info.isFile())
        return QString();
    const QString whole = QUrl::fromLocalFile(info.absoluteFilePath()).toString();
    ensureBoxes();
    const auto found = m_boxes.constFind(info.fileName());
    if (found == m_boxes.constEnd() || !(found->w > 0.0 && found->h > 0.0))
        return whole;
    const QDir dir(QDir::temp().filePath(QStringLiteral("kvision-rectangles")));
    if (!dir.mkpath(QStringLiteral(".")))
        return whole;
    const QString outPath = dir.filePath(info.fileName());
    const QFileInfo out(outPath);
    if (out.isFile() && out.size() > 0 && out.lastModified() >= info.lastModified())
        return QUrl::fromLocalFile(outPath).toString();
    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return whole;
    const QByteArray jpeg = cropJpeg(file.readAll(), found.value());
    file.close();
    if (jpeg.isEmpty())
        return whole;
    QSaveFile save(outPath);
    if (!save.open(QIODevice::WriteOnly) || save.write(jpeg) != jpeg.size() || !save.commit())
        return whole;
    return QUrl::fromLocalFile(outPath).toString();
}

bool PictureIndex::vectorFor(const QString &key, QVector<float> *vector) const
{
    if (key.isEmpty())
        return false;
    QMutexLocker lock(&m_store->mu);
    const auto found = m_store->rows.constFind(key);
    if (found == m_store->rows.constEnd())
        return false;
    if (vector)
        *vector = found.value();
    return true;
}

bool PictureIndex::remember(const QString &key, const QVector<float> &vector)
{
    if (key.isEmpty() || vector.isEmpty())
        return false;
    QMutexLocker lock(&m_store->mu);
    m_store->rows.insert(key, vector);
    ++m_store->generation;
    m_store->dirty = true;
    return true;
}

QStringList PictureIndex::undescribedPicturePaths() const
{
    QStringList out;
    if (m_configDir.isEmpty())
        return out;
    const QDir pictureDir(m_configDir + QStringLiteral("/logs/pictures"));
    const QStringList files = pictureDir.entryList({QStringLiteral("*.jpg"), QStringLiteral("*.JPG")}, QDir::Files, QDir::Name);
    struct TimedPath {
        QString path;
        qint64 timeMs = 0;
    };
    QVector<TimedPath> pending;
    {
        QMutexLocker lock(&m_store->mu);
        for (const QString &name : files) {
            const QString key = pictureFileKey(name, false);
            if (key.isEmpty() || m_store->rows.contains(key))
                continue;
            pending.append(TimedPath{pictureDir.filePath(name), savedPictureFileMs(name)});
        }
    }
    std::stable_sort(pending.begin(), pending.end(), [](const TimedPath &a, const TimedPath &b) {
        const bool aTimed = a.timeMs > 0;
        const bool bTimed = b.timeMs > 0;
        if (aTimed != bTimed)
            return aTimed;
        if (aTimed && a.timeMs != b.timeMs)
            return a.timeMs > b.timeMs;
        return false;
    });
    for (const TimedPath &picture : pending)
        out.append(picture.path);
    return out;
}

QVariantList PictureIndex::savedPictureHits() const
{
    QStringList keys;
    {
        QMutexLocker lock(&m_store->mu);
        keys = m_store->rows.keys();
    }
    QString logText;
    QFile log(m_configDir + QStringLiteral("/logs/Detection.log"));
    if (log.open(QIODevice::ReadOnly))
        logText = QString::fromUtf8(log.readAll());
    const QHash<QString, SavedPictureFacts> facts = pictureFactsFromLog(logText, m_configDir);
    const QHash<QString, SavedPictureFacts> cameras = pictureCamerasFromLog(logText);
    const QHash<QString, AskedPictureNote> asked = askedPicturesByFile(m_configDir);
    qint64 firstLogMs = 0;
    const QStringList logLines = logText.split(QLatin1Char('\n'));
    for (const QString &raw : logLines) {
        const QString text = raw.trimmed();
        if (text.size() < 20)
            continue;
        QDateTime first = QLocale::c().toDateTime(text.left(20), QStringLiteral("dd MMM yyyy HH:mm:ss"));
        if (!first.isValid())
            continue;
        first.setTimeSpec(Qt::LocalTime);
        firstLogMs = first.toMSecsSinceEpoch();
        break;
    }
    const QString dir = m_configDir + QStringLiteral("/logs/pictures/");
    QVariantList hits;
    for (const QString &key : indexedSavedPictureKeys(keys)) {
        const QString name = key.mid(5);
        const QString path = dir + name;
        if (!QFileInfo::exists(path))
            continue;
        const auto exact = facts.constFind(name);
        const bool exactHit = exact != facts.constEnd();
        const QString stem = savedPictureStem(name);
        const bool stemHit = !exactHit && !stem.isEmpty() && facts.contains(stem);
        const SavedPictureFacts known = exactHit ? exact.value()
                                                 : (stemHit ? facts.value(stem) : SavedPictureFacts());
        QVariantMap hit = savedPictureHit(path, key, factsForSavedFile(name, known, cameras, asked));
        const qint64 timeMs = hit.value(QStringLiteral("timeMs")).toLongLong();
        QString logNote;
        if (!exactHit && !stemHit && timeMs > 0) {
            const QDateTime when = QDateTime::fromMSecsSinceEpoch(timeMs);
            const bool olderThanKeep = when < QDateTime::currentDateTime().addDays(-kEventLogKeepDays);
            const bool beforeLog = firstLogMs > 0 && timeMs < firstLogMs;
            if (olderThanKeep)
                logNote = QStringLiteral("This file is older than %1 days. Picture only, no video. No event line describes it.")
                              .arg(kEventLogKeepDays);
            else if (beforeLog)
                logNote = QStringLiteral("No event line describes this picture. Picture only, no video.");
        }
        if (!logNote.isEmpty())
            hit.insert(QStringLiteral("logNote"), logNote);
        hits.append(hit);
    }
    return hits;
}

QStringList PictureIndex::savedPictureDays() const
{
    QStringList keys;
    {
        QMutexLocker lock(&m_store->mu);
        keys = m_store->rows.keys();
    }
    const QStringList names = QDir(m_configDir + QStringLiteral("/logs/pictures"))
                                  .entryList({QStringLiteral("*.jpg"), QStringLiteral("*.JPG")}, QDir::Files);
    QSet<QString> present;
    present.reserve(names.size());
    for (const QString &name : names)
        present.insert(name);
    QSet<QString> days;
    for (const QString &key : indexedSavedPictureKeys(keys)) {
        const QString name = key.mid(5);
        if (!present.contains(name))
            continue;
        const qint64 timeMs = savedPictureFileMs(name);
        if (timeMs <= 0)
            continue;
        const QDate date = QDateTime::fromMSecsSinceEpoch(timeMs).date();
        if (date.isValid())
            days.insert(date.toString(QStringLiteral("yyyy-MM-dd")));
    }
    QStringList list = days.values();
    list.sort();
    return list;
}

bool PictureIndex::save()
{
    QHash<QString, QVector<float>> copy;
    int generation = 0;
    QString path;
    {
        QMutexLocker lock(&m_store->mu);
        if (!m_store->dirty || m_store->path.isEmpty())
            return true;
        copy = m_store->rows;
        generation = m_store->generation;
        path = m_store->path;
    }
    if (!pictureIndexWrite(path, copy))
        return false;
    QMutexLocker lock(&m_store->mu);
    if (m_store->generation == generation)
        m_store->dirty = false;
    return true;
}

void PictureIndex::refreshTools()
{
    const QString fromPath = QStandardPaths::findExecutable(QStringLiteral("upscayl-bin"));
    const UpscaylCommand cmd = upscaylCommand(QStringLiteral("in.jpg"), QStringLiteral("out.jpg"),
                                              fromPath, QCoreApplication::applicationDirPath(), QDir::homePath());
    const bool upscayl = cmd.ok();
    const QString python = QDir::homePath() + QStringLiteral("/.local/share/kvision/immich-ml/venv/bin/python");
    const QString servicePip = QDir::homePath() + QStringLiteral("/.local/share/kvision/immich-ml/venv/bin/pip");
    // A half-made environment has python and no pip. That is not installed.
    const bool service = QFileInfo(python).isExecutable() && QFileInfo(servicePip).isExecutable();
    const bool other = QFileInfo(otherScorePythonPath()).isExecutable() && QFileInfo(otherScorePipPath()).isExecutable();
    const QString yoloHome = yoloLiveShareHome();
    const bool yolo = yoloLiveInstalledAt(yoloHome + QStringLiteral("/venv/bin/python"),
                                           yoloHome + QStringLiteral("/models/yolo26n.ncnn.param"),
                                           yoloHome + QStringLiteral("/models/yolo26n.ncnn.bin"));
    if (upscayl == m_upscaylInstalled && service == m_pictureServiceInstalled && other == m_otherScoreInstalled
        && yolo == m_yoloLiveInstalled)
        return;
    m_upscaylInstalled = upscayl;
    m_pictureServiceInstalled = service;
    m_otherScoreInstalled = other;
    m_yoloLiveInstalled = yolo;
    emit toolsChanged();
}

QString PictureIndex::installerScript() const
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString parent = QFileInfo(appDir + QStringLiteral("/../install.sh")).absoluteFilePath();
    if (QFileInfo(parent).isFile())
        return parent;
    const QString beside = QDir(appDir).filePath(QStringLiteral("install.sh"));
    if (QFileInfo(beside).isFile())
        return beside;
    return QString();
}

void PictureIndex::startScheduler()
{
    if (m_timer)
        return;
    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &PictureIndex::onPass);
    armTimer(true);
}

void PictureIndex::armTimer(bool first)
{
    if (!m_timer)
        return;
    int ms = pictureIndexWaitMs(first);
    if (ms < 1000)
        ms = 1000;
    m_timer->start(ms);
    if (!first)
        return;
    const QString line = QStringLiteral("Saved pictures are described every 15 minutes, newest first. The first pass is in about a minute.");
    pictureStatus(line);
    if (!m_running)
        setNote(line);
}

void PictureIndex::onPass()
{
    armTimer(false);
    if (!pictureIndexPassMayStart(m_running, m_updating, m_searchBusy)) {
        m_passDue = true;
        pictureStatus(QStringLiteral("The picture pass waited because natural language picture search is in use."));
        return;
    }
    m_passDue = false;
    if (!startJob(QStringLiteral("the regular pass"), kPictureIndexPassCap))
        m_passDue = true;
}

void PictureIndex::runWaitingPass()
{
    if (!m_passDue)
        return;
    if (!pictureIndexPassMayStart(m_running, m_updating, m_searchBusy))
        return;
    m_passDue = false;
    if (!startJob(QStringLiteral("the regular pass"), kPictureIndexPassCap))
        m_passDue = true;
}

void PictureIndex::setSearchBusy(bool busy)
{
    if (m_searchBusy == busy)
        return;
    m_searchBusy = busy;
    if (!busy)
        runWaitingPass();
}

bool PictureIndex::claimDescription()
{
    if (m_configDir.isEmpty())
        return false;
    if (!m_lock)
        m_lock = new QLockFile(m_configDir + QStringLiteral("/logs/picture-index.lock"));
    m_lock->setStaleLockTime(0);
    return m_lock->tryLock(100);
}

void PictureIndex::releaseDescription()
{
    if (m_lock && m_lock->isLocked())
        m_lock->unlock();
}

void PictureIndex::indexNow()
{
    startJob(QStringLiteral("by hand"), 0);
}

bool PictureIndex::startJob(const QString &how, int cap)
{
    if (m_configDir.isEmpty()) {
        const QString line = tr("The picture folder is not ready.");
        pictureStatus(line);
        setNote(line);
        return false;
    }
    if (m_running) {
        const QString line = tr("Indexing is already running.");
        pictureStatus(line);
        setNote(line);
        return false;
    }
    if (m_updating) {
        const QString line = tr("The picture tools are updating.");
        pictureStatus(line);
        setNote(line);
        return false;
    }
    if (!claimDescription()) {
        const QString line = tr("Indexing is already running.");
        pictureStatus(line);
        setNote(line);
        return false;
    }

    m_running = true;
    emit runningChanged();
    m_stop->store(false);
    auto note = std::make_shared<QString>();
    const QString configDir = m_configDir;
    const QString model = pictureIndexModelIn(configDir);
    const std::shared_ptr<PictureStore> store = m_store;
    const std::shared_ptr<std::atomic<bool>> stop = m_stop;
    QPointer<PictureIndex> self(this);
    QThread *worker = QThread::create([self, store, stop, how, configDir, note, model, cap]() {
        auto status = [&](const QString &line) {
            pictureStatus(line);
            *note = line;
            if (self)
                QMetaObject::invokeMethod(self.data(), "setNote", Qt::QueuedConnection, Q_ARG(QString, line));
        };

        const QDir pictureDir(configDir + QStringLiteral("/logs/pictures"));
        const QStringList files = pictureDir.entryList({QStringLiteral("*.jpg"), QStringLiteral("*.JPG")}, QDir::Files);
        QSet<QString> names;
        for (const QString &name : files)
            names.insert(name);
        QString logText;
        QFile log(configDir + QStringLiteral("/logs/Detection.log"));
        if (log.open(QIODevice::ReadOnly))
            logText = QString::fromUtf8(log.readAll());
        const QHash<QString, PictureBox> boxes = pictureBoxesFromLog(logText, configDir);

        struct Job {
            QString key;
            QString path;
            bool crop = false;
            PictureBox box;
        };
        QVector<Job> jobs;
        int already = 0;
        bool moreWaiting = false;
        {
            QMutexLocker lock(&store->mu);
            QVector<PicturePassChoice> pending;
            for (const QString &name : files) {
                const QString fullKey = pictureFileKey(name, false);
                if (fullKey.isEmpty())
                    continue;
                const bool hasBox = boxes.contains(name);
                const bool wholeDone = store->rows.contains(fullKey);
                const bool cropDone = hasBox && store->rows.contains(pictureFileKey(name, true));
                if (wholeDone)
                    ++already;
                if (cropDone)
                    ++already;
                if (wholeDone && (!hasBox || cropDone))
                    continue;
                PicturePassChoice choice;
                choice.name = name;
                choice.timeMs = savedPictureFileMs(name);
                choice.needsWhole = !wholeDone;
                choice.needsCrop = hasBox && !cropDone;
                pending.append(choice);
            }
            const int waitingFiles = pending.size();
            pending = pictureIndexPassFiles(std::move(pending), cap);
            moreWaiting = cap > 0 && waitingFiles > pending.size();
            for (const PicturePassChoice &choice : pending) {
                const QString path = pictureDir.filePath(choice.name);
                if (choice.needsWhole)
                    jobs.append(Job{pictureFileKey(choice.name, false), path, false, PictureBox()});
                if (!choice.needsCrop)
                    continue;
                const auto box = boxes.constFind(choice.name);
                if (box == boxes.constEnd())
                    continue;
                jobs.append(Job{pictureFileKey(choice.name, true), path, true, box.value()});
            }
        }

        status(QStringLiteral("Starting %1. %2 saved pictures. %3 still to describe.")
                       .arg(how)
                       .arg(files.size())
                       .arg(jobs.size()));

        auto droppedCount = [&]() {
            QStringList keys;
            {
                QMutexLocker lock(&store->mu);
                keys = store->rows.keys();
            }
            const QStringList drop = pictureIndexDroppedKeys(keys, names, QDateTime::currentMSecsSinceEpoch());
            if (drop.isEmpty())
                return 0;
            QMutexLocker lock(&store->mu);
            for (const QString &key : drop) {
                if (store->rows.remove(key) > 0) {
                    store->dirty = true;
                    ++store->generation;
                }
            }
            return drop.size();
        };
        auto finishLine = [&](int fresh, int dropped, const QString &extra) {
            QString line;
            if (!extra.isEmpty())
                line = extra;
            else if (jobs.isEmpty())
                line = QStringLiteral("Finished. Every saved picture already has a description.");
            else
                line = QStringLiteral("Finished. %1 new descriptions. %2 were already described.").arg(fresh).arg(already);
            if (dropped > 0)
                line += QStringLiteral(" Removed %1 for pictures that are gone.").arg(dropped);
            if (moreWaiting && extra.isEmpty())
                line += QStringLiteral(" More pictures are still waiting.");
            status(line);
        };

        if (stop->load()) {
            const int dropped = droppedCount();
            if (self)
                self->save();
            finishLine(0, dropped, QStringLiteral("Stopped."));
            return;
        }
        if (jobs.isEmpty()) {
            const int dropped = droppedCount();
            if (self)
                self->save();
            finishLine(0, dropped, QString());
            return;
        }

        // One picture at a time, off the window thread. Natural language picture search is
        // left at its normal priority: this user can lower that priority and
        // cannot put it back.
        QNetworkAccessManager net;
        if (!serviceAnswers(&net, stop)) {
            const int dropped = droppedCount();
            if (self)
                self->save();
            QString line = QStringLiteral("Natural language picture search is not running.");
            if (dropped > 0)
                line += QStringLiteral(" Removed %1 for pictures that are gone.").arg(dropped);
            status(line);
            return;
        }

        int fresh = 0;
        bool stopped = false;
        bool serviceFailed = false;
        QElapsedTimer clock;
        clock.start();
        int at = 0;
        auto beat = [&]() {
            const QString line = pictureIndexHeartbeat(clock.elapsed(), at, jobs.size());
            if (line.isEmpty())
                return;
            clock.restart();
            status(line);
        };
        QSet<QString> reported;
        auto report = [&](const QString &line) {
            if (reported.contains(line))
                return;
            reported.insert(line);
            status(line);
        };
        for (int i = 0; i < jobs.size(); ++i) {
            if (stop->load()) {
                stopped = true;
                break;
            }
            at = i + 1;
            beat();
            const Job &job = jobs.at(i);
            const QString name = QFileInfo(job.path).fileName();
            QFile file(job.path);
            if (!file.open(QIODevice::ReadOnly)) {
                report(QStringLiteral("Could not open %1.").arg(name));
                continue;
            }
            QByteArray bytes = file.readAll();
            file.close();
            if (job.crop)
                bytes = cropJpeg(bytes, job.box);
            if (bytes.isEmpty()) {
                // A target crop that does not fit is left for the next pass.
                if (!job.crop)
                    report(QStringLiteral("Could not read %1.").arg(name));
                continue;
            }
            QVector<float> vector;
            if (!postOne(&net, bytes, stop, model, &vector, beat)) {
                if (stop->load()) {
                    stopped = true;
                    break;
                }
                if (!serviceAnswers(&net, stop)) {
                    serviceFailed = true;
                    break;
                }
                report(job.crop ? QStringLiteral("Could not describe the target in %1.").arg(name)
                                : QStringLiteral("Could not describe %1.").arg(name));
                continue;
            }
            if (self)
                self->remember(job.key, vector);
            else {
                QMutexLocker lock(&store->mu);
                store->rows.insert(job.key, vector);
                store->dirty = true;
                ++store->generation;
            }
            ++fresh;
            if (fresh % 25 == 0 && self)
                self->save();
        }
        const int dropped = droppedCount();
        if (self)
            self->save();
        if (stopped)
            finishLine(fresh, dropped, QStringLiteral("Stopped. %1 new descriptions were kept.").arg(fresh));
        else if (serviceFailed)
            finishLine(fresh, dropped, QStringLiteral("Natural language picture search stopped. %1 new descriptions were kept.").arg(fresh));
        else
            finishLine(fresh, dropped, QString());
    });
    m_worker = worker;
    connect(worker, &QThread::finished, this, [this, worker]() {
        if (m_worker == worker)
            m_worker = nullptr;
        worker->deleteLater();
        releaseDescription();
        m_running = false;
        emit runningChanged();
        runWaitingPass();
    });
    worker->start();
    return true;
}

void PictureIndex::updateUpscayl()
{
    runTool(QStringLiteral("upscayl"), false);
}

void PictureIndex::reinstallUpscayl()
{
    runTool(QStringLiteral("upscayl"), false, true);
}

void PictureIndex::updatePictureService()
{
    runTool(QStringLiteral("picture"), false);
}

void PictureIndex::reinstallPictureService()
{
    runTool(QStringLiteral("picture"), false, true);
}

void PictureIndex::updateOtherScore()
{
    runTool(QStringLiteral("other"), false);
}

void PictureIndex::reinstallOtherScore()
{
    runTool(QStringLiteral("other"), false, true);
}

void PictureIndex::installUpscayl()
{
    runTool(QStringLiteral("upscayl"), true);
}

void PictureIndex::installPictureService()
{
    runTool(QStringLiteral("picture"), true);
}

void PictureIndex::installOtherScore()
{
    runTool(QStringLiteral("other"), true);
}

void PictureIndex::updateYoloLive()
{
    runTool(QStringLiteral("yolo"), false);
}

void PictureIndex::reinstallYoloLive()
{
    runTool(QStringLiteral("yolo"), false, true);
}

void PictureIndex::installYoloLive()
{
    runTool(QStringLiteral("yolo"), true);
}

void PictureIndex::runTool(const QString &which, bool install, bool force)
{
    if (m_removePasswordWaiting)
        return;
    if (m_running) {
        beginToolLog(tr("Indexing is already running."));
        return;
    }
    if (m_updating)
        return;
    refreshTools();
    QString check;
    QString blocked;
    QString starting;
    bool present = false;
    if (which == QLatin1String("upscayl")) {
        present = m_upscaylInstalled;
        if (install) {
            check = QStringLiteral("install-upscayl");
            blocked = tr("Upscayl is already installed.");
            starting = tr("Installing Upscayl.");
        } else {
            check = QStringLiteral("update-upscayl");
            blocked = tr("Upscayl is not installed.");
            starting = force ? tr("Reinstalling Upscayl.") : tr("Updating Upscayl.");
        }
    } else if (which == QLatin1String("picture")) {
        present = m_pictureServiceInstalled;
        if (install) {
            check = QStringLiteral("install-picture");
            blocked = tr("Natural language picture search is already installed.");
            starting = tr("Installing natural language picture search.");
        } else {
            check = QStringLiteral("update-picture");
            blocked = tr("Natural language picture search is not installed.");
            starting = force ? tr("Reinstalling natural language picture search.")
                             : tr("Updating natural language picture search.");
        }
    } else if (which == QLatin1String("other")) {
        present = m_otherScoreInstalled;
        if (install) {
            check = QStringLiteral("install-other");
            blocked = tr("The \"Other\" picture detector is already installed.");
            starting = tr("Installing the \"Other\" picture detector.");
        } else {
            check = QStringLiteral("update-other");
            blocked = tr("The \"Other\" picture detector is not installed.");
            starting = force
                    ? tr("Reinstalling the \"Other\" picture detector.")
                    : tr("Updating the \"Other\" picture detector.");
        }
    } else if (which == QLatin1String("yolo")) {
        present = m_yoloLiveInstalled;
        if (install) {
            check = QStringLiteral("install-yolo");
            blocked = tr("YOLO26n live boxes are already installed.");
            starting = tr("Installing YOLO26n live boxes.");
        } else {
            check = QStringLiteral("update-yolo");
            blocked = tr("YOLO26n live boxes are not installed.");
            starting = force ? tr("Reinstalling YOLO26n live boxes.")
                             : tr("Updating YOLO26n live boxes.");
        }
    } else {
        return;
    }
    if (install == present) {
        beginToolLog(blocked);
        return;
    }
    const QString script = installerScript();
    if (script.isEmpty()) {
        beginToolLog(tr("The installer script was not found."));
        return;
    }

    m_updating = true;
    m_updatingTool = which;
    if (force)
        m_updatingTool += QStringLiteral("-reinstall");
    emit updatingChanged();
    m_updateLines.clear();
    auto *proc = new QProcess(this);
    m_update = proc;
    proc->setProgram(QStringLiteral("/bin/bash"));
    proc->setArguments({script});
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("KVISION_CHECK"), check);
    env.remove(QStringLiteral("KVISION_PICTURE_SERVICE"));
    env.remove(QStringLiteral("KVISION_INSTALL_EXTRAS"));
    env.remove(QStringLiteral("KVISION_UPSCAYL_FORCE"));
    env.remove(QStringLiteral("KVISION_OTHER_SCORE"));
    env.remove(QStringLiteral("KVISION_OTHER_FORCE"));
    env.remove(QStringLiteral("KVISION_PICTURE_FORCE"));
    env.remove(QStringLiteral("KVISION_YOLO_LIVE"));
    env.remove(QStringLiteral("KVISION_YOLO_GPU"));
    env.remove(QStringLiteral("KVISION_YOLO_ANSWER"));
    env.remove(QStringLiteral("KVISION_YOLO_LIVE_FORCE"));
    if (force && which == QLatin1String("picture"))
        env.insert(QStringLiteral("KVISION_PICTURE_FORCE"), QStringLiteral("1"));
    else if (force && which == QLatin1String("upscayl"))
        env.insert(QStringLiteral("KVISION_UPSCAYL_FORCE"), QStringLiteral("1"));
    else if (force && which == QLatin1String("other"))
        env.insert(QStringLiteral("KVISION_OTHER_FORCE"), QStringLiteral("1"));
    else if (force && which == QLatin1String("yolo"))
        env.insert(QStringLiteral("KVISION_YOLO_LIVE_FORCE"), QStringLiteral("1"));
    proc->setProcessEnvironment(env);
    proc->setWorkingDirectory(QFileInfo(script).absolutePath());
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::readyRead, this, [this, proc]() {
        const QString chunk = QString::fromLocal8Bit(proc->readAll());
        const QStringList lines = chunk.split(QLatin1Char('\n'));
        for (const QString &line : lines)
            rememberToolLine(line);
    });
    const bool installing = install;
    const bool forcing = force;
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, proc, installing, forcing](int code, QProcess::ExitStatus) {
        if (m_update == proc)
            m_update = nullptr;
        proc->deleteLater();
        const QString pending = QString::fromLocal8Bit(proc->readAll());
        const QStringList pendingLines = pending.split(QLatin1Char('\n'));
        for (const QString &line : pendingLines)
            rememberToolLine(line);
        QString end;
        if (code == 0)
            end = installing ? tr("Install finished.")
                             : (forcing ? tr("Reinstall finished.") : tr("Update finished."));
        else
            end = installing ? tr("Install did not finish.")
                             : (forcing ? tr("Reinstall did not finish.") : tr("Update did not finish."));
        rememberToolLine(end);
        m_updating = false;
        m_updatingTool.clear();
        emit updatingChanged();
        runWaitingPass();
        refreshTools();
    });
    beginToolLog(starting);
    proc->start();
}

void PictureIndex::removeUpscayl()
{
    refreshTools();
    if (!m_upscaylInstalled) {
        beginToolLog(tr("Upscayl is not installed."));
        return;
    }
    startRemove(QStringLiteral("remove-upscayl"), QStringLiteral("remove-upscayl"),
                tr("Removing Upscayl."), tr("Upscayl"), false, QString());
}

void PictureIndex::removePictureService()
{
    refreshTools();
    if (!m_pictureServiceInstalled) {
        beginToolLog(tr("Natural language picture search is not installed."));
        return;
    }
    startRemove(QStringLiteral("remove-picture"), QStringLiteral("remove-picture"),
                tr("Removing natural language picture search."),
                tr("natural language picture search"), false, QString());
}

void PictureIndex::removeOtherScore()
{
    refreshTools();
    if (!m_otherScoreInstalled) {
        beginToolLog(tr("The \"Other\" picture detector is not installed."));
        return;
    }
    startRemove(QStringLiteral("remove-other"), QStringLiteral("remove-other"),
                tr("Removing the \"Other\" picture detector."),
                tr("\"Other\" picture detector"), false, QString());
}

void PictureIndex::removeYoloLive()
{
    refreshTools();
    if (!m_yoloLiveInstalled) {
        beginToolLog(tr("YOLO26n live boxes are not installed."));
        return;
    }
    startRemove(QStringLiteral("remove-yolo-live"), QStringLiteral("remove-yolo-live"),
                tr("Removing YOLO26n live boxes."),
                tr("YOLO26n live boxes"), false, QString());
}

void PictureIndex::cancelRemovePassword()
{
    if (!m_removePasswordWaiting && m_pendingRemoveCheck.isEmpty())
        return;
    m_removePasswordWaiting = false;
    m_pendingRemoveCheck.clear();
    m_pendingRemoveId.clear();
    emit removePasswordWaitingChanged();
    rememberToolLine(tr("The password was not entered. This picture tool was left in place."));
}

void PictureIndex::submitRemovePassword(const QString &password)
{
    if (!m_removePasswordWaiting || m_pendingRemoveCheck.isEmpty())
        return;
    if (password.isEmpty()) {
        cancelRemovePassword();
        return;
    }
    const QString check = m_pendingRemoveCheck;
    const QString id = m_pendingRemoveId;
    const QString tool = m_removePasswordTool;
    m_removePasswordWaiting = false;
    m_pendingRemoveCheck.clear();
    m_pendingRemoveId.clear();
    emit removePasswordWaitingChanged();
    startRemove(check, id, tr("Removing the remaining files."), tool, true, password);
}

void PictureIndex::startRemove(const QString &check, const QString &toolId, const QString &starting,
                               const QString &toolName, bool withPassword, const QString &password)
{
    if (m_running || m_update)
        return;
    if (!withPassword && (m_updating || m_removePasswordWaiting))
        return;
    const QString script = installerScript();
    if (script.isEmpty()) {
        beginToolLog(tr("The installer script was not found."));
        return;
    }

    m_updating = true;
    m_updatingTool = toolId;
    m_removeSawPassword = false;
    emit updatingChanged();
    m_updateLines.clear();
    auto *proc = new QProcess(this);
    m_update = proc;
    proc->setProgram(QStringLiteral("/bin/bash"));
    proc->setArguments({script});
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("KVISION_CHECK"), check);
    env.insert(QStringLiteral("KVISION_REMOVE_GUI"), QStringLiteral("1"));
    if (withPassword)
        env.insert(QStringLiteral("KVISION_SUDO_STDIN"), QStringLiteral("1"));
    else
        env.remove(QStringLiteral("KVISION_SUDO_STDIN"));
    env.remove(QStringLiteral("KVISION_PICTURE_SERVICE"));
    env.remove(QStringLiteral("KVISION_INSTALL_EXTRAS"));
    env.remove(QStringLiteral("KVISION_UPSCAYL_FORCE"));
    env.remove(QStringLiteral("KVISION_OTHER_SCORE"));
    env.remove(QStringLiteral("KVISION_OTHER_FORCE"));
    proc->setProcessEnvironment(env);
    proc->setWorkingDirectory(QFileInfo(script).absolutePath());
    proc->setProcessChannelMode(QProcess::MergedChannels);
    if (withPassword) {
        // The password stays off the command line. It is wiped after sudo reads it.
        const auto secret = std::make_shared<QByteArray>(password.toUtf8());
        const auto spent = std::make_shared<bool>(false);
        const auto wipe = [secret, spent]() {
            if (*spent)
                return;
            *spent = true;
            secret->fill('\0');
        };
        connect(proc, &QProcess::started, proc, [proc, secret, wipe]() {
            proc->write(*secret);
            proc->write("\n", 1);
            wipe();
            proc->closeWriteChannel();
        });
        connect(proc, &QProcess::errorOccurred, proc, [wipe](QProcess::ProcessError) { wipe(); });
    }
    connect(proc, &QProcess::readyRead, this, [this, proc]() {
        const QString chunk = QString::fromLocal8Bit(proc->readAll());
        const QStringList lines = chunk.split(QLatin1Char('\n'));
        for (const QString &line : lines)
            rememberToolLine(line);
    });
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, proc, withPassword, check, toolId, toolName](int, QProcess::ExitStatus) {
        if (m_update == proc)
            m_update = nullptr;
        proc->deleteLater();
        const QString pending = QString::fromLocal8Bit(proc->readAll());
        const QStringList pendingLines = pending.split(QLatin1Char('\n'));
        for (const QString &line : pendingLines)
            rememberToolLine(line);
        if (m_updateLines.isEmpty())
            rememberToolLine(tr("Remove finished."));
        m_updating = false;
        m_updatingTool.clear();
        emit updatingChanged();
        runWaitingPass();
        refreshTools();
        if (m_removeSawPassword && !withPassword) {
            m_pendingRemoveCheck = check;
            m_pendingRemoveId = toolId;
            m_removePasswordTool = toolName;
            m_removePasswordWaiting = true;
            emit removePasswordWaitingChanged();
            rememberToolLine(tr("Administrator permission is needed to remove the remaining files."));
            emit removePasswordNeeded();
            return;
        }
    });
    beginToolLog(starting);
    proc->start();
}

void PictureIndex::beginAppLog(const QString &line)
{
    m_appLines.clear();
    m_appPartial.clear();
    m_appCarriage = false;
    rememberAppLine(line);
}

void PictureIndex::dropAppPassword()
{
    const QString token = QStringLiteral("KVISION_NEEDS_PASSWORD");
    for (int i = m_appLines.size() - 1; i >= 0; --i) {
        if (m_appLines.at(i) != token)
            continue;
        m_appSawPassword = true;
        m_appLines.removeAt(i);
    }
    if (stripTerminalAnsi(m_appPartial).trimmed() == token) {
        m_appSawPassword = true;
        m_appPartial.clear();
        m_appCarriage = false;
    }
}

void PictureIndex::capAppLines()
{
    const QString earlier = tr("Earlier lines are not shown.");
    const int cap = 2000;
    if (m_appLines.size() <= cap)
        return;
    while (m_appLines.size() > cap - 1)
        m_appLines.removeFirst();
    if (m_appLines.isEmpty() || m_appLines.first() != earlier)
        m_appLines.prepend(earlier);
    while (m_appLines.size() > cap)
        m_appLines.removeAt(1);
}

void PictureIndex::refreshAppLog()
{
    const QString text = appOutputText(m_appLines, m_appPartial);
    if (m_appLog == text)
        return;
    m_appLog = text;
    emit appLogChanged();
}

void PictureIndex::rememberAppLine(const QString &line)
{
    const QString trimmed = stripTerminalAnsi(line).trimmed();
    if (trimmed.isEmpty())
        return;
    if (trimmed == QLatin1String("KVISION_NEEDS_PASSWORD")) {
        m_appSawPassword = true;
        return;
    }
    QString pending;
    bool carriage = false;
    foldAppOutput(&m_appLines, &pending, &carriage, trimmed + QLatin1Char('\n'));
    capAppLines();
    refreshAppLog();
}

void PictureIndex::appendAppOutput(const QString &chunk)
{
    foldAppOutput(&m_appLines, &m_appPartial, &m_appCarriage, chunk);
    dropAppPassword();
    capAppLines();
    refreshAppLog();
}

void PictureIndex::clearAppLog()
{
    if (m_appUpdating || m_appPasswordWaiting)
        return;
    if (m_appLog.isEmpty() && m_appLines.isEmpty() && m_appPartial.isEmpty())
        return;
    m_appLines.clear();
    m_appPartial.clear();
    m_appCarriage = false;
    m_appLog.clear();
    emit appLogChanged();
}

void PictureIndex::finishAppUpdate(bool withPassword, int code)
{
    if (!m_appPartial.isEmpty())
        appendAppOutput(QStringLiteral("\n"));
    if (m_appSawPassword && !withPassword) {
        m_appUpdating = false;
        m_updating = false;
        m_updatingTool.clear();
        emit appUpdatingChanged();
        emit updatingChanged();
        m_appPasswordWaiting = true;
        emit appPasswordWaitingChanged();
        rememberAppLine(tr("Administrator permission is needed to install packages."));
        emit appPasswordNeeded();
        return;
    }
    if (code == 0)
        rememberAppLine(tr("Update finished. Close KVision and open it again."));
    else
        rememberAppLine(tr("Update did not finish."));
    m_appUpdating = false;
    m_updating = false;
    m_updatingTool.clear();
    emit appUpdatingChanged();
    emit updatingChanged();
}

void PictureIndex::updateApp()
{
    if (m_appPasswordWaiting || m_appUpdating)
        return;
    if (m_update || m_updating) {
        beginAppLog(tr("An install is already running."));
        return;
    }
    startAppUpdate(false, QString());
}

void PictureIndex::cancelAppPassword()
{
    if (!m_appPasswordWaiting)
        return;
    m_appPasswordWaiting = false;
    emit appPasswordWaitingChanged();
    rememberAppLine(tr("The password was not entered. KVision was not updated."));
}

void PictureIndex::submitAppPassword(const QString &password)
{
    if (!m_appPasswordWaiting)
        return;
    if (password.isEmpty()) {
        cancelAppPassword();
        return;
    }
    m_appPasswordWaiting = false;
    emit appPasswordWaitingChanged();
    startAppUpdate(true, password);
}

void PictureIndex::startAppUpdate(bool withPassword, const QString &password)
{
    const QString script = installerScript();
    if (script.isEmpty()) {
        beginAppLog(tr("The installer script was not found."));
        return;
    }
    if (m_update)
        return;

    m_appUpdating = true;
    m_appSawPassword = false;
    m_updating = true;
    m_updatingTool = QStringLiteral("kvision");
    emit appUpdatingChanged();
    emit updatingChanged();

    auto *proc = new QProcess(this);
    m_update = proc;
    proc->setProgram(QStringLiteral("/bin/bash"));
    proc->setArguments({script, QStringLiteral("--update")});
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("KVISION_UPDATE_MASTER"), QStringLiteral("1"));
    env.insert(QStringLiteral("KVISION_SHOW_BUILD"), QStringLiteral("1"));
    env.insert(QStringLiteral("KVISION_UPDATE_GUI"), QStringLiteral("1"));
    env.insert(QStringLiteral("KVISION_INSTALL_EXTRAS"), QStringLiteral("no"));
    env.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    env.insert(QStringLiteral("DEBIAN_FRONTEND"), QStringLiteral("noninteractive"));
    env.remove(QStringLiteral("KVISION_CHECK"));
    if (withPassword)
        env.insert(QStringLiteral("KVISION_SUDO_STDIN"), QStringLiteral("1"));
    else
        env.remove(QStringLiteral("KVISION_SUDO_STDIN"));
    proc->setProcessEnvironment(env);
    proc->setWorkingDirectory(QFileInfo(script).absolutePath());
    proc->setProcessChannelMode(QProcess::MergedChannels);
    if (withPassword) {
        const auto secret = std::make_shared<QByteArray>(password.toUtf8());
        const auto spent = std::make_shared<bool>(false);
        const auto wipe = [secret, spent]() {
            if (*spent)
                return;
            *spent = true;
            secret->fill('\0');
        };
        connect(proc, &QProcess::started, proc, [proc, secret, wipe]() {
            proc->write(*secret);
            proc->write("\n", 1);
            wipe();
            proc->closeWriteChannel();
        });
        connect(proc, &QProcess::errorOccurred, proc, [wipe](QProcess::ProcessError) { wipe(); });
    }
    connect(proc, &QProcess::readyRead, this, [this, proc]() {
        appendAppOutput(QString::fromLocal8Bit(proc->readAll()));
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        if (m_update == proc)
            m_update = nullptr;
        proc->deleteLater();
        rememberAppLine(tr("The installer did not start."));
        m_appUpdating = false;
        m_updating = false;
        m_updatingTool.clear();
        emit appUpdatingChanged();
        emit updatingChanged();
    });
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, proc, withPassword](int code, QProcess::ExitStatus) {
        if (m_update == proc)
            m_update = nullptr;
        const QString pending = QString::fromLocal8Bit(proc->readAll());
        proc->deleteLater();
        appendAppOutput(pending);
        finishAppUpdate(withPassword, code);
    });
    beginAppLog(tr("Updating KVision to master."));
    proc->start();
}
