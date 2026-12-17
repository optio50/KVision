#include "qmlavdemuxer.h"
#include "qmlavframe.h"

#include <chrono>
#include <thread>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavdevice/avdevice.h>
#include <libavformat/avformat.h>
}

std::atomic<qint64> g_networkBytesAccumulator{0};
std::atomic<int> g_rtspStreams{0};      // QmlAV demuxers streaming right now (statistics panel)
std::atomic<int> g_sdkStreams{0};       // Hikvision SDK play sessions open right now (statistics panel)
std::atomic<qint64> g_framesDropped{0}; // frames thrown away at a decode queue overflow (statistics panel)
std::atomic<qint64> g_decodeErrors{0};  // demux or decode failures since start (statistics panel)

QmlAVDemuxer::QmlAVDemuxer(QObject *parent)
    : QObject(parent)
    , m_context(std::make_shared<QmlAVMediaContextHolder>(this))
{
}

QmlAVDemuxer::~QmlAVDemuxer()
{
    if (m_streamsCounted.exchange(false)) {
        g_rtspStreams.fetch_sub(1, std::memory_order_relaxed);
    }

    if (m_closing.exchange(true)) {
        return;
    }

    m_interruptCallback.requestAVInterrupt();

    m_loaderThread.requestInterrupt(true);
    m_demuxerThread.requestInterrupt(true);

    // The sound file is closed with the context, after queued packets are released.

    // Important! Serialization point for decoders dtor's
    if (m_context) {
        if (m_context->videoDecoder)
            m_context->videoDecoder->requestInterrupt(true);
        if (m_context->audioDecoder)
            m_context->audioDecoder->requestInterrupt(true);
    }
}

void QmlAVDemuxer::setSeparateAudioUrl(const QUrl &url)
{
    m_separateAudioUrl = url.isValid() ? url.toString(QUrl::FullyEncoded) : QString();
}

