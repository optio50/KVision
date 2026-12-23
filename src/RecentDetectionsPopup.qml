import QtQuick 2.11
import QtQuick.Window 2.11
import QtQuick.Layouts 1.11
import QtQuick.Controls 2.4
import CCTV_Viewer.Core 1.0
import CCTV_Viewer.Hikvision 1.0

// Newest detections from every camera. Opened from the top bar. The count is owned by the window.
Popup {
    id: panel

    property int shownCount: 20
    property var host: null
    property real maxPanelHeight: 520
    property var entries: []
    property bool loading: false
    property bool countMenuOpen: false
    property string selectedKey: ""
    readonly property var countChoices: [10, 20, 25, 50, 100, 200]
    readonly property int leadInSeconds: 10

    signal shownCountEdited(int count)

    padding: 10
    width: 600
    height: Math.min(560, panel.maxPanelHeight)
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    modal: true
    dim: false
    focus: true

    background: Rectangle {
        color: "#0f151b"
        border.color: "#00f5d4"
        radius: 8
    }

    function targetColor(target) {
        var t = String(target).toLowerCase();
        return t === "human" ? "#ff5a36" : (t === "vehicle" ? "#2d8cff" : (t === "face" ? "#b45cff" : "#2ecc71"));
    }

    function canPlay(entry) {
        return entry.recorderIp !== "" && entry.channel > 0 && entry.epochMs > 0;
    }

    function videoGone(entry) {
        var rev = HikvisionRecordingSpan.revision;
        if (rev < 0 || !panel.canPlay(entry))
            return false;
        var oldest = HikvisionRecordingSpan.oldestMs(entry.recorderIp, entry.channel);
        return oldest > 0 && (entry.epochMs - panel.leadInSeconds * 1000) < oldest;
    }

    function playEntry(entry) {
        if (!panel.canPlay(entry) || !panel.host)
            return;
        if (!panel.host.openPlaybackAt(entry.recorderIp, entry.channel, entry.epochMs - panel.leadInSeconds * 1000))
            panel.host.showNotice(qsTr("This camera's recorder is not in the saved list"), "#ff9f43", 5000);
        else if (panel.videoGone(entry))
            panel.host.showNotice(qsTr("The recorder no longer has video from that time, so playback may be empty"), "#ff9f43", 5000);
    }

    function entryIndexOf(entry) {
        var key = panel.entryKey(entry);
        for (var i = 0; i < panel.entries.length; ++i) {
            if (panel.entryKey(panel.entries[i]) === key)
                return i;
        }
        return -1;
    }

    // Oldest picture first, so Right moves toward the newest. The list itself shows the newest row at the top.
    // An entry with no picture is skipped. A tracking or face entry keeps its snapshots in time order.
    function pictureItems() {
        var items = [];
        for (var i = panel.entries.length - 1; i >= 0; --i) {
            var e = panel.entries[i];
            if (!e.picture)
                continue;
            var pics = (e.pictures && e.pictures.length > 0) ? e.pictures : [e.picture];
            for (var k = 0; k < pics.length; ++k) {
                items.push({
                    "path": pics[k],
                    "entryIndex": i,
                    "caption": (e.time || "") + "   " + (e.target || "") + "   " + (e.kind || "") + "   " + (e.camera || "")
                               + (pics.length > 1 ? "   (" + (k + 1) + "/" + pics.length + ")" : "")
                });
            }
        }
        return items;
    }

    function showPicture(entry) {
        if (!entry || !entry.picture)
            return;
        var items = panel.pictureItems();
        var idx = panel.entryIndexOf(entry);
        var start = 0;
        for (var i = 0; i < items.length; ++i) {
            if (items[i].entryIndex === idx && items[i].path === entry.picture) {
                start = i;
                break;
            }
        }
        preview.items = items;
        if (preview.shown !== start)
            preview.shown = start;
        else if (items.length > 0)
            panel.selectRow(items[start].entryIndex);
        preview.show();
        preview.raise();
        preview.requestActivate();
    }

    function beginLoad() {
        panel.loading = true;
        loadTimer.restart();
    }

    function entryKey(entry) {
        if (!entry)
            return "";
        if (entry.raw)
            return entry.raw;
        return (entry.time || "") + "|" + (entry.ip || "") + "|" + (entry.kind || "") + "|" + (entry.camera || "");
    }

    function selectRow(i) {
        if (i < 0 || i >= panel.entries.length)
            return;
        panel.selectedKey = panel.entryKey(panel.entries[i]);
        list.currentIndex = i;
        list.positionViewAtIndex(i, ListView.Contain);
    }

    function restoreSelection() {
        if (panel.selectedKey === "") {
            list.currentIndex = -1;
            return;
        }
        for (var i = 0; i < panel.entries.length; ++i) {
            if (panel.entryKey(panel.entries[i]) === panel.selectedKey) {
                list.currentIndex = i;
                return;
            }
        }
        list.currentIndex = -1;
    }

    function chooseCount(n) {
        panel.countMenuOpen = false;
        if (n === panel.shownCount)
            return;
        panel.shownCountEdited(n);
        if (panel.opened)
            panel.beginLoad();
    }

    function load() {
        var n = panel.shownCount;
        var allowed = false;
        for (var c = 0; c < panel.countChoices.length; ++c) {
            if (panel.countChoices[c] === n)
                allowed = true;
        }
        if (!allowed)
            n = 20;
        var r = HikvisionEvents.readDetections(0, n, Context.configDirPath(), "", 0, 0, "", "", "", "");
        panel.entries = (r && r.entries) ? r.entries : [];
        panel.loading = false;
        Qt.callLater(panel.restoreSelection);
    }

    onOpened: panel.beginLoad()
    onClosed: panel.countMenuOpen = false

    Timer {
        id: loadTimer
        interval: 1
        repeat: false
        onTriggered: panel.load()
    }

    Window {
        id: preview
        // Pictures oldest first. Right goes to the next newest, Left to an older one.
        property var items: []
        property int shown: 0
        width: 720
        height: 480
        minimumWidth: 320
        minimumHeight: 240
        color: "#0f151b"
        title: qsTr("Event picture")
        flags: Qt.Window | Qt.WindowStaysOnTopHint
        onShownChanged: {
            var it = preview.items.length > preview.shown ? preview.items[preview.shown] : null;
            if (it)
                panel.selectRow(it.entryIndex);
        }

        Shortcut { sequence: "Left"; enabled: preview.active && preview.shown > 0; onActivated: preview.shown-- }
        Shortcut { sequence: "Right"; enabled: preview.active && preview.shown < preview.items.length - 1; onActivated: preview.shown++ }

        Text {
            anchors.left: parent.left
            anchors.right: stepRow.left
            anchors.verticalCenter: stepRow.verticalCenter
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            text: preview.items.length > 0 ? preview.items[preview.shown].caption : ""
            color: "#eeeeee"
            font.pixelSize: 13
            elide: Text.ElideRight
        }

        Row {
            id: stepRow
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: 6
            spacing: 6
            height: 32

            Button {
                visible: preview.items.length > 1
                text: "\u2039"
                enabled: preview.shown > 0
                onClicked: preview.shown--
                ToolTip.visible: hovered
                ToolTip.delay: 500
                ToolTip.text: qsTr("Older picture (Left key)")
            }
            Text {
                visible: preview.items.length > 1
                text: (preview.shown + 1) + " / " + preview.items.length
                color: "#cccccc"
                font.pixelSize: 13
                anchors.verticalCenter: parent.verticalCenter
            }
            Button {
                visible: preview.items.length > 1
                text: "\u203a"
                enabled: preview.shown < preview.items.length - 1
                onClicked: preview.shown++
                ToolTip.visible: hovered
                ToolTip.delay: 500
                ToolTip.text: qsTr("Next newest picture (Right key)")
            }
        }

        Image {
            anchors.top: stepRow.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 8
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            cache: false
            smooth: true
            source: preview.items.length > 0 ? ("file://" + preview.items[preview.shown].path) : ""
            sourceSize.width: 1280
            sourceSize.height: 720
        }
    }

    contentItem: ColumnLayout {
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            z: panel.countMenuOpen ? 2 : 0

            Text {
                text: qsTr("Recent detections")
                color: "#00f5d4"
                font.bold: true
                font.pixelSize: 14
                Layout.fillWidth: true
                elide: Text.ElideRight
            }

            Text {
                text: qsTr("Show")
                color: "#8899aa"
                font.pixelSize: 12
            }

            Item {
                id: countPicker
                Layout.preferredWidth: 72
                Layout.preferredHeight: 28
                z: 2

                Rectangle {
                    anchors.fill: parent
                    radius: 4
                    color: countHit.containsMouse ? "#3a4550" : "#1c242c"
                    border.width: 1
                    border.color: panel.countMenuOpen || countHit.containsMouse ? "#00f5d4" : "#2a3540"
                    Text {
                        anchors.centerIn: parent
                        text: panel.shownCount
                        color: "#eeeeee"
                        font.pixelSize: 12
                    }
                    MouseArea {
                        id: countHit
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: panel.countMenuOpen = !panel.countMenuOpen
                        ToolTip.visible: containsMouse && !panel.countMenuOpen
                        ToolTip.delay: 500
                        ToolTip.text: qsTr("How many of the newest detections to list")
                    }
                }

                Rectangle {
                    visible: panel.countMenuOpen
                    y: parent.height + 2
                    width: parent.width
                    height: countCol.implicitHeight + 2
                    color: "#0f151b"
                    border.color: "#00f5d4"
                    radius: 4
                    Column {
                        id: countCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.topMargin: 1
                        Repeater {
                            model: panel.countChoices
                            delegate: Rectangle {
                                width: countCol.width
                                height: 26
                                color: countChoice.containsMouse || modelData === panel.shownCount ? "#14332e" : "transparent"
                                Text {
                                    anchors.centerIn: parent
                                    text: modelData
                                    color: "#eeeeee"
                                    font.pixelSize: 12
                                }
                                MouseArea {
                                    id: countChoice
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: panel.chooseCount(modelData)
                                }
                            }
                        }
                    }
                }
            }

            Button {
                text: qsTr("Refresh")
                onClicked: panel.beginLoad()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 22
            color: "#1c242c"
            radius: 4

            Row {
                anchors.fill: parent
                anchors.leftMargin: 8
                spacing: 6
                Text { width: 88; height: parent.height; text: qsTr("Picture"); color: "#00f5d4"; font.bold: true; font.pixelSize: 11; verticalAlignment: Text.AlignVCenter }
                Text { width: 156; height: parent.height; text: qsTr("Time"); color: "#00f5d4"; font.bold: true; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter }
                Text { width: 70; height: parent.height; text: qsTr("Target"); color: "#00f5d4"; font.bold: true; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter }
                Text { width: 108; height: parent.height; text: qsTr("Type"); color: "#00f5d4"; font.bold: true; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter }
                Text { width: parent.width - 88 - 156 - 70 - 108 - 36 - 30; height: parent.height; text: qsTr("Camera"); color: "#00f5d4"; font.bold: true; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }
            }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: panel.entries
            currentIndex: -1
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: Rectangle {
                id: row
                width: list.width
                height: 62
                color: index === list.currentIndex ? "#14332e"
                       : (rowArea.containsMouse ? "#22303a" : (index % 2 === 0 ? "#141b22" : "transparent"))
                border.width: index === list.currentIndex ? 1 : 0
                border.color: "#00f5d4"
                readonly property bool playable: panel.canPlay(modelData)
                readonly property bool gone: panel.videoGone(modelData)

                MouseArea {
                    id: rowArea
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton
                    onClicked: {
                        panel.countMenuOpen = false;
                        panel.selectRow(index);
                    }
                    onDoubleClicked: panel.playEntry(modelData)
                    ToolTip.visible: containsMouse && row.playable
                    ToolTip.delay: 700
                    ToolTip.text: qsTr("Double-click to play the recording %1 seconds before this moment").arg(panel.leadInSeconds)
                }

                Row {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 4
                    spacing: 6

                    Item {
                        width: 88
                        height: parent.height
                        Image {
                            anchors.centerIn: parent
                            width: 84
                            height: 48
                            visible: modelData.picture !== ""
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            cache: false
                            source: modelData.picture !== "" ? ("file://" + modelData.picture) : ""
                            sourceSize.width: 168
                            sourceSize.height: 96
                            MouseArea {
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: {
                                    panel.countMenuOpen = false;
                                    panel.selectRow(index);
                                    panel.showPicture(modelData);
                                }
                                ToolTip.visible: containsMouse
                                ToolTip.delay: 400
                                ToolTip.text: qsTr("Show this picture")
                            }
                        }
                        Rectangle {
                            anchors.centerIn: parent
                            width: 84
                            height: 48
                            visible: modelData.picture === ""
                            color: "#1c242c"
                            radius: 3
                            Text {
                                anchors.centerIn: parent
                                text: "\u2013"
                                color: "#445566"
                                font.pixelSize: 12
                            }
                        }
                    }

                    Text {
                        width: 156
                        height: parent.height
                        text: modelData.time || ""
                        color: "#eeeeee"
                        font.pixelSize: 12
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                    Text {
                        width: 70
                        height: parent.height
                        text: modelData.target || ""
                        color: panel.targetColor(modelData.target)
                        font.pixelSize: 12
                        font.bold: true
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                    Text {
                        width: 108
                        height: parent.height
                        text: modelData.kind !== "" ? modelData.kind : "\u2013"
                        color: modelData.kind !== "" ? "#eeeeee" : "#667788"
                        font.pixelSize: 12
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                    Text {
                        width: parent.width - 88 - 156 - 70 - 108 - 28 - 30
                        height: parent.height
                        text: modelData.camera || ""
                        color: "#eeeeee"
                        font.pixelSize: 12
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                    Item {
                        width: 28
                        height: parent.height
                        Text {
                            anchors.centerIn: parent
                            visible: row.playable
                            text: "\u25B6"
                            font.pixelSize: 11
                            color: row.gone ? "#667788" : "#00f5d4"
                        }
                    }
                }
            }

            Text {
                anchors.centerIn: parent
                visible: !panel.loading && panel.entries.length === 0
                text: qsTr("No detections logged yet")
                color: "#8899aa"
                font.pixelSize: 13
            }

            Text {
                anchors.centerIn: parent
                visible: panel.loading && panel.entries.length === 0
                text: qsTr("Loading events")
                color: "#8899aa"
                font.pixelSize: 13
            }
        }
    }
}
