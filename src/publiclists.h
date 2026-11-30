#ifndef PUBLICLISTS_H
#define PUBLICLISTS_H

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QUrlQuery>
#include <QVector>

#include <algorithm>

// A public camera list is a JSON file of stream addresses. It is not a recorder
// and it is not a camera saved in Recorders. Four addresses fill one 2 by 2 page.

struct PublicCamera
{
    QString label;
    QString url;
    QString region;
};

struct PublicListResult
{
    bool ok = false;
    QString error;
    QVector<PublicCamera> cameras;
    QStringList regions;
};

inline QString marylandPublicListUrl()
{
    return QStringLiteral("https://chart.maryland.gov/DataFeeds/GetCamerasJson");
}

// The California page is HTML. Each linked camera page names its own stream.
inline QString californiaPublicListUrl()
{
    return QStringLiteral("https://cwwp2.dot.ca.gov/vm/streamlist.htm");
}

// Texas highways. The file has the playlist. The stream ticket is read when a page is shown.
inline QString texasPublicListUrl()
{
    return QStringLiteral("https://raw.githubusercontent.com/warner-wvez/Ora/main/states/TX.json");
}

inline bool publicListIsCaliforniaPage(const QUrl &url)
{
    return url.host().compare(QLatin1String("cwwp2.dot.ca.gov"), Qt::CaseInsensitive) == 0
        && url.path().endsWith(QLatin1String("/streamlist.htm"), Qt::CaseInsensitive);
}

inline int publicListPageSize()
{
    return 4;
}

// Zero cameras is zero pages. Any leftover cameras take one more page.
inline int publicListPageCount(int cameraCount, int pageSize = publicListPageSize())
{
    if (cameraCount <= 0 || pageSize <= 0)
        return 0;
    return (cameraCount + pageSize - 1) / pageSize;
}

// Pages are numbered from 1. A number past either end lands on the nearest page.
// An empty list has no page, so the result is 0.
inline int publicListClampPage(int page, int pageCount)
{
    if (pageCount <= 0)
        return 0;
    if (page < 1)
        return 1;
    if (page > pageCount)
        return pageCount;
    return page;
}

// Names on one page, in the order the wall fills them. A camera with no name is left out.
inline QString publicListPageNameList(const QVector<PublicCamera> &cameras, int page, int pageSize = publicListPageSize())
{
    if (page < 1 || pageSize < 1 || cameras.isEmpty())
        return QString();
    const int start = (page - 1) * pageSize;
    if (start >= cameras.size())
        return QString();
    int end = start + pageSize;
    if (end > cameras.size())
        end = cameras.size();
    QStringList names;
    for (int i = start; i < end; ++i) {
        const QString name = cameras.at(i).label.trimmed();
        if (!name.isEmpty())
            names.append(name);
    }
    return names.join(QLatin1Char('\n'));
}

inline QString publicListJsonText(const QJsonValue &value)
{
    if (value.isString())
        return value.toString().trimmed();
    if (value.isDouble())
        return QString::number(static_cast<qlonglong>(value.toDouble()));
    return QString();
}

inline bool publicListHostOk(const QString &host)
{
    if (host.isEmpty())
        return false;
    for (const QChar ch : host) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('.') || ch == QLatin1Char('-') || ch == QLatin1Char(':'))
            continue;
        return false;
    }
    return true;
}

inline bool publicListIdOk(const QString &id)
{
    if (id.isEmpty())
        return false;
    for (const QChar ch : id) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('.') || ch == QLatin1Char('_') || ch == QLatin1Char('-'))
            continue;
        return false;
    }
    return true;
}

inline bool publicListIsDown(const QJsonObject &object)
{
    const QString comm = publicListJsonText(object.value(QStringLiteral("commMode")));
    if (comm.compare(QStringLiteral("OFFLINE"), Qt::CaseInsensitive) == 0)
        return true;
    const QString status = publicListJsonText(object.value(QStringLiteral("status")));
    if (status.compare(QStringLiteral("Unavailable"), Qt::CaseInsensitive) == 0
        || status.compare(QStringLiteral("Disabled"), Qt::CaseInsensitive) == 0
        || status.compare(QStringLiteral("Offline"), Qt::CaseInsensitive) == 0)
        return true;
    const QString op = publicListJsonText(object.value(QStringLiteral("opStatus")));
    if (op.isEmpty())
        return false;
    if (op.compare(QStringLiteral("OK"), Qt::CaseInsensitive) == 0)
        return false;
    if (op.compare(QStringLiteral("COMM_MARGINAL"), Qt::CaseInsensitive) == 0)
        return false;
    return true;
}

