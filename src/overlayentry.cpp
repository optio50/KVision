#include "overlayentry.h"
#include "overlaytrend.h"
#include "loginguard.h"

#include "mqttonce.h"

#include <QAuthenticator>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QPair>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>
#include <functional>

namespace {
const int kRequestTimeoutMs = 15000;

// Cameras whose overlay settings are being changed right now, and the work waiting for each of them.
QSet<QString> g_held;
QHash<QString, QList<QPair<QPointer<QObject>, std::function<void()>>>> g_waiting;
}



QString OverlayEntry::hostOf() const
{
    return m_s.value(QStringLiteral("camera")).toString().section(QLatin1Char(':'), 0, 0).trimmed();
}

void OverlayEntry::acquireHost(const std::function<void()> &fn)
{
    const QString host = hostOf();
    if (g_held.contains(host)) {
        g_waiting[host].append(qMakePair(QPointer<QObject>(this), fn));
        return;
    }
    g_held.insert(host);
    m_holding = true;
    m_holdHost = host;
    fn();
}

void OverlayEntry::unlockHost()
{
    if (!m_holding)
        return;
    m_holding = false;
    const QString host = m_holdHost;
    // Hand the camera to the next entry that is waiting (one that was deleted meanwhile is skipped).
    while (!g_waiting[host].isEmpty()) {
        auto next = g_waiting[host].takeFirst();
        if (!next.first)
            continue;
        auto *e = qobject_cast<OverlayEntry *>(next.first.data());
        if (!e)
            continue;
        e->m_holding = true;
        e->m_holdHost = host;
        QTimer::singleShot(0, e, next.second);
        return;
    }
    g_waiting.remove(host);
    g_held.remove(host);
}

OverlayEntry::~OverlayEntry()
{
    unlockHost();
}

OverlayEntry::OverlayEntry(QObject *parent)
    : QObject(parent)
{
    m_net = new QNetworkAccessManager(this);
    connect(m_net, &QNetworkAccessManager::authenticationRequired, this, [](QNetworkReply *reply, QAuthenticator *auth) {
        // One attempt only: a second try with a wrong password could lock the camera.
        if (reply->property("authTried").toBool()) {
            reply->setProperty("refused", true);
            reply->abort();
            return;
        }
        reply->setProperty("authTried", true);
        auth->setUser(reply->property("camUser").toString());
        auth->setPassword(reply->property("camPass").toString());
    });
    m_timer = new QTimer(this);
    m_timer->setSingleShot(false);
    connect(m_timer, &QTimer::timeout, this, [this]() { runOnce(true); });
}

void OverlayEntry::setStatus(const QString &s)
{
    if (m_status == s)
        return;
    m_status = s;
    emit statusChanged();
}

QString OverlayEntry::formatText(double celsius, const QString &templ, const QString &unit, int decimals, const QString &trend)
{
    return overlayFormatText(celsius, templ, unit, decimals, trend);
}

