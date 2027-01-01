#ifndef PHONELAYOUT_H
#define PHONELAYOUT_H

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSize>
#include <QVariantMap>
#include <QVector>

// The phone asks this KVision, by the address it connected to, for layouts in this group only.
inline QString phoneLayoutGroupName()
{
    return QStringLiteral("Phone / Tablet");
}

inline int phoneLayoutPort()
{
    return 8787;
}

inline QSize phonePictureSize()
{
    return QSize(1280, 720);
}

inline int phonePictureFps()
{
    return 8;
}

struct PhoneDriCard {
    QString node;
    QString vendor;
};

// The render node whose vendor is Intel. A display card is not selected by its device id.
inline QString phoneIntelRenderNode(const QVector<PhoneDriCard> &cards)
{
    for (const PhoneDriCard &card : cards) {
        const QString vendor = card.vendor.trimmed().toLower();
        if (vendor != QLatin1String("0x8086"))
            continue;
        if (!card.node.startsWith(QStringLiteral("/dev/dri/renderD")))
            continue;
        return card.node;
    }
    return QString();
}

inline QString phoneIntelRenderNodeOnThisMachine()
{
    QDir dir(QStringLiteral("/sys/class/drm"));
    QVector<PhoneDriCard> cards;
    const QStringList names = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &name : names) {
        if (!name.startsWith(QLatin1String("renderD")))
            continue;
        QFile vendorFile(dir.filePath(name + QStringLiteral("/device/vendor")));
        if (!vendorFile.open(QIODevice::ReadOnly))
            continue;
        PhoneDriCard card;
        card.node = QStringLiteral("/dev/dri/") + name;
        card.vendor = QString::fromLatin1(vendorFile.readAll());
        if (!QFile::exists(card.node))
            continue;
        cards.append(card);
    }
    return phoneIntelRenderNode(cards);
}

struct PhoneLayoutRow {
    QString uid;
    QString name;
    QString group;
    int columns = 0;
    int rows = 0;
    bool visible = true;
    bool scratch = false;
    bool onScreen = false;
};

// Saved layout ids are twelve letters or digits. Anything else is not a watch address.
inline bool phoneUidOk(const QString &uid)
{
    if (uid.isEmpty() || uid.size() > 32)
        return false;
    for (const QChar c : uid) {
        const ushort u = c.unicode();
        const bool digit = u >= '0' && u <= '9';
        const bool lower = u >= 'a' && u <= 'z';
        if (!digit && !lower)
            return false;
    }
    return true;
}

inline bool phoneLayoutOffered(const PhoneLayoutRow &row)
{
    if (row.scratch || !row.visible)
        return false;
    if (!phoneUidOk(row.uid))
        return false;
    return row.group.trimmed() == phoneLayoutGroupName();
}

inline bool phonePeerIsLan(const QHostAddress &addr)
{
    bool ok = false;
    const quint32 ip = addr.toIPv4Address(&ok);
    if (!ok)
        return false;
    const int a = (ip >> 24) & 0xff;
    const int b = (ip >> 16) & 0xff;
    if (a == 127 || a == 10)
        return true;
    if (a == 192 && b == 168)
        return true;
    if (a == 172 && b >= 16 && b <= 31)
        return true;
    return false;
}

// onScreen follows the layout on this session. A url in the map is not a field.
inline PhoneLayoutRow phoneLayoutRowFromMap(const QVariantMap &map, const QString &currentUid)
{
    PhoneLayoutRow row;
    row.uid = map.value(QStringLiteral("uid")).toString().trimmed();
    row.name = map.value(QStringLiteral("name")).toString();
    row.group = map.value(QStringLiteral("group")).toString();
    row.columns = map.value(QStringLiteral("columns")).toInt();
    row.rows = map.value(QStringLiteral("rows")).toInt();
    if (map.contains(QStringLiteral("visible")))
        row.visible = map.value(QStringLiteral("visible")).toBool();
    row.scratch = map.value(QStringLiteral("scratch")).toBool();
    row.onScreen = !row.uid.isEmpty() && row.uid == currentUid.trimmed();
    return row;
}

