#include "hikvisiontalk.h"

#include "talkecho.h"
#include "loginguard.h"
#include "talkauth.h"

#include <QAudioDeviceInfo>
#include <QAudioFormat>
#include <QAudioInput>
#include <QAudioOutput>
#include <QCoreApplication>
#include <QByteArray>
#include <QIODevice>
#include <QMutex>
#include <QDebug>
#include <QFileInfo>
#include <QPointer>
#include <QAuthenticator>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits.h>
#include <unistd.h>

namespace {

// The Hikvision voice-talk component loads libopenal.so.1 and libAudioRender.so by the
// relative path "./", so the process working directory must be the SDK library folder while a
// session is opened. Only one thread may change the directory at a time.
std::mutex g_cwdMutex;

std::atomic<long> g_talkReturnedPackets{0};
std::atomic<long> g_returnFlag1{0};
std::atomic<long long> g_returnLastUs{0};
std::atomic<long long> g_returnMaxGapUs{0};

// Encoded voice from the camera. The callback only copies it. Playback is elsewhere.
struct ReturnQueue {
    std::mutex m;
    std::deque<uint8_t> encoded;
    bool open = false;
    bool logged = false;
};
ReturnQueue g_return;

void CALLBACK talkReceiveCallback(LONG, char *buf, DWORD size, BYTE flag, void *)
{
    ++g_talkReturnedPackets;
    if (flag == 1)
        ++g_returnFlag1;
    // Flag 1 is the camera's microphone. Flag 0 is local audio and is not played.
    if (!buf || size == 0 || size > 65536 || flag != 1)
        return;
    std::lock_guard<std::mutex> lock(g_return.m);
    if (!g_return.open)
        return;
    if (!g_return.logged) {
        g_return.logged = true;
        qDebug() << "[Talk] First voice packet from the camera, bytes" << size;
    }
    const auto nowUs = std::chrono::duration_cast<std::chrono::microseconds>(
                           std::chrono::steady_clock::now().time_since_epoch())
                           .count();
    const auto prevUs = g_returnLastUs.exchange(nowUs);
    if (prevUs > 0) {
        const auto gapUs = nowUs - prevUs;
        auto cur = g_returnMaxGapUs.load();
        while (gapUs > cur && !g_returnMaxGapUs.compare_exchange_weak(cur, gapUs)) {
        }
    }
    g_return.encoded.insert(g_return.encoded.end(), reinterpret_cast<const uint8_t *>(buf),
                            reinterpret_cast<const uint8_t *>(buf) + size);
    const size_t cap = 65536;
    if (g_return.encoded.size() > cap) {
        g_return.encoded.erase(g_return.encoded.begin(),
                               g_return.encoded.begin() + static_cast<long>(g_return.encoded.size() - cap));
    }
}

// A 401, or a second challenge that was aborted, records the refusal. The
// warning is printed once, when talk is the call that finds it out. A later
// open does not send the password and does not print again.
bool noteTalkRefusal(QNetworkReply *reply, const QString &ip, const QString &user, const QString &pass)
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const bool secondChallenge = reply->property("talkRefused").toBool();
    const bool httpRefusal = LoginGuard::isHttpAuthRefusal(status)
        || reply->error() == QNetworkReply::AuthenticationRequiredError;
    if (!secondChallenge && !httpRefusal)
        return false;
    if (!LoginGuard::instance().isRefused(ip, user, pass)) {
        LoginGuard::instance().refuse(ip, user, pass);
        qWarning() << "[Talk]" << ip << "refused the password. Not sending it again.";
    }
    return true;
}

// The speakers pull this. The screen thread only appends. A push timer that
// writes a short piece at a time runs dry after a few seconds and each later
// piece starts and stops on its own.
class ReturnSource : public QIODevice
{
public:
    explicit ReturnSource(HikvisionTalk *owner)
        : QIODevice(owner)
        , m_owner(owner)
    {
    }

    void setPlayRate(int rate) { m_rate = rate > 0 ? rate : 48000; }

    void append(const int16_t *pcm, int n)
    {
        if (!pcm || n <= 0)
            return;
        std::lock_guard<std::mutex> lock(m_mu);
        m_pcm.insert(m_pcm.end(), pcm, pcm + n);
        const int cap = std::max(m_rate * 2, 8000); // about two seconds
        if (static_cast<int>(m_pcm.size()) > cap) {
            const int extra = static_cast<int>(m_pcm.size()) - cap;
            m_pcm.erase(m_pcm.begin(), m_pcm.begin() + extra);
        }
    }

