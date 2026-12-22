#include "hikvisiondownloader.h"
#include "downloadclip.h"
#include "ffmpegerrortail.h"
#include "hikvisionmanager.h"
#include "qmlav/src/qmlavdemuxer.h"
#include <QDebug>
#include <QThread>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QCoreApplication>
#include <QStandardPaths>
#include <QVector>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/avutil.h>
}

static qint64 getActualFileSize(const QString &filePath)
{
    if (filePath.isEmpty())
        return 0;
    QFile f(filePath);
    if (f.open(QIODevice::ReadOnly)) {
        qint64 sz = f.size();
        f.close();
        if (sz > 0)
            return sz;
    }
    QFileInfo fi(filePath);
    fi.refresh();
    return fi.exists() ? fi.size() : 0;
}

static QString resolveFfmpegExecutable()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString bundledBin = QDir(appDir).filePath(QStringLiteral("ffmpeg"));
    if (QFileInfo::exists(bundledBin)) {
        return bundledBin;
    }
    const QString fromPath = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (!fromPath.isEmpty()) {
        return fromPath;
    }
    return QStringLiteral("ffmpeg");
}

static bool remuxPsToMp4InProcess(const QString &inputPath, const QString &outputPath)
{
    AVFormatContext *inFmtCtx = nullptr;
    AVFormatContext *outFmtCtx = nullptr;
    AVPacket *pkt = av_packet_alloc();
    if (!pkt)
        return false;

    const QByteArray inBytes = QDir::toNativeSeparators(inputPath).toUtf8();
    const QByteArray outBytes = QDir::toNativeSeparators(outputPath).toUtf8();

    bool ok = false;
    do {
        if (avformat_open_input(&inFmtCtx, inBytes.constData(), nullptr, nullptr) < 0)
            break;
        inFmtCtx->flags |= AVFMT_FLAG_GENPTS;
        if (avformat_find_stream_info(inFmtCtx, nullptr) < 0)
            break;

        if (avformat_alloc_output_context2(&outFmtCtx, nullptr, "mp4", outBytes.constData()) < 0 || !outFmtCtx)
            break;

        QVector<int> streamMap(static_cast<int>(inFmtCtx->nb_streams), -1);
        int outStreamIdx = 0;

        for (unsigned int i = 0; i < inFmtCtx->nb_streams; ++i) {
            AVStream *inStream = inFmtCtx->streams[i];
            AVCodecParameters *inCodecPar = inStream->codecpar;
            bool copyStream = (inCodecPar->codec_type == AVMEDIA_TYPE_VIDEO) ||
                              (inCodecPar->codec_type == AVMEDIA_TYPE_AUDIO &&
                               (inCodecPar->codec_id == AV_CODEC_ID_AAC ||
                                inCodecPar->codec_id == AV_CODEC_ID_MP3 ||
                                inCodecPar->codec_id == AV_CODEC_ID_MP2));
            if (!copyStream)
                continue;

            AVStream *outStream = avformat_new_stream(outFmtCtx, nullptr);
            if (!outStream)
                break;
            if (avcodec_parameters_copy(outStream->codecpar, inCodecPar) < 0)
                break;
            outStream->codecpar->codec_tag = 0;
            outStream->time_base = inStream->time_base;
            streamMap[static_cast<int>(i)] = outStreamIdx++;
        }

        if (outStreamIdx == 0)
            break;

        if (!(outFmtCtx->oformat->flags & AVFMT_NOFILE)) {
            if (avio_open(&outFmtCtx->pb, outBytes.constData(), AVIO_FLAG_WRITE) < 0)
                break;
        }

        if (avformat_write_header(outFmtCtx, nullptr) < 0)
            break;

        QVector<int64_t> lastDts(outStreamIdx, AV_NOPTS_VALUE);
        int64_t packetCount = 0;

        while (av_read_frame(inFmtCtx, pkt) >= 0) {
            int inIdx = pkt->stream_index;
            if (inIdx < 0 || inIdx >= streamMap.size() || streamMap[inIdx] < 0) {
                av_packet_unref(pkt);
                continue;
            }
            int outIdx = streamMap[inIdx];
            AVStream *inStream = inFmtCtx->streams[inIdx];
            AVStream *outStream = outFmtCtx->streams[outIdx];

            pkt->stream_index = outIdx;
            av_packet_rescale_ts(pkt, inStream->time_base, outStream->time_base);

            if (pkt->dts == AV_NOPTS_VALUE) {
                pkt->dts = (lastDts[outIdx] != AV_NOPTS_VALUE) ? (lastDts[outIdx] + 1) : 0;
            }
            if (lastDts[outIdx] != AV_NOPTS_VALUE && pkt->dts <= lastDts[outIdx]) {
                pkt->dts = lastDts[outIdx] + 1;
            }
            if (pkt->pts == AV_NOPTS_VALUE || pkt->pts < pkt->dts) {
                pkt->pts = pkt->dts;
            }
            lastDts[outIdx] = pkt->dts;
            pkt->pos = -1;

            if (av_interleaved_write_frame(outFmtCtx, pkt) >= 0) {
                packetCount++;
            }
            av_packet_unref(pkt);
        }

        av_write_trailer(outFmtCtx);
        ok = (packetCount > 0);
    } while (false);

    av_packet_free(&pkt);
    if (inFmtCtx) {
        avformat_close_input(&inFmtCtx);
    }
    if (outFmtCtx) {
        if (!(outFmtCtx->oformat->flags & AVFMT_NOFILE) && outFmtCtx->pb) {
            avio_closep(&outFmtCtx->pb);
        }
        avformat_free_context(outFmtCtx);
    }
    if (!ok) {
        QFile::remove(outputPath);
    }
    return ok && (getActualFileSize(outputPath) > 0);
}