inline QString publicListPlayableUrl(const QString &raw)
{
    const QString text = raw.trimmed();
    const QUrl url(text);
    const QString scheme = url.scheme().toLower();
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https") && scheme != QLatin1String("rtsp"))
        return QString();
    if (url.host().isEmpty())
        return QString();
    const QString path = url.path().toLower();
    if (path.endsWith(QLatin1String(".jpg")) || path.endsWith(QLatin1String(".jpeg"))
        || path.endsWith(QLatin1String(".png")) || path.endsWith(QLatin1String(".gif")))
        return QString();
    if (path.contains(QLatin1String("/video/getvideo/")))
        return QString();
    return text;
}

// Texas playlists answer only with a short ticket from the highway department.
inline bool publicListNeedsTexasTicket(const QString &url)
{
    const QUrl parsed(url);
    if (!parsed.host().toLower().endsWith(QLatin1String(".skyvdn.com")))
        return false;
    return parsed.path().contains(QLatin1String("/TX_"));
}

inline QString publicListWithTexasTicket(const QString &url, const QString &token)
{
    if (token.isEmpty() || !publicListNeedsTexasTicket(url))
        return url;
    QUrl parsed(url);
    QUrlQuery query(parsed);
    query.removeAllQueryItems(QStringLiteral("token"));
    query.addQueryItem(QStringLiteral("token"), token);
    parsed.setQuery(query);
    return parsed.toString(QUrl::FullyEncoded);
}

// Seconds until the ticket expires. A ticket that cannot be read is -1.
inline int publicListTexasTicketSecondsLeft(const QString &token, const QDateTime &now = QDateTime::currentDateTimeUtc())
{
    const QStringList parts = token.split(QLatin1Char('.'));
    if (parts.size() < 2)
        return -1;
    QByteArray payload = parts.at(1).toLatin1();
    payload.replace('-', '+');
    payload.replace('_', '/');
    while (payload.size() % 4)
        payload.append('=');
    const QJsonDocument document = QJsonDocument::fromJson(QByteArray::fromBase64(payload));
    if (!document.isObject())
        return -1;
    const qint64 exp = static_cast<qint64>(document.object().value(QStringLiteral("exp")).toDouble());
    if (exp <= 0)
        return -1;
    return int(exp - now.toSecsSinceEpoch());
}

inline QString publicListHtmlPlain(QString text)
{
    text.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    text.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
    text.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    text.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    text.remove(QRegularExpression(QStringLiteral("<[^>]*>")));
    return text.simplified();
}

// A Caltrans camera page sets var videoStreamURL and var locationName.
inline PublicCamera publicListCameraFromHtml(const QString &html)
{
    PublicCamera camera;
    const auto assigned = [&html](const QString &name) {
        const QString needle = QStringLiteral("var ") + name + QStringLiteral("=\"");
        const int at = html.indexOf(needle);
        if (at < 0)
            return QString();
        const int start = at + needle.size();
        const int end = html.indexOf(QLatin1Char('"'), start);
        if (end < start)
            return QString();
        return html.mid(start, end - start).trimmed();
    };
    camera.url = publicListPlayableUrl(assigned(QStringLiteral("videoStreamURL")));
    camera.label = assigned(QStringLiteral("locationName"));
    const QString place = assigned(QStringLiteral("routePlace"));
    const int split = place.indexOf(QStringLiteral(" : "));
    camera.region = split > 0 ? place.left(split).trimmed() : place;
    return camera;
}

struct PublicListLink
{
    QString url;
    QString label;
    QString region;
};