    void clear()
    {
        std::lock_guard<std::mutex> lock(m_mu);
        m_pcm.clear();
        m_primed = false;
        m_marked.store(false);
    }

protected:
    qint64 readData(char *data, qint64 maxlen) override
    {
        const int want = static_cast<int>(maxlen / 2);
        if (want <= 0 || !data)
            return 0;
        std::vector<int16_t> out(static_cast<size_t>(want), 0);
        int got = 0;
        int peak = 0;
        {
            std::lock_guard<std::mutex> lock(m_mu);
            // The speaker pulls this queue empty and keeps only its own buffer.
            // That buffer has to be full of real audio before the first sample
            // is handed over, or a late packet is written in as silence.
            const int prime = std::max(1, m_rate * 6 / 10); // about 600 ms
            if (!m_primed && static_cast<int>(m_pcm.size()) >= prime)
                m_primed = true;
            if (m_primed && !m_pcm.empty()) {
                got = std::min(want, static_cast<int>(m_pcm.size()));
                for (int i = 0; i < got; ++i) {
                    out[static_cast<size_t>(i)] = m_pcm[static_cast<size_t>(i)];
                    peak = std::max(peak, std::abs(static_cast<int>(m_pcm[static_cast<size_t>(i)])));
                }
                m_pcm.erase(m_pcm.begin(), m_pcm.begin() + got);
            }
        }
        // Nothing ready: return nothing. Writing silence here cuts a word,
        // because the speaker plays that silence in place of the late packet.
        if (got <= 0)
            return 0;
        std::memcpy(data, out.data(), static_cast<size_t>(got) * 2);
        TalkEcho::pushRender(reinterpret_cast<const char *>(out.data()), got * 2, m_rate, 1, 16, 1);
        if (peak >= 500 && !m_marked.exchange(true))
            QMetaObject::invokeMethod(m_owner, "markHearing", Qt::QueuedConnection);
        return static_cast<qint64>(got) * 2;
    }

    qint64 writeData(const char *, qint64) override { return 0; }

    qint64 bytesAvailable() const override
    {
        std::lock_guard<std::mutex> lock(m_mu);
        if (!m_primed)
            return QIODevice::bytesAvailable();
        return static_cast<qint64>(m_pcm.size()) * 2 + QIODevice::bytesAvailable();
    }

private:
    HikvisionTalk *m_owner = nullptr;
    mutable std::mutex m_mu;
    std::vector<int16_t> m_pcm;
    int m_rate = 48000;
    bool m_primed = false;
    std::atomic<bool> m_marked{false};
};

// Expand camera samples to the speaker rate without drifting. Each output
// sample lands on the exact input position outIndex * inRate / outRate.
void resampleToPlay(std::vector<int16_t> &hold, int64_t &in0, int64_t &outN,
                    int inRate, int outRate, const int16_t *in, int n, std::vector<int16_t> &dst)
{
    if (!in || n <= 0 || inRate <= 0 || outRate <= 0)
        return;
    if (inRate == outRate) {
        dst.insert(dst.end(), in, in + n);
        return;
    }
    hold.insert(hold.end(), in, in + n);
    while (hold.size() >= 2) {
        const int64_t num = outN * static_cast<int64_t>(inRate);
        const int64_t idx = num / outRate - in0;
        const int64_t frac = num % outRate;
        if (idx < 0) {
            ++outN;
            continue;
        }
        if (idx + 1 >= static_cast<int64_t>(hold.size()))
            break;
        int64_t sample = (static_cast<int64_t>(hold[static_cast<size_t>(idx)]) * (outRate - frac)
                          + static_cast<int64_t>(hold[static_cast<size_t>(idx + 1)]) * frac)
                         / outRate;
        sample = std::max<int64_t>(-32768, std::min<int64_t>(32767, sample));
        dst.push_back(static_cast<int16_t>(sample));
        ++outN;
    }
    const int64_t dropTo = (outN * static_cast<int64_t>(inRate)) / outRate - in0;
    if (dropTo > 1 && dropTo < static_cast<int64_t>(hold.size())) {
        const auto drop = static_cast<size_t>(dropTo - 1);
        hold.erase(hold.begin(), hold.begin() + static_cast<long>(drop));
        in0 += static_cast<int64_t>(drop);
    }
}

} // namespace

QString HikvisionTalk::sdkLibDir()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + QStringLiteral("/../src/hikvision_sdk/lib"),
        appDir + QStringLiteral("/../lib/kvision"),
        appDir + QStringLiteral("/../lib64/kvision"),
        QStringLiteral("/usr/lib/kvision"),
    };
    for (const QString &dir : candidates) {
        if (QFileInfo::exists(dir + QStringLiteral("/libopenal.so.1")))
            return QFileInfo(dir).canonicalFilePath();
    }
    return QString();
}

HikvisionTalk::HikvisionTalk(SessionProvider provider, QObject *parent)
    : QObject(parent)
    , m_provider(std::move(provider))
    , m_resampler(48000, 8000)
    , m_processor(8000)
{
    m_connectTimeout.setSingleShot(true);
    m_connectTimeout.setInterval(12000);
    connect(&m_connectTimeout, &QTimer::timeout, this, [this]() {
        if (m_active && !m_live)
            endSession(tr("The camera did not answer the talk request in time."));
    });

    // Safety net: if the button release is ever missed, never leave the microphone open.
    m_maxDuration.setSingleShot(true);
    m_maxDuration.setInterval(90000);
    connect(&m_maxDuration, &QTimer::timeout, this, [this]() {
        if (m_active)
            endSession(tr("Talk stopped after 90 seconds."));
    });
    m_returnTimer.setInterval(10);
    connect(&m_returnTimer, &QTimer::timeout, this, &HikvisionTalk::drainReturn);
}

