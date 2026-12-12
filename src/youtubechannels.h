#ifndef YOUTUBECHANNELS_H
#define YOUTUBECHANNELS_H

#include "youtube.h"

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVector>

class YouTubeChannels : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList channels READ channels NOTIFY channelsChanged)
    Q_PROPERTY(QVariantList menuChannels READ menuChannels NOTIFY channelsChanged)
    Q_PROPERTY(QStringList groups READ groups NOTIFY channelsChanged)
public:
    explicit YouTubeChannels(const QString &configFile, QObject *parent = nullptr);

    QVariantList channels() const;
    QVariantList menuChannels() const;
    QStringList groups() const;
    Q_INVOKABLE bool isPage(const QString &url) const;
    Q_INVOKABLE bool isDirect(const QString &url) const;
    Q_INVOKABLE bool isVideoSection(const QString &url) const;
    Q_INVOKABLE void setEnabled(const QString &id, bool enabled);
    Q_INVOKABLE QString add(const QString &name, const QString &group, const QString &url);
    Q_INVOKABLE bool remove(const QString &id);

signals:
    void channelsChanged();

private:
    QVariantMap row(const YouTubeChannel &channel) const;
    void load();
    void store() const;

    QString m_configFile;
    QVector<YouTubeChannel> m_channels;
};

#endif
