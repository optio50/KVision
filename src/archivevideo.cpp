#include "archivevideo.h"
#include "archiveframe.h"

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QOpenGLFunctions>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSGGeometry>
#include <QSGGeometryNode>
#include <QSGRendererInterface>
#include <QSGSimpleTextureNode>
#include <QSGTexture>

extern "C" {
#include <libavutil/pixfmt.h>
#include <libswscale/swscale.h>
}

#include <atomic>
#include <cstdio>
#include <mutex>

namespace {

std::atomic<bool> g_gpuFailed{false};
std::once_flag g_gpuLog;
std::once_flag g_cpuLog;

void logPicturePath(bool graphicsChip)
{
    std::call_once(graphicsChip ? g_gpuLog : g_cpuLog, [graphicsChip]() {
        std::fprintf(stderr, "Archive picture: %s\n", graphicsChip ? "graphics chip" : "processor");
    });
}

QImage yuvToRgb(const unsigned char *data, int width, int height)
{
    const ArchiveYv12Layout layout = archiveYv12Layout(width, height, width * height * 3 / 2);
    if (!layout.ok || !data)
        return QImage();

    QImage image(width, height, QImage::Format_RGB32);
    if (image.isNull())
        return QImage();

    const unsigned char *yPlane = data;
    const unsigned char *vPlane = yPlane + layout.yBytes;
    const unsigned char *uPlane = vPlane + layout.chromaBytes;
    const uint8_t *srcData[4] = { yPlane, uPlane, vPlane, nullptr };
    const int srcStride[4] = { width, width / 2, width / 2, 0 };
    uint8_t *dstData[4] = { image.bits(), nullptr, nullptr, nullptr };
    const int dstStride[4] = { int(image.bytesPerLine()), 0, 0, 0 };

    // One converter, shared by a snapshot and the processor fallback. Both are rare
    // next to the graphics-chip path, and the lock keeps the converter on one call.
    static std::mutex swsMutex;
    static SwsContext *sws = nullptr;
    std::lock_guard<std::mutex> lock(swsMutex);
    sws = sws_getCachedContext(sws, width, height, AV_PIX_FMT_YUV420P,
                               width, height, AV_PIX_FMT_BGRA,
                               SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!sws || sws_scale(sws, srcData, srcStride, 0, height, dstData, dstStride) <= 0)
        return QImage();
    return image;
}

bool sceneIsOpenGl(QQuickWindow *window)
{
    if (!window || !window->rendererInterface())
        return false;
    return window->rendererInterface()->graphicsApi() == QSGRendererInterface::OpenGL;
}

// One chroma or luma plane. The first memory row is the top of the picture, and the
// item maps texture v=0 to its top, which is the upright orientation for that upload.
class PlaneTexture : public QSGTexture
{
public:
    PlaneTexture()
    {
        setFiltering(Linear);
        setHorizontalWrapMode(ClampToEdge);
        setVerticalWrapMode(ClampToEdge);
    }

    ~PlaneTexture() override
    {
        if (!m_id)
            return;
        QOpenGLContext *context = QOpenGLContext::currentContext();
        if (!context)
            return;
        context->functions()->glDeleteTextures(1, &m_id);
    }

    void setPlane(const unsigned char *data, int width, int height)
    {
        m_data = data;
        m_width = width;
        m_height = height;
        m_dirty = true;
    }

    int textureId() const override
    {
        return int(m_id);
    }

    QSize textureSize() const override
    {
        return QSize(m_width, m_height);
    }

    bool hasAlphaChannel() const override { return false; }
    bool hasMipmaps() const override { return false; }

    void bind() override
    {
        QOpenGLContext *context = QOpenGLContext::currentContext();
        if (!context || m_width <= 0 || m_height <= 0)
            return;
        QOpenGLFunctions *gl = context->functions();
        if (!m_id) {
            gl->glGenTextures(1, &m_id);
            gl->glBindTexture(GL_TEXTURE_2D, m_id);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        } else {
            gl->glBindTexture(GL_TEXTURE_2D, m_id);
        }
        if (!m_dirty || !m_data)
            return;

        GLint previousAlignment = 4;
        gl->glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousAlignment);
        gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        const bool singleChannel = context->format().majorVersion() >= 3;
        const bool sameSize = m_uploadedWidth == m_width && m_uploadedHeight == m_height && m_singleChannel == singleChannel;
        if (singleChannel) {
            QOpenGLExtraFunctions *extra = context->extraFunctions();
            if (sameSize)
                extra->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, m_width, m_height, GL_RED, GL_UNSIGNED_BYTE, m_data);
            else
                extra->glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, m_width, m_height, 0, GL_RED, GL_UNSIGNED_BYTE, m_data);
        } else if (sameSize) {
            gl->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, m_width, m_height, GL_LUMINANCE, GL_UNSIGNED_BYTE, m_data);
        } else {
            gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, m_width, m_height, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, m_data);
        }
        gl->glPixelStorei(GL_UNPACK_ALIGNMENT, previousAlignment);
        m_uploadedWidth = m_width;
        m_uploadedHeight = m_height;
        m_singleChannel = singleChannel;
        m_dirty = false;
    }

