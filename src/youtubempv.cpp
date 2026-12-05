#include "youtubempv.h"

#include "youtube.h"

#include <QByteArray>
#include <QDateTime>
#include <QGuiApplication>
#include <QMutex>
#include <QMutexLocker>
#include <QOpenGLContext>
#include <QPointer>
#include <QProcess>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFramebufferObjectFormat>
#include <QQuickWindow>
#include <QTimer>

#include <atomic>
#include <clocale>

#include <X11/Xlib.h>

extern "C" {
#include <mpv/client.h>
#include <mpv/render.h>
#include <mpv/render_gl.h>
}

struct YoutubeMpvItem::Core {
    QMutex mutex;
    mpv_handle *mpv = nullptr;
    mpv_render_context *render = nullptr;
    Display *x11 = nullptr;
    int renderers = 0;
    bool itemGone = false;
};

namespace {

void *getProc(void *, const char *name)
{
    QOpenGLContext *gl = QOpenGLContext::currentContext();
    if (!gl)
        return nullptr;
    return reinterpret_cast<void *>(gl->getProcAddress(QByteArray(name)));
}

void wakeMpv(void *ctx)
{
    QMetaObject::invokeMethod(static_cast<YoutubeMpvItem *>(ctx), "dispatch", Qt::QueuedConnection);
}

void requestFrame(void *ctx)
{
    auto *item = static_cast<YoutubeMpvItem *>(ctx);
    QMetaObject::invokeMethod(item, "onRenderUpdate", Qt::QueuedConnection);
}

} // namespace

class YoutubeMpvRenderer : public QQuickFramebufferObject::Renderer
{
public:
    explicit YoutubeMpvRenderer(YoutubeMpvItem *item)
        : m_item(item)
        , m_core(item ? item->core() : QSharedPointer<YoutubeMpvItem::Core>())
        , m_window(item ? item->window() : nullptr)
    {
    }

    ~YoutubeMpvRenderer() override
    {
        mpv_handle *leftover = nullptr;
        Display *x11 = nullptr;
        if (m_ctx && m_owner) {
            mpv_render_context_set_update_callback(m_ctx, nullptr, nullptr);
            mpv_render_context_free(m_ctx);
        }
        if (m_core) {
            QMutexLocker lock(&m_core->mutex);
            if (m_owner) {
                x11 = m_core->x11;
                m_core->x11 = nullptr;
            }
            if (m_owner && m_core->render == m_ctx)
                m_core->render = nullptr;
            if (m_core->renderers > 0)
                m_core->renderers--;
            if (m_core->itemGone && m_core->renderers == 0 && m_core->mpv) {
                leftover = m_core->mpv;
                m_core->mpv = nullptr;
            }
        }
        m_ctx = nullptr;
        if (x11)
            XCloseDisplay(x11);
        if (!leftover)
            return;
        // The core is only used from the GUI thread. This destructor runs on the render thread.
        QMetaObject::invokeMethod(qApp, [leftover]() {
            mpv_terminate_destroy(leftover);
        }, Qt::QueuedConnection);
    }

    void render() override
    {
        if (!m_ctx && m_item) {
            if (!m_window)
                m_window = m_item->window();
            m_ctx = m_item->initRenderGl(&m_owner);
        }
        if (!m_ctx)
            return;
        QOpenGLFramebufferObject *fbo = framebufferObject();
        if (!fbo)
            return;
        if (m_item)
            m_item->drawFrame(m_ctx, static_cast<int>(fbo->handle()), fbo->width(), fbo->height());
        if (m_window)
            m_window->resetOpenGLState();
    }

    QOpenGLFramebufferObject *createFramebufferObject(const QSize &size) override
    {
        QOpenGLFramebufferObjectFormat format;
        format.setAttachment(QOpenGLFramebufferObject::NoAttachment);
        return new QOpenGLFramebufferObject(size, format);
    }

private:
    QPointer<YoutubeMpvItem> m_item;
    QSharedPointer<YoutubeMpvItem::Core> m_core;
    QPointer<QQuickWindow> m_window;
    mpv_render_context *m_ctx = nullptr;
    bool m_owner = false;
};

