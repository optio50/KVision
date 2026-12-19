#include "youtubempv.h"

#include "ffmpeglog.h"
#include "youtube.h"
#include "youtubeframe.h"

#include <QByteArray>
#include <QDateTime>
#include <QGuiApplication>
#include <QDateTime>
#include <QMutex>
#include <QMutexLocker>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFramebufferObjectFormat>
#include <QOpenGLFunctions>
#include <QOpenGLTextureBlitter>
#include <QPointer>
#include <QProcess>
#include <QQuickWindow>
#include <QSemaphore>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <clocale>

#include <X11/Xlib.h>

extern "C" {
#include <mpv/client.h>
#include <mpv/render.h>
#include <mpv/render_gl.h>
}

class YoutubePresenter;

namespace {

// The picture thread's texture is sampled by the wall. Nearest keeps the
// pixels mpv just drew. Linear would blend each pixel with its neighbors.
void keepExactPicture(QOpenGLFramebufferObject *fbo)
{
    if (!youtubePictureSampleIsExact() || !fbo)
        return;
    const GLuint name = fbo->texture();
    if (name == 0)
        return;
    QOpenGLContext *context = QOpenGLContext::currentContext();
    if (!context)
        return;
    QOpenGLFunctions *fns = context->functions();
    if (!fns)
        return;
    fns->glBindTexture(GL_TEXTURE_2D, name);
    fns->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    fns->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    fns->glBindTexture(GL_TEXTURE_2D, 0);
}

// The picture is drawn on one context and copied on another. A finish on the
// drawing side does not make the copy side see it. The copy waits on this
// fence and, until it signals, leaves the picture already on the tile.
constexpr unsigned int kPictureFenceComplete = 0x9117;
constexpr unsigned int kPictureFenceSignaled = 0x911A;
constexpr unsigned int kPictureFenceSatisfied = 0x911C;

struct PictureFenceFns {
    void *(*make)(unsigned int, unsigned int) = nullptr;
    unsigned int (*wait)(void *, unsigned int, unsigned long long) = nullptr;
    void (*drop)(void *) = nullptr;
    bool resolved = false;
};

PictureFenceFns &pictureFenceFns()
{
    static PictureFenceFns fns;
    if (fns.resolved)
        return fns;
    fns.resolved = true;
    QOpenGLContext *context = QOpenGLContext::currentContext();
    if (!context)
        return fns;
    fns.make = reinterpret_cast<void *(*)(unsigned int, unsigned int)>(
        context->getProcAddress(QByteArrayLiteral("glFenceSync")));
    fns.wait = reinterpret_cast<unsigned int (*)(void *, unsigned int, unsigned long long)>(
        context->getProcAddress(QByteArrayLiteral("glClientWaitSync")));
    fns.drop = reinterpret_cast<void (*)(void *)>(
        context->getProcAddress(QByteArrayLiteral("glDeleteSync")));
    return fns;
}

void dropPictureFence(void *sync)
{
    if (!sync)
        return;
    PictureFenceFns &fns = pictureFenceFns();
    if (fns.drop)
        fns.drop(sync);
}

void *makePictureFence()
{
    PictureFenceFns &fns = pictureFenceFns();
    if (!fns.make)
        return nullptr;
    return fns.make(kPictureFenceComplete, 0);
}

bool pictureFenceReady(void *sync)
{
    if (!sync)
        return true;
    PictureFenceFns &fns = pictureFenceFns();
    if (!fns.wait)
        return true;
    const unsigned int got = fns.wait(sync, 0, 0);
    return got == kPictureFenceSignaled || got == kPictureFenceSatisfied;
}

void makePictureOpaque(QOpenGLFramebufferObject *target)
{
    if (!target)
        return;
    target->bind();
    QOpenGLContext *context = QOpenGLContext::currentContext();
    QOpenGLFunctions *fns = context ? context->functions() : nullptr;
    if (!fns)
        return;
    fns->glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
    fns->glClearColor(0.f, 0.f, 0.f, 1.f);
    fns->glClear(GL_COLOR_BUFFER_BIT);
    fns->glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

// Sixteen samples spread across the picture. A black bar at the edge is not
// enough to call the frame blank. The read stays on the picture thread.
bool drawnPictureIsBlank(QOpenGLFramebufferObject *target)
{
    if (!target)
        return false;
    target->bind();
    QOpenGLContext *context = QOpenGLContext::currentContext();
    QOpenGLFunctions *fns = context ? context->functions() : nullptr;
    if (!fns)
        return false;
    const int width = target->width();
    const int height = target->height();
    if (width < 5 || height < 5)
        return false;
    unsigned char rgba[16 * 4] = {};
    fns->glGetError();
    int n = 0;
    for (int row = 1; row <= 4; ++row) {
        for (int col = 1; col <= 4; ++col) {
            fns->glReadPixels(col * width / 5, row * height / 5, 1, 1,
                              GL_RGBA, GL_UNSIGNED_BYTE, rgba + n * 4);
            ++n;
        }
    }
    if (fns->glGetError() != GL_NO_ERROR)
        return false;
    return youtubeFrameIsBlank(rgba, n);
}

}

struct YoutubeMpvItem::Core {
    QMutex mutex;
    mpv_handle *mpv = nullptr;
    mpv_render_context *render = nullptr;
    Display *x11 = nullptr;
    YoutubePresenter *presenter = nullptr;
    int renderers = 0;
    bool itemGone = false;
};

namespace {

// libmpv installs its own FFmpeg logger, and destroy puts FFmpeg's logger back.
// That logger prints camera decoder noise with no --verbose flag.
void destroyMpv(mpv_handle *mpv)
{
    if (!mpv)
        return;
    mpv_terminate_destroy(mpv);
    installKvisionFfmpegLog();
}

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

} // namespace

// Draws on its own thread, into its own OpenGL context. The wait for the next
// frame stays here. The wall only copies the finished picture, so the cameras
// are not held up.
class YoutubePresenter : public QThread
{
public:
    YoutubePresenter(const QSharedPointer<YoutubeMpvItem::Core> &core, QOpenGLContext *share,
                     QOffscreenSurface *surface, YoutubeMpvItem *item)
        : m_core(core)
        , m_share(share)
        , m_surface(surface)
        , m_item(item)
    {
    }