private:
    const unsigned char *m_data = nullptr;
    int m_width = 0;
    int m_height = 0;
    int m_uploadedWidth = 0;
    int m_uploadedHeight = 0;
    bool m_singleChannel = false;
    bool m_dirty = false;
    GLuint m_id = 0;
};

class YuvMaterial : public QSGMaterial
{
public:
    YuvMaterial()
    {
        // The picture is opaque, and the window's transform has to be the one the shader multiplies.
        setFlag(Blending, false);
        setFlag(RequiresFullMatrix);
    }

    QSGMaterialType *type() const override
    {
        static QSGMaterialType shared;
        return &shared;
    }

    QSGMaterialShader *createShader() const override;

    int compare(const QSGMaterial *other) const override
    {
        const auto *rest = static_cast<const YuvMaterial *>(other);
        if (rest == this)
            return 0;
        return frame.get() < rest->frame.get() ? -1 : 1;
    }

    void setPicture(const std::shared_ptr<ArchivePicture> &picture)
    {
        frame = picture;
        const ArchiveYv12Layout layout = archiveYv12Layout(picture->width, picture->height, picture->yv12.size());
        const auto *bytes = reinterpret_cast<const unsigned char *>(picture->yv12.constData());
        yPlane.setPlane(bytes, picture->width, picture->height);
        // YV12 stores V before U. The shader samples them as U and V.
        vPlane.setPlane(bytes + layout.yBytes, picture->width / 2, picture->height / 2);
        uPlane.setPlane(bytes + layout.yBytes + layout.chromaBytes, picture->width / 2, picture->height / 2);
    }

    PlaneTexture yPlane;
    PlaneTexture uPlane;
    PlaneTexture vPlane;
    std::shared_ptr<ArchivePicture> frame;
    QPointer<QQuickItem> owner;
};

class YuvShader : public QSGMaterialShader
{
public:
    const char *vertexShader() const override
    {
        // The geometry stores a 2-component position. Expanding it here keeps the
        // texture coordinate in its own attribute.
        return
            "attribute highp vec2 qt_VertexPosition;\n"
            "attribute highp vec2 qt_VertexTexCoord;\n"
            "uniform highp mat4 qt_Matrix;\n"
            "varying highp vec2 vTex;\n"
            "void main() {\n"
            "    gl_Position = qt_Matrix * vec4(qt_VertexPosition, 0.0, 1.0);\n"
            "    vTex = qt_VertexTexCoord;\n"
            "}\n";
    }

    const char *fragmentShader() const override
    {
        // Full-range BT.601, the same conversion the old per-pixel loop approximated.
        return
            "varying highp vec2 vTex;\n"
            "uniform sampler2D yTex;\n"
            "uniform sampler2D uTex;\n"
            "uniform sampler2D vTexSampler;\n"
            "uniform highp float qt_Opacity;\n"
            "void main() {\n"
            "    highp float y = texture2D(yTex, vTex).r;\n"
            "    highp float u = texture2D(uTex, vTex).r - 0.50196;\n"
            "    highp float v = texture2D(vTexSampler, vTex).r - 0.50196;\n"
            "    highp float r = y + 1.402 * v;\n"
            "    highp float g = y - 0.344136 * u - 0.714136 * v;\n"
            "    highp float b = y + 1.772 * u;\n"
            "    gl_FragColor = vec4(r, g, b, 1.0) * qt_Opacity;\n"
            "}\n";
    }

    char const *const *attributeNames() const override
    {
        static const char *const names[] = { "qt_VertexPosition", "qt_VertexTexCoord", nullptr };
        return names;
    }

    void initialize() override
    {
        if (!program()->isLinked())
            return;
        m_matrix = program()->uniformLocation("qt_Matrix");
        m_opacity = program()->uniformLocation("qt_Opacity");
        m_y = program()->uniformLocation("yTex");
        m_u = program()->uniformLocation("uTex");
        m_v = program()->uniformLocation("vTexSampler");
    }

    void updateState(const RenderState &state, QSGMaterial *newMaterial, QSGMaterial *oldMaterial) override
    {
        Q_UNUSED(oldMaterial);
        auto *material = static_cast<YuvMaterial *>(newMaterial);
        if (!program()->isLinked()) {
            if (!g_gpuFailed.exchange(true)) {
                logPicturePath(false);
                QPointer<QQuickItem> owner = material->owner;
                if (owner) {
                    QMetaObject::invokeMethod(owner.data(), [owner]() {
                        if (owner)
                            owner->update();
                    }, Qt::QueuedConnection);
                }
            }
            return;
        }
        if (state.isMatrixDirty())
            program()->setUniformValue(m_matrix, state.combinedMatrix());
        if (state.isOpacityDirty())
            program()->setUniformValue(m_opacity, float(state.opacity()));
        QOpenGLFunctions *gl = QOpenGLContext::currentContext()->functions();
        gl->glActiveTexture(GL_TEXTURE0);
        material->yPlane.bind();
        program()->setUniformValue(m_y, 0);
        gl->glActiveTexture(GL_TEXTURE1);
        material->uPlane.bind();
        program()->setUniformValue(m_u, 1);
        gl->glActiveTexture(GL_TEXTURE2);
        material->vPlane.bind();
        program()->setUniformValue(m_v, 2);
        gl->glActiveTexture(GL_TEXTURE0);
    }

private:
    int m_matrix = -1;
    int m_opacity = -1;
    int m_y = -1;
    int m_u = -1;
    int m_v = -1;
};

