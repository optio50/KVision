#include "viewportslayoutmodel.h"

#include "layoutbackups.h"

namespace {

// Ends the hold even when a later step returns. Nested holds wait for the outermost one.
class LayoutUpdateHold
{
public:
    explicit LayoutUpdateHold(ViewportsLayoutModel *model)
        : m_model(model)
    {
        m_model->beginUpdate();
    }

    ~LayoutUpdateHold()
    {
        m_model->endUpdate();
    }

    LayoutUpdateHold(const LayoutUpdateHold &) = delete;
    LayoutUpdateHold &operator=(const LayoutUpdateHold &) = delete;

private:
    ViewportsLayoutModel *m_model;
};

}

ViewportsLayoutItem::ViewportsLayoutItem(QObject *parent)
    : QObject(parent)
{
    QMetaMethod changedMethod = QMetaMethod::fromSignal(&ViewportsLayoutItem::changed);
    for (int i = staticMetaObject.methodOffset(); i < staticMetaObject.methodCount(); ++i) {
        QMetaMethod method = staticMetaObject.method(i);
        if (method.methodType() == QMetaMethod::Signal && method != changedMethod) {
            connect(this, method, this, changedMethod);
        }
    }
}

ViewportsLayoutModel::ViewportsLayoutModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_columns(0)
    , m_rows(0)
    , m_updateDepth(0)
{
    const QMetaObject* meta = &ViewportsLayoutItem::staticMetaObject;
    for (int i = meta->propertyOffset(); i < meta->propertyCount(); ++i) {
        QMetaProperty property = meta->property(i);
        m_roleNames[Qt::UserRole + i] = property.name();
    }

    m_uid = LayoutBackups::makeUid();

    connect(this, &ViewportsLayoutModel::dataChanged, this, &ViewportsLayoutModel::changed);

    QMetaMethod changedMethod = QMetaMethod::fromSignal(&ViewportsLayoutModel::changed);
    for (int i = staticMetaObject.methodOffset(); i < staticMetaObject.methodCount(); ++i) {
        QMetaMethod method = staticMetaObject.method(i);
        if (method.methodType() == QMetaMethod::Signal && method != changedMethod) {
            connect(this, method, this, changedMethod);
        }
    }
}

int ViewportsLayoutModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }

    return m_columns * m_rows;
}

QVariant ViewportsLayoutModel::data(const QModelIndex &index, int role) const
{
    if (!hasIndex(index.row(), index.column())) {
        return {};
    }

    ViewportsLayoutItem *item = get(index.row());
    if (!item)
        return {};
    return item->property(m_roleNames.value(role));
}

bool ViewportsLayoutModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (!hasIndex(index.row(), index.column())) {
        return false;
    }

    ViewportsLayoutItem *item = get(index.row());
    if (!item)
        return false;
    return item->setProperty(m_roleNames.value(role), value);
}

ViewportsLayoutItem *ViewportsLayoutModel::set(int index, ViewportsLayoutItem *p)
{
    if (p == get(index)) {
        return p;
    }

    if (index >= 0 && index < m_items.size()) {
        m_items[index] = p;

        if (m_updateDepth == 0) {
            QModelIndex modelIndex = QAbstractListModel::index(index, 0);
            emit dataChanged(modelIndex, modelIndex);
        }
    }

    return p;
}

void ViewportsLayoutModel::clear() {
    beginResetModel();
    m_items.clear();
    endResetModel();
}

void ViewportsLayoutModel::resize(int columns, int rows)
{
    if (columns < 0 || rows < 0)
        return;

    const int newActiveCount = rows * columns;
    const int oldActiveCount = m_columns * m_rows;
    if (columns == m_columns && rows == m_rows)
        return;

    // The wall rebuilds once, after the row insert or remove has closed.
    LayoutUpdateHold hold(this);
    Q_UNUSED(hold);

    // rowCount() is columns times rows. Those numbers have to change inside
    // begin/end, or a shrink asks the view to remove rows that are already gone.
    if (newActiveCount > oldActiveCount) {
        beginInsertRows(QModelIndex(), oldActiveCount, newActiveCount - 1);
        m_columns = columns;
        m_rows = rows;
        if (m_items.size() < newActiveCount)
            m_items.resize(newActiveCount);
        // The view reads the new rows before endInsertRows returns.
        normalize();
        endInsertRows();
    } else if (newActiveCount < oldActiveCount) {
        beginRemoveRows(QModelIndex(), newActiveCount, oldActiveCount - 1);
        m_columns = columns;
        m_rows = rows;
        endRemoveRows();
        for (int i = newActiveCount; i < m_items.size(); ++i) {
            ViewportsLayoutItem *item = m_items.at(i);
            m_items[i] = nullptr;
            delete item;
        }
        m_items.resize(newActiveCount);
        normalize();
    } else {
        m_columns = columns;
        m_rows = rows;
        normalize();
    }
}

