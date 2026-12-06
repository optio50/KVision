#include "ffmpeglog.h"

#include "rtspaudiocompat.h"

#include <QDateTime>
#include <QMutexLocker>
#include <QString>
#include <QTextStream>

#include <cstdarg>
#include <cstdio>
#include <cstring>

extern "C" {
#include <libavformat/avformat.h>
#include <libavutil/log.h>
}

QFile *g_logFile = nullptr;
QMutex g_logMutex;

namespace {

bool (*g_verboseProbe)() = nullptr;

} // namespace

void setKvisionFfmpegVerboseProbe(bool (*probe)())
{
    g_verboseProbe = probe;
}

namespace {

const char *formatContextUrl(void *ptr)
{
    if (!ptr)
        return nullptr;
    const AVClass *cls = *static_cast<const AVClass *const *>(ptr);
    if (!cls || !cls->class_name || std::strcmp(cls->class_name, "AVFormatContext") != 0)
        return nullptr;
    return static_cast<AVFormatContext *>(ptr)->url;
}

void kvisionFfmpegLog(void *ptr, int level, const char *fmt, va_list vl)
{
    // A recorder announced AAC with a payload id that does not match its fmtp line.
    // One bad packet is ignored. A camera that keeps failing is offered the repair once.
    // The callback may be off the window thread.
    // The demuxer context carries the camera address. The password in that address is not kept.
    if (fmt && std::strstr(fmt, "Error parsing AU headers") != nullptr)
        RtspAudioCompat::noteAuHeaderError(formatContextUrl(ptr));
    const bool diagnosticLogsEnabled = (g_verboseProbe && g_verboseProbe()) || (g_logFile != nullptr);
    if (!diagnosticLogsEnabled || level > AV_LOG_WARNING)
        return;

    char message[1024];
    vsnprintf(message, sizeof(message), fmt, vl);
    const QString msg = QString::fromUtf8(message).trimmed();
    if (msg.isEmpty())
        return;

    if (msg.contains(QLatin1String("PPS id out of range")) ||
        msg.contains(QLatin1String("non-existing PPS 0 referenced")) ||
        msg.contains(QLatin1String("no frame!")) ||
        msg.contains(QLatin1String("Skipping invalid undecodable NALU")) ||
        msg.contains(QLatin1String("reference picture missing during")) ||
        msg.contains(QLatin1String("missing picture in access unit")) ||
        msg.contains(QLatin1String("Could not find ref with POC")) ||
        msg.contains(QLatin1String("Error constructing the frame RPS")) ||
        msg.contains(QLatin1String("cabac_init_idc 32 overflow")) ||
        msg.contains(QLatin1String("Missing reference picture")) ||
        msg.contains(QLatin1String("Failed reading RTSP data: Immediate exit requested")) ||
        msg.contains(QLatin1String("top block unavailable for requested intra mode")) ||
        msg.contains(QLatin1String("error while decoding MB"))) {
        return;
    }

    if (g_logFile) {
        QMutexLocker locker(&g_logMutex);
        if (g_logFile->isOpen()) {
            QTextStream out(g_logFile);
            out << QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz "))
                << QStringLiteral("[FFmpeg] ") << msg << QLatin1Char('\n');
            out.flush();
        }
    } else {
        fprintf(stderr, "[FFmpeg] %s\n", qPrintable(msg));
    }
}

} // namespace

void installKvisionFfmpegLog()
{
    av_log_set_callback(kvisionFfmpegLog);
}