HikvisionDownloader::HikvisionDownloader(QObject *parent)
    : QObject(parent)
    , m_isDownloading(false)
    , m_isConverting(false)
    , m_progress(0)
    , m_statusText("")
    , m_lUserID(-1)
    , m_lFileHandle(-1)
{
    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, &HikvisionDownloader::checkProgress);

    m_ffmpegProcess = new QProcess(this);
    m_ffmpegProcess->setWorkingDirectory(QCoreApplication::applicationDirPath());
    connect(m_ffmpegProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, &HikvisionDownloader::onFfmpegFinished);
    connect(m_ffmpegProcess, &QProcess::errorOccurred, this, &HikvisionDownloader::onFfmpegError);
    connect(m_ffmpegProcess, &QProcess::readyReadStandardError, this, &HikvisionDownloader::drainFfmpegError);
}

void HikvisionDownloader::beginFfmpeg(const QString &program, const QStringList &args)
{
    m_ffmpegErrorTail.clear();
    m_ffmpegProcess->start(program, args);
}

void HikvisionDownloader::drainFfmpegError()
{
    if (!m_ffmpegProcess)
        return;
    m_ffmpegErrorTail = appendFfmpegErrorTail(m_ffmpegErrorTail, m_ffmpegProcess->readAllStandardError());
}

void HikvisionDownloader::releaseOwnedLogin()
{
    if (!m_holdsDownloadLogin)
        return;
    m_holdsDownloadLogin = false;
    m_lUserID = -1;
    const QString ip = m_recorderInfo.value(QStringLiteral("ip")).toString();
    if (HikvisionManager::instance())
        HikvisionManager::instance()->releaseDownloadLogin(ip);
}

HikvisionDownloader::~HikvisionDownloader()
{
    // Join the search before touching its login. The queued result lambda cannot run
    // while this thread is inside wait(), so the hold releases that login here.
    QThread* threadToWait = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_searchMutex);
        if (m_searchThread) {
            threadToWait = m_searchThread;
            m_searchThread = nullptr;
        }
        if (m_hold)
            m_hold->abandon = true;
    }
    if (threadToWait)
        threadToWait->requestInterruption();
    if (threadToWait)
        threadToWait->wait();
    if (m_hold && HikvisionManager::instance()) {
        const DownloadHoldEnd end = downloadHoldOnDestroy(m_hold.get());
        if (end == DownloadHoldEnd::DestructorReleases)
            HikvisionManager::instance()->releaseDownloadLogin(m_recorderInfo.value(QStringLiteral("ip")).toString());
    }

    stopDownload();

    if (threadToWait) {
        threadToWait->disconnect();
        delete threadToWait;
    }
}

bool HikvisionDownloader::isDownloading() const
{
    return m_isDownloading;
}

bool HikvisionDownloader::isConverting() const
{
    return m_isConverting;
}

QString HikvisionDownloader::statusText() const
{
    return m_statusText;
}

int HikvisionDownloader::progress() const
{
    return m_progress;
}

int HikvisionDownloader::overallProgress() const
{
    if (m_totalSegmentsCount <= 0) return 0;
    return ((m_currentSegmentIndex * 100) + m_progress) / m_totalSegmentsCount;
}