void QmlAVDemuxer::load(const QUrl &url, const QmlAVOptions &avOptions)
{
    int ret = AVERROR_UNKNOWN;
    QString source;

    if (m_context->avFormatCtx->iformat) {
        return;
    }

    // TODO: Only Unix systems are supported
    if (url.isLocalFile()) {
        avdevice_register_all();
        source = url.toLocalFile();
    } else {
        source = url.toString(QUrl::FullyEncoded);
    }

    if (source.isEmpty()) {
        logInfo() << "Source is emty!";
        emit mediaStatusChanged(QMediaPlayer::NoMedia);
        return;
    }

#if (LIBAVFORMAT_VERSION_MAJOR < 58)
    av_register_all();
    avformat_network_init();
#endif

    m_context->clock.realTime = avOptions.realTime().value_or(isRealTime(url));

    m_interruptCallback.setTimeout(avOptions.demuxerTimeout());
    m_context->avFormatCtx->interrupt_callback = m_interruptCallback;

    emit mediaStatusChanged(QMediaPlayer::LoadingMedia);

    const QString separateAudio = m_separateAudioUrl;
    m_loaderThread = QmlAVThread::run([=]() mutable {
        AVDictionaryPtr dict = static_cast<AVDictionaryPtr>(avOptions);
        ret = avformat_open_input(&m_context->avFormatCtx,
                                  source.toUtf8(),
                                  avOptions.avInputFormat(),
                                  dict);
        if (ret < 0) {
            QString optDump;
            const QVariantMap opts = avOptions;
            for (auto it = opts.cbegin(); it != opts.cend(); ++it)
                optDump += it.key() + "=" + it.value().toString() + " ";
            QString shownSource = QUrl::fromUserInput(source).toString(QUrl::RemoveUserInfo);
            if (shownSource.contains(QLatin1String("xumo_channelId"))
                    || shownSource.contains(QLatin1String("ads.xumo_")))
                shownSource = QStringLiteral("a TV channel");
            else if (shownSource.contains(QLatin1String("googlevideo.com"))
                    || shownSource.contains(QLatin1String("youtube.com"))
                    || shownSource.contains(QLatin1String("youtu.be")))
                shownSource = QStringLiteral("a YouTube channel");
            logWarning() << QString("Unable to open input file: \"%1\" (%2) source=\"%3\" options=\"%4\"")
                            .arg(av_err2str(ret))
                            .arg(ret)
                            .arg(shownSource)
                            .arg(optDump.trimmed());
            emit mediaStatusChanged(QMediaPlayer::InvalidMedia);
            return;
        }

        logDebug() << "avformat_open_input() options ignored: " << QmlAV::Quote << dict.toString();

        ret = avformat_find_stream_info(m_context->avFormatCtx, nullptr);
        if (ret < 0) {
            logWarning() << QString("Cannot find stream information: \"%1\" (%2)").arg(av_err2str(ret)).arg(ret);
            emit mediaStatusChanged(QMediaPlayer::InvalidMedia);
            return;
        }

        const int64_t rawDuration = m_context->avFormatCtx->duration;
        m_durationUs.store(rawDuration > 0 ? rawDuration : 0, std::memory_order_relaxed);

        logDebug() << "--- DUMP FORMAT BEGIN ---";
        if (QmlAVUtils::loggingCategory().isDebugEnabled()) {
            av_dump_format(m_context->avFormatCtx, 0, source.toUtf8(), 0);
        }
        logDebug() << "--- DUMP FORMAT END ---";

        initDecoders(avOptions);
        openSeparateAudio(separateAudio, avOptions);

        int64_t mediaStart = 0;
        if (m_context->videoDecoder && m_context->videoDecoder->stream()) {
            const AVStream *stream = m_context->videoDecoder->stream();
            if (stream->start_time != AV_NOPTS_VALUE)
                mediaStart = av_rescale_q(stream->start_time, stream->time_base, AVRational{1, AV_TIME_BASE});
        }
        if (mediaStart < 0)
            mediaStart = 0;
        m_mediaStartUs.store(mediaStart, std::memory_order_relaxed);

        if (!isLoaded()) {
            logWarning() << "Unable to open any decoder";
            emit mediaStatusChanged(QMediaPlayer::InvalidMedia);
            return;
        }

        emit mediaStatusChanged(QMediaPlayer::LoadedMedia);
        logDebug() << "Media loaded successfully!";

        emit mediaStatusChanged(QMediaPlayer::BufferedMedia); // NOTE: In common case, we don't use buffering to reduce latency
    });
}

