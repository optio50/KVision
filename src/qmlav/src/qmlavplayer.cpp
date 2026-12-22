#include "pausedpicture.h"
#include "qmlavplayer.h"
#include "qmlavhwoutput.h"
#include <QDateTime>
#include <QDebug>
#include <QImage>
#include <QMutexLocker>
#include <QVector>
#include <atomic>

static std::atomic<int> s_qmlAvPlayerCount{0};

// QPulseAudioOutput's destructor calls processEvents() while it is still on the stack.
// Opening the archive mutes every tile and drops every live stream at once, so that
// processEvents deletes the next tile's output before the first destructor has finished.
// Those deletes are held until the destructor that is running has returned.
namespace {
int s_audioReleaseDepth = 0;
QVector<QAudioOutput *> s_deferredAudioOutputs;

void destroyAudioOutput(QAudioOutput *output)
{
    if (!output) {
        return;
    }
    if (s_audioReleaseDepth > 0) {
        s_deferredAudioOutputs.append(output);
        return;
    }

    ++s_audioReleaseDepth;
    delete output;
    --s_audioReleaseDepth;

    while (s_audioReleaseDepth == 0 && !s_deferredAudioOutputs.isEmpty()) {
        QAudioOutput *next = s_deferredAudioOutputs.takeLast();
        ++s_audioReleaseDepth;
        delete next;
        --s_audioReleaseDepth;
    }
}
}

QmlAVPlayer::QmlAVPlayer(QObject *parent)
    : QObject(parent)
    , m_complete(false)
    , m_demuxer(nullptr)
    , m_videoSurface(nullptr)
    , m_audioOutput(nullptr)
{
    int current = ++s_qmlAvPlayerCount;
    if (qgetenv("CCTV_DEBUG_MEMORY") == "1")
        qDebug() << "[MEM-TRACK] Created QmlAVPlayer. Total active:" << current;

    qRegisterMetaType<QList<QVideoFrame::PixelFormat>>();

    m_playTimer.setSingleShot(true);
    connect(&m_playTimer, &QTimer::timeout, this, &QmlAVPlayer::play);
}

QmlAVPlayer::~QmlAVPlayer()
{
    int current = --s_qmlAvPlayerCount;
    if (qgetenv("CCTV_DEBUG_MEMORY") == "1")
        qDebug() << "[MEM-TRACK] Destroyed QmlAVPlayer. Total active:" << current;

    stop();
    releaseAudioOutput();
}

void QmlAVPlayer::componentComplete()
{
    if (m_autoPlay) {
        play();
    } else if (m_autoLoad) {
        load();
    }

    m_complete = true;
}

double QmlAVPlayer::bytesRead() const
{
    double val = m_demuxer ? static_cast<double>(m_demuxer->bytesRead()) : 0.0;
    qDebug() << "QmlAVPlayer::bytesRead:" << val;
    return val;
}

void QmlAVPlayer::play()
{
    logDebug() << "play()";

    if (load()) {
        m_demuxer->start();
        if (m_paused)
            m_demuxer->setPaused(true);
    }
}

void QmlAVPlayer::setPaused(bool paused)
{
    if (m_paused == paused)
        return;
    m_paused = paused;
    if (m_demuxer)
        m_demuxer->setPaused(paused);
    if (paused)
        m_audioIODevice.clear();
    emit pausedChanged();
}

void QmlAVPlayer::seekMs(qint64 positionMs)
{
    if (!m_demuxer)
        return;
    const qint64 duration = durationMs();
    if (duration <= 0)
        return;
    if (positionMs < 0)
        positionMs = 0;
    if (positionMs > duration)
        positionMs = duration;
    m_demuxer->requestSeek(positionMs * 1000);
    m_audioIODevice.clear();
}

qint64 QmlAVPlayer::positionMs() const
{
    if (!m_demuxer)
        return 0;
    return m_demuxer->positionUs() / 1000;
}

qint64 QmlAVPlayer::durationMs() const
{
    if (!m_demuxer)
        return 0;
    return m_demuxer->durationUs() / 1000;
}