double OverlayEntry::parseValue(const QString &payload, const QString &field, bool *ok)
{
    if (ok)
        *ok = false;
    const QString p = payload.trimmed();
    bool isNum = false;
    const double plain = p.toDouble(&isNum);
    if (isNum && field.trimmed().isEmpty()) {
        if (ok) *ok = true;
        return plain;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(p.toUtf8());
    if (doc.isObject()) {
        QJsonValue v = doc.object();
        const QString f = field.trimmed().isEmpty() ? QStringLiteral("value") : field.trimmed();
        for (const QString &part : f.split(QLatin1Char('.'))) { // "a.b" reaches into nested objects
            if (!v.isObject())
                return 0;
            v = v.toObject().value(part);
        }
        if (v.isDouble()) {
            if (ok) *ok = true;
            return v.toDouble();
        }
        if (v.isString()) {
            bool good = false;
            const double d = v.toString().toDouble(&good);
            if (ok) *ok = good;
            return d;
        }
    }
    if (isNum) {
        if (ok) *ok = true;
        return plain;
    }
    return 0;
}

// Changes the text of one slot in the overlay XML and leaves everything else as it was.
QString OverlayEntry::setSlotText(const QString &xml, int slot, const QString &text, bool *found)
{
    static const QRegularExpression blockRx(QStringLiteral("<TextOverlay>.*?</TextOverlay>"), QRegularExpression::DotMatchesEverythingOption);
    QString escaped = text.toHtmlEscaped();
    QString out = xml;
    QRegularExpressionMatchIterator it = blockRx.globalMatch(xml);
    if (found)
        *found = false;
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const QString block = m.captured(0);
        const QRegularExpressionMatch idm = QRegularExpression(QStringLiteral("<id>(\\d+)</id>")).match(block);
        if (!idm.hasMatch() || idm.captured(1).toInt() != slot)
            continue;
        QString nb = block;
        static const QRegularExpression txRx(QStringLiteral("<displayText>.*?</displayText>"), QRegularExpression::DotMatchesEverythingOption);
        if (txRx.match(nb).hasMatch())
            nb.replace(txRx, QStringLiteral("<displayText>") + escaped + QStringLiteral("</displayText>"));
        else
            nb.replace(QStringLiteral("</TextOverlay>"), QStringLiteral("<displayText>") + escaped + QStringLiteral("</displayText></TextOverlay>"));
        // A slot that is switched off shows nothing, so the text would never be seen.
        nb.replace(QRegularExpression(QStringLiteral("<enabled>false</enabled>")), QStringLiteral("<enabled>true</enabled>"));
        out.replace(m.capturedStart(0), m.capturedLength(0), nb);
        if (found)
            *found = true;
        return out;
    }
    // The slot is not in the list. These cameras leave an unused slot out of it (a slot switched off disappears too), and
    // they accept a new entry, so it is added, at the place the first existing text sits (or the usual corner).
    if (slot < 1 || slot > 4)
        return xml;
    QString px = QStringLiteral("0"), py = QStringLiteral("480");
    const QRegularExpressionMatch first = blockRx.match(xml);
    if (first.hasMatch()) {
        const QRegularExpressionMatch mx = QRegularExpression(QStringLiteral("<positionX>(\\d+)</positionX>")).match(first.captured(0));
        const QRegularExpressionMatch my = QRegularExpression(QStringLiteral("<positionY>(\\d+)</positionY>")).match(first.captured(0));
        if (mx.hasMatch()) px = mx.captured(1);
        if (my.hasMatch()) py = my.captured(1);
    }
    const QString entry = QStringLiteral("<TextOverlay><id>%1</id><enabled>true</enabled><positionX>%2</positionX><positionY>%3</positionY>"
                                         "<displayText>%4</displayText><directAngle></directAngle></TextOverlay>")
                              .arg(slot).arg(px, py, escaped);
    if (out.contains(QLatin1String("</TextOverlayList>"))) {
        out.insert(out.lastIndexOf(QLatin1String("</TextOverlayList>")), entry);
    } else {
        static const QRegularExpression selfRx(QStringLiteral("<TextOverlayList([^>]*?)\\s*/>"));
        const QRegularExpressionMatch sm = selfRx.match(out);
        if (!sm.hasMatch())
            return xml; // no list to add to
        out.replace(sm.capturedStart(0), sm.capturedLength(0), QStringLiteral("<TextOverlayList%1>%2</TextOverlayList>").arg(sm.captured(1), entry));
    }
    if (found)
        *found = true;
    return out;
}

// The overlay settings of the camera's own channel (1 for a single-lens camera; the second lens of a two-lens camera is 2).
static QString overlayPath(const QVariantMap &s)
{
    const int ch = s.value(QStringLiteral("camChannel")).toInt();
    return QStringLiteral("/ISAPI/System/Video/inputs/channels/%1/overlays").arg(ch > 0 ? ch : 1);
}

