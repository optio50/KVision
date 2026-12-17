#include "qmlavdecoder.h"
#include "vaapi_handoff_lock.h"
#include "audioopen.h"
#include "qmlavdemuxer.h"
#include "qmlavoptions.h"
#include "qmlavframe.h"
#include "qmlavhwoutput.h"

#include <QByteArray>

#include <mutex>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libswscale/swscale.h>
}

#define PACKETS_LIMIT 64
#define VIDEO_FRAMES_LIMIT 8
#define AUDIO_FRAMES_LIMIT 32

QmlAVDecoder::QmlAVDecoder(QmlAVMediaContextHolder *context, Type type, bool startThread)
    : m_avCodecCtx(nullptr)
    , m_type(type)
    , m_context(context)
    , m_avStream(nullptr)
    , m_threadTask(&QmlAVDecoder::worker)
{
    qRegisterMetaType<std::shared_ptr<QmlAVFrame>>();

    if (startThread)
        m_thread = m_threadTask.getLiveController();
    m_threadTask.argsQueue()->setProducerLimit(PACKETS_LIMIT);
}

QmlAVDecoder::~QmlAVDecoder()
{
    m_thread.requestInterrupt(true);
    duringVaapiContextFree([&] { avcodec_free_context(&m_avCodecCtx); });
}

bool QmlAVDecoder::open(const AVStream *avStream, const QmlAVOptions &avOptions)
{
    int ret;

    if (m_avCodecCtx) {
        return false;
    }

    const AVCodec *codec = avOptions.avCodec(avStream->codecpar);
    if (codec) {
        m_avCodecCtx = avcodec_alloc_context3(codec);
        if (!m_avCodecCtx) {
            logWarning() << "Unable allocate codec context";
            return false;
        }

        ret = avcodec_parameters_to_context(m_avCodecCtx, avStream->codecpar);
        if (ret < 0) {
            logWarning() << QString("Unable fill codec context: \"%1\" (%2)").arg(av_err2str(ret)).arg(ret);
            if (dropCodecAfterFailedOpen(false))
                duringVaapiContextFree([&] { avcodec_free_context(&m_avCodecCtx); });
            return false;
        }

        m_avCodecCtx->thread_count = 1; // Prevent thread explosion on high-core-count machines

        if (!initVideoDecoder(avOptions)) {
            return false;
        }

        AVDictionaryPtr opts = static_cast<AVDictionaryPtr>(avOptions);
        ret = avcodec_open2(m_avCodecCtx, codec, opts);
        if (ret  < 0) {
            logWarning() << QString("Unable initialize codec context: \"%1\" (%2)").arg(av_err2str(ret)).arg(ret);
            // The codec refused the hardware device. Drop it and open the same stream in software, once.
            if (retryWithoutHardware()) {
                duringVaapiContextFree([&] { avcodec_free_context(&m_avCodecCtx); });
                return open(avStream, avOptions);
            }
            // Audio has no hardware retry. Drop the context so a later volume rise can try again.
            if (dropCodecAfterFailedOpen(false))
                duringVaapiContextFree([&] { avcodec_free_context(&m_avCodecCtx); });
            return false;
        }

        logDebug() << "avcodec_open2() options ignored: " << QmlAV::Quote << opts.toString();

        m_avStream = avStream;

        // Audio leaves this until the tile wants sound. Video already started it.
        if (!m_thread.isRunning())
            m_thread = m_threadTask.getLiveController();

        return true;
    }

    return false;
}

bool QmlAVDecoder::isOpen() const
{
    return m_avCodecCtx && avcodec_is_open(m_avCodecCtx) && m_thread.isRunning();
}

QString QmlAVDecoder::name() const
{
    return isOpen() ? m_avCodecCtx->codec->name : "";
}

QString QmlAVDecoder::codecLabel() const
{
    if (!m_avCodecCtx || !m_avCodecCtx->codec)
        return QString();
    switch (m_avCodecCtx->codec_id) {
    case AV_CODEC_ID_HEVC:       return QStringLiteral("H.265");
    case AV_CODEC_ID_H264:       return QStringLiteral("H.264");
    case AV_CODEC_ID_MJPEG:      return QStringLiteral("MJPEG");
    case AV_CODEC_ID_MPEG4:      return QStringLiteral("MPEG-4");
    case AV_CODEC_ID_MPEG2VIDEO: return QStringLiteral("MPEG-2");
    default:                     return QString::fromLatin1(avcodec_get_name(m_avCodecCtx->codec_id)).toUpper();
    }
}