    ~YoutubePresenter() override
    {
        stop();
    }

    void stop()
    {
        m_running.store(false);
        m_wake.release();
        if (isRunning())
            wait();
    }

    // Read and draw this texture only while Core::mutex is held.
    // The wall holds that lock for the whole copy, so the picture is not deleted under it.
    GLuint frontName = 0;
    int frontW = 0;
    int frontH = 0;
    // Signaled once the picture above is visible to the wall's context.
    void *frontSync = nullptr;

    // The tile's size on the screen. mpv scales to this. The wall does not scale again.
    void setTileSize(int width, int height)
    {
        if (width < 16 || height < 16)
            return;
        const quint64 packed = (quint64(quint32(width)) << 32) | quint32(height);
        const quint64 previous = m_tile.exchange(packed, std::memory_order_acq_rel);
        if (previous != packed)
            m_wake.release();
    }

protected:
    void run() override
    {
        m_gl = new QOpenGLContext;
        m_gl->setShareContext(m_share);
        m_gl->setFormat(m_surface->format());
        if (!m_gl->create() || !m_gl->makeCurrent(m_surface)) {
            qInfo() << "[Player] YouTube picture did not open.";
            delete m_gl;
            m_gl = nullptr;
            return;
        }
        if (!createRender()) {
            m_gl->doneCurrent();
            delete m_gl;
            m_gl = nullptr;
            return;
        }
        if (m_item)
            QMetaObject::invokeMethod(m_item, "flushPending", Qt::QueuedConnection);

        while (m_running.load()) {
            m_wake.acquire();
            if (!m_running.load())
                break;
            const int extra = m_wake.available();
            if (extra > 0)
                m_wake.acquire(extra);
            if (!m_gl->makeCurrent(m_surface))
                continue;
            drawLatest();
        }
        shutdownGl();
    }

private:
    static void wake(void *self)
    {
        static_cast<YoutubePresenter *>(self)->m_wake.release();
    }

    bool createRender()
    {
        mpv_handle *mpv = nullptr;
        {
            QMutexLocker lock(&m_core->mutex);
            mpv = m_core->mpv;
        }
        if (!mpv)
            return false;
        // Do not pass the window display. mpv uses it to choose the chip for
        // the copy, and the screen's chip flashes the tile once the window
        // has moved off the chip that used to draw it. Wayland also crashes
        // libva if its display is passed. Both still copy a finished frame.
        const QByteArray platform = QGuiApplication::platformName().toUtf8();
        const YoutubePicturePath path = youtubePicturePath(platform.constData());
        if (path != YoutubePicturePath::X11)
            mpv_set_property_string(mpv, "hwdec", youtubeHwdecName(path));
        Display *x11 = nullptr;
        if (youtubePassesNativeDisplay(path))
            x11 = XOpenDisplay(nullptr);
        mpv_opengl_init_params glParams;
        glParams.get_proc_address = &getProc;
        glParams.get_proc_address_ctx = nullptr;
        mpv_render_param params[4];
        int count = 0;
        params[count++] = {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)};
        params[count++] = {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glParams};
        if (x11)
            params[count++] = {MPV_RENDER_PARAM_X11_DISPLAY, x11};
        params[count++] = {MPV_RENDER_PARAM_INVALID, nullptr};
        mpv_render_context *ctx = nullptr;
        if (mpv_render_context_create(&ctx, mpv, params) < 0 || !ctx) {
            if (x11)
                XCloseDisplay(x11);
            qInfo() << "[Player] YouTube picture did not open.";
            return false;
        }
        {
            QMutexLocker lock(&m_core->mutex);
            m_core->render = ctx;
            m_core->x11 = x11;
        }
        m_ctx = ctx;
        m_x11 = x11;
        mpv_render_context_set_update_callback(ctx, &YoutubePresenter::wake, this);
        return true;
    }