inline QByteArray phoneLayoutJson(const QVector<PhoneLayoutRow> &rows)
{
    QJsonArray list;
    for (const PhoneLayoutRow &row : rows) {
        if (!phoneLayoutOffered(row))
            continue;
        QJsonObject obj;
        obj.insert(QStringLiteral("uid"), row.uid);
        obj.insert(QStringLiteral("name"), row.name);
        obj.insert(QStringLiteral("columns"), row.columns);
        obj.insert(QStringLiteral("rows"), row.rows);
        obj.insert(QStringLiteral("onScreen"), row.onScreen);
        list.append(obj);
    }
    return QJsonDocument(list).toJson(QJsonDocument::Compact);
}

inline QString phoneHtmlEscape(const QString &text)
{
    QString out;
    out.reserve(text.size());
    for (const QChar c : text) {
        if (c == QLatin1Char('&'))
            out += QStringLiteral("&amp;");
        else if (c == QLatin1Char('<'))
            out += QStringLiteral("&lt;");
        else if (c == QLatin1Char('>'))
            out += QStringLiteral("&gt;");
        else if (c == QLatin1Char('"'))
            out += QStringLiteral("&quot;");
        else
            out += c;
    }
    return out;
}

inline QString phonePage(const QVector<PhoneLayoutRow> &rows)
{
    QString list;
    for (const PhoneLayoutRow &row : rows) {
        if (!phoneLayoutOffered(row))
            continue;
        QString label = row.name.trimmed();
        if (label.isEmpty())
            label = QStringLiteral("Layout");
        label = phoneHtmlEscape(label);
        list += QStringLiteral("<div class=\"row\"><div>");
        list += label;
        list += QStringLiteral("</div><div class=\"quiet\">");
        list += QString::number(row.columns);
        list += QStringLiteral(" × ");
        list += QString::number(row.rows);
        list += QStringLiteral("</div><div class=\"quiet\">");
        list += row.onScreen ? QStringLiteral("On the screen") : QStringLiteral("Not on the screen");
        list += QStringLiteral("</div><button type=\"button\" onclick=\"play('");
        list += row.uid;
        list += QStringLiteral("')\">Play</button></div>");
    }
    if (list.isEmpty()) {
        list = QStringLiteral("<p class=\"quiet\">No layouts are in the group Phone / Tablet.</p>");
    }

    return QStringLiteral(
               "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
               "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
               "<title>KVision</title><style>"
               "body{margin:0;background:#10161c;color:#e8eef2;font:18px sans-serif;}"
               "main{padding:16px;max-width:40rem;}"
               "h1{font-size:1.25rem;}"
               "button{font:inherit;background:#00f5d4;color:#10161c;border:0;border-radius:8px;padding:12px 20px;}"
               ".row{padding:12px 0;border-bottom:1px solid #2a3540;}"
               ".quiet{color:#8898a6;}"
               "video{width:100%;background:#000;margin:12px 0;}"
               "</style></head><body><main>"
               "<h1>Phone / Tablet</h1>"
               "<p class=\"quiet\">This KVision. Play any layout in this group. The wall stays as it is.</p>"
               "<div id=\"stage\"><video id=\"picture\" controls autoplay muted playsinline></video></div>"
               "<p class=\"quiet\">Pinch the picture to zoom. Tap twice to fit it again.</p>"
               "<p id=\"note\"></p><div id=\"list\">")
        + list
        + QStringLiteral(
               "</div></main><script>"
               "var phoneScale=1,phoneX=0,phoneY=0,phoneGen=0,phoneAbort=null,phoneDist=0,phoneBase=1,phoneMoved=false,phoneTapAt=0;"
               "var phonePts={};"
               "function phoneApply(){var v=document.getElementById('picture');"
               "var stage=document.getElementById('stage');"
               "if(phoneScale<=1){v.controls=true;v.style.position='';v.style.left='';v.style.top='';v.style.width='';v.style.height='';"
               "stage.style.position='';stage.style.overflow='';stage.style.height='';return;}"
               "v.controls=false;"
               "if(!stage.style.height){var base=v.clientHeight||Math.round(stage.clientWidth*9/16);stage.style.height=base+'px';}"
               "stage.style.position='relative';stage.style.overflow='hidden';"
               "var w=stage.clientWidth,h=stage.clientHeight;"
               "v.style.position='absolute';"
               "v.style.width=(w*phoneScale)+'px';"
               "v.style.height=(h*phoneScale)+'px';"
               "v.style.left=phoneX+'px';v.style.top=phoneY+'px';}"
               "function phoneFit(){var stage=document.getElementById('stage');"
               "var w=stage.clientWidth,h=stage.clientHeight,vw=w*phoneScale,vh=h*phoneScale;"
               "if(phoneScale<=1){phoneX=0;phoneY=0;return;}"
               "if(phoneX>0)phoneX=0;if(phoneY>0)phoneY=0;"
               "if(phoneX<w-vw)phoneX=w-vw;if(phoneY<h-vh)phoneY=h-vh;}"
               "function phoneReset(){phoneScale=1;phoneX=0;phoneY=0;phoneApply();}"
               "function phoneSpan(a,b){var dx=a.x-b.x,dy=a.y-b.y;var d=Math.sqrt(dx*dx+dy*dy);return d||1;}"
               "function phonePinch(next,px,py){if(next<1)next=1;if(next>8)next=8;"
               "var ratio=phoneScale?next/phoneScale:1;"
               "phoneX=px-(px-phoneX)*ratio;phoneY=py-(py-phoneY)*ratio;phoneScale=next;phoneFit();phoneApply();}"
               "function play(uid){"
               "phoneReset();"
               "var gen=++phoneGen;"
               "if(phoneAbort){try{phoneAbort.abort();}catch(err){}}"
               "phoneAbort=null;"
               "var note=document.getElementById('note');"
               "var video=document.getElementById('picture');"
               "var mime='video/mp4; codecs=\"avc1.640028\"';"
               "var vlc='Leave this page, then open http://'+location.host+'/watch/'+uid+' in VLC.';"
               "if(!window.MediaSource||!MediaSource.isTypeSupported(mime)){note.textContent=vlc;return;}"
               "note.textContent='Starting the picture…';"
               "var media=new MediaSource();"
               "media.addEventListener('sourceopen',function(){"
               "if(gen!==phoneGen)return;"
               "var sb;try{sb=media.addSourceBuffer(mime);}catch(e){note.textContent=vlc;return;}"
               "var queue=[];"
               "function pump(){if(gen!==phoneGen||!sb||sb.updating||!queue.length)return;"
               "try{sb.appendBuffer(queue.shift());}catch(e){if(gen===phoneGen)note.textContent=vlc;}}"
               "sb.addEventListener('updateend',function(){"
               "if(gen!==phoneGen)return;"
               "if(video.buffered.length&&video.currentTime>2){"
               "var start=video.buffered.start(0);var end=video.currentTime-1;"
               "if(end>start&&!sb.updating){try{sb.remove(start,end);return;}catch(e){}}}"
               "pump();});"
               "var opts={cache:'no-store'};"
               "if(window.AbortController){phoneAbort=new AbortController();opts.signal=phoneAbort.signal;}"
               "fetch('/watch/'+uid,opts).then(function(res){"
               "if(gen!==phoneGen)return;"
               "if(!res.ok){return res.text().then(function(t){if(gen===phoneGen)note.textContent=t||'The picture could not be started.';});}"
               "note.textContent='';"
               "if(!res.body||!res.body.getReader){note.textContent=vlc;return;}"
               "var reader=res.body.getReader();"
               "function read(){reader.read().then(function(part){"
               "if(gen!==phoneGen||part.done)return;"
               "var bytes=part.value;"
               "queue.push(bytes.buffer.slice(bytes.byteOffset,bytes.byteOffset+bytes.byteLength));"
               "pump();var started=video.play();if(started&&started.catch)started.catch(function(){});"
               "read();}).catch(function(err){if(gen!==phoneGen)return;if(err&&err.name==='AbortError')return;"
               "note.textContent='The picture stopped.';});}"
               "read();"
               "}).catch(function(err){if(gen!==phoneGen)return;if(err&&err.name==='AbortError')return;"
               "note.textContent='The picture could not be started.';});"
               "});"
               "video.src=URL.createObjectURL(media);"
               "video.muted=true;"
               "video.playsInline=true;"
               "var started=video.play();if(started&&started.catch)started.catch(function(){});"
               "}"
               "var stage=document.getElementById('stage');"
               "stage.addEventListener('touchstart',function(e){if(e.touches.length>=2||phoneScale>1)e.preventDefault();phoneMoved=false;"
               "for(var i=0;i<e.changedTouches.length;i++){var t=e.changedTouches[i];phonePts[t.identifier]={x:t.clientX,y:t.clientY};}"
               "var ids=Object.keys(phonePts);"
               "if(ids.length>=2){phoneDist=phoneSpan(phonePts[ids[0]],phonePts[ids[1]]);phoneBase=phoneScale;}"
               "},{passive:false});"
               "stage.addEventListener('touchmove',function(e){if(e.touches.length>=2||phoneScale>1)e.preventDefault();"
               "var ids=Object.keys(phonePts);var only=ids.length===1?ids[0]:'';var dx=0,dy=0;"
               "for(var i=0;i<e.changedTouches.length;i++){var t=e.changedTouches[i];var prev=phonePts[t.identifier];"
               "if(!prev)continue;if(Math.abs(t.clientX-prev.x)>8||Math.abs(t.clientY-prev.y)>8)phoneMoved=true;"
               "if(String(t.identifier)===String(only)){dx=t.clientX-prev.x;dy=t.clientY-prev.y;}"
               "phonePts[t.identifier]={x:t.clientX,y:t.clientY};}"
               "ids=Object.keys(phonePts);"
               "if(ids.length>=2&&phoneDist){var a=phonePts[ids[0]],b=phonePts[ids[1]];var rect=stage.getBoundingClientRect();"
               "phonePinch(phoneBase*(phoneSpan(a,b)/phoneDist),(a.x+b.x)/2-rect.left,(a.y+b.y)/2-rect.top);}"
               "else if(only&&phoneScale>1){phoneX+=dx;phoneY+=dy;phoneFit();phoneApply();}"
               "},{passive:false});"
               "stage.addEventListener('touchend',function(e){if(phoneScale>1)e.preventDefault();"
               "for(var i=0;i<e.changedTouches.length;i++)delete phonePts[e.changedTouches[i].identifier];"
               "if(Object.keys(phonePts).length<2)phoneDist=0;"
               "if(Object.keys(phonePts).length===0&&!phoneMoved){var now=Date.now();"
               "if(now-phoneTapAt<300){phoneReset();phoneTapAt=0;}else phoneTapAt=now;}"
               "},{passive:false});"
               "stage.addEventListener('touchcancel',function(e){"
               "for(var i=0;i<e.changedTouches.length;i++)delete phonePts[e.changedTouches[i].identifier];phoneDist=0;},{passive:false});"
               "stage.addEventListener('wheel',function(e){e.preventDefault();var rect=stage.getBoundingClientRect();"
               "var factor=e.deltaY<0?1.12:1/1.12;"
               "phonePinch(phoneScale*factor,e.clientX-rect.left,e.clientY-rect.top);},{passive:false});"
               "</script></body></html>");
}

