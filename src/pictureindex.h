#ifndef PICTUREINDEX_H
#define PICTUREINDEX_H

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>

#include <atomic>
#include <memory>

// A saved description of one picture. The words of a search are not stored.
// file:<name> is a saved event picture. file:<name>#crop is the target crop
// when the log line has a box. nvr:<ip>:<channel>:<timeMs>:<kind> is a picture
// Smart search downloaded, with #crop when that hit has a separate crop.
struct PictureBox {
    double x = 0;
    double y = 0;
    double w = 0;
    double h = 0;
};

QString pictureFileKey(const QString &fileName, bool crop);
QString pictureNvrKey(const QString &ip, int channel, qint64 timeMs, const QString &kind, bool crop);

// The first automatic pass waits one minute. Each later pass waits fifteen
// minutes. There is no 3:00 run.
constexpr int kPictureIndexFirstWaitMs = 60 * 1000;
constexpr int kPictureIndexGapMs = 15 * 60 * 1000;
// One pass describes this many pictures. A crop is described with its picture
// and does not count as another picture. A by-hand run uses 0, which means no cap.
constexpr int kPictureIndexPassCap = 200;

int pictureIndexWaitMs(bool first);

// Installer text for the update window. A carriage return rewrites the line
// being written. A build percentage replaces the previous percentage.
void foldAppOutput(QStringList *lines, QString *pending, bool *carriage, const QString &chunk);
QString appOutputText(const QStringList &lines, const QString &pending);

// A pass starts only when nothing else is using natural language picture search.
bool pictureIndexPassMayStart(bool running, bool updating, bool searchBusy);

// A picture that still needs a description. Newest file time goes first.
// A file with no time sorts after files that have one.
struct PicturePassChoice {
    QString name;
    qint64 timeMs = 0;
    bool needsWhole = false;
    bool needsCrop = false;
};

// cap of 0 or less keeps every picture that still needs a description.
QVector<PicturePassChoice> pictureIndexPassFiles(QVector<PicturePassChoice> files, int cap);

// file: keys whose picture is gone, and nvr: keys older than eight days.
QStringList pictureIndexDroppedKeys(const QStringList &keys, const QSet<QString> &fileNames, qint64 nowMs);

// Built-in model. The installer writes the chosen name in picture-model, beside
// the settings file. A missing file, or any other text, uses this name.
// Descriptions belong to that model. A file from another model is left unread.
inline QString pictureIndexModel()
{
    return QStringLiteral("ViT-B-16-SigLIP2__webli");
}

QString pictureIndexModelIn(const QString &configDir);

bool pictureIndexWrite(const QString &path, const QHash<QString, QVector<float>> &rows);
bool pictureIndexRead(const QString &path, QHash<QString, QVector<float>> *rows);

// File name to the box on that log line. Both the plain name and the _ch name
// are recorded, because a multi-lens camera uses the channel in the file name.
QHash<QString, PictureBox> pictureBoxesFromLog(const QString &logText, const QString &configDir);

// The inode from one /proc/net/tcp line when it is 127.0.0.1 port 3003 listening.
// Empty when the line is something else.
QString pictureServiceInode(const QString &line);

// file: keys for a whole saved picture. A target crop and a recorder download
// are left out, so each saved file is searched once.
QStringList indexedSavedPictureKeys(const QStringList &keys);

// One entry for the whole picture and one for the rectangle when that
// description exists. A missing score is left out.
struct SavedSearchView {
    double score = 0;
    bool rectangle = false;
};

inline QVector<SavedSearchView> savedSearchViews(bool wholeOk, double whole, bool cropOk, double crop)
{
    QVector<SavedSearchView> views;
    if (wholeOk)
        views.append(SavedSearchView{whole, false});
    if (cropOk)
        views.append(SavedSearchView{crop, true});
    return views;
}

// Milliseconds since 1970 from a saved picture file name, or 0.
qint64 savedPictureFileMs(const QString &fileName);

// address[_chN]_seconds, without the event type. A file and its log line share this.
QString savedPictureStem(const QString &fileName);

// What the detection log says about a saved picture, keyed by file name.
struct SavedPictureFacts {
    QString cameraName;
    QString kind;
    QString detail;
    qint64 timeMs = 0;
    QString recorderIp;
    int channel = 0;
};