QSGMaterialShader *YuvMaterial::createShader() const
{
    return new YuvShader;
}

class YuvNode : public QSGGeometryNode
{
public:
    explicit YuvNode(QQuickItem *owner)
        : m_geometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4)
    {
        m_geometry.setDrawingMode(QSGGeometry::DrawTriangleStrip);
        setGeometry(&m_geometry);
        m_material.owner = owner;
        setMaterial(&m_material);
        setFlag(OwnsMaterial, false);
    }

    void setPicture(const std::shared_ptr<ArchivePicture> &picture, const QRectF &rect)
    {
        m_material.setPicture(picture);
        QSGGeometry::TexturedPoint2D *vertex = m_geometry.vertexDataAsTexturedPoint2D();
        vertex[0].set(float(rect.left()), float(rect.top()), 0.0f, 0.0f);
        vertex[1].set(float(rect.left()), float(rect.bottom()), 0.0f, 1.0f);
        vertex[2].set(float(rect.right()), float(rect.top()), 1.0f, 0.0f);
        vertex[3].set(float(rect.right()), float(rect.bottom()), 1.0f, 1.0f);
        markDirty(DirtyGeometry | DirtyMaterial);
    }

private:
    QSGGeometry m_geometry;
    YuvMaterial m_material;
};

class RgbNode : public QSGSimpleTextureNode
{
public:
    RgbNode()
    {
        setOwnsTexture(false);
        setFiltering(QSGTexture::Linear);
    }

    ~RgbNode() override
    {
        delete m_texture;
    }

    void setPicture(QQuickWindow *window, const QImage &image, const QRectF &rect)
    {
        QSGTexture *texture = window->createTextureFromImage(image);
        QSGTexture *previous = this->texture();
        setOwnsTexture(false);
        setTexture(texture);
        delete previous;
        m_texture = texture;
        setRect(rect);
        markDirty(DirtyGeometry | DirtyMaterial);
    }

private:
    QSGTexture *m_texture = nullptr;
};

class PictureNode : public QSGNode
{
public:
    ~PictureNode() override
    {
        // Take the children off the tree before deleting them. The scene that
        // owns this node must not walk these children itself.
        if (m_yuv) {
            removeChildNode(m_yuv);
            delete m_yuv;
            m_yuv = nullptr;
        }
        if (m_rgb) {
            removeChildNode(m_rgb);
            delete m_rgb;
            m_rgb = nullptr;
        }
    }

    void present(QQuickWindow *window, QQuickItem *owner, const QRectF &rect,
                 const std::shared_ptr<ArchivePicture> &picture, bool useGpu)
    {
        if (useGpu) {
            if (m_rgb) {
                removeChildNode(m_rgb);
                delete m_rgb;
                m_rgb = nullptr;
            }
            if (!m_yuv) {
                logPicturePath(true);
                m_yuv = new YuvNode(owner);
                appendChildNode(m_yuv);
            }
            m_yuv->setPicture(picture, rect);
            return;
        }

        if (m_yuv) {
            removeChildNode(m_yuv);
            delete m_yuv;
            m_yuv = nullptr;
        }
        const QImage image = yuvToRgb(reinterpret_cast<const unsigned char *>(picture->yv12.constData()),
                                      picture->width, picture->height);
        if (image.isNull())
            return;
        logPicturePath(false);
        if (!m_rgb) {
            m_rgb = new RgbNode;
            appendChildNode(m_rgb);
        }
        m_rgb->setPicture(window, image, rect);
    }

private:
    YuvNode *m_yuv = nullptr;
    RgbNode *m_rgb = nullptr;
};

} // namespace

QImage archiveYuvToRgb(const QByteArray &yv12, int width, int height)
{
    return yuvToRgb(reinterpret_cast<const unsigned char *>(yv12.constData()), width, height);
}

QSGNode *updateArchivePictureNode(QSGNode *previous, QQuickWindow *window, QQuickItem *owner,
                                  const QRectF &videoRect, const std::shared_ptr<ArchivePicture> &picture)
{
    if (!picture || picture->yv12.isEmpty() || !archiveYv12Layout(picture->width, picture->height, picture->yv12.size()).ok) {
        delete previous;
        return nullptr;
    }
    if (videoRect.width() < 1.0 || videoRect.height() < 1.0)
        return previous;

    auto *node = dynamic_cast<PictureNode *>(previous);
    if (!node) {
        delete previous;
        node = new PictureNode;
    }
    const bool useGpu = sceneIsOpenGl(window) && !g_gpuFailed.load();
    node->present(window, owner, videoRect, picture, useGpu);
    return node;
}
