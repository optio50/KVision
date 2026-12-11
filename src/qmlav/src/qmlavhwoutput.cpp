#include "qmlavhwoutput.h"
#include "hwdecode_decision.h"
#include "vaapi_handoff_lock.h"

#if defined(__linux__) && !defined(__ANDROID__)
#include <va/va_x11.h>

#include <atomic>
#include <cstdio>

extern "C" {
    #include <libavutil/hwcontext_vaapi.h>
}

QmlAVHWOutput_VAAPI_GLX::QmlAVHWOutput_VAAPI_GLX()
    : m_glxDisplay(nullptr)
    , m_glTexture(0)
    , m_x11Pixmap(0)
    , m_glXPixmap(0)
    , m_pixW(0)
    , m_pixH(0)
    , m_rowW(0)
    , m_rowH(0)
    , m_rowWider(false)
    , m_handleFailed(false)
{
    m_glXBindTexImageEXT = reinterpret_cast<PFNGLXBINDTEXIMAGEEXTPROC>(glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXBindTexImageEXT")));
    m_glXReleaseTexImageEXT = reinterpret_cast<PFNGLXRELEASETEXIMAGEEXTPROC>(glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXReleaseTexImageEXT")));
}

void QmlAVHWOutput_VAAPI_GLX::releasePixmap()
{
    if (m_glxDisplay && m_glXPixmap && m_glXReleaseTexImageEXT)
        m_glXReleaseTexImageEXT(m_glxDisplay, m_glXPixmap, GLX_FRONT_EXT);
    if (m_glxDisplay && m_glXPixmap)
        glXDestroyPixmap(m_glxDisplay, m_glXPixmap);
    m_glXPixmap = 0;
    if (m_glxDisplay && m_x11Pixmap)
        XFreePixmap(m_glxDisplay, m_x11Pixmap);
    m_x11Pixmap = 0;
    m_pixW = 0;
    m_pixH = 0;
}

bool QmlAVHWOutput_VAAPI_GLX::createPixmap(int width, int height)
{
    if (!m_glxDisplay || width <= 0 || height <= 0)
        return false;

    const int x11Screen = DefaultScreen(m_glxDisplay);
    const int fbConfigAttribs[] = {
        GLX_RENDER_TYPE, GLX_RGBA_BIT,
        GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT | GLX_PIXMAP_BIT,
        GLX_BIND_TO_TEXTURE_RGBA_EXT, True,
        GLX_BIND_TO_TEXTURE_TARGETS_EXT, GLX_TEXTURE_2D_BIT_EXT,
        GLX_DOUBLEBUFFER, False,
        None
    };

    int nItems = 0;
    GLXFBConfig *fbConfigs = glXChooseFBConfig(m_glxDisplay, x11Screen, fbConfigAttribs, &nItems);
    if (!fbConfigs || nItems < 1) {
        if (fbConfigs)
            XFree(fbConfigs);
        logWarning() << "Failed to retrieve a GLX framebuffer config!";
        return false;
    }

    const int depth = DefaultDepth(m_glxDisplay, x11Screen);
    Pixmap pixmap = XCreatePixmap(m_glxDisplay, DefaultRootWindow(m_glxDisplay), width, height, depth);
    if (!pixmap) {
        XFree(fbConfigs);
        logWarning() << "Failed to create an X pixmap.";
        return false;
    }

    const int pixmapAttribs[] = {
        GLX_TEXTURE_TARGET_EXT, GLX_TEXTURE_2D_EXT,
        GLX_TEXTURE_FORMAT_EXT, depth == 32 ? GLX_TEXTURE_FORMAT_RGBA_EXT : GLX_TEXTURE_FORMAT_RGB_EXT,
        GLX_MIPMAP_TEXTURE_EXT, False,
        None,
    };

    GLXPixmap glxPixmap = glXCreatePixmap(m_glxDisplay, fbConfigs[0], pixmap, pixmapAttribs);
    XFree(fbConfigs);
    if (!glxPixmap) {
        XFreePixmap(m_glxDisplay, pixmap);
        logWarning() << "Failed to create a GLX pixmap.";
        return false;
    }

    m_x11Pixmap = pixmap;
    m_glXPixmap = glxPixmap;
    m_pixW = width;
    m_pixH = height;
    return true;
}

namespace {
int graphicsRowBytesPerPixel(uint32_t fourcc)
{
    switch (fourcc) {
    case VA_FOURCC_NV12:
    case VA_FOURCC_I420:
    case VA_FOURCC_YV12:
    case VA_FOURCC_IMC3:
        return 1;
    case VA_FOURCC_P010:
    case VA_FOURCC_P016:
        return 2;
    default:
        return 0;
    }
}

// Measured once per picture size. A failed read leaves the chip in use.
bool graphicsRowIsWider(VADisplay display, VASurfaceID surface, int width, int height,
                        int *rowW, int *rowH, bool *rowWider)
{
    if (width <= 0 || height <= 0)
        return false;
    if (*rowW == width && *rowH == height)
        return *rowWider;

    *rowW = width;
    *rowH = height;
    *rowWider = false;
    VAImage image;
    if (vaDeriveImage(display, surface, &image) == VA_STATUS_SUCCESS) {
        *rowWider = graphicsRowWiderThanPicture(width, static_cast<int>(image.pitches[0]),
                                                graphicsRowBytesPerPixel(image.format.fourcc));
        vaDestroyImage(display, image.image_id);
    }
    return *rowWider;
}
}

QmlAVHWOutput_VAAPI_GLX::~QmlAVHWOutput_VAAPI_GLX()
{
    // The display belongs to Qt. Release only the pixmap and texture this output created.
    releasePixmap();
    if (m_glTexture)
        glDeleteTextures(1, &m_glTexture);
}

QVariant QmlAVHWOutput_VAAPI_GLX::handle(const AVFramePtr &avFrame)
{
    if (!m_glXBindTexImageEXT || !m_glXReleaseTexImageEXT) {
        if (!m_handleFailed)
            logWarning() << "Failed to get GLX proc addresses.";
        m_handleFailed = true;
        return {};
    }
    if (avFrame->format != AV_PIX_FMT_VAAPI) {
        logWarning() << QString("Wrong pixel format: ") << QmlAVPixelFormat(avFrame->format);
        return {};
    }
    if (!avFrame->hw_frames_ctx || !avFrame->hw_frames_ctx->data)
        return {};

    auto avHWFramesCtx = reinterpret_cast<AVHWFramesContext *>(avFrame->hw_frames_ctx->data);
    auto vaDeviceCtx = static_cast<AVVAAPIDeviceContext *>(avHWFramesCtx->device_ctx->hwctx);
    VADisplay vaDisplay = vaDeviceCtx->display;
    VASurfaceID vaSurface = reinterpret_cast<uintptr_t>(avFrame->data[3]);

    if (!m_glxDisplay) {
        Display *glxDisplay = glXGetCurrentDisplay();
        if (!glxDisplay) {
            if (!m_handleFailed)
                logWarning() << "No current GLX display.";
            m_handleFailed = true;
            return {};
        }
        const int x11Screen = DefaultScreen(glxDisplay);
        const char *ext = glXQueryExtensionsString(glxDisplay, x11Screen);
        if (!ext || !QString(ext).contains(QStringLiteral("GLX_EXT_texture_from_pixmap"))) {
            if (!m_handleFailed)
                logWarning() << "GLX extension \"GLX_EXT_texture_from_pixmap\" is not supported!";
            m_handleFailed = true;
            return {};
        }

        glGenTextures(1, &m_glTexture);
        m_glxDisplay = glxDisplay;
    }

    // A main/sub switch changes the picture size. The pixmap has to match the frame.
    if (!m_x11Pixmap || m_pixW != avFrame->width || m_pixH != avFrame->height) {
        releasePixmap();
        if (!createPixmap(avFrame->width, avFrame->height)) {
            m_handleFailed = true;
            return {};
        }
    } else {
        glBindTexture(GL_TEXTURE_2D, m_glTexture);
        m_glXReleaseTexImageEXT(m_glxDisplay, m_glXPixmap, GLX_FRONT_EXT);
    }

    // The driver waits inside these calls with its own lock released. A decoder
    // context free on another thread has to wait until this handoff returns.
    bool handed = false;
    duringVaapiHandoff([&] {
        vaSyncSurface(vaDisplay, vaSurface);

        // Measured before the copy, so a wider row never reaches the window.
        if (graphicsRowIsWider(vaDisplay, vaSurface, avFrame->width, avFrame->height,
                               &m_rowW, &m_rowH, &m_rowWider)) {
            // The player names the camera and prints that once.
            m_handleFailed = true;
            return;
        }

        const uint status = vaPutSurface(vaDisplay, vaSurface, m_x11Pixmap,
                                         0, 0, avFrame->width, avFrame->height,
                                         0, 0, avFrame->width, avFrame->height,
                                         nullptr, 0, VA_FRAME_PICTURE | VA_SRC_BT601);
        if (status != VA_STATUS_SUCCESS) {
            // One line for every tile. The driver gave no reason, and each tile
            // then opens again on the processor.
            static std::atomic<bool> announced{false};
            if (!announced.exchange(true)) {
                std::fprintf(stderr, "Live pictures stayed on the processor. "
                                     "The graphics chip would not hand a frame to the window.\n");
            }
            m_handleFailed = true;
            return;
        }
        handed = true;
    });
    if (!handed)
        return {};

    XSync(m_glxDisplay, False);

    glBindTexture(GL_TEXTURE_2D, m_glTexture);

    m_glXBindTexImageEXT(m_glxDisplay, m_glXPixmap, GLX_FRONT_EXT, nullptr);

    glBindTexture(GL_TEXTURE_2D, 0);

    return m_glTexture;
}
#endif