YoutubeMpvItem::YoutubeMpvItem(QQuickItem *parent)
    : QQuickFramebufferObject(parent)
    , m_core(new Core)
{
    // mpv draws this framebuffer with the top of the picture at the top.
    // Mirroring it turns the channel upside down.
    setMirrorVertically(false);
}

YoutubeMpvItem::~YoutubeMpvItem()
{
    m_alive.store(false);
    if (m_pick && m_pick->state() != QProcess::NotRunning) {
        m_pick->kill();
        m_pick->waitForFinished(200);
    }
    mpv_handle *leftover = nullptr;
    if (m_core) {
        QMutexLocker lock(&m_core->mutex);
        m_core->itemGone = true;
        if (m_core->mpv)
            mpv_set_wakeup_callback(m_core->mpv, nullptr, nullptr);
        if (m_core->render)
            mpv_render_context_set_update_callback(m_core->render, nullptr, nullptr);
        // The render thread frees the GL context, then destroys the core.
        // Destroying it here while that context still exists crashes.
        if (m_core->renderers == 0 && m_core->mpv) {
            leftover = m_core->mpv;
            m_core->mpv = nullptr;
        }
    }
    if (leftover)
        mpv_terminate_destroy(leftover);
}

QQuickFramebufferObject::Renderer *YoutubeMpvItem::createRenderer() const
{
    if (m_core) {
        QMutexLocker lock(&m_core->mutex);
        m_core->renderers++;
    }
    return new YoutubeMpvRenderer(const_cast<YoutubeMpvItem *>(this));
}

QString YoutubeMpvItem::ytdlProgram()
{
    return youtubeYtdlProgramPath();
}

