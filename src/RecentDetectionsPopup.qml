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
    property var enhancedFiles: ({})
    property var enhanceJobs: ({})
    property int enhanceEpoch: 0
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
                    "target": e.target || "",
                    "box": (k === 0 && e.box && e.box.length >= 4) ? e.box : [],
                    "caption": (e.time || "") + "   " + (e.target || "") + "   " + (e.kind || "") + "   " + (e.camera || "")
                               + (pics.length > 1 ? "   (" + (k + 1) + "/" + pics.length + ")" : "")
                });
            }
        }
        return items;
    }

    function noteEnhanceJob(src, dest) {
        if (!src || !dest)
            return;
        var next = {};
        var jobs = panel.enhanceJobs;
        if (jobs) {
            for (var k in jobs) {
                if (jobs.hasOwnProperty(k))
                    next[k] = jobs[k];
            }
        }
        next[dest] = src;
        panel.enhanceJobs = next;
    }

    function forgetEnhanceJob(dest) {
        if (!dest)
            return;
        var jobs = panel.enhanceJobs;
        if (!jobs || !jobs[dest])
            return;
        var next = {};
        for (var k in jobs) {
            if (jobs.hasOwnProperty(k) && k !== dest)
                next[k] = jobs[k];
        }
        panel.enhanceJobs = next;
    }

    function rememberEnhanced(src, dest) {
        if (!src || !dest)
            return;
        var next = {};
        var files = panel.enhancedFiles;
        if (files) {
            for (var k in files) {
                if (files.hasOwnProperty(k))
                    next[k] = files[k];
            }
        }
        next[src] = dest;
        panel.enhancedFiles = next;
    }

    function discardEnhancedFiles() {
        panel.enhanceEpoch = panel.enhanceEpoch + 1;
        preview.enhancedPath = "";
        preview.modelOnScreen = "";
        preview.enhancing = false;
        var files = panel.enhancedFiles;
        panel.enhancedFiles = ({});
        if (files) {
            for (var k in files) {
                if (files.hasOwnProperty(k) && files[k])
                    PictureEnhance.discard(files[k]);
            }
        }
        var jobs = panel.enhanceJobs;
        panel.enhanceJobs = ({});
        if (!jobs)
            return;
        for (var j in jobs) {
            if (jobs.hasOwnProperty(j))
                PictureEnhance.cancel(j);
        }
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
        preview.enhancedPath = "";
        preview.resetZoom();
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
    onClosed: {
        panel.countMenuOpen = false;
        panel.discardEnhancedFiles();
    }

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
        property string enhancedPath: ""
        property bool enhancing: false
        property int enhanceToken: 0
        property string enhanceNote: ""
        property string pendingSrc: ""
        property string pendingModel: ""
        property string chosenModel: "upscayl-standard-4x"
        property string modelOnScreen: ""
        property int jobEpoch: 0
        width: 720
        height: 480
        minimumWidth: 320
        minimumHeight: 240
        color: "#0f151b"
        title: qsTr("Event picture")
        flags: Qt.Window | Qt.WindowStaysOnTopHint

        property string pendingDest: ""
        property real zoom: 1
        readonly property real maxZoom: 10

        function hasPicture() {
            if (preview.shown < 0 || preview.shown >= preview.items.length)
                return false;
            var it = preview.items[preview.shown];
            return !!(it && it.path);
        }

        function clampPan() {
            var pw = picture.paintedWidth;
            var ph = picture.paintedHeight;
            if (pw <= 0 || ph <= 0) {
                picture.x = 0;
                picture.y = 0;
                return;
            }
            var ox = (picture.width - pw) / 2;
            var oy = (picture.height - ph) / 2;
            picture.x = pw <= view.width ? (view.width - pw) / 2 - ox : Math.min(-ox, Math.max(view.width - pw - ox, picture.x));
            picture.y = ph <= view.height ? (view.height - ph) / 2 - oy : Math.min(-oy, Math.max(view.height - ph - oy, picture.y));
        }

        function zoomAt(factor, mx, my) {
            var z2 = Math.max(1, Math.min(preview.maxZoom, preview.zoom * factor));
            if (z2 === preview.zoom)
                return;
            var k = z2 / preview.zoom;
            var ox = picture.x;
            var oy = picture.y;
            preview.zoom = z2;
            picture.x = mx - (mx - ox) * k;
            picture.y = my - (my - oy) * k;
            preview.clampPan();
        }

        function resetZoom() {
            preview.zoom = 1;
            picture.x = 0;
            picture.y = 0;
        }

        function copyKey(src, model) {
            return src + "\n" + model;
        }

        function modelTag(model) {
            if (model === "high-fidelity-4x")
                return "fidelity";
            if (model === "upscayl-lite-4x")
                return "fast";
            return "standard";
        }

        function modelLabel(model) {
            if (model === "high-fidelity-4x")
                return qsTr("High fidelity");
            if (model === "upscayl-lite-4x")
                return qsTr("Fast");
            return qsTr("Standard");
        }

        function cachedCopy(model) {
            if (!preview.hasPicture())
                return "";
            var files = panel.enhancedFiles;
            var key = preview.copyKey(preview.items[preview.shown].path, model);
            return files && files[key] ? files[key] : "";
        }

        function showCopy(model, path) {
            preview.chosenModel = model;
            preview.modelOnScreen = model;
            preview.enhancedPath = "";
            preview.enhancedPath = path;
        }

        function showOriginal() {
            preview.enhancedPath = "";
            preview.modelOnScreen = "";
        }

        function toggleView() {
            if (preview.enhancedPath !== "") {
                preview.showOriginal();
                return;
            }
            preview.enhance(preview.chosenModel);
        }

        function enhance(model) {
            if (!preview.hasPicture())
                return;
            if (!model)
                model = preview.chosenModel;
            var it = preview.items[preview.shown];
            var hit = preview.cachedCopy(model);
            if (hit !== "") {
                preview.enhanceNote = "";
                preview.showCopy(model, hit);
                return;
            }
            if (preview.enhancing)
                return;
            var dir = Context.configDirPath() + "/logs/enhanced";
            if (!Context.mkpath(dir)) {
                preview.enhanceNote = qsTr("The picture could not be enhanced");
                if (panel.host)
                    panel.host.showNotice(preview.enhanceNote, "#ff9f43", 5000);
                return;
            }
            var base = String(it.path);
            var slash = Math.max(base.lastIndexOf("/"), base.lastIndexOf("\\"));
            base = base.substring(slash + 1).replace(/\.[^.]+$/, "");
            base = base.replace(/[^A-Za-z0-9._-]/g, "_");
            if (base === "")
                base = "picture";
            preview.enhanceNote = "";
            preview.enhancing = true;
            preview.enhanceToken = preview.enhanceToken + 1;
            preview.pendingSrc = it.path;
            preview.pendingModel = model;
            preview.chosenModel = model;
            preview.jobEpoch = panel.enhanceEpoch;
            preview.pendingDest = dir + "/" + base + "_" + preview.modelTag(model) + "_enhanced.jpg";
            panel.noteEnhanceJob(it.path, preview.pendingDest);
            PictureEnhance.start(it.path, 0, 0, 1, 1, preview.pendingDest, preview.enhanceToken, model);
        }

        function enhanceFinished(token, path) {
            if (token !== preview.enhanceToken || path !== preview.pendingDest)
                return;
            preview.enhancing = false;
            panel.forgetEnhanceJob(path);
            if (preview.jobEpoch !== panel.enhanceEpoch) {
                PictureEnhance.discard(path);
                return;
            }
            panel.rememberEnhanced(preview.copyKey(preview.pendingSrc, preview.pendingModel), path);
            var it = preview.items.length > preview.shown ? preview.items[preview.shown] : null;
            if (it && it.path === preview.pendingSrc)
                preview.showCopy(preview.pendingModel, path);
        }

        function enhanceFailed(token, reason) {
            if (!preview.enhancing || token !== preview.enhanceToken)
                return;
            preview.enhancing = false;
            panel.forgetEnhanceJob(preview.pendingDest);
            var text = qsTr("The picture could not be enhanced");
            if (reason === "Upscayl is not installed.")
                text = qsTr("Upscayl is not installed.");
            else if (reason === "The Upscayl photo model is not installed.")
                text = qsTr("The Upscayl photo model is not installed.");
            else if (reason === "High fidelity is not installed.")
                text = qsTr("High fidelity is not installed.");
            else if (reason === "Fast is not installed.")
                text = qsTr("Fast is not installed.");
            preview.enhanceNote = text;
            if (panel.host)
                panel.host.showNotice(text, "#ff9f43", 5000);
        }

        onShownChanged: {
            preview.enhancedPath = "";
            preview.modelOnScreen = "";
            preview.enhanceNote = "";
            preview.resetZoom();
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
            text: (preview.items.length > 0 ? preview.items[preview.shown].caption : "")
                  + (preview.modelOnScreen !== "" ? "   " + preview.modelLabel(preview.modelOnScreen) : "")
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

        Row {
            id: enhanceRow
            anchors.top: stepRow.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 6
            height: 32

            Button {
                text: qsTr("Standard")
                font.pixelSize: 12
                padding: 6
                highlighted: preview.modelOnScreen === "upscayl-standard-4x"
                enabled: preview.hasPicture() && (preview.cachedCopy("upscayl-standard-4x") !== "" || !preview.enhancing)
                onClicked: preview.enhance("upscayl-standard-4x")
                ToolTip.visible: hovered
                ToolTip.delay: 400
                ToolTip.text: qsTr("Everyday photos")
            }
            Button {
                text: qsTr("High fidelity")
                font.pixelSize: 12
                padding: 6
                highlighted: preview.modelOnScreen === "high-fidelity-4x"
                enabled: preview.hasPicture() && (preview.cachedCopy("high-fidelity-4x") !== "" || !preview.enhancing)
                onClicked: preview.enhance("high-fidelity-4x")
                ToolTip.visible: hovered
                ToolTip.delay: 400
                ToolTip.text: qsTr("More detail")
            }
            Button {
                text: qsTr("Fast")
                font.pixelSize: 12
                padding: 6
                highlighted: preview.modelOnScreen === "upscayl-lite-4x"
                enabled: preview.hasPicture() && (preview.cachedCopy("upscayl-lite-4x") !== "" || !preview.enhancing)
                onClicked: preview.enhance("upscayl-lite-4x")
                ToolTip.visible: hovered
                ToolTip.delay: 400
                ToolTip.text: qsTr("Quicker, a little softer")
            }
            Button {
                text: preview.enhancedPath !== "" ? qsTr("Original") : qsTr("Enhanced")
                font.pixelSize: 12
                padding: 6
                highlighted: preview.enhancedPath !== ""
                enabled: preview.hasPicture() && (preview.enhancedPath !== "" || preview.cachedCopy(preview.chosenModel) !== "" || !preview.enhancing)
                onClicked: preview.toggleView()
                ToolTip.visible: hovered
                ToolTip.delay: 400
                ToolTip.text: preview.enhancedPath !== "" ? qsTr("Show the camera's picture")
                                                          : qsTr("Show the enhanced picture")
            }
        }

        Item {
            id: view
            anchors.top: enhanceRow.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 8
            clip: true

            Image {
                id: picture
                x: 0
                y: 0
                width: view.width * preview.zoom
                height: view.height * preview.zoom
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                cache: false
                smooth: true
                source: preview.enhancedPath !== "" ? ("file://" + preview.enhancedPath)
                      : (preview.items.length > 0 ? ("file://" + preview.items[preview.shown].path) : "")
                sourceSize.width: preview.enhancedPath !== "" ? 0 : 1280
                sourceSize.height: preview.enhancedPath !== "" ? 0 : 720
                onWidthChanged: preview.clampPan()
                onHeightChanged: preview.clampPan()
                onPaintedWidthChanged: preview.clampPan()
                onPaintedHeightChanged: preview.clampPan()
            }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                cursorShape: preview.zoom > 1 ? (pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor) : Qt.ArrowCursor
                property real lastX: 0
                property real lastY: 0
                onWheel: {
                    var dy = wheel.angleDelta.y;
                    if (dy === 0)
                        dy = wheel.pixelDelta.y;
                    if (dy === 0)
                        return;
                    preview.zoomAt(dy > 0 ? 1.25 : 0.8, wheel.x, wheel.y);
                    wheel.accepted = true;
                }
                onPressed: { lastX = mouse.x; lastY = mouse.y; }
                onPositionChanged: {
                    if (!pressed || preview.zoom <= 1 || mouse.buttons !== Qt.LeftButton)
                        return;
                    picture.x += mouse.x - lastX;
                    picture.y += mouse.y - lastY;
                    lastX = mouse.x;
                    lastY = mouse.y;
                    preview.clampPan();
                }
                onClicked: {
                    if (mouse.button === Qt.RightButton && (preview.hasPicture() || preview.enhancedPath !== ""))
                        enhanceMenu.popup();
                }
                onDoubleClicked: {
                    if (preview.zoom > 1)
                        preview.resetZoom();
                    else
                        preview.zoomAt(3, mouse.x, mouse.y);
                }
            }

            Text {
                anchors.centerIn: parent
                visible: preview.enhancing && preview.hasPicture()
                         && preview.items[preview.shown].path === preview.pendingSrc
                text: qsTr("Enhancing…")
                color: "#00f5d4"
                font.pixelSize: 16
            }

            Text {
                anchors.centerIn: parent
                visible: preview.enhanceNote !== "" && !preview.enhancing
                text: preview.enhanceNote
                color: "#ffb020"
                font.pixelSize: 16
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -8
                    z: -1
                    radius: 4
                    color: "#e60f151b"
                }
            }
        }

        Menu {
            id: enhanceMenu
            MenuItem {
                text: qsTr("Standard")
                enabled: preview.hasPicture() && (preview.cachedCopy("upscayl-standard-4x") !== "" || !preview.enhancing)
                onTriggered: preview.enhance("upscayl-standard-4x")
            }
            MenuItem {
                text: qsTr("High fidelity")
                enabled: preview.hasPicture() && (preview.cachedCopy("high-fidelity-4x") !== "" || !preview.enhancing)
                onTriggered: preview.enhance("high-fidelity-4x")
            }
            MenuItem {
                text: qsTr("Fast")
                enabled: preview.hasPicture() && (preview.cachedCopy("upscayl-lite-4x") !== "" || !preview.enhancing)
                onTriggered: preview.enhance("upscayl-lite-4x")
            }
            MenuItem {
                text: qsTr("Original")
                visible: preview.enhancedPath !== ""
                onTriggered: preview.showOriginal()
            }
        }

        Connections {
            target: PictureEnhance
            onFinished: preview.enhanceFinished(token, path)
            onFailed: preview.enhanceFailed(token, reason)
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
