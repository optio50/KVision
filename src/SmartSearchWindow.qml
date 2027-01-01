import QtQuick 2.15
import QtQuick.Window 2.11
import QtQuick.Controls 2.4
import QtQuick.Layouts 1.11
import CCTV_Viewer.Core 1.0
import CCTV_Viewer.Hikvision 1.0
import CCTV_Viewer.Utils 1.0

Window {
    id: smartWindow
    width: 860
    height: 920
    title: savedSearch ? qsTr("AI search") : qsTr("Smart search")
    color: "#10161c"
    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowCloseButtonHint | Qt.WindowMinimizeButtonHint

    property int batchStart: 0
    property int batchCount: 0
    property int batchGot: 0
    property int nextToken: 0
    property bool busy: false
    property bool ranking: false
    property int rankToken: 0
    property int selectedIndex: -1
    property string note: ""
    property string gapNote: ""
    property var results: []
    property bool cropToTarget: true
    property bool savedSearch: false
    property bool indexNote: false
    property bool pinPictures: false
    property bool openedOnce: false
    property bool resultsSpanDays: false
    property bool spanShortened: false
    property var checkedKeys: ({})
    property var groups: []
    property var jobs: []
    property int jobIndex: 0
    property var merged: []
    property bool sawNewest: false
    property bool sawStoredNote: false
    property date startDay: new Date()
    property date endDay: new Date()
    property var rangeStart: null
    property var rangeEnd: null
    property string picking: "start"
    property bool pickingSaved: false
    property var monthFetching: ({})
    property int calendarRev: 0
    property var pictureViewers: []
    // The picture that started the recording. Closing playback brings it forward.
    property var playbackPicture: null
    property bool aiStartSet: false
    property bool aiEndSet: false
    property date aiStartDay: new Date()
    property date aiEndDay: new Date()
    property var aiPictureDays: ({})
    property bool searchedStartSet: false
    property bool searchedEndSet: false
    property bool likeSearch: false
    property date searchedStartDay: new Date()
    property date searchedEndDay: new Date()

    readonly property var monthAbbr: ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"]
    readonly property var monthNames: ["January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"]
    readonly property var weekdayNames: ["Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"]

    function today() {
        var now = new Date();
        return new Date(now.getFullYear(), now.getMonth(), now.getDate());
    }

    function formatDay(d) {
        return d.getDate() + " " + monthAbbr[d.getMonth()] + " " + d.getFullYear();
    }

    function shiftDay(d, delta) {
        var n = new Date(d.getFullYear(), d.getMonth(), d.getDate());
        n.setDate(n.getDate() + delta);
        return n;
    }

    // Same rule as smartSearchStartDay: seven inclusive calendar days.
    function clampDays(start, end) {
        var s = new Date(start.getFullYear(), start.getMonth(), start.getDate());
        var e = new Date(end.getFullYear(), end.getMonth(), end.getDate());
        if (e.getTime() < s.getTime()) {
            var swap = s;
            s = e;
            e = swap;
        }
        var earliest = new Date(e.getFullYear(), e.getMonth(), e.getDate());
        earliest.setDate(earliest.getDate() - 6);
        var shortened = s.getTime() < earliest.getTime();
        if (shortened)
            s = earliest;
        return { "start": s, "end": e, "shortened": shortened };
    }

    function sameDay(a, b) {
        return a.getFullYear() === b.getFullYear() && a.getMonth() === b.getMonth() && a.getDate() === b.getDate();
    }

    function reloadGroups() {
        var list = [];
        try {
            var raw = (typeof rootWindow !== "undefined" && rootWindow) ? (rootWindow.hikvisionRecordersJson || "[]") : "[]";
            list = JSON.parse(raw);
        } catch (e) {
            list = [];
        }
        // Pasted RTSP streams have no recorder search. Recorders first, then a camera on its own.
        list = Utils.sortRecordersForArchive(list);
        var built = [];
        for (var i = 0; i < list.length; ++i) {
            var rec = list[i];
            if (!rec || !rec.ip)
                continue;
            var cams = [];
            var src = rec.cameras || [];
            for (var j = 0; j < src.length; ++j) {
                var cam = src[j];
                if (!cam || !cam.channelId)
                    continue;
                cams.push({
                    "key": rec.ip + "#" + cam.channelId,
                    "channelId": cam.channelId,
                    "name": cam.customName || cam.name || (qsTr("Camera ") + cam.channelId)
                });
            }
            if (cams.length === 0)
                continue;
            built.push({
                "ip": rec.ip,
                "name": rec.name || rec.ip,
                "httpPort": rec.httpPort || 80,
                "username": rec.username || "",
                "password": rec.password || "",
                "cameras": cams
            });
        }
        groups = built;
    }

    function cameraNameForKey(key) {
        for (var i = 0; i < groups.length; ++i) {
            var cams = groups[i].cameras || [];
            for (var j = 0; j < cams.length; ++j) {
                if (cams[j].key === key)
                    return cams[j].name;
            }
        }
        return key;
    }

    function tickedCount() {
        var n = 0;
        for (var k in checkedKeys)
            if (checkedKeys[k])
                ++n;
        return n;
    }

    function summaryText() {
        var n = 0;
        var only = "";
        for (var k in checkedKeys) {
            if (!checkedKeys[k])
                continue;
            ++n;
            only = k;
        }
        var who = n === 0 ? qsTr("No camera selected")
                : (n === 1 ? cameraNameForKey(only) : qsTr("%1 cameras").arg(n));
        var days = formatDay(startDay);
        if (!sameDay(startDay, endDay))
            days = formatDay(startDay) + "  –  " + formatDay(endDay);
        return who + "  ·  " + days;
    }

    function loadChecked() {
        var raw = String(Context.readSetting("View", "smartSearchCameras", ""));
        var map = {};
        var parts = raw.split(",");
        for (var i = 0; i < parts.length; ++i) {
            if (parts[i] !== "")
                map[parts[i]] = true;
        }
        checkedKeys = map;
    }

    function saveChecked() {
        var keys = [];
        for (var k in checkedKeys)
            if (checkedKeys[k])
                keys.push(k);
        Context.writeSetting("View", "smartSearchCameras", keys.join(","));
    }

    function setCamera(key, on) {
        var next = Object.assign({}, checkedKeys);
        next[key] = on;
        checkedKeys = next;
        saveChecked();
    }

    function setGroup(group, on) {
        var next = Object.assign({}, checkedKeys);
        var cams = group.cameras || [];
        for (var i = 0; i < cams.length; ++i)
            next[cams[i].key] = on;
        checkedKeys = next;
        saveChecked();
    }

    function openFromToolbar() {
        reloadGroups();
        if (!openedOnce) {
            var day = today();
            startDay = day;
            endDay = day;
            loadChecked();
            openedOnce = true;
        }
        show();
        raise();
        requestActivate();
    }

    function openFromPlayback(playback) {
        reloadGroups();
        openedOnce = true;
        if (playback && playback.currentDate) {
            var day = new Date(playback.currentDate.getFullYear(), playback.currentDate.getMonth(), playback.currentDate.getDate());
            startDay = day;
            endDay = day;
        }
        var next = {};
        var playbackRec = playback ? playback.selectedRecorder : null;
        var one = playback ? playback.selectedSmartCamera : null;
        var key = playback ? (playback.smartSelectionKey || "") : "";
        if (key.indexOf("cam:") === 0 && one && one.channelId && playbackRec && playbackRec.ip) {
            next[playbackRec.ip + "#" + one.channelId] = true;
        } else if (playbackRec && playbackRec.ip && playbackRec.cameras) {
            var cams = playbackRec.cameras;
            for (var i = 0; i < cams.length; ++i) {
                if (cams[i] && cams[i].channelId)
                    next[playbackRec.ip + "#" + cams[i].channelId] = true;
            }
        } else if (playback && playback.recorderInfo && playback.recorderInfo.ip && playback.channelId > 0) {
            next[playback.recorderInfo.ip + "#" + playback.channelId] = true;
        }
        if (Object.keys(next).length > 0) {
            checkedKeys = next;
            saveChecked();
        } else {
            loadChecked();
        }
        show();
        raise();
        requestActivate();
    }

    function selectedJobs() {
        var out = [];
        for (var i = 0; i < groups.length; ++i) {
            var g = groups[i];
            var channels = [];
            var cams = g.cameras || [];
            for (var j = 0; j < cams.length; ++j) {
                if (!checkedKeys[cams[j].key])
                    continue;
                channels.push({ "channelId": cams[j].channelId, "name": cams[j].name });
            }
            if (channels.length === 0)
                continue;
            out.push({
                "name": g.name,
                "recorder": {
                    "ip": g.ip,
                    "name": g.name,
                    "httpPort": g.httpPort,
                    "username": g.username,
                    "password": g.password
                },
                "channels": channels
            });
        }
        return out;
    }

    function anyType() {
        return humanBox.checked || vehicleBox.checked || faceBox.checked || otherBox.checked
                || lineBox.checked || intrusionBox.checked || entranceBox.checked;
    }

    function stopRank() {
        ClipRank.cancel();
        ranking = false;
        gapNote = "";
        rankToken = rankToken + 1;
    }

    function applySavedHits(hits, finished) {
        var keepKey = "";
        var keepRect = false;
        if (selectedIndex >= 0 && selectedIndex < results.length) {
            keepKey = results[selectedIndex].indexKey || "";
            keepRect = results[selectedIndex].showRectangle === true;
        }
        var hadPicture = results.length > 0 && !!results[0].image;
        var list = [];
        var newIndex = -1;
        var i;
        for (i = 0; i < hits.length; ++i) {
            var src = hits[i];
            list.push({
                "image": src.image || "",
                "timeMs": src.timeMs || 0,
                "kind": src.kind || "",
                "detail": src.detail || "",
                "cameraName": src.cameraName || "",
                "channelId": src.channelId || 0,
                "recorderIp": src.recorderIp || "",
                "indexKey": src.indexKey || "",
                "indexKeyFull": src.indexKeyFull || "",
                "logNote": src.logNote || "",
                "showRectangle": src.showRectangle === true
            });
            if (keepKey !== "" && (src.indexKey || "") === keepKey
                    && (src.showRectangle === true) === keepRect)
                newIndex = list.length - 1;
        }
        results = list;
        resultsSpanDays = true;
        if (newIndex >= 0)
            selectedIndex = newIndex;
        else if (!hadPicture && list.length > 0) {
            selectedIndex = -1;
            showFirstPicture();
        } else if (finished && newIndex < 0)
            selectedIndex = -1;
        if (list.length > 0)
            note = savedResultNote();
        else if (gapNote.length > 0)
            note = "";
        else if (finished)
            note = qsTr("No saved pictures have a description yet.");
        if (finished)
            ranking = false;
    }

    function useRecorderSearch() {
        if (!savedSearch)
            return;
        stopRank();
        likeSearch = false;
        savedSearch = false;
        results = [];
        selectedIndex = -1;
        note = "";
        placeFindRow();
    }

    function placeFindRow() {
        var home = savedSearch ? aiFindSlot : rankRow;
        if (rankLayout.parent === home)
            return;
        // A new parent clears anchors, so the row is filled again or it has no size.
        rankLayout.parent = home;
        rankLayout.anchors.fill = home;
    }

    function useSavedSearch() {
        if (savedSearch)
            return;
        stopRank();
        batchStart = nextToken + 1;
        nextToken = batchStart;
        batchCount = 0;
        batchGot = 0;
        busy = false;
        likeSearch = false;
        savedSearch = true;
        results = [];
        selectedIndex = -1;
        note = qsTr("Type a few words. This looks at saved pictures, not the recorder.");
        placeFindRow();
    }

    function clearAiDays() {
        aiStartSet = false;
        aiEndSet = false;
    }

    function aiDayKey(year, month0, day) {
        var month = month0 + 1;
        var monthText = month < 10 ? "0" + month : "" + month;
        var dayText = day < 10 ? "0" + day : "" + day;
        return year + "-" + monthText + "-" + dayText;
    }

    function refreshAiDays() {
        var list = PictureIndex.savedPictureDays();
        var map = {};
        var i;
        for (i = 0; i < list.length; ++i)
            map[list[i]] = true;
        aiPictureDays = map;
        calendarRev = calendarRev + 1;
    }

    function savedResultNote() {
        var days = qsTr("Cameras, days, and tags were not used.");
        var span = "";
        if (searchedStartSet || searchedEndSet) {
            days = qsTr("Cameras and tags were not used.");
            if (searchedStartSet && searchedEndSet) {
                span = sameDay(searchedStartDay, searchedEndDay)
                        ? formatDay(searchedStartDay)
                        : formatDay(searchedStartDay) + qsTr(" to ") + formatDay(searchedEndDay);
            } else if (searchedStartSet) {
                span = qsTr("from ") + formatDay(searchedStartDay);
            } else {
                span = qsTr("through ") + formatDay(searchedEndDay);
            }
        }
        var lead = "";
        if (likeSearch) {
            lead = span.length
                    ? qsTr("Pictures like the one you chose, closest first, %1.").arg(span)
                    : qsTr("Pictures like the one you chose, closest first.");
        } else {
            lead = span.length
                    ? qsTr("Highest ranking pictures first, %1.").arg(span)
                    : qsTr("Highest ranking pictures first.");
        }
        return lead + " " + days + " " + qsTr("Double-click to play from that time.");
    }

    function showMoreLike(index) {
        if (!savedSearch || ranking)
            return;
        if (index < 0 || index >= results.length)
            return;
        var card = results[index];
        var key = card.indexKey || "";
        if (key === "") {
            note = qsTr("This picture has no description.");
            return;
        }
        var rectangle = card.showRectangle === true;
        stopRank();
        ranking = true;
        rankToken = rankToken + 1;
        likeSearch = true;
        results = [];
        selectedIndex = -1;
        pinPictures = false;
        pageFlick.contentY = 0;
        var startMs = 0;
        var endMs = 0;
        if (searchedStartSet)
            startMs = new Date(searchedStartDay.getFullYear(), searchedStartDay.getMonth(), searchedStartDay.getDate()).getTime();
        if (searchedEndSet) {
            var next = new Date(searchedEndDay.getFullYear(), searchedEndDay.getMonth(), searchedEndDay.getDate());
            next.setDate(next.getDate() + 1);
            endMs = next.getTime();
        }
        note = qsTr("Looking for pictures like this one.");
        gapNote = "";
        ClipRank.rankSavedLike(key, rectangle, rankToken, startMs, endMs);
    }

    function searchSaved() {
        var words = rankField.text.trim();
        if (!words || ranking)
            return;
        stopRank();
        ranking = true;
        rankToken = rankToken + 1;
        likeSearch = false;
        results = [];
        selectedIndex = -1;
        pinPictures = false;
        pageFlick.contentY = 0;
        searchedStartSet = aiStartSet;
        searchedEndSet = aiEndSet;
        searchedStartDay = aiStartDay;
        searchedEndDay = aiEndDay;
        var startMs = 0;
        var endMs = 0;
        if (aiStartSet)
            startMs = new Date(aiStartDay.getFullYear(), aiStartDay.getMonth(), aiStartDay.getDate()).getTime();
        if (aiEndSet) {
            var next = new Date(aiEndDay.getFullYear(), aiEndDay.getMonth(), aiEndDay.getDate());
            next.setDate(next.getDate() + 1);
            endMs = next.getTime();
        }
        note = qsTr("Searching saved pictures.");
        gapNote = "";
        ClipRank.rankSaved(words, rankToken, startMs, endMs);
    }

    function rankPictures() {
        var words = rankField.text.trim();
        if (!words || busy || ranking || results.length === 0 || !results[0].image)
            return;
        var paths = [];
        var keys = [];
        for (var i = 0; i < results.length; ++i) {
            var full = results[i].fullImage || "";
            var crop = results[i].image || "";
            var useFull = !cropToTarget && full !== "";
            paths.push((useFull ? full : crop) || "");
            var key = useFull ? (results[i].indexKeyFull || "") : (results[i].indexKey || "");
            keys.push(key || "");
        }
        ranking = true;
        rankToken = rankToken + 1;
        note = qsTr("Asking natural language picture search…");
        ClipRank.rank(words, paths, keys, rankToken);
    }

    function runSearch() {
        stopRank();
        if (!anyType()) {
            note = qsTr("Choose at least one: human, vehicle, face, other, or an event.");
            return;
        }
        reloadGroups();
        var picked = selectedJobs();
        if (picked.length === 0) {
            note = qsTr("Choose a camera.");
            results = [];
            selectedIndex = -1;
            return;
        }
        var span = clampDays(startDay, endDay);
        startDay = span.start;
        endDay = span.end;
        spanShortened = span.shortened;
        resultsSpanDays = !sameDay(span.start, span.end);
        rangeStart = span.start;
        rangeEnd = new Date(span.end.getFullYear(), span.end.getMonth(), span.end.getDate(), 23, 59, 59);
        jobs = picked;
        jobIndex = 0;
        merged = [];
        results = [];
        selectedIndex = -1;
        sawNewest = false;
        sawStoredNote = false;
        batchStart = nextToken + 1;
        nextToken = batchStart;
        batchCount = picked.length;
        batchGot = 0;
        busy = true;
        pinPictures = false;
        pageFlick.contentY = 0;
        searchNext();
    }

    // After the pictures are in the list, scroll the form up until the first
    // picture sits at the top. A short list stops at the end of the scroll.
    function showFirstPicture() {
        if (!results.length || !results[0].image)
            return;
        pinPictures = true;
        applyPicturePin();
    }

    function applyPicturePin() {
        if (!pinPictures)
            return;
        var top = pageCol.implicitHeight;
        var limit = Math.max(0, pageFlick.contentHeight - pageFlick.height);
        var y = Math.min(Math.max(0, top), limit);
        if (Math.abs(pageFlick.contentY - y) > 0.5)
            pageFlick.contentY = y;
        if (pageFlick.resultsExtent >= grid.cellHeight && (y >= top - 1 || limit + 1 < top))
            pinPictures = false;
    }

    function searchNext() {
        if (jobIndex >= jobs.length)
            return;
        var job = jobs[jobIndex];
        var ticket = batchStart + jobIndex;
        nextToken = ticket;
        note = qsTr("Searching %1…").arg(job.name);
        HikvisionISAPI.searchSmartTargets(job.recorder, job.channels, rangeStart, rangeEnd,
                                           humanBox.checked, vehicleBox.checked, faceBox.checked, otherBox.checked,
                                           lineBox.checked, intrusionBox.checked, entranceBox.checked,
                                           ticket, batchStart);
    }

    function finishMerge() {
        var list = merged.slice();
        list.sort(function(a, b) { return (b.timeMs || 0) - (a.timeMs || 0); });
        results = list;
        selectedIndex = -1;
        var text = spanShortened ? qsTr("The search covers seven days. ") : "";
        if (list.length === 0) {
            text += qsTr("No pictures for this time.");
        } else if (sawStoredNote && !list[0].image) {
            text += qsTr("Smart-search pictures are not stored on this camera. %1 event recordings. Double-click one to play from that time. KVision's Detection events may have the properly tagged event for the video timestamp.").arg(list.length);
        } else {
            text += qsTr("%1 pictures. Click one to select it. Double-click to play from that time.").arg(list.length);
        }
        if (sawNewest)
            text += " " + qsTr("These are the newest pictures in the span.");
        note = text;
        busy = false;
        showFirstPicture();
    }

    // One camera from each recorder. Ticked cameras win. Otherwise the first camera,
    // so the calendar can still show days before anything is ticked.
    function probeList() {
        var out = [];
        var anyTicked = tickedCount() > 0;
        for (var i = 0; i < groups.length; ++i) {
            var g = groups[i];
            var cams = g.cameras || [];
            var chosen = null;
            for (var j = 0; j < cams.length; ++j) {
                if (anyTicked) {
                    if (checkedKeys[cams[j].key]) {
                        chosen = cams[j];
                        break;
                    }
                } else if (!chosen) {
                    chosen = cams[j];
                }
            }
            if (!chosen)
                continue;
            out.push({
                "ip": g.ip,
                "channelId": chosen.channelId,
                "httpPort": g.httpPort,
                "username": g.username || "",
                "password": g.password || "",
                "name": g.name
            });
        }
        return out;
    }

    function availKey(ip, channelId, year, month0) {
        return ip + "_" + channelId + "_" + year + "-" + month0;
    }

    function cacheList(ip, channelId, year, month0) {
        var rev = calendarRev;
        if (rev < 0)
            return null;
        if (typeof rootWindow === "undefined" || !rootWindow)
            return null;
        var cache = rootWindow.monthAvailabilitiesCache || {};
        var list = cache[availKey(ip, channelId, year, month0)];
        return list === undefined ? null : list;
    }

    function listHasDay(list, day) {
        if (!list)
            return false;
        for (var i = 0; i < list.length; ++i) {
            if (Number(list[i]) === day)
                return true;
        }
        return false;
    }

    // A day is offered when any recorder has video then. The recorder with the
    // longer history supplies the older days.
    function dayHasData(year, month0, day) {
        if (day <= 0)
            return false;
        if (pickingSaved)
            return aiPictureDays[aiDayKey(year, month0, day)] === true;
        var probes = probeList();
        for (var i = 0; i < probes.length; ++i) {
            if (listHasDay(cacheList(probes[i].ip, probes[i].channelId, year, month0), day))
                return true;
        }
        return false;
    }

    function isChosenDay(year, month0, day) {
        if (day <= 0)
            return false;
        function match(d) {
            return d.getFullYear() === year && d.getMonth() === month0 && d.getDate() === day;
        }
        return match(startDay) || match(endDay);
    }

    function fetchMonth(year, month0) {
        var probes = probeList();
        for (var i = 0; i < probes.length; ++i) {
            var p = probes[i];
            var key = availKey(p.ip, p.channelId, year, month0);
            if (cacheList(p.ip, p.channelId, year, month0) !== null)
                continue;
            if (monthFetching[key] === true)
                continue;
            var next = Object.assign({}, monthFetching);
            next[key] = true;
            monthFetching = next;
            HikvisionISAPI.searchMonthAvailability({
                "ip": p.ip,
                "name": p.name,
                "httpPort": p.httpPort || 80,
                "username": p.username,
                "password": p.password
            }, p.channelId, year, month0 + 1);
        }
    }

    function openCalendar(which) {
        pickingSaved = savedSearch;
        if (pickingSaved) {
            picking = which;
            var startShown = aiStartSet ? aiStartDay : today();
            var endShown = aiEndSet ? aiEndDay : today();
            calendarPopup.startYear = startShown.getFullYear();
            calendarPopup.startMonth = startShown.getMonth();
            calendarPopup.endYear = endShown.getFullYear();
            calendarPopup.endMonth = endShown.getMonth();
            calendarPopup.updateDaysModel();
            calendarPopup.open();
            Qt.callLater(refreshAiDays);
            return;
        }
        reloadGroups();
        picking = which;
        calendarPopup.startYear = startDay.getFullYear();
        calendarPopup.startMonth = startDay.getMonth();
        calendarPopup.endYear = endDay.getFullYear();
        calendarPopup.endMonth = endDay.getMonth();
        calendarPopup.updateDaysModel();
        calendarPopup.open();
        fetchMonth(calendarPopup.startYear, calendarPopup.startMonth);
        fetchMonth(calendarPopup.endYear, calendarPopup.endMonth);
    }

    function chooseDay(which, year, month0, day) {
        if (!dayHasData(year, month0, day))
            return;
        var d = new Date(year, month0, day);
        if (pickingSaved) {
            if (which === "end") {
                aiEndDay = d;
                aiEndSet = true;
            } else {
                aiStartDay = d;
                aiStartSet = true;
            }
            if (aiStartSet && aiEndSet && aiEndDay.getTime() < aiStartDay.getTime()) {
                var swapDay = aiStartDay;
                aiStartDay = aiEndDay;
                aiEndDay = swapDay;
            }
            return;
        }
        if (which === "end")
            endDay = d;
        else
            startDay = d;
    }

    function calendarDayChosen(which, year, month0, day) {
        if (day <= 0)
            return false;
        var chosen = which === "end" ? endDay : startDay;
        if (pickingSaved) {
            if (which === "end") {
                if (!aiEndSet)
                    return false;
                chosen = aiEndDay;
            } else {
                if (!aiStartSet)
                    return false;
                chosen = aiStartDay;
            }
        }
        return chosen.getFullYear() === year && chosen.getMonth() === month0 && chosen.getDate() === day;
    }

    function calendarRangeLabel() {
        if (!pickingSaved)
            return formatDay(startDay) + "  –  " + formatDay(endDay);
        var startLabel = aiStartSet ? formatDay(aiStartDay) : qsTr("All");
        var endLabel = aiEndSet ? formatDay(aiEndDay) : qsTr("All");
        return startLabel + "  –  " + endLabel;
    }

    function orderDays() {
        if (endDay.getTime() < startDay.getTime()) {
            var swap = startDay;
            startDay = endDay;
            endDay = swap;
        }
    }

    function rememberMonth(recorderIp, channelId, year, month, daysWithRecords, success) {
        var key = recorderIp + "_" + channelId + "_" + year + "-" + (month - 1);
        var fetching = Object.assign({}, monthFetching);
        delete fetching[key];
        monthFetching = fetching;
        if (success === false)
            return;
        if (typeof rootWindow === "undefined" || !rootWindow)
            return;
        var temp = Object.assign({}, rootWindow.monthAvailabilitiesCache || {});
        temp[key] = daysWithRecords;
        rootWindow.monthAvailabilitiesCache = temp;
        calendarRev = calendarRev + 1;
    }

    function playHit(hit) {
        if (!hit || typeof rootWindow === "undefined" || !rootWindow)
            return false;
        if (hit.logNote) {
            note = hit.logNote;
            return false;
        }
        var ip = hit.recorderIp || "";
        var channel = hit.channelId || 0;
        var when = hit.timeMs || 0;
        if (!ip || channel <= 0 || !when) {
            note = qsTr("This picture does not name a recorder.");
            return false;
        }
        if (!rootWindow.openPlaybackAt(ip, channel, when - 5000)) {
            note = qsTr("This camera's recorder is not in the saved list");
            return false;
        }
        return true;
    }

    function clearPlaybackPicture(view) {
        if (playbackPicture === view)
            playbackPicture = null;
    }

    // Playback closed. The picture that opened it comes back to the front.
    function raisePlaybackPicture() {
        var view = playbackPicture;
        playbackPicture = null;
        if (!view || pictureViewers.indexOf(view) < 0)
            return;
        Qt.callLater(function() {
            if (pictureViewers.indexOf(view) < 0)
                return;
            view.flags = Qt.Window | Qt.WindowStaysOnTopHint;
            view.raise();
            view.requestActivate();
        });
    }

    // The large picture moved. The card in the results follows it.
    function followOpenedPicture(index) {
        if (index < 0 || index >= results.length)
            return;
        selectedIndex = index;
        if (!openedResultIsVisible(index))
            revealResult(index);
    }

    function openedResultIsVisible(index) {
        if (index < 0 || !grid.visible)
            return false;
        var row = Math.floor(index / Math.max(1, grid.resultCols));
        var top = pageCol.implicitHeight + row * grid.cellHeight;
        var bottom = top + grid.cellHeight;
        return top >= pageFlick.contentY && bottom <= pageFlick.contentY + pageFlick.height;
    }

    // The path the card shows. A rectangle card uses the temporary crop.
    function resultPicturePath(row) {
        if (!row)
            return "";
        if (savedSearch) {
            var saved = row.image || "";
            if (!saved)
                return "";
            if (row.showRectangle)
                return PictureIndex.rectangleUrl(saved);
            return "file://" + saved;
        }
        var full = row.fullImage || "";
        var crop = row.image || "";
        var path = (!cropToTarget && full !== "") ? full : crop;
        return path ? ("file://" + path) : "";
    }

    // The window shows the saved file. A rectangle card keeps its crop in the list.
    function resultOpenPath(row) {
        if (!row)
            return "";
        if (savedSearch) {
            var saved = row.image || "";
            return saved ? ("file://" + saved) : "";
        }
        var full = row.fullImage || "";
        var crop = row.image || "";
        var path = full !== "" ? full : crop;
        return path ? ("file://" + path) : "";
    }

    function resultCaption(row) {
        if (!row)
            return "";
        if (row.logNote) {
            var oldLines = [row.logNote];
            if (row.timeMs) {
                var oldWhen = new Date(row.timeMs);
                oldLines.push(Qt.formatDate(oldWhen, "ddd d MMM yyyy") + "  " + Qt.formatTime(oldWhen, "h:mm:ss AP"));
            }
            return oldLines.join("\n");
        }
        var kind = row.kind === "human" ? qsTr("Human")
                 : row.kind === "vehicle" ? qsTr("Vehicle")
                 : row.kind === "face" ? qsTr("Face")
                 : row.kind === "other" ? qsTr("Other")
                 : row.kind === "event" ? qsTr("Event")
                 : (row.kind || "");
        var lines = [];
        if (row.cameraName)
            lines.push(row.cameraName);
        var mid = kind;
        if (row.detail)
            mid = mid ? (mid + "  ·  " + row.detail) : row.detail;
        if (mid)
            lines.push(mid);
        if (row.timeMs) {
            var when = new Date(row.timeMs);
            if (resultsSpanDays || savedSearch)
                lines.push(Qt.formatDate(when, "ddd d MMM yyyy") + "  " + Qt.formatTime(when, "h:mm:ss AP"));
            else
                lines.push(Qt.formatTime(when, "h:mm:ss AP"));
        }
        return lines.length ? lines.join("\n") : (row.label || "");
    }

    // A window created with no parent is not referenced by the scene, and the
    // garbage collector would remove it while it is open.
    function openResultPicture(index) {
        if (index < 0 || index >= results.length)
            return;
        var items = [];
        var start = 0;
        for (var i = 0; i < results.length; ++i) {
            var path = resultOpenPath(results[i]);
            if (!path)
                continue;
            if (i === index)
                start = items.length;
            var title = resultCaption(results[i]).split("\n").join("  ·  ");
            var row = results[i];
            items.push({
                "path": path,
                "title": title !== "" ? title : qsTr("Picture"),
                "resultIndex": i,
                "recorderIp": row.recorderIp || "",
                "channelId": row.channelId || 0,
                "timeMs": row.timeMs || 0,
                "logNote": row.logNote || ""
            });
        }
        if (items.length === 0 || !resultOpenPath(results[index]))
            return;
        var w = pictureWindow.createObject(null, {
            "items": items,
            "shown": start
        });
        if (!w)
            return;
        pictureViewers.push(w);
        w.closed.connect(function() {
            var at = pictureViewers.indexOf(w);
            if (at >= 0)
                pictureViewers.splice(at, 1);
        });
        followOpenedPicture(index);
        w.show();
        w.raise();
        w.requestActivate();
    }

    // The file Open picture shows, as a path on this computer.
    function resultOpenFile(row) {
        var path = resultOpenPath(row);
        if (path.indexOf("file://") === 0)
            path = decodeURIComponent(path.substring(7));
        return path;
    }

    // Copies that file into the snapshot folder. The card is left as it is.
    function saveResultPicture(index) {
        if (index < 0 || index >= results.length)
            return;
        var row = results[index];
        var from = resultOpenFile(row);
        if (!from)
            return;
        var when = row.timeMs ? new Date(row.timeMs) : new Date();
        var channel = (row.channelId === undefined || row.channelId === null) ? "" : row.channelId;
        var path = Utils.snapshotSavePath("", channel, row.cameraName || "", when);
        var tag = String(row.detail || row.kind || "").replace(/[^A-Za-z0-9]/g, "");
        if (tag !== "")
            path = path.replace(/(\.[^.\/]+)$/, "_" + tag + "$1");
        if (HikvisionEvents.copyPicture(from, path))
            pictureSaved.filePath = path;
        else
            pictureSaved.filePath = qsTr("(the picture could not be saved)");
        pictureSaved.open();
    }

    function pageStep() {
        if (grid.visible) {
            var cols = Math.max(1, grid.resultCols);
            var rows = Math.max(1, Math.floor(pageFlick.height / grid.cellHeight));
            return cols * rows;
        }
        var rowH = 40;
        if (eventList.visible) {
            var kids = eventList.children;
            for (var i = 0; i < kids.length; ++i) {
                if (kids[i].height > 8) {
                    rowH = kids[i].height + eventList.spacing;
                    break;
                }
            }
        }
        return Math.max(1, Math.floor(pageFlick.height / rowH));
    }

    function moveSelection(delta) {
        var n = results.length;
        if (n <= 0)
            return;
        var next = selectedIndex;
        if (next < 0)
            next = delta < 0 ? n - 1 : 0;
        else
            next = Math.max(0, Math.min(n - 1, next + delta));
        selectedIndex = next;
        revealResult(next);
    }

    function revealResult(index) {
        if (index < 0)
            return;
        var top = 0;
        if (grid.visible) {
            var row = Math.floor(index / Math.max(1, grid.resultCols));
            top = pageCol.implicitHeight + row * grid.cellHeight;
        } else if (eventList.visible) {
            var kids = eventList.children;
            var item = null;
            for (var i = 0; i < kids.length; ++i) {
                if (kids[i].resultIndex === index) {
                    item = kids[i];
                    break;
                }
            }
            if (!item)
                return;
            top = eventList.y + item.y;
        } else {
            return;
        }
        var limit = Math.max(0, pageFlick.contentHeight - pageFlick.height);
        if (top < 0)
            top = 0;
        else if (top > limit)
            top = limit;
        pageFlick.contentY = top;
    }

    Connections {
        target: (typeof rootWindow !== "undefined") ? rootWindow : null
        onIsPlaybackWindowOpenChanged: {
            if (typeof rootWindow === "undefined" || !rootWindow || rootWindow.isPlaybackWindowOpen)
                return;
            smartWindow.raisePlaybackPicture();
        }
    }

    Connections {
        target: HikvisionISAPI
        onSmartSearchFinished: {
            if (token < smartWindow.batchStart || token >= smartWindow.batchStart + smartWindow.batchCount)
                return;
            var list = smartWindow.merged.slice();
            for (var i = 0; i < hits.length; ++i)
                list.push(hits[i]);
            smartWindow.merged = list;
            if (note.indexOf("newest pictures") >= 0)
                smartWindow.sawNewest = true;
            if (note.indexOf("not stored") >= 0)
                smartWindow.sawStoredNote = true;
            smartWindow.batchGot = smartWindow.batchGot + 1;
            smartWindow.jobIndex = smartWindow.jobIndex + 1;
            if (smartWindow.batchGot < smartWindow.batchCount)
                smartWindow.searchNext();
            else
                smartWindow.finishMerge();
        }
        onMonthAvailabilityFinished: smartWindow.rememberMonth(recorderIp, channelId, year, month, daysWithRecords, success)
        onSearchFailed: {
            var prefix = recorderIp + "_" + channelId + "_";
            var next = {};
            var changed = false;
            for (var k in smartWindow.monthFetching) {
                if (k.indexOf(prefix) === 0) {
                    changed = true;
                    continue;
                }
                next[k] = true;
            }
            if (changed)
                smartWindow.monthFetching = next;
        }
    }

    Component.onCompleted: {
        reloadGroups()
        if (!PictureIndex.pictureServiceInstalled)
            useRecorderSearch()
        placeFindRow()
    }

    Connections {
        target: PictureIndex
        onToolsChanged: {
            if (!PictureIndex.pictureServiceInstalled)
                smartWindow.useRecorderSearch()
        }
    }

    Flickable {
        id: pageFlick
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: rankRow.top
        anchors.margins: 12
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.VerticalFlick
        interactive: false
        contentWidth: width
        property real resultsExtent: grid.visible
                ? Math.ceil(grid.count / Math.max(1, grid.resultCols)) * grid.cellHeight
                : 0
        contentHeight: pageCol.implicitHeight + resultsExtent

        // This list does not take the wheel itself. The results grid forwards it here.
        function scrollWheel(event) {
            if (!event)
                return
            var pixelX = event.pixelDelta ? event.pixelDelta.x : 0
            var pixelY = event.pixelDelta ? event.pixelDelta.y : 0
            var angleX = event.angleDelta ? event.angleDelta.x : 0
            var angleY = event.angleDelta ? event.angleDelta.y : 0
            ScrollInput.applyWheel(pageFlick, pixelX, pixelY, angleX, angleY)
        }

        onContentHeightChanged: {
            clampScroll()
            smartWindow.applyPicturePin()
        }
        onHeightChanged: clampScroll()

        function clampScroll() {
            var limit = Math.max(0, contentHeight - height)
            if (contentY > limit)
                contentY = limit
        }

        ScrollBar.vertical: ScrollBar {
            id: pageBar
            policy: pageFlick.contentHeight > pageFlick.height + 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            width: 12
            contentItem: Rectangle {
                implicitWidth: 8
                radius: 4
                color: pageBar.pressed ? "#ff7a00" : "#c5d0d8"
            }
        }

        WheelHandler {
            target: null
            enabled: !calendarPopup.visible
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: pageFlick.scrollWheel(event)
        }

        ColumnLayout {
            id: pageCol
            width: pageFlick.width - 12
            spacing: 8
            onImplicitHeightChanged: smartWindow.applyPicturePin()

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Button {
                text: qsTr("Recorder")
                implicitHeight: 30
                onClicked: smartWindow.useRecorderSearch()
                contentItem: Text {
                    text: parent.text
                    color: "white"
                    font.pixelSize: 12
                    font.bold: !smartWindow.savedSearch
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: 10
                    rightPadding: 10
                }
                background: Rectangle {
                    radius: 4
                    color: parent.down ? "#121214" : (parent.hovered ? "#24313d" : "#1c242c")
                    border.color: smartWindow.savedSearch ? "#2a3540" : "#ff7a00"
                    border.width: 1
                }
            }
            Item {
                implicitWidth: savedPicturesButton.implicitWidth
                implicitHeight: savedPicturesButton.implicitHeight
                Button {
                    id: savedPicturesButton
                    enabled: PictureIndex.pictureServiceInstalled
                    text: qsTr("AI search")
                    implicitHeight: 30
                    onClicked: smartWindow.useSavedSearch()
                    contentItem: Text {
                        text: parent.text
                        color: parent.enabled ? "white" : "#6a7884"
                        font.pixelSize: 12
                        font.bold: smartWindow.savedSearch && parent.enabled
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: 10
                        rightPadding: 10
                    }
                    background: Rectangle {
                        radius: 4
                        color: "#1c242c"
                        border.color: (smartWindow.savedSearch && parent.enabled) ? "#ff7a00" : "#2a3540"
                        border.width: 1
                    }
                }
                MouseArea {
                    id: savedPicturesHover
                    anchors.fill: parent
                    enabled: !savedPicturesButton.enabled
                    hoverEnabled: true
                    acceptedButtons: Qt.NoButton
                }
                ToolTip {
                    visible: savedPicturesHover.containsMouse
                    delay: 400
                    timeout: 8000
                    text: qsTr("Immich is not installed.")
                }
            }
        }

        RowLayout {
            visible: smartWindow.savedSearch
            Layout.fillWidth: true
            spacing: 8

            Text { text: qsTr("Start"); color: "#8898a6"; font.pixelSize: 12 }
            Button {
                text: smartWindow.aiStartSet ? smartWindow.formatDay(smartWindow.aiStartDay) : qsTr("All")
                implicitHeight: 30
                onClicked: smartWindow.openCalendar("start")
                contentItem: Text {
                    text: parent.text
                    color: "white"
                    font.pixelSize: 12
                    leftPadding: 8
                    rightPadding: 8
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 4
                    color: parent.down ? "#121214" : (parent.hovered ? "#24313d" : "#1c242c")
                    border.color: parent.hovered ? "#00f5d4" : "#2a3540"
                    border.width: 1
                }
                ToolTip.delay: 400
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Choose the first day")
            }

            Item { Layout.preferredWidth: 12 }

            Text { text: qsTr("End"); color: "#8898a6"; font.pixelSize: 12 }
            Button {
                text: smartWindow.aiEndSet ? smartWindow.formatDay(smartWindow.aiEndDay) : qsTr("All")
                implicitHeight: 30
                onClicked: smartWindow.openCalendar("end")
                contentItem: Text {
                    text: parent.text
                    color: "white"
                    font.pixelSize: 12
                    leftPadding: 8
                    rightPadding: 8
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 4
                    color: parent.down ? "#121214" : (parent.hovered ? "#24313d" : "#1c242c")
                    border.color: parent.hovered ? "#00f5d4" : "#2a3540"
                    border.width: 1
                }
                ToolTip.delay: 400
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Choose the last day")
            }

            Button {
                text: qsTr("All days")
                enabled: smartWindow.aiStartSet || smartWindow.aiEndSet
                implicitHeight: 30
                onClicked: smartWindow.clearAiDays()
                contentItem: Text {
                    text: parent.text
                    color: parent.enabled ? "white" : "#6a7884"
                    font.pixelSize: 12
                    leftPadding: 8
                    rightPadding: 8
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 4
                    color: parent.down ? "#121214" : (parent.hovered ? "#24313d" : "#1c242c")
                    border.color: parent.enabled ? "#ff7a00" : "#2a3540"
                    border.width: 1
                    opacity: parent.enabled ? 1 : 0.7
                }
                ToolTip.delay: 400
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Search every day")
            }

            Item { Layout.fillWidth: true }
        }

        Item {
            id: aiFindSlot
            visible: smartWindow.savedSearch
            Layout.fillWidth: true
            Layout.preferredHeight: smartWindow.savedSearch ? 40 : 0
        }

        Text {
            visible: smartWindow.savedSearch && smartWindow.indexNote && PictureIndex.note !== ""
            Layout.fillWidth: true
            color: "#00f5d4"
            font.pixelSize: 12
            wrapMode: Text.WordWrap
            text: (PictureIndex.running && PictureIndex.note.indexOf("Next automatic run") === 0)
                  ? qsTr("Indexing…")
                  : PictureIndex.note
        }

        Text {
            visible: smartWindow.savedSearch
            Layout.fillWidth: true
            color: "#8898a6"
            font.pixelSize: 12
            wrapMode: Text.WordWrap
            text: qsTr("Find shows the pictures already described, highest ranking first. When the chosen days include today, up to 200 pictures still waiting are described newest first, and then Find stops. A line under the list names how many are not in the search yet and the times they cover. The Find button says Find again when that list is done. A search of earlier days uses the descriptions already saved. Start and End choose the days. All searches every day. Cameras and tags are not used. Right-click a picture and choose Show more like this to list pictures that look like that one, closest first, in the same days. The picture you chose stays at the top. That does not describe new pictures.")
        }

        ColumnLayout {
            id: recorderCol
            Layout.fillWidth: true
            visible: !smartWindow.savedSearch
            spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Text { text: qsTr("Start"); color: "#8898a6"; font.pixelSize: 12 }
            Button {
                text: smartWindow.formatDay(smartWindow.startDay)
                implicitHeight: 30
                onClicked: smartWindow.openCalendar("start")
                contentItem: Text {
                    text: parent.text
                    color: "white"
                    font.pixelSize: 12
                    leftPadding: 8
                    rightPadding: 8
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 4
                    color: parent.down ? "#121214" : (parent.hovered ? "#24313d" : "#1c242c")
                    border.color: parent.hovered ? "#00f5d4" : "#2a3540"
                    border.width: 1
                }
                ToolTip.delay: 400
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Choose the first day")
            }

            Item { Layout.preferredWidth: 12 }

            Text { text: qsTr("End"); color: "#8898a6"; font.pixelSize: 12 }
            Button {
                text: smartWindow.formatDay(smartWindow.endDay)
                implicitHeight: 30
                onClicked: smartWindow.openCalendar("end")
                contentItem: Text {
                    text: parent.text
                    color: "white"
                    font.pixelSize: 12
                    leftPadding: 8
                    rightPadding: 8
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 4
                    color: parent.down ? "#121214" : (parent.hovered ? "#24313d" : "#1c242c")
                    border.color: parent.hovered ? "#00f5d4" : "#2a3540"
                    border.width: 1
                }
                ToolTip.delay: 400
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Choose the last day")
            }

            Item { Layout.fillWidth: true }
            Button {
                text: smartWindow.busy ? qsTr("Searching…") : qsTr("Search")
                enabled: !smartWindow.busy
                implicitHeight: 30
                onClicked: smartWindow.runSearch()
                contentItem: Text {
                    text: parent.text
                    color: "white"
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 4
                    color: parent.down ? "#d66600" : (parent.hovered ? "#ff8c00" : "#ff7a00")
                    opacity: parent.enabled ? 1 : 0.45
                }
            }
        }

        Text {
            Layout.fillWidth: true
            color: "#c5d0d8"
            font.pixelSize: 12
            wrapMode: Text.WordWrap
            text: smartWindow.summaryText()
        }

        Text {
            color: "#8898a6"
            font.pixelSize: 11
            font.bold: true
            text: qsTr("Target Type")
        }

        RowLayout {
            spacing: 14
            CheckBox {
                id: humanBox
                checked: false
                text: qsTr("Human")
                palette.highlight: "#00f5d4"
                contentItem: Text {
                    text: humanBox.text
                    color: "white"
                    font.pixelSize: 12
                    leftPadding: humanBox.indicator.width + 6
                    verticalAlignment: Text.AlignVCenter
                }
            }
            CheckBox {
                id: vehicleBox
                checked: false
                text: qsTr("Vehicle")
                palette.highlight: "#00f5d4"
                contentItem: Text {
                    text: vehicleBox.text
                    color: "white"
                    font.pixelSize: 12
                    leftPadding: vehicleBox.indicator.width + 6
                    verticalAlignment: Text.AlignVCenter
                }
            }
            CheckBox {
                id: faceBox
                checked: false
                text: qsTr("Face")
                palette.highlight: "#00f5d4"
                contentItem: Text {
                    text: faceBox.text
                    color: "white"
                    font.pixelSize: 12
                    leftPadding: faceBox.indicator.width + 6
                    verticalAlignment: Text.AlignVCenter
                }
            }
            CheckBox {
                id: otherBox
                checked: false
                text: qsTr("Other")
                palette.highlight: "#00f5d4"
                contentItem: Text {
                    text: otherBox.text
                    color: "white"
                    font.pixelSize: 12
                    leftPadding: otherBox.indicator.width + 6
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }

        Text {
            color: "#8898a6"
            font.pixelSize: 11
            font.bold: true
            text: qsTr("Event Type")
        }

        RowLayout {
            spacing: 14
            CheckBox {
                id: lineBox
                checked: false
                text: qsTr("Line crossing")
                palette.highlight: "#00f5d4"
                contentItem: Text {
                    text: lineBox.text
                    color: "white"
                    font.pixelSize: 12
                    leftPadding: lineBox.indicator.width + 6
                    verticalAlignment: Text.AlignVCenter
                }
            }
            CheckBox {
                id: intrusionBox
                checked: false
                text: qsTr("Intrusion")
                palette.highlight: "#00f5d4"
                contentItem: Text {
                    text: intrusionBox.text
                    color: "white"
                    font.pixelSize: 12
                    leftPadding: intrusionBox.indicator.width + 6
                    verticalAlignment: Text.AlignVCenter
                }
            }
            CheckBox {
                id: entranceBox
                checked: false
                text: qsTr("Region entrance")
                palette.highlight: "#00f5d4"
                contentItem: Text {
                    text: entranceBox.text
                    color: "white"
                    font.pixelSize: 12
                    leftPadding: entranceBox.indicator.width + 6
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }

        CheckBox {
            id: cropBox
            checked: true
            text: qsTr("Crop to target")
            palette.highlight: "#00f5d4"
            onToggled: smartWindow.cropToTarget = checked
            contentItem: Text {
                text: cropBox.text
                color: "white"
                font.pixelSize: 12
                leftPadding: cropBox.indicator.width + 6
                verticalAlignment: Text.AlignVCenter
            }
        }

        Text {
            color: "#8898a6"
            font.pixelSize: 11
            font.bold: true
            text: qsTr("Cameras")
        }

        Column {
            id: camCol
            Layout.fillWidth: true
            spacing: 8

                Repeater {
                    model: smartWindow.groups
                    Column {
                        width: camCol.width
                        spacing: 4
                        property var group: modelData

                        Item {
                            width: parent.width
                            height: index > 0 ? 9 : 0
                            visible: index > 0
                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                height: 1
                                color: "#445566"
                            }
                        }

                        Row {
                            spacing: 10
                            Text {
                                text: group.name
                                color: "#c5d0d8"
                                font.pixelSize: 12
                                font.bold: true
                            }
                            Text {
                                text: qsTr("All")
                                color: "#00f5d4"
                                font.pixelSize: 12
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: smartWindow.setGroup(group, true)
                                }
                            }
                            Text {
                                text: qsTr("None")
                                color: "#8898a6"
                                font.pixelSize: 12
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: smartWindow.setGroup(group, false)
                                }
                            }
                        }

                        Flow {
                            width: parent.width
                            spacing: 8

                            Repeater {
                                model: group.cameras
                                CheckBox {
                                    checked: smartWindow.checkedKeys[modelData.key] === true
                                    text: modelData.name
                                    palette.highlight: "#00f5d4"
                                    onClicked: smartWindow.setCamera(modelData.key, smartWindow.checkedKeys[modelData.key] !== true)
                                    contentItem: Text {
                                        text: parent.text
                                        color: "white"
                                        font.pixelSize: 12
                                        leftPadding: parent.indicator.width + 6
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                            }
                        }
                    }
                }

                Item {
                    width: camCol.width
                    height: smartWindow.groups.length > 0 ? 17 : 0
                    visible: smartWindow.groups.length > 0
                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        height: 1
                        color: "#445566"
                    }
                }
        }

        }

        Column {
            id: eventList
            Layout.fillWidth: true
            visible: smartWindow.results.length > 0 && !smartWindow.results[0].image
            spacing: 4

            Repeater {
                model: eventList.visible ? smartWindow.results : []
                Rectangle {
                    width: eventList.width
                    height: eventLabel.implicitHeight + 16
                    property int resultIndex: index
                    property bool chosen: resultIndex === smartWindow.selectedIndex
                    color: (chosen || eventHit.containsMouse) ? "#24313d" : "#0f151b"
                    radius: 4
                    border.width: chosen ? 2 : 1
                    border.color: chosen ? "#ff7a00" : "#2a3540"

                Text {
                    id: eventLabel
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    anchors.topMargin: 8
                    wrapMode: Text.WordWrap
                    color: "#d5dee6"
                    font.pixelSize: 12
                    text: {
                        var label = modelData.label || ""
                        if (smartWindow.resultsSpanDays && modelData.timeMs)
                            return Qt.formatDate(new Date(modelData.timeMs), "d MMM yyyy") + "  " + label
                        return label
                    }
                }

                MouseArea {
                    id: eventHit
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: smartWindow.selectedIndex = index
                    onDoubleClicked: smartWindow.playHit({
                        "recorderIp": modelData.recorderIp || "",
                        "channelId": modelData.channelId || 0,
                        "timeMs": modelData.timeMs || 0
                    })
                }
            }
        }
        }
    }
    }

    Menu {
        id: pictureMenu
        property int resultIndex: -1
        MenuItem {
            text: qsTr("Show more like this")
            visible: smartWindow.savedSearch
            implicitHeight: smartWindow.savedSearch ? 22 : 0
            height: implicitHeight
            enabled: !smartWindow.ranking
            onTriggered: smartWindow.showMoreLike(pictureMenu.resultIndex)
        }
        MenuItem {
            text: qsTr("Open picture")
            onTriggered: smartWindow.openResultPicture(pictureMenu.resultIndex)
        }
        MenuItem {
            text: qsTr("Save picture")
            onTriggered: smartWindow.saveResultPicture(pictureMenu.resultIndex)
        }
    }

    SnapshotSavedDialog {
        id: pictureSaved
        z: 99
    }

    Component {
        id: pictureWindow
        Window {
            id: pictureView
            property var items: []
            property int shown: 0
            signal closed()
            width: 960
            height: 600
            minimumWidth: 320
            minimumHeight: 240
            color: "#0f151b"
            title: (items.length > shown && items[shown].title) ? items[shown].title : qsTr("Picture")
            flags: Qt.Window | Qt.WindowStaysOnTopHint
            onClosing: {
                smartWindow.clearPlaybackPicture(pictureView);
                pictureView.closed();
                pictureView.destroy();
            }

            function showAt(n) {
                if (n < 0 || n >= items.length || n === shown)
                    return;
                shown = n;
                resetZoom();
                var it = items[n];
                if (it)
                    smartWindow.followOpenedPicture(it.resultIndex);
            }
            function canPlayShown() {
                if (items.length <= shown)
                    return false;
                var it = items[shown];
                return !it.logNote && !!it.recorderIp && it.channelId > 0 && !!it.timeMs;
            }
            function playShown() {
                if (!canPlayShown())
                    return;
                var it = items[shown];
                if (!smartWindow.playHit({
                    "recorderIp": it.recorderIp,
                    "channelId": it.channelId,
                    "timeMs": it.timeMs,
                    "logNote": it.logNote || ""
                }))
                    return;
                // The picture no longer covers the recording. Closing playback brings it back.
                smartWindow.playbackPicture = pictureView;
                pictureView.flags = Qt.Window;
                pictureView.lower();
            }

            // 100% fits the whole picture. The wheel zooms around the pointer, and a double-click
            // zooms in on that spot and again returns to the whole picture.
            property real zoom: 1
            readonly property real maxZoom: 10
            function clampPan() {
                var pw = pic.paintedWidth;
                var ph = pic.paintedHeight;
                if (pw <= 0 || ph <= 0) {
                    pic.x = 0;
                    pic.y = 0;
                    return;
                }
                var ox = (pic.width - pw) / 2;
                var oy = (pic.height - ph) / 2;
                pic.x = pw <= view.width ? (view.width - pw) / 2 - ox : Math.min(-ox, Math.max(view.width - pw - ox, pic.x));
                pic.y = ph <= view.height ? (view.height - ph) / 2 - oy : Math.min(-oy, Math.max(view.height - ph - oy, pic.y));
            }
            function zoomAt(factor, mx, my) {
                var z2 = Math.max(1, Math.min(pictureView.maxZoom, pictureView.zoom * factor));
                if (z2 === pictureView.zoom)
                    return;
                var k = z2 / pictureView.zoom;
                var nx = mx - (mx - pic.x) * k;
                var ny = my - (my - pic.y) * k;
                pictureView.zoom = z2;
                pic.x = nx;
                pic.y = ny;
                pictureView.clampPan();
            }
            function resetZoom() {
                pictureView.zoom = 1;
                pic.x = 0;
                pic.y = 0;
            }
            Shortcut { sequence: "+"; onActivated: pictureView.zoomAt(1.4, view.width / 2, view.height / 2) }
            Shortcut { sequence: "="; onActivated: pictureView.zoomAt(1.4, view.width / 2, view.height / 2) }
            Shortcut { sequence: "-"; onActivated: pictureView.zoomAt(1 / 1.4, view.width / 2, view.height / 2) }
            Shortcut { sequence: "0"; onActivated: pictureView.resetZoom() }
            Shortcut { sequence: "Left"; enabled: pictureView.shown > 0; onActivated: pictureView.showAt(pictureView.shown - 1) }
            Shortcut { sequence: "Right"; enabled: pictureView.shown < pictureView.items.length - 1; onActivated: pictureView.showAt(pictureView.shown + 1) }

            Row {
                id: stepRow
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 6
                spacing: 6
                height: implicitHeight
                Button {
                    text: "\u25B6"
                    enabled: pictureView.items.length > pictureView.shown
                             && !pictureView.items[pictureView.shown].logNote
                             && pictureView.items[pictureView.shown].recorderIp
                             && pictureView.items[pictureView.shown].channelId > 0
                             && pictureView.items[pictureView.shown].timeMs
                    onClicked: pictureView.playShown()
                    ToolTip.visible: hovered
                    ToolTip.delay: 500
                    ToolTip.text: qsTr("Play the recording 5 seconds before this picture")
                }
                Button {
                    visible: pictureView.items.length > 1
                    text: "\u2039"
                    enabled: pictureView.shown > 0
                    onClicked: pictureView.showAt(pictureView.shown - 1)
                    ToolTip.visible: hovered
                    ToolTip.delay: 500
                    ToolTip.text: qsTr("Previous picture (Left key)")
                }
                Text {
                    visible: pictureView.items.length > 1
                    text: (pictureView.shown + 1) + " / " + pictureView.items.length
                    color: "#cccccc"
                    font.pixelSize: 13
                    anchors.verticalCenter: parent.verticalCenter
                }
                Button {
                    visible: pictureView.items.length > 1
                    text: "\u203a"
                    enabled: pictureView.shown < pictureView.items.length - 1
                    onClicked: pictureView.showAt(pictureView.shown + 1)
                    ToolTip.visible: hovered
                    ToolTip.delay: 500
                    ToolTip.text: qsTr("Next picture (Right key)")
                }
            }

            Item {
                id: view
                anchors.top: stepRow.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                anchors.bottomMargin: 8
                anchors.topMargin: stepRow.visible ? 0 : 8
                clip: true

                Image {
                    id: pic
                    x: 0
                    y: 0
                    width: view.width * pictureView.zoom
                    height: view.height * pictureView.zoom
                    source: (pictureView.items.length > pictureView.shown) ? pictureView.items[pictureView.shown].path : ""
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    cache: false
                    smooth: true
                    onWidthChanged: pictureView.clampPan()
                    onHeightChanged: pictureView.clampPan()
                    onPaintedWidthChanged: pictureView.clampPan()
                    onPaintedHeightChanged: pictureView.clampPan()
                }

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton
                    hoverEnabled: true
                    cursorShape: pictureView.zoom > 1 ? (pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor) : Qt.ArrowCursor
                    property real lastX: 0
                    property real lastY: 0
                    onWheel: {
                        var dy = wheel.angleDelta.y;
                        if (dy === 0)
                            dy = wheel.pixelDelta.y;
                        if (dy === 0)
                            return;
                        pictureView.zoomAt(dy > 0 ? 1.25 : 0.8, wheel.x, wheel.y);
                        wheel.accepted = true;
                    }
                    onPressed: { lastX = mouse.x; lastY = mouse.y; }
                    onPositionChanged: {
                        if (!pressed || pictureView.zoom <= 1)
                            return;
                        pic.x += mouse.x - lastX;
                        pic.y += mouse.y - lastY;
                        lastX = mouse.x;
                        lastY = mouse.y;
                        pictureView.clampPan();
                    }
                    onDoubleClicked: {
                        if (pictureView.zoom > 1)
                            pictureView.resetZoom();
                        else
                            pictureView.zoomAt(3, mouse.x, mouse.y);
                    }
                }
            }
        }
    }

    GridView {
        id: grid
        x: pageFlick.x
        width: Math.max(0, pageFlick.width - 12)
        y: pageFlick.y + Math.max(0, pageCol.implicitHeight - pageFlick.contentY)
        height: Math.max(0, pageFlick.height - Math.max(0, pageCol.implicitHeight - pageFlick.contentY))
        contentY: Math.max(0, pageFlick.contentY - pageCol.implicitHeight)
        visible: smartWindow.results.length > 0 && smartWindow.results[0].image
        interactive: false
        clip: true
        cellWidth: 188
        cellHeight: 248
        property int resultCols: Math.max(1, Math.floor(width / cellWidth))
        model: visible ? smartWindow.results : []
        boundsBehavior: Flickable.StopAtBounds

        WheelHandler {
            target: null
            enabled: !calendarPopup.visible
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: pageFlick.scrollWheel(event)
        }

        delegate: Rectangle {
            id: card
            width: grid.cellWidth - 8
            height: grid.cellHeight - 8
            property bool chosen: index === smartWindow.selectedIndex
            color: (chosen || hitArea.containsMouse) ? "#24313d" : "#0f151b"
            radius: 4
            border.width: chosen ? 2 : 1
            border.color: chosen ? "#ff7a00" : "#2a3540"
            property string shownPath: smartWindow.resultPicturePath(modelData)

            Column {
                anchors.fill: parent
                anchors.margins: 6
                spacing: 4

                Image {
                    width: parent.width
                    height: parent.height - (modelData.logNote ? 104 : 72)
                    source: card.shownPath
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    cache: false
                }
                Text {
                    width: parent.width
                    height: modelData.logNote ? 100 : 68
                    wrapMode: Text.WordWrap
                    clip: true
                    color: "#d5dee6"
                    font.pixelSize: 11
                    horizontalAlignment: Text.AlignHCenter
                    text: smartWindow.resultCaption(modelData)
                }
            }

            MouseArea {
                id: hitArea
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    smartWindow.selectedIndex = index
                    if (mouse.button === Qt.RightButton && card.shownPath !== "") {
                        pictureMenu.resultIndex = index
                        pictureMenu.popup()
                    }
                }
                onDoubleClicked: {
                    if (mouse.button !== Qt.LeftButton)
                        return
                    smartWindow.playHit({
                        "recorderIp": modelData.recorderIp || "",
                        "channelId": modelData.channelId || 0,
                        "timeMs": modelData.timeMs || 0,
                        "logNote": modelData.logNote || ""
                    })
                }
            }
        }
    }

    Rectangle {
        id: rankRow
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: gapBar.top
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        height: visible ? 40 : 0
        visible: !smartWindow.savedSearch && smartWindow.results.length > 0 && !!smartWindow.results[0].image
        color: "transparent"

        RowLayout {
            id: rankLayout
            anchors.fill: parent
            spacing: 8

            TextField {
                id: rankField
                Layout.fillWidth: true
                placeholderText: qsTr("person in a red shirt")
                selectByMouse: true
                enabled: !smartWindow.busy && !smartWindow.ranking
                color: "#d5dee6"
                font.pixelSize: 13
                background: Rectangle { color: "#0f151b"; border.color: "#445566"; radius: 3 }
                onAccepted: {
                    if (smartWindow.savedSearch)
                        smartWindow.searchSaved();
                    else
                        smartWindow.rankPictures();
                }
            }
            Button {
                text: smartWindow.ranking ? qsTr("Finding…") : qsTr("Find")
                enabled: rankField.text.trim().length > 0 && !smartWindow.busy && !smartWindow.ranking
                onClicked: smartWindow.savedSearch ? smartWindow.searchSaved() : smartWindow.rankPictures()
            }
            Button {
                visible: smartWindow.savedSearch
                text: PictureIndex.running ? qsTr("Indexing…") : qsTr("Update Index")
                implicitHeight: 30
                enabled: !PictureIndex.running && !PictureIndex.updating && !smartWindow.ranking && !smartWindow.busy
                onClicked: {
                    smartWindow.indexNote = true;
                    PictureIndex.indexNow();
                }
                ToolTip.delay: 400
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Describe saved pictures that are not in the index yet. This does not ask a recorder.")
            }
        }
    }

    Rectangle {
        id: gapBar
        z: 2
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: noteBar.top
        height: smartWindow.savedSearch && smartWindow.gapNote.length > 0
                ? Math.min(48, gapLabel.implicitHeight + 12) : 0
        color: "#151d24"
        border.width: height > 0 ? 1 : 0
        border.color: "#2a3540"

        Text {
            id: gapLabel
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 6
            text: smartWindow.gapNote
            wrapMode: Text.WordWrap
            elide: Text.ElideRight
            maximumLineCount: 2
            color: "#d5dee6"
            font.pixelSize: 12
        }
    }

    Rectangle {
        id: noteBar
        z: 2
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: smartWindow.note.length > 0 ? Math.min(72, noteLabel.implicitHeight + 16) : 0
        color: "#151d24"
        border.width: height > 0 ? 1 : 0
        border.color: "#ff7a00"

        Text {
            id: noteLabel
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 8
            text: smartWindow.note
            wrapMode: Text.WordWrap
            elide: Text.ElideRight
            maximumLineCount: 3
            color: "#ff7a00"
            font.pixelSize: 12
        }
    }

    onClosing: {
        stopRank();
        ClipRank.discard();
    }

    Connections {
        target: ClipRank
        onProgress: {
            if (token !== smartWindow.rankToken || !smartWindow.ranking || smartWindow.savedSearch)
                return;
            smartWindow.note = qsTr("Looking at picture %1 of %2.").arg(done).arg(total);
        }
        onGapChanged: {
            if (token !== smartWindow.rankToken || !smartWindow.savedSearch)
                return;
            smartWindow.gapNote = line || "";
            if (smartWindow.results.length === 0 || !smartWindow.results[0].image)
                smartWindow.note = smartWindow.gapNote.length > 0 ? "" : smartWindow.note;
        }
        onSavedUpdated: {
            if (token !== smartWindow.rankToken || !smartWindow.savedSearch)
                return;
            smartWindow.applySavedHits(hits, false);
        }
        onFinished: {
            if (token !== smartWindow.rankToken)
                return;
            var next = [];
            for (var i = 0; i < order.length; ++i) {
                var src = order[i];
                if (src >= 0 && src < smartWindow.results.length)
                    next.push(smartWindow.results[src]);
            }
            if (next.length === smartWindow.results.length)
                smartWindow.results = next;
            smartWindow.selectedIndex = -1;
            smartWindow.ranking = false;
            smartWindow.showFirstPicture();
            smartWindow.note = qsTr("Closest pictures first. The rest are still here.");
        }
        onSavedFinished: {
            if (token !== smartWindow.rankToken)
                return;
            smartWindow.applySavedHits(hits, true);
        }
        onFailed: {
            if (token !== smartWindow.rankToken)
                return;
            smartWindow.ranking = false;
            smartWindow.note = reason;
        }
    }

    Shortcut {
        sequence: "PgDown"
        context: Qt.WindowShortcut
        enabled: smartWindow.visible && !calendarPopup.visible
        onActivated: smartWindow.moveSelection(smartWindow.pageStep())
    }

    Shortcut {
        sequence: "PgUp"
        context: Qt.WindowShortcut
        enabled: smartWindow.visible && !calendarPopup.visible
        onActivated: smartWindow.moveSelection(-smartWindow.pageStep())
    }

    Popup {
        id: calendarPopup
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        width: 640
        height: 500
        onClosed: {
            if (!smartWindow.pickingSaved)
                smartWindow.orderDays()
        }
        x: Math.round((smartWindow.width - width) / 2)
        y: Math.round((smartWindow.height - height) / 2)
        padding: 0

        property int startYear: smartWindow.startDay.getFullYear()
        property int startMonth: smartWindow.startDay.getMonth()
        property int endYear: smartWindow.endDay.getFullYear()
        property int endMonth: smartWindow.endDay.getMonth()

        function daysOf(year, month) {
            var firstDay = new Date(year, month, 1);
            var lastDay = new Date(year, month + 1, 0);
            var startOffset = firstDay.getDay() === 0 ? 6 : firstDay.getDay() - 1;
            var cells = [];
            var i;
            for (i = 0; i < startOffset; ++i)
                cells.push(0);
            for (var d = 1; d <= lastDay.getDate(); ++d)
                cells.push(d);
            while (cells.length % 7 !== 0)
                cells.push(0);
            return cells;
        }

        function updateDaysModel() {
            startDays.model = daysOf(startYear, startMonth);
            endDays.model = daysOf(endYear, endMonth);
        }

        function stepSide(which, delta) {
            var month = which === "end" ? endMonth : startMonth;
            var year = which === "end" ? endYear : startYear;
            month = month + delta;
            if (month < 0) {
                month = 11;
                year = year - 1;
            } else if (month > 11) {
                month = 0;
                year = year + 1;
            }
            if (which === "end") {
                endMonth = month;
                endYear = year;
            } else {
                startMonth = month;
                startYear = year;
            }
            updateDaysModel();
            if (!smartWindow.pickingSaved)
                smartWindow.fetchMonth(year, month);
        }

        background: Rectangle {
            color: "#151d24"
            border.color: "#00f5d4"
            border.width: 1
            radius: 6
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 15
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 15

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    RowLayout {
                        Layout.fillWidth: true
                        Button {
                            text: "\u2039"
                            implicitWidth: 32
                            implicitHeight: 32
                            onClicked: calendarPopup.stepSide("start", -1)
                        }
                        Text {
                            text: qsTr("Start")
                            color: "#8898a6"
                            font.bold: true
                            font.pixelSize: 14
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                        }
                        Button {
                            text: "\u203a"
                            implicitWidth: 32
                            implicitHeight: 32
                            onClicked: calendarPopup.stepSide("start", 1)
                        }
                    }
                    Text {
                        text: smartWindow.monthNames[calendarPopup.startMonth] + " " + calendarPopup.startYear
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
                            model: smartWindow.weekdayNames
                            Text {
                                text: modelData
                                color: "#8898a6"
                                font.bold: true
                                font.pixelSize: 11
                                horizontalAlignment: Text.AlignHCenter
                                Layout.preferredWidth: 34
                                Layout.maximumWidth: 34
                                width: 34
                                elide: Text.ElideRight
                            }
                        }
                        Repeater {
                            id: startDays
                            model: []
                            Rectangle {
                                Layout.preferredWidth: 34
                                Layout.preferredHeight: 34
                                radius: 4
                                property int rev: smartWindow.calendarRev
                                property bool has: rev >= 0 && smartWindow.dayHasData(calendarPopup.startYear, calendarPopup.startMonth, modelData)
                                property bool chosen: smartWindow.calendarDayChosen("start", calendarPopup.startYear, calendarPopup.startMonth, modelData)
                                color: chosen ? "#33ffffff" : "transparent"
                                border.width: 1
                                border.color: has ? "#00f5d4" : "transparent"
                                Text {
                                    anchors.centerIn: parent
                                    text: modelData > 0 ? modelData : ""
                                    color: parent.has ? "white" : "#445566"
                                    font.bold: parent.has
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    enabled: parent.has
                                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    onClicked: smartWindow.chooseDay("start", calendarPopup.startYear, calendarPopup.startMonth, modelData)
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
                    RowLayout {
                        Layout.fillWidth: true
                        Button {
                            text: "\u2039"
                            implicitWidth: 32
                            implicitHeight: 32
                            onClicked: calendarPopup.stepSide("end", -1)
                        }
                        Text {
                            text: qsTr("End")
                            color: "#8898a6"
                            font.bold: true
                            font.pixelSize: 14
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                        }
                        Button {
                            text: "\u203a"
                            implicitWidth: 32
                            implicitHeight: 32
                            onClicked: calendarPopup.stepSide("end", 1)
                        }
                    }
                    Text {
                        text: smartWindow.monthNames[calendarPopup.endMonth] + " " + calendarPopup.endYear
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
                            model: smartWindow.weekdayNames
                            Text {
                                text: modelData
                                color: "#8898a6"
                                font.bold: true
                                font.pixelSize: 11
                                horizontalAlignment: Text.AlignHCenter
                                Layout.preferredWidth: 34
                                Layout.maximumWidth: 34
                                width: 34
                                elide: Text.ElideRight
                            }
                        }
                        Repeater {
                            id: endDays
                            model: []
                            Rectangle {
                                Layout.preferredWidth: 34
                                Layout.preferredHeight: 34
                                radius: 4
                                property int rev: smartWindow.calendarRev
                                property bool has: rev >= 0 && smartWindow.dayHasData(calendarPopup.endYear, calendarPopup.endMonth, modelData)
                                property bool chosen: smartWindow.calendarDayChosen("end", calendarPopup.endYear, calendarPopup.endMonth, modelData)
                                color: chosen ? "#33ffffff" : "transparent"
                                border.width: 1
                                border.color: has ? "#00f5d4" : "transparent"
                                Text {
                                    anchors.centerIn: parent
                                    text: modelData > 0 ? modelData : ""
                                    color: parent.has ? "white" : "#445566"
                                    font.bold: parent.has
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    enabled: parent.has
                                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    onClicked: smartWindow.chooseDay("end", calendarPopup.endYear, calendarPopup.endMonth, modelData)
                                }
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        Layout.fillWidth: true
                        color: "white"
                        font.pixelSize: 13
                        font.bold: true
                        text: smartWindow.calendarRangeLabel()
                    }
                    Text {
                        Layout.fillWidth: true
                        color: "#8898a6"
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        text: smartWindow.pickingSaved
                              ? qsTr("A bright day has a saved picture. Done keeps these days.")
                              : (Object.keys(smartWindow.monthFetching).length > 0
                                 ? qsTr("Looking up recorded days…")
                                 : qsTr("Done keeps these days. Search uses them."))
                    }
                }

                Button {
                    text: qsTr("Done")
                    implicitWidth: 96
                    implicitHeight: 36
                    onClicked: calendarPopup.close()
                    contentItem: Text {
                        text: parent.text
                        color: "white"
                        font.bold: true
                        font.pixelSize: 14
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: 4
                        color: parent.down ? "#d66600" : (parent.hovered ? "#ff8c00" : "#ff7a00")
                    }
                }
            }
        }
    }
}
