#include "talkecho.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <mutex>
#include <vector>

#ifdef KVISION_HAVE_WEBRTC_APM
#include "webrtc/modules/audio_processing/include/audio_processing.h"
#include "webrtc/modules/interface/module_common_types.h"
#endif

namespace {

std::mutex g_mu;
bool g_on = false;

#ifdef KVISION_HAVE_WEBRTC_APM
webrtc::AudioProcessing *g_apm = nullptr;
int g_rate = 48000;

// Speaker audio, already mono at the microphone rate. Several tiles sounding
// at once cover the same moment and are added, because the microphone hears
// the room, not one tile.
struct Clip {
    double t0 = 0.0;
    std::vector<float> samples;
};

std::vector<Clip> g_clips;
double g_renderTime = -1.0;
std::vector<float> g_capture;

// Copied on the speaker thread and turned into echo reference later, on the microphone side.
struct RawRender {
    double t0 = 0.0;
    std::vector<unsigned char> bytes;
    int rate = 0;
    int channels = 0;
    int sampleSize = 0;
    int sampleType = 0;
};
std::deque<RawRender> g_raw;

int frameSamples()
{
    return std::max(1, g_rate / 100);
}

double nowSeconds()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

float mixedAt(double t)
{
    float sum = 0.0f;
    for (const Clip &clip : g_clips) {
        const double dt = t - clip.t0;
        if (dt < 0.0)
            continue;
        const double idx = dt * static_cast<double>(g_rate);
        if (idx < 0.0 || idx + 1.0 >= static_cast<double>(clip.samples.size()))
            continue;
        const int i0 = static_cast<int>(idx);
        const float frac = static_cast<float>(idx - i0);
        sum += clip.samples[static_cast<size_t>(i0)] * (1.0f - frac)
               + clip.samples[static_cast<size_t>(i0 + 1)] * frac;
    }
    return std::max(-1.0f, std::min(1.0f, sum));
}

void drainRender(double now)
{
    if (!g_apm)
        return;
    // Hold a short moment so a second tile can add into the same sound.
    const double hold = 0.02;
    const double frameSec = 0.01;
    const double ready = now - hold;
    if (g_renderTime < 0.0) {
        if (g_clips.empty())
            return;
        g_renderTime = std::max(g_clips.front().t0, ready - frameSec);
    }
    const int frame = frameSamples();
    std::vector<int16_t> chunk(static_cast<size_t>(frame));
    int guard = 0;
    while (g_renderTime + frameSec <= ready && guard < 10) {
        ++guard;
        for (int i = 0; i < frame; ++i) {
            const double t = g_renderTime + frameSec * (static_cast<double>(i) / static_cast<double>(frame));
            const float s = mixedAt(t);
            const int v = std::max(-32768, std::min(32767, static_cast<int>(std::lrintf(s * 32767.0f))));
            chunk[static_cast<size_t>(i)] = static_cast<int16_t>(v);
        }
        g_renderTime += frameSec;
        webrtc::AudioFrame audio;
        audio.UpdateFrame(0, 0, chunk.data(), static_cast<size_t>(frame), g_rate,
                          webrtc::AudioFrame::kNormalSpeech, webrtc::AudioFrame::kVadUnknown, 1);
        g_apm->AnalyzeReverseStream(&audio);
    }
    if (g_renderTime >= 0.0 && g_renderTime + 0.2 < ready)
        g_renderTime = ready - 0.05;
    const double keep = g_renderTime - 0.05;
    g_clips.erase(std::remove_if(g_clips.begin(), g_clips.end(), [keep](const Clip &clip) {
        const double end = clip.t0 + static_cast<double>(clip.samples.size()) / static_cast<double>(g_rate);
        return end < keep;
    }), g_clips.end());
    while (g_clips.size() > 1 && g_clips.back().t0 - g_clips.front().t0 > 1.0)
        g_clips.erase(g_clips.begin());
}

std::vector<float> toMicRate(const std::vector<float> &in, int inRate)
{
    if (in.empty() || inRate <= 0)
        return {};
    if (inRate == g_rate)
        return in;
    const double step = static_cast<double>(inRate) / static_cast<double>(g_rate);
    const int n = static_cast<int>((static_cast<double>(in.size()) - 1.0) / step);
    if (n <= 0)
        return {};
    std::vector<float> out(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const double pos = step * static_cast<double>(i);
        const int i0 = static_cast<int>(pos);
        const float frac = static_cast<float>(pos - i0);
        const size_t i1 = std::min(static_cast<size_t>(i0 + 1), in.size() - 1);
        out[static_cast<size_t>(i)] = in[static_cast<size_t>(i0)] * (1.0f - frac)
                                      + in[i1] * frac;
    }
    return out;
}

void stopLocked()
{
    g_on = false;
    g_capture.clear();
    g_clips.clear();
    g_raw.clear();
    g_renderTime = -1.0;
    delete g_apm;
    g_apm = nullptr;
}

void ingestRaw()
{
    int produced = 0;
    const int budget = std::max(1, g_rate / 5);
    while (!g_raw.empty() && produced < budget) {
        RawRender raw = std::move(g_raw.front());
        g_raw.pop_front();
        const int bytesPer = raw.sampleSize / 8;
        if (bytesPer <= 0 || raw.channels < 1)
            continue;
        const int frames = static_cast<int>(raw.bytes.size()) / (bytesPer * raw.channels);
        if (frames <= 0)
            continue;
        const bool signed16 = raw.sampleType == 1 && raw.sampleSize == 16;
        std::vector<float> mono;
        mono.reserve(static_cast<size_t>(frames));
        for (int i = 0; i < frames; ++i) {
            float sum = 0.0f;
            for (int c = 0; c < raw.channels; ++c) {
                const unsigned char *s = raw.bytes.data() + (i * raw.channels + c) * bytesPer;
                float v = 0.0f;
                if (signed16) {
                    int16_t n = 0;
                    std::memcpy(&n, s, 2);
                    v = n / 32768.0f;
                } else {
                    std::memcpy(&v, s, 4);
                }
                sum += v;
            }
            mono.push_back(sum / static_cast<float>(raw.channels));
        }
        Clip clip;
        clip.t0 = raw.t0;
        clip.samples = toMicRate(mono, raw.rate);
        produced += static_cast<int>(clip.samples.size());
        if (!clip.samples.empty())
            g_clips.push_back(std::move(clip));
    }
}
#else
void stopLocked()
{
    g_on = false;
}
#endif

} // namespace