void HikvisionDownloader::startDownload(const QVariantMap &recorderInfo, int channelId, const QDateTime &start, const QDateTime &end, const QString &saveFilePath)
{
    if (m_isDownloading) {
        emit downloadFinished(false, tr("LNG_00504"));
        return;
    }
    m_joiningFiles = false;
    m_joinedFilePath.clear();
    m_joinListPath.clear();

    m_recorderInfo = recorderInfo;
    m_channelId = channelId;

    m_isDownloading = true;
    m_progress = 0;
    m_statusText = tr("LNG_00503");
    emit isDownloadingChanged();
    emit progressChanged();
    emit overallProgressChanged();
    emit statusTextChanged();

    auto hold = std::make_shared<DownloadHold>();
    m_hold = hold;
    m_holdsDownloadLogin = false;

    QThread *thread = QThread::create([this, recorderInfo, channelId, start, end, saveFilePath, hold]() {
        QString ip = recorderInfo["ip"].toString();
        int port = recorderInfo.contains("sdkPort") ? recorderInfo["sdkPort"].toInt() : recorderInfo["port"].toInt();
        if (port <= 0) port = 8000;
        QString username = recorderInfo["username"].toString();
        QString password = recorderInfo["password"].toString();

        NET_DVR_DEVICEINFO_V40 deviceInfo;
        std::memset(&deviceInfo, 0, sizeof(NET_DVR_DEVICEINFO_V40));
        bool holdsRef = false;
        HikvisionManager *manager = HikvisionManager::instance();
        const LONG lUserID = manager
            ? manager->acquireDownloadLogin(ip, port, username, password, deviceInfo, &holdsRef)
            : -1;
        if (lUserID < 0) {
            if (holdsRef && manager)
                manager->releaseDownloadLogin(ip);
            const int err = holdsRef ? NET_DVR_GetLastError() : 0;
            QMetaObject::invokeMethod(this, [this, err]() {
                m_isDownloading = false;
                emit isDownloadingChanged();
                emit downloadFinished(false, tr("LNG_00502").arg(err));
            });
            return;
        }
        {
            std::lock_guard<std::mutex> lock(m_searchMutex);
            hold->userId = lUserID;
        }

        int realSdkChannel = channelId;
        if (deviceInfo.struDeviceV30.byChanNum == 0 && deviceInfo.struDeviceV30.byIPChanNum > 0) {
            realSdkChannel = channelId + deviceInfo.struDeviceV30.byStartDChan - 1;
        } else if (deviceInfo.struDeviceV30.byChanNum > 0 && channelId > deviceInfo.struDeviceV30.byChanNum) {
            realSdkChannel = deviceInfo.struDeviceV30.byStartDChan + (channelId - deviceInfo.struDeviceV30.byChanNum) - 1;
        } else if (deviceInfo.struDeviceV30.byChanNum > 0 && channelId <= deviceInfo.struDeviceV30.byChanNum) {
            realSdkChannel = channelId + deviceInfo.struDeviceV30.byStartChan - 1;
        }

        // Find all physical recording files in this time range
        NET_DVR_FILECOND_V40 findCond;
        std::memset(&findCond, 0, sizeof(NET_DVR_FILECOND_V40));
        findCond.lChannel = static_cast<LONG>(realSdkChannel);
        findCond.dwFileType = 0xFF; // All types
        findCond.dwIsLocked = 0xFF; // All locks
        findCond.dwUseCardNo = 0;
        
        findCond.struStartTime.dwYear = start.date().year();
        findCond.struStartTime.dwMonth = start.date().month();
        findCond.struStartTime.dwDay = start.date().day();
        findCond.struStartTime.dwHour = start.time().hour();
        findCond.struStartTime.dwMinute = start.time().minute();
        findCond.struStartTime.dwSecond = start.time().second();

        findCond.struStopTime.dwYear = end.date().year();
        findCond.struStopTime.dwMonth = end.date().month();
        findCond.struStopTime.dwDay = end.date().day();
        findCond.struStopTime.dwHour = end.time().hour();
        findCond.struStopTime.dwMinute = end.time().minute();
        findCond.struStopTime.dwSecond = end.time().second();

        QList<DownloadSegment> foundSegments;
        LONG lFindHandle = -1;
        if (manager)
            manager->withSdkLock([&]() { lFindHandle = NET_DVR_FindFile_V40(lUserID, &findCond); });
        if (lFindHandle >= 0) {
            NET_DVR_FINDDATA_V50 findData;
            while (true) {
                if (QThread::currentThread()->isInterruptionRequested()) {
                    break;
                }
                int state = 0;
                if (manager)
                    manager->withSdkLock([&]() { state = NET_DVR_FindNextFile_V50(lFindHandle, &findData); });
                if (state == 1000) { // NET_DVR_FILE_SUCCESS
                    QDateTime fileStart(QDate(findData.struStartTime.wYear, findData.struStartTime.byMonth, findData.struStartTime.byDay),
                                        QTime(findData.struStartTime.byHour, findData.struStartTime.byMinute, findData.struStartTime.bySecond));
                    QDateTime fileEnd(QDate(findData.struStopTime.wYear, findData.struStopTime.byMonth, findData.struStopTime.byDay),
                                      QTime(findData.struStopTime.byHour, findData.struStopTime.byMinute, findData.struStopTime.bySecond));
                    
                    QDateTime intersectStart = fileStart > start ? fileStart : start;
                    QDateTime intersectEnd = fileEnd < end ? fileEnd : end;
                    
                    if (intersectStart < intersectEnd) {
                        DownloadSegment seg;
                        seg.startTime = intersectStart;
                        seg.endTime = intersectEnd;
                        foundSegments.append(seg);
                    }
                } else if (state == 1002) { // NET_DVR_ISFINDING
                    QThread::msleep(10);
                } else {
                    break;
                }
            }
            if (manager)
                manager->withSdkLock([&]() { NET_DVR_FindClose_V30(lFindHandle); });
        }

        bool searchReleases = false;
        {
            std::lock_guard<std::mutex> lock(m_searchMutex);
            const bool stopRequested = QThread::currentThread()->isInterruptionRequested();
            const DownloadHoldEnd end = downloadHoldOnSearchExit(hold.get(), stopRequested);
            searchReleases = end == DownloadHoldEnd::SearchReleases;
        }
        if (searchReleases) {
            if (manager)
                manager->releaseDownloadLogin(ip);
            return;
        }

        // Post result back to main thread. If Stop wins before this runs, the lambda releases.
        QMetaObject::invokeMethod(this, [this, lUserID, realSdkChannel, foundSegments, saveFilePath, hold, ip]() {
            DownloadHoldEnd end = DownloadHoldEnd::GuiOwns;
            {
                std::lock_guard<std::mutex> lock(m_searchMutex);
                end = downloadHoldOnLambda(hold.get());
            }
            if (end == DownloadHoldEnd::LambdaReleases) {
                if (HikvisionManager::instance())
                    HikvisionManager::instance()->releaseDownloadLogin(ip);
                return;
            }
            if (!m_isDownloading) {
                bool releaseNow = false;
                {
                    std::lock_guard<std::mutex> lock(m_searchMutex);
                    releaseNow = hold && !hold->released;
                    if (releaseNow)
                        hold->released = true;
                }
                if (releaseNow && HikvisionManager::instance())
                    HikvisionManager::instance()->releaseDownloadLogin(ip);
                return;
            }
            m_lUserID = lUserID;
            m_holdsDownloadLogin = true;
            m_realSdkChannel = realSdkChannel;
            m_segments = foundSegments;

            if (m_segments.isEmpty()) {
                releaseOwnedLogin();
                m_lUserID = -1;
                m_isDownloading = false;
                emit isDownloadingChanged();
                emit downloadFinished(false, tr("LNG_00501"));
                return;
            }

            // Sort segments chronologically
            std::sort(m_segments.begin(), m_segments.end(), [](const DownloadSegment &a, const DownloadSegment &b) {
                return a.startTime < b.startTime;
            });

            // Generate filenames for segments
            QString baseFinal = saveFilePath;
            QString baseTemp = saveFilePath;
            m_joinedFilePath = baseFinal;
            if (baseTemp.endsWith(".mp4", Qt::CaseInsensitive)) {
                baseTemp.replace(baseTemp.length() - 4, 4, ".pspart");
            }

            int totalParts = m_segments.size();
            int padWidth = 1;
            if (totalParts > 99) {
                padWidth = 3;
            } else if (totalParts > 9) {
                padWidth = 2;
            }

            for (int i = 0; i < totalParts; ++i) {
                QString segFinal = baseFinal;
                QString segTemp = baseTemp;
                if (totalParts > 1) {
                    int partNum = i + 1;
                    QString suffix = QString("_%1").arg(partNum, padWidth, 10, QChar('0'));
                    if (segFinal.endsWith(".mp4", Qt::CaseInsensitive)) {
                        segFinal.insert(segFinal.length() - 4, suffix);
                    } else {
                        segFinal += suffix;
                    }
                    if (segTemp.endsWith(".pspart", Qt::CaseInsensitive)) {
                        segTemp.insert(segTemp.length() - 7, suffix);
                    } else {
                        segTemp += suffix;
                    }
                }
                m_segments[i].finalPath = segFinal;
                m_segments[i].tempPath = segTemp;
            }

            m_currentSegmentIndex = 0;
            m_totalSegmentsCount = m_segments.size();
            m_convertedSegmentsCount = 0;

            startNextSegment();
        });
    });

    {
        std::lock_guard<std::mutex> lock(m_searchMutex);
        m_searchThread = thread;
    }

    connect(thread, &QThread::finished, this, [this, thread]() {
        std::lock_guard<std::mutex> lock(m_searchMutex);
        if (m_searchThread == thread) {
            m_searchThread = nullptr;
        }
    });
    connect(thread, &QThread::finished, thread, &QThread::deleteLater);
    thread->start();
}

