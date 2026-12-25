#include "cliprank.h"

#include "pictureindex.h"

#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QMetaObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QTime>
#include <QTimer>
#include <QUrl>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <thread>

namespace {

QVector<float> numbersFromValue(const QJsonValue &value, bool *ok)
{
    QJsonArray array;
    if (value.isArray()) {
        array = value.toArray();
    } else if (value.isString()) {
        const QJsonDocument inner = QJsonDocument::fromJson(value.toString().toUtf8());
        if (!inner.isArray()) {
            *ok = false;
            return {};
        }
        array = inner.array();
    } else {
        *ok = false;
        return {};
    }
    QVector<float> out;
    out.reserve(array.size());
    for (const QJsonValue &item : array) {
        if (!item.isDouble()) {
            *ok = false;
            return {};
        }
        out.append(static_cast<float>(item.toDouble()));
    }
    *ok = !out.isEmpty();
    return out;
}

} // namespace

QString savedFindCatchUpNote(int done, int total)
{
    if (total <= 0 || done >= total)
        return QString();
    if (total > 300) {
        if (done > 0)
            return QStringLiteral("More than 300 new pictures. Adding picture %1 of %2 to the database.").arg(done).arg(total);
        return QStringLiteral("More than 300 new pictures. %1 to add to the database.").arg(total);
    }
    if (done > 0 && total > 0)
        return QStringLiteral("Adding picture %1 of %2 to the database.").arg(done).arg(total);
    return QStringLiteral("Checking for new pictures and adding them to the database.");
}

QVector<int> orderByScore(const QVector<ClipScore> &scores)
{
    QVector<int> order;
    order.reserve(scores.size());
    for (int i = 0; i < scores.size(); ++i)
        order.append(i);
    std::stable_sort(order.begin(), order.end(), [&scores](int a, int b) {
        const bool aOk = scores.at(a).ok;
        const bool bOk = scores.at(b).ok;
        if (aOk != bOk)
            return aOk;
        if (!aOk)
            return false;
        return scores.at(a).score > scores.at(b).score;
    });
    return order;
}

QVector<float> clipVectorFromPredict(const QByteArray &body, bool *ok)
{
    bool parsed = false;
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isObject()) {
        *ok = false;
        return {};
    }
    const QVector<float> out = numbersFromValue(doc.object().value(QStringLiteral("clip")), &parsed);
    *ok = parsed;
    return out;
}

double clipCosine(const QVector<float> &left, const QVector<float> &right)
{
    if (left.isEmpty() || left.size() != right.size())
        return std::numeric_limits<double>::quiet_NaN();
    double dot = 0;
    double leftLen = 0;
    double rightLen = 0;
    for (int i = 0; i < left.size(); ++i) {
        const double a = left.at(i);
        const double b = right.at(i);
        dot += a * b;
        leftLen += a * a;
        rightLen += b * b;
    }
    if (leftLen <= 0 || rightLen <= 0)
        return std::numeric_limits<double>::quiet_NaN();
    return dot / (std::sqrt(leftLen) * std::sqrt(rightLen));
}

ClipRank::ClipRank(QObject *parent)
    : QObject(parent)
    , m_net(new QNetworkAccessManager(this))
{
}

void ClipRank::setPictureIndex(PictureIndex *index)
{
    m_pictures = index;
}

void ClipRank::cancel()
{
    ++m_generation;
    m_catchUp = false;
    if (m_reply) {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        reply->abort();
    }
    // A description learned before this stop stays on disk. The window cache
    // is separate and is cleared only by discard().
    if (m_pictures)
        m_pictures->save();
}

void ClipRank::discard()
{
    cancel();
    m_saved.clear();
}

bool ClipRank::rememberPicture(const QString &path, const QVector<float> &vector)
{
    if (path.isEmpty() || vector.isEmpty())
        return false;
    m_saved.insert(path, vector);
    return true;
}

bool ClipRank::pictureVector(const QString &path, QVector<float> *vector) const
{
    const auto found = m_saved.constFind(path);
    if (found == m_saved.constEnd())
        return false;
    if (vector)
        *vector = found.value();
    return true;
}

bool ClipRank::current(int generation) const
{
    return generation == m_generation;
}

