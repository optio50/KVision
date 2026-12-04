#include "hwdecode.h"

#include "qmlavdecoder.h"

#include <QGuiApplication>
#include <QMutex>
#include <QMutexLocker>
#include <QSet>

#include <cstdio>

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>

extern "C" {
#include <libavutil/hwcontext.h>
}

#if defined(__linux__) && !defined(__ANDROID__)
#include <QEvent>
#include <GL/glx.h>
#include <X11/Xlib.h>
#endif

HwDecode::HwDecode(QObject *parent)
    : QObject(parent)
{
}

void announceGraphicsRowOnce(const QString &cameraKey, const QString &name, int width, int height)
{
    static QMutex mutex;
    static QSet<QString> seen;
    QString line;
    {
        QMutexLocker lock(&mutex);
        line = takeGraphicsRowAnnouncement(&seen, cameraKey, name, width, height);
    }
    if (line.isEmpty())
        return;
    fprintf(stderr, "%s\n", qPrintable(line));
    fflush(stderr);
}

QVariantMap HwDecode::optionsFor(const QString &setting, const QVariantMap &userOptions)
{
    // Off never probes. Auto probes once, including a switch to Auto after startup.
    if (setting == QLatin1String("auto") && !m_probed)
        probe();
    return hwDecodeOptions(setting, m_available, userOptions);
}

void HwDecode::probe()
{
    if (m_probed)
        return;
    m_probed = true;

    if (QGuiApplication::platformName() != QLatin1String("xcb")) {
        fprintf(stderr, "Hardware decode: not available (window system is not X11)\n");
        fflush(stderr);
        return;
    }

#if !defined(__linux__) || defined(__ANDROID__)
    fprintf(stderr, "Hardware decode: not available\n");
    fflush(stderr);
    return;
#else
    // The extension check opens its own display on this thread and closes it.
    // Qt has already started X, so this does not call XInitThreads. The device
    // open runs beside this thread and is abandoned if it is still going after
    // two seconds. A late result is discarded and is not published.
    bool glxOk = false;
    Display *display = XOpenDisplay(nullptr);
    if (display) {
        const int screen = DefaultScreen(display);
        const char *ext = glXQueryExtensionsString(display, screen);
        glxOk = ext && std::strstr(ext, "GLX_EXT_texture_from_pixmap") != nullptr;
        XCloseDisplay(display);
    }
    if (!glxOk) {
        fprintf(stderr, "Hardware decode: not available (GLX texture from pixmap is missing)\n");
        fflush(stderr);
        return;
    }

    struct Attempt {
        std::mutex mutex;
        std::condition_variable doneCv;
        bool done = false;
        bool cancel = false;
        AVBufferRef *device = nullptr;
    };
    auto attempt = std::make_shared<Attempt>();

    QmlAVVideoDecoder::prepareVaapiDisplay();

    std::thread worker([attempt]() {
        AVDictionary *opts = nullptr;
        av_dict_set(&opts, "connection_type", "x11", 0);
        AVBufferRef *created = nullptr;
        const int ret = av_hwdevice_ctx_create(&created, AV_HWDEVICE_TYPE_VAAPI, nullptr, opts, 0);
        av_dict_free(&opts);

        std::lock_guard<std::mutex> lock(attempt->mutex);
        if (attempt->cancel) {
            if (created)
                av_buffer_unref(&created);
        } else if (ret >= 0) {
            attempt->device = created;
        } else if (created) {
            av_buffer_unref(&created);
        }
        attempt->done = true;
        attempt->doneCv.notify_one();
    });

    bool timedOut = false;
    {
        std::unique_lock<std::mutex> lock(attempt->mutex);
        if (!attempt->doneCv.wait_for(lock, std::chrono::seconds(2), [&]() { return attempt->done; })) {
            attempt->cancel = true;
            timedOut = true;
        }
    }

    if (timedOut) {
        worker.detach();
        fprintf(stderr, "Hardware decode: not available (probe timed out)\n");
        fflush(stderr);
        return;
    }

    worker.join();
    if (!attempt->device) {
        fprintf(stderr, "Hardware decode: not available (VAAPI device did not open)\n");
        fflush(stderr);
        return;
    }

    QmlAVVideoDecoder::setSharedVaapiDevice(attempt->device);
    av_buffer_unref(&attempt->device);
    m_available = true;
    emit availableChanged();
    fprintf(stderr, "Hardware decode: available (VAAPI)\n");
    fflush(stderr);
#endif
}