void HikvisionDownloader::finishDownload(const QString &summary)
{
    m_isDownloading = false;
    emit isDownloadingChanged();
    m_isConverting = false;
    emit isConvertingChanged();
    releaseOwnedLogin();
    m_lUserID = -1;
    m_statusText = summary;
    emit statusTextChanged();
    emit downloadFinished(true, summary);
}

void HikvisionDownloader::startJoin()
{
    QStringList paths;
    for (const DownloadSegment &seg : m_segments) {
        if (getActualFileSize(seg.finalPath) <= 0) {
            finishDownload(tr("Could not join the parts, so the separate files were kept."));
            return;
        }
        paths << QFileInfo(seg.finalPath).absoluteFilePath();
    }

    m_joinListPath = m_joinedFilePath + QStringLiteral(".parts.txt");
    QFile list(m_joinListPath);
    if (!list.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        finishDownload(tr("Could not join the parts, so the separate files were kept."));
        return;
    }
    list.write(downloadConcatList(paths).toUtf8());
    list.close();

    m_joiningFiles = true;
    m_isConverting = true;
    emit isConvertingChanged();
    m_statusText = tr("Joining %1 parts...").arg(paths.size());
    emit statusTextChanged();

    const QString ffmpegBin = resolveFfmpegExecutable();
    QStringList args;
    args << QStringLiteral("-y")
         << QStringLiteral("-f") << QStringLiteral("concat")
         << QStringLiteral("-safe") << QStringLiteral("0")
         << QStringLiteral("-i") << QDir::toNativeSeparators(m_joinListPath)
         << QStringLiteral("-c") << QStringLiteral("copy")
         << QDir::toNativeSeparators(m_joinedFilePath);
    beginFfmpeg(ffmpegBin, args);
}

