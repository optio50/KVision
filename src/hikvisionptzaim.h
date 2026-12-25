#ifndef HIKVISIONPTZAIM_H
#define HIKVISIONPTZAIM_H

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QVariant>
#include <QVariantList>
#include <QVector>
#include <functional>
#include <algorithm>

// A channel that can pan and tilt answers the PTZ capabilities page. A fixed camera refuses that page.
// Hikvision spells the root tag "PTZChanelCap".
inline bool ptzCapabilitiesMove(int httpCode, const QString &xml)
{
    if (httpCode != 200)
        return false;
    return xml.contains(QLatin1String("PTZChanelCap"))
        || xml.contains(QLatin1String("AbsolutePanTiltPositionSpace"));
}

// Home is preset 1. Presets 33 and above are commands. Preset 34 is the factory origin and cannot store a view.
inline int ptzHomePreset()
{
    return 1;
}

inline bool ptzPresetStoresAView(int preset)
{
    return preset >= 1 && preset <= 32;
}

// Presets 1 to 30 that the camera says are stored. A name is shown when the camera has one.
// A blank name, or a name that is only the number, is shown as the number. Disabled slots and
// presets above 30 are left out. The list is lowest number first, and never longer than limit.
inline QVariantList ptzPresetChoices(const QString &xml, int limit = 30)
{
    QVariantList out;
    if (limit <= 0 || xml.isEmpty())
        return out;
    auto tagText = [](const QString &block, const QString &tag) {
        const QString open = QStringLiteral("<%1>").arg(tag);
        const QString close = QStringLiteral("</%1>").arg(tag);
        const int at = block.indexOf(open, 0, Qt::CaseInsensitive);
        if (at < 0)
            return QString();
        const int from = at + open.size();
        const int end = block.indexOf(close, from, Qt::CaseInsensitive);
        if (end < 0)
            return QString();
        return block.mid(from, end - from).trimmed();
    };
    struct Row {
        int id = 0;
        QString label;
    };
    QVector<Row> rows;
    int from = 0;
    while (rows.size() < 256) {
        const int start = xml.indexOf(QLatin1String("<PTZPreset"), from, Qt::CaseInsensitive);
        if (start < 0)
            break;
        const int end = xml.indexOf(QLatin1String("</PTZPreset>"), start, Qt::CaseInsensitive);
        if (end < 0)
            break;
        const QString block = xml.mid(start, end - start);
        from = end + 12;
        const QString enabled = tagText(block, QStringLiteral("enabled"));
        if (enabled.compare(QLatin1String("false"), Qt::CaseInsensitive) == 0)
            continue;
        bool ok = false;
        const int id = tagText(block, QStringLiteral("id")).toInt(&ok);
        if (!ok || id < 1 || id > 30)
            continue;
        QString name = tagText(block, QStringLiteral("presetName"));
        name.replace(QLatin1String("&amp;"), QLatin1String("&"));
        name.replace(QLatin1String("&lt;"), QLatin1String("<"));
        name.replace(QLatin1String("&gt;"), QLatin1String(">"));
        name.replace(QLatin1String("&quot;"), QLatin1String("\""));
        name.replace(QLatin1String("&apos;"), QLatin1String("'"));
        Row row;
        row.id = id;
        row.label = name.isEmpty() || name == QString::number(id) ? QString::number(id) : name;
        rows.append(row);
    }
    std::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) { return a.id < b.id; });
    if (rows.size() > limit)
        rows.resize(limit);
    out.reserve(rows.size());
    for (const Row &row : rows) {
        QVariantMap choice;
        choice.insert(QStringLiteral("id"), row.id);
        choice.insert(QStringLiteral("label"), row.label);
        out.append(choice);
    }
    return out;
}

// The previous or next stored preset. direction -1 is previous and +1 is next.
// The list is lowest number first. From the last, next is the first. From the first, previous is the last.
// A current number that is not stored still moves: next is the first stored number above it, or the first
// when none is above, and previous is the last stored number below it, or the last when none is below.
// currentId 0 starts at the first for next and the last for previous. An empty list returns an empty map.
inline QVariantMap ptzPresetNeighbor(const QVariantList &presets, int currentId, int direction)
{
    if (presets.isEmpty() || (direction != -1 && direction != 1))
        return QVariantMap();
    const int count = presets.size();
    int index = -1;
    for (int i = 0; i < count; ++i) {
        if (presets.at(i).toMap().value(QStringLiteral("id")).toInt() == currentId) {
            index = i;
            break;
        }
    }
    int pick = 0;
    if (index >= 0) {
        pick = index + direction;
        if (pick < 0)
            pick = count - 1;
        else if (pick >= count)
            pick = 0;
    } else if (direction > 0) {
        pick = 0;
        for (int i = 0; i < count; ++i) {
            if (presets.at(i).toMap().value(QStringLiteral("id")).toInt() > currentId) {
                pick = i;
                break;
            }
        }
    } else {
        pick = count - 1;
        for (int i = count - 1; i >= 0; --i) {
            if (presets.at(i).toMap().value(QStringLiteral("id")).toInt() < currentId) {
                pick = i;
                break;
            }
        }
    }
    return presets.at(pick).toMap();
}

// A preset name the camera will accept. A blank name is the number. Longer names are cut to the limit.
inline int ptzPresetNameLimit()
{
    return 20;
}

inline QString ptzPresetName(const QString &typed, int presetId)
{
    QString name = typed;
    name.replace(QLatin1Char('\n'), QLatin1Char(' '));
    name.replace(QLatin1Char('\r'), QLatin1Char(' '));
    name = name.trimmed();
    if (name.isEmpty()) {
        if (presetId <= 0)
            return QString();
        name = QString::number(presetId);
    }
    if (name.size() > ptzPresetNameLimit())
        name.truncate(ptzPresetNameLimit());
    return name;
}

