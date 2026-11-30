#include "publiclistcatalog.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVariantList>

namespace {
const int kMaxListBytes = 8 * 1024 * 1024;
const int kMaxPageBytes = 256 * 1024;
const int kCrawlAtOnce = 4;
const int kMaxCameraPages = 4000;

QNetworkRequest publicListRequest(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KVision"));
    request.setRawHeader("Accept", "application/json, text/html, text/plain, */*");
    return request;
}
}

PublicListCatalog::PublicListCatalog(QObject *parent)
    : QObject(parent)
{
}

QString PublicListCatalog::marylandUrl() const
{
    return marylandPublicListUrl();
}

QString PublicListCatalog::californiaUrl() const
{
    return californiaPublicListUrl();
}

QString PublicListCatalog::texasUrl() const
{
    return texasPublicListUrl();
}

bool PublicListCatalog::needsTexasTicket(const QString &url) const
{
    return publicListNeedsTexasTicket(url);
}

QString PublicListCatalog::withTexasTicket(const QString &url, const QString &token) const
{
    return publicListWithTexasTicket(url, token);
}

QString PublicListCatalog::currentTexasTicket() const
{
    if (publicListTexasTicketSecondsLeft(m_texasToken) < 20)
        return QString();
    return m_texasToken;
}

QString PublicListCatalog::pageNames(const QVariantList &cameras) const
{
    QVector<PublicCamera> list;
    list.reserve(cameras.size());
    for (const QVariant &value : cameras) {
        PublicCamera camera;
        camera.label = value.toMap().value(QStringLiteral("label")).toString();
        list.append(camera);
    }
    return publicListPageNameList(list, 1);
}

QVariantMap PublicListCatalog::read(const QString &json, bool skipDown, const QString &region) const
{
    const PublicListResult parsed = parsePublicCameraList(json.toUtf8(), skipDown, region);
    QVariantList cameras;
    for (const PublicCamera &camera : parsed.cameras) {
        QVariantMap one;
        one.insert(QStringLiteral("label"), camera.label);
        one.insert(QStringLiteral("url"), camera.url);
        one.insert(QStringLiteral("region"), camera.region);
        cameras.append(one);
    }
    QVariantMap result;
    result.insert(QStringLiteral("ok"), parsed.ok);
    result.insert(QStringLiteral("error"), parsed.error);
    result.insert(QStringLiteral("cameras"), cameras);
    result.insert(QStringLiteral("regions"), parsed.regions);
    result.insert(QStringLiteral("count"), cameras.size());
    result.insert(QStringLiteral("pages"), publicListPageCount(cameras.size()));
    return result;
}

int PublicListCatalog::pageSize() const
{
    return publicListPageSize();
}

int PublicListCatalog::pageCount(int cameraCount) const
{
    return publicListPageCount(cameraCount);
}

int PublicListCatalog::clampPage(int page, int pageCount) const
{
    return publicListClampPage(page, pageCount);
}

void PublicListCatalog::cancelReplies()
{
    const QVector<QPointer<QNetworkReply>> replies = m_replies;
    m_replies.clear();
    for (const QPointer<QNetworkReply> &reply : replies) {
        if (reply)
            reply->abort();
    }
}

void PublicListCatalog::rememberReply(QNetworkReply *reply)
{
    m_replies.append(reply);
}

QString PublicListCatalog::listCacheDir() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/KVision/public-lists");
    QDir().mkpath(dir);
    return dir;
}

QString PublicListCatalog::californiaCachePath() const
{
    return listCacheDir() + QStringLiteral("/california-highways.json");
}

QString PublicListCatalog::cachePathFor(const QString &address) const
{
    const QString trimmed = address.trimmed();
    if (publicListIsCaliforniaPage(QUrl(trimmed)))
        return californiaCachePath();
    const QByteArray digest = QCryptographicHash::hash(trimmed.toUtf8(), QCryptographicHash::Sha256).toHex();
    return listCacheDir() + QLatin1Char('/') + QString::fromLatin1(digest) + QStringLiteral(".json");
}