struct PhoneHttpRequest {
    QString method;
    QString path;
};

inline PhoneHttpRequest phoneParseRequest(const QByteArray &header)
{
    PhoneHttpRequest req;
    const int lineEnd = header.indexOf("\r\n");
    const QByteArray line = lineEnd < 0 ? header : header.left(lineEnd);
    const int sp1 = line.indexOf(' ');
    if (sp1 <= 0)
        return req;
    const int sp2 = line.indexOf(' ', sp1 + 1);
    req.method = QString::fromLatin1(line.left(sp1));
    QByteArray target = sp2 < 0 ? line.mid(sp1 + 1) : line.mid(sp1 + 1, sp2 - sp1 - 1);
    const int query = target.indexOf('?');
    if (query >= 0)
        target.truncate(query);
    req.path = QString::fromUtf8(target);
    return req;
}

struct PhoneHttpReply {
    int status = 404;
    QByteArray reason;
    QByteArray contentType;
    QByteArray body;
    bool stream = false;
    QString streamUid;
};

inline PhoneHttpReply phonePlain(int status, const QByteArray &reason, const QString &text)
{
    PhoneHttpReply reply;
    reply.status = status;
    reply.reason = reason;
    reply.contentType = QByteArrayLiteral("text/plain; charset=utf-8");
    reply.body = text.toUtf8();
    return reply;
}

