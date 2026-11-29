#ifndef AUDIOOPEN_H
#define AUDIOOPEN_H

// A failed open leaves the decoder closed, so a later try can call the codec
// again. The video hardware retry frees the context itself and opens the
// software decoder, so that path does not drop it here.
inline bool dropCodecAfterFailedOpen(bool retryingWithoutHardware)
{
    return !retryingWithoutHardware;
}

// A volume rise tries again while the decoder is closed. An open decoder stays
// up. A closed decoder that already tried waits for the next rise.
inline bool retryAudioOpen(bool volumeRising, bool decoderOpen, bool alreadyAttempted)
{
    if (decoderOpen)
        return false;
    return volumeRising || !alreadyAttempted;
}

// Sound comes back on the stream that is already playing.
inline bool audioRetryReconnectsVideo()
{
    return false;
}

#endif