void QmlAVDemuxer::start()
{
    if (m_demuxerThread.isRunning()) {
        return;
    }

    // One open stream per demuxer, counted once; uncounted in the dtor.
    if (!m_streamsCounted.exchange(true)) {
        g_rtspStreams.fetch_add(1, std::memory_order_relaxed);
    }

    emit playbackStateChanged(QMediaPlayer::PlayingState);

    m_audioWanted = m_decodeAudio.load(std::memory_order_relaxed);
    auto stop = [this](QMediaPlayer::MediaStatus status = QMediaPlayer::InvalidMedia) {
        emit mediaStatusChanged(status);
        emit playbackStateChanged(QMediaPlayer::StoppedState);
        return QmlAVLoopController::Break;
    };

    m_demuxerThread = QmlAVThread::loop([=]() mutable -> QmlAVLoopController {
        int ret = 0;
        AVPacketPtr avPacket;

        m_loaderThread.waitForFinished();

        if (!isLoaded()) {
            return stop();
        }

        applyPendingSeek();

        if (m_paused.load(std::memory_order_acquire)) {
            if (m_pauseBeganUs.load(std::memory_order_relaxed) == 0)
                m_pauseBeganUs.store(QmlAVDecoder::Clock::now(), std::memory_order_relaxed);
            return QmlAVLoopController(QmlAVLoopController::Continue, 40000);
        }
        if (m_pauseBeganUs.load(std::memory_order_relaxed) != 0) {
            const int64_t began = m_pauseBeganUs.exchange(0, std::memory_order_relaxed);
            if (began > 0 && m_context->clock.startTime != 0) {
                const int64_t delta = QmlAVDecoder::Clock::now() - began;
                if (delta > 0)
                    m_context->clock.startTime += delta;
            }
        }

        m_interruptCallback.resetTimer();

        bool fromSideAudio = false;
        if (m_context->sideAudio) {
            if (!takeJoinedPacket(&avPacket, &fromSideAudio, &ret)) {
                if (ret == AVERROR_EOF) {
                    m_context->videoDecoder->waitForEmptyPacketQueue();
                    m_context->audioDecoder->waitForEmptyPacketQueue();
                    logDebug() << "End of media";
                    return stop(QMediaPlayer::EndOfMedia);
                }
                // A close returns EIO or a timeout as well as AVERROR_EXIT. That is not a fault.
                if (ret != AVERROR_EXIT && !isStopping()) {
                    logWarning() << QString("Unable read frame: \"%1\" (%2)").arg(av_err2str(ret)).arg(ret);
                    g_decodeErrors.fetch_add(1, std::memory_order_relaxed);
                }
                return stop();
            }
            ret = 0;
            if (!avPacket)
                return QmlAVLoopController::Continue;
        } else {
            ret = av_read_frame(m_context->avFormatCtx, avPacket);
        }
        if (ret >= 0 && avPacket) {
            m_bytesRead.fetch_add(avPacket->size, std::memory_order_relaxed);
            g_networkBytesAccumulator.fetch_add(avPacket->size, std::memory_order_relaxed);
        }
        if (!m_context->sideAudio && ret < 0) {
            if (ret == AVERROR_EOF) {
                m_context->videoDecoder->waitForEmptyPacketQueue();
                m_context->audioDecoder->waitForEmptyPacketQueue();

                logDebug() << "End of media";
                return stop(QMediaPlayer::EndOfMedia);
            }

            // A close returns EIO or a timeout as well as AVERROR_EXIT. That is not a fault.
            if (ret != AVERROR_EXIT && !isStopping()) {
                logWarning() << QString("Unable read frame: \"%1\" (%2)").arg(av_err2str(ret)).arg(ret);
                g_decodeErrors.fetch_add(1, std::memory_order_relaxed);
            }

            return stop();
        }

        // A sound-file packet can use stream 0, the same index as the picture.
        if (fromSideAudio) {
            deliverSeparateAudio(avPacket);
            return QmlAVLoopController::Continue;
        }

        if (avPacket->stream_index == m_context->videoDecoder->streamIndex()) {
            m_context->videoDecoder->decodeAVPacket(avPacket) || stop();
        } else if (m_audioStreamIndex.load(std::memory_order_relaxed) >= 0
                   && avPacket->stream_index == m_audioStreamIndex.load(std::memory_order_relaxed)) {
            const bool want = m_decodeAudio.load(std::memory_order_relaxed);
            // A rising edge gets one open attempt. A decoder that is already running is left up.
            if (want && !m_audioWanted && !m_context->audioDecoder->isOpen())
                m_audioOpenAttempted.store(false, std::memory_order_relaxed);
            m_audioWanted = want;
            if (want) {
                openAudioDecoder();
                if (m_context->audioDecoder->isOpen())
                    m_context->audioDecoder->decodeAVPacket(avPacket) || stop();
            }
        } else {
            return 1; // Minimal sleep time
        }

        return QmlAVLoopController::Continue;
    });
}

int64_t QmlAVDemuxer::startTime() const
{
    if (m_context->clock.startTime == 0) {
        m_context->clock.startTime = QmlAVDecoder::Clock::now();
    }

    return m_context->clock.startTime;
}