void QmlAVPlayer::stop()
{
    if (m_stopping.exchange(true)) {
        return;
    }

    if (m_paused) {
        m_paused = false;
        emit pausedChanged();
    }

    setStatus(QMediaPlayer::NoMedia);

    bool wasStopped = (m_playbackState == QMediaPlayer::StoppedState);
    if (!wasStopped) {
        qDebug() << "[QmlAVPlayer]" << this << "stop() called from state:" << m_playbackState << "source:" << m_source.toDisplayString();
    }

    // Copy while the decoder is still alive. The chip texture turns green once
    // the stream is dropped. The copy is plain bytes, so the tile can keep it.
    const bool keepFrame = m_holdLastFrame;
    m_holdLastFrame = false;
    QImage still;
    if (keepFrame && m_shownPicture)
        still = m_shownPicture->ownedImage();
    m_shownPicture.reset();

    if (m_demuxer) {
        disconnect(m_demuxer, nullptr, this, nullptr);
        delete m_demuxer;
        m_demuxer = nullptr;
    }
    {
        QMutexLocker lock(&m_liveVideoMutex);
        m_liveVideo.take();
    }
    m_hardwareRejectSent = false;
    // The stream is gone, so is its codec (this also covers the early return just below).
    setVideoCodec(QString());
    
    if (wasStopped) {
        m_stopping.store(false);
        return;
    }

    // The archive pause keeps the copied picture. Anything else, and a pause
    // with nothing copied, paints black instead of the freed chip texture.
    if (m_videoSurface)
        presentOwnedPicture(keepFrame ? still : QImage());

    releaseAudioOutput();
    {
        QMutexLocker lock(&m_fpsMutex);
        m_fpsCounter = 0;
        m_lastFpsTime = 0;
    }
    if (m_fps != 0) {
        m_fps = 0;
        emit fpsChanged();
    }

    setPlaybackState(QMediaPlayer::StoppedState);
    setHasVideo(false);
    setVideoCodec(QString());
    setHasAudio(false);
    setFramePresented(false);
    m_stopping.store(false);
}

void QmlAVPlayer::presentOwnedPicture(const QImage &picture)
{
    if (!m_videoSurface)
        return;
    QImage still = picture;
    if (!pausedPictureIsOwned(still.width(), still.height())) {
        still = QImage(1, 1, QImage::Format_RGB32);
        still.fill(Qt::black);
    } else if (still.format() != QImage::Format_RGB32) {
        still = still.convertToFormat(QImage::Format_RGB32);
    }
    if (m_videoSurface->isActive())
        m_videoSurface->stop();
    QVideoSurfaceFormat format(still.size(), QVideoFrame::Format_RGB32);
    if (!m_videoSurface->start(format))
        return;
    m_videoSurface->present(QVideoFrame(still));
}

void QmlAVPlayer::setCovered(bool covered)
{
    if (m_covered == covered)
        return;
    m_covered = covered;
    // The next picture is shown as soon as this camera is on screen again.
    m_coveredArrivals = 0;
    emit coveredChanged();
}

void QmlAVPlayer::setVideoSurface(QAbstractVideoSurface *surface)
{
    qDebug() << "[QmlAVPlayer]" << this << "setVideoSurface old:" << m_videoSurface << "new:" << surface << "playbackState:" << m_playbackState;
    if (m_videoSurface != surface) {
        if (m_videoSurface && m_videoSurface->isActive()) {
            m_videoSurface->stop();
        }
        m_videoSurface = surface;
    }
}