inline QString ptzPresetXmlEscape(const QString &text)
{
    QString out = text;
    out.replace(QLatin1String("&"), QLatin1String("&amp;"));
    out.replace(QLatin1String("<"), QLatin1String("&lt;"));
    out.replace(QLatin1String(">"), QLatin1String("&gt;"));
    out.replace(QLatin1String("\""), QLatin1String("&quot;"));
    out.replace(QLatin1String("'"), QLatin1String("&apos;"));
    return out;
}

// The document that stores the current view under this name. A camera answer that already has a name
// keeps every other field and only the name changes. Otherwise this is a new preset document.
inline QByteArray ptzPresetNamedXml(const QString &existing, int presetId, const QString &name)
{
    const QString escaped = ptzPresetXmlEscape(name);
    QString xml = existing;
    const int open = xml.indexOf(QLatin1String("<presetName"), 0, Qt::CaseInsensitive);
    if (open >= 0) {
        const int content = xml.indexOf(QLatin1Char('>'), open);
        const int close = xml.indexOf(QLatin1String("</presetName>"), content < 0 ? open : content + 1, Qt::CaseInsensitive);
        if (content >= 0 && close > content)
            return (xml.left(content + 1) + escaped + xml.mid(close)).toUtf8();
    }
    const QString tag = QStringLiteral("<presetName>%1</presetName>").arg(escaped);
    const int end = xml.indexOf(QLatin1String("</PTZPreset>"), 0, Qt::CaseInsensitive);
    if (end >= 0) {
        xml.insert(end, tag);
        return xml.toUtf8();
    }
    return QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?><PTZPreset><enabled>true</enabled><id>%1</id>%2</PTZPreset>")
        .arg(presetId)
        .arg(tag)
        .toUtf8();
}

// "Point the camera here" for a two-lens PTZ camera (a close-up PTZ lens plus a fixed wide lens).
// A box drawn on the wide lens's picture is sent to the camera's 3D positioning call
//   PUT /ISAPI/PTZCtrl/channels/<wide lens>/position3D
// and the camera turns and zooms the PTZ lens to it. Checked on a real camera:
//  * both axes run 0 to 255; the vertical axis starts at the BOTTOM of the picture, the horizontal at the left;
//  * the call goes to the channel of the lens the box was drawn on (the camera's own channel number, not the recorder's). On the wide lens of
//    a two-lens PTZ it aims the close-up lens (tested). On the close-up lens it re-centers and zooms that lens (tested on a two-lens PTZ).
// Nothing is stored on the camera. A refused login is never retried: a wrong password can lock a camera.
class HikvisionPtzAim : public QObject
{
    Q_OBJECT

public:
    explicit HikvisionPtzAim(QObject *parent = nullptr);

    // Asks the camera whether this channel can take a drawn box: its PTZ capabilities list isSupportPosition3D. wide says it is the wide
    // lens of a two-lens PTZ, which also lists isSupportManualTrack (the close-up lens and a single-lens PTZ list only the first).
    // Answers with lensChecked().
    Q_INVOKABLE void checkWideLens(const QString &ip, int httpPort, const QString &user, const QString &pass, int channel);

    // Sends one box. x1..y2 are fractions (0 to 1) of the picture the box was drawn on, with the origin at its top left.
    // Answers with aimResult().
    Q_INVOKABLE void aimAt(const QString &ip, int httpPort, const QString &user, const QString &pass, int channel,
                           double x1, double y1, double x2, double y2);

    // Preset 1. The center of the PTZ pad calls this. Save it with the pad's Save button.
    Q_INVOKABLE int homePreset() const { return ptzHomePreset(); }

    // Previous (direction -1) or next (direction +1) preset in a list from listPresets().
    Q_INVOKABLE QVariantMap presetNeighbor(const QVariantList &presets, int currentId, int direction) const
    {
        return ptzPresetNeighbor(presets, currentId, direction);
    }

    // Reads the presets stored on this camera channel. Answers with presetsListed().
    Q_INVOKABLE void listPresets(const QString &ip, int httpPort, const QString &user, const QString &pass, int channel);

    // How long a preset name may be.
    Q_INVOKABLE int presetNameLimit() const { return ptzPresetNameLimit(); }

    // Stores the current view as this preset, with this name. A blank name is the number. Answers with presetSaved().
    Q_INVOKABLE void namePreset(const QString &ip, int httpPort, const QString &user, const QString &pass, int channel,
                                int presetId, const QString &name);

signals:
    // ok is true when this channel offers 3D positioning; wide is true when it is the wide lens of a two-lens PTZ (a box then picks a spot in
    // the whole scene), false for a close-up or single-lens PTZ (a box re-centers and zooms on what that lens shows). message says why not.
    // moves is true when this channel can pan and tilt. A fixed camera, and a camera that does not answer, leave it false.
    void lensChecked(const QString &ip, int channel, bool ok, bool wide, const QString &message, bool moves);
    void aimResult(const QString &ip, bool ok, const QString &message);
    // presets is empty when none are stored or the camera could not be read. message says why the list is empty.
    void presetsListed(const QString &ip, int channel, const QVariantList &presets, const QString &message);
    // ok is true when the camera stored the view and the name. name is the name that was stored.
    void presetSaved(const QString &ip, int channel, int presetId, bool ok, const QString &name);

private:
    using Done = std::function<void(int code, const QByteArray &body)>;
    void request(const QString &method, const QString &url, const QString &user, const QString &pass,
                 const QByteArray &body, const Done &done);
};

#endif // HIKVISIONPTZAIM_H
