import QtQuick 2.11
import QtQuick.Window 2.11
import QtQuick.Layouts 1.11
import QtQuick.Controls 2.4
import CCTV_Viewer.Core 1.0
import CCTV_Viewer.Hikvision 1.0
import CCTV_Viewer.Utils 1.0

// Newest detections from every camera. Opened from the top bar. The count is owned by the window.
Popup {
    id: panel

    property int shownCount: 20
    property var host: null
    property real maxPanelHeight: 520
    property var entries: []
    property bool loading: false
    property bool logEmpty: true
    property bool countMenuOpen: false
    property string selectedKey: ""
    property var enhancedFiles: ({})
    property var enhanceJobs: ({})
    property int enhanceEpoch: 0
    readonly property var countChoices: [10, 20, 25, 50, 100, 200]
    readonly property int leadInSeconds: 10
    // List thumbnails, a step past the doubled 168 by 96. Columns fit the text in this font.
    readonly property int thumbWidth: 200
    readonly property int thumbHeight: 112
    readonly property int thumbColumn: 204
    readonly property int timeColumn: 148
    readonly property int targetColumn: 64
    readonly property int typeColumn: 104
    readonly property int cameraColumn: 248
    readonly property int otherColumn: 208
    readonly property int rowGap: 6
    property int otherMenuWidth: 280
    property var playbackCameras: []
    property var otherChoices: []
    property var otherEntry: null
    property string otherKey: ""
    readonly property int rowLeft: 8
    readonly property int rowRight: 18

    signal shownCountEdited(int count)

    padding: 10
    width: rowLeft + thumbColumn + timeColumn + targetColumn + typeColumn + cameraColumn + otherColumn + rowGap * 5 + rowRight + padding * 2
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

    // The event picture's first line. Only the target word takes the list colour.
    function richEscape(text) {
        return String(text).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
    }
    function richCaption(time, target, rest) {
        var gap = "&nbsp;&nbsp;&nbsp;";
        var parts = [];
        var when = String(time || "");
        if (when !== "")
            parts.push(richEscape(when));
        var name = String(target || "");
        if (name !== "")
            parts.push("<font color=\"" + targetColor(name) + "\">" + richEscape(name) + "</font>");
        var tail = String(rest || "");
        if (tail !== "")
            parts.push(richEscape(tail));
        return parts.join(gap);
    }

    function canPlay(entry) {
        return entry.recorderIp !== "" && entry.channel > 0 && entry.epochMs > 0;
    }

    function hostOf(ip) {
        return String(ip || "").trim().split(":")[0];
    }

    function cameraKey(ip, channel) {
        return panel.hostOf(ip) + "#" + (parseInt(channel, 10) || 0);
    }

    function startMs(entry) {
        return entry && entry.epochMs > 0 ? entry.epochMs - panel.leadInSeconds * 1000 : 0;
    }

    // True when the recorder's oldest saved video is later than this playback start.
    function recordingMissing(ip, channel, whenMs) {
        var rev = HikvisionRecordingSpan.revision;
        if (rev < 0 || whenMs <= 0)
            return false;
        var oldest = HikvisionRecordingSpan.oldestMs(ip, channel);
        return oldest > 0 && whenMs < oldest;
    }

    function videoGone(entry) {
        if (!panel.canPlay(entry))
            return false;
        return panel.recordingMissing(entry.recorderIp, entry.channel, panel.startMs(entry));
    }

    function playAt(ip, channel, whenMs) {
        if (!panel.host)
            return;
        if (!panel.host.openPlaybackAt(ip, channel, whenMs))
            panel.host.showNotice(qsTr("This camera's recorder is not in the saved list"), "#ff9f43", 5000);
        else if (panel.recordingMissing(ip, channel, whenMs))
            panel.host.showNotice(qsTr("The recorder no longer has video from that time, so playback may be empty"), "#ff9f43", 5000);
    }

    function playEntry(entry) {
        if (!panel.canPlay(entry))
            return;
        panel.playAt(entry.recorderIp, entry.channel, panel.startMs(entry));
    }

    // Saved cameras that can be played, recorders first. A pasted stream is left out.
    function refreshPlaybackCameras() {
        var list = [];
        try {
            list = JSON.parse(panel.host && panel.host.hikvisionRecordersJson ? panel.host.hikvisionRecordersJson : "[]");
        } catch (e) {
            panel.playbackCameras = [];
            return;
        }
        if (!Array.isArray(list)) {
            panel.playbackCameras = [];
            return;
        }
        list = Utils.sortRecordersForArchive(list);
        var cams = [];
        var seen = {};
        for (var i = 0; i < list.length; ++i) {
            var rec = list[i];
            var ip = panel.hostOf(rec && rec.ip);
            if (ip === "")
                continue;
            var src = rec.cameras || [];
            var recorder = rec.name || ip;
            var nvr = !Utils.isStandaloneRecorder(rec);
            for (var j = 0; j < src.length; ++j) {
                var cam = src[j];
                var channel = parseInt(cam && cam.channelId, 10) || 0;
                if (channel <= 0)
                    continue;
                var key = ip + "#" + channel;
                if (seen[key])
                    continue;
                seen[key] = true;
                cams.push({
                    "key": key,
                    "ip": ip,
                    "channel": channel,
                    "name": (cam.customName || cam.name || qsTr("Camera %1").arg(channel)),
                    "recorder": recorder,
                    "nvr": nvr
                });
            }
        }
        panel.playbackCameras = cams;
    }

    function hasOtherCamera(entry) {
        var cams = panel.playbackCameras;
        if (!entry || !(entry.epochMs > 0) || !cams || cams.length === 0)
            return false;
        var key = panel.cameraKey(entry.recorderIp, entry.channel);
        for (var i = 0; i < cams.length; ++i) {
            if (cams[i].key !== key)
                return true;
        }
        return false;
    }

    // The event's own camera is left out. Double-click already plays that one.
    // A recorder channel is named recorder, channel, then camera. A camera on its own keeps its name.
    function othersFor(entry) {
        var cams = panel.playbackCameras || [];
        var skip = panel.cameraKey(entry ? entry.recorderIp : "", entry ? entry.channel : 0);
        var raw = [];
        for (var i = 0; i < cams.length; ++i) {
            if (cams[i].key === skip)
                continue;
            raw.push(cams[i]);
        }
        var labels = [];
        var labelCount = {};
        for (var j = 0; j < raw.length; ++j) {
            var cam = raw[j];
            var label = cam.nvr ? qsTr("%1 Ch. %2 %3").arg(cam.recorder).arg(cam.channel).arg(cam.name) : cam.name;
            labels.push(label);
            labelCount[label] = (labelCount[label] || 0) + 1;
        }
        var out = [];
        for (var k = 0; k < raw.length; ++k) {
            var shown = labels[k];
            if ((labelCount[shown] || 0) > 1)
                shown = raw[k].nvr ? qsTr("%1 \u2014 %2").arg(shown).arg(raw[k].ip)
                                    : qsTr("%1 \u2014 %2").arg(raw[k].name).arg(raw[k].recorder);
            out.push({
                "key": raw[k].key,
                "ip": raw[k].ip,
                "channel": raw[k].channel,
                "label": shown
            });
        }
        return out;
    }

    function otherMenuFor(entry) {
        return otherMenu.opened && panel.otherKey !== "" && panel.otherKey === panel.entryKey(entry);
    }

    function openOtherMenu(entry, button) {
        var choices = panel.othersFor(entry);
        if (choices.length === 0 || !button)
            return;
        panel.countMenuOpen = false;
        panel.otherKey = panel.entryKey(entry);
        panel.otherEntry = entry;
        panel.otherChoices = choices;
        var widest = 120;
        for (var i = 0; i < choices.length; ++i) {
            choiceMetric.text = choices[i].label;
            if (choiceMetric.width > widest)
                widest = choiceMetric.width;
        }
        var limit = Math.max(160, recentBody.width - 16);
        panel.otherMenuWidth = Math.min(limit, Math.ceil(widest) + 28);
        var menuW = panel.otherMenuWidth;
        var menuH = Math.min(280, choices.length * 28 + 2);
        var pos = button.mapToItem(recentBody, 0, button.height + 2);
        var left = 8;
        var right = recentBody.width - menuW - 8;
        if (right < left)
            right = left;
        if (pos.x > right)
            pos.x = right;
        if (pos.x < left)
            pos.x = left;
        var top = 8;
        var bottom = recentBody.height - menuH - 8;
        if (pos.y > bottom)
            pos.y = button.mapToItem(recentBody, 0, -menuH - 2).y;
        if (pos.y < top)
            pos.y = top;
        otherMenu.x = pos.x;
        otherMenu.y = pos.y;
        otherMenu.open();
    }

    function playCamera(entry, cam) {
        if (!entry || !cam)
            return;
        panel.playAt(cam.ip, cam.channel, panel.startMs(entry));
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
                var tail = e.kind || "";
                if (e.reclassified)
                    tail += (tail !== "" ? "\u00a0\u00a0\u00a0" : "") + qsTr("YOLO26n");
                items.push({
                    "path": pics[k],
                    "entryIndex": i,
                    "target": e.target || "",
                    "epochMs": (e.epochMs || 0) + k * 1000,
                    "camera": e.camera || "",
                    "channel": e.channel || 0,
                    "kind": e.kind || "",
                    "box": (k === 0 && e.box && e.box.length >= 4) ? e.box : [],
                    "caption": panel.richCaption(e.time || "", e.target || "", tail),
                    "where": (e.camera || "")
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
        preview.enhancePercent = 0;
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
        var key = panel.entryKey(panel.entries[i]);
        if (otherMenu.opened && panel.otherKey !== key)
            otherMenu.close();
        panel.selectedKey = key;
        list.currentIndex = i;
        list.positionViewAtIndex(i, ListView.Contain);
    }

    function moveListPage(direction) {
        if (list.contentHeight <= list.height + 1)
            return;
        var top = list.originY;
        var bottom = top + Math.max(0, list.contentHeight - list.height);
        var y = list.contentY + direction * list.height;
        if (y < top)
            y = top;
        if (y > bottom)
            y = bottom;
        list.contentY = y;
        list.cancelFlick();
    }

    function moveListHome() {
        list.positionViewAtBeginning();
        list.cancelFlick();
    }

    function moveListEnd() {
        list.positionViewAtEnd();
        list.cancelFlick();
    }

    Shortcut { sequence: "PgUp"; enabled: panel.opened && !preview.active; onActivated: panel.moveListPage(-1) }
    Shortcut { sequence: "PgDown"; enabled: panel.opened && !preview.active; onActivated: panel.moveListPage(1) }
    Shortcut { sequence: "Home"; enabled: panel.opened && !preview.active; onActivated: panel.moveListHome() }
    Shortcut { sequence: "End"; enabled: panel.opened && !preview.active; onActivated: panel.moveListEnd() }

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

    // ip -> how many cameras that recorder lists. Null when the saved list cannot be read.
    function recorderCounts() {
        if (!panel.host || !panel.host.hikvisionRecordersJson)
            return null;
        var list;
        try { list = JSON.parse(panel.host.hikvisionRecordersJson); } catch (e) { return null; }
        if (!Array.isArray(list))
            return null;
        var map = {};
        for (var i = 0; i < list.length; ++i) {
            var ip = String(list[i].ip || "").trim().split(":")[0];
            if (ip === "")
                continue;
            var cams = list[i].cameras;
            map[ip] = (cams && cams.length) ? cams.length : 0;
        }
        return map;
    }

    function jsonList(text) {
        try {
            var l = JSON.parse(text || "[]");
            return Array.isArray(l) ? l : null;
        } catch (e) {
            return null;
        }
    }

    // The Detection frame tick. A camera with its own connection (one or two channels) is on unless its
    // address is in the off list. A recorder with more channels is on only for recorderIp#channel.
    // A row that cannot be matched stays in the list.
    function frameOn(entry, counts, off, nvrOn) {
        if (!entry || !counts || !off || !nvrOn)
            return true;
        var rec = String(entry.recorderIp || "").trim().split(":")[0];
        var ch = parseInt(entry.channel, 10) || 0;
        var ip = String(entry.ip || "").trim().split(":")[0];
        if (rec !== "" && ch > 0 && counts[rec] !== undefined && counts[rec] > 2)
            return nvrOn.indexOf(rec + "#" + ch) >= 0;
        var device = (rec !== "" && counts[rec] !== undefined) ? rec : ip;
        if (device === "")
            return true;
        return off.indexOf(device) < 0;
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
        var counts = panel.recorderCounts();
        var off = (typeof generalSettings === "undefined") ? null : panel.jsonList(generalSettings.targetOffCameras);
        var nvrOn = (typeof generalSettings === "undefined") ? null : panel.jsonList(generalSettings.targetNvrOnCameras);
        var kept = [];
        var skip = 0;
        var more = true;
        var saw = false;
        var guard = 0;
        // Read ahead so a camera with the frame off does not take a Show slot.
        var page = Math.max(n * 10, 200);
        if (page > 4000)
            page = 4000;
        while (kept.length < n && more && guard < 2) {
            var r = HikvisionEvents.readDetections(skip, page, Context.configDirPath(), "", 0, 0, "", "", "", "");
            var batch = (r && r.entries) ? r.entries : [];
            more = !!(r && r.more);
            if (batch.length === 0)
                break;
            saw = true;
            for (var i = 0; i < batch.length; ++i) {
                if (!panel.frameOn(batch[i], counts, off, nvrOn))
                    continue;
                kept.push(batch[i]);
                if (kept.length >= n)
                    break;
            }
            skip += batch.length;
            guard = guard + 1;
        }
        panel.logEmpty = !saw;
        panel.entries = kept;
        panel.loading = false;
        Qt.callLater(panel.restoreSelection);
    }

    onOpened: {
        panel.refreshPlaybackCameras();
        panel.beginLoad();
    }
    onClosed: {
        panel.countMenuOpen = false;
        otherMenu.close();
        panel.discardEnhancedFiles();
    }

    Timer {
        id: loadTimer
        interval: 1
        repeat: false
        onTriggered: panel.load()
    }

    Connections {
        target: (typeof generalSettings !== "undefined") ? generalSettings : null
        onTargetOffCamerasChanged: if (panel.opened) panel.beginLoad()
        onTargetNvrOnCamerasChanged: if (panel.opened) panel.beginLoad()
    }

    Window {
        id: preview
        // Pictures oldest first. Right goes to the next newest, Left to an older one.
        property var items: []
        property int shown: 0
        property string enhancedPath: ""
        property bool enhancing: false
        property int enhancePercent: 0
        property int enhanceToken: 0
        property string enhanceNote: ""
        property string pendingSrc: ""
        property string pendingModel: ""
        property string chosenModel: "upscayl-standard-4x"
        property string modelOnScreen: ""
        property int jobEpoch: 0
        property bool pendingView: false
        property bool viewResult: false
        property string viewPath: ""
        property string comparePath: ""
        property string compareModel: ""
        property bool compareZoomed: false
        property bool framingPending: false
        property real savedZoom: 1
        property real savedX: 0
        property real savedY: 0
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
            if (pw <= 0 || ph <= 0)
                return;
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
            preview.framingPending = false;
            preview.viewResult = false;
            preview.chosenModel = model;
            preview.modelOnScreen = model;
            preview.enhancedPath = "";
            preview.enhancedPath = path;
        }

        function noteFraming() {
            preview.savedZoom = preview.zoom;
            preview.savedX = picture.x;
            preview.savedY = picture.y;
        }

        function applyFraming() {
            preview.zoom = preview.savedZoom > 0 ? preview.savedZoom : 1;
            picture.x = preview.savedX;
            picture.y = preview.savedY;
            if (picture.paintedWidth > 0 && picture.paintedHeight > 0)
                preview.clampPan();
        }

        function showOriginal() {
            preview.viewResult = false;
            preview.modelOnScreen = "";
            preview.framingPending = true;
            preview.enhancedPath = "";
            preview.applyFraming();
        }

        // The part of the picture that is inside the window, as fractions of the picture,
        // plus the size of that part on screen.
        function windowView() {
            var left = picture.x + picture.offX;
            var top = picture.y + picture.offY;
            var right = left + picture.shownW;
            var bottom = top + picture.shownH;
            var x0 = Math.max(0, left);
            var y0 = Math.max(0, top);
            var x1 = Math.min(view.width, right);
            var y1 = Math.min(view.height, bottom);
            if (picture.shownW < 1 || picture.shownH < 1 || x1 - x0 < 2 || y1 - y0 < 2)
                return null;
            return {
                "x": (x0 - left) / picture.shownW,
                "y": (y0 - top) / picture.shownH,
                "w": (x1 - x0) / picture.shownW,
                "h": (y1 - y0) / picture.shownH,
                "pw": Math.round(x1 - x0),
                "ph": Math.round(y1 - y0)
            };
        }

        function showView(path, model) {
            preview.framingPending = false;
            preview.viewResult = true;
            preview.chosenModel = model;
            preview.modelOnScreen = model;
            preview.enhancedPath = "";
            preview.enhancedPath = path;
            preview.zoom = 1;
            picture.x = 0;
            picture.y = 0;
        }

        function rememberCompare(path, model, zoomed) {
            preview.comparePath = path || "";
            preview.compareModel = model || "";
            preview.compareZoomed = zoomed === true;
        }

        function showEnhanced() {
            if (preview.comparePath === "")
                return;
            if (preview.compareZoomed)
                preview.showView(preview.comparePath, preview.compareModel);
            else
                preview.showCopy(preview.compareModel, preview.comparePath);
        }

        function enhance(model) {
            if (!preview.hasPicture())
                return;
            if (!model)
                model = preview.chosenModel;
            preview.noteFraming();
            if (preview.zoom > 1) {
                preview.enhanceZoomed(model);
                return;
            }
            var it = preview.items[preview.shown];
            var hit = preview.cachedCopy(model);
            if (hit !== "") {
                preview.enhanceNote = "";
                preview.rememberCompare(hit, model, false);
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
            preview.enhancePercent = 0;
            preview.pendingView = false;
            preview.enhanceToken = preview.enhanceToken + 1;
            preview.pendingSrc = it.path;
            preview.pendingModel = model;
            preview.chosenModel = model;
            preview.jobEpoch = panel.enhanceEpoch;
            preview.pendingDest = dir + "/" + base + "_" + preview.modelTag(model) + "_enhanced.jpg";
            panel.noteEnhanceJob(it.path, preview.pendingDest);
            PictureEnhance.start(it.path, 0, 0, 1, 1, preview.pendingDest, preview.enhanceToken, model);
        }

        function enhanceZoomed(model) {
            if (!preview.hasPicture() || preview.enhancing)
                return;
            var it = preview.items[preview.shown];
            var src = preview.enhancedPath !== "" ? preview.enhancedPath : it.path;
            if (!src)
                return;
            var box = preview.windowView();
            if (!box) {
                preview.enhanceNote = qsTr("The picture could not be enhanced");
                return;
            }
            if (!model)
                model = preview.chosenModel || "upscayl-standard-4x";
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
            preview.enhancePercent = 0;
            preview.pendingView = true;
            preview.enhanceToken = preview.enhanceToken + 1;
            preview.pendingSrc = src;
            preview.pendingModel = model;
            preview.chosenModel = model;
            preview.jobEpoch = panel.enhanceEpoch;
            preview.pendingDest = dir + "/" + base + "_view_" + preview.enhanceToken + "_enhanced.jpg";
            panel.noteEnhanceJob(src, preview.pendingDest);
            PictureEnhance.startView(src, box.x, box.y, box.w, box.h, box.pw, box.ph,
                                     preview.pendingDest, preview.enhanceToken, model);
        }

        function enhanceFinished(token, path) {
            if (token !== preview.enhanceToken || path !== preview.pendingDest)
                return;
            preview.enhancing = false;
            preview.enhancePercent = 0;
            panel.forgetEnhanceJob(path);
            if (preview.jobEpoch !== panel.enhanceEpoch) {
                PictureEnhance.discard(path);
                return;
            }
            if (preview.pendingView) {
                preview.pendingView = false;
                var current = preview.enhancedPath !== "" ? preview.enhancedPath
                        : (preview.items.length > preview.shown ? preview.items[preview.shown].path : "");
                if (current !== preview.pendingSrc) {
                    PictureEnhance.discard(path);
                    return;
                }
                var oldView = preview.viewPath;
                preview.rememberCompare(path, preview.pendingModel, true);
                preview.showView(path, preview.pendingModel);
                preview.viewPath = path;
                if (oldView && oldView !== path)
                    PictureEnhance.discard(oldView);
                panel.rememberEnhanced(preview.pendingSrc + "\nview", path);
                return;
            }
            panel.rememberEnhanced(preview.copyKey(preview.pendingSrc, preview.pendingModel), path);
            var it = preview.items.length > preview.shown ? preview.items[preview.shown] : null;
            if (it && it.path === preview.pendingSrc) {
                preview.rememberCompare(path, preview.pendingModel, false);
                preview.showCopy(preview.pendingModel, path);
            }
        }

        function enhanceFailed(token, reason) {
            if (!preview.enhancing || token !== preview.enhanceToken)
                return;
            preview.enhancing = false;
            preview.enhancePercent = 0;
            preview.pendingView = false;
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
            preview.viewResult = false;
            preview.pendingView = false;
            preview.comparePath = "";
            preview.compareModel = "";
            preview.compareZoomed = false;
            preview.framingPending = false;
            preview.resetZoom();
            var it = preview.items.length > preview.shown ? preview.items[preview.shown] : null;
            if (it)
                panel.selectRow(it.entryIndex);
        }

        // The file is the part of the picture on screen, at the picture's own size.
        // A larger window does not make a larger file. Zoom keeps the part that is on screen.
        function snapshotFile(it) {
            var when = it.epochMs > 0 ? new Date(it.epochMs) : new Date();
            var path = Utils.snapshotSavePath("", it.channel, it.camera, when);
            var tag = String(it.kind || "").replace(/[^A-Za-z0-9]/g, "");
            if (tag !== "")
                path = path.replace(/(\.[^.\/]+)$/, "_" + tag + "$1");
            return path.replace(/(\.[^.\/]+)$/, "_zoomed$1");
        }
        function noteSnapshot(path, ok) {
            saved.filePath = ok ? path : qsTr("(the picture could not be saved)");
            saved.open();
        }
        function saveWindow() {
            if (!preview.hasPicture())
                return;
            var it = preview.items[preview.shown];
            var box = preview.windowView();
            var src = preview.enhancedPath !== "" ? preview.enhancedPath : it.path;
            var path = preview.snapshotFile(it);
            var ok = box && PictureEnhance.saveCrop(src, path, box.x, box.y, box.w, box.h);
            preview.noteSnapshot(path, ok);
        }
        SnapshotSavedDialog {
            id: saved
            z: 99
        }

        Shortcut { sequence: "S"; enabled: preview.active; onActivated: preview.saveWindow() }
        Shortcut { sequence: "Left"; enabled: preview.active && preview.shown > 0; onActivated: preview.shown-- }
        Shortcut { sequence: "Right"; enabled: preview.active && preview.shown < preview.items.length - 1; onActivated: preview.shown++ }

        Text {
            id: cap
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: stepRow.left
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            // The event sits with the buttons. The camera line is the full width under them.
            anchors.topMargin: lineCount > 1 ? 8 : (stepRow.y + Math.max(0, (stepRow.height - implicitHeight) / 2))
            text: (preview.items.length > 0 ? preview.items[preview.shown].caption : "")
            textFormat: Text.StyledText
            color: "#eeeeee"
            font.pixelSize: 13
            wrapMode: Text.WordWrap
        }

        Text {
            id: capWhere
            anchors.top: parent.top
            anchors.topMargin: Math.max(stepRow.y + stepRow.height, cap.y + cap.height) + (text === "" ? 0 : 2)
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            height: text === "" ? 0 : contentHeight
            text: {
                var it = preview.items.length > 0 ? preview.items[preview.shown] : null;
                var where = it && it.where ? it.where : "";
                var model = preview.modelOnScreen !== "" ? preview.modelLabel(preview.modelOnScreen) : "";
                if (where !== "" && model !== "")
                    return where + "   " + model;
                return where !== "" ? where : model;
            }
            color: "#eeeeee"
            font.pixelSize: 13
            wrapMode: Text.WordWrap
        }

        Row {
            id: stepRow
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: 6
            spacing: 6
            height: 32

            Button {
                id: snapBtn
                implicitWidth: 34
                enabled: preview.hasPicture()
                onClicked: preview.saveWindow()
                ToolTip.visible: hovered
                ToolTip.delay: 500
                ToolTip.text: qsTr("Save the view in this window (S key)")
                contentItem: Image {
                    sourceSize: Qt.size(20, 20)
                    fillMode: Image.PreserveAspectFit
                    source: "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + (snapBtn.hovered ? "%2300f5d4" : "%23ffffff") + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M23 19a2 2 0 0 1-2 2H3a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h4l2-3h6l2 3h4a2 2 0 0 1 2 2z'></path><circle cx='12' cy='13' r='4'></circle></svg>"
                }
            }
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
            anchors.top: parent.top
            anchors.topMargin: capWhere.y + capWhere.height + (capWhere.text !== "" ? 4 : 0)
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
                text: qsTr("Original")
                font.pixelSize: 12
                padding: 6
                visible: preview.comparePath !== ""
                highlighted: preview.enhancedPath === ""
                onClicked: preview.showOriginal()
                ToolTip.visible: hovered
                ToolTip.delay: 400
                ToolTip.text: qsTr("Show the camera's picture")
            }
            Button {
                text: qsTr("Enhanced")
                font.pixelSize: 12
                padding: 6
                visible: preview.comparePath !== ""
                highlighted: preview.enhancedPath !== ""
                onClicked: preview.showEnhanced()
                ToolTip.visible: hovered
                ToolTip.delay: 400
                ToolTip.text: qsTr("Show the enhanced picture")
            }
            Item {
                visible: preview.enhancing
                width: 148
                height: 32
                ProgressBar {
                    id: enhanceBar
                    anchors.left: parent.left
                    anchors.right: enhancePercentText.left
                    anchors.rightMargin: 6
                    anchors.verticalCenter: parent.verticalCenter
                    height: 8
                    from: 0
                    to: 100
                    value: preview.enhancePercent
                    background: Rectangle {
                        implicitHeight: 8
                        color: "#282c34"
                        radius: 3
                    }
                    contentItem: Item {
                        implicitHeight: 8
                        Rectangle {
                            width: enhanceBar.visualPosition * parent.width
                            height: parent.height
                            radius: 3
                            color: "#00f5d4"
                        }
                    }
                }
                Text {
                    id: enhancePercentText
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 36
                    horizontalAlignment: Text.AlignRight
                    text: preview.enhancePercent + "%"
                    color: "#00f5d4"
                    font.pixelSize: 12
                }
            }
        }

        Text {
            id: enhanceHint
            anchors.top: enhanceRow.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            height: 18
            text: qsTr("Zoom to the item of interest before enhancing. That is faster.")
            color: "#8aa0b4"
            font.pixelSize: 12
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }

        Item {
            id: view
            anchors.top: enhanceHint.bottom
            anchors.topMargin: 6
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
                onStatusChanged: {
                    if (picture.status === Image.Ready && preview.framingPending && preview.enhancedPath === "") {
                        preview.framingPending = false;
                        preview.applyFraming();
                    }
                }

                readonly property real shownW: paintedWidth
                readonly property real shownH: paintedHeight
                readonly property real offX: (width - paintedWidth) / 2
                readonly property real offY: (height - paintedHeight) / 2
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
                         && ((preview.enhancedPath !== "" ? preview.enhancedPath : preview.items[preview.shown].path) === preview.pendingSrc)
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
                visible: preview.comparePath !== ""
                onTriggered: preview.showOriginal()
            }
            MenuItem {
                text: qsTr("Enhanced")
                visible: preview.comparePath !== ""
                onTriggered: preview.showEnhanced()
            }
        }

        Connections {
            target: PictureEnhance
            onFinished: preview.enhanceFinished(token, path)
            onFailed: preview.enhanceFailed(token, reason)
            onProgress: {
                if (!preview.enhancing || token !== preview.enhanceToken || path !== preview.pendingDest)
                    return;
                preview.enhancePercent = Math.max(0, Math.min(100, percent));
            }
        }
    }

    TextMetrics {
        id: choiceMetric
        font.family: "DejaVu Sans Condensed"
        font.pixelSize: 12
    }

    contentItem: Item {
        id: recentBody

        ColumnLayout {
            anchors.fill: parent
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
                        onClicked: {
                            otherMenu.close();
                            panel.countMenuOpen = !panel.countMenuOpen;
                        }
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
                onClicked: {
                    otherMenu.close();
                    panel.beginLoad();
                }
            }
        }

        Text {
            Layout.fillWidth: true
            text: qsTr("Cameras with the detection frame turned off are not listed.")
            color: "#8aa0b4"
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }

        Text {
            Layout.fillWidth: true
            text: qsTr("Double-click the row to play the video.")
            color: "#8aa0b4"
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 22
            color: "#1c242c"
            radius: 4

            Row {
                anchors.fill: parent
                anchors.leftMargin: panel.rowLeft
                anchors.rightMargin: panel.rowRight
                spacing: panel.rowGap
                Text { width: panel.thumbColumn; height: parent.height; text: qsTr("Picture"); color: "#00f5d4"; font.bold: true; font.pixelSize: 11; verticalAlignment: Text.AlignVCenter }
                Text { width: panel.timeColumn; height: parent.height; text: qsTr("Time"); color: "#00f5d4"; font.bold: true; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter }
                Text { width: panel.targetColumn; height: parent.height; text: qsTr("Target"); color: "#00f5d4"; font.bold: true; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter }
                Text { width: panel.typeColumn; height: parent.height; text: qsTr("Type"); color: "#00f5d4"; font.bold: true; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter }
                Text { width: panel.cameraColumn; height: parent.height; text: qsTr("Camera"); color: "#00f5d4"; font.bold: true; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter }
                Item { width: panel.otherColumn; height: parent.height }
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
            ScrollBar.vertical: ScrollBar {
                id: listBar
                policy: list.contentHeight > list.height + 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                hoverEnabled: true
                contentItem: Rectangle {
                    implicitWidth: 8
                    implicitHeight: 8
                    radius: 4
                    color: listBar.pressed ? "#00f5d4" : (listBar.hovered ? "#c5d4e0" : "#8aa0b4")
                }
            }
            onContentYChanged: if (otherMenu.opened) otherMenu.close()

            delegate: Rectangle {
                id: row
                width: list.width
                height: panel.thumbHeight + 14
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
                        otherMenu.close();
                        panel.selectRow(index);
                    }
                    onDoubleClicked: panel.playEntry(modelData)
                    ToolTip.visible: containsMouse && row.playable
                    ToolTip.delay: 700
                    ToolTip.text: qsTr("Double-click to play the recording %1 seconds before this moment").arg(panel.leadInSeconds)
                }

                Row {
                    anchors.fill: parent
                    anchors.leftMargin: panel.rowLeft
                    anchors.rightMargin: panel.rowRight
                    spacing: panel.rowGap

                    Item {
                        width: panel.thumbColumn
                        height: parent.height
                        Image {
                            anchors.centerIn: parent
                            width: panel.thumbWidth
                            height: panel.thumbHeight
                            visible: modelData.picture !== ""
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            cache: false
                            source: modelData.picture !== "" ? ("file://" + modelData.picture) : ""
                            sourceSize.width: panel.thumbWidth * 2
                            sourceSize.height: panel.thumbHeight * 2
                            MouseArea {
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: {
                                    panel.countMenuOpen = false;
                                    otherMenu.close();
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
                            width: panel.thumbWidth
                            height: panel.thumbHeight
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
                        width: panel.timeColumn
                        height: parent.height
                        text: modelData.time || ""
                        color: "#eeeeee"
                        font.pixelSize: 12
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                    Text {
                        width: panel.targetColumn
                        height: parent.height
                        text: modelData.target || ""
                        color: panel.targetColor(modelData.target)
                        font.pixelSize: 12
                        font.bold: true
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                    Text {
                        width: panel.typeColumn
                        height: parent.height
                        text: modelData.kind !== "" ? modelData.kind : "\u2013"
                        color: modelData.kind !== "" ? "#eeeeee" : "#667788"
                        font.pixelSize: 12
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                    Text {
                        width: panel.cameraColumn
                        height: parent.height
                        text: modelData.camera || ""
                        color: "#eeeeee"
                        font.pixelSize: 12
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                    Item {
                        width: panel.otherColumn
                        height: parent.height
                        Rectangle {
                            id: otherButton
                            anchors.top: parent.top
                            anchors.topMargin: 6
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: 28
                            radius: 4
                            visible: panel.hasOtherCamera(modelData)
                            color: otherHit.containsMouse || panel.otherMenuFor(modelData) ? "#3a4550" : "#1c242c"
                            border.width: 1
                            border.color: otherHit.containsMouse || panel.otherMenuFor(modelData) ? "#00f5d4" : "#2a3540"
                            Row {
                                anchors.centerIn: parent
                                spacing: 4
                                Text {
                                    text: qsTr("Play this event on another camera")
                                    color: "#eeeeee"
                                    font.pixelSize: 11
                                }
                                Text {
                                    text: "\u25BE"
                                    color: "#00f5d4"
                                    font.pixelSize: 10
                                }
                            }
                            MouseArea {
                                id: otherHit
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: otherButton.visible
                                onClicked: {
                                    panel.countMenuOpen = false;
                                    panel.selectRow(index);
                                    if (otherMenu.opened && panel.otherKey === panel.entryKey(modelData))
                                        otherMenu.close();
                                    else
                                        panel.openOtherMenu(modelData, otherButton);
                                }
                                ToolTip.visible: containsMouse && !panel.otherMenuFor(modelData)
                                ToolTip.delay: 400
                                ToolTip.text: qsTr("Play another camera from %1 seconds before this moment").arg(panel.leadInSeconds)
                            }
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.top: otherButton.bottom
                            anchors.topMargin: 10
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
                text: panel.logEmpty ? qsTr("No detections logged yet")
                                      : qsTr("No detections from cameras with the detection frame on")
                color: "#8899aa"
                font.pixelSize: 13
                width: parent.width - 24
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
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

        // Inside this popup. A second popup on the window overlay draws behind it.
        MouseArea {
            z: 10
            anchors.fill: parent
            enabled: otherMenu.opened
            visible: otherMenu.opened
            onClicked: otherMenu.close()
        }

        Rectangle {
            id: otherMenu
            z: 20
            property bool opened: false
            visible: opened
            width: panel.otherMenuWidth
            height: Math.min(280, Math.max(28, panel.otherChoices.length * 28 + 2))
            color: "#0f151b"
            border.color: "#00f5d4"
            border.width: 1
            radius: 4
            clip: true

            function open() {
                opened = true;
            }
            function close() {
                if (!opened)
                    return;
                opened = false;
                panel.otherKey = "";
            }

            ListView {
                id: otherList
                anchors.fill: parent
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: panel.otherChoices
                ScrollBar.vertical: ScrollBar {
                    policy: panel.otherChoices.length * 28 > 280 ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                }
                delegate: Rectangle {
                    width: otherList.width
                    height: 28
                    color: otherChoice.containsMouse ? "#14332e" : "transparent"
                    Text {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 8
                        anchors.rightMargin: otherList.ScrollBar.vertical.visible ? 14 : 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.label
                        color: "#eeeeee"
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                    }
                    MouseArea {
                        id: otherChoice
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            var choice = modelData;
                            var entry = panel.otherEntry;
                            otherMenu.close();
                            panel.playCamera(entry, choice);
                        }
                    }
                }
            }
        }
    }
}