// Camera pages linked from the California stream list. Other links on that page are left out.
inline QVector<PublicListLink> publicListCaltransLinks(const QString &html, const QUrl &base)
{
    QVector<PublicListLink> links;
    QSet<QString> seen;
    const QRegularExpression cellRe(QStringLiteral("<td[^>]*>(.*?)</td>"),
                                    QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    int from = 0;
    while (from < html.size()) {
        const int href = html.indexOf(QStringLiteral("href=\""), from, Qt::CaseInsensitive);
        if (href < 0)
            break;
        const int start = href + 6;
        const int end = html.indexOf(QLatin1Char('"'), start);
        if (end < start)
            break;
        from = end + 1;
        QString raw = html.mid(start, end - start);
        raw.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
        const QUrl url = base.resolved(QUrl(raw));
        const QString path = url.path().toLower();
        if (url.host().compare(QLatin1String("cwwp2.dot.ca.gov"), Qt::CaseInsensitive) != 0)
            continue;
        if (!path.startsWith(QLatin1String("/vm/loc/d")) || !path.endsWith(QLatin1String(".htm")))
            continue;
        if (!path.contains(QRegularExpression(QStringLiteral("^/vm/loc/d\\d+/"))))
            continue;
        const QString key = url.toString(QUrl::RemoveFragment | QUrl::RemoveQuery);
        if (seen.contains(key))
            continue;
        seen.insert(key);

        PublicListLink link;
        link.url = key;
        const int textStart = html.indexOf(QLatin1Char('>'), end);
        const int textEnd = textStart < 0 ? -1 : html.indexOf(QLatin1Char('<'), textStart + 1);
        if (textStart >= 0 && textEnd > textStart)
            link.label = publicListHtmlPlain(html.mid(textStart + 1, textEnd - textStart - 1));

        const int row = html.lastIndexOf(QStringLiteral("<tr"), href, Qt::CaseInsensitive);
        if (row >= 0) {
            const QString chunk = html.mid(row, href - row);
            QStringList cells;
            auto it = cellRe.globalMatch(chunk);
            while (it.hasNext())
                cells.append(publicListHtmlPlain(it.next().captured(1)));
            if (cells.size() >= 2)
                link.region = cells.at(1);
        }
        links.append(link);
    }
    return links;
}

inline QByteArray publicListCamerasToJson(const QVector<PublicCamera> &cameras)
{
    QJsonArray array;
    for (const PublicCamera &camera : cameras) {
        if (camera.url.isEmpty())
            continue;
        QJsonObject object;
        object.insert(QStringLiteral("name"), camera.label);
        object.insert(QStringLiteral("url"), camera.url);
        if (!camera.region.isEmpty())
            object.insert(QStringLiteral("county"), camera.region);
        array.append(object);
    }
    return QJsonDocument(array).toJson(QJsonDocument::Compact);
}

inline QString publicListLabel(const QJsonObject &object)
{
    const QString keys[] = {
        QStringLiteral("description"),
        QStringLiteral("name"),
        QStringLiteral("locationName"),
        QStringLiteral("location"),
        QStringLiteral("title"),
        QStringLiteral("roadway")
    };
    for (const QString &key : keys) {
        const QString text = publicListJsonText(object.value(key));
        if (!text.isEmpty())
            return text;
    }
    return QString();
}

// A two-letter region is a country or state code. The place is the finer group.
inline bool publicListRegionIsCode(const QString &region)
{
    return region.size() == 2 && region.at(0).isLetter() && region.at(1).isLetter();
}

inline QString publicListRegion(const QJsonObject &object)
{
    QString found;
    const QJsonValue categories = object.value(QStringLiteral("cameraCategories"));
    if (categories.isArray() && !categories.toArray().isEmpty())
        found = publicListJsonText(categories.toArray().at(0));
    if (found.isEmpty()) {
        const QString keys[] = {
            QStringLiteral("region"),
            QStringLiteral("district"),
            QStringLiteral("roadway"),
            QStringLiteral("county"),
            QStringLiteral("country_code")
        };
        for (const QString &key : keys) {
            found = publicListJsonText(object.value(key));
            if (!found.isEmpty())
                break;
        }
    }
    const QString place = publicListJsonText(object.value(QStringLiteral("place")));
    if (!place.isEmpty() && publicListRegionIsCode(found))
        return place;
    return found;
}

// One row may be a plain camera, a Caltrans cctv object, or a 511 camera with several views.
inline QVector<QJsonObject> publicListCameraObjects(const QJsonObject &object)
{
    QVector<QJsonObject> found;
    if (object.value(QStringLiteral("cctv")).isObject())
        return publicListCameraObjects(object.value(QStringLiteral("cctv")).toObject());
    if (object.value(QStringLiteral("Views")).isArray()) {
        const QString place = publicListJsonText(object.value(QStringLiteral("Location")));
        const QString road = publicListJsonText(object.value(QStringLiteral("Roadway")));
        const QString where = !place.isEmpty() ? place : road;
        for (const QJsonValue &viewValue : object.value(QStringLiteral("Views")).toArray()) {
            if (!viewValue.isObject())
                continue;
            QJsonObject view = viewValue.toObject();
            const QString video = publicListJsonText(view.value(QStringLiteral("VideoUrl")));
            if (!video.isEmpty())
                view.insert(QStringLiteral("url"), video);
            if (publicListJsonText(view.value(QStringLiteral("description"))).isEmpty()) {
                const QString about = publicListJsonText(view.value(QStringLiteral("Description")));
                view.insert(QStringLiteral("description"), about.isEmpty() ? where : where + QStringLiteral(" ") + about);
            }
            const QString status = publicListJsonText(view.value(QStringLiteral("Status")));
            if (status.compare(QStringLiteral("Disabled"), Qt::CaseInsensitive) == 0)
                view.insert(QStringLiteral("commMode"), QStringLiteral("OFFLINE"));
            if (!road.isEmpty() && publicListJsonText(view.value(QStringLiteral("roadway"))).isEmpty())
                view.insert(QStringLiteral("roadway"), road);
            found.append(view);
        }
        return found;
    }
    if (object.value(QStringLiteral("imageData")).isObject() || object.value(QStringLiteral("location")).isObject()) {
        QJsonObject flat = object;
        const QJsonObject image = object.value(QStringLiteral("imageData")).toObject();
        const QString stream = publicListJsonText(image.value(QStringLiteral("streamingVideoURL")));
        if (!stream.isEmpty())
            flat.insert(QStringLiteral("streamingVideoURL"), stream);
        const QJsonObject place = object.value(QStringLiteral("location")).toObject();
        const QString locationName = publicListJsonText(place.value(QStringLiteral("locationName")));
        const QString nearby = publicListJsonText(place.value(QStringLiteral("nearbyPlace")));
        const QString route = publicListJsonText(place.value(QStringLiteral("route")));
        if (!locationName.isEmpty()) {
            flat.insert(QStringLiteral("name"), nearby.isEmpty() ? locationName : locationName + QStringLiteral(" ") + nearby);
        } else if (!route.isEmpty() && publicListJsonText(flat.value(QStringLiteral("name"))).isEmpty()) {
            flat.insert(QStringLiteral("name"), route);
        }
        const QString district = publicListJsonText(place.value(QStringLiteral("district")));
        if (!district.isEmpty())
            flat.insert(QStringLiteral("district"), district);
        if (publicListJsonText(object.value(QStringLiteral("inService"))).compare(QStringLiteral("false"), Qt::CaseInsensitive) == 0)
            flat.insert(QStringLiteral("commMode"), QStringLiteral("OFFLINE"));
        found.append(flat);
        return found;
    }
    // A state pack keeps each view under directions. A view with no video is a still picture.
    if (object.value(QStringLiteral("directions")).isArray()) {
        const QString name = publicListLabel(object);
        const QString county = publicListJsonText(object.value(QStringLiteral("county")));
        const QString roadway = publicListJsonText(object.value(QStringLiteral("roadway")));
        bool matched = false;
        for (const QJsonValue &viewValue : object.value(QStringLiteral("directions")).toArray()) {
            if (!viewValue.isObject())
                continue;
            const QJsonObject view = viewValue.toObject();
            if (!view.contains(QStringLiteral("video")) && !view.contains(QStringLiteral("snapshot")))
                continue;
            matched = true;
            const QString video = publicListJsonText(view.value(QStringLiteral("video")));
            if (video.isEmpty())
                continue;
            QJsonObject flat;
            flat.insert(QStringLiteral("url"), video);
            const QString facing = publicListJsonText(view.value(QStringLiteral("label")));
            QString label = name;
            if (!facing.isEmpty())
                label = label.isEmpty() ? facing : label + QLatin1Char(' ') + facing;
            if (!label.isEmpty())
                flat.insert(QStringLiteral("name"), label);
            if (!county.isEmpty())
                flat.insert(QStringLiteral("county"), county);
            else if (!roadway.isEmpty())
                flat.insert(QStringLiteral("roadway"), roadway);
            found.append(flat);
        }
        if (matched)
            return found;
    }
    // Delaware publishes the playlist under urls.m3u8s, with an http copy at urls.m3u8.
    if (object.value(QStringLiteral("urls")).isObject()) {
        QJsonObject flat = object;
        const QJsonObject urls = object.value(QStringLiteral("urls")).toObject();
        const QString secure = publicListJsonText(urls.value(QStringLiteral("m3u8s")));
        const QString plain = publicListJsonText(urls.value(QStringLiteral("m3u8")));
        const QString stream = !secure.isEmpty() ? secure : plain;
        if (!stream.isEmpty())
            flat.insert(QStringLiteral("url"), stream);
        found.append(flat);
        return found;
    }
    found.append(object);
    return found;
}

inline QString publicListStreamOf(const QJsonObject &object)
{
    const QString host = publicListJsonText(object.value(QStringLiteral("cctvIp")));
    const QString id = publicListJsonText(object.value(QStringLiteral("id")));
    if (publicListHostOk(host) && publicListIdOk(id)) {
        return QStringLiteral("https://%1/rtplive/%2/playlist.m3u8").arg(host, id);
    }
    const QString keys[] = {
        QStringLiteral("url"),
        QStringLiteral("stream"),
        QStringLiteral("streamUrl"),
        QStringLiteral("playlist"),
        QStringLiteral("videoUrl"),
        QStringLiteral("streamingUrl"),
        QStringLiteral("streamingVideoURL"),
        QStringLiteral("hlsUrl"),
        QStringLiteral("m3u8"),
        QStringLiteral("publicVideoURL")
    };
    for (const QString &key : keys) {
        const QString playable = publicListPlayableUrl(publicListJsonText(object.value(key)));
        if (!playable.isEmpty())
            return playable;
    }
    return QString();
}

inline QJsonArray publicListArray(const QJsonDocument &document, QString *error)
{
    if (document.isArray())
        return document.array();
    if (!document.isObject()) {
        *error = QStringLiteral("That file is not a camera list.");
        return QJsonArray();
    }
    const QJsonObject object = document.object();
    const QString keys[] = {
        QStringLiteral("data"),
        QStringLiteral("cameras"),
        QStringLiteral("items"),
        QStringLiteral("features"),
        QStringLiteral("videoCameras"),
        QStringLiteral("cams")
    };
    for (const QString &key : keys) {
        if (object.value(key).isArray())
            return object.value(key).toArray();
    }
    *error = QStringLiteral("That file is not a camera list.");
    return QJsonArray();
}

// skipDown leaves out a camera the file marks failed or offline.
// region is one category from the file. An empty region keeps every camera.
inline PublicListResult parsePublicCameraList(const QByteArray &json, bool skipDown, const QString &region)
{
    PublicListResult result;
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || document.isNull()) {
        result.error = QStringLiteral("That file is not a camera list.");
        return result;
    }
    QString shapeError;
    const QJsonArray rows = publicListArray(document, &shapeError);
    if (!shapeError.isEmpty()) {
        result.error = shapeError;
        return result;
    }

    const QString wanted = region.trimmed();
    QSet<QString> regionSet;
    for (const QJsonValue &value : rows) {
        if (!value.isObject())
            continue;
        QJsonObject object = value.toObject();
        // A GeoJSON feature keeps the camera fields on properties.
        if (object.contains(QStringLiteral("properties")) && object.value(QStringLiteral("properties")).isObject())
            object = object.value(QStringLiteral("properties")).toObject();
        const QVector<QJsonObject> cameras = publicListCameraObjects(object);
        for (const QJsonObject &cameraObject : cameras) {
            if (skipDown && publicListIsDown(cameraObject))
                continue;
            const QString url = publicListStreamOf(cameraObject);
            if (url.isEmpty())
                continue;
            const QString cameraRegion = publicListRegion(cameraObject);
            if (!cameraRegion.isEmpty())
                regionSet.insert(cameraRegion);
            if (!wanted.isEmpty() && cameraRegion.compare(wanted, Qt::CaseInsensitive) != 0)
                continue;
            PublicCamera camera;
            camera.label = publicListLabel(cameraObject);
            camera.url = url;
            camera.region = cameraRegion;
            result.cameras.append(camera);
        }
    }
    result.regions = regionSet.values();
    std::sort(result.regions.begin(), result.regions.end(), [](const QString &a, const QString &b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    result.ok = true;
    return result;
}

#endif // PUBLICLISTS_H