void HikvisionDownloader::finishJoin(bool copied)
{
    if (!m_joiningFiles)
        return;
    m_joiningFiles = false;
    m_isConverting = false;
    emit isConvertingChanged();
    QFile::remove(m_joinListPath);
    m_joinListPath.clear();

    if (!copied) {
        QFile::remove(m_joinedFilePath);
        finishDownload(tr("Could not join the parts, so the separate files were kept."));
        return;
    }

    for (const DownloadSegment &seg : m_segments)
        QFile::remove(seg.finalPath);
    finishDownload(tr("Joined %1 parts into one file.").arg(m_segments.size()));
}

void HikvisionDownloader::startNextSegment()
{
    if (m_currentSegmentIndex >= m_segments.size()) {
        if (downloadPartsShouldJoin(m_segments.size())) {
            startJoin();
            return;
        }
        finishDownload(tr("LNG_00500").arg(m_convertedSegmentsCount).arg(m_totalSegmentsCount));
        return;
    }

    const DownloadSegment &seg = m_segments.at(m_currentSegmentIndex);
    m_tempFilePath = seg.tempPath;
    m_finalFilePath = seg.finalPath;

    NET_DVR_PLAYCOND downloadCond;
    std::memset(&downloadCond, 0, sizeof(NET_DVR_PLAYCOND));
    downloadCond.dwChannel = static_cast<DWORD>(m_realSdkChannel);
    downloadCond.struStartTime.dwYear = seg.startTime.date().year();
    downloadCond.struStartTime.dwMonth = seg.startTime.date().month();
    downloadCond.struStartTime.dwDay = seg.startTime.date().day();
    downloadCond.struStartTime.dwHour = seg.startTime.time().hour();
    downloadCond.struStartTime.dwMinute = seg.startTime.time().minute();
    downloadCond.struStartTime.dwSecond = seg.startTime.time().second();

    downloadCond.struStopTime.dwYear = seg.endTime.date().year();
    downloadCond.struStopTime.dwMonth = seg.endTime.date().month();
    downloadCond.struStopTime.dwDay = seg.endTime.date().day();
    downloadCond.struStopTime.dwHour = seg.endTime.time().hour();
    downloadCond.struStopTime.dwMinute = seg.endTime.time().minute();
    downloadCond.struStopTime.dwSecond = seg.endTime.time().second();

    downloadCond.byStreamType = 0; // Main stream
    downloadCond.byCourseFile = 0;
    downloadCond.byDownload = 1;

    QFileInfo fileInfo(m_tempFilePath);
    QDir dir;
    if (!dir.mkpath(fileInfo.absolutePath())) {
        releaseOwnedLogin();
        m_lUserID = -1;
        m_isDownloading = false;
        emit isDownloadingChanged();
        emit downloadFinished(false, tr("LNG_00499").arg(fileInfo.absolutePath()));
        return;
    }
    
    QFileInfo dirInfo(fileInfo.absolutePath());
    if (!dirInfo.isWritable()) {
        releaseOwnedLogin();
        m_lUserID = -1;
        m_isDownloading = false;
        emit isDownloadingChanged();
        emit downloadFinished(false, tr("LNG_00498").arg(fileInfo.absolutePath()));
        return;
    }

    if (fileInfo.exists()) {
        QFile::remove(m_tempFilePath);
    }
    QByteArray pathBytes = QDir::toNativeSeparators(m_tempFilePath).toLocal8Bit();

    if (HikvisionManager::instance()) {
        const LONG userId = m_lUserID;
        HikvisionManager::instance()->withSdkLock([&]() {
            m_lFileHandle = NET_DVR_GetFileByTime_V40(userId, pathBytes.data(), &downloadCond);
        });
    }
    if (m_lFileHandle < 0) {
        NET_DVR_TIME startTimeOld;
        std::memset(&startTimeOld, 0, sizeof(NET_DVR_TIME));
        startTimeOld.dwYear = seg.startTime.date().year();
        startTimeOld.dwMonth = seg.startTime.date().month();
        startTimeOld.dwDay = seg.startTime.date().day();
        startTimeOld.dwHour = seg.startTime.time().hour();
        startTimeOld.dwMinute = seg.startTime.time().minute();
        startTimeOld.dwSecond = seg.startTime.time().second();
        
        NET_DVR_TIME stopTimeOld;
        std::memset(&stopTimeOld, 0, sizeof(NET_DVR_TIME));
        stopTimeOld.dwYear = seg.endTime.date().year();
        stopTimeOld.dwMonth = seg.endTime.date().month();
        stopTimeOld.dwDay = seg.endTime.date().day();
        stopTimeOld.dwHour = seg.endTime.time().hour();
        stopTimeOld.dwMinute = seg.endTime.time().minute();
        stopTimeOld.dwSecond = seg.endTime.time().second();
        
        if (HikvisionManager::instance()) {
            const LONG userId = m_lUserID;
            const int sdkChannel = m_realSdkChannel;
            HikvisionManager::instance()->withSdkLock([&]() {
                m_lFileHandle = NET_DVR_GetFileByTime(userId, sdkChannel, &startTimeOld, &stopTimeOld, pathBytes.data());
            });
        }
    }

    if (m_lFileHandle < 0) {
        int err = NET_DVR_GetLastError();
        releaseOwnedLogin();
        m_lUserID = -1;
        m_isDownloading = false;
        emit isDownloadingChanged();
        emit downloadFinished(false, tr("LNG_00497").arg(m_currentSegmentIndex + 1).arg(err));
        return;
    }

    if (!NET_DVR_PlayBackControl_V40(m_lFileHandle, NET_DVR_PLAYSTART, nullptr, 0, nullptr, nullptr)) {
        NET_DVR_StopGetFile(m_lFileHandle);
        releaseOwnedLogin();
        m_lFileHandle = -1;
        m_lUserID = -1;
        m_isDownloading = false;
        emit isDownloadingChanged();
        emit downloadFinished(false, tr("LNG_00496").arg(m_currentSegmentIndex + 1).arg(NET_DVR_GetLastError()));
        return;
    }

    m_progress = 0;
    m_lastFileSize = 0;
    m_stalledTicks = 0;
    m_ffmpegFallbackAttempted = false;
    emit progressChanged();
    emit overallProgressChanged();

    m_statusText = tr("LNG_00495").arg(m_currentSegmentIndex + 1).arg(m_totalSegmentsCount);
    emit statusTextChanged();

    m_timer->start();
}

