#ifndef DEVICETALK_H
#define DEVICETALK_H

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QXmlStreamReader>

// What KVision needs from a Hikvision recorder or camera, and the words for a failed check.
// The SDK is the private login (playback, PTZ, status). The web page is HTTP plus Hikvision-CGI.
// RTSP is the live picture. Enhanced SDK (SDK over TLS) is not one of these.

enum class TalkResult {
    Ok,
    Refused,      // the username or password was rejected
    Silent,       // nothing answered, and the recorder's own list was not read
    Off,          // the recorder's list says this service is off
    Unreachable,  // the list says it is on, but that port did not answer
    Cgi           // the web port answered, but Hikvision-CGI did not
};

struct TalkService {
    bool listed = false;
    bool enabled = true;
    int port = 0;
};

struct TalkServices {
    bool read = false;
    TalkService http;
    TalkService sdk;
    TalkService rtsp;
};

struct TalkFacts {
    TalkResult sdk = TalkResult::Silent;
    TalkResult web = TalkResult::Silent;
    TalkResult rtsp = TalkResult::Silent;
    int sdkPort = 8000;
    int httpPort = 80;
    int rtspPort = 554;
    TalkServices services;
};

inline bool rtspServiceAnswered(const QByteArray &bytes)
{
    return bytes.trimmed().startsWith("RTSP/");
}

inline bool isapiDevicePage(const QByteArray &body)
{
    return body.contains("firmwareVersion") || body.contains("deviceName");
}

// The recorder's Network Service list. A protocol with no enabled tag counts as on.
// SDK_OVER_TLS is Enhanced SDK and is ignored.
inline TalkServices parseAdminAccesses(const QString &xml)
{
    TalkServices out;
    QXmlStreamReader reader(xml);
    bool inProtocol = false;
    QString protocol;
    bool sawEnabled = false;
    bool enabled = true;
    int port = 0;

    auto take = [](TalkService &slot, bool sawEnabled, bool enabled, int port) {
        slot.listed = true;
        slot.enabled = sawEnabled ? enabled : true;
        if (port > 0)
            slot.port = port;
    };

    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            const QString name = reader.name().toString();
            if (name == QLatin1String("AdminAccessProtocolList"))
                out.read = true;
            else if (name == QLatin1String("AdminAccessProtocol")) {
                inProtocol = true;
                protocol.clear();
                sawEnabled = false;
                enabled = true;
                port = 0;
            } else if (inProtocol && name == QLatin1String("protocol")) {
                protocol = reader.readElementText().trimmed();
            } else if (inProtocol && name == QLatin1String("enabled")) {
                sawEnabled = true;
                const QString value = reader.readElementText().trimmed();
                enabled = value.compare(QLatin1String("false"), Qt::CaseInsensitive) != 0 && value != QLatin1String("0");
            } else if (inProtocol && (name == QLatin1String("portNo") || name == QLatin1String("port"))) {
                port = reader.readElementText().trimmed().toInt();
            }
        } else if (reader.isEndElement() && reader.name() == QLatin1String("AdminAccessProtocol")) {
            const QString kind = protocol.toUpper();
            if (kind == QLatin1String("HTTP"))
                take(out.http, sawEnabled, enabled, port);
            else if (kind == QLatin1String("SDK") || kind == QLatin1String("DEV_MANAGE"))
                take(out.sdk, sawEnabled, enabled, port);
            else if (kind == QLatin1String("RTSP"))
                take(out.rtsp, sawEnabled, enabled, port);
            inProtocol = false;
        }
    }
    return out;
}

inline void applyListedSwitches(TalkFacts &facts)
{
    if (!facts.services.read)
        return;
    auto use = [](TalkResult &result, const TalkService &service) {
        if (result != TalkResult::Silent)
            return;
        if (!service.listed || !service.enabled)
            result = TalkResult::Off;
        else
            result = TalkResult::Unreachable;
    };
    use(facts.sdk, facts.services.sdk);
    use(facts.web, facts.services.http);
    use(facts.rtsp, facts.services.rtsp);
}