bool YoutubeMpvItem::ensureCore()
{
    if (!m_alive.load() || !m_core)
        return false;
    if (m_core->mpv)
        return true;
    // QGuiApplication sets LC_NUMERIC to the desktop locale. libmpv then
    // returns no player. The category has to stay C for as long as mpv runs.
    std::setlocale(LC_NUMERIC, "C");
    mpv_handle *mpv = mpv_create();
    if (!mpv)
        return false;

    auto opt = [mpv](const char *key, const char *value) {
        mpv_set_option_string(mpv, key, value);
    };
    // Personal mpv.conf and yt-dlp.conf stay out. The user's yt-dlp.conf remuxes
    // a download into ~/Videos. ignore-config stops that. The signed address is
    // not logged: quiet, and this code never prints a filename.
    opt("config", "no");
    opt("load-scripts", "no");
    opt("terminal", "no");
    opt("quiet", "yes");
    opt("msg-level", "all=no");
    // libmpv is the gpu renderer aimed at this tile. vo=gpu would open its own
    // window. hwdec=vaapi is the terminal's decoder. It needs the X11 display
    // passed when the picture is created.
    opt("vo", "libmpv");
    opt("hwdec", "vaapi");
    opt("idle", "yes");
    opt("force-window", "no");
    opt("keep-open", "yes");
    opt("osc", "no");
    opt("osd-level", "0");
    opt("input-default-bindings", "no");
    opt("input-vo-keyboard", "no");
    opt("audio-client-name", "KVision");
    opt("video-timing-offset", "0");
    opt("ytdl", "yes");
    opt("ytdl-raw-options", "ignore-config=,no-playlist=");
    // The format pair is filled in after yt-dlp lists the page. An empty
    // selector would make the hook ask for bestvideo before that pair exists.
    opt("ytdl-format", "ytdl");

    QString opts = QStringLiteral("ytdl_hook-try_ytdl_first=yes");
    const QString ytdl = ytdlProgram();
    if (!ytdl.isEmpty())
        opts += QStringLiteral(",ytdl_hook-ytdl_path=") + ytdl;
    const QByteArray optsUtf8 = opts.toUtf8();
    opt("script-opts", optsUtf8.constData());

    const int initRc = mpv_initialize(mpv);
    if (initRc < 0) {
        mpv_terminate_destroy(mpv);
        qInfo() << "[Player] YouTube player did not start.";
        return false;
    }
    mpv_set_wakeup_callback(mpv, &wakeMpv, this);
    mpv_observe_property(mpv, 1, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, 2, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, 3, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(mpv, 4, "eof-reached", MPV_FORMAT_FLAG);
    mpv_observe_property(mpv, 5, "height", MPV_FORMAT_INT64);
    mpv_observe_property(mpv, 6, "hwdec-current", MPV_FORMAT_STRING);

    QMutexLocker lock(&m_core->mutex);
    if (m_core->itemGone || !m_alive.load()) {
        lock.unlock();
        mpv_terminate_destroy(mpv);
        return false;
    }
    m_core->mpv = mpv;
    lock.unlock();
    applyVolume();
    applyMute();
    applyPause();
    return true;
}

mpv_handle *YoutubeMpvItem::handle() const
{
    return m_core ? m_core->mpv : nullptr;
}

void YoutubeMpvItem::applyVolume()
{
    mpv_handle *mpv = handle();
    if (!mpv)
        return;
    double vol = qBound(0.0, m_volume, 1.0) * 100.0;
    mpv_set_property(mpv, "volume", MPV_FORMAT_DOUBLE, &vol);
}

void YoutubeMpvItem::applyMute()
{
    mpv_handle *mpv = handle();
    if (!mpv)
        return;
    int flag = m_muted ? 1 : 0;
    mpv_set_property(mpv, "mute", MPV_FORMAT_FLAG, &flag);
}

void YoutubeMpvItem::applyPause()
{
    mpv_handle *mpv = handle();
    if (!mpv)
        return;
    int flag = m_paused ? 1 : 0;
    mpv_set_property(mpv, "pause", MPV_FORMAT_FLAG, &flag);
}

void YoutubeMpvItem::setVolume(qreal volume)
{
    volume = qBound(0.0, volume, 1.0);
    if (m_volume == volume)
        return;
    m_volume = volume;
    applyVolume();
    emit volumeChanged();
}

void YoutubeMpvItem::setMuted(bool muted)
{
    if (m_muted == muted)
        return;
    m_muted = muted;
    applyMute();
    emit mutedChanged();
}

void YoutubeMpvItem::setPaused(bool paused)
{
    if (m_paused == paused)
        return;
    m_paused = paused;
    if (!paused)
        m_lastFrameAtMs = QDateTime::currentMSecsSinceEpoch();
    applyPause();
    emit pausedChanged();
}

void YoutubeMpvItem::setStatus(QMediaPlayer::MediaStatus status)
{
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}

void YoutubeMpvItem::setEnded(bool ended)
{
    if (m_ended == ended)
        return;
    m_ended = ended;
    emit endedChanged();
}

void YoutubeMpvItem::markFrame()
{
    if (m_paused)
        return;
    m_lastFrameAtMs = QDateTime::currentMSecsSinceEpoch();
    if (!m_framePresented) {
        m_framePresented = true;
        if (m_status == QMediaPlayer::LoadingMedia || m_status == QMediaPlayer::LoadedMedia
                || m_status == QMediaPlayer::BufferingMedia)
            setStatus(QMediaPlayer::BufferedMedia);
        emit framePresentedChanged();
    }
}

void YoutubeMpvItem::loadPage(const QString &page, int quality, double resumeMs)
{
    if (page.isEmpty()) {
        stop();
        return;
    }
    if (!ensureCore()) {
        setStatus(QMediaPlayer::InvalidMedia);
        return;
    }
    m_pendingPage = page;
    m_pendingResume = resumeMs;
    m_pendingQuality = quality;
    m_streamReady = false;
    m_expecting = true;
    m_loggedHeight = 0;
    m_positionMs = 0;
    m_durationMs = 0;
    m_lastFrameAtMs = 0;
    if (m_framePresented) {
        m_framePresented = false;
        emit framePresentedChanged();
    }
    setEnded(false);
    setStatus(QMediaPlayer::LoadingMedia);
    beginPick();
    // The item may have been hidden until this page. Ask for a draw so the
    // picture target exists before yt-dlp returns.
    update();
}

void YoutubeMpvItem::beginPick()
{
    if (!m_pick) {
        m_pick = new QProcess(this);
        m_pickTimer = new QTimer(this);
        m_pickTimer->setSingleShot(true);
        connect(m_pickTimer, &QTimer::timeout, this, [this]() {
            if (m_pick && m_pick->state() != QProcess::NotRunning)
                m_pick->kill();
        });
        connect(m_pick, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, [this](int exitCode, QProcess::ExitStatus) { finishPick(exitCode); });
        connect(m_pick, &QProcess::readyReadStandardOutput, this, [this]() {
            if (m_pick)
                m_pickOut += m_pick->readAllStandardOutput();
        });
        connect(m_pick, &QProcess::readyReadStandardError, this, [this]() {
            if (m_pick)
                m_pickErr += m_pick->readAllStandardError();
        });
    }
    if (m_pick->state() != QProcess::NotRunning) {
        m_pick->setProperty("generation", -1);
        m_pick->kill();
        m_pick->waitForFinished(1000);
    }
    const QString bin = ytdlProgram();
    if (bin.isEmpty() || m_pendingPage.isEmpty()) {
        m_expecting = false;
        setStatus(QMediaPlayer::InvalidMedia);
        qInfo() << "[Player] YouTube did not start.";
        return;
    }
    m_pickOut.clear();
    m_pickErr.clear();
    ++m_pickGeneration;
    m_pick->setProperty("generation", m_pickGeneration);
    m_pickTimer->start(20000);
    // The same list a person reads with yt-dlp -F. The signed addresses in the
    // JSON are discarded after the format ids are chosen.
    m_pick->start(bin, {
        QStringLiteral("--ignore-config"),
        QStringLiteral("--no-playlist"),
        QStringLiteral("--no-warnings"),
        QStringLiteral("-J"),
        m_pendingPage
    });
}

void YoutubeMpvItem::finishPick(int exitCode)
{
    if (!m_alive.load() || !m_pick)
        return;
    if (m_pick->property("generation").toInt() != m_pickGeneration)
        return;
    if (m_pickTimer)
        m_pickTimer->stop();
    m_pickOut += m_pick->readAllStandardOutput();
    m_pickErr += m_pick->readAllStandardError();
    const QString page = m_pendingPage;
    const int quality = m_pendingQuality;
    const YouTubePicture picture = youtubePickPicture(youtubeFormatsFromJson(m_pickOut), quality);
    m_pickOut.clear();
    m_pickErr.clear();
    if (page.isEmpty())
        return;
    const QString spec = youtubeStreamSpec(picture.videoId, picture.audioId);
    mpv_handle *mpv = handle();
    if (exitCode != 0 || spec.isEmpty() || !mpv) {
        m_expecting = false;
        setStatus(QMediaPlayer::InvalidMedia);
        qInfo() << "[Player] YouTube did not start.";
        return;
    }
    const QByteArray specUtf8 = spec.toUtf8();
    const QByteArray raw = youtubeMpvRawOptions(spec).toUtf8();
    if (mpv_set_property_string(mpv, "ytdl-format", specUtf8.constData()) < 0
            || mpv_set_property_string(mpv, "ytdl-raw-options", raw.constData()) < 0) {
        m_expecting = false;
        setStatus(QMediaPlayer::InvalidMedia);
        qInfo() << "[Player] YouTube did not start.";
        return;
    }
    m_streamReady = true;
    qInfo() << "[Player] YouTube stream" << spec;
    if (m_core && m_core->render)
        flushPending();
    else
        update();
}

void YoutubeMpvItem::flushPending()
{
    mpv_handle *mpv = handle();
    if (!mpv || !m_streamReady || m_pendingPage.isEmpty())
        return;
    if (!m_core || !m_core->render)
        return;
    const QByteArray url = m_pendingPage.toUtf8();
    m_pendingPage.clear();
    int rc = 0;
    if (m_pendingResume >= 0) {
        const QByteArray start = QByteArray("start=") + QByteArray::number(m_pendingResume / 1000.0, 'f', 3);
        const char *args[] = {"loadfile", url.constData(), "replace", start.constData(), nullptr};
        rc = mpv_command(mpv, args);
    } else {
        const char *args[] = {"loadfile", url.constData(), "replace", nullptr};
        rc = mpv_command(mpv, args);
    }
    m_pendingResume = -1;
    if (rc < 0) {
        m_expecting = false;
        setStatus(QMediaPlayer::InvalidMedia);
        qInfo() << "[Player] YouTube did not start.";
    }
}

void YoutubeMpvItem::stop()
{
    m_pendingPage.clear();
    m_pendingResume = -1;
    m_streamReady = false;
    ++m_pickGeneration;
    if (m_pick) {
        m_pick->setProperty("generation", -1);
        if (m_pick->state() != QProcess::NotRunning)
            m_pick->kill();
    }
    m_pickOut.clear();
    m_pickErr.clear();
    m_expecting = false;
    m_positionMs = 0;
    m_durationMs = 0;
    m_lastFrameAtMs = 0;
    setEnded(false);
    if (m_framePresented) {
        m_framePresented = false;
        emit framePresentedChanged();
    }
    mpv_handle *mpv = handle();
    if (mpv) {
        const char *args[] = {"stop", nullptr};
        mpv_command(mpv, args);
    }
    setStatus(QMediaPlayer::NoMedia);
}

void YoutubeMpvItem::seekMs(double positionMs)
{
    mpv_handle *mpv = handle();
    if (!mpv || m_durationMs <= 0)
        return;
    if (positionMs < 0)
        positionMs = 0;
    if (positionMs > m_durationMs)
        positionMs = m_durationMs;
    const QByteArray pos = QByteArray::number(positionMs / 1000.0, 'f', 3);
    const char *args[] = {"seek", pos.constData(), "absolute+exact", nullptr};
    mpv_command(mpv, args);
}

void YoutubeMpvItem::dispatch()
{
    mpv_handle *mpv = handle();
    if (!mpv || !m_alive.load())
        return;
    while (m_alive.load()) {
        mpv_event *event = mpv_wait_event(mpv, 0);
        if (!event || event->event_id == MPV_EVENT_NONE)
            break;
        if (event->event_id == MPV_EVENT_PROPERTY_CHANGE) {
            auto *prop = static_cast<mpv_event_property *>(event->data);
            if (!prop || !prop->name)
                continue;
            if (qstrcmp(prop->name, "time-pos") == 0) {
                if (prop->format == MPV_FORMAT_DOUBLE && prop->data)
                    m_positionMs = qMax(qint64(0), qRound64(*static_cast<double *>(prop->data) * 1000.0));
            } else if (qstrcmp(prop->name, "duration") == 0) {
                qint64 next = 0;
                if (prop->format == MPV_FORMAT_DOUBLE && prop->data) {
                    const double seconds = *static_cast<double *>(prop->data);
                    if (seconds > 0)
                        next = qRound64(seconds * 1000.0);
                }
                m_durationMs = next;
                if (m_ended && m_durationMs <= 0)
                    setEnded(false);
            } else if (qstrcmp(prop->name, "pause") == 0 && prop->format == MPV_FORMAT_FLAG && prop->data) {
                const bool paused = *static_cast<int *>(prop->data) != 0;
                if (m_paused != paused) {
                    m_paused = paused;
                    if (!paused)
                        m_lastFrameAtMs = QDateTime::currentMSecsSinceEpoch();
                    emit pausedChanged();
                }
            } else if (qstrcmp(prop->name, "eof-reached") == 0 && prop->format == MPV_FORMAT_FLAG && prop->data) {
                const bool eof = *static_cast<int *>(prop->data) != 0;
                if (!eof) {
                    setEnded(false);
                } else if (m_durationMs > 0) {
                    setEnded(true);
                } else if (m_framePresented) {
                    // A live picture that has already been on screen and then ends.
                    // Before the first frame, duration is still unknown and this is not a stall.
                    setEnded(false);
                    setStatus(QMediaPlayer::InvalidMedia);
                }
            } else if (qstrcmp(prop->name, "height") == 0 && prop->format == MPV_FORMAT_INT64 && prop->data) {
                const qint64 height = *static_cast<qint64 *>(prop->data);
                if (height > 0 && height != m_loggedHeight) {
                    m_loggedHeight = height;
                    qInfo() << "[Player] YouTube picture size" << height;
                    // The size is the first sign a picture exists. The redraw
                    // notice also fires when the target is created, with no picture.
                    markFrame();
                    update();
                }
            } else if (qstrcmp(prop->name, "hwdec-current") == 0
                       && prop->format == MPV_FORMAT_STRING && prop->data) {
                const char *mode = *static_cast<char **>(prop->data);
                const QString text = QString::fromUtf8(mode ? mode : "");
                if (!text.isEmpty() && text != m_loggedHwdec) {
                    m_loggedHwdec = text;
                    qInfo() << "[Player] YouTube decode" << text;
                }
            }
            continue;
        }
        if (event->event_id == MPV_EVENT_FILE_LOADED) {
            m_expecting = false;
            setStatus(QMediaPlayer::BufferedMedia);
            continue;
        }
        if (event->event_id != MPV_EVENT_END_FILE)
            continue;
        auto *end = static_cast<mpv_event_end_file *>(event->data);
        if (!end)
            continue;
        // yt-dlp replaces the page with the media. That redirect is not a failure
        // and its address is not logged.
        if (end->reason == MPV_END_FILE_REASON_REDIRECT)
            continue;
        if (end->reason == MPV_END_FILE_REASON_ERROR) {
            m_expecting = false;
            setEnded(false);
            setStatus(QMediaPlayer::InvalidMedia);
            qInfo() << "[Player] YouTube did not start.";
            continue;
        }
        if (end->reason == MPV_END_FILE_REASON_EOF) {
            m_expecting = false;
            if (m_durationMs > 0) {
                setEnded(true);
                setStatus(QMediaPlayer::EndOfMedia);
            } else {
                setEnded(false);
                setStatus(QMediaPlayer::InvalidMedia);
            }
            continue;
        }
        if (end->reason == MPV_END_FILE_REASON_STOP && !m_expecting) {
            setStatus(QMediaPlayer::NoMedia);
        }
    }
}

void YoutubeMpvItem::onRenderUpdate()
{
    if (!m_alive.load())
        return;
    // This also runs once when the picture target is created, before a frame.
    // A frame is counted only after the picture size is known.
    if (m_loggedHeight > 0)
        markFrame();
    update();
}

mpv_render_context *YoutubeMpvItem::initRenderGl(bool *owner)
{
    if (owner)
        *owner = false;
    if (!m_alive.load() || !m_core || !m_core->mpv)
        return nullptr;
    {
        QMutexLocker lock(&m_core->mutex);
        if (m_core->render)
            return m_core->render;
    }

    mpv_opengl_init_params glParams;
    glParams.get_proc_address = &getProc;
    glParams.get_proc_address_ctx = nullptr;
    // A display of our own. mpv uses it to open VAAPI, the same way vo=gpu
    // uses the display of its own window. It has to outlive the picture.
    Display *x11 = XOpenDisplay(nullptr);
    mpv_render_param params[4];
    int count = 0;
    params[count++] = {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)};
    params[count++] = {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glParams};
    if (x11)
        params[count++] = {MPV_RENDER_PARAM_X11_DISPLAY, x11};
    params[count++] = {MPV_RENDER_PARAM_INVALID, nullptr};
    mpv_render_context *ctx = nullptr;
    const int renderRc = mpv_render_context_create(&ctx, m_core->mpv, params);
    if (renderRc < 0 || !ctx) {
        if (x11)
            XCloseDisplay(x11);
        qInfo() << "[Player] YouTube picture did not open.";
        return nullptr;
    }

    QMutexLocker lock(&m_core->mutex);
    if (!m_alive.load() || m_core->itemGone || m_core->render) {
        lock.unlock();
        mpv_render_context_free(ctx);
        if (x11)
            XCloseDisplay(x11);
        if (m_core->render && owner)
            *owner = false;
        return m_core->render;
    }
    m_core->render = ctx;
    m_core->x11 = x11;
    lock.unlock();
    if (owner)
        *owner = true;
    mpv_render_context_set_update_callback(ctx, &requestFrame, this);
    QMetaObject::invokeMethod(this, "flushPending", Qt::QueuedConnection);
    return ctx;
}

void YoutubeMpvItem::drawFrame(mpv_render_context *ctx, int fbo, int width, int height)
{
    if (!ctx || width <= 0 || height <= 0)
        return;
    mpv_opengl_fbo source;
    source.fbo = fbo;
    source.w = width;
    source.h = height;
    source.internal_format = 0;
    int flip = 0;
    // Do not block the render thread. The camera wall draws on this same thread.
    int block = 0;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_OPENGL_FBO, &source},
        {MPV_RENDER_PARAM_FLIP_Y, &flip},
        {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &block},
        {MPV_RENDER_PARAM_INVALID, nullptr}
    };
    mpv_render_context_render(ctx, params);
    mpv_render_context_report_swap(ctx);
}


