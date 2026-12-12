#pragma once

#include <cstring>

// How the YouTube tile decodes.
// xcb opens an X11 display and uses VAAPI in that context.
// wayland opens no display. A Wayland display makes libva crash while asking
// the compositor for a DRM device. vaapi-copy still uses the graphics chip
// and uploads a normal frame. The frame is drawn into the tile on the window
// thread. A second framebuffer samples black or as a grid on that GL.
// Any other window system stays in software and uses the picture thread.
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
    if (path == YoutubePicturePath::X11)
        return "vaapi";
    if (path == YoutubePicturePath::WaylandCopy)
        return "vaapi-copy";
    return "no";
}

// Wayland draws into the tile. X11 keeps a picture thread so the wait for the
// next frame does not hold the cameras.
inline bool youtubeDrawsIntoTheTile(YoutubePicturePath path)
{
    return path == YoutubePicturePath::WaylandCopy;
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
