#ifndef PUBLICLISTCATALOG_H
#define PUBLICLISTCATALOG_H

#include "publiclists.h"

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QVariantMap>
#include <QVector>

// Reads a public camera list for the Public lists settings. The cameras are not
// added to Recorders. fetch() reads an http(s) address or a local file.
class PublicListCatalog : public QObject
{
    Q_OBJECT

public:
    explicit PublicListCatalog(QObject *parent = nullptr);

    Q_INVOKABLE QString marylandUrl() const;
    Q_INVOKABLE QString californiaUrl() const;
    Q_INVOKABLE QString texasUrl() const;
    Q_INVOKABLE bool needsTexasTicket(const QString &url) const;
    Q_INVOKABLE QString withTexasTicket(const QString &url, const QString &token) const;
    // Empty unless a ticket with time left has already been read.
    Q_INVOKABLE QString currentTexasTicket() const;
    // Reads a fresh ticket. texasTicketReady follows, including when one is already in hand.
    Q_INVOKABLE void refreshTexasTicket();
    Q_INVOKABLE QVariantMap read(const QString &json, bool skipDown, const QString &region) const;
    Q_INVOKABLE int pageSize() const;
    Q_INVOKABLE int pageCount(int cameraCount) const;
    Q_INVOKABLE int clampPage(int page, int pageCount) const;
    // Names for one page of cameras. Each entry is a map with a label. Blank labels are left out.
    Q_INVOKABLE QString pageNames(const QVariantList &cameras) const;
    // rebuild reads the website again. Otherwise a list that has already been read is used.
    Q_INVOKABLE void fetch(const QString &address, bool rebuild = false);

signals:
    void listReady(const QString &body, const QString &error);
    void listProgress(int done, int total);
    void texasTicketReady(const QString &token, const QString &error);

private:
    struct CaliforniaJob {
        QString url;
        QString label;
        QString region;
    };

    void cancelReplies();
    void rememberReply(QNetworkReply *reply);
    QString listCacheDir() const;
    QString californiaCachePath() const;
    QString cachePathFor(const QString &address) const;
    // A list that has already been read. Empty when this address has no saved copy.
    QByteArray readCachedList(const QString &address) const;
    void storeListCache(const QString &address, const QByteArray &body);
    void beginCaliforniaCrawl(const QVector<PublicListLink> &links, int token);
    void startCaliforniaRequests(int token);
    void finishCaliforniaCrawl(int token);
    void beginTexasTicket();
    void requestTexasRow(int generation, const QString &table, int start);
    void finishTexasTicket(const QString &token, const QString &error);
    void noteTexasTicket(const QString &token);

    QNetworkAccessManager m_net;
    QString m_texasToken;
    qint64 m_texasStartedMs = 0;
    int m_texasGen = 0;
    bool m_texasBusy = false;
    int m_token = 0;
    QVector<CaliforniaJob> m_jobs;
    QVector<PublicCamera> m_scraped;
    int m_jobNext = 0;
    int m_jobDone = 0;
    int m_jobFlight = 0;
    QVector<QPointer<QNetworkReply>> m_replies;
};

#endif // PUBLICLISTCATALOG_H
