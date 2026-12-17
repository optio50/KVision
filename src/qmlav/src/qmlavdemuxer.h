#ifndef QMLAVDEMUXER_H
#define QMLAVDEMUXER_H

#include <atomic>

extern "C" {
#include <libavutil/time.h>
}

#include <QVideoFrame>
#include <QMediaPlayer>
#include <QVideoSurfaceFormat>
#include <QAudioOutput>

extern std::atomic<qint64> g_networkBytesAccumulator;

// Streams and decode health, collected for the statistics panel
// (defined in qmlavdemuxer.cpp).
extern std::atomic<int> g_rtspStreams;      // QmlAV demuxers streaming right now
extern std::atomic<int> g_sdkStreams;       // Hikvision SDK play sessions open right now
extern std::atomic<qint64> g_framesDropped; // frames thrown away at a decode queue overflow
extern std::atomic<qint64> g_decodeErrors;  // demux or decode failures since start

#include "qmlavmediacontextholder.h"
#include "qmlavoptions.h"
#include "qmlavthread.h"
#include "qmlavdecoder.h"

extern bool g_qmlav_enable_logs;

class QmlAVInterruptCallback : public AVIOInterruptCB
{
public:
    QmlAVInterruptCallback() {
        opaque = this;
        callback = [](void *opaque) -> int {
            assert(opaque);
            auto cb = static_cast<QmlAVInterruptCallback *>(opaque);
            int64_t now = av_gettime_relative();
            bool timeout = cb->m_expireTime > 0 && now > cb->m_expireTime;
            bool req = cb->isAVInterruptRequested();
            static std::atomic<int64_t> last_print{0};
            if (now - last_print.load() > 1000000) {
                last_print.store(now);
                if (g_qmlav_enable_logs) {
                    printf("[QmlAVInterruptCallback] now: %ld, expire: %ld, req: %d, timeout: %d\n", now, cb->m_expireTime, req, timeout);
                    fflush(stdout);
                }
            }
            return req || timeout;
        };
    }

    void requestAVInterrupt() { m_avInterruptRequested.store(true, std::memory_order_relaxed); }
    bool isAVInterruptRequested() const { return m_avInterruptRequested.load(std::memory_order_relaxed); }

    // NOTE: Not thread safe!
    void setTimeout(int64_t timeout) {
        m_timeout = timeout;
        resetTimer();
    }
    void resetTimer() {
        m_expireTime = av_gettime_relative() + m_timeout;
    }

private:
    int64_t m_timeout = 0;
    int64_t m_expireTime = 0;
    std::atomic<bool> m_avInterruptRequested = false;
};

// NOTE: Public API for GUI thread only!
class QmlAVDemuxer : public QObject
{
    Q_OBJECT

public:
    QmlAVDemuxer(QObject *parent = nullptr);
    virtual ~QmlAVDemuxer();

    void load(const QUrl &url, const QmlAVOptions &avOptions);
    // Picture and sound are different files. Empty leaves the picture file's own sound.
    void setSeparateAudioUrl(const QUrl &url);
    void start();
    // The tile's volume. False discards audio packets and leaves a decoder that
    // is already running unfed. The picture stays open either way.
    void setDecodeAudio(bool decodeAudio);
    // YouTube file playback. Cameras do not call these.
    void setPaused(bool paused);
    void requestSeek(int64_t targetUs);
    int64_t durationUs() const { return m_durationUs.load(std::memory_order_relaxed); }
    int64_t positionUs() const { return m_positionUs.load(std::memory_order_relaxed); }

    const auto &clock() const { return m_context->clock; }
    int64_t startTime() const;

    QVariantMap stat() const;
    qint64 bytesRead() const { return m_bytesRead.load(std::memory_order_relaxed); }
    // True once stop has begun. A read or decode failure after this is the close, not a fault.
    bool isStopping() const {
        return m_closing.load(std::memory_order_relaxed) || m_interruptCallback.isAVInterruptRequested();
    }
    bool hasVideo() const { return m_context && m_context->videoDecoder && m_context->videoDecoder->isOpen(); }
    // True when the stream has an audio track, including while that decoder is closed.
    bool hasAudio() const { return m_audioStreamIndex.load(std::memory_order_relaxed) >= 0; }
    QString videoCodec() const { return (m_context && m_context->videoDecoder) ? m_context->videoDecoder->codecLabel() : QString(); }

signals:
    void playbackStateChanged(QMediaPlayer::State state);
    void mediaStatusChanged(QMediaPlayer::MediaStatus status);
    void frameFinished(const std::shared_ptr<QmlAVFrame> frame);

protected:
    auto &context() { return m_context; }

    bool isRealTime(QUrl url) const;
    bool isLoaded() const { return m_context->videoDecoder->isOpen() || m_context->audioDecoder->isOpen(); }
    void initDecoders(const QmlAVOptions &avOptions);
    void openAudioDecoder();

    void frameHandler(const std::shared_ptr<QmlAVFrame> frame);
    void applyPendingSeek();
    void performSeek(int64_t targetUs);
    void deliverPacket(const AVPacketPtr &avPacket);
    void deliverSeparateAudio(const AVPacketPtr &avPacket);
    void wakeDecoders();
    void openSeparateAudio(const QString &audioUrl, const QmlAVOptions &avOptions);
    void dropHeldPackets();
    // False at the end of both files, or when the read was interrupted.
    bool takeJoinedPacket(AVPacketPtr *packet, bool *fromAudio, int *error);
    
private:
    QmlAVInterruptCallback m_interruptCallback;

    QmlAVThreadLiveController<void> m_loaderThread;
    QmlAVThreadLiveController<QmlAVLoopController> m_demuxerThread;

    std::atomic<qint64> m_bytesRead{0};
    std::atomic<bool> m_decodeAudio{true};
    std::atomic<int> m_audioStreamIndex{-1};
    std::atomic<bool> m_audioOpenAttempted{false};
    QmlAVOptions m_audioOptions;
    std::atomic<bool> m_paused{false};
    std::atomic<int64_t> m_pauseBeganUs{0};
    std::atomic<int64_t> m_durationUs{0};
    std::atomic<int64_t> m_positionUs{0};
    std::atomic<int64_t> m_mediaStartUs{0};
    std::atomic<uint32_t> m_seekSerial{0};
    std::atomic<int64_t> m_seekTargetUs{0};
    uint32_t m_seekApplied = 0;
    bool m_audioWanted = true;
    std::atomic<bool> m_closing{false};
    std::atomic<bool> m_streamsCounted{false}; // pairs with the dtor: a counted demuxer is uncounted exactly once
    std::shared_ptr<QmlAVMediaContextHolder> m_context;
    QString m_separateAudioUrl;
    AVPacketPtr m_heldVideo;
    AVPacketPtr m_heldAudio;
    bool m_haveVideo = false;
    bool m_haveAudio = false;
    bool m_videoEof = false;
    bool m_audioEof = false;

    friend class QmlAVDecoder;
};
Q_DECLARE_METATYPE(std::shared_ptr<QmlAVFrame>)

#endif // QMLAVDEMUXER_H
