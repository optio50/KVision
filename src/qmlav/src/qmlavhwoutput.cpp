#include "qmlavhwoutput.h"
#include "hwdecode_decision.h"
#include "vaapi_handoff_lock.h"

#if defined(__linux__) && !defined(__ANDROID__)
#include <va/va_x11.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <vector>

extern "C" {
    #include <libavutil/hwcontext_vaapi.h>
}

QmlAVHWOutput_VAAPI_GLX::QmlAVHWOutput_VAAPI_GLX()
    : m_glxDisplay(nullptr)
    , m_rowW(0)
    , m_rowH(0)
    , m_rowBytes(0)
    , m_rowBpp(0)
    , m_rowMeasured(false)
    , m_rowWider(false)
    , m_handleFailed(false)
    , m_gc(nullptr)
{
    m_glXBindTexImageEXT = reinterpret_cast<PFNGLXBINDTEXIMAGEEXTPROC>(glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXBindTexImageEXT")));
    m_glXReleaseTexImageEXT = reinterpret_cast<PFNGLXRELEASETEXIMAGEEXTPROC>(glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXReleaseTexImageEXT")));
}

int QmlAVHWOutput_VAAPI_GLX::backSlot() const
{
    for (int i = 0; i < kPictureSlots; ++i) {
        if (i != m_shown && i != m_before)
            return i;
    }
    return 0;
}

void QmlAVHWOutput_VAAPI_GLX::unbindSlot(PictureSlot &slot)
{
    if (!slot.bound || !m_glxDisplay || !slot.glx || !m_glXReleaseTexImageEXT)
        return;
    glBindTexture(GL_TEXTURE_2D, slot.texture);
    m_glXReleaseTexImageEXT(m_glxDisplay, slot.glx, GLX_FRONT_EXT);
    glBindTexture(GL_TEXTURE_2D, 0);
    slot.bound = false;
}

void QmlAVHWOutput_VAAPI_GLX::releaseSlotPixmap(PictureSlot &slot)
{
    unbindSlot(slot);
    if (m_glxDisplay && slot.glx)
        glXDestroyPixmap(m_glxDisplay, slot.glx);
    slot.glx = 0;
    if (m_glxDisplay && slot.x11)
        XFreePixmap(m_glxDisplay, slot.x11);
    slot.x11 = 0;
    slot.w = 0;
    slot.h = 0;
}

bool QmlAVHWOutput_VAAPI_GLX::createSlotPixmap(PictureSlot &slot, int width, int height)
{
    if (!m_glxDisplay || width <= 0 || height <= 0)
        return false;
    if (!slot.texture)
        glGenTextures(1, &slot.texture);
    if (!slot.texture)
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

    slot.x11 = pixmap;
    slot.glx = glxPixmap;
    slot.w = width;
    slot.h = height;
    slot.bound = false;
    return true;
}

bool QmlAVHWOutput_VAAPI_GLX::prepareSlot(PictureSlot &slot, int width, int height)
{
    // This slot is not the one on screen. Releasing it leaves the shown picture bound.
    if (slot.x11 && slot.w == width && slot.h == height && slot.texture) {
        unbindSlot(slot);
        return true;
    }
    releaseSlotPixmap(slot);
    return createSlotPixmap(slot, width, height);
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

struct MeasuredRow {
    bool measured = false;
    int rowBytes = 0;
    int bytesPerPixel = 0;
};

// Measured once per picture size. A failed read leaves the direct copy in use.
MeasuredRow measureGraphicsRow(VADisplay display, VASurfaceID surface, int width, int height,
                               int *rowW, int *rowH, int *rowBytes, int *rowBpp, bool *rowMeasured)
{
    MeasuredRow out;
    if (width <= 0 || height <= 0)
        return out;
    if (*rowMeasured && *rowW == width && *rowH == height) {
        out.measured = true;
        out.rowBytes = *rowBytes;
        out.bytesPerPixel = *rowBpp;
        return out;
    }

    *rowW = width;
    *rowH = height;
    *rowBytes = 0;
    *rowBpp = 0;
    *rowMeasured = false;
    VAImage image;
    if (vaDeriveImage(display, surface, &image) == VA_STATUS_SUCCESS) {
        *rowBytes = static_cast<int>(image.pitches[0]);
        *rowBpp = graphicsRowBytesPerPixel(image.format.fourcc);
        *rowMeasured = true;
        vaDestroyImage(display, image.image_id);
    }
    out.measured = *rowMeasured;
    out.rowBytes = *rowBytes;
    out.bytesPerPixel = *rowBpp;
    return out;
}

struct VisiblePlanes {
    bool ok = false;
    int bytesPerPixel = 1;
    int width = 0;
    int height = 0;
    int yPitch = 0;
    int uPitch = 0;
    int vPitch = 0;
    bool interleaved = false;
    std::vector<uint8_t> y;
    std::vector<uint8_t> u;
    std::vector<uint8_t> v;
};

bool takePlane(const uint8_t *base, uint32_t dataSize, uint32_t offset, int pitch, int rows, std::vector<uint8_t> *dst)
{
    if (!base || !dst || pitch <= 0 || rows <= 0 || offset >= dataSize)
        return false;
    const size_t bytes = static_cast<size_t>(pitch) * static_cast<size_t>(rows);
    if (static_cast<size_t>(offset) + bytes > static_cast<size_t>(dataSize))
        return false;
    dst->assign(base + offset, base + offset + bytes);
    return true;
}

// One read of the chip's picture. The driver's padding stays in the planes
// and is skipped when the window is filled.
VisiblePlanes grabVisiblePlanes(VADisplay display, VASurfaceID surface, int width, int height)
{
    VisiblePlanes out;
    out.width = width;
    out.height = height;
    if (width <= 0 || height < 2)
        return out;
    VAImage image;
    if (vaDeriveImage(display, surface, &image) != VA_STATUS_SUCCESS)
        return out;
    void *mem = nullptr;
    if (vaMapBuffer(display, image.buf, &mem) != VA_STATUS_SUCCESS) {
        vaDestroyImage(display, image.image_id);
        return out;
    }
    const auto *base = static_cast<const uint8_t *>(mem);
    const int bpp = graphicsRowBytesPerPixel(image.format.fourcc);
    const int chromaRows = height / 2;
    const bool planar = image.num_planes >= 3;
    const bool interleaved = image.num_planes == 2;
    bool got = bpp > 0 && (planar || interleaved);
    if (got) {
        got = takePlane(base, image.data_size, image.offsets[0], static_cast<int>(image.pitches[0]), height, &out.y);
        out.yPitch = static_cast<int>(image.pitches[0]);
    }
    if (got && interleaved) {
        got = takePlane(base, image.data_size, image.offsets[1], static_cast<int>(image.pitches[1]), chromaRows, &out.u);
        out.uPitch = static_cast<int>(image.pitches[1]);
        out.interleaved = true;
    } else if (got && planar) {
        const bool vThenU = image.format.fourcc == VA_FOURCC_YV12 || image.format.fourcc == VA_FOURCC_IMC3;
        const int uPlane = vThenU ? 2 : 1;
        const int vPlane = vThenU ? 1 : 2;
        got = takePlane(base, image.data_size, image.offsets[uPlane], static_cast<int>(image.pitches[uPlane]), chromaRows, &out.u)
                && takePlane(base, image.data_size, image.offsets[vPlane], static_cast<int>(image.pitches[vPlane]), chromaRows, &out.v);
        out.uPitch = static_cast<int>(image.pitches[uPlane]);
        out.vPitch = static_cast<int>(image.pitches[vPlane]);
    }
    out.bytesPerPixel = bpp;
    out.ok = got;
    vaUnmapBuffer(display, image.buf);
    vaDestroyImage(display, image.image_id);
    return out;
}

int sample8(const uint8_t *p, int bytesPerPixel)
{
    if (bytesPerPixel == 1)
        return p[0];
    return (p[0] | (p[1] << 8)) >> 8;
}

void bt601ToRgb(int y, int u, int v, int *r, int *g, int *b)
{
    const int c = y - 16;
    const int d = u - 128;
    const int e = v - 128;
    auto clip = [](int value) {
        if (value < 0)
            return 0;
        if (value > 255)
            return 255;
        return value;
    };
    *r = clip((298 * c + 409 * e + 128) >> 8);
    *g = clip((298 * c - 100 * d - 208 * e + 128) >> 8);
    *b = clip((298 * c + 516 * d + 128) >> 8);
}

bool sampleChroma(const VisiblePlanes &planes, int x, int y, int *u, int *v)
{
    const int bpp = planes.bytesPerPixel;
    const int row = y / 2;
    const int cx = x / 2;
    if (planes.interleaved) {
        const int need = row * planes.uPitch + (cx * 2 + 1) * bpp;
        if (need < 0 || static_cast<size_t>(need + bpp) > planes.u.size())
            return false;
        const uint8_t *uv = planes.u.data() + row * planes.uPitch + cx * 2 * bpp;
        *u = sample8(uv, bpp);
        *v = sample8(uv + bpp, bpp);
        return true;
    }
    const int uNeed = row * planes.uPitch + cx * bpp;
    const int vNeed = row * planes.vPitch + cx * bpp;
    if (uNeed < 0 || vNeed < 0
            || static_cast<size_t>(uNeed + bpp) > planes.u.size()
            || static_cast<size_t>(vNeed + bpp) > planes.v.size())
        return false;
    *u = sample8(planes.u.data() + uNeed, bpp);
    *v = sample8(planes.v.data() + vNeed, bpp);
    return true;
}

// Writes the visible picture into the pixmap. Padding in the driver's row is skipped.
bool drawVisiblePlanes(Display *dpy, Pixmap pixmap, GC *gc, const VisiblePlanes &planes)
{
    if (!planes.ok || !dpy || !pixmap)
        return false;
    const int screen = DefaultScreen(dpy);
    Visual *visual = DefaultVisual(dpy, screen);
    const int depth = DefaultDepth(dpy, screen);
    if (!visual || depth <= 0 || !visual->red_mask || !visual->green_mask || !visual->blue_mask)
        return false;
    const int width = planes.width;
    const int height = planes.height;
    const int stride = width * 4;
    auto *data = static_cast<char *>(malloc(static_cast<size_t>(stride) * static_cast<size_t>(height)));
    if (!data)
        return false;
    XImage *image = XCreateImage(dpy, visual, static_cast<unsigned>(depth), ZPixmap, 0, data, static_cast<unsigned>(width), static_cast<unsigned>(height), 32, stride);
    if (!image) {
        free(data);
        return false;
    }
    if (image->bits_per_pixel != 32 || image->byte_order != LSBFirst) {
        XDestroyImage(image);
        return false;
    }
    const int rshift = __builtin_ctz(visual->red_mask);
    const int gshift = __builtin_ctz(visual->green_mask);
    const int bshift = __builtin_ctz(visual->blue_mask);
    const int bpp = planes.bytesPerPixel;
    for (int y = 0; y < height; ++y) {
        const int yNeed = y * planes.yPitch;
        if (yNeed < 0 || static_cast<size_t>(yNeed + width * bpp) > planes.y.size()) {
            XDestroyImage(image);
            return false;
        }
        auto *dst = reinterpret_cast<uint32_t *>(image->data + static_cast<size_t>(y) * static_cast<size_t>(image->bytes_per_line));
        const uint8_t *src = planes.y.data() + yNeed;
        for (int x = 0; x < width; ++x) {
            int u = 128;
            int v = 128;
            if (!sampleChroma(planes, x, y, &u, &v)) {
                XDestroyImage(image);
                return false;
            }
            int r = 0;
            int g = 0;
            int b = 0;
            bt601ToRgb(sample8(src + x * bpp, bpp), u, v, &r, &g, &b);
            dst[x] = (static_cast<uint32_t>(r) << rshift)
                    | (static_cast<uint32_t>(g) << gshift)
                    | (static_cast<uint32_t>(b) << bshift);
        }
    }
    if (!*gc)
        *gc = XCreateGC(dpy, pixmap, 0, nullptr);
    if (!*gc) {
        XDestroyImage(image);
        return false;
    }
    XPutImage(dpy, pixmap, *gc, image, 0, 0, 0, 0, static_cast<unsigned>(width), static_cast<unsigned>(height));
    XDestroyImage(image);
    return true;
}
}

QmlAVHWOutput_VAAPI_GLX::~QmlAVHWOutput_VAAPI_GLX()
{
    // The display belongs to Qt. Release only the pixmaps and textures this output created.
    for (int i = 0; i < kPictureSlots; ++i) {
        releaseSlotPixmap(m_slot[i]);
        if (m_slot[i].texture)
            glDeleteTextures(1, &m_slot[i].texture);
        m_slot[i].texture = 0;
    }
    if (m_glxDisplay && m_gc)
        XFreeGC(m_glxDisplay, m_gc);
    m_gc = nullptr;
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

    // Asked again for the picture already on screen. Releasing that texture
    // is what paints the empty green frame.
    if (m_shown >= 0 && avFrame.get() == m_shownFrame && m_slot[m_shown].bound)
        return m_slot[m_shown].texture;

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

        m_glxDisplay = glxDisplay;
    }

    // The next picture is copied into a slot the window is not drawing.
    // The one on screen stays bound until this copy is finished.
    const int idx = backSlot();
    PictureSlot &slot = m_slot[idx];
    if (!prepareSlot(slot, avFrame->width, avFrame->height)) {
        m_handleFailed = true;
        return {};
    }

    // The driver waits inside these calls with its own lock released. A decoder
    // context free on another thread has to wait until this handoff returns.
    bool handed = false;
    VisiblePlanes copied;
    GraphicsRowDraw draw = GraphicsRowDraw::PutAsIs;
    duringVaapiHandoff([&] {
        vaSyncSurface(vaDisplay, vaSurface);

        const MeasuredRow row = measureGraphicsRow(vaDisplay, vaSurface, avFrame->width, avFrame->height,
                                                   &m_rowW, &m_rowH, &m_rowBytes, &m_rowBpp, &m_rowMeasured);
        draw = graphicsRowDraw(avFrame->width, row.rowBytes, row.bytesPerPixel, row.measured);
        if (draw == GraphicsRowDraw::LeaveOnProcessor) {
            m_handleFailed = true;
            return;
        }
        if (draw == GraphicsRowDraw::CopyVisible) {
            copied = grabVisiblePlanes(vaDisplay, vaSurface, avFrame->width, avFrame->height);
            if (!copied.ok) {
                m_rowWider = true;
                m_handleFailed = true;
                draw = GraphicsRowDraw::LeaveOnProcessor;
            }
            return;
        }

        const uint status = vaPutSurface(vaDisplay, vaSurface, slot.x11,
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
    if (draw == GraphicsRowDraw::CopyVisible) {
        if (!copied.ok || !drawVisiblePlanes(m_glxDisplay, slot.x11, &m_gc, copied)) {
            m_rowWider = true;
            m_handleFailed = true;
            return {};
        }
        handed = true;
    }
    if (!handed)
        return {};

    XSync(m_glxDisplay, False);

    glBindTexture(GL_TEXTURE_2D, slot.texture);
    m_glXBindTexImageEXT(m_glxDisplay, slot.glx, GLX_FRONT_EXT, nullptr);
    glBindTexture(GL_TEXTURE_2D, 0);
    slot.bound = true;
    m_before = m_shown;
    m_shown = idx;
    m_shownFrame = avFrame.get();
    return slot.texture;
}
#endif