void OverlayEntry::request(const QString &method, const QString &path, const QByteArray &body, std::function<void(int, const QByteArray &)> done)
{
    const QString host = hostOf();
    const QString user = m_s.value(QStringLiteral("camUser")).toString();
    const QString pass = m_s.value(QStringLiteral("camPass")).toString();
    if (host.isEmpty() || user.isEmpty() || pass.isEmpty()) { // never send a login we know is incomplete
        QTimer::singleShot(0, this, [done]() { done(-1, QByteArray()); });
        return;
    }
    if (LoginGuard::instance().isRefused(host, user, pass)) { // refused earlier this session: do not try again
        QTimer::singleShot(0, this, [done]() { done(401, QByteArray()); });
        return;
    }
    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(host);
    url.setPort(m_s.value(QStringLiteral("httpPort")).toInt() > 0 ? m_s.value(QStringLiteral("httpPort")).toInt() : 80);
    url.setPath(path);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KVision"));
    if (!body.isEmpty())
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/xml"));
    QNetworkReply *reply = method == QLatin1String("PUT") ? m_net->put(req, body) : m_net->get(req);
    reply->setProperty("camUser", user);
    reply->setProperty("camPass", pass);
    QTimer::singleShot(kRequestTimeoutMs, reply, [reply]() { if (reply->isRunning()) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, host, user, pass, done]() {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool refused = reply->property("refused").toBool() || status == 401 || reply->error() == QNetworkReply::AuthenticationRequiredError;
        const QByteArray data = reply->isOpen() ? reply->readAll() : QByteArray();
        reply->deleteLater();
        if (refused) {
            LoginGuard::instance().refuse(host, user, pass);
            done(401, data);
            return;
        }
        done(status, data);
    });
}

QString OverlayEntry::removeSlot(const QString &xml, int slot, bool *found)
{
    static const QRegularExpression blockRx(QStringLiteral("<TextOverlay>.*?</TextOverlay>"), QRegularExpression::DotMatchesEverythingOption);
    if (found)
        *found = false;
    QRegularExpressionMatchIterator it = blockRx.globalMatch(xml);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        QString b = m.captured(0);
        const QRegularExpressionMatch idm = QRegularExpression(QStringLiteral("<id>(\\d+)</id>")).match(b);
        if (!idm.hasMatch() || idm.captured(1).toInt() != slot)
            continue;
        b.replace(QRegularExpression(QStringLiteral("<enabled>[^<]*</enabled>")), QStringLiteral("<enabled>false</enabled>"));
        b.replace(QRegularExpression(QStringLiteral("<displayText>.*?</displayText>"), QRegularExpression::DotMatchesEverythingOption),
                  QStringLiteral("<displayText></displayText>"));
        QString out = xml;
        out.replace(m.capturedStart(0), m.capturedLength(0), b);
        if (found)
            *found = true;
        return out;
    }
    return xml;
}

void OverlayEntry::clearSlot(const QVariantMap &settings)
{
    m_s = settings;
    m_timer->stop();           // an update must not write the slot again right after it is removed
    m_busy = true;
    acquireHost([this]() { clearSlotLocked(); });
}

void OverlayEntry::clearSlotLocked()
{
    const int slot = m_s.value(QStringLiteral("slot")).toInt();
    request(QStringLiteral("GET"), overlayPath(m_s), QByteArray(), [this, slot](int status, const QByteArray &data) {
        if (status != 200) {
            idle();
            emit clearDone(false, status == 401 ? tr("The camera refused the login. Nothing was changed.")
                                                : status == -1 ? tr("Choose a camera first.")
                                                               : tr("Could not read the camera's overlay (answer %1). Nothing was changed.").arg(status));
            return;
        }
        bool found = false;
        const QString changed = removeSlot(QString::fromUtf8(data), slot, &found);
        if (!found) {
            idle();
            m_lastText.clear();
            setStatus(QString());
            emit clearDone(true, tr("The camera has no text overlay number %1, so there is nothing to remove.").arg(slot));
            return;
        }
        request(QStringLiteral("PUT"), overlayPath(m_s), changed.toUtf8(), [this, slot](int st, const QByteArray &) {
            if (st != 200) {
                idle();
                emit clearDone(false, tr("The camera did not take the change (answer %1).").arg(st));
                return;
            }
            request(QStringLiteral("GET"), overlayPath(m_s), QByteArray(), [this, slot](int st2, const QByteArray &d) {
                idle();
                m_lastText.clear();
                setStatus(QString());
                bool still = false;
                const QString xml = QString::fromUtf8(d);
                static const QRegularExpression blockRx(QStringLiteral("<TextOverlay>.*?</TextOverlay>"), QRegularExpression::DotMatchesEverythingOption);
                QRegularExpressionMatchIterator it = blockRx.globalMatch(xml);
                while (it.hasNext()) {
                    const QString b = it.next().captured(0);
                    const QRegularExpressionMatch idm = QRegularExpression(QStringLiteral("<id>(\\d+)</id>")).match(b);
                    if (idm.hasMatch() && idm.captured(1).toInt() == slot
                        && (b.contains(QLatin1String("<enabled>true</enabled>")) || !QRegularExpression(QStringLiteral("<displayText></displayText>|<displayText/>")).match(b).hasMatch()))
                        still = true;
                }
                if (st2 == 200 && !still)
                    emit clearDone(true, tr("Text overlay number %1 was removed from the camera.").arg(slot));
                else
                    emit clearDone(false, tr("Sent the change, but the camera still shows overlay number %1.").arg(slot));
            });
        });
    });
}

