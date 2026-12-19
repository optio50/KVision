#pragma once

// The picture a paused tile is allowed to keep. It is bytes the tile owns.
// A graphics-chip texture is not one of those: freeing the stream turns it
// green on some chips. No owned picture means the tile goes black.

extern "C" {
#include <libavutil/pixfmt.h>
#include <libswscale/swscale.h>
}

inline bool pausedPictureIsOwned(int width, int height)
{
    return width >= 2 && height >= 2;
}

// Copies one software picture into RGB32 bytes (B, G, R, 0xff). The caller
// owns dst. A chip frame has to be downloaded before this.
inline bool copySoftwarePlanesToRgb32(int srcFormat, int width, int height,
                                      const uint8_t *const srcData[4], const int srcStride[4],
                                      uint8_t *dst, int dstStride)
{
    if (!srcData || !srcData[0] || !srcStride || !dst || !pausedPictureIsOwned(width, height))
        return false;
    if (dstStride < width * 4 || srcFormat == AV_PIX_FMT_NONE)
        return false;

    SwsContext *sws = sws_getContext(width, height, static_cast<AVPixelFormat>(srcFormat),
                                     width, height, AV_PIX_FMT_BGRA,
                                     SWS_POINT, nullptr, nullptr, nullptr);
    if (!sws)
        return false;

    uint8_t *dstData[4] = {dst, nullptr, nullptr, nullptr};
    const int dstStride4[4] = {dstStride, 0, 0, 0};
    sws_scale(sws, srcData, srcStride, 0, height, dstData, dstStride4);
    sws_freeContext(sws);

    for (int y = 0; y < height; ++y) {
        uint8_t *row = dst + y * dstStride;
        for (int x = 0; x < width; ++x)
            row[x * 4 + 3] = 0xff;
    }
    return true;
}