// Empty when the SDK, the web page, and RTSP all answered.
// A service list on the facts is applied here, so a listed switch overrides a silent probe.
inline QString talkCheckWarning(TalkFacts facts)
{
    applyListedSwitches(facts);
    if (facts.sdk == TalkResult::Ok && facts.web == TalkResult::Ok && facts.rtsp == TalkResult::Ok)
        return QString();

    if (facts.sdk == TalkResult::Silent && facts.web == TalkResult::Silent && facts.rtsp == TalkResult::Silent) {
        return QStringLiteral("Nothing answered at this address. Check the address. On the recorder, open Configuration, Network, Advanced Settings, Network Service, and turn on HTTP, SDK Service, and RTSP. Then open Integration Protocol and turn on Enable Hikvision-CGI. Leave Enhanced SDK Service off. That is the encrypted SDK, and KVision does not use it.");
    }

    QStringList lines;
    if (facts.web == TalkResult::Refused && facts.sdk != TalkResult::Ok) {
        lines << QStringLiteral("The recorder refused the username or password. Check both. A refused password is not sent again until KVision is closed and opened.");
    } else if (facts.sdk == TalkResult::Refused && facts.web == TalkResult::Ok) {
        lines << QStringLiteral("The web page accepted the password, but the SDK refused it. On the recorder, allow this user to log in over the SDK.");
    } else if (facts.sdk == TalkResult::Refused) {
        lines << QStringLiteral("The SDK refused the username or password. Check both. A refused password is not sent again until KVision is closed and opened.");
    }

    if (facts.web == TalkResult::Off) {
        lines << QStringLiteral("HTTP is turned off. Under Network Service, turn HTTP on. The port in KVision is %1. Also turn on Enable Hikvision-CGI under Integration Protocol.").arg(facts.httpPort);
    } else if (facts.web == TalkResult::Cgi) {
        lines << QStringLiteral("The web port answered, but Hikvision-CGI is off. Open Configuration, Network, Advanced Settings, Integration Protocol, and turn on Enable Hikvision-CGI.");
    } else if (facts.web == TalkResult::Unreachable) {
        lines << QStringLiteral("HTTP is turned on, but nothing answered on port %1. Check that port. Also turn on Enable Hikvision-CGI under Integration Protocol.").arg(facts.httpPort);
    } else if (facts.web == TalkResult::Silent) {
        lines << QStringLiteral("KVision could not read the web page on port %1. Under Network Service, turn HTTP on. Under Integration Protocol, turn on Enable Hikvision-CGI.").arg(facts.httpPort);
    }

    if (facts.sdk == TalkResult::Off) {
        lines << QStringLiteral("SDK Service is turned off. Under Network Service, turn on SDK Service. The port in KVision is %1. Leave Enhanced SDK Service off. That is the encrypted SDK, and KVision does not use it.").arg(facts.sdkPort);
    } else if (facts.sdk == TalkResult::Unreachable) {
        lines << QStringLiteral("SDK Service is turned on, but nothing answered on port %1. Check that port. Leave Enhanced SDK Service off. KVision uses the ordinary SDK, not the encrypted one.").arg(facts.sdkPort);
    } else if (facts.sdk == TalkResult::Silent && facts.web != TalkResult::Refused) {
        lines << QStringLiteral("Nothing answered on the SDK port %1. Under Network Service, turn on SDK Service. It is usually port 8000. Leave Enhanced SDK Service off. That is the encrypted SDK, and KVision does not use it.").arg(facts.sdkPort);
    }

    if (facts.rtsp == TalkResult::Off) {
        lines << QStringLiteral("RTSP is turned off, so the live picture cannot start. Under Network Service, turn RTSP on. The port in KVision is %1.").arg(facts.rtspPort);
    } else if (facts.rtsp == TalkResult::Unreachable) {
        lines << QStringLiteral("RTSP is turned on, but nothing answered on port %1. Check that port. The live picture uses it.").arg(facts.rtspPort);
    } else if (facts.rtsp == TalkResult::Silent) {
        lines << QStringLiteral("Nothing answered on the RTSP port %1, so the live picture cannot start. Under Network Service, turn RTSP on. The port is usually 554.").arg(facts.rtspPort);
    }

    return lines.join(QStringLiteral("\n\n"));
}

#endif