    bool ensureSize(int width, int height)
    {
        if (m_fbos[0] && m_fbos[1] && m_w == width && m_h == height)
            return true;
        {
            QMutexLocker lock(&m_core->mutex);
            frontName = 0;
            dropPictureFence(frontSync);
            frontSync = nullptr;
            delete m_fbos[0];
            delete m_fbos[1];
            m_fbos[0] = nullptr;
            m_fbos[1] = nullptr;
        }
        QOpenGLFramebufferObjectFormat format;
        format.setAttachment(QOpenGLFramebufferObject::NoAttachment);
        m_fbos[0] = new QOpenGLFramebufferObject(QSize(width, height), format);
        m_fbos[1] = new QOpenGLFramebufferObject(QSize(width, height), format);
        m_w = width;
        m_h = height;
        m_slots = YoutubeFrameSlots();
        if (m_fbos[0]->isValid())
            keepExactPicture(m_fbos[0]);
        if (m_fbos[1]->isValid())
            keepExactPicture(m_fbos[1]);
        return m_fbos[0]->isValid() && m_fbos[1]->isValid();
    }

    void drawLatest()
    {
        if (!m_ctx || !m_running.load())
            return;
        const quint64 packed = m_tile.load(std::memory_order_acquire);
        const int wantW = int(packed >> 32);
        const int wantH = int(packed & 0xffffffffu);
        // No tile size yet: still draw, so mpv's queue moves, but do not publish.
        const bool known = wantW >= 16 && wantH >= 16;
        const int width = known ? wantW : (m_w > 0 ? m_w : 16);
        const int height = known ? wantH : (m_h > 0 ? m_h : 16);
        if (!ensureSize(width, height))
            return;
        QOpenGLFramebufferObject *target = m_fbos[m_slots.drawing];
        if (!target)
            return;
        mpv_opengl_fbo source;
        source.fbo = static_cast<int>(target->handle());
        source.w = target->width();
        source.h = target->height();
        source.internal_format = 0;
        int flip = 0;
        // This wait is the whole point of the thread. The wall never enters it.
        int block = 1;
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_OPENGL_FBO, &source},
            {MPV_RENDER_PARAM_FLIP_Y, &flip},
            {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &block},
            {MPV_RENDER_PARAM_INVALID, nullptr}
        };
        mpv_render_context_render(m_ctx, params);
        // This picture is still off screen. Reporting the swap here tells mpv
        // the monitor already showed it, so the next frame is timed wrong.
        // The window shows this texture on its own refresh.
        // The tile changed while this frame was drawn. Leave it unpublished.
        if (!known || !m_running.load() || m_tile.load(std::memory_order_acquire) != packed)
            return;
        // Opaque before the wall copies it. A later pass that only fills the
        // transparency is what let the black behind the tile show through.
        makePictureOpaque(target);
        // mpv may leave this texture linear. Put nearest back before the wall copies it.
        keepExactPicture(target);
        void *ready = makePictureFence();
        if (QOpenGLFunctions *fns = m_gl->functions()) {
            fns->glFlush();
            // The wait stays on this thread. The wall does not enter it.
            fns->glFinish();
        }
        // A black frame is the flash. Leave the picture already published.
        // The next draw reuses this buffer, so the black one is never copied.
        const bool blank = drawnPictureIsBlank(target);
        bool published = false;
        {
            QMutexLocker lock(&m_core->mutex);
            if (blank && frontName != 0) {
                dropPictureFence(ready);
            } else {
                dropPictureFence(frontSync);
                frontSync = ready;
                m_slots.publish();
                QOpenGLFramebufferObject *finished = m_fbos[m_slots.shown];
                frontName = finished ? finished->texture() : 0;
                frontW = finished ? finished->width() : 0;
                frontH = finished ? finished->height() : 0;
                published = true;
            }
        }
        if (published && m_item && m_running.load())
            QMetaObject::invokeMethod(m_item, "onRenderUpdate", Qt::QueuedConnection);
    }

    void shutdownGl()
    {
        if (m_gl && m_surface)
            m_gl->makeCurrent(m_surface);
        mpv_render_context *ctx = m_ctx;
        m_ctx = nullptr;
        if (ctx)
            mpv_render_context_set_update_callback(ctx, nullptr, nullptr);
        {
            QMutexLocker lock(&m_core->mutex);
            frontName = 0;
            dropPictureFence(frontSync);
            frontSync = nullptr;
            if (m_core->render == ctx)
                m_core->render = nullptr;
            if (m_core->x11 == m_x11)
                m_core->x11 = nullptr;
        }
        if (ctx)
            mpv_render_context_free(ctx);
        {
            QMutexLocker lock(&m_core->mutex);
            delete m_fbos[0];
            delete m_fbos[1];
            m_fbos[0] = nullptr;
            m_fbos[1] = nullptr;
        }
        if (m_x11) {
            XCloseDisplay(m_x11);
            m_x11 = nullptr;
        }
        if (m_gl) {
            m_gl->doneCurrent();
            delete m_gl;
            m_gl = nullptr;
        }
    }

    QSharedPointer<YoutubeMpvItem::Core> m_core;
    QOpenGLContext *m_share = nullptr;
    QOffscreenSurface *m_surface = nullptr;
    QPointer<YoutubeMpvItem> m_item;
    QSemaphore m_wake;
    std::atomic<bool> m_running{true};
    QOpenGLContext *m_gl = nullptr;
    QOpenGLFramebufferObject *m_fbos[2] = {nullptr, nullptr};
    YoutubeFrameSlots m_slots;
    std::atomic<quint64> m_tile{0};
    mpv_render_context *m_ctx = nullptr;
    Display *m_x11 = nullptr;
    int m_w = 0;
    int m_h = 0;
};