QByteArray PublicListCatalog::readCachedList(const QString &address) const
{
    QFile cached(cachePathFor(address));
    if (!cached.open(QIODevice::ReadOnly))
        return QByteArray();
    const QByteArray body = cached.read(kMaxListBytes + 1);
    if (body.isEmpty() || body.size() > kMaxListBytes)
        return QByteArray();
    const PublicListResult parsed = parsePublicCameraList(body, false, QString());
    if (!parsed.ok || parsed.cameras.isEmpty())
        return QByteArray();
    return body;
}

void PublicListCatalog::storeListCache(const QString &address, const QByteArray &body)
{
    const PublicListResult parsed = parsePublicCameraList(body, false, QString());
    if (!parsed.ok || parsed.cameras.isEmpty())
        return;
    QSaveFile file(cachePathFor(address));
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(body);
    file.commit();
}

void PublicListCatalog::beginCaliforniaCrawl(const QVector<PublicListLink> &links, int token)
{
    m_jobs.clear();
    m_jobs.reserve(qMin(links.size(), kMaxCameraPages));
    for (int i = 0; i < links.size() && m_jobs.size() < kMaxCameraPages; ++i) {
        CaliforniaJob job;
        job.url = links.at(i).url;
        job.label = links.at(i).label;
        job.region = links.at(i).region;
        m_jobs.append(job);
    }
    m_scraped = QVector<PublicCamera>(m_jobs.size());
    m_jobNext = 0;
    m_jobDone = 0;
    m_jobFlight = 0;
    if (m_jobs.isEmpty()) {
        emit listReady(QString(), QStringLiteral("That file is not a camera list."));
        return;
    }
    emit listProgress(0, m_jobs.size());
    startCaliforniaRequests(token);
}

void PublicListCatalog::startCaliforniaRequests(int token)
{
    while (m_jobFlight < kCrawlAtOnce && m_jobNext < m_jobs.size()) {
        if (token != m_token)
            return;
        const int index = m_jobNext++;
        const QUrl url(m_jobs.at(index).url);
        QNetworkReply *reply = m_net.get(publicListRequest(url));
        rememberReply(reply);
        ++m_jobFlight;
        QTimer *timer = new QTimer(reply);
        timer->setSingleShot(true);
        connect(timer, &QTimer::timeout, reply, [reply]() { reply->abort(); });
        timer->start(15000);
        connect(reply, &QNetworkReply::finished, this, [this, reply, token, index]() {
            reply->deleteLater();
            m_replies.removeAll(reply);
            if (token != m_token)
                return;
            --m_jobFlight;
            PublicCamera camera;
            const QString host = reply->url().host();
            if (reply->error() == QNetworkReply::NoError
                && host.compare(QLatin1String("cwwp2.dot.ca.gov"), Qt::CaseInsensitive) == 0) {
                const QByteArray body = reply->read(kMaxPageBytes);
                camera = publicListCameraFromHtml(QString::fromUtf8(body));
            }
            if (camera.label.isEmpty())
                camera.label = m_jobs.at(index).label;
            if (!m_jobs.at(index).region.isEmpty())
                camera.region = m_jobs.at(index).region;
            m_scraped[index] = camera;
            ++m_jobDone;
            if (m_jobDone == 1 || m_jobDone == m_jobs.size() || m_jobDone % 25 == 0)
                emit listProgress(m_jobDone, m_jobs.size());
            if (m_jobDone >= m_jobs.size() && m_jobFlight == 0)
                finishCaliforniaCrawl(token);
            else
                startCaliforniaRequests(token);
        });
    }
}

void PublicListCatalog::finishCaliforniaCrawl(int token)
{
    if (token != m_token)
        return;
    const QByteArray json = publicListCamerasToJson(m_scraped);
    const PublicListResult parsed = parsePublicCameraList(json, false, QString());
    if (!parsed.ok || parsed.cameras.isEmpty()) {
        emit listReady(QString(), QStringLiteral("That page had no camera streams."));
        return;
    }
    QSaveFile file(californiaCachePath());
    if (file.open(QIODevice::WriteOnly)) {
        file.write(json);
        file.commit();
    }
    emit listReady(QString::fromUtf8(json), QString());
}