void ViewportsLayoutModel::beginUpdate()
{
    ++m_updateDepth;
}

void ViewportsLayoutModel::endUpdate()
{
    if (m_updateDepth <= 0)
        return;
    if (--m_updateDepth > 0)
        return;

    const int liveCount = m_columns * m_rows;
    if (liveCount <= 0)
        return;
    // One notice for the whole grid. A notice per cell makes the wall rebuild once per cell.
    emit dataChanged(index(0, 0), index(liveCount - 1, 0));
}

void ViewportsLayoutModel::normalize()
{
    LayoutUpdateHold hold(this);
    Q_UNUSED(hold);

    int count = m_columns * m_rows;

    // Resize (never shrink, only grow if m_items is smaller than active count)
    if (m_items.size() < count) {
        m_items.resize(count);
        emit sizeChanged(QSize(m_columns, m_rows));
    }

    // Span repair stays inside the live grid. Slots past it still need an object,
    // because a saved layout can carry more cells than its size and those are written back.
    const int liveCount = count;
normalize:
    for (int index = 0; index < m_items.size(); ++index) {
        auto item = get(index);

        if (item == nullptr) {
            QQmlEngine *engine = qmlEngine(this);

            Q_ASSERT(engine != nullptr);

            item = new ViewportsLayoutItem(this);
            QQmlEngine::setContextForObject(item, engine->rootContext());

            connect(item, &ViewportsLayoutItem::changed, this, [this, item] {
                if (m_updateDepth > 0)
                    return;
                for (int i = 0; i < m_items.size(); ++i) {
                    if (item == m_items.at(i)) {
                        QModelIndex index = createIndex(i, 0);
                        emit dataChanged(index, index);
                        return;
                    }
                }
            });

            set(index, item);
        } else {
            int columnSpan = clamp(item->property("columnSpan").toInt(), 1, m_columns - column(index));
            int rowSpan = clamp(item->property("rowSpan").toInt(), 1, m_rows - row(index));

            if (columnSpan == m_columns && rowSpan == m_rows) {
                // Don't allow merging the entire grid into a single cell.
                columnSpan = 1;
                rowSpan = 1;
            }

            item->setProperty("columnSpan", columnSpan);
            item->setProperty("rowSpan", rowSpan);
            item->setProperty("visible", static_cast<int>(ViewportsLayoutItem::Visible::Visible));
            item->setProperty("volume", clamp(item->property("volume").toDouble(), 0.0, 1.0));
        }
    }

    for (int index = 0; index < liveCount; ++index) {
        auto item = get(index);
        if (!item)
            continue;

        if (item->property("visible").toInt() == static_cast<int>(ViewportsLayoutItem::Visible::Visible)) {
            int columnSpan = item->property("columnSpan").toInt();
            int rowSpan = item->property("rowSpan").toInt();

            // Iterate hidden elements
            for (int r = 0; r < rowSpan; ++r) {
                for (int c = 0; c < columnSpan; ++c) {
                    int hiddenIndex = dataIndex(column(index) + c, row(index) + r);
                    if (hiddenIndex != index && hiddenIndex >= 0 && hiddenIndex < liveCount) {
                        auto hiddenItem = get(hiddenIndex);
                        if (!hiddenItem)
                            continue;
                        if (hiddenItem->property("visible").toInt() == static_cast<int>(ViewportsLayoutItem::Visible::Visible)) {
                            hiddenItem->setProperty("columnSpan", -c);
                            hiddenItem->setProperty("rowSpan", -r);
                            hiddenItem->setProperty("visible", static_cast<int>(ViewportsLayoutItem::Visible::Hidden));
                        } else {
                            // Span collision
                            item->setProperty("columnSpan", 1);
                            item->setProperty("rowSpan", 1);
                            goto normalize;
                        }
                    }
                }
            }
        }
    }
}