void OverlayEntry::apply(const QVariantMap &settings, int firstDelayMs)
{
    const bool topicChanged = !m_s.isEmpty()
        && (m_s.value(QStringLiteral("topic")).toString() != settings.value(QStringLiteral("topic")).toString()
            || m_s.value(QStringLiteral("field")).toString() != settings.value(QStringLiteral("field")).toString());
    m_s = settings;
    if (topicChanged)
        m_hasPrev = false;
    m_timer->stop();
    m_busy = false; // a round still under way finishes by itself and releases the camera
    if (!m_s.value(QStringLiteral("enabled")).toBool()) {
        setStatus(QString());
        return;
    }
    const int minutes = qBound(1, m_s.value(QStringLiteral("minutes")).toInt(), 1440);
    m_timer->start(minutes * 60 * 1000);
    QTimer::singleShot(qMax(0, firstDelayMs), this, [this]() { runOnce(true); }); // the first one soon after the start, not after a full period
}

void OverlayEntry::showStale(const QVariantMap &settings)
{
    m_s = settings;
    m_timer->stop();
    m_busy = true;
    QString t = m_s.value(QStringLiteral("template")).toString();
    if (t.isEmpty())
        t = QStringLiteral("{temp} {unit}");
    const bool f = m_s.value(QStringLiteral("unit")).toString().compare(QStringLiteral("F"), Qt::CaseInsensitive) == 0;
    t.replace(QStringLiteral("{temp}"), QStringLiteral("--"));
    t.replace(QStringLiteral("{trend}"), QString());
    t.replace(QStringLiteral("{unit}"), f ? QStringLiteral("F") : QStringLiteral("C"));
    m_lastText.clear();
    readCamera(t, true);
}

void OverlayEntry::test(const QVariantMap &settings)
{
    m_s = settings;
    runOnce(false);
}

