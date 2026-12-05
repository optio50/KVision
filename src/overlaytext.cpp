#include "overlaytext.h"

#include "context.h"
#include "hikvisionmanager.h"
#include "overlayentry.h"
#include "overlaylogin.h"
#include "recordersecrets.h"
#include "settingsseal.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSettings>
#include <QTimer>

namespace {

QString recorderOwningCamera(const QString &camera)
{
    HikvisionManager *manager = HikvisionManager::instance();
    if (!manager)
        return QString();
    return manager->recorderForCamera(camera);
}

}

OverlayText::OverlayText(QObject *parent)
    : QObject(parent)
{
    // A recorder's camera list can arrive after the first update. Fill the entry again when it does.
    if (HikvisionManager *manager = HikvisionManager::instance()) {
        connect(manager, &HikvisionManager::proxyChannelsReady, this, [this](const QString &, bool ok) {
            if (!ok || !m_waitingForRecorder || m_refreshing || m_lastJson.isNull())
                return;
            m_refreshing = true;
            apply(m_lastJson);
            m_refreshing = false;
        });
    }
}

void OverlayText::setConfigFile(const QString &path)
{
    m_configFile = path;
}

QString OverlayText::activeConfig() const
{
    if (!m_configFile.isEmpty())
        return m_configFile;
    return Context::config() ? Context::config()->fileName() : QString();
}

QString OverlayText::prepare(const QString &json)
{
    const QString config = activeConfig();
    const QString migrated = migrate(json);
    const QString opened = config.isEmpty() ? migrated : RecorderSecrets::openOverlay(migrated, config);
    const QString ready = overlayWithLogins(opened, config, recorderOwningCamera);
    rememberNewOverlayLogins(opened, ready, config);
    return ready;
}

QVariantMap OverlayText::loginFor(const QVariantMap &entry) const
{
    if (!entry.value(QStringLiteral("camPass")).toString().isEmpty())
        return entry;
    const QString camera = entry.value(QStringLiteral("camera")).toString();
    const QString pass = overlayLoginPassword(activeConfig(), camera,
                                              entry.value(QStringLiteral("camUser")).toString(),
                                              recorderOwningCamera(camera.section(QLatin1Char(':'), 0, 0).trimmed()));
    if (pass.isEmpty())
        return entry;
    QVariantMap out = entry;
    out.insert(QStringLiteral("camPass"), pass);
    return out;
}

void OverlayText::prefetchRecorders() const
{
    HikvisionManager *manager = HikvisionManager::instance();
    const QString config = activeConfig();
    if (!manager || config.isEmpty())
        return;
    QSettings settings(config, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("Hikvision"));
    const QString stored = settings.value(QStringLiteral("recordersJson"), QStringLiteral("[]")).toString();
    settings.endGroup();
    const QJsonArray list = QJsonDocument::fromJson(RecorderSecrets::openRecorders(stored, config).toUtf8()).array();
    for (const QJsonValue &value : list) {
        const QJsonObject recorder = value.toObject();
        const int listed = recorder.value(QStringLiteral("cameras")).toArray().size();
        const int count = recorder.value(QStringLiteral("cameraCount")).toInt();
        if (qMax(listed, count) <= 2)
            continue;
        const QString ip = recorder.value(QStringLiteral("ip")).toString().section(QLatin1Char(':'), 0, 0).trimmed();
        const QString user = recorder.value(QStringLiteral("username")).toString();
        const QString pass = recorder.value(QStringLiteral("password")).toString();
        if (ip.isEmpty() || user.isEmpty() || pass.isEmpty() || manager->proxyListKnown(ip))
            continue;
        const int http = recorder.value(QStringLiteral("httpPort")).toInt();
        manager->prefetchProxyChannels(ip, http > 0 ? http : 80, user, pass);
    }
}

QString OverlayText::formatText(double celsius, const QString &templ, const QString &unit, int decimals)
{
    return OverlayEntry::formatText(celsius, templ, unit, decimals);
}

