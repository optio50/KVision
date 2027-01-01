#ifndef HIKVISIONEVENTS_H
#define HIKVISIONEVENTS_H

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QMutex>
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
#include <QRecursiveMutex>
#endif
#include <QPair>
#include <QRectF>
#include <QSet>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QTimer>
#include <QVector>

#include <atomic>

#include "eventalert.h"
#include "picturerules.h"

class QNetworkAccessManager;
class QNetworkReply;
class QThread;
class QUrl;

class HikvisionEvents;
class OtherPictureScore;

// Runs the detection-report scan, picture check and log writes off the window thread.
// HikvisionEvents itself stays on the window thread, because the tiles call it and expect an answer at once.
class EventParseWorker : public QObject
{
    Q_OBJECT
public:
    explicit EventParseWorker(HikvisionEvents *owner) : m_owner(owner) {}

public slots:
    void ingest(const QString &ip, const QByteArray &chunk, qulonglong generation);

private:
    HikvisionEvents *m_owner;
};

// Listens to the motion/target events a Hikvision camera streams over HTTP
// (/ISAPI/Event/notification/alertStream) and reports which kind of target
// (human, vehicle, animal) the camera last saw. One connection per camera, shared by
// every tile that shows it. Cameras only send these when their motion detection is on.
class HikvisionEvents : public QObject
{
    Q_OBJECT
    friend class EventParseWorker;

public:
    explicit HikvisionEvents(QObject *parent = nullptr);
    ~HikvisionEvents() override;

    // A tile calls watch() when it starts showing a camera and unwatch() when it stops.
    // A tile opens the connection while it is showing the camera. The detection log holds its own connection,
    // so a camera that leaves the layout, or has its detection frame switched off, is still logged.
    // name and configDir are only used for the detection log (configDir/logs/Detection.log).
    // recorderIp and recorderChannel say where this camera is played back from (the recorder it is
    // behind, or the camera itself), and are written to the detection log so an entry can be opened in
    // playback later.
    Q_INVOKABLE void watch(const QString &ip, int httpPort, const QString &user, const QString &pass,
                           const QString &name = QString(), const QString &configDir = QString(),
                           const QString &recorderIp = QString(), int recorderChannel = 0,
                           bool recorderMode = false);
    Q_INVOKABLE void unwatch(const QString &ip);
    // The detection log's own hold on a camera. A tile unwatch does not release it.
    void holdForLog(const QString &ip, int httpPort, const QString &user, const QString &pass,
                    const QString &name = QString(), const QString &configDir = QString(),
                    const QString &recorderIp = QString(), int recorderChannel = 0, bool recorderMode = false);
    void releaseForLog(const QString &ip);

    // For a connection to a recorder (recorderMode): the name and address of each camera behind it, as a
    // JSON object {"17": {"name": "Camera 17", "ip": "10.0.0.17"}, ...}. The detection log uses it
    // so a report for any channel is written under that camera, whether or not a tile shows it.
    Q_INVOKABLE void setChannelInfo(const QString &ip, const QString &json);
    // For a camera with more than one lens (one address, several channels), which recorder channel and name each of
    // the camera's own channels is, as JSON: {"1": {"name": "...", "channel": 14}, "2": {...}}. A report from the
    // camera's own stream names its own channel, and this turns it into the right camera for the detection log.
    Q_INVOKABLE void setLensInfo(const QString &ip, const QString &json);
    // A PTZ lens has started to follow a target the other lens named (target is human, vehicle, animal or other).
    // Writes a "Tracking" line to the detection log and keeps four snapshots of the PTZ lens. The first is asked for
    // when the other lens names a target, while this lens is still parked, and that picture is kept with the line.
    // The other three are one second apart after the line. If that parked still is missing, the first is asked for
    // with the line. The log window offers them with the line. The event parser calls this, so the background logger
    // records the follow while the window is closed. The line is written before the camera has answered, so a window
    // that closes while those replies are still out waits for them. lensChannel is the camera's own channel of the
    // PTZ lens. Only for a camera on its own connection; ignored if the same lens was logged in the last 10 seconds.
    Q_INVOKABLE void logTracking(const QString &ip, const QString &target, int lensChannel);