bool TalkEcho::start(int micRate)
{
    std::lock_guard<std::mutex> lock(g_mu);
    stopLocked();
#ifdef KVISION_HAVE_WEBRTC_APM
    if (micRate != 8000 && micRate != 16000 && micRate != 32000 && micRate != 48000)
        return false;
    g_apm = webrtc::AudioProcessing::Create();
    if (!g_apm)
        return false;
    g_apm->echo_cancellation()->enable_drift_compensation(false);
    // Low suppression keeps the talker in the signal while the camera is playing.
    // Moderate suppression was ducking the microphone for the whole hold.
    g_apm->echo_cancellation()->set_suppression_level(webrtc::EchoCancellation::kLowSuppression);
    if (g_apm->echo_cancellation()->Enable(true) != 0) {
        stopLocked();
        return false;
    }
    g_rate = micRate;
    g_on = true;
    return true;
#else
    (void)micRate;
    return false;
#endif
}

void TalkEcho::stop()
{
    std::lock_guard<std::mutex> lock(g_mu);
    stopLocked();
}

bool TalkEcho::running()
{
    std::lock_guard<std::mutex> lock(g_mu);
    return g_on;
}

void TalkEcho::pushRender(const char *data, int bytes, int rate, int channels, int sampleSize, int sampleType)
{
    if (!data || bytes <= 0 || rate < 8000 || channels < 1 || channels > 2)
        return;
    const int bytesPer = sampleSize / 8;
    const bool signed16 = sampleType == 1 && sampleSize == 16;
    const bool float32 = sampleType == 3 && sampleSize == 32;
    if (bytesPer <= 0 || (!signed16 && !float32))
        return;
    std::lock_guard<std::mutex> lock(g_mu);
    if (!g_on)
        return;
#ifdef KVISION_HAVE_WEBRTC_APM
    RawRender raw;
    raw.t0 = nowSeconds();
    raw.bytes.assign(reinterpret_cast<const unsigned char *>(data),
                     reinterpret_cast<const unsigned char *>(data) + bytes);
    raw.rate = rate;
    raw.channels = channels;
    raw.sampleSize = sampleSize;
    raw.sampleType = sampleType;
    g_raw.push_back(std::move(raw));
    size_t queued = 0;
    for (const RawRender &item : g_raw)
        queued += item.bytes.size();
    const size_t cap = static_cast<size_t>(std::max(g_rate, 8000)) * 8;
    while (g_raw.size() > 1 && queued > cap) {
        queued -= g_raw.front().bytes.size();
        g_raw.pop_front();
    }
#else
    (void)bytesPer;
    (void)signed16;
    (void)float32;
#endif
}

void TalkEcho::processCapture(const float *in, int count, int micRate, std::vector<float> &cleaned)
{
    if (!in || count <= 0)
        return;
    std::lock_guard<std::mutex> lock(g_mu);
    if (!g_on)
        return;
#ifdef KVISION_HAVE_WEBRTC_APM
    if (!g_apm || micRate != g_rate)
        return;
    ingestRaw();
    drainRender(nowSeconds());
    g_capture.insert(g_capture.end(), in, in + count);
    const int frame = frameSamples();
    std::vector<int16_t> chunk(static_cast<size_t>(frame));
    while (static_cast<int>(g_capture.size()) >= frame) {
        for (int i = 0; i < frame; ++i) {
            const int v = std::max(-32768, std::min(32767, static_cast<int>(std::lrintf(g_capture[static_cast<size_t>(i)] * 32767.0f))));
            chunk[static_cast<size_t>(i)] = static_cast<int16_t>(v);
        }
        webrtc::AudioFrame audio;
        audio.UpdateFrame(0, 0, chunk.data(), static_cast<size_t>(frame), g_rate,
                          webrtc::AudioFrame::kNormalSpeech, webrtc::AudioFrame::kVadUnknown, 1);
        g_apm->set_stream_delay_ms(100);
        if (g_apm->ProcessStream(&audio) == 0) {
            for (int i = 0; i < frame; ++i)
                cleaned.push_back(audio.data_[i] / 32768.0f);
        } else {
            cleaned.insert(cleaned.end(), g_capture.begin(), g_capture.begin() + frame);
        }
        g_capture.erase(g_capture.begin(), g_capture.begin() + frame);
    }
#else
    (void)micRate;
    (void)cleaned;
#endif
}

extern "C" void kvisionTalkPushRender(const char *data, int bytes, int rate, int channels, int sampleSize, int sampleType)
{
    TalkEcho::pushRender(data, bytes, rate, channels, sampleSize, sampleType);
}