double OverlayText::parseValue(const QString &payload, const QString &field, bool *ok)
{
    return OverlayEntry::parseValue(payload, field, ok);
}

QString OverlayText::entryKey(const QVariantMap &e)
{
    const int ch = e.value(QStringLiteral("camChannel")).toInt();
    return QStringLiteral("%1|%2|%3").arg(e.value(QStringLiteral("camera")).toString().trimmed()).arg(ch > 0 ? ch : 1).arg(e.value(QStringLiteral("slot")).toInt());
}

QString OverlayText::migrate(const QString &json)
{
    const QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
    QJsonObject out;
    out.insert(QStringLiteral("version"), 2);
    out.insert(QStringLiteral("whenClosed"), o.value(QStringLiteral("whenClosed")).toString(QStringLiteral("keep")));
    QJsonArray list;
    if (o.contains(QStringLiteral("entries"))) {
        list = o.value(QStringLiteral("entries")).toArray();
    } else if (!o.value(QStringLiteral("camera")).toString().isEmpty() || !o.value(QStringLiteral("topic")).toString().isEmpty()) {
        // The earlier single setup becomes the first entry.
        QJsonObject e = o;
        e.remove(QStringLiteral("whenClosed"));
        e.remove(QStringLiteral("version"));
        list.append(e);
    }
    out.insert(QStringLiteral("entries"), list);
    return QString::fromUtf8(QJsonDocument(out).toJson(QJsonDocument::Compact));
}

QVariantList OverlayText::entriesOf(const QString &json)
{
    return QJsonDocument::fromJson(migrate(json).toUtf8()).object().value(QStringLiteral("entries")).toArray().toVariantList();
}

QString OverlayText::recoverEmptyList(const QString &configFile, const QString &current)
{
    if (!entriesOf(current).isEmpty() || configFile.isEmpty())
        return current;
    QSettings live(configFile, QSettings::IniFormat);
    // Set only when the window saves an empty list on purpose. A failed restore must not block the next start.
    if (live.value(QStringLiteral("overlayTextUserCleared")).toBool())
        return current;
    const QFileInfo info(configFile);
    const QDir dir(info.absolutePath());
    const QStringList names = dir.entryList(QStringList() << (info.fileName() + QStringLiteral(".*")), QDir::Files, QDir::Time);
    for (const QString &name : names) {
        QSettings backup(dir.absoluteFilePath(name), QSettings::IniFormat);
        const QString raw = backup.value(QStringLiteral("overlayText")).toString();
        const QString migrated = migrate(raw);
        const int count = entriesOf(migrated).size();
        if (count < 1)
            continue;
        // Write the sealed list. The caller still applies the opened list, which has the camera password.
        const QString opened = RecorderSecrets::openOverlay(migrated, configFile);
        const QString sealed = RecorderSecrets::sealOverlay(opened, configFile);
        live.setValue(QStringLiteral("overlayText"), sealed.isEmpty() ? opened : sealed);
        live.remove(QStringLiteral("overlayTextRecovered"));
        live.sync();
        restrictConfigFile(configFile);
        qWarning().noquote() << QStringLiteral("[Overlay] the saved overlay list was empty; restored %1 entries from %2").arg(count).arg(name);
        return opened;
    }
    return current;
}

QString OverlayText::status() const
{
    int shown = 0;
    QString last;
    for (auto it = m_statuses.constBegin(); it != m_statuses.constEnd(); ++it) {
        if (!it.value().toString().isEmpty()) {
            ++shown;
            last = it.value().toString();
        }
    }
    if (shown == 0)
        return QString();
    return shown == 1 ? last : tr("%1 entries running").arg(shown);
}

OverlayEntry *OverlayText::makeEntry(const QString &key)
{
    auto *e = new OverlayEntry(this);
    connect(e, &OverlayEntry::statusChanged, this, [this, e, key]() { entryStatus(key, e->status()); });
    return e;
}