    // Which kinds of report may show a frame and be logged. kinds is a comma list of: motion, line,
    // intrusion, enter, exit, other (smart events not listed here). An empty list allows nothing.
    Q_INVOKABLE void setAllowedKinds(const QString &kinds);
    // Which targets may show a frame and be logged: a comma list of human, vehicle, animal, other.
    Q_INVOKABLE void setAllowedTargets(const QString &targets);
    // Motion reports that name no target (a camera whose motion detection is not a smart event, so it cannot tell a person
    // from a car): whether each movement is written to the detection log (one line when it starts, then none until the
    // camera has been still for a few seconds), and whether it shows a frame on the tile. Both are off by default.
    Q_INVOKABLE void setUnlabelledMotion(bool log, bool frame);
    // Face reports bring no picture. When save is on, a still is taken as soon as a face is reported, then one second
    // and three seconds later, and only while that same visit is still being reported. Off until switched on. The
    // tile's "Face detection" tick does not change this.
    Q_INVOKABLE void setFacePicture(bool save);
    // Rows from Settings: when one camera reports a ticked event, ask another camera for one picture.
    // JSON [{"from":"recorder#channel","to":["recorder#channel"],"audio":[],"flash":[],"kinds":["Line crossing"]}].
    // An older row stores "to" as one camera. Empty asks for nothing.
    // The window and the background logger both call this with the same saved list.
    Q_INVOKABLE void setPictureRules(const QString &json);
    // Where each camera behind a recorder gets its reports from. overridesJson is {"<recorderIp>#<channel>": "camera" | "recorder"};
    // a camera not in it uses defaultSource. A camera's own connection and the recorder's connection both carry its reports, so
    // each ignores the cameras that are meant to come from the other, and nothing is logged twice. A camera that is its own
    // recorder (a standalone camera) is not affected.
    Q_INVOKABLE void setChannelSources(const QString &overridesJson, const QString &defaultSource);
    // Health of every connection, for the background logger's status file: a list of maps with ip, name, open (a
    // stream is up and data has arrived on it), lastDataMs (ms since 1970, 0 if never), failures, authFailed, unsupported.
    QVariantList connectionStates() const;
    // How many event pictures are kept for each camera (the newest ones). Older ones are deleted at once.
    Q_INVOKABLE void setMaxPictures(int count);
    // A tile calls this when it shows a detection frame, so logs/Frames.log records what was on screen.
    // name is the camera name the tile shows; without it the connection's name is used.
    Q_INVOKABLE void logFrame(const QString &ip, const QString &text, int tile, const QString &name = QString());
    // Newest-first entries from logs/Detection.log, skipping the first `skip`. Each entry is a map with
    // time, epochMs, target, kind, camera, ip, recorderIp, channel and received (empty unless the report
    // was read late). recorderIp is empty for lines without a recorder. The result
    // also says whether older entries remain. Reads from the end of the file, so it stays quick when the
    // log is large.
    // filterIp limits the entries to one camera address (empty for all); skip then counts only those.
    // The line, intrusion, entrance, exit and other smart events the detection log holds for one camera of a recorder
    // between two moments (milliseconds since 1970, this computer's local time as the log is written), as a list of
    // {startTime, endTime, kind} with kind line, intrusion, enter, exit or other. Plain motion and tracking lines are
    // left out. Used to draw what the camera reported on a playback timeline where the recorder saved less.
    // Copies a saved picture to another file (an existing file there is replaced) and returns true when it worked. Used to
    // save the picture on screen in the snapshot folder.
    // Whether a saved picture already carries the camera's own red frame on the target rectangle (x, y, width, height as
    // 0..1 of the picture): 1 yes, 0 no, -1 cannot tell (no picture, or the rectangle is too small to judge). The picture
    // viewer draws its own box and zone only where this says 0.
    Q_INVOKABLE int pictureHasFrame(const QString &path, double x, double y, double w, double h) const;
    Q_INVOKABLE bool copyPicture(const QString &fromPath, const QString &toPath) const;
    Q_INVOKABLE QVariantList logEventsBetween(const QString &recorderIp, int channel, qint64 startMs, qint64 endMs, const QString &configDir) const;
    // fromMs and toMs (milliseconds since 1970, 0 = no limit) limit the entries to a time range, target to some of human,
    // vehicle, animal or other (a comma-separated list; empty = all), and kinds is a list of the log's words for the type of event (such as
    // "Line crossing,Intrusion"; empty = every kind except plain labelled Motion). When any
    // filter is used the whole range is read and the result also carries "total", the number of matching entries.
    Q_INVOKABLE QVariantMap readDetections(int skip, int count, const QString &configDir, const QString &filterIp = QString(),
                                           qint64 fromMs = 0, qint64 toMs = 0, const QString &target = QString(), const QString &kinds = QString(),
                                           const QString &hideTargets = QString(), const QString &hideKinds = QString()) const;
    // The zone to draw on an event picture. poly is the corners the alert named (x, y, x, y... of the picture).
    // When those are only the start of the region saved on the camera, the saved region is returned. Otherwise poly.
    Q_INVOKABLE QVariantList completedZoneFor(const QString &ip, const QString &recorderIp, int channel, const QString &kind,
                                              const QString &source, int zone, const QVariantList &poly) const;
    // hideTargets and hideKinds are the opposite of target and kinds: lists of what to leave out. hideTargets takes
    // human, vehicle, animal, other and unnamed (motion that named no target, written as "Object detected, Motion");
    // hideKinds takes the log's words for the type, like kinds.
    // What the newest event picture from a camera showed: a map with state ("on" if the picture carries the red
    // target frame, "off" if the camera sent a clean picture, empty if none has been seen since KVision started)
    // and time. address is the camera's own address. The picture is only looked at, never kept.
    Q_INVOKABLE QVariantMap pictureFrames(const QString &address) const;
    // The same answer taken from the newest pictures already saved for the camera (found through the detection log, so
    // it works straight after KVision starts): state "on" or "off" as above, and time as a full date and time. Only line,
    // area and intrusion events that name a rectangle can be judged. Empty if none of the saved pictures can be.
    Q_INVOKABLE QVariantMap savedPictureFrames(const QString &address, const QString &configDir) const;
    // The saved picture for a camera address at a moment (seconds since 1970), or an empty string if there is none.
    // The detection log entries carry this as "picture" already; this is for anything else that wants one.
    // A camera with more than one lens (one address, several channels) keeps each lens's pictures apart: lens is the
    // recorder channel of the lens, and the name becomes <address>_ch<lens>_<secs>.jpg. 0 means an ordinary camera.
    // kind (the log's word for the event, such as "Line crossing") is added to the name, so events of different kinds in
    // the same second keep their own pictures: <address>_ch14_<secs>-linecrossing.jpg. Empty for none.
    static QString picturePath(const QString &configDir, const QString &address, qint64 secs, int lens = 0, const QString &kind = QString());
    static QString pictureKey(const QString &address, int lens);

signals:
    // targetType is what the camera reported: "human", "vehicle", "animal" or "other".
    // source says what kind of report it was: MOTION for a labelled motion report, or LINE, INTRUSION,
    // ENTER or EXIT for a smart event.
    // channel is the channel number in the report. For a camera behind a recorder that streams its own
    // events it is 1, and for a recorder connection it is the recorder channel; a tile matches on both.
    void targetDetected(const QString &ip, const QString &targetType, const QString &source, int channel);
    // A motion report with no target type. Some cameras send the type only once per target, so a
    // tile uses these to keep a frame it is already showing alive.
    void motionDetected(const QString &ip, int channel);
    // A PTZ camera leaves its park position (preset) to follow a target the other lens saw, or comes back to it. channel
    // is the camera's own channel of the PTZ lens. tracking is true when it leaves and false when it is back.
    void trackingChanged(const QString &ip, int channel, bool tracking);
    // The PTZ lens reported where it points (about once a second while it moves). A tile treats a
    // recent one of these, with a fresh target from the other lens, as a follow already under way.
    void ptzMoved(const QString &ip, int channel);
    // The connection failed and will not be retried until a tile watches again.
    void listenFailed(const QString &ip, const QString &message);
    // A camera's saved line or area was read. An open event picture asks again for the zone it draws.
    void zoneRulesReady();

private:
    struct Conn {
        QString ip;
        int httpPort = 80;
        QString user;
        QString pass;
        QString name;
        QString recIp;      // recorder this camera is played back from
        int recChannel = 0; // and its channel there
        bool recorderMode = false; // this connection is to a recorder, and its reports name the channel
        struct ChanInfo { QString name; QString ip; };
        QHash<int, ChanInfo> chanInfo;
        struct Lens { QString name; int channel = 0; };
        QHash<int, Lens> lens; // a multi-lens camera on its own connection: its own channel -> camera name and recorder channel
        int watchers = 0;       // tiles showing this camera
        bool logHold = false;   // the detection log keeps the stream even when no tile shows the camera
        int failures = 0;
        bool authFailed = false; // the camera refused our login: never try again in this session
        bool streamAccepted = false; // the detection stream answered 200, so a zone page may be sent
        QNetworkReply *reply = nullptr;
        QByteArray buffer;   // only the worker's copy is used; the window thread does not parse it
        int jsonScanned = 0; // how much of the buffer has been searched for PTZ JSON messages already
        int faceJsonScanned = 0; // how much has been searched for a G3 faceCapture object
        bool pendingFace = false; // a faceCapture was logged and its JPEGs may still be arriving
        QString pendingFaceTime; // that capture's camera time, so a repeat of it is not logged again
        int pendingFaceChannel = 0;
        int facePicFrom = 0; // buffer index where those JPEGs start
        bool faceSavedScene = false; // the wide shot was kept
        bool faceSavedBody = false; // the face or full-body capture was kept
        qulonglong generation = 1; // bumped each time the stream is opened, so a late chunk is not parsed into the new one
        QTimer *retry = nullptr;
        QTimer *watchdog = nullptr; // fires when nothing has arrived for too long: a stalled stream is reopened
        qint64 openedMs = 0;        // when the stream was last opened
        qint64 lastDataMs = 0;      // when anything (an event or a heartbeat) last arrived
        bool unsupported = false;   // the device has no event stream (HTTP 404/405/501): quiet until m_noStreamUntil
        // The target rectangle (0..1) of the last smart event, waiting for the picture that follows it.
        bool pendingValid = false;  // a picture is expected after the last smart event
        bool pendingHasRect = false; // and the event named where the target is
        QRectF pendingRect;
        QString pendingAddress;
        QString pendingKind;         // what the event was, for the picture's file name
        int pendingLens = 0;         // the lens's recorder channel when the camera has more than one, else 0
        qint64 pendingSecs = 0;      // the event's time, which names the saved picture
        bool pictureRefused = false; // the recorder refused the login for a picture: never ask again this session
        int pictureFetches = 0;      // picture downloads in progress
        int snapshotFetches = 0;     // of those, snapshots KVision asked the camera to take
        // A dual-lens PTZ follow, kept on the worker's copy of the connection. The moving lens leaves its park
        // preset, and the other lens has named a target. One Tracking line per follow. Not copied out of the worker.
        struct LensFollow {
            bool tracking = false;
            bool logged = false;
            qint64 trackingAt = 0;
            qint64 movedAt = 0;
            qint64 parkedAt = 0;
            bool returnSlew = false;
            QString siblingType;
            qint64 siblingAt = 0;
            qint64 parkedShotAt = 0;   // when a still of this parked view was asked for (ms)
            qint64 parkedShotSecs = 0; // the second that request was asked for, so the reply is filed with the Tracking line
        };
        QHash<int, LensFollow> follow; // this lens's own channel -> its follow
    };
    struct PictureVerdict {
        bool on = false;
        QDateTime when;
    };

