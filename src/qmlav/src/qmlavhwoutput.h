#ifndef QMLAVHWOUTPUT_H
#define QMLAVHWOUTPUT_H

#include <QAbstractVideoBuffer>

#include "qmlavutils.h"
#include "qmlavformat.h"

class QmlAVHWOutput
{
public:
    enum Type
    {
        TypeUnknown,
        TypeVAAPI_GLX
    };

    QmlAVHWOutput() { }
    virtual ~QmlAVHWOutput() { }

    QmlAVHWOutput(const QmlAVHWOutput &other) = delete;
    QmlAVHWOutput &operator=(const QmlAVHWOutput &other) = delete;

    virtual Type type() const = 0;
    virtual QmlAVPixelFormat pixelFormat() const = 0;
    virtual QAbstractVideoBuffer::HandleType handleType() const = 0;
    virtual QVariant handle(const AVFramePtr &avFrame) = 0;
    // True after the output could not turn a frame into a texture. Stays set.
    virtual bool handleFailed() const { return false; }
    // The picture stayed on the processor because its graphics row is wider.
    virtual bool graphicsRowWider() const { return false; }
    virtual int graphicsPictureWidth() const { return 0; }
    virtual int graphicsPictureHeight() const { return 0; }
};

#if defined(__linux__) && !defined(__ANDROID__)
#include <QEvent> // Must be included first due to conflict with X11/X.h
#include <GL/glx.h>

class QmlAVHWOutput_VAAPI_GLX final : public QmlAVHWOutput
{
public:
    QmlAVHWOutput_VAAPI_GLX();
    ~QmlAVHWOutput_VAAPI_GLX() override;

    Type type() const override { return TypeVAAPI_GLX; }
    QmlAVPixelFormat pixelFormat() const override { return AV_PIX_FMT_BGR32; }
    QAbstractVideoBuffer::HandleType handleType() const override { return QAbstractVideoBuffer::GLTextureHandle; }
    QVariant handle(const AVFramePtr &avFrame) override;
    bool handleFailed() const override { return m_handleFailed; }
    bool graphicsRowWider() const override { return m_rowWider; }
    int graphicsPictureWidth() const override { return m_rowW; }
    int graphicsPictureHeight() const override { return m_rowH; }

private:
    // One picture the window may still be drawing, and the one before it.
    // The copy goes into a third, so the texture on screen is never released
    // while the next frame is prepared.
    static const int kPictureSlots = 3;
    struct PictureSlot {
        GLuint texture = 0;
        Pixmap x11 = 0;
        GLXPixmap glx = 0;
        int w = 0;
        int h = 0;
        bool bound = false;
    };

    int backSlot() const;
    void unbindSlot(PictureSlot &slot);
    void releaseSlotPixmap(PictureSlot &slot);
    bool createSlotPixmap(PictureSlot &slot, int width, int height);
    bool prepareSlot(PictureSlot &slot, int width, int height);

    Display *m_glxDisplay;
    PictureSlot m_slot[kPictureSlots];
    int m_shown = -1;
    int m_before = -1;
    const AVFrame *m_shownFrame = nullptr;
    int m_rowW;
    int m_rowH;
    int m_rowBytes;
    int m_rowBpp;
    bool m_rowMeasured;
    bool m_rowWider;
    bool m_handleFailed;
    GC m_gc;

    PFNGLXBINDTEXIMAGEEXTPROC m_glXBindTexImageEXT;
    PFNGLXRELEASETEXIMAGEEXTPROC m_glXReleaseTexImageEXT;
};
#endif

#endif // QMLAVHWOUTPUT_H