QVariantMap QmlAVDemuxer::stat() const
{
    auto &vc = m_context->videoDecoder->counters();
    auto &ac = m_context->audioDecoder->counters();
    return {
        { "videoPacketsDecoded", vc.packetsDecoded.get() },
        { "videoFramesDecoded", vc.framesDecoded.get() },
        { "videoFramesDiscarded", vc.framesDiscarded.get() },
        { "audioPacketsDecoded", ac.packetsDecoded.get() },
        { "audioBuffersDecoded", ac.framesDecoded.get() },
        { "audioBuffersDiscarded", ac.framesDiscarded.get() }
    };
}

bool QmlAVDemuxer::isRealTime(QUrl url) const
{
    if (url.scheme() == "rtp"
            || url.scheme() == "srtp"
            || url.scheme().startsWith("rtmp") // rtmp{, e, s, t, te, ts}
            || url.scheme() == "rtsp"
            || url.scheme() == "rtsps"
            || url.scheme() == "udp") {
        return true;
    }

    return false;
}

void QmlAVDemuxer::initDecoders(const QmlAVOptions &avOptions)
{
    int bestVideoStream = av_find_best_stream(m_context->avFormatCtx, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (bestVideoStream >= 0 && !avOptions.videoDisable()) {
        if (m_context->videoDecoder->open(m_context->avFormatCtx->streams[bestVideoStream], avOptions)) {
            logDebug() << QString("Codec \"%1\" for stream #%2 opened.").arg(m_context->videoDecoder->name()).arg(bestVideoStream);
        }
    }

    m_audioStreamIndex.store(-1, std::memory_order_relaxed);
    m_audioOpenAttempted.store(false, std::memory_order_relaxed);
    int bestAudioStream = av_find_best_stream(m_context->avFormatCtx, AVMEDIA_TYPE_AUDIO, -1, bestVideoStream, nullptr, 0);
    if (bestAudioStream >= 0 && !avOptions.audioDisable()) {
        m_audioStreamIndex.store(bestAudioStream, std::memory_order_relaxed);
        m_audioOptions = avOptions;
        if (m_decodeAudio.load(std::memory_order_relaxed))
            openAudioDecoder();
    }
}

void QmlAVDemuxer::setDecodeAudio(bool decodeAudio)
{
    m_decodeAudio.store(decodeAudio, std::memory_order_relaxed);
}

void QmlAVDemuxer::openAudioDecoder()
{
    if (m_audioOpenAttempted.load(std::memory_order_relaxed))
        return;
    if (!m_context || !m_context->audioDecoder || m_context->audioDecoder->isOpen())
        return;
    const int index = m_audioStreamIndex.load(std::memory_order_relaxed);
    AVFormatContext *fmt = m_context->sideAudio ? m_context->sideAudio : m_context->avFormatCtx;
    if (!fmt || index < 0 || index >= static_cast<int>(fmt->nb_streams))
        return;

    m_audioOpenAttempted.store(true, std::memory_order_relaxed);
    AVStream *stream = fmt->streams[index];
    if (m_context->audioDecoder->open(stream, m_audioOptions)) {
        logDebug() << QString("Codec \"%1\" for stream #%2 opened.").arg(m_context->audioDecoder->name()).arg(index);
        return;
    }

    const char *codecName = (stream && stream->codecpar) ? avcodec_get_name(stream->codecpar->codec_id) : nullptr;
    logWarning() << QString("Audio decoder did not open for %1. This tile stays silent.")
                    .arg(QString::fromUtf8(codecName && codecName[0] ? codecName : "unknown"));
}

namespace {

int64_t packetUs(const AVPacket *packet, const AVStream *stream)
{
    if (!packet || !stream)
        return INT64_MAX;
    const int64_t stamp = packet->pts != AV_NOPTS_VALUE ? packet->pts : packet->dts;
    if (stamp == AV_NOPTS_VALUE)
        return INT64_MAX;
    return av_rescale_q(stamp, stream->time_base, AVRational{1, AV_TIME_BASE});
}

}

void QmlAVDemuxer::dropHeldPackets()
{
    m_haveVideo = false;
    m_haveAudio = false;
    m_videoEof = false;
    m_audioEof = false;
    m_heldVideo.unref();
    m_heldAudio.unref();
}

void QmlAVDemuxer::openSeparateAudio(const QString &audioUrl, const QmlAVOptions &avOptions)
{
    if (audioUrl.isEmpty() || !m_context || !m_context->avFormatCtx)
        return;
    // The picture file already has sound. A second file would play over it.
    if (avOptions.audioDisable() || m_audioStreamIndex.load(std::memory_order_relaxed) >= 0)
        return;

    AVFormatContext *fmt = avformat_alloc_context();
    if (!fmt)
        return;
    fmt->interrupt_callback = m_interruptCallback;

    AVDictionaryPtr dict = static_cast<AVDictionaryPtr>(avOptions);
    const QByteArray encoded = audioUrl.toUtf8();
    m_interruptCallback.resetTimer();
    const int opened = avformat_open_input(&fmt, encoded.constData(), nullptr, dict);
    if (opened < 0) {
        if (fmt)
            avformat_close_input(&fmt);
        logWarning() << "YouTube sound did not open. The picture stays silent.";
        return;
    }

    m_interruptCallback.resetTimer();
    if (avformat_find_stream_info(fmt, nullptr) < 0) {
        avformat_close_input(&fmt);
        logWarning() << "YouTube sound did not open. The picture stays silent.";
        return;
    }

    const int index = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (index < 0) {
        avformat_close_input(&fmt);
        logWarning() << "YouTube sound did not open. The picture stays silent.";
        return;
    }

    m_context->sideAudio = fmt;
    m_audioStreamIndex.store(index, std::memory_order_relaxed);
    m_audioOpenAttempted.store(false, std::memory_order_relaxed);
    m_audioOptions = avOptions;
    if (m_decodeAudio.load(std::memory_order_relaxed))
        openAudioDecoder();
}

void QmlAVDemuxer::deliverSeparateAudio(const AVPacketPtr &avPacket)
{
    if (!avPacket || !m_context || !m_context->audioDecoder)
        return;
    const int audioIndex = m_audioStreamIndex.load(std::memory_order_relaxed);
    if (audioIndex < 0 || avPacket->stream_index != audioIndex)
        return;

    const bool want = m_decodeAudio.load(std::memory_order_relaxed);
    if (want && !m_audioWanted && !m_context->audioDecoder->isOpen())
        m_audioOpenAttempted.store(false, std::memory_order_relaxed);
    m_audioWanted = want;
    if (!want)
        return;
    openAudioDecoder();
    if (m_context->audioDecoder->isOpen())
        m_context->audioDecoder->decodeAVPacket(avPacket);
}

bool QmlAVDemuxer::takeJoinedPacket(AVPacketPtr *packet, bool *fromAudio, int *error)
{
    if (fromAudio)
        *fromAudio = false;
    if (error)
        *error = 0;
    if (!packet || !m_context || !m_context->avFormatCtx || !m_context->sideAudio) {
        if (error)
            *error = AVERROR(EINVAL);
        return false;
    }

    auto pull = [this](AVFormatContext *fmt, AVPacketPtr *held, bool *have, bool *atEnd, int *readError) -> bool {
        if (*have || *atEnd)
            return true;
        AVPacketPtr next;
        m_interruptCallback.resetTimer();
        const int read = av_read_frame(fmt, next);
        if (read == AVERROR_EXIT) {
            if (readError)
                *readError = read;
            return false;
        }
        if (read < 0 || !next) {
            *atEnd = true;
            return true;
        }
        *held = std::move(next);
        *have = true;
        return true;
    };

    const int videoIndex = (m_context->videoDecoder && m_context->videoDecoder->stream())
            ? m_context->videoDecoder->streamIndex() : -1;
    for (int n = 0; n < 32 && !m_haveVideo && !m_videoEof; ++n) {
        if (!pull(m_context->avFormatCtx, &m_heldVideo, &m_haveVideo, &m_videoEof, error))
            return false;
        if (m_haveVideo && videoIndex >= 0 && m_heldVideo->stream_index != videoIndex) {
            m_heldVideo.unref();
            m_haveVideo = false;
        }
    }

    const int audioIndex = m_audioStreamIndex.load(std::memory_order_relaxed);
    for (int n = 0; n < 32 && !m_haveAudio && !m_audioEof; ++n) {
        if (!pull(m_context->sideAudio, &m_heldAudio, &m_haveAudio, &m_audioEof, error))
            return false;
        if (m_haveAudio && audioIndex >= 0 && m_heldAudio->stream_index != audioIndex) {
            m_heldAudio.unref();
            m_haveAudio = false;
        }
    }

    if (!m_haveVideo && !m_haveAudio) {
        if (m_videoEof && m_audioEof) {
            if (error)
                *error = AVERROR_EOF;
            return false;
        }
        return true;
    }

    const AVStream *videoStream = (videoIndex >= 0) ? m_context->videoDecoder->stream() : nullptr;
    const AVStream *audioStream = nullptr;
    if (m_context->sideAudio && audioIndex >= 0 && audioIndex < static_cast<int>(m_context->sideAudio->nb_streams))
        audioStream = m_context->sideAudio->streams[audioIndex];

    bool useAudio = false;
    if (m_haveAudio && !m_haveVideo)
        useAudio = true;
    else if (m_haveAudio && m_haveVideo)
        useAudio = packetUs(m_heldAudio, audioStream) < packetUs(m_heldVideo, videoStream);

    if (useAudio) {
        *packet = std::move(m_heldAudio);
        m_haveAudio = false;
        if (fromAudio)
            *fromAudio = true;
    } else {
        *packet = std::move(m_heldVideo);
        m_haveVideo = false;
    }
    return true;
}

void QmlAVDemuxer::setPaused(bool paused)
{
    m_paused.store(paused, std::memory_order_release);
}

void QmlAVDemuxer::requestSeek(int64_t targetUs)
{
    if (targetUs < 0)
        targetUs = 0;
    m_seekTargetUs.store(targetUs, std::memory_order_relaxed);
    m_seekSerial.fetch_add(1, std::memory_order_release);
}

void QmlAVDemuxer::wakeDecoders()
{
    if (!m_context)
        return;
    if (m_context->videoDecoder)
        m_context->videoDecoder->wake();
    if (m_context->audioDecoder)
        m_context->audioDecoder->wake();
}

void QmlAVDemuxer::deliverPacket(const AVPacketPtr &avPacket)
{
    if (!avPacket || !m_context)
        return;
    m_bytesRead.fetch_add(avPacket->size, std::memory_order_relaxed);
    g_networkBytesAccumulator.fetch_add(avPacket->size, std::memory_order_relaxed);

    if (m_context->videoDecoder && avPacket->stream_index == m_context->videoDecoder->streamIndex()) {
        m_context->videoDecoder->decodeAVPacket(avPacket);
        return;
    }
    const int audioIndex = m_audioStreamIndex.load(std::memory_order_relaxed);
    if (audioIndex >= 0 && avPacket->stream_index == audioIndex && m_context->audioDecoder) {
        const bool want = m_decodeAudio.load(std::memory_order_relaxed);
        if (want && !m_audioWanted && !m_context->audioDecoder->isOpen())
            m_audioOpenAttempted.store(false, std::memory_order_relaxed);
        m_audioWanted = want;
        if (want) {
            openAudioDecoder();
            if (m_context->audioDecoder->isOpen())
                m_context->audioDecoder->decodeAVPacket(avPacket);
        }
    }
}

void QmlAVDemuxer::applyPendingSeek()
{
    uint32_t serial = m_seekSerial.load(std::memory_order_acquire);
    while (serial != m_seekApplied) {
        const int64_t target = m_seekTargetUs.load(std::memory_order_relaxed);
        performSeek(target);
        m_seekApplied = serial;
        serial = m_seekSerial.load(std::memory_order_acquire);
    }
}

void QmlAVDemuxer::performSeek(int64_t targetUs)
{
    if (!m_context || !m_context->avFormatCtx)
        return;
    const int64_t duration = m_durationUs.load(std::memory_order_relaxed);
    if (duration <= 0)
        return;
    if (targetUs < 0)
        targetUs = 0;
    if (targetUs > duration)
        targetUs = duration;

    m_context->clock.discarding.store(true, std::memory_order_release);
    wakeDecoders();
    for (int i = 0; i < 50; ++i) {
        const bool videoEmpty = !m_context->videoDecoder || m_context->videoDecoder->packetQueueLength() == 0;
        const bool audioBusy = m_context->audioDecoder && m_context->audioDecoder->isOpen()
                && m_context->audioDecoder->packetQueueLength() > 0;
        if (videoEmpty && !audioBusy)
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    if (m_context->videoDecoder)
        m_context->videoDecoder->requestFlush();
    if (m_context->audioDecoder && m_context->audioDecoder->isOpen())
        m_context->audioDecoder->requestFlush();

    dropHeldPackets();

    int64_t stamp = m_mediaStartUs.load(std::memory_order_relaxed) + targetUs;
    if (stamp < 0)
        stamp = 0;
    m_interruptCallback.resetTimer();
    const int ret = av_seek_frame(m_context->avFormatCtx, -1, stamp, AVSEEK_FLAG_BACKWARD);
    if (ret < 0)
        logWarning() << QString("Unable to move through the video: \"%1\" (%2)").arg(av_err2str(ret)).arg(ret);
    if (m_context->sideAudio) {
        m_interruptCallback.resetTimer();
        const int sound = av_seek_frame(m_context->sideAudio, -1, stamp, AVSEEK_FLAG_BACKWARD);
        if (sound < 0)
            logWarning() << QString("Unable to move through the sound: \"%1\" (%2)").arg(av_err2str(sound)).arg(sound);
    }

    if (m_context->videoDecoder)
        m_context->videoDecoder->requestFlush();
    if (m_context->audioDecoder && m_context->audioDecoder->isOpen())
        m_context->audioDecoder->requestFlush();

    m_positionUs.store(targetUs, std::memory_order_relaxed);
    m_context->clock.rebaseNextVideo.store(true, std::memory_order_release);
    m_context->clock.discarding.store(false, std::memory_order_release);

    if (!m_paused.load(std::memory_order_acquire))
        return;

    for (int n = 0; n < 200 && m_context->clock.rebaseNextVideo.load(std::memory_order_acquire); ++n) {
        AVPacketPtr packet;
        m_interruptCallback.resetTimer();
        const int read = av_read_frame(m_context->avFormatCtx, packet);
        if (read < 0 || !packet)
            break;
        deliverPacket(packet);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    // The skip happened while paused. Count the hold from this moment so resume
    // does not add the time that passed before the skip.
    m_pauseBeganUs.store(QmlAVDecoder::Clock::now(), std::memory_order_relaxed);
}

void QmlAVDemuxer::frameHandler(const std::shared_ptr<QmlAVFrame> frame)
{
    if (!frame || !m_context)
        return;
    if (m_context->clock.discarding.load(std::memory_order_acquire))
        return;

    if (frame->type() == QmlAVFrame::TypeVideo) {
        int64_t pos = frame->pts() - frame->startPts();
        if (pos < 0)
            pos = 0;
        m_positionUs.store(pos, std::memory_order_relaxed);
        if (m_context->clock.rebaseNextVideo.exchange(false, std::memory_order_acq_rel)) {
            m_context->clock.originPts.store(frame->pts(), std::memory_order_release);
            m_context->clock.useOrigin.store(true, std::memory_order_release);
            m_context->clock.startTime = 0;
        }
    }

    emit frameFinished(frame);
}
