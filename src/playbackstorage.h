#ifndef PLAYBACKSTORAGE_H
#define PLAYBACKSTORAGE_H

#include <QByteArray>
#include <QString>
#include <QXmlStreamReader>

// What a standalone camera answered about where it can keep a recording.
enum class PlaybackStorage {
    Unknown, // the pages did not say; keep searching
    None,    // no SD card and no remote storage
    Present,
    Refused  // the password was refused
};

enum class StorageList {
    Unread,
    Empty,
    Present,
    Refused
};

struct PlaybackDisks {
    StorageList local = StorageList::Unread;
    bool remote = false; // a network disk listed with the cards
};

inline bool playbackAddressEmpty(const QString &address)
{
    const QString text = address.trimmed().toLower();
    return text.isEmpty() || text == QLatin1String("0.0.0.0") || text == QLatin1String("::")
        || text == QLatin1String("0:0:0:0:0:0:0:0");
}

inline bool playbackSlotMissing(const QString &status)
{
    const QString text = status.trimmed().toLower();
    return text == QLatin1String("notexist") || text == QLatin1String("none")
        || text == QLatin1String("null") || text == QLatin1String("nodisk");
}

// A card that is offline and reports no size is an empty slot.
inline bool playbackLocalDisk(const QString &type, const QString &status, int capacity)
{
    const QString kind = type.trimmed().toLower();
    if (kind == QLatin1String("nas") || kind.contains(QLatin1String("cloud")) || kind.contains(QLatin1String("iscsi")))
        return false;
    if (playbackSlotMissing(status))
        return false;
    const QString state = status.trimmed().toLower();
    if ((state.isEmpty() || state == QLatin1String("offline")) && capacity <= 0)
        return false;
    return true;
}

// A remote target is one that has an address, or that the camera says is in use.
inline bool playbackRemoteTarget(const QString &status, const QString &address, const QString &host, const QString &path)
{
    if (playbackSlotMissing(status))
        return false;
    if (!playbackAddressEmpty(address) || !host.trimmed().isEmpty())
        return true;
    const QString state = status.trimmed().toLower();
    if (state == QLatin1String("ok") || state == QLatin1String("idle") || state == QLatin1String("unformatted")
            || state == QLatin1String("error") || state == QLatin1String("formating") || state == QLatin1String("formatting"))
        return true;
    return !path.trimmed().isEmpty() && !state.isEmpty() && state != QLatin1String("offline");
}

inline bool playbackCloudOn(int enabled, const QString &address, const QString &host)
{
    if (enabled == 1)
        return true;
    return !playbackAddressEmpty(address) || !host.trimmed().isEmpty();
}

struct PlaybackSlotFields {
    QString type;
    QString status;
    QString address;
    QString host;
    QString path;
    int capacity = -1;
    int enabled = -1;
};

inline PlaybackSlotFields playbackReadSlot(QXmlStreamReader &xml, const QString &endName)
{
    PlaybackSlotFields slot;
    while (!xml.atEnd()) {
        const QXmlStreamReader::TokenType token = xml.readNext();
        if (token == QXmlStreamReader::EndElement && xml.name() == endName)
            break;
        if (token != QXmlStreamReader::StartElement)
            continue;
        const QString name = xml.name().toString();
        if (name == QLatin1String("hdd") || name == QLatin1String("nas") || name == QLatin1String("CloudStorage"))
            continue;
        const QString text = xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
        if (name == QLatin1String("hddType") || name == QLatin1String("nasType"))
            slot.type = text;
        else if (name == QLatin1String("status"))
            slot.status = text;
        else if (name == QLatin1String("capacity"))
            slot.capacity = text.toInt();
        else if (name == QLatin1String("ipAddress") || name == QLatin1String("ipv6Address"))
            slot.address = text;
        else if (name == QLatin1String("hostName"))
            slot.host = text;
        else if (name == QLatin1String("pathName"))
            slot.path = text;
        else if (name == QLatin1String("enabled") || name == QLatin1String("enable"))
            slot.enabled = (text.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0 || text == QLatin1String("1")) ? 1 : 0;
    }
    return slot;
}

