#include "youtubempv.h"

// Built only when the mpv library is missing. The tile still exists, so a camera
// page keeps loading. YouTube does not play.

class YoutubeMpvStubRenderer : public QQuickFramebufferObject::Renderer
{
public:
    void render() override {}
};

YoutubeMpvItem::YoutubeMpvItem(QQuickItem *parent)
    : QQuickFramebufferObject(parent)
{
    setFlag(ItemHasContents, false);
}

YoutubeMpvItem::~YoutubeMpvItem() = default;

QQuickFramebufferObject::Renderer *YoutubeMpvItem::createRenderer() const
{
    return new YoutubeMpvStubRenderer;
}

void YoutubeMpvItem::loadPage(const QString &, int, double, const QString &)
{
    m_status = QMediaPlayer::InvalidMedia;
    emit statusChanged();
}

void YoutubeMpvItem::stop() {}

void YoutubeMpvItem::seekMs(double) {}

void YoutubeMpvItem::setVolume(qreal volume)
{
    if (m_volume == volume)
        return;
    m_volume = volume;
    emit volumeChanged();
}

void YoutubeMpvItem::setMuted(bool muted)
{
    if (m_muted == muted)
        return;
    m_muted = muted;
    emit mutedChanged();
}

void YoutubeMpvItem::setPaused(bool paused)
{
    if (m_paused == paused)
        return;
    m_paused = paused;
    emit pausedChanged();
}

void YoutubeMpvItem::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickFramebufferObject::itemChange(change, value);
}

void YoutubeMpvItem::dispatch() {}

void YoutubeMpvItem::onRenderUpdate() {}

void YoutubeMpvItem::onDisplayRefresh() {}

void YoutubeMpvItem::flushPending() {}
