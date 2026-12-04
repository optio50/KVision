#ifndef ARCHIVEVIDEO_H
#define ARCHIVEVIDEO_H

#include <QByteArray>
#include <QImage>
#include <QRectF>
#include <cstdint>
#include <memory>

class QSGNode;
class QQuickItem;
class QQuickWindow;

// One decoded recording frame, packed YV12 (Y, then V, then U). The graphics chip
// samples it directly. A machine without that path turns it into a picture first.
struct ArchivePicture {
    QByteArray yv12;
    int width = 0;
    int height = 0;
    qint64 stampMs = -1;
    uint64_t session = 0;
    uint64_t clockEpoch = 0; // the seek this frame was decoded under
};

QImage archiveYuvToRgb(const QByteArray &yv12, int width, int height);

// The node is the picture itself. Pass the node returned last time so its textures
// are reused. A null picture removes it. The returned node has no parent.
QSGNode *updateArchivePictureNode(QSGNode *previous, QQuickWindow *window, QQuickItem *owner,
                                  const QRectF &videoRect, const std::shared_ptr<ArchivePicture> &picture);

#endif
