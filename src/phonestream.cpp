#include "phonestream.h"

#include <QCoreApplication>
#include <QDebug>
#include <QHostAddress>
#include <QMetaObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QVariantMap>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/hwcontext.h>
#include <libavutil/opt.h>
#include <libswscale/swscale.h>
}

namespace {

QString ffmpegError(int err)
{
    char text[128];
    av_strerror(err, text, sizeof text);
    return QString::fromUtf8(text);
}

int writePacket(void *opaque, uint8_t *buf, int bufSize)
{
    auto *out = static_cast<QByteArray *>(opaque);
    if (!out || bufSize < 0)
        return AVERROR(EINVAL);
    out->append(reinterpret_cast<const char *>(buf), bufSize);
    return bufSize;
}

int64_t rejectSeek(void *, int64_t, int)
{
    return -1;
}

// One Intel H.264 encode of a 1280x720 picture, fragmented so a phone can append it.
class PhoneEncoder
{
public:
    ~PhoneEncoder() { close(); }

    bool open(const QString &node)
    {
        close();
        if (node.isEmpty())
            return false;
        if (openAttempt(node, false))
            return true;
        close();
        if (openAttempt(node, true))
            return true;
        close();
        return false;
    }

    QByteArray take()
    {
        QByteArray out;
        out.swap(m_bytes);
        return out;
    }

