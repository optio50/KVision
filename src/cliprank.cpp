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
#include <QLocale>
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

namespace {

QString gapClock(const QDateTime &when, bool withDate)
{
    const QLocale locale = QLocale::c();
    if (withDate)
        return locale.toString(when, QStringLiteral("MMM d, h:mm AP"));
    return locale.toString(when, QStringLiteral("h:mm AP"));
}

} // namespace

SavedPictureGap savedPictureGap(const QVector<qint64> &timesMs, qint64 startMs, qint64 endMs)
{
    SavedPictureGap gap;
    for (qint64 timeMs : timesMs) {
        if (!savedHitInRange(timeMs, startMs, endMs))
            continue;
        ++gap.count;
        if (timeMs <= 0)
            continue;
        if (gap.earliestMs <= 0 || timeMs < gap.earliestMs)
            gap.earliestMs = timeMs;
        if (timeMs > gap.latestMs)
            gap.latestMs = timeMs;
    }
    return gap;
}

QString savedPictureGapLine(const SavedPictureGap &gap)
{
    if (gap.count <= 0)
        return QString();
    const QString noun = gap.count == 1 ? QStringLiteral("picture") : QStringLiteral("pictures");
    const QString verb = gap.count == 1 ? QStringLiteral("is") : QStringLiteral("are");
    if (gap.earliestMs <= 0 || gap.latestMs <= 0)
        return QStringLiteral("%1 %2 %3 not in this search yet.").arg(gap.count).arg(noun).arg(verb);
    const QDateTime early = QDateTime::fromMSecsSinceEpoch(gap.earliestMs);
    const QDateTime late = QDateTime::fromMSecsSinceEpoch(gap.latestMs);
    const bool dated = early.date() != late.date();
    const QString earlyText = gapClock(early, dated);
    const QString lateText = gapClock(late, dated);
    if (gap.earliestMs == gap.latestMs)
        return QStringLiteral("%1 %2 at %3 %4 not in this search yet.").arg(gap.count).arg(noun).arg(earlyText).arg(verb);
    return QStringLiteral("%1 %2 from %3 to %4 %5 not in this search yet.")
        .arg(gap.count)
        .arg(noun)
        .arg(earlyText)
        .arg(lateText)
        .arg(verb);
}

QString savedSearchGapLine(bool indexesNew, const SavedPictureGap &gap)
{
    if (!indexesNew)
        return QString();
    return savedPictureGapLine(gap);
}

QStringList savedSearchDescribeOrder(const QStringList &paths, qint64 startMs, qint64 endMs,
                                     bool indexesNew, int cap)
{
    if (!indexesNew)
        return QStringList();
    struct Item {
        QString path;
        qint64 timeMs = 0;
    };
    QVector<Item> items;
    items.reserve(paths.size());
    for (const QString &path : paths) {
        const qint64 timeMs = savedPictureFileMs(QFileInfo(path).fileName());
        if (!savedHitInRange(timeMs, startMs, endMs))
            continue;
        items.append(Item{path, timeMs});
    }
    std::stable_sort(items.begin(), items.end(), [](const Item &a, const Item &b) {
        const bool aTimed = a.timeMs > 0;
        const bool bTimed = b.timeMs > 0;
        if (aTimed != bTimed)
            return aTimed;
        if (aTimed && a.timeMs != b.timeMs)
            return a.timeMs > b.timeMs;
        return false;
    });
    if (cap > 0 && items.size() > cap)
        items.resize(cap);
    QStringList out;
    out.reserve(items.size());
    for (const Item &item : items)
        out.append(item.path);
    return out;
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
    if (m_pictures == index)
        return;
    if (m_pictures)
        disconnect(m_pictures, nullptr, this, nullptr);
    m_pictures = index;
    if (!m_pictures)
        return;
    connect(m_pictures, &PictureIndex::runningChanged, this, &ClipRank::onPictureServiceFree);
    connect(m_pictures, &PictureIndex::updatingChanged, this, &ClipRank::onPictureServiceFree);
}

