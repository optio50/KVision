#pragma once

#include <QFile>
#include <QMutex>

// KVision's FFmpeg logger. Without --verbose it prints nothing.
// libmpv replaces this while a YouTube player exists, and puts FFmpeg's own
// logger back when that player closes. Call install again after either change.
extern QFile *g_logFile;
extern QMutex g_logMutex;

void installKvisionFfmpegLog();
// Read at each log line. A null probe stays quiet, which is a run without --verbose.
void setKvisionFfmpegVerboseProbe(bool (*probe)());
