#ifndef PHONESTREAM_H
#define PHONESTREAM_H

#include <condition_variable>
#include <mutex>
#include <thread>

#include <QImage>
#include <QObject>
#include <QPointer>
#include <QVariant>

#include "phonelayout.h"

class QTcpServer;
class QTcpSocket;

// Lists the Phone / Tablet layouts of this running session and, while a phone is connected,
// encodes the layout that phone picked as one H.264 picture. The wall is not switched.
class PhoneLayouts : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool watching READ watching NOTIFY watchingChanged)
    Q_PROPERTY(QString watchUid READ watchUid NOTIFY watchUidChanged)

public:
    explicit PhoneLayouts(QObject *parent = nullptr);
    ~PhoneLayouts() override;

    bool watching() const { return m_watching; }
    QString watchUid() const { return m_watchUid; }

    Q_INVOKABLE void start();
    Q_INVOKABLE void setLayouts(const QVariantList &rows, const QString &currentUid);
    Q_INVOKABLE void submitFrame(const QImage &frame);

signals:
    void watchingChanged();
    void watchUidChanged();

private:
    void onNewConnection();
    void onReadyRead();
    void onDisconnected();
    void beginWatch(QTcpSocket *sock, const QString &uid);
    void stopWatch();
    void setWatching(bool on);
    void assignWatchUid(const QString &uid);
    void encodeLoop(int generation);
    void onChunk(const QByteArray &bytes, int generation);
    void onEncodeFailed(int generation);

    QTcpServer *m_server = nullptr;
    QTcpSocket *m_client = nullptr;
    bool m_started = false;
    bool m_watching = false;
    bool m_headerSent = false;
    bool m_inStop = false;
    int m_watchGen = 0;
    QString m_watchUid;
    QString m_currentUid;
    QVector<PhoneLayoutRow> m_rows;

    std::mutex m_mu;
    std::condition_variable m_cv;
    QImage m_pendingFrame;
    bool m_hasFrame = false;
    bool m_stop = false;
    std::thread m_thread;
};

#endif