// Reads the value from the broker, then (when writeIt) puts it into the camera.
void OverlayEntry::runOnce(bool writeIt)
{
    if (m_busy && writeIt)
        return; // the last round has not finished
    m_busy = true;
    auto *mq = new MqttOnce(m_s.value(QStringLiteral("host")).toString(), m_s.value(QStringLiteral("port")).toInt(),
                            m_s.value(QStringLiteral("user")).toString(), m_s.value(QStringLiteral("pass")).toString(),
                            m_s.value(QStringLiteral("topic")).toString(), 20000, this);
    connect(mq, &MqttOnce::finished, this, [this, mq, writeIt](bool ok, const QString &payload, const QString &error) {
        mq->deleteLater();
        if (!ok) {
            idle();
            const QString msg = tr("Could not read the value: %1").arg(error);
            setStatus(msg);
            if (!writeIt)
                emit testDone(false, QString(), msg);
            return;
        }
        bool good = false;
        const double c = parseValue(payload, m_s.value(QStringLiteral("field")).toString(), &good);
        if (!good) {
            idle();
            const QString msg = tr("The message has no number to use: %1").arg(payload.left(80));
            setStatus(msg);
            if (!writeIt)
                emit testDone(false, QString(), msg);
            return;
        }
        const QString unit = m_s.value(QStringLiteral("unit")).toString();
        const QString trend = overlayTrendMark(m_prevCelsius, m_hasPrev, c, unit);
        const QString text = formatText(c, m_s.value(QStringLiteral("template")).toString(), unit,
                                        m_s.value(QStringLiteral("decimals")).toInt(), trend);
        if (writeIt) {
            m_prevCelsius = c;
            m_hasPrev = true;
        }
        if (!writeIt) {
            idle();
            // The broker's number is always read as Celsius; with Fahrenheit chosen the text shows the converted number.
            const bool inF = m_s.value(QStringLiteral("unit")).toString().compare(QStringLiteral("F"), Qt::CaseInsensitive) == 0;
            emit testDone(true, text, inF ? tr("The broker gave %1 C, which is %2 F. This is what would be written.")
                                                .arg(QString::number(c, 'f', 2), QString::number(c * 9.0 / 5.0 + 32.0, 'f', 2))
                                          : tr("The broker gave %1 C. This is what would be written.").arg(QString::number(c, 'f', 2)));
            return;
        }
        if (text == m_lastText) { // unchanged: leave the camera alone
            idle();
            setStatus(tr("%1  (unchanged, checked %2)").arg(text, QDateTime::currentDateTime().toString(QStringLiteral("HH:mm"))));
            return;
        }
        readCamera(text, true);
    });
    mq->start();
}

void OverlayEntry::readCamera(const QString &text, bool writeIt)
{
    Q_UNUSED(writeIt)
    acquireHost([this, text]() { readCameraLocked(text); });
}

void OverlayEntry::readCameraLocked(const QString &text)
{
    request(QStringLiteral("GET"), overlayPath(m_s), QByteArray(), [this, text](int status, const QByteArray &data) {
        if (status != 200) {
            idle();
            setStatus(status == 401 ? tr("The camera refused the login. Not trying again until KVision is restarted.")
                                    : status == -1 ? tr("The camera address or login is missing.")
                                                   : tr("Could not read the camera's overlay (answer %1).").arg(status));
            return;
        }
        bool found = false;
        const QString xml = QString::fromUtf8(data);
        const QString changed = setSlotText(xml, m_s.value(QStringLiteral("slot")).toInt(), text, &found);
        if (!found) {
            idle();
            setStatus(tr("Could not add text overlay number %1 to the camera. Try another number.").arg(m_s.value(QStringLiteral("slot")).toInt()));
            return;
        }
        writeCamera(changed, text, overlayPath(m_s));
    });
}

void OverlayEntry::writeCamera(const QString &xml, const QString &text, const QString &path)
{
    request(QStringLiteral("PUT"), path, xml.toUtf8(), [this, text, path](int status, const QByteArray &) {
        if (status != 200) {
            idle();
            setStatus(status == 401 ? tr("The camera refused the login. Not trying again until KVision is restarted.")
                                    : tr("The camera did not take the text (answer %1). Will try again at the next update.").arg(status));
            return;
        }
        // Read it back, so the status says what the camera really holds.
        request(QStringLiteral("GET"), path, QByteArray(), [this, text](int st, const QByteArray &data) {
            idle();
            const QString now = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm"));
            bool shown = false;
            if (st == 200) {
                static const QRegularExpression slotRx(QStringLiteral("<TextOverlay>.*?</TextOverlay>"), QRegularExpression::DotMatchesEverythingOption);
                QRegularExpressionMatchIterator it = slotRx.globalMatch(QString::fromUtf8(data));
                while (it.hasNext()) {
                    const QString b = it.next().captured(0);
                    const QRegularExpressionMatch idm = QRegularExpression(QStringLiteral("<id>(\\d+)</id>")).match(b);
                    if (idm.hasMatch() && idm.captured(1).toInt() == m_s.value(QStringLiteral("slot")).toInt())
                        shown = b.contains(text.toHtmlEscaped());
                }
            }
            if (shown) {
                m_lastText = text;
                setStatus(tr("%1  (written %2)").arg(text, now));
            } else {
                setStatus(tr("Sent \"%1\" but the camera does not show it. Will try again at the next update.").arg(text));
            }
        });
    });
}