QHash<QString, SavedPictureFacts> pictureFactsFromLog(const QString &logText, const QString &configDir);

// A line to print while pictures are being described. Empty until thirty
// seconds have passed. The line says which picture is being described.
QString pictureIndexHeartbeat(qint64 elapsedMs, int at, int total);

struct PictureStore;

// Describes saved event pictures, and keeps descriptions Find can reuse.
// The regular pass and the Settings button do not ask a recorder.
class PictureIndex : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(QString note READ note NOTIFY noteChanged)
    Q_PROPERTY(bool updating READ updating NOTIFY updatingChanged)
    Q_PROPERTY(bool upscaylInstalled READ upscaylInstalled NOTIFY toolsChanged)
    Q_PROPERTY(bool pictureServiceInstalled READ pictureServiceInstalled NOTIFY toolsChanged)
    Q_PROPERTY(bool otherScoreInstalled READ otherScoreInstalled NOTIFY toolsChanged)
    Q_PROPERTY(bool yoloLiveInstalled READ yoloLiveInstalled NOTIFY toolsChanged)
    Q_PROPERTY(bool canUpdateTools READ canUpdateTools NOTIFY toolsChanged)
    Q_PROPERTY(QString updatingTool READ updatingTool NOTIFY updatingChanged)
    Q_PROPERTY(bool removePasswordWaiting READ removePasswordWaiting NOTIFY removePasswordWaitingChanged)
    Q_PROPERTY(QString removePasswordTool READ removePasswordTool NOTIFY removePasswordNeeded)
    Q_PROPERTY(QString toolLog READ toolLog NOTIFY toolLogChanged)
    Q_PROPERTY(bool appUpdating READ appUpdating NOTIFY appUpdatingChanged)
    Q_PROPERTY(QString appLog READ appLog NOTIFY appLogChanged)
    Q_PROPERTY(bool appPasswordWaiting READ appPasswordWaiting NOTIFY appPasswordWaitingChanged)

public:
    explicit PictureIndex(QObject *parent = nullptr);
    ~PictureIndex() override;

    void setConfigFile(const QString &path);
    // The model AI search and the picture index ask for.
    QString modelName() const;
    void startScheduler();

    Q_INVOKABLE void indexNow();
    // True while AI search is describing pictures. The regular pass waits.
    void setSearchBusy(bool busy);
    bool searchBusy() const { return m_searchBusy; }
    // The picture-service lock, shared with the program that stays up when
    // this window is closed. False when a pass or a search already holds it.
    bool claimDescription();
    void releaseDescription();
    Q_INVOKABLE void updateUpscayl();
    Q_INVOKABLE void reinstallUpscayl();
    Q_INVOKABLE void updatePictureService();
    Q_INVOKABLE void reinstallPictureService();
    Q_INVOKABLE void updateOtherScore();
    Q_INVOKABLE void reinstallOtherScore();
    Q_INVOKABLE void installUpscayl();
    Q_INVOKABLE void installPictureService();
    Q_INVOKABLE void installOtherScore();
    Q_INVOKABLE void updateYoloLive();
    Q_INVOKABLE void reinstallYoloLive();
    Q_INVOKABLE void installYoloLive();
    Q_INVOKABLE void removeUpscayl();
    Q_INVOKABLE void removePictureService();
    Q_INVOKABLE void removeOtherScore();
    Q_INVOKABLE void removeYoloLive();
    Q_INVOKABLE void submitRemovePassword(const QString &password);
    Q_INVOKABLE void cancelRemovePassword();
    Q_INVOKABLE void refreshTools();
    Q_INVOKABLE void setNote(const QString &text);
    Q_INVOKABLE void clearToolLog();
    Q_INVOKABLE void updateApp();
    Q_INVOKABLE void submitAppPassword(const QString &password);
    Q_INVOKABLE void cancelAppPassword();
    Q_INVOKABLE void clearAppLog();
    // A display copy of the detection rectangle. It is not written into the
    // saved pictures folder. Without a box, the whole picture is returned.
    Q_INVOKABLE QString rectangleUrl(const QString &path);

    bool running() const { return m_running; }
    QString note() const { return m_note; }
    bool updating() const { return m_updating; }
    bool upscaylInstalled() const { return m_upscaylInstalled; }
    bool pictureServiceInstalled() const { return m_pictureServiceInstalled; }
    bool otherScoreInstalled() const { return m_otherScoreInstalled; }
    bool yoloLiveInstalled() const { return m_yoloLiveInstalled; }
    bool canUpdateTools() const
    {
        return m_upscaylInstalled || m_pictureServiceInstalled || m_otherScoreInstalled || m_yoloLiveInstalled;
    }
    QString updatingTool() const { return m_updatingTool; }
    bool removePasswordWaiting() const { return m_removePasswordWaiting; }
    QString removePasswordTool() const { return m_removePasswordTool; }
    QString toolLog() const { return m_toolLog; }
    bool appUpdating() const { return m_appUpdating; }
    QString appLog() const { return m_appLog; }
    bool appPasswordWaiting() const { return m_appPasswordWaiting; }

    bool vectorFor(const QString &key, QVector<float> *vector) const;
    bool remember(const QString &key, const QVector<float> &vector);
    bool save();
    // Saved event pictures that already have a description. Each map has the
    // same fields as a smart-search picture. Crops and recorder downloads are
    // not included. A file the detection line does not name still carries the
    // camera that took it, when another line for that camera or the asked-picture
    // log does. The camera that asked is not used. File names are not changed.
    QVariantList savedPictureHits() const;
    // Local dates, yyyy-MM-dd, of saved pictures that have a description.
    // The day comes from the file name. The detection log is not read.
    // A picture and its rectangle share one day. A file with no time is left out.
    Q_INVOKABLE QStringList savedPictureDays() const;
    // Saved pictures whose whole file has no description yet. Crops are not listed.
    QStringList undescribedPicturePaths() const;

