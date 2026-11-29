#ifndef FACEBUFFER_H
#define FACEBUFFER_H

#include <QByteArray>

// The detection parse buffer stays within 1 MB, except one face picture that
// has not finished arriving. That picture is kept whole. At 8 MB with no end
// marker it is dropped. Scan cursors move with the bytes that were dropped.
// They are not cleared, and the capture they already accepted is not logged again.
constexpr int kFaceBufferCap = 1024 * 1024;
constexpr int kFaceBufferHardCap = 8 * 1024 * 1024;

struct FaceBufferTrim {
    int dropPrefix = 0;
    int truncateTo = -1; // after the prefix drop, shorten to this length when >= 0
    int jsonScanned = 0;
    int faceJsonScanned = 0;
    int facePicFrom = 0;
    bool pendingFace = false;
};

// Start index of a JPEG that the cut would split, or -1. An unfinished picture
// runs through the end of the buffer.
inline int jpegSpanningCut(const QByteArray &data, int cut, bool *unfinished)
{
    if (unfinished)
        *unfinished = false;
    const QByteArray startMark("\xff\xd8\xff", 3);
    const QByteArray endMark("\xff\xd9", 2);
    int from = 0;
    while (from + 3 < data.size()) {
        const int start = data.indexOf(startMark, from);
        if (start < 0)
            break;
        const int marker = data.indexOf(endMark, start + 3);
        const int end = marker < 0 ? data.size() : marker + 2;
        if (start < cut && end > cut) {
            if (unfinished)
                *unfinished = marker < 0;
            return start;
        }
        if (marker < 0)
            break;
        from = marker + 2;
    }
    return -1;
}

// A finished JPEG is protected when an unparsed faceCapture sits in front of it.
// One that was already parsed, or that has nothing waiting, can be trimmed.
inline bool unparsedFaceCaptureBeforeJpeg(const QByteArray &buf, int faceJsonScanned, int jpegStart)
{
    if (jpegStart < 0)
        return false;
    const int at = buf.indexOf("\"faceCapture\"", faceJsonScanned > 0 ? faceJsonScanned : 0);
    return at >= 0 && at < jpegStart;
}

inline int finishedFaceProtect(int protect, bool unfinished, bool pendingFace, bool pendingValid,
                               int faceJsonScanned, const QByteArray &buf)
{
    if (protect < 0)
        return -1;
    if (unfinished || pendingFace || pendingValid)
        return protect;
    if (unparsedFaceCaptureBeforeJpeg(buf, faceJsonScanned, protect))
        return protect;
    return -1;
}

// protectJpegStart is the start of a picture the cut would split, or -1 when
// the cut does not land inside a picture that is still needed.
inline FaceBufferTrim trimFaceParseBuffer(int size, int protectJpegStart,
    int jsonScanned, int faceJsonScanned, int facePicFrom, bool pendingFace,
    bool unfinishedJpeg = false)
{
    FaceBufferTrim out;
    out.jsonScanned = jsonScanned;
    out.faceJsonScanned = faceJsonScanned;
    out.facePicFrom = facePicFrom;
    out.pendingFace = pendingFace;
    if (size <= kFaceBufferCap)
        return out;

    if (unfinishedJpeg && protectJpegStart >= 0 && size > kFaceBufferHardCap) {
        const int keep = protectJpegStart > size ? size : protectJpegStart;
        out.truncateTo = keep < 0 ? 0 : keep;
        auto clamp = [keep](int cursor) {
            if (cursor < 0)
                return 0;
            return cursor > keep ? keep : cursor;
        };
        out.jsonScanned = clamp(jsonScanned);
        out.faceJsonScanned = clamp(faceJsonScanned);
        out.facePicFrom = clamp(facePicFrom);
        return out;
    }

    int drop = size - kFaceBufferCap / 2;
    if (protectJpegStart >= 0 && drop > protectJpegStart)
        drop = protectJpegStart;
    // The face capture in front of this picture stays, and the cursor still covers it.
    if (protectJpegStart >= 0 && faceJsonScanned <= protectJpegStart)
        drop = 0;
    if (drop < 0)
        drop = 0;
    if (drop > size)
        drop = size;
    out.dropPrefix = drop;
    auto shift = [drop](int cursor) { return cursor <= drop ? 0 : cursor - drop; };
    out.jsonScanned = shift(jsonScanned);
    out.faceJsonScanned = shift(faceJsonScanned);
    out.facePicFrom = shift(facePicFrom);
    return out;
}

#endif