class YoutubeMpvRenderer : public QQuickFramebufferObject::Renderer
{
public:
    explicit YoutubeMpvRenderer(YoutubeMpvItem *item)
        : m_item(item)
        , m_core(item ? item->core() : QSharedPointer<YoutubeMpvItem::Core>())
        , m_window(item ? item->window() : nullptr)
    {
        const QByteArray platform = QGuiApplication::platformName().toUtf8();
        m_direct = youtubeDrawsIntoTheTile(youtubePicturePath(platform.constData()));
    }

    ~YoutubeMpvRenderer() override
    {
        if (m_direct && m_core) {
            mpv_render_context *ctx = nullptr;
            {
                QMutexLocker lock(&m_core->mutex);
                ctx = m_core->render;
                m_core->render = nullptr;
            }
            if (ctx) {
                mpv_render_context_set_update_callback(ctx, nullptr, nullptr);
                mpv_render_context_free(ctx);
            }
        }
        if (m_blitter.isCreated())
            m_blitter.destroy();
        mpv_handle *leftover = nullptr;
        if (m_core) {
            QMutexLocker lock(&m_core->mutex);
            if (m_core->renderers > 0)
                m_core->renderers--;
            // The picture thread frees its own OpenGL objects. This destructor
            // runs on the wall's thread and only drops the player if the tile is gone.
            if (m_core->itemGone && m_core->renderers == 0 && m_core->mpv) {
                leftover = m_core->mpv;
                m_core->mpv = nullptr;
            }
        }
        if (!leftover)
            return;
        QMetaObject::invokeMethod(qApp, [leftover]() {
            destroyMpv(leftover);
        }, Qt::QueuedConnection);
    }