void ClipRank::cancel()
{
    ++m_generation;
    m_catchUp = false;
    m_wantDescribe = false;
    m_resumeDescribe = false;
    m_describeRetryArmed = false;
    m_refreshQueued = false;
    m_settleAfterRefresh = false;
    m_lastHits.clear();
    if (m_reply) {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        reply->abort();
    }
    // A description learned before this stop stays on disk. The window cache
    // is separate and is cleared only by discard().
    if (m_pictures) {
        m_pictures->save();
        m_pictures->releaseDescription();
        m_pictures->setSearchBusy(false);
    }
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

bool savedLikeProbe(PictureIndex *pictures, const QString &key, bool rectangle, QVector<float> *probe)
{
    if (!pictures || key.isEmpty())
        return false;
    if (rectangle) {
        const QString cropKey = key.endsWith(QStringLiteral("#crop"))
                                    ? key
                                    : key + QStringLiteral("#crop");
        QVector<float> crop;
        if (pictures->vectorFor(cropKey, &crop) && !crop.isEmpty()) {
            if (probe)
                *probe = crop;
            return true;
        }
    }
    const QString wholeKey = key.endsWith(QStringLiteral("#crop"))
                                 ? key.left(key.size() - 5)
                                 : key;
    QVector<float> whole;
    if (!pictures->vectorFor(wholeKey, &whole) || whole.isEmpty())
        return false;
    if (probe)
        *probe = whole;
    return true;
}

void pinSavedLikeChoice(QVariantList *hits, const QString &key, bool rectangle)
{
    if (!hits || key.isEmpty())
        return;
    const QString wholeKey = key.endsWith(QStringLiteral("#crop")) ? key.left(key.size() - 5) : key;
    for (int i = 0; i < hits->size(); ++i) {
        const QVariantMap card = hits->at(i).toMap();
        const bool cardRect = card.value(QStringLiteral("showRectangle")).toBool();
        if (card.value(QStringLiteral("indexKey")).toString() != wholeKey || cardRect != rectangle)
            continue;
        if (i == 0)
            return;
        const QVariant chosen = hits->takeAt(i);
        hits->prepend(chosen);
        return;
    }
}

void ClipRank::rankSavedLike(const QString &key, bool rectangle, int token, qint64 startMs, qint64 endMs)
{
    cancel();
    m_rangeStartMs = startMs;
    m_rangeEndMs = endMs;
    m_savedSearch = true;
    m_catchUp = false;
    m_token = token;
    m_query.clear();
    m_paths.clear();
    m_keys.clear();
    m_text.clear();
    m_scores.clear();
    m_index = 0;
    m_savedSinceFlush = 0;
    if (!m_pictures) {
        failJob(tr("This picture has no description."));
        return;
    }
    QVector<float> probe;
    if (!savedLikeProbe(m_pictures, key, rectangle, &probe)) {
        failJob(tr("This picture has no description."));
        return;
    }
    const int generation = m_generation;
    PictureIndex *pictures = m_pictures;
    auto text = std::make_shared<QVector<float>>(probe);
    text->detach();
    const QString chosenKey = key;
    QPointer<ClipRank> self(this);
    std::thread([self, generation, token, text, startMs, endMs, pictures, chosenKey, rectangle]() {
        SavedRankResult result = rankSavedPictures(pictures, *text, startMs, endMs);
        if (result.status == SavedRankStatus::Ready)
            pinSavedLikeChoice(&result.hits, chosenKey, rectangle);
        if (!self)
            return;
        QMetaObject::invokeMethod(self.data(), [self, generation, token, result]() {
            if (!self || self->m_generation != generation)
                return;
            if (result.status != SavedRankStatus::Ready) {
                self->failJob(self->savedRankReason(result.status));
                return;
            }
            emit self->gapChanged(token, QString());
            emit self->savedFinished(token, result.hits);
        }, Qt::QueuedConnection);
    }).detach();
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
                failJob(tr("Natural language picture search did not accept the words."));
                return;
            }
            m_text = text;
            if (m_savedSearch) {
                m_wantDescribe = indexesNewPictures(m_rangeStartMs, m_rangeEndMs);
                requestSavedRefresh();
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
        if (!m_catchUp)
            emit progress(m_token, m_index, m_paths.size());
        else if (parsed && !std::isnan(score))
            requestSavedRefresh();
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
            failJob(tr("Natural language picture search is not running."));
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

void ClipRank::requestSavedRefresh()
{
    if (!m_pictures || m_text.isEmpty()) {
        if (m_settleAfterRefresh && !m_catchUp) {
            m_settleAfterRefresh = false;
            emit savedFinished(m_token, m_lastHits);
        }
        return;
    }
    if (m_refreshing) {
        m_refreshQueued = true;
        return;
    }
    m_refreshing = true;
    const int generation = m_generation;
    const int token = m_token;
    const qint64 startMs = m_rangeStartMs;
    const qint64 endMs = m_rangeEndMs;
    const bool indexes = indexesNewPictures(startMs, endMs);
    PictureIndex *pictures = m_pictures;
    auto text = std::make_shared<QVector<float>>(m_text);
    text->detach();
    QPointer<ClipRank> self(this);
    std::thread([self, generation, token, text, startMs, endMs, indexes, pictures]() {
        const SavedRankResult result = rankSavedPictures(pictures, *text, startMs, endMs);
        SavedPictureGap gap;
        if (indexes) {
            QVector<qint64> times;
            const QStringList paths = pictures->undescribedPicturePaths();
            times.reserve(paths.size());
            for (const QString &path : paths)
                times.append(savedPictureFileMs(QFileInfo(path).fileName()));
            gap = savedPictureGap(times, startMs, endMs);
        }
        if (!self)
            return;
        QMetaObject::invokeMethod(self.data(), [self, generation, token, result, gap, indexes]() {
            if (!self || self->m_generation != generation)
                return;
            self->deliverSavedRefresh(token, result, gap, indexes);
        }, Qt::QueuedConnection);
    }).detach();
}

void ClipRank::deliverSavedRefresh(int token, const SavedRankResult &result, const SavedPictureGap &gap, bool indexes)
{
    m_refreshing = false;
    const bool queued = m_refreshQueued;
    m_refreshQueued = false;
    const bool ready = result.status == SavedRankStatus::Ready;
    if (ready)
        m_lastHits = result.hits;

    if (!indexes) {
        emit gapChanged(token, QString());
        if (!ready) {
            failJob(savedRankReason(result.status));
            return;
        }
        emit savedUpdated(token, result.hits);
        emit savedFinished(token, result.hits);
        return;
    }

    const bool waiting = gap.count > 0;
    if (!ready && !waiting) {
        emit gapChanged(token, QString());
        if (!m_lastHits.isEmpty() && m_settleAfterRefresh && !m_catchUp) {
            m_settleAfterRefresh = false;
            emit savedFinished(token, m_lastHits);
            return;
        }
        if (m_lastHits.isEmpty()) {
            failJob(savedRankReason(result.status));
            return;
        }
    } else {
        emit gapChanged(token, savedSearchGapLine(true, gap));
        emit savedUpdated(token, ready ? result.hits : QVariantList());
    }

    if (queued) {
        requestSavedRefresh();
        return;
    }
    if (m_wantDescribe) {
        m_wantDescribe = false;
        beginCatchUp();
        return;
    }
    // A pass that is still running does not keep Find on Finding.
    if (m_settleAfterRefresh && !m_catchUp) {
        m_settleAfterRefresh = false;
        emit savedFinished(token, m_lastHits);
    }
}

void ClipRank::beginCatchUp()
{
    if (!m_savedSearch || !m_pictures || !indexesNewPictures(m_rangeStartMs, m_rangeEndMs)) {
        emit savedFinished(m_token, m_lastHits);
        return;
    }
    if (m_pictures->running() || m_pictures->updating()) {
        m_resumeDescribe = true;
        return;
    }
    const QStringList paths = savedSearchDescribeOrder(m_pictures->undescribedPicturePaths(),
                                                       m_rangeStartMs, m_rangeEndMs, true,
                                                       kPictureIndexPassCap);
    if (paths.isEmpty()) {
        emit savedFinished(m_token, m_lastHits);
        return;
    }
    if (!m_pictures->claimDescription()) {
        m_resumeDescribe = true;
        if (!m_describeRetryArmed) {
            m_describeRetryArmed = true;
            const int generation = m_generation;
            QTimer::singleShot(2000, this, [this, generation]() {
                m_describeRetryArmed = false;
                if (!current(generation))
                    return;
                retryDescribe();
            });
        }
        return;
    }
    m_pictures->setSearchBusy(true);
    m_catchUp = true;
    m_paths = paths;
    m_keys.clear();
    for (const QString &path : paths)
        m_keys.append(QStringLiteral("file:") + QFileInfo(path).fileName());
    m_scores = QVector<ClipScore>(paths.size());
    m_index = 0;
    m_savedSinceFlush = 0;
    startNextImage();
}

void ClipRank::retryDescribe()
{
    if (!m_resumeDescribe || !m_savedSearch || m_catchUp || !m_pictures)
        return;
    if (m_pictures->running() || m_pictures->updating())
        return;
    m_resumeDescribe = false;
    m_wantDescribe = true;
    requestSavedRefresh();
}

void ClipRank::onPictureServiceFree()
{
    if (!m_pictures || m_pictures->running() || m_pictures->updating())
        return;
    retryDescribe();
}

void ClipRank::finishJob()
{
    if (m_catchUp) {
        m_catchUp = false;
        m_paths.clear();
        m_keys.clear();
        m_scores.clear();
        if (m_pictures) {
            m_pictures->save();
            m_pictures->releaseDescription();
            m_pictures->setSearchBusy(false);
        }
        const bool serviceBusy = m_pictures && (m_pictures->running() || m_pictures->updating());
        const SavedSearchClose close = savedSearchClose(serviceBusy);
        m_resumeDescribe = close.lookAgain;
        m_settleAfterRefresh = !close.finding;
        requestSavedRefresh();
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
        failJob(tr("Natural language picture search did not describe these pictures."));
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

QString ClipRank::savedRankReason(SavedRankStatus status) const
{
    switch (status) {
    case SavedRankStatus::NoneInDays:
        return tr("No saved pictures in those days.");
    case SavedRankStatus::NoneScored:
        return tr("Natural language picture search did not describe these pictures.");
    case SavedRankStatus::NoneDescribed:
    case SavedRankStatus::Ready:
        break;
    }
    return tr("No saved pictures have a description yet.");
}
