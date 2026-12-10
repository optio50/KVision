import QtQuick 2.11
import QtQuick.Controls 2.4
import QtQuick.Window 2.15
import CCTV_Viewer.Hikvision 1.0

Item {
    id: guide

    property var wall: null
    property string selectedGenre: ""
    property string pendingId: ""
    property string pendingName: ""
    property var categories: []
    property var channels: []
    property int categoryPage: 0
    property int channelPage: 0
    property bool liveGuide: false
    property int livePage: 0
    property int liveRev: 0
    property var liveTitles: ({})
    property bool barShown: false
    property string playingUrl: wall ? wall.tvUrl : ""
    property bool guideOpen: wall ? wall.tvGuideOpen : false
    property bool formatsOpen: false
    property var formatRows: TvGuideCatalog.pictureChoices
    property string formatId: TvGuideCatalog.pictureChoiceId

    function begin() {
        TvGuideCatalog.loadChannels(false);
        if (TvGuideCatalog.channelCount() > 0) {
            categories = TvGuideCatalog.categoryRows();
            if (wall)
                wall.tvStatus = "";
        } else if (wall) {
            wall.tvStatus = qsTr("Reading the TV guide...");
        }
    }

    function choose(row) {
        if (!row)
            return;
        if (!liveGuide && selectedGenre === "") {
            if (row.live) {
                openLive();
                return;
            }
            selectedGenre = row.name || "";
            channelPage = 0;
            channels = TvGuideCatalog.channelRows(selectedGenre);
            pendingId = "";
            return;
        }
        if (pendingId !== "" || !row.id)
            return;
        if (liveGuide) {
            liveGuide = false;
            TvGuideCatalog.loadLiveTitles([]);
            if (wall)
                wall.restoreTileAfterGuide();
        }
        pendingId = row.id;
        pendingName = row.name || "";
        formatsOpen = false;
        if (wall)
            wall.tvStatus = qsTr("Starting the channel...");
        TvGuideCatalog.playChannel(row.id);
    }

    function openLive() {
        liveGuide = true;
        livePage = 0;
        liveTitles = ({});
        if (wall) {
            wall.fillTileForGuide();
            wall.tvStatus = qsTr("Reading what's on...");
        }
        TvGuideCatalog.loadLiveSchedule();
    }

    function leaveLive() {
        liveGuide = false;
        liveTitles = ({});
        TvGuideCatalog.loadLiveTitles([]);
        if (!wall)
            return;
        wall.restoreTileAfterGuide();
        if (wall.tvStatus === qsTr("Reading what's on..."))
            wall.tvStatus = "";
    }

    function airTime(ms) {
        if (!ms)
            return "";
        return Qt.formatTime(new Date(ms), "h:mm");
    }

    function requestLiveTitles() {
        if (!liveGuide)
            return;
        var slice = visibleSlice();
        var ids = [];
        for (var i = 0; i < slice.length; ++i) {
            if (slice[i] && slice[i].id)
                ids.push(slice[i].id);
        }
        TvGuideCatalog.loadLiveTitles(ids);
    }

    function refreshLiveTitles() {
        liveTitleTimer.restart();
    }

    Connections {
        target: TvGuideCatalog
        onChannelsReady: {
            if (TvGuideCatalog.channelCount() > 0) {
                categories = TvGuideCatalog.categoryRows();
                if (selectedGenre !== "")
                    channels = TvGuideCatalog.channelRows(selectedGenre);
            }
            guide.liveRev = guide.liveRev + 1;
            if (!wall)
                return;
            if (error)
                wall.tvStatus = error;
            else if (wall.tvStatus === qsTr("Reading the TV guide..."))
                wall.tvStatus = "";
        }
        onLiveScheduleReady: {
            if (!guide.liveGuide || !wall)
                return;
            if (error)
                wall.tvStatus = error;
            else if (wall.tvStatus === qsTr("Reading what's on..."))
                wall.tvStatus = "";
            guide.refreshLiveTitles();
        }
        onLiveTitleReady: {
            if (!guide.liveGuide)
                return;
            var next = {};
            var keys = Object.keys(guide.liveTitles);
            for (var i = 0; i < keys.length; ++i)
                next[keys[i]] = guide.liveTitles[keys[i]];
            next[channelId] = {
                nowTitle: nowTitle,
                nextTitle: nextTitle,
                nowStart: nowStart,
                nextStart: nextStart
            };
            guide.liveTitles = next;
        }
        onStreamReady: {
            if (channelId !== guide.pendingId)
                return;
            guide.pendingId = "";
            if (error !== "" || playUrl === "") {
                if (wall)
                    wall.tvStatus = error !== "" ? error : qsTr("This channel did not offer a picture.");
                return;
            }
            if (wall)
                wall.showTv(playUrl, guide.pendingName);
        }
        onPictureSelected: {
            if (playUrl === "" || !wall)
                return;
            wall.showTv(playUrl, wall.tvChannelName);
        }
    }

    function formatButtonText() {
        var rows = formatRows;
        for (var i = 0; i < rows.length; ++i) {
            if (rows[i].id === formatId && rows[i].button)
                return rows[i].button;
        }
        return qsTr("Formats");
    }

    function pickFormat(id) {
        formatsOpen = false;
        TvGuideCatalog.selectPicture(id);
    }

    function openFormatWindow() {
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

    function barHeld() {
        return formatsOpen
                || tvSlider.pressed || tvSlider.hovered
                || muteMouse.containsMouse || guideMouse.containsMouse
                || cameraMouse.containsMouse || formatMouse.containsMouse;
    }

    onFormatsOpenChanged: {
        if (!formatsOpen && formatWindow.visible)
            formatWindow.close();
    }

    function listPageSize() {
        return Math.max(1, Math.floor(rows.height / 30));
    }

    function listPageCount(total) {
        var size = listPageSize();
        if (!total || total <= 0)
            return 1;
        return Math.ceil(total / size);
    }

    function clampListPage(page, total) {
        var last = listPageCount(total) - 1;
        if (page < 0)
            return 0;
        if (page > last)
            return last;
        return page;
    }

    function shownCategories() {
        var live = [{ name: qsTr("Live"), live: true, count: TvGuideCatalog.channelCount() }];
        if (!categories || categories.length === 0)
            return live;
        return live.concat(categories);
    }

    function activeList() {
        var tick = liveRev;
        if (liveGuide)
            return TvGuideCatalog.guideChannels();
        if (tick < 0)
            return [];
        return selectedGenre === "" ? shownCategories() : channels;
    }

    function activePage() {
        if (liveGuide)
            return livePage;
        return selectedGenre === "" ? categoryPage : channelPage;
    }

    function setActivePage(page) {
        var next = clampListPage(page, activeList() ? activeList().length : 0);
        if (liveGuide) {
            if (livePage !== next)
                livePage = next;
            refreshLiveTitles();
            return;
        }
        if (selectedGenre === "")
            categoryPage = next;
        else
            channelPage = next;
    }

    function stepPage(delta) {
        setActivePage(activePage() + delta);
    }

    function visibleSlice() {
        var all = activeList();
        if (!all || all.length === 0)
            return [];
        var size = listPageSize();
        var start = clampListPage(activePage(), all.length) * size;
        return all.slice(start, start + size);
    }

    function pokeBar() {
        if (!wall || wall.tvGuideOpen || wall.tvUrl === "")
            return;
        barShown = true;
        hideTimer.restart();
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

    Timer {
        id: liveTitleTimer
        interval: 40
        onTriggered: guide.requestLiveTitles()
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

    // Movement over the picture brings the bar back. Button presses pass through
    // to the tile, so a right-click still opens the menu.
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.NoButton
        visible: wall && !wall.tvGuideOpen && wall.tvUrl !== ""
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

    Rectangle {
        id: bar
        visible: wall && !wall.tvGuideOpen && wall.tvUrl !== "" && guide.barShown
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 32
        z: 1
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
                    onContainsMouseChanged: {
                        if (containsMouse)
                            guide.pokeBar();
                    }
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
                onPressedChanged: {
                    if (pressed)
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
                width: formatLabel.implicitWidth + 16
                height: 32
                visible: guide.formatRows.length > 0
                Text {
                    id: formatLabel
                    anchors.centerIn: parent
                    text: guide.formatButtonText()
                    color: formatMouse.containsMouse ? "#ffffff" : (guide.formatId !== "" ? "#ff7a00" : "#00f5d4")
                    font.pixelSize: 12
                    font.bold: true
                }
                MouseArea {
                    id: formatMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onContainsMouseChanged: {
                        if (containsMouse)
                            guide.pokeBar();
                    }
                    onClicked: {
                        if (formatWindow.visible)
                            formatWindow.close();
                        else
                            guide.openFormatWindow();
                        guide.pokeBar();
                    }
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

    Rectangle {
        id: panel
        visible: wall && wall.tvGuideOpen
        anchors.fill: parent
        color: "#f0151d24"
        border.color: "#ff7a00"
        border.width: 1

        MouseArea {
            anchors.fill: parent
        }

        // The wheel does nothing on this tile. Previous and Next still turn the page.
        // A press falls through to the row under it.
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
            height: 34
            z: 1

            Item {
                id: backButton
                visible: guide.selectedGenre !== "" || guide.liveGuide
                width: visible ? backLabel.implicitWidth + 12 : 0
                height: 34
                anchors.left: parent.left
                anchors.leftMargin: 4
                anchors.verticalCenter: parent.verticalCenter
                Text {
                    id: backLabel
                    anchors.centerIn: parent
                    text: qsTr("Back")
                    color: backMouse.containsMouse ? "#ffffff" : "#00f5d4"
                    font.pixelSize: 12
                    font.bold: true
                }
                MouseArea {
                    id: backMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: {
                        if (guide.liveGuide) {
                            guide.leaveLive();
                            return;
                        }
                        guide.selectedGenre = "";
                        guide.pendingId = "";
                    }
                }
            }

            Text {
                anchors.left: backButton.right
                anchors.leftMargin: 8
                anchors.right: headerButtons.left
                anchors.verticalCenter: parent.verticalCenter
                text: guide.liveGuide ? qsTr("Live") : (guide.selectedGenre === "" ? qsTr("TV") : guide.selectedGenre)
                color: "#eeeeee"
                font.pixelSize: 13
                font.bold: true
                elide: Text.ElideRight
            }

            Row {
                id: headerButtons
                anchors.right: parent.right
                anchors.rightMargin: 4
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2

                Item {
                    visible: wall && wall.tvUrl !== ""
                    width: visible ? hideLabel.implicitWidth + 12 : 0
                    height: 34
                    Text {
                        id: hideLabel
                        anchors.centerIn: parent
                        text: qsTr("Hide")
                        color: hideMouse.containsMouse ? "#ffffff" : "#00f5d4"
                        font.pixelSize: 12
                        font.bold: true
                    }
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
                Item {
                    visible: guide.selectedGenre === "" && !guide.liveGuide
                    width: visible ? updateLabel.implicitWidth + 12 : 0
                    height: 34
                    Text {
                        id: updateLabel
                        anchors.centerIn: parent
                        text: qsTr("Update")
                        color: updateMouse.containsMouse ? "#ffffff" : "#00f5d4"
                        font.pixelSize: 12
                        font.bold: true
                    }
                    MouseArea {
                        id: updateMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            guide.selectedGenre = "";
                            guide.pendingId = "";
                            if (wall)
                                wall.tvStatus = qsTr("Reading the TV guide...");
                            TvGuideCatalog.loadChannels(true);
                        }
                    }
                }
                Item {
                    width: panelCameraLabel.implicitWidth + 12
                    height: 34
                    Text {
                        id: panelCameraLabel
                        anchors.centerIn: parent
                        text: qsTr("Camera")
                        color: panelCameraMouse.containsMouse ? "#ffffff" : "#ff7a00"
                        font.pixelSize: 12
                        font.bold: true
                    }
                    MouseArea {
                        id: panelCameraMouse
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

        ListView {
            id: rows
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: header.bottom
            anchors.bottom: pager.top
            clip: true
            interactive: false
            model: guide.visibleSlice()
            onHeightChanged: {
                guide.categoryPage = guide.clampListPage(guide.categoryPage, guide.categories ? guide.categories.length : 0);
                guide.channelPage = guide.clampListPage(guide.channelPage, guide.channels ? guide.channels.length : 0);
                if (guide.liveGuide) {
                    guide.livePage = guide.clampListPage(guide.livePage, guide.activeList() ? guide.activeList().length : 0);
                    guide.refreshLiveTitles();
                }
            }

            delegate: Item {
                width: rows.width
                height: 30
                readonly property string rowName: modelData && modelData.name ? modelData.name : ""
                readonly property int rowNumber: modelData && modelData.number ? modelData.number : 0

                Rectangle {
                    anchors.fill: parent
                    color: rowMouse.containsMouse ? "#2a3540" : "transparent"
                }
                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 8
                    anchors.right: countText.left
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !guide.liveGuide
                    text: guide.selectedGenre === "" || rowNumber <= 0 ? rowName : (rowNumber + "  " + rowName)
                    color: rowMouse.containsMouse ? "#00f5d4" : "#eeeeee"
                    font.pixelSize: 12
                    font.bold: true
                    elide: Text.ElideRight
                }
                Text {
                    id: countText
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !guide.liveGuide && guide.selectedGenre === ""
                    text: modelData && modelData.count !== undefined ? String(modelData.count) : ""
                    color: "#8898a6"
                    font.pixelSize: 11
                }
                Item {
                    anchors.fill: parent
                    anchors.leftMargin: 6
                    anchors.rightMargin: 6
                    visible: guide.liveGuide
                    readonly property var slot: {
                        var id = modelData && modelData.id ? modelData.id : "";
                        return id && guide.liveTitles[id] ? guide.liveTitles[id] : null;
                    }
                    function showText(title, start) {
                        var when = guide.airTime(start);
                        if (title && when)
                            return when + "  " + title;
                        if (title)
                            return title;
                        return when || qsTr("…");
                    }

                    Text {
                        id: liveNumber
                        width: 42
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        text: rowNumber > 0 ? String(rowNumber) : ""
                        color: "#8898a6"
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }
                    Text {
                        id: liveName
                        width: Math.max(40, (parent.width - 48) * 0.26)
                        anchors.left: liveNumber.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: rowName
                        color: rowMouse.containsMouse ? "#00f5d4" : "#eeeeee"
                        font.pixelSize: 12
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    Text {
                        id: liveNow
                        width: Math.max(40, (parent.width - 48) * 0.38)
                        anchors.left: liveName.right
                        anchors.leftMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        text: parent.slot ? parent.showText(parent.slot.nowTitle, parent.slot.nowStart)
                                          : qsTr("…")
                        color: "#eeeeee"
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }
                    Text {
                        anchors.left: liveNow.right
                        anchors.leftMargin: 6
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: parent.slot ? parent.showText(parent.slot.nextTitle, parent.slot.nextStart)
                                          : qsTr("…")
                        color: "#8898a6"
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }
                }
                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: guide.choose(modelData)
                }
            }
        }

        Row {
            id: pager
            visible: guide.listPageCount(guide.activeList() ? guide.activeList().length : 0) > 1
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: statusLine.top
            height: visible ? 28 : 0
            spacing: 0

            Item {
                width: prevLabel.implicitWidth + 16
                height: 28
                Text {
                    id: prevLabel
                    anchors.centerIn: parent
                    text: qsTr("Previous")
                    color: !pager.visible || guide.activePage() <= 0 ? "#555555"
                           : (prevMouse.containsMouse ? "#ffffff" : "#00f5d4")
                    font.pixelSize: 12
                    font.bold: true
                }
                MouseArea {
                    id: prevMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: pager.visible && guide.activePage() > 0
                    onClicked: guide.stepPage(-1)
                }
            }
            Text {
                width: Math.max(0, pager.width - prevLabel.implicitWidth - nextLabel.implicitWidth - 32)
                height: 28
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                text: (guide.activePage() + 1) + " / " + guide.listPageCount(guide.activeList() ? guide.activeList().length : 0)
                color: "#8898a6"
                font.pixelSize: 11
                elide: Text.ElideRight
            }
            Item {
                width: nextLabel.implicitWidth + 16
                height: 28
                Text {
                    id: nextLabel
                    anchors.centerIn: parent
                    text: qsTr("Next")
                    color: !pager.visible || guide.activePage() >= guide.listPageCount(guide.activeList() ? guide.activeList().length : 0) - 1
                           ? "#555555" : (nextMouse.containsMouse ? "#ffffff" : "#00f5d4")
                    font.pixelSize: 12
                    font.bold: true
                }
                MouseArea {
                    id: nextMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: pager.visible && guide.activePage() < guide.listPageCount(guide.activeList() ? guide.activeList().length : 0) - 1
                    onClicked: guide.stepPage(1)
                }
            }
        }

        Text {
            id: statusLine
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: text === "" ? 0 : 22
            leftPadding: 8
            rightPadding: 8
            verticalAlignment: Text.AlignVCenter
            text: wall && wall.tvStatus ? wall.tvStatus : ""
            color: "#ffb020"
            font.pixelSize: 11
            elide: Text.ElideRight
        }
    }
}