void ClipRank::rank(const QString &query, const QStringList &paths, const QStringList &keys, int token)
{
    cancel();
    m_savedSearch = false;
    m_catchUp = false;
    const QString words = query.trimmed();
    m_token = token;
    m_query = words;
    m_paths = paths;
    m_keys = keys;
    m_text.clear();
    m_scores = QVector<ClipScore>(paths.size());
    m_index = 0;
    m_savedSinceFlush = 0;
    if (words.isEmpty()) {
        failJob(tr("Type a few words."));
        return;
    }
    if (paths.isEmpty()) {
        failJob(tr("There are no pictures to look at."));
        return;
    }
    startPing();
}

QString ClipRank::catchUpNote(int done, int total) const
{
    return savedFindCatchUpNote(done, total);
}

bool ClipRank::indexesNewPictures(qint64 startMs, qint64 endMs) const
{
    const QDateTime midnight(QDate::currentDate(), QTime(0, 0), Qt::LocalTime);
    return savedSearchIndexesNewPictures(startMs, endMs,
                                         midnight.toMSecsSinceEpoch(),
                                         midnight.addDays(1).toMSecsSinceEpoch());
}

void ClipRank::rankSaved(const QString &query, int token, qint64 startMs, qint64 endMs)
{
    cancel();
    m_rangeStartMs = startMs;
    m_rangeEndMs = endMs;
    m_savedSearch = true;
    m_catchUp = false;
    const QString words = query.trimmed();
    m_token = token;
    m_query = words;
    m_paths.clear();
    m_keys.clear();
    m_text.clear();
    m_scores.clear();
    m_index = 0;
    m_savedSinceFlush = 0;
    if (words.isEmpty()) {
        failJob(tr("Type a few words."));
        return;
    }
    if (!m_pictures) {
        failJob(tr("No saved pictures have a description yet."));
        return;
    }
    startPing();
}

void ClipRank::failJob(const QString &reason)
{
    const int token = m_token;
    cancel();
    emit failed(token, reason);
}

void ClipRank::postPredict(const QByteArray &entries, const QByteArray &text, const QByteArray &image)
{
    auto *form = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    QHttpPart entryPart;
    entryPart.setHeader(QNetworkRequest::ContentDispositionHeader,
                        QVariant(QStringLiteral("form-data; name=\"entries\"")));
    entryPart.setBody(entries);
    form->append(entryPart);
    if (!text.isNull()) {
        QHttpPart textPart;
        textPart.setHeader(QNetworkRequest::ContentDispositionHeader,
                           QVariant(QStringLiteral("form-data; name=\"text\"")));
        textPart.setBody(text);
        form->append(textPart);
    }
    if (!image.isNull()) {
        QHttpPart imagePart;
        imagePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                            QVariant(QStringLiteral("form-data; name=\"image\"; filename=\"picture.jpg\"")));
        imagePart.setHeader(QNetworkRequest::ContentTypeHeader, QVariant(QStringLiteral("image/jpeg")));
        imagePart.setBody(image);
        form->append(imagePart);
    }

    QNetworkRequest request(QUrl(QStringLiteral("http://127.0.0.1:3003/predict")));
    request.setTransferTimeout(180000);
    const int generation = m_generation;
    QNetworkReply *reply = m_net->post(request, form);
    m_reply = reply;
    form->setParent(reply);
    connect(reply, &QNetworkReply::finished, this, [this, generation, reply]() {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();
        if (!current(generation))
            return;
        const QByteArray body = reply->readAll();
        const bool httpOk = reply->error() == QNetworkReply::NoError;
        if (m_text.isEmpty()) {
            bool parsed = false;
            const QVector<float> text = clipVectorFromPredict(body, &parsed);
            if (!httpOk || !parsed) {
                failJob(tr("The picture service did not accept the words."));
                return;
            }
            m_text = text;
            if (m_savedSearch) {
                startSavedCatchUp();
                return;
            }
            startNextImage();
            return;
        }
        if (m_index < 0 || m_index >= m_scores.size())
            return;
        bool parsed = false;
        const QVector<float> image = httpOk ? clipVectorFromPredict(body, &parsed) : QVector<float>();
        const double score = parsed ? clipCosine(m_text, image) : std::numeric_limits<double>::quiet_NaN();
        if (parsed && !std::isnan(score)) {
            m_scores[m_index].ok = true;
            m_scores[m_index].score = score;
            rememberPicture(m_paths.at(m_index), image);
            const QString key = m_index < m_keys.size() ? m_keys.at(m_index) : QString();
            if (!key.isEmpty() && m_pictures && m_pictures->remember(key, image)) {
                ++m_savedSinceFlush;
                if (m_savedSinceFlush >= 25) {
                    m_pictures->save();
                    m_savedSinceFlush = 0;
                }
            }
        }
        ++m_index;
        emit progress(m_token, m_index, m_paths.size());
        startNextImage();
    });
}

