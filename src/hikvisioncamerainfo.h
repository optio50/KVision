#ifndef HIKVISIONCAMERAINFO_H
#define HIKVISIONCAMERAINFO_H

#include <QByteArray>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>

class QThread;

// Zone numbers in one detection document. A zone counts when its switch is on, or when a shape is drawn.
// A panoramic camera can report every switch as off while the shape is still drawn.
inline QList<int> detectionZoneIds(const QByteArray &xml)
{
    const QString x = QString::fromUtf8(xml);
    auto tag = [](const QString &block, const QString &name) {
        const QRegularExpression rx(QStringLiteral("<%1>([^<]*)</%1>").arg(name));
        return rx.match(block).captured(1).trimmed();
    };
    auto gridDrawn = [](const QString &grid) {
        for (const QChar ch : grid) {
            if (ch != QLatin1Char('0') && ch.isLetterOrNumber())
                return true;
        }
        return false;
    };
    auto shapeDrawn = [&](const QString &block) {
        if (gridDrawn(tag(block, QStringLiteral("gridMap"))))
            return true;
        static const QRegularExpression posRx(QStringLiteral("<position[XY]>\\s*(-?\\d+)\\s*</position[XY]>"));
        auto pos = posRx.globalMatch(block);
        while (pos.hasNext()) {
            if (pos.next().captured(1).toInt() != 0)
                return true;
        }
        return false;
    };

    QList<int> ids;
    auto addId = [&](int id) {
        for (int i = 0; i < ids.size(); ++i) {
            if (ids.at(i) == id)
                return;
            if (ids.at(i) > id) {
                ids.insert(i, id);
                return;
            }
        }
        ids.append(id);
    };
    static const QRegularExpression slotRx(
        QStringLiteral("<(FieldDetectionRegion|LineItem|RegionEntranceRegion|RegionExitingRegion|MotionDetectionRegion)[ >].*?</\\1>"),
        QRegularExpression::DotMatchesEverythingOption);
    auto slot = slotRx.globalMatch(x);
    while (slot.hasNext()) {
        const QString block = slot.next().captured(0);
        const bool enabled = tag(block, QStringLiteral("enabled")).compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0;
        if (!enabled && !shapeDrawn(block))
            continue;
        bool ok = false;
        const int id = tag(block, QStringLiteral("id")).toInt(&ok);
        if (ok && id > 0)
            addId(id);
    }
    return ids;
}

// The words Camera settings shows. Motion with only a square grid has no numbers.
inline QString detectionZoneText(const QByteArray &xml)
{
    const QList<int> ids = detectionZoneIds(xml);
    if (!ids.isEmpty()) {
        QStringList numbers;
        for (int id : ids)
            numbers << QString::number(id);
        return QStringLiteral("zones: %1").arg(numbers.join(QStringLiteral(", ")));
    }
    const QRegularExpression rx(QStringLiteral("<gridMap>([^<]*)</gridMap>"));
    const QString grid = rx.match(QString::fromUtf8(xml)).captured(1).trimmed();
    if (grid.isEmpty())
        return QStringLiteral("zones: none");
    for (const QChar ch : grid) {
        if (ch != QLatin1Char('0') && ch.isLetterOrNumber())
            return QStringLiteral("zones: drawn");
    }
    return QStringLiteral("zones: none");
}

// Where an Action-from-another-camera row should read its zones. The picture-rule key is
// recorder-or-camera address, a hash, and a channel. A camera on its own is read on that camera.
// A recorder channel is read on the recorder when that channel's events come from the recorder,
// and on the camera behind it when they come from the camera. needsProxy means the camera's own
// address still has to be looked up.
struct RuleZoneTarget {
    QString ip;
    int port = 80;
    int channel = 0;
    QString place;
    bool needsProxy = false;
    QString recorderIp;
    int recorderPort = 80;
    int recorderChannel = 0;
};

inline RuleZoneTarget ruleZoneTarget(const QString &recordersJson, const QString &key,
                                     const QString &targetSource, const QString &overridesJson)
{
    RuleZoneTarget out;
    const int hash = key.lastIndexOf(QLatin1Char('#'));
    if (hash <= 0)
        return out;
    bool chOk = false;
    const int channel = key.mid(hash + 1).toInt(&chOk);
    const QString host = key.left(hash).section(QLatin1Char(':'), 0, 0).trimmed();
    if (!chOk || host.isEmpty() || channel <= 0)
        return out;

    QString source = targetSource == QLatin1String("recorder") ? QStringLiteral("recorder") : QStringLiteral("camera");
    const QString chosen = QJsonDocument::fromJson(overridesJson.toUtf8()).object()
                               .value(host + QLatin1Char('#') + QString::number(channel)).toString();
    if (chosen == QLatin1String("camera") || chosen == QLatin1String("recorder"))
        source = chosen;

    const QJsonArray list = QJsonDocument::fromJson(recordersJson.toUtf8()).array();
    for (const QJsonValue &rv : list) {
        const QJsonObject rec = rv.toObject();
        if (rec.value(QStringLiteral("kind")).toString() == QLatin1String("rtsp"))
            continue;
        const QString recIp = rec.value(QStringLiteral("ip")).toString().section(QLatin1Char(':'), 0, 0).trimmed();
        if (recIp != host)
            continue;
        int http = rec.value(QStringLiteral("httpPort")).toVariant().toInt();
        if (http <= 0)
            http = 80;
        const QJsonArray cams = rec.value(QStringLiteral("cameras")).toArray();
        out.recorderIp = recIp;
        out.recorderPort = http;
        out.recorderChannel = channel;
        if (cams.size() <= 2) {
            out.ip = recIp;
            out.port = http;
            out.channel = channel;
            out.place = QStringLiteral("camera");
            return out;
        }
        if (source == QLatin1String("recorder")) {
            out.ip = recIp;
            out.port = http;
            out.channel = channel;
            out.place = QStringLiteral("recorder");
            return out;
        }
        out.needsProxy = true;
        return out;
    }
    return RuleZoneTarget();
}