    QByteArray encode(const QImage &source)
    {
        if (!m_enc || !m_sws)
            return QByteArray();
        QImage pic = source;
        if (pic.format() != QImage::Format_RGB32)
            pic = pic.convertToFormat(QImage::Format_RGB32);
        if (pic.size() != phonePictureSize())
            pic = pic.scaled(phonePictureSize(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (pic.isNull())
            return QByteArray();

        AVFrame *sw = av_frame_alloc();
        AVFrame *hw = av_frame_alloc();
        if (!sw || !hw) {
            av_frame_free(&sw);
            av_frame_free(&hw);
            return QByteArray();
        }
        sw->format = AV_PIX_FMT_NV12;
        sw->width = phonePictureSize().width();
        sw->height = phonePictureSize().height();
        if (av_frame_get_buffer(sw, 32) < 0) {
            av_frame_free(&sw);
            av_frame_free(&hw);
            return QByteArray();
        }
        const uint8_t *srcData[4] = {pic.constBits(), nullptr, nullptr, nullptr};
        const int srcStride[4] = {static_cast<int>(pic.bytesPerLine()), 0, 0, 0};
        sws_scale(m_sws, srcData, srcStride, 0, pic.height(), sw->data, sw->linesize);

        if (av_hwframe_get_buffer(m_frames, hw, 0) < 0
            || av_hwframe_transfer_data(hw, sw, 0) < 0) {
            av_frame_free(&sw);
            av_frame_free(&hw);
            return QByteArray();
        }
        hw->pts = m_pts++;
        const int sent = avcodec_send_frame(m_enc, hw);
        av_frame_free(&sw);
        av_frame_free(&hw);
        if (sent < 0)
            return QByteArray();

        AVPacket *packet = av_packet_alloc();
        while (packet) {
            const int got = avcodec_receive_packet(m_enc, packet);
            if (got == AVERROR(EAGAIN) || got == AVERROR_EOF)
                break;
            if (got < 0)
                break;
            av_packet_rescale_ts(packet, m_enc->time_base, m_stream->time_base);
            packet->stream_index = m_stream->index;
            av_interleaved_write_frame(m_fmt, packet);
            av_packet_unref(packet);
        }
        av_packet_free(&packet);
        if (m_fmt && m_fmt->pb)
            avio_flush(m_fmt->pb);
        return take();
    }

    void close()
    {
        if (m_enc) {
            avcodec_free_context(&m_enc);
            m_enc = nullptr;
        }
        if (m_frames)
            av_buffer_unref(&m_frames);
        if (m_device)
            av_buffer_unref(&m_device);
        if (m_sws) {
            sws_freeContext(m_sws);
            m_sws = nullptr;
        }
        m_stream = nullptr;
        if (m_fmt) {
            if (m_fmt->pb)
                avio_context_free(&m_fmt->pb);
            avformat_free_context(m_fmt);
            m_fmt = nullptr;
        }
        m_bytes.clear();
        m_pts = 0;
    }

private:
    bool openAttempt(const QString &node, bool lowPower)
    {
        const int deviceErr = av_hwdevice_ctx_create(&m_device, AV_HWDEVICE_TYPE_VAAPI,
                                                      node.toUtf8().constData(), nullptr, 0);
        if (deviceErr < 0) {
            qWarning("Phone picture encoder could not open the Intel graphics: %s",
                     qUtf8Printable(ffmpegError(deviceErr)));
            return false;
        }

        const AVCodec *codec = avcodec_find_encoder_by_name("h264_vaapi");
        if (!codec)
            return false;
        m_enc = avcodec_alloc_context3(codec);
        if (!m_enc)
            return false;
        m_enc->width = phonePictureSize().width();
        m_enc->height = phonePictureSize().height();
        m_enc->time_base = AVRational{1, phonePictureFps()};
        m_enc->framerate = AVRational{phonePictureFps(), 1};
        m_enc->pix_fmt = AV_PIX_FMT_VAAPI;
        m_enc->bit_rate = 2500000;
        m_enc->rc_max_rate = 2500000;
        m_enc->rc_buffer_size = 2500000;
        m_enc->gop_size = phonePictureFps();
        m_enc->max_b_frames = 0;
        m_enc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        av_opt_set_int(m_enc->priv_data, "profile", FF_PROFILE_H264_HIGH, 0);
        av_opt_set_int(m_enc->priv_data, "level", 40, 0);
        av_opt_set_int(m_enc->priv_data, "rc_mode", 2, 0);
        av_opt_set_int(m_enc->priv_data, "low_power", lowPower ? 1 : 0, 0);

        m_frames = av_hwframe_ctx_alloc(m_device);
        if (!m_frames)
            return false;
        auto *frames = reinterpret_cast<AVHWFramesContext *>(m_frames->data);
        frames->format = AV_PIX_FMT_VAAPI;
        frames->sw_format = AV_PIX_FMT_NV12;
        frames->width = m_enc->width;
        frames->height = m_enc->height;
        frames->initial_pool_size = 16;
        const int framesErr = av_hwframe_ctx_init(m_frames);
        if (framesErr < 0) {
            qWarning("Phone picture encoder could not prepare a frame: %s",
                     qUtf8Printable(ffmpegError(framesErr)));
            return false;
        }
        m_enc->hw_frames_ctx = av_buffer_ref(m_frames);
        const int openErr = avcodec_open2(m_enc, codec, nullptr);
        if (openErr < 0) {
            qWarning("Phone picture encoder could not start: %s",
                     qUtf8Printable(ffmpegError(openErr)));
            return false;
        }

        const int fmtErr = avformat_alloc_output_context2(&m_fmt, nullptr, "mp4", nullptr);
        if (fmtErr < 0 || !m_fmt)
            return false;
        const int ioSize = 32 * 1024;
        unsigned char *ioBuffer = static_cast<unsigned char *>(av_malloc(ioSize));
        if (!ioBuffer)
            return false;
        m_fmt->pb = avio_alloc_context(ioBuffer, ioSize, 1, &m_bytes, nullptr, writePacket, rejectSeek);
        if (!m_fmt->pb) {
            av_free(ioBuffer);
            return false;
        }
        m_fmt->pb->seekable = 0;
        m_fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
        m_stream = avformat_new_stream(m_fmt, nullptr);
        if (!m_stream)
            return false;
        m_stream->time_base = m_enc->time_base;
        if (avcodec_parameters_from_context(m_stream->codecpar, m_enc) < 0)
            return false;

        AVDictionary *opt = nullptr;
        av_dict_set(&opt, "movflags", "frag_every_frame+empty_moov+default_base_moof+separate_moof", 0);
        av_dict_set(&opt, "flush_packets", "1", 0);
        const int headerErr = avformat_write_header(m_fmt, &opt);
        av_dict_free(&opt);
        if (headerErr < 0) {
            qWarning("Phone picture encoder could not write the movie header: %s",
                     qUtf8Printable(ffmpegError(headerErr)));
            return false;
        }
        if (m_fmt->pb)
            avio_flush(m_fmt->pb);

        // Qt Format_RGB32 is B, G, R, A in memory.
        m_sws = sws_getContext(m_enc->width, m_enc->height, AV_PIX_FMT_BGRA,
                               m_enc->width, m_enc->height, AV_PIX_FMT_NV12,
                               SWS_BILINEAR, nullptr, nullptr, nullptr);
        return m_sws != nullptr;
    }

    AVBufferRef *m_device = nullptr;
    AVBufferRef *m_frames = nullptr;
    AVCodecContext *m_enc = nullptr;
    AVFormatContext *m_fmt = nullptr;
    AVStream *m_stream = nullptr;
    SwsContext *m_sws = nullptr;
    QByteArray m_bytes;
    int64_t m_pts = 0;
};

} // namespace

int phoneEncodeProbe()
{
    const QString node = phoneIntelRenderNodeOnThisMachine();
    if (node.isEmpty())
        return 0;
    PhoneEncoder encoder;
    if (!encoder.open(node))
        return -1;
    QByteArray movie = encoder.take();
    QImage black(phonePictureSize(), QImage::Format_RGB32);
    black.fill(Qt::black);
    movie += encoder.encode(black);
    encoder.close();
    if (!movie.contains("ftyp") || !movie.contains("avcC"))
        return -1;
    return 1;
}

PhoneLayouts::PhoneLayouts(QObject *parent)
    : QObject(parent)
{
}

PhoneLayouts::~PhoneLayouts()
{
    stopWatch();
    if (m_server)
        m_server->close();
}

void PhoneLayouts::start()
{
    if (m_started)
        return;
    const QStringList args = QCoreApplication::arguments();
    if (args.contains(QStringLiteral("--auxiliary")) || args.contains(QStringLiteral("--headless-events")))
        return;
    m_started = true;
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection, this, &PhoneLayouts::onNewConnection);
    if (!m_server->listen(QHostAddress::AnyIPv4, static_cast<quint16>(phoneLayoutPort()))) {
        qWarning("Phone layouts could not listen on port %d", phoneLayoutPort());
    }
}

void PhoneLayouts::setLayouts(const QVariantList &rows, const QString &currentUid)
{
    m_rows.clear();
    m_currentUid = currentUid.trimmed();
    for (const QVariant &item : rows)
        m_rows.append(phoneLayoutRowFromMap(item.toMap(), m_currentUid));
    // The wall can show a different layout. Stop only when the one being watched leaves the group.
    if (m_client && !phoneFindOffered(m_rows, m_watchUid))
        stopWatch();
}

void PhoneLayouts::submitFrame(const QImage &frame)
{
    if (!m_watching)
        return;
    if (frame.isNull())
        return;
    QImage image = frame;
    {
        std::lock_guard<std::mutex> lock(m_mu);
        if (m_stop)
            return;
        m_pendingFrame = image;
        m_hasFrame = true;
    }
    m_cv.notify_one();
}

void PhoneLayouts::setWatching(bool on)
{
    if (m_watching == on)
        return;
    m_watching = on;
    emit watchingChanged();
}

void PhoneLayouts::onNewConnection()
{
    while (m_server && m_server->hasPendingConnections()) {
        QTcpSocket *sock = m_server->nextPendingConnection();
        if (!sock)
            continue;
        connect(sock, &QTcpSocket::readyRead, this, &PhoneLayouts::onReadyRead);
        connect(sock, &QTcpSocket::disconnected, this, &PhoneLayouts::onDisconnected);
    }
}

void PhoneLayouts::onReadyRead()
{
    auto *sock = qobject_cast<QTcpSocket *>(sender());
    if (!sock || sock == m_client)
        return;
    QByteArray header = sock->property("phoneHdr").toByteArray();
    header += sock->readAll();
    if (header.size() > 8192 || !header.contains("\r\n\r\n")) {
        if (header.size() > 8192) {
            sock->disconnectFromHost();
            return;
        }
        sock->setProperty("phoneHdr", header);
        return;
    }
    sock->setProperty("phoneHdr", QVariant());
    const PhoneHttpRequest req = phoneParseRequest(header);
    const bool lan = phonePeerIsLan(sock->peerAddress());
    const PhoneHttpReply reply = phoneHttpReply(req.method, req.path, lan, m_rows);
    if (reply.stream) {
        beginWatch(sock, reply.streamUid);
        return;
    }
    sock->write(phoneHttpMessage(reply));
    sock->disconnectFromHost();
}

void PhoneLayouts::onDisconnected()
{
    auto *sock = qobject_cast<QTcpSocket *>(sender());
    if (sock && sock == m_client)
        stopWatch();
    if (sock)
        sock->deleteLater();
}

void PhoneLayouts::beginWatch(QTcpSocket *sock, const QString &uid)
{
    if (!sock || sock == m_client)
        return;
    // The newest Play replaces the phone that was already watching.
    if (m_client)
        stopWatch();
    ++m_watchGen;
    const int generation = m_watchGen;
    m_client = sock;
    m_headerSent = false;
    {
        std::lock_guard<std::mutex> lock(m_mu);
        m_stop = false;
        m_hasFrame = false;
        m_pendingFrame = QImage();
    }
    assignWatchUid(uid);
    setWatching(true);
    if (m_thread.joinable())
        m_thread.join();
    m_thread = std::thread([this, generation] { encodeLoop(generation); });
}

void PhoneLayouts::stopWatch()
{
    if (m_inStop)
        return;
    m_inStop = true;
    ++m_watchGen;
    setWatching(false);
    {
        std::lock_guard<std::mutex> lock(m_mu);
        m_stop = true;
        m_hasFrame = false;
        m_pendingFrame = QImage();
    }
    m_cv.notify_all();
    if (m_thread.joinable())
        m_thread.join();
    assignWatchUid(QString());
    m_headerSent = false;
    QTcpSocket *sock = m_client;
    m_client = nullptr;
    if (sock)
        sock->disconnectFromHost();
    m_inStop = false;
}

void PhoneLayouts::assignWatchUid(const QString &uid)
{
    if (m_watchUid == uid)
        return;
    m_watchUid = uid;
    emit watchUidChanged();
}

void PhoneLayouts::encodeLoop(int generation)
{
    const QPointer<PhoneLayouts> self(this);
    PhoneEncoder encoder;
    if (!encoder.open(phoneIntelRenderNodeOnThisMachine())) {
        QMetaObject::invokeMethod(this, [self, generation] {
            if (self)
                self->onEncodeFailed(generation);
        }, Qt::QueuedConnection);
        return;
    }
    const QByteArray header = encoder.take();
    if (!header.isEmpty()) {
        QMetaObject::invokeMethod(this, [self, header, generation] {
            if (self)
                self->onChunk(header, generation);
        }, Qt::QueuedConnection);
    }
    // A phone will not start until a picture arrives. Send one at once, then the live pictures.
    QImage black(phonePictureSize(), QImage::Format_RGB32);
    black.fill(Qt::black);
    const QByteArray first = encoder.encode(black);
    if (!first.isEmpty()) {
        QMetaObject::invokeMethod(this, [self, first, generation] {
            if (self)
                self->onChunk(first, generation);
        }, Qt::QueuedConnection);
    }
    while (true) {
        QImage image;
        {
            std::unique_lock<std::mutex> lock(m_mu);
            m_cv.wait(lock, [this] { return m_stop || m_hasFrame; });
            if (m_stop)
                break;
            image = m_pendingFrame;
            m_hasFrame = false;
            m_pendingFrame = QImage();
        }
        const QByteArray chunk = encoder.encode(image);
        if (chunk.isEmpty())
            continue;
        QMetaObject::invokeMethod(this, [self, chunk, generation] {
            if (self)
                self->onChunk(chunk, generation);
        }, Qt::QueuedConnection);
    }
    encoder.close();
}

void PhoneLayouts::onChunk(const QByteArray &bytes, int generation)
{
    if (generation != m_watchGen || !m_client || bytes.isEmpty())
        return;
    if (!m_headerSent) {
        m_client->write("HTTP/1.1 200 OK\r\n"
                        "Content-Type: video/mp4\r\n"
                        "Cache-Control: no-store\r\n"
                        "Connection: close\r\n\r\n");
        m_headerSent = true;
    }
    if (m_client->bytesToWrite() > 1024 * 1024) {
        stopWatch();
        return;
    }
    m_client->write(bytes);
    m_client->flush();
}

void PhoneLayouts::onEncodeFailed(int generation)
{
    if (generation != m_watchGen)
        return;
    if (m_client && !m_headerSent) {
        const PhoneHttpReply reply = phonePlain(503, "Service Unavailable",
                                                 QStringLiteral("The picture could not be started."));
        m_client->write(phoneHttpMessage(reply));
        m_headerSent = true;
    }
    stopWatch();
}