QString ClipRank::searchModel() const
{
    if (m_pictures)
        return m_pictures->modelName();
    return pictureIndexModel();
}

void ClipRank::startPing()
{
    QNetworkRequest request(QUrl(QStringLiteral("http://127.0.0.1:3003/ping")));
    request.setTransferTimeout(3000);
    const int generation = m_generation;
    QNetworkReply *reply = m_net->get(request);
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, generation, reply]() {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();
        if (!current(generation))
            return;
        const QByteArray body = reply->readAll().trimmed();
        if (reply->error() != QNetworkReply::NoError || body != "pong") {
            failJob(tr("The Immich picture service is not running."));
            return;
        }
        startText();
    });
}

void ClipRank::startText()
{
    const QByteArray entries = QByteArrayLiteral("{\"clip\":{\"textual\":{\"modelName\":\"")
                               + searchModel().toUtf8() + QByteArrayLiteral("\"}}}");
    postPredict(entries, m_query.toUtf8(), QByteArray());
}

void ClipRank::startNextImage()
{
    while (m_index < m_paths.size()) {
        const QString path = m_paths.at(m_index);
        const QString key = m_index < m_keys.size() ? m_keys.at(m_index) : QString();
        QVector<float> saved;
        if (!key.isEmpty() && m_pictures && m_pictures->vectorFor(key, &saved)) {
            const double score = clipCosine(m_text, saved);
            if (!std::isnan(score)) {
                m_scores[m_index].ok = true;
                m_scores[m_index].score = score;
                ++m_index;
                emit progress(m_token, m_index, m_paths.size());
                continue;
            }
        }
        if (pictureVector(path, &saved)) {
            const double score = clipCosine(m_text, saved);
            if (!std::isnan(score)) {
                m_scores[m_index].ok = true;
                m_scores[m_index].score = score;
                ++m_index;
                emit progress(m_token, m_index, m_paths.size());
                continue;
            }
        }
        QFile file(path);
        if (path.isEmpty() || !file.open(QIODevice::ReadOnly)) {
            ++m_index;
            emit progress(m_token, m_index, m_paths.size());
            continue;
        }
        const QByteArray entries = QByteArrayLiteral("{\"clip\":{\"visual\":{\"modelName\":\"")
                                   + searchModel().toUtf8() + QByteArrayLiteral("\"}}}");
        postPredict(entries, QByteArray(), file.readAll());
        return;
    }
    finishJob();
}

void ClipRank::startSavedCatchUp()
{
    m_catchUp = false;
    // New pictures are from today. A search of earlier days already has its
    // descriptions from the 3:00 index.
    if (!m_pictures || m_pictures->running() || m_pictures->updating()
        || !indexesNewPictures(m_rangeStartMs, m_rangeEndMs)) {
        finishSavedLater();
        return;
    }
    const QStringList paths = m_pictures->undescribedPicturePaths();
    if (paths.isEmpty()) {
        finishSavedLater();
        return;
    }
    m_catchUp = true;
    m_paths = paths;
    m_keys.clear();
    for (const QString &path : paths)
        m_keys.append(QStringLiteral("file:") + QFileInfo(path).fileName());
    m_scores = QVector<ClipScore>(paths.size());
    m_index = 0;
    m_savedSinceFlush = 0;
    emit progress(m_token, 0, paths.size());
    startNextImage();
}

void ClipRank::finishJob()
{
    if (m_catchUp) {
        m_catchUp = false;
        m_paths.clear();
        m_keys.clear();
        m_scores.clear();
        if (m_pictures)
            m_pictures->save();
        finishSavedLater();
        return;
    }
    bool any = false;
    for (const ClipScore &score : m_scores) {
        if (score.ok) {
            any = true;
            break;
        }
    }
    if (!any) {
        failJob(tr("The picture service did not describe these pictures."));
        return;
    }
    const QVector<int> order = orderByScore(m_scores);
    QVariantList list;
    list.reserve(order.size());
    for (int index : order)
        list.append(index);
    const int token = m_token;
    // The next sentence is encoded again. The picture descriptions stay.
    m_text.clear();
    m_scores.clear();
    if (m_pictures)
        m_pictures->save();
    emit finished(token, list);
}

