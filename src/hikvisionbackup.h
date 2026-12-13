#ifndef HIKVISIONBACKUP_H
#define HIKVISIONBACKUP_H

#include <QList>
#include <QMap>
#include "firmwaresearch.h"

#include <QObject>
#include <QString>
#include <functional>
#include <QVariantList>
#include <QVariantMap>

class QThread;

// Backs up the configuration of Hikvision cameras, one camera at a time, each reached on its own address
// (a camera behind a recorder is found through the recorder's channel list, but the recorder itself is never
// backed up and is not contacted for the export). A backup is the camera's own configuration export
// (/ISAPI/System/configurationData), saved to <config dir>/backups/ with a small .json beside it.
// The export needs a key. Files saved before the per-install key use the historical key built into the
// program; that value must not change. Newer files use the key in backup.key. The camera reads it as a
// secretkey query parameter, and that URL is written to curl's standard input rather than its command line.
class HikvisionBackup : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool ruleBusy READ ruleBusy NOTIFY ruleBusyChanged)
    // Facts about the backup that is running, then the result plus those facts when it finishes.
    Q_PROPERTY(QString report READ report NOTIFY reportChanged)

public:
    explicit HikvisionBackup(QObject *parent = nullptr);
    ~HikvisionBackup() override;

    bool busy() const { return m_busy; }
    bool ruleBusy() const { return m_ruleBusy; }
    QString report() const { return m_report; }

    // Works out the camera list from the saved recorders (looking up each recorder's channels on a worker
    // thread) and emits camerasLoaded(): a list of maps with name, ip, login ("own" or "recorder") and user.
    Q_INVOKABLE void loadCameras(const QString &recordersJson, const QString &configPath);
    // Backs up one camera of the loaded list. A non-empty user and password are used for this camera instead of
    // its saved login, and are remembered for it once the camera has accepted them. One login attempt only.
    Q_INVOKABLE void backupCamera(const QString &ip, const QString &user, const QString &password);
    // Backs up every camera of the loaded list, one after the other.
    Q_INVOKABLE void backupAll();
    // The backups saved for one camera (matched by address), newest first: a list of maps with file and label.
    Q_INVOKABLE QVariantList listBackups(const QString &ip) const;
    // Puts a backup back on the camera it came from (never another camera: the serial number must match).
    // Takes a fresh backup of the camera first, uploads the file, waits for the camera to restart and checks it
    // answers again. A non-empty user and password are used instead of the saved login. One login attempt only.
    Q_INVOKABLE void restoreCamera(const QString &ip, const QString &file, const QString &user, const QString &password);
    // The folder the backups are saved in.
    Q_INVOKABLE QString backupDir() const;
    // The camera's own switch for drawing the VCA rule lines and targets on the video stream (web page: VCA > Smart
    // Event > General Settings > Metadata > Enable Stream Rule / Sub-Stream). Both work on the camera's own address,
    // with the camera's saved login, one login attempt only. checkRuleLines only reads. setRuleLines reads first,
    // changes only "enabled" and "streamType", and reads it back. The answer comes in ruleLinesResult().
    Q_INVOKABLE void checkRuleLines(const QString &ip);
    Q_INVOKABLE void setRuleLines(const QString &ip, bool on);
    // Reads the camera's switch and sets it the other way (the right-click menu). The answer comes in ruleLinesResult().
    Q_INVOKABLE void toggleRuleLines(const QString &ip);
    // The camera's "Environmental Noise Filtering" switch (<noisereduce> in the two-way audio settings). Read only, or
    // read and then set the other way, with a read back. The answer comes in noiseFilterResult().
    Q_INVOKABLE void checkNoiseFilter(const QString &ip);
    Q_INVOKABLE void toggleNoiseFilter(const QString &ip);
    // The camera's built-in flashing light. checkStrobe only asks whether the camera has one.
    // start sends the camera's own trigger. When Flashing Alarm is off, that switch is turned on for the
    // camera's own flash time and put back afterwards. The wait does not hold the window.
    // The answer comes in strobeResult().
    Q_INVOKABLE void checkStrobe(const QString &ip);
    Q_INVOKABLE void startStrobe(const QString &ip);
    // The camera's warning message. checkWarning reads whether the camera has one, and the clips it lists.
    // startWarning plays the clip already chosen on the camera. startWarningClip plays one listed clip once
    // and leaves that choice, the volume, and the repeat count alone. A spoken message is 5 seconds and the
    // siren is 3. When Audio Alarm is off, that switch is turned on for that long and put back afterwards.
    // A beep, an "audio warning", or a clip that mixes the siren with words is not started while the switch
    // is off. The wait does not hold the window. The answer comes in warningResult(). The clip list comes
    // in warningClips().
    Q_INVOKABLE void checkWarning(const QString &ip);
    Q_INVOKABLE void startWarning(const QString &ip);
    Q_INVOKABLE void startWarningClip(const QString &ip, int clipId);
    // Read only: the camera's clock against this computer's, and its firmware version. The answer comes in
    // healthResult(); checkHealthAll() goes through every camera and reports in healthAllFinished().
    Q_INVOKABLE void checkHealth(const QString &ip);
    Q_INVOKABLE void checkHealthAll();
    // The max bitrate of a camera's video streams (the web page's Video > Max. Bitrate). kind is 1 main, 2 sub-stream, 3 third stream; every stream
    // of that kind is used (a two-lens camera has one per lens). kbps 0 only reads; above 0 writes it to every stream of that kind that accepts it
    // (the stream's own limit is checked first), reads it back, and notes the old and new value in logs/BitrateChanges.log. One card per camera, as checkStatus().
    Q_INVOKABLE void streamBitrate(const QString &ip, int kind, int kbps);
    Q_INVOKABLE void streamBitrateAll(int kind, int kbps);
    // The newest firmware version the user noted for a camera model (typed in from Hikvision's page: the cameras cannot say
    // and the site cannot be read by a program). The clock and firmware check compares the camera's version with it.
    // An empty version removes the note. Stored in the config file under NewestFirmware.
    // The search word for "Open Hikvision page". See hikvisionFirmwareSearchTerm().
    Q_INVOKABLE QString firmwareSearchTerm(const QString &model) const { return hikvisionFirmwareSearchTerm(model); }
    Q_INVOKABLE QString newestFirmware(const QString &model) const;
    Q_INVOKABLE void setNewestFirmware(const QString &model, const QString &version);
    // The day that note was saved, like "14 Nov 2026" (empty when there is no note or it was saved before days were kept).
    // Saving a note again, even with the same version, sets it to today: that is how a note is marked as checked again.
    Q_INVOKABLE QString newestFirmwareDay(const QString &model) const;
    // Restarts one camera (never a recorder) with the camera's own address and login. The caller must have asked the user first.
    // One try; a refused login is not tried again. The answer comes in rebootResult().
    Q_INVOKABLE void rebootCamera(const QString &ip);
    Q_INVOKABLE int cameraCount() const { return m_cams.size(); }
    // The same for every camera of the loaded list, one after the other. A camera without the switch is skipped and
    // counted; a login that one camera refused is not sent to another. The result comes in ruleLinesAllFinished().
    Q_INVOKABLE void checkRuleLinesAll();
    Q_INVOKABLE void setRuleLinesAll(bool on);

