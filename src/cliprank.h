#ifndef CLIPRANK_H
#define CLIPRANK_H

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVector>

// One picture compared with the sentence. A picture the service did not
// describe stays after every picture that has a score, in its original order.
struct ClipScore {
    bool ok = false;
    double score = 0;
};

QVector<int> orderByScore(const QVector<ClipScore> &scores);

// What Saved pictures Find says while it describes pictures the night index
// has not reached. More than 300 names the count.
QString savedFindCatchUpNote(int done, int total);

// The service answers with the vector under "clip". That value is a JSON
// array, or a string that holds a JSON array.
QVector<float> clipVectorFromPredict(const QByteArray &body, bool *ok);

double clipCosine(const QVector<float> &left, const QVector<float> &right);

// Asks the local Immich machine-learning service to describe the pictures
// already returned by Smart search, then orders them by the sentence.
// A picture description is only the picture. The words are encoded again
// each time and are not stored with it.
class ClipRank : public QObject
{
    Q_OBJECT
public:
    explicit ClipRank(QObject *parent = nullptr);

    Q_INVOKABLE void rank(const QString &query, const QStringList &paths, const QStringList &keys, int token);
    // Describes saved pictures the night index has not reached, then scores every
    // saved picture that has a description. Does not ask a recorder.
    Q_INVOKABLE void rankSaved(const QString &query, int token);
    Q_INVOKABLE QString catchUpNote(int done, int total) const;
    // Descriptions kept on disk stay. This only points Find at that store.
    void setPictureIndex(class PictureIndex *index);
    // Stops the request that is in flight. Saved picture descriptions stay.
    Q_INVOKABLE void cancel();
    // Stops the request and drops the descriptions kept for this window.
    // Descriptions saved on disk stay.
    Q_INVOKABLE void discard();
    // Empty path or an empty vector is not saved.
    bool rememberPicture(const QString &path, const QVector<float> &vector);
    bool pictureVector(const QString &path, QVector<float> *vector) const;

signals:
    void progress(int token, int done, int total);
    void finished(int token, const QVariantList &order);
    void savedFinished(int token, const QVariantList &hits);
    void failed(int token, const QString &reason);

private:
    class QNetworkAccessManager *m_net = nullptr;
    class QNetworkReply *m_reply = nullptr;
    int m_generation = 0;
    int m_token = 0;
    QString m_query;
    QStringList m_paths;
    QVector<float> m_text;
    QVector<ClipScore> m_scores;
    QHash<QString, QVector<float>> m_saved;
    QStringList m_keys;
    class PictureIndex *m_pictures = nullptr;
    bool m_savedSearch = false;
    bool m_catchUp = false;
    int m_index = 0;
    int m_savedSinceFlush = 0;

    QString searchModel() const;
    void startPing();
    void startText();
    void startSavedCatchUp();
    void startNextImage();
    void finishJob();
    void finishSaved();
    void failJob(const QString &reason);
    bool current(int generation) const;
    void postPredict(const QByteArray &entries, const QByteArray &text, const QByteArray &image);
};

#endif