inline bool playbackStatusDocument(const QByteArray &body)
{
    return body.contains("ResponseStatus") && !body.contains("<hdd") && !body.contains("<nas")
        && !body.contains("CloudStorage");
}

inline PlaybackDisks playbackDisks(int httpStatus, const QByteArray &body)
{
    PlaybackDisks disks;
    if (httpStatus == 401) {
        disks.local = StorageList::Refused;
        return disks;
    }
    if (httpStatus != 200 || playbackStatusDocument(body)) {
        disks.local = StorageList::Unread;
        return disks;
    }
    bool sawList = false;
    bool anyLocal = false;
    QXmlStreamReader xml(body);
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement)
            continue;
        const QString name = xml.name().toString();
        if (name == QLatin1String("hddList"))
            sawList = true;
        if (name != QLatin1String("hdd"))
            continue;
        sawList = true;
        const PlaybackSlotFields slot = playbackReadSlot(xml, name);
        const bool network = slot.type.trimmed().compare(QLatin1String("nas"), Qt::CaseInsensitive) == 0;
        if (network) {
            if (playbackRemoteTarget(slot.status, slot.address, slot.host, slot.path))
                disks.remote = true;
        } else if (playbackLocalDisk(slot.type, slot.status, slot.capacity)) {
            anyLocal = true;
        }
    }
    disks.local = !sawList ? StorageList::Unread : (anyLocal ? StorageList::Present : StorageList::Empty);
    return disks;
}

inline StorageList playbackNas(int httpStatus, const QByteArray &body)
{
    if (httpStatus == 401)
        return StorageList::Refused;
    if (httpStatus == 404 || playbackStatusDocument(body))
        return StorageList::Empty;
    if (httpStatus != 200)
        return StorageList::Unread;
    bool saw = false;
    bool any = false;
    QXmlStreamReader xml(body);
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement)
            continue;
        const QString name = xml.name().toString();
        if (name == QLatin1String("nasList"))
            saw = true;
        if (name != QLatin1String("nas"))
            continue;
        saw = true;
        const PlaybackSlotFields slot = playbackReadSlot(xml, name);
        if (playbackRemoteTarget(slot.status, slot.address, slot.host, slot.path))
            any = true;
    }
    if (!saw)
        return StorageList::Unread;
    return any ? StorageList::Present : StorageList::Empty;
}

inline StorageList playbackCloud(int httpStatus, const QByteArray &body)
{
    if (httpStatus == 401)
        return StorageList::Refused;
    if (httpStatus == 404 || playbackStatusDocument(body))
        return StorageList::Empty;
    if (httpStatus != 200 || (!body.contains("CloudStorage") && !body.contains("enabled") && !body.contains("enable")))
        return StorageList::Unread;
    bool saw = false;
    bool any = false;
    QXmlStreamReader xml(body);
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement)
            continue;
        const QString name = xml.name().toString();
        if (name != QLatin1String("CloudStorage"))
            continue;
        saw = true;
        const PlaybackSlotFields slot = playbackReadSlot(xml, name);
        if (playbackCloudOn(slot.enabled, slot.address, slot.host))
            any = true;
    }
    if (!saw)
        return StorageList::Unread;
    return any ? StorageList::Present : StorageList::Empty;
}

inline PlaybackStorage playbackStorageDecision(PlaybackDisks disks, StorageList nas, StorageList cloud)
{
    if (disks.local == StorageList::Refused || nas == StorageList::Refused || cloud == StorageList::Refused)
        return PlaybackStorage::Refused;
    if (disks.local == StorageList::Present || disks.remote || nas == StorageList::Present || cloud == StorageList::Present)
        return PlaybackStorage::Present;
    if (disks.local == StorageList::Empty && nas == StorageList::Empty && cloud == StorageList::Empty)
        return PlaybackStorage::None;
    return PlaybackStorage::Unknown;
}

#endif
