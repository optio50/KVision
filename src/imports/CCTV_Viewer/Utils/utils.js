// Helpers
function streamScheme(raw) {
    var match = String(raw || "").trim().match(/^(rtsp|http|https):\/\//i);
    return match ? match[1].toLowerCase() : "";
}

function isSupportedStreamUrl(raw) {
    return streamScheme(raw) !== "";
}

function safeStreamUrlDecode(text) {
    try {
        return decodeURIComponent(text);
    } catch (e) {
        return text;
    }
}

// Split user and password at the last @, then encode them so a password with @, # or % survives.
// The path and query are kept exactly as entered. Returns { url, host, scheme } or null; does not open the address.
function encodeStreamUrl(raw) {
    var s = String(raw || "").trim();
    var scheme = streamScheme(s);
    if (scheme === "")
        return null;
    var rest = s.substring(scheme.length + 3);
    var slash = rest.indexOf("/");
    var main = slash === -1 ? rest : rest.substring(0, slash);
    var path = slash === -1 ? "" : rest.substring(slash);
    var at = main.lastIndexOf("@");
    var hostport = main;
    var user = "";
    var pass = "";
    if (at !== -1) {
        var creds = main.substring(0, at);
        hostport = main.substring(at + 1);
        var colon = creds.indexOf(":");
        if (colon !== -1) {
            user = safeStreamUrlDecode(creds.substring(0, colon));
            pass = safeStreamUrlDecode(creds.substring(colon + 1));
        } else {
            user = safeStreamUrlDecode(creds);
        }
    }
    var host = "";
    if (hostport.charAt(0) === "[") {
        var closeBracket = hostport.indexOf("]");
        if (closeBracket > 1)
            host = hostport.substring(1, closeBracket);
    } else {
        host = hostport.split(":")[0];
    }
    if (host.length === 0)
        return null;
    var credsOut = "";
    if (user.length > 0 || pass.length > 0) {
        credsOut = encodeURIComponent(user);
        if (pass.length > 0)
            credsOut += ":" + encodeURIComponent(pass);
        credsOut += "@";
    }
    return { url: scheme + "://" + credsOut + hostport + path, host: host, scheme: scheme };
}

// The form shows the password decoded. Saving encodes it again and preserves the detected scheme.
function decodeStreamForEdit(stored) {
    var parsed = encodeStreamUrl(stored);
    if (!parsed)
        return String(stored || "");
    var s = String(stored).trim();
    var rest = s.substring(parsed.scheme.length + 3);
    var slash = rest.indexOf("/");
    var main = slash === -1 ? rest : rest.substring(0, slash);
    var path = slash === -1 ? "" : rest.substring(slash);
    var at = main.lastIndexOf("@");
    if (at === -1)
        return s;
    var creds = main.substring(0, at);
    var hostport = main.substring(at + 1);
    var colon = creds.indexOf(":");
    var user = colon === -1 ? safeStreamUrlDecode(creds) : safeStreamUrlDecode(creds.substring(0, colon));
    var pass = colon === -1 ? "" : safeStreamUrlDecode(creds.substring(colon + 1));
    var shown = parsed.scheme + "://";
    if (user.length > 0 || pass.length > 0) {
        shown += user;
        if (pass.length > 0)
            shown += ":" + pass;
        shown += "@";
    }
    return shown + hostport + path;
}

function currentModel() {
    var win = rootWindow.activeLayoutWindow ? rootWindow.activeLayoutWindow : rootWindow;
    return layoutsCollectionModel.get(win.layoutIndex);
}

function currentLayout() {
    var win = rootWindow.activeLayoutWindow ? rootWindow.activeLayoutWindow : rootWindow;
    return win.layoutRepeater.itemAt(win.layoutIndex);
}

function parseOptions(str) {
    var obj = {};
    var regexp = /-([a-zA-Z0-9_\-:]+)\s([a-zA-Z0-9_\-.,:/]+)/g;
    var pairs = str.match(regexp);

    if (Array.isArray(pairs)) {
        for (var i = 0; i < pairs.length; ++i) {
            var arr = pairs[i].split(/\s/);
            obj[arr[0].slice(1)] = arr[1];
        }
    }

    return obj;
}

function stringifyOptions(obj) {
    var str = "";

    for (var key in obj) {
        if (typeof obj[key] === "string" || typeof obj[key] === "number") {
            str += "-%1 %2 ".arg(key).arg(obj[key]);
        }
    }

    return str.trim();
}

function ifLeftToRight(leftToRight, rightToLeft) {
    if (rightToLeft === undefined) {
        leftToRight = false;
    }

    return (Qt.application.layoutDirection == Qt.LeftToRight) ? leftToRight : rightToLeft;
}

function ifRightToLeft(rightToLeft, leftToRight) {
    if (leftToRight === undefined) {
        leftToRight = false;
    }

    return (Qt.application.layoutDirection == Qt.RightToLeft) ? rightToLeft : leftToRight;
}

// Objects
// NOTE: Shallow, not recursive "cloning"!
Object.defineProperty(Object, "assignDefault", {
                          enumerable: false,
                          configurable: true,
                          writable: true,
                          value: function(target) {
                              if (!(target instanceof Object)) {
                                  throw new TypeError("Cannot convert first argument to object");
                              }

                              for (var i = 1; i < arguments.length; ++i) {
                                  var source = arguments[i];

                                  if (!(source instanceof Object)) {
                                      continue;
                                  }

                                  for (var key in source) {
                                      if (target[key] === undefined) {
                                        target[key] = source[key];
                                      }
                                  }
                              }

                              return target;
                          }
                      });

// Strings
String.prototype.isEmpty = function() {
    return this.length === 0 || !this.trim();
};

String.prototype.leadingChars = function(fieldWidth, fillChar) {
    var chars = "";

    if (fillChar === undefined) {
        fillChar = " ";
    }

    for (var i = 0; i < fieldWidth - this.length; ++i) {
        chars += fillChar;
    }

    return chars + this;
}

// Math
function isNumeric(n) {
  return !isNaN(parseFloat(n)) && isFinite(n);
}

Number.prototype.clamp = function(min, max) {
    return Math.min(Math.max(this, min), max);
}

Number.prototype.inRange = function(min, max) {
    return (this >= min && val <= this) ? true : false;
}

// Other
//function sleep(ms) {
//  return new Promise(resolve => setTimeout(resolve, ms));
//}

// Debug
function log_info(message) {
    console.log(message);
}

function log_error(message) {
    console.log("ERROR: " + message);
}

function compareText(a, b) {
    var an = String(a || "").toLowerCase();
    var bn = String(b || "").toLowerCase();
    if (an < bn)
        return -1;
    if (an > bn)
        return 1;
    return 0;
}

// "Garage 2" before "Garage 10". A run of digits compares as a number.
function compareNatural(a, b) {
    var an = String(a || "").toLowerCase();
    var bn = String(b || "").toLowerCase();
    var as = an.match(/\d+|\D+/g) || [];
    var bs = bn.match(/\d+|\D+/g) || [];
    var n = as.length > bs.length ? as.length : bs.length;
    for (var i = 0; i < n; ++i) {
        var ap = as[i] || "";
        var bp = bs[i] || "";
        var ad = /^\d+$/.test(ap);
        var bd = /^\d+$/.test(bp);
        if (ad && bd) {
            var ai = parseInt(ap, 10);
            var bi = parseInt(bp, 10);
            if (ai !== bi)
                return ai - bi;
        } else if (ap !== bp) {
            return ap < bp ? -1 : 1;
        }
    }
    return 0;
}

function channelNumber(cam, fallback) {
    var c = parseInt(cam && (cam.channelId !== undefined ? cam.channelId : cam.channel));
    if (isNaN(c))
        c = parseInt(fallback);
    return isNaN(c) ? 0 : c;
}

// A recorder with one or two channels is a camera on its own. A dual-lens camera is still one device.
// A pasted stream is listed with the standalone cameras. More than two channels is an NVR.
function isStandaloneRecorder(rec) {
    if (!rec)
        return false;
    if (rec.kind === "rtsp" || rec.streamUrl)
        return true;
    var cams = rec.cameras || [];
    return cams.length <= 2;
}

// Each item: { standalone, name, channel, ip }.
// Standalone cameras first, A–Z. NVR cameras after them, by channel number.
function compareCameraChoice(a, b) {
    var as = !!(a && a.standalone);
    var bs = !!(b && b.standalone);
    if (as !== bs)
        return as ? -1 : 1;
    if (as) {
        var n = compareText(a && a.name, b && b.name);
        if (n !== 0)
            return n;
        return compareText(a && a.ip, b && b.ip);
    }
    var ac = parseInt(a && a.channel);
    var bc = parseInt(b && b.channel);
    if (isNaN(ac))
        ac = 0;
    if (isNaN(bc))
        bc = 0;
    if (ac !== bc)
        return ac - bc;
    var n2 = compareText(a && a.name, b && b.name);
    if (n2 !== 0)
        return n2;
    return compareText(a && a.ip, b && b.ip);
}

function sortCameraChoices(list) {
    var copy = [];
    var src = list || [];
    for (var i = 0; i < src.length; ++i)
        copy.push(src[i]);
    copy.sort(compareCameraChoice);
    return copy;
}

// A new array, ordered by channel number. The array passed in is left as it is.
function sortByChannel(cams) {
    var copy = [];
    var src = cams || [];
    for (var i = 0; i < src.length; ++i)
        copy.push(src[i]);
    copy.sort(function(a, b) {
        var ac = channelNumber(a, 0);
        var bc = channelNumber(b, 0);
        if (ac !== bc)
            return ac - bc;
        return compareText((a && (a.customName || a.name)) || "", (b && (b.customName || b.name)) || "");
    });
    return copy;
}

// The name shown on an Add camera row. A custom name wins over the shipped name.
function shownCameraName(cam) {
    if (!cam)
        return "";
    if (cam.customName && String(cam.customName).length > 0)
        return String(cam.customName);
    return String(cam.name || "");
}

// A new array, ordered by the name shown. The same name stays in channel order.
function sortByShownName(cams) {
    var copy = [];
    var src = cams || [];
    for (var i = 0; i < src.length; ++i)
        copy.push(src[i]);
    copy.sort(function(a, b) {
        var n = compareNatural(shownCameraName(a), shownCameraName(b));
        if (n !== 0)
            return n;
        return channelNumber(a, 0) - channelNumber(b, 0);
    });
    return copy;
}

// Add camera and Replace camera. Cameras on this network first, A–Z.
// A recorder follows, and its channels are A–Z by the name shown.
// A pasted stream comes last. The saved list is not changed.
function sortRecordersForAddCamera(recs) {
    var local = [];
    var nvrs = [];
    var streams = [];
    var src = recs || [];
    for (var i = 0; i < src.length; ++i) {
        var rec = src[i];
        if (!rec)
            continue;
        var copy = {};
        for (var k in rec) {
            if (Object.prototype.hasOwnProperty.call(rec, k))
                copy[k] = rec[k];
        }
        copy.cameras = sortByShownName(rec.cameras || []);
        if (rec.kind === "rtsp" || rec.streamUrl)
            streams.push(copy);
        else if (isStandaloneRecorder(rec))
            local.push(copy);
        else
            nvrs.push(copy);
    }
    function byShown(a, b) {
        var n = compareNatural(a.name || a.ip, b.name || b.ip);
        if (n !== 0)
            return n;
        return compareNatural(a.ip, b.ip);
    }
    local.sort(byShown);
    nvrs.sort(byShown);
    streams.sort(byShown);
    return local.concat(nvrs).concat(streams);
}

// Standalone cameras and pasted streams first, A–Z, then NVRs A–Z.
// Each recorder's cameras are copied into channel order. The saved list is not changed.
function sortRecordersForPicker(recs) {
    var standalone = [];
    var nvrs = [];
    var src = recs || [];
    for (var i = 0; i < src.length; ++i) {
        var rec = src[i];
        if (!rec)
            continue;
        var copy = {};
        for (var k in rec) {
            if (Object.prototype.hasOwnProperty.call(rec, k))
                copy[k] = rec[k];
        }
        copy.cameras = sortByChannel(rec.cameras || []);
        if (isStandaloneRecorder(rec))
            standalone.push(copy);
        else
            nvrs.push(copy);
    }
    function byRecorderName(a, b) {
        var n = compareText(a.name || a.ip, b.name || b.ip);
        if (n !== 0)
            return n;
        return compareText(a.ip, b.ip);
    }
    standalone.sort(byRecorderName);
    nvrs.sort(byRecorderName);
    return standalone.concat(nvrs);
}

// Archive sidebar. Recorders first, then a camera that records on its own.
// A pasted RTSP stream cannot record, so it is left out. The saved list is not changed.
function sortRecordersForArchive(recs) {
    var nvrs = [];
    var standalone = [];
    var src = recs || [];
    for (var i = 0; i < src.length; ++i) {
        var rec = src[i];
        if (!rec)
            continue;
        if (rec.kind === "rtsp" || rec.streamUrl)
            continue;
        var copy = {};
        for (var k in rec) {
            if (Object.prototype.hasOwnProperty.call(rec, k))
                copy[k] = rec[k];
        }
        copy.cameras = sortByChannel(rec.cameras || []);
        if (isStandaloneRecorder(rec))
            standalone.push(copy);
        else
            nvrs.push(copy);
    }
    function byRecorderName(a, b) {
        var n = compareText(a.name || a.ip, b.name || b.ip);
        if (n !== 0)
            return n;
        return compareText(a.ip, b.ip);
    }
    nvrs.sort(byRecorderName);
    standalone.sort(byRecorderName);
    return nvrs.concat(standalone);
}

// Four octets, or null when the text is not an IPv4 address.
function ipv4Octets(text) {
    var parts = String(text || "").split(".");
    if (parts.length !== 4)
        return null;
    var octets = [];
    for (var i = 0; i < 4; ++i) {
        if (!/^\d{1,3}$/.test(parts[i]))
            return null;
        var n = parseInt(parts[i], 10);
        if (n > 255)
            return null;
        octets.push(n);
    }
    return octets;
}

function compareIpv4Octets(a, b) {
    for (var i = 0; i < 4; ++i) {
        if (a[i] !== b[i])
            return a[i] - b[i];
    }
    return 0;
}

// Connected recorders: every IPv4 address, low to high, including an RTSP camera.
// A hostname, such as a public web stream, comes after every address.
function compareConnectedRecorders(a, b) {
    var aOctets = ipv4Octets(a && a.ip);
    var bOctets = ipv4Octets(b && b.ip);
    if (aOctets && bOctets) {
        var byIp = compareIpv4Octets(aOctets, bOctets);
        if (byIp !== 0)
            return byIp;
    } else if (!aOctets !== !bOctets) {
        return aOctets ? -1 : 1;
    } else {
        var byHost = compareText(a && a.ip, b && b.ip);
        if (byHost !== 0)
            return byHost;
    }
    var byName = compareText(a && a.name, b && b.name);
    if (byName !== 0)
        return byName;
    return compareText(a && a.streamUrl, b && b.streamUrl);
}

// A new array for the Connected Recorders list. sourceIndex is the place in the
// saved list, so edit and delete still change the right row. The saved list is not changed.
function sortConnectedRecorders(recs) {
    var rows = [];
    var src = recs || [];
    for (var i = 0; i < src.length; ++i) {
        var rec = src[i];
        if (!rec)
            continue;
        var copy = {};
        for (var k in rec) {
            if (Object.prototype.hasOwnProperty.call(rec, k))
                copy[k] = rec[k];
        }
        copy.sourceIndex = i;
        rows.push(copy);
    }
    rows.sort(function(a, b) {
        var order = compareConnectedRecorders(a, b);
        if (order !== 0)
            return order;
        return a.sourceIndex - b.sourceIndex;
    });
    return rows;
}

function cleanMediaName(name) {
    var cleaned = String(name || "");
    cleaned = cleaned.replace(/\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3}/g, "");
    cleaned = cleaned.replace(/([0-9a-fA-F]{1,4}:){7,7}[0-9a-fA-F]{1,4}/g, "");
    cleaned = cleaned.trim().replace(/^[_-\s]+|[_-\s]+$/g, "");
    cleaned = cleaned.replace(/ /g, "_").replace(/[^a-zA-Z0-9_\-\.]/g, "");
    return cleaned;
}