    void render() override
    {
        if (!m_window && m_item)
            m_window = m_item->window();
        if (m_direct) {
            renderInTile();
            return;
        }
        if (m_item && !m_item->hasPresenter() && !m_startQueued) {
            m_startQueued = true;
            m_item->rememberShareContext(QOpenGLContext::currentContext());
            QPointer<YoutubeMpvItem> item = m_item;
            QMetaObject::invokeMethod(qApp, [item]() {
                if (item)
                    item->startPresenter();
            }, Qt::QueuedConnection);
        }
        QOpenGLFramebufferObject *fbo = framebufferObject();
        if (!fbo || !m_core)
            return;
        // Held for the whole copy. Stopping the picture thread waits for this lock
        // before it deletes the texture.
        QMutexLocker lock(&m_core->mutex);
        YoutubePresenter *presenter = m_core->presenter;
        if (!presenter)
            return;
        // mpv scales to this size. The copy below is one pixel to one pixel.
        presenter->setTileSize(fbo->width(), fbo->height());
        const GLuint texture = presenter->frontName;
        const int width = presenter->frontW;
        const int height = presenter->frontH;
        // Not finished yet: leave the picture already on the tile. Painting
        // black in this gap is the blink, about a quarter of a second.
        if (texture == 0 || !youtubePictureMatchesTile(fbo->width(), fbo->height(), width, height)
                || !pictureFenceReady(presenter->frontSync))
            return;
        fbo->bind();
        QOpenGLFunctions *fns = nullptr;
        if (QOpenGLContext *current = QOpenGLContext::currentContext())
            fns = current->functions();
        // One copy, opaque. A black clear before it, or a second pass that
        // only fills the transparency, is what flashed the tile black.
        if (fns) {
            fns->glDisable(GL_BLEND);
            fns->glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        }
        if (!m_blitter.isCreated())
            m_blitter.create();
        m_blitter.bind();
        const QMatrix4x4 transform = QOpenGLTextureBlitter::targetTransform(
            QRectF(0, 0, fbo->width(), fbo->height()), QRect(0, 0, fbo->width(), fbo->height()));
        // Same size as the tile, upright. Copy it across without scaling.
        m_blitter.blit(texture, transform, QOpenGLTextureBlitter::OriginBottomLeft);
        m_blitter.release();
        // The picture thread already finished this texture. Waiting again here
        // holds the cameras past the screen refresh, so the tile misses frames.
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
    static void wakeTile(void *self)
    {
        auto *renderer = static_cast<YoutubeMpvRenderer *>(self);
        if (!renderer->m_item)
            return;
        QMetaObject::invokeMethod(renderer->m_item, "onRenderUpdate", Qt::QueuedConnection);
    }

    bool openTile()
    {
        if (!m_core)
            return false;
        mpv_handle *mpv = nullptr;
        {
            QMutexLocker lock(&m_core->mutex);
            if (m_core->render)
                return true;
            mpv = m_core->mpv;
        }
        if (!mpv)
            return false;
        // No window display. Wayland crashes libva when one is passed, and an
        // X11 display puts the copy on the screen's chip. vaapi-copy uploads
        // a normal frame into this tile.
        const QByteArray platform = QGuiApplication::platformName().toUtf8();
        mpv_set_property_string(mpv, "hwdec",
            youtubeHwdecName(youtubePicturePath(platform.constData())));
        mpv_opengl_init_params glParams;
        glParams.get_proc_address = &getProc;
        glParams.get_proc_address_ctx = nullptr;
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
            {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glParams},
            {MPV_RENDER_PARAM_INVALID, nullptr}
        };
        mpv_render_context *ctx = nullptr;
        if (mpv_render_context_create(&ctx, mpv, params) < 0 || !ctx) {
            qInfo() << "[Player] YouTube picture did not open.";
            return false;
        }
        bool kept = false;
        {
            QMutexLocker lock(&m_core->mutex);
            if (m_core->render || m_core->itemGone) {
                kept = m_core->render != nullptr;
                lock.unlock();
                mpv_render_context_free(ctx);
                return kept;
            }
            m_core->render = ctx;
        }
        mpv_render_context_set_update_callback(ctx, &YoutubeMpvRenderer::wakeTile, this);
        if (m_window) {
            m_window->setPersistentOpenGLContext(true);
            m_window->setPersistentSceneGraph(true);
        }
        return true;
    }

    void renderInTile()
    {
        QOpenGLFramebufferObject *fbo = framebufferObject();
        if (!fbo || !m_core)
            return;
        if (!m_opened) {
            if (!openTile())
                return;
            m_opened = true;
            if (m_item)
                QMetaObject::invokeMethod(m_item, "flushPending", Qt::QueuedConnection);
        }
        mpv_render_context *ctx = nullptr;
        {
            QMutexLocker lock(&m_core->mutex);
            ctx = m_core->render;
        }
        if (!ctx)
            return;
        // mpv changes GL state. Put the window back before and after so the
        // cameras are not left with that state. Do not wait for the frame
        // time: this thread is also drawing the cameras.
        if (m_window)
            m_window->resetOpenGLState();
        mpv_opengl_fbo source;
        source.fbo = static_cast<int>(fbo->handle());
        source.w = fbo->width();
        source.h = fbo->height();
        source.internal_format = 0;
        int flip = 0;
        int block = 0;
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_OPENGL_FBO, &source},
            {MPV_RENDER_PARAM_FLIP_Y, &flip},
            {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &block},
            {MPV_RENDER_PARAM_INVALID, nullptr}
        };
        mpv_render_context_render(ctx, params);
        // The window has not presented this frame yet. Reporting the swap here
        // makes mpv time the next one to a flip that has not happened.
        // The scene graph blends this texture. A solid alpha makes that blend a copy.
        fbo->bind();
        if (QOpenGLContext *current = QOpenGLContext::currentContext()) {
            if (QOpenGLFunctions *fns = current->functions()) {
                fns->glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
                fns->glClearColor(0.f, 0.f, 0.f, 1.f);
                fns->glClear(GL_COLOR_BUFFER_BIT);
                fns->glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
                // llvmpipe samples this tile as black until a finished draw is read.
                // The first draw is empty. Reading only that one leaves the tile
                // black, and the picture never lands unless those empty draws
                // were read. Read one pixel from each draw until a pixel is not
                // black, then stop. Two extra draws at the start make sure the
                // empty ones are read. Later frames are not read.
                if (source.fbo != 0 && m_flushedFbo != source.fbo) {
                    if (m_probeFbo != source.fbo) {
                        m_probeFbo = source.fbo;
                        m_probes = 0;
                    }
                    ++m_probes;
                    unsigned char px[4] = {};
                    fns->glReadPixels(source.w / 2, source.h / 2, 1, 1,
                                      GL_RGBA, GL_UNSIGNED_BYTE, px);
                    const bool lit = px[0] > 16 || px[1] > 16 || px[2] > 16;
                    if (lit || m_probes >= 45)
                        m_flushedFbo = source.fbo;
                    else if (m_probes < 3 && m_item)
                        QMetaObject::invokeMethod(m_item, "update", Qt::QueuedConnection);
                }
            }
        }
        if (m_window)
            m_window->resetOpenGLState();
    }

    QPointer<YoutubeMpvItem> m_item;
    QSharedPointer<YoutubeMpvItem::Core> m_core;
    QPointer<QQuickWindow> m_window;
    QOpenGLTextureBlitter m_blitter;
    bool m_startQueued = false;
    bool m_direct = false;
    bool m_opened = false;
    int m_flushedFbo = -1;
    int m_probeFbo = 0;
    int m_probes = 0;
};

