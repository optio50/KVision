#pragma once

#include <cstring>

// How the YouTube tile decodes.
// Both window systems copy a finished frame off the chip, then draw that
// frame into the tile on the window thread. A second graphics context flashed
// the tile black once the window moved to another chip. The window's display
// is not passed in. An X11 display puts the copy on the screen's chip, and a
// Wayland display makes libva crash while asking the compositor for a DRM
// device. The wait for the next frame stays off this thread, because the
// cameras draw here too. Any other window system stays in software and uses
// the picture thread.
enum class YoutubePicturePath { Software, X11, WaylandCopy };

inline YoutubePicturePath youtubePicturePath(const char *platform)
{
    if (!platform || !platform[0])
        return YoutubePicturePath::Software;
    if (std::strcmp(platform, "xcb") == 0)
        return YoutubePicturePath::X11;
    if (std::strcmp(platform, "wayland") == 0)
        return YoutubePicturePath::WaylandCopy;
    return YoutubePicturePath::Software;
}

inline const char *youtubeHwdecName(YoutubePicturePath path)
{
    if (path == YoutubePicturePath::X11 || path == YoutubePicturePath::WaylandCopy)
        return "vaapi-copy";
    return "no";
}

// The native display is what pins the copy to the screen's chip. Leave it
// unset on every window system. Wayland also crashes libva if one is passed.
inline bool youtubePassesNativeDisplay(YoutubePicturePath)
{
    return false;
}

// X11 and Wayland draw into the tile. The wait for the next frame stays off
// this thread. Another window system keeps a picture thread.
inline bool youtubeDrawsIntoTheTile(YoutubePicturePath path)
{
    return path == YoutubePicturePath::X11 || path == YoutubePicturePath::WaylandCopy;
}

// Two pictures. The wall copies the one that is finished. mpv draws into the other.
// Publishing swaps them, so the wall never copies the picture mpv is about to draw.
struct YoutubeFrameSlots {
    int shown = 0;
    int drawing = 1;

    void publish()
    {
        const int finished = drawing;
        drawing = shown;
        shown = finished;
    }
};

// The wall copies a picture only when mpv already drew it at the tile's size.
// A 720p picture copied into a smaller or larger tile is scaled a second time.
inline bool youtubePictureMatchesTile(int tileW, int tileH, int pictureW, int pictureH)
{
    return tileW >= 16 && tileH >= 16 && pictureW == tileW && pictureH == tileH;
}

// mpv already scaled the picture to the tile. The copy and the screen sample
// take those pixels as they are. Blending neighbors is what made the tile duller
// than the mpv window at the same size.
inline bool youtubePictureSampleIsExact()
{
    return true;
}

// A frame that is black in every sample is the flash, not a new picture.
// One bright sample keeps the frame. The picture already on the tile stays.
inline bool youtubeFrameIsBlank(const unsigned char *rgba, int pixels)
{
    if (!rgba || pixels <= 0)
        return false;
    for (int i = 0; i < pixels; ++i) {
        const unsigned char *p = rgba + i * 4;
        if (p[0] >= 12 || p[1] >= 12 || p[2] >= 12)
            return false;
    }
    return true;
}

// The panel refreshes faster than the video. A 29.97 fps picture on a 60 Hz
// screen is shown again on the refreshes between pictures. That second show
// is what keeps the motion on the screen clock. A paused or finished picture
// stays as it is. A picture drawn in the tile already runs on the window
// thread, so it does not ask for another pass.
inline bool youtubeRedrawOnRefresh(bool pictureOnScreen, bool paused, bool ended,
                                   bool drawsIntoTheTile)
{
    return pictureOnScreen && !paused && !ended && !drawsIntoTheTile;
}
