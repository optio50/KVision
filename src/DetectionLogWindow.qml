import QtQuick 2.11
import QtQuick.Window 2.11
import QtQuick.Layouts 1.11
import QtQuick.Controls 2.4
import CCTV_Viewer.Core 1.0
import CCTV_Viewer.Hikvision 1.0
import CCTV_Viewer.Utils 1.0

// A small window that shows the newest entries of the detection log (logs/Detection.log). It opens
// with 10, and Load more adds 25 older ones. Opened from a tile's right-click menu.
Window {
    id: logWin

    width: 1080
    height: 460
    // Never narrower than the controls need (the filter row and the Load button), whatever the names are
    minimumWidth: Math.max(968, content.implicitWidth + 24)
    minimumHeight: 240
    color: "#0f151b"
    title: qsTr("Detection events")
    flags: Qt.Window | Qt.WindowStaysOnTopHint

    // The address of the camera the window was opened from, and its name for the checkbox text.
    property string cameraIp: ""
    property string cameraName: ""
    readonly property int firstPage: 10
    readonly property int pageSize: 25
    readonly property int leadInSeconds: 10 // playback starts this long before the logged moment
    readonly property int yoloColumn: 96
    readonly property int picturesColumn: 72

    property var entries: []
    property bool more: false
    property int total: -1 // matching entries when a filter is used, else -1

    // The time range is picked as a number of hours back from now, or from the start of today or yesterday.
    readonly property var rangeChoices: [
        { "label": qsTr("All time"), "hours": 0 },
        { "label": qsTr("Last hour"), "hours": 1 },
        { "label": qsTr("Last 3 hours"), "hours": 3 },
        { "label": qsTr("Last 12 hours"), "hours": 12 },
        { "label": qsTr("Last 24 hours"), "hours": 24 },
        { "label": qsTr("Today"), "hours": -1 },
        { "label": qsTr("Yesterday"), "hours": -2 },
        { "label": qsTr("Last 7 days"), "hours": 168 }
    ]
    // The targets and types that can be picked. Each list is ticked in a pop-up; ticking none means all of them.
    readonly property var targetChoices: [
        { "label": qsTr("Human"), "key": "human" },
        { "label": qsTr("Vehicle"), "key": "vehicle" },
        { "label": qsTr("Animal"), "key": "animal" },
        { "label": qsTr("Other"), "key": "other" }
    ]
    // The types hold the words the log uses for them (the last one is several words, joined with commas).
    readonly property var kindChoices: [
        { "label": qsTr("Line crossing"), "key": "Line crossing" },
        { "label": qsTr("Intrusion"), "key": "Intrusion" },
        { "label": qsTr("Region entrance"), "key": "Region entrance" },
        { "label": qsTr("Region exit"), "key": "Region exit" },
        { "label": qsTr("Tracking"), "key": "Tracking" },
        { "label": qsTr("Motion"), "key": "Motion" },
        { "label": qsTr("Face detection"), "key": "Face detection" },
        { "label": qsTr("Other smart events"), "key": "Loitering,People gathering,Rapid movement,Parking,Unattended object,Object removed" }
    ]

    // What can be left out (the opposite of the two lists above). Ticked keys are kept in hiddenTargets / hiddenKinds;
    // the ones to show are kept in shownTargets / shownKinds.
    readonly property var hideTargetChoices: [
        { "label": qsTr("Human"), "key": "human" },
        { "label": qsTr("Vehicle"), "key": "vehicle" },
        { "label": qsTr("Animal"), "key": "animal" },
        { "label": qsTr("Other"), "key": "other" },
        { "label": qsTr("Unnamed motion"), "key": "unnamed" }
    ]
    readonly property var hideKindChoices: kindChoices
    property var shownTargets: ({})
    property var shownKinds: ({})
    property var hiddenTargets: ({})
    property var hiddenKinds: ({})

    // The keys of the ticked choices, joined with commas.
    function hiddenList(choices, ticked) {
        var out = [];
        for (var i = 0; i < choices.length; ++i)
            if (ticked[choices[i].key])
                out.push(choices[i].key);
        return out.join(",");
    }

    function tickedCount(ticked) {
        var n = 0;
        for (var k in ticked)
            if (ticked[k])
                ++n;
        return n;
    }

    function rangeFromMs() {
        var h = rangeBox.currentIndex >= 0 ? logWin.rangeChoices[rangeBox.currentIndex].hours : 0;
        var now = new Date();
        if (h === 0) return 0;
        if (h === -1 || h === -2) {
            var d = new Date(now.getFullYear(), now.getMonth(), now.getDate());
            return d.getTime() - (h === -2 ? 86400000 : 0);
        }
        return now.getTime() - h * 3600000;
    }

    function rangeToMs() {
        var h = rangeBox.currentIndex >= 0 ? logWin.rangeChoices[rangeBox.currentIndex].hours : 0;
        if (h === -2) {
            var now = new Date();
            return new Date(now.getFullYear(), now.getMonth(), now.getDate()).getTime() - 1;
        }
        return 0;
    }

    function load(reset) {
        var skip = reset ? 0 : logWin.entries.length;
        var r = HikvisionEvents.readDetections(skip, reset ? logWin.firstPage : logWin.pageSize, Context.configDirPath(),
                                               onlyThisCamera.checked ? logWin.cameraIp : "",
                                               logWin.rangeFromMs(), logWin.rangeToMs(),
                                               logWin.hiddenList(logWin.targetChoices, logWin.shownTargets),
                                               logWin.hiddenList(logWin.kindChoices, logWin.shownKinds),
                                               logWin.hiddenList(logWin.hideTargetChoices, logWin.hiddenTargets),
                                               logWin.hiddenList(logWin.hideKindChoices, logWin.hiddenKinds));
        logWin.total = r.total;
        var list = reset ? [] : logWin.entries.slice();
        for (var i = 0; i < r.entries.length; ++i)
            list.push(r.entries[i]);
        logWin.entries = list;
        logWin.more = r.more;
    }

    // How many pictures this one event kept, including pictures asked from another camera.
    function pictureCount(entry) {
        if (!entry)
            return 0;
        if (entry.pictures && entry.pictures.length > 0)
            return entry.pictures.length;
        return (entry.picture && entry.picture !== "") ? 1 : 0;
    }

    // Entries written before the recorder was logged cannot be opened in playback.
    function canPlay(entry) {
        return entry.recorderIp !== "" && entry.channel > 0 && entry.epochMs > 0;
    }

    // True when the recorder is known to have no video that old any more. Unknown (not asked, or no answer) is never "gone".
    function videoGone(entry) {
        var rev = HikvisionRecordingSpan.revision; // makes bindings ask again when new answers arrive
        if (!logWin.canPlay(entry))
            return false;
        var oldest = HikvisionRecordingSpan.oldestMs(entry.recorderIp, entry.channel);
        return oldest > 0 && (entry.epochMs - logWin.leadInSeconds * 1000) < oldest;
    }

    function playEntry(entry) {
        if (!logWin.canPlay(entry))
            return;
        if (typeof rootWindow === "undefined" || !rootWindow)
            return;
        if (!rootWindow.openPlaybackAt(entry.recorderIp, entry.channel, entry.epochMs - logWin.leadInSeconds * 1000))
            logWin.notice = qsTr("This camera's recorder is not in the saved list");
        else if (logWin.videoGone(entry))
            logWin.notice = qsTr("The recorder no longer has video from that time, so playback may be empty");
        else
            logWin.notice = "";
    }

    property string notice: ""
    property bool loading: false
    property bool ready: false
    property var enhancedFiles: ({})
    property var enhanceJobs: ({})
    property int enhanceEpoch: 0

    function noteEnhanceJob(src, dest) {
        if (!src || !dest)
            return;
        var next = {};
        var jobs = logWin.enhanceJobs;
        if (jobs) {
            for (var k in jobs) {
                if (jobs.hasOwnProperty(k))
                    next[k] = jobs[k];
            }
        }
        next[dest] = src;
        logWin.enhanceJobs = next;
    }

    function forgetEnhanceJob(dest) {
        if (!dest)
            return;
        var jobs = logWin.enhanceJobs;
        if (!jobs || !jobs[dest])
            return;
        var next = {};
        for (var k in jobs) {
            if (jobs.hasOwnProperty(k) && k !== dest)
                next[k] = jobs[k];
        }
        logWin.enhanceJobs = next;
    }

    function rememberEnhanced(src, dest) {
        if (!src || !dest)
            return;
        var next = {};
        var files = logWin.enhancedFiles;
        if (files) {
            for (var k in files) {
                if (files.hasOwnProperty(k))
                    next[k] = files[k];
            }
        }
        next[src] = dest;
        logWin.enhancedFiles = next;
    }

    function discardEnhancedFiles() {
        logWin.enhanceEpoch = logWin.enhanceEpoch + 1;
        var open = logWin.viewers;
        if (open) {
            for (var i = 0; i < open.length; ++i) {
                var w = open[i];
                if (!w)
                    continue;
                w.enhancedPath = "";
                w.modelOnScreen = "";
                w.enhancing = false;
                w.enhancePercent = 0;
            }
        }
        var files = logWin.enhancedFiles;
        logWin.enhancedFiles = ({});
        if (files) {
            for (var k in files) {
                if (files.hasOwnProperty(k) && files[k])
                    PictureEnhance.discard(files[k]);
            }
        }
        var jobs = logWin.enhanceJobs;
        logWin.enhanceJobs = ({});
        if (!jobs)
            return;
        for (var j in jobs) {
            if (jobs.hasOwnProperty(j))
                PictureEnhance.cancel(j);
        }
    }

    // The window is already on screen before the log is read, so the read does not hold the menu closed.
    function loadWhenShown() {
        logWin.loading = true;
        logWin.ready = false;
        showLoad.start();
    }

    // Opens the viewer on the picture of the entry clicked. The pictures are in time order, oldest first, so the right
    // arrow always goes to the next newest picture and the left arrow to an older one (the list itself shows the newest
    // entry at the top). Entries with no picture are skipped, and a tracking entry's snapshots run oldest to newest.
    function showPicture(entry) {
        if (entry.picture === "")
            return;
        var items = [];
        var start = 0;
        // One picture file serves every log line of the same camera, second and kind, and each line names its own box: a
        // target that is still being classified is reported several times with a moving box, and the camera draws its
        // frame for one of them. So the viewer is given all the boxes of a picture and judges the picture by any of them.
        var boxesOf = {};
        for (var j = 0; j < logWin.entries.length; ++j) {
            var q = logWin.entries[j];
            if (q.picture !== "" && q.box && q.box.length >= 4) {
                if (!boxesOf[q.picture])
                    boxesOf[q.picture] = [];
                boxesOf[q.picture].push(q.box);
            }
        }
        for (var i = logWin.entries.length - 1; i >= 0; --i) {
            var e = logWin.entries[i];
            if (e.picture === "")
                continue;
            var pics = (e.pictures && e.pictures.length > 0) ? e.pictures : [e.picture];
            if (e.raw === entry.raw && e.picture === entry.picture)
                start = items.length;
            for (var k = 0; k < pics.length; ++k) {
                var note = (e.pictureNotes && k < e.pictureNotes.length) ? (e.pictureNotes[k] || "") : "";
                var asked = note !== "";
                var tail = e.kind + (!asked && e.zone > 0 ? " (" + qsTr("zone %1").arg(e.zone) + ")" : "");
                if (!asked && e.reclassified)
                    tail += (tail !== "" ? "\u00a0\u00a0\u00a0" : "") + qsTr("YOLO26n");
                items.push({ "path": pics[k], "boxes": asked ? [] : (boxesOf[pics[k]] || []), "epochMs": asked ? e.epochMs : e.epochMs + k * 1000, "camera": e.camera, "channel": e.channel, "kind": e.kind,
                             "entryIndex": i, "ip": e.ip, "recorderIp": e.recorderIp, "source": e.source,
                             "box": asked ? [] : ((pics.length === 1 || k === 0) ? e.box : []),
                             "poly": asked ? [] : ((pics.length === 1 || k === 0) ? e.poly : []),
                             "zone": asked ? 0 : e.zone,
                             "caption": richCaption(e.time, e.target, tail),
                             "where": e.camera
                                        + (asked ? "   [" + note + "]" : (e.source === "NVR" ? "   [" + qsTr("picture from the NVR") + "]" : (e.source === "camera" ? "   [" + qsTr("picture from the camera") + "]" : "")))
                                        + (pics.length > 1 ? "   (" + (k + 1) + "/" + pics.length + ")" : "") });
            }
        }
        // Nothing else refers to a window created with no parent, and the garbage collector (which the app runs after
        // closing windows and every hour) would remove it while it is open, so it is kept in a list until it closes.
        var w = pictureViewer.createObject(null, { "items": items, "shown": start });
        if (w) {
            logWin.placeEventPicture(w);
            logWin.viewers.push(w);
            w.shownChanged.connect(function() {
                var it = w.items[w.shown];
                if (it)
                    logWin.selectEntry(it.entryIndex);
            });
            w.closed.connect(function() {
                var i = logWin.viewers.indexOf(w);
                if (i >= 0)
                    logWin.viewers.splice(i, 1);
            });
            if (items[start])
                logWin.selectEntry(items[start].entryIndex);
            // Place before the window is shown so it maps where it belongs. An uncaught
            // error skips the rest of this function, which is why the last attempt never
            // opened the picture. Catch that and show the window anyway.
            try {
                logWin.placeEventPicture(w);
            } catch (err) {
            }
            w.show();
            // Cinnamon keeps the events window in front of a new always-on-top window unless this one
            // asks to be raised after it is on screen. MATE already puts the new window in front.
            w.raise();
            w.requestActivate();
            Qt.callLater(function() {
                if (!w)
                    return;
                try {
                    logWin.placeEventPicture(w);
                } catch (err) {
                }
                w.raise();
                w.requestActivate();
            });
        }
    }

    // Qt 5.15's screen object has virtualX, virtualY, width and height. It has no
    // availableGeometry. Reading that throws, and the picture then never opens.
    function workArea() {
        var s = logWin.screen;
        if (s && s.width > 100 && s.height > 100) {
            // The shorter usable height is the panel. Qt 5.15 does not say which edge
            // it is on. Keep the title bar below a top panel, and still allow the
            // picture to reach the bottom of the screen so the last list row is covered.
            var top = s.virtualY;
            if (s.desktopAvailableHeight > 100 && s.desktopAvailableHeight < s.height)
                top = s.virtualY + (s.height - s.desktopAvailableHeight);
            return { "x": s.virtualX, "y": top, "width": s.width,
                     "height": s.virtualY + s.height - top };
        }
        return { "x": 0, "y": 0,
                 "width": Screen.width > 100 ? Screen.width : Screen.desktopAvailableWidth,
                 "height": Screen.height > 100 ? Screen.height : Screen.desktopAvailableHeight };
    }

    // The picture used to open on top of Detection events and stop one row short of that
    // window, so the row underneath read as a caption for the photo. Sit the picture
    // on the bottom edge instead, and keep the whole window on the screen.
    function placeEventPicture(w) {
        if (!w)
            return;
        var geo = logWin.workArea();
        var ww = w.width >= 320 ? w.width : 960;
        var wh = w.height >= 240 ? w.height : 600;
        var x = logWin.x;
        var y = logWin.y + logWin.height - wh + 16;
        if (x + ww > geo.x + geo.width)
            x = geo.x + geo.width - ww;
        if (y + wh > geo.y + geo.height)
            y = geo.y + geo.height - wh;
        if (x < geo.x)
            x = geo.x;
        if (y < geo.y)
            y = geo.y;
        w.x = x;
        w.y = y;
    }

    // The row of the picture on screen. Contain leaves a row that is already visible where it is.
    function selectEntry(index) {
        if (index < 0 || index >= entries.length)
            return;
        list.currentIndex = index;
        list.positionViewAtIndex(index, ListView.Contain);
    }

    property var viewers: []

    Component {
        id: pictureViewer
        Window {
            id: pv
            // Every picture in the list as {path, caption}, oldest first; Right goes to the next newest, Left to an older one.
            property var items: []
            property int shown: 0
            property bool showMarks: true
            property string enhancedPath: ""
            property bool enhancing: false
            property int enhancePercent: 0
            property int enhanceToken: 0
            property string enhanceNote: ""
            property string pendingSrc: ""
            property string pendingDest: ""
            property string pendingModel: ""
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
            property string chosenModel: "upscayl-standard-4x"
            property string modelOnScreen: ""
            property int jobEpoch: 0
            // 1 if the camera's own picture already has the red frame, 0 if not, -1 if it cannot be told; looked up per picture
            property int hasFrame: -1
            signal closed()
            onShownChanged: {
                pv.enhancedPath = "";
                pv.modelOnScreen = "";
                pv.enhanceNote = "";
                pv.viewResult = false;
                pv.pendingView = false;
                pv.comparePath = "";
                pv.compareModel = "";
                pv.compareZoomed = false;
                pv.framingPending = false;
                pv.updateFrame();
                pv.resetZoom();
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
                if (pv.items.length === 0 || pv.shown < 0 || pv.shown >= pv.items.length || !logWin)
                    return "";
                var files = logWin.enhancedFiles;
                var key = pv.copyKey(pv.items[pv.shown].path, model);
                return files && files[key] ? files[key] : "";
            }
            function showCopy(model, path) {
                pv.framingPending = false;
                pv.viewResult = false;
                pv.chosenModel = model;
                pv.modelOnScreen = model;
                pv.enhancedPath = "";
                pv.enhancedPath = path;
            }
            function noteFraming() {
                pv.savedZoom = pv.zoom;
                pv.savedX = pic.x;
                pv.savedY = pic.y;
            }
            function applyFraming() {
                pv.zoom = pv.savedZoom > 0 ? pv.savedZoom : 1;
                pic.x = pv.savedX;
                pic.y = pv.savedY;
                if (pic.paintedWidth > 0 && pic.paintedHeight > 0)
                    pv.clampPan();
                marks.requestPaint();
            }
            function showOriginal() {
                pv.viewResult = false;
                pv.modelOnScreen = "";
                pv.framingPending = true;
                pv.enhancedPath = "";
                pv.applyFraming();
            }
            // The part of the picture that is inside the window, as fractions of the picture,
            // plus the size of that part on screen.
            function windowView() {
                var left = pic.x + pic.offX;
                var top = pic.y + pic.offY;
                var right = left + pic.shownW;
                var bottom = top + pic.shownH;
                var x0 = Math.max(0, left);
                var y0 = Math.max(0, top);
                var x1 = Math.min(view.width, right);
                var y1 = Math.min(view.height, bottom);
                if (pic.shownW < 1 || pic.shownH < 1 || x1 - x0 < 2 || y1 - y0 < 2)
                    return null;
                return {
                    "x": (x0 - left) / pic.shownW,
                    "y": (y0 - top) / pic.shownH,
                    "w": (x1 - x0) / pic.shownW,
                    "h": (y1 - y0) / pic.shownH,
                    "pw": Math.round(x1 - x0),
                    "ph": Math.round(y1 - y0)
                };
            }
            function showView(path, model) {
                pv.framingPending = false;
                pv.viewResult = true;
                pv.chosenModel = model;
                pv.modelOnScreen = model;
                pv.enhancedPath = "";
                pv.enhancedPath = path;
                pv.zoom = 1;
                pic.x = 0;
                pic.y = 0;
            }
            function rememberCompare(path, model, zoomed) {
                pv.comparePath = path || "";
                pv.compareModel = model || "";
                pv.compareZoomed = zoomed === true;
            }
            function showEnhanced() {
                if (pv.comparePath === "")
                    return;
                if (pv.compareZoomed)
                    pv.showView(pv.comparePath, pv.compareModel);
                else
                    pv.showCopy(pv.compareModel, pv.comparePath);
            }
            function enhance(model) {
                if (pv.items.length === 0 || !pv.items[pv.shown].path)
                    return;
                if (!model)
                    model = pv.chosenModel;
                pv.noteFraming();
                if (pv.zoom > 1) {
                    pv.enhanceZoomed(model);
                    return;
                }
                var it = pv.items[pv.shown];
                var hit = pv.cachedCopy(model);
                if (hit !== "") {
                    pv.enhanceNote = "";
                    pv.rememberCompare(hit, model, false);
                    pv.showCopy(model, hit);
                    return;
                }
                if (pv.enhancing)
                    return;
                var dir = Context.configDirPath() + "/logs/enhanced";
                if (!Context.mkpath(dir)) {
                    pv.enhanceNote = qsTr("The picture could not be enhanced");
                    logWin.notice = pv.enhanceNote;
                    return;
                }
                var base = String(it.path);
                var slash = Math.max(base.lastIndexOf("/"), base.lastIndexOf("\\"));
                base = base.substring(slash + 1).replace(/\.[^.]+$/, "");
                base = base.replace(/[^A-Za-z0-9._-]/g, "_");
                if (base === "")
                    base = "picture";
                pv.enhanceNote = "";
                pv.enhancing = true;
                pv.enhancePercent = 0;
                pv.pendingView = false;
                pv.enhanceToken = pv.enhanceToken + 1;
                pv.pendingSrc = it.path;
                pv.pendingModel = model;
                pv.chosenModel = model;
                pv.jobEpoch = logWin.enhanceEpoch;
                pv.pendingDest = dir + "/" + base + "_" + pv.modelTag(model) + "_enhanced.jpg";
                logWin.noteEnhanceJob(it.path, pv.pendingDest);
                PictureEnhance.start(it.path, 0, 0, 1, 1, pv.pendingDest, pv.enhanceToken, model);
            }
            function enhanceZoomed(model) {
                if (pv.items.length === 0 || pv.enhancing)
                    return;
                var it = pv.items[pv.shown];
                var src = pv.enhancedPath !== "" ? pv.enhancedPath : it.path;
                if (!src)
                    return;
                var box = pv.windowView();
                if (!box) {
                    pv.enhanceNote = qsTr("The picture could not be enhanced");
                    return;
                }
                if (!model)
                    model = pv.chosenModel || "upscayl-standard-4x";
                var dir = Context.configDirPath() + "/logs/enhanced";
                if (!Context.mkpath(dir)) {
                    pv.enhanceNote = qsTr("The picture could not be enhanced");
                    logWin.notice = pv.enhanceNote;
                    return;
                }
                var base = String(it.path);
                var slash = Math.max(base.lastIndexOf("/"), base.lastIndexOf("\\"));
                base = base.substring(slash + 1).replace(/\.[^.]+$/, "");
                base = base.replace(/[^A-Za-z0-9._-]/g, "_");
                if (base === "")
                    base = "picture";
                pv.enhanceNote = "";
                pv.enhancing = true;
                pv.enhancePercent = 0;
                pv.pendingView = true;
                pv.enhanceToken = pv.enhanceToken + 1;
                pv.pendingSrc = src;
                pv.pendingModel = model;
                pv.chosenModel = model;
                pv.jobEpoch = logWin.enhanceEpoch;
                pv.pendingDest = dir + "/" + base + "_view_" + pv.enhanceToken + "_enhanced.jpg";
                logWin.noteEnhanceJob(src, pv.pendingDest);
                PictureEnhance.startView(src, box.x, box.y, box.w, box.h, box.pw, box.ph,
                                         pv.pendingDest, pv.enhanceToken, model);
            }
            function enhanceFinished(token, path) {
                if (token !== pv.enhanceToken || path !== pv.pendingDest)
                    return;
                pv.enhancing = false;
                pv.enhancePercent = 0;
                if (logWin)
                    logWin.forgetEnhanceJob(path);
                if (!logWin || pv.jobEpoch !== logWin.enhanceEpoch) {
                    PictureEnhance.discard(path);
                    return;
                }
                if (pv.pendingView) {
                    pv.pendingView = false;
                    var current = pv.enhancedPath !== "" ? pv.enhancedPath
                            : (pv.items.length > pv.shown ? pv.items[pv.shown].path : "");
                    if (current !== pv.pendingSrc) {
                        PictureEnhance.discard(path);
                        return;
                    }
                    var oldView = pv.viewPath;
                    pv.rememberCompare(path, pv.pendingModel, true);
                    pv.showView(path, pv.pendingModel);
                    pv.viewPath = path;
                    if (oldView && oldView !== path)
                        PictureEnhance.discard(oldView);
                    logWin.rememberEnhanced(pv.pendingSrc + "\nview", path);
                    return;
                }
                logWin.rememberEnhanced(pv.copyKey(pv.pendingSrc, pv.pendingModel), path);
                var it = pv.items.length > pv.shown ? pv.items[pv.shown] : null;
                if (it && it.path === pv.pendingSrc) {
                    pv.rememberCompare(path, pv.pendingModel, false);
                    pv.showCopy(pv.pendingModel, path);
                }
            }
            function enhanceFailed(token, reason) {
                if (!pv.enhancing || token !== pv.enhanceToken)
                    return;
                pv.enhancing = false;
                pv.enhancePercent = 0;
                pv.pendingView = false;
                if (logWin)
                    logWin.forgetEnhanceJob(pv.pendingDest);
                var text = qsTr("The picture could not be enhanced");
                if (reason === "Upscayl is not installed.")
                    text = qsTr("Upscayl is not installed.");
                else if (reason === "The Upscayl photo model is not installed.")
                    text = qsTr("The Upscayl photo model is not installed.");
                else if (reason === "High fidelity is not installed.")
                    text = qsTr("High fidelity is not installed.");
                else if (reason === "Fast is not installed.")
                    text = qsTr("Fast is not installed.");
                pv.enhanceNote = text;
                if (logWin)
                    logWin.notice = text;
            }
            Component.onCompleted: pv.updateFrame()
            // The alert often names only the first four corners. The saved rule is the whole zone.
            function zonePoly(it) {
                if (!it || !it.poly || it.poly.length < 4)
                    return [];
                var full = HikvisionEvents.completedZoneFor(it.ip || "", it.recorderIp || "", it.channel || 0,
                                                            it.kind || "", it.source || "", it.zone || 0, it.poly);
                return (full && full.length > it.poly.length) ? full : it.poly;
            }
            function updateFrame() {
                var it = pv.items.length > 0 ? pv.items[pv.shown] : null;
                if (!it || !it.box || it.box.length < 4) { pv.hasFrame = -1; return; }
                var cands = (it.boxes && it.boxes.length > 0) ? it.boxes.slice() : [];
                var own = false;
                for (var c = 0; c < cands.length; ++c) {
                    if (cands[c][0] === it.box[0] && cands[c][1] === it.box[1] && cands[c][2] === it.box[2] && cands[c][3] === it.box[3])
                        own = true;
                }
                if (!own)
                    cands.push(it.box);
                // 1 as soon as one box has the camera's red outline; 0 when at least one could be told and none has it
                var verdict = -1;
                for (var n = 0; n < cands.length; ++n) {
                    var v = HikvisionEvents.pictureHasFrame(it.path, cands[n][0], cands[n][1], cands[n][2], cands[n][3]);
                    if (v === 1) { verdict = 1; break; }
                    if (v === 0) verdict = 0;
                }
                pv.hasFrame = verdict;
            }
            // We draw only where the camera drew nothing itself (a picture that has the frame is left as it is).
            // The checkbox is the same test without the tick, so it is hidden when this picture has nothing for KVision to draw.
            readonly property bool marksAvailable: pv.items.length > 0 && pv.hasFrame !== 1
                                                   && ((pv.items[pv.shown].box && pv.items[pv.shown].box.length >= 4)
                                                       || (pv.items[pv.shown].poly && pv.items[pv.shown].poly.length >= 6))
            readonly property bool drawMarks: pv.showMarks && pv.marksAvailable && !pv.viewResult
            width: 960
            height: 600
            minimumWidth: 320
            minimumHeight: 240
            color: "#0f151b"
            title: qsTr("Event picture")
            flags: Qt.Window | Qt.WindowStaysOnTopHint
            onClosing: { pv.closed(); pv.destroy() }

            // Saves into the snapshot folder (Settings): a folder for the day, and a name made of the channel,
            // camera, date and time. The kind of event is added so two events in the same second keep their own file.
            // "camera" is the file the camera took. "screen" is whatever is in the window, including the zoom and any
            // box or zone that is drawn. "enhanced" is the last enhancement, the whole enhanced file.
            function snapshotFile(it) {
                var when = it.epochMs > 0 ? new Date(it.epochMs) : new Date();
                var path = Utils.snapshotSavePath("", it.channel, it.camera, when);
                var tag = String(it.kind || "").replace(/[^A-Za-z0-9]/g, "");
                if (tag !== "")
                    path = path.replace(/(\.[^.\/]+)$/, "_" + tag + "$1");
                return path;
            }
            function noteSnapshot(path, ok) {
                saved.filePath = ok ? path : qsTr("(the picture could not be saved)");
                saved.open();
            }
            function saveSnapshot(kind) {
                if (pv.items.length === 0)
                    return;
                var it = pv.items[pv.shown];
                var path = pv.snapshotFile(it);
                if (kind === "screen") {
                    path = path.replace(/(\.[^.\/]+)$/, "_zoomed$1");
                    var gain = Math.max(1, Math.min(4, pic.implicitWidth / Math.max(1, pic.paintedWidth)));
                    view.grabToImage(function(result) {
                        pv.noteSnapshot(path, result.saveToFile(path));
                    }, Qt.size(Math.round(view.width * gain), Math.round(view.height * gain)));
                    return;
                }
                if (kind === "enhanced") {
                    path = path.replace(/(\.[^.\/]+)$/, "_enhanced$1");
                    pv.noteSnapshot(path, pv.comparePath !== "" && HikvisionEvents.copyPicture(pv.comparePath, path));
                    return;
                }
                pv.noteSnapshot(path, HikvisionEvents.copyPicture(it.path, path));
            }

            SnapshotSavedDialog {
                id: saved
                z: 99
            }

            function snapshotClicked() {
                if (pv.items.length === 0)
                    return;
                snapshotChoiceMenu.popup();
            }
            Menu {
                id: snapshotChoiceMenu
                MenuItem {
                    text: qsTr("Camera picture")
                    onTriggered: pv.saveSnapshot("camera")
                }
                MenuItem {
                    text: qsTr("On screen")
                    onTriggered: pv.saveSnapshot("screen")
                }
                MenuItem {
                    text: qsTr("Enhanced picture")
                    visible: pv.comparePath !== ""
                    onTriggered: pv.saveSnapshot("enhanced")
                }
            }
            Shortcut { sequence: "S"; onActivated: pv.snapshotClicked() }
            Shortcut { sequence: "Left"; enabled: pv.shown > 0; onActivated: pv.shown-- }
            Shortcut { sequence: "Right"; enabled: pv.shown < pv.items.length - 1; onActivated: pv.shown++ }

            Text {
                id: cap
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: stepRow.left
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                // The event sits with the buttons. The camera line is the full width under them.
                anchors.topMargin: lineCount > 1 ? 8 : (stepRow.y + Math.max(0, (stepRow.height - implicitHeight) / 2))
                text: (pv.items.length > 0 ? pv.items[pv.shown].caption : "")
                textFormat: Text.StyledText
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
                CheckBox {
                    id: marksBox
                    visible: pv.marksAvailable
                    checked: pv.showMarks
                    text: qsTr("Target and zone")
                    onToggled: pv.showMarks = checked
                    ToolTip.visible: hovered; ToolTip.delay: 500
                    ToolTip.text: pv.hasFrame === 1 ? qsTr("The camera drew its own frame on this picture, so nothing is added")
                                                  : qsTr("Draw the target box (red) and the zone (orange) the camera named, where its picture has no frame")
                    contentItem: Text {
                        leftPadding: marksBox.indicator.width + 6
                        text: marksBox.text
                        color: "#eeeeee"
                        font.pixelSize: 12
                        verticalAlignment: Text.AlignVCenter
                    }
                }
                Button {
                    id: zoomOutBtn
                    implicitWidth: 30
                    text: "\u2212"
                    enabled: pv.zoom > 1
                    onClicked: pv.zoomAt(1 / 1.4, view.width / 2, view.height / 2)
                    ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: qsTr("Zoom out (- key, or the mouse wheel)")
                }
                Text {
                    text: Math.round(pv.zoom * 100) + "%"
                    color: "#cccccc"
                    font.pixelSize: 12
                    width: 44
                    horizontalAlignment: Text.AlignHCenter
                    anchors.verticalCenter: parent.verticalCenter
                    MouseArea {
                        anchors.fill: parent
                        onClicked: pv.resetZoom()
                        ToolTip.visible: containsMouse; ToolTip.delay: 500; ToolTip.text: qsTr("Click for the whole picture (0 key, or double-click the picture)")
                        hoverEnabled: true
                    }
                }
                Button {
                    id: zoomInBtn
                    implicitWidth: 30
                    text: "+"
                    enabled: pv.zoom < pv.maxZoom
                    onClicked: pv.zoomAt(1.4, view.width / 2, view.height / 2)
                    ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: qsTr("Zoom in (+ key, the mouse wheel, or double-click the picture). Drag the picture to move it.")
                }
                Button {
                    id: snapBtn
                    implicitWidth: 34
                    onClicked: pv.snapshotClicked()
                    ToolTip.visible: hovered; ToolTip.delay: 500
                    ToolTip.text: qsTr("Save the camera picture, the view on screen, or the enhanced picture (S key)")
                    contentItem: Image {
                        sourceSize: Qt.size(20, 20)
                        fillMode: Image.PreserveAspectFit
                        source: "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + (snapBtn.hovered ? "%2300f5d4" : "%23ffffff") + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M23 19a2 2 0 0 1-2 2H3a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h4l2-3h6l2 3h4a2 2 0 0 1 2 2z'></path><circle cx='12' cy='13' r='4'></circle></svg>"
                    }
                }
                Button { visible: pv.items.length > 1; text: "\u2039"; enabled: pv.shown > 0; onClicked: pv.shown--
                         ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: qsTr("Older picture (Left key)") }
                Text { visible: pv.items.length > 1; text: (pv.shown + 1) + " / " + pv.items.length; color: "#cccccc"; font.pixelSize: 13; anchors.verticalCenter: parent.verticalCenter }
                Button { visible: pv.items.length > 1; text: "\u203a"; enabled: pv.shown < pv.items.length - 1; onClicked: pv.shown++
                         ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: qsTr("Next newest picture (Right key)") }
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
                    var it = pv.items.length > 0 ? pv.items[pv.shown] : null;
                    var where = it && it.where ? it.where : "";
                    var model = pv.modelOnScreen !== "" ? pv.modelLabel(pv.modelOnScreen) : "";
                    if (where !== "" && model !== "")
                        return where + "   " + model;
                    return where !== "" ? where : model;
                }
                color: "#eeeeee"
                font.pixelSize: 13
                wrapMode: Text.WordWrap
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
                    highlighted: pv.modelOnScreen === "upscayl-standard-4x"
                    enabled: pv.items.length > 0 && (pv.cachedCopy("upscayl-standard-4x") !== "" || !pv.enhancing)
                    onClicked: pv.enhance("upscayl-standard-4x")
                    ToolTip.visible: hovered
                    ToolTip.delay: 400
                    ToolTip.text: qsTr("Everyday photos")
                }
                Button {
                    text: qsTr("High fidelity")
                    font.pixelSize: 12
                    padding: 6
                    highlighted: pv.modelOnScreen === "high-fidelity-4x"
                    enabled: pv.items.length > 0 && (pv.cachedCopy("high-fidelity-4x") !== "" || !pv.enhancing)
                    onClicked: pv.enhance("high-fidelity-4x")
                    ToolTip.visible: hovered
                    ToolTip.delay: 400
                    ToolTip.text: qsTr("More detail")
                }
                Button {
                    text: qsTr("Fast")
                    font.pixelSize: 12
                    padding: 6
                    highlighted: pv.modelOnScreen === "upscayl-lite-4x"
                    enabled: pv.items.length > 0 && (pv.cachedCopy("upscayl-lite-4x") !== "" || !pv.enhancing)
                    onClicked: pv.enhance("upscayl-lite-4x")
                    ToolTip.visible: hovered
                    ToolTip.delay: 400
                    ToolTip.text: qsTr("Quicker, a little softer")
                }
                Button {
                    text: qsTr("Original")
                    font.pixelSize: 12
                    padding: 6
                    visible: pv.comparePath !== ""
                    highlighted: pv.enhancedPath === ""
                    onClicked: pv.showOriginal()
                    ToolTip.visible: hovered
                    ToolTip.delay: 400
                    ToolTip.text: qsTr("Show the camera's picture")
                }
                Button {
                    text: qsTr("Enhanced")
                    font.pixelSize: 12
                    padding: 6
                    visible: pv.comparePath !== ""
                    highlighted: pv.enhancedPath !== ""
                    onClicked: pv.showEnhanced()
                    ToolTip.visible: hovered
                    ToolTip.delay: 400
                    ToolTip.text: qsTr("Show the enhanced picture")
                }
                Item {
                    visible: pv.enhancing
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
                        value: pv.enhancePercent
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
                        text: pv.enhancePercent + "%"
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
            // Zoom: the mouse wheel (around the pointer), the - and + buttons or keys, double-click to zoom in on a spot and again to
            // go back. Drag the picture to move it when zoomed in. 100% is the whole picture fitted in the window. The target box
            // and the zone are drawn again at every zoom, so they stay sharp and on the target.
            property real zoom: 1
            readonly property real maxZoom: 10
            // Keeps the picture itself (not the empty bars beside it) covering the view. When the picture is smaller than the view
            // in one direction (at 100% in a window of another shape) it stays centred in that direction.
            function clampPan() {
                var pw = pic.paintedWidth, ph = pic.paintedHeight;
                if (pw <= 0 || ph <= 0)
                    return;
                var ox = (pic.width - pw) / 2, oy = (pic.height - ph) / 2;
                pic.x = pw <= view.width ? (view.width - pw) / 2 - ox : Math.min(-ox, Math.max(view.width - pw - ox, pic.x));
                pic.y = ph <= view.height ? (view.height - ph) / 2 - oy : Math.min(-oy, Math.max(view.height - ph - oy, pic.y));
            }
            function zoomAt(factor, mx, my) {
                var z2 = Math.max(1, Math.min(pv.maxZoom, pv.zoom * factor));
                if (z2 === pv.zoom)
                    return;
                var k = z2 / pv.zoom;
                var nx = mx - (mx - pic.x) * k;
                var ny = my - (my - pic.y) * k;
                pv.zoom = z2;
                pic.x = nx;
                pic.y = ny;
                pv.clampPan();
                marks.requestPaint();
            }
            function resetZoom() {
                pv.zoom = 1;
                pic.x = 0;
                pic.y = 0;
                marks.requestPaint();
            }
            Shortcut { sequence: "+"; onActivated: pv.zoomAt(1.4, view.width / 2, view.height / 2) }
            Shortcut { sequence: "="; onActivated: pv.zoomAt(1.4, view.width / 2, view.height / 2) }
            Shortcut { sequence: "-"; onActivated: pv.zoomAt(1 / 1.4, view.width / 2, view.height / 2) }
            Shortcut { sequence: "0"; onActivated: pv.resetZoom() }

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
                    id: pic
                    x: 0
                    y: 0
                    width: view.width * pv.zoom
                    height: view.height * pv.zoom
                    source: pv.enhancedPath !== "" ? ("file://" + pv.enhancedPath)
                          : (pv.items.length > 0 ? "file://" + pv.items[pv.shown].path : "")
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    cache: false
                    smooth: true
                    onWidthChanged: pv.clampPan()
                    onHeightChanged: pv.clampPan()
                    onPaintedWidthChanged: pv.clampPan()
                    onPaintedHeightChanged: pv.clampPan()

                    // The part of this item the picture really covers (it is centred and keeps its shape).
                    readonly property real shownW: paintedWidth
                    readonly property real shownH: paintedHeight
                    readonly property real offX: (width - paintedWidth) / 2
                    readonly property real offY: (height - paintedHeight) / 2
                }

                Canvas {
                    id: marks
                    anchors.fill: parent
                    visible: pv.drawMarks
                    onVisibleChanged: requestPaint()
                    Connections {
                        target: pv
                        onShownChanged: marks.requestPaint()
                        onHasFrameChanged: marks.requestPaint()
                    }
                    Connections {
                        target: pic
                        onPaintedWidthChanged: marks.requestPaint()
                        onPaintedHeightChanged: marks.requestPaint()
                        onStatusChanged: {
                        if (pic.status === Image.Ready && pv.framingPending && pv.enhancedPath === "") {
                            pv.framingPending = false;
                            pv.applyFraming();
                        }
                        marks.requestPaint();
                    }
                        onXChanged: marks.requestPaint()
                        onYChanged: marks.requestPaint()
                    }
                    Connections {
                        target: HikvisionEvents
                        onZoneRulesReady: marks.requestPaint()
                    }
                    onPaint: {
                        var ctx = getContext("2d");
                        ctx.clearRect(0, 0, width, height);
                        if (!pv.drawMarks || pic.shownW <= 0)
                            return;
                        var it = pv.items[pv.shown];
                        var poly = pv.zonePoly(it);
                        ctx.lineJoin = "round";
                        // the zone configured for this rule, in orange
                        if (poly && poly.length >= 6) {
                            ctx.beginPath();
                            for (var i = 0; i + 1 < poly.length; i += 2) {
                                var px = pic.x + pic.offX + poly[i] * pic.shownW, py = pic.y + pic.offY + poly[i + 1] * pic.shownH;
                                if (i === 0) ctx.moveTo(px, py); else ctx.lineTo(px, py);
                            }
                            ctx.closePath();
                            ctx.strokeStyle = "#ff9500";
                            ctx.lineWidth = 2;
                            ctx.stroke();
                        }
                        // the target it reacted to, in red, a little larger than a pixel-thin box so it can be seen
                        if (it.box && it.box.length >= 4) {
                            var bx = pic.x + pic.offX + it.box[0] * pic.shownW, by = pic.y + pic.offY + it.box[1] * pic.shownH;
                            var bw = Math.max(8, it.box[2] * pic.shownW), bh = Math.max(8, it.box[3] * pic.shownH);
                            ctx.strokeStyle = "#ff2a2a";
                            ctx.lineWidth = 2;
                            ctx.strokeRect(bx, by, bw, bh);
                        }
                    }
                }

                MouseArea {
                    id: panArea
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    cursorShape: pv.zoom > 1 ? (pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor) : Qt.ArrowCursor
                    property real lastX: 0
                    property real lastY: 0
                    onWheel: {
                        var dy = wheel.angleDelta.y;
                        if (dy === 0)
                            dy = wheel.pixelDelta.y;
                        if (dy === 0)
                            return;
                        pv.zoomAt(dy > 0 ? 1.25 : 0.8, wheel.x, wheel.y);
                        wheel.accepted = true;
                    }
                    onClicked: {
                        if (mouse.button === Qt.RightButton && pv.items.length > 0)
                            enhanceMenu.popup();
                    }
                    onPressed: { lastX = mouse.x; lastY = mouse.y; }
                    onPositionChanged: {
                        if (!pressed || pv.zoom <= 1 || mouse.buttons !== Qt.LeftButton)
                            return;
                        pic.x += mouse.x - lastX;
                        pic.y += mouse.y - lastY;
                        lastX = mouse.x;
                        lastY = mouse.y;
                        pv.clampPan();
                    }
                    onDoubleClicked: {
                        if (pv.zoom > 1)
                            pv.resetZoom();
                        else
                            pv.zoomAt(3, mouse.x, mouse.y);
                    }
                }

                Text {
                    anchors.centerIn: parent
                    visible: pv.enhancing && pv.items.length > pv.shown
                             && pv.items[pv.shown].path === pv.pendingSrc
                    text: qsTr("Enhancing…")
                    color: "#00f5d4"
                    font.pixelSize: 16
                }

                Text {
                    anchors.centerIn: parent
                    visible: pv.enhanceNote !== "" && !pv.enhancing
                    text: pv.enhanceNote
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
                    enabled: pv.items.length > 0 && (pv.cachedCopy("upscayl-standard-4x") !== "" || !pv.enhancing)
                    onTriggered: pv.enhance("upscayl-standard-4x")
                }
                MenuItem {
                    text: qsTr("High fidelity")
                    enabled: pv.items.length > 0 && (pv.cachedCopy("high-fidelity-4x") !== "" || !pv.enhancing)
                    onTriggered: pv.enhance("high-fidelity-4x")
                }
                MenuItem {
                    text: qsTr("Fast")
                    enabled: pv.items.length > 0 && (pv.cachedCopy("upscayl-lite-4x") !== "" || !pv.enhancing)
                    onTriggered: pv.enhance("upscayl-lite-4x")
                }
                MenuItem {
                    text: qsTr("Original")
                    visible: pv.comparePath !== ""
                    onTriggered: pv.showOriginal()
                }
                MenuItem {
                    text: qsTr("Enhanced")
                    visible: pv.comparePath !== ""
                    onTriggered: pv.showEnhanced()
                }
            }

            Connections {
                target: PictureEnhance
                onFinished: pv.enhanceFinished(token, path)
                onFailed: pv.enhanceFailed(token, reason)
                onProgress: {
                    if (!pv.enhancing || token !== pv.enhanceToken || path !== pv.pendingDest)
                        return;
                    pv.enhancePercent = Math.max(0, Math.min(100, percent));
                }
            }
        }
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

    // The list shows the zone beside the type when the camera named one. The picture caption uses the same words.
    function typeText(entry) {
        var kind = entry && entry.kind ? entry.kind : "\u2013";
        var zone = entry && entry.zone ? entry.zone : 0;
        if (zone > 0 && kind !== "\u2013")
            return kind + " (" + qsTr("zone %1").arg(zone) + ")";
        return kind;
    }

    onVisibleChanged: {
        if (visible)
            logWin.loadWhenShown();
    }

    Timer {
        id: showLoad
        interval: 1
        repeat: false
        onTriggered: {
            if (!logWin.visible)
                return;
            logWin.load(true);
            logWin.loading = false;
            logWin.ready = true;
            if (typeof rootWindow !== "undefined" && rootWindow)
                HikvisionRecordingSpan.refresh(rootWindow.hikvisionRecordersJson || "[]");
        }
    }

    onClosing: {
        logWin.discardEnhancedFiles();
        logWin.destroy();
    }

    ColumnLayout {
        id: content
        anchors.fill: parent
        anchors.margins: 12
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            CheckBox {
                id: onlyThisCamera
                visible: logWin.cameraIp !== ""
                Layout.fillWidth: true
                Layout.preferredWidth: 190
                Layout.minimumWidth: 90
                checked: logWin.cameraIp !== ""
                text: qsTr("Only this camera") + (logWin.cameraName !== "" ? " (" + logWin.cameraName + ")" : "")
                onToggled: if (logWin.ready) logWin.load(true)
                contentItem: Text {
                    leftPadding: onlyThisCamera.indicator.width + 6
                    elide: Text.ElideRight
                    text: onlyThisCamera.text
                    color: "#eeeeee"
                    font.pixelSize: 12
                    verticalAlignment: Text.AlignVCenter
                }
            }

            ComboBox {
                id: rangeBox
                model: logWin.rangeChoices.map(function(c) { return c.label; })
                currentIndex: 0
                implicitWidth: 130
                onActivated: logWin.load(true)
                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: qsTr("Only events in this time range")
            }

            Button {
                id: showTargetsButton
                readonly property int n: logWin.tickedCount(logWin.shownTargets)
                text: n > 0 ? qsTr("Targets (%1)").arg(n) : qsTr("All targets")
                implicitWidth: 130
                onClicked: showTargetsPopup.opened ? showTargetsPopup.close() : showTargetsPopup.open()
                ToolTip.visible: hovered && !showTargetsPopup.opened
                ToolTip.delay: 600
                ToolTip.text: qsTr("Tick the targets to show. Several can be ticked; none ticked shows them all.")
                TickListPopup {
                    id: showTargetsPopup
                    y: parent.height + 4
                    choices: logWin.targetChoices
                    ticked: logWin.shownTargets
                    onTickChanged: {
                        var t = Object.assign({}, logWin.shownTargets);
                        t[key] = checked;
                        logWin.shownTargets = t;
                    }
                    onCleared: {
                        logWin.shownTargets = ({});
                    }
                    onApplied: logWin.load(true)
                }
            }

            Button {
                id: showKindsButton
                readonly property int n: logWin.tickedCount(logWin.shownKinds)
                text: n > 0 ? qsTr("Types (%1)").arg(n) : qsTr("All types")
                implicitWidth: 130
                onClicked: showKindsPopup.opened ? showKindsPopup.close() : showKindsPopup.open()
                ToolTip.visible: hovered && !showKindsPopup.opened
                ToolTip.delay: 600
                ToolTip.text: qsTr("Tick the types of event to show. Several can be ticked; none ticked shows them all.")
                TickListPopup {
                    id: showKindsPopup
                    y: parent.height + 4
                    choices: logWin.kindChoices
                    ticked: logWin.shownKinds
                    onTickChanged: {
                        var t = Object.assign({}, logWin.shownKinds);
                        t[key] = checked;
                        logWin.shownKinds = t;
                    }
                    onCleared: {
                        logWin.shownKinds = ({});
                    }
                    onApplied: logWin.load(true)
                }
            }

            Item { Layout.fillWidth: true }

            Text {
                visible: logWin.total >= 0
                text: qsTr("%1 events").arg(logWin.total)
                color: "#8899aa"
                font.pixelSize: 12
            }

            Button {
                text: qsTr("Refresh")
                onClicked: logWin.load(true)
            }
        }

        // Column headings
        Rectangle {
            Layout.fillWidth: true
            height: 26
            color: "#1c242c"
            radius: 4

            Row {
                anchors.fill: parent
                anchors.leftMargin: 8
                Text { width: 150; height: parent.height; text: qsTr("Time"); color: "#00f5d4"; font.bold: true; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter }
                Text { width: 80; height: parent.height; text: qsTr("Target"); color: "#00f5d4"; font.bold: true; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter }
                Text { width: 248; height: parent.height; text: qsTr("Type"); color: "#00f5d4"; font.bold: true; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter }
                Text { width: parent.width - 478 - logWin.yoloColumn - logWin.picturesColumn - 100 - 80 - 90; height: parent.height; text: qsTr("Camera"); color: "#00f5d4"; font.bold: true; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }
                Text {
                    width: logWin.yoloColumn; height: parent.height
                    text: qsTr("YOLO26n")
                    color: "#00f5d4"; font.bold: true; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                    ToolTip.visible: yoloHead.containsMouse
                    ToolTip.delay: 400
                    ToolTip.text: qsTr("Yes when YOLO26n changed this picture to Human, Vehicle, or Animal. The number beside Yes is that score.")
                    MouseArea { id: yoloHead; anchors.fill: parent; hoverEnabled: true }
                }
                Text { width: 100; height: parent.height; text: qsTr("Address"); color: "#00f5d4"; font.bold: true; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter }
                Text { width: 90; height: parent.height; text: qsTr("Source"); color: "#00f5d4"; font.bold: true; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }
                Text {
                    width: logWin.picturesColumn; height: parent.height
                    text: qsTr("Pictures")
                    color: "#00f5d4"; font.bold: true; font.pixelSize: 12
                    verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
                    ToolTip.visible: picsHead.containsMouse
                    ToolTip.delay: 400
                    ToolTip.text: qsTr("How many pictures this event kept, including a picture asked from another camera.")
                    MouseArea { id: picsHead; anchors.fill: parent; hoverEnabled: true }
                }
                Text { width: 40; height: parent.height; text: qsTr("Picture"); color: "#00f5d4"; font.bold: true; font.pixelSize: 11; verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter }
                Text { width: 40; height: parent.height; text: qsTr("Play"); color: "#00f5d4"; font.bold: true; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter }
            }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: logWin.entries
            currentIndex: -1
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Rectangle {
                id: row
                width: list.width
                height: 26
                color: index === list.currentIndex ? "#14332e"
                       : (rowArea.containsMouse && logWin.canPlay(modelData) ? "#22303a" : (index % 2 === 0 ? "#141b22" : "transparent"))
                border.width: index === list.currentIndex ? 1 : 0
                border.color: "#00f5d4"
                readonly property bool playable: logWin.canPlay(modelData)
                readonly property bool gone: logWin.videoGone(modelData)

                // Double-click anywhere on the row opens playback at that moment.
                MouseArea {
                    id: rowArea
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton
                    onDoubleClicked: logWin.playEntry(modelData)
                    ToolTip.visible: containsMouse && row.playable
                    ToolTip.delay: 800
                    ToolTip.text: qsTr("Double-click to play the recording %1 seconds before this moment").arg(logWin.leadInSeconds)
                }

                Row {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    Text {
                        width: 150; height: parent.height
                        text: modelData.time !== "" ? modelData.time : ""
                        color: "#eeeeee"; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter
                        ToolTip.visible: tipArea.containsMouse && modelData.received !== ""
                        ToolTip.text: qsTr("Read by KVision at %1, later than the camera made it").arg(modelData.received)
                        MouseArea { id: tipArea; anchors.fill: parent; hoverEnabled: true }
                    }
                    Text {
                        width: 80; height: parent.height
                        text: modelData.target
                        color: logWin.targetColor(modelData.target); font.pixelSize: 12; font.bold: true
                        verticalAlignment: Text.AlignVCenter
                    }
                    Text {
                        width: 248; height: parent.height
                        text: logWin.typeText(modelData)
                        clip: true
                        color: modelData.kind !== "" ? "#eeeeee" : "#667788"; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter
                    }
                    Text {
                        width: parent.width - 478 - logWin.yoloColumn - logWin.picturesColumn - 100 - 80 - 90; height: parent.height
                        text: modelData.camera + (modelData.received !== "" ? "   (late)" : "")
                        color: modelData.received !== "" ? "#aa9966" : "#eeeeee"; font.pixelSize: 12
                        verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                    }
                    Text {
                        width: logWin.yoloColumn; height: parent.height
                        text: !modelData.reclassified ? ""
                              : (modelData.yoloPercent === undefined || modelData.yoloPercent === "") ? qsTr("Yes")
                              : qsTr("Yes %1%").arg(modelData.yoloPercent)
                        color: "#c9a227"; font.pixelSize: 12; font.bold: true
                        verticalAlignment: Text.AlignVCenter
                    }
                    Text {
                        width: 100; height: parent.height
                        text: modelData.ip
                        color: "#8899aa"; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter
                    }
                    Text {
                        width: 90; height: parent.height
                        // The device the report came from. Its picture, when it has one, comes from the same device (the link or
                        // snapshot is only ever fetched from the connection's own address). Lines written before this show a dash.
                        text: modelData.source === "NVR" ? qsTr("NVR") : (modelData.source === "camera" ? qsTr("Camera") : "\u2013")
                        ToolTip.visible: srcArea.containsMouse && modelData.source !== ""
                        ToolTip.text: qsTr("The report, and its picture if it has one, came from the %1").arg(modelData.source === "NVR" ? qsTr("NVR") : qsTr("camera"))
                        MouseArea { id: srcArea; anchors.fill: parent; hoverEnabled: true }
                        color: modelData.source === "NVR" ? "#e0a040" : (modelData.source === "camera" ? "#00f5d4" : "#445566")
                        font.pixelSize: 12; verticalAlignment: Text.AlignVCenter
                    }
                    Text {
                        width: logWin.picturesColumn; height: parent.height
                        readonly property int n: logWin.pictureCount(modelData)
                        text: n
                        color: n > 0 ? "#eeeeee" : "#445566"
                        font.pixelSize: 12
                        verticalAlignment: Text.AlignVCenter
                        horizontalAlignment: Text.AlignHCenter
                        ToolTip.visible: picsArea.containsMouse
                        ToolTip.delay: 400
                        ToolTip.text: n === 1 ? qsTr("One picture kept with this event")
                                              : qsTr("%1 pictures kept with this event").arg(n)
                        MouseArea { id: picsArea; anchors.fill: parent; hoverEnabled: true }
                    }
                    Item {
                        width: 40; height: parent.height
                        Rectangle {
                            anchors.centerIn: parent
                            width: 26; height: 20; radius: 4
                            visible: modelData.picture !== ""
                            color: picArea.containsMouse ? "#00f5d4" : "#2a3540"
                            Rectangle {
                                anchors.centerIn: parent
                                width: 14; height: 10; radius: 2
                                color: "transparent"
                                border.width: 1
                                border.color: picArea.containsMouse ? "#0f151b" : "#00f5d4"
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 4; height: 4; radius: 2
                                    color: picArea.containsMouse ? "#0f151b" : "#00f5d4"
                                }
                            }
                            MouseArea {
                                id: picArea
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: logWin.showPicture(modelData)
                                ToolTip.visible: containsMouse
                                ToolTip.delay: 500
                                ToolTip.text: modelData.source === "NVR" ? qsTr("Show the picture the NVR sent with this event")
                                            : (modelData.source === "camera" ? qsTr("Show the picture the camera sent with this event")
                                                                             : qsTr("Show the picture kept with this event"))
                            }
                        }
                        Text {
                            anchors.centerIn: parent
                            visible: modelData.picture === ""
                            text: "\u2013"
                            color: "#445566"; font.pixelSize: 12
                            ToolTip.visible: noPicArea.containsMouse
                            ToolTip.text: qsTr("No picture kept for this entry (only line and area events bring one, and only the newest ones of each camera are kept, see the setting in Options)")
                            MouseArea { id: noPicArea; anchors.fill: parent; hoverEnabled: true }
                        }
                    }
                    Item {
                        width: 40; height: parent.height
                        Rectangle {
                            anchors.centerIn: parent
                            width: 26; height: 20; radius: 4
                            visible: row.playable
                            color: playArea.containsMouse ? (row.gone ? "#667788" : "#00f5d4") : "#2a3540"
                            opacity: row.gone ? 0.45 : 1.0
                            Text {
                                anchors.centerIn: parent
                                text: "\u25B6"
                                font.pixelSize: 10
                                color: playArea.containsMouse ? "#0f151b" : (row.gone ? "#8899aa" : "#00f5d4")
                            }
                            MouseArea {
                                id: playArea
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: logWin.playEntry(modelData)
                                ToolTip.visible: containsMouse
                                ToolTip.delay: 500
                                ToolTip.text: row.gone ? qsTr("The recorder no longer has video from this time (it keeps only the newest)")
                                                       : qsTr("Play the recording %1 seconds before this moment").arg(logWin.leadInSeconds)
                            }
                        }
                        Text {
                            anchors.centerIn: parent
                            visible: !row.playable
                            text: "\u2013"
                            color: "#445566"; font.pixelSize: 12
                            ToolTip.visible: noPlayArea.containsMouse
                            ToolTip.text: qsTr("Logged before playback links were recorded")
                            MouseArea { id: noPlayArea; anchors.fill: parent; hoverEnabled: true }
                        }
                    }
                }
            }

            Text {
                anchors.centerIn: parent
                visible: logWin.entries.length === 0
                text: qsTr("No detections logged yet")
                color: "#8899aa"
                font.pixelSize: 13
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Text {
                text: qsTr("Leave out:")
                color: "#8899aa"
                font.pixelSize: 12
            }

            Button {
                id: hideTargetsButton
                readonly property int n: logWin.tickedCount(logWin.hiddenTargets)
                text: n > 0 ? qsTr("Targets (%1)").arg(n) : qsTr("Targets")
                implicitWidth: 120
                onClicked: hideTargetsPopup.opened ? hideTargetsPopup.close() : hideTargetsPopup.open()
                ToolTip.visible: hovered && !hideTargetsPopup.opened
                ToolTip.delay: 600
                ToolTip.text: qsTr("Tick the targets to leave out of the list. \"Unnamed motion\" is motion that did not say what moved.")
                TickListPopup {
                    id: hideTargetsPopup
                    y: -height - 4
                    choices: logWin.hideTargetChoices
                    ticked: logWin.hiddenTargets
                    onTickChanged: {
                        var t = Object.assign({}, logWin.hiddenTargets);
                        t[key] = checked;
                        logWin.hiddenTargets = t;
                    }
                    onCleared: {
                        logWin.hiddenTargets = ({});
                    }
                    onApplied: logWin.load(true)
                }
            }

            Button {
                id: hideKindsButton
                readonly property int n: logWin.tickedCount(logWin.hiddenKinds)
                text: n > 0 ? qsTr("Types (%1)").arg(n) : qsTr("Types")
                implicitWidth: 120
                onClicked: hideKindsPopup.opened ? hideKindsPopup.close() : hideKindsPopup.open()
                ToolTip.visible: hovered && !hideKindsPopup.opened
                ToolTip.delay: 600
                ToolTip.text: qsTr("Tick the types of event to leave out of the list")
                TickListPopup {
                    id: hideKindsPopup
                    y: -height - 4
                    choices: logWin.hideKindChoices
                    ticked: logWin.hiddenKinds
                    onTickChanged: {
                        var t = Object.assign({}, logWin.hiddenKinds);
                        t[key] = checked;
                        logWin.hiddenKinds = t;
                    }
                    onCleared: {
                        logWin.hiddenKinds = ({});
                    }
                    onApplied: logWin.load(true)
                }
            }

            Text {
                text: logWin.loading ? qsTr("Loading events") : qsTr("%1 shown").arg(logWin.entries.length)
                color: logWin.loading ? "#00f5d4" : "#8899aa"
                font.pixelSize: 12
            }

            Text {
                visible: logWin.notice !== ""
                Layout.fillWidth: true
                Layout.preferredWidth: 60
                elide: Text.ElideRight
                text: logWin.notice
                color: "#e0a040"
                font.pixelSize: 12
                ToolTip.visible: noticeArea.containsMouse
                ToolTip.text: logWin.notice
                MouseArea { id: noticeArea; anchors.fill: parent; hoverEnabled: true }
            }

            Item { Layout.fillWidth: true }

            Button {
                visible: logWin.more
                text: qsTr("Load %1 more").arg(logWin.pageSize)
                onClicked: logWin.load(false)
            }
        }
    }
}
