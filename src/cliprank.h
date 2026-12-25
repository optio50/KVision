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
// has not reached. More than 300 names the count. Empty once that work is
// finished, and empty when there are no new pictures.
QString savedFindCatchUpNote(int done, int total);

// New pictures are today's. A search that stops before today uses the
// descriptions the 3:00 index already saved. 0 on a side leaves that side
// open, so All still includes today. endMs is the first instant after the
// end day. A broken today range still indexes.
inline bool savedSearchIndexesNewPictures(qint64 startMs, qint64 endMs,
                                           qint64 todayStartMs, qint64 tomorrowStartMs)
{
    if (todayStartMs <= 0 || tomorrowStartMs <= todayStartMs)
        return true;
    const bool startsByToday = startMs <= 0 || startMs < tomorrowStartMs;
    const bool endsAfterTodayStarts = endMs <= 0 || endMs > todayStartMs;
    return startsByToday && endsAfterTodayStarts;
}

// startMs and endMs are local instants. 0 leaves that side open. endMs is the
// first instant after the end day. A picture with no time stays only when
// both sides are open.
inline bool savedHitInRange(qint64 timeMs, qint64 startMs, qint64 endMs)
{
    if (startMs <= 0 && endMs <= 0)
        return true;
    if (timeMs <= 0)
        return false;
    if (startMs > 0 && timeMs < startMs)
        return false;
    if (endMs > 0 && timeMs >= endMs)
        return false;
    return true;
}

class PictureIndex;

// Ready carries the cards, highest score first. The other statuses are why
// there is nothing to show.
enum class SavedRankStatus {
    Ready,
    NoneDescribed,
    NoneInDays,
    NoneScored
};

struct SavedRankResult {
    SavedRankStatus status = SavedRankStatus::NoneDescribed;
    QVariantList hits;
};

// Scores described pictures in the day range. startMs and endMs of 0 leave
// that side open. A picture and its rectangle share a time, so both stay or
// both go. Does not ask a recorder.
SavedRankResult rankSavedPictures(PictureIndex *pictures, const QVector<float> &text,
                                  qint64 startMs, qint64 endMs);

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
    // Describes saved pictures the night index has not reached when the chosen
    // days include today, then scores every saved picture that has a description
    // and falls in the day range. Earlier days use the descriptions already saved.
    // startMs and endMs of 0 leave that side open. Does not ask a recorder.
    Q_INVOKABLE void rankSaved(const QString &query, int token, qint64 startMs, qint64 endMs);
    // True when this search should describe pictures saved since the last index.
    Q_INVOKABLE bool indexesNewPictures(qint64 startMs, qint64 endMs) const;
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
    qint64 m_rangeStartMs = 0;
    qint64 m_rangeEndMs = 0;
    int m_index = 0;
    int m_savedSinceFlush = 0;

    QString searchModel() const;
    void startPing();
    void startText();
    void startSavedCatchUp();
    void startNextImage();
    void finishJob();
    // Clears the new-picture line, then orders described pictures away from the UI thread.
    void finishSavedLater();
    void applySavedRank(int token, const SavedRankResult &result);
    QString savedRankReason(SavedRankStatus status) const;
    void failJob(const QString &reason);
    bool current(int generation) const;
    void postPredict(const QByteArray &entries, const QByteArray &text, const QByteArray &image);
};

#endif
