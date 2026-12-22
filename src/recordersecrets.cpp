#include "recordersecrets.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QSettings>
#include <QUrl>

namespace {

QString identityKey(const QString &ip, const QString &user, const QString &channel)
{
    return ip + QLatin1Char('\n') + user + QLatin1Char('\n') + channel;
}

// A missing file is no secrets. A file that is present but is not a JSON object
// must not be treated as empty, because a later seal would replace it.
struct SecretsLoad {
    QJsonObject object;
    bool blocked = false;
};

SecretsLoad readSecrets(const QString &path)
{
    SecretsLoad loaded;
    if (!QFile::exists(path))
        return loaded;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        loaded.blocked = true;
        return loaded;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        loaded.blocked = true;
        return loaded;
    }
    loaded.object = doc.object();
    return loaded;
}

QJsonObject secretsObject(const QString &path)
{
    return readSecrets(path).object;
}

bool writeSecrets(const QString &path, const QJsonObject &secrets)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    file.write(QJsonDocument(secrets).toJson(QJsonDocument::Compact));
    if (!file.commit())
        return false;
    if (!QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner))
        return false;
    return true;
}

QString compactJson(const QJsonArray &list)
{
    return QString::fromUtf8(QJsonDocument(list).toJson(QJsonDocument::Compact));
}

// Pull a password or a stream userinfo out of one object. A missing password
// keeps the one already on disk, so sealing an already-sealed list does not
// forget it. An empty password is a deliberate clear.
void sealOne(QJsonObject *obj, QJsonObject *secrets, const QJsonObject &existing, const QString &fallbackIp)
{
    QString ip = obj->value(QStringLiteral("ip")).toString().trimmed();
    if (ip.isEmpty())
        ip = fallbackIp;
    const QString user = obj->value(QStringLiteral("username")).toString();
    const QString channel = obj->contains(QStringLiteral("channelId"))
        ? obj->value(QStringLiteral("channelId")).toVariant().toString()
        : QString();
    const QString key = identityKey(ip, user, channel);
    if (obj->contains(QStringLiteral("password"))) {
        const QString pass = obj->value(QStringLiteral("password")).toString();
        if (pass.isEmpty()) {
            obj->remove(QStringLiteral("password"));
        } else if (ip.isEmpty()) {
            // No address: drop it from the list and do not store it.
            obj->remove(QStringLiteral("password"));
        } else {
            secrets->insert(key, pass);
            obj->remove(QStringLiteral("password"));
        }
    } else if (!ip.isEmpty() && existing.contains(key)) {
        secrets->insert(key, existing.value(key));
    }

    if (obj->contains(QStringLiteral("streamUrl"))) {
        const QString raw = obj->value(QStringLiteral("streamUrl")).toString();
        QUrl url(raw);
        const QString info = url.userInfo();
        url.setUserInfo(QString());
        const QString stripped = url.toString();
        const QString urlKey = QStringLiteral("url\n") + stripped;
        const QString rawKey = QStringLiteral("url\n") + raw;
        // streamUrlSecret marks a sealed URL whose userinfo is already on disk.
        // A saved edit has no userinfo and no marker, which clears the secret.
        // Sealing the sealed list again still has the marker, so it keeps it.
        if (!info.isEmpty()) {
            secrets->insert(urlKey, info);
            obj->insert(QStringLiteral("streamUrl"), stripped);
            obj->insert(QStringLiteral("streamUrlSecret"), true);
        } else if (obj->value(QStringLiteral("streamUrlSecret")).toBool() && existing.contains(urlKey)) {
            secrets->insert(urlKey, existing.value(urlKey));
        } else if (obj->value(QStringLiteral("streamUrlSecret")).toBool() && existing.contains(rawKey)) {
            secrets->insert(rawKey, existing.value(rawKey));
        } else {
            obj->remove(QStringLiteral("streamUrlSecret"));
        }
    }

    if (!obj->contains(QStringLiteral("cameras")) || !obj->value(QStringLiteral("cameras")).isArray())
        return;
    QJsonArray cameras = obj->value(QStringLiteral("cameras")).toArray();
    for (int i = 0; i < cameras.size(); ++i) {
        if (!cameras.at(i).isObject())
            continue;
        QJsonObject camera = cameras.at(i).toObject();
        sealOne(&camera, secrets, existing, ip);
        cameras.replace(i, camera);
    }
    obj->insert(QStringLiteral("cameras"), cameras);
}

