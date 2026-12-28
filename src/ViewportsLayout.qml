import QtQml 2.11
import QtQuick 2.11
import QtQuick.Layouts 1.11
import QtMultimedia 5.11
import CCTV_Viewer.Core 1.0
import CCTV_Viewer.Utils 1.0
import CCTV_Viewer.Models 1.0
import CCTV_Viewer.Hikvision 1.0
import QtQuick.Controls 2.4

FocusScope {
    id: root

    property var size: model.size
    property var model: ViewportsLayoutModel {}
    property string color: "black"
    property int pendingSwapSourceIndex: -1
    // One tile can show the TV guide. The play address stays here and is not written
    // onto the layout, because it only lasts for the current show.
    property int tvIndex: -1
    property string tvUrl: ""
    // A YouTube channel is the page address. The picture address is fetched when it is played.
    // It stays in memory for this showing and is not written onto the layout.
    property string tvPageUrl: ""
    property string tvMediaUrl: ""
    property string tvKind: ""
    property string tvChannelName: ""
    property bool tvGuideOpen: false
    property string tvStatus: ""
    // The channel has its own level. The cameras stay at the volume saved on the layout.
    property real tvVolume: 0.5
    property real tvAudibleVolume: 0.5
    // Camera FFmpeg options kept aside while this tile is on Watch TV.
    // A save writes these, not the channel probe, so the camera is unchanged on disk.
    property int tvOptionsIndex: -1
    property var tvSavedAvFormatOptions: ({})
    property bool tvSavedIgnoreGlobal: false
    // True when Live filled this tile. Picking a channel, or Back, puts the grid back.
    property bool tvGuideFilled: false
    // A drawn aim box or a held PTZ button adds one. Tile drags are counted on their own.
    property int rotateAimHolds: 0
    readonly property bool rotateHold: d.isDragging || rotateAimHolds > 0

    function fillTileForGuide() {
        if (tvIndex < 0)
            return;
        var cell = get(tvIndex);
        if (!cell || cell.fullScreen) {
            tvGuideFilled = false;
            return;
        }
        tvGuideFilled = true;
        cell.fullScreen = true;
    }

    function restoreTileAfterGuide() {
        if (!tvGuideFilled)
            return;
        var index = tvIndex;
        tvGuideFilled = false;
        // Shrinking the tile reparents it. Doing that inside the click that chose
        // the channel locks the window, so the size change waits until the click ends.
        Qt.callLater(function() {
            var cell = index >= 0 ? get(index) : null;
            if (cell && cell.fullScreen)
                cell.fullScreen = false;
        });
    }

    function copyAvOptions(options) {
        var out = {};
        if (!options)
            return out;
        var keys = Object.keys(options);
        for (var i = 0; i < keys.length; ++i)
            out[keys[i]] = options[keys[i]];
        return out;
    }

    // Five seconds and 5 MB, so an HLS audio header is filled in. The camera
    // probe is a tenth of a second and is put back when the channel closes.
    function installTvOptions(index) {
        if (!model || index < 0 || index >= model.count || tvOptionsIndex === index)
            return;
        var item = model.get(index);
        if (!item)
            return;
        tvSavedAvFormatOptions = copyAvOptions(item.avFormatOptions);
        tvSavedIgnoreGlobal = !!item.ignoreGlobalAVFormatOptions;
        tvOptionsIndex = index;
        item.ignoreGlobalAVFormatOptions = true;
        item.avFormatOptions = {
            "analyzeduration": 5000000,
            "probesize": 5000000,
            "timeout": 20000000
        };
    }

    function restoreTvOptions() {
        if (tvOptionsIndex < 0 || !model) {
            tvOptionsIndex = -1;
            return;
        }
        var index = tvOptionsIndex;
        var saved = copyAvOptions(tvSavedAvFormatOptions);
        var ignore = tvSavedIgnoreGlobal;
        tvOptionsIndex = -1;
        tvSavedAvFormatOptions = ({});
        tvSavedIgnoreGlobal = false;
        if (index < 0 || index >= model.count)
            return;
        var item = model.get(index);
        if (!item)
            return;
        item.avFormatOptions = saved;
        item.ignoreGlobalAVFormatOptions = ignore;
    }

    function stopTileDecode(index) {
        if (index < 0)
            return;
        var player = playerPool.activePlayersMap[index];
        if (player && player.updateSource)
            player.updateSource();
    }

    function tileOnTv(index) {
        return tvIndex === index && (tvUrl !== "" || tvPageUrl !== "");
    }

    function tvPlayer() {
        if (tvIndex < 0)
            return null;
        var player = playerPool.activePlayersMap[tvIndex];
        return player || null;
    }

    function openWatch(index, kind) {
        if (!TvGuideCatalog.wanUp)
            return;
        if (kind === "youtube" && !YouTubeResolve.installed)
            return;
        if (tvIndex !== index) {
            if (tvIndex >= 0) {
                restoreTileAfterGuide();
                tvUrl = "";
                tvPageUrl = "";
                tvMediaUrl = "";
                stopTileDecode(tvIndex);
                restoreTvOptions();
            }
            tvUrl = "";
            tvPageUrl = "";
            tvMediaUrl = "";
            tvChannelName = "";
            tvStatus = "";
            // The guide file is chosen from the kind, so set that before the tile.
            tvKind = kind;
            tvIndex = index;
            // Stop the camera before the longer probe is installed, so that probe
            // is not spent opening the camera behind the guide.
            stopTileDecode(index);
            installTvOptions(index);
        } else if (tvKind !== kind) {
            tvUrl = "";
            tvPageUrl = "";
            tvMediaUrl = "";
            tvChannelName = "";
            tvStatus = "";
            tvKind = kind;
            stopTileDecode(index);
        }
        tvKind = kind;
        tvGuideOpen = true;
    }

    function openTv(index) {
        openWatch(index, "xumo");
    }

    function openYouTube(index) {
        openWatch(index, "youtube");
    }

    function closeTv() {
        restoreTileAfterGuide();
        var index = tvIndex;
        tvUrl = "";
        tvPageUrl = "";
        tvMediaUrl = "";
        tvChannelName = "";
        tvStatus = "";
        tvGuideOpen = false;
        tvKind = "";
        if (index >= 0)
            stopTileDecode(index);
        restoreTvOptions();
        tvIndex = -1;
        if (index >= 0)
            stopTileDecode(index);
    }

    Connections {
        target: TvGuideCatalog
        onWanUpChanged: {
            if (!TvGuideCatalog.wanUp && root.tvUrl === "" && root.tvPageUrl === "")
                root.closeTv();
        }
    }

    Connections {
        target: YouTubeResolve
        onFailed: {
            if (root.tvKind !== "youtube" || root.tvIndex < 0)
                return;
            if (root.tvPageUrl !== "" && pageUrl !== root.tvPageUrl)
                return;
            root.tvStatus = message || qsTr("That channel did not start.");
            root.tvMediaUrl = "";
            root.tvPageUrl = "";
            root.tvGuideOpen = true;
        }
    }

    function showTv(url, name) {
        if (tvIndex < 0 || !url)
            return;
        tvChannelName = name || "";
        tvStatus = "";
        tvPageUrl = "";
        tvMediaUrl = "";
        tvKind = "xumo";
        tvUrl = url;
        tvGuideOpen = false;
    }

    function showYouTube(page, name) {
        if (tvIndex < 0 || !page)
            return;
        tvChannelName = name || "";
        tvStatus = qsTr("Starting the channel...");
        tvUrl = "";
        tvKind = "youtube";
        // The page has to be current before the old picture address is dropped,
        // or the tile would open that old address once more.
        tvPageUrl = page;
        tvMediaUrl = "";
        tvGuideOpen = false;
    }

    Component.onDestruction: {
        restoreTileAfterGuide();
        restoreTvOptions();
        playerPool.releaseAll();
    }

    // Keeps a menu inside the window. Qt places it before its entries have their final size (some only appear when the
    // menu is about to show), so the first time it can end up partly off screen. This moves it back once the size is known.
    function fitMenu(m) {
        if (!m || !m.visible || !m.parent)
            return;
        var p = m.parent.mapToItem(null, m.x, m.y);
        var dx = 0, dy = 0;
        if (p.x + m.width > rootWindow.width - 6)
            dx = rootWindow.width - 6 - m.width - p.x;
        if (p.y + m.height > rootWindow.height - 6)
            dy = rootWindow.height - 6 - m.height - p.y;
        if (p.x + dx < 6)
            dx = 6 - p.x;
        if (p.y + dy < 6)
            dy = 6 - p.y;
        if (dx !== 0)
            m.x += dx;
        if (dy !== 0)
            m.y += dy;
    }
    property var fitPending: []
    Timer {
        id: fitTimer
        interval: 40
        repeat: false
        onTriggered: {
            var l = root.fitPending;
            root.fitPending = [];
            for (var i = 0; i < l.length; i++) {
                var entry = l[i];
                root.fitMenu(entry.menu);
                if (entry.item)
                    root.snapBeside(entry.menu, entry.item);
            }
        }
    }
    function popupFitted(m, item, x, y) {
        if (item)
            m.popup(item, x, y);
        else
            m.popup();
        root.fitMenu(m);
        if (item)
            root.snapBeside(m, item);
        var l = root.fitPending;
        l.push({ menu: m, item: item });
        root.fitPending = l;
        fitTimer.restart(); // and again once the entries have settled
    }

    // Width known so far. A floor wider than the real menu opens a gap on the left.
    function menuSpan(sub) {
        if (sub.width > 1)
            return sub.width;
        if (sub.implicitWidth > 1)
            return sub.implicitWidth;
        return 160;
    }

    // Opens a sub-menu against its row: to the right, or to the left when that side leaves the window.
    // The few pixels of overlap are the path onto the list. A gap there falls through onto the menu
    // underneath, and that menu closes this one.
    function popupBeside(sub, item) {
        var p = item.mapToItem(null, 0, 0);
        var w = root.menuSpan(sub);
        var h = sub.height > 1 ? sub.height : sub.implicitHeight;
        var overlap = 8;
        var x = (p.x + item.width + w > rootWindow.width - 6) ? -(w - overlap) : (item.width - overlap);
        var y = 0;
        if (h > 0 && p.y + h > rootWindow.height - 6)
            y = rootWindow.height - 6 - h - p.y; // no room below: slide up so the last item is still on screen
        if (p.y + y < 6)
            y = 6 - p.y;
        root.popupFitted(sub, item, x, y);
    }

    // The menu's real width arrives after it opens. Pull it back against the row once that width is known.
    function snapBeside(sub, item) {
        if (!sub || !sub.visible || !item || !sub.parent)
            return;
        var w = sub.width > 1 ? sub.width : sub.implicitWidth;
        if (!(w > 0))
            return;
        var origin = item.mapToItem(null, 0, 0);
        var overlap = 8;
        var openLeft = origin.x + item.width + w > rootWindow.width - 6;
        var wantX = origin.x + (openLeft ? -(w - overlap) : (item.width - overlap));
        if (wantX < 6)
            wantX = 6;
        if (wantX + w > rootWindow.width - 6)
            wantX = rootWindow.width - 6 - w;
        if (openLeft) {
            if (wantX + w < origin.x + overlap)
                wantX = origin.x + overlap - w;
        } else if (wantX > origin.x + item.width - overlap) {
            wantX = origin.x + item.width - overlap;
        }
        var have = sub.parent.mapToItem(null, sub.x, 0);
        var dx = wantX - have.x;
        if (dx > 1 || dx < -1)
            sub.x += dx;
    }

    // Quick tools > Noise filter: the camera's own "Environmental Noise Filtering" switch. Read when the menu opens,
    // set the other way on a click. The flashing light and warning message reads follow it, on the same worker.
    property string noiseMenuIp: ""
    property string noiseMenuName: ""
    property bool noiseMenuLoading: false
    property string noiseReadIp: ""    // a read started only to show the tick, and to start the reads that follow it
    property var noiseKnown: ({})      // camera address -> {on: bool, none: bool, at: ms}
    property int noiseKnownRev: 0
    function noiseIsOn(ip) {
        var rev = root.noiseKnownRev;
        var known = ip ? root.noiseKnown[ip] : null;
        return !!(known && known.on);
    }
    function noiseHas(ip) {
        var rev = root.noiseKnownRev;
        return !!ip && !(root.noiseKnown[ip] && root.noiseKnown[ip].none);
    }
    // True only after the camera has answered and it has the switch. Until then the menu row stays gray.
    function noiseReady(ip) {
        var rev = root.noiseKnownRev;
        return !!ip && !!root.noiseKnown[ip] && !root.noiseKnown[ip].none;
    }
    function refreshNoiseState(ip) {
        if (!ip || HikvisionBackup.ruleBusy || root.noiseMenuIp !== "")
            return;
        var k = root.noiseKnown[ip];
        if (k && Date.now() - k.at < 20000) {
            root.refreshStrobeState(ip);
            return;
        }
        if (HikvisionBackup.cameraCount() === 0) {
            root.noiseReadIp = ip;
            HikvisionBackup.loadCameras(rootWindow.hikvisionRecordersJson || "[]", Context.config.fileName);
            return;
        }
        HikvisionBackup.checkNoiseFilter(ip);
    }
    function toggleNoiseFilter(ip, name) {
        if (!ip || HikvisionBackup.ruleBusy)
            return;
        root.noiseMenuIp = ip;
        root.noiseMenuName = name || ip;
        rootWindow.showNotice(qsTr("Noise filter") + "\n" + root.noiseMenuName + "\n" + qsTr("asking the camera..."), "#00f5d4", 0);
        if (HikvisionBackup.cameraCount() === 0) {
            root.noiseMenuLoading = true;
            HikvisionBackup.loadCameras(rootWindow.hikvisionRecordersJson || "[]", Context.config.fileName);
            return;
        }
        HikvisionBackup.toggleNoiseFilter(ip);
    }
    // Quick tools > Flashing light: the camera's built-in strobe. Whether the camera has one is asked when the menu
    // opens (after the noise filter read, because the switches share one worker).
    property string strobeMenuIp: ""
    property string strobeMenuName: ""
    property bool strobeMenuLoading: false
    property var strobeKnown: ({})     // camera address -> {has: bool, held: bool, at: ms}
    property int strobeKnownRev: 0
    function strobeHas(ip) {
        var rev = root.strobeKnownRev;
        var known = ip ? root.strobeKnown[ip] : null;
        return !!(known && known.has);
    }
    function strobeHeld(ip) {
        var rev = root.strobeKnownRev;
        var known = ip ? root.strobeKnown[ip] : null;
        return !!(known && known.held);
    }
    function refreshStrobeState(ip) {
        if (!ip || HikvisionBackup.ruleBusy || root.noiseMenuIp !== "" || root.strobeMenuIp !== "")
            return;
        var k = root.strobeKnown[ip];
        if (k && !k.held && Date.now() - k.at < 600000) {
            root.refreshWarnState(ip);
            return;
        }
        if (HikvisionBackup.cameraCount() === 0)
            return;
        HikvisionBackup.checkStrobe(ip);
    }
    function runStrobe(ip, name) {
        if (!ip || HikvisionBackup.ruleBusy)
            return;
        root.strobeMenuIp = ip;
        root.strobeMenuName = name || ip;
        rootWindow.showNotice(qsTr("Flashing light") + "\n" + root.strobeMenuName + "\n" + qsTr("asking the camera..."), "#00f5d4", 0);
        if (HikvisionBackup.cameraCount() === 0) {
            root.strobeMenuLoading = true;
            HikvisionBackup.loadCameras(rootWindow.hikvisionRecordersJson || "[]", Context.config.fileName);
            return;
        }
        HikvisionBackup.startStrobe(ip);
    }
    // Quick tools > Play Warning Message: the camera's own warning clips. Asked when the menu opens, after the flashing
    // light read (the switches share one worker). Choosing one plays that clip once and leaves the saved warning alone.
    property string warnMenuIp: ""
    property string warnMenuName: ""
    property int warnMenuClipId: 0
    property bool warnMenuLoading: false
    property var warnKnown: ({})       // camera address -> {has: bool, held: bool, at: ms, clips: [{id, name}]}
    property int warnKnownRev: 0
    property var emptyWarnClips: []
    function warnHas(ip) {
        var rev = root.warnKnownRev;
        // Clips can arrive before the camera says whether a warning exists. A missing answer is not a bool.
        var known = ip ? root.warnKnown[ip] : null;
        return !!(known && known.has);
    }
    function warnHeld(ip) {
        var rev = root.warnKnownRev;
        var known = ip ? root.warnKnown[ip] : null;
        return !!(known && known.held);
    }
    function warnClipRows(ip) {
        var rev = root.warnKnownRev;
        if (!ip)
            return root.emptyWarnClips;
        var k = root.warnKnown[ip];
        if (k && k.clips)
            return k.clips;
        return root.emptyWarnClips;
    }
    function refreshWarnState(ip) {
        if (!ip || HikvisionBackup.ruleBusy || root.noiseMenuIp !== "" || root.strobeMenuIp !== "" || root.warnMenuIp !== "")
            return;
        var k = root.warnKnown[ip];
        if (k && !k.held && k.clips && Date.now() - k.at < 600000)
            return;
        if (HikvisionBackup.cameraCount() === 0)
            return;
        HikvisionBackup.checkWarning(ip);
    }
    function runWarning(ip, name) {
        if (!ip || HikvisionBackup.ruleBusy)
            return;
        root.warnMenuIp = ip;
        root.warnMenuName = name || ip;
        root.warnMenuClipId = 0;
        rootWindow.showNotice(qsTr("Warning message") + "\n" + root.warnMenuName + "\n" + qsTr("asking the camera..."), "#00f5d4", 0);
        if (HikvisionBackup.cameraCount() === 0) {
            root.warnMenuLoading = true;
            HikvisionBackup.loadCameras(rootWindow.hikvisionRecordersJson || "[]", Context.config.fileName);
            return;
        }
        HikvisionBackup.startWarning(ip);
    }
    function runWarningClip(ip, name, clipId) {
        if (!ip || clipId < 1 || HikvisionBackup.ruleBusy)
            return;
        root.warnMenuIp = ip;
        root.warnMenuName = name || ip;
        root.warnMenuClipId = clipId;
        rootWindow.showNotice(qsTr("Warning message") + "\n" + root.warnMenuName + "\n" + qsTr("asking the camera..."), "#00f5d4", 0);
        if (HikvisionBackup.cameraCount() === 0) {
            root.warnMenuLoading = true;
            HikvisionBackup.loadCameras(rootWindow.hikvisionRecordersJson || "[]", Context.config.fileName);
            return;
        }
        HikvisionBackup.startWarningClip(ip, clipId);
    }
    // Quick tools > Camera settings: the Camera settings window (read only) opened on the camera that was clicked and read at once, with
    // its Status section (uptime, load, restarts, wear on moving parts) among the others. A window already open for that camera is
    // brought forward and read again.
    property var cameraSettingsWins: ({})
    function openCameraSettings(ip, name) {
        if (!ip)
            return;
        var open = root.cameraSettingsWins[ip];
        if (open) {
            open.show();
            open.raise();
            open.showCamera(ip);
            return;
        }
        var w = cameraSettingsComponent.createObject(rootWindow, { "startIp": ip });
        if (!w)
            return;
        var m = root.cameraSettingsWins;
        m[ip] = w;
        root.cameraSettingsWins = m;
        w.closing.connect(function() {
            var k = root.cameraSettingsWins;
            delete k[ip];
            root.cameraSettingsWins = k;
        });
        w.show();
    }
    // Quick tools > Reboot Camera: asks first (the camera goes offline for a minute or two), then restarts only that camera.
    property string rebootMenuIp: ""
    property string rebootMenuName: ""
    property bool rebootMenuLoading: false
    function askReboot(ip, name) {
        if (!ip || HikvisionBackup.ruleBusy)
            return;
        rebootConfirm.camIp = ip;
        rebootConfirm.camName = name || ip;
        rebootConfirm.open();
    }
    function runReboot(ip, name) {
        if (!ip || HikvisionBackup.ruleBusy)
            return;
        root.rebootMenuIp = ip;
        root.rebootMenuName = name || ip;
        rootWindow.showNotice(qsTr("Reboot camera") + "\n" + root.rebootMenuName + "\n" + qsTr("asking the camera..."), "#ff9f43", 0);
        if (HikvisionBackup.cameraCount() === 0) {
            root.rebootMenuLoading = true;
            HikvisionBackup.loadCameras(rootWindow.hikvisionRecordersJson || "[]", Context.config.fileName);
            return;
        }
        HikvisionBackup.rebootCamera(ip);
    }
    Connections {
        target: HikvisionBackup
        function onCamerasLoaded(cameras) {
            if (root.rebootMenuLoading && root.rebootMenuIp !== "") {
                root.rebootMenuLoading = false;
                HikvisionBackup.rebootCamera(root.rebootMenuIp);
            } else if (root.warnMenuLoading && root.warnMenuIp !== "") {
                root.warnMenuLoading = false;
                if (root.warnMenuClipId > 0)
                    HikvisionBackup.startWarningClip(root.warnMenuIp, root.warnMenuClipId);
                else
                    HikvisionBackup.startWarning(root.warnMenuIp);
            } else if (root.strobeMenuLoading && root.strobeMenuIp !== "") {
                root.strobeMenuLoading = false;
                HikvisionBackup.startStrobe(root.strobeMenuIp);
            } else if (root.noiseMenuLoading && root.noiseMenuIp !== "") {
                root.noiseMenuLoading = false;
                HikvisionBackup.toggleNoiseFilter(root.noiseMenuIp);
            } else if (root.noiseReadIp !== "" && root.noiseMenuIp === "" && !HikvisionBackup.ruleBusy) {
                var readIp = root.noiseReadIp;
                root.noiseReadIp = "";
                HikvisionBackup.checkNoiseFilter(readIp);
            }
        }
        function onNoiseFilterResult(ip, state, message) {
            if (state === "on" || state === "off" || state === "unavailable") {
                var k = root.noiseKnown;
                k[ip] = { "on": state === "on", "none": state === "unavailable", "at": Date.now() };
                root.noiseKnown = k;
                root.noiseKnownRev++;
            }
            if (root.noiseMenuIp === "")
                Qt.callLater(function() { root.refreshStrobeState(ip); });
            if (root.noiseMenuIp === "" || ip !== root.noiseMenuIp)
                return;
            var name = root.noiseMenuName;
            root.noiseMenuIp = "";
            var head = qsTr("Noise filter") + "\n" + name + "\n";
            if (state === "on")
                rootWindow.showNotice(head + qsTr("ON: ") + message, "#00ff66", 6000);
            else if (state === "off")
                rootWindow.showNotice(head + qsTr("OFF: ") + message, "#00f5d4", 6000);
            else
                rootWindow.showNotice(head + message, "#ff3333", 10000);
        }
        function onStrobeResult(ip, state, message) {
            if (state === "available" || state === "unavailable" || state === "held") {
                var k = root.strobeKnown;
                k[ip] = { "has": state !== "unavailable", "held": state === "held", "at": Date.now() };
                root.strobeKnown = k;
                root.strobeKnownRev++;
            }
            if (root.strobeMenuIp === "")
                Qt.callLater(function() { root.refreshWarnState(ip); });
            if (root.strobeMenuIp === "" || ip !== root.strobeMenuIp)
                return;
            var name = root.strobeMenuName;
            root.strobeMenuIp = "";
            var head = qsTr("Flashing light") + "\n" + name + "\n";
            if (state === "started")
                rootWindow.showNotice(head + message, "#00ff66", 6000);
            else if (state === "held")
                rootWindow.showNotice(head + message, "#ff9f43", 10000);
            else
                rootWindow.showNotice(head + message, "#ff3333", 10000);
        }
        function onWarningClips(ip, clips) {
            var rows = [];
            if (clips) {
                for (var i = 0; i < clips.length; i++) {
                    var row = clips[i];
                    var id = Number(row.id);
                    var name = String(row.name || "");
                    if (id > 0 && name.length > 0)
                        rows.push({ "id": id, "name": name });
                }
            }
            var k = root.warnKnown;
            var prev = k[ip] ? k[ip] : {};
            prev.clips = rows;
            k[ip] = prev;
            root.warnKnown = k;
            root.warnKnownRev++;
        }
        function onWarningResult(ip, state, message) {
            if (state === "available" || state === "unavailable" || state === "held") {
                var k = root.warnKnown;
                var prev = k[ip] ? k[ip] : {};
                var clips = prev.clips ? prev.clips : [];
                k[ip] = { "has": state !== "unavailable", "held": state === "held", "at": Date.now(), "clips": clips };
                root.warnKnown = k;
                root.warnKnownRev++;
            }
            if (root.warnMenuIp === "" || ip !== root.warnMenuIp)
                return;
            var name = root.warnMenuName;
            root.warnMenuIp = "";
            root.warnMenuClipId = 0;
            var head = qsTr("Warning message") + "\n" + name + "\n";
            if (state === "started")
                rootWindow.showNotice(head + message, "#00ff66", 6000);
            else if (state === "held")
                rootWindow.showNotice(head + message, "#ff9f43", 10000);
            else
                rootWindow.showNotice(head + message, "#ff3333", 10000);
        }
        function onRebootResult(ip, state, message) {
            if (root.rebootMenuIp === "" || ip !== root.rebootMenuIp)
                return;
            var name = root.rebootMenuName;
            root.rebootMenuIp = "";
            var head = qsTr("Reboot camera") + "\n" + name + "\n";
            if (state === "started" || state === "sent")
                rootWindow.showNotice(head + message, "#ff9f43", 12000);
            else
                rootWindow.showNotice(head + message, "#ff3333", 10000);
        }
    }

    QtObject {
        id: playerPool

        property var sharedPlayerComponent: null
        property var activePlayersMap: ({}) // index -> Player
        property var mediaErrorSlotsMap: ({}) // index -> function

        function acquirePlayer(index, parentContainer, viewportItem) {
            if (activePlayersMap[index] !== undefined) {
                releasePlayer(index);
            }

            if (!sharedPlayerComponent || sharedPlayerComponent.status !== Component.Ready)
                sharedPlayerComponent = Qt.createComponent("Player.qml");
            if (sharedPlayerComponent.status !== Component.Ready) {
                console.error("Failed to create Player: " + sharedPlayerComponent.errorString());
                return null;
            }
            var player = sharedPlayerComponent.createObject(root);
            if (!player)
                return null;

            player.parent = parentContainer;

            // Set bindings
            player.visible = Qt.binding(function() {
                return !!(root.visible && parentContainer && parentContainer.visible);
            });
            player.index = index;
            player.color = Qt.binding(function() { return root.color; });
            player.volume = Qt.binding(function() {
                if (root.tileOnTv(index))
                    return root.tvVolume;
                var vItem = root.model.get(index);
                return vItem ? vItem.volume : 0.0;
            });
            player.hideTileControls = Qt.binding(function() {
                return root.tileOnTv(index);
            });
            player.muted = Qt.binding(function() {
                if (typeof generalSettings !== "undefined" && generalSettings.disableAudio) {
                    return true;
                }
                if (typeof rootWindow !== "undefined" && rootWindow.isPlaybackWindowOpen) {
                    return true;
                }
                return player.volume <= 0.0;
            });
            player.avOptions = Qt.binding(function() {
                var vItem = root.model.get(index);
                return vItem ? vItem.avFormatOptions : ({});
            });

            player.ignoreGlobalAVFormatOptions = Qt.binding(function() {
                var vItem = root.model.get(index);
                return vItem ? vItem.ignoreGlobalAVFormatOptions : false;
            });

            player.tileLabel = Qt.binding(function() {
                if (root.tvIndex === index && root.tvChannelName !== "")
                    return root.tvChannelName;
                var vItem = root.model.get(index);
                return vItem && vItem.label ? vItem.label : "";
            });

            player.source = Qt.binding(function() {
                if (root.tvIndex === index) {
                    if (root.tvKind === "youtube" && root.tvPageUrl !== "")
                        return root.tvPageUrl;
                    if (root.tvMediaUrl !== "")
                        return root.tvMediaUrl;
                    if (root.tvPageUrl !== "")
                        return root.tvPageUrl;
                    return root.tvUrl !== "" ? root.tvUrl : "";
                }
                var vItem = root.model.get(index);
                if (!vItem) return "";
                // One-to-one already forces stream 1, so it has to use this camera's own address.
                if (player.isOneToOne)
                    return vItem.url;
                var d2Failed = viewportItem.d2SecondaryUrlFailed;
                if (vItem.streamMode === 1) {
                    return vItem.url;
                } else if (vItem.streamMode === 2) {
                    return (String(vItem.secondaryUrl) !== "" && !d2Failed) ? vItem.secondaryUrl : vItem.url;
                } else if (vItem.streamMode === 3) {
                    return vItem.url;
                } else { // Auto (0)
                    if ((root.size.width > 1 || root.size.height > 1) && !viewportItem.fullScreen && String(vItem.secondaryUrl) !== "" && !d2Failed) {
                        return vItem.secondaryUrl;
                    }
                    return vItem.url;
                }
            });

            player.streamIndex = Qt.binding(function() {
                if (player.isOneToOne) {
                    return 1;
                }
                var vItem = root.model.get(index);
                if (!vItem) return 1;
                var d2Failed = viewportItem.d2SecondaryUrlFailed;
                var isHik = String(vItem.url).indexOf("hikvision://") === 0;
                if (vItem.streamMode === 1) {
                    return 1;
                } else if (vItem.streamMode === 3) {
                    return 3;
                } else if (vItem.streamMode === 2) {
                    return (isHik || (String(vItem.secondaryUrl) !== "" && !d2Failed)) ? 2 : 1;
                } else { // Auto (0)
                    return ((root.size.width > 1 || root.size.height > 1) && !viewportItem.fullScreen && (isHik || (String(vItem.secondaryUrl) !== "" && !d2Failed))) ? 2 : 1;
                }
            });
            player.isSubStream = Qt.binding(function() { return player.streamIndex === 2; });

            player.scale = Qt.binding(function() {
                return viewportItem.zoomEnabled ? viewportItem.zoomScale : 1.0;
            });
            player.transformOrigin = Item.TopLeft;
            player.x = Qt.binding(function() {
                return viewportItem.zoomEnabled ? viewportItem.panX : 0;
            });
            player.y = Qt.binding(function() {
                return viewportItem.zoomEnabled ? viewportItem.panY : 0;
            });

            player.width = Qt.binding(function() { return parentContainer.width; });
            player.height = Qt.binding(function() { return parentContainer.height; });
            // A web address that is refused stays stopped. Opening it again every second
            // waited on this window and the display locked. A recorder stream still retries.
            player.loops = Qt.binding(function() {
                if (root.tileOnTv(index))
                    return 1;
                var vItem = root.model.get(index);
                var url = vItem ? String(vItem.url || "") : "";
                if (url.indexOf("http://") === 0 || url.indexOf("https://") === 0)
                    return 1;
                return MediaPlayer.Infinite;
            });
            player.isFullScreen = Qt.binding(function() { return root.fullScreenIndex === index; });
            // A camera under the maximized picture, or every camera while the window is minimized.
            player.pictureCovered = Qt.binding(function() {
                if (typeof rootWindow !== "undefined" && rootWindow.isWindowMinimized)
                    return true;
                return root.fullScreenIndex >= 0 && root.fullScreenIndex !== index;
            });
            player.tightenOnDrag = Qt.binding(function() {
                return viewportItem.fullScreen || (root.size.width === 1 && root.size.height === 1);
            });
            player.layoutModel = root.model;
            player.rotateLayout = root;

            // Connect mediaError signal
            var slot = function(errorSource) {
                var vItem = root.model.get(index);
                if (vItem && vItem.streamMode !== 3 && errorSource === String(vItem.secondaryUrl)) {
                    viewportItem.d2SecondaryUrlFailed = true;
                }
            };
            player.mediaError.connect(slot);
            mediaErrorSlotsMap[index] = slot;

            activePlayersMap[index] = player;
            return player;
        }

        function releasePlayer(index) {
            var player = activePlayersMap[index];
            if (player) {
                player.parent = null;
                try {
                    var slot = mediaErrorSlotsMap[index];
                    if (slot) {
                        player.mediaError.disconnect(slot);
                    }
                } catch(e) {}
                delete mediaErrorSlotsMap[index];
                
                // Clear bindings so they don't capture parentContainer and viewportItem anymore!
                player.visible = false;
                player.index = -1;
                player.color = "black";
                player.volume = 0;
                player.avOptions = ({});
                // Leave the address. Clearing it evaluates the tile while this player is already
                // leaving, and Qt reports a function call in an invalid context.
                player.isSubStream = false;
                player.scale = 1.0;
                player.x = 0;
                player.y = 0;
                player.width = 0;
                player.height = 0;
                player.setRotateHold(false);

                // Drop the player with the cell. A pool kept every retired picture's
                // decoders alive for as long as the layout stayed on screen.
                player.destroy();
                delete activePlayersMap[index];
            }
        }

        function releaseAll() {
            var indices = Object.keys(activePlayersMap);
            for (var i = 0; i < indices.length; i++) {
                releasePlayer(indices[i]);
            }
        }
    }

    // While one camera fills the layout, move to the next or previous camera in this layout
    // and keep it maximized. Empty cells and cells covered by a merge are skipped. Wraps around.
    function stepMaximizedCamera(direction) {
        if (!direction || d.fullScreenIndex < 0 || !model)
            return false;
        var count = model.count;
        if (count < 1)
            return false;
        var start = d.fullScreenIndex;
        for (var step = 1; step <= count; ++step) {
            var idx = (start + direction * step) % count;
            if (idx < 0)
                idx += count;
            var item = model.get(idx);
            if (!item || item.visible !== ViewportsLayoutItem.Visible)
                continue;
            if (String(item.url || "") === "")
                continue;
            var cell = root.get(idx);
            if (!cell)
                continue;
            var previous = root.get(start);
            if (previous && previous !== cell)
                previous.fullScreen = false;
            d.fullScreenIndex = idx;
            cell.fullScreen = true;
            cell.forceActiveFocus();
            return true;
        }
        return false;
    }

    // Another filled cell in this layout, so a patrol step would leave the camera on screen.
    function hasAnotherMaximizedCamera() {
        if (d.fullScreenIndex < 0 || !model)
            return false;
        var count = model.count;
        var start = d.fullScreenIndex;
        for (var step = 1; step < count; ++step) {
            var idx = (start + step) % count;
            if (idx < 0)
                idx += count;
            var item = model.get(idx);
            if (!item || item.visible !== ViewportsLayoutItem.Visible)
                continue;
            if (String(item.url || "") === "")
                continue;
            return true;
        }
        return false;
    }

    // Watch TV and a recording stay on the camera the wheel would not leave on its own.
    // A recording still accepts the wheel. The patrol waits so it does not close that recording.
    function cameraCycleBlocked() {
        if (d.fullScreenIndex < 0)
            return false;
        if (tvIndex >= 0 && d.fullScreenIndex === tvIndex)
            return true;
        var p = playerPool.activePlayersMap[d.fullScreenIndex];
        return !!(p && p.isQuickPlayback);
    }

    readonly property alias fullScreenIndex: d.fullScreenIndex
    readonly property alias focusIndex: d.focusIndex
    readonly property alias activeFocusIndex: d.activeFocusIndex
    readonly property alias pressAndHoldIndex: d.pressAndHoldIndex
    readonly property alias multiselect: d.multiselect

    onVisibleChanged: {
        d.selectionReset()
        if (!visible) {
            var held = tvIndex;
            restoreTileAfterGuide();
            tvUrl = "";
            tvPageUrl = "";
            tvMediaUrl = "";
            if (held >= 0)
                stopTileDecode(held);
            restoreTvOptions();
            playerPool.releaseAll();
            tvChannelName = "";
            tvStatus = "";
            tvGuideOpen = false;
            tvKind = "";
            tvIndex = -1;
        }
    }

    QtObject {
        id: d

        property real layoutRatio: (model.aspectRatio.width * model.size.width) / (model.aspectRatio.height * model.size.height);
        property int fullScreenIndex: -1
        property int focusIndex: -1
        property int activeFocusIndex: -1
        property int pressAndHoldIndex: -1
        // The two corners of the selection. They stay put when focus leaves the grid
        // (the Merge button) and when a camera is dragged to another tile.
        property int selectionIndex1: -1
        property int selectionIndex2: -1
        property bool selectionActive: false
        property bool selectionRefreshHold: false
        property int selLeft: 0
        property int selTop: 0
        property int selRight: 0
        property int selBottom: 0
        // How many real tiles the block covers. A joined tile is still one tile, so selecting
        // it keeps the green border. Blue is only for a block of two or more tiles.
        property int selectionTiles: 0
        property bool multiselect: selectionTiles > 1
        property int keyModifiers: 0
        property int dragSourceIndex: -1
        property int dragTargetIndex: -1
        property real dragStartX: 0
        property real dragStartY: 0
        property bool isDragging: false
        property bool dragSelects: false
        property string swapInProgressKey: ""

        function swapViewportItems(sourceIndex, targetIndex) {
            if (sourceIndex === targetIndex || sourceIndex < 0 || targetIndex < 0)
                return false;
            if (sourceIndex >= root.model.count || targetIndex >= root.model.count)
                return false;
            // Watch TV is holding this tile's camera options. A swap would leave the
            // channel probe on a camera.
            if (sourceIndex === root.tvIndex || targetIndex === root.tvIndex)
                return false;

            var key = Math.min(sourceIndex, targetIndex) + ":" + Math.max(sourceIndex, targetIndex);
            if (swapInProgressKey === key)
                return false;
            swapInProgressKey = key;

            var sourceItem = root.model.get(sourceIndex);
            var targetItem = root.model.get(targetIndex);
            if (!sourceItem || !targetItem) {
                swapInProgressKey = "";
                return false;
            }

            var sourcePlayer = playerPool.activePlayersMap[sourceIndex];
            var targetPlayer = playerPool.activePlayersMap[targetIndex];
            if (sourcePlayer && sourcePlayer.prepareForSwap)
                sourcePlayer.prepareForSwap();
            if (targetPlayer && targetPlayer.prepareForSwap)
                targetPlayer.prepareForSwap();

            var tempUrl = sourceItem.url;
            var tempSecUrl = sourceItem.secondaryUrl;
            var tempVol = sourceItem.volume;
            var tempOpts = sourceItem.avFormatOptions;
            var tempStreamMode = sourceItem.streamMode;

            sourceItem.url = targetItem.url;
            sourceItem.secondaryUrl = targetItem.secondaryUrl;
            sourceItem.volume = targetItem.volume;
            sourceItem.avFormatOptions = targetItem.avFormatOptions;
            sourceItem.streamMode = targetItem.streamMode;

            targetItem.url = tempUrl;
            targetItem.secondaryUrl = tempSecUrl;
            targetItem.volume = tempVol;
            targetItem.avFormatOptions = tempOpts;
            targetItem.streamMode = tempStreamMode;

            Utils.log_info("Swapped viewport " + (sourceIndex + 1) + " with " + (targetIndex + 1));
            Qt.callLater(function() { d.swapInProgressKey = ""; });
            return true;
        }

        onLayoutRatioChanged: selectionReset()
        onSelectionIndex1Changed: if (!selectionRefreshHold) refreshSelection()
        onSelectionIndex2Changed: if (!selectionRefreshHold) refreshSelection()

        function columnFromIndex(index) {
            if (!(root.size.width > 0))
                return 0;
            return index % root.size.width;
        }

        function rowFromIndex(index) {
            if (!(root.size.width > 0))
                return 0;
            return Math.floor(index / root.size.width);
        }

        function indexFromAddress(column, row) {
            return row * root.size.width + column;
        }

        // A covered slot stores the negative step back to the tile that hides it.
        function anchorIndex(index) {
            if (!root.model || index < 0 || index >= root.model.count)
                return -1;
            var item = root.model.get(index);
            if (!item)
                return -1;
            if (item.visible === ViewportsLayoutItem.Visible)
                return index;
            var col = columnFromIndex(index) + item.columnSpan;
            var row = rowFromIndex(index) + item.rowSpan;
            if (col < 0 || row < 0 || col >= root.size.width || row >= root.size.height)
                return -1;
            var resolved = indexFromAddress(col, row);
            var anchor = root.model.get(resolved);
            if (!anchor || anchor.visible !== ViewportsLayoutItem.Visible)
                return -1;
            return resolved;
        }

        // The block the highlight and the Merge button share. It starts as the rectangle
        // between the two corners, then grows to take in any joined tile it touches.
        function refreshSelection() {
            var left = 0;
            var top = 0;
            var right = 0;
            var bottom = 0;
            var active = false;
            if (root.model && root.size && root.size.width >= 1 && root.size.height >= 1) {
                var a = anchorIndex(selectionIndex1);
                var b = anchorIndex(selectionIndex2);
                if (a >= 0 && b >= 0) {
                    left = Math.min(columnFromIndex(a), columnFromIndex(b));
                    right = Math.max(columnFromIndex(a), columnFromIndex(b)) + 1;
                    top = Math.min(rowFromIndex(a), rowFromIndex(b));
                    bottom = Math.max(rowFromIndex(a), rowFromIndex(b)) + 1;
                    var guard = root.size.width * root.size.height;
                    var grew = true;
                    while (grew && guard-- > 0) {
                        grew = false;
                        for (var i = 0; i < root.model.count; ++i) {
                            var tile = root.model.get(i);
                            if (!tile || tile.visible !== ViewportsLayoutItem.Visible)
                                continue;
                            var spanW = Math.max(tile.columnSpan, 1);
                            var spanH = Math.max(tile.rowSpan, 1);
                            if (spanW === 1 && spanH === 1)
                                continue;
                            var c = columnFromIndex(i);
                            var r = rowFromIndex(i);
                            if ((c + spanW) <= left || c >= right || (r + spanH) <= top || r >= bottom)
                                continue;
                            if (c < left) { left = c; grew = true; }
                            if (c + spanW > right) { right = c + spanW; grew = true; }
                            if (r < top) { top = r; grew = true; }
                            if (r + spanH > bottom) { bottom = r + spanH; grew = true; }
                        }
                    }
                    active = true;
                }
            }
            var tiles = 0;
            if (active) {
                for (var n = 0; n < root.model.count; ++n) {
                    var cell = root.model.get(n);
                    if (!cell || cell.visible !== ViewportsLayoutItem.Visible)
                        continue;
                    var cc = columnFromIndex(n);
                    var rr = rowFromIndex(n);
                    var sw = Math.max(cell.columnSpan, 1);
                    var sh = Math.max(cell.rowSpan, 1);
                    if (cc < right && (cc + sw) > left && rr < bottom && (rr + sh) > top)
                        tiles++;
                }
            }
            selLeft = left;
            selTop = top;
            selRight = right;
            selBottom = bottom;
            selectionTiles = tiles;
            selectionActive = active;
        }

        function selectionTop() { return selTop; }
        function selectionRight() { return selRight; }
        function selectionBottom() { return selBottom; }
        function selectionLeft() { return selLeft; }
        function selectionWidth() { return selectionActive ? selRight - selLeft : 0; }
        function selectionHeight() { return selectionActive ? selBottom - selTop : 0; }

        function selectionContains(index) {
            if (!selectionActive)
                return false;
            var item = root.model.get(index);
            if (!item || item.visible !== ViewportsLayoutItem.Visible)
                return false;
            var column = columnFromIndex(index);
            var row = rowFromIndex(index);
            var spanW = Math.max(item.columnSpan, 1);
            var spanH = Math.max(item.rowSpan, 1);
            return column < selRight && (column + spanW) > selLeft
                    && row < selBottom && (row + spanH) > selTop;
        }

        function setSelectionAnchor(index) {
            if (index < 0)
                return;
            selectionRefreshHold = true;
            if (selectionIndex1 !== index)
                selectionIndex1 = index;
            if (selectionIndex2 !== index)
                selectionIndex2 = index;
            selectionRefreshHold = false;
            refreshSelection();
        }

        function extendSelection(index) {
            if (index < 0)
                return;
            selectionRefreshHold = true;
            if (selectionIndex1 < 0)
                selectionIndex1 = index;
            if (selectionIndex2 !== index)
                selectionIndex2 = index;
            selectionRefreshHold = false;
            refreshSelection();
        }

        function selectionReset() {
            selectionRefreshHold = true;
            if (selectionIndex1 < 0) {
                if (selectionIndex2 !== -1)
                    selectionIndex2 = -1;
            } else if (selectionIndex2 !== selectionIndex1) {
                selectionIndex2 = selectionIndex1;
            }
            selectionRefreshHold = false;
            refreshSelection();
        }
    }

    Rectangle {
        color: root.color
        anchors.fill: parent
    }

    GridLayout {
        id: layout

        width: (root.width / root.height <= d.layoutRatio) ? root.width : root.height * d.layoutRatio;
        height: (root.width / root.height < d.layoutRatio) ? root.width / d.layoutRatio : root.height;
        columns: root.size.width
        rows: root.size.height
        columnSpacing: 0
        rowSpacing: 0
        anchors.centerIn: parent

        Repeater {
            id: repeater

            model: root.visible ? root.model : null

            onCountChanged: {
                if (d.fullScreenIndex >= count) {
                    d.fullScreenIndex = -1;
                }
                if (d.focusIndex) {
                    if (count == 1) {
                        d.focusIndex = 0;
                    } else {
                        d.focusIndex = -1;
                    }
                }
                if (d.activeFocusIndex) {
                    d.activeFocusIndex = -1;
                }
                if (d.pressAndHoldIndex) {
                    d.pressAndHoldIndex = -1;
                }
            }

            // Covered slots stay unloaded. A Player for every slot of a merged grid stalls the window.
            delegate: Loader {
                id: cellLoader

                active: root.visible && ((model.visible === ViewportsLayoutItem.Visible) ? true : false)
                visible: active
                asynchronous: false

                function maximizeCell() {
                    if (item)
                        item.maximizeCell();
                }

                Layout.fillHeight: false
                Layout.fillWidth: false
                // A zero axis is not a layout. It must not be used as a divisor.
                Layout.preferredWidth: root.size.width > 0 ? (layout.width / root.size.width) * Math.max(model.columnSpan, 1) : 0
                Layout.preferredHeight: root.size.height > 0 ? (layout.height / root.size.height) * Math.max(model.rowSpan, 1) : 0
                Layout.minimumWidth: Layout.preferredWidth
                Layout.minimumHeight: Layout.preferredHeight
                Layout.maximumWidth: Layout.preferredWidth
                Layout.maximumHeight: Layout.preferredHeight
                Layout.columnSpan: Math.max(model.columnSpan, 1)
                Layout.rowSpan: Math.max(model.rowSpan, 1)

                sourceComponent: Component {
                Item {
                    id: container
                    // The picture is moved onto the layout while maximized, so it is no longer
                    // container.children[0]. This reference still finds it.
                    property var viewportItem: viewport

                    implicitWidth: root.size.width > 0 ? (layout.width / root.size.width) * Math.max(viewport.columnSpan, 0) : 0
                    implicitHeight: root.size.height > 0 ? (layout.height / root.size.height) * Math.max(viewport.rowSpan, 0) : 0

                    function maximizeCell() {
                        viewport.forceActiveFocus();
                        viewport.fullScreen = true;
                        d.selectionReset();
                    }

                Item {
                    id: viewport

                    x: 0
                    y: 0
                    width: parent.width
                    height: parent.height
                    activeFocusOnTab: d.fullScreenIndex < 0 || d.fullScreenIndex === model.index

                    property int cursorColumnOffset: 0
                    property int cursorRowOffset: 0
                    property bool fullScreen: false
                    readonly property bool dragActive: d.isDragging && d.dragSourceIndex === model.index

                    property var player: null
                    property alias d2SecondaryUrlFailed: d2.secondaryUrlFailed
                    property string cellUrl: model && model.url ? model.url : ""
                    property bool cellReady: false
                    property bool tvWanted: root.tileOnTv(model.index)

                    function ensurePlayer() {
                        if (!cellReady)
                            return;
                        var want = cellUrl !== "" || tvWanted;
                        if (want && !player)
                            player = playerPool.acquirePlayer(model.index, playerContainer, viewport);
                        else if (!want && player) {
                            playerPool.releasePlayer(model.index);
                            player = null;
                        }
                    }

                    onCellUrlChanged: ensurePlayer()
                    onTvWantedChanged: ensurePlayer()
                    Component.onCompleted: {
                        cellReady = true;
                        ensurePlayer();
                    }
                    Component.onDestruction: {
                        playerPool.releasePlayer(model.index);
                    }
                    
                    // Zoom properties
                    property real zoomScale: 1.0
                    property real panX: 0
                    property real panY: 0
                    readonly property bool zoomEnabled: fullScreen || (root.size.width === 1 && root.size.height === 1)

                    // Wheel zoom of the picture that already fills this cell. The point stays under the cursor.
                    function zoomByWheelAt(localX, localY, angleDeltaY) {
                        if (!zoomEnabled)
                            return false;
                        var delta = angleDeltaY / 120;
                        if (delta === 0)
                            return false;
                        var newScale = Number(zoomScale * (1 + delta * 0.1)).clamp(1.0, 10.0);
                        if (newScale === zoomScale)
                            return true;
                        var imageX = (localX - panX) / zoomScale;
                        var imageY = (localY - panY) / zoomScale;
                        zoomScale = newScale;
                        panX = Number(localX - imageX * newScale).clamp(width - width * newScale, 0);
                        panY = Number(localY - imageY * newScale).clamp(height - height * newScale, 0);
                        return true;
                    }

                    readonly property alias selected: d2.selected

                    readonly property alias url: d2.url
                    readonly property alias secondaryUrl: d2.secondaryUrl
                    readonly property alias column: d2.column
                    readonly property alias row: d2.row
                    readonly property alias columnSpan: d2.columnSpan
                    readonly property alias rowSpan: d2.rowSpan
                    readonly property alias volume: d2.volume
                    readonly property alias avFormatOptions: d2.avFormatOptions
                    readonly property alias streamMode: d2.streamMode

                    readonly property alias topIndex: d2.topIndex
                    readonly property alias rightIndex: d2.rightIndex
                    readonly property alias bottomIndex: d2.bottomIndex
                    readonly property alias leftIndex: d2.leftIndex

                    readonly property bool hasAudio: player ? player.hasAudio : false
                    // The level M restores. Full volume is only the fallback when this tile has never been turned up.
                    property real audibleVolume: 1

                    // The cell stays cell-sized. While maximized, this item is moved onto the layout
                    // itself so the picture, its buttons, and a drag all belong to this camera.
                    // A child drawn bigger than its cell never receives those clicks: every ancestor
                    // has to contain the point.
                    function placeForFullScreen() {
                        if (fullScreen) {
                            parent = root;
                            z = 100;
                            x = Qt.binding(function() { return layout.x; });
                            y = Qt.binding(function() { return layout.y; });
                            width = Qt.binding(function() { return layout.width; });
                            height = Qt.binding(function() { return layout.height; });
                        } else {
                            z = 0;
                            parent = container;
                            x = 0;
                            y = 0;
                            width = Qt.binding(function() { return container.width; });
                            height = Qt.binding(function() { return container.height; });
                        }
                    }

                    onVisibleChanged: {
                        fullScreen = false;
                        resetZoom();
                    }
                    property real preFullScreenVolume: 0.0

                    onFullScreenChanged: {
                        placeForFullScreen();
                        if (fullScreen)
                            forceActiveFocus();
                        d2.setCurrentIndex("fullScreenIndex", fullScreen)
                        var vItem = root.model.get(model.index);
                        if (vItem) {
                            if (fullScreen) {
                                preFullScreenVolume = vItem.volume;
                                if (!viewportSettings.noUnmuteWhenFullScreen && vItem.volume <= 0.0) {
                                    vItem.volume = 0.25;
                                }
                            } else {
                                resetZoom();
                                if (!viewportSettings.noUnmuteWhenFullScreen) {
                                    vItem.volume = preFullScreenVolume;
                                }
                            }
                        } else if (!fullScreen) {
                            resetZoom();
                        }
                    }
                    onZoomEnabledChanged: {
                        if (!zoomEnabled) {
                            resetZoom();
                        }
                    }
                    onFocusChanged: {
                        d2.setCurrentIndex("focusIndex", focus);
                        d2.setCurrentIndex("pressAndHoldIndex", false);
                        // Leaving focus must not close this camera. Opening the next one, and moving
                        // this picture onto the layout, both drop focus for a moment. Double-click
                        // and Escape still leave the single-camera view.
                    }
                    onActiveFocusChanged: d2.setCurrentIndex("activeFocusIndex", activeFocus)
                    onSelectedChanged: {
                        if (!selected) {
                            cursorColumnOffset = 0;
                            cursorRowOffset = 0;
                        }
                    }

                    function resetZoom() {
                        zoomScale = 1.0;
                        panX = 0;
                        panY = 0;
                    }

                    Keys.onPressed: {
                        var fullScreenKey = QT_TR_NOOP("F", "Shortcut");
                        if (event.text.toUpperCase() === fullScreenKey ||
                            event.text.toUpperCase() === qsTr(fullScreenKey)) {
                            fullScreen = (root.size.width > 1 && root.size.height > 1) ? !fullScreen : false;
                            d.selectionReset();
                        }

                        function keyNavigationHandler(keyNavigationCallback) {
                            if (fullScreen)
                                return;
                            // The arrow event itself carries Shift. The layout's modifier flag does not:
                            // this tile handles the key first.
                            if (event.modifiers & Qt.ShiftModifier) {
                                var from = d.anchorIndex(d.selectionIndex2);
                                if (from < 0)
                                    from = model.index;
                                d.extendSelection(keyNavigationCallback(from));
                            } else {
                                var nextIndex = keyNavigationCallback(model.index);
                                var nextCell = root.get(nextIndex);
                                if (nextCell)
                                    nextCell.forceActiveFocus();
                                d.setSelectionAnchor(nextIndex);
                            }
                        }

                        switch (event.key) {
                        case Qt.Key_Escape:
                            focus = false;
                            fullScreen = false;
                            break;
                        case Qt.Key_Up:
                            function keyUpCallback(index) {
                                var origin = root.get(index);
                                if (!origin)
                                    return index;
                                var topIndex = origin.topIndex;

                                if (topIndex !== index) {
                                    var dest = root.get(topIndex);
                                    if (dest)
                                        dest.cursorColumnOffset =
                                            d.columnFromIndex(index) + origin.cursorColumnOffset - d.columnFromIndex(topIndex);
                                } else {
                                    origin.cursorRowOffset = Math.max(origin.cursorRowOffset - 1, 0);
                                }

                                return topIndex;
                            }

                            keyNavigationHandler(keyUpCallback);
                            break;
                        case Qt.Key_Down:
                            function keyDownCallback(index) {
                                var origin = root.get(index);
                                if (!origin)
                                    return index;
                                var bottomIndex = origin.bottomIndex;

                                if (bottomIndex !== index) {
                                    var dest = root.get(bottomIndex);
                                    if (dest)
                                        dest.cursorColumnOffset =
                                            d.columnFromIndex(index) + origin.cursorColumnOffset - d.columnFromIndex(bottomIndex);
                                } else {
                                    origin.cursorRowOffset = Math.min(origin.cursorRowOffset + 1, origin.rowSpan - 1);
                                }

                                return bottomIndex;
                            }

                            keyNavigationHandler(keyDownCallback);
                            break;
                        case Qt.Key_Right:
                            function keyRightCallback(index) {
                                var origin = root.get(index);
                                if (!origin)
                                    return index;
                                var rightIndex = origin.rightIndex;

                                if (rightIndex !== index) {
                                    var dest = root.get(rightIndex);
                                    if (dest)
                                        dest.cursorRowOffset =
                                            d.rowFromIndex(index) + origin.cursorRowOffset - d.rowFromIndex(rightIndex);
                                } else {
                                    origin.cursorColumnOffset = Math.min(origin.cursorColumnOffset + 1, origin.columnSpan - 1);
                                }

                                return rightIndex;
                            }

                            keyNavigationHandler(keyRightCallback);
                            break;
                        case Qt.Key_Left:
                            function keyLeftCallback(index) {
                                var origin = root.get(index);
                                if (!origin)
                                    return index;
                                var leftIndex = origin.leftIndex;

                                if (leftIndex !== index) {
                                    var dest = root.get(leftIndex);
                                    if (dest)
                                        dest.cursorRowOffset =
                                            d.rowFromIndex(index) + origin.cursorRowOffset - d.rowFromIndex(leftIndex);
                                } else {
                                    origin.cursorColumnOffset = Math.max(origin.cursorColumnOffset - 1, 0);
                                }

                                return leftIndex;
                            }

                            keyNavigationHandler(keyLeftCallback);
                            break;
                        case Qt.Key_Plus:
                        case Qt.Key_Equal:
                            if (event.text === "+" || event.key === Qt.Key_Plus) {
                                if (viewport.player && viewport.player.recorderIp !== "") {
                                     if (!event.isAutoRepeat) {
                                         HikvisionManager.ptzZoom(viewport.player.recorderIp, viewport.player.recorderPort, viewport.player.username, viewport.player.password, viewport.player.channelId, 11, false);
                                     }
                                     event.accepted = true;
                                 }
                            }
                            break;
                        case Qt.Key_Minus:
                            if (event.text === "-" || event.key === Qt.Key_Minus) {
                                if (viewport.player && viewport.player.recorderIp !== "") {
                                     if (!event.isAutoRepeat) {
                                         HikvisionManager.ptzZoom(viewport.player.recorderIp, viewport.player.recorderPort, viewport.player.username, viewport.player.password, viewport.player.channelId, 12, false);
                                     }
                                     event.accepted = true;
                                 }
                            }
                            break;
                        }
                    }

                    Keys.onReleased: {
                        if (event.isAutoRepeat) {
                            return;
                        }
                        if (event.key === Qt.Key_Plus || event.key === Qt.Key_Equal || event.text === "+") {
                            if (viewport.player && viewport.player.recorderIp !== "") {
                                HikvisionManager.ptzZoom(viewport.player.recorderIp, viewport.player.recorderPort, viewport.player.username, viewport.player.password, viewport.player.channelId, 11, true);
                                event.accepted = true;
                            }
                        } else if (event.key === Qt.Key_Minus || event.text === "-") {
                            if (viewport.player && viewport.player.recorderIp !== "") {
                                HikvisionManager.ptzZoom(viewport.player.recorderIp, viewport.player.recorderPort, viewport.player.username, viewport.player.password, viewport.player.channelId, 12, true);
                                event.accepted = true;
                            }
                        }
                    }

                    QtObject {
                        id: d2

                        property bool selected: d.selectionContains(model.index)

                        property string url: model && model.url ? model.url : ""
                        property string secondaryUrl: model && model.secondaryUrl ? model.secondaryUrl : ""
                        property bool secondaryUrlFailed: false
                        property int column: d.columnFromIndex(model.index)
                        property int row: d.rowFromIndex(model.index)
                        property int columnSpan: model && model.columnSpan !== undefined ? model.columnSpan : 1
                        property int rowSpan: model && model.rowSpan !== undefined ? model.rowSpan : 1
                        property real volume: model && model.volume !== undefined ? model.volume : 0
                        property var avFormatOptions: model ? model.avFormatOptions : ({})
                        property int streamMode: model && model.streamMode !== undefined ? model.streamMode : 0

                        onSecondaryUrlChanged: secondaryUrlFailed = false

                        property int topIndex: spanningIndex(viewport.column + viewport.cursorColumnOffset,
                                                             Number(viewport.row - 1).clamp(0, root.size.height - 1))

                        property int bottomIndex: spanningIndex(viewport.column + viewport.cursorColumnOffset,
                                                                Number(viewport.row + viewport.rowSpan).clamp(0, root.size.height - 1))

                        property int rightIndex: spanningIndex(Utils.ifLeftToRight(
                                                               Number(viewport.column + viewport.columnSpan).clamp(0, root.size.width - 1),
                                                               Number(viewport.column - 1).clamp(0, root.size.width - 1)),
                                                               viewport.row + viewport.cursorRowOffset)

                        property int leftIndex: spanningIndex(Utils.ifLeftToRight(
                                                              Number(viewport.column - 1).clamp(0, root.size.width - 1),
                                                              Number(viewport.column + viewport.columnSpan).clamp(0, root.size.width - 1)),
                                                              viewport.row + viewport.cursorRowOffset)

                        function setCurrentIndex(key, current) {
                            if (current === true) {
                                d[key] = model.index;
                            } else if (d[key] === model.index) {
                                d[key] = -1;
                            }
                        }

                        function spanningIndex(column, row) {
                            var idx = d.indexFromAddress(column, row);

                            if (idx !== model.index) {
                                // Covered cells are not built. Their columnSpan/rowSpan are the
                                // negative offset back to the anchor cell that covers them.
                                var cell = root.model.get(idx);
                                if (cell && cell.visible !== ViewportsLayoutItem.Visible) {
                                    idx = d.indexFromAddress(d.columnFromIndex(idx) + cell.columnSpan,
                                                             d.rowFromIndex(idx) + cell.rowSpan);
                                }
                            }

                            return idx;
                        }
                    }

                    Rectangle {
                        id: playerContainer

                        color: root.color
                        anchors.fill: parent
                        clip: true
                        opacity: viewport.dragActive ? 0.5 : 1.0
                        Behavior on opacity { NumberAnimation { duration: 120 } }
                    }

                    Rectangle {
                        id: emptyViewportBorder
                        anchors.fill: parent
                        color: "transparent"
                        border.width: 1
                        border.color: "#182026"
                        visible: model.url === "" && !root.tileOnTv(model.index)
                    }

                    Rectangle {
                        id: selectionRect

                        color: "transparent"
                        anchors.fill: parent

                        states: [
                            State {
                                name: "multiselect"
                                when: root.multiselect && viewport.selected

                                PropertyChanges {
                                    target: selectionRect
                                    color: "#4000a8ff"
                                }
                            }
                        ]
                    }

                    Rectangle {
                        id: selectionFrame

                        color: "transparent"
                        border.color: "transparent"
                        anchors.fill: parent

                        states: [
                            State {
                                name: "active"
                                when: viewport.activeFocus && !Context.config.kioskMode

                                PropertyChanges {
                                    target: selectionFrame
                                    border.width: 1
                                    border.color: "#00dd00"
                                }
                            },
                            State {
                                name: "swapSource"
                                when: root.pendingSwapSourceIndex === model.index

                                PropertyChanges {
                                    target: selectionFrame
                                    border.width: 2
                                    border.color: "#00f5d4"
                                }
                            },
                            State {
                                name: "dragSource"
                                when: d.isDragging && d.dragSourceIndex === model.index

                                PropertyChanges {
                                    target: selectionFrame
                                    border.width: 3
                                    border.color: "#ff7a00"
                                }
                            },
                            State {
                                name: "dragTarget"
                                when: d.isDragging && d.dragTargetIndex === model.index

                                PropertyChanges {
                                    target: selectionFrame
                                    border.width: 3
                                    border.color: "#00f5d4"
                                }
                            }
                        ]
                    }

                    Item {
                        id: dragDummyViewport
                        width: 1; height: 1
                        visible: false
                    }
                    MouseArea {
                        id: viewportMouseArea
                        z: -1
                        anchors.fill: parent

                        // Enable wheel events for zooming, and middle-button drag for panning
                        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                        hoverEnabled: true
                        property bool panning: false
                        property real panLastX: 0
                        property real panLastY: 0
                        cursorShape: panning ? Qt.ClosedHandCursor
                                             : (d.isDragging ? Qt.DragMoveCursor
                                                             : (root.pendingSwapSourceIndex >= 0 ? Qt.DragMoveCursor : Qt.ArrowCursor))

                        function clampPan() {
                            var scale = viewport.zoomScale;
                            viewport.panX = Number(viewport.panX).clamp(viewport.width - viewport.width * scale, 0);
                            viewport.panY = Number(viewport.panY).clamp(viewport.height - viewport.height * scale, 0);
                        }

                        onPressed: {
                            if (mouse.button === Qt.MiddleButton) {
                                if (viewport.zoomEnabled && viewport.zoomScale > 1.0) {
                                    panning = true;
                                    panLastX = mouse.x;
                                    panLastY = mouse.y;
                                    mouse.accepted = true;
                                }
                                return;
                            }
                            if (mouse.button === Qt.RightButton) {
                                if (generalSettings.enableContextMenu) {
                                    root.pendingSwapSourceIndex = -1;
                                    root.popupFitted(contextMenu, null, 0, 0);
                                }
                                return;
                            }
                            // While the Add camera window is open, a click picks the cell it fills next
                            if (addCameraDialog.visible && addCameraDialog.layoutModel === root.model) {
                                addCameraDialog.targetIndex = model.index;
                            }
                            // This picture covers the layout. A drag on it must not swap in another camera.
                            // A channel on this tile is the same: the drag would swap the camera away.
                            if (viewport.fullScreen || root.tileOnTv(model.index)) {
                                d.dragSourceIndex = -1;
                                d.dragSelects = false;
                                d.isDragging = false;
                                viewport.forceActiveFocus();
                                return;
                            }
                            // Left button: record potential drag start in root coordinates.
                            // Shift or Ctrl chooses tiles. A plain drag swaps cameras and leaves the selection.
                            var pt = viewportMouseArea.mapToItem(root, mouse.x, mouse.y);
                            d.dragSourceIndex = model.index;
                            d.dragStartX = pt.x;
                            d.dragStartY = pt.y;
                            d.isDragging = false;
                            d.dragTargetIndex = -1;
                            d.dragSelects = (mouse.modifiers & (Qt.ShiftModifier | Qt.ControlModifier)) !== 0;
                            if (d.dragSelects)
                                d.extendSelection(model.index);
                        }
                        onPositionChanged: {
                            if (panning) {
                                viewport.panX += mouse.x - panLastX;
                                viewport.panY += mouse.y - panLastY;
                                panLastX = mouse.x;
                                panLastY = mouse.y;
                                clampPan();
                                return;
                            }
                            if (viewport.fullScreen)
                                return;
                            if (d.dragSelects && d.dragSourceIndex >= 0) {
                                var selectPt = viewportMouseArea.mapToItem(root, mouse.x, mouse.y);
                                var under = root.indexAt(selectPt.x, selectPt.y);
                                if (under >= 0)
                                    d.extendSelection(under);
                                return;
                            }
                            if (d.dragSourceIndex >= 0 && !d.isDragging) {
                                var pt = viewportMouseArea.mapToItem(root, mouse.x, mouse.y);
                                var dx = Math.abs(pt.x - d.dragStartX);
                                var dy = Math.abs(pt.y - d.dragStartY);
                                if (dx > 15 || dy > 15) {
                                    d.isDragging = true;
                                    d.dragTargetIndex = root.indexAt(pt.x, pt.y);
                                }
                            }
                        }
                        onReleased: {
                            if (mouse.button === Qt.MiddleButton || panning) {
                                panning = false;
                                return;
                            }
                            var pt = viewportMouseArea.mapToItem(root, mouse.x, mouse.y);
                            var targetIndex = root.indexAt(pt.x, pt.y);

                            if (d.dragSelects && d.dragSourceIndex >= 0) {
                                if (targetIndex >= 0)
                                    d.extendSelection(targetIndex);
                            } else if (d.dragSourceIndex >= 0 && targetIndex >= 0 && targetIndex !== d.dragSourceIndex) {
                                var dx = Math.abs(pt.x - d.dragStartX);
                                var dy = Math.abs(pt.y - d.dragStartY);
                                if ((dx > 15 || dy > 15) && generalSettings.allowSwappingViewports) {
                                    d.swapViewportItems(d.dragSourceIndex, targetIndex);
                                }
                            } else if (!d.isDragging && d.dragSourceIndex >= 0) {
                                // Normal click behavior (no drag occurred)
                                var clickTargetIndex = model.index;
                                if (root.pendingSwapSourceIndex >= 0 && generalSettings.allowSwappingViewports) {
                                    var sourceIndex = root.pendingSwapSourceIndex;
                                    if (sourceIndex !== clickTargetIndex) {
                                        d.swapViewportItems(sourceIndex, clickTargetIndex);
                                    }
                                    root.pendingSwapSourceIndex = -1;
                                } else if (mouse.modifiers & (Qt.ShiftModifier | Qt.ControlModifier)) {
                                    d.extendSelection(clickTargetIndex);
                                } else {
                                    viewport.forceActiveFocus();
                                    d.setSelectionAnchor(clickTargetIndex);
                                }
                            }
                            d.dragSourceIndex = -1;
                            d.dragTargetIndex = -1;
                            d.isDragging = false;
                            d.dragSelects = false;
                        }
                        onPressAndHold: d2.setCurrentIndex("pressAndHoldIndex", true)
                        onDoubleClicked: {
                            viewport.fullScreen = (root.size.width > 1 && root.size.height > 1) ? !viewport.fullScreen : false;
                            d.selectionReset();
                        }

                        // Handle mousewheel zoom when in fullscreen (requires CTRL modifier)
                        onWheel: {
                            if (root.tvIndex === model.index) {
                                wheel.accepted = true;
                                return;
                            }
                            // The magnifying glass, or a picture already zoomed that way, takes the
                            // wheel. Ctrl still zooms the other way. A maximized camera with the tool
                            // off still moves to the next camera.
                            if (viewport.player && (viewport.player.isZoomSelectionMode || viewport.player.isZoomed) &&
                                !(wheel.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) {
                                var pp = viewport.player.mapFromItem(viewportMouseArea, wheel.x, wheel.y);
                                viewport.player.zoomByWheel(wheel.angleDelta.y, pp.x, pp.y);
                                wheel.accepted = true;
                            } else if (wheel.modifiers & Qt.ControlModifier) {
                                if (!viewport.fullScreen && root.size.width > 1 && root.size.height > 1) {
                                    viewport.fullScreen = true;
                                    viewport.forceActiveFocus();
                                    d.selectionReset();
                                }

                                if (viewport.zoomEnabled) {
                                    var delta = wheel.angleDelta.y / 120;
                                    var zoomFactor = 1 + (delta * 0.1);

                                    var newScale = viewport.zoomScale * zoomFactor;
                                    newScale = Number(newScale).clamp(1.0, 10.0);

                                    if (newScale !== viewport.zoomScale) {
                                        var mouseX = wheel.x;
                                        var mouseY = wheel.y;

                                        var imageX = (mouseX - viewport.panX) / viewport.zoomScale;
                                        var imageY = (mouseY - viewport.panY) / viewport.zoomScale;

                                        viewport.zoomScale = newScale;

                                        viewport.panX = mouseX - imageX * newScale;
                                        viewport.panY = mouseY - imageY * newScale;

                                        var minPanX = viewport.width - (viewport.width * newScale);
                                        var maxPanX = 0;
                                        var minPanY = viewport.height - (viewport.height * newScale);
                                        var maxPanY = 0;

                                        viewport.panX = Number(viewport.panX).clamp(minPanX, maxPanX);
                                        viewport.panY = Number(viewport.panY).clamp(minPanY, maxPanY);
                                    }
                                }

                                wheel.accepted = true;
                            } else if (root.fullScreenIndex >= 0 &&
                                       !(wheel.modifiers & (Qt.AltModifier | Qt.MetaModifier))) {
                                // Covered cells sit under the maximized picture. A wheel there still
                                // changes that camera, rather than switching to another layout.
                                var stepDelta = wheel.angleDelta.y;
                                if (stepDelta === 0 && wheel.pixelDelta)
                                    stepDelta = wheel.pixelDelta.y;
                                if (stepDelta === 0)
                                    stepDelta = wheel.angleDelta.x;
                                if (stepDelta !== 0 && rootWindow.wheelStepAllowed())
                                    root.stepMaximizedCamera(stepDelta > 0 ? 1 : -1);
                                wheel.accepted = true;
                            } else if (!(wheel.modifiers & (Qt.AltModifier | Qt.MetaModifier)) &&
                                       !viewport.fullScreen &&
                                       !(root.size.width === 1 && root.size.height === 1)) {
                                var host = rootWindow.activeLayoutWindow ? rootWindow.activeLayoutWindow : rootWindow;
                                var collection = (host === rootWindow) ? layoutsCollectionModel : host.layoutsModel;
                                var current = (host === rootWindow) ? stackLayout.currentIndex : host.layoutIndex;
                                rootWindow.handleLayoutWheel(wheel, collection, current, function(idx) {
                                    if (host === rootWindow) {
                                        rootWindow.selectLayout(idx);
                                    } else {
                                        host.layoutIndex = idx;
                                    }
                                });
                            }
                        }
                    }

                    Menu {
                        id: contextMenu
                        margins: 6 // keeps the menu inside the window, even for a small cell near an edge
                        
                        // When "Stream Select" is clicked, the menu auto-closes (Qt default
                        // for triggered items) which would instantly kill the submenu via
                        // onClosed. This flag lets the submenu survive that specific close.
                        property bool keepSubMenuOpen: false

                        // State of the per-camera detection indicator, read when the menu opens.
                        property bool targetOn: false
                        property bool targetAvailable: false
                        property bool soundOn: false
                        onAboutToShow: {
                            var p = playerPool.activePlayersMap[model.index];
                            targetAvailable = !!p && p.isHikvision && !p.isQuickPlayback;
                            targetOn = !!p && p.targetEnabledHere();
                            soundOn = !!p && p.soundEnabledHere();
                        }
                        
                        topPadding: 5
                        bottomPadding: 5
                        
                        onClosed: {
                            if (!keepSubMenuOpen) {
                                streamSubMenu.close();
                                watchTvSubMenu.close();
                                warnSoundSubMenu.close(); quickToolsSubMenu.close();
                                vcaSubMenu.close();
                            }
                            keepSubMenuOpen = false;
                        }
                        
                        // No open or close animation: the menu is shown at once. The rows stay put and turn gray
                        // when they do not apply, so opening does not have to rebuild the list.
                        
                        background: Rectangle {
                            implicitWidth: 160
                            color: "#111114"
                            border.color: "#16FFFFFF"
                            border.width: 1
                            radius: 6
                        }
                        
                        MenuItem {
                            id: addCameraMenuItem
                            text: model.url === "" ? qsTr("LNG_00571") : qsTr("LNG_00572")
                            visible: true
                            enabled: true
                            leftPadding: 12

                            contentItem: Text {
                                text: addCameraMenuItem.text
                                font {
                                    pixelSize: 11
                                    bold: false
                                }
                                color: addCameraMenuItem.hovered ? "#38BDF8" : "#F4F4F5"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }

                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: addCameraMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: addCameraMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            onHoveredChanged: {
                                if (hovered) {
                                    streamSubMenu.close();
                                    watchTvSubMenu.close();
                                    warnSoundSubMenu.close(); quickToolsSubMenu.close();
                                    vcaSubMenu.close();
                                }
                            }

                            onTriggered: {
                                addCameraDialog.targetIndex = model.index;
                                addCameraDialog.layoutModel = root.model;
                                addCameraDialog.open();
                            }
                        }

                        MenuItem {
                            id: watchTvMenuItem
                            text: root.tvIndex === model.index ? qsTr("Close TV") : qsTr("Watch TV")
                            // The public internet, or this tile is already showing a channel.
                            visible: TvGuideCatalog.wanUp || root.tvIndex === model.index
                            height: visible ? implicitHeight : 0
                            enabled: visible
                            leftPadding: 12

                            contentItem: RowLayout {
                                spacing: 8
                                Text {
                                    Layout.fillWidth: true
                                    text: watchTvMenuItem.text
                                    font {
                                        pixelSize: 11
                                        bold: false
                                    }
                                    color: watchTvMenuItem.hovered ? "#38BDF8" : "#F4F4F5"
                                    horizontalAlignment: Text.AlignLeft
                                    verticalAlignment: Text.AlignVCenter
                                }
                                Text {
                                    text: "▶"
                                    visible: root.tvIndex !== model.index
                                    font {
                                        pixelSize: 9
                                        bold: false
                                    }
                                    color: watchTvMenuItem.hovered ? "#38BDF8" : "#F4F4F5"
                                    horizontalAlignment: Text.AlignRight
                                    verticalAlignment: Text.AlignVCenter
                                    rightPadding: 8
                                }
                            }

                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: watchTvMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: watchTvMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            onHoveredChanged: {
                                if (!hovered)
                                    return;
                                streamSubMenu.close();
                                warnSoundSubMenu.close(); quickToolsSubMenu.close();
                                vcaSubMenu.close();
                                if (root.tvIndex === model.index)
                                    watchTvSubMenu.close();
                                else
                                    root.popupBeside(watchTvSubMenu, watchTvMenuItem);
                            }

                            onTriggered: {
                                if (root.tvIndex === model.index) {
                                    watchTvSubMenu.close();
                                    contextMenu.close();
                                    root.closeTv();
                                    return;
                                }
                                contextMenu.keepSubMenuOpen = true;
                                root.popupBeside(watchTvSubMenu, watchTvMenuItem);
                            }
                        }

                        MenuItem {
                            id: streamSelectMenuItem
                            text: qsTr("LNG_00474")
                            visible: true
                            enabled: model.url !== "" && generalSettings.enableStreamSelection
                            leftPadding: 12
                            
                            contentItem: RowLayout {
                                spacing: 8
                                Text {
                                    Layout.fillWidth: true
                                    text: streamSelectMenuItem.text
                                    font {
                                        pixelSize: 11
                                        bold: false
                                    }
                                    color: streamSelectMenuItem.enabled ? (streamSelectMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                    horizontalAlignment: Text.AlignLeft
                                    verticalAlignment: Text.AlignVCenter
                                }
                                Text {
                                    text: "▶"
                                    font {
                                        pixelSize: 9
                                        bold: false
                                    }
                                    color: streamSelectMenuItem.enabled ? (streamSelectMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                    horizontalAlignment: Text.AlignRight
                                    verticalAlignment: Text.AlignVCenter
                                    rightPadding: 8
                                }
                            }
                            
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: streamSelectMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: streamSelectMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }
                            
                            onHoveredChanged: {
                                if (hovered && enabled) {
                                    root.popupBeside(streamSubMenu, streamSelectMenuItem);
                                }
                            }
                            
                            onTriggered: {
                                // Mark the submenu to survive the parent menu's
                                // auto-close, then open it.
                                contextMenu.keepSubMenuOpen = true;
                                root.popupBeside(streamSubMenu, streamSelectMenuItem);
                            }
                        }

                        MenuItem {
                            id: removeCameraMenuItem
                            text: qsTr("LNG_00473")
                            visible: true
                            enabled: model.url !== "" && generalSettings.enableRemoveCamera
                            leftPadding: 12
                            
                            contentItem: Text {
                                text: removeCameraMenuItem.text
                                font {
                                    pixelSize: 11
                                    bold: false
                                }
                                color: removeCameraMenuItem.enabled ? (removeCameraMenuItem.hovered ? "#ff3333" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: removeCameraMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: removeCameraMenuItem.hovered ? "#ff3333" : "transparent"
                                border.width: 0
                                radius: 4
                            }
                            
                            onHoveredChanged: {
                                if (hovered) {
                                    streamSubMenu.close();
                                    watchTvSubMenu.close();
                                    warnSoundSubMenu.close(); quickToolsSubMenu.close();
                                    vcaSubMenu.close();
                                }
                            }
                            
                            onTriggered: {
                                removeCameraConfirmDialog.index = model.index;
                                removeCameraConfirmDialog.open();
                            }
                        }


                        MenuItem {
                            id: playMenuItem
                            text: qsTr("LNG_00469")
                            visible: true
                            enabled: model.url !== ""
                            leftPadding: 12
                            
                            contentItem: Text {
                                text: playMenuItem.text
                                font { pixelSize: 11; bold: false }
                                color: playMenuItem.enabled ? (playMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: playMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: playMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }
                            
                            onHoveredChanged: {
                                if (hovered) {
                                    streamSubMenu.close();
                                    watchTvSubMenu.close();
                                    warnSoundSubMenu.close(); quickToolsSubMenu.close();
                                    vcaSubMenu.close();
                                }
                            }
                            
                            onTriggered: {
                                var player = playerPool.activePlayersMap[model.index];
                                if (player) {
                                    player.openPlayback(24, 3600);
                                }
                            }
                        }

                        MenuItem {
                            id: webUiMenuItem
                            text: qsTr("Open camera web UI")
                            visible: true
                            enabled: model.url !== "" && String(model.url).indexOf("hikvision://") !== -1
                            leftPadding: 12

                            contentItem: Text {
                                text: webUiMenuItem.text
                                font { pixelSize: 11; bold: false }
                                color: webUiMenuItem.enabled ? (webUiMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: webUiMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: webUiMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            onHoveredChanged: {
                                if (hovered) {
                                    streamSubMenu.close();
                                    watchTvSubMenu.close();
                                    warnSoundSubMenu.close(); quickToolsSubMenu.close();
                                    vcaSubMenu.close();
                                }
                            }

                            onTriggered: {
                                var player = playerPool.activePlayersMap[model.index];
                                if (player) {
                                    player.openCameraWebUi();
                                }
                            }
                        }


                        MenuItem {
                            id: quickToolsMenuItem
                            text: qsTr("Quick tools")
                            visible: true
                            enabled: model.url !== ""
                            leftPadding: 12

                            contentItem: RowLayout {
                                spacing: 8
                                Text {
                                    Layout.fillWidth: true
                                    text: quickToolsMenuItem.text
                                    font { pixelSize: 11; bold: false }
                                    color: quickToolsMenuItem.enabled ? (quickToolsMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                    horizontalAlignment: Text.AlignLeft
                                    verticalAlignment: Text.AlignVCenter
                                }
                                Text {
                                    text: "\u25B6"
                                    font { pixelSize: 9; bold: false }
                                    color: quickToolsMenuItem.enabled ? (quickToolsMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                    horizontalAlignment: Text.AlignRight
                                    verticalAlignment: Text.AlignVCenter
                                    rightPadding: 8
                                }
                            }
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: quickToolsMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: quickToolsMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            onHoveredChanged: {
                                if (hovered && enabled) {
                                    streamSubMenu.close();
                                    watchTvSubMenu.close();
                                    vcaSubMenu.close();
                                    root.popupBeside(quickToolsSubMenu, quickToolsMenuItem);
                                }
                            }

                            onTriggered: {
                                contextMenu.keepSubMenuOpen = true;
                                root.popupBeside(quickToolsSubMenu, quickToolsMenuItem);
                            }
                        }

                        MenuItem {
                            id: vcaMenuItem
                            text: qsTr("VCA")
                            visible: true
                            enabled: model.url !== "" && String(model.url).indexOf("hikvision://") !== -1 && contextMenu.targetAvailable
                            leftPadding: 12

                            contentItem: RowLayout {
                                spacing: 8
                                Text {
                                    Layout.fillWidth: true
                                    text: vcaMenuItem.text
                                    font { pixelSize: 11; bold: false }
                                    color: vcaMenuItem.enabled ? (vcaMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                    horizontalAlignment: Text.AlignLeft
                                    verticalAlignment: Text.AlignVCenter
                                }
                                Text {
                                    text: "\u25B6"
                                    font { pixelSize: 9; bold: false }
                                    color: vcaMenuItem.enabled ? (vcaMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                    horizontalAlignment: Text.AlignRight
                                    verticalAlignment: Text.AlignVCenter
                                    rightPadding: 8
                                }
                            }
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: vcaMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: vcaMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            onHoveredChanged: {
                                if (hovered && enabled) {
                                    streamSubMenu.close();
                                    watchTvSubMenu.close();
                                    warnSoundSubMenu.close(); quickToolsSubMenu.close();
                                    root.popupBeside(vcaSubMenu, vcaMenuItem);
                                }
                            }

                            onTriggered: {
                                contextMenu.keepSubMenuOpen = true;
                                root.popupBeside(vcaSubMenu, vcaMenuItem);
                            }
                        }

                        MenuItem {
                            id: targetMenuItem
                            text: (contextMenu.targetOn ? "\u2713 " : "    ") + qsTr("Detection frame")
                            visible: true
                            enabled: model.url !== "" && String(model.url).indexOf("hikvision://") !== -1 && contextMenu.targetAvailable && generalSettings.showTargetIndicator
                            leftPadding: 12

                            contentItem: Text {
                                text: targetMenuItem.text
                                font { pixelSize: 11; bold: false }
                                color: targetMenuItem.enabled ? (targetMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: targetMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: targetMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                            ToolTip.text: generalSettings.showTargetIndicator ? qsTr("Show a frame and label on this camera when it detects a human, vehicle or animal (only what is drawn; the detection log is set in General settings)") : qsTr("Turn on the detection frame in the settings window first")

                            onHoveredChanged: {
                                if (hovered) {
                                    streamSubMenu.close();
                                    watchTvSubMenu.close();
                                    warnSoundSubMenu.close(); quickToolsSubMenu.close();
                                    vcaSubMenu.close();
                                }
                            }

                            onTriggered: {
                                var player = playerPool.activePlayersMap[model.index];
                                if (player) {
                                    player.toggleTargetHere();
                                }
                            }
                        }

                        MenuItem {
                            id: soundMenuItem
                            text: (contextMenu.soundOn ? "\u2713 " : "    ") + qsTr("Detection sound")
                            visible: true
                            enabled: model.url !== "" && String(model.url).indexOf("hikvision://") !== -1 && contextMenu.targetAvailable
                            leftPadding: 12

                            contentItem: Text {
                                text: soundMenuItem.text
                                font { pixelSize: 11; bold: false }
                                color: soundMenuItem.enabled ? (soundMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: soundMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: soundMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                            ToolTip.text: qsTr("Play the detection sound on this camera. The sound is chosen in the settings. This camera waits 10 seconds before it plays again.")

                            onHoveredChanged: {
                                if (hovered) {
                                    streamSubMenu.close();
                                    watchTvSubMenu.close();
                                    warnSoundSubMenu.close(); quickToolsSubMenu.close();
                                    vcaSubMenu.close();
                                }
                            }

                            onTriggered: {
                                var player = playerPool.activePlayersMap[model.index];
                                if (player)
                                    player.toggleSoundHere();
                            }
                        }

                        MenuItem {
                            id: detectionLogMenuItem
                            text: qsTr("Detection events...")
                            visible: true
                            enabled: model.url !== "" && String(model.url).indexOf("hikvision://") !== -1 && contextMenu.targetAvailable
                            leftPadding: 12

                            contentItem: Text {
                                text: detectionLogMenuItem.text
                                font { pixelSize: 11; bold: false }
                                color: detectionLogMenuItem.enabled ? (detectionLogMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: detectionLogMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: detectionLogMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                            ToolTip.text: qsTr("Show the latest detections logged for this camera")

                            onHoveredChanged: {
                                if (hovered) {
                                    streamSubMenu.close();
                                    watchTvSubMenu.close();
                                    warnSoundSubMenu.close(); quickToolsSubMenu.close();
                                    vcaSubMenu.close();
                                }
                            }

                            onTriggered: {
                                var player = playerPool.activePlayersMap[model.index];
                                if (!player)
                                    return;
                                var win = detectionLogComponent.createObject(rootWindow, {
                                    "cameraIp": player.detectionLogIp(),
                                    "cameraName": player.cameraNameInfo
                                });
                                if (win)
                                    win.show();
                            }
                        }

                    }

                    Menu {
                        id: quickToolsSubMenu
                        property string ruleIp: ""
                        property bool keepClipMenu: false
                        onAboutToShow: {
                            var p = playerPool.activePlayersMap[model.index];
                            ruleIp = (p && p.isHikvision && !p.isQuickPlayback) ? p.detectionLogIp() : "";
                            root.refreshNoiseState(ruleIp);
                            if (!keepClipMenu)
                                warnSoundSubMenu.close();
                        }
                        onClosed: {
                            if (!keepClipMenu)
                                warnSoundSubMenu.close();
                            keepClipMenu = false;
                        }
                        margins: 6 // keeps the menu inside the window, even for a small cell near an edge

                        topPadding: 5
                        bottomPadding: 5

                        // No open or close animation: the menu is shown at once. The rows stay put and turn gray
                        // when they do not apply, so opening does not have to rebuild the list.

                        background: Rectangle {
                            implicitWidth: 200
                            color: "#111114"
                            border.color: "#16FFFFFF"
                            border.width: 1
                            radius: 6
                        }

                        MenuItem {
                            id: reloadMenuItem
                            text: qsTr("LNG_00471")
                            visible: true
                            enabled: model.url !== "" && (playerPool.activePlayersMap[model.index] ? !playerPool.activePlayersMap[model.index].isQuickPlayback : true)
                            leftPadding: 12
                            
                            contentItem: Text {
                                text: reloadMenuItem.text
                                font { pixelSize: 11; bold: false }
                                color: reloadMenuItem.enabled ? (reloadMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: reloadMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: reloadMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }
                            
                            onHoveredChanged: if (hovered) warnSoundSubMenu.close()
                            onTriggered: {
                            contextMenu.close();
                                var player = playerPool.activePlayersMap[model.index];
                                if (player) {
                                    player.reload();
                                }
                            }
                        }

                        MenuItem {
                            id: setupCheckMenuItem
                            text: qsTr("Check detection setup...")
                            visible: true
                            enabled: model.url !== "" && String(model.url).indexOf("hikvision://") !== -1 && contextMenu.targetAvailable
                            leftPadding: 12

                            contentItem: Text {
                                text: setupCheckMenuItem.text
                                font { pixelSize: 11; bold: false }
                                color: setupCheckMenuItem.enabled ? (setupCheckMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: setupCheckMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: setupCheckMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                            ToolTip.text: qsTr("Read this camera's detection settings and list what is missing. It changes nothing.")

                            onHoveredChanged: if (hovered) warnSoundSubMenu.close()
                            onTriggered: {
                            contextMenu.close();
                                var player = playerPool.activePlayersMap[model.index];
                                if (!player)
                                    return;
                                var key = player.recorderIp + "#" + player.channelId;
                                rootWindow.checkDetectionSetup(key);
                                var win = setupCheckComponent.createObject(rootWindow, { "focusKey": key });
                                if (win)
                                    win.show();
                            }
                        }

                        MenuItem {
                            id: changeSettingsMenuItem
                            text: qsTr("LNG_00472")
                            visible: true
                            enabled: model.url !== "" && generalSettings.enableChangeViewportSettings
                            leftPadding: 12
                            
                            contentItem: Text {
                                text: changeSettingsMenuItem.text
                                font {
                                    pixelSize: 11
                                    bold: false
                                }
                                color: changeSettingsMenuItem.enabled ? (changeSettingsMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: changeSettingsMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: changeSettingsMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }
                            
                            onHoveredChanged: if (hovered) warnSoundSubMenu.close()
                            onTriggered: {
                            contextMenu.close();
                                viewportSettingsDialog.index = model.index;
                                viewportSettingsDialog.open();
                            }
                        }

                        MenuItem {
                            id: noiseFilterMenuItem
                            text: (root.noiseIsOn(quickToolsSubMenu.ruleIp) ? "\u2713 " : "    ") + qsTr("Noise filter (camera sound)")
                            visible: true
                            enabled: model.url !== "" && String(model.url).indexOf("hikvision://") !== -1 && contextMenu.targetAvailable
                                     && root.noiseReady(quickToolsSubMenu.ruleIp) && !HikvisionBackup.ruleBusy
                            leftPadding: 12

                            contentItem: Text {
                                text: noiseFilterMenuItem.text
                                font { pixelSize: 11; bold: false }
                                color: noiseFilterMenuItem.enabled ? (noiseFilterMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: noiseFilterMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: noiseFilterMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                            ToolTip.text: qsTr("Switch the camera's own \"Environmental Noise Filtering\" (web page: Video/Audio > Audio), which cleans the sound the camera sends. The camera is read first and then set the other way. Only this camera is changed.")

                            onHoveredChanged: if (hovered) warnSoundSubMenu.close()
                            onTriggered: {
                                contextMenu.close();
                                var player = playerPool.activePlayersMap[model.index];
                                if (player)
                                    root.toggleNoiseFilter(player.detectionLogIp(), player.cameraNameInfo);
                            }
                        }

                        MenuItem {
                            id: strobeStartMenuItem
                            text: qsTr("Activate Flashing Light")
                            visible: true
                            enabled: model.url !== "" && String(model.url).indexOf("hikvision://") !== -1 && contextMenu.targetAvailable
                                     && root.strobeHas(quickToolsSubMenu.ruleIp) && !HikvisionBackup.ruleBusy
                            leftPadding: 12

                            contentItem: Text {
                                text: strobeStartMenuItem.text
                                font { pixelSize: 11; bold: false }
                                color: strobeStartMenuItem.enabled ? (strobeStartMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: strobeStartMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: strobeStartMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                            ToolTip.text: qsTr("Make the camera's own flashing light flash now. It runs for the flash time set on the camera. If Flashing Alarm is off, that switch is turned on for that time and then put back. Only this camera is changed.")

                            onHoveredChanged: if (hovered) warnSoundSubMenu.close()
                            onTriggered: {
                                contextMenu.close();
                                var player = playerPool.activePlayersMap[model.index];
                                if (player)
                                    root.runStrobe(player.detectionLogIp(), player.cameraNameInfo);
                            }
                        }

                        MenuItem {
                            id: warnMenuItem
                            text: qsTr("Play Warning Message")
                            visible: true
                            enabled: model.url !== "" && String(model.url).indexOf("hikvision://") !== -1 && contextMenu.targetAvailable
                                     && root.warnHas(quickToolsSubMenu.ruleIp) && !HikvisionBackup.ruleBusy
                            leftPadding: 12

                            contentItem: RowLayout {
                                spacing: 8
                                Text {
                                    Layout.fillWidth: true
                                    text: warnMenuItem.text
                                    font { pixelSize: 11; bold: false }
                                    color: warnMenuItem.enabled ? (warnMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                    horizontalAlignment: Text.AlignLeft
                                    verticalAlignment: Text.AlignVCenter
                                }
                                Text {
                                    text: "\u25B6"
                                    font { pixelSize: 9; bold: false }
                                    color: warnMenuItem.enabled ? (warnMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                    horizontalAlignment: Text.AlignRight
                                    verticalAlignment: Text.AlignVCenter
                                    rightPadding: 8
                                }
                            }
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: warnMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: warnMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                            ToolTip.text: qsTr("Choose one of this camera's warning messages. It plays once and is loud. The warning saved on the camera stays as it is. If Audio Alarm is off, that switch is turned on for a siren or a spoken message and then put back.")

                            onHoveredChanged: {
                                if (hovered && enabled) {
                                    quickToolsSubMenu.keepClipMenu = true;
                                    root.popupBeside(warnSoundSubMenu, warnMenuItem);
                                }
                            }

                            onTriggered: {
                                quickToolsSubMenu.keepClipMenu = true;
                                contextMenu.keepSubMenuOpen = true;
                                root.popupBeside(warnSoundSubMenu, warnMenuItem);
                            }
                        }

                        MenuItem {
                            id: cameraSettingsMenuItem
                            text: qsTr("Camera settings")
                            visible: true
                            enabled: model.url !== "" && String(model.url).indexOf("hikvision://") !== -1 && contextMenu.targetAvailable
                            leftPadding: 12

                            contentItem: Text {
                                text: cameraSettingsMenuItem.text
                                font { pixelSize: 11; bold: false }
                                color: cameraSettingsMenuItem.enabled ? (cameraSettingsMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: cameraSettingsMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: cameraSettingsMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                            ToolTip.text: qsTr("Open this camera's own settings (read only): device and status, time and network, video, picture, detection, alarms, storage. Nothing can be changed there.")

                            onHoveredChanged: if (hovered) warnSoundSubMenu.close()
                            onTriggered: {
                                contextMenu.close();
                                var player = playerPool.activePlayersMap[model.index];
                                if (player)
                                    root.openCameraSettings(player.detectionLogIp(), player.cameraNameInfo);
                            }
                        }

                        MenuItem {
                            id: rebootMenuItem
                            text: qsTr("Reboot Camera")
                            visible: true
                            enabled: model.url !== "" && String(model.url).indexOf("hikvision://") !== -1 && contextMenu.targetAvailable && !HikvisionBackup.ruleBusy
                            leftPadding: 12

                            contentItem: Text {
                                text: rebootMenuItem.text
                                font { pixelSize: 11; bold: false }
                                color: rebootMenuItem.enabled ? (rebootMenuItem.hovered ? "#ff9f43" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: rebootMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: rebootMenuItem.hovered ? "#ff9f43" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                            ToolTip.text: qsTr("Restart this camera. You are asked first. The camera is offline for a minute or two, so its video stops and nothing is recorded meanwhile. Only this camera is restarted, never the recorder.")

                            onHoveredChanged: if (hovered) warnSoundSubMenu.close()
                            onTriggered: {
                                contextMenu.close();
                                var player = playerPool.activePlayersMap[model.index];
                                if (player)
                                    root.askReboot(player.detectionLogIp(), player.cameraNameInfo);
                            }
                        }
                    }

                    Menu {
                        id: warnSoundSubMenu
                        property int tileIndex: model.index
                        property var rows: root.warnClipRows(quickToolsSubMenu.ruleIp)
                        margins: 6
                        topPadding: 5
                        bottomPadding: 5
                        background: Rectangle {
                            implicitWidth: 460
                            color: "#111114"
                            border.color: "#16FFFFFF"
                            border.width: 1
                            radius: 6
                        }
                        MenuItem {
                            id: warnClipPendingItem
                            text: root.warnHas(quickToolsSubMenu.ruleIp) ? qsTr("No warning messages listed") : qsTr("Reading the camera...")
                            visible: warnSoundSubMenu.rows.length === 0
                            enabled: false
                            leftPadding: 12
                            contentItem: Text {
                                text: warnClipPendingItem.text
                                font { pixelSize: 11; bold: false }
                                color: "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 460
                                implicitHeight: 22
                                color: "transparent"
                            }
                        }
                    }

                    Instantiator {
                        model: warnSoundSubMenu.rows
                        delegate: MenuItem {
                            id: warnClipItem
                            property int clipId: modelData ? Number(modelData.id) : 0
                            property string clipName: modelData ? String(modelData.name || "") : ""
                            text: clipName
                            enabled: clipId > 0 && !HikvisionBackup.ruleBusy
                            leftPadding: 12
                            contentItem: Text {
                                text: warnClipItem.clipName
                                font { pixelSize: 11; bold: false }
                                color: warnClipItem.enabled ? (warnClipItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 460
                                implicitHeight: 22
                                color: warnClipItem.hovered && warnClipItem.enabled ? "#3F3F46" : "transparent"
                                border.color: warnClipItem.hovered && warnClipItem.enabled ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }
                            onTriggered: {
                                var clip = warnClipItem.clipId;
                                var tile = warnSoundSubMenu.tileIndex;
                                warnSoundSubMenu.close();
                                quickToolsSubMenu.keepClipMenu = false;
                                quickToolsSubMenu.close();
                                contextMenu.keepSubMenuOpen = false;
                                contextMenu.close();
                                var player = playerPool.activePlayersMap[tile];
                                if (player)
                                    root.runWarningClip(player.detectionLogIp(), player.cameraNameInfo, clip);
                            }
                        }
                        onObjectAdded: warnSoundSubMenu.insertItem(index, object)
                        onObjectRemoved: warnSoundSubMenu.removeItem(object)
                    }

                    Menu {
                        id: vcaSubMenu
                        // Read when the menu opens: the tile's player is kept in a plain map, which bindings do not follow.
                        // The ticks are local. This menu does not ask the camera anything.
                        property bool targetsOn: false
                        property bool rulesOn: false
                        property bool yoloOn: false
                        property string yoloScoreText: "0.20"
                        onAboutToShow: {
                            if (typeof YoloLive !== "undefined")
                                YoloLive.refreshInstalled();
                            var p = playerPool.activePlayersMap[model.index];
                            targetsOn = !!p && p.vcaTargetsHere;
                            rulesOn = !!p && p.vcaRulesHere;
                            yoloOn = !!p && p.yoloLiveHere;
                            var score = (p && p.yoloFloorHere) ? p.yoloFloorHere() : 0.20;
                            yoloScoreText = Number(score).toFixed(2);
                        }
                        onAboutToHide: yoloScoreMenu.close()
                        margins: 6 // keeps the menu inside the window, even for a small cell near an edge

                        topPadding: 5
                        bottomPadding: 5

                        // No open or close animation: the menu is shown at once. The rows stay put and turn gray
                        // when they do not apply, so opening does not have to rebuild the list.

                        background: Rectangle {
                            implicitWidth: 240
                            color: "#111114"
                            border.color: "#16FFFFFF"
                            border.width: 1
                            radius: 6
                        }

                        MenuItem {
                            id: ruleLinesMenuItem
                            text: (vcaSubMenu.rulesOn ? "\u2713 " : "    ") + qsTr("Show VCA Line Rules")
                            visible: true
                            enabled: model.url !== "" && String(model.url).indexOf("hikvision://") !== -1 && contextMenu.targetAvailable
                            leftPadding: 12

                            contentItem: Text {
                                text: ruleLinesMenuItem.text
                                font { pixelSize: 11; bold: false }
                                color: ruleLinesMenuItem.enabled ? (ruleLinesMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: ruleLinesMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: ruleLinesMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                            ToolTip.text: qsTr("Draw this camera's rule lines and zones on the picture, as iVMS-4200 does, in blue (red while that rule is in alarm). KVision reads them from the camera's smart data over its own light connection, so they show on the main stream and the sub-stream, including a panoramic camera that cannot draw them into the video. The camera is not changed. The tick is remembered for this camera.")

                            onHoveredChanged: if (hovered) yoloScoreMenu.close()
                            onTriggered: {
                                vcaSubMenu.close();
                                contextMenu.close();
                                var player = playerPool.activePlayersMap[model.index];
                                if (player) {
                                    player.toggleVcaRulesHere();
                                    rootWindow.showNotice(qsTr("VCA line rules") + "\n" + (player.cameraNameInfo || player.recorderIp) + "\n"
                                                          + (player.vcaRulesHere ? qsTr("on") : qsTr("off")),
                                                          "#00f5d4", 2500);
                                }
                            }
                        }

                        MenuItem {
                            id: vcaTargetsMenuItem
                            text: (vcaSubMenu.targetsOn ? "\u2713 " : "    ") + qsTr("Target Boxes")
                            visible: true
                            enabled: model.url !== "" && String(model.url).indexOf("hikvision://") !== -1 && contextMenu.targetAvailable
                            leftPadding: 12

                            contentItem: Text {
                                text: vcaTargetsMenuItem.text
                                font { pixelSize: 11; bold: false }
                                color: vcaTargetsMenuItem.enabled ? (vcaTargetsMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: vcaTargetsMenuItem.hovered ? "#3F3F46" : "transparent"
                                border.color: vcaTargetsMenuItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                            ToolTip.text: qsTr("Draw a box on every person or vehicle the camera tracks, as iVMS-4200 does: green, red while it sets off a rule. A small green dot stays tight in the top-left corner while this is on. The blue YOLO dot is the same size in the top-right corner. KVision reads the camera's smart data over its own light connection (works on the main stream and the sub-stream); the camera is not changed.")

                            onHoveredChanged: if (hovered) yoloScoreMenu.close()
                            onTriggered: {
                                vcaSubMenu.close();
                                contextMenu.close();
                                var player = playerPool.activePlayersMap[model.index];
                                if (player) {
                                    player.toggleVcaTargetsHere();
                                    rootWindow.showNotice(qsTr("Target boxes") + "\n" + (player.cameraNameInfo || player.recorderIp) + "\n"
                                                          + (player.vcaTargetsHere ? qsTr("on") : qsTr("off")),
                                                          "#00f5d4", 2500);
                                }
                            }
                        }

                        MenuItem {
                            id: yoloLiveMenuItem
                            readonly property bool yoloReady: typeof YoloLive !== "undefined" && YoloLive.installed
                            text: (vcaSubMenu.yoloOn ? "\u2713 " : "    ") + qsTr("YOLO26n Boxes")
                            visible: true
                            enabled: yoloReady && model.url !== "" && String(model.url).indexOf("hikvision://") !== -1 && contextMenu.targetAvailable
                            leftPadding: 12

                            contentItem: Text {
                                text: yoloLiveMenuItem.text
                                font { pixelSize: 11; bold: false }
                                color: yoloLiveMenuItem.enabled ? (yoloLiveMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 220
                                implicitHeight: 22
                                color: yoloLiveMenuItem.hovered && yoloLiveMenuItem.enabled ? "#3F3F46" : "transparent"
                                border.color: "transparent"
                                border.width: 0
                                radius: 4
                            }

                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                            ToolTip.text: yoloLiveMenuItem.yoloReady
                                          ? qsTr("Draw a light blue box, with the name just outside it, around what YOLO26n sees. A small blue dot stays tight in the top-right corner of a tile that has this on. The green target-box dot is the same size in the opposite corner. Four cameras can be on. Turning a fifth on turns the oldest off. Score, in this menu, sets this camera's score. It starts at 0.20. KVision takes a still from that camera a few times a second. A camera on a recorder is asked through the recorder. An AMD or NVIDIA graphics card reads the still. The camera is not changed. The tick is remembered for this camera.")
                                          : qsTr("YOLO26n live boxes are not installed. Install them from Settings, Detection, Picture tools.")

                            onHoveredChanged: if (hovered) yoloScoreMenu.close()
                            onTriggered: {
                                vcaSubMenu.close();
                                contextMenu.close();
                                var player = playerPool.activePlayersMap[model.index];
                                if (player) {
                                    player.toggleYoloLiveHere();
                                    var note = player.yoloLiveHere ? qsTr("on") : qsTr("off");
                                    if (player.yoloDropped !== "")
                                        note = qsTr("on. Another camera was turned off.");
                                    var extra = (player.yoloLiveHere && YoloLive.problem !== "") ? ("\n" + YoloLive.problem) : "";
                                    rootWindow.showNotice(qsTr("YOLO26n boxes") + "\n" + (player.cameraNameInfo || player.recorderIp) + "\n"
                                                          + note + extra,
                                                          "#00f5d4", extra !== "" ? 4000 : 2500);
                                }
                            }
                        }

                        MenuItem {
                            id: yoloScoreMenuItem
                            text: qsTr("Score")
                            visible: true
                            enabled: yoloLiveMenuItem.yoloReady && model.url !== "" && String(model.url).indexOf("hikvision://") !== -1 && contextMenu.targetAvailable
                            // Sits under YOLO26n Boxes, in from that row's label.
                            leftPadding: 40

                            contentItem: RowLayout {
                                spacing: 8
                                Text {
                                    Layout.fillWidth: true
                                    text: yoloScoreMenuItem.text + "  " + vcaSubMenu.yoloScoreText
                                    font { pixelSize: 11; bold: false }
                                    color: yoloScoreMenuItem.enabled ? (yoloScoreMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                    horizontalAlignment: Text.AlignLeft
                                    verticalAlignment: Text.AlignVCenter
                                }
                                Text {
                                    text: "\u25B6"
                                    font { pixelSize: 9; bold: false }
                                    color: yoloScoreMenuItem.enabled ? (yoloScoreMenuItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                    horizontalAlignment: Text.AlignRight
                                    verticalAlignment: Text.AlignVCenter
                                    rightPadding: 8
                                }
                            }
                            background: Rectangle {
                                implicitWidth: 220
                                implicitHeight: 22
                                color: yoloScoreMenuItem.hovered && yoloScoreMenuItem.enabled ? "#3F3F46" : "transparent"
                                border.color: "transparent"
                                border.width: 0
                                radius: 4
                            }

                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                            ToolTip.text: qsTr("The score for this camera. A higher score leaves off more weak guesses. 0.20 is the lowest. Another camera keeps its own score.")

                            onHoveredChanged: {
                                if (hovered && enabled) {
                                    contextMenu.keepSubMenuOpen = true;
                                    root.popupBeside(yoloScoreMenu, yoloScoreMenuItem);
                                }
                            }
                            onTriggered: {
                                contextMenu.keepSubMenuOpen = true;
                                root.popupBeside(yoloScoreMenu, yoloScoreMenuItem);
                            }
                        }
                    }

                    Menu {
                        id: yoloScoreMenu
                        property int tileIndex: model.index
                        property real yoloScore: 0.20
                        onAboutToShow: {
                            tileIndex = model.index;
                            var p = playerPool.activePlayersMap[model.index];
                            yoloScore = (p && p.yoloFloorHere) ? p.yoloFloorHere() : 0.20;
                        }
                        margins: 6
                        topPadding: 5
                        bottomPadding: 5

                        background: Rectangle {
                            implicitWidth: 120
                            color: "#111114"
                            border.color: "#16FFFFFF"
                            border.width: 1
                            radius: 6
                        }

                        Instantiator {
                            model: [0.20, 0.25, 0.30, 0.35, 0.40, 0.45, 0.50, 0.55, 0.60, 0.65, 0.70, 0.75, 0.80, 0.85, 0.90]
                            delegate: MenuItem {
                                id: yoloScoreChoice
                                property real scoreValue: modelData
                                text: (Math.abs(scoreValue - yoloScoreMenu.yoloScore) < 0.001 ? "\u2713 " : "    ") + scoreValue.toFixed(2)
                                leftPadding: 12
                                contentItem: Text {
                                    text: yoloScoreChoice.text
                                    font { pixelSize: 11; bold: false }
                                    color: yoloScoreChoice.hovered ? "#38BDF8" : "#F4F4F5"
                                    horizontalAlignment: Text.AlignLeft
                                    verticalAlignment: Text.AlignVCenter
                                }
                                background: Rectangle {
                                    implicitWidth: 110
                                    implicitHeight: 22
                                    color: yoloScoreChoice.hovered ? "#3F3F46" : "transparent"
                                    radius: 4
                                }
                                onTriggered: {
                                    var picked = yoloScoreChoice.scoreValue;
                                    var tile = yoloScoreMenu.tileIndex;
                                    yoloScoreMenu.close();
                                    vcaSubMenu.close();
                                    contextMenu.keepSubMenuOpen = false;
                                    contextMenu.close();
                                    var player = playerPool.activePlayersMap[tile];
                                    if (player) {
                                        player.setYoloFloorHere(picked);
                                        rootWindow.showNotice(qsTr("YOLO26n score") + "\n" + (player.cameraNameInfo || player.recorderIp) + "\n"
                                                              + picked.toFixed(2),
                                                              "#00f5d4", 2500);
                                    }
                                }
                            }
                            onObjectAdded: yoloScoreMenu.insertItem(index, object)
                            onObjectRemoved: yoloScoreMenu.removeItem(object)
                        }
                    }

                    Menu {
                        id: watchTvSubMenu
                        margins: 6
                        topPadding: 5
                        bottomPadding: 5

                        background: Rectangle {
                            implicitWidth: 180
                            color: "#111114"
                            border.color: "#16FFFFFF"
                            border.width: 1
                            radius: 6
                        }

                        MenuItem {
                            id: watchXumoItem
                            text: qsTr("Xumo")
                            leftPadding: 12
                            contentItem: Text {
                                text: watchXumoItem.text
                                font { pixelSize: 11; bold: false }
                                color: watchXumoItem.hovered ? "#38BDF8" : "#F4F4F5"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 160
                                implicitHeight: 22
                                color: watchXumoItem.hovered ? "#3F3F46" : "transparent"
                                border.color: watchXumoItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }
                            onTriggered: {
                                contextMenu.keepSubMenuOpen = false;
                                watchTvSubMenu.close();
                                contextMenu.close();
                                root.openTv(model.index);
                            }
                        }

                        MenuItem {
                            id: watchYouTubeItem
                            text: YouTubeResolve.installed ? qsTr("YouTube") : qsTr("YouTube needs yt-dlp")
                            enabled: YouTubeResolve.installed
                            leftPadding: 12
                            contentItem: Text {
                                text: watchYouTubeItem.text
                                font { pixelSize: 11; bold: false }
                                color: watchYouTubeItem.enabled ? (watchYouTubeItem.hovered ? "#38BDF8" : "#F4F4F5") : "#71717A"
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 180
                                implicitHeight: 22
                                color: watchYouTubeItem.hovered && watchYouTubeItem.enabled ? "#3F3F46" : "transparent"
                                border.color: watchYouTubeItem.hovered && watchYouTubeItem.enabled ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }
                            onTriggered: {
                                if (!YouTubeResolve.installed)
                                    return;
                                contextMenu.keepSubMenuOpen = false;
                                watchTvSubMenu.close();
                                contextMenu.close();
                                root.openYouTube(model.index);
                            }
                        }
                    }

                    Menu {
                        id: streamSubMenu
                        margins: 6 // keeps the menu inside the window, even for a small cell near an edge
                        
                        topPadding: 5
                        bottomPadding: 5
                        
                        // No open or close animation: the menu is shown at once. The rows stay put and turn gray
                        // when they do not apply, so opening does not have to rebuild the list.
                        
                        background: Rectangle {
                            implicitWidth: 160
                            color: "#111114"
                            border.color: "#16FFFFFF"
                            border.width: 1
                            radius: 6
                        }
                        
                        MenuItem {
                            id: streamAutoItem
                            text: qsTr("LNG_00468")
                            leftPadding: 12
                            
                            contentItem: RowLayout {
                                spacing: 8
                                Text {
                                    Layout.fillWidth: true
                                    text: streamAutoItem.text
                                    font {
                                        pixelSize: 11
                                        bold: false
                                    }
                                    color: streamAutoItem.hovered ? "#38BDF8" : (viewport.streamMode === 0 ? "#38BDF8" : "#F4F4F5")
                                    horizontalAlignment: Text.AlignLeft
                                    verticalAlignment: Text.AlignVCenter
                                }
                                Text {
                                    text: "✓"
                                    visible: viewport.streamMode === 0
                                    font {
                                        pixelSize: 11
                                        bold: false
                                    }
                                    color: "#38BDF8"
                                    horizontalAlignment: Text.AlignRight
                                    verticalAlignment: Text.AlignVCenter
                                    rightPadding: 8
                                }
                            }
                            
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: streamAutoItem.hovered ? "#3F3F46" : "transparent"
                                border.color: streamAutoItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }
                            
                            onTriggered: root.finishStreamPick(contextMenu, streamSubMenu, model.index, 0)
                        }
                        
                        MenuItem {
                            id: streamMainItem
                            text: qsTr("LNG_00467")
                            leftPadding: 12
                            
                            contentItem: RowLayout {
                                spacing: 8
                                Text {
                                    Layout.fillWidth: true
                                    text: streamMainItem.text
                                    font {
                                        pixelSize: 11
                                        bold: false
                                    }
                                    color: streamMainItem.hovered ? "#38BDF8" : (viewport.streamMode === 1 ? "#38BDF8" : "#F4F4F5")
                                    horizontalAlignment: Text.AlignLeft
                                    verticalAlignment: Text.AlignVCenter
                                }
                                Text {
                                    text: "✓"
                                    visible: viewport.streamMode === 1
                                    font {
                                        pixelSize: 11
                                        bold: false
                                    }
                                    color: "#38BDF8"
                                    horizontalAlignment: Text.AlignRight
                                    verticalAlignment: Text.AlignVCenter
                                    rightPadding: 8
                                }
                            }
                            
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: streamMainItem.hovered ? "#3F3F46" : "transparent"
                                border.color: streamMainItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }
                            
                            onTriggered: root.finishStreamPick(contextMenu, streamSubMenu, model.index, 1)
                        }
                        
                        MenuItem {
                            id: streamSubItem
                            text: qsTr("LNG_00466")
                            leftPadding: 12
                            
                            contentItem: RowLayout {
                                spacing: 8
                                Text {
                                    Layout.fillWidth: true
                                    text: streamSubItem.text
                                    font {
                                        pixelSize: 11
                                        bold: false
                                    }
                                    color: streamSubItem.hovered ? "#38BDF8" : (viewport.streamMode === 2 ? "#38BDF8" : "#F4F4F5")
                                    horizontalAlignment: Text.AlignLeft
                                    verticalAlignment: Text.AlignVCenter
                                }
                                Text {
                                    text: "✓"
                                    visible: viewport.streamMode === 2
                                    font {
                                        pixelSize: 11
                                        bold: false
                                    }
                                    color: "#38BDF8"
                                    horizontalAlignment: Text.AlignRight
                                    verticalAlignment: Text.AlignVCenter
                                    rightPadding: 8
                                }
                            }
                            
                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: streamSubItem.hovered ? "#3F3F46" : "transparent"
                                border.color: streamSubItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }
                            
                            onTriggered: root.finishStreamPick(contextMenu, streamSubMenu, model.index, 2)
                        }

                        MenuItem {
                            id: streamThirdItem
                            text: qsTr("Third")
                            visible: true
                            enabled: String(viewport.url).indexOf("hikvision://") === 0
                            leftPadding: 12

                            contentItem: RowLayout {
                                spacing: 8
                                Text {
                                    Layout.fillWidth: true
                                    text: streamThirdItem.text
                                    font {
                                        pixelSize: 11
                                        bold: false
                                    }
                                    color: streamThirdItem.enabled ? (streamThirdItem.hovered ? "#38BDF8" : (viewport.streamMode === 3 ? "#38BDF8" : "#F4F4F5")) : "#71717A"
                                    horizontalAlignment: Text.AlignLeft
                                    verticalAlignment: Text.AlignVCenter
                                }
                                Text {
                                    text: "✓"
                                    visible: viewport.streamMode === 3
                                    font {
                                        pixelSize: 11
                                        bold: false
                                    }
                                    color: "#38BDF8"
                                    horizontalAlignment: Text.AlignRight
                                    verticalAlignment: Text.AlignVCenter
                                    rightPadding: 8
                                }
                            }

                            background: Rectangle {
                                implicitWidth: 150
                                implicitHeight: 22
                                color: streamThirdItem.hovered ? "#3F3F46" : "transparent"
                                border.color: streamThirdItem.hovered ? "transparent" : "transparent"
                                border.width: 0
                                radius: 4
                            }

                            onTriggered: root.finishStreamPick(contextMenu, streamSubMenu, model.index, 3)
                        }
                    }

                    // DropArea ON TOP of everything — accepts both camera and viewport drops
                    DropArea {
                        id: dropArea
                        anchors.fill: parent

                        // Highlight on drag hover
                        Rectangle {
                            anchors.fill: parent
                            color: dropArea.containsDrag ? "#3000f5d4" : "transparent"
                            border.color: dropArea.containsDrag ? "#00f5d4" : "transparent"
                            border.width: 2
                            z: 100

                            Behavior on color { ColorAnimation { duration: 150 } }
                        }

                        onEntered: {
                            if (drag.hasFormat("application/x-cctv-viewport-index") || drag.hasFormat("application/x-cctv-camera-url") || drag.hasText) {
                                drag.accept();
                            } else {
                                drag.accepted = false;
                            }
                        }

                        onPositionChanged: {
                            if (drag.hasFormat("application/x-cctv-viewport-index") || drag.hasFormat("application/x-cctv-camera-url") || drag.hasText) {
                                drag.accept();
                            } else {
                                drag.accepted = false;
                            }
                        }

                        onDropped: {
                            // Camera drop from NvrCamerasWindow
                            if (drop.hasText) {
                                var url = "";
                                // Try custom MIME type first
                                if (drop.hasFormat("application/x-cctv-camera-url")) {
                                    url = drop.getDataAsString("application/x-cctv-camera-url");
                                } else {
                                    url = drop.text;
                                }

                                if (url && url.indexOf("hikvision://") === 0) {
                                    root.model.get(model.index).url = url;
                                    root.model.get(model.index).secondaryUrl = url;
                                    root.model.get(model.index).streamMode = rootWindow.streamModeForUrl(url);
                                    rootWindow.noteCameraPlaced(root.model, url);
                                    drop.accept(Qt.CopyAction);
                                    Utils.log_info("Dropped camera on viewport " + (model.index + 1));
                                    return;
                                }
                            }

                            // Viewport swap. A pointer drag already checks this. A dropped tile must too.
                            if (drop.hasFormat("application/x-cctv-viewport-index")) {
                                if (!generalSettings.allowSwappingViewports)
                                    return;
                                var sourceIndex = parseInt(drop.getDataAsString("application/x-cctv-viewport-index"));
                                if (d.swapViewportItems(sourceIndex, model.index))
                                    drop.accept(Qt.MoveAction);
                                return;
                            }
                        }
                    }

                    Loader {
                        id: tvGuideLoader
                        anchors.fill: parent
                        z: 50
                        active: root.tvIndex === model.index
                        source: root.tvKind === "youtube" ? "YoutubeGuide.qml" : "TvGuide.qml"
                        onLoaded: {
                            if (!item)
                                return;
                            item.wall = root;
                            item.begin();
                        }
                    }

                    function indexAt(x, y) {
                        for (var i = 0; i < repeater.count; ++i) {
                            var itemTo = repeater.itemAt(i);
                            if (!itemTo || !itemTo.active)
                                continue;

                            if (i === model.index) {
                                if (contains(Qt.point(x, y))) {
                                    return i;
                                }
                            } else {
                                var mappedPoint = mapToItem(itemTo, x, y);

                                if (itemTo.contains(mappedPoint)) {
                                    return i;
                                }
                            }
                        }

                        return -1;
                    }
                }
            }
                }
            }
        }
    }

    // Right-click > stream: save it on this tile. Auto is the default, so it clears Exclude.
    // Main, Sub, and Third are exceptions, so this layout is left out of the camera-wide choice.
    // Stream choices live in a separate menu, so choosing one does not close the right-click menu.
    // Clear the flag first: a click on "Stream Select" sets it, and the parent would then leave the submenu up.
    function finishStreamPick(menu, sub, index, mode) {
        menu.keepSubMenuOpen = false;
        sub.close();
        menu.close();
        root.pickTileStream(index, mode);
    }

    function pickTileStream(index, mode) {
        var item = root.model.get(index);
        if (!item)
            return;
        item.streamMode = mode;
        var key = rootWindow.tileKeyFromUrl(item.url);
        if (key === "")
            return;
        // One tile set back to Auto must not clear the flag while another tile of this camera is still Main, Sub, or Third.
        if (mode === 0) {
            if (!rootWindow.layoutHasNonAuto(root.model, key))
                rootWindow.releaseCameraOnLayout(root.model, key);
        } else
            rootWindow.excludeCameraOnLayout(root.model, key);
    }

    Keys.onPressed: {
        d.keyModifiers = event.modifiers;

        switch (event.key) {
        case Qt.Key_Delete:
            for (var i = 0; i < root.size.width * root.size.height; ++i) {
                var selectedCell = root.get(i);
                if (selectedCell && selectedCell.selected) {
                    model.get(i).url = "";
                    model.get(i).secondaryUrl = "";
                    model.get(i).label = "";
                    model.get(i).volume = 0;
                    model.get(i).avFormatOptions = layoutsCollectionSettings.toJSValue("defaultAVFormatOptions");
                    model.get(i).streamMode = 0;
                }
            }
            break;
        }
    }
    Keys.onReleased: d.keyModifiers = event.modifiers

    function get(index) {
        if (index >= 0 && index < repeater.count) {
            var shell = repeater.itemAt(index);
            // Covered cells stay unloaded, so there is no viewport to focus.
            // A maximized picture is parented to the layout, not to its cell, so follow the reference.
            if (shell === null || !shell.item)
                return undefined;
            if (shell.item.viewportItem)
                return shell.item.viewportItem;
            if (!shell.item.children || shell.item.children.length < 1)
                return undefined;

            return shell.item.children[0];
        }

        return undefined;
    }

    function indexAt(x, y) {
        // The maximized camera is drawn over the grid. Points on that picture belong to it,
        // not to the cells sitting underneath.
        if (d.fullScreenIndex >= 0 && x >= 0 && y >= 0 && x < width && y < height)
            return d.fullScreenIndex;
        for (var i = 0; i < repeater.count; ++i) {
            var itemTo = repeater.itemAt(i);
            if (!itemTo || !itemTo.active)
                continue;
            var mappedPoint = mapToItem(itemTo, x, y);

            if (itemTo.contains(mappedPoint)) {
                return i;
            }
        }

        return -1;
    }

    // M mutes the focused tile. The next press puts back the level it had, rather than full volume.
    function toggleTileMute(index) {
        var item = root.model ? root.model.get(index) : null;
        var cell = root.get(index);
        if (!item || !cell || !cell.hasAudio)
            return;
        if (item.volume > 0) {
            cell.audibleVolume = item.volume;
            item.volume = 0;
        } else {
            var back = cell.audibleVolume;
            item.volume = back > 0 ? back : 1;
        }
    }

    // Watch TV keeps the wheel. A selected TV tile, the filled live guide, and the
    // cell under the pointer all count, so the wheel does not change layouts or zoom.
    function tvTakesWheel(x, y) {
        if (tvIndex < 0)
            return false;
        if (d.fullScreenIndex === tvIndex || d.focusIndex === tvIndex || d.selectionContains(tvIndex))
            return true;
        if (x === undefined || y === undefined)
            return false;
        return indexAt(x, y) === tvIndex;
    }

    // Ctrl+wheel digital zoom. x and y are in this layout's coordinates, which include the
    // letterbox around the grid. A camera that fills the layout is the target. Otherwise it is
    // the cell under the pointer, and that cell is opened first.
    function digitalZoomAt(x, y, angleDeltaY) {
        if (!angleDeltaY)
            return false;
        var idx = d.fullScreenIndex;
        if (idx < 0)
            idx = indexAt(x, y);
        var cell = (idx >= 0) ? root.get(idx) : null;
        if (!cell)
            return false;
        if (!cell.fullScreen && (root.size.width > 1 || root.size.height > 1)) {
            cell.fullScreen = true;
            cell.forceActiveFocus();
            d.selectionReset();
        }
        var local = cell.mapFromItem(root, x, y);
        cell.zoomByWheelAt(local.x, local.y, angleDeltaY);
        return true;
    }

    // If the camera under the pointer has the magnifying glass selected, or is already
    // box-zoomed, the wheel zooms that picture. A maximized camera with the tool off
    // still uses the wheel to move to the next camera.
    function boxZoomWheelAt(x, y, angleDeltaY, modifiers) {
        if (modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
            return false;
        var idx = d.fullScreenIndex >= 0 ? d.fullScreenIndex : indexAt(x, y);
        if (idx < 0)
            return false;
        var p = playerPool.activePlayersMap[idx];
        if (!p || (!p.isZoomed && !p.isZoomSelectionMode))
            return false;
        var pp = p.mapFromItem(root, x, y);
        p.zoomByWheel(angleDeltaY, pp.x, pp.y);
        return true;
    }

    function mergeCells(testMode) {
        if (!d.selectionActive)
            return false;
        var left = d.selectionLeft();
        var top = d.selectionTop();
        var w = d.selectionWidth();
        var h = d.selectionHeight();
        if (w <= 0 || h <= 0 || (w >= root.size.width && h >= root.size.height))
            return false;
        var topLeftIndex = d.indexFromAddress(left, top);
        if (topLeftIndex < 0 || topLeftIndex >= model.count)
            return false;
        var topLeftElement = model.get(topLeftIndex);
        if (!topLeftElement || topLeftElement.visible !== ViewportsLayoutItem.Visible)
            return false;

        // The block is one tile already: a plain cell does nothing, a joined tile splits.
        var oneTile = topLeftElement.columnSpan === w && topLeftElement.rowSpan === h;
        if (oneTile && w === 1 && h === 1)
            return false;
        if (testMode)
            return true;

        // Span writes and the rebuild that follows are one update. The wall refreshes when it ends.
        model.beginUpdate();
        if (oneTile) {
            topLeftElement.columnSpan = 1;
            topLeftElement.rowSpan = 1;
        } else {
            // Drop joins inside the block first. A leftover join makes normalize reject the new one.
            for (var r = top; r < top + h; ++r) {
                for (var c = left; c < left + w; ++c) {
                    var idx = d.indexFromAddress(c, r);
                    var it = model.get(idx);
                    if (!it || it.visible !== ViewportsLayoutItem.Visible)
                        continue;
                    it.columnSpan = 1;
                    it.rowSpan = 1;
                }
            }
            topLeftElement = model.get(topLeftIndex);
            if (topLeftElement) {
                topLeftElement.columnSpan = w;
                topLeftElement.rowSpan = h;
            }
        }
        model.normalize();
        model.endUpdate();
        d.refreshSelection();
        return true;
    }

    AddCameraDialog {
        id: addCameraDialog
    }

    // The setup check window lists what the check found for each camera.
    Component {
        id: cameraSettingsComponent
        CameraSettingsWindow {}
    }

    Component {
        id: setupCheckComponent
        SetupCheckWindow {}
    }

    // The detection log window is created each time it is opened, so there can be one per camera.
    Component {
        id: detectionLogComponent
        DetectionLogWindow {}
    }

    // Keyboard navigation (or any other focus change) also moves the Add camera target
    Connections {
        target: d
        function onFocusIndexChanged() {
            if (addCameraDialog.visible && addCameraDialog.layoutModel === root.model && d.focusIndex >= 0) {
                addCameraDialog.targetIndex = d.focusIndex;
            }
        }
    }

    ConfirmDialog {
        id: rebootConfirm
        title: qsTr("Reboot camera")
        iconSource: "qrc:/images/icon-warning.svg"
        confirmButtonText: qsTr("Reboot")
        property string camIp: ""
        property string camName: ""
        message: qsTr("Restart %1 (%2)?").arg(camName).arg(camIp) + "\n\n"
                 + qsTr("The camera goes offline for a minute or two: its video stops and nothing is recorded from it meanwhile. Only this camera is restarted.")
        onAccepted: root.runReboot(camIp, camName)
    }

    ConfirmDialog {
        id: removeCameraConfirmDialog
        title: qsTr("LNG_00465")
        iconSource: "qrc:/images/icon-trash.svg"
        message: qsTr("LNG_00464")
        property int index: -1
        
        onAccepted: {
            if (index >= 0 && index < root.model.count) {
                var item = root.model.get(index);
                if (item) {
                    item.url = "";
                    item.secondaryUrl = "";
                    item.volume = 0.0;
                    item.avFormatOptions = {};
                    item.streamMode = 0;
                }
            }
        }
    }

    ViewportSettingsDialog {
        id: viewportSettingsDialog
    }
}