bool QmlAVDecoder::decodeAVPacket(const AVPacketPtr &avPacket)
{
    if (isOpen()) {
        m_threadTask(this, avPacket);
        return true;
    }

    return false;
}

void QmlAVDecoder::noteFailure(int ret, const char *what)
{
    if (ret >= 0 || !what)
        return;
    // EAGAIN and end of file mean the decoder has nothing ready. EXIT is a close.
    if (ret == AVERROR_EOF || ret == AVERROR(EAGAIN) || ret == AVERROR_EXIT)
        return;
    // Frames before the first one we show are the open, not a fault.
    if (!m_failureCounts)
        return;
    if (m_context && m_context->demuxer && m_context->demuxer->isStopping())
        return;

    logWarning() << QString("%1: \"%2\" (%3)").arg(QString::fromLatin1(what)).arg(av_err2str(ret)).arg(ret);
    g_decodeErrors.fetch_add(1, std::memory_order_relaxed);
}

QmlAVLoopController QmlAVDecoder::worker(const AVPacketPtr &avPacket)
{
    AVFramePtr avFrame;

    assert(m_avCodecCtx);

    if (m_flushRequested.exchange(false, std::memory_order_acq_rel)) {
        if (avcodec_is_open(m_avCodecCtx))
            avcodec_flush_buffers(m_avCodecCtx);
    }
    // A skip drops packets that were already queued. They are not shown.
    if (m_context->clock.discarding.load(std::memory_order_acquire))
        return QmlAVLoopController::Continue;

    // Get available frame from the decoder
    int ret = avcodec_receive_frame(m_avCodecCtx, avFrame);
    if (ret < 0) {
        noteFailure(ret, "Unable to read decoded frame");

        // Submit the packet to the decoder
        ret = avcodec_send_packet(m_avCodecCtx, avPacket);
        if (ret < 0) {
            noteFailure(ret, "Unable send packet to decoder");
        } else {
            m_counters.packetsDecoded++;
        }

        return QmlAVLoopController::Continue;
    } else {
        // Joining mid-GOP decodes as gray blocks until the next keyframe. Those frames are not presented.
        if (!publishFrame(avFrame)) {
            m_counters.framesDiscarded++;
            return QmlAVLoopController::Retry;
        }
        m_failureCounts = true;

        if (m_frameQueueLimit.addValue(frameQueueLength())) {

            auto f = makeFrame(avFrame, m_context->shared_from_this());
            if (f && f->isValid()) {
                if (m_context->clock.discarding.load(std::memory_order_acquire)) {
                    m_counters.framesDiscarded++;
                    return QmlAVLoopController::Continue;
                }
                m_counters.framesDecoded++;
                m_context->demuxer->frameHandler(f);

                if (!m_context->clock.realTime) {
                    // The first picture after a skip rebases the clock. Until that
                    // picture lands, show what is already decoded instead of waiting
                    // out the old timestamp.
                    if (m_context->clock.rebaseNextVideo.load(std::memory_order_acquire))
                        return QmlAVLoopController(QmlAVLoopController::Retry, 0);
                    // Pace from the stream start. Resetting that origin on every
                    // timestamp jump plays the picture in bursts.
                    int64_t presentTime;
                    if (m_context->clock.useOrigin.load(std::memory_order_acquire))
                        presentTime = m_context->demuxer->startTime() + f->pts() - m_context->clock.originPts.load(std::memory_order_acquire);
                    else
                        presentTime = m_context->demuxer->startTime() + f->pts() - f->startPts();
                    return QmlAVLoopController(QmlAVLoopController::Retry, presentTime - Clock::now());
                }
            }
        } else {
            m_counters.framesDiscarded++;
            g_framesDropped.fetch_add(1, std::memory_order_relaxed);
            logDebug() << QString("Exceeding %1 frame queue limit: ").arg(typeName()) << m_frameQueueLimit;
        }
    }

    return QmlAVLoopController::Retry;
}

QmlAVVideoDecoder::QmlAVVideoDecoder(QmlAVMediaContextHolder *context)
    : QmlAVDecoder(context)
{   
    m_frameQueueLimit.setLimit(VIDEO_FRAMES_LIMIT);
}

QmlAVVideoDecoder::~QmlAVVideoDecoder()
{
    if (m_swsCtx) {
        sws_freeContext(m_swsCtx);
        m_swsCtx = nullptr;
    }
    if (m_avCodecCtx) {
        av_buffer_unref(&m_avCodecCtx->hw_device_ctx);
    }
}