signals:
    void camerasLoaded(const QVariantList &cameras);
    void progress(const QString &label, const QString &text);
    // summary is a short report; ok is false when something failed.
    void finished(const QString &summary, bool ok);
    void busyChanged();
    void ruleBusyChanged();
    void reportChanged();
    // state is "on", "off", "unavailable" (the camera has no such switch) or "error"; message says what happened.
    void ruleLinesResult(const QString &ip, const QString &state, const QString &message);
    // state is "on", "off", "unavailable" (the camera has no such switch) or "error"; message says what happened.
    void noiseFilterResult(const QString &ip, const QString &state, const QString &message);
    // state is "available", "unavailable" (no flashing light), "started" or "error".
    void strobeResult(const QString &ip, const QString &state, const QString &message);
    // state is "available", "unavailable" (no warning message), "started" or "error".
    void warningResult(const QString &ip, const QString &state, const QString &message);
    // The camera's own warning clips, when checkWarning finds them. Each map is id, name, and raw.
    // id is what startWarningClip plays. name is the menu label. raw is the camera's wording.
    void warningClips(const QString &ip, const QVariantList &clips);
    // One camera's clock and firmware check, as a card in the shape the detection setup check's list draws: key, name, camIp,
    // camPort, problems, warnings, summary, time, firmware, model and items (each: state ok / problem / warning / note, label, detail).
    void healthResult(const QVariantMap &card);
    void healthAllProgress(const QString &name, int done, int total);
    // One camera of checkHealthAll() has answered (same card as healthResult()).
    void healthAllItem(const QVariantMap &card);
    void healthAllFinished(const QString &summary, bool ok);
    void streamBitrateResult(const QVariantMap &card);
    void streamBitrateAllProgress(const QString &name, int done, int total);
    void streamBitrateAllItem(const QVariantMap &card);
    void streamBitrateAllFinished(const QString &summary, bool ok);
    // state is "started" (accepted), "sent" (sent, no answer: a restarting camera may not answer), "unavailable" or "error".
    void rebootResult(const QString &ip, const QString &state, const QString &message);
    void ruleLinesAllProgress(const QString &name, int done, int total);
    void ruleLinesAllFinished(const QString &summary, bool ok);