void openOne(QJsonObject *obj, const QJsonObject &secrets, const QString &fallbackIp)
{
    QString ip = obj->value(QStringLiteral("ip")).toString().trimmed();
    if (ip.isEmpty())
        ip = fallbackIp;
    const QString user = obj->value(QStringLiteral("username")).toString();
    const QString channel = obj->contains(QStringLiteral("channelId"))
        ? obj->value(QStringLiteral("channelId")).toVariant().toString()
        : QString();
    const QString key = identityKey(ip, user, channel);
    const QString inlinePass = obj->value(QStringLiteral("password")).toString();
    if (inlinePass.isEmpty() && !ip.isEmpty() && secrets.contains(key))
        obj->insert(QStringLiteral("password"), secrets.value(key));

    if (obj->contains(QStringLiteral("streamUrl"))) {
        const QString raw = obj->value(QStringLiteral("streamUrl")).toString();
        QUrl url(raw);
        if (url.userInfo().isEmpty()) {
            QString info = secrets.value(QStringLiteral("url\n") + raw).toString();
            if (info.isEmpty()) {
                QUrl probe(raw);
                probe.setUserInfo(QString());
                info = secrets.value(QStringLiteral("url\n") + probe.toString()).toString();
            }
            if (!info.isEmpty()) {
                url.setUserInfo(info);
                obj->insert(QStringLiteral("streamUrl"), url.toString());
            }
        }
        obj->remove(QStringLiteral("streamUrlSecret"));
    }

    if (!obj->contains(QStringLiteral("cameras")) || !obj->value(QStringLiteral("cameras")).isArray())
        return;
    QJsonArray cameras = obj->value(QStringLiteral("cameras")).toArray();
    for (int i = 0; i < cameras.size(); ++i) {
        if (!cameras.at(i).isObject())
            continue;
        QJsonObject camera = cameras.at(i).toObject();
        openOne(&camera, secrets, ip);
        cameras.replace(i, camera);
    }
    obj->insert(QStringLiteral("cameras"), cameras);
}

} // namespace

QString RecorderSecrets::secretsFileFor(const QString &configFile)
{
    const QFileInfo info(configFile);
    const QString dir = info.absolutePath().isEmpty() ? QDir::currentPath() : info.absolutePath();
    return dir + QStringLiteral("/recorders.secrets");
}

QString RecorderSecrets::passwordFor(const QString &configFile, const QString &ip, const QString &user)
{
    const QString host = ip.trimmed();
    if (configFile.isEmpty() || host.isEmpty())
        return QString();
    const QJsonObject secrets = secretsObject(secretsFileFor(configFile));
    if (!user.isEmpty())
        return secrets.value(identityKey(host, user, QString())).toString();
    const QString prefix = host + QLatin1Char('\n');
    QString found;
    for (auto it = secrets.constBegin(); it != secrets.constEnd(); ++it) {
        if (!it.key().startsWith(prefix))
            continue;
        if (!found.isEmpty())
            return QString();
        found = it.value().toString();
    }
    return found;
}

void RecorderSecrets::fillLogin(const QString &configFile, const QString &ip, QString *user, QString *password)
{
    if (!user || !password || configFile.isEmpty() || ip.trimmed().isEmpty())
        return;
    if (!user->isEmpty() && !password->isEmpty())
        return;
    QSettings settings(configFile, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("Hikvision"));
    const QString stored = settings.value(QStringLiteral("recordersJson"), QStringLiteral("[]")).toString();
    settings.endGroup();
    const QString host = ip.trimmed();
    QString foundUser;
    QString foundPass;
    int matches = 0;
    const QJsonArray list = QJsonDocument::fromJson(openRecorders(stored, configFile).toUtf8()).array();
    for (const QJsonValue &value : list) {
        const QJsonObject obj = value.toObject();
        if (obj.value(QStringLiteral("ip")).toString().trimmed() != host)
            continue;
        const QString savedUser = obj.value(QStringLiteral("username")).toString();
        if (savedUser.isEmpty())
            continue;
        ++matches;
        foundUser = savedUser;
        foundPass = obj.value(QStringLiteral("password")).toString();
    }
    if (matches != 1)
        return;
    if (user->isEmpty())
        *user = foundUser;
    // A typed username that is not this recorder must not receive its password.
    if (password->isEmpty() && *user == foundUser)
        *password = foundPass;
}

QString RecorderSecrets::openRecorders(const QString &stored, const QString &configFile)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(stored.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isArray())
        return stored;
    const QJsonObject secrets = secretsObject(secretsFileFor(configFile));
    QJsonArray list = doc.array();
    for (int i = 0; i < list.size(); ++i) {
        if (!list.at(i).isObject())
            continue;
        QJsonObject obj = list.at(i).toObject();
        openOne(&obj, secrets, QString());
        list.replace(i, obj);
    }
    return compactJson(list);
}