namespace {
QMutex g_sharedVaapiMutex;
AVBufferRef *g_sharedVaapi = nullptr;
}

void QmlAVVideoDecoder::prepareVaapiDisplay()
{
    // libva reads this when the VA display is opened. iHD's X11 vaPutSurface
    // rejects every pixmap with invalid parameter if that open used DRI3.
    // The DRI2 open accepts the same pixmap and the same BT.601 flag.
    // Qt's own GL does not read this variable.
    static std::once_flag once;
    std::call_once(once, []() {
        if (qEnvironmentVariableIsSet("LIBVA_DRI3_DISABLE"))
            return;
        qputenv("LIBVA_DRI3_DISABLE", QByteArray("1"));
    });
}

void QmlAVVideoDecoder::setSharedVaapiDevice(AVBufferRef *device)
{
    QMutexLocker lock(&g_sharedVaapiMutex);
    av_buffer_unref(&g_sharedVaapi);
    if (device)
        g_sharedVaapi = av_buffer_ref(device);
}

AVBufferRef *QmlAVVideoDecoder::sharedVaapiDevice()
{
    QMutexLocker lock(&g_sharedVaapiMutex);
    if (!g_sharedVaapi)
        return nullptr;
    return av_buffer_ref(g_sharedVaapi);
}

AVFramePtr QmlAVVideoDecoder::scaleFrame(const AVFrame *src, int srcFormat, int dstFormat)
{
    AVFramePtr out;
    if (!src)
        return out;

    QMutexLocker lock(&m_swsMutex);
    m_swsCtx = sws_getCachedContext(m_swsCtx,
                                    src->width, src->height, static_cast<AVPixelFormat>(srcFormat),
                                    src->width, src->height, static_cast<AVPixelFormat>(dstFormat),
                                    SWS_BILINEAR,
                                    nullptr, nullptr, nullptr);
    if (!m_swsCtx)
        return out;

    out->width = src->width;
    out->height = src->height;
    out->format = dstFormat;
    if (av_frame_get_buffer(out, FFMPEG_ALIGNMENT) < 0)
        return {};

    sws_scale(m_swsCtx, src->data, src->linesize, 0, src->height, out->data, out->linesize);
    return out;
}

bool QmlAVVideoDecoder::retryWithoutHardware()
{
    if (m_hwRetried || m_forceSoftware)
        return false;
    if (!m_avCodecCtx || !m_avCodecCtx->hw_device_ctx)
        return false;

    m_hwRetried = true;
    m_forceSoftware = true;
    m_hwOutput.reset();
    const char *codecName = avcodec_get_name(m_avCodecCtx->codec_id);
    logWarning() << QString("Hardware decode was refused for %1. Opening the software decoder.")
                    .arg(QString::fromLatin1(codecName ? codecName : "video"));
    return true;
}

bool QmlAVVideoDecoder::initVideoDecoder(const QmlAVOptions &avOptions)
{
    if (!m_avCodecCtx) {
        return false;
    }

    m_avCodecCtx->get_format = negotiatePixelFormatCb;

    if (m_forceSoftware) {
        m_hwOutput.reset();
        return true;
    }

    AVHWDeviceType avHWDeviceType = avOptions.avHWDeviceType();
    if (avHWDeviceType != AV_HWDEVICE_TYPE_NONE) {
        AVDictionaryPtr opts;
        AVBufferRef *avHWDeviceCtx = nullptr;

        m_hwOutput = avOptions.hwOutput();
        if (m_hwOutput && m_hwOutput->type() == QmlAVHWOutput::TypeVAAPI_GLX) {
            // NOTE: The X11 windowing subsystem can also be initialized in the "QmlAVHWOutput_VAAPI_GLX" module manually
            opts.set("connection_type", "x11");
        }

        // The probe already opened one VAAPI device. A tile that asked for VAAPI shares it
        // and still keeps its own GLX output. Any other device type opens its own.
        if (avHWDeviceType == AV_HWDEVICE_TYPE_VAAPI) {
            if (AVBufferRef *shared = sharedVaapiDevice()) {
                if (!m_hwOutput) {
                    av_buffer_unref(&shared);
                    logWarning() << "VAAPI has no GLX output. Using software decoding.";
                    return true;
                }
                m_avCodecCtx->hw_device_ctx = shared;
                return true;
            }
        }

        // TODO: Use parameters to initialize the HW device. See ffmpeg_hw.c (-hwaccel_device, -init_hw_device options)
        prepareVaapiDisplay();
        if (av_hwdevice_ctx_create(&avHWDeviceCtx, avHWDeviceType, nullptr, opts, 0) < 0) {
            logWarning() << "Failed to create specified HW device - falling back to software decoding";
            m_hwOutput.reset();
            return true;
        }

        // NOTE: This field should be set before avcodec_open2() is called and must not be written to thereafter
        m_avCodecCtx->hw_device_ctx = av_buffer_ref(avHWDeviceCtx);

        av_buffer_unref(&avHWDeviceCtx);
    }

    return true;
}

