import QtQuick 2.11
import QtQuick.Controls 2.4
import QtQuick.Layouts 1.11
import QtQuick.Window 2.15
import CCTV_Viewer.Hikvision 1.0

Item {
    id: guide

    property var wall: null
    property int page: 0
    property bool barShown: false
    property var shown: []
    property string playingUrl: wall ? wall.tvPageUrl : ""
    property bool guideOpen: wall ? wall.tvGuideOpen : false
    property bool videosOpen: false
    property bool folderOpen: false
    property string folderName: ""
    property string sectionUrl: ""
    property string sectionName: ""
    property int sectionStart: 1
    property var sectionVideos: []
    property bool sectionMore: false
    property bool sectionLoading: false
    property int screenCount: 1
    property int playPos: 0
    property int playDur: 0
    property bool playPaused: false
    property bool formatsOpen: false
    property var formatRows: []
    property string formatId: ""
    property string formatButton: qsTr("Formats")

    function begin() {
        page = 0;
        videosOpen = false;
        folderOpen = false;
        folderName = "";
        sectionUrl = "";
        sectionName = "";
        sectionStart = 1;
        sectionVideos = [];
        sectionMore = false;
        sectionLoading = false;
        rebuild();
        if (!wall)
            return;
        if (YouTubeChannels.menuChannels.length === 0)
            wall.tvStatus = qsTr("Tick a channel in Settings, under Watch TV.");
        else if (wall.tvStatus === qsTr("Tick a channel in Settings, under Watch TV."))
            wall.tvStatus = "";
    }

    function requestPage(start) {
        if (!wall || sectionUrl === "")
            return;
        sectionStart = start < 1 ? 1 : start;
        sectionLoading = true;
        sectionVideos = [];
        sectionMore = false;
        page = 0;
        wall.tvStatus = qsTr("Loading videos...");
        rebuild();
        YouTubeResolve.list(sectionUrl, sectionStart);
    }

    function openFolder(name) {
        videosOpen = false;
        sectionUrl = "";
        sectionName = "";
        sectionVideos = [];
        sectionMore = false;
        sectionLoading = false;
        folderOpen = true;
        folderName = name;
        page = 0;
        rebuild();
    }

    function closeFolder() {
        folderOpen = false;
        folderName = "";
        page = 0;
        rebuild();
    }

    function openSection(row) {
        folderOpen = false;
        folderName = "";
        videosOpen = true;
        sectionUrl = row.url;
        sectionName = row.name || "";
        requestPage(1);
    }

    function closeSection() {
        videosOpen = false;
        sectionUrl = "";
        sectionName = "";
        sectionStart = 1;
        sectionVideos = [];
        sectionMore = false;
        sectionLoading = false;
        page = 0;
        if (wall)
            wall.tvStatus = "";
        rebuild();
    }

    function choose(row) {
        if (!row || !wall)
            return;
        if (row.action === "back") {
            if (folderOpen)
                closeFolder();
            else
                closeSection();
            return;
        }
        if (row.action === "folder") {
            openFolder(row.name);
            return;
        }
        if (row.action === "nextpage") {
            requestPage(sectionStart + YouTubeResolve.videoPageSize);
            return;
        }
        if (row.action === "prevpage") {
            requestPage(sectionStart - YouTubeResolve.videoPageSize);
            return;
        }
        if (!row.url)
            return;
        if (row.action === "section") {
            openSection(row);
            return;
        }
        wall.tvStatus = qsTr("Starting the channel...");
        wall.showYouTube(row.url, row.title || row.name || "");
    }

    function rowList() {
        if (folderOpen)
            return folderRows();
        if (videosOpen)
            return videoRows();
        var out = [];
        var groups = YouTubeChannels.groups;
        var channels = YouTubeChannels.menuChannels;
        for (var g = 0; g < groups.length; ++g) {
            var found = [];
            for (var i = 0; i < channels.length; ++i) {
                if (channels[i].group === groups[g])
                    found.push(channels[i]);
            }
            if (found.length === 0)
                continue;
            out.push({ "header": true, "name": groups[g], "url": "", "action": "" });
            for (var j = 0; j < found.length; ++j) {
                var folder = found[j].folder || "";
                if (folder !== "") {
                    var haveFolder = false;
                    for (var prior = 0; prior < out.length; ++prior) {
                        if (out[prior].action === "folder" && out[prior].name === folder)
                            haveFolder = true;
                    }
                    if (!haveFolder)
                        out.push({ "header": false, "name": folder, "url": "", "action": "folder" });
                    continue;
                }
                var section = YouTubeChannels.isVideoSection(found[j].url);
                out.push({
                    "header": false,
                    "name": found[j].name,
                    "url": found[j].url,
                    "action": section ? "section" : "play"
                });
            }
        }
        if (out.length === 0)
            out.push({ "header": false, "name": qsTr("Tick a channel in Settings, under Watch TV."), "url": "", "action": "" });
        return out;
    }

    function folderRows() {
        var rows = [];
        rows.push({ "header": true, "name": folderName, "url": "", "action": "" });
        rows.push({ "header": false, "name": qsTr("Back"), "url": "", "action": "back" });
        var channels = YouTubeChannels.menuChannels;
        for (var i = 0; i < channels.length; ++i) {
            if (channels[i].folder !== folderName)
                continue;
            rows.push({
                "header": false,
                "name": channels[i].choice || channels[i].name,
                "title": channels[i].name,
                "url": channels[i].url,
                "action": "play"
            });
        }
        return rows;
    }

    function videoRows() {
        var rows = [];
        rows.push({ "header": true, "name": sectionName || qsTr("Videos"), "url": "", "action": "" });
        rows.push({ "header": false, "name": qsTr("Back"), "url": "", "action": "back" });
        if (sectionLoading) {
            rows.push({ "header": false, "name": qsTr("Loading videos..."), "url": "", "action": "" });
        } else if (sectionVideos.length === 0) {
            rows.push({ "header": false, "name": qsTr("No videos on this page."), "url": "", "action": "" });
        } else {
            for (var v = 0; v < sectionVideos.length; ++v) {
                rows.push({
                    "header": false,
                    "name": sectionVideos[v].title || sectionVideos[v].url,
                    "url": sectionVideos[v].url,
                    "action": "play"
                });
            }
        }
        return rows;
    }

    function pageSize() {
        var room = height - header.height - 8;
        var n = Math.floor(room / 28);
        return n < 1 ? 1 : n;
    }

    function pageCount() {
        return Math.max(1, Math.ceil(rowList().length / pageSize()));
    }

    function rebuild() {
        var all = rowList();
        var size = pageSize();
        var pages = Math.max(1, Math.ceil(all.length / size));
        if (page >= pages)
            page = 0;
        var start = page * size;
        shown = all.slice(start, start + size);
        screenCount = pages;
    }

    function pokeBar() {
        if (!wall || wall.tvGuideOpen || wall.tvPageUrl === "")
            return;
        barShown = true;
        hideTimer.restart();
    }

    function clockText(ms) {
        var total = Math.max(0, Math.floor(ms / 1000));
        var s = total % 60;
        var m = Math.floor(total / 60) % 60;
        var h = Math.floor(total / 3600);
        var two = function(n) { return (n < 10 ? "0" : "") + n; };
        if (h > 0)
            return h + ":" + two(m) + ":" + two(s);
        return m + ":" + two(s);
    }

    function readPlayback() {
        if (!wall)
            return;
        var player = wall.tvPlayer();
        if (!player) {
            playDur = 0;
            playPos = 0;
            playPaused = false;
            return;
        }
        playDur = player.youtubeDurationMs();
        playPos = player.youtubePositionMs();
        playPaused = player.youtubePaused();
        formatRows = player.youtubeChoices || [];
        formatId = player.youtubeFormatId || "";
        formatButton = qsTr("Formats");
        for (var i = 0; i < formatRows.length; i++) {
            if (formatRows[i].id === formatId && formatRows[i].button) {
                formatButton = formatRows[i].button;
                break;
            }
        }
    }

    function pickFormat(id) {
        var player = wall ? wall.tvPlayer() : null;
        if (player)
            player.youtubeSelectFormat(id);
        formatsOpen = false;
        readPlayback();
        pokeBar();
    }

    function openFormatWindow() {
        readPlayback();
        if (formatRows.length === 0)
            return;
        var owner = guide.Window.window;
        if (owner)
            formatWindow.transientParent = owner;
        formatWindow.show();
        formatWindow.raise();
        formatsOpen = true;
        pokeBar();
        Qt.callLater(placeFormatWindow);
    }

    function placeFormatWindow() {
        var host = formatWindow.transientParent;
        if (!host || !formatWindow.visible)
            return;
        formatWindow.x = host.x + Math.max(0, (host.width - formatWindow.width) / 2);
        formatWindow.y = host.y + Math.max(0, (host.height - formatWindow.height) / 2);
    }

    function scrollFormatList() {
        for (var i = 0; i < formatRows.length; ++i) {
            if (formatRows[i].id === formatId) {
                formatView.positionViewAtIndex(i, ListView.Contain);
                return;
            }
        }
    }

    onFormatsOpenChanged: {
        if (!formatsOpen && formatWindow.visible)
            formatWindow.close();
    }

    function barHeld() {
        return formatsOpen
                || tvSlider.pressed || tvSlider.hovered
                || muteMouse.containsMouse || guideMouse.containsMouse || cameraMouse.containsMouse
                || playMouse.containsMouse || backMouse.containsMouse || fwdMouse.containsMouse
                || lineMouse.containsMouse
                || formatMouse.containsMouse;
    }

    onPlayingUrlChanged: {
        formatsOpen = false;
        if (playingUrl === "")
            barShown = false;
        else
            pokeBar();
    }
    onGuideOpenChanged: {
        if (guideOpen)
            formatsOpen = false;
        else
            pokeBar();
    }
    onHeightChanged: rebuild()

    Connections {
        target: YouTubeChannels
        onChannelsChanged: guide.rebuild()
    }

    Connections {
        target: YouTubeResolve
        onListed: {
            if (!guide.videosOpen || pageUrl !== guide.sectionUrl || pageStart !== guide.sectionStart)
                return;
            guide.sectionLoading = false;
            guide.sectionVideos = videos;
            guide.sectionMore = more;
            guide.page = 0;
            if (guide.wall && guide.wall.tvStatus === qsTr("Loading videos..."))
                guide.wall.tvStatus = "";
            guide.rebuild();
        }
        onListFailed: {
            if (!guide.videosOpen || pageUrl !== guide.sectionUrl || pageStart !== guide.sectionStart)
                return;
            guide.sectionLoading = false;
            guide.sectionVideos = [];
            guide.sectionMore = false;
            if (guide.wall)
                guide.wall.tvStatus = message || qsTr("That channel's videos did not load.");
            guide.rebuild();
        }
    }

    Timer {
        id: hideTimer
        interval: 5000
        onTriggered: {
            if (guide.barHeld())
                hideTimer.restart();
            else
                barShown = false;
        }
    }

    Timer {
        interval: 250
        repeat: true
        running: guide.barShown && !guide.guideOpen && guide.playingUrl !== ""
        onTriggered: guide.readPlayback()
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.NoButton
        visible: wall && !wall.tvGuideOpen && wall.tvPageUrl !== ""
        onPositionChanged: guide.pokeBar()
        onContainsMouseChanged: {
            if (containsMouse)
                guide.pokeBar();
        }
    }

    Window {
        id: formatWindow
        // A list inside the tile is cut off at the tile's height. This dialog
        // is owned by the wall, so it stays in front, including while full screen.
        flags: Qt.Dialog
        title: qsTr("Video formats")
        color: "#121214"
        width: 280
        height: Math.min(Math.max(guide.formatRows.length, 1) * 28 + 8,
                         Math.max(36, Screen.desktopAvailableHeight - 48))
        onVisibleChanged: {
            if (visible)
                Qt.callLater(guide.scrollFormatList);
            else
                guide.formatsOpen = false;
        }

        ListView {
            id: formatView
            anchors.fill: parent
            anchors.margins: 4
            model: guide.formatRows
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            delegate: Item {
                width: formatView.width
                height: 28
                Text {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    text: modelData.label
                    color: modelData.id === guide.formatId ? "#ff7a00" : (rowMouse.containsMouse ? "#ffffff" : "#00f5d4")
                    font.pixelSize: 13
                    font.bold: true
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: guide.pickFormat(modelData.id)
                }
            }
        }
    }

    Column {
        id: playbackBar
        visible: wall && !wall.tvGuideOpen && wall.tvPageUrl !== "" && guide.barShown
        z: 5
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        Rectangle {
            width: parent.width
            height: 28
            color: "#f0121214"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 4
                anchors.rightMargin: 4
                spacing: 2

                Item {
                    Layout.preferredWidth: playLabel.implicitWidth + 12
                    Layout.fillHeight: true
                    Text {
                        id: playLabel
                        anchors.centerIn: parent
                        text: guide.playPaused ? qsTr("Play") : qsTr("Pause")
                        color: playMouse.containsMouse ? "#ffffff" : "#00f5d4"
                        font.pixelSize: 12
                        font.bold: true
                    }
                    MouseArea {
                        id: playMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            var player = wall ? wall.tvPlayer() : null;
                            if (player)
                                player.youtubeTogglePause();
                            guide.readPlayback();
                            guide.pokeBar();
                        }
                    }
                }

                Item {
                    Layout.preferredWidth: backLabel.implicitWidth + 12
                    Layout.fillHeight: true
                    visible: guide.playDur > 0
                    Text {
                        id: backLabel
                        anchors.centerIn: parent
                        text: qsTr("-10s")
                        color: backMouse.containsMouse ? "#ffffff" : "#00f5d4"
                        font.pixelSize: 12
                        font.bold: true
                    }
                    MouseArea {
                        id: backMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            var player = wall ? wall.tvPlayer() : null;
                            if (player)
                                player.youtubeSeekBy(-10000);
                            guide.readPlayback();
                            guide.pokeBar();
                        }
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumWidth: 48
                    visible: guide.playDur > 0

                    Rectangle {
                        id: timeLine
                        anchors.left: parent.left
                        anchors.right: timeLabel.left
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        height: 4
                        radius: 2
                        color: "#1c242c"
                        Rectangle {
                            width: guide.playDur > 0 ? parent.width * Math.max(0, Math.min(1, guide.playPos / guide.playDur)) : 0
                            height: parent.height
                            radius: 2
                            color: "#ff4500"
                        }
                        MouseArea {
                            id: lineMouse
                            anchors.fill: parent
                            anchors.topMargin: -10
                            anchors.bottomMargin: -10
                            hoverEnabled: true
                            onClicked: {
                                var player = wall ? wall.tvPlayer() : null;
                                if (!player || guide.playDur <= 0 || timeLine.width <= 0)
                                    return;
                                var x = mouse.x;
                                if (x < 0)
                                    x = 0;
                                if (x > timeLine.width)
                                    x = timeLine.width;
                                var ms = Math.round(guide.playDur * (x / timeLine.width));
                                player.youtubeSeekTo(ms);
                                guide.playPos = ms;
                                guide.pokeBar();
                            }
                        }
                    }

                    Text {
                        id: timeLabel
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: guide.clockText(guide.playPos) + " / " + guide.clockText(guide.playDur)
                        color: "#eeeeee"
                        font.pixelSize: 11
                    }
                }

                Item {
                    Layout.preferredWidth: fwdLabel.implicitWidth + 12
                    Layout.fillHeight: true
                    visible: guide.playDur > 0
                    Text {
                        id: fwdLabel
                        anchors.centerIn: parent
                        text: qsTr("+10s")
                        color: fwdMouse.containsMouse ? "#ffffff" : "#00f5d4"
                        font.pixelSize: 12
                        font.bold: true
                    }
                    MouseArea {
                        id: fwdMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            var player = wall ? wall.tvPlayer() : null;
                            if (player)
                                player.youtubeSeekBy(10000);
                            guide.readPlayback();
                            guide.pokeBar();
                        }
                    }
                }

                Item {
                    Layout.preferredWidth: formatLabel.implicitWidth + 10
                    Layout.fillHeight: true
                    Text {
                        id: formatLabel
                        anchors.centerIn: parent
                        text: guide.formatButton
                        color: formatMouse.containsMouse ? "#ffffff" : (guide.formatId !== "" ? "#ff7a00" : "#00f5d4")
                        font.pixelSize: 12
                        font.bold: true
                    }
                    MouseArea {
                        id: formatMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            if (formatWindow.visible)
                                formatWindow.close();
                            else
                                guide.openFormatWindow();
                        }
                    }
                }
            }
        }

        Rectangle {
            width: parent.width
            height: 32
            color: "#f0121214"

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 8
            anchors.right: barButtons.left
            anchors.verticalCenter: parent.verticalCenter
            text: wall ? wall.tvChannelName : ""
            color: "#eeeeee"
            font.pixelSize: 12
            font.bold: true
            elide: Text.ElideRight
        }

        Row {
            id: barButtons
            anchors.right: parent.right
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            Item {
                width: muteLabel.implicitWidth + 12
                height: 32
                Text {
                    id: muteLabel
                    anchors.centerIn: parent
                    text: wall && wall.tvVolume <= 0.001 ? qsTr("Sound") : qsTr("Mute")
                    color: muteMouse.containsMouse ? "#ffffff" : "#ff7a00"
                    font.pixelSize: 12
                    font.bold: true
                }
                MouseArea {
                    id: muteMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: {
                        if (!wall)
                            return;
                        if (wall.tvVolume > 0.001) {
                            wall.tvAudibleVolume = wall.tvVolume;
                            wall.tvVolume = 0;
                        } else {
                            wall.tvVolume = wall.tvAudibleVolume > 0 ? wall.tvAudibleVolume : 0.5;
                        }
                        guide.pokeBar();
                    }
                }
            }

            Slider {
                id: tvSlider
                width: 88
                height: 32
                padding: 0
                from: 0
                to: 1
                focusPolicy: Qt.NoFocus
                property real level: wall ? wall.tvVolume : 0
                onLevelChanged: {
                    if (!pressed)
                        value = level;
                }
                Component.onCompleted: value = level
                onMoved: {
                    if (wall) {
                        wall.tvVolume = value;
                        if (value > 0)
                            wall.tvAudibleVolume = value;
                    }
                    guide.pokeBar();
                }

                background: Rectangle {
                    x: tvSlider.leftPadding
                    y: tvSlider.topPadding + tvSlider.availableHeight / 2 - height / 2
                    width: tvSlider.availableWidth
                    height: 4
                    radius: 2
                    color: "#1c242c"
                    Rectangle {
                        width: tvSlider.visualPosition * parent.width
                        height: parent.height
                        radius: 2
                        color: "#ff4500"
                    }
                }
                handle: Rectangle {
                    x: tvSlider.leftPadding + tvSlider.visualPosition * (tvSlider.availableWidth - width)
                    y: tvSlider.topPadding + tvSlider.availableHeight / 2 - height / 2
                    width: 12
                    height: 12
                    radius: 6
                    color: tvSlider.pressed ? "#ff9a00" : (tvSlider.hovered ? "#ffaa00" : "#ff7a00")
                    border.color: "#ffffff"
                    border.width: tvSlider.pressed ? 2 : 1
                }
            }

            Item {
                width: guideLabel.implicitWidth + 16
                height: 32
                Text {
                    id: guideLabel
                    anchors.centerIn: parent
                    text: qsTr("Guide")
                    color: guideMouse.containsMouse ? "#ffffff" : "#00f5d4"
                    font.pixelSize: 12
                    font.bold: true
                }
                MouseArea {
                    id: guideMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: {
                        if (wall)
                            wall.tvGuideOpen = true;
                    }
                }
            }

            Item {
                width: cameraLabel.implicitWidth + 16
                height: 32
                Text {
                    id: cameraLabel
                    anchors.centerIn: parent
                    text: qsTr("Camera")
                    color: cameraMouse.containsMouse ? "#ffffff" : "#ff7a00"
                    font.pixelSize: 12
                    font.bold: true
                }
                MouseArea {
                    id: cameraMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: {
                        if (wall)
                            wall.closeTv();
                    }
                }
            }
        }
    }
    }

    Rectangle {
        id: panel
        visible: wall && wall.tvGuideOpen
        anchors.fill: parent
        color: "#f0151d24"
        border.color: "#ff7a00"
        border.width: 1

        MouseArea {
            anchors.fill: parent
            z: 2
            propagateComposedEvents: true
            onPressed: mouse.accepted = false
            onWheel: wheel.accepted = true
        }

        Item {
            id: header
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 58
            z: 3

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 8
                anchors.right: parent.right
                anchors.rightMargin: 8
                anchors.top: parent.top
                height: 28
                verticalAlignment: Text.AlignVCenter
                text: wall && wall.tvStatus !== "" ? wall.tvStatus : qsTr("YouTube")
                color: "#eeeeee"
                font.pixelSize: 13
                font.bold: true
                elide: Text.ElideRight
            }

            RowLayout {
                id: pager
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                height: 28
                spacing: 20

                property bool batchVisible: guide.videosOpen && (guide.sectionStart > 1 || (guide.sectionMore && !guide.sectionLoading))
                property bool screenVisible: guide.screenCount > 1
                property bool hideVisible: wall && wall.tvPageUrl !== ""

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    visible: pager.batchVisible
                    Row {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 20
                        Text {
                            visible: guide.videosOpen && guide.sectionStart > 1
                            text: qsTr("Previous page")
                            color: prevPageMouse.containsMouse ? "#ffffff" : "#00f5d4"
                            font.pixelSize: 12
                            font.bold: true
                            MouseArea {
                                id: prevPageMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: guide.requestPage(guide.sectionStart - YouTubeResolve.videoPageSize)
                            }
                        }
                        Text {
                            visible: guide.videosOpen && guide.sectionMore && !guide.sectionLoading
                            text: qsTr("Load More")
                            color: nextPageMouse.containsMouse ? "#ffffff" : "#00f5d4"
                            font.pixelSize: 12
                            font.bold: true
                            MouseArea {
                                id: nextPageMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: guide.requestPage(guide.sectionStart + YouTubeResolve.videoPageSize)
                            }
                        }
                    }
                }
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    visible: pager.screenVisible
                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 20
                        Text {
                            text: qsTr("Previous")
                            color: prevMouse.containsMouse ? "#ffffff" : "#00f5d4"
                            font.pixelSize: 12
                            font.bold: true
                            MouseArea {
                                id: prevMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: {
                                    if (guide.page > 0) {
                                        guide.page = guide.page - 1;
                                        guide.rebuild();
                                    }
                                }
                            }
                        }
                        Text {
                            text: qsTr("Next")
                            color: nextMouse.containsMouse ? "#ffffff" : "#00f5d4"
                            font.pixelSize: 12
                            font.bold: true
                            MouseArea {
                                id: nextMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: {
                                    if (guide.page + 1 < guide.pageCount()) {
                                        guide.page = guide.page + 1;
                                        guide.rebuild();
                                    }
                                }
                            }
                        }
                    }
                }
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    visible: pager.hideVisible
                    Text {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Hide")
                        color: hideMouse.containsMouse ? "#ffffff" : "#00f5d4"
                        font.pixelSize: 12
                        font.bold: true
                        MouseArea {
                            id: hideMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: {
                                if (wall)
                                    wall.tvGuideOpen = false;
                            }
                        }
                    }
                }
            }
        }

        Column {
            id: listColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: header.bottom

            Repeater {
                model: guide.shown
                delegate: Item {
                    width: listColumn.width
                    height: 28

                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: modelData.header ? 8 : 16
                        verticalAlignment: Text.AlignVCenter
                        text: (modelData.action === "section" || modelData.action === "folder") ? modelData.name + "  ›" : modelData.name
                        color: (modelData.header || modelData.action === "back" || modelData.action === "nextpage" || modelData.action === "prevpage")
                               ? "#00f5d4"
                               : (rowMouse.containsMouse && (modelData.url !== "" || modelData.action === "folder") ? "#ffffff" : "#eeeeee")
                        font.pixelSize: 12
                        font.bold: modelData.header || modelData.action === "back" || modelData.action === "nextpage" || modelData.action === "prevpage"
                                   || (wall && wall.tvPageUrl === modelData.url && modelData.url !== "")
                        elide: Text.ElideRight
                    }
                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: !modelData.header && (modelData.action === "back" || modelData.action === "nextpage"
                                 || modelData.action === "prevpage" || modelData.action === "section"
                                 || modelData.action === "folder" || modelData.action === "play")
                        onClicked: guide.choose(modelData)
                    }
                }
            }
        }
    }
}
