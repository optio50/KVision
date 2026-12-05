#ifndef YOUTUBERESOLVE_H
#define YOUTUBERESOLVE_H

#include "youtube.h"

#include <QObject>
#include <QString>
#include <QVariantList>

class QProcess;
class QTimer;

// Asks yt-dlp for one direct media address, or for one page of a channel's videos.
// The YouTube page is never given to the player. Signed media addresses are not logged.
class YouTubeResolve : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool installed READ installed NOTIFY installedChanged)
    Q_PROPERTY(int videoPageSize READ videoPageSize CONSTANT)
public:
    explicit YouTubeResolve(QObject *parent = nullptr);
    ~YouTubeResolve() override;

    bool installed() const;
    int videoPageSize() const { return youtubeVideoPageSize; }

    Q_INVOKABLE void resolve(const QString &pageUrl, int maxHeight = 480);
    Q_INVOKABLE void list(const QString &pageUrl, int pageStart);
    Q_INVOKABLE void refreshInstalled();

signals:
    void installedChanged();
    void resolved(const QString &pageUrl, const QString &mediaUrl, const QString &audioUrl, int pictureHeight);
    void failed(const QString &pageUrl, const QString &message);
    void listed(const QString &pageUrl, int pageStart, const QVariantList &videos, bool more);
    void listFailed(const QString &pageUrl, int pageStart, const QString &message);

private:
    void finish(int exitCode);

    enum class Mode { Resolve, List };

    QProcess *m_process = nullptr;
    QTimer *m_timer = nullptr;
    QString m_page;
    QByteArray m_stdout;
    QByteArray m_stderr;
    bool m_installed = false;
    int m_generation = 0;
    int m_listStart = 1;
    int m_wantedHeight = 480;
    Mode m_mode = Mode::Resolve;
};

#endif