    void open(const QString &ip);
    // Opens the stream when this connection has none. `lock` is the caller's m_mu lock; it is released if open() runs.
    void ensureOpen(Conn *c, const QString &ip, const QString &name, const QString &recorderIp,
                    int recorderChannel, QMutexLocker &lock);
    // Devices that answered 404/405/501, remembered in the log folder so a later start stays quiet.
    void loadNoStreamNoted();
    void storeNoStreamNoted() const;
    void onReadyRead(const QString &ip);
    // The scan, picture check and log writes. Runs on the worker thread only.
    void parseIncoming(const QString &ip, const QByteArray &chunk, qulonglong generation);
    // Copies the connection and the filter settings under the lock, for one chunk. False if this generation is finished.
    bool loadSnap(const QString &ip, qulonglong generation, Conn *meta);
    QString logDirectory() const;
    void onFinished(const QString &ip, QNetworkReply *reply);
    void close(const QString &ip);
    // The other lens named a target. A lens that is already following, or already moving, may log that follow.
    void noteSiblingTarget(Conn *slot, const QString &ip, int channel, const QString &target);
    void notePtzLeave(Conn *slot, const QString &ip, int channel, bool leave);
    void notePtzMoved(Conn *slot, const QString &ip, int channel);
    void showFollow(Conn *slot, const QString &ip, int channel);
    // ruleKind is the picture-rule tick when it is not the log word. The ask still runs when the line is not written.
    void logDetection(const Conn *c, const QString &target, const QString &kind, const QString &cameraTime, int eventChannel,
                      const QString &where = QString(), const QString &ruleKind = QString());
    // An Other event that will have a picture. The line is written after the score, or as Other if the picture
    // does not arrive. The ask for another camera still runs now.
    struct OtherHold {
        bool stale = false;
        QString when;
        QString late;
        QString target;
        QString kind;
        QString name;
        QString address;
        QString recorder;
        QString where;
        QString via;
        bool reclassified = false;
        double score = -1;
        QString pictureAddress;
        int pictureLens = 0;
        qint64 pictureSecs = 0;
        bool hasRect = false;
        QRectF rect;
        bool trackingWindow = false;
        bool scoring = false;
        bool written = false;
        int scoreId = 0;
        int pending = 0;
        int shots = 0;
        QStringList emptyPaths;
        QStringList finishedPaths;
        QHash<int, QString> scorePaths;
        qint64 holdSinceMs = 0;
        QString eventKey; // picture-rule source, so the recording grab can find this line
        qint64 eventSecs = 0;
    };
    OtherHold makeHold(const Conn *c, const QString &target, const QString &kind, const QString &cameraTime,
                       int eventChannel, const QString &where, bool trackingWindow, qint64 pictureSecs);
    bool beginOtherHold(Conn *c, const QString &target, const QString &kind, const QString &cameraTime,
                        int eventChannel, const QString &where, const QString &ruleKind,
                        bool trackingWindow, qint64 pictureSecs);
    void writeHold(const OtherHold &hold);
    void noteOtherPicture(const QString &address, int lens, const QString &kind, qint64 secs, const QString &path);
    void finishOtherScore(int id, const QString &target, double score, bool failed);
    void dropUnscoredPicture(const QString &path, const QString &address, int lens);
    void expireOtherHolds();
    void armOtherTimer();
    // What the camera said about where a smart event happened: "box x/y/w/h zone N poly x/y/x/y/..." (all 0..1 of the picture),
    // the last item of a log line. Empty when the event names nothing. The alert often stops at four corners;
    // completeZoneWhere puts the rest of the saved rule on the line when it has been read.
    static QString eventWhere(const QString &body);
    QString completeZoneWhere(const QString &ip, int channel, const QString &kind, const QString &where) const;
    // The detection stream has been accepted, so the zone pages may start.
    void noteStreamAccepted(const QString &ip, QNetworkReply *reply, bool allowMissingStatus);
    // Reads the saved line and area rules once for a camera connection (not a recorder's whole channel list).
    void fetchZoneRules(const QString &ip);
    void onZoneRules(QNetworkReply *reply);
    // Which device and channel hold the rule for a logged event. A camera behind a recorder keeps its rule on its own channel.
    void zoneDevice(const QString &ip, const QString &recorderIp, int channel, const QString &source,
                    QString *deviceIp, int *ruleChannel) const;
    QVector<double> savedZone(const QString &deviceIp, int ruleChannel, const QString &kind, int zone) const;
    // Looks for the picture that follows an event in `data`, and records whether it carries the target frame.
    // Returns true if a whole picture was there (so the event is done with).
    bool judgePicture(Conn *c, const QByteArray &data);
    // Remembers the target rectangle an event names, so the picture that follows it can be judged.
    // A "facedetection" report: logged, and a label shown on the tile (it has no box to frame). It brings no picture.
    // When face pictures are on, stills are taken from later reports of the same visit (see handleFace).
    void handleFace(Conn *c, const QString &ip, const QString &body, const QString &cameraTime, int eventChannel);
    // A G3 faceCapture JSON alert: one finished capture, logged like Face detection, with the wide
    // shot and the camera's face or full-body JPEG kept from the bytes that follow it.
    void handleFaceCapture(Conn *c, const QString &ip, const FaceCaptureEvent &face);
    void takeFaceCapturePictures(Conn *c, int limit);
    void notePictureRect(Conn *c, const QString &body, int eventChannel, const QString &cameraTime, const QString &kind);
    // A recorder sends a link to the picture instead of the picture. The picture is already stored, so it is
    // fetched after a snapshot KVision asks the camera to take. One try, and only from the connection's own address.
    void fetchPicture(const QString &ip, const QUrl &url, const QString &address, int lens, const QString &kind, qint64 secs, bool hasRect, const QRectF &rect);
    bool rememberStoredPicture(const QString &ip, const QUrl &url, const QString &address, int lens, const QString &kind, qint64 secs, bool hasRect, const QRectF &rect);
    void releaseStoredPictures();
    void pumpStoredPictures();
    // Caller holds m_mu. True when a snapshot for this camera is downloading or waiting to.
    bool snapshotIsWaiting(const QString &ip) const;
    void customEvent(QEvent *event) override;
    void judgeJpeg(const QString &address, bool hasRect, const QRectF &rect, const QByteArray &jpeg);
    void savePicture(const QString &address, int lens, const QString &kind, qint64 secs, const QByteArray &jpeg,
                     int shotIndex = 1);
    void takeSnapshot(const QString &ip, int cameraChannel, qint64 secs, const QString &kind = QString());
    // After a detection line is written. A matching rule asks the other camera once per visit.
    // zone is the report's zone, or 0 when it names none. A tick with no zone still matches.
    void maybeAskPicture(const Conn *c, const QString &kind, const QString &cameraTime, int eventChannel, int zone = 0);
    QString eventPictureKey(const Conn *c, int eventChannel) const;
    void enqueueAsked(const QString &targetKey, qint64 secs, const QString &sourceKey, const QString &sourceKind);
    // The camera's own warning sound, or its flashing light. The light is the right-click command. One try.
    void triggerCameraAlarm(const QString &ip, int httpPort, const QString &user, const QString &pass, bool audio,
                            const QString &fromKey = QString(), const QString &kind = QString(),
                            const QString &targetKey = QString());
    void logPictureRule(const QString &action, const QString &fromKey, const QString &kind, const QString &targetKey);
    // Caller holds m_mu. The open connections a rule can ask for a picture.
    QVector<PictureConn> pictureConns() const;
    // A posted snapshot has been handed to the queue, or sent. Clears the "waiting" mark for that camera.
    void noteSnapshotDelivered(const QString &ip);
    void rememberAskedPicture(const QString &address, int lens, qint64 secs, const QString &fileKind,
                              const QString &sourceKey, const QString &sourceKind, const QString &name,
                              int shotIndex = 1);
    // A snapshot that could not be asked for yet (two snapshot downloads were already in progress). A tracking
    // snapshot is queued, not dropped: the log line is already written, and it has to get its picture.
    // A picture the recorder is only storing does not take this slot.
    struct SnapJob {
        QString ip;
        int cameraChannel = 0;
        QString playbackIp; // the device that holds the recording; empty uses the camera
        int playbackChannel = 0;
        qint64 secs = 0;
        QString kind;
        int tries = 0;
        int playbackTries = 0;
        QString askedSourceKey; // the detecting camera, when this still was asked for by a rule
        QString askedKind;      // the log word of that event, so the line can find the file
        QString askedName;      // the camera that took the picture, for the caption
        QString playbackUser;   // login for the recording, kept so the read can finish after the stream closes
        QString playbackPass;
        QString pictureAddress; // file name for that still, captured with the login
        int pictureLens = 0;
    };
    // A picture the recorder named with a link. Kept until the snapshot KVision asks for has been sent.
    struct StoredPicture {
        QString ip;
        QString url;
        QString address;
        int lens = 0;
        QString kind;
        qint64 secs = 0;
        bool hasRect = false;
        QRectF rect;
    };
    // A still asked for while the PTZ lens is parked, held until the Tracking line claims it. Keyed by
    // ip, the lens's own channel, and the second it was asked for. Not written to disk on its own.
    struct ParkedStill {
        QByteArray jpeg;
        QString address;
        int lens = 0;
        qint64 claimSecs = 0; // the Tracking line's second, once that line is written
        bool inFlight = false;
        bool counted = false; // claimSecs was set while the download was still out, so quit waits for it
    };
    void rememberParkedStill(const QString &ip, int channel, qint64 secs, const QString &address, int lens);
    void claimParkedStill(const QString &ip, int channel, qint64 askedSecs, qint64 lineSecs);
    void enqueueSnapshot(const SnapJob &job);
    void beginEarlierPicture(const SnapJob &job);
    void openEarlierPicture(const SnapJob &job);
    // True when the detecting event was written as Human, Vehicle, or Animal. An unwritten line stays false.
    bool pictureRuleEventNamed(const QString &sourceKey, qint64 secs, const QString &kind) const;
    // Caller holds m_mu. The login for the device that holds the recording.
    bool recordingLogin(const QString &playIp, QString *user, QString *pass) const;
    void issueSnapshot(const SnapJob &job, const QString &user, const QString &pass, int httpPort,
                       const QString &address, int lens);
    void issueStoredPicture(const StoredPicture &job, const QString &user, const QString &pass);
    void pumpSnapshotQueue();
    // Called as the process is leaving. Waits until tracking snapshots already asked for are on disk.
    void drainSnapshots();
    // An event type KVision has no kind for (a face event, "duration", ...): one line in logs/OtherEvents.log with the
    // raw type name and the start of the camera's message, so unknown events can be seen. Throttled: a line is written
    // when the state of that event changes, and at most every ten minutes while it stays the same.
    void logOtherEvent(const Conn *c, const QString &type, const QString &state, const QString &cameraTime, int eventChannel,
                       const QString &body);
    static constexpr qint64 kMotionQuietMs = 10000; // a movement that has been still this long is over; the next starts a new log line
    // A labelled motion report (human, vehicle, animal, other) gets a still picture, at most once per kMotionPictureGapMs for
    // each camera, so a constant stream of reports cannot fill the disk. These pictures have their own, smaller limit (a
    // quarter of the "pictures per camera" setting) so they cannot push a camera's smart-event pictures out. Face stills
    // (up to three a visit) share that smaller limit.
    static constexpr qint64 kMotionPictureGapMs = 30000;
    QHash<QString, qint64> m_motionPictureAt; // "ip|channel" -> when the last one was taken (ms)
    bool sourceAllowed(const Conn *c, int eventChannel) const;
    QHash<QString, QString> m_sourceOverrides; // "recorderIp#channel" -> "camera" or "recorder"
    QString m_defaultSource = QStringLiteral("camera");
    QHash<QString, qint64> m_motionSeen; // "ip|channel" -> when an unlabelled motion report last arrived (ms). Face uses "ip|face|channel".
    // One face visit, on the worker only (the same thread as m_motionSeen). The later stills are taken from later
    // reports, not from a timer, so a visit that stops being reported does not get a picture of a later moment.
    struct FaceRun {
        qint64 startMs = 0;
        qint64 baseSecs = 0; // the first report's second; the stills are named from this so the log line finds them
        bool shot1 = false;
        bool shot3 = false;
    };
    QHash<QString, FaceRun> m_faceRuns; // same key as the face entry in m_motionSeen
    bool m_logUnlabelledMotion = false;
    bool m_frameUnlabelledMotion = false;
    bool m_pictureFaceDetection = false;
    QVector<PictureRule> m_pictureRules;
    QVector<PictureRule> m_wPictureRules; // copied for the worker with the other filters
    QHash<QString, qint64> m_askedAt; // worker only: "from|kind|to" -> when that visit last asked (ms)
    QHash<QString, bool> m_eventNamed; // under m_logMu: source, second, and kind -> the line was named
    QSet<QString> m_askedMissed; // a target with no open connection, warned once per run
    QHash<QString, QPair<QString, qint64>> m_otherSeen; // "ip|channel|type" -> last state logged and when (ms)
    QHash<QString, qint64> m_lastTrack; // when a lens last logged a track (ms), to ignore a second tile of the same camera
    QList<SnapJob> m_snapQueue;
    QHash<QString, int> m_snapshotsPosted; // a snapshot is posted and has not been sent yet, so a stored picture waits
    QList<StoredPicture> m_storedPictures;
    int m_storedHold = 0; // chunks still being read; their stored pictures wait until this is zero
    bool m_storedReleasePosted = false;
    bool m_storedPump = false;
    QHash<QString, ParkedStill> m_parkedStills; // "ip#channel#secs" -> a parked still not yet filed with a line
    QHash<QString, qint64> m_parkedLatest;      // "ip#channel" -> the second of the still this stay is waiting on
    int m_trackingInFlight = 0;     // tracking snapshot downloads whose JPEG is not saved yet
    qint64 m_snapshotsUntilMs = 0;  // the last tracking snapshot of a follow is asked for at this time
    bool m_snapshotPump = false;
    int pictureLens(const Conn *c, int eventChannel) const;
    // Keeps the newest m_maxPictures pictures of each camera in logs/pictures (or of one camera) and deletes the older ones.
    void prunePictures(const QString &dirPath, const QString &key);
    void pruneCamera(const QString &dirPath, const QString &key, bool force);
    QHash<QString, int> m_pictureCount; // camera or lens key -> pictures on disk, as far as is known; absent until the first listing
    QString cameraAddress(const Conn *c, int eventChannel) const;