void PublicListCatalog::fetch(const QString &address, bool rebuild)
{
    const int token = ++m_token;
    cancelReplies();
    m_jobs.clear();
    m_scraped.clear();
    m_jobNext = 0;
    m_jobDone = 0;
    m_jobFlight = 0;

    const QString trimmed = address.trimmed();
    if (trimmed.isEmpty()) {
        emit listReady(QString(), QStringLiteral("Enter the address of a JSON list."));
        return;
    }

    const QUrl asUrl(trimmed);
    if (!rebuild) {
        const QByteArray cached = readCachedList(trimmed);
        if (!cached.isEmpty()) {
            emit listReady(QString::fromUtf8(cached), QString());
            return;
        }
    }

    if (trimmed.startsWith(QLatin1Char('/')) || trimmed.startsWith(QStringLiteral("file:"))) {
        QString path = trimmed;
        if (path.startsWith(QStringLiteral("file:")))
            path = QUrl(path).toLocalFile();
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            emit listReady(QString(), QStringLiteral("That file could not be read."));
            return;
        }
        const QByteArray body = file.read(kMaxListBytes + 1);
        if (body.size() > kMaxListBytes) {
            emit listReady(QString(), QStringLiteral("That list is too large."));
            return;
        }
        emit listReady(QString::fromUtf8(body), QString());
        return;
    }

    if (!asUrl.isValid() || (asUrl.scheme() != QLatin1String("http") && asUrl.scheme() != QLatin1String("https"))) {
        emit listReady(QString(), QStringLiteral("Enter an http or https address."));
        return;
    }

    QNetworkReply *reply = m_net.get(publicListRequest(asUrl));
    rememberReply(reply);
    QTimer *timer = new QTimer(reply);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, reply, [reply]() { reply->abort(); });
    timer->start(20000);
    connect(reply, &QNetworkReply::finished, this, [this, reply, token, trimmed]() {
        reply->deleteLater();
        m_replies.removeAll(reply);
        if (token != m_token)
            return;
        if (reply->error() != QNetworkReply::NoError) {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QString message = status > 0
                ? QStringLiteral("The list could not be read (HTTP %1).").arg(status)
                : QStringLiteral("The list could not be read.");
            emit listReady(QString(), message);
            return;
        }
        const QByteArray body = reply->read(kMaxListBytes + 1);
        if (body.size() > kMaxListBytes) {
            emit listReady(QString(), QStringLiteral("That list is too large."));
            return;
        }
        const QString html = QString::fromUtf8(body);
        const PublicCamera one = publicListCameraFromHtml(html);
        const QVector<PublicListLink> links = publicListCaltransLinks(html, reply->url());
        if (!one.url.isEmpty() && links.size() < 20) {
            const QByteArray json = publicListCamerasToJson(QVector<PublicCamera>{one});
            storeListCache(trimmed, json);
            emit listReady(QString::fromUtf8(json), QString());
            return;
        }
        if (links.size() >= 20 || (publicListIsCaliforniaPage(reply->url()) && !links.isEmpty())) {
            beginCaliforniaCrawl(links, token);
            return;
        }
        storeListCache(trimmed, body);
        emit listReady(html, QString());
    });
}

namespace {
QNetworkRequest texasTicketRequest(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KVision"));
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("Referer", "https://drivetexas.org/");
    return request;
}
}

void PublicListCatalog::refreshTexasTicket()
{
    if (publicListTexasTicketSecondsLeft(m_texasToken) >= 20) {
        const QString token = m_texasToken;
        QTimer::singleShot(0, this, [this, token]() {
            emit texasTicketReady(token, QString());
        });
        return;
    }
    if (m_texasBusy)
        return;
    m_texasBusy = true;
    m_texasStartedMs = QDateTime::currentMSecsSinceEpoch();
    beginTexasTicket();
}