void HikvisionDownloader::stopDownload()
{
    if (!m_isDownloading) return;

    m_stopping = true;
    m_timer->stop();
    m_segments.clear();

    // Interrupt search thread if running. A login the GUI does not own yet is released here
    // when the search has already handed it off.
    bool releaseHandoff = false;
    {
        std::lock_guard<std::mutex> lock(m_searchMutex);
        if (m_searchThread)
            m_searchThread->requestInterruption();
        if (m_hold) {
            const DownloadHoldEnd end = downloadHoldOnStop(m_hold.get(), m_holdsDownloadLogin);
            releaseHandoff = end == DownloadHoldEnd::SearchReleases;
        }
    }
    if (releaseHandoff) {
        if (HikvisionManager::instance())
            HikvisionManager::instance()->releaseDownloadLogin(m_recorderInfo.value(QStringLiteral("ip")).toString());
    }

    if (m_ffmpegProcess->state() != QProcess::NotRunning) {
        m_ffmpegProcess->kill();
        m_ffmpegProcess->waitForFinished(1000);
        if (m_joiningFiles) {
            QFile::remove(m_joinedFilePath);
            QFile::remove(m_joinListPath);
        } else {
            QFile::remove(m_tempFilePath);
            QFile::remove(m_finalFilePath);
        }
    }

    if (m_lFileHandle >= 0) {
        NET_DVR_StopGetFile(m_lFileHandle);
        m_lFileHandle = -1;
    }

    // Clean up temporary download file if exists
    if (!m_tempFilePath.isEmpty()) {
        QFile::remove(m_tempFilePath);
    }

    if (m_lUserID >= 0) {
        releaseOwnedLogin();
        m_lUserID = -1;
    }

    m_stopping = false;
    m_isDownloading = false;
    m_isConverting = false;
    emit isConvertingChanged();
    m_progress = 0;
    m_statusText = tr("LNG_00025");
    emit isDownloadingChanged();
    emit progressChanged();
    emit overallProgressChanged();
    emit statusTextChanged();
    emit downloadFinished(false, tr("LNG_00494"));
}