signals:
    void runningChanged();
    void noteChanged();
    void updatingChanged();
    void toolsChanged();
    void removePasswordNeeded();
    void removePasswordWaitingChanged();
    void toolLogChanged();
    void appUpdatingChanged();
    void appLogChanged();
    void appPasswordWaitingChanged();
    void appPasswordNeeded();

private:
    bool startJob(const QString &how, int cap);
    void armTimer(bool first);
    void onPass();
    void runWaitingPass();
    void ensureBoxes();
    QString installerScript() const;
    void runTool(const QString &which, bool install, bool force = false);
    void startRemove(const QString &check, const QString &toolId, const QString &starting,
                     const QString &toolName, bool withPassword, const QString &password);
    void beginToolLog(const QString &line);
    void rememberToolLine(const QString &line);
    void beginAppLog(const QString &line);
    void rememberAppLine(const QString &line);
    void appendAppOutput(const QString &chunk);
    void dropAppPassword();
    void capAppLines();
    void refreshAppLog();
    void startAppUpdate(bool withPassword, const QString &password);
    void finishAppUpdate(bool withPassword, int code);

    std::shared_ptr<PictureStore> m_store;
    std::shared_ptr<std::atomic<bool>> m_stop;
    class QLockFile *m_lock = nullptr;
    class QTimer *m_timer = nullptr;
    class QThread *m_worker = nullptr;
    class QProcess *m_update = nullptr;
    QString m_configDir;
    QString m_note;
    QString m_toolLog;
    QHash<QString, PictureBox> m_boxes;
    qint64 m_boxStamp = -1;
    bool m_boxesReady = false;
    QStringList m_updateLines;
    QStringList m_appLines;
    QString m_appPartial;
    bool m_appCarriage = false;
    QString m_appLog;
    bool m_appUpdating = false;
    bool m_appPasswordWaiting = false;
    bool m_appSawPassword = false;
    bool m_running = false;
    bool m_updating = false;
    bool m_searchBusy = false;
    bool m_passDue = false;
    bool m_upscaylInstalled = false;
    bool m_pictureServiceInstalled = false;
    bool m_otherScoreInstalled = false;
    bool m_yoloLiveInstalled = false;
    QString m_updatingTool;
    QString m_pendingRemoveCheck;
    QString m_pendingRemoveId;
    QString m_removePasswordTool;
    bool m_removePasswordWaiting = false;
    bool m_removeSawPassword = false;
};

#endif