YoutubeMpvItem::YoutubeMpvItem(QQuickItem *parent)
    : QQuickFramebufferObject(parent)
    , m_core(new Core)
{
    // mpv draws this framebuffer with the top of the picture at the top.
    // Mirroring it turns the channel upside down.
    setMirrorVertically(false);
    // mpv already scaled to the tile. Smoothing here blends those pixels again.
    setSmooth(!youtubePictureSampleIsExact());
}

void YoutubeMpvItem::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickFramebufferObject::itemChange(change, value);
    if (change != ItemSceneChange)
        return;
    if (m_displayWindow)
        disconnect(m_displayWindow, &QQuickWindow::frameSwapped, this, &YoutubeMpvItem::onDisplayRefresh);
    m_displayWindow = value.window;
    if (!m_displayWindow)
        return;
    // The notice arrives on the render thread. The redraw is queued onto this item.
    connect(m_displayWindow, &QQuickWindow::frameSwapped, this, &YoutubeMpvItem::onDisplayRefresh,
            Qt::QueuedConnection);
}

void YoutubeMpvItem::onDisplayRefresh()
{
    if (!m_alive.load())
        return;
    const QByteArray platform = QGuiApplication::platformName().toUtf8();
    const bool intoTile = youtubeDrawsIntoTheTile(youtubePicturePath(platform.constData()));
    if (!youtubeRedrawOnRefresh(m_framePresented, m_paused, m_ended, intoTile))
        return;
    // The frame already drawn is shown again. This is the refresh between pictures.
    update();
}

YoutubeMpvItem::~YoutubeMpvItem()
{
    m_alive.store(false);
    cancelNewsFeed();
    stopPresenter();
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
    destroyMpv(leftover);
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
    // window. Both copy a finished frame off the chip and draw it into this
    // tile. Neither passes its display.
    opt("vo", "libmpv");
    const QByteArray platform = QGuiApplication::platformName().toUtf8();
    opt("hwdec", youtubeHwdecName(youtubePicturePath(platform.constData())));
    opt("idle", "yes");
    opt("force-window", "no");
    opt("keep-open", "yes");
    opt("osc", "no");
    opt("osd-level", "0");
    opt("input-default-bindings", "no");
    opt("input-vo-keyboard", "no");
    opt("audio-client-name", "KVision");
    // Leave the timing offset at mpv's own value. Forcing 0 skips the wait
    // until a frame is due, which is what made a 60-frame picture look slow.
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
    // initialize replaces KVision's logger. Put it back before any camera line
    // can reach FFmpeg's logger. A failed start destroys the player, and that
    // destroy puts FFmpeg's logger back again.
    installKvisionFfmpegLog();
    if (initRc < 0) {
        destroyMpv(mpv);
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
        destroyMpv(mpv);
        return false;
    }
    m_core->mpv = mpv;
    lock.unlock();
    applyVolume();
    applyMute();
    applyPause();
    startPresenter();
    return true;
}

mpv_handle *YoutubeMpvItem::handle() const
{
    return m_core ? m_core->mpv : nullptr;
}

void YoutubeMpvItem::rememberShareContext(QOpenGLContext *share)
{
    if (share)
        m_shareContext.store(share);
}