    QNetworkAccessManager *m_net = nullptr;
    // Saved zone corners, keyed by "address\\nchannel\\nkind\\nzone". Filled by a read of the camera's rule pages.
    QHash<QString, QVector<double>> m_zoneRules;
    QSet<QString> m_zoneAsked; // a rule page already requested this session, so a reconnect does not ask again
    mutable QMutex m_zoneMu;

    int m_maxPictures = 100;
    QHash<QString, Conn *> m_conns;
    QThread *m_thread = nullptr;
    EventParseWorker *m_worker = nullptr;
    OtherPictureScore *m_other = nullptr;
    QTimer *m_otherTimer = nullptr;
    QVector<OtherHold> m_otherHolds;
    QMutex m_otherMu;
    int m_otherNext = 1;
    bool m_otherClosed = false;
    std::atomic<bool> m_stopping{false};
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    mutable QRecursiveMutex m_mu; // connection fields the worker copies, and the filter settings
#else
    mutable QMutex m_mu{QMutex::Recursive}; // connection fields the worker copies, and the filter settings
#endif
    mutable QMutex m_logMu;       // Detection.log, Frames.log and OtherEvents.log
    mutable QMutex m_pictureMu;   // m_pictures
    QHash<QString, Conn> m_parse; // worker thread only: the half-read report and its picture
    // Filled on the worker at the start of each chunk, from a locked copy. The window thread never reads these.
    QSet<QString> m_wKinds;
    QSet<QString> m_wTargets;
    QHash<QString, QString> m_wOverrides;
    QString m_wDefaultSource = QStringLiteral("camera");
    bool m_wLogMotion = false;
    bool m_wFrameMotion = false;
    bool m_wFacePicture = false;
    QString m_wLogDir;
    int m_wMaxPictures = 100;
    // A device that answered 404, 405 or 501. Kept here, not only on the connection, because the connection is
    // thrown away when its last watcher leaves (a tile stops, or the logger rebuilds its plan) and a new one would
    // otherwise ask again at once and repeat the warning. until is milliseconds since 1970; one more try after that.
    QHash<QString, qint64> m_noStreamUntil;
    QSet<QString> m_noStreamNoted; // already told the user, until the device starts offering events
    bool m_noStreamLoaded = false;
    QSet<QString> m_allowedKinds{QStringLiteral("motion"), QStringLiteral("line"), QStringLiteral("intrusion"),
                                 QStringLiteral("enter"), QStringLiteral("exit"), QStringLiteral("face"), QStringLiteral("other")};
    QSet<QString> m_allowedTargets{QStringLiteral("human"), QStringLiteral("vehicle"), QStringLiteral("animal"),
                                   QStringLiteral("other")};
    QHash<QString, PictureVerdict> m_pictures; // by camera address
    QString m_logDir; // where Detection.log is written; empty until a tile gives the config directory
};

#endif // HIKVISIONEVENTS_H
