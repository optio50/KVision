#ifndef YOUTUBEMPV_H
#define YOUTUBEMPV_H

#include "youtube.h"

#include <QMediaPlayer>
#include <QPointer>
#include <QQuickFramebufferObject>
#include <QSharedPointer>
#include <QVariantList>

#include <atomic>

class QOpenGLContext;
class QOpenGLFramebufferObject;
class QOffscreenSurface;
class QNetworkAccessManager;
class QNetworkReply;
class QProcess;
class QTimer;
class YoutubeMpvRenderer;
class YoutubePresenter;

struct mpv_handle;
struct mpv_render_context;

// YouTube only. On X11 and Wayland, mpv draws into this tile on the window
// thread and does not wait there, so the cameras keep drawing. Another window
// system draws on its own thread and the wall copies the finished picture.
// Cameras do not construct it for playback. The watch page is given to mpv. A signed
// media address is never stored here and is never written to the log.
class YoutubeMpvItem : public QQuickFramebufferObject
{
    Q_OBJECT
    Q_PROPERTY(qreal volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY mutedChanged)
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)
    Q_PROPERTY(bool ended READ ended NOTIFY endedChanged)
    Q_PROPERTY(bool framePresented READ framePresented NOTIFY framePresentedChanged)
    Q_PROPERTY(qint64 lastFrameAtMs READ lastFrameAtMs NOTIFY lastFrameAtMsChanged)
    Q_PROPERTY(int status READ status NOTIFY statusChanged)
    Q_PROPERTY(QVariantList videoChoices READ videoChoices NOTIFY videoChoicesChanged)
    Q_PROPERTY(QString videoChoiceId READ videoChoiceId NOTIFY videoChoiceIdChanged)
    Q_PROPERTY(bool playerPresent READ playerPresent CONSTANT)

public:
    explicit YoutubeMpvItem(QQuickItem *parent = nullptr);
    ~YoutubeMpvItem() override;

    Renderer *createRenderer() const override;

    qreal volume() const { return m_volume; }
    bool muted() const { return m_muted; }
    bool paused() const { return m_paused; }
    bool ended() const { return m_ended; }
    bool framePresented() const { return m_framePresented; }
    qint64 lastFrameAtMs() const { return m_lastFrameAtMs; }
    int status() const { return m_status; }
    QVariantList videoChoices() const { return m_videoChoices; }
    QString videoChoiceId() const { return m_videoChoiceId; }
    // False when this build has no mpv library. YouTube is left out. Cameras still run.
    bool playerPresent() const
    {
#ifdef KVISION_HAVE_MPV
        return true;
#else
        return false;
#endif
    }

    Q_INVOKABLE void loadPage(const QString &page, int quality, double resumeMs, const QString &formatId = QString());
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seekMs(double positionMs);
    Q_INVOKABLE qint64 positionMs() const { return m_positionMs; }
    Q_INVOKABLE qint64 durationMs() const { return m_durationMs; }

    void setVolume(qreal volume);
    void setMuted(bool muted);
    void setPaused(bool paused);

protected:
    void itemChange(ItemChange change, const ItemChangeData &value) override;

signals:
    void volumeChanged();
    void mutedChanged();
    void pausedChanged();
    void endedChanged();
    void framePresentedChanged();
    void lastFrameAtMsChanged();
    void statusChanged();
    void videoChoicesChanged();
    void videoChoiceIdChanged();

private slots:
    void dispatch();
    void onRenderUpdate();
    void onDisplayRefresh();
    void flushPending();

private:
    friend class YoutubeMpvRenderer;
    friend class YoutubePresenter;
    struct Core;
    QSharedPointer<Core> core() const { return m_core; }

    bool ensureCore();
    void rememberShareContext(QOpenGLContext *share);
    void startPresenter();
    void stopPresenter();
    bool hasPresenter() const { return m_presenterOn.load(); }
    void applyVolume();
    void applyMute();
    void applyPause();
    void setStatus(QMediaPlayer::MediaStatus status);
    void setEnded(bool ended);
    void markFrame();
    void beginPick();
    void beginDirect();
    void beginNewsFeed();
    void finishNewsFeed(int generation);
    void renewNewsFeed();
    void cancelNewsFeed();
    void usePageHook();
    void finishPick(int exitCode);
    void publishChoices(const QVector<YouTubeListedFormat> &formats, const QString &chosenId);
    void clearChoices();
    mpv_handle *handle() const;
    static QString ytdlProgram();

    QSharedPointer<Core> m_core;
    QPointer<QQuickWindow> m_displayWindow;
    QOffscreenSurface *m_surface = nullptr;
    std::atomic<QOpenGLContext *> m_shareContext{nullptr};
    std::atomic<bool> m_presenterOn{false};
    QProcess *m_pick = nullptr;
    QTimer *m_pickTimer = nullptr;
    QNetworkAccessManager *m_net = nullptr;
    QNetworkReply *m_feedReply = nullptr;
    QTimer *m_feedTimer = nullptr;
    QTimer *m_feedRenewTimer = nullptr;
    QString m_directPlayUrl;
    bool m_newsFeed = false;
    QByteArray m_pickOut;
    QByteArray m_pickErr;
    QString m_pendingPage;
    double m_pendingResume = -1;
    int m_pendingQuality = 480;
    QString m_pendingFormatId;
    QVariantList m_videoChoices;
    QString m_videoChoiceId;
    int m_pickGeneration = 0;
    bool m_streamReady = false;
    qreal m_volume = 1;
    qint64 m_positionMs = 0;
    qint64 m_durationMs = 0;
    qint64 m_lastFrameAtMs = 0;
    qint64 m_loggedHeight = 0;
    QString m_loggedHwdec;
    int m_status = QMediaPlayer::NoMedia;
    bool m_muted = false;
    bool m_paused = false;
    bool m_ended = false;
    bool m_framePresented = false;
    bool m_expecting = false;
    std::atomic<bool> m_alive{true};
};

#endif