void YoutubeMpvItem::startPresenter()
{
    if (!m_alive.load() || !m_core || m_presenterOn.load())
        return;
    // X11 and Wayland draw into the tile on the window thread. A second context
    // flashed the tile black, and a pixel read of every frame was choppy.
    const QByteArray platform = QGuiApplication::platformName().toUtf8();
    if (youtubeDrawsIntoTheTile(youtubePicturePath(platform.constData())))
        return;
    QOpenGLContext *share = m_shareContext.load();
    if (!share || !m_core->mpv)
        return;
    m_surface = new QOffscreenSurface;
    m_surface->setFormat(share->format());
    m_surface->create();
    if (!m_surface->isValid()) {
        delete m_surface;
        m_surface = nullptr;
        qInfo() << "[Player] YouTube picture did not open.";
        return;
    }
    auto *presenter = new YoutubePresenter(m_core, share, m_surface, this);
    {
        QMutexLocker lock(&m_core->mutex);
        if (m_core->itemGone || !m_alive.load() || m_core->presenter) {
            lock.unlock();
            delete presenter;
            delete m_surface;
            m_surface = nullptr;
            return;
        }
        m_core->presenter = presenter;
    }
    m_presenterOn.store(true);
    presenter->start();
}

void YoutubeMpvItem::stopPresenter()
{
    YoutubePresenter *presenter = nullptr;
    if (m_core) {
        QMutexLocker lock(&m_core->mutex);
        presenter = m_core->presenter;
        m_core->presenter = nullptr;
    }
    m_presenterOn.store(false);
    if (presenter) {
        presenter->stop();
        delete presenter;
    }
    delete m_surface;
    m_surface = nullptr;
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

void YoutubeMpvItem::loadPage(const QString &page, int quality, double resumeMs, const QString &formatId)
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
    m_pendingFormatId = formatId;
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
    // The same page keeps the format that is already open. Stop it so the new
    // quality is the picture that starts.
    if (mpv_handle *mpv = handle()) {
        const char *stopArgs[] = {"stop", nullptr};
        mpv_command(mpv, stopArgs);
    }
    if (youtubeIsDirectStream(page))
        beginDirect();
    else
        beginPick();
    // The item may have been hidden until this page. Ask for a draw so the
    // picture target exists before the stream opens.
    update();
}

void YoutubeMpvItem::usePageHook()
{
    mpv_handle *mpv = handle();
    if (!mpv)
        return;
    // A news playlist turns the hook off and caps the picture. A YouTube page
    // needs both back, or the next channel stays on that cap.
    if (mpv_set_property_string(mpv, "ytdl", "yes") < 0
            || mpv_set_property_string(mpv, "hls-bitrate", "max") < 0)
        qInfo() << "[Player] YouTube playback was not restored.";
}

void YoutubeMpvItem::cancelNewsFeed()
{
    m_newsFeed = false;
    if (m_feedRenewTimer)
        m_feedRenewTimer->stop();
    if (m_feedTimer)
        m_feedTimer->stop();
    if (!m_feedReply)
        return;
    QNetworkReply *reply = m_feedReply;
    m_feedReply = nullptr;
    reply->disconnect(this);
    reply->abort();
    reply->deleteLater();
}

void YoutubeMpvItem::beginNewsFeed()
{
    m_newsFeed = true;
    if (!m_net)
        m_net = new QNetworkAccessManager(this);
    if (m_feedReply) {
        QNetworkReply *old = m_feedReply;
        m_feedReply = nullptr;
        old->disconnect(this);
        old->abort();
        old->deleteLater();
    }
    if (!m_feedTimer) {
        m_feedTimer = new QTimer(this);
        m_feedTimer->setSingleShot(true);
        connect(m_feedTimer, &QTimer::timeout, this, [this]() {
            if (m_feedReply)
                m_feedReply->abort();
        });
    }
    if (!m_feedRenewTimer) {
        m_feedRenewTimer = new QTimer(this);
        m_feedRenewTimer->setSingleShot(true);
        connect(m_feedRenewTimer, &QTimer::timeout, this, &YoutubeMpvItem::renewNewsFeed);
    }
    m_feedRenewTimer->stop();
    const int generation = m_pickGeneration;
    QNetworkRequest request{QUrl(youtubeRavFeed())};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Mozilla/5.0"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    m_feedReply = m_net->get(request);
    connect(m_feedReply, &QNetworkReply::finished, this, [this, generation]() {
        finishNewsFeed(generation);
    });
    m_feedTimer->start(15000);
}