void ViewportsLayoutModel::fromJSValue(const QVariantMap &model)
{
    // Covers the size change, the cell copy, and both rebuilds. The wall hears about it once.
    LayoutUpdateHold hold(this);
    Q_UNUSED(hold);

    QVariant val;

    if (model.contains("isNvr")) {
        setIsNvr(model.value("isNvr").toBool());
    }
    if (model.contains("nvrIp")) {
        setNvrIp(model.value("nvrIp").toString());
    }
    if (model.contains("isNvrPreset")) {
        setIsNvrPreset(model.value("isNvrPreset").toBool());
    }
    if (model.contains("name")) {
        setName(model.value("name").toString());
    }
    if (model.contains("group")) {
        setGroup(model.value("group").toString().trimmed());
    }
    if (model.contains("rotateView")) {
        setRotateView(model.value("rotateView").toBool());
    }
    if (model.contains("rotateSeconds")) {
        int seconds = model.value("rotateSeconds").toInt();
        if (seconds < 5)
            seconds = 5;
        setRotateSeconds(seconds);
    }
    if (model.contains("visible")) {
        setVisible(model.value("visible").toBool());
    }
    if (model.contains("uid") && LayoutBackups::validUid(model.value("uid").toString())) {
        setUid(model.value("uid").toString());
    }
    if (model.contains("streamExcludes")) {
        setStreamExcludes(model.value("streamExcludes").toString());
    }

    // A direct copy keeps a QSize. A saved layout keeps width and height.
    if (model.contains("size")) {
        const QVariant sizeVal = model.value("size");
        QSize grid;
        if (sizeVal.userType() == QMetaType::QSize)
            grid = sizeVal.toSize();
        else if (sizeVal.canConvert(QMetaType::QVariantMap)) {
            const QVariantMap map = sizeVal.toMap();
            grid = QSize(map.value(QStringLiteral("width")).toInt(),
                         map.value(QStringLiteral("height")).toInt());
        }
        if (grid.width() > 0 && grid.height() > 0)
            setSize(grid);
    }

    if (model.contains("aspectRatio")) {
        const QVariant ratioVal = model.value("aspectRatio");
        QSize ratio;
        if (ratioVal.userType() == QMetaType::QSize)
            ratio = ratioVal.toSize();
        else if (ratioVal.canConvert(QMetaType::QVariantMap)) {
            const QVariantMap map = ratioVal.toMap();
            ratio = QSize(map.value(QStringLiteral("width")).toInt(),
                          map.value(QStringLiteral("height")).toInt());
        }
        if (ratio.width() > 0 && ratio.height() > 0)
            setAspectRatio(ratio);
    }

    if (model.contains("items")) {
        val = model.value("items");
    }
    if (val.canConvert(QMetaType::QVariantList)) {
        QVariantList items = val.toList();
        if (items.size() > m_items.size()) {
            m_items.resize(items.size());
        }
        normalize();
        for (int i = 0; i < std::min(m_items.size(), items.size()); ++i) {
            if (!m_items.at(i))
                continue;
            const QVariantMap item = items.at(i).toMap();
            QHashIterator<int, QByteArray> role(m_roleNames);
            while (role.hasNext()) {
                role.next();

                const QByteArray roleName = role.value();
                const QString key = QString::fromUtf8(roleName);
                // An omitted field must be left as it is. On Qt 5.15, setProperty of a
                // missing value clears the property: the picture goes blank, the volume
                // drops to 0, and the stream mode falls back to Auto.
                if (!item.contains(key))
                    continue;
                m_items.at(i)->setProperty(roleName.constData(), item.value(key));
            }
        }
    }

    normalize();
}

QVariantMap ViewportsLayoutModel::toJSValue() const
{
    QVariantMap model;
    QVariantList items;

    for (int i = 0; i < m_items.size(); ++i) {
        QVariantMap item;
        if (get(i) != nullptr) {
            const QMetaObject* metaObject = get(i)->metaObject();
            for(int j = metaObject->propertyOffset(); j < metaObject->propertyCount(); ++j) {
                const char *name = metaObject->property(j).name();
                int hashKey = m_roleNames.key(name);
                if (hashKey) {
                    item[name] = get(i)->property(name);
                }
            }
            items.append(item);
        }
    }

    model["size"] = size();
    model["aspectRatio"] = m_aspectRatio;
    model["isNvr"] = isNvr();
    model["nvrIp"] = nvrIp();
    model["isNvrPreset"] = isNvrPreset();
    model["name"] = name();
    model["group"] = group();
    model["rotateView"] = rotateView();
    model["rotateSeconds"] = rotateSeconds();
    model["visible"] = visible();
    model["uid"] = uid();
    model["streamExcludes"] = streamExcludes();
    model["items"] = items;

    return model;
}

void ViewportsLayoutModel::setSize(const QSize &size)
{
    if (size == QSize(m_columns, m_rows)) {
        return;
    }

    resize(size.width(), size.height());

    emit sizeChanged(size);
}
