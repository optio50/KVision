import QtQuick 2.11
import QtMultimedia 5.11
import CCTV_Viewer.Multimedia 1.0
import CCTV_Viewer.Hikvision 1.0
import CCTV_Viewer.Core 1.0

// A small live picture of the camera selected on the archive screen. The archive player keeps the recording.
Item {
    id: pip

    property int corner: 0
    property bool hiddenByUser: false
    property bool hardwareRejected: false
    property int streamSuffix: 2

    readonly property var cam: {
        var list = playbackWindow.activePlayersList;
        var i = playbackWindow.selectedPlayerIndex;
        if (!list || i < 0 || i >= list.length)
            return null;
        var row = list[i];
        return row && row.ip ? row : null;
    }

    readonly property string recorderIp: cam ? String(cam.ip) : ""
    readonly property int channelId: cam ? (parseInt(cam.channelId) || 1) : 1
    readonly property string wantedUrl: (hiddenByUser || recorderIp === "") ? "" : liveUrl()

    width: 196
    height: 110
    visible: recorderIp !== ""

    function liveUrl() {
        var creds = "";
        if (cam && cam.username) {
            creds = encodeURIComponent(cam.username);
            if (cam.password)
                creds += ":" + encodeURIComponent(cam.password);
            creds += "@";
        }
        var port = cam && cam.rtspPort ? cam.rtspPort : 554;
        var id = channelId * 100 + streamSuffix;
        return "rtsp://" + creds + recorderIp + ":" + port + "/Streaming/Channels/" + id;
    }

    function noteChannelXml(ip, xml) {
        if (!ip || ip !== recorderIp || !xml)
            return;
        var matches = String(xml).match(/<id>(\d+)<\/id>/g) || [];
        var sub = 0;
        var main = 0;
        for (var i = 0; i < matches.length; ++i) {
            var id = parseInt(matches[i].replace(/[^0-9]/g, ""));
            if (Math.floor(id / 100) !== channelId)
                continue;
            if (id % 100 === 2)
                sub = id;
            else if (id % 100 === 1)
                main = id;
        }
        var suffix = sub ? (sub % 100) : (main ? (main % 100) : 2);
        if (suffix !== streamSuffix)
            streamSuffix = suffix;
    }

    onRecorderIpChanged: {
        streamSuffix = 2;
        hardwareRejected = false;
        if (recorderIp !== "" && cam)
            HikvisionManager.fetchStreamingChannelsAsync(recorderIp, cam.httpPort || 80, cam.username || "", cam.password || "");
    }
    onChannelIdChanged: streamSuffix = 2

    onWantedUrlChanged: {
        if (String(player.source) === wantedUrl)
            return;
        player.source = "";
        if (wantedUrl !== "") {
            player.source = wantedUrl;
            player.play();
        }
    }

    Connections {
        target: HikvisionManager
        function onStreamingChannelsReady(ip, xml) {
            pip.noteChannelXml(ip, xml);
        }
    }

    Rectangle {
        visible: !pip.hiddenByUser
        anchors.fill: parent
        radius: 7
        color: "#0f151b"
        border.width: 1
        border.color: "#2a3540"
        clip: true

        MouseArea {
            anchors.fill: parent
            onPressed: mouse.accepted = true
        }

        VideoOutput {
            anchors.fill: parent
            anchors.margins: 2
            source: player
            fillMode: VideoOutput.PreserveAspectFit
        }

        Rectangle {
            visible: !player.framePresented && wantedUrl !== ""
            anchors.centerIn: parent
            width: waitText.implicitWidth + 16
            height: 18
            radius: 4
            color: "#cc0f151b"
            Text {
                id: waitText
                anchors.centerIn: parent
                text: qsTr("Connecting...")
                color: "#8898a6"
                font.pixelSize: 10
            }
        }

        Rectangle {
            x: 6
            y: 6
            width: liveText.implicitWidth + 22
            height: 18
            radius: 4
            color: "#cc0f151b"
            Rectangle {
                width: 6
                height: 6
                radius: 3
                color: "#00f5d4"
                anchors.left: parent.left
                anchors.leftMargin: 6
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                id: liveText
                anchors.left: parent.left
                anchors.leftMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Live")
                color: "#eeeeee"
                font.pixelSize: 10
                font.bold: true
            }
        }

        Row {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 4
            spacing: 4
            Rectangle {
                width: 18
                height: 18
                radius: 4
                color: moveHit.containsMouse ? "#1c242c" : "#cc0f151b"
                Text {
                    anchors.centerIn: parent
                    text: "\u2197"
                    color: "#eeeeee"
                    font.pixelSize: 11
                }
                MouseArea {
                    id: moveHit
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: pip.corner = pip.corner === 0 ? 1 : 0
                }
            }
            Rectangle {
                width: 18
                height: 18
                radius: 4
                color: hideHit.containsMouse ? "#3a1518" : "#cc0f151b"
                Text {
                    anchors.centerIn: parent
                    text: "\u2715"
                    color: hideHit.containsMouse ? "#ff3333" : "#eeeeee"
                    font.pixelSize: 11
                }
                MouseArea {
                    id: hideHit
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: pip.hiddenByUser = true
                }
            }
        }
    }

    Rectangle {
        visible: hiddenByUser && recorderIp !== ""
        anchors.right: parent.right
        anchors.top: parent.top
        width: showText.implicitWidth + 16
        height: 22
        radius: 5
        color: "#cc0f151b"
        border.width: 1
        border.color: "#00f5d4"
        Text {
            id: showText
            anchors.centerIn: parent
            text: qsTr("Live")
            color: "#eeeeee"
            font.pixelSize: 11
            font.bold: true
        }
        MouseArea {
            anchors.fill: parent
            onClicked: pip.hiddenByUser = false
        }
    }

    QmlAVPlayer {
        id: player
        autoPlay: true
        muted: true
        volume: 0
        decodeAudio: false
        avOptions: {
            var opts = {
                "analyzeduration": 100000,
                "probesize": 500000,
                "fflags": "+nobuffer",
                "flags": "low_delay",
                "stimeout": 5000000,
                "rtsp_transport": "tcp"
            };
            if (typeof layoutsCollectionSettings !== "undefined") {
                try {
                    var parsed = JSON.parse(layoutsCollectionSettings.defaultAVFormatOptions || "{}");
                    for (var k in parsed)
                        opts[k] = parsed[k];
                } catch (e) {
                }
            }
            if (pip.cam && (pip.cam.rtspTransport === "tcp" || pip.cam.rtspTransport === "udp"))
                opts["rtsp_transport"] = pip.cam.rtspTransport;
            var hw = (typeof generalSettings !== "undefined") ? generalSettings.hardwareDecode : "off";
            if (!pip.hardwareRejected && typeof HwDecode !== "undefined")
                opts = HwDecode.optionsFor(hw, opts) || opts;
            return opts;
        }
        onHardwareRejected: pip.hardwareRejected = true
    }
}