SavedRankResult rankSavedPictures(PictureIndex *pictures, const QVector<float> &text,
                                  qint64 startMs, qint64 endMs)
{
    SavedRankResult result;
    if (!pictures)
        return result;
    const QVariantList hits = pictures->savedPictureHits();
    if (hits.isEmpty())
        return result;
    QVector<ClipScore> scores;
    QVariantList cards;
    int inRange = 0;
    for (int i = 0; i < hits.size(); ++i) {
        const QVariantMap hit = hits.at(i).toMap();
        if (!savedHitInRange(hit.value(QStringLiteral("timeMs")).toLongLong(), startMs, endMs))
            continue;
        ++inRange;
        const QString key = hit.value(QStringLiteral("indexKey")).toString();
        QVector<float> vector;
        bool wholeOk = false;
        double wholeScore = 0;
        if (pictures->vectorFor(key, &vector)) {
            wholeScore = clipCosine(text, vector);
            wholeOk = !std::isnan(wholeScore);
        }
        bool cropOk = false;
        double cropScore = 0;
        if (!key.isEmpty()) {
            QVector<float> cropVector;
            if (pictures->vectorFor(key + QStringLiteral("#crop"), &cropVector)) {
                cropScore = clipCosine(text, cropVector);
                cropOk = !std::isnan(cropScore);
            }
        }
        const QVector<SavedSearchView> views = savedSearchViews(wholeOk, wholeScore, cropOk, cropScore);
        for (const SavedSearchView &view : views) {
            QVariantMap card = hit;
            if (view.rectangle)
                card.insert(QStringLiteral("showRectangle"), true);
            cards.append(card);
            ClipScore score;
            score.ok = true;
            score.score = view.score;
            scores.append(score);
        }
    }
    if (scores.isEmpty()) {
        const bool limited = startMs > 0 || endMs > 0;
        result.status = inRange == 0 && limited ? SavedRankStatus::NoneInDays
                                                : SavedRankStatus::NoneScored;
        return result;
    }
    const QVector<int> order = orderByScore(scores);
    result.status = SavedRankStatus::Ready;
    result.hits.reserve(order.size());
    for (int index : order) {
        if (!scores.at(index).ok)
            break;
        result.hits.append(cards.at(index));
    }
    if (result.hits.isEmpty())
        result.status = SavedRankStatus::NoneScored;
    return result;
}

void ClipRank::finishSavedLater()
{
    // (0, 0) means no new pictures are left to add. Ordering the pictures
    // already described happens off this thread, so the window can drop that
    // line before the cards are ready.
    emit progress(m_token, 0, 0);
    const int generation = m_generation;
    const int token = m_token;
    const qint64 startMs = m_rangeStartMs;
    const qint64 endMs = m_rangeEndMs;
    PictureIndex *pictures = m_pictures;
    auto text = std::make_shared<QVector<float>>(m_text);
    text->detach();
    m_text.clear();
    QPointer<ClipRank> self(this);
    std::thread([self, generation, token, text, startMs, endMs, pictures]() {
        const SavedRankResult result = rankSavedPictures(pictures, *text, startMs, endMs);
        if (!self)
            return;
        QMetaObject::invokeMethod(self.data(), [self, generation, token, result]() {
            if (!self || self->m_generation != generation)
                return;
            self->applySavedRank(token, result);
        }, Qt::QueuedConnection);
    }).detach();
}

void ClipRank::applySavedRank(int token, const SavedRankResult &result)
{
    m_savedSearch = false;
    m_scores.clear();
    if (result.status != SavedRankStatus::Ready) {
        failJob(savedRankReason(result.status));
        return;
    }
    emit savedFinished(token, result.hits);
}

QString ClipRank::savedRankReason(SavedRankStatus status) const
{
    switch (status) {
    case SavedRankStatus::NoneInDays:
        return tr("No saved pictures in those days.");
    case SavedRankStatus::NoneScored:
        return tr("The picture service did not describe these pictures.");
    case SavedRankStatus::NoneDescribed:
    case SavedRankStatus::Ready:
        break;
    }
    return tr("No saved pictures have a description yet.");
}