// The camera behind a recorder channel, once its own address is known. An empty address cannot be read.
inline RuleZoneTarget ruleZoneTargetFromProxy(const RuleZoneTarget &need, const QString &cameraIp, int localChannel)
{
    RuleZoneTarget out = need;
    out.needsProxy = false;
    const QString ip = cameraIp.section(QLatin1Char(':'), 0, 0).trimmed();
    if (ip.isEmpty()) {
        out.place.clear();
        out.ip.clear();
        out.channel = 0;
        return out;
    }
    out.ip = ip;
    out.port = 80;
    out.channel = localChannel > 0 ? localChannel : 1;
    out.place = QStringLiteral("camera");
    return out;
}

// Reads a camera's settings, read only, for the "Camera settings" window. Each camera is reached on its own address
// (a camera behind a recorder is found through the recorder's channel list; the recorder is not read). Nothing here
// ever writes to a camera. A section is left out when the camera does not offer it, so old cameras simply show less.
class HikvisionCameraInfo : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

public:
    explicit HikvisionCameraInfo(QObject *parent = nullptr);
    ~HikvisionCameraInfo() override;

    bool busy() const { return m_busy; }

    // Works out the camera list from the saved recorders and emits camerasLoaded(): maps with name, ip, user.
    Q_INVOKABLE void loadCameras(const QString &recordersJson, const QString &configPath);
    // Reads one camera (an address from the list). Emits cameraRead(ip, sections) with a list of
    // {title, rows:[{label, value}], week?: seven days of {from,to},
    //  schedule?:[{label, hours, color, week, year?}], hasYear?: bool, monthName?: string,
    //  year?: twelve months of {name, spans, current}},
    // or readFailed(ip, why).
    Q_INVOKABLE void readCamera(const QString &ip, const QString &user, const QString &password);
    // Reads every camera in the list one after the other. Each finished camera is emitted with overviewRowReady
    // right away, then overviewRead(rows) once with the whole table when the walk finishes. A stopped walk does
    // not emit overviewRead. Each row is {name, ip, audio, light, motion, intrusion, line, model, firmware, error}.
    Q_INVOKABLE void readOverview();
    // Stops a read that is still walking the camera list. The request already in flight is cut off too.
    Q_INVOKABLE void cancelReads();
    // The same data as plain text, for copying.
    Q_INVOKABLE QString sectionsToText(const QVariantList &sections) const;
    // The all-cameras table as text: a header line, then one line per camera, columns separated by tabs so it pastes
    // straight into a spreadsheet.
    Q_INVOKABLE QString overviewToText(const QVariantList &rows) const;
    // Zones that are on for the When camera of an Action from another camera row. key is that row's
    // address and channel. Emits ruleZonesReady. A later read for another camera replaces one still running.
    // zones maps each event name to its zone numbers. place is "camera" or "recorder". ok is false when
    // the device could not be read, and the numbers are then left as they were.
    Q_INVOKABLE void readRuleZones(const QString &key, const QString &recordersJson, const QString &configPath,
                                   const QString &targetSource, const QString &sourceOverrides);

signals:
    void camerasLoaded(const QVariantList &cameras);
    void cameraRead(const QString &ip, const QVariantList &sections);
    void readFailed(const QString &ip, const QString &why);
    void overviewProgress(int done, int total);
    void overviewRowReady(const QVariantMap &row);
    void overviewRead(const QVariantList &rows);
    void ruleZonesReady(const QString &key, const QVariantMap &zones, const QString &place, bool ok);
    void busyChanged();

public:
    struct Cam {
        QString name;
        QString ip;
        int httpPort = 80;
        QString user;
        QString pass;
        // The recorder it sits behind, and its channel numbers there (empty for a camera on its own).
        QString recIp;
        int recPort = 80;
        QString recUser;
        QString recPass;
        QList<int> channels;
        QMap<int, QString> chanNames;     // this camera's own channels
        QMap<int, QString> recChanNames;  // every channel of the recorder, to name the cameras that link to it
        // One entry per lens. local is the camera's own input (1, or 2 for the second lens).
        struct Lens {
            int local = 1;
            int nvrChannel = 0;
            QString name;
        };
        QList<Lens> lenses;
    };

private:
    void startLoad(const QByteArray &json, const QString &configPath);

    QList<Cam> m_cams;
    QString m_configPath;
    bool m_busy = false;
    QThread *m_worker = nullptr;
    QThread *m_loader = nullptr;
    QList<QPointer<QThread>> m_zoneThreads;
    std::atomic<int> m_zoneGen{0};
    bool m_hasPending = false;
    QByteArray m_pendingJson;
    QString m_pendingPath;
};

#endif // HIKVISIONCAMERAINFO_H