void YoutubeMpvItem::finishNewsFeed(int generation)
{
    if (m_feedTimer)
        m_feedTimer->stop();
    QNetworkReply *reply = m_feedReply;
    m_feedReply = nullptr;
    if (!reply)
        return;
    const QByteArray body = reply->readAll();
    const bool ok = reply->error() == QNetworkReply::NoError;
    reply->deleteLater();
    if (!m_alive.load() || generation != m_pickGeneration || !m_newsFeed)
        return;
    const QString playlist = ok ? youtubeNewsPlaylist(body) : QString();
    if (playlist.isEmpty()) {
        // A picture that is already up keeps playing. The next read tries again.
        if (m_framePresented) {
            if (m_feedRenewTimer)
                m_feedRenewTimer->start(2 * 60 * 1000);
            return;
        }
        m_expecting = false;
        setStatus(QMediaPlayer::InvalidMedia);
        qInfo() << "[Player] News stream did not start.";
        return;
    }
    m_directPlayUrl = playlist;
    m_streamReady = true;
    if (!m_framePresented)
        qInfo() << "[Player] News stream";
    if (m_feedRenewTimer)
        m_feedRenewTimer->start(youtubeNewsRenewAfterMs(body, QDateTime::currentSecsSinceEpoch()));
    if (m_core && m_core->render)
        flushPending();
    else
        update();
}

void YoutubeMpvItem::renewNewsFeed()
{
    if (!m_alive.load() || !m_newsFeed)
        return;
    ++m_pickGeneration;
    beginNewsFeed();
}

void YoutubeMpvItem::beginDirect()
{
    ++m_pickGeneration;
    cancelNewsFeed();
    if (m_pick && m_pick->state() != QProcess::NotRunning) {
        m_pick->setProperty("generation", -1);
        m_pick->kill();
    }
    mpv_handle *mpv = handle();
    const QByteArray rate = QByteArray::number(youtubeDirectBitrate());
    // yt-dlp would replace this playlist and drop the cap that keeps 480p.
    if (!mpv
            || mpv_set_property_string(mpv, "ytdl", "no") < 0
            || mpv_set_property_string(mpv, "hls-bitrate", rate.constData()) < 0) {
        m_expecting = false;
        setStatus(QMediaPlayer::InvalidMedia);
        qInfo() << "[Player] News stream did not start.";
        return;
    }
    clearChoices();
    if (youtubeIsNewsFeed(m_pendingPage)) {
        beginNewsFeed();
        return;
    }
    m_streamReady = true;
    qInfo() << "[Player] News stream";
    if (m_core && m_core->render)
        flushPending();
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
    cancelNewsFeed();
    usePageHook();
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
    const QVector<YouTubeListedFormat> formats = youtubeFormatsFromJson(m_pickOut);
    YouTubePicture picture = youtubePictureById(formats, m_pendingFormatId);
    if (picture.videoId.isEmpty())
        picture = youtubePickPicture(formats, quality);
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
    publishChoices(formats, picture.videoId);
    qInfo() << "[Player] YouTube stream" << spec;
    if (m_core && m_core->render)
        flushPending();
    else
        update();
}

void YoutubeMpvItem::flushPending()
{
    mpv_handle *mpv = handle();
    const QString play = m_directPlayUrl.isEmpty() ? m_pendingPage : m_directPlayUrl;
    if (!mpv || !m_streamReady || play.isEmpty())
        return;
    if (!m_core || !m_core->render)
        return;
    const QByteArray url = play.toUtf8();
    m_directPlayUrl.clear();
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
        return;
    }
    if (m_paused)
        applyPause();
}

void YoutubeMpvItem::publishChoices(const QVector<YouTubeListedFormat> &formats, const QString &chosenId)
{
    QVariantList next;
    const QVector<YouTubeVideoChoice> choices = youtubeVideoChoices(formats);
    next.reserve(choices.size());
    for (const YouTubeVideoChoice &choice : choices) {
        QVariantMap row;
        row.insert(QStringLiteral("id"), choice.id);
        row.insert(QStringLiteral("button"), choice.button);
        row.insert(QStringLiteral("label"), choice.label);
        next.append(row);
    }
    const bool listChanged = next != m_videoChoices;
    const bool idChanged = chosenId != m_videoChoiceId;
    m_videoChoices = next;
    m_videoChoiceId = chosenId;
    if (listChanged)
        emit videoChoicesChanged();
    if (idChanged)
        emit videoChoiceIdChanged();
}

void YoutubeMpvItem::clearChoices()
{
    m_pendingFormatId.clear();
    if (!m_videoChoices.isEmpty()) {
        m_videoChoices.clear();
        emit videoChoicesChanged();
    }
    if (!m_videoChoiceId.isEmpty()) {
        m_videoChoiceId.clear();
        emit videoChoiceIdChanged();
    }
}

void YoutubeMpvItem::stop()
{
    m_pendingPage.clear();
    m_directPlayUrl.clear();
    m_pendingResume = -1;
    clearChoices();
    m_streamReady = false;
    ++m_pickGeneration;
    cancelNewsFeed();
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