void PublicListCatalog::beginTexasTicket()
{
    const int generation = ++m_texasGen;
    QUrl url(QStringLiteral("https://dtx-e-cdn.maplarge.com/Remote/GetActiveTableID"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("shortTableId"), QStringLiteral("appgeo/cameraPoint"));
    url.setQuery(query);
    QNetworkReply *reply = m_net.get(texasTicketRequest(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation]() {
        reply->deleteLater();
        if (generation != m_texasGen || !m_texasBusy)
            return;
        if (reply->error() != QNetworkReply::NoError) {
            noteTexasTicket(QString());
            return;
        }
        const QString table = QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("table")).toString();
        if (table.isEmpty()) {
            noteTexasTicket(QString());
            return;
        }
        requestTexasRow(generation, table, -1);
    });
}

void PublicListCatalog::requestTexasRow(int generation, const QString &table, int start)
{
    const bool counting = start < 0;
    QJsonObject query;
    query.insert(QStringLiteral("sqlselect"), QJsonArray{QStringLiteral("httpsurl")});
    query.insert(QStringLiteral("start"), counting ? 0 : start);
    query.insert(QStringLiteral("take"), 1);
    QJsonObject named;
    named.insert(QStringLiteral("name"), table);
    query.insert(QStringLiteral("table"), named);
    QJsonObject request;
    request.insert(QStringLiteral("action"), QStringLiteral("table/query"));
    request.insert(QStringLiteral("query"), query);
    QUrl url(QStringLiteral("https://dtx-e-cdn.maplarge.com/Api/ProcessDirect"));
    QUrlQuery args;
    args.addQueryItem(QStringLiteral("request"), QString::fromUtf8(QJsonDocument(request).toJson(QJsonDocument::Compact)));
    url.setQuery(args);
    QNetworkReply *reply = m_net.get(texasTicketRequest(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, table, counting]() {
        reply->deleteLater();
        if (generation != m_texasGen || !m_texasBusy)
            return;
        if (reply->error() != QNetworkReply::NoError) {
            noteTexasTicket(QString());
            return;
        }
        const QJsonObject data = QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("data")).toObject();
        if (counting) {
            const int records = data.value(QStringLiteral("totals")).toObject().value(QStringLiteral("Records")).toInt();
            if (records < 1) {
                noteTexasTicket(QString());
                return;
            }
            requestTexasRow(generation, table, records - 1);
            return;
        }
        const QJsonArray urls = data.value(QStringLiteral("data")).toObject().value(QStringLiteral("httpsurl")).toArray();
        const QString stream = urls.isEmpty() ? QString() : urls.at(0).toString();
        const QString token = QUrlQuery(QUrl(stream)).queryItemValue(QStringLiteral("token"), QUrl::FullyDecoded);
        if (token.isEmpty()) {
            noteTexasTicket(QString());
            return;
        }
        m_texasToken = token;
        if (publicListTexasTicketSecondsLeft(token) >= 20)
            finishTexasTicket(token, QString());
        else
            noteTexasTicket(token);
    });
}

void PublicListCatalog::noteTexasTicket(const QString &token)
{
    if (!token.isEmpty())
        m_texasToken = token;
    const int left = publicListTexasTicketSecondsLeft(m_texasToken);
    if (left >= 20) {
        finishTexasTicket(m_texasToken, QString());
        return;
    }
    if (QDateTime::currentMSecsSinceEpoch() - m_texasStartedMs < 25000) {
        QTimer::singleShot(2000, this, [this]() {
            if (m_texasBusy)
                beginTexasTicket();
        });
        return;
    }
    if (left > 0)
        finishTexasTicket(m_texasToken, QString());
    else if (m_texasToken.isEmpty())
        finishTexasTicket(QString(), QStringLiteral("The Texas stream ticket could not be read."));
    else
        finishTexasTicket(QString(), QStringLiteral("Texas video is between updates. Try this page again in a moment."));
}

void PublicListCatalog::finishTexasTicket(const QString &token, const QString &error)
{
    m_texasBusy = false;
    if (!token.isEmpty())
        m_texasToken = token;
    emit texasTicketReady(token, error);
}