void HikvisionDownloader::checkProgress()
{
    if (m_lFileHandle < 0) return;

    qint64 currentSize = getActualFileSize(m_tempFilePath);
    qint64 diff = currentSize - m_lastFileSize;
    if (diff > 0) {
        g_networkBytesAccumulator.fetch_add(diff, std::memory_order_relaxed);
        m_lastFileSize = currentSize;
        m_stalledTicks = 0;
    } else if (currentSize > 0) {
        m_stalledTicks++;
    }

    int pos = NET_DVR_GetDownloadPos(m_lFileHandle);
    const bool stalledButComplete = downloadClipFinished(pos, currentSize, m_stalledTicks) && pos != 100;

    if (pos == 100 || pos == 200 || pos < 0 || stalledButComplete) {
        m_timer->stop();
        NET_DVR_StopGetFile(m_lFileHandle);
        m_lFileHandle = -1;

        // Allow HCNetSDK worker thread to flush and close the file handle on Windows
        QThread::msleep(50);

        qint64 finalSize = getActualFileSize(m_tempFilePath);
        qint64 finalDiff = finalSize - m_lastFileSize;
        if (finalDiff > 0) {
            g_networkBytesAccumulator.fetch_add(finalDiff, std::memory_order_relaxed);
            m_lastFileSize = finalSize;
        }

        // Position 200 and a negative position are recorder errors. A few kilobytes
        // and a quiet moment are not a finished clip.
        const bool isSuccess = downloadClipFinished(pos, finalSize, stalledButComplete ? m_stalledTicks : 0);

        if (isSuccess) {
            m_progress = 100;
            emit progressChanged();
            emit overallProgressChanged();

            startConversion();
        } else {
            if (m_lUserID >= 0) {
                releaseOwnedLogin();
                m_lUserID = -1;
            }
            if (!m_tempFilePath.isEmpty()) {
                QFile::remove(m_tempFilePath);
            }
            m_isDownloading = false;
            m_isConverting = false;
            emit isConvertingChanged();
            m_progress = 0;
            emit isDownloadingChanged();
            emit progressChanged();
            emit overallProgressChanged();
            emit downloadFinished(false, tr("LNG_00492").arg(m_currentSegmentIndex + 1));
        }
    } else {
        if (m_progress != pos) {
            m_progress = pos;
            emit progressChanged();
            emit overallProgressChanged();
        }
    }
}

