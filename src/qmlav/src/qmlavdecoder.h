#ifndef QMLAVDECODER_H
#define QMLAVDECODER_H

extern "C" {
#include <libavutil/time.h>
}

#include <atomic>

#include <QVideoSurfaceFormat>
#include <QAudioOutput>
#include <QMutex>

#include "qmlavthread.h"
#include "qmlavresampler.h"

struct AVCodecContext;
struct AVFrame;
struct AVBufferRef;
struct SwsContext;

class QmlAVMediaContextHolder;
class QmlAVOptions;
class QmlAVFrame;
class QmlAVHWOutput;

class QmlAVDecoder
{
public:
    struct Clock {
        QmlAVReleaseAcquireAtomic<int64_t> startTime = 0;
        QmlAVRelaxedAtomic<bool> realTime = true;
        QmlAVReleaseAcquireAtomic<int64_t> leftPts = 0; // PTS of the last destructed frame
        // YouTube skip only. Cameras and Xumo leave both false, so their pacing
        // stays startTime + pts - startPts.
        std::atomic<bool> useOrigin{false};
        std::atomic<int64_t> originPts{0};
        std::atomic<bool> discarding{false};
        std::atomic<bool> rebaseNextVideo{false};

        static int64_t now() { return av_gettime_relative(); }
    };

    struct Counters {
        QmlAVRelaxedAtomic<uint32_t> packetsDecoded = 0;
        QmlAVRelaxedAtomic<uint32_t> framesDecoded = 0;
        QmlAVRelaxedAtomic<uint32_t> framesDiscarded = 0;

    protected:
        QmlAVReleaseAcquireAtomic<int> frameQueueLength = 0;

        friend class QmlAVDecoder;
        friend class QmlAVFrame;
    };

    enum Type {
        TypeUnknown,
        TypeVideo,
        TypeAudio
    };

protected:
    // startThread is false for audio: the worker starts in open(), so a tile
    // that never decodes sound does not keep that thread running.
    QmlAVDecoder(QmlAVMediaContextHolder *context, Type type = TypeUnknown, bool startThread = true);

public:
    virtual ~QmlAVDecoder();

    Type type() const { return m_type; }
    QString typeName() const { return m_type == TypeVideo ? "Video" : "Audio"; }

    bool open(const AVStream *avStream, const QmlAVOptions &avOptions);
    bool isOpen() const;
    QString name() const;
    // The codec of the stream as people write it ("H.265", "H.264", "MJPEG"...), or "" when the decoder is not open.
    QString codecLabel() const;
    const AVStream *stream() const { return m_avStream; }
    int streamIndex() const { return m_avStream ? m_avStream->index : -1; }

    bool decodeAVPacket(const AVPacketPtr &avPacket);

    void requestInterrupt(bool wait = false) { m_thread.requestInterrupt(wait); }
    // Leaves a file-pacing sleep early. Does not stop the decoder thread.
    void wake() { m_thread.skipSleep(); }
    // The decoder thread calls avcodec_flush_buffers. Other threads must not.
    void requestFlush() { m_flushRequested.store(true, std::memory_order_release); }
    void waitForEmptyPacketQueue() { m_threadTask.argsQueue()->waitForEmpty(); }

    int packetQueueLength() const { return m_threadTask.argsQueue()->length(); }
    int frameQueueLength() const { return m_counters.frameQueueLength; }

    auto &counters() { return m_counters; }
    const auto &counters() const { return m_counters; }

signals:
    void frameFinished(const std::shared_ptr<QmlAVFrame> frame);

protected:
    QmlAVLoopController worker(const AVPacketPtr &avPacket);

    virtual bool initVideoDecoder([[maybe_unused]] const QmlAVOptions &avOptions) { return true; }
    // Video overrides this so a hardware open that the codec refuses is tried once in software.
    virtual bool retryWithoutHardware() { return false; }
    // Audio publishes every frame. Video holds the picture until a clean keyframe.
    virtual bool publishFrame([[maybe_unused]] const AVFrame *frame) { return true; }
    virtual const std::shared_ptr<QmlAVFrame> makeFrame([[maybe_unused]] const AVFramePtr &avFrame,
                                                        [[maybe_unused]] const std::shared_ptr<QmlAVMediaContextHolder> &context) const {
        // NOTE: Cannot be pure virtual!
        // A stub method called on an early (static) binding when the destructor is executed.
        return {};
    }

protected:
    AVCodecContext *m_avCodecCtx;
    QMLAVSoftLimit<double> m_frameQueueLimit;

private:
    Type m_type;
    // We do not use std::weak_ptr so that the class instance can be created in the constructor
    QmlAVMediaContextHolder *m_context;

    const AVStream *m_avStream;

    QmlAVThreadTask<decltype(&QmlAVDecoder::worker)> m_threadTask;
    QmlAVThreadLiveController<QmlAVLoopController> m_thread;

    Counters m_counters;
    std::atomic<bool> m_flushRequested{false};
    // Set on the decoder thread when publishFrame accepts a frame. Same thread reads it.
    bool m_failureCounts = false;

    // A close, a retry, or frames before the first shown picture are not faults.
    void noteFailure(int ret, const char *what);
};

class QmlAVVideoDecoder final : public QmlAVDecoder
{
public:
    QmlAVVideoDecoder(QmlAVMediaContextHolder *context);
    ~QmlAVVideoDecoder() override;

    std::shared_ptr<QmlAVHWOutput> hwOutput() const { return m_hwOutput; }

    // One converter for this stream. The buffer asks for it when a frame is not a format Qt accepts.
    AVFramePtr scaleFrame(const AVFrame *src, int srcFormat, int dstFormat);

    // The process keeps one VAAPI device. Each decoder takes its own reference.
    static void setSharedVaapiDevice(AVBufferRef *device);
    static AVBufferRef *sharedVaapiDevice();
    // iHD returns invalid parameter from vaPutSurface when libva opened the
    // display through DRI3. Asking libva for the DRI2 path makes that put succeed.
    static void prepareVaapiDisplay();

protected:
    bool initVideoDecoder(const QmlAVOptions &avOptions) override;
    bool publishFrame(const AVFrame *frame) override;
    static AVPixelFormat negotiatePixelFormatCb(struct AVCodecContext *avCodecCtx, const AVPixelFormat *avCodecPixelFormats);
    const std::shared_ptr<QmlAVFrame> makeFrame(const AVFramePtr &avFrame, const std::shared_ptr<QmlAVMediaContextHolder> &context) const override;

private:
    bool isCleanKeyframe(const AVFrame *frame) const;
    bool retryWithoutHardware() override;

    std::shared_ptr<QmlAVHWOutput> m_hwOutput;
    SwsContext *m_swsCtx = nullptr;
    QMutex m_swsMutex;
    // Set after a hardware open is refused, so the second open stays on software.
    bool m_forceSoftware = false;
    bool m_hwRetried = false;
    // A new decoder starts false. Frames before the first clean keyframe are not presented.
    bool m_pictureAccepted = false;
    int64_t m_firstHeldUs = 0;
    bool m_holdTimeoutLogged = false;
};

class QmlAVAudioDecoder final : public QmlAVDecoder
{
public:
    QmlAVAudioDecoder(QmlAVMediaContextHolder *context);

    auto &resampler() { return m_resampler; }

protected:
    std::shared_ptr<QmlAVFrame> const makeFrame(const AVFramePtr &avFrame, const std::shared_ptr<QmlAVMediaContextHolder> &context) const override;

private:
    QmlAVResampler m_resampler;
};

#endif // QMLAVDECODER_H
