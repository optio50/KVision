#ifndef YOLOLIVE_H
#define YOLOLIVE_H

#include "yololivelist.h"

#include <QHash>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QWaitCondition>

#include <atomic>

class QThread;

// Live YOLO26n boxes for at most four cameras. One look at a time, on an AMD or NVIDIA card.
// The camera is not changed. A still is read from the host the tile already uses: the camera
// itself, or the recorder when the camera is connected through one.
class YoloLive : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)
    Q_PROPERTY(bool installed READ installed NOTIFY installedChanged)
public:
    explicit YoloLive(QObject *parent = nullptr);
    ~YoloLive() override;

    QString problem() const;
    bool installed() const;
    Q_INVOKABLE void refreshInstalled();

    Q_INVOKABLE QVariantMap toggle(const QString &camerasJson, const QString &key) const;
    Q_INVOKABLE void setCameras(const QString &camerasJson);
    Q_INVOKABLE void setFloors(const QString &floorsJson);
    Q_INVOKABLE void attach(const QString &key, const QString &owner, const QString &host, int httpPort,
                            const QString &user, const QString &password, int channel);
    Q_INVOKABLE void detach(const QString &key, const QString &owner);
    Q_INVOKABLE QVariantList boxesFor(const QString &key) const;

signals:
    void problemChanged();
    void installedChanged();
    void boxesChanged(const QString &key);

private:
    struct Source {
        QString host;
        int httpPort = 80;
        QString user;
        QString password;
        int channel = 1;
        QStringList owners;
        bool refused = false;
        bool useMain = false;
        qint64 notBefore = 0;
    };

    void ensureThread();
    void run();
    void setProblem(const QString &text);
    void publish(const QString &key, const QVariantList &boxes);

    mutable QMutex m_mu;
    QWaitCondition m_wait;
    QThread *m_thread = nullptr;
    std::atomic<bool> m_stop{false};
    std::atomic<qint64> m_pid{0};
    QStringList m_cameras;
    QHash<QString, Source> m_sources;
    QHash<QString, QVariantList> m_boxes;
    QString m_problem;
    QString m_floorsJson;
    bool m_installed = false;
};

#endif