void OverlayText::entryStatus(const QString &key, const QString &status)
{
    if (status.isEmpty())
        m_statuses.remove(key);
    else
        m_statuses.insert(key, status);
    emit statusesChanged();
}

void OverlayText::apply(const QString &json)
{
    m_lastJson = json;
    const QVariantList list = entriesOf(prepare(json));
    QSet<QString> wanted;
    int started = 0;
    bool missing = false;
    for (const QVariant &v : list) {
        const QVariantMap e = v.toMap();
        if (!e.value(QStringLiteral("enabled")).toBool())
            continue;
        if (e.value(QStringLiteral("camPass")).toString().isEmpty()
            && !e.value(QStringLiteral("camera")).toString().trimmed().isEmpty())
            missing = true;
        const QString key = entryKey(e);
        if (wanted.contains(key))
            continue; // the same camera and slot twice: the first one wins
        wanted.insert(key);
        OverlayEntry *run = m_entries.value(key);
        if (run && run->settings() == e)
            continue; // unchanged: leave it running
        if (!run) {
            run = makeEntry(key);
            m_entries.insert(key, run);
        }
        // Entries start a couple of seconds apart, so a recorder with several cameras is not asked everything at once.
        run->apply(e, 3000 + 2000 * started++);
    }
    for (auto it = m_entries.begin(); it != m_entries.end();) {
        if (wanted.contains(it.key())) {
            ++it;
            continue;
        }
        it.value()->apply(QVariantMap());
        it.value()->deleteLater();
        m_statuses.remove(it.key());
        it = m_entries.erase(it);
    }
    m_waitingForRecorder = missing;
    if (missing)
        prefetchRecorders();
    emit statusesChanged();
}

void OverlayText::stop()
{
    apply(QString());
}

void OverlayText::clearSlot(const QVariantMap &entry)
{
    const QVariantMap ready = loginFor(entry);
    const QString key = entryKey(ready);
    // The updates of this entry stop first, so nothing writes the text back.
    if (OverlayEntry *run = m_entries.take(key)) {
        run->apply(QVariantMap());
        run->deleteLater();
    }
    m_statuses.remove(key);
    emit statusesChanged();
    auto *e = new OverlayEntry(this);
    connect(e, &OverlayEntry::clearDone, this, [this, e, key](bool ok, const QString &message) {
        emit clearDone(key, ok, message);
        e->deleteLater();
    });
    e->clearSlot(ready);
}

void OverlayText::clearAll(const QString &json)
{
    stop();
    QSet<QString> done;
    for (const QVariant &v : entriesOf(prepare(json))) {
        const QVariantMap e = v.toMap();
        if (!e.value(QStringLiteral("enabled")).toBool() || done.contains(entryKey(e)))
            continue;
        done.insert(entryKey(e));
        clearSlot(e);
    }
}

void OverlayText::staleAll(const QString &json)
{
    stop();
    QSet<QString> done;
    for (const QVariant &v : entriesOf(prepare(json))) {
        const QVariantMap e = v.toMap();
        if (!e.value(QStringLiteral("enabled")).toBool() || done.contains(entryKey(e)))
            continue;
        done.insert(entryKey(e));
        auto *run = new OverlayEntry(this);
        connect(run, &OverlayEntry::statusChanged, this, [this, run]() {
            // The marker is written once; the entry is not needed afterwards. A short wait lets the read-back finish.
            QTimer::singleShot(20000, run, &QObject::deleteLater);
        });
        run->showStale(e);
    }
}

void OverlayText::test(const QVariantMap &entry)
{
    const QVariantMap ready = loginFor(entry);
    auto *e = new OverlayEntry(this);
    connect(e, &OverlayEntry::testDone, this, [this, e](bool ok, const QString &text, const QString &message) {
        emit testDone(ok, text, message);
        e->deleteLater();
    });
    e->test(ready);
}
