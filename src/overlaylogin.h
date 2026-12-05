#ifndef OVERLAYLOGIN_H
#define OVERLAYLOGIN_H

#include "recordersecrets.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

// The overlay list is stored without camPass. The camera address and username stay in the list.
// A password saved for this entry is put back. When the entry has none, the recorder login for
// that camera's own address is used. recorderFor names the recorder a channel camera belongs to,
// when that recorder's camera list is already known. An empty recorder leaves the entry unchanged.
inline QString overlayLoginPassword(const QString &configFile, const QString &camera, const QString &user,
                                    const QString &recorderIp = QString())
{
    const QString host = camera.section(QLatin1Char(':'), 0, 0).trimmed();
    if (configFile.isEmpty() || host.isEmpty())
        return QString();
    const QString direct = RecorderSecrets::passwordFor(configFile, host, user);
    if (!direct.isEmpty())
        return direct;
    const QString recorder = recorderIp.section(QLatin1Char(':'), 0, 0).trimmed();
    if (recorder.isEmpty() || recorder == host)
        return QString();
    return RecorderSecrets::passwordFor(configFile, recorder, user);
}

inline int overlayPasswordsPresent(const QString &json)
{
    int count = 0;
    const QJsonArray entries = QJsonDocument::fromJson(json.toUtf8()).object().value(QStringLiteral("entries")).toArray();
    for (const QJsonValue &value : entries) {
        if (!value.toObject().value(QStringLiteral("camPass")).toString().isEmpty())
            ++count;
    }
    return count;
}

// recorderFor may be null. It is called with the camera address, without a port.
inline QString overlayWithLogins(const QString &json, const QString &configFile,
                                 QString (*recorderFor)(const QString &camera) = nullptr)
{
    const QString opened = configFile.isEmpty() ? json : RecorderSecrets::openOverlay(json, configFile);
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(opened.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return opened;
    QJsonObject root = doc.object();
    if (!root.value(QStringLiteral("entries")).isArray())
        return opened;
    QJsonArray entries = root.value(QStringLiteral("entries")).toArray();
    bool changed = false;
    for (int i = 0; i < entries.size(); ++i) {
        if (!entries.at(i).isObject())
            continue;
        QJsonObject entry = entries.at(i).toObject();
        if (!entry.value(QStringLiteral("camPass")).toString().isEmpty())
            continue;
        const QString camera = entry.value(QStringLiteral("camera")).toString();
        const QString host = camera.section(QLatin1Char(':'), 0, 0).trimmed();
        const QString recorder = recorderFor ? recorderFor(host) : QString();
        const QString pass = overlayLoginPassword(configFile, camera, entry.value(QStringLiteral("camUser")).toString(), recorder);
        if (pass.isEmpty())
            continue;
        entry.insert(QStringLiteral("camPass"), pass);
        entries.replace(i, entry);
        changed = true;
    }
    if (!changed)
        return opened;
    root.insert(QStringLiteral("entries"), entries);
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

// Writes a camera password that the list itself did not store. A list that already had it is left alone.
inline void rememberNewOverlayLogins(const QString &opened, const QString &ready, const QString &configFile)
{
    if (configFile.isEmpty() || overlayPasswordsPresent(ready) <= overlayPasswordsPresent(opened))
        return;
    RecorderSecrets::sealOverlay(ready, configFile);
}

#endif