void QmlAVPlayer::frameHandler(const std::shared_ptr<QmlAVFrame> frame)
{
    if (!m_demuxer) {
        return;
    }
    if (m_playbackState == QMediaPlayer::PlayingState) {
        if (frame->type() == QmlAVFrame::TypeVideo) {
            const bool live = frame->realTime();
            if (!presentCoveredLiveFrame(m_covered, true, live, m_coveredArrivals)) {
                ++m_coveredArrivals;
                return;
            }
            if (m_covered && live)
                ++m_coveredArrivals;

            auto vf = std::static_pointer_cast<QmlAVVideoFrame>(frame);
            QVideoFrame qvf = *vf;

            if (m_videoSurface) {
                if (m_videoSurface->isActive() && m_videoSurface->surfaceFormat().frameSize() != qvf.size()) {
                    m_videoSurface->stop();
                }

                if (!m_videoSurface->isActive()) {
                    QVideoSurfaceFormat f(qvf.size(), qvf.pixelFormat(), qvf.handleType());

                    AVRational sar = {1, 1};
                    auto dar = QmlAVOptions(m_avOptions).aspectRatio();
                    if (!dar.has_value()) {
                        sar = vf->sampleAspectRatio();
                    } else {
                        // Just divide the DAR by the Frame size and reduce the fraction
                        av_reduce(&sar.num, &sar.den,
                                  dar->num * vf->size().height(),
                                  dar->den * vf->size().width(),
                                  1024 * 1024);
                        logDebug() << "Force Aspect Ratio "
                                  << vf->size().width() << "x" << vf->size().height()
                                  << " [SAR " << sar.num << ":" << sar.den << " DAR " << dar->num << ":" << dar->den << "]";
                    }
                    f.setPixelAspectRatio(sar.num, sar.den);

                    f.setYCbCrColorSpace(vf->colorSpace());
                    logDebug() << "Starting with: "
                               << "QVideoSurfaceFormat(" << f.pixelFormat() << ", " << f.frameSize()
                               << ", viewport=" << f.viewport() << ", pixelAspectRatio=" << f.pixelAspectRatio()
                               << ", handleType=" << f.handleType() <<  ", yCbCrColorSpace=" << f.yCbCrColorSpace()
                               << ')';
                    if (!m_videoSurface->start(f)) {
                        logDebug() << "Error starting the video surface presenting frames. Waiting for surface to release.";
                        if (qvf.handleType() == QAbstractVideoBuffer::GLTextureHandle && !m_hardwareRejectSent) {
                            m_hardwareRejectSent = true;
                            rejectHardware();
                        }
                        return;
                    }

                    setHasVideo(true);
                }

                if (m_videoSurface->isActive()) {
                    const bool presented = m_videoSurface->present(qvf);
                    std::shared_ptr<QmlAVHWOutput> hw;
                    if (vf->videoDecoder())
                        hw = vf->videoDecoder()->hwOutput();
                    const bool glRejected = qvf.handleType() == QAbstractVideoBuffer::GLTextureHandle
                            && (!presented || (hw && hw->handleFailed()));
                    if (presented && !glRejected) {
                        m_shownPicture = vf;
                        noteFramePresented();
                        if (!m_hasVideo) {
                            setHasVideo(true);
                        }
                    } else {
                        if (glRejected && !m_hardwareRejectSent) {
                            m_hardwareRejectSent = true;
                            if (hw && hw->graphicsRowWider()) {
                                announceGraphicsRowOnce(m_graphicsRowCameraKey, m_graphicsRowCameraName,
                                                        hw->graphicsPictureWidth(), hw->graphicsPictureHeight());
                            }
                            rejectHardware();
                        } else if (!presented) {
                            m_videoSurface->stop();
                        }
                    }
                }

            }
        } else if (frame->type() == QmlAVFrame::TypeAudio) {
            if (m_muted) {
                return;
            }
            auto af = std::static_pointer_cast<QmlAVAudioFrame>(frame);

            m_audioIODevice.enqueue(af);

            if (af->audioFormat().isValid()) {
                auto f = af->audioFormat();
                if (!m_audioOutput) {
                    logDebug() << "Starting with: " << f;
                    auto outputDevice = QAudioDeviceInfo::defaultOutputDevice();
                    m_audioOutput = new QAudioOutput(outputDevice, f);
                    m_audioOutput->setVolume(QAudio::convertVolume(m_volume,
                                                                   QAudio::LogarithmicVolumeScale,
                                                                   QAudio::LinearVolumeScale));
                    // NOTE: When use start() with a internal pointer to QIODevice we have a bug https://bugreports.qt.io/browse/QTBUG-60575 "infinite loop"
                    // at a volume other than 1.0f. In addition, the use of a buffer (as queue) improves sound quality.
                    m_audioOutput->start(&m_audioIODevice);
                    setHasAudio(true);
                } else {
                    if (m_audioOutput->format() != f) {
                        logDebug() << "Audio format changed, recreating QAudioOutput. Old:" << m_audioOutput->format() << "New:" << f;
                        QAudioOutput *oldOutput = m_audioOutput;
                        m_audioOutput = nullptr;
                        oldOutput->stop();
                        destroyAudioOutput(oldOutput);
                        auto outputDevice = QAudioDeviceInfo::defaultOutputDevice();
                        m_audioOutput = new QAudioOutput(outputDevice, f);
                        m_audioOutput->setVolume(QAudio::convertVolume(m_volume,
                                                                       QAudio::LogarithmicVolumeScale,
                                                                       QAudio::LinearVolumeScale));
                        m_audioOutput->start(&m_audioIODevice);
                    } else if (m_audioOutput->state() == QAudio::StoppedState) {
                        logDebug() << "Reusing existing QAudioOutput with same format";
                        m_audioOutput->start(&m_audioIODevice);
                    }
                }
            }
        }
    }
}

