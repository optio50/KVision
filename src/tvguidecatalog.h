#ifndef TVGUIDECATALOG_H
#define TVGUIDECATALOG_H

#include "tvguide.h"

#include <QObject>
#include <QHash>
#include <QNetworkReply>
#include <QPointer>
#include <QVariantList>

class QTimer;

// The free live-TV guide for one tile. The channel list is saved on this computer.
// A play address is read when a channel is chosen and is not saved.
class TvGuideCatalog : public QObject
{
    Q_OBJECT

public:
    explicit TvGuideCatalog(QObject *parent = nullptr);
    ~TvGuideCatalog() override;

    Q_INVOKABLE int channelCount() const { return m_channels.size(); }
    // True after a public reachability check has answered. A local network alone leaves this false.
    Q_PROPERTY(bool wanUp READ wanUp NOTIFY wanUpChanged)
    bool wanUp() const { return m_wanUp; }
    // id, button, and label only. The play address stays in this object.
    Q_PROPERTY(QVariantList pictureChoices READ pictureChoices NOTIFY pictureChoicesChanged)
    Q_PROPERTY(QString pictureChoiceId READ pictureChoiceId NOTIFY pictureChoiceIdChanged)
    QVariantList pictureChoices() const;
    QString pictureChoiceId() const { return m_pictureChoiceId; }
    Q_INVOKABLE void selectPicture(const QString &id);
    Q_INVOKABLE QVariantList categoryRows() const;
    Q_INVOKABLE QVariantList channelRows(const QString &genre) const;
    // Every live channel, in channel-number order. The live guide pages this list.
    Q_INVOKABLE QVariantList guideChannels() const;
    // refresh reads the guide again. Otherwise a guide read in the last day is used.
    Q_INVOKABLE void loadChannels(bool refresh = false);
    Q_INVOKABLE void playChannel(const QString &channelId);
    // What is on now and next. Titles are read only for the channel ids on screen.
    Q_INVOKABLE void loadLiveSchedule();
    Q_INVOKABLE void loadLiveTitles(const QVariantList &channelIds);

signals:
    void channelsReady(const QString &error);
    void streamReady(const QString &channelId, const QString &playUrl, const QString &error);
    void pictureChoicesChanged();
    void pictureChoiceIdChanged();
    void pictureSelected(const QString &playUrl);
    void liveScheduleReady(const QString &error);
    void liveTitleReady(const QString &channelId, const QString &nowTitle, const QString &nextTitle,
                        qint64 nowStart, qint64 nextStart);
    void wanUpChanged();

private:
    void probeWan();
    void startWanProbe();
    void setWanUp(bool up);
    QString cachePath() const;
    bool cacheIsFresh() const;
    QByteArray readCache() const;
    void storeCache(const QByteArray &body) const;
    void applyList(const QByteArray &body, int generation, const QString &networkError);
    void requestChannelList(int generation, bool backup);
    void requestLiveSchedule(int generation, bool backup);
    void requestAsset(int generation, const QString &channelId, const QString &assetId);
    void requestPlaylist(int generation, const QString &channelId, const QString &masterUrl);
    void finishPlay(int generation, const QString &channelId, const QString &playUrl, const QString &error);
    void clearPictures();
    void publishPictures(const QVector<TvGuidePicture> &pictures, const QString &chosenUrl);
    void dropLiveTitleReplies();
    void emitLiveTitle(const QString &channelId);
    QVariantList sortedChannels(const QVector<TvChannel> &matched) const;

    QNetworkAccessManager m_net;
    QPointer<QNetworkReply> m_listReply;
    QPointer<QNetworkReply> m_playReply;
    QPointer<QNetworkReply> m_scheduleReply;
    QPointer<QNetworkReply> m_wanReply;
    QVector<QPointer<QNetworkReply>> m_titleReplies;
    QTimer *m_wanTimer = nullptr;
    QVector<TvChannel> m_channels;
    QVector<TvGuidePicture> m_pictures;
    QString m_pictureChoiceId;
    QHash<QString, TvGuideSlot> m_slots;
    QHash<QString, QString> m_titles;
    QStringList m_titleChannels;
    QSet<QString> m_titleSent;
    QDateTime m_scheduleAt;
    int m_listGen = 0;
    int m_playGen = 0;
    int m_scheduleGen = 0;
    int m_titleGen = 0;
    int m_wanProbe = 0;
    bool m_wanUp = false;
    // 10006 until that list fails. The what's-on read uses this id.
    QString m_guideListId = tvGuidePrimaryListId();
};

#endif // TVGUIDECATALOG_H
