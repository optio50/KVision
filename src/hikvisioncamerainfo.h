#ifndef HIKVISIONCAMERAINFO_H
#define HIKVISIONCAMERAINFO_H

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QObject>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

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

signals:
    void camerasLoaded(const QVariantList &cameras);
    void cameraRead(const QString &ip, const QVariantList &sections);
    void readFailed(const QString &ip, const QString &why);
    void overviewProgress(int done, int total);
    void overviewRowReady(const QVariantMap &row);
    void overviewRead(const QVariantList &rows);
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
    bool m_hasPending = false;
    QByteArray m_pendingJson;
    QString m_pendingPath;
};

#endif // HIKVISIONCAMERAINFO_H