void QmlAVPlayer::setAVOptions(QVariantMap avOptions)
{
    if (m_avOptions == avOptions) {
        return;
    }

    m_avOptions = avOptions;

    reset();

    emit avOptionsChanged(avOptions);
}

void QmlAVPlayer::setAutoLoad(QmlAVPropertyType<bool> autoLoad)
{
    if (m_autoLoad == autoLoad) {
        return;
    }

    m_autoLoad = autoLoad;

    if (m_complete && autoLoad) {
        load();
    }

    emit autoLoadChanged(autoLoad);
}

void QmlAVPlayer::setAutoPlay(QmlAVPropertyType<bool> autoPlay)
{
    if (m_autoPlay == autoPlay) {
        return;
    }

    m_autoPlay = autoPlay;

    if (m_complete && autoPlay) {
        play();
    }

    emit autoPlayChanged(autoPlay);
}

void QmlAVPlayer::setAudioSource(const QUrl &source)
{
    const QUrl next = source.isValid() ? source : QUrl();
    if (m_audioSource == next && m_audioArmed)
        return;
    m_audioSource = next;
    m_audioArmed = true;
    emit audioSourceChanged();
}

void QmlAVPlayer::setSource(QmlAVPropertyType<QUrl> source)
{
    if (m_source == source) {
        m_holdLastFrame = false;
        m_audioArmed = false;
        return;
    }

    logDebug() << QString("setSource(source=%1)").arg(source.toDisplayString());

    // A camera open does not arm a sound file. An empty source drops one that was armed.
    if (!m_audioArmed || source.isEmpty())
        m_audioSource = QUrl();
    m_audioArmed = false;

    m_source = source;
    if (m_lastFrameAtMs != 0) {
        m_lastFrameAtMs = 0;
        emit lastFrameAtMsChanged();
    }

    reset();

    emit sourceChanged(source);
}

void QmlAVPlayer::noteDecodedVideoFrame()
{
    // The decoder thread calls this, before a live tile keeps only the newest
    // picture. The hover number has to follow the stream, including a main
    // picture the window has not finished drawing.
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    int frames = 0;
    qint64 elapsedMs = 0;
    {
        QMutexLocker lock(&m_fpsMutex);
        if (m_lastFpsTime == 0)
            m_lastFpsTime = nowMs;
        ++m_fpsCounter;
        elapsedMs = nowMs - m_lastFpsTime;
        if (elapsedMs < 1000)
            return;
        frames = m_fpsCounter;
        m_fpsCounter = 0;
        m_lastFpsTime = nowMs;
    }
    const int fps = streamFramesPerSecond(frames, elapsedMs);
    QMetaObject::invokeMethod(this, [this, fps]() {
        if (m_playbackState != QMediaPlayer::PlayingState)
            return;
        if (m_fps != fps) {
            m_fps = fps;
            emit fpsChanged();
        }
    }, Qt::QueuedConnection);
}