QString RecorderSecrets::sealRecorders(const QString &live, const QString &configFile)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(live.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isArray())
        return live;

    const QString path = secretsFileFor(configFile);
    QLockFile lock(path + QStringLiteral(".lock"));
    lock.setStaleLockTime(30000);
    if (!lock.tryLock(2000))
        return QString();

    const SecretsLoad existingLoad = readSecrets(path);
    if (existingLoad.blocked)
        return QString();
    const QJsonObject existing = existingLoad.object;
    QJsonObject secrets;
    QJsonArray list = doc.array();
    for (int i = 0; i < list.size(); ++i) {
        if (!list.at(i).isObject())
            continue;
        QJsonObject obj = list.at(i).toObject();
        sealOne(&obj, &secrets, existing, QString());
        list.replace(i, obj);
    }
    for (auto it = existing.constBegin(); it != existing.constEnd(); ++it) {
        const QString key = it.key();
        if (key.startsWith(QLatin1String("camlogin\n")) || key.startsWith(QLatin1String("campass\n")))
            secrets.insert(key, it.value());
    }
    if (secrets != existing && !writeSecrets(path, secrets))
        return QString();
    return compactJson(list);
}

namespace {

const QString kCamLoginPrefix = QStringLiteral("camlogin\n");
const QString kCamPassPrefix = QStringLiteral("campass\n");

QString camLoginKey(const QString &ip)
{
    return kCamLoginPrefix + ip.trimmed();
}

QString camPassKey(const QJsonObject &entry)
{
    const int channel = entry.value(QStringLiteral("camChannel")).toInt();
    return QStringLiteral("%1%2|%3|%4")
        .arg(kCamPassPrefix, entry.value(QStringLiteral("camera")).toString().trimmed())
        .arg(channel > 0 ? channel : 1)
        .arg(entry.value(QStringLiteral("slot")).toInt());
}

bool entryHasCamPass(const QJsonObject &entry)
{
    return entry.contains(QStringLiteral("camPass"));
}

void sealEntry(QJsonObject *entry, QJsonObject *secrets)
{
    if (!entryHasCamPass(*entry))
        return;
    const QString pass = entry->value(QStringLiteral("camPass")).toString();
    const QString key = camPassKey(*entry);
    if (pass.isEmpty())
        secrets->remove(key);
    else
        secrets->insert(key, pass);
    entry->remove(QStringLiteral("camPass"));
}

void openEntry(QJsonObject *entry, const QJsonObject &secrets)
{
    if (entry->contains(QStringLiteral("camPass")) && !entry->value(QStringLiteral("camPass")).toString().isEmpty())
        return;
    const QString key = camPassKey(*entry);
    if (!secrets.contains(key))
        return;
    entry->insert(QStringLiteral("camPass"), secrets.value(key));
}

void sealOverlayObject(QJsonObject *obj, QJsonObject *secrets)
{
    if (obj->contains(QStringLiteral("entries")) && obj->value(QStringLiteral("entries")).isArray()) {
        QJsonArray entries = obj->value(QStringLiteral("entries")).toArray();
        for (int i = 0; i < entries.size(); ++i) {
            if (!entries.at(i).isObject())
                continue;
            QJsonObject entry = entries.at(i).toObject();
            sealEntry(&entry, secrets);
            entries.replace(i, entry);
        }
        obj->insert(QStringLiteral("entries"), entries);
    }
    sealEntry(obj, secrets);
}

void openOverlayObject(QJsonObject *obj, const QJsonObject &secrets)
{
    if (obj->contains(QStringLiteral("entries")) && obj->value(QStringLiteral("entries")).isArray()) {
        QJsonArray entries = obj->value(QStringLiteral("entries")).toArray();
        for (int i = 0; i < entries.size(); ++i) {
            if (!entries.at(i).isObject())
                continue;
            QJsonObject entry = entries.at(i).toObject();
            openEntry(&entry, secrets);
            entries.replace(i, entry);
        }
        obj->insert(QStringLiteral("entries"), entries);
    }
    openEntry(obj, secrets);
}

bool jsonHasCamPass(const QJsonValue &value)
{
    if (value.isObject()) {
        const QJsonObject obj = value.toObject();
        if (obj.contains(QStringLiteral("camPass")))
            return true;
        for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
            if (jsonHasCamPass(it.value()))
                return true;
        }
    } else if (value.isArray()) {
        for (const QJsonValue &item : value.toArray()) {
            if (jsonHasCamPass(item))
                return true;
        }
    }
    return false;
}

} // namespace

