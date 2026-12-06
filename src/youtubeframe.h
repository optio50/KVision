#pragma once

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