void QmlAVPlayer::enqueueFrame(const std::shared_ptr<QmlAVFrame> &frame)
{
    if (!frame)
        return;
    if (frame->type() == QmlAVFrame::TypeVideo)
        noteDecodedVideoFrame();

    // The decoder thread calls this. Live video keeps the newest frame and posts
    // one flush. Audio and file playback are posted as they arrive.
    if (!coalesceLiveVideo(frame->type() == QmlAVFrame::TypeVideo, frame->realTime())) {
        const std::shared_ptr<QmlAVFrame> deliver = frame;
        QMetaObject::invokeMethod(this, [this, deliver]() { frameHandler(deliver); }, Qt::QueuedConnection);
        return;
    }

    bool schedule = false;
    {
        QMutexLocker lock(&m_liveVideoMutex);
        schedule = m_liveVideo.push(frame);
    }
    if (schedule)
        QMetaObject::invokeMethod(this, [this]() { flushLiveVideo(); }, Qt::QueuedConnection);
}

void QmlAVPlayer::flushLiveVideo()
{
    std::shared_ptr<QmlAVFrame> frame;
    {
        QMutexLocker lock(&m_liveVideoMutex);
        std::optional<std::shared_ptr<QmlAVFrame>> taken = m_liveVideo.take();
        if (taken)
            frame = std::move(*taken);
    }
    if (frame)
        frameHandler(frame);
}

void QmlAVPlayer::rejectHardware()
{
    QMetaObject::invokeMethod(this, [this]() { emit hardwareRejected(); }, Qt::QueuedConnection);
}

void QmlAVPlayer::noteFramePresented()
{
    if (!m_framePresented)
        setFramePresented(true);
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (m_lastFrameAtMs != nowMs) {
        m_lastFrameAtMs = nowMs;
        emit lastFrameAtMsChanged();
    }
}

void QmlAVPlayer::setMuted(QmlAVPropertyType<bool> muted)
{
    if (m_muted == muted) {
        return;
    }

    m_muted = muted;

    if (m_muted) {
        releaseAudioOutput();
    }

    emit mutedChanged(muted);
}

void QmlAVPlayer::setDecodeAudio(QmlAVPropertyType<bool> decodeAudio)
{
    if (m_decodeAudio == decodeAudio)
        return;

    m_decodeAudio = decodeAudio;
    if (m_demuxer)
        m_demuxer->setDecodeAudio(decodeAudio);
    emit decodeAudioChanged(decodeAudio);
}

void QmlAVPlayer::releaseAudioOutput()
{
    if (!m_audioOutput) {
        return;
    }

    QAudioOutput *output = m_audioOutput;
    m_audioOutput = nullptr;

    // stop() can emit stateChanged and, through the Pulse destructor's processEvents(),
    // end up back in here for a different tile. Count this whole release as one level.
    const bool nested = s_audioReleaseDepth > 0;
    if (!nested) {
        ++s_audioReleaseDepth;
    }
    output->stop();
    m_audioIODevice.clear();
    if (nested) {
        s_deferredAudioOutputs.append(output);
        return;
    }
    delete output;
    --s_audioReleaseDepth;

    while (s_audioReleaseDepth == 0 && !s_deferredAudioOutputs.isEmpty()) {
        QAudioOutput *next = s_deferredAudioOutputs.takeLast();
        ++s_audioReleaseDepth;
        delete next;
        --s_audioReleaseDepth;
    }
}

void QmlAVPlayer::setVolume(QmlAVPropertyType<double> volume)
{
    if (qFuzzyCompare(m_volume, volume)) {
        return;
    }

    m_volume = volume;

    if (m_audioOutput) {
        m_audioOutput->setVolume(QAudio::convertVolume(volume,
                                                       QAudio::LogarithmicVolumeScale,
                                                       QAudio::LinearVolumeScale));
    }

    emit volumeChanged(volume);
}