bool RecorderSecrets::putCameraLogin(const QString &configFile, const QString &ip,
                                     const QString &user, const QString &password)
{
    const QString host = ip.trimmed();
    if (configFile.isEmpty() || host.isEmpty())
        return false;
    const QString path = secretsFileFor(configFile);
    QLockFile lock(path + QStringLiteral(".lock"));
    lock.setStaleLockTime(30000);
    if (!lock.tryLock(2000))
        return false;
    const SecretsLoad loaded = readSecrets(path);
    if (loaded.blocked)
        return false;
    QJsonObject secrets = loaded.object;
    const QString key = camLoginKey(host);
    if (user.isEmpty() && password.isEmpty())
        secrets.remove(key);
    else
        secrets.insert(key, QJsonObject{{QStringLiteral("user"), user}, {QStringLiteral("pass"), password}});
    return writeSecrets(path, secrets);
}

bool RecorderSecrets::takeCameraLogin(const QString &configFile, const QString &ip,
                                      QString *user, QString *password)
{
    if (user)
        user->clear();
    if (password)
        password->clear();
    const QString host = ip.trimmed();
    if (configFile.isEmpty() || host.isEmpty())
        return false;
    const QJsonObject secrets = secretsObject(secretsFileFor(configFile));
    const QJsonValue value = secrets.value(camLoginKey(host));
    if (!value.isObject())
        return false;
    const QJsonObject obj = value.toObject();
    if (user)
        *user = obj.value(QStringLiteral("user")).toString();
    if (password)
        *password = obj.value(QStringLiteral("pass")).toString();
    return !obj.value(QStringLiteral("user")).toString().isEmpty()
        && !obj.value(QStringLiteral("pass")).toString().isEmpty();
}

QString RecorderSecrets::sealOverlay(const QString &liveJson, const QString &configFile)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(liveJson.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return liveJson;
    QJsonObject obj = doc.object();
    if (!jsonHasCamPass(obj))
        return liveJson;
    if (configFile.isEmpty())
        return QString();
    const QString path = secretsFileFor(configFile);
    QLockFile lock(path + QStringLiteral(".lock"));
    lock.setStaleLockTime(30000);
    if (!lock.tryLock(2000))
        return QString();
    const SecretsLoad loaded = readSecrets(path);
    if (loaded.blocked)
        return QString();
    QJsonObject secrets = loaded.object;
    sealOverlayObject(&obj, &secrets);
    if (!writeSecrets(path, secrets))
        return QString();
    return QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

QString RecorderSecrets::openOverlay(const QString &storedJson, const QString &configFile)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(storedJson.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return storedJson;
    QJsonObject obj = doc.object();
    const QJsonObject secrets = secretsObject(secretsFileFor(configFile));
    openOverlayObject(&obj, secrets);
    return QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

namespace {

// A password key, even an empty one, or a stream address that still carries a
// login. The background logger reads this list once a second while a window is
// open. Sealing an already-sealed list only locks the secret file and unlocks it.
bool valueStillHoldsSecret(const QJsonValue &value)
{
    if (value.isObject()) {
        const QJsonObject obj = value.toObject();
        if (obj.contains(QStringLiteral("password")))
            return true;
        if (obj.contains(QStringLiteral("streamUrl"))) {
            const QUrl url(obj.value(QStringLiteral("streamUrl")).toString());
            if (!url.userInfo().isEmpty())
                return true;
        }
        for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
            if (valueStillHoldsSecret(it.value()))
                return true;
        }
    } else if (value.isArray()) {
        for (const QJsonValue &item : value.toArray()) {
            if (valueStillHoldsSecret(item))
                return true;
        }
    }
    return false;
}

} // namespace

QString RecorderSecrets::recordersFromConfig(const QString &configFile)
{
    if (configFile.isEmpty())
        return QStringLiteral("[]");
    QSettings settings(configFile, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("Hikvision"));
    const bool present = settings.contains(QStringLiteral("recordersJson"));
    const QString stored = settings.value(QStringLiteral("recordersJson"), QStringLiteral("[]")).toString();
    settings.endGroup();
    const QString live = openRecorders(stored, configFile);
    // A missing key is not "the user deleted every recorder". Sealing that
    // default would wipe a secret file that belongs to this config directory.
    if (!present)
        return live;
    QJsonParseError parseErr;
    const QJsonDocument storedDoc = QJsonDocument::fromJson(stored.toUtf8(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !storedDoc.isArray() || !valueStillHoldsSecret(storedDoc.array()))
        return live;
    const QString sealed = sealRecorders(live, configFile);
    if (!sealed.isEmpty() && sealed != stored && sealed != live) {
        settings.beginGroup(QStringLiteral("Hikvision"));
        settings.setValue(QStringLiteral("recordersJson"), sealed);
        settings.endGroup();
        settings.sync();
    }
    return live;
}

QString RecorderSecrets::open(const QString &stored, const QString &configFile) const
{
    return openRecorders(stored, configFile);
}

QString RecorderSecrets::seal(const QString &live, const QString &configFile) const
{
    return sealRecorders(live, configFile);
}
