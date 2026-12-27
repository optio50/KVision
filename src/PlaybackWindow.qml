import QtQuick 2.11
import QtQuick.Window 2.11
import QtQuick.Controls 2.4
import QtQuick.Layouts 1.11
import CCTV_Viewer.Hikvision 1.0
import QtGraphicalEffects 1.0
import CCTV_Viewer.Core 1.0
import CCTV_Viewer.Utils 1.0
import CCTV_Viewer.Themes 1.0
import Qt.labs.settings 1.0
import Qt.labs.platform 1.1 as Platform


Window {
    id: playbackWindow
    width: 950
    height: 650
    title: qsTr("LNG_00186") + cameraName

    property var recorderInfo
    property int channelId: 1
    property string cameraName: ""

    property date currentDate: new Date()
    property real playheadTimeMs: 0
    // Set when the user jumps. The lead tile keeps showing the old frame until
    // the seek finishes, and that clock must not drag the playhead back.
    property real playheadHoldMs: 0
    readonly property real currentPlayheadMs: playheadTimeMs - currentDate.getTime()
    // Set by the button that opened this window. 0 keeps the saved timeline length.
    property real initialTimelineHours: 0
    // Seconds before now for the playhead when a camera button opened this window.
    // 0 keeps the saved start offset.
    property int initialPlayheadLeadSeconds: 0
    property real zoomHours: initialTimelineHours > 0 ? initialTimelineHours : ((typeof rootWindow !== "undefined" && rootWindow.generalSettings) ? rootWindow.generalSettings.playbackTimelineHours : 2)
    property real panOffsetMs: 0
    property bool isPlaying: false
    property bool autoFollowEnabled: true
    property int playbackSpeed: 1
    property var tileSyncAt: ({})
    property bool playbackStoppedForDownload: false
    property bool rangeMarkMode: false
    property var rangeStartMs: null
    property var rangeEndMs: null
    readonly property bool hasDownloadRange: rangeStartMs !== null && rangeEndMs !== null && rangeStartMs !== rangeEndMs

    property bool sidebarVisible: true
    property bool topBarAutoCollapse: (typeof rootWindow !== "undefined" && rootWindow) ? !rootWindow.viewSettings.showTopBarByDefault : false
    property bool hideTimelineOption: false
    readonly property bool isBottomPanelFloating: (fullScreenPlayerIndex !== -1) || (playbackWindow.visibility === Window.FullScreen)

    // Stays up for 2 seconds after the pointer leaves the bar, then slides away.
    Timer {
        id: keepVisibleTimer
        interval: 2000
        repeat: false
    }
    Timer {
        id: bottomKeepVisibleTimer
        interval: 350
        repeat: false
    }
    // Re-apply the fit after the button row has a real width and the window manager has placed the frame.
    Timer {
        id: fitSettleTimer
        interval: 200
        repeat: false
        onTriggered: playbackWindow.settleFit()
    }
    readonly property bool isBottomPanelShowed: !playbackWindow.hideTimelineOption || bottomHoverArea.containsMouse || bottomPanelMouseArea.containsMouse || bottomKeepVisibleTimer.running
    // One camera's recording bar, and the colored mark drawn on it. A little taller than the old 8 by 6.
    readonly property int timelineBarPitch: 12
    readonly property int timelineBarHeight: 10
    property int fullScreenPlayerIndex: -1

    onGridLayoutColumnsChanged: fullScreenPlayerIndex = -1
    onGridLayoutRowsChanged: fullScreenPlayerIndex = -1

    function toggleWindowFullScreen() {
        if (playbackWindow.visibility === Window.FullScreen) {
            playbackWindow.visibility = Window.Windowed;
        } else {
            playbackWindow.visibility = Window.FullScreen;
        }
    }

    function leaveWindowFullScreen() {
        if (playbackWindow.visibility === Window.FullScreen)
            playbackWindow.visibility = Window.Windowed;
        fullScreenPlayerIndex = -1;
    }

    function getSnapshotPath() {
        if (typeof rootWindow !== "undefined" && rootWindow.generalSettings) {
            return rootWindow.generalSettings.snapshotPath;
        }
        return "";
    }

    function getVideoPath() {
        if (typeof rootWindow !== "undefined" && rootWindow.generalSettings) {
            return rootWindow.generalSettings.videoPath;
        }
        return "";
    }

    function showSnapshotSaved(path) {
        rootSnapshotSavedDialog.filePath = path;
        rootSnapshotSavedDialog.open();
    }


    Shortcut {
        sequences: ["F11", StandardKey.FullScreen]
        onActivated: toggleWindowFullScreen()
        onActivatedAmbiguously: toggleWindowFullScreen()
    }

    Shortcut {
        sequence: "Escape"
        enabled: playbackWindow.visibility === Window.FullScreen || fullScreenPlayerIndex !== -1
        onActivated: leaveWindowFullScreen()
    }

    Shortcut {
        sequences: ["F9", "Ctrl+B"]
        onActivated: sidebarVisible = !sidebarVisible
    }

    property var daysWithRecords: {
        if (typeof rootWindow === 'undefined' || !rootWindow || !recorderInfo) return [];
        var key = recorderInfo.ip + "_" + channelId + "_" + currentDate.getFullYear() + "-" + currentDate.getMonth();
        return rootWindow.monthAvailabilitiesCache[key] || [];
    }
    property int fetchedYear: -1
    property int fetchedMonth: -1

    color: "#0a0f14"

    // A date as "13 Nov 2026": English month names, no leading zero on the day.
    readonly property var monthAbbr: ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"]
    function formatDay(d) {
        return d.getDate() + " " + monthAbbr[d.getMonth()] + " " + d.getFullYear()
    }
    property var monthNames: [qsTr("LNG_00185"), qsTr("LNG_00184"), qsTr("LNG_00183"), qsTr("LNG_00182"), qsTr("LNG_00181"), qsTr("LNG_00180"), qsTr("LNG_00179"), qsTr("LNG_00178"), qsTr("LNG_00177"), qsTr("LNG_00176"), qsTr("LNG_00175"), qsTr("LNG_00174")]

    property bool isSearchingRecordings: false
    // Standalone cameras that answered with no SD card and no remote storage. Keyed by address.
    property var camerasWithoutStorage: ({})
    property var monthAvailabilityFetching: ({})
    property bool isSearchingMonth: Object.keys(monthAvailabilityFetching).length > 0

    onIsSearchingRecordingsChanged: {
        timeline.requestPaint()
    }

    // Multi-camera grid and sidebar properties
    property var activePlayersList: []
    onActivePlayersListChanged: {
        timeline.requestPaint();
        prefetchActiveCameras();
    }
    property int selectedPlayerIndex: 0
    property var recordersList: []
    // The list row chosen for smart search. A recorder searches every camera on it.
    // A camera searches only that camera. Neither has to be on screen.
    property var selectedRecorder: null
    property var selectedSmartCamera: null
    // "rec:<ip>" or "cam:<ip>:<channel>". A string, so the list drops the previous highlight.
    property string smartSelectionKey: ""

    function selectRecorderForSearch(recorder) {
        selectedRecorder = recorder
        selectedSmartCamera = null
        smartSelectionKey = (recorder && recorder.ip) ? ("rec:" + recorder.ip) : ""
    }

    function selectCameraForSearch(recorder, camera) {
        selectedRecorder = recorder
        var channelId = camera ? camera.channelId : 0
        selectedSmartCamera = {
            "ip": recorder ? recorder.ip : "",
            "channelId": channelId,
            "name": camera ? (camera.customName || camera.name || camera.cameraName || "") : ""
        }
        smartSelectionKey = (recorder && recorder.ip) ? ("cam:" + recorder.ip + ":" + channelId) : ""
    }

    function selectRecorderByIp(ip) {
        loadRecordersList()
        for (var i = 0; i < recordersList.length; ++i) {
            if (recordersList[i] && recordersList[i].ip === ip) {
                selectedRecorder = recordersList[i]
                return selectedRecorder
            }
        }
        return null
    }

    function recorderForSearch() {
        loadRecordersList()
        if (selectedRecorder && selectedRecorder.ip)
            return selectedRecorder
        if (recorderInfo && recorderInfo.ip)
            return selectRecorderByIp(recorderInfo.ip) || recorderInfo
        return null
    }
    property var pendingInitialSeek: ({})
    // When set (epoch milliseconds), playback starts at this moment instead of near the latest recording.
    // Used to open an entry of the detection log. It is cleared once it has been used.
    property real initialStartMs: 0
    // One camera opened from the live view: size the window to that picture and keep the
    // timeline buttons on the screen. pictureWidth/Height are the live frame when we have it.
    property bool sizeToPicture: false
    // A panoramic recording is maximized. Settle must not resize that window back down.
    property bool keepMaximized: false
    // Toolbar archive: no camera yet. Use most of the screen, and at least the timeline buttons.
    property bool sizeToControls: false
    property int pictureWidth: 0
    property int pictureHeight: 0
    property bool applyingFit: false
    property bool fittedOnce: false
    property bool userAdjustedSize: false
    property bool archiveFitted: false
    // Ignore the window manager's first resize. A real drag counts only after settleFit.
    property bool acceptUserSize: false
    property int fittedWidth: 0
    property int fittedHeight: 0
    onWidthChanged: if (acceptUserSize && !applyingFit) userAdjustedSize = true
    onHeightChanged: if (acceptUserSize && !applyingFit) userAdjustedSize = true
    // ip_channel -> the start time (ms) of the quick 24-hour search. A day search
    // starts at midnight, so an answer is the quick search only when its start matches.
    property var activeFastSearches: ({})
    
    // User selected layout columns/rows (max 2x2, default 2x2)
    property int gridLayoutColumns: 2
    property int gridLayoutRows: 2
    
    // Cached segments for all active viewports (keyed by recorderIp_channelId_dateKey)
    property var activePlayersFetching: ({})
    // A day search that failed. The cache is left empty so that day can be searched again.
    property var daySearchFailed: ({})
    
    function screenWorkArea() {
        var geo = (typeof rootWindow !== "undefined" && rootWindow.screen) ? rootWindow.screen.availableGeometry : null;
        if (geo && geo.width > 100 && geo.height > 100)
            return { "x": geo.x, "y": geo.y, "width": geo.width, "height": geo.height };
        return { "x": 0, "y": 0, "width": Screen.desktopAvailableWidth, "height": Screen.desktopAvailableHeight };
    }

    // The date, speed, download and VCR buttons are one non-wrapping row over the picture.
    // implicitWidth is 0 until that row is polished, so the first open uses a measured floor.
    function controlStripWidth() {
        var measured = transportRow.implicitWidth;
        if (measured > 200)
            return measured + 48;
        return 1520;
    }

    function placeInWorkArea(area, winW, winH) {
        var edge = 12;
        // The frame is added after the window is shown. Leave room or the bottom buttons open under the panel.
        var frameTop = 40;
        var frameBottom = 28;
        var px = Math.round(area.x + Math.max(edge, (area.width - winW) / 2));
        var py = Math.round(area.y + frameTop + Math.max(0, (area.height - frameTop - frameBottom - winH) / 2));
        var maxX = area.x + area.width - winW - edge;
        var maxY = area.y + area.height - winH - frameBottom;
        x = Math.max(area.x, Math.min(px, maxX));
        y = Math.max(area.y, Math.min(py, maxY));
    }

    // No camera yet. Most of the screen, and never narrower than the timeline buttons.
    function fitWindowToControls() {
        var area = screenWorkArea();
        if (!(area.width > 100) || !(area.height > 100))
            return;
        var edge = 12;
        var frameTop = 40;
        var frameBottom = 28;
        var maxW = Math.max(640, area.width - edge * 2);
        var maxH = Math.max(420, area.height - frameTop - frameBottom);
        var need = archiveControlWidth(area);
        var winW = Math.round(Math.min(maxW, Math.max(need, area.width * 0.9)));
        var winH = Math.round(Math.min(maxH, Math.max(480, area.height * 0.9 - frameTop - frameBottom)));

        acceptUserSize = false;
        applyingFit = true;
        if (minimumWidth < need)
            minimumWidth = need;
        width = Math.max(need, winW);
        height = Math.max(420, winH);
        fittedWidth = width;
        fittedHeight = height;
        placeInWorkArea(area, width, height);
        fittedOnce = true;
        fitSettleTimer.restart();
    }

    function archiveControlWidth(area) {
        var edge = 12;
        var maxW = Math.max(640, area.width - edge * 2);
        var sidebar = sidebarVisible ? Math.max(sidebarPanel.width, 280) : 0;
        return Math.round(Math.min(maxW, sidebar + controlStripWidth()));
    }

    // Picture area matches the camera, as large as the screen allows, and at least as wide as the playback buttons.
    // The timeline sits under the picture. The picture fits in the space above it, so the timeline is not added to the window height.
    // A panoramic stitch is a short wide picture. Matching the window to that height leaves a thin strip,
    // so that recording opens maximized, with the title bar and the border. 16:9 is about 1.8, and 32:9 is about 3.6.
    function fitWindowToPicture(frameW, frameH) {
        if (!(frameW > 0) || !(frameH > 0))
            return;
        if (frameW / frameH >= 2.4) {
            if (!keepMaximized && playbackWindow.visibility !== Window.Maximized && playbackWindow.visibility !== Window.FullScreen) {
                keepMaximized = true;
                fitWindowToControls();
                // show() from the loader runs after this function. Maximize on the next turn so that show() does not undo it.
                Qt.callLater(function() { playbackWindow.showMaximized(); });
            }
            return;
        }
        var area = screenWorkArea();
        if (!(area.width > 100) || !(area.height > 100))
            return;

        var edge = 12;
        var frameTop = 40;
        var frameBottom = 28;
        var maxW = Math.max(640, area.width - edge * 2);
        var maxH = Math.max(420, area.height - frameTop - frameBottom);
        var sidebar = sidebarVisible ? Math.max(sidebarPanel.width, 280) : 0;
        var controls = controlStripWidth();
        var aspect = frameW / frameH;
        var videoMaxW = Math.max(320, maxW - sidebar);
        var videoW = videoMaxW;
        if (videoW / aspect > maxH)
            videoW = maxH * aspect;
        var pictureW = videoW;
        if (videoW < controls)
            videoW = Math.min(videoMaxW, controls);

        var winW = Math.round(Math.min(maxW, sidebar + videoW));
        var winH = Math.round(Math.min(maxH, Math.max(420, pictureW / aspect)));
        var minW = Math.round(Math.min(maxW, sidebar + Math.min(controls, videoMaxW)));

        acceptUserSize = false;
        applyingFit = true;
        if (minimumWidth < minW)
            minimumWidth = minW;
        width = Math.max(minW, winW);
        height = Math.max(420, winH);
        fittedWidth = width;
        fittedHeight = height;
        placeInWorkArea(area, width, height);
        fittedOnce = true;
        fitSettleTimer.restart();
    }

    // Second pass: the button row now has a real width, and the frame has been placed.
    function settleFit() {
        if (keepMaximized || playbackWindow.visibility === Window.FullScreen || playbackWindow.visibility === Window.Maximized) {
            applyingFit = false;
            acceptUserSize = true;
            if (keepMaximized && playbackWindow.visibility !== Window.FullScreen)
                playbackWindow.showMaximized();
            return;
        }
        if (userAdjustedSize || (!sizeToPicture && !sizeToControls)) {
            applyingFit = false;
            acceptUserSize = true;
            return;
        }
        var area = screenWorkArea();
        if (!(area.width > 100) || !(area.height > 100)) {
            applyingFit = false;
            acceptUserSize = true;
            return;
        }
        var edge = 12;
        var frameBottom = 28;
        if (sizeToControls && !sizeToPicture) {
            var controlsNeed = archiveControlWidth(area);
            applyingFit = true;
            if (minimumWidth < controlsNeed)
                minimumWidth = controlsNeed;
            if (width + 8 < controlsNeed)
                width = controlsNeed;
            var limitX = area.x + area.width - width - edge;
            var limitY = area.y + area.height - height - frameBottom;
            if (x < area.x || x > limitX || y < area.y || (y + height) > limitY)
                placeInWorkArea(area, width, height);
            fittedWidth = width;
            fittedHeight = height;
            applyingFit = false;
            acceptUserSize = true;
            return;
        }
        var maxW = Math.max(640, area.width - edge * 2);
        var sidebar = sidebarVisible ? Math.max(sidebarPanel.width, 280) : 0;
        var need = Math.round(Math.min(maxW, sidebar + controlStripWidth()));
        applyingFit = true;
        if (minimumWidth < need)
            minimumWidth = need;
        if (width + 8 < need)
            width = need;
        if (fittedWidth > width + 8)
            width = fittedWidth;
        if (fittedHeight > height + 8)
            height = fittedHeight;
        var maxX = area.x + area.width - width - edge;
        var maxY = area.y + area.height - height - frameBottom;
        if (x < area.x || x > maxX || y < area.y || (y + height) > maxY)
            placeInWorkArea(area, width, height);
        fittedWidth = width;
        fittedHeight = height;
        applyingFit = false;
        acceptUserSize = true;
    }

    function noteArchivePicture(w, h) {
        if (!sizeToPicture || userAdjustedSize || archiveFitted)
            return;
        if (gridLayoutColumns !== 1 || gridLayoutRows !== 1)
            return;
        if (!(w > 16) || !(h > 16))
            return;
        var aspectNew = w / h;
        var aspectOld = (pictureWidth > 100 && pictureHeight > 100) ? (pictureWidth / pictureHeight) : 0;
        pictureWidth = w;
        pictureHeight = h;
        archiveFitted = true;
        if (aspectOld <= 0 || Math.abs(aspectOld - aspectNew) / aspectNew > 0.03)
            fitWindowToPicture(w, h);
    }

    function getDateKey(date) {
        if (!date) return "";
        return date.getFullYear() + "-" + date.getMonth() + "-" + date.getDate();
    }

    function searchStartMs(startTime) {
        if (!startTime) return 0;
        return startTime.getTime ? startTime.getTime() : new Date(startTime).getTime();
    }

    // The quick search and the day searches share one answer signal. The quick search is the
    // one whose start time was saved. A day search starts at midnight and is never this.
    function standaloneForIp(ip) {
        for (var i = 0; i < recordersList.length; ++i) {
            var rec = recordersList[i]
            if (!rec || rec.ip !== ip)
                continue
            if (rec.kind === "rtsp" || rec.streamUrl)
                return false
            var count = rec.cameras ? rec.cameras.length : 0
            return count <= 2
        }
        return false
    }

    function recorderInfoForSearch(src) {
        var httpPort = src.httpPort || (src.port == 8000 ? 80 : src.port) || 80
        return {
            "ip": src.ip,
            "port": src.sdkPort || src.port || 8000,
            "sdkPort": src.sdkPort || src.port || 8000,
            "httpPort": httpPort,
            "rtspPort": src.rtspPort || 554,
            "username": src.username,
            "password": src.password,
            "standalone": standaloneForIp(src.ip)
        }
    }

    // The camera has nowhere to keep a recording. Leave an empty day and do not start playback.
    function noteNoStorage(ip) {
        if (!ip)
            return
        if (camerasWithoutStorage[ip] !== true) {
            var next = Object.assign({}, camerasWithoutStorage)
            next[ip] = true
            camerasWithoutStorage = next
        }
        var tempSeek = Object.assign({}, pendingInitialSeek)
        var tempFast = Object.assign({}, activeFastSearches)
        var tempFetching = Object.assign({}, activePlayersFetching)
        var tempFailed = Object.assign({}, daySearchFailed)
        for (var key in tempSeek) {
            if (key.indexOf(ip + "_") === 0)
                delete tempSeek[key]
        }
        for (var fastKey in tempFast) {
            if (fastKey.indexOf(ip + "_") === 0)
                delete tempFast[fastKey]
        }
        for (var fetchKey in tempFetching) {
            if (fetchKey.indexOf(ip + "_") === 0)
                delete tempFetching[fetchKey]
        }
        for (var failedKey in tempFailed) {
            if (failedKey.indexOf(ip + "_") === 0)
                delete tempFailed[failedKey]
        }
        pendingInitialSeek = tempSeek
        activeFastSearches = tempFast
        activePlayersFetching = tempFetching
        daySearchFailed = tempFailed

        var tempSegments = Object.assign({}, rootWindow.playbackSegmentsCache)
        var tempEvents = Object.assign({}, rootWindow.playbackEventsCache)
        var wrote = false
        for (var i = 0; i < activePlayersList.length; ++i) {
            var cam = activePlayersList[i]
            if (!cam || cam.ip !== ip)
                continue
            var cacheKey = cam.ip + "_" + cam.channelId + "_" + getDateKey(currentDate)
            if (tempSegments[cacheKey] === undefined) {
                tempSegments[cacheKey] = []
                wrote = true
            }
            if (tempEvents[cacheKey] === undefined) {
                tempEvents[cacheKey] = []
                wrote = true
            }
        }
        if (wrote) {
            rootWindow.playbackSegmentsCache = tempSegments
            rootWindow.playbackEventsCache = tempEvents
        }
        if (recorderInfo && recorderInfo.ip === ip)
            isPlaying = false
        isSearchingRecordings = isAnyCameraSearching()
        timeline.requestPaint()
    }

    function takeFastSearchResult(recorderIp, channelId, startTime) {
        var key = recorderIp + "_" + channelId;
        var expected = activeFastSearches[key];
        if (expected === undefined || Math.abs(searchStartMs(startTime) - expected) > 2000)
            return false;
        var tempFast = Object.assign({}, activeFastSearches);
        delete tempFast[key];
        activeFastSearches = tempFast;
        return true;
    }
    
    onSelectedPlayerIndexChanged: {
        updateActiveCameraProperties();
    }
    
    function loadRecordersList() {
        try {
            var jsonStr = rootWindow.hikvisionRecordersJson;
            if (jsonStr) {
                recordersList = Utils.sortRecordersForArchive(JSON.parse(jsonStr));
            }
        } catch (e) {
            console.log("Error parsing recorders in PlaybackWindow:", e);
        }
    }

    function isCameraInGrid(ip, channelId) {
        for (var i = 0; i < activePlayersList.length; i++) {
            if (activePlayersList[i] && activePlayersList[i].ip === ip && activePlayersList[i].channelId === channelId) {
                return true;
            }
        }
        return false;
    }

    function isRecorderInGrid(ip) {
        for (var i = 0; i < activePlayersList.length; i++) {
            if (activePlayersList[i] && activePlayersList[i].ip === ip) {
                return true;
            }
        }
        return false;
    }

    function cameraMatches(cameraObj, query, recorderObj) {
        if (!query) return true;
        if (!cameraObj) return false;
        if (recorderObj) {
            var recName = (recorderObj.name || "").toLowerCase();
            var recIp = (recorderObj.ip || "").toLowerCase();
            if (recName.indexOf(query) !== -1 || recIp.indexOf(query) !== -1) {
                return true;
            }
        }
        var name = (cameraObj.customName || cameraObj.name || "").toLowerCase();
        var defaultName = ("kamera " + cameraObj.channelId).toLowerCase();
        var chName = "ch " + (cameraObj.channelId < 10 ? "0" + cameraObj.channelId : cameraObj.channelId);
        var chSimple = "ch" + cameraObj.channelId;
        var chNum = "" + cameraObj.channelId;
        return name.indexOf(query) !== -1 ||
               defaultName.indexOf(query) !== -1 ||
               chName.indexOf(query) !== -1 ||
               chSimple.indexOf(query) !== -1 ||
               chNum.indexOf(query) !== -1;
    }

    function hasMatchingCameras(recorderObj, query) {
        if (!query) return true;
        var recName = (recorderObj.name || "").toLowerCase();
        var recIp = (recorderObj.ip || "").toLowerCase();
        if (recName.indexOf(query) !== -1 || recIp.indexOf(query) !== -1) {
            return true;
        }
        if (!recorderObj.cameras) return false;
        for (var i = 0; i < recorderObj.cameras.length; i++) {
            if (cameraMatches(recorderObj.cameras[i], query, recorderObj)) {
                return true;
            }
        }
        return false;
    }

    function isAnyCameraSearching() {
        for (var i = 0; i < activePlayersList.length; i++) {
            var cam = activePlayersList[i];
            if (!cam) continue;
            var key = cam.ip + "_" + cam.channelId + "_" + getDateKey(currentDate);
            if (activePlayersFetching[key] === true) {
                return true;
            }
        }
        return false;
    }

    function getLoadedCameras() {
        var list = [];
        for (var i = 0; i < activePlayersList.length; i++) {
            var cam = activePlayersList[i];
            if (cam !== null && cam !== undefined) {
                list.push(cam);
            }
        }
        return list;
    }

    function resizeActivePlayersList(newSize) {
        var list = [];
        // Copy existing elements up to newSize
        for (var i = 0; i < Math.min(activePlayersList.length, newSize); i++) {
            list.push(activePlayersList[i]);
        }
        // Stop any players that are being removed
        if (activePlayersList.length > newSize) {
            for (var j = newSize; j < activePlayersList.length; j++) {
                var item = gridRepeater.itemAt(j);
                if (item && item.playerInstance) {
                    item.playerInstance.stop();
                }
                var removedCam = activePlayersList[j];
                if (removedCam) {
                    var key = removedCam.ip + "_" + removedCam.channelId;
                    var tempFetching = Object.assign({}, activePlayersFetching);
                    delete tempFetching[key];
                    activePlayersFetching = tempFetching;
                }
            }
        }
        // Pad with nulls if expanding
        while (list.length < newSize) {
            list.push(null);
        }
        activePlayersList = list;
        
        // Ensure selectedPlayerIndex is within range
        if (selectedPlayerIndex >= newSize) {
            selectedPlayerIndex = newSize - 1;
        }
        updateActiveCameraProperties();
    }

    // Show a camera at a given moment (epoch milliseconds). The camera may or may not have a recording
    // there; the player then shows its usual "no recording" message.
    function openCameraAt(rec, cam, startMs) {
        var alreadyShown = false;
        for (var i = 0; i < activePlayersList.length; i++) {
            if (activePlayersList[i] && activePlayersList[i].ip === rec.ip && activePlayersList[i].channelId === cam.channelId) {
                alreadyShown = true;
                break;
            }
        }
        var dayStart = new Date(startMs);
        dayStart.setHours(0, 0, 0, 0);
        currentDate = dayStart;
        playheadTimeMs = startMs;
        panOffsetMs = (startMs - dayStart.getTime()) - (zoomHours * 3600000) / 2;
        if (alreadyShown) {
            addCameraToGrid(rec, cam);   // only selects it
            searchRecordingsForDate(currentDate);
            jumpToEvent(startMs);
            return;
        }
        initialStartMs = startMs;    // read when the new camera's first search finishes
        addCameraToGrid(rec, cam);
        searchRecordingsForDate(currentDate);
        isPlaying = true;
    }

    function addCameraToGrid(rec, cam) {
        // Check if already in grid
        for (var i = 0; i < activePlayersList.length; i++) {
            if (activePlayersList[i] && activePlayersList[i].ip === rec.ip && activePlayersList[i].channelId === cam.channelId) {
                selectedPlayerIndex = i;
                updateActiveCameraProperties();
                return;
            }
        }
        
        // Ensure selectedPlayerIndex is valid and within bounds
        if (selectedPlayerIndex < 0 || selectedPlayerIndex >= activePlayersList.length) {
            var firstEmpty = -1;
            for (var k = 0; k < activePlayersList.length; k++) {
                if (!activePlayersList[k]) {
                    firstEmpty = k;
                    break;
                }
            }
            if (firstEmpty !== -1) {
                selectedPlayerIndex = firstEmpty;
            } else {
                selectedPlayerIndex = 0;
            }
        }
        
        // Stop existing player in this slot if any
        var existingItem = gridRepeater.itemAt(selectedPlayerIndex);
        if (existingItem && existingItem.playerInstance) {
            existingItem.playerInstance.stop();
        }
        if (activePlayersList[selectedPlayerIndex]) {
            var oldCam = activePlayersList[selectedPlayerIndex];
            var oldKey = oldCam.ip + "_" + oldCam.channelId;
            var tempFetching = Object.assign({}, activePlayersFetching);
            delete tempFetching[oldKey];
            activePlayersFetching = tempFetching;
        }
        
        var list = [];
        for (var j = 0; j < activePlayersList.length; j++) {
            list.push(activePlayersList[j]);
        }
        
        selectRecorderByIp(rec.ip)
        list[selectedPlayerIndex] = {
            "ip": rec.ip,
            "port": rec.sdkPort || rec.port || 8000,
            "sdkPort": rec.sdkPort || rec.port || 8000,
            "httpPort": rec.httpPort || (rec.port == 8000 ? 80 : rec.port) || 80,
            "rtspPort": rec.rtspPort || 554,
            "username": rec.username,
            "password": rec.password,
            "channelId": cam.channelId,
            "cameraName": cam.customName || cam.name || ("Kamera " + cam.channelId),
            "recorderName": rec.name || rec.ip
        };
        
        // A camera added while another is already playing joins that moment.
        // The newest-recording search is only for the first camera in an empty
        // window, and for a detection event that named its own time.
        var alreadyWatching = false;
        for (var n = 0; n < activePlayersList.length; n++) {
            if (activePlayersList[n]) {
                alreadyWatching = true;
                break;
            }
        }
        var joinCurrentTime = alreadyWatching && initialStartMs <= 0;
        if (!joinCurrentTime) {
            var seekKey = rec.ip + "_" + cam.channelId;
            var tempSeek = Object.assign({}, pendingInitialSeek);
            tempSeek[seekKey] = true;
            pendingInitialSeek = tempSeek;

            startFastSeekSearch({
                "ip": rec.ip,
                "port": rec.sdkPort || rec.port || 8000,
                "sdkPort": rec.sdkPort || rec.port || 8000,
                "httpPort": rec.httpPort || (rec.port == 8000 ? 80 : rec.port) || 80,
                "rtspPort": rec.rtspPort || 554,
                "username": rec.username,
                "password": rec.password,
                "channelId": cam.channelId
            });
        }

        activePlayersList = list;
        updateActiveCameraProperties();
        if (joinCurrentTime)
            searchRecordingsForDate(currentDate);
        timeline.requestPaint();
    }

    function removeCameraFromGrid(index) {
        if (index < 0 || index >= activePlayersList.length) {
            return;
        }
        
        if (fullScreenPlayerIndex === index) {
            fullScreenPlayerIndex = -1;
        }
        // A one-camera window uses this X after the round fullscreen button. The
        // picture buttons leave with the camera, so the window has to leave
        // fullscreen or the desktop frame stays hidden.
        var singleTile = gridLayoutColumns === 1 && gridLayoutRows === 1;
        
        var removedCam = activePlayersList[index];
        if (!removedCam) {
            return;
        }
        
        var item = gridRepeater.itemAt(index);
        if (item && item.playerInstance) {
            item.playerInstance.stop();
        }
        
        // Remove from fetching state
        var fetchKey = removedCam.ip + "_" + removedCam.channelId + "_" + getDateKey(currentDate);
        var tempFetching = Object.assign({}, activePlayersFetching);
        delete tempFetching[fetchKey];
        activePlayersFetching = tempFetching;
        
        var list = [];
        for (var i = 0; i < activePlayersList.length; i++) {
            if (i === index) {
                list.push(null);
            } else {
                list.push(activePlayersList[i]);
            }
        }
        
        activePlayersList = list;
        var anyLeft = false;
        for (var k = 0; k < list.length; k++) {
            if (list[k]) {
                anyLeft = true;
                break;
            }
        }
        if (playbackWindow.visibility === Window.FullScreen && (singleTile || !anyLeft))
            playbackWindow.visibility = Window.Windowed;
        updateActiveCameraProperties();
        timeline.requestPaint();
    }

    function updateActiveCameraProperties() {
        if (selectedPlayerIndex >= 0 && selectedPlayerIndex < activePlayersList.length) {
            var data = activePlayersList[selectedPlayerIndex];
            if (data) {
                playbackWindow.recorderInfo = {
                    "ip": data.ip,
                    "port": data.sdkPort || data.port || 8000,
                    "sdkPort": data.sdkPort || data.port || 8000,
                    "httpPort": data.httpPort || (data.port == 8000 ? 80 : data.port) || 80,
                    "rtspPort": data.rtspPort || 554,
                    "username": data.username,
                    "password": data.password,
                    "name": data.recorderName
                };
                playbackWindow.channelId = data.channelId;
                playbackWindow.cameraName = data.cameraName;
                
                var dateKey = getDateKey(currentDate);
                var cacheKey = data.ip + "_" + data.channelId + "_" + dateKey;
                var fetchKey = data.ip + "_" + data.channelId + "_" + dateKey;
                 if (rootWindow.playbackSegmentsCache[cacheKey] !== undefined && activePlayersFetching[fetchKey] !== true) {
                    playbackWindow.isSearchingRecordings = isAnyCameraSearching();
                    timeline.segments = rootWindow.playbackSegmentsCache[cacheKey];
                    timeline.requestPaint();
                    fetchMonthAvailability(currentDate.getFullYear(), currentDate.getMonth());

                    // Already cached! Run initial seek check if pending
                    checkInitialSeek(data.ip, data.channelId, rootWindow.playbackSegmentsCache[cacheKey]);
                } else {
                    timeline.segments = rootWindow.playbackSegmentsCache[cacheKey] || [];
                    playbackWindow.isSearchingRecordings = isAnyCameraSearching();
                    timeline.requestPaint();
                    
                    if (rootWindow.playbackSegmentsCache[cacheKey] === undefined && activePlayersFetching[fetchKey] !== true) {
                        searchRecordingsForCamera(data, currentDate);
                    } else {
                        // It is fetching or already cached, fetch month availability
                        fetchMonthAvailability(currentDate.getFullYear(), currentDate.getMonth());

                        // If already cached/fetching is done but cache is not undefined
                        if (rootWindow.playbackSegmentsCache[cacheKey] !== undefined) {
                            checkInitialSeek(data.ip, data.channelId, rootWindow.playbackSegmentsCache[cacheKey]);
                        }
                    }
                }
            } else {
                // Empty slot selected
                playbackWindow.recorderInfo = null;
                playbackWindow.channelId = -1;
                playbackWindow.cameraName = "";
                timeline.segments = [];
                playbackWindow.isSearchingRecordings = isAnyCameraSearching();
                timeline.requestPaint();
            }
        }
    }

    function forEachPlayer(callback) {
        for (var i = 0; i < gridRepeater.count; ++i) {
            var item = gridRepeater.itemAt(i);
            if (item && item.playerInstance) {
                callback(item.playerInstance);
            }
        }
    }

    function getSelectedPlayer() {
        if (selectedPlayerIndex >= 0 && selectedPlayerIndex < gridRepeater.count) {
            var item = gridRepeater.itemAt(selectedPlayerIndex);
            if (item) return item.playerInstance;
        }
        return null;
    }

    function stopAllPlayers() {
        forEachPlayer(function(p) { p.stop(); });
    }

    Connections {
        target: HikvisionISAPI
        function onSearchFinished(recorderIp, channelId, startTime, segments) {
            if (takeFastSearchResult(recorderIp, channelId, startTime)) {
                var fastAdjustedSegments = [];
                if (segments) {
                    for (var i = 0; i < segments.length; i++) {
                        var seg = segments[i];
                        var localOffsetMs = seg.timeIsLocal ? 0 : new Date(seg.startTime).getTimezoneOffset() * 60000;
                        fastAdjustedSegments.push({
                            "startTime": seg.startTime + localOffsetMs,
                            "endTime": seg.endTime + localOffsetMs
                        });
                    }
                }

                if (fastAdjustedSegments.length > 0) {
                    checkInitialSeek(recorderIp, channelId, fastAdjustedSegments);
                    return; // The day searches cache the full timeline on their own answers.
                }
                checkInitialSeek(recorderIp, channelId, []);
                return;
            }

            var targetDate = new Date(startTime);
            targetDate.setDate(targetDate.getDate() + 1);
            var dateKey = getDateKey(targetDate);
            var cacheKey = recorderIp + "_" + channelId + "_" + dateKey;
            var fetchKey = recorderIp + "_" + channelId + "_" + dateKey;
            
            var tempFetching = Object.assign({}, activePlayersFetching);
            delete tempFetching[fetchKey];
            activePlayersFetching = tempFetching;

            // Adjust segments timezone offset to align with local timezone of the client
            var adjustedSegments = [];
            if (segments) {
                for (var i = 0; i < segments.length; i++) {
                    var seg = segments[i];
                    var localOffsetMs = seg.timeIsLocal ? 0 : new Date(seg.startTime).getTimezoneOffset() * 60000;
                    adjustedSegments.push({
                        "startTime": seg.startTime + localOffsetMs,
                        "endTime": seg.endTime + localOffsetMs
                    });
                }
            }

            var tempSegments = Object.assign({}, rootWindow.playbackSegmentsCache);
            tempSegments[cacheKey] = adjustedSegments;
            rootWindow.playbackSegmentsCache = tempSegments;
            var tempFailed = Object.assign({}, playbackWindow.daySearchFailed);
            delete tempFailed[cacheKey];
            playbackWindow.daySearchFailed = tempFailed;

            if (dateKey === getDateKey(currentDate)) {
                timeline.requestPaint();
                if (playbackWindow.recorderInfo && recorderIp === playbackWindow.recorderInfo.ip && channelId === playbackWindow.channelId) {
                    timeline.segments = adjustedSegments
                }
            }

            playbackWindow.isSearchingRecordings = isAnyCameraSearching();

            // Run initial seek check if pending
            checkInitialSeek(recorderIp, channelId, adjustedSegments);
        }
        function onEventsFinished(recorderIp, channelId, startTime, segments) {
            var targetDate = new Date(startTime);
            targetDate.setDate(targetDate.getDate() + 1);
            var dateKey = getDateKey(targetDate);
            var cacheKey = recorderIp + "_" + channelId + "_" + dateKey;

            var adjustedSegments = [];
            if (segments) {
                for (var i = 0; i < segments.length; i++) {
                    var seg = segments[i];
                    var localOffsetMs = seg.timeIsLocal ? 0 : new Date(seg.startTime).getTimezoneOffset() * 60000;
                    adjustedSegments.push({
                        "startTime": seg.startTime + localOffsetMs,
                        "endTime": seg.endTime + localOffsetMs,
                        "event": true,
                        "kind": seg.kind || "motion"
                    });
                }
            }

            adjustedSegments = rootWindow.mergeLogEvents(recorderIp, channelId, startTime.getTime ? startTime.getTime() : new Date(startTime).getTime(), adjustedSegments);
            var tempEvents = Object.assign({}, rootWindow.playbackEventsCache);
            tempEvents[cacheKey] = adjustedSegments;
            rootWindow.playbackEventsCache = tempEvents;
            if (dateKey === getDateKey(currentDate))
                timeline.requestPaint();
        }
        function onSearchFailed(recorderIp, channelId, startTime, error) {
            if (error === "no-storage") {
                takeFastSearchResult(recorderIp, channelId, startTime)
                noteNoStorage(recorderIp)
                return
            }
            if (takeFastSearchResult(recorderIp, channelId, startTime)) {
                playbackWindow.isSearchingRecordings = isAnyCameraSearching();
                checkInitialSeek(recorderIp, channelId, []);
                return;
            }
            var targetDate = new Date(startTime);
            targetDate.setDate(targetDate.getDate() + 1);
            var dateKey = getDateKey(targetDate);
            var cacheKey = recorderIp + "_" + channelId + "_" + dateKey;
            var fetchKey = recorderIp + "_" + channelId + "_" + dateKey;
            
            var tempFetching = Object.assign({}, activePlayersFetching);
            delete tempFetching[fetchKey];
            activePlayersFetching = tempFetching;
            // Leave Fetching, and do not file an empty day. An empty day would hide recordings.
            var tempFailed = Object.assign({}, playbackWindow.daySearchFailed);
            tempFailed[cacheKey] = true;
            playbackWindow.daySearchFailed = tempFailed;

            if (dateKey === getDateKey(currentDate)) {
                timeline.requestPaint();
                if (playbackWindow.recorderInfo && recorderIp === playbackWindow.recorderInfo.ip && channelId === playbackWindow.channelId) {
                    var kept = rootWindow.playbackSegmentsCache[cacheKey];
                    if (kept)
                        timeline.segments = kept;
                }
            }

            playbackWindow.isSearchingRecordings = isAnyCameraSearching();

            // An empty result leaves the one chance to place the marker for a later search.
            checkInitialSeek(recorderIp, channelId, []);
        }
        function onMonthAvailabilityFinished(recorderIp, channelId, year, month, daysWithRecords, success) {
            var key = recorderIp + "_" + channelId + "_" + year + "-" + (month - 1);
            
            var tempFetching = Object.assign({}, monthAvailabilityFetching);
            delete tempFetching[key];
            monthAvailabilityFetching = tempFetching;

            if (success === false) {
                return;
            }

            var tempAvails = Object.assign({}, rootWindow.monthAvailabilitiesCache);
            tempAvails[key] = daysWithRecords;
            rootWindow.monthAvailabilitiesCache = tempAvails;
            
            timeline.requestPaint();

            prefetchActiveCameras();
        }
    }

    Component.onCompleted: {
        // Set default playback start time to configured offset before now
        var now = new Date()
        var offsetSeconds = 120
        if (typeof rootWindow !== "undefined" && rootWindow.generalSettings) {
            offsetSeconds = rootWindow.generalSettings.playbackOffsetSeconds
        }
        var leadSeconds = initialPlayheadLeadSeconds > 0 ? initialPlayheadLeadSeconds : offsetSeconds
        var targetTime = initialStartMs > 0 ? new Date(initialStartMs) : new Date(now.getTime() - leadSeconds * 1000)
        var dStart = new Date(targetTime)
        dStart.setHours(0, 0, 0, 0)
        currentDate = dStart
        playheadTimeMs = targetTime.getTime()

        if (initialTimelineHours > 0)
            focusTimeline(initialTimelineHours)
        else {
            var viewDurationMs = zoomHours * 3600000
            panOffsetMs = currentPlayheadMs - viewDurationMs / 2
        }
        
        loadRecordersList();
        
        if (recorderInfo) {
            selectRecorderByIp(recorderInfo.ip)
            selectCameraForSearch(selectedRecorder || recorderInfo, {
                "channelId": playbackWindow.channelId,
                "name": playbackWindow.cameraName || ""
            })
            var recName = recorderInfo.name || recorderInfo.ip;
            
            // Register to pendingInitialSeek
            var initialSeekKey = recorderInfo.ip + "_" + playbackWindow.channelId;
            var tempSeek = {};
            tempSeek[initialSeekKey] = true;
            pendingInitialSeek = tempSeek;

            var camItem = {
                "ip": recorderInfo.ip,
                "port": recorderInfo.sdkPort || recorderInfo.port || 8000,
                "sdkPort": recorderInfo.sdkPort || recorderInfo.port || 8000,
                "httpPort": recorderInfo.httpPort || (recorderInfo.port == 8000 ? 80 : recorderInfo.port) || 80,
                "rtspPort": recorderInfo.rtspPort || 554,
                "username": recorderInfo.username,
                "password": recorderInfo.password,
                "channelId": playbackWindow.channelId,
                "cameraName": playbackWindow.cameraName,
                "recorderName": recName
            };

            activePlayersList = [camItem];
            // Single-camera open: force 1×1 layout so the grid button matches reality
            gridLayoutColumns = 1;
            gridLayoutRows = 1;
            
            playbackWindow.isPlaying = true
            
            startFastSeekSearch(camItem);
            searchRecordingsForDate(currentDate)
            if (sizeToPicture) {
                var fw = pictureWidth > 100 ? pictureWidth : 16;
                var fh = pictureHeight > 100 ? pictureHeight : 9;
                fitWindowToPicture(fw, fh);
            }
        } else {
            // When opened empty, pad the active players list to grid size with nulls
            resizeActivePlayersList(gridLayoutColumns * gridLayoutRows);
            // Auto-start playing so newly added cameras play instantly
            playbackWindow.isPlaying = true
            if (sizeToControls)
                fitWindowToControls();
        }
    }

    onClosing: {
        stopAllPlayers();
        activePlayersList = [];
        selectedPlayerIndex = -1;
        HikvisionISAPI.cancelAllSearches();
        rootWindow.playbackSegmentsCache = {};
        rootWindow.playbackEventsCache = {};
        rootWindow.monthAvailabilitiesCache = {};
        // Unload the window after this close handler returns.
        Qt.callLater(function() {
            if (typeof playbackWindowLoader !== "undefined" && playbackWindowLoader) {
                playbackWindowLoader.active = false;
            }

        });
    }

    Component.onDestruction: {
        activePlayersList = [];
        selectedPlayerIndex = -1;
    }

    DownloadDialog {
        id: downloadDialog
        onDownloadStarted: {
            playbackStoppedForDownload = true;
            forEachPlayer(function(p) { p.stop(); });
            isPlaying = false;
        }
        onClosed: {
            if (downloadDialog.isAnyDownloading()) {
                downloadDialog.stopAllDownloads();
            }
            if (playbackStoppedForDownload) {
                playbackStoppedForDownload = false;
                playAtTime(currentDate, currentPlayheadMs);
            }
        }
    }

    Timer {
        id: frameStepTimer
        interval: 300
        repeat: false
        onTriggered: {
            var sel = getSelectedPlayer()
            var ms = (sel && sel.currentFrameTimeMs) ? sel.currentFrameTimeMs() : -1
            if (!(ms > 0)) {
                var lead = leadPlayback()
                ms = lead ? lead.ms : -1
            }
            if (ms > 0)
                notePlayhead(ms)
            timeline.requestPaint()
        }
    }

    Timer {
        id: playbackTimer
        interval: 1000
        running: playbackWindow.isPlaying
        repeat: true
        onTriggered: {
            var lead = mouseArea.isDraggingPlayhead ? null : leadPlayback()
            var frameMs = lead && lead.ms > 0 ? lead.ms : -1
            // A time from this seek is the playhead, including when an event camera
            // started at the next recording instead of a gap. The player does not
            // report the picture that was already on screen.
            if (PlayheadHold.follow(frameMs, playheadHoldMs, frameMs > 0)) {
                notePlayhead(frameMs)
                alignTilesToPlayhead(frameMs, lead.index)
            } else if (!mouseArea.isDraggingPlayhead && !(playheadHoldMs > 0)) {
                if (playbackSpeed > 0)
                    playheadTimeMs += (1000 * playbackSpeed)
                else
                    playheadTimeMs -= (1000 * Math.abs(playbackSpeed))
                var daySpan = playbackWindow.localDaySpanMs(currentDate.getTime())
                if (currentPlayheadMs >= daySpan) {
                    playbackWindow.shiftTimelineDay(1)
                    searchRecordingsForDate(currentDate)
                    playAtTime(currentDate, playheadTimeMs - currentDate.getTime())
                } else if (currentPlayheadMs < 0) {
                    playbackWindow.shiftTimelineDay(-1)
                    searchRecordingsForDate(currentDate)
                    playAtTime(currentDate, playheadTimeMs - currentDate.getTime())
                }
            }

            // Auto-center timeline on the playhead if it goes out of view during playback (and autoFollow is enabled)
            var viewDurationMs = zoomHours * 3600000
            if (autoFollowEnabled && !mouseArea.isDraggingPlayhead && (currentPlayheadMs < panOffsetMs || currentPlayheadMs > panOffsetMs + viewDurationMs)) {
                panOffsetMs = currentPlayheadMs - viewDurationMs / 2
                searchRecordingsForDate(currentDate)
            }

            timeline.requestPaint()
        }
    }

    function fetchMonthAvailabilityForCamera(recInfo, chId, y, m) {
        if (!recInfo) return;
        var ip = recInfo.ip;
        var key = ip + "_" + chId + "_" + y + "-" + m;
        
        if (rootWindow.monthAvailabilitiesCache[key] !== undefined) {
            return;
        }
        
        if (monthAvailabilityFetching[key] === true) {
            return;
        }
        
        var tempFetching = Object.assign({}, monthAvailabilityFetching);
        tempFetching[key] = true;
        monthAvailabilityFetching = tempFetching;
        
        if (camerasWithoutStorage[ip] === true) {
            var tempAvails = Object.assign({}, rootWindow.monthAvailabilitiesCache)
            tempAvails[key] = []
            rootWindow.monthAvailabilitiesCache = tempAvails
            var tempMonth = Object.assign({}, monthAvailabilityFetching)
            delete tempMonth[key]
            monthAvailabilityFetching = tempMonth
            return
        }
        var recorderInfoForCam = recorderInfoForSearch(recInfo);
        
        HikvisionISAPI.searchMonthAvailability(recorderInfoForCam, chId, y, m + 1);
    }

    function continuePrefetchingForCamera(cam) {
        if (!cam) return;
        var now = new Date();
        var currentY = now.getFullYear();
        var currentM = now.getMonth();
        
        // Fetch up to 2 months (current and previous) backwards sequentially
        for (var i = 0; i < 2; i++) {
            var d = new Date(currentY, currentM - i, 1);
            var y = d.getFullYear();
            var m = d.getMonth();
            var key = cam.ip + "_" + cam.channelId + "_" + y + "-" + m;
            
            if (rootWindow.monthAvailabilitiesCache[key] !== undefined) {
                continue;
            }
            
            if (monthAvailabilityFetching[key] === true) {
                return;
            }
            
            fetchMonthAvailabilityForCamera(cam, cam.channelId, y, m);
            return;
        }
    }

    function prefetchActiveCameras() {
        if (selectedPlayerIndex >= 0 && selectedPlayerIndex < activePlayersList.length) {
            var cam = activePlayersList[selectedPlayerIndex];
            if (cam) {
                continuePrefetchingForCamera(cam);
            }
        }
    }

    function clearCacheForCamera(ip, channelId) {
        var prefix = ip + "_" + channelId + "_";
        
        var tempAvails = Object.assign({}, rootWindow.monthAvailabilitiesCache);
        var changedAvails = false;
        for (var key in tempAvails) {
            if (key.indexOf(prefix) === 0) {
                delete tempAvails[key];
                changedAvails = true;
            }
        }
        if (changedAvails) {
            rootWindow.monthAvailabilitiesCache = tempAvails;
        }
        
        var tempSegments = Object.assign({}, rootWindow.playbackSegmentsCache);
        var changedSegments = false;
        for (var key2 in tempSegments) {
            if (key2.indexOf(prefix) === 0) {
                delete tempSegments[key2];
                changedSegments = true;
            }
        }
        if (changedSegments) {
            rootWindow.playbackSegmentsCache = tempSegments;
        }
    }

    function startFastSeekSearch(cam) {
        if (!cam) return;
        var key = cam.ip + "_" + cam.channelId;

        var end = new Date();
        // Add 2 hours margin for timezone differences and NVR clock discrepancies
        end.setHours(end.getHours() + 2);

        var start = new Date(end.getTime() - 24 * 3600 * 1000); // Past 24 hours
        var tempFast = Object.assign({}, activeFastSearches);
        tempFast[key] = start.getTime();
        activeFastSearches = tempFast;

        if (camerasWithoutStorage[cam.ip] === true) {
            noteNoStorage(cam.ip)
            return
        }
        var recorderInfoForCam = recorderInfoForSearch(cam);
        
        HikvisionISAPI.searchRecordings(recorderInfoForCam, cam.channelId, start, end);
    }

    function checkInitialSeek(recorderIp, channelId, segments) {
        var seekKey = recorderIp + "_" + channelId;
        if (pendingInitialSeek[seekKey] === true) {
            // A failed or empty search must not use up the one chance to place the marker.
            if (!segments || segments.length === 0)
                return;

            // Remove from pending initial seek
            var tempSeek = Object.assign({}, pendingInitialSeek);
            delete tempSeek[seekKey];
            pendingInitialSeek = tempSeek;

            if (initialStartMs <= 0 && segments && segments.length > 0) {
                var maxEndTime = 0;
                for (var sIdx = 0; sIdx < segments.length; sIdx++) {
                    if (segments[sIdx].endTime > maxEndTime) {
                        maxEndTime = segments[sIdx].endTime;
                    }
                }
                var targetTimeMs = 0;
                if (initialPlayheadLeadSeconds > 0) {
                    targetTimeMs = Date.now() - initialPlayheadLeadSeconds * 1000;
                } else if (maxEndTime > 0) {
                    var offsetSeconds = 120;
                    if (typeof rootWindow !== "undefined" && rootWindow.generalSettings) {
                        offsetSeconds = rootWindow.generalSettings.playbackOffsetSeconds;
                    }
                    targetTimeMs = maxEndTime - offsetSeconds * 1000;
                }
                if (targetTimeMs > 0) {
                    
                    var targetDate = new Date(targetTimeMs);
                    var dStart = new Date(targetDate);
                    dStart.setHours(0, 0, 0, 0);
                    
                    currentDate = dStart;
                    playheadTimeMs = targetTimeMs;

                    if (initialTimelineHours > 0)
                        focusTimeline(initialTimelineHours)
                    else {
                        var viewDurationMs = zoomHours * 3600000;
                        panOffsetMs = (targetTimeMs - dStart.getTime()) - viewDurationMs / 2;
                    }
                    
                    if (playbackWindow.recorderInfo && recorderIp === playbackWindow.recorderInfo.ip && channelId === playbackWindow.channelId) {
                        timeline.segments = segments;
                    }
                    
                    playAtTime(currentDate, playheadTimeMs - currentDate.getTime());
                    return;
                }
            }

            // An event time was requested. Play that moment and put the marker in the middle of the timeline.
            var fallbackMs = initialStartMs > 0 ? initialStartMs : playheadTimeMs;
            var fallbackDate = new Date(fallbackMs);
            var fStart = new Date(fallbackDate);
            fStart.setHours(0, 0, 0, 0);
            currentDate = fStart;
            playheadTimeMs = fallbackMs;
            if (initialTimelineHours > 0 && !(initialStartMs > 0))
                focusTimeline(initialTimelineHours)
            else
                panOffsetMs = (fallbackMs - fStart.getTime()) - (zoomHours * 3600000) / 2;
            playAtTime(fStart, playheadTimeMs - fStart.getTime());
            initialStartMs = 0;
        }
    }

    function goToLatest() {
        var now = new Date();
        var today = new Date(now.getTime());
        today.setHours(0, 0, 0, 0);
        var dateKey = getDateKey(today);
        var maxEnd = 0;
        for (var i = 0; i < activePlayersList.length; i++) {
            var data = activePlayersList[i];
            if (!data)
                continue;
            var segs = rootWindow.playbackSegmentsCache[data.ip + "_" + data.channelId + "_" + dateKey];
            if (!segs)
                continue;
            for (var s = 0; s < segs.length; s++) {
                if (segs[s].endTime > maxEnd)
                    maxEnd = segs[s].endTime;
            }
        }
        var offsetSeconds = 120;
        if (typeof rootWindow !== "undefined" && rootWindow.generalSettings)
            offsetSeconds = rootWindow.generalSettings.playbackOffsetSeconds;
        var target = maxEnd > 0 ? maxEnd - offsetSeconds * 1000 : now.getTime() - offsetSeconds * 1000;
        if (target < today.getTime())
            target = today.getTime();
        currentDate = today;
        playheadTimeMs = target;
        panOffsetMs = (target - today.getTime()) - zoomHours * 3600000 / 2;
        searchRecordingsForDate(today);
        playAtTime(today, target - today.getTime());
    }

    // Same clock time today, when that moment has already been recorded.
    // The visible span ends at the current time, so the right side is not future.
    function goToToday() {
        var nowMs = Date.now()
        var today = new Date(nowMs)
        today.setHours(0, 0, 0, 0)
        var origin = today.getTime()
        var leadMs = 120000
        if (typeof rootWindow !== "undefined" && rootWindow.generalSettings)
            leadMs = Math.max(0, rootWindow.generalSettings.playbackOffsetSeconds) * 1000
        var latest = nowMs - Math.max(leadMs, 1000)
        if (latest < origin)
            latest = origin

        var viewMs = zoomHours * 3600000
        var nowOff = nowMs - origin
        var viewStart = panOffsetMs
        if (viewStart + viewMs > nowOff)
            viewStart = nowOff - viewMs

        var playMs = origin + currentPlayheadMs
        if (playMs > latest || playMs < origin + viewStart || playMs > origin + viewStart + viewMs)
            playMs = latest
        if (playMs < origin)
            playMs = origin

        currentDate = today
        panOffsetMs = viewStart
        searchRecordingsForDate(currentDate)
        playAtTime(today, playMs - origin)
    }

    function fetchMonthAvailability(y, m) {
        prefetchActiveCameras();
    }

    function searchRecordingsForCamera(cam, date) {
        var dateKey = getDateKey(date);
        var cacheKey = cam.ip + "_" + cam.channelId + "_" + dateKey;
        var fetchKey = cam.ip + "_" + cam.channelId + "_" + dateKey;
        if (activePlayersFetching[fetchKey] === true) {
            return;
        }
        
        var tempFetching = Object.assign({}, activePlayersFetching);
        tempFetching[fetchKey] = true;
        activePlayersFetching = tempFetching;
        var tempFailed = Object.assign({}, playbackWindow.daySearchFailed);
        delete tempFailed[fetchKey];
        playbackWindow.daySearchFailed = tempFailed;
        
        playbackWindow.isSearchingRecordings = isAnyCameraSearching();
        prefetchActiveCameras();
        
        var monthKey = cam.ip + "_" + cam.channelId + "_" + date.getFullYear() + "-" + date.getMonth();
        var monthAvail = rootWindow.monthAvailabilitiesCache[monthKey];
        if (monthAvail !== undefined) {
            if (monthAvail.indexOf(date.getDate()) === -1) {
                var tempSegments = Object.assign({}, rootWindow.playbackSegmentsCache);
                tempSegments[cacheKey] = [];
                rootWindow.playbackSegmentsCache = tempSegments;
                
                var tempFetching2 = Object.assign({}, activePlayersFetching);
                delete tempFetching2[fetchKey];
                activePlayersFetching = tempFetching2;
                
                playbackWindow.isSearchingRecordings = isAnyCameraSearching();
                timeline.requestPaint();
                return;
            }
        }
        
        var start = new Date(date)
        start.setHours(0,0,0,0)
        start.setDate(start.getDate() - 1)
        
        var end = new Date(date)
        end.setHours(23,59,59,999)
        end.setDate(end.getDate() + 1)
        
        if (camerasWithoutStorage[cam.ip] === true) {
            noteNoStorage(cam.ip)
            return
        }
        var recorderInfoForCam = recorderInfoForSearch(cam);
        HikvisionISAPI.searchRecordings(recorderInfoForCam, cam.channelId, start, end);
        HikvisionISAPI.searchEvents(recorderInfoForCam, cam.channelId, start, end);
    }

    function searchRecordingsForDate(date) {
        var dateKey = getDateKey(date);
        
        if (playbackWindow.recorderInfo) {
            var activeCacheKey = playbackWindow.recorderInfo.ip + "_" + playbackWindow.channelId + "_" + dateKey;
            timeline.segments = rootWindow.playbackSegmentsCache[activeCacheKey] || [];
        } else {
            timeline.segments = [];
        }
        
        var viewDurationMs = zoomHours * 3600000;
        var sodTime = currentDate.getTime();
        
        var startDate = new Date(sodTime + panOffsetMs);
        startDate.setHours(0, 0, 0, 0);
        var endDate = new Date(sodTime + panOffsetMs + viewDurationMs);
        endDate.setHours(0, 0, 0, 0);
        
        var datesToSearch = [];
        var targetD = new Date(date);
        targetD.setHours(0, 0, 0, 0);
        datesToSearch.push(targetD);
        
        for (var d = new Date(startDate); d.getTime() <= endDate.getTime(); d.setDate(d.getDate() + 1)) {
            var exists = false;
            for (var j = 0; j < datesToSearch.length; j++) {
                if (datesToSearch[j].getTime() === d.getTime()) {
                    exists = true;
                    break;
                }
            }
            if (!exists) {
                datesToSearch.push(new Date(d));
            }
        }
        
        // Ensure all active cameras pre-fetch their availability in the background
        prefetchActiveCameras();
        
        var tempFetching = Object.assign({}, activePlayersFetching);
        var changedFetching = false;
        
        for (var dIdx = 0; dIdx < datesToSearch.length; dIdx++) {
            var currentSearchDate = datesToSearch[dIdx];
            var searchDateKey = getDateKey(currentSearchDate);
            
            for (var i = 0; i < activePlayersList.length; i++) {
                if (i !== selectedPlayerIndex) continue; // Only load day segments for the selected camera!
                var cam = activePlayersList[i];
                if (!cam) continue;
                if (camerasWithoutStorage[cam.ip] === true) {
                    noteNoStorage(cam.ip)
                    continue
                }
                
                var cacheKey = cam.ip + "_" + cam.channelId + "_" + searchDateKey;
                var fetchKey = cam.ip + "_" + cam.channelId + "_" + searchDateKey;
                
                var haveSegments = rootWindow.playbackSegmentsCache[cacheKey] !== undefined
                var haveEvents = rootWindow.playbackEventsCache[cacheKey] !== undefined
                if (tempFetching[fetchKey] === true || (haveSegments && haveEvents)) {
                    continue;
                }
                
                // Optimize: If month availability is cached and has no records for this day, skip search!
                var monthKey = cam.ip + "_" + cam.channelId + "_" + currentSearchDate.getFullYear() + "-" + currentSearchDate.getMonth();
                var monthAvail = rootWindow.monthAvailabilitiesCache[monthKey];
                if (monthAvail !== undefined) {
                    if (monthAvail.indexOf(currentSearchDate.getDate()) === -1) {
                        var tempSegments = Object.assign({}, rootWindow.playbackSegmentsCache);
                        tempSegments[cacheKey] = [];
                        rootWindow.playbackSegmentsCache = tempSegments;
                        continue;
                    }
                }
                
                var start = new Date(currentSearchDate)
                start.setHours(0,0,0,0)
                start.setDate(start.getDate() - 1)
                
                var end = new Date(currentSearchDate)
                end.setHours(23,59,59,999)
                end.setDate(end.getDate() + 1)
                
                var recorderInfoForCam = recorderInfoForSearch(cam);
                if (!haveSegments) {
                    tempFetching[fetchKey] = true;
                    changedFetching = true;
                    var tempFailed = Object.assign({}, playbackWindow.daySearchFailed);
                    delete tempFailed[fetchKey];
                    playbackWindow.daySearchFailed = tempFailed;
                    HikvisionISAPI.searchRecordings(recorderInfoForCam, cam.channelId, start, end);
                }
                if (!haveEvents)
                    HikvisionISAPI.searchEvents(recorderInfoForCam, cam.channelId, start, end);
            }
        }
        
        if (changedFetching) {
            activePlayersFetching = tempFetching;
            playbackWindow.isSearchingRecordings = isAnyCameraSearching();
        }
        
        if (playbackWindow.recorderInfo) {
            var activeCacheKey = playbackWindow.recorderInfo.ip + "_" + playbackWindow.channelId + "_" + dateKey;
            timeline.segments = rootWindow.playbackSegmentsCache[activeCacheKey] || [];
        }
    }

    function markTilesSynced() {
        var now = Date.now()
        var stamps = {}
        for (var i = 0; i < gridRepeater.count; ++i)
            stamps[i] = now
        tileSyncAt = stamps
    }

    // The selected tile's frame clock, or any tile that already has a frame.
    function leadPlayback() {
        var sel = getSelectedPlayer()
        if (sel && sel.hasActiveStream && sel.hasActiveStream() && sel.currentFrameTimeMs) {
            var ms = sel.currentFrameTimeMs()
            if (ms > 0)
                return { ms: ms, index: selectedPlayerIndex }
        }
        for (var i = 0; i < gridRepeater.count; ++i) {
            var item = gridRepeater.itemAt(i)
            if (!item || !item.playerInstance || !item.playerInstance.hasActiveStream || !item.playerInstance.hasActiveStream())
                continue
            if (!item.playerInstance.currentFrameTimeMs)
                continue
            var t = item.playerInstance.currentFrameTimeMs()
            if (t > 0)
                return { ms: t, index: i }
        }
        return null
    }

    function notePlayhead(ms) {
        if (!(ms > 0))
            return
        playheadHoldMs = 0
        var frameDay = new Date(ms)
        frameDay.setHours(0, 0, 0, 0)
        var shown = new Date(currentDate)
        shown.setHours(0, 0, 0, 0)
        if (frameDay.getTime() !== shown.getTime()) {
            panOffsetMs -= (frameDay.getTime() - shown.getTime())
            currentDate = frameDay
            searchRecordingsForDate(currentDate)
        }
        playheadTimeMs = ms
    }

    // Pull a tile that has drifted back to the lead clock. A user seek stamps
    // every tile so this does not immediately undo it. One frame step does not
    // come through here: playAtTime restarts the stream at whole seconds.
    function alignTilesToPlayhead(leadMs, leadIndex) {
        if (!(leadMs > 0) || mouseArea.isDraggingPlayhead)
            return
        var now = Date.now()
        var stamps = tileSyncAt || {}
        var changed = false
        for (var i = 0; i < gridRepeater.count; ++i) {
            if (i === leadIndex)
                continue
            var item = gridRepeater.itemAt(i)
            if (!item || !item.playerInstance)
                continue
            var p = item.playerInstance
            if (!p.hasActiveStream || !p.hasActiveStream() || !p.currentFrameTimeMs)
                continue
            var frame = p.currentFrameTimeMs()
            if (!(frame > 0) || Math.abs(frame - leadMs) <= 2500)
                continue
            if (stamps[i] && (now - stamps[i]) < 5000)
                continue
            var target = new Date(leadMs)
            if (p.forcePlayAtTime)
                p.forcePlayAtTime(target)
            else if (p.playAtTime) {
                p.playAtTime(target)
                if (p.setPlaybackSpeed)
                    p.setPlaybackSpeed(playbackSpeed)
            }
            stamps[i] = now
            changed = true
        }
        if (changed)
            tileSyncAt = stamps
    }

    function playAtTime(date, msSinceMidnight, startPlaying) {
        if (startPlaying === undefined)
            startPlaying = true
        var d = new Date(date)
        d.setHours(0, 0, 0, 0)
        var targetTime = new Date(d.getTime() + msSinceMidnight)
        
        forEachPlayer(function(p) {
            if (p.forcePlayAtTime) {
                p.forcePlayAtTime(targetTime);
            } else {
                p.playAtTime(targetTime);
            }
        });
        if (!startPlaying) {
            forEachPlayer(function(p) { if (p.pause) p.pause(); });
        }
        isPlaying = startPlaying
        playheadTimeMs = targetTime.getTime()
        playheadHoldMs = playheadTimeMs
        markTilesSynced()
        timeline.requestPaint()
    }

    function jumpTime(offsetMs) {
        playheadTimeMs += offsetMs
        var d = new Date(playheadTimeMs)
        d.setHours(0, 0, 0, 0)
        currentDate = d
        playAtTime(currentDate, playheadTimeMs - d.getTime())
    }

    function selectedEventTimes() {
        var cam = null;
        if (selectedPlayerIndex >= 0 && selectedPlayerIndex < activePlayersList.length)
            cam = activePlayersList[selectedPlayerIndex];
        if (!cam) {
            var loaded = getLoadedCameras();
            cam = loaded.length > 0 ? loaded[0] : null;
        }
        if (!cam)
            return [];

        var events = [];
        var day = new Date(currentDate);
        day.setHours(0, 0, 0, 0);
        for (var dayOffset = -1; dayOffset <= 1; dayOffset++) {
            var probe = new Date(day.getTime() + dayOffset * 86400000);
            var key = cam.ip + "_" + cam.channelId + "_" + getDateKey(probe);
            var cached = rootWindow.playbackEventsCache[key];
            if (cached) {
                for (var i = 0; i < cached.length; i++)
                    events.push(cached[i].startTime);
            }
        }
        events.sort(function(a, b) { return a - b; });
        return events;
    }

    function jumpToEvent(eventTime) {
        var dayStart = new Date(eventTime);
        dayStart.setHours(0, 0, 0, 0);
        currentDate = dayStart;
        panOffsetMs = (eventTime - dayStart.getTime()) - (zoomHours * 3600000) / 2;
        playAtTime(currentDate, eventTime - dayStart.getTime());
    }

    function nextEvent() {
        var events = selectedEventTimes();
        for (var i = 0; i < events.length; i++) {
            if (events[i] > playheadTimeMs + 1000) {
                jumpToEvent(events[i]);
                return;
            }
        }
    }

    function previousEvent() {
        var events = selectedEventTimes();
        for (var i = events.length - 1; i >= 0; i--) {
            if (events[i] < playheadTimeMs - 1000) {
                jumpToEvent(events[i]);
                return;
            }
        }
    }

    function clearDownloadRange() {
        rangeStartMs = null
        rangeEndMs = null
        rangeMarkMode = false
        timeline.requestPaint()
    }

    function markRangeAt(clickedMs) {
        var absMs = currentDate.getTime() + clickedMs
        if (rangeStartMs === null || rangeEndMs !== null) {
            rangeStartMs = absMs
            rangeEndMs = null
        } else if (absMs === rangeStartMs) {
            return
        } else {
            rangeEndMs = absMs
            rangeMarkMode = false
        }
        timeline.requestPaint()
    }

    function openRangeDownload() {
        if (!hasDownloadRange)
            return
        var loadedCams = getLoadedCameras()
        if (loadedCams.length === 0)
            return
        var startMs = Math.min(rangeStartMs, rangeEndMs)
        var endMs = Math.max(rangeStartMs, rangeEndMs)
        downloadDialog.activeCamerasList = loadedCams
        downloadDialog.targetDate = new Date(startMs)
        downloadDialog.presetStart = new Date(startMs)
        downloadDialog.presetEnd = new Date(endMs)
        downloadDialog.open()
    }

    // Local midnight of the calendar day `direction` days from originMs.
    function shiftedMidnight(originMs, direction) {
        var d = new Date(originMs)
        d.setHours(0, 0, 0, 0)
        d.setDate(d.getDate() + direction)
        d.setHours(0, 0, 0, 0)
        return d
    }

    // Milliseconds from this local midnight to the next one. A daylight-saving
    // day is 23 or 25 hours, not always 24.
    function localDaySpanMs(originMs) {
        var start = shiftedMidnight(originMs, 0)
        return shiftedMidnight(start.getTime(), 1).getTime() - start.getTime()
    }

    // Move the timeline's day by one calendar day and keep the same instant
    // on screen. The pan changes by that day's real length.
    function shiftTimelineDay(direction) {
        var next = shiftedMidnight(currentDate.getTime(), direction)
        panOffsetMs += currentDate.getTime() - next.getTime()
        currentDate = next
    }

    function normalizePanOffset() {
        var changed = false
        var guard = 0
        while (panOffsetMs < -43200000 && guard < 400) {
            shiftTimelineDay(-1)
            changed = true
            guard++
        }
        while (panOffsetMs > localDaySpanMs(currentDate.getTime()) + 43200000 && guard < 400) {
            shiftTimelineDay(1)
            changed = true
            guard++
        }
        if (changed) {
            searchRecordingsForDate(currentDate)
        }
    }

    function stepFrame() {
        isPlaying = false
        var stepped = false
        forEachPlayer(function(p) {
            if (p.hasActiveStream && p.hasActiveStream() && p.stepFrame) {
                p.stepFrame()
                stepped = true
            }
        })
        if (stepped)
            frameStepTimer.restart()
    }

    function togglePlayPause() {
        if (isPlaying) {
            forEachPlayer(function(p) { p.pause(); });
            isPlaying = false
        } else {
            var selPlayer = getSelectedPlayer();
            if (selPlayer && selPlayer.hasActiveStream() && selPlayer.hasReceivedFrames()) {
                forEachPlayer(function(p) { p.resume(); });
                isPlaying = true
            } else {
                playAtTime(currentDate, currentPlayheadMs)
            }
        }
    }

    // Put this many hours on screen, ending at the current time.
    // 24 hours runs from the same clock time yesterday through now.
    function focusTimeline(hours) {
        if (!(hours > 0))
            return
        zoomHours = hours
        var now = new Date()
        panOffsetMs = (now.getTime() - currentDate.getTime()) - hours * 3600000
        timeline.requestPaint()
    }

    // Playhead sits this many seconds before the current time. The visible span
    // is chosen separately, so a 24-hour window can start one hour back.
    function placePlayheadBeforeNow(leadSeconds) {
        if (!(leadSeconds > 0))
            return
        var playMs = Date.now() - leadSeconds * 1000
        var day = new Date(playMs)
        day.setHours(0, 0, 0, 0)
        currentDate = day
        playAtTime(day, playMs - day.getTime())
    }

    // Last `hours` ending now. Playback starts in the middle of that span,
    // on a moment that is already recorded.
    function zoomToLast(hours) {
        if (!(hours > 0))
            return
        var nowMs = Date.now()
        var viewMs = hours * 3600000
        var startMs = nowMs - viewMs
        var playMs = startMs + viewMs / 2
        var day = new Date(playMs)
        day.setHours(0, 0, 0, 0)
        currentDate = day
        zoomHours = hours
        panOffsetMs = startMs - day.getTime()
        searchRecordingsForDate(currentDate)
        playAtTime(day, playMs - day.getTime())
    }

    // Calendar day, midnight to midnight. Playback starts at midday, or in the
    // middle of the hours already passed when midday is still ahead.
    function showFullDayCentered() {
        var now = new Date()
        var day = new Date(now)
        day.setHours(0, 0, 0, 0)
        var noon = new Date(day)
        noon.setHours(12, 0, 0, 0)
        var playMs = noon.getTime()
        if (playMs > now.getTime())
            playMs = day.getTime() + (now.getTime() - day.getTime()) / 2
        currentDate = day
        zoomHours = 24
        panOffsetMs = 0
        searchRecordingsForDate(currentDate)
        playAtTime(day, playMs - day.getTime())
    }

    Popup {
        id: calendarPopup
        width: 620
        height: 410
        background: Rectangle { 
            color: "#151d24"
            border.color: "#00f5d4"
            border.width: 1
            radius: 6
        }
        
        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 150; easing.type: Easing.OutQuad }
            NumberAnimation { property: "scale"; from: 0.95; to: 1.0; duration: 150; easing.type: Easing.OutQuad }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 100; easing.type: Easing.InQuad }
            NumberAnimation { property: "scale"; from: 1.0; to: 0.95; duration: 100; easing.type: Easing.InQuad }
        }
        
        property int viewYear: currentDate.getFullYear()
        property int viewMonth: currentDate.getMonth()
        
        readonly property int rightYear: viewYear
        readonly property int rightMonth: viewMonth
        readonly property int leftYear: rightMonth === 0 ? rightYear - 1 : rightYear
        readonly property int leftMonth: rightMonth === 0 ? 11 : rightMonth - 1

        function getDaysModel(year, month) {
            var firstDay = new Date(year, month, 1)
            var lastDay = new Date(year, month + 1, 0)
            var startOffset = firstDay.getDay() === 0 ? 6 : firstDay.getDay() - 1 // 0 = Mon
            var totalDays = lastDay.getDate()
            
            var cells = []
            for (var i = 0; i < startOffset; i++) cells.push(0)
            for (var d = 1; d <= totalDays; d++) cells.push(d)
            while (cells.length % 7 !== 0) cells.push(0)
            return cells
        }

        function updateDaysModel() {
            leftDaysRepeater.model = getDaysModel(leftYear, leftMonth)
            rightDaysRepeater.model = getDaysModel(rightYear, rightMonth)
        }

        onOpened: {
            viewYear = currentDate.getFullYear()
            viewMonth = currentDate.getMonth()
            updateDaysModel()
            playbackWindow.fetchMonthAvailabilityForCamera(playbackWindow.recorderInfo, playbackWindow.channelId, leftYear, leftMonth)
            playbackWindow.fetchMonthAvailabilityForCamera(playbackWindow.recorderInfo, playbackWindow.channelId, rightYear, rightMonth)
        }
        
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 15
            spacing: 10
            
            RowLayout {
                Layout.fillWidth: true
                
                CctvButton {
                    text: ""
                    isSmall: true
                    iconSource: {
                        var colorStr = hovered ? "%2300f5d4" : "%238898a6"
                        return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><polyline points='15 18 9 12 15 6'></polyline></svg>"
                    }
                    onClicked: {
                        if (calendarPopup.viewMonth === 0) { 
                            calendarPopup.viewMonth = 11; 
                            calendarPopup.viewYear--; 
                        } else { 
                            calendarPopup.viewMonth--; 
                        }
                        calendarPopup.updateDaysModel()
                        playbackWindow.fetchMonthAvailabilityForCamera(playbackWindow.recorderInfo, playbackWindow.channelId, calendarPopup.leftYear, calendarPopup.leftMonth)
                        playbackWindow.fetchMonthAvailabilityForCamera(playbackWindow.recorderInfo, playbackWindow.channelId, calendarPopup.rightYear, calendarPopup.rightMonth)
                    }
                    ToolTip.delay: Compact.toolTipDelay
                    ToolTip.timeout: Compact.toolTipTimeout
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("LNG_00041")
                }
                
                Text {
                    text: qsTr("LNG_00173")
                    color: "#8898a6"
                    font.bold: true
                    font.pixelSize: 15
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                }
                
                CctvButton {
                    text: ""
                    isSmall: true
                    iconSource: {
                        var colorStr = hovered ? "%2300f5d4" : "%238898a6"
                        return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><polyline points='9 18 15 12 9 6'></polyline></svg>"
                    }
                    onClicked: {
                        if (calendarPopup.viewMonth === 11) { 
                            calendarPopup.viewMonth = 0; 
                            calendarPopup.viewYear++; 
                        } else { 
                            calendarPopup.viewMonth++; 
                        }
                        calendarPopup.updateDaysModel()
                        playbackWindow.fetchMonthAvailabilityForCamera(playbackWindow.recorderInfo, playbackWindow.channelId, calendarPopup.leftYear, calendarPopup.leftMonth)
                        playbackWindow.fetchMonthAvailabilityForCamera(playbackWindow.recorderInfo, playbackWindow.channelId, calendarPopup.rightYear, calendarPopup.rightMonth)
                    }
                    ToolTip.delay: Compact.toolTipDelay
                    ToolTip.timeout: Compact.toolTipTimeout
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("LNG_00040")
                }
            }
            
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 15
                
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    
                    Text {
                        text: playbackWindow.monthNames[calendarPopup.leftMonth] + " " + calendarPopup.leftYear
                        color: "white"
                        font.bold: true
                        font.pixelSize: 16
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                    }
                    
                    GridLayout {
                        columns: 7
                        rowSpacing: 4
                        columnSpacing: 4
                        Layout.alignment: Qt.AlignHCenter
                        
                        Repeater {
                            model: [qsTr("LNG_00172"), qsTr("LNG_00171"), qsTr("LNG_00170"), qsTr("LNG_00169"), qsTr("LNG_00168"), qsTr("LNG_00167"), qsTr("LNG_00166")]
                            Text { 
                                text: modelData; color: "#8898a6"; font.bold: true; 
                                horizontalAlignment: Text.AlignHCenter; 
                                Layout.preferredWidth: 34
                            }
                        }
                        
                        Repeater {
                            id: leftDaysRepeater
                            model: []
                            
                            Rectangle {
                                Layout.preferredWidth: 34
                                Layout.preferredHeight: 34
                                color: {
                                    if (modelData === 0) return "transparent"
                                    var isCurrent = (calendarPopup.leftYear === currentDate.getFullYear() && calendarPopup.leftMonth === currentDate.getMonth() && modelData === currentDate.getDate())
                                    if (isCurrent) return "#33ffffff"
                                    return "transparent"
                                }
                                border.color: {
                                    if (modelData === 0) return "transparent"
                                    var key = (playbackWindow.recorderInfo ? playbackWindow.recorderInfo.ip : "") + "_" + playbackWindow.channelId + "_" + calendarPopup.leftYear + "-" + calendarPopup.leftMonth;
                                    var monthAvail = rootWindow.monthAvailabilitiesCache[key] || [];
                                    var hasRecords = (monthAvail.indexOf(modelData) !== -1);
                                    if (hasRecords) return "#00f5d4"
                                    return "transparent"
                                }
                                border.width: 1
                                radius: 4
                                
                                Text {
                                    text: modelData > 0 ? modelData : ""
                                    anchors.centerIn: parent
                                    color: "white"
                                    font.bold: {
                                        if (modelData === 0) return false;
                                        var key = (playbackWindow.recorderInfo ? playbackWindow.recorderInfo.ip : "") + "_" + playbackWindow.channelId + "_" + calendarPopup.leftYear + "-" + calendarPopup.leftMonth;
                                        var monthAvail = rootWindow.monthAvailabilitiesCache[key] || [];
                                        return (monthAvail.indexOf(modelData) !== -1);
                                    }
                                }
                                
                                MouseArea {
                                    anchors.fill: parent
                                    enabled: modelData > 0
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        var d = new Date(calendarPopup.leftYear, calendarPopup.leftMonth, modelData)
                                        d.setHours(0, 0, 0, 0)
                                        var timeOfDay = currentPlayheadMs
                                        currentDate = d
                                        searchRecordingsForDate(currentDate)
                                        playAtTime(currentDate, timeOfDay)
                                        calendarPopup.close()
                                    }
                                }
                            }
                        }
                    }
                }
                
                Rectangle {
                    width: 1
                    Layout.fillHeight: true
                    color: "#445566"
                }
                
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    
                    Text {
                        text: playbackWindow.monthNames[calendarPopup.rightMonth] + " " + calendarPopup.rightYear
                        color: "white"
                        font.bold: true
                        font.pixelSize: 16
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                    }
                    
                    GridLayout {
                        columns: 7
                        rowSpacing: 4
                        columnSpacing: 4
                        Layout.alignment: Qt.AlignHCenter
                        
                        Repeater {
                            model: [qsTr("LNG_00172"), qsTr("LNG_00171"), qsTr("LNG_00170"), qsTr("LNG_00169"), qsTr("LNG_00168"), qsTr("LNG_00167"), qsTr("LNG_00166")]
                            Text { 
                                text: modelData; color: "#8898a6"; font.bold: true; 
                                horizontalAlignment: Text.AlignHCenter; 
                                Layout.preferredWidth: 34
                            }
                        }
                        
                        Repeater {
                            id: rightDaysRepeater
                            model: []
                            
                            Rectangle {
                                Layout.preferredWidth: 34
                                Layout.preferredHeight: 34
                                color: {
                                    if (modelData === 0) return "transparent"
                                    var isCurrent = (calendarPopup.rightYear === currentDate.getFullYear() && calendarPopup.rightMonth === currentDate.getMonth() && modelData === currentDate.getDate())
                                    if (isCurrent) return "#33ffffff"
                                    return "transparent"
                                }
                                border.color: {
                                    if (modelData === 0) return "transparent"
                                    var key = (playbackWindow.recorderInfo ? playbackWindow.recorderInfo.ip : "") + "_" + playbackWindow.channelId + "_" + calendarPopup.rightYear + "-" + calendarPopup.rightMonth;
                                    var monthAvail = rootWindow.monthAvailabilitiesCache[key] || [];
                                    var hasRecords = (monthAvail.indexOf(modelData) !== -1);
                                    if (hasRecords) return "#00f5d4"
                                    return "transparent"
                                }
                                border.width: 1
                                radius: 4
                                
                                Text {
                                    text: modelData > 0 ? modelData : ""
                                    anchors.centerIn: parent
                                    color: "white"
                                    font.bold: {
                                        if (modelData === 0) return false;
                                        var key = (playbackWindow.recorderInfo ? playbackWindow.recorderInfo.ip : "") + "_" + playbackWindow.channelId + "_" + calendarPopup.rightYear + "-" + calendarPopup.rightMonth;
                                        var monthAvail = rootWindow.monthAvailabilitiesCache[key] || [];
                                        return (monthAvail.indexOf(modelData) !== -1);
                                    }
                                }
                                
                                MouseArea {
                                    anchors.fill: parent
                                    enabled: modelData > 0
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        var d = new Date(calendarPopup.rightYear, calendarPopup.rightMonth, modelData)
                                        d.setHours(0, 0, 0, 0)
                                        var timeOfDay = currentPlayheadMs
                                        currentDate = d
                                        searchRecordingsForDate(currentDate)
                                        playAtTime(currentDate, timeOfDay)
                                        calendarPopup.close()
                                    }
                                }
                            }
                        }
                    }
                }
            }
            
            Item {
                Layout.preferredHeight: 18
                Layout.alignment: Qt.AlignHCenter
                
                RowLayout {
                    anchors.centerIn: parent
                    spacing: 6
                    visible: playbackWindow.isSearchingMonth
                    
                    Text {
                        text: "⚡"
                        color: "#00f5d4"
                        font.pixelSize: 11
                    }
                    Text {
                        text: qsTr("LNG_00165")
                        color: "#8898a6"
                        font.pixelSize: 11
                    }
                }
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.topMargin: 0
        spacing: 0

        // Left Sidebar: Camera List
        Rectangle {
            id: sidebarPanel
            Layout.fillHeight: true
            Layout.preferredWidth: sidebarVisible ? 280 : 0
            Layout.minimumWidth: sidebarVisible ? 280 : 0
            Layout.maximumWidth: sidebarVisible ? 280 : 0
            visible: sidebarVisible
            color: "#0b0f13"
            
            // Separation line
            Rectangle {
                anchors.right: parent.right
                width: 1
                height: parent.height
                color: "#1c242c"
            }
            
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 10
                anchors.topMargin: 44
                spacing: 8
                
                Text {
                    text: qsTr("LNG_00164")
                    color: "white"
                    font.bold: true
                    font.pixelSize: 13
                    Layout.fillWidth: true
                }
                
                
                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    Layout.bottomMargin: 4
                    spacing: 8

                    TextField {
                        id: cameraSearchField
                        Layout.fillWidth: true
                        Layout.preferredHeight: 30
                        placeholderText: qsTr("LNG_00163")
                        selectByMouse: true
                        color: "white"
                        font.pixelSize: 11
                        
                        background: Rectangle {
                            color: "#0f151b"
                            radius: 4
                            border.color: cameraSearchField.activeFocus ? "#00f5d4" : "#2a3540"
                            border.width: 1
                        }
                    }

                    Button {
                        id: clearSearchButton
                        Layout.preferredWidth: 30
                        Layout.preferredHeight: 30
                        Layout.alignment: Qt.AlignVCenter
                        enabled: cameraSearchField.text.trim() !== ""

                        contentItem: Image {
                            anchors.centerIn: parent
                            width: 14
                            height: 14
                            sourceSize.width: 14
                            sourceSize.height: 14
                            fillMode: Image.PreserveAspectFit
                            source: {
                                var colorStr = !clearSearchButton.enabled ? "%23445464" : (clearSearchButton.hovered ? "%23ff4d4d" : "%238898a6");
                                return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><line x1='18' y1='6' x2='6' y2='18'></line><line x1='6' y1='6' x2='18' y2='18'></line></svg>";
                            }
                        }

                        background: Rectangle {
                            color: !clearSearchButton.enabled ? "transparent" : (clearSearchButton.pressed ? "#cc121214" : (clearSearchButton.hovered ? "#20ff0000" : "#1c242c"))
                            radius: 15
                            border.color: !clearSearchButton.enabled ? "#1c242c" : (clearSearchButton.hovered ? "#ff4d4d" : "#2a3540")
                            border.width: 1
                        }

                        onClicked: {
                            cameraSearchField.text = "";
                            cameraSearchField.forceActiveFocus();
                        }

                        ToolTip.delay: Compact.toolTipDelay
                        ToolTip.timeout: Compact.toolTipTimeout
                        ToolTip.visible: clearSearchButton.hovered && clearSearchButton.enabled
                        ToolTip.text: qsTr("LNG_00162")
                    }
                }
                
                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    
                    ColumnLayout {
                        width: parent.width - 15
                        spacing: 12
                        
                        Repeater {
                            model: recordersList
                            
                            delegate: ColumnLayout {
                                id: recorderGroup
                                Layout.fillWidth: true
                                spacing: 4
                                visible: hasMatchingCameras(recorderObj, cameraSearchField.text.trim().toLowerCase())
                                
                                property var recorderObj: modelData
                                property bool userExpanded: isRecorderInGrid(recorderObj.ip)
                                property bool userCollapsedDuringSearch: false
                                
                                property bool expanded: {
                                    var query = cameraSearchField.text.trim().toLowerCase();
                                    if (query !== "") {
                                        return hasMatchingCameras(recorderObj, query) && !userCollapsedDuringSearch;
                                    }
                                    return userExpanded;
                                }
                                
                                Connections {
                                    target: cameraSearchField
                                    function onTextChanged() {
                                        if (cameraSearchField.text.trim() === "") {
                                            recorderGroup.userCollapsedDuringSearch = false;
                                        }
                                    }
                                }
                                
                                // Recorder Section Header with Click to Expand/Collapse
                                Rectangle {
                                    id: headerRect
                                    Layout.fillWidth: true
                                    height: 28
                                    color: playbackWindow.smartSelectionKey === ("rec:" + recorderObj.ip)
                                           ? "#14332e"
                                           : (headerMouseArea.containsMouse ? "#202c39" : "#141c24")
                                    border.width: playbackWindow.smartSelectionKey === ("rec:" + recorderObj.ip) ? 1 : 0
                                    border.color: "#00f5d4"
                                    radius: 4
                                    
                                    Text {
                                        text: recorderGroup.expanded ? "▼" : "▶"
                                        color: headerMouseArea.containsMouse ? "#00f5d4" : "#8898a6"
                                        font.pixelSize: 10
                                        anchors.left: parent.left
                                        anchors.leftMargin: 8
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    
                                    Text {
                                        text: (recorderObj.name ? recorderObj.name : recorderObj.ip) + " (" + recorderObj.ip + ")"
                                        color: headerMouseArea.containsMouse ? "#ffffff" : "#e2e8f0"
                                        font.bold: true
                                        font.pixelSize: 11
                                        anchors.left: parent.left
                                        anchors.leftMargin: 24
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    
                                    MouseArea {
                                        id: headerMouseArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            playbackWindow.selectRecorderForSearch(recorderGroup.recorderObj)
                                            var query = cameraSearchField.text.trim().toLowerCase();
                                            if (query !== "") {
                                                recorderGroup.userCollapsedDuringSearch = !recorderGroup.userCollapsedDuringSearch;
                                            } else {
                                                recorderGroup.userExpanded = !recorderGroup.userExpanded;
                                            }
                                        }
                                    }
                                }
                                
                                // Camera items for this recorder
                                Repeater {
                                    model: recorderGroup.recorderObj.cameras || []
                                    
                                    delegate: Rectangle {
                                        Layout.fillWidth: true
                                        visible: recorderGroup.expanded && cameraMatches(modelData, cameraSearchField.text.trim().toLowerCase(), recorderGroup.recorderObj)
                                        height: visible ? 62 : 0
                                        color: cameraRowSelected ? "#14332e" : (itemMouseArea.containsMouse ? "#1c242c" : "transparent")
                                        radius: 4
                                        border.width: cameraRowSelected ? 1 : 0
                                        border.color: "#00f5d4"
                                        
                                        property var parentRecorder: recorderGroup.recorderObj
                                        property bool cameraRowSelected: playbackWindow.smartSelectionKey === ("cam:" + parentRecorder.ip + ":" + modelData.channelId)
                                        
                                        MouseArea {
                                            id: itemMouseArea
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                playbackWindow.selectCameraForSearch(parentRecorder, modelData)
                                            }
                                        }
                                        
                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.margins: 4
                                            spacing: 8
                                            
                                            // Thumbnail wrapper
                                            Rectangle {
                                                width: 96
                                                height: 54
                                                color: "#05080c"
                                                radius: 3
                                                clip: true
                                                
                                                Image {
                                                    anchors.fill: parent
                                                    source: "image://thumbnail/" + parentRecorder.ip + "_" + modelData.channelId
                                                    fillMode: Image.PreserveAspectCrop
                                                    opacity: status === Image.Ready ? 1.0 : 0.2
                                                }
                                                
                                                Rectangle {
                                                    anchors.fill: parent
                                                    color: "#3300f5d4"
                                                    visible: isCameraInGrid(parentRecorder.ip, modelData.channelId)
                                                    border.color: "#00f5d4"
                                                    border.width: 1
                                                    radius: 3
                                                }
                                            }
                                            
                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2
                                                                                   Text {
                                                     text: modelData.customName || modelData.name || ("Kamera " + modelData.channelId)
                                                     color: isCameraInGrid(parentRecorder.ip, modelData.channelId) ? "#00f5d4" : "white"
                                                     font.pixelSize: 11
                                                     font.bold: isCameraInGrid(parentRecorder.ip, modelData.channelId)
                                                     wrapMode: Text.Wrap
                                                     maximumLineCount: 2
                                                     elide: Text.ElideRight
                                                     Layout.fillWidth: true
                                                 }
                                                 
                                                 Text {
                                                     text: "CH " + (modelData.channelId < 10 ? "0" + modelData.channelId : modelData.channelId)
                                                     color: "#8898a6"
                                                     font.pixelSize: 9
                                                 }
                                             }

                                             // Dedicated "+" button to add camera to selected viewport in the grid
                                             Rectangle {
                                                 id: addButton
                                                 width: 24
                                                 height: 24
                                                 radius: 12
                                                 color: addButtonMouseArea.pressed ? "#00806f" : (addButtonMouseArea.containsMouse ? "#00bfa5" : "#00f5d4")
                                                 border.color: color
                                                 border.width: 1
                                                 Layout.alignment: Qt.AlignVCenter
                                                 Layout.rightMargin: 6

                                                 Text {
                                                     text: "+"
                                                     color: "#121214"
                                                     font.pixelSize: 14
                                                     font.bold: true
                                                     anchors.centerIn: parent
                                                     anchors.verticalCenterOffset: -1 // Visually center the plus character
                                                 }

                                                 MouseArea {
                                                     id: addButtonMouseArea
                                                     anchors.fill: parent
                                                     hoverEnabled: true
                                                     cursorShape: Qt.PointingHandCursor
                                                     onClicked: {
                                                         playbackWindow.selectCameraForSearch(parentRecorder, modelData)
                                                         addCameraToGrid(parentRecorder, modelData);
                                                     }
                                                 }               
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // Right Area: Grid of Players & Controls
        Item {
            id: rightArea
            Layout.fillWidth: true
            Layout.fillHeight: true

            // Video Grid Area
            Rectangle {
                id: videoGridWrapper
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Math.max(0, rightArea.height - bottomPanel.y)
                color: "black"
                
                Item {
                    id: videoContainer
                    anchors.fill: parent
                    clip: true

                    GridLayout {
                        id: playerGrid
                        anchors.fill: parent
                        anchors.margins: 4
                        columns: gridLayoutColumns
                        rows: gridLayoutRows
                        rowSpacing: 4
                        columnSpacing: 4
                        
                        Repeater {
                            id: gridRepeater
                            model: activePlayersList
                            
                            delegate: Rectangle {
                                id: tileContainer
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                color: "black"
                                border.color: (index === selectedPlayerIndex) ? "#00f5d4" : "#1c242c"
                                border.width: 1
                                z: fullScreen ? 100 : 1
                                
                                property alias playerInstance: playerItem
                                property bool isSelected: index === selectedPlayerIndex
                                property bool userMuted: false
                                readonly property bool isAudible: {
                                    if (typeof generalSettings !== "undefined" && generalSettings.disableAudio) {
                                        return false;
                                    }
                                    // Jeśli jest powiększenie pełnoekranowe, dźwięk ma tylko powiększona kamera
                                    if (fullScreenPlayerIndex !== -1) {
                                        return fullScreen;
                                    }
                                    // Jeśli jesteśmy w siatce 1x1, jedyna kamera automatycznie odtwarza dźwięk i sterowanie głośnością
                                    if (gridLayoutColumns === 1 && gridLayoutRows === 1) {
                                        return true;
                                    }
                                    // Jeśli siatka jest większa (np. 2x2), dźwięk odtwarza i sterowanie ma tylko aktualnie zaznaczona kamera
                                    return isSelected;
                                }
                                
                                property bool isOneToOne: false
                                property real oneToOneX: 0
                                property real oneToOneY: 0
                                property bool isZoomed: false
                                property bool isZoomSelectionMode: false
                                property real zoomX: 0
                                property real zoomY: 0
                                property real zoomWidth: 1.0
                                property real zoomHeight: 1.0
                                property bool fullScreen: index === fullScreenPlayerIndex && modelData !== null
                                // The picture ends at the timeline, so the controls sit on the picture.
                                readonly property real bottomOverlap: 0

                                onIsOneToOneChanged: {
                                    if (isOneToOne) {
                                        var videoW = (playerItem && playerItem.videoWidth > 0) ? playerItem.videoWidth : videoWrapper.width;
                                        var videoH = (playerItem && playerItem.videoHeight > 0) ? playerItem.videoHeight : videoWrapper.height;
                                        oneToOneX = Math.min(0, (videoWrapper.width - videoW) / 2);
                                        oneToOneY = Math.min(0, (videoWrapper.height - videoH) / 2);
                                    } else {
                                        oneToOneX = 0;
                                        oneToOneY = 0;
                                    }
                                }

                                Item {
                                    id: tileContent
                                    width: parent.width
                                    height: parent.height

                                    states: [
                                        State {
                                            name: "fullScreen"
                                            when: tileContainer.fullScreen

                                            PropertyChanges {
                                                target: tileContent
                                                x: -tileContainer.x
                                                y: -tileContainer.y
                                                width: playerGrid.width
                                                height: playerGrid.height
                                                z: 100
                                            }
                                        }
                                    ]

                                    transitions: [
                                        Transition {
                                            enabled: typeof rootWindow !== "undefined" && rootWindow.viewSettings ? !rootWindow.viewSettings.disableViewportZoomAnimation : true
                                            ParallelAnimation {
                                                PropertyAnimation {
                                                    properties: "x, y, width, height"
                                                    easing.type: Easing.OutQuad
                                                    duration: 200
                                                }
                                            }
                                        }
                                    ]
                                
                                MouseArea {
                                    anchors.fill: parent
                                    enabled: !tileContainer.isZoomSelectionMode
                                    onClicked: {
                                        selectedPlayerIndex = index;
                                    }
                                    onDoubleClicked: {
                                        selectedPlayerIndex = index;
                                        if (modelData !== null) {
                                            if (fullScreenPlayerIndex === index) {
                                                fullScreenPlayerIndex = -1;
                                            } else {
                                                fullScreenPlayerIndex = index;
                                            }
                                        }
                                    }
                                }
                                
                                Item {
                                    id: videoWrapper
                                    anchors.fill: parent
                                    anchors.margins: 1
                                    clip: true
                                    visible: modelData !== null
                                    
                                    HikvisionArchivePlayer {
                                        id: playerItem
                                        onVideoSizeChanged: playbackWindow.noteArchivePicture(videoWidth, videoHeight)
                                        x: tileContainer.isOneToOne ? tileContainer.oneToOneX : (tileContainer.isZoomed ? -tileContainer.zoomX * width : 0)
                                        y: tileContainer.isOneToOne ? tileContainer.oneToOneY : (tileContainer.isZoomed ? -tileContainer.zoomY * height : 0)
                                        width: tileContainer.isOneToOne ? ((playerItem.videoWidth > 0) ? playerItem.videoWidth : videoWrapper.width) : (videoWrapper.width / Math.max(0.001, tileContainer.zoomWidth))
                                        height: tileContainer.isOneToOne ? ((playerItem.videoHeight > 0) ? playerItem.videoHeight : videoWrapper.height) : (videoWrapper.height / Math.max(0.001, tileContainer.zoomHeight))
                                        recorderIp: modelData ? modelData.ip : ""
                                        username: modelData ? modelData.username : ""
                                        password: modelData ? modelData.password : ""
                                        channelId: modelData ? modelData.channelId : 1
                                        port: modelData ? (modelData.port || 8000) : 8000
                                        showVcaOverlay: (typeof generalSettings === "undefined") || generalSettings.showPlaybackVcaOverlay
                                        muted: !tileContainer.isAudible || tileContainer.userMuted
                                        volume: (typeof generalSettings === "undefined") ? 0.1 : generalSettings.archiveVolume
                                         playerStatusMessage: {
                                              if (!modelData || recorderIp === "") {
                                                  return "";
                                              }
                                              if (playbackWindow.camerasWithoutStorage[recorderIp] === true)
                                                  return qsTr("No SD card or remote storage.")
                                              var seekKey = recorderIp + "_" + channelId;
                                              if (playbackWindow.pendingInitialSeek[seekKey] === true) {
                                                  return qsTr("LNG_00161");
                                              }
                                              var cacheKey = recorderIp + "_" + channelId + "_" + getDateKey(currentDate);
                                              var cached = rootWindow.playbackSegmentsCache[cacheKey];
                                              var stillFetching = playbackWindow.activePlayersFetching[cacheKey] === true
                                                  || (cached === undefined && playbackWindow.daySearchFailed[cacheKey] !== true);
                                              if (stillFetching) {
                                                  return qsTr("LNG_00160");
                                              }
                                              var segments = cached || [];
                                              for (var i = 0; i < segments.length; i++) {
                                                  if (playheadTimeMs >= segments[i].startTime && playheadTimeMs <= segments[i].endTime) {
                                                      return qsTr("LNG_00159");
                                                  }
                                              }
                                              if (playbackWindow.daySearchFailed[cacheKey] === true)
                                                  return qsTr("The timeline could not be read.");
                                              return qsTr("LNG_00158");
                                          }
                                        
                                        property string lastPlayedKey: ""
                                         
                                         function forcePlayAtTime(targetTime) {
                                             if (!modelData || recorderIp === "" || username === "" || password === "") {
                                                 return;
                                             }
                                             if (playbackWindow.camerasWithoutStorage[recorderIp] === true)
                                                 return;
                                             var currentKey = recorderIp + ":" + port + ":" + channelId;
                                             lastPlayedKey = currentKey;
                                             playerItem.playAtTime(targetTime);
                                             playerItem.setPlaybackSpeed(playbackSpeed);
                                         }
                                         
                                         function checkAndPlay() {
                                             if (!modelData || recorderIp === "" || username === "" || password === "") {
                                                 return;
                                             }
                                             if (playbackWindow.camerasWithoutStorage[recorderIp] === true)
                                                 return;
                                             var seekKey = recorderIp + "_" + channelId;
                                             if (pendingInitialSeek[seekKey] === true) {
                                                 // Don't play yet, wait until initial seek is resolved!
                                                 return;
                                             }
                                             var currentKey = recorderIp + ":" + port + ":" + channelId;
                                             if (lastPlayedKey === currentKey) {
                                                 return;
                                             }
                                             lastPlayedKey = currentKey;
                                             
                                             var targetTime = new Date(playheadTimeMs)
                                             playerItem.playAtTime(targetTime)
                                             playerItem.setPlaybackSpeed(playbackSpeed)
                                         }
                                        
                                        onRecorderIpChanged: Qt.callLater(checkAndPlay)
                                        onUsernameChanged: Qt.callLater(checkAndPlay)
                                        onPasswordChanged: Qt.callLater(checkAndPlay)
                                        onPortChanged: Qt.callLater(checkAndPlay)
                                        onChannelIdChanged: Qt.callLater(checkAndPlay)
                                        
                                        onVideoWidthChanged: {
                                            if (tileContainer.isOneToOne) {
                                                tileContainer.oneToOneX = Math.min(0, (videoWrapper.width - playerItem.videoWidth) / 2);
                                            }
                                        }
                                        onVideoHeightChanged: {
                                            if (tileContainer.isOneToOne) {
                                                tileContainer.oneToOneY = Math.min(0, (videoWrapper.height - playerItem.videoHeight) / 2);
                                            }
                                        }
                                        
                                        Component.onCompleted: {
                                            Qt.callLater(checkAndPlay);
                                        }
                                        
                                        onPlayingChanged: {
                                            if (isSelected) {
                                                playbackWindow.isPlaying = playerItem.isPlaying
                                            }
                                        }
                                    }

                                    // Zoom MouseArea
                                    MouseArea {
                                        id: zoomMouseArea
                                        anchors.fill: parent
                                        enabled: tileContainer.isZoomSelectionMode
                                        hoverEnabled: true
                                        cursorShape: Qt.CrossCursor

                                        property real startX: 0
                                        property real startY: 0
                                        property real currentX: 0
                                        property real currentY: 0
                                        property bool isDragging: false

                                        onPressed: {
                                            startX = mouse.x;
                                            startY = mouse.y;
                                            currentX = mouse.x;
                                            currentY = mouse.y;
                                            isDragging = true;
                                        }

                                        onPositionChanged: {
                                            if (isDragging) {
                                                var mx = Math.max(0, Math.min(mouse.x, parent.width));
                                                var my = Math.max(0, Math.min(mouse.y, parent.height));

                                                if (mouse.modifiers & Qt.ShiftModifier && parent.height > 0) {
                                                    var dx = mx - startX;
                                                    var dy = my - startY;
                                                    var w = Math.abs(dx);
                                                    var h = Math.abs(dy);
                                                    var ratio = parent.width / parent.height;

                                                    if (h > 0) {
                                                        if (w / ratio > h) {
                                                            h = w / ratio;
                                                        } else {
                                                            w = h * ratio;
                                                        }

                                                        var targetX = startX + (dx >= 0 ? w : -w);
                                                        var targetY = startY + (dy >= 0 ? h : -h);

                                                        if (targetX < 0 || targetX > parent.width || targetY < 0 || targetY > parent.height) {
                                                            var maxW = dx >= 0 ? parent.width - startX : startX;
                                                            var maxH = dy >= 0 ? parent.height - startY : startY;

                                                            var scaleX = w > 0 ? maxW / w : 1.0;
                                                            var scaleY = h > 0 ? maxH / h : 1.0;
                                                            var scale = Math.min(scaleX, scaleY);

                                                            w *= scale;
                                                            h *= scale;
                                                            targetX = startX + (dx >= 0 ? w : -w);
                                                            targetY = startY + (dy >= 0 ? h : -h);
                                                        }

                                                        mx = targetX;
                                                        my = targetY;
                                                    }
                                                }
                                                currentX = mx;
                                                currentY = my;
                                            }
                                        }

                                        onReleased: {
                                            if (isDragging) {
                                                isDragging = false;
                                                var x1 = Math.min(startX, currentX);
                                                var y1 = Math.min(startY, currentY);
                                                var w = Math.abs(startX - currentX);
                                                var h = Math.abs(startY - currentY);

                                                if (w > 10 && h > 10) {
                                                    tileContainer.zoomX = x1 / parent.width;
                                                    tileContainer.zoomY = y1 / parent.height;
                                                    tileContainer.zoomWidth = w / parent.width;
                                                    tileContainer.zoomHeight = h / parent.height;
                                                    tileContainer.isZoomed = true;
                                                }
                                                tileContainer.isZoomSelectionMode = false;
                                            }
                                        }
                                    }

                                    // Selection rectangle
                                    Rectangle {
                                        id: selectionRect
                                        visible: zoomMouseArea.isDragging
                                        x: Math.min(zoomMouseArea.startX, zoomMouseArea.currentX)
                                        y: Math.min(zoomMouseArea.startY, zoomMouseArea.currentY)
                                        width: Math.abs(zoomMouseArea.startX - zoomMouseArea.currentX)
                                        height: Math.abs(zoomMouseArea.startY - zoomMouseArea.currentY)
                                        color: "#33ff4500"
                                        border.color: "#ff4500"
                                        border.width: 1
                                    }

                                    // Middle-drag MouseArea for panning in 1:1 mode and zoom mode
                                    MouseArea {
                                        id: middleDragMouseArea
                                        anchors.fill: parent
                                        acceptedButtons: Qt.MiddleButton
                                        enabled: tileContainer.isOneToOne || tileContainer.isZoomed
                                        cursorShape: containsPress ? Qt.ClosedHandCursor : Qt.OpenHandCursor

                                        property real lastX: 0
                                        property real lastY: 0

                                        onPressed: {
                                            lastX = mouse.x;
                                            lastY = mouse.y;
                                        }

                                        onPositionChanged: {
                                            if (pressed) {
                                                var dx = mouse.x - lastX;
                                                var dy = mouse.y - lastY;

                                                if (tileContainer.isOneToOne) {
                                                    var videoW = playerItem.videoWidth > 0 ? playerItem.videoWidth : videoWrapper.width;
                                                    var videoH = playerItem.videoHeight > 0 ? playerItem.videoHeight : videoWrapper.height;

                                                    tileContainer.oneToOneX = Math.min(0, Math.max(videoWrapper.width - videoW, tileContainer.oneToOneX + dx));
                                                    tileContainer.oneToOneY = Math.min(0, Math.max(videoWrapper.height - videoH, tileContainer.oneToOneY + dy));
                                                } else if (tileContainer.isZoomed && parent.width > 0 && parent.height > 0) {
                                                    var dZoomX = (dx / parent.width) * tileContainer.zoomWidth;
                                                    var dZoomY = (dy / parent.height) * tileContainer.zoomHeight;

                                                    tileContainer.zoomX = Math.max(0, Math.min(1.0 - tileContainer.zoomWidth, tileContainer.zoomX - dZoomX));
                                                    tileContainer.zoomY = Math.max(0, Math.min(1.0 - tileContainer.zoomHeight, tileContainer.zoomY - dZoomY));
                                                }

                                                lastX = mouse.x;
                                                lastY = mouse.y;
                                            }
                                        }
                                    }

                                    // The magnifying glass and an existing box zoom take the wheel. The point
                                    // under the pointer stays put. The tool stays on, so a box can still be drawn.
                                    MouseArea {
                                        id: zoomWheelMouseArea
                                        anchors.fill: parent
                                        acceptedButtons: Qt.NoButton
                                        enabled: (tileContainer.isZoomSelectionMode || tileContainer.isZoomed) && !tileContainer.isOneToOne
                                        onWheel: {
                                            if (parent.width <= 0 || parent.height <= 0 || wheel.angleDelta.y === 0) {
                                                wheel.accepted = true;
                                                return;
                                            }
                                            var u = Math.max(0, Math.min(1, wheel.x / parent.width));
                                            var v = Math.max(0, Math.min(1, wheel.y / parent.height));
                                            var curW = tileContainer.isZoomed ? tileContainer.zoomWidth : 1;
                                            var curH = tileContainer.isZoomed ? tileContainer.zoomHeight : 1;
                                            var curX = tileContainer.isZoomed ? tileContainer.zoomX : 0;
                                            var curY = tileContainer.isZoomed ? tileContainer.zoomY : 0;
                                            var factor = Math.pow(0.75, wheel.angleDelta.y / 120);
                                            var newW = Math.max(0.05, Math.min(1, curW * factor));
                                            var newH = Math.max(0.05, Math.min(1, curH * factor));
                                            if (newW >= 0.999 && newH >= 0.999) {
                                                if (tileContainer.isZoomed) {
                                                    tileContainer.isZoomed = false;
                                                    tileContainer.zoomX = 0;
                                                    tileContainer.zoomY = 0;
                                                    tileContainer.zoomWidth = 1.0;
                                                    tileContainer.zoomHeight = 1.0;
                                                }
                                            } else {
                                                var vx = curX + u * curW;
                                                var vy = curY + v * curH;
                                                tileContainer.zoomWidth = newW;
                                                tileContainer.zoomHeight = newH;
                                                tileContainer.zoomX = Math.max(0, Math.min(1 - newW, vx - u * newW));
                                                tileContainer.zoomY = Math.max(0, Math.min(1 - newH, vy - v * newH));
                                                tileContainer.isZoomed = true;
                                            }
                                            wheel.accepted = true;
                                        }
                                    }

                                    Item {
                                        id: playerHoverArea
                                        property bool isHovered: false
                                        function updateHoverState() {
                                             isHovered = playerHoverAreaMouseArea.containsMouse ||
                                                         snapshotMouseAreaBtn.containsMouse ||
                                                         oneToOneMouseAreaBtn.containsMouse ||
                                                         zoomMouseAreaBtn.containsMouse ||
                                                         fullScreenMouseAreaBtn.containsMouse ||
                                                         closeViewportMouseAreaBtn.containsMouse ||
                                                         (volumeControl.visible && (muteMouseArea.containsMouse || sliderMouseArea.containsMouse || maxVolMouseArea.containsMouse || volumeSlider.pressed));
                                         }
                                        Component.onCompleted: updateHoverState()
                                        Connections {
                                            target: playerHoverAreaMouseArea
                                            function onContainsMouseChanged() { playerHoverArea.updateHoverState() }
                                        }
                                        Connections {
                                            target: snapshotMouseAreaBtn
                                            function onContainsMouseChanged() { playerHoverArea.updateHoverState() }
                                        }
                                        Connections {
                                            target: oneToOneMouseAreaBtn
                                            function onContainsMouseChanged() { playerHoverArea.updateHoverState() }
                                        }
                                        Connections {
                                            target: zoomMouseAreaBtn
                                            function onContainsMouseChanged() { playerHoverArea.updateHoverState() }
                                        }
                                        Connections {
                                            target: fullScreenMouseAreaBtn
                                            function onContainsMouseChanged() { playerHoverArea.updateHoverState() }
                                        }
                                        Connections {
                                            target: closeViewportMouseAreaBtn
                                            function onContainsMouseChanged() { playerHoverArea.updateHoverState() }
                                        }
                                        Connections {
                                            target: tileContainer
                                            function onVisibleChanged() { playerHoverArea.updateHoverState() }
                                        }
                                        Connections {
                                            target: muteMouseArea
                                            function onContainsMouseChanged() { playerHoverArea.updateHoverState() }
                                        }
                                        Connections {
                                            target: sliderMouseArea
                                            function onContainsMouseChanged() { playerHoverArea.updateHoverState() }
                                        }
                                        Connections {
                                            target: maxVolMouseArea
                                            function onContainsMouseChanged() { playerHoverArea.updateHoverState() }
                                        }
                                        Connections {
                                            target: volumeSlider
                                            function onPressedChanged() { playerHoverArea.updateHoverState() }
                                        }
                                    }

                                    MouseArea {
                                        id: playerHoverAreaMouseArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        acceptedButtons: Qt.NoButton
                                    }

                                    // Controls overlay on the bottom right
                                    Row {
                                        anchors {
                                             right: parent.right
                                             bottom: parent.bottom
                                             rightMargin: 6
                                             bottomMargin: bottomOverlap + 6
                                         }
                                        spacing: 6
                                        z: 10
                                        visible: modelData !== null

                                        Row {
                                            id: volumeControl
                                            spacing: 4
                                            visible: tileContainer.isAudible

                                            Control {
                                                id: muteButton
                                                implicitWidth: 24
                                                implicitHeight: 24
                                                padding: 5

                                                background: Rectangle {
                                                    radius: 12
                                                    color: muteMouseArea.pressed ? "#4a5560" : (muteMouseArea.containsMouse ? "#3a4550" : "#cc121214")
                                                    border.color: (muteMouseArea.containsMouse || muteMouseArea.pressed) ? "#cc8898a6" : "#802a3540"
                                                    border.width: 1
                                                }

                                                contentItem: Image {
                                                    sourceSize: Qt.size(32, 32)
                                                    fillMode: Image.PreserveAspectFit
                                                    source: tileContainer.userMuted
                                                        ? "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ff3333' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><polygon points='11 5 6 9 2 9 2 15 6 15 11 19 11 5'></polygon><line x1='23' y1='9' x2='17' y2='15'></line><line x1='17' y1='9' x2='23' y2='15'></line></svg>"
                                                        : "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ff4500' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><polygon points='11 5 6 9 2 9 2 15 6 15 11 19 11 5'></polygon><path d='M15.54 8.46a5 5 0 0 1 0 7.07'></path></svg>"
                                                }

                                                MouseArea {
                                                    id: muteMouseArea
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: {
                                                        if (tileContainer.userMuted) {
                                                            tileContainer.userMuted = false;
                                                            if (typeof generalSettings !== "undefined" && !(generalSettings.archiveVolume > 0))
                                                                generalSettings.archiveVolume = 0.1;
                                                        } else {
                                                            tileContainer.userMuted = true;
                                                        }
                                                    }
                                                }

                                                ToolTip.delay: 500
                                                ToolTip.timeout: 5000
                                                ToolTip.visible: muteMouseArea.containsMouse
                                                ToolTip.text: tileContainer.userMuted ? qsTr("Sound on") : qsTr("Mute")
                                            }

                                            Slider {
                                                id: volumeSlider
                                                width: 110
                                                height: 24
                                                padding: 0
                                                from: 0.0
                                                to: 1.0
                                                value: (typeof generalSettings === "undefined") ? 0.1 : generalSettings.archiveVolume
                                                onMoved: {
                                                    if (typeof generalSettings !== "undefined")
                                                        generalSettings.archiveVolume = value;
                                                    tileContainer.userMuted = !(value > 0);
                                                }

                                                background: Rectangle {
                                                    x: volumeSlider.leftPadding
                                                    y: volumeSlider.topPadding + volumeSlider.availableHeight / 2 - height / 2
                                                    implicitWidth: 110
                                                    implicitHeight: 4
                                                    width: volumeSlider.availableWidth
                                                    height: implicitHeight
                                                    radius: 2
                                                    color: "#1c242c"

                                                    Rectangle {
                                                        width: volumeSlider.visualPosition * parent.width
                                                        height: parent.height
                                                        color: "#ff4500"
                                                        radius: 2
                                                        layer.enabled: true
                                                        layer.effect: Glow {
                                                            radius: 4
                                                            samples: 8
                                                            color: "#ff4500"
                                                            transparentBorder: true
                                                        }
                                                    }
                                                }

                                                handle: Rectangle {
                                                    x: volumeSlider.leftPadding + volumeSlider.visualPosition * (volumeSlider.availableWidth - width)
                                                    y: volumeSlider.topPadding + volumeSlider.availableHeight / 2 - height / 2
                                                    implicitWidth: 12
                                                    implicitHeight: 12
                                                    radius: 6
                                                    color: volumeSlider.pressed ? "#ff9a00" : (sliderMouseArea.containsMouse ? "#ffaa00" : "#ff7a00")
                                                    border.color: "#ffffff"
                                                    border.width: volumeSlider.pressed ? 2 : 1
                                                }

                                                MouseArea {
                                                    id: sliderMouseArea
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    acceptedButtons: Qt.NoButton
                                                }
                                            }

                                            Control {
                                                id: maxVolButton
                                                implicitWidth: 24
                                                implicitHeight: 24
                                                padding: 5

                                                background: Rectangle {
                                                    radius: 12
                                                    color: maxVolMouseArea.pressed ? "#4a5560" : (maxVolMouseArea.containsMouse ? "#3a4550" : "#cc121214")
                                                    border.color: (maxVolMouseArea.containsMouse || maxVolMouseArea.pressed) ? "#cc8898a6" : "#802a3540"
                                                    border.width: 1
                                                }

                                                contentItem: Image {
                                                    sourceSize: Qt.size(32, 32)
                                                    fillMode: Image.PreserveAspectFit
                                                    source: "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ff4500' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><polygon points='11 5 6 9 2 9 2 15 6 15 11 19 11 5'></polygon><path d='M19.07 4.93a10 10 0 0 1 0 14.14M15.54 8.46a5 5 0 0 1 0 7.07'></path></svg>"
                                                }

                                                MouseArea {
                                                    id: maxVolMouseArea
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: {
                                                        tileContainer.userMuted = false;
                                                        if (typeof generalSettings !== "undefined")
                                                            generalSettings.archiveVolume = 1.0;
                                                    }
                                                }

                                                ToolTip.delay: 500
                                                ToolTip.timeout: 5000
                                                ToolTip.visible: maxVolMouseArea.containsMouse
                                                ToolTip.text: qsTr("LNG_00157")
                                            }
                                        }

                                        Control {
                                             id: snapshotBadge

                                             property bool isSavingSnapshot: false

                                             Timer {
                                                 id: snapshotBadgeTimer
                                                 interval: 1000
                                                 onTriggered: snapshotBadge.isSavingSnapshot = false
                                             }

                                             implicitWidth: 24
                                             implicitHeight: 24
                                             padding: 5

                                             background: Rectangle {
                                                 radius: 12
                                                 color: snapshotBadge.isSavingSnapshot ?
                                                     (snapshotMouseAreaBtn.pressed ? "#44ff7a00" : (snapshotMouseAreaBtn.containsMouse ? "#33ff7a00" : "#22ff7a00")) :
                                                     (snapshotMouseAreaBtn.pressed ? "#4a5560" : (snapshotMouseAreaBtn.containsMouse ? "#3a4550" : "#cc121214"))
                                                 border.color: snapshotBadge.isSavingSnapshot ?
                                                     "#ccff7a00" :
                                                     ((snapshotMouseAreaBtn.containsMouse || snapshotMouseAreaBtn.pressed) ? "#cc8898a6" : "#802a3540")
                                                 border.width: 1
                                             }

                                             contentItem: Image {
                                                 sourceSize: Qt.size(32, 32)
                                                 fillMode: Image.PreserveAspectFit
                                                 source: snapshotBadge.isSavingSnapshot ?
                                                     "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ff7a00' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M23 19a2 2 0 0 1-2 2H3a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h4l2-3h6l2 3h4a2 2 0 0 1 2 2z'></path><circle cx='12' cy='13' r='4'></circle></svg>" :
                                                     (snapshotMouseAreaBtn.containsMouse ?
                                                         "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ff4500' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M23 19a2 2 0 0 1-2 2H3a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h4l2-3h6l2 3h4a2 2 0 0 1 2 2z'></path><circle cx='12' cy='13' r='4'></circle></svg>" :
                                                         "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ffffff' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M23 19a2 2 0 0 1-2 2H3a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h4l2-3h6l2 3h4a2 2 0 0 1 2 2z'></path><circle cx='12' cy='13' r='4'></circle></svg>")
                                             }

                                            MouseArea {
                                                id: snapshotMouseAreaBtn
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                function saveSnapshot(zoomedOnly) {
                                                    // Name the file after the camera/NVR time of the frame shown,
                                                    // falling back to the NVR timeline position (never the PC clock).
                                                    var frameMs = playerItem.currentFrameTimeMs();
                                                    var stamp = frameMs > 0 ? new Date(frameMs) : (playheadTimeMs > 0 ? new Date(playheadTimeMs) : new Date());
                                                    var nativeWidth = playerItem.videoWidth > 0 ? playerItem.videoWidth : 1920;
                                                    var nativeHeight = playerItem.videoHeight > 0 ? playerItem.videoHeight : 1080;
                                                    var path = Utils.snapshotSavePath(
                                                        modelData ? modelData.recorderName : "",
                                                        modelData ? modelData.channelId : "",
                                                        modelData ? modelData.cameraName : "Camera",
                                                        stamp);
                                                    if (zoomedOnly) {
                                                        path = path.replace(/(\.[^.\/]+)$/, "_zoomed$1");
                                                    }

                                                    snapshotBadge.isSavingSnapshot = true;
                                                    snapshotBadgeTimer.restart();

                                                    if (zoomedOnly) {
                                                        // Save the zoomed view exactly as it is shown on screen.
                                                        var gain = Math.max(1, Math.min(4, (playerItem.videoWidth * tileContainer.zoomWidth) / Math.max(1, videoWrapper.width)));
                                                        videoWrapper.grabToImage(function(result) {
                                                            if (result.saveToFile(path)) {
                                                                console.log("Saved zoomed snapshot to", path);
                                                                showSnapshotSaved(path);
                                                            } else {
                                                                console.log("Failed to save zoomed snapshot");
                                                            }
                                                        }, Qt.size(Math.round(videoWrapper.width * gain), Math.round(videoWrapper.height * gain)));
                                                        return;
                                                    }

                                                    var saved = playerItem.saveCurrentFrame(path);
                                                    if (saved) {
                                                        console.log("Saved full frame snapshot directly to", path);
                                                        showSnapshotSaved(path);
                                                    } else {
                                                        console.log("Failed saving frame directly, falling back to grabToImage");
                                                        playerItem.grabToImage(function(result) {
                                                            result.saveToFile(path);
                                                            console.log("Saved snapshot (viewport fallback) to", path);
                                                            showSnapshotSaved(path);
                                                        }, Qt.size(nativeWidth, nativeHeight));
                                                    }
                                                }

                                                onClicked: {
                                                    // Zoomed: let the user pick the full or the zoomed image.
                                                    if (tileContainer.isZoomed) {
                                                        snapshotChoiceMenu.popup();
                                                    } else {
                                                        saveSnapshot(false);
                                                    }
                                                }

                                                Menu {
                                                    id: snapshotChoiceMenu
                                                    MenuItem {
                                                        text: qsTr("Save full image")
                                                        onTriggered: snapshotMouseAreaBtn.saveSnapshot(false)
                                                    }
                                                    MenuItem {
                                                        text: qsTr("Save zoomed view")
                                                        onTriggered: snapshotMouseAreaBtn.saveSnapshot(true)
                                                    }
                                                }
                                            }

                                            ToolTip.delay: 500
                                            ToolTip.timeout: 5000
                                            ToolTip.visible: snapshotMouseAreaBtn.containsMouse
                                            ToolTip.text: qsTr("LNG_00156")
                                        }

                                        Control {
                                            id: vcaBadge
                                            readonly property bool vcaOn: (typeof generalSettings === "undefined") || generalSettings.showPlaybackVcaOverlay
                                            implicitWidth: 24
                                            implicitHeight: 24
                                            padding: 5

                                            background: Rectangle {
                                                radius: 12
                                                color: vcaBadge.vcaOn ?
                                                    (vcaMouseAreaBtn.pressed ? "#44ff4500" : (vcaMouseAreaBtn.containsMouse ? "#33ff4500" : "#22ff4500")) :
                                                    (vcaMouseAreaBtn.pressed ? "#4a5560" : (vcaMouseAreaBtn.containsMouse ? "#3a4550" : "#cc121214"))
                                                border.color: vcaBadge.vcaOn ?
                                                    "#ccff4500" :
                                                    ((vcaMouseAreaBtn.containsMouse || vcaMouseAreaBtn.pressed) ? "#cc8898a6" : "#802a3540")
                                                border.width: 1
                                            }

                                            // A target box inside a rule zone
                                            contentItem: Image {
                                                sourceSize: Qt.size(32, 32)
                                                fillMode: Image.PreserveAspectFit
                                                source: (vcaBadge.vcaOn || vcaMouseAreaBtn.containsMouse) ?
                                                    "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ff4500' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><polygon points='2 6 22 3 22 21 2 21'></polygon><rect x='8' y='9' width='6' height='9'></rect></svg>" :
                                                    "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ffffff' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><polygon points='2 6 22 3 22 21 2 21'></polygon><rect x='8' y='9' width='6' height='9'></rect></svg>"
                                            }

                                            MouseArea {
                                                id: vcaMouseAreaBtn
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: {
                                                    if (typeof generalSettings !== "undefined")
                                                        generalSettings.showPlaybackVcaOverlay = !generalSettings.showPlaybackVcaOverlay;
                                                }
                                            }

                                            ToolTip.delay: 500
                                            ToolTip.timeout: 5000
                                            ToolTip.visible: vcaMouseAreaBtn.containsMouse
                                            ToolTip.text: vcaBadge.vcaOn ? qsTr("Hide smart lines and target boxes") : qsTr("Show smart lines and target boxes")
                                        }

                                        Control {
                                            id: oneToOneBadge
                                            implicitWidth: 24
                                            implicitHeight: 24
                                            padding: 5

                                            background: Rectangle {
                                                radius: 12
                                                color: tileContainer.isOneToOne ?
                                                    (oneToOneMouseAreaBtn.pressed ? "#44ff4500" : (oneToOneMouseAreaBtn.containsMouse ? "#33ff4500" : "#22ff4500")) :
                                                    (oneToOneMouseAreaBtn.pressed ? "#4a5560" : (oneToOneMouseAreaBtn.containsMouse ? "#3a4550" : "#cc121214"))
                                                border.color: tileContainer.isOneToOne ?
                                                    "#ccff4500" :
                                                    ((oneToOneMouseAreaBtn.containsMouse || oneToOneMouseAreaBtn.pressed) ? "#cc8898a6" : "#802a3540")
                                                border.width: 1
                                            }

                                            contentItem: Image {
                                                sourceSize: Qt.size(32, 32)
                                                fillMode: Image.PreserveAspectFit
                                                source: (tileContainer.isOneToOne || oneToOneMouseAreaBtn.containsMouse) ?
                                                    "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ff4500' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M6 8.5L8 7v10M16 8.5L18 7v10'></path><circle cx='12' cy='10' r='1' fill='%23ff4500' stroke='none'></circle><circle cx='12' cy='14' r='1' fill='%23ff4500' stroke='none'></circle></svg>" :
                                                    "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ffffff' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M6 8.5L8 7v10M16 8.5L18 7v10'></path><circle cx='12' cy='10' r='1' fill='%23ffffff' stroke='none'></circle><circle cx='12' cy='14' r='1' fill='%23ffffff' stroke='none'></circle></svg>"
                                            }

                                            MouseArea {
                                                id: oneToOneMouseAreaBtn
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: {
                                                    tileContainer.isOneToOne = !tileContainer.isOneToOne;
                                                }
                                            }

                                            ToolTip.delay: 500
                                            ToolTip.timeout: 5000
                                            ToolTip.visible: oneToOneMouseAreaBtn.containsMouse
                                            ToolTip.text: tileContainer.isOneToOne ? qsTr("LNG_00155") : qsTr("LNG_00154")
                                        }

                                        Control {
                                            id: zoomBadge
                                            implicitWidth: 24
                                            implicitHeight: 24
                                            padding: 5

                                            background: Rectangle {
                                                radius: 12
                                                color: tileContainer.isZoomed ?
                                                    (zoomMouseAreaBtn.pressed ? "#44ff3333" : (zoomMouseAreaBtn.containsMouse ? "#33ff3333" : "#22121214")) :
                                                    (tileContainer.isZoomSelectionMode ?
                                                        (zoomMouseAreaBtn.pressed ? "#44ff4500" : (zoomMouseAreaBtn.containsMouse ? "#33ff4500" : "#22ff4500")) :
                                                        (zoomMouseAreaBtn.pressed ? "#4a5560" : (zoomMouseAreaBtn.containsMouse ? "#3a4550" : "#cc121214"))
                                                    )
                                                border.color: tileContainer.isZoomed ?
                                                    (zoomMouseAreaBtn.containsMouse ? "#ccff3333" : "#80ff3333") :
                                                    (tileContainer.isZoomSelectionMode ?
                                                        "#ccff4500" :
                                                        ((zoomMouseAreaBtn.containsMouse || zoomMouseAreaBtn.pressed) ? "#cc8898a6" : "#802a3540")
                                                    )
                                                border.width: 1
                                            }

                                            contentItem: Image {
                                                sourceSize: Qt.size(32, 32)
                                                fillMode: Image.PreserveAspectFit
                                                source: tileContainer.isZoomed ?
                                                    "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ff3333' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='11' cy='11' r='8'></circle><line x1='21' y1='21' x2='16.65' y2='16.65'></line><line x1='8' y1='11' x2='14' y2='11'></line></svg>" :
                                                    ((tileContainer.isZoomSelectionMode || zoomMouseAreaBtn.containsMouse) ?
                                                        "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ff4500' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='11' cy='11' r='8'></circle><line x1='21' y1='21' x2='16.65' y2='16.65'></line><line x1='11' y1='8' x2='11' y2='14'></line><line x1='8' y1='11' x2='14' y2='11'></line></svg>" :
                                                        "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ffffff' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='11' cy='11' r='8'></circle><line x1='21' y1='21' x2='16.65' y2='16.65'></line><line x1='11' y1='8' x2='11' y2='14'></line><line x1='8' y1='11' x2='14' y2='11'></line></svg>"
                                                    )
                                            }

                                            MouseArea {
                                                id: zoomMouseAreaBtn
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: {
                                                    if (tileContainer.isZoomed) {
                                                        tileContainer.isZoomed = false;
                                                        tileContainer.zoomX = 0;
                                                        tileContainer.zoomY = 0;
                                                        tileContainer.zoomWidth = 1.0;
                                                        tileContainer.zoomHeight = 1.0;
                                                        tileContainer.isZoomSelectionMode = false;
                                                    } else {
                                                        tileContainer.isZoomSelectionMode = !tileContainer.isZoomSelectionMode;
                                                    }
                                                }
                                            }

                                            ToolTip.delay: 500
                                            ToolTip.timeout: 5000
                                            ToolTip.visible: zoomMouseAreaBtn.containsMouse
                                            ToolTip.text: tileContainer.isZoomed ? qsTr("LNG_00153") : (tileContainer.isZoomSelectionMode ? qsTr("LNG_00152") : qsTr("LNG_00151"))
                                        }

                                        Control {
                                            id: fullScreenBadge
                                            readonly property bool singleTileGrid: gridLayoutColumns === 1 && gridLayoutRows === 1
                                            readonly property bool badgeActive: singleTileGrid ? playbackWindow.visibility === Window.FullScreen : tileContainer.fullScreen
                                            implicitWidth: 24
                                            implicitHeight: 24
                                            padding: 5

                                            background: Rectangle {
                                                radius: 12
                                                color: fullScreenBadge.badgeActive ?
                                                    (fullScreenMouseAreaBtn.pressed ? "#44ff4500" : (fullScreenMouseAreaBtn.containsMouse ? "#33ff4500" : "#22ff4500")) :
                                                    (fullScreenMouseAreaBtn.pressed ? "#4a5560" : (fullScreenMouseAreaBtn.containsMouse ? "#3a4550" : "#cc121214"))
                                                border.color: fullScreenBadge.badgeActive ?
                                                    "#ccff4500" :
                                                    ((fullScreenMouseAreaBtn.containsMouse || fullScreenMouseAreaBtn.pressed) ? "#cc8898a6" : "#802a3540")
                                                border.width: 1
                                            }

                                            contentItem: Image {
                                                sourceSize: Qt.size(32, 32)
                                                fillMode: Image.PreserveAspectFit
                                                source: fullScreenBadge.badgeActive ?
                                                    "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ff4500' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M4 14h6v6m10-6h-6v6M4 10h6V4m10 6h-6V4'></path></svg>" :
                                                    (fullScreenMouseAreaBtn.containsMouse ?
                                                        "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ff4500' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M8 3H5a2 2 0 0 0-2 2v3m18 0V5a2 2 0 0 0-2-2h-3m0 18h3a2 2 0 0 0 2-2v-3M3 16v3a2 2 0 0 0 2 2h3'></path></svg>" :
                                                        "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ffffff' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M8 3H5a2 2 0 0 0-2 2v3m18 0V5a2 2 0 0 0-2-2h-3m0 18h3a2 2 0 0 0 2-2v-3M3 16v3a2 2 0 0 0 2 2h3'></path></svg>"
                                                    )
                                            }

                                            MouseArea {
                                                id: fullScreenMouseAreaBtn
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: {
                                                    selectedPlayerIndex = index;
                                                    if (fullScreenBadge.singleTileGrid) {
                                                        toggleWindowFullScreen();
                                                    } else if (fullScreenPlayerIndex === index) {
                                                        fullScreenPlayerIndex = -1;
                                                    } else {
                                                        fullScreenPlayerIndex = index;
                                                    }
                                                }
                                            }

                                            ToolTip.delay: 500
                                            ToolTip.timeout: 5000
                                            ToolTip.visible: fullScreenMouseAreaBtn.containsMouse
                                            ToolTip.text: fullScreenBadge.singleTileGrid ? (fullScreenBadge.badgeActive ? qsTr("LNG_00118") : qsTr("LNG_00117")) : (fullScreenBadge.badgeActive ? qsTr("LNG_00150") : qsTr("LNG_00149"))
                                        }

                                        Control {
                                            id: closeViewportBadge
                                            implicitWidth: 24
                                            implicitHeight: 24
                                            padding: 5

                                            background: Rectangle {
                                                radius: 12
                                                color: closeViewportMouseAreaBtn.pressed ? "#44ff3333" : (closeViewportMouseAreaBtn.containsMouse ? "#ccff3333" : "#cc121214")
                                                border.color: closeViewportMouseAreaBtn.containsMouse ? "#ff3333" : "#802a3540"
                                                border.width: 1
                                            }

                                            contentItem: Image {
                                                sourceSize: Qt.size(32, 32)
                                                fillMode: Image.PreserveAspectFit
                                                source: "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ffffff' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><line x1='18' y1='6' x2='6' y2='18'></line><line x1='6' y1='6' x2='18' y2='18'></line></svg>"
                                            }

                                            MouseArea {
                                                id: closeViewportMouseAreaBtn
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: {
                                                    removeCameraFromGrid(index);
                                                }
                                            }

                                            ToolTip.delay: 500
                                            ToolTip.timeout: 5000
                                            ToolTip.visible: closeViewportMouseAreaBtn.containsMouse
                                            ToolTip.text: qsTr("LNG_00148")
                                        }
                                    }
                                }

                                // Premium Empty Viewport Placeholder
                                Rectangle {
                                    id: emptyPlaceholder
                                    anchors.fill: parent
                                    anchors.margins: 1
                                    visible: modelData === null
                                    color: isSelected ? "#11171e" : "#0d131a"
                                    
                                    Rectangle {
                                        anchors.fill: parent
                                        anchors.margins: 8
                                        color: "transparent"
                                        border.color: isSelected ? "#00f5d4" : "#24313c"
                                        border.width: 1
                                        radius: 6
                                    }
                                    
                                    ColumnLayout {
                                        anchors.centerIn: parent
                                        spacing: 12
                                        
                                        Rectangle {
                                            id: placeholderAddButton
                                            width: 36
                                            height: 36
                                            radius: 18
                                            color: "transparent"
                                            border.color: isSelected ? "#ff4500" : "#556b7c"
                                            border.width: 1
                                            Layout.alignment: Qt.AlignHCenter
                                            
                                            Text {
                                                text: "+"
                                                color: isSelected ? "#ff4500" : "#556b7c"
                                                font.pixelSize: 20
                                                font.bold: true
                                                anchors.centerIn: parent
                                                anchors.verticalCenterOffset: -1
                                            }
                                            
                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: {
                                                    selectedPlayerIndex = index;
                                                }
                                            }
                                        }
                                        
                                        Text {
                                            text: qsTr("LNG_00147")
                                            color: isSelected ? "#00f5d4" : "#8898a6"
                                            font.bold: true
                                            font.pixelSize: 12
                                            Layout.alignment: Qt.AlignHCenter
                                        }
                                        
                                        Text {
                                            text: qsTr("LNG_00146")
                                            color: "#556b7c"
                                            font.pixelSize: 10
                                            Layout.alignment: Qt.AlignHCenter
                                            horizontalAlignment: Text.AlignHCenter
                                            wrapMode: Text.WordWrap
                                            Layout.preferredWidth: parent.parent.width - 40
                                        }
                                    }
                                }
                                // Green recording time. Starts at the lower left and can be dragged.
                                Rectangle {
                                    id: timestampBadge
                                    z: 30
                                    visible: modelData !== null
                                    width: timestampText.implicitWidth + 12
                                    height: timestampText.implicitHeight + 6
                                    x: 6
                                    y: 6

                                    property bool userMoved: false
                                    property real placeXFrac: 0
                                    property real placeYFrac: 1

                                    function maxX() {
                                        return Math.max(0, (parent ? parent.width : 0) - width)
                                    }
                                    function maxY() {
                                        var limit = (parent ? parent.height : 0) - height - tileContainer.bottomOverlap
                                        return Math.max(0, limit)
                                    }
                                    function park() {
                                        if (!parent || timeBoxDrag.drag.active)
                                            return
                                        if (!userMoved) {
                                            x = Math.min(6, maxX())
                                            y = Math.max(0, Math.min(maxY(), parent.height - height - tileContainer.bottomOverlap - 6))
                                        } else {
                                            x = Math.max(0, Math.min(placeXFrac * maxX(), maxX()))
                                            y = Math.max(0, Math.min(placeYFrac * maxY(), maxY()))
                                        }
                                    }
                                    function remember() {
                                        var mx = Math.max(1, maxX())
                                        var my = Math.max(1, maxY())
                                        placeXFrac = Math.max(0, Math.min(1, x / mx))
                                        placeYFrac = Math.max(0, Math.min(1, y / my))
                                    }

                                    Component.onCompleted: park()
                                    onWidthChanged: park()
                                    onHeightChanged: park()
                                    Connections {
                                        target: tileContent
                                        function onWidthChanged() { timestampBadge.park() }
                                        function onHeightChanged() { timestampBadge.park() }
                                    }
                                    Connections {
                                        target: tileContainer
                                        function onBottomOverlapChanged() { timestampBadge.park() }
                                    }

                                    color: "#aa121214"
                                    border {
                                        color: (index === selectedPlayerIndex) ? "#00ff66" : "#8800dd00"
                                        width: 1
                                    }
                                    radius: 4

                                    Text {
                                        id: timestampText
                                        anchors.centerIn: parent
                                        text: {
                                            var t = new Date(playheadTimeMs);
                                            return playbackWindow.formatDay(t) + " " + Qt.formatDateTime(t, "HH:mm:ss");
                                        }
                                        color: "#00ff66"
                                        font {
                                            pixelSize: 11
                                            bold: true
                                        }
                                    }

                                    MouseArea {
                                        id: timeBoxDrag
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        preventStealing: true
                                        cursorShape: drag.active ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                        drag.target: timestampBadge
                                        drag.axis: Drag.XAndYAxis
                                        drag.minimumX: 0
                                        drag.minimumY: 0
                                        drag.maximumX: timestampBadge.maxX()
                                        drag.maximumY: timestampBadge.maxY()
                                        drag.onActiveChanged: {
                                            if (drag.active)
                                                timestampBadge.userMoved = true
                                        }
                                        onReleased: {
                                            if (timestampBadge.userMoved)
                                                timestampBadge.remember()
                                        }
                                    }
                                }
                            }
                        }
                        }
                    }
                }
            }

            ArchiveLivePip {
                id: livePip
                z: 220
                x: corner === 0 ? (parent.width - width - 12) : 12
                y: 12
            }

            Rectangle {
                id: bottomPanel
                anchors.left: parent.left
                anchors.right: parent.right
                y: isBottomPanelShowed ? (parent.height - height) : parent.height
                height: {
                    var listed = activePlayersList
                    var n = 0
                    if (listed) {
                        for (var i = 0; i < listed.length; ++i) {
                            if (listed[i])
                                n++
                        }
                    }
                    if (n < 1)
                        n = 1
                    return 78 + n * playbackWindow.timelineBarPitch
                }
                color: (playbackWindow.visibility === Window.FullScreen) ? "#441c242c" : "#991c242c"
                visible: true
                z: 200

                Behavior on y {
                    NumberAnimation {
                        duration: 200
                        easing.type: Easing.OutCubic
                    }
                }

                MouseArea {
                    id: bottomPanelMouseArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onContainsMouseChanged: {
                        if (containsMouse) {
                            bottomKeepVisibleTimer.stop();
                        } else if (!bottomHoverArea.containsMouse) {
                            bottomKeepVisibleTimer.start();
                        }
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0
                    
                    RowLayout {
                        id: transportRow
                        Layout.fillWidth: true
                        Layout.margins: 5
                        Layout.leftMargin: 15
                        Layout.rightMargin: 15
                        spacing: 15
                        opacity: 1.0
                        
                        // Date selector
                        RowLayout {
                            spacing: 5
                            Layout.fillWidth: false
                            CctvButton {
                                id: prevDayBtn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = prevDayBtn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><polyline points='15 18 9 12 15 6'></polyline></svg>"
                                }
                                onClicked: {
                                    var d = new Date(currentDate.getTime() - 86400000)
                                    d.setHours(0, 0, 0, 0)
                                    var timeOfDay = currentPlayheadMs
                                    currentDate = d
                                    searchRecordingsForDate(currentDate)
                                    playAtTime(currentDate, timeOfDay)
                                }
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("LNG_00145")
                            }
                            CctvButton {
                                id: calendarButton
                                text: playbackWindow.formatDay(currentDate)
                                iconSource: {
                                    var colorStr = calendarButton.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='4' width='18' height='18' rx='2' ry='2'></rect><line x1='16' y1='2' x2='16' y2='6'></line><line x1='8' y1='2' x2='8' y2='6'></line><line x1='3' y1='10' x2='21' y2='10'></line><path d='M8 14h.01M12 14h.01M16 14h.01M8 18h.01M12 18h.01M16 18h.01'></path></svg>"
                                }
                                isSmall: true
                                onClicked: {
                                    var pt = mapToItem(null, 0, 0)
                                    calendarPopup.x = pt.x
                                    calendarPopup.y = pt.y - calendarPopup.height - 10
                                    calendarPopup.open()
                                }
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("LNG_00144")
                            }
                            CctvButton {
                                id: nextDayBtn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = nextDayBtn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><polyline points='9 18 15 12 9 6'></polyline></svg>"
                                }
                                onClicked: {
                                    var d = new Date(currentDate.getTime() + 86400000)
                                    d.setHours(0, 0, 0, 0)
                                    var timeOfDay = currentPlayheadMs
                                    currentDate = d
                                    searchRecordingsForDate(currentDate)
                                    playAtTime(currentDate, timeOfDay)
                                }
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("LNG_00143")
                            }
                            CctvButton {
                                id: todayBtn
                                text: qsTr("LNG_00142")
                                iconSource: {
                                    var colorStr = todayBtn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='4' width='18' height='18' rx='2' ry='2'></rect><line x1='16' y1='2' x2='16' y2='6'></line><line x1='8' y1='2' x2='8' y2='6'></line><line x1='3' y1='10' x2='21' y2='10'></line><circle cx='12' cy='16' r='2' fill='" + colorStr + "'></circle></svg>"
                                }
                                isSmall: true
                                onClicked: goToToday()
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("LNG_00141")
                            }
                            CctvButton {
                                id: latestBtn
                                text: qsTr("Latest")
                                isSmall: true
                                onClicked: goToLatest()
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Go to the end of today's recording")
                            }
                            CctvButton {
                                id: smartSearchBtn
                                text: qsTr("Smart")
                                isSmall: true
                                onClicked: {
                                    if (typeof rootWindow !== "undefined" && rootWindow.openSmartSearchFromPlayback)
                                        rootWindow.openSmartSearchFromPlayback(playbackWindow)
                                }
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Smart search: pictures of people, vehicles and faces, then play from that time")
                            }
                            CctvButton {
                                id: refreshBtn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = refreshBtn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><path d='M23 4v6h-6'></path><path d='M20.49 15a9 9 0 1 1-2.12-9.36L23 10'></path></svg>"
                                }
                                onClicked: {
                                    var nextStorage = Object.assign({}, camerasWithoutStorage)
                                    for (var i = 0; i < activePlayersList.length; i++) {
                                        var cam = activePlayersList[i];
                                        if (cam) {
                                            clearCacheForCamera(cam.ip, cam.channelId);
                                            delete nextStorage[cam.ip]
                                            HikvisionISAPI.forgetPlaybackStorage(cam.ip)
                                        }
                                    }
                                    camerasWithoutStorage = nextStorage
                                    searchRecordingsForDate(currentDate)
                                }
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("LNG_00140")
                            }
                        }
                        
                        // Zoom shortcuts
                        RowLayout {
                            spacing: 5
                            Layout.fillWidth: false
                            CctvButton {
                                id: zoom1hBtn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = zoom1hBtn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='12' cy='12' r='10'></circle><polyline points='12 6 12 12 14 14' opacity='0.4'></polyline><text x='12' y='15.5' font-family='sans-serif' font-size='9.5' font-weight='bold' fill='" + colorStr + "' stroke='none' text-anchor='middle'>1h</text></svg>"
                                }
                                onClicked: zoomToLast(1)
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("LNG_00139")
                            }
                            CctvButton {
                                id: zoom8hBtn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = zoom8hBtn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='12' cy='12' r='10'></circle><polyline points='12 6 12 12 14 14' opacity='0.4'></polyline><text x='12' y='15.5' font-family='sans-serif' font-size='9.5' font-weight='bold' fill='" + colorStr + "' stroke='none' text-anchor='middle'>8h</text></svg>"
                                }
                                onClicked: zoomToLast(8)
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("LNG_00138")
                            }
                            CctvButton {
                                id: zoom24hBtn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = zoom24hBtn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='4' width='18' height='18' rx='2' ry='2'></rect><line x1='16' y1='2' x2='16' y2='6'></line><line x1='8' y1='2' x2='8' y2='6'></line><line x1='3' y1='10' x2='21' y2='10'></line><text x='12' y='18' font-family='sans-serif' font-size='8.5' font-weight='bold' fill='" + colorStr + "' stroke='none' text-anchor='middle'>24h</text></svg>"
                                }
                                onClicked: showFullDayCentered()
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("LNG_00137")
                            }
                            CctvButton {
                                id: centerBtn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = centerBtn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='12' cy='12' r='10'></circle><circle cx='12' cy='12' r='3'></circle><line x1='12' y1='1' x2='12' y2='4'></line><line x1='12' y1='20' x2='12' y2='23'></line><line x1='1' y1='12' x2='4' y2='12'></line><line x1='20' y1='12' x2='23' y2='12'></line></svg>"
                                }
                                onClicked: {
                                    autoFollowEnabled = true
                                    var viewDurationMs = zoomHours * 3600000
                                    panOffsetMs = currentPlayheadMs - viewDurationMs / 2
                                    normalizePanOffset()
                                    timeline.requestPaint()
                                }
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("LNG_00136")
                            }
                        }
                        
                        Item { Layout.fillWidth: true }
                        
                        // Playback speed shortcuts
                        RowLayout {
                            spacing: 3
                            Layout.fillWidth: false
                            Text { text: qsTr("LNG_00135"); color: "white"; font.bold: true; font.pixelSize: 10 }
                            
                            Repeater {
                                model: [1, 2, 4, 6]
                                CctvButton {
                                    id: speedBtn
                                    text: ""
                                    isSmall: true
                                    iconSource: {
                                        var colorStr = speedBtn.hovered ? "%2300f5d4" : (playbackWindow.playbackSpeed === modelData ? "%23ffffff" : "%238898a6")
                                        return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><text x='12' y='16' font-family='sans-serif' font-size='10.5' font-weight='bold' fill='" + colorStr + "' stroke='none' text-anchor='middle'>" + modelData + "x</text></svg>"
                                    }
                                    isPrimary: playbackWindow.playbackSpeed === modelData
                                    onClicked: {
                                        playbackWindow.playbackSpeed = modelData
                                        forEachPlayer(function(p) { p.setPlaybackSpeed(modelData); })
                                    }
                                    ToolTip.delay: Compact.toolTipDelay
                                    ToolTip.timeout: Compact.toolTipTimeout
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("LNG_00134").arg(modelData)
                                }
                            }
                        }
                        
                        // Download Controls
                        RowLayout {
                            spacing: 3
                            Layout.fillWidth: false
                            CctvButton {
                                id: rangeMarkBtn
                                text: ""
                                isSmall: true
                                isPrimary: rangeMarkMode || rangeStartMs !== null
                                iconSource: {
                                    var colorStr = rangeMarkBtn.hovered || rangeMarkMode ? "%2300f5d4" : (rangeStartMs !== null ? "%23ffb703" : "%238898a6")
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M4 20V4'></path><path d='M4 6h10l-2 3 2 3H4'></path><path d='M20 20V4'></path></svg>"
                                }
                                enabled: getLoadedCameras().length > 0
                                onClicked: {
                                    if (rangeMarkMode) {
                                        rangeMarkMode = false
                                        timeline.requestPaint()
                                        return
                                    }
                                    if (rangeEndMs !== null) {
                                        rangeStartMs = null
                                        rangeEndMs = null
                                    }
                                    rangeMarkMode = true
                                    timeline.requestPaint()
                                }
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: rangeEndMs === null && rangeStartMs !== null
                                              ? qsTr("Click the timeline to set the range end")
                                              : qsTr("Click the timeline twice to mark a download range")
                            }
                            CctvButton {
                                id: rangeClearBtn
                                text: ""
                                isSmall: true
                                visible: rangeStartMs !== null
                                iconSource: {
                                    var colorStr = rangeClearBtn.hovered ? "%23ff5c8a" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><line x1='18' y1='6' x2='6' y2='18'></line><line x1='6' y1='6' x2='18' y2='18'></line></svg>"
                                }
                                onClicked: clearDownloadRange()
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Clear marked range")
                            }
                            CctvButton {
                                text: qsTr("LNG_00021")
                                isSmall: true
                                isCeladon: true
                                iconSource: "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23121214' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><path d='M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4'></path><polyline points='7 10 12 15 17 10'></polyline><line x1='12' y1='15' x2='12' y2='3'></line></svg>"
                                enabled: getLoadedCameras().length > 0
                                onClicked: {
                                    if (hasDownloadRange) {
                                        openRangeDownload()
                                        return
                                    }
                                    var loadedCams = getLoadedCameras();
                                    if (loadedCams.length === 0) return;
                                    downloadDialog.presetStart = null
                                    downloadDialog.presetEnd = null
                                    downloadDialog.activeCamerasList = loadedCams;
                                    downloadDialog.targetDate = currentDate;
                                    downloadDialog.open();
                                }
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: hasDownloadRange ? qsTr("Download the marked timeline range") : qsTr("LNG_00133")
                            }
                        }

                        Item { Layout.fillWidth: true }
                        
                        // VCR Controls
                        RowLayout {
                            spacing: 3
                            Layout.fillWidth: false
                            CctvButton {
                                id: rw60Btn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = rw60Btn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M12 3a9 9 0 1 1-6.36 2.64'></path><polyline points='12 7 12 3 16 3'></polyline><text x='12' y='15' font-family='sans-serif' font-size='9' font-weight='bold' fill='" + colorStr + "' stroke='none' text-anchor='middle'>60</text></svg>"
                                }
                                onClicked: jumpTime(-60000)
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("LNG_00132")
                            }
                            CctvButton {
                                id: rw45Btn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = rw45Btn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M12 3a9 9 0 1 1-6.36 2.64'></path><polyline points='12 7 12 3 16 3'></polyline><text x='12' y='15' font-family='sans-serif' font-size='9' font-weight='bold' fill='" + colorStr + "' stroke='none' text-anchor='middle'>45</text></svg>"
                                }
                                onClicked: jumpTime(-45000)
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("LNG_00131")
                            }
                            CctvButton {
                                id: rw15Btn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = rw15Btn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M12 3a9 9 0 1 1-6.36 2.64'></path><polyline points='12 7 12 3 16 3'></polyline><text x='12' y='15' font-family='sans-serif' font-size='9' font-weight='bold' fill='" + colorStr + "' stroke='none' text-anchor='middle'>15</text></svg>"
                                }
                                onClicked: jumpTime(-15000)
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("LNG_00130")
                            }
                            CctvButton {
                                id: rw5Btn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = rw5Btn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M12 3a9 9 0 1 1-6.36 2.64'></path><polyline points='12 7 12 3 16 3'></polyline><text x='12' y='15' font-family='sans-serif' font-size='9' font-weight='bold' fill='" + colorStr + "' stroke='none' text-anchor='middle'>5</text></svg>"
                                }
                                onClicked: jumpTime(-5000)
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Rewind 5 seconds")
                            }
                            CctvButton {
                                id: playPauseBtn
                                text: ""
                                isSmall: true
                                isPrimary: true
                                iconSource: {
                                    var colorStr = "%23ffffff"
                                    if (isPlaying) {
                                        return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='" + colorStr + "' stroke='none'><rect x='6' y='4' width='4' height='16' rx='1'></rect><rect x='14' y='4' width='4' height='16' rx='1'></rect></svg>"
                                    } else {
                                        return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='" + colorStr + "' stroke='none'><polygon points='8 5 19 12 8 19 8 5'></polygon></svg>"
                                    }
                                }
                                onClicked: togglePlayPause()
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: isPlaying ? qsTr("LNG_00129") : qsTr("LNG_00128")
                            }
                            CctvButton {
                                id: frameStepBtn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = frameStepBtn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='5' width='12' height='14' rx='1'></rect><polygon points='17 8 22 12 17 16' fill='" + colorStr + "' stroke='none'></polygon></svg>"
                                }
                                onClicked: stepFrame()
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("LNG_00576")
                            }
                            CctvButton {
                                id: ff5Btn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = ff5Btn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M12 3a9 9 0 1 0 6.36 2.64'></path><polyline points='12 7 12 3 8 3'></polyline><text x='12' y='15' font-family='sans-serif' font-size='9' font-weight='bold' fill='" + colorStr + "' stroke='none' text-anchor='middle'>5</text></svg>"
                                }
                                onClicked: jumpTime(5000)
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Forward 5 seconds")
                            }
                            CctvButton {
                                id: ff15Btn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = ff15Btn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M12 3a9 9 0 1 0 6.36 2.64'></path><polyline points='12 7 12 3 8 3'></polyline><text x='12' y='15' font-family='sans-serif' font-size='9' font-weight='bold' fill='" + colorStr + "' stroke='none' text-anchor='middle'>15</text></svg>"
                                }
                                onClicked: jumpTime(15000)
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("LNG_00127")
                            }
                            CctvButton {
                                id: ff45Btn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = ff45Btn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M12 3a9 9 0 1 0 6.36 2.64'></path><polyline points='12 7 12 3 8 3'></polyline><text x='12' y='15' font-family='sans-serif' font-size='9' font-weight='bold' fill='" + colorStr + "' stroke='none' text-anchor='middle'>45</text></svg>"
                                }
                                onClicked: jumpTime(45000)
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("LNG_00126")
                            }
                            CctvButton {
                                id: ff60Btn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = ff60Btn.hovered ? "%2300f5d4" : "%238898a6"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M12 3a9 9 0 1 0 6.36 2.64'></path><polyline points='12 7 12 3 8 3'></polyline><text x='12' y='15' font-family='sans-serif' font-size='9' font-weight='bold' fill='" + colorStr + "' stroke='none' text-anchor='middle'>60</text></svg>"
                                }
                                onClicked: jumpTime(60000)
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("LNG_00125")
                            }
                            CctvButton {
                                id: previousEventBtn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = previousEventBtn.hovered ? "%23ff3344" : "%23ff6677"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><line x1='5' y1='5' x2='5' y2='19'></line><polygon points='19 4 9 12 19 20 19 4'></polygon></svg>"
                                }
                                onClicked: previousEvent()
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Previous Event")
                            }
                            CctvButton {
                                id: nextEventBtn
                                text: ""
                                isSmall: true
                                iconSource: {
                                    var colorStr = nextEventBtn.hovered ? "%23ff3344" : "%23ff6677"
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><polygon points='5 4 15 12 5 20 5 4'></polygon><line x1='19' y1='5' x2='19' y2='19'></line></svg>"
                                }
                                onClicked: nextEvent()
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Next Event")
                            }
                        }

                        Item { Layout.fillWidth: true }

                        Button {
                            id: bottomPinButton
                            Layout.preferredWidth: 30
                            Layout.preferredHeight: 30
                            Layout.alignment: Qt.AlignVCenter
                            hoverEnabled: true

                            property bool isPinned: !playbackWindow.hideTimelineOption

                            contentItem: Image {
                                anchors.centerIn: parent
                                width: 16
                                height: 16
                                rotation: bottomPinButton.isPinned ? 0 : -45

                                Behavior on rotation {
                                    NumberAnimation { duration: 150; easing.type: Easing.InOutQuad }
                                }

                                source: {
                                    var colorStr = bottomPinButton.isPinned
                                        ? (bottomPinButton.hovered ? "%23ffb703" : "%23ff7a00")
                                        : (bottomPinButton.hovered ? "%23ffcc66" : "%23e0a96d");
                                    if (bottomPinButton.isPinned) {
                                        return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='" + colorStr + "' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><line x1='12' x2='12' y1='17' y2='22'></line><path d='M5 17h14v-1.76a2 2 0 0 0-.44-1.24l-2.78-3.56A2 2 0 0 1 15 9.2V5a2 2 0 0 0-2-2h-2a2 2 0 0 0-2 2v4.2a2 2 0 0 1-.78 1.24L5.44 14a2 2 0 0 0-.44 1.24Z'></path></svg>";
                                    } else {
                                        return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><line x1='12' x2='12' y1='17' y2='22'></line><path d='M5 17h14v-1.76a2 2 0 0 0-.44-1.24l-2.78-3.56A2 2 0 0 1 15 9.2V5a2 2 0 0 0-2-2h-2a2 2 0 0 0-2 2v4.2a2 2 0 0 1-.78 1.24L5.44 14a2 2 0 0 0-.44 1.24Z'></path></svg>";
                                    }
                                }
                            }

                            background: Rectangle {
                                color: bottomPinButton.pressed ? "#cc121214" : (bottomPinButton.hovered ? "#3a4550" : "#1c242c")
                                radius: 15
                                border.color: bottomPinButton.isPinned
                                    ? (bottomPinButton.hovered ? "#ffb703" : "#ff7a00")
                                    : (bottomPinButton.hovered ? "#e0a96d" : "#2a3540")
                                border.width: 1
                            }

                            onClicked: {
                                playbackWindow.hideTimelineOption = !playbackWindow.hideTimelineOption;
                            }

                            ToolTip.delay: Compact.toolTipDelay
                            ToolTip.timeout: Compact.toolTipTimeout
                            ToolTip.visible: bottomPinButton.hovered
                            ToolTip.text: bottomPinButton.isPinned ? qsTr("LNG_00124") : qsTr("LNG_00123")
                        }
                    }
                    
                    // Timeline
                    Canvas {
                        id: timeline
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: true
                        clip: true
                        
                        onWidthChanged: requestPaint()
                        onHeightChanged: requestPaint()

                        property var segments: []

                        Timer {
                            id: searchSpinnerTimer
                            interval: 250
                            repeat: true
                            running: playbackWindow.isSearchingRecordings && playbackWindow.visible
                            property int tick: 0
                            onTriggered: {
                                tick = (tick + 1) % 12
                                timeline.requestPaint()
                            }
                        }
                        
                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            
                            ctx.fillStyle = (playbackWindow.visibility === Window.FullScreen) ? "transparent" : "#660a0f14"
                            ctx.fillRect(0, 0, width, height)
                            
                            var viewDurationMs = zoomHours * 3600000
                            var msPerPixel = viewDurationMs / width
                            var sodTime = currentDate.getTime()
                             if (playbackWindow.recorderInfo) {
                                 ctx.fillStyle = "rgba(0, 245, 212, 0.08)"
                                 var bgStartDate = new Date(sodTime + panOffsetMs)
                                 bgStartDate.setHours(0, 0, 0, 0)
                                 var bgEndDate = new Date(sodTime + panOffsetMs + viewDurationMs)
                                 bgEndDate.setHours(0, 0, 0, 0)
                                 
                                 for (var d = new Date(bgStartDate); d.getTime() <= bgEndDate.getTime(); d.setDate(d.getDate() + 1)) {
                                     var key = playbackWindow.recorderInfo.ip + "_" + playbackWindow.channelId + "_" + d.getFullYear() + "-" + d.getMonth();
                                     var monthAvail = rootWindow.monthAvailabilitiesCache[key];
                                     if (Array.isArray(monthAvail) && monthAvail.indexOf(d.getDate()) !== -1) {
                                         var dayStartMs = d.getTime()
                                         var dayEndMs = playbackWindow.shiftedMidnight(dayStartMs, 1).getTime()
                                         
                                         var x1m = (dayStartMs - sodTime - panOffsetMs) / msPerPixel
                                         var x2m = (dayEndMs - sodTime - panOffsetMs) / msPerPixel
                                         
                                         if (x2m >= 0 && x1m <= width) {
                                             var drawXm = Math.max(0, x1m)
                                             var drawWm = Math.min(width - drawXm, x2m - drawXm)
                                             if (drawWm > 0) {
                                                 ctx.fillRect(drawXm, 0, Math.max(1, drawWm), height)
                                             }
                                         }
                                     }
                                 }
                             }
                            
                            var seenKinds = ({})
                            // Continuous recording. Hikvision draws this as a darker blue, and the gray and yellow
                            // event marks need that darker ground or they disappear into the bar.
                            var barColor = "#1e5a94"
                            var activeCams = getLoadedCameras()
                            var N = activeCams.length
                            var barPitch = playbackWindow.timelineBarPitch
                            var barH = playbackWindow.timelineBarHeight
                            var barsTotalHeight = N * barPitch
                            
                            // Find the start date and end date of the visible range
                            var startDate = new Date(sodTime + panOffsetMs)
                            startDate.setHours(0, 0, 0, 0)
                            var endDate = new Date(sodTime + panOffsetMs + viewDurationMs)
                            endDate.setHours(0, 0, 0, 0)
                            
                            // Draw stacked timeline segments for all active viewports
                            for (var i = 0; i < N; i++) {
                                var cam = activeCams[i]
                                var barY = height - (N - i) * barPitch
                                
                                ctx.fillStyle = barColor
                                
                                // Loop through all visible days
                                for (var d = new Date(startDate); d.getTime() <= endDate.getTime(); d.setDate(d.getDate() + 1)) {
                                    var cacheKey = cam.ip + "_" + cam.channelId + "_" + getDateKey(d)
                                    var camSegments = rootWindow.playbackSegmentsCache[cacheKey]
                                    
                                    var dayStartMs = d.getTime()
                                    var dayEndMs = playbackWindow.shiftedMidnight(dayStartMs, 1).getTime()
                                    
                                    if (camSegments === undefined) {
                                        var monthKey = cam.ip + "_" + cam.channelId + "_" + d.getFullYear() + "-" + d.getMonth();
                                        var monthAvail = rootWindow.monthAvailabilitiesCache[monthKey];
                                        if (Array.isArray(monthAvail) && monthAvail.indexOf(d.getDate()) !== -1) {
                                            var startOffset = dayStartMs - sodTime;
                                            var endOffset = dayEndMs - sodTime;
                                            var x1 = (startOffset - panOffsetMs) / msPerPixel;
                                            var x2 = (endOffset - panOffsetMs) / msPerPixel;
                                            
                                            if (x2 >= 0 && x1 <= width) {
                                                var drawX = Math.max(0, x1);
                                                var drawW = Math.max(1, Math.min(width - drawX, x2 - drawX));
                                                ctx.save();
                                                ctx.globalAlpha = 0.25;
                                                ctx.fillStyle = barColor;
                                                ctx.fillRect(drawX, barY, drawW, barH);
                                                ctx.restore();
                                            }
                                        }
                                        continue;
                                    }
                                    
                                    for (var k = 0; k < camSegments.length; k++) {
                                        var seg = camSegments[k]
                                        if (seg.endTime <= dayStartMs || seg.startTime >= dayEndMs) {
                                            continue
                                        }

                                        var startOffset = Math.max(seg.startTime, dayStartMs) - sodTime
                                        var endOffset = Math.min(seg.endTime, dayEndMs) - sodTime
                                        
                                        var x1 = (startOffset - panOffsetMs) / msPerPixel
                                        var x2 = (endOffset - panOffsetMs) / msPerPixel
                                        
                                        if (x2 >= 0 && x1 <= width) {
                                            var drawX = Math.max(0, x1)
                                            var drawW = Math.max(1, Math.min(width - drawX, x2 - drawX))
                                            ctx.fillRect(drawX, barY, drawW, barH)
                                        }
                                    }

                                    var eventSegments = rootWindow.playbackEventsCache[cacheKey]
                                    if (eventSegments) {
                                        // One pass per kind, so smart events are drawn over motion.
                                        for (var ki = 0; ki < rootWindow.eventKindOrder.length; ki++) {
                                            var kindNow = rootWindow.eventKindOrder[ki]
                                            ctx.fillStyle = rootWindow.eventKindColor(kindNow)
                                            for (var e = 0; e < eventSegments.length; e++) {
                                                var eventSeg = eventSegments[e]
                                                if ((eventSeg.kind || "motion") !== kindNow)
                                                    continue
                                                if (eventSeg.log && !rootWindow.overlapsRecording(camSegments, eventSeg.startTime, eventSeg.endTime))
                                                    continue // only the log has it, and there is no video there
                                                if (eventSeg.endTime <= dayStartMs || eventSeg.startTime >= dayEndMs)
                                                    continue
                                                var eventStart = Math.max(eventSeg.startTime, dayStartMs) - sodTime
                                                var eventEnd = Math.min(eventSeg.endTime, dayEndMs) - sodTime
                                                var ex1 = (eventStart - panOffsetMs) / msPerPixel
                                                var ex2 = (eventEnd - panOffsetMs) / msPerPixel
                                                if (ex2 >= 0 && ex1 <= width) {
                                                    var eventX = Math.max(0, ex1)
                                                    var eventW = Math.max(2, Math.min(width - eventX, ex2 - eventX))
                                                    // What only the detection log has is drawn half as tall, in the lower half
                                                    var logH = Math.max(2, Math.round(barH / 2))
                                                    ctx.fillRect(eventX, eventSeg.log ? barY + (barH - logH) : barY, eventW, eventSeg.log ? logH : barH)
                                                    seenKinds[kindNow] = true
                                                    if (eventSeg.log)
                                                        seenKinds["_log"] = true
                                                }
                                            }
                                        }
                                        ctx.fillStyle = barColor
                                    }
                                }
                                
                                // Name sits on the bar with no box, so the recording shows through.
                                var labelText = cam.cameraName || ("CH " + cam.channelId)
                                ctx.font = "9px sans-serif"
                                ctx.fillStyle = "#ffffff"
                                ctx.fillText(labelText, 8, barY + barH)
                            }
                            
                            // Legend: the kinds of event drawn above, top right
                            ctx.font = "9px sans-serif"
                            var legendX = width - 6
                            if (seenKinds["_log"]) {
                                var logNote = qsTr("tall = from the NVR")
                                var logNoteW = ctx.measureText(logNote).width
                                ctx.fillStyle = "#8898a6"
                                ctx.fillText(logNote, legendX - logNoteW, 11)
                                legendX -= logNoteW + 14
                            }
                            for (var li = rootWindow.eventKindOrder.length - 1; li >= 0; li--) {
                                var legendKind = rootWindow.eventKindOrder[li]
                                if (!seenKinds[legendKind])
                                    continue
                                var legendName = rootWindow.eventKindName(legendKind)
                                var legendW = ctx.measureText(legendName).width
                                ctx.fillStyle = "#c8d2da"
                                ctx.fillText(legendName, legendX - legendW, 11)
                                ctx.fillStyle = rootWindow.eventKindColor(legendKind)
                                ctx.fillRect(legendX - legendW - 12, 4, 8, 8)
                                legendX -= legendW + 22
                            }

                            // Draw day boundaries
                            ctx.strokeStyle = "#445566"
                            ctx.lineWidth = 2
                            ctx.beginPath()
                            for (var dayOffset = -8; dayOffset <= 8; dayOffset++) {
                                var boundary = playbackWindow.shiftedMidnight(sodTime, dayOffset)
                                var dayMs = boundary.getTime() - sodTime
                                var dx = (dayMs - panOffsetMs) / msPerPixel
                                if (dx >= 0 && dx <= width) {
                                    ctx.moveTo(dx, 0)
                                    ctx.lineTo(dx, height)
                                    ctx.fillStyle = "#ffaa00"
                                    ctx.font = "12px sans-serif"
                                    ctx.fillText(playbackWindow.formatDay(boundary), dx + 5, 15)
                                }
                            }
                            ctx.stroke()
                            
                            // Draw hour markers (shifted up by barsTotalHeight)
                            ctx.fillStyle = "#8898a6"
                            ctx.font = "10px sans-serif"
                            var startHour = Math.floor(panOffsetMs / 3600000)
                            var endHour = Math.ceil((panOffsetMs + viewDurationMs) / 3600000)
                            
                            for (var h = startHour; h <= endHour; h++) {
                                var hMs = h * 3600000
                                var hx = (hMs - panOffsetMs) / msPerPixel
                                if (hx >= 0 && hx <= width) {
                                    ctx.fillRect(hx, height - barsTotalHeight - 15, 1, 15)
                                    var step = zoomHours > 12 ? 2 : (zoomHours > 6 ? 1 : 0.5)
                                    if (h % step === 0) {
                                        var displayH = new Date(sodTime + hMs).getHours()
                                        ctx.fillText(displayH + ":00", hx + 3, height - barsTotalHeight - 5)
                                    }
                                }
                            }

                            // Minute ticks (shifted up by barsTotalHeight)
                            var minuteInterval = 0;
                            var labelInterval = 0;
                            if (zoomHours <= 1) {
                                minuteInterval = 1;
                                labelInterval = 5;
                            } else if (zoomHours <= 4) {
                                minuteInterval = 5;
                                labelInterval = 15;
                            } else if (zoomHours <= 12) {
                                minuteInterval = 10;
                                labelInterval = 30;
                            }

                            if (minuteInterval > 0) {
                                ctx.fillStyle = "#556677"
                                var startMin = Math.floor(panOffsetMs / 60000);
                                var endMin = Math.ceil((panOffsetMs + viewDurationMs) / 60000);
                                for (var m = startMin; m <= endMin; m++) {
                                    if (m % 60 === 0) continue; 
                                    if (m % minuteInterval !== 0) continue;
                                    
                                    var mMs = m * 60000;
                                    var mx = (mMs - panOffsetMs) / msPerPixel;
                                    if (mx >= 0 && mx <= width) {
                                        ctx.fillRect(mx, height - barsTotalHeight - 8, 1, 8);
                                        if (labelInterval > 0 && m % labelInterval === 0) {
                                            ctx.save();
                                            ctx.fillStyle = "#667788";
                                            ctx.font = "8px sans-serif";
                                            var displayM = ((m % 60) + 60) % 60;
                                            var mStr = (displayM < 10 ? "0" : "") + displayM;
                                            ctx.fillText(":" + mStr, mx + 2, height - barsTotalHeight - 3);
                                            ctx.restore();
                                        }
                                    }
                                }
                            }
                            
                            // Draw download range marks (absolute timestamps, so panning across midnight keeps them)
                            if (rangeStartMs !== null) {
                                var markA = rangeStartMs - currentDate.getTime()
                                var ax = (markA - panOffsetMs) / msPerPixel
                                ctx.strokeStyle = "#ffb703"
                                ctx.lineWidth = 2
                                if (ax >= 0 && ax <= width) {
                                    ctx.beginPath()
                                    ctx.moveTo(ax, 0)
                                    ctx.lineTo(ax, height)
                                    ctx.stroke()
                                    ctx.fillStyle = "#ffb703"
                                    ctx.font = "bold 10px sans-serif"
                                    ctx.fillText("A", ax + 4, 12)
                                }
                                if (rangeEndMs !== null && rangeEndMs !== rangeStartMs) {
                                    var lo = Math.min(rangeStartMs, rangeEndMs) - currentDate.getTime()
                                    var hi = Math.max(rangeStartMs, rangeEndMs) - currentDate.getTime()
                                    var x1 = (lo - panOffsetMs) / msPerPixel
                                    var x2 = (hi - panOffsetMs) / msPerPixel
                                    var drawX = Math.max(0, x1)
                                    var drawW = Math.min(width, x2) - drawX
                                    if (drawW > 0) {
                                        ctx.fillStyle = "rgba(255, 183, 3, 0.28)"
                                        ctx.fillRect(drawX, 0, drawW, height)
                                    }
                                    if (x2 >= 0 && x2 <= width) {
                                        ctx.beginPath()
                                        ctx.moveTo(x2, 0)
                                        ctx.lineTo(x2, height)
                                        ctx.stroke()
                                        ctx.fillStyle = "#ffb703"
                                        ctx.fillText("B", Math.max(0, x2 - 12), 12)
                                    }
                                    if (drawW > 40) {
                                        ctx.fillStyle = "white"
                                        ctx.font = "bold 10px sans-serif"
                                        var aTime = new Date(Math.min(rangeStartMs, rangeEndMs))
                                        var bTime = new Date(Math.max(rangeStartMs, rangeEndMs))
                                        ctx.fillText(Qt.formatDateTime(aTime, "hh:mm:ss") + " – " + Qt.formatDateTime(bTime, "hh:mm:ss"), drawX + 4, height - 4)
                                    }
                                }
                            }

                            // Draw playhead
                            var activePlayheadMs = currentPlayheadMs
                            if (mouseArea.isDraggingPlayhead) {
                                  activePlayheadMs = mouseArea.dragPlayheadMs
                            }
                            
                            if (activePlayheadMs !== undefined) {
                                var px = (activePlayheadMs - panOffsetMs) / msPerPixel
                                if (px >= 0 && px <= width) {
                                    ctx.fillStyle = "red"
                                    ctx.fillRect(px, 0, 2, height)
                                    
                                    if (mouseArea.isDraggingPlayhead) {
                                        ctx.fillStyle = "white"
                                        ctx.font = "bold 12px sans-serif"
                                        var pt = new Date(currentDate.getTime() + activePlayheadMs)
                                        ctx.fillText(Qt.formatTime(pt, "hh:mm:ss"), px + 5, Math.max(12, height - barsTotalHeight - 5))
                                    }
                                }
                            }

                            // Draw loading text overlay
                            if (playbackWindow.isSearchingRecordings) {
                                var isCompact = height < 44;
                                var boxW = isCompact ? 280 : 320;
                                var boxH = isCompact ? 20 : 40;
                                var boxX = width - boxW - 20;
                                var boxY = isCompact ? (height - boxH) / 2 : 20;
                                var r = isCompact ? 6 : 12;
                                
                                // Elegant glassmorphic background pill
                                ctx.fillStyle = "rgba(10, 15, 20, 0.85)"
                                ctx.strokeStyle = "rgba(0, 245, 212, 0.6)"
                                ctx.lineWidth = 1
                                ctx.beginPath()
                                if (typeof ctx.roundRect === "function") {
                                    ctx.roundRect(boxX, boxY, boxW, boxH, r)
                                } else {
                                    ctx.moveTo(boxX + r, boxY)
                                    ctx.lineTo(boxX + boxW - r, boxY)
                                    ctx.arcTo(boxX + boxW, boxY, boxX + boxW, boxY + r, r)
                                    ctx.lineTo(boxX + boxW, boxY + boxH - r, boxY + r)
                                    ctx.arcTo(boxX + boxW, boxY + boxH, boxX + boxW - r, boxY + boxH, r)
                                    ctx.lineTo(boxX + r, boxY + boxH)
                                    ctx.arcTo(boxX, boxY + boxH, boxX, boxY + boxH - r, r)
                                    ctx.lineTo(boxX, boxY + r)
                                    ctx.arcTo(boxX, boxY, boxX + r, boxY, r)
                                    ctx.closePath()
                                }
                                ctx.fill()
                                ctx.stroke()

                                // Loading spinner
                                ctx.save()
                                ctx.translate(boxX + (isCompact ? 16 : 24), boxY + boxH / 2)
                                ctx.rotate((searchSpinnerTimer.tick % 12) * Math.PI / 6)
                                ctx.beginPath()
                                ctx.arc(0, 0, isCompact ? 5 : 8, 0, Math.PI * 1.5)
                                ctx.strokeStyle = "#00f5d4"
                                ctx.lineWidth = isCompact ? 1.5 : 2
                                ctx.stroke()
                                ctx.restore()

                                // Text inside pill
                                ctx.fillStyle = "#00f5d4"
                                ctx.font = isCompact ? "bold 8px sans-serif" : "bold 10px sans-serif"
                                var text = qsTr("LNG_00122")
                                var textW = ctx.measureText(text).width
                                ctx.fillText(text, boxX + (boxW - textW) / 2 + (isCompact ? 8 : 10), boxY + (isCompact ? 13 : 24))
                            }
                        }
                        
                        MouseArea {
                            id: mouseArea
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            property real lastMouseX: -1
                            property real pressX: -1
                            property real pressPanOffsetMs: 0
                            property real pressDateMs: 0
                            property bool isPanning: false
                            property bool isDraggingPlayhead: false
                            property real dragPlayheadMs: 0

                            function msAt(x) {
                                var viewDurationMs = zoomHours * 3600000
                                return panOffsetMs + (x * viewDurationMs / width)
                            }

                            onPressed: {
                                if (mouse.button === Qt.RightButton) {
                                    lastMouseX = mouse.x
                                    autoFollowEnabled = false
                                } else if (mouse.button === Qt.LeftButton) {
                                    pressX = mouse.x
                                    pressPanOffsetMs = panOffsetMs
                                    pressDateMs = currentDate.getTime()
                                    isPanning = false
                                    isDraggingPlayhead = false
                                    autoFollowEnabled = false
                                }
                            }
                            
                            onPositionChanged: {
                                 var viewDurationMs = zoomHours * 3600000
                                 var msPerPixel = viewDurationMs / width
                                 
                                 if (pressedButtons & Qt.RightButton && lastMouseX >= 0) {
                                     var dx = mouse.x - lastMouseX
                                     panOffsetMs -= dx * msPerPixel
                                     normalizePanOffset()
                                     searchRecordingsForDate(currentDate)
                                     lastMouseX = mouse.x
                                     timeline.requestPaint()
                                 } else if (pressedButtons & Qt.LeftButton && pressX >= 0) {
                                     var dxL = mouse.x - pressX
                                     if (Math.abs(dxL) > 5 || isPanning) {
                                         isPanning = true
                                         // The pan at press belongs to the day at press. Putting
                                         // that day back first keeps the next mouse move from
                                         // walking another day.
                                         currentDate = new Date(pressDateMs)
                                         panOffsetMs = pressPanOffsetMs - dxL * msPerPixel
                                         normalizePanOffset()
                                         searchRecordingsForDate(currentDate)
                                         timeline.requestPaint()
                                     }
                                 }
                             }

                             onReleased: {
                                 if (mouse.button === Qt.LeftButton) {
                                     var isDrag = isPanning || (pressX >= 0 && Math.abs(mouse.x - pressX) > 5)
                                     if (!isDrag && pressX >= 0) {
                                         var clickedMs = msAt(mouse.x)
                                         if (rangeMarkMode) {
                                             markRangeAt(clickedMs)
                                         } else {
                                             playAtTime(currentDate, clickedMs, isPlaying)
                                             autoFollowEnabled = true
                                         }
                                     }
                                     isPanning = false
                                     pressX = -1
                                 }
                                 if (mouse.button === Qt.RightButton) {
                                     lastMouseX = -1
                                 }
                             }

                             onWheel: {
                                 wheel.accepted = true
                                 if (width <= 0)
                                     return
                                 // One ordinary notch is 120. A smaller movement zooms by that
                                 // fraction. Zero does not zoom. The widest view is three days;
                                 // older and newer time is reached by dragging.
                                 var dy = wheel.angleDelta.y
                                 if (dy === 0 && wheel.pixelDelta)
                                     dy = wheel.pixelDelta.y
                                 if (dy === 0)
                                     return
                                 var nextHours = Math.max(0.5, Math.min(24 * 3, zoomHours * Math.pow(0.8, dy / 120)))
                                 if (Math.abs(nextHours - zoomHours) < 0.0001)
                                     return
                                 autoFollowEnabled = false
                                 var msAtMouse = panOffsetMs + (wheel.x * zoomHours * 3600000 / width)
                                 zoomHours = nextHours
                                 panOffsetMs = msAtMouse - (wheel.x * zoomHours * 3600000 / width)
                                 normalizePanOffset()
                                 searchRecordingsForDate(currentDate)
                                 timeline.requestPaint()
                             }
                        }
                    }
                }
                }
            }

            MouseArea {
                id: bottomHoverArea
                height: 12
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                hoverEnabled: true
                z: 199
                onContainsMouseChanged: {
                    if (containsMouse) {
                        bottomKeepVisibleTimer.stop();
                    } else if (!bottomPanelMouseArea.containsMouse) {
                        bottomKeepVisibleTimer.start();
                    }
                }
            }


        }
    }

    // Sleek premium horizontal top bar for settings and grid layout options (DOCK)
    Rectangle {
        id: topToolBar
        height: 56
        width: topRowLayout.implicitWidth + 24
        anchors.horizontalCenter: parent.horizontalCenter
        color: (playbackWindow.visibility === Window.FullScreen) ? "#44121214" : "#99121214"
        z: 9999
        radius: 12

        // Slides down to y: -12 so that the top 12px (containing top rounded corners) is off-screen,
        // leaving only the bottom rounded corners visible at the top edge of the window.
        y: (!playbackWindow.topBarAutoCollapse || hoverArea.containsMouse || topToolBarMouseArea.containsMouse || keepVisibleTimer.running) ? -12 : -height

        Behavior on y {
            NumberAnimation {
                duration: 200
                easing.type: Easing.OutCubic
            }
        }

        MouseArea {
            id: topToolBarMouseArea
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            height: 44
            hoverEnabled: true
            onContainsMouseChanged: {
                if (containsMouse) {
                    keepVisibleTimer.stop();
                } else if (!hoverArea.containsMouse) {
                    keepVisibleTimer.start();
                }
            }

            RowLayout {
                id: topRowLayout
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                height: 44
                spacing: 6

                Button {
                    id: closeButton
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    Layout.alignment: Qt.AlignVCenter

                    contentItem: Text {
                        text: "✕"
                        font.bold: true
                        font.pixelSize: 14
                        color: "white"
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }

                    background: Rectangle {
                        color: closeButton.pressed ? "#cc2929" : (closeButton.hovered ? "#ff4d4d" : "#d63333")
                        radius: 15
                    }

                    onClicked: {
                        leaveWindowFullScreen();
                        playbackWindow.close();
                    }

                    ToolTip.delay: Compact.toolTipDelay
                    ToolTip.timeout: Compact.toolTipTimeout
                    ToolTip.visible: closeButton.hovered
                    ToolTip.text: qsTr("LNG_00121")
                }

                Button {
                    id: pinButton
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    Layout.alignment: Qt.AlignVCenter
                    hoverEnabled: true

                    property bool isPinned: !playbackWindow.topBarAutoCollapse

                    contentItem: Image {
                        anchors.centerIn: parent
                        width: 16
                        height: 16
                        rotation: pinButton.isPinned ? 0 : -45

                        Behavior on rotation {
                            NumberAnimation { duration: 150; easing.type: Easing.InOutQuad }
                        }

                        source: {
                            var colorStr = pinButton.isPinned
                                ? (pinButton.hovered ? "%23ffb703" : "%23ff7a00")
                                : (pinButton.hovered ? "%23ffcc66" : "%23e0a96d");
                            if (pinButton.isPinned) {
                                return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='" + colorStr + "' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><line x1='12' x2='12' y1='17' y2='22'></line><path d='M5 17h14v-1.76a2 2 0 0 0-.44-1.24l-2.78-3.56A2 2 0 0 1 15 9.2V5a2 2 0 0 0-2-2h-2a2 2 0 0 0-2 2v4.2a2 2 0 0 1-.78 1.24L5.44 14a2 2 0 0 0-.44 1.24Z'></path></svg>";
                            } else {
                                return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><line x1='12' x2='12' y1='17' y2='22'></line><path d='M5 17h14v-1.76a2 2 0 0 0-.44-1.24l-2.78-3.56A2 2 0 0 1 15 9.2V5a2 2 0 0 0-2-2h-2a2 2 0 0 0-2 2v4.2a2 2 0 0 1-.78 1.24L5.44 14a2 2 0 0 0-.44 1.24Z'></path></svg>";
                            }
                        }
                    }

                    background: Rectangle {
                        color: pinButton.pressed ? "#cc121214" : (pinButton.hovered ? "#3a4550" : "#1c242c")
                        radius: 15
                        border.color: pinButton.isPinned
                            ? (pinButton.hovered ? "#ffb703" : "#ff7a00")
                            : (pinButton.hovered ? "#e0a96d" : "#2a3540")
                        border.width: 1
                    }

                    onClicked: {
                        var next = !rootWindow.viewSettings.showTopBarByDefault;
                        rootWindow.viewSettings.showTopBarByDefault = next;
                        Context.writeSetting("View", "showTopBarByDefault", next);
                    }

                    ToolTip.delay: Compact.toolTipDelay
                    ToolTip.timeout: Compact.toolTipTimeout
                    ToolTip.visible: pinButton.hovered
                    ToolTip.text: pinButton.isPinned ? qsTr("LNG_00120") : qsTr("LNG_00119")
                }

                Button {
                    id: fullScreenBtn
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    Layout.alignment: Qt.AlignVCenter
                    hoverEnabled: true

                    property bool isActive: playbackWindow.visibility === Window.FullScreen

                    contentItem: Image {
                        anchors.centerIn: parent
                        width: 16
                        height: 16
                        source: {
                            var colorStr = fullScreenBtn.hovered ? "%2300f5d4" : (fullScreenBtn.isActive ? "%2300f5d4" : "%2300b09b");
                            if (fullScreenBtn.isActive) {
                                return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><path d='m14 10 7-7m-7 7h6m-6 0V4M10 14 3 21m7-7H4m6 0v6M14 14l7 7m-7-7v6m0-6h6M10 10 3 3m7 7V4m0 6H4'></path></svg>";
                            } else {
                                return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><path d='m21 21-6-6m6 6V15m0 6h-6M3 3l6 6M3 3v6M3 3h6M3 21l6-6M3 21v-6M3 21h6M21 3l-6 6M21 3v6M21 3h-6'></path></svg>";
                            }
                        }
                    }

                    background: Rectangle {
                        color: fullScreenBtn.pressed ? "#cc121214" : (fullScreenBtn.hovered ? "#3a4550" : "#1c242c")
                        radius: 15
                        border.color: fullScreenBtn.hovered ? "#00f5d4" : "#2a3540"
                        border.width: 1
                    }

                    onClicked: {
                        toggleWindowFullScreen();
                    }

                    ToolTip.delay: Compact.toolTipDelay
                    ToolTip.timeout: Compact.toolTipTimeout
                    ToolTip.visible: fullScreenBtn.hovered
                    ToolTip.text: fullScreenBtn.isActive ? qsTr("LNG_00118") : qsTr("LNG_00117")
                }

                Button {
                    id: sidebarToggleBtn
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    Layout.alignment: Qt.AlignVCenter
                    hoverEnabled: true

                    contentItem: Image {
                        anchors.centerIn: parent
                        width: 16
                        height: 16
                        sourceSize.width: 16
                        sourceSize.height: 16
                        fillMode: Image.PreserveAspectFit
                        source: {
                            var colorStr = playbackWindow.sidebarVisible
                                ? (sidebarToggleBtn.hovered ? "%2300f5d4" : "%2300b4d8")
                                : (sidebarToggleBtn.hovered ? "%238898a6" : "%235a738e");
                            if (playbackWindow.sidebarVisible) {
                                return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='3' width='18' height='18' rx='2' ry='2'></rect><line x1='9' y1='3' x2='9' y2='21'></line><path d='M3 3h6v18H3z' fill='" + colorStr + "' fill-opacity='0.2'></path></svg>";
                            } else {
                                return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='3' width='18' height='18' rx='2' ry='2' stroke-dasharray='4,3'></rect></svg>";
                            }
                        }
                    }

                    background: Rectangle {
                        color: sidebarToggleBtn.pressed ? "#cc121214" : (sidebarToggleBtn.hovered ? "#3a4550" : "#1c242c")
                        radius: 15
                        border.color: playbackWindow.sidebarVisible
                            ? (sidebarToggleBtn.hovered ? "#00f5d4" : "#00b4d8")
                            : (sidebarToggleBtn.hovered ? "#8898a6" : "#2a3540")
                        border.width: 1
                    }

                    onClicked: {
                        playbackWindow.sidebarVisible = !playbackWindow.sidebarVisible;
                    }

                    ToolTip.delay: Compact.toolTipDelay
                    ToolTip.timeout: Compact.toolTipTimeout
                    ToolTip.visible: sidebarToggleBtn.hovered
                    ToolTip.text: playbackWindow.sidebarVisible ? qsTr("LNG_00116") : qsTr("LNG_00115")
                }

                Button {
                    id: timelineToggleBtn
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    Layout.alignment: Qt.AlignVCenter
                    hoverEnabled: true

                    contentItem: Image {
                        anchors.centerIn: parent
                        width: 16
                        height: 16
                        sourceSize.width: 16
                        sourceSize.height: 16
                        fillMode: Image.PreserveAspectFit
                        source: {
                            var colorStr = !playbackWindow.hideTimelineOption
                                ? (timelineToggleBtn.hovered ? "%232ecc71" : "%2320bf6b")
                                : (timelineToggleBtn.hovered ? "%238898a6" : "%235a738e");
                            if (!playbackWindow.hideTimelineOption) {
                                return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='12' cy='12' r='10'></circle><polyline points='12 6 12 12 16 14'></polyline></svg>";
                            } else {
                                return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='12' cy='12' r='10'></circle><polyline points='12 6 12 12 16 14'></polyline><line x1='4' y1='4' x2='20' y2='20'></line></svg>";
                            }
                        }
                    }

                    background: Rectangle {
                        color: timelineToggleBtn.pressed ? "#cc121214" : (timelineToggleBtn.hovered ? "#3a4550" : "#1c242c")
                        radius: 15
                        border.color: !playbackWindow.hideTimelineOption
                            ? (timelineToggleBtn.hovered ? "#2ecc71" : "#20bf6b")
                            : (timelineToggleBtn.hovered ? "#8898a6" : "#2a3540")
                        border.width: 1
                    }

                    onClicked: {
                        playbackWindow.hideTimelineOption = !playbackWindow.hideTimelineOption;
                    }

                    ToolTip.delay: Compact.toolTipDelay
                    ToolTip.timeout: Compact.toolTipTimeout
                    ToolTip.visible: timelineToggleBtn.hovered
                    ToolTip.text: playbackWindow.hideTimelineOption ? qsTr("LNG_00114") : qsTr("LNG_00113")
                }

                Rectangle {
                    width: 1
                    height: 20
                    color: "#2a3540"
                    Layout.alignment: Qt.AlignVCenter
                    Layout.leftMargin: 6
                    Layout.rightMargin: 6
                }

                Button {
                    id: openRecordingsFolderBtn
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    Layout.alignment: Qt.AlignVCenter
                    hoverEnabled: true

                    contentItem: Image {
                        anchors.centerIn: parent
                        width: 18
                        height: 18
                        sourceSize.width: 18
                        sourceSize.height: 18
                        fillMode: Image.PreserveAspectFit
                        source: {
                            var colorStr = openRecordingsFolderBtn.hovered ? "%2300f5d4" : "%238898a6";
                            return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M23 7l-7 5 7 5V7z'></path><rect x='1' y='5' width='15' height='14' rx='2' ry='2'></rect></svg>";
                        }
                    }

                    background: Rectangle {
                        color: openRecordingsFolderBtn.pressed ? "#cc121214" : (openRecordingsFolderBtn.hovered ? "#3a4550" : "#1c242c")
                        radius: 15
                        border.color: openRecordingsFolderBtn.hovered ? "#00f5d4" : "#2a3540"
                        border.width: 1
                    }

                    onClicked: {
                        var path = getVideoPath();
                        if (path !== "") {
                            Context.openLocalFolder(path);
                        }
                    }

                    ToolTip.delay: Compact.toolTipDelay
                    ToolTip.timeout: Compact.toolTipTimeout
                    ToolTip.visible: openRecordingsFolderBtn.hovered
                    ToolTip.text: qsTr("LNG_00112")
                }

                Button {
                    id: openSnapshotsFolderBtn
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    Layout.alignment: Qt.AlignVCenter
                    hoverEnabled: true

                    contentItem: Image {
                        anchors.centerIn: parent
                        width: 18
                        height: 18
                        sourceSize.width: 18
                        sourceSize.height: 18
                        fillMode: Image.PreserveAspectFit
                        source: {
                            var colorStr = openSnapshotsFolderBtn.hovered ? "%23ff7a00" : "%238898a6";
                            return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M23 19a2 2 0 0 1-2 2H3a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h4l2-3h6l2 3h4a2 2 0 0 1 2 2z'></path><circle cx='12' cy='13' r='4'></circle></svg>";
                        }
                    }

                    background: Rectangle {
                        color: openSnapshotsFolderBtn.pressed ? "#cc121214" : (openSnapshotsFolderBtn.hovered ? "#3a4550" : "#1c242c")
                        radius: 15
                        border.color: openSnapshotsFolderBtn.hovered ? "#ff7a00" : "#2a3540"
                        border.width: 1
                    }

                    onClicked: {
                        var path = getSnapshotPath();
                        if (path !== "") {
                            Context.openLocalFolder(path);
                        }
                    }

                    ToolTip.delay: Compact.toolTipDelay
                    ToolTip.timeout: Compact.toolTipTimeout
                    ToolTip.visible: openSnapshotsFolderBtn.hovered
                    ToolTip.text: qsTr("LNG_00111")
                }

                Rectangle {
                    width: 1
                    height: 20
                    color: "#2a3540"
                    Layout.alignment: Qt.AlignVCenter
                    Layout.leftMargin: 6
                    Layout.rightMargin: 6
                }

                Repeater {
                    model: ["1x1", "1x2", "2x1", "2x2"]
                    delegate: Button {
                        id: gridBtn
                        text: modelData
                        Layout.preferredWidth: 34
                        Layout.preferredHeight: 30
                        Layout.alignment: Qt.AlignVCenter
                        hoverEnabled: true

                        property bool isActive: {
                            if (modelData === "1x1") return gridLayoutColumns === 1 && gridLayoutRows === 1;
                            if (modelData === "1x2") return gridLayoutColumns === 1 && gridLayoutRows === 2;
                            if (modelData === "2x1") return gridLayoutColumns === 2 && gridLayoutRows === 1;
                            if (modelData === "2x2") return gridLayoutColumns === 2 && gridLayoutRows === 2;
                            return false;
                        }

                        contentItem: Text {
                            text: gridBtn.text
                            font.bold: true
                            font.pixelSize: 10
                            color: gridBtn.isActive ? "#121214" : (gridBtn.hovered ? "#ffffff" : "#8898a6")
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }

                        background: Rectangle {
                            color: gridBtn.isActive ? "#00f5d4" : (gridBtn.pressed ? "#cc121214" : (gridBtn.hovered ? "#3a4550" : "#1c242c"))
                            radius: 15
                            border.color: gridBtn.isActive ? "#00f5d4" : (gridBtn.hovered ? "#8898a6" : "#2a3540")
                            border.width: 1
                        }

                        onClicked: {
                            if (modelData === "1x1") {
                                gridLayoutColumns = 1;
                                gridLayoutRows = 1;
                            } else if (modelData === "1x2") {
                                gridLayoutColumns = 1;
                                gridLayoutRows = 2;
                            } else if (modelData === "2x1") {
                                gridLayoutColumns = 2;
                                gridLayoutRows = 1;
                            } else if (modelData === "2x2") {
                                gridLayoutColumns = 2;
                                gridLayoutRows = 2;
                            }

                            var maxCams = gridLayoutColumns * gridLayoutRows;
                            resizeActivePlayersList(maxCams);
                        }
                    }
                }
            }
        }
    }

    // Top edge mouse detection area for sliding bar
    MouseArea {
        id: hoverArea
        height: 12
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        hoverEnabled: true
        z: 9998
        onContainsMouseChanged: {
            if (containsMouse) {
                keepVisibleTimer.stop();
            } else if (!topToolBarMouseArea.containsMouse) {
                keepVisibleTimer.start();
            }
        }
    }

    SnapshotSavedDialog {
        id: rootSnapshotSavedDialog
        z: 99999
    }

}