public:
    struct Cam {
        QString name;
        QString ip;
        int httpPort = 80;
        QString user;
        QString pass;
        bool ownLogin = false; // a login saved for this camera, not the recorder's
        bool standalone = false; // its own connection, including a dual-lens camera
        int channel = 0;          // NVR channel this row is ordered by; 0 for a standalone camera
    };
    struct Result {
        enum Kind { Saved, Skipped, Failed } kind = Failed;
        QString message;
        QString model;
        QString firmware;
    };

private:
    void runRuleLines(const QString &ip, int mode);
    void runNoiseFilter(const QString &ip, int mode);
    void runStrobe(const QString &ip, int mode, bool siren = false, int clipId = 0);
    QMap<QString, QString> readNewestFirmware() const;
    QMap<QString, QString> readNewestFirmwareDays() const;
    void runRuleLinesAll(int mode);
    void startLoad(const QByteArray &json, const QString &configPath);
    void start(const QList<Cam> &cams, bool single, const QString &overrideUser, const QString &overridePass);
    static Result backupOne(const Cam &cam, const QString &dir);
    static Result restoreOne(const Cam &cam, const QString &dir, const QString &fileName,
                             const std::function<void(const QString &)> &say);

    QList<Cam> m_cams;
    QString m_configPath;
    QString m_report;
    bool m_busy = false;
    QThread *m_worker = nullptr;
    QThread *m_loader = nullptr;
    QThread *m_ruleWorker = nullptr;
    bool m_ruleBusy = false;
    // A load asked for while another is running waits here (only the newest is kept), so it is never lost.
    bool m_hasPending = false;
    QByteArray m_pendingJson;
    QString m_pendingPath;
};

// The command the right-click "Activate Flashing Light" (siren false) and "Play Warning Message"
// (siren true) items send. It returns when the camera accepts the command. One login try.
// A switch that was off is put back on a timer, so that wait does not block. It does not use
// the camera list or the one-at-a-time switch, so a detection rule can send it while those
// are busy or not loaded.
struct HikvisionCameraAlarmAnswer {
    QString state;
    QString message;
    bool refused = false;
};
HikvisionCameraAlarmAnswer hikvisionCameraAlarm(const QString &ip, int httpPort, const QString &user,
                                               const QString &pass, bool siren);

#endif // HIKVISIONBACKUP_H
