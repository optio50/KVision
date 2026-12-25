#include "qmlavaudioiodevice.h"
#include "qmlavframe.h"

// The qmlav unit-test binary compiles this file and does not link talk.
// Talk defines this. When it is absent the pointer is null and playback is unchanged.
extern "C" void kvisionTalkPushRender(const char *data, int bytes, int rate, int channels, int sampleSize, int sampleType) __attribute__((weak));

QmlAVAudioIODevice::QmlAVAudioIODevice(QObject *parent)
    : QIODevice(parent)
{
    open(QIODevice::ReadOnly);
}

QmlAVAudioIODevice::~QmlAVAudioIODevice()
{
    close();
}

void QmlAVAudioIODevice::enqueue(const std::shared_ptr<QmlAVAudioFrame> frame)
{
    m_frames.push_back(frame);
}

void QmlAVAudioIODevice::clear()
{
    m_frames.clear();
}

qint64 QmlAVAudioIODevice::readData(char *data, qint64 maxSize)
{
    size_t size = 0;

    if (!m_frames.empty()) {
        auto &f = m_frames.front();
        size = f->readData(reinterpret_cast<uint8_t *>(data), maxSize);
        if (size > 0 && data && kvisionTalkPushRender) {
            const QAudioFormat format = f->audioFormat();
            kvisionTalkPushRender(data, static_cast<int>(size), format.sampleRate(),
                                  format.channelCount(), format.sampleSize(),
                                  static_cast<int>(format.sampleType()));
        }
        if (size == 0) {
            m_frames.pop_front();
        }
    }

    return size;
}
