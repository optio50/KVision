#ifndef OTHERSCOREWORKER_H
#define OTHERSCOREWORKER_H

#include <QMutex>
#include <QObject>
#include <QRectF>
#include <QString>
#include <QVector>
#include <QWaitCondition>

#include <atomic>

class QProcess;
class QThread;

// One persistent scorer. Pictures are handed in one at a time.
// The result is the stored tag: human, vehicle, animal, or other.
class OtherPictureScore : public QObject
{
    Q_OBJECT
public:
    explicit OtherPictureScore(QObject *parent = nullptr);
    ~OtherPictureScore() override;

    bool installed() const;
    // False when the queue is full or the scorer is stopping. The caller then logs Other.
    bool submit(int id, const QString &path, bool hasRect, const QRectF &rect, const QString &lockPath);

signals:
    void scoreReady(int id, const QString &target, double score, bool failed);

private:
    struct Job {
        int id = 0;
        QString path;
        bool hasRect = false;
        QRectF rect;
        QString lockPath;
    };

    struct ScoredWord {
        QString word;
        double score = -1;
    };

    void run();
    void deliver(int id, const QString &target, double score, bool failed);
    ScoredWord scoreJob(const Job &job, class QProcess *&proc);

    QThread *m_thread = nullptr;
    QMutex m_mu;
    QWaitCondition m_wait;
    QVector<Job> m_queue;
    std::atomic<bool> m_stop{false};
    std::atomic<qint64> m_pid{0};
    qint64 m_failUntil = 0;
};

#endif
