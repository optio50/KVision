#ifndef LIVEAUDIO_H
#define LIVEAUDIO_H

// A live tile decodes audio when its volume is up and the wall has not
// turned audio off. The same test is written on the two live players.
inline bool decodeLiveAudio(double volume, bool disableAudioEntirely)
{
    return volume > 0.0 && !disableAudioEntirely;
}

#endif