function snapshotSavePath(recorderName, channelId, cameraName, when) {
    var stamp = when instanceof Date ? when : new Date();
    var dayFolder = Qt.formatDateTime(stamp, "yyyy-MM-dd");
    var timeTag = Qt.formatDateTime(stamp, "hhmmss");
    var cleanRecName = cleanMediaName(recorderName);
    var cleanCamName = cleanMediaName(cameraName);
    if (cleanCamName === "")
        cleanCamName = "Camera";
    var channel = channelId !== undefined && channelId !== null && String(channelId) !== "" ? String(channelId) : "1";

    var filename = "";
    if (cleanRecName !== "")
        filename = cleanRecName + "_" + channel + "_" + cleanCamName + "_" + dayFolder + "_" + timeTag + ".jpg";
    else
        filename = channel + "_" + cleanCamName + "_" + dayFolder + "_" + timeTag + ".jpg";

    var rootPath = "";
    if (typeof rootWindow !== "undefined" && rootWindow.generalSettings && rootWindow.generalSettings.snapshotPath !== "")
        rootPath = Context.sanitizePlatformPath(rootWindow.generalSettings.snapshotPath, Context.defaultPicturesPath());
    else if (typeof generalSettings !== "undefined" && generalSettings.snapshotPath !== "")
        rootPath = Context.sanitizePlatformPath(generalSettings.snapshotPath, Context.defaultPicturesPath());
    else
        rootPath = Context.defaultPicturesPath();

    var folder = rootPath + "/" + dayFolder;
    Context.mkpath(folder);
    return folder + "/" + filename;
}

// The list of kinds of report that may show a frame, with "face" added once for a setting saved before the Face detection
// checkbox existed: such a setting kept face labels on by way of "other", so face is added only when "other" is still ticked
// (somebody who unticked it keeps face off). A list that already names face, or an empty one, comes back unchanged.
function kindsWithFace(kinds) {
    var items = String(kinds) === "" ? [] : String(kinds).split(",");
    if (items.indexOf("face") >= 0 || items.indexOf("other") < 0)
        return items.join(",");
    var at = items.indexOf("other");
    items.splice(at, 0, "face");
    return items.join(",");
}

