#include "youtubechannels.h"

#include <QFile>
#include <QSettings>
#include <QUuid>

YouTubeChannels::YouTubeChannels(const QString &configFile, QObject *parent)
    : QObject(parent)
    , m_configFile(configFile)
{
    load();
}

QVariantMap YouTubeChannels::row(const YouTubeChannel &channel) const
{
    QVariantMap map;
    map.insert(QStringLiteral("id"), channel.id);
    map.insert(QStringLiteral("name"), channel.name);
    map.insert(QStringLiteral("group"), channel.group);
    map.insert(QStringLiteral("url"), channel.url);
    map.insert(QStringLiteral("enabled"), channel.enabled);
    map.insert(QStringLiteral("builtin"), channel.builtin);
    map.insert(QStringLiteral("folder"), youtubeMenuFolder(channel));
    map.insert(QStringLiteral("choice"), youtubeMenuChoice(channel));
    return map;
}

QVariantList YouTubeChannels::channels() const
{
    QVariantList list;
    for (const YouTubeChannel &channel : m_channels)
        list.append(row(channel));
    return list;
}

QVariantList YouTubeChannels::menuChannels() const
{
    QVariantList list;
    const QVector<YouTubeChannel> menu = youtubeMenu(m_channels);
    for (const YouTubeChannel &channel : menu)
        list.append(row(channel));
    return list;
}

QStringList YouTubeChannels::groups() const
{
    return youtubeGroups(m_channels);
}

bool YouTubeChannels::isPage(const QString &url) const
{
    return youtubeIsPage(url);
}

bool YouTubeChannels::isDirect(const QString &url) const
{
    return youtubeIsDirectStream(url);
}

bool YouTubeChannels::isVideoSection(const QString &url) const
{
    return youtubeIsVideoSection(url);
}

void YouTubeChannels::setEnabled(const QString &id, bool enabled)
{
    if (!youtubeSetEnabled(m_channels, id, enabled))
        return;
    store();
    emit channelsChanged();
}

QString YouTubeChannels::add(const QString &name, const QString &group, const QString &url)
{
    const QString id = QStringLiteral("u-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString error = youtubeAdd(m_channels, name, group, url, id);
    if (!error.isEmpty())
        return error;
    store();
    emit channelsChanged();
    return {};
}

bool YouTubeChannels::remove(const QString &id)
{
    if (!youtubeRemove(m_channels, id))
        return false;
    store();
    emit channelsChanged();
    return true;
}

void YouTubeChannels::load()
{
    QByteArray json;
    if (!m_configFile.isEmpty() && QFile::exists(m_configFile)) {
        QSettings settings(m_configFile, QSettings::IniFormat);
        settings.beginGroup(QStringLiteral("YouTubeChannels"));
        json = settings.value(QStringLiteral("channels")).toString().toUtf8();
        settings.endGroup();
    }
    m_channels = youtubeApplySaved(json);
}

void YouTubeChannels::store() const
{
    if (m_configFile.isEmpty())
        return;
    QSettings settings(m_configFile, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("YouTubeChannels"));
    settings.setValue(QStringLiteral("channels"), QString::fromUtf8(youtubeSaveJson(m_channels)));
    settings.endGroup();
    settings.sync();
}
