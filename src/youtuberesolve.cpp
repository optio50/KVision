#include "youtuberesolve.h"

#include "youtube.h"

#include <QProcess>
#include <QStandardPaths>
#include <QTimer>
#include <QVariantMap>

YouTubeResolve::YouTubeResolve(QObject *parent)
    : QObject(parent)
    , m_process(new QProcess(this))
    , m_timer(new QTimer(this))
{
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, [this]() {
        if (m_process->state() == QProcess::NotRunning)
            return;
        m_process->kill();
        m_stderr = "yt-dlp took too long.";
    });
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this](int exitCode, QProcess::ExitStatus) { finish(exitCode); });
    connect(m_process, &QProcess::readyReadStandardOutput, this, [this]() {
        m_stdout += m_process->readAllStandardOutput();
    });
    connect(m_process, &QProcess::readyReadStandardError, this, [this]() {
        m_stderr += m_process->readAllStandardError();
    });
    refreshInstalled();
}

YouTubeResolve::~YouTubeResolve()
{
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(1000);
    }
}

bool YouTubeResolve::installed() const
{
    return m_installed;
}

void YouTubeResolve::refreshInstalled()
{
    const bool found = !QStandardPaths::findExecutable(QStringLiteral("yt-dlp")).isEmpty();
    if (found == m_installed)
        return;
    m_installed = found;
    emit installedChanged();
}

void YouTubeResolve::resolve(const QString &pageUrl, int maxHeight)
{
    refreshInstalled();
    const QString page = youtubeNormalize(pageUrl);
    if (page.isEmpty()) {
        emit failed(pageUrl, QStringLiteral("That is not a YouTube video, live link, or videos tab."));
        return;
    }
    if (youtubeIsVideoSection(page)) {
        emit failed(pageUrl, QStringLiteral("Pick a video from that channel."));
        return;
    }
    const QString bin = QStandardPaths::findExecutable(QStringLiteral("yt-dlp"));
    if (bin.isEmpty()) {
        emit failed(pageUrl, QStringLiteral("yt-dlp is not installed."));
        return;
    }
    if (m_process->state() != QProcess::NotRunning) {
        // A finish from the process we just killed must not count as this request.
        m_process->setProperty("generation", -1);
        m_process->kill();
        m_process->waitForFinished(1000);
    }
    if (m_process->state() != QProcess::NotRunning) {
        emit failed(pageUrl, QStringLiteral("yt-dlp is still running."));
        return;
    }
    m_mode = Mode::Resolve;
    m_page = pageUrl;
    m_stdout.clear();
    m_stderr.clear();
    ++m_generation;
    m_timer->start(20000);
    m_process->setProperty("generation", m_generation);
    // The format list is the same one mpv reads. A row such as 398 is picture only
    // and 249 is sound only. The choice is made here. --ignore-config is first so a
    // personal yt-dlp config cannot replace it or write a download.
    m_wantedHeight = maxHeight;
    m_process->start(bin, {
        QStringLiteral("--ignore-config"),
        QStringLiteral("--no-playlist"),
        QStringLiteral("--no-warnings"),
        QStringLiteral("-J"),
        page
    });
}

void YouTubeResolve::list(const QString &pageUrl, int pageStart)
{
    refreshInstalled();
    const QString page = youtubeNormalize(pageUrl);
    if (!youtubeIsVideoSection(page)) {
        emit listFailed(pageUrl, pageStart, QStringLiteral("That is not a channel's videos tab."));
        return;
    }
    if (pageStart < 1)
        pageStart = 1;
    const QString bin = QStandardPaths::findExecutable(QStringLiteral("yt-dlp"));
    if (bin.isEmpty()) {
        emit listFailed(page, pageStart, QStringLiteral("yt-dlp is not installed."));
        return;
    }
    if (m_process->state() != QProcess::NotRunning) {
        m_process->setProperty("generation", -1);
        m_process->kill();
        m_process->waitForFinished(1000);
    }
    if (m_process->state() != QProcess::NotRunning) {
        emit listFailed(page, pageStart, QStringLiteral("yt-dlp is still running."));
        return;
    }
    m_mode = Mode::List;
    m_page = page;
    m_listStart = pageStart;
    m_stdout.clear();
    m_stderr.clear();
    ++m_generation;
    m_timer->start(30000);
    m_process->setProperty("generation", m_generation);
    const int pageEnd = pageStart + youtubeVideoPageSize - 1;
    m_process->start(bin, {
        QStringLiteral("--ignore-config"),
        QStringLiteral("--flat-playlist"),
        QStringLiteral("--no-warnings"),
        QStringLiteral("--no-progress"),
        QStringLiteral("--playlist-start"), QString::number(pageStart),
        QStringLiteral("--playlist-end"), QString::number(pageEnd),
        QStringLiteral("--print"), QStringLiteral("%(id)s\t%(title)s"),
        page
    });
}

void YouTubeResolve::finish(int exitCode)
{
    if (m_process->property("generation").toInt() != m_generation)
        return;
    m_timer->stop();
    if (m_mode == Mode::List) {
        const QString page = m_page;
        const int start = m_listStart;
        const QVector<YouTubeListedVideo> parsed = youtubeParseVideoList(QString::fromUtf8(m_stdout));
        if (parsed.isEmpty() && exitCode != 0) {
            QString message = youtubeErrorLine(QString::fromUtf8(m_stderr));
            if (message == QLatin1String("yt-dlp could not find a picture."))
                message = QStringLiteral("That channel's videos did not load.");
            emit listFailed(page, start, message);
            return;
        }
        QVariantList videos;
        for (const YouTubeListedVideo &video : parsed) {
            QVariantMap map;
            map.insert(QStringLiteral("title"), video.title);
            map.insert(QStringLiteral("url"), video.watchUrl);
            videos.append(map);
        }
        emit listed(page, start, videos, youtubeVideoPageContinues(parsed.size()));
        return;
    }
    const QString page = m_page;
    const YouTubePicture picture = youtubePickPicture(youtubeFormatsFromJson(m_stdout), m_wantedHeight);
    if (exitCode == 0 && !picture.videoUrl.isEmpty()) {
        emit resolved(page, picture.videoUrl, picture.audioUrl, picture.height);
        return;
    }
    QString message = youtubeErrorLine(QString::fromUtf8(m_stderr));
    if (m_stderr.isEmpty() && picture.videoUrl.isEmpty())
        message = QStringLiteral("yt-dlp could not find a picture.");
    emit failed(page, message);
}
