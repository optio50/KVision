#ifndef TALKECHO_H
#define TALKECHO_H

#include <vector>

// Removes this computer's speaker sound from the talk microphone.
// The live players feed pushRender with the samples they play. processCapture
// cleans the microphone. If start returns false, the caller keeps the tile silent.
namespace TalkEcho {

bool start(int micRate);
void stop();
bool running();

// sampleType matches QAudioFormat::SampleType: 1 signed, 2 unsigned, 3 float.
void pushRender(const char *data, int bytes, int rate, int channels, int sampleSize, int sampleType);

// Appends cleaned samples. A short tail is held until the next call so the
// canceller always sees 10 ms frames. The held tail is not dropped.
void processCapture(const float *in, int count, int micRate, std::vector<float> &cleaned);

}

#endif