bool QmlAVPlayer::load()
{
    if (!m_demuxer && m_source.isValid()) {
        m_demuxer = new QmlAVDemuxer();
        m_demuxer->setDecodeAudio(m_decodeAudio);

        connect(m_demuxer, &QmlAVDemuxer::frameFinished, this,
                [this](const std::shared_ptr<QmlAVFrame> &frame) { enqueueFrame(frame); },
                Qt::DirectConnection);
        connect(m_demuxer, &QmlAVDemuxer::playbackStateChanged, this, &QmlAVPlayer::setPlaybackState, Qt::QueuedConnection);
        connect(m_demuxer, &QmlAVDemuxer::mediaStatusChanged, this, &QmlAVPlayer::setStatus, Qt::QueuedConnection);

        m_demuxer->setSeparateAudioUrl(m_audioSource);
        m_demuxer->load(m_source, m_avOptions);

        return true;
    }

    return false;
}

void QmlAVPlayer::stateMachine()
{
    logDebug() << QString("stateMachine[m_status=%1; m_playbackState=%2]()").arg(m_status).arg(m_playbackState);

    if (m_playbackState == QMediaPlayer::PausedState) {
        // TODO: Implement it
        logInfo() << QString("%1:%2 Not implemented!").arg(__FILE__).arg(__LINE__);
    } else if (m_playbackState == QMediaPlayer::StoppedState) {
        switch (m_status) {
        case QMediaPlayer::NoMedia:
        case QMediaPlayer::EndOfMedia:
        case QMediaPlayer::InvalidMedia: {
            // Internal demuxer interrupt
            if (m_demuxer) {
                stop();

                if (m_loops == -1 /*MediaPlayer.Infinite*/) {
                    m_playTimer.start(1000);
                }
            }

            break;
        }
        default:
            break;
        }
    }
}

void QmlAVPlayer::reset()
{
    if (m_complete) {
        stop();

        if (m_autoPlay) {
            play();
        } else if (m_autoLoad) {
            load();
        }
    }
}

void QmlAVPlayer::setPlaybackState(const QMediaPlayer::State state)
{
    if (!m_demuxer && state != QMediaPlayer::StoppedState) {
        return;
    }
    if (m_playbackState == state) {
        return;
    }

    logDebug() << QString("setPlaybackState(state=%1)").arg(state);

    m_playbackState = state;

    if (sender()) {
        stateMachine();
    }

    emit playbackStateChanged(state);
}

void QmlAVPlayer::setStatus(const QMediaPlayer::MediaStatus status)
{
    if (!m_demuxer && status != QMediaPlayer::NoMedia) {
        return;
    }
    if (m_status == status) {
        return;
    }

    logDebug() << QString("setStatus(status=%1)").arg(status);

    m_status = status;

    if (m_status == QMediaPlayer::LoadedMedia || m_status == QMediaPlayer::BufferedMedia) {
        if (m_demuxer) {
            setHasVideo(m_demuxer->hasVideo());
            setHasAudio(m_demuxer->hasAudio());
        }
    }

    stateMachine();

    emit statusChanged(status);
}

void QmlAVPlayer::setVideoCodec(const QString &codec)
{
    if (m_videoCodec == codec) {
        return;
    }
    m_videoCodec = codec;
    emit videoCodecChanged(codec);
}

void QmlAVPlayer::setHasVideo(bool hasVideo)
{
    if (hasVideo && m_demuxer) {
        setVideoCodec(m_demuxer->videoCodec());
    }
    if (m_hasVideo == hasVideo) {
        return;
    }

    logDebug() << QString("setHasVideo(hasVideo=%1)").arg(hasVideo);

    m_hasVideo = hasVideo;

    emit hasVideoChanged(hasVideo);
}

void QmlAVPlayer::setHasAudio(bool hasAudio)
{
    if (m_hasAudio == hasAudio) {
        return;
    }

    logDebug() << QString("setHasAudio(hasAudio=%1)").arg(hasAudio);

    m_hasAudio = hasAudio;

    emit hasAudioChanged(hasAudio);
}

void QmlAVPlayer::setFramePresented(bool framePresented)
{
    if (m_framePresented == framePresented) {
        return;
    }

    logDebug() << QString("setFramePresented(framePresented=%1)").arg(framePresented);

    m_framePresented = framePresented;

    emit framePresentedChanged(framePresented);
}
