#ifndef ARCHIVEFRAME_H
#define ARCHIVEFRAME_H

#include <cstdint>

// Placement of a recording picture inside the archive item. The picture keeps its
// shape and sits in the middle, with black on the leftover sides.
struct ArchiveVideoRect {
    double x = 0;
    double y = 0;
    double width = 0;
    double height = 0;
};

inline ArchiveVideoRect archiveVideoRect(double itemWidth, double itemHeight, int pictureWidth, int pictureHeight)
{
    ArchiveVideoRect rect;
    if (itemWidth <= 0.0 || itemHeight <= 0.0 || pictureWidth <= 0 || pictureHeight <= 0)
        return rect;
    const double scaleX = itemWidth / double(pictureWidth);
    const double scaleY = itemHeight / double(pictureHeight);
    const double scale = scaleX < scaleY ? scaleX : scaleY;
    rect.width = double(pictureWidth) * scale;
    rect.height = double(pictureHeight) * scale;
    rect.x = (itemWidth - rect.width) / 2.0;
    rect.y = (itemHeight - rect.height) / 2.0;
    return rect;
}

// Packed YV12: a full Y plane, then V, then U, each chroma plane a quarter of Y.
// Odd sizes are not a picture this player can place.
struct ArchiveYv12Layout {
    int yBytes = 0;
    int chromaBytes = 0;
    bool ok = false;
};

inline ArchiveYv12Layout archiveYv12Layout(int width, int height, int bytes)
{
    ArchiveYv12Layout layout;
    if (width < 2 || height < 2 || (width & 1) || (height & 1))
        return layout;
    const int yBytes = width * height;
    const int chromaBytes = yBytes / 4;
    if (bytes < yBytes + chromaBytes * 2)
        return layout;
    layout.yBytes = yBytes;
    layout.chromaBytes = chromaBytes;
    layout.ok = true;
    return layout;
}

// A frame that is only a little older than the one on screen is a late finish and
// would make the picture jump backward. A jump of two seconds or more is a seek.
// Reverse play is already in order, so every frame of it is shown.
inline bool archiveFrameShouldShow(int speedMultiplier, int64_t shownStampMs, int64_t stampMs)
{
    if (speedMultiplier > 0 && stampMs >= 0 && shownStampMs >= 0 && stampMs <= shownStampMs
            && shownStampMs - stampMs < 2000)
        return false;
    return true;
}

#endif
