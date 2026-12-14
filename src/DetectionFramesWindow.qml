import QtQuick 2.11
import QtQuick.Window 2.11
import QtQuick.Layouts 1.11
import QtQuick.Controls 2.4
import CCTV_Viewer.Core 1.0
import CCTV_Viewer.Utils 1.0

// One place to switch the detection frame and the detection sound for every camera, instead of
// right-clicking each tile. The frame lists are the same ones the tile's right-click item writes
// (targetOffCameras for cameras with their own connection, targetNvrOnCameras for cameras behind a
// recorder). The sound list is targetSoundOnCameras. A camera is quiet until that tick is on.
Window {
    id: win

    width: 1080
    height: 620
    minimumWidth: 960
    minimumHeight: 320
    color: "#0f151b"
    title: qsTr("Detection frame, sound, and event source per camera")
    flags: Qt.Window | Qt.WindowStaysOnTopHint

    // The tick columns and the source column. A recorder's buttons use the same
    // widths, so the ticks sit under All on / All off and the choice sits under Camera / NVR.
    readonly property int frameColumn: 230
    readonly property int soundColumn: 200
    readonly property int sourceColumn: 230
    readonly property int columnGap: 36

    // rows is every camera, for the switches. ownRows stays with the buttons for
    // cameras that have their own connection. nvrRows is the recorder list that scrolls.
    property var rows: []
    property var ownRows: []
    property var nvrRows: []

    function parseList(text) {
        try {
            var l = JSON.parse(text || "[]");
            return Array.isArray(l) ? l : [];
        } catch (e) {
            return [];
        }
    }

    function byName(a, b) {
        var an = (a.name || "").toLowerCase();
        var bn = (b.name || "").toLowerCase();
        if (an < bn) return -1;
        if (an > bn) return 1;
        return 0;
    }

    function reload() {
        var singles = [];
        var duals = [];
        var nvrs = [];
        var list = [];
        try { list = JSON.parse(rootWindow.hikvisionRecordersJson || "[]"); } catch (e) {}
        for (var i = 0; i < list.length; ++i) {
            var rec = list[i];
            if (rec.streamUrl)
                continue; // a saved RTSP or HTTP address has no detection events
            var ip = (rec.ip || "").trim().split(":")[0];
            if (ip === "")
                continue;
            var cams = rec.cameras || [];
            var item = { name: rec.name || ip, ip: ip, cams: cams };
            if (cams.length > 2)
                nvrs.push(item);
            else if (cams.length === 2)
                duals.push(item);
            else
                singles.push(item);
        }
        var own = singles.concat(duals);
        own.sort(win.byName);
        nvrs.sort(win.byName);

        var ownOut = [];
        var nvrOut = [];
        // A camera with its own connection is one box, dual-lens included, in name order.
        for (var g = 0; g < own.length; ++g)
            ownOut.push({ header: false, standalone: true, key: own[g].ip, label: own[g].name, group: own[g].ip });
        for (var n = 0; n < nvrs.length; ++n) {
            var nvr = nvrs[n];
            var channels = Utils.sortByChannel(nvr.cams);
            nvrOut.push({ header: true, label: nvr.name, group: nvr.ip });
            for (var j = 0; j < channels.length; ++j) {
                var ch = parseInt(channels[j].channelId);
                nvrOut.push({ header: false, standalone: false, key: nvr.ip + "#" + ch, group: nvr.ip,
                              label: qsTr("Ch. %1  %2").arg(ch).arg(channels[j].customName || channels[j].name || qsTr("Camera %1").arg(ch)) });
            }
        }
        win.ownRows = ownOut;
        win.nvrRows = nvrOut;
        win.rows = ownOut.concat(nvrOut);
    }

    function rowsHeight(list) {
        var h = 0;
        for (var i = 0; i < list.length; ++i)
            h += list[i].header ? 84 : 36;
        return h;
    }

    function isOn(row, offText, nvrText) {
        if (row.standalone)
            return win.parseList(offText).indexOf(row.key) < 0;
        return win.parseList(nvrText).indexOf(row.key) >= 0;
    }

    // Switch a set of cameras at once. group "" is the top pair: cameras with their own connection.
    // A recorder name is that recorder's header pair, and it leaves every other camera as it is.
    function setMany(group, on) {
        var own = group === "";
        var list = win.parseList(own ? generalSettings.targetOffCameras : generalSettings.targetNvrOnCameras);
        for (var i = 0; i < win.rows.length; ++i) {
            var r = win.rows[i];
            if (r.header || r.standalone !== own || (!own && r.group !== group))
                continue;
            var at = list.indexOf(r.key);
            // A camera with its own connection is listed while its frame is off. A recorder channel is listed while its frame is on.
            if (own) {
                if (on && at >= 0) list.splice(at, 1);
                else if (!on && at < 0) list.push(r.key);
            } else {
                if (on && at < 0) list.push(r.key);
                else if (!on && at >= 0) list.splice(at, 1);
            }
        }
        var saved = JSON.stringify(list);
        if (own)
            generalSettings.targetOffCameras = saved;
        else
            rootWindow.setTargetNvrOnCameras(saved);
    }

    // Where a camera behind a recorder gets its reports from: its own choice, else the general setting.
    function sourceOf(key, overridesText) {
        var o = {};
        try { o = JSON.parse(overridesText || "{}"); } catch (e) {}
        var v = o[key];
        if (v === "camera" || v === "recorder")
            return v;
        return generalSettings.targetSource === "recorder" ? "recorder" : "camera";
    }

    // Stores the choice. A choice equal to the general setting is not kept, so changing the general setting later still works.
    function setSource(key, value) {
        var o = {};
        try { o = JSON.parse(generalSettings.targetSourceOverrides || "{}"); } catch (e) {}
        var general = generalSettings.targetSource === "recorder" ? "recorder" : "camera";
        if (value === general)
            delete o[key];
        else
            o[key] = value;
        generalSettings.targetSourceOverrides = JSON.stringify(o);
    }

    function setSourceMany(group, value) {
        for (var i = 0; i < win.rows.length; ++i) {
            var r = win.rows[i];
            if (!r.header && !r.standalone && r.group === group)
                win.setSource(r.key, value);
        }
    }

    function soundList() {
        return win.parseList(generalSettings.targetSoundOnCameras);
    }

    function isSoundOn(row) {
        return win.soundList().indexOf(row.key) >= 0;
    }

    // The sound starts off. A listed camera plays it, whether it has its own connection or sits behind a recorder.
    function setSoundMany(group, on) {
        var own = group === "";
        var list = win.soundList();
        for (var i = 0; i < win.rows.length; ++i) {
            var r = win.rows[i];
            if (r.header || r.standalone !== own || (!own && r.group !== group))
                continue;
            var at = list.indexOf(r.key);
            if (on && at < 0)
                list.push(r.key);
            else if (!on && at >= 0)
                list.splice(at, 1);
        }
        generalSettings.targetSoundOnCameras = JSON.stringify(list);
    }

    function setSoundOne(row, on) {
        var list = win.soundList();
        var at = list.indexOf(row.key);
        if (on && at < 0)
            list.push(row.key);
        else if (!on && at >= 0)
            list.splice(at, 1);
        generalSettings.targetSoundOnCameras = JSON.stringify(list);
    }

    function setOne(row, on) {
        var off = win.parseList(generalSettings.targetOffCameras);
        var nvr = win.parseList(generalSettings.targetNvrOnCameras);
        if (row.standalone) {
            var a = off.indexOf(row.key);
            if (on && a >= 0) off.splice(a, 1);
            else if (!on && a < 0) off.push(row.key);
            generalSettings.targetOffCameras = JSON.stringify(off);
        } else {
            var b = nvr.indexOf(row.key);
            if (on && b < 0) nvr.push(row.key);
            else if (!on && b >= 0) nvr.splice(b, 1);
            rootWindow.setTargetNvrOnCameras(JSON.stringify(nvr));
        }
    }

    onVisibleChanged: {
        if (visible)
            win.reload();
    }

    onClosing: {
        win.destroy();
    }

    Component {
        id: rowLine
        Item {
            id: rowItem
            width: ListView.view.width
            height: modelData.header ? 84 : 36

            Rectangle {
                anchors.fill: parent
                color: modelData.header ? "#162028" : (index % 2 === 0 ? "#1a2632" : "#10161c")
            }

            // Re-read whenever either list changes.
            readonly property bool frameOn: !modelData.header && win.isOn(modelData, generalSettings.targetOffCameras, generalSettings.targetNvrOnCameras)
            readonly property bool soundOn: !modelData.header && win.isSoundOn(modelData)

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                spacing: 8
                visible: modelData.header

                Text {
                    text: modelData.label
                    color: "#00f5d4"
                    font { pixelSize: 12; bold: true }
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    elide: Text.ElideRight
                }
                ColumnLayout {
                    Layout.preferredWidth: win.frameColumn
                    Layout.minimumWidth: win.frameColumn
                    Layout.maximumWidth: win.frameColumn
                    spacing: 4

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Detection frame")
                        color: "#8898a6"
                        font.pixelSize: 11
                        horizontalAlignment: Text.AlignHCenter
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Button { text: qsTr("All on"); Layout.fillWidth: true; onClicked: win.setMany(modelData.group, true) }
                        Button { text: qsTr("All off"); Layout.fillWidth: true; onClicked: win.setMany(modelData.group, false) }
                    }
                }
                Item {
                    Layout.preferredWidth: win.columnGap
                    Layout.minimumWidth: win.columnGap
                    Layout.maximumWidth: win.columnGap
                    Layout.fillHeight: true
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: 1
                        color: "#4a5c6a"
                    }
                }
                ColumnLayout {
                    Layout.preferredWidth: win.soundColumn
                    Layout.minimumWidth: win.soundColumn
                    Layout.maximumWidth: win.soundColumn
                    spacing: 4

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Detection sound")
                        color: "#8898a6"
                        font.pixelSize: 11
                        horizontalAlignment: Text.AlignHCenter
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Button { text: qsTr("All on"); Layout.fillWidth: true; onClicked: win.setSoundMany(modelData.group, true) }
                        Button { text: qsTr("All off"); Layout.fillWidth: true; onClicked: win.setSoundMany(modelData.group, false) }
                    }
                }
                Item {
                    Layout.preferredWidth: win.columnGap
                    Layout.minimumWidth: win.columnGap
                    Layout.maximumWidth: win.columnGap
                    Layout.fillHeight: true
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: 1
                        color: "#4a5c6a"
                    }
                }
                ColumnLayout {
                    Layout.preferredWidth: win.sourceColumn
                    Layout.minimumWidth: win.sourceColumn
                    Layout.maximumWidth: win.sourceColumn
                    spacing: 4

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Event source")
                        color: "#8898a6"
                        font.pixelSize: 11
                        horizontalAlignment: Text.AlignHCenter
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Button {
                            text: qsTr("Camera")
                            Layout.fillWidth: true
                            onClicked: win.setSourceMany(modelData.group, "camera")
                        }
                        Button {
                            text: qsTr("NVR")
                            Layout.fillWidth: true
                            onClicked: win.setSourceMany(modelData.group, "recorder")
                        }
                    }
                }
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                spacing: 8
                visible: !modelData.header

                Text {
                    Layout.fillWidth: true
                    leftPadding: modelData.standalone === true ? 0 : 16
                    text: modelData.label
                    color: "#d0d6dc"
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }

                Item {
                    Layout.preferredWidth: win.frameColumn
                    Layout.minimumWidth: win.frameColumn
                    Layout.maximumWidth: win.frameColumn
                    Layout.fillHeight: true

                    CheckBox {
                        anchors.centerIn: parent
                        checked: rowItem.frameOn
                        onToggled: win.setOne(modelData, checked)
                        ToolTip.visible: hovered
                        ToolTip.delay: 600
                        ToolTip.text: qsTr("Draw the detection frame and label on this camera's tile. The detection log keeps every report either way.")
                    }
                }

                Item {
                    Layout.preferredWidth: win.columnGap
                    Layout.minimumWidth: win.columnGap
                    Layout.maximumWidth: win.columnGap
                    Layout.fillHeight: true
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: 1
                        color: "#4a5c6a"
                    }
                }

                Item {
                    Layout.preferredWidth: win.soundColumn
                    Layout.minimumWidth: win.soundColumn
                    Layout.maximumWidth: win.soundColumn
                    Layout.fillHeight: true

                    CheckBox {
                        anchors.centerIn: parent
                        checked: rowItem.soundOn
                        onToggled: win.setSoundOne(modelData, checked)
                        ToolTip.visible: hovered
                        ToolTip.delay: 600
                        ToolTip.text: qsTr("Play the detection sound on this camera. The same camera waits 10 seconds before it plays again.")
                    }
                }

                Item {
                    Layout.preferredWidth: win.columnGap
                    Layout.minimumWidth: win.columnGap
                    Layout.maximumWidth: win.columnGap
                    Layout.fillHeight: true
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: 1
                        color: "#4a5c6a"
                    }
                }

                Item {
                    Layout.preferredWidth: win.sourceColumn
                    Layout.minimumWidth: win.sourceColumn
                    Layout.maximumWidth: win.sourceColumn
                    Layout.fillHeight: true

                    Text {
                        anchors.centerIn: parent
                        visible: modelData.standalone === true
                        text: qsTr("Stand Alone Camera")
                        color: "#6f7f8c"
                        font.pixelSize: 11
                    }

                    ComboBox {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        visible: modelData.standalone !== true
                        height: 26
                        font.pixelSize: 11
                        model: [qsTr("Camera"), qsTr("NVR")]
                        currentIndex: win.sourceOf(modelData.key, generalSettings.targetSourceOverrides) === "recorder" ? 1 : 0
                        onActivated: win.setSource(modelData.key, index === 1 ? "recorder" : "camera")
                        ToolTip.visible: hovered
                        ToolTip.delay: 600
                        ToolTip.text: qsTr("Where this camera's detection events are read from. One place only, so nothing is logged twice.")
                    }
                }
            }
        }
    }

    Flickable {
        id: scroller
        anchors.fill: parent
        anchors.margins: 12
        contentWidth: width
        contentHeight: page.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        ColumnLayout {
        id: page
        width: scroller.width
        spacing: 8

        Text {
            Layout.fillWidth: true
            visible: !generalSettings.showTargetIndicator
            text: qsTr("The detection frame is switched off in the settings, so no camera shows one. Turn it on there first. The sound tick still plays the chosen sound.")
            color: "#e0a040"
            font.pixelSize: 11
            wrapMode: Text.Wrap
        }

        Text {
            Layout.fillWidth: true
            text: qsTr("Detection frame")
            color: "#00f5d4"
            font.pixelSize: 13
            font.bold: true
        }

        Text {
            Layout.fillWidth: true
            text: qsTr("The tick draws the frame and label on that camera's tile. The detection log keeps every report whether the tick is on or off. Detection sound plays the sound chosen in the settings. It starts off. The same camera waits 10 seconds before it plays again.")
            color: "#8898a6"
            font.pixelSize: 11
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            spacing: 8

            Text {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                text: qsTr("Cameras with their own connection")
                color: "#6f7f8c"
                font.pixelSize: 11
                elide: Text.ElideRight
                wrapMode: Text.Wrap
            }
            ColumnLayout {
                Layout.preferredWidth: win.frameColumn
                Layout.minimumWidth: win.frameColumn
                Layout.maximumWidth: win.frameColumn
                spacing: 4

                Text {
                    Layout.fillWidth: true
                    text: qsTr("Detection frame")
                    color: "#8898a6"
                    font.pixelSize: 11
                    horizontalAlignment: Text.AlignHCenter
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Button { text: qsTr("All on"); Layout.fillWidth: true; onClicked: win.setMany("", true) }
                    Button { text: qsTr("All off"); Layout.fillWidth: true; onClicked: win.setMany("", false) }
                }
            }
            Item {
                Layout.preferredWidth: win.columnGap
                Layout.minimumWidth: win.columnGap
                Layout.maximumWidth: win.columnGap
            }
            ColumnLayout {
                Layout.preferredWidth: win.soundColumn
                Layout.minimumWidth: win.soundColumn
                Layout.maximumWidth: win.soundColumn
                spacing: 4

                Text {
                    Layout.fillWidth: true
                    text: qsTr("Detection sound")
                    color: "#8898a6"
                    font.pixelSize: 11
                    horizontalAlignment: Text.AlignHCenter
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Button { text: qsTr("All on"); Layout.fillWidth: true; onClicked: win.setSoundMany("", true) }
                    Button { text: qsTr("All off"); Layout.fillWidth: true; onClicked: win.setSoundMany("", false) }
                }
            }
            Item {
                Layout.preferredWidth: win.columnGap
                Layout.minimumWidth: win.columnGap
                Layout.maximumWidth: win.columnGap
            }
            Item {
                Layout.preferredWidth: win.sourceColumn
                Layout.minimumWidth: win.sourceColumn
                Layout.maximumWidth: win.sourceColumn
            }
        }

        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: win.rowsHeight(win.ownRows)
            visible: win.ownRows.length > 0
            interactive: false
            model: win.ownRows
            delegate: rowLine
        }

        Text {
            Layout.fillWidth: true
            text: qsTr("Event source")
            color: "#00f5d4"
            font.pixelSize: 13
            font.bold: true
        }

        Text {
            Layout.fillWidth: true
            text: qsTr("A camera behind a recorder is read from the camera or from the NVR. One place only, so nothing is logged twice. A camera with its own connection always uses that connection.")
            color: "#8898a6"
            font.pixelSize: 11
            wrapMode: Text.Wrap
        }

        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: win.rowsHeight(win.nvrRows)
            visible: win.nvrRows.length > 0
            interactive: false
            model: win.nvrRows
            delegate: rowLine
        }
        }
    }
}