void HikvisionDownloader::startConversion()
{
    if (!m_finalFilePath.endsWith(QStringLiteral(".mp4"), Qt::CaseInsensitive)) {
        finishSegmentConversionSuccess(false);
        return;
    }

    m_isConverting = true;
    m_ffmpegFallbackAttempted = false;
    emit isConvertingChanged();
    m_statusText = tr("LNG_00493").arg(m_currentSegmentIndex + 1).arg(m_totalSegmentsCount);
    emit statusTextChanged();

    const QString ffmpegBin = resolveFfmpegExecutable();
    QStringList args;
    args << QStringLiteral("-y")
         << QStringLiteral("-fflags") << QStringLiteral("+genpts")
         << QStringLiteral("-i") << QDir::toNativeSeparators(m_tempFilePath)
         << QStringLiteral("-c:v") << QStringLiteral("copy")
         << QStringLiteral("-c:a") << QStringLiteral("aac")
         << QDir::toNativeSeparators(m_finalFilePath);
    beginFfmpeg(ffmpegBin, args);
}

void HikvisionDownloader::finishSegmentConversionSuccess(bool removeTempFile)
{
    m_isConverting = false;
    emit isConvertingChanged();

    if (removeTempFile && !m_tempFilePath.isEmpty()) {
        QFile::remove(m_tempFilePath);
    }
    m_convertedSegmentsCount++;
    m_currentSegmentIndex++;
    m_statusText = tr("LNG_00491").arg(m_convertedSegmentsCount).arg(m_totalSegmentsCount);
    emit statusTextChanged();

    startNextSegment();
}

void HikvisionDownloader::handleConversionFailure(const QString &reason)
{
    m_isConverting = false;
    emit isConvertingChanged();
    m_isDownloading = false;
    emit isDownloadingChanged();
    if (m_lUserID >= 0) {
        releaseOwnedLogin();
        m_lUserID = -1;
    }
    emit downloadFinished(false, tr("LNG_00489").arg(m_currentSegmentIndex + 1).arg(reason.left(100)));
}

void HikvisionDownloader::onFfmpegError(QProcess::ProcessError error)
{
    if (m_stopping || !m_isConverting) {
        return;
    }
    if (m_joiningFiles) {
        if (error == QProcess::FailedToStart)
            finishJoin(false);
        return;
    }
    if (error == QProcess::FailedToStart) {
        if (remuxPsToMp4InProcess(m_tempFilePath, m_finalFilePath)) {
            finishSegmentConversionSuccess(true);
        } else {
            handleConversionFailure(tr("LNG_00490"));
        }
    }
}

void HikvisionDownloader::onFfmpegFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    drainFfmpegError();
    if (m_stopping || !m_isConverting) {
        return;
    }
    if (m_joiningFiles) {
        const bool copied = exitStatus == QProcess::NormalExit && exitCode == 0
            && getActualFileSize(m_joinedFilePath) > 0;
        finishJoin(copied);
        return;
    }

    if (exitStatus == QProcess::NormalExit && exitCode == 0 && getActualFileSize(m_finalFilePath) > 0) {
        finishSegmentConversionSuccess(true);
        return;
    }

    // Retry once without audio (-c:v copy -an) if the audio track in the PS container failed to decode
    if (!m_ffmpegFallbackAttempted) {
        m_ffmpegFallbackAttempted = true;
        const QString ffmpegBin = resolveFfmpegExecutable();
        QStringList args;
        args << QStringLiteral("-y")
             << QStringLiteral("-fflags") << QStringLiteral("+genpts")
             << QStringLiteral("-i") << QDir::toNativeSeparators(m_tempFilePath)
             << QStringLiteral("-c:v") << QStringLiteral("copy")
             << QStringLiteral("-an")
             << QDir::toNativeSeparators(m_finalFilePath);
        beginFfmpeg(ffmpegBin, args);
        return;
    }

    // Fall back to in-process libavformat remuxing
    if (remuxPsToMp4InProcess(m_tempFilePath, m_finalFilePath)) {
        finishSegmentConversionSuccess(true);
        return;
    }

    QString shortError = ffmpegErrorSummary(m_ffmpegErrorTail);
    if (shortError.isEmpty())
        shortError = tr("LNG_00490");
    handleConversionFailure(shortError);
}
