#ifndef HIKVISIONISAPI_H
#define HIKVISIONISAPI_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QAuthenticator>
#include <QVariantMap>
#include <QDateTime>
#include <QMap>
#include <QTimer>
#include <QUuid>
#include <QHash>
#include <QList>
#include <functional>
#include "hcnetsdk_compat.h"
#include "playbackstorage.h"
#include "recorddays.h"

struct PlaybackSegment {
    QDateTime startTime;
    QDateTime endTime;
};

struct HikvisionSearchSession {
    QVariantMap recorderInfo;
    int channelId;
    QDateTime startTime;
    QDateTime endTime;
    bool isMonthSearch;
    int year;
    int month;
    int currentPosition;
    // Set when a repeated page is asked again from just after the last recording. The original startTime stays for the result.
    QDateTime queryFrom;
    qint64 latestEndMs = 0;
    int timeSplits = 0;
    QVariantList accumulatedSegments;
    QList<int> accumulatedDays;
    bool sdkFallbackStarted = false;
    bool authRefused = false;
    bool storageChecked = false;
};

class HikvisionISAPI : public QObject
{
    Q_OBJECT
public:
    explicit HikvisionISAPI(QObject *parent = nullptr);

    // Queries the NVR for available recordings
    // start, end: the date range to query
    Q_INVOKABLE void searchRecordings(const QVariantMap &recorderInfo, int channelId, const QDateTime &start, const QDateTime &end);
    Q_INVOKABLE void searchEvents(const QVariantMap &recorderInfo, int channelId, const QDateTime &start, const QDateTime &end);
    // Pictures of people, vehicles and faces the recorder stored for one camera and time span.
    // token is returned with the result so a newer search can ignore an older one.
    // channels: every camera on the recorder, each {channelId, name}. The search is not limited to one camera.
    // keepFrom is the first token of a multi-recorder batch. Folders from that token
    // through token are left in place. 0 keeps the previous single-search behavior.
    Q_INVOKABLE void searchSmartTargets(const QVariantMap &recorderInfo, const QVariantList &channels,
                                        const QDateTime &start, const QDateTime &end,
                                        bool human, bool vehicle, bool face, bool other,
                                        bool line, bool intrusion, bool entrance, int token, int keepFrom);
    Q_INVOKABLE void searchMonthAvailability(const QVariantMap &recorderInfo, int channelId, int year, int month);
    Q_INVOKABLE void cancelAllSearches();
    // Drop a remembered storage answer so the next playback looks again.
    Q_INVOKABLE void forgetPlaybackStorage(const QString &ip);

signals:
    void searchFinished(const QString &recorderIp, int channelId, const QDateTime &startTime, const QVariantList &segments);
    void eventsFinished(const QString &recorderIp, int channelId, const QDateTime &startTime, const QVariantList &segments);
    // Each hit has image (a local file), timeMs, kind ("human", "vehicle" or "face"),
    // recorderIp, channelId, and label.
    void smartSearchFinished(int token, const QVariantList &hits, const QString &note);
    void searchFailed(const QString &recorderIp, int channelId, const QDateTime &startTime, const QString &error);
    void monthAvailabilityFinished(const QString &recorderIp, int channelId, int year, int month, const QVariantList &daysWithRecords, bool success);
    // A standalone camera's storage pages have been read. hasStorage is false only when
    // there is no SD card and no remote storage.
    void playbackStorageReady(const QString &recorderIp, bool hasStorage);

private slots:
    void onAuthenticationRequired(QNetworkReply *reply, QAuthenticator *authenticator);
    void onReplyFinished();

private:
    void doSearchRequest(const QString &sessionId);
    // One small request for the days that have a recording. The clip search is the fallback.
    void askDailyDistribution(const QString &sessionId);
    void startSdkSearch(const QString &sessionId);
    void searchEventsNow(const QVariantMap &recorderInfo, int channelId, const QDateTime &start, const QDateTime &end);
    void askStorage(const QVariantMap &info, const std::function<void(PlaybackStorage)> &done);
    void deliverStorage(const QString &ip, PlaybackStorage decision);
    void finishNoStorage(const QString &sessionId);
    static void fillSdkTime(NET_DVR_TIME &out, const QDateTime &value);
    static QDateTime fromSdkTime(const NET_DVR_TIME_SEARCH &value);

    QNetworkAccessManager *m_netManager;
    QString m_currentUser;
    QString m_currentPassword;
    QMap<QString, HikvisionSearchSession> m_sessions;
    QMap<QString, QNetworkReply*> m_activeReplies;
    QHash<QString, PlaybackStorage> m_storageKnown;
    QHash<QString, QList<std::function<void(PlaybackStorage)>>> m_storageWaiters;
};

#endif // HIKVISIONISAPI_H
