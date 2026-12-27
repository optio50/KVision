import QtQuick 2.11
import QtQuick.Window 2.11
import QtQuick.Layouts 1.11
import QtQuick.Controls 2.4
import CCTV_Viewer.Hikvision 1.0

// The result of "Camera clock and firmware > Check all": a table of camera name, address, and firmware version.
// Rows appear as each camera answers. Click a heading to sort. Click it again to reverse. It only reads.
Window {
    id: win

    width: 720
    height: 520
    minimumWidth: 560
    minimumHeight: 300
    color: "#0f151b"
    title: qsTr("Camera firmware")
    flags: Qt.Window | Qt.WindowStaysOnTopHint

    property var results: []
    property bool running: false
    property string progressText: ""
    // -1 until a heading is clicked. 0 name, 1 address, 2 firmware.
    property int sortColumn: -1
    property bool sortAscending: true

    readonly property int addressWidth: 148
    readonly property int firmwareWidth: 210
    readonly property int rowMargin: 12

    function nameWidth(rowWidth) {
        return Math.max(80, rowWidth - 24 - win.addressWidth - win.firmwareWidth);
    }

    function firmwareText(card) {
        if (card.firmware !== undefined && card.firmware !== "")
            return card.firmware;
        if (card.summary !== undefined && card.summary !== "")
            return card.summary;
        return "\u2014";
    }

    function firmwareKnown(card) {
        return card.firmware !== undefined && card.firmware !== "";
    }

    function columnText(card, column) {
        if (!card)
            return "";
        if (column === 1)
            return card.camIp !== undefined ? String(card.camIp) : "";
        if (column === 2)
            return win.firmwareText(card);
        return card.name !== undefined ? String(card.name) : "";
    }

    // Numbers compare as numbers, so 192.168.20.9 comes before 192.168.20.10
    // and V5.7.2 comes before V5.7.10.
    function naturalCompare(a, b) {
        var left = String(a).toLowerCase();
        var right = String(b).toLowerCase();
        var re = /(\d+)|(\D+)/g;
        var aa = left.match(re) || [];
        var bb = right.match(re) || [];
        var n = Math.max(aa.length, bb.length);
        for (var i = 0; i < n; ++i) {
            var as = i < aa.length ? aa[i] : "";
            var bs = i < bb.length ? bb[i] : "";
            if (/^\d+$/.test(as) && /^\d+$/.test(bs)) {
                var d = parseInt(as, 10) - parseInt(bs, 10);
                if (d !== 0)
                    return d > 0 ? 1 : -1;
            } else if (as !== bs) {
                return as < bs ? -1 : 1;
            }
        }
        return 0;
    }

    function ordered(list) {
        if (win.sortColumn < 0)
            return list;
        var copy = list.slice();
        var column = win.sortColumn;
        var up = win.sortAscending;
        copy.sort(function(a, b) {
            var c = win.naturalCompare(win.columnText(a, column), win.columnText(b, column));
            if (c === 0)
                c = win.naturalCompare(win.columnText(a, 0), win.columnText(b, 0));
            if (c === 0)
                c = win.naturalCompare(win.columnText(a, 1), win.columnText(b, 1));
            return up ? c : -c;
        });
        return copy;
    }

    function setSort(column) {
        if (win.sortColumn === column)
            win.sortAscending = !win.sortAscending;
        else {
            win.sortColumn = column;
            win.sortAscending = true;
        }
        win.results = win.ordered(win.results);
    }

    function sortMark(column) {
        if (win.sortColumn !== column)
            return "";
        return win.sortAscending ? " \u25B2" : " \u25BC";
    }

    // Replaces the row of the same camera, or adds it, then keeps the chosen order.
    function put(card) {
        var list = win.results.slice();
        for (var i = 0; i < list.length; ++i) {
            if (list[i].key === card.key) {
                list[i] = card;
                win.results = win.ordered(list);
                return;
            }
        }
        list.push(card);
        win.results = win.ordered(list);
    }

    function run() {
        if (HikvisionBackup.ruleBusy)
            return;
        win.results = [];
        win.running = true;
        win.progressText = "";
        HikvisionBackup.checkHealthAll();
    }

    onClosing: {
        win.destroy();
    }

    Connections {
        target: HikvisionBackup
        function onHealthAllItem(card) { win.put(card); }
        function onHealthAllProgress(name, done, total) {
            win.progressText = qsTr("Asking %1 of %2: %3").arg(done).arg(total).arg(name);
        }
        function onHealthAllFinished(summary, ok) {
            win.running = false;
            win.progressText = "";
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 8

        RowLayout {
            Layout.fillWidth: true

            Text {
                text: win.running
                      ? (win.progressText !== "" ? win.progressText : qsTr("Asking the cameras..."))
                      : qsTr("%1 camera(s)").arg(win.results.length)
                color: "#8899aa"
                font.pixelSize: 12
                Layout.fillWidth: true
                elide: Text.ElideRight
            }

            Button {
                text: qsTr("Check again")
                enabled: !win.running && !HikvisionBackup.ruleBusy
                onClicked: win.run()
                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: qsTr("Ask every camera again (read only).")
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "#0c1218"
            radius: 4
            border.color: "#2a3540"
            border.width: 1

            Column {
                anchors.fill: parent
                anchors.margins: 1

                Rectangle {
                    id: header
                    width: parent.width
                    height: 32
                    color: "#1c242c"
                    radius: 3

                    Row {
                        x: win.rowMargin
                        y: 0
                        width: parent.width - win.rowMargin * 2
                        height: parent.height
                        spacing: 12

                        Item {
                            id: nameHead
                            width: win.nameWidth(parent.width)
                            height: parent.height

                            Text {
                                width: parent.width
                                text: qsTr("Camera") + win.sortMark(0)
                                color: nameHeadHover.containsMouse ? "#7dffe8" : "#00f5d4"
                                font.pixelSize: 12
                                font.bold: true
                                elide: Text.ElideRight
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            MouseArea {
                                id: nameHeadHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: win.setSort(0)
                            }
                            ToolTip.visible: nameHeadHover.containsMouse
                            ToolTip.delay: 600
                            ToolTip.text: qsTr("Sort by camera name")
                        }
                        Item {
                            id: addressHead
                            width: win.addressWidth
                            height: parent.height

                            Text {
                                width: parent.width
                                text: qsTr("Address") + win.sortMark(1)
                                color: addressHeadHover.containsMouse ? "#7dffe8" : "#00f5d4"
                                font.pixelSize: 12
                                font.bold: true
                                elide: Text.ElideRight
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            MouseArea {
                                id: addressHeadHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: win.setSort(1)
                            }
                            ToolTip.visible: addressHeadHover.containsMouse
                            ToolTip.delay: 600
                            ToolTip.text: qsTr("Sort by address")
                        }
                        Item {
                            id: firmwareHead
                            width: win.firmwareWidth
                            height: parent.height

                            Text {
                                width: parent.width
                                text: qsTr("Firmware") + win.sortMark(2)
                                color: firmwareHeadHover.containsMouse ? "#7dffe8" : "#00f5d4"
                                font.pixelSize: 12
                                font.bold: true
                                elide: Text.ElideRight
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            MouseArea {
                                id: firmwareHeadHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: win.setSort(2)
                            }
                            ToolTip.visible: firmwareHeadHover.containsMouse
                            ToolTip.delay: 600
                            ToolTip.text: qsTr("Sort by firmware")
                        }
                    }
                }

                ListView {
                    id: list
                    width: parent.width
                    height: parent.height - header.height
                    clip: true
                    model: win.results
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    delegate: Item {
                        width: list.width
                        height: 30

                        Rectangle {
                            anchors.fill: parent
                            color: index % 2 === 0 ? "#10161c" : "#141b22"
                        }

                        Row {
                            x: win.rowMargin
                            width: parent.width - win.rowMargin * 2
                            height: parent.height
                            spacing: 12

                            Text {
                                width: win.nameWidth(parent.width)
                                text: modelData.name
                                color: "#eeeeee"
                                font.pixelSize: 13
                                elide: Text.ElideRight
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                width: win.addressWidth
                                text: modelData.camIp !== undefined ? modelData.camIp : ""
                                color: "#c8d2dc"
                                font.pixelSize: 13
                                font.family: "monospace"
                                elide: Text.ElideRight
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                width: win.firmwareWidth
                                text: win.firmwareText(modelData)
                                color: win.firmwareKnown(modelData) ? "#eeeeee" : "#e8b86a"
                                font.pixelSize: 13
                                elide: Text.ElideRight
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }
                    }
                }
            }
        }
    }
}