// NOTE: The default FFmpeg implementation for this callback can be seen as equal or even superior.
// See libavcodec/decode.c: avcodec_default_get_format()
AVPixelFormat QmlAVVideoDecoder::negotiatePixelFormatCb(AVCodecContext *avCodecCtx, const AVPixelFormat *avCodecPixelFormats)
{
    if (avCodecCtx->hw_device_ctx) {
        AVHWDeviceContext *hwDeviceCtx = reinterpret_cast<AVHWDeviceContext *>(avCodecCtx->hw_device_ctx->data);

        for (int i = 0; const AVCodecHWConfig *config = avcodec_get_hw_config(avCodecCtx->codec, i); ++i) {
            if (config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX &&
                config->device_type == hwDeviceCtx->type) {

                for (int i = 0; avCodecPixelFormats[i] != AV_PIX_FMT_NONE; ++i) {
                    if (avCodecPixelFormats[i] == config->pix_fmt) {
                        return avCodecPixelFormats[i];
                    }
                }
            }
        }
    }

    // Choose the first suitable entry if the HW format matching failed or the HW device context was not provided
    for (int i = 0; avCodecPixelFormats[i] != AV_PIX_FMT_NONE; ++i) {
        if (QmlAVPixelFormat(avCodecPixelFormats[i]).isQtNative()) {
            return avCodecPixelFormats[i];
        }
    }

    // NOTE: If we do reach this point, the codec will modify "avCodecPixelFormats[]" until it is satisfied
    return *avCodecPixelFormats;
}

bool QmlAVVideoDecoder::isCleanKeyframe(const AVFrame *frame) const
{
    if (!frame) {
        return false;
    }

    bool corrupt = frame->decode_error_flags != 0;
#ifdef AV_FRAME_FLAG_CORRUPT
    corrupt = corrupt || (frame->flags & AV_FRAME_FLAG_CORRUPT) != 0;
#endif
    if (corrupt) {
        return false;
    }

    bool key = frame->pict_type == AV_PICTURE_TYPE_I;
#ifdef AV_FRAME_FLAG_KEY
    key = key || (frame->flags & AV_FRAME_FLAG_KEY) != 0;
#endif
#if LIBAVUTIL_VERSION_MAJOR < 59
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    key = key || frame->key_frame != 0;
#pragma GCC diagnostic pop
#endif
    return key;
}

bool QmlAVVideoDecoder::publishFrame(const AVFrame *frame)
{
    if (m_pictureAccepted) {
        return true;
    }

    if (isCleanKeyframe(frame)) {
        m_pictureAccepted = true;
        return true;
    }

    const int64_t now = Clock::now();
    if (m_firstHeldUs == 0) {
        m_firstHeldUs = now;
    }

    // A camera that never marks keyframes still appears. The wait starts at the first held frame.
    constexpr int64_t kKeyframeWaitUs = 5 * 1000000;
    if (now - m_firstHeldUs >= kKeyframeWaitUs) {
        m_pictureAccepted = true;
        if (!m_holdTimeoutLogged) {
            m_holdTimeoutLogged = true;
            logDebug() << "No keyframe in 5s; showing the stream";
        }
        return true;
    }

    return false;
}

const std::shared_ptr<QmlAVFrame> QmlAVVideoDecoder::makeFrame(const AVFramePtr &avFrame, const std::shared_ptr<QmlAVMediaContextHolder> &context) const
{
    return std::make_shared<QmlAVVideoFrame>(avFrame, context);
}

QmlAVAudioDecoder::QmlAVAudioDecoder(QmlAVMediaContextHolder *context)
    : QmlAVDecoder(context, TypeUnknown, false)
{
    m_frameQueueLimit.setLimit(AUDIO_FRAMES_LIMIT);
}

const std::shared_ptr<QmlAVFrame> QmlAVAudioDecoder::makeFrame(const AVFramePtr &avFrame, const std::shared_ptr<QmlAVMediaContextHolder> &context) const
{
    return std::make_shared<QmlAVAudioFrame>(avFrame, context);
}