HikvisionTalk::~HikvisionTalk()
{
    stopReturnPlayer();
    releaseCapture();
    TalkEcho::stop();
    if (m_job) {
        m_job->stop = true;
        m_job->cv.notify_all();
        // Give the worker a moment to close the session; never block shutdown for long.
        for (int i = 0; i < 20 && !m_job->done; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

QStringList HikvisionTalk::microphones() const
{
    QStringList names;
    const auto devices = QAudioDeviceInfo::availableDevices(QAudio::AudioInput);
    for (const QAudioDeviceInfo &d : devices) {
        const QString name = d.deviceName();
        if (name.contains(QStringLiteral(".monitor"), Qt::CaseInsensitive))
            continue; // loopback of a speaker, not a real microphone
        names << name;
    }
    // With the PulseAudio/PipeWire backend the real microphones are listed by their
    // "alsa_input" / "bluez_input" names. The raw ALSA plugin names that Qt can also report
    // (lavrate, jack, hw:CARD=..., ...) are not useful choices, so hide them when real ones exist.
    QStringList real;
    for (const QString &n : qAsConst(names)) {
        if (n.contains(QStringLiteral("_input.")) || n.startsWith(QStringLiteral("alsa_input")))
            real << n;
    }
    return real.isEmpty() ? names : real;
}

bool HikvisionTalk::start(const QString &key, const QString &ip, int port, const QString &user,
                          const QString &pass, const QString &micName, double gain, double boostDb)
{
    if (m_active) {
        qWarning() << "[Talk] A talk session is already active";
        return false;
    }
    if (m_job && !m_job->done) {
        qWarning() << "[Talk] The previous talk session is still closing";
        emit finished(key, tr("The previous talk session is still closing. Try again in a moment."));
        return false;
    }
    if (sdkLibDir().isEmpty()) {
        qWarning() << "[Talk] Hikvision voice components were not found";
        emit finished(key, tr("The Hikvision voice components were not found."));
        return false;
    }

    // Pick the microphone.
    QAudioDeviceInfo device = QAudioDeviceInfo::defaultInputDevice();
    if (!micName.isEmpty()) {
        for (const QAudioDeviceInfo &d : QAudioDeviceInfo::availableDevices(QAudio::AudioInput)) {
            if (d.deviceName() == micName) {
                device = d;
                break;
            }
        }
    }
    if (device.isNull()) {
        emit finished(key, tr("No microphone was found."));
        return false;
    }

    QAudioFormat fmt;
    fmt.setSampleRate(48000);
    fmt.setChannelCount(1);
    fmt.setSampleSize(16);
    fmt.setCodec(QStringLiteral("audio/pcm"));
    fmt.setByteOrder(QAudioFormat::LittleEndian);
    fmt.setSampleType(QAudioFormat::SignedInt);
    if (!device.isFormatSupported(fmt))
        fmt = device.nearestFormat(fmt);
    if (fmt.sampleSize() != 16 || fmt.sampleType() != QAudioFormat::SignedInt
        || fmt.byteOrder() != QAudioFormat::LittleEndian || fmt.channelCount() != 1
        || fmt.sampleRate() < 8000) {
        qWarning() << "[Talk] Unsupported microphone format" << fmt;
        emit finished(key, tr("The microphone does not offer a supported audio format."));
        return false;
    }

    m_inputRate = fmt.sampleRate();
    m_gain = std::max(0.1, std::min(8.0, gain));
    m_boostDb = boostDb;
    m_prelive.clear();
    m_prelivePeak = 0.0f;
    m_micPeakMax = 0.0f;
    m_sentPeakMax = 0.0f;
    const bool echo = TalkEcho::start(m_inputRate);
    if (echo != m_echoReady) {
        m_echoReady = echo;
        emit echoReadyChanged();
    }
    configureAudioChain(FormatUlaw, 8000); // until the camera tells us what it wants

    m_input = new QAudioInput(device, fmt, this);
    m_input->setBufferSize(m_inputRate / 10 * 2); // about 100 ms
    m_io = m_input->start();
    if (!m_io || m_input->error() != QAudio::NoError) {
        qWarning() << "[Talk] Could not open the microphone" << (m_input ? m_input->error() : -1);
        releaseCapture();
        TalkEcho::stop();
        if (m_echoReady) {
            m_echoReady = false;
            emit echoReadyChanged();
        }
        emit finished(key, tr("Could not open the microphone."));
        return false;
    }
    connect(m_io, &QIODevice::readyRead, this, &HikvisionTalk::onAudioReady);

    auto job = std::make_shared<Job>();
    job->ip = ip;
    job->port = port;
    job->user = user;
    job->pass = pass;
    m_job = job;

    m_active = true;
    m_live = false;
    m_activeKey = key;
    m_level = 0.0;
    m_levelTicks = 0;
    emit activeChanged();
    emit liveChanged();

    m_connectTimeout.start();
    m_maxDuration.start();

    std::thread([this, job]() { workerMain(job); }).detach();
    qDebug() << "[Talk] Started for" << ip << "using microphone" << device.deviceName();
    return true;
}

void HikvisionTalk::stop()
{
    if (!m_active)
        return;
    endSession(QString());
}

void HikvisionTalk::endSession(const QString &message)
{
    if (!m_active)
        return;
    stopReturnPlayer();
    const QString key = m_activeKey;
    m_connectTimeout.stop();
    m_maxDuration.stop();
    releaseCapture();
    if (m_job) {
        m_job->stop = true;
        m_job->cv.notify_all();
    }
    m_active = false;
    m_live = false;
    m_activeKey.clear();
    m_level = 0.0;
    m_prelive.clear();
    qDebug() << "[Talk] Microphone peak" << m_micPeakMax << "loudest sent" << m_sentPeakMax;
    m_prelivePeak = 0.0f;
    m_micPeakMax = 0.0f;
    m_sentPeakMax = 0.0f;
    TalkEcho::stop();
    if (m_echoReady) {
        m_echoReady = false;
        emit echoReadyChanged();
    }
    emit activeChanged();
    emit liveChanged();
    emit levelChanged();
    emit finished(key, message);
    qDebug() << "[Talk] Ended" << (message.isEmpty() ? QStringLiteral("normally") : message);
}

// Sets up resampling, levelling and encoding for the format the camera asked for.
bool HikvisionTalk::configureAudioChain(int format, int outRate)
{
    m_format = static_cast<Format>(format);
    m_outRate = outRate;
    m_resampler = TalkAudio::Resampler(m_inputRate, outRate);
    m_processor = TalkAudio::VoiceProcessor(outRate);
    m_processor.setGain(m_gain);
    m_processor.setOutputBoostDb(m_boostDb);
    m_pending.clear();
    m_aac.reset();

    int frameMs = 20; // G.711 is sent in 20 ms frames
    if (m_format == FormatAac) {
        m_aac.reset(new TalkAacEncoder());
        if (!m_aac->open(outRate, 32000)) {
            m_aac.reset();
            return false;
        }
        frameMs = std::max(1, m_aac->frameSize() * 1000 / outRate);
    }
    m_maxQueued = static_cast<size_t>(std::max(8, 1000 / frameMs)); // about one second at most
    if (m_job)
        m_job->paceMs = frameMs;
    return true;
}

void HikvisionTalk::releaseCapture()
{
    if (m_input) {
        if (m_io)
            disconnect(m_io, nullptr, this, nullptr);
        m_input->stop();
        m_input->deleteLater();
        m_input = nullptr;
        m_io = nullptr;
    }
    m_pending.clear();
}

void HikvisionTalk::rememberSpeech(const float *samples, int count)
{
    if (!samples || count <= 0 || m_inputRate <= 0)
        return;
    m_prelive.insert(m_prelive.end(), samples, samples + count);
    const size_t cap = static_cast<size_t>(m_inputRate); // about one second
    if (m_prelive.size() > cap)
        m_prelive.erase(m_prelive.begin(), m_prelive.begin() + static_cast<long>(m_prelive.size() - cap));
}

void HikvisionTalk::queueVoice(const float *samples, int count, float micPeak)
{
    if (!m_job || !samples || count <= 0)
        return;

    // A quiet microphone is not sent. Some cameras close their own microphone
    // while anything is arriving, so a hold with nobody speaking would come back silent.
    // micPeak is the microphone before echo cancellation and before the level
    // boost. Room noise here peaks near 0.004, so 0.01 keeps a normal voice.
    const float speakPeak = 0.01f;
    if (micPeak < speakPeak) {
        m_level *= 0.8;
        if (++m_levelTicks >= 3) {
            m_levelTicks = 0;
            emit levelChanged();
        }
        return;
    }

    std::vector<float> out;
    out.reserve(static_cast<size_t>(count) * static_cast<size_t>(m_outRate) / static_cast<size_t>(m_inputRate) + 2);
    m_resampler.process(samples, count, out);
    if (out.empty())
        return;

    const float peak = m_processor.process(out.data(), static_cast<int>(out.size()));
    m_sentPeakMax = std::max(m_sentPeakMax, peak);
    m_level = std::max(static_cast<double>(peak), m_level * 0.8);
    if (++m_levelTicks >= 3) {
        m_levelTicks = 0;
        emit levelChanged();
    }

    if (m_format == FormatAac) {
        if (!m_aac)
            return;
        std::vector<int16_t> pcm(out.size());
        for (size_t i = 0; i < out.size(); ++i)
            pcm[i] = static_cast<int16_t>(std::max(-32768, std::min(32767, static_cast<int>(std::lrintf(out[i] * 32767.0f)))));
        std::vector<std::vector<uint8_t>> frames;
        m_aac->encode(pcm.data(), static_cast<int>(pcm.size()), frames);
        if (frames.empty())
            return;
        {
            std::lock_guard<std::mutex> lock(m_job->m);
            for (auto &f : frames)
                m_job->frames.push_back(std::move(f));
            while (m_job->frames.size() > m_maxQueued)
                m_job->frames.pop_front();
        }
        m_job->cv.notify_one();
        return;
    }

    // G.711, sent in 20 ms (160 byte) frames.
    for (float s : out) {
        int v = static_cast<int>(std::lrintf(s * 32767.0f));
        v = std::max(-32768, std::min(32767, v));
        m_pending.push_back(m_format == FormatAlaw ? TalkAudio::linearToAlaw(static_cast<int16_t>(v))
                                                   : TalkAudio::linearToUlaw(static_cast<int16_t>(v)));
    }
    const size_t frame = 160;
    size_t offset = 0;
    {
        std::lock_guard<std::mutex> lock(m_job->m);
        while (m_pending.size() - offset >= frame) {
            m_job->frames.emplace_back(m_pending.begin() + static_cast<long>(offset),
                                       m_pending.begin() + static_cast<long>(offset + frame));
            offset += frame;
        }
        while (m_job->frames.size() > m_maxQueued)
            m_job->frames.pop_front();
    }
    if (offset > 0)
        m_pending.erase(m_pending.begin(), m_pending.begin() + static_cast<long>(offset));
    m_job->cv.notify_one();
}

void HikvisionTalk::onAudioReady()
{
    if (!m_io || !m_active)
        return;
    const QByteArray raw = m_io->readAll();
    const int count = raw.size() / 2;
    if (count <= 0)
        return;
    std::vector<float> in(static_cast<size_t>(count));
    const int16_t *src = reinterpret_cast<const int16_t *>(raw.constData());
    float rawPeak = 0.0f;
    for (int i = 0; i < count; ++i) {
        in[static_cast<size_t>(i)] = src[i] / 32768.0f;
        rawPeak = std::max(rawPeak, std::fabs(in[static_cast<size_t>(i)]));
    }
    m_micPeakMax = std::max(m_micPeakMax, rawPeak);
    std::vector<float> cleaned;
    const float *use = in.data();
    int useCount = count;
    if (m_echoReady) {
        TalkEcho::processCapture(in.data(), count, m_inputRate, cleaned);
        if (!cleaned.empty()) {
            use = cleaned.data();
            useCount = static_cast<int>(cleaned.size());
        }
    }
    if (useCount <= 0)
        return;
    if (!m_live || !m_job) {
        m_prelivePeak = std::max(m_prelivePeak, rawPeak);
        float peak = 0.0f;
        for (int i = 0; i < useCount; ++i)
            peak = std::max(peak, std::fabs(use[i]));
        m_level = std::max(static_cast<double>(peak), m_level * 0.8);
        if (++m_levelTicks >= 3) {
            m_levelTicks = 0;
            emit levelChanged();
        }
        rememberSpeech(use, useCount);
        return;
    }
    queueVoice(use, useCount, rawPeak);
}

void HikvisionTalk::startReturnPlayer()
{
    if (m_returnOut || !m_echoReady)
        return;
    if (m_format == FormatAac) {
        m_aacDec = std::make_unique<TalkAacDecoder>();
        if (!m_aacDec->open(m_outRate)) {
            qWarning() << "[Talk] Could not decode the camera's AAC voice";
            m_aacDec.reset();
            return;
        }
    }

    QAudioFormat fmt;
    fmt.setChannelCount(1);
    fmt.setSampleSize(16);
    fmt.setCodec(QStringLiteral("audio/pcm"));
    fmt.setByteOrder(QAudioFormat::LittleEndian);
    fmt.setSampleType(QAudioFormat::SignedInt);
    const QAudioDeviceInfo info = QAudioDeviceInfo::defaultOutputDevice();
    int playRate = 48000;
    fmt.setSampleRate(playRate);
    if (info.isNull() || !info.isFormatSupported(fmt)) {
        playRate = m_outRate;
        fmt.setSampleRate(playRate);
    }
    if (info.isNull() || !info.isFormatSupported(fmt)) {
        qWarning() << "[Talk] The speakers cannot play the camera's voice";
        m_aacDec.reset();
        return;
    }
    m_playRate = playRate;
    auto *source = new ReturnSource(this);
    source->setPlayRate(playRate);
    source->open(QIODevice::ReadOnly);
    m_returnIo = source;
    m_returnOut = new QAudioOutput(info, fmt, this);
    // About 600 ms. The speaker keeps only this much, and a late packet of
    // about a third of a second was being written in as silence.
    const int bufBytes = std::max(3200, playRate * 2 * 6 / 10);
    m_returnOut->setBufferSize(bufBytes);
    m_returnOut->start(source);
    if (m_returnOut->error() != QAudio::NoError) {
        qWarning() << "[Talk] Could not open the speakers for the camera's voice";
        m_returnOut->stop();
        delete m_returnOut;
        m_returnOut = nullptr;
        delete m_returnIo;
        m_returnIo = nullptr;
        m_aacDec.reset();
        return;
    }
    m_returnPending.clear();
    m_upHold.clear();
    m_upIn0 = 0;
    m_upOut = 0;
    m_returnPeak = 0;
    m_returnTimer.start();
    qDebug() << "[Talk] Playing the camera's voice at" << playRate << "Hz"
             << "buffer" << m_returnOut->bufferSize()
             << "period" << m_returnOut->periodSize();
}

void HikvisionTalk::stopReturnPlayer()
{
    m_returnTimer.stop();
    const bool wasPlaying = m_returnOut != nullptr;
    if (m_returnOut) {
        m_returnOut->stop();
        delete m_returnOut;
        m_returnOut = nullptr;
    }
    delete m_returnIo;
    m_returnIo = nullptr;
    m_aacDec.reset();
    m_returnPending.clear();
    m_upHold.clear();
    m_upIn0 = 0;
    m_upOut = 0;
    if (wasPlaying)
        qWarning() << "[Talk] Loudest sample from the camera was" << m_returnPeak;
    {
        std::lock_guard<std::mutex> lock(g_return.m);
        g_return.open = false;
        g_return.encoded.clear();
    }
    if (m_hearing) {
        m_hearing = false;
        emit hearingChanged();
    }
}

void HikvisionTalk::markHearing()
{
    if (!m_active || m_hearing)
        return;
    m_hearing = true;
    emit hearingChanged();
}

void HikvisionTalk::drainReturn()
{
    auto *source = static_cast<ReturnSource *>(m_returnIo);
    if (!source || !m_returnOut)
        return;
    std::vector<uint8_t> take;
    {
        std::lock_guard<std::mutex> lock(g_return.m);
        if (!g_return.encoded.empty()) {
            take.assign(g_return.encoded.begin(), g_return.encoded.end());
            g_return.encoded.clear();
        }
    }
    if (!take.empty())
        m_returnPending.insert(m_returnPending.end(), take.begin(), take.end());

    std::vector<int16_t> decoded;
    if (m_format == FormatAac) {
        if (m_aacDec && !m_returnPending.empty()) {
            const int used = m_aacDec->decode(m_returnPending.data(), static_cast<int>(m_returnPending.size()), decoded);
            if (used > 0)
                m_returnPending.erase(m_returnPending.begin(), m_returnPending.begin() + used);
        }
    } else {
        const auto decode = m_format == FormatAlaw ? TalkAudio::alawToLinear : TalkAudio::ulawToLinear;
        size_t off = 0;
        while (m_returnPending.size() - off >= 160 && decoded.size() < static_cast<size_t>(std::max(1, m_outRate))) {
            for (int i = 0; i < 160; ++i)
                decoded.push_back(decode(m_returnPending[off + static_cast<size_t>(i)]));
            off += 160;
        }
        if (off > 0)
            m_returnPending.erase(m_returnPending.begin(), m_returnPending.begin() + static_cast<long>(off));
    }
    for (int16_t sample : decoded)
        m_returnPeak = std::max(m_returnPeak, std::abs(static_cast<int>(sample)));
    if (m_returnPending.size() > 65536) {
        m_returnPending.erase(m_returnPending.begin(),
                              m_returnPending.begin() + static_cast<long>(m_returnPending.size() - 65536));
    }
    if (decoded.empty())
        return;
    std::vector<int16_t> play;
    resampleToPlay(m_upHold, m_upIn0, m_upOut, m_outRate, m_playRate, decoded.data(),
                   static_cast<int>(decoded.size()), play);
    source->append(play.data(), static_cast<int>(play.size()));
}

void HikvisionTalk::onWorkerLive(const std::shared_ptr<Job> &job, int format, int outRate)
{
    if (!m_active || job != m_job || m_live)
        return;
    if (!configureAudioChain(format, outRate)) {
        endSession(tr("KVision could not start the audio encoder this camera needs."));
        return;
    }
    if (!m_prelive.empty()) {
        queueVoice(m_prelive.data(), static_cast<int>(m_prelive.size()), m_prelivePeak);
        m_prelive.clear();
        m_prelivePeak = 0.0f;
    }
    m_connectTimeout.stop();
    m_live = true;
    emit liveChanged();
    if (m_echoReady)
        startReturnPlayer();
}

void HikvisionTalk::onWorkerFailed(const std::shared_ptr<Job> &job, const QString &message)
{
    if (!m_active || job != m_job)
        return;
    endSession(message);
}

void HikvisionTalk::workerMain(std::shared_ptr<Job> job)
{
    QPointer<HikvisionTalk> self(this);
    auto post = [self](std::function<void(HikvisionTalk *)> fn) {
        QMetaObject::invokeMethod(QCoreApplication::instance(), [self, fn]() {
            if (self)
                fn(self.data());
        }, Qt::QueuedConnection);
    };
    auto fail = [&](const QString &msg) {
        job->done = true;
        post([job, msg](HikvisionTalk *t) { t->onWorkerFailed(job, msg); });
    };

    const LONG userId = m_provider(job->ip, job->port, job->user, job->pass);
    if (userId < 0) {
        fail(tr("Could not log in to the camera."));
        return;
    }
    if (job->stop) {
        job->done = true;
        return;
    }

    // Ask the camera which audio format it wants. Most cameras take G.711 u-law at 8 kHz, but
    // some (older doorbells, for instance) want AAC at 16 kHz.
    int format = FormatUlaw;
    int outRate = 8000;
    {
        NET_DVR_COMPRESSION_AUDIO ca;
        std::memset(&ca, 0, sizeof(ca));
        NET_DVR_AUDIO_CHANNEL ac;
        std::memset(&ac, 0, sizeof(ac));
        ac.dwChannelNum = 1;
        BOOL ok = NET_DVR_GetCurrentAudioCompress_V50(userId, &ac, &ca);
        if (!ok) {
            std::memset(&ca, 0, sizeof(ca));
            ok = NET_DVR_GetCurrentAudioCompress(userId, &ca);
        }
        if (ok) {
            static const int rates[] = {8000, 16000, 32000, 48000, 44100, 8000};
            const int rateCode = ca.byAudioSamplingRate;
            switch (ca.byAudioEncType) {
            case AUDIOTALKTYPE_G711_MU:
                format = FormatUlaw;
                outRate = 8000;
                break;
            case AUDIOTALKTYPE_G711_A:
                format = FormatAlaw;
                outRate = 8000;
                break;
            case AUDIOTALKTYPE_AAC:
                format = FormatAac;
                outRate = (rateCode >= 1 && rateCode <= 5) ? rates[rateCode] : 16000;
                break;
            default:
                qWarning() << "[Talk] Unsupported camera audio format" << ca.byAudioEncType;
                fail(tr("This camera wants an audio format KVision cannot send (code %1).").arg(ca.byAudioEncType));
                return;
            }
            qDebug() << "[Talk] Camera audio format" << ca.byAudioEncType << "rate" << outRate;
        } else {
            qWarning() << "[Talk] Could not read the camera audio format; assuming G.711 u-law 8 kHz";
        }
    }

    // Open the talk session from inside the SDK folder (see g_cwdMutex above).
    LONG handle = -1;
    DWORD err = 0;
    {
        std::lock_guard<std::mutex> lock(g_cwdMutex);
        char oldCwd[PATH_MAX] = {0};
        const bool haveOld = getcwd(oldCwd, sizeof(oldCwd)) != nullptr;
        const QByteArray dir = sdkLibDir().toLocal8Bit();
        if (!dir.isEmpty() && chdir(dir.constData()) != 0)
            qWarning() << "[Talk] Could not enter the SDK folder";
        handle = NET_DVR_StartVoiceCom_MR_V30(userId, 1, talkReceiveCallback, nullptr);
        if (handle < 0)
            err = NET_DVR_GetLastError();
        if (haveOld && chdir(oldCwd) != 0)
            qWarning() << "[Talk] Could not restore the working directory";
    }
    if (handle < 0) {
        qWarning() << "[Talk] StartVoiceCom failed, SDK error" << err;
        fail(err == NET_DVR_DVRVOICEOPENED || err == NET_ERR_VOICETALK_ONLY_SUPPORT_ONE_TALK
                 ? tr("The camera is already in a talk session.")
                 : tr("The camera did not accept the talk request (error %1).").arg(err));
        return;
    }
    g_talkReturnedPackets = 0;
    g_returnFlag1 = 0;
    g_returnLastUs = 0;
    g_returnMaxGapUs = 0;
    {
        std::lock_guard<std::mutex> lock(g_return.m);
        g_return.encoded.clear();
        g_return.logged = false;
        g_return.open = true;
    }

    if (job->stop) {
        NET_DVR_StopVoiceCom(handle);
        {
            std::lock_guard<std::mutex> lock(g_return.m);
            g_return.open = false;
            g_return.encoded.clear();
        }
        job->done = true;
        return;
    }
    post([job, format, outRate](HikvisionTalk *t) { t->onWorkerLive(job, format, outRate); });

    std::vector<uint8_t> frame;
    int failedSends = 0;
    long framesSent = 0, framesFailed = 0;
    // One real packet at a time, on the camera's own clock. The wait includes the time
    // already spent sending, so the stream does not run slow and start skipping. Nothing
    // is sent while the microphone is quiet: a filler packet keeps some cameras from
    // opening their own microphone. A late packet does not dump the queue in a burst.
    auto nextSend = std::chrono::steady_clock::now();
    while (!job->stop) {
        bool have = false;
        {
            std::lock_guard<std::mutex> lock(job->m);
            if (!job->frames.empty()) {
                frame = std::move(job->frames.front());
                job->frames.pop_front();
                have = true;
            }
        }
        if (!have) {
            std::unique_lock<std::mutex> lock(job->m);
            job->cv.wait(lock, [&] { return job->stop.load() || !job->frames.empty(); });
            continue;
        }
        if (!frame.empty()) {
            if (!NET_DVR_VoiceComSendData(handle, reinterpret_cast<char *>(frame.data()),
                                          static_cast<DWORD>(frame.size()))) {
                ++framesFailed;
                if (++failedSends > 25) {
                    qWarning() << "[Talk] Sending audio failed repeatedly, SDK error" << NET_DVR_GetLastError();
                    NET_DVR_StopVoiceCom(handle);
                    {
                        std::lock_guard<std::mutex> lock(g_return.m);
                        g_return.open = false;
                        g_return.encoded.clear();
                    }
                    fail(tr("Sending audio to the camera failed."));
                    return;
                }
            } else {
                failedSends = 0;
                ++framesSent;
            }
        }
        const int pace = std::max(10, job->paceMs.load());
        nextSend += std::chrono::milliseconds(pace);
        const auto now = std::chrono::steady_clock::now();
        if (nextSend < now)
            nextSend = now;
        std::unique_lock<std::mutex> lock(job->m);
        job->cv.wait_until(lock, nextSend, [&] { return job->stop.load(); });
    }
    qDebug() << "[Talk] Sent" << framesSent << "audio frames to" << job->ip << "(" << framesFailed
             << "failed); the camera returned" << g_talkReturnedPackets.load() << "audio packets,"
             << g_returnFlag1.load() << "of them from the camera. Longest gap"
             << (g_returnMaxGapUs.load() / 1000) << "ms";
    NET_DVR_StopVoiceCom(handle);
    {
        std::lock_guard<std::mutex> lock(g_return.m);
        g_return.open = false;
        g_return.encoded.clear();
    }
    job->done = true;
}


namespace {
const char *kTalkChannelPath = "/ISAPI/System/TwoWayAudio/channels/1";
}

QNetworkReply *HikvisionTalk::sendTalkRequest(const QByteArray &verb, const QString &ip, int httpPort,
                                              const QString &user, const QString &pass, const QByteArray &body)
{
    const QString host = ip.section(QLatin1Char(':'), 0, 0).trimmed();
    if (host.isEmpty() || user.trimmed().isEmpty() || pass.isEmpty())
        return nullptr;
    if (!talkShouldSendPassword(LoginGuard::instance().isRefused(host, user, pass), false))
        return nullptr;
    if (!m_net) {
        m_net = new QNetworkAccessManager(this);
        connect(m_net, &QNetworkAccessManager::authenticationRequired, this,
                [](QNetworkReply *reply, QAuthenticator *auth) {
            // One attempt only. A second challenge with the same password can lock the camera.
            if (!talkShouldSendPassword(false, reply->property("authTried").toBool())) {
                reply->setProperty("talkRefused", true);
                reply->abort();
                return;
            }
            reply->setProperty("authTried", true);
            // Credentials travel on the reply so concurrent requests to different cameras cannot mix.
            auth->setUser(reply->property("talkUser").toString());
            auth->setPassword(reply->property("talkPass").toString());
        });
    }
    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(host);
    url.setPort(httpPort > 0 ? httpPort : 80);
    url.setPath(QString::fromLatin1(kTalkChannelPath));

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/xml"));
    req.setTransferTimeout(6000);
    QNetworkReply *reply = body.isNull()
        ? m_net->sendCustomRequest(req, verb)
        : m_net->sendCustomRequest(req, verb, body);
    reply->setProperty("talkUser", user);
    reply->setProperty("talkPass", pass);
    return reply;
}

void HikvisionTalk::loadSpeakerVolume(const QString &ip, int httpPort, const QString &user, const QString &pass)
{
    QNetworkReply *reply = sendTalkRequest("GET", ip, httpPort, user, pass);
    if (!reply) {
        emit speakerVolumeLoaded(ip, -1);
        return;
    }
    connect(reply, &QNetworkReply::finished, this, [this, reply, ip, user, pass]() {
        const bool refused = noteTalkRefusal(reply, ip, user, pass);
        int volume = -1;
        if (reply->error() == QNetworkReply::NoError) {
            const QString xml = QString::fromUtf8(reply->readAll());
            const QRegularExpressionMatch m =
                QRegularExpression(QStringLiteral("<speakerVolume>(\\d+)</speakerVolume>")).match(xml);
            if (m.hasMatch())
                volume = m.captured(1).toInt();
        } else if (!refused) {
            qWarning() << "[Talk] Reading the speaker volume failed:" << reply->errorString();
        }
        reply->deleteLater();
        emit speakerVolumeLoaded(ip, volume);
    });
}

void HikvisionTalk::saveSpeakerVolume(const QString &ip, int httpPort, const QString &user, const QString &pass, int volume)
{
    volume = std::max(0, std::min(100, volume));
    // Read the camera's current two-way audio settings first and change only speakerVolume.
    QNetworkReply *get = sendTalkRequest("GET", ip, httpPort, user, pass);
    if (!get) {
        emit speakerVolumeSaved(ip, false, volume);
        return;
    }
    connect(get, &QNetworkReply::finished, this, [this, get, ip, httpPort, user, pass, volume]() {
        const bool refused = noteTalkRefusal(get, ip, user, pass);
        const QByteArray xml = get->readAll();
        const bool readOk = get->error() == QNetworkReply::NoError;
        get->deleteLater();
        if (refused) {
            emit speakerVolumeSaved(ip, false, volume);
            return;
        }
        static const QRegularExpression volRx(QStringLiteral("<speakerVolume>\\d+</speakerVolume>"));
        const QString text = QString::fromUtf8(xml);
        if (!readOk || !volRx.match(text).hasMatch()) {
            qWarning() << "[Talk] Could not read the camera's talk settings before saving";
            emit speakerVolumeSaved(ip, false, volume);
            return;
        }
        QString updated = text;
        updated.replace(volRx, QStringLiteral("<speakerVolume>%1</speakerVolume>").arg(volume));
        QNetworkReply *put = sendTalkRequest("PUT", ip, httpPort, user, pass, updated.toUtf8());
        if (!put) {
            emit speakerVolumeSaved(ip, false, volume);
            return;
        }
        connect(put, &QNetworkReply::finished, this, [this, put, ip, user, pass, volume]() {
            const bool refused = noteTalkRefusal(put, ip, user, pass);
            const bool ok = !refused && put->error() == QNetworkReply::NoError
                            && QString::fromUtf8(put->readAll()).contains(QStringLiteral("<statusString>OK</statusString>"));
            if (!ok && !refused)
                qWarning() << "[Talk] Saving the speaker volume failed:" << put->errorString();
            put->deleteLater();
            emit speakerVolumeSaved(ip, ok, volume);
        });
    });
}