inline QByteArray phoneHttpMessage(const PhoneHttpReply &reply)
{
    if (reply.stream)
        return QByteArray();
    QByteArray msg;
    msg += "HTTP/1.1 " + QByteArray::number(reply.status) + " " + reply.reason + "\r\n";
    msg += "Content-Type: " + reply.contentType + "\r\n";
    msg += "Content-Length: " + QByteArray::number(reply.body.size()) + "\r\n";
    msg += "Cache-Control: no-store\r\nConnection: close\r\n\r\n";
    msg += reply.body;
    return msg;
}

inline const PhoneLayoutRow *phoneFindOffered(const QVector<PhoneLayoutRow> &rows, const QString &uid)
{
    for (const PhoneLayoutRow &row : rows) {
        if (row.uid == uid && phoneLayoutOffered(row))
            return &row;
    }
    return nullptr;
}

inline PhoneHttpReply phoneHttpReply(const QString &method, const QString &target, bool peerIsLan,
                                      const QVector<PhoneLayoutRow> &rows)
{
    if (!peerIsLan)
        return phonePlain(403, "Forbidden", QString());

    const int query = target.indexOf(QLatin1Char('?'));
    const QString path = query < 0 ? target : target.left(query);
    if (method != QLatin1String("GET"))
        return phonePlain(405, "Method Not Allowed", QStringLiteral("Not found."));

    if (path == QLatin1String("/") || path == QLatin1String("/index.html")) {
        PhoneHttpReply reply;
        reply.status = 200;
        reply.reason = "OK";
        reply.contentType = QByteArrayLiteral("text/html; charset=utf-8");
        reply.body = phonePage(rows).toUtf8();
        return reply;
    }
    if (path == QLatin1String("/layouts")) {
        PhoneHttpReply reply;
        reply.status = 200;
        reply.reason = "OK";
        reply.contentType = QByteArrayLiteral("application/json; charset=utf-8");
        reply.body = phoneLayoutJson(rows);
        return reply;
    }
    if (path.startsWith(QLatin1String("/watch/"))) {
        const QString uid = path.mid(7);
        if (!phoneUidOk(uid))
            return phonePlain(404, "Not Found", QStringLiteral("Not found."));
        const PhoneLayoutRow *row = phoneFindOffered(rows, uid);
        if (!row)
            return phonePlain(404, "Not Found", QStringLiteral("That layout is not in Phone / Tablet."));
        // Any layout in the group can be played. A later Play replaces the phone that is already watching.
        PhoneHttpReply reply;
        reply.status = 200;
        reply.reason = "OK";
        reply.stream = true;
        reply.streamUid = uid;
        return reply;
    }
    return phonePlain(404, "Not Found", QStringLiteral("Not found."));
}

// 1 when the Intel chip wrote a movie header, 0 when this computer has no Intel render node, -1 when encode failed.
int phoneEncodeProbe();

#endif
