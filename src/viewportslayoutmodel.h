#ifndef VIEWPORTSLAYOUTMODEL_H
#define VIEWPORTSLAYOUTMODEL_H

#include <math.h>

#include <QQmlEngine>
#include <QAbstractListModel>
#include <QSize>

#include "qmlavpropertyhelpers.h"

// TODO: Reimplement this with QSize/QRect as a span property
class ViewportsLayoutItem : public QObject
{
    Q_OBJECT

public:
    enum class Visible {
        Visible,
        Hidden
    };
    Q_ENUM(Visible)

    QMLAV_PROPERTY(QString, url, setUrl, urlChanged);
    QMLAV_PROPERTY(QString, secondaryUrl, setSecondaryUrl, secondaryUrlChanged);
    // A caption for a public stream. A recorder camera leaves this empty and uses its own name.
    QMLAV_PROPERTY(QString, label, setLabel, labelChanged) = "";
    QMLAV_PROPERTY(int, rowSpan, setRowSpan, rowSpanChanged) = 1;
    QMLAV_PROPERTY(int, columnSpan, setColumnSpan, columnSpanChanged) = 1;
    QMLAV_PROPERTY(ViewportsLayoutItem::Visible, visible, setVisible, visibleChanged) = Visible::Visible;
    QMLAV_PROPERTY(QVariant, volume, setVolume, volumeChanged) = 0.0;
    QMLAV_PROPERTY(QVariantMap, avFormatOptions, setAVFormatOptions, avFormatOptionsChanged);
    QMLAV_PROPERTY(int, streamMode, setStreamMode, streamModeChanged) = 0;
    QMLAV_PROPERTY(bool, noUnmute, setNoUnmute, noUnmuteChanged) = false;
    QMLAV_PROPERTY(bool, ignoreGlobalAVFormatOptions, setIgnoreGlobalAVFormatOptions, ignoreGlobalAVFormatOptionsChanged) = false;

public:
    explicit ViewportsLayoutItem(QObject *parent = nullptr);

signals:
    void changed();
};
QML_DECLARE_TYPE(ViewportsLayoutItem)

class ViewportsLayoutModel : public QAbstractListModel
{
    Q_OBJECT

    Q_PROPERTY(QSize size READ size WRITE setSize NOTIFY sizeChanged)
    Q_PROPERTY(int count READ count NOTIFY sizeChanged)

    QMLAV_PROPERTY(QSize, aspectRatio, setAspectRatio, aspectRatioChanged) = {16, 9};
    QMLAV_PROPERTY(bool, isNvr, setIsNvr, isNvrChanged) = false;
    QMLAV_PROPERTY(QString, nvrIp, setNvrIp, nvrIpChanged) = "";
    QMLAV_PROPERTY(bool, isNvrPreset, setIsNvrPreset, isNvrPresetChanged) = false;
    QMLAV_PROPERTY(QString, name, setName, nameChanged) = "";
    // Toolbar group. Empty stays on the bar. A name is hidden until that group is opened.
    QMLAV_PROPERTY(QString, group, setGroup, groupChanged) = "";
    // Shared by every layout with the same group name. The wait is whole seconds, and 5 is the shortest.
    QMLAV_PROPERTY(bool, rotateView, setRotateView, rotateViewChanged) = false;
    QMLAV_PROPERTY(int, rotateSeconds, setRotateSeconds, rotateSecondsChanged) = 15;
    // A stable id of this layout (set once, saved with it). Its backups are found through it, so a rename or a move in the list
    // does not lose them.
    QMLAV_PROPERTY(QString, uid, setUid, uidChanged);
    QMLAV_PROPERTY(bool, visible, setVisible, visibleChanged) = true;
    // JSON array of "ip#channel" whose tiles on this layout keep their own stream
    // instead of following the camera choice in Camera Tools.
    QMLAV_PROPERTY(QString, streamExcludes, setStreamExcludes, streamExcludesChanged) = "";

public:
    explicit ViewportsLayoutModel(QObject *parent = nullptr);

    // QAbstractItemModel interface
    virtual int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    virtual QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    virtual QHash<int, QByteArray> roleNames() const override { return m_roleNames; }

    // Model control interface
    Q_INVOKABLE QSize size() const { return QSize(m_columns, m_rows); }
    Q_INVOKABLE int count() const { return rowCount(); }

    Q_INVOKABLE ViewportsLayoutItem *get(int index) const { return m_items.value(index); }
    Q_INVOKABLE ViewportsLayoutItem *get(int column, int row) const { return get(dataIndex(column, row)); }
    Q_INVOKABLE ViewportsLayoutItem *set(int index, ViewportsLayoutItem *p);
    Q_INVOKABLE ViewportsLayoutItem *set(int column, int row, ViewportsLayoutItem *p) { return set(dataIndex(column, row), p); }
    Q_INVOKABLE void clear();
    Q_INVOKABLE void resize(int columns, int rows);
    Q_INVOKABLE void normalize();
    // Hold wall updates across a restore, a resize, or a merge. The wall rebuilds once when the last hold ends.
    Q_INVOKABLE void beginUpdate();
    Q_INVOKABLE void endUpdate();

    Q_INVOKABLE void fromJSValue(const QVariantMap &model);
    Q_INVOKABLE QVariantMap toJSValue() const;

public slots:
    void setSize(const QSize &size);

signals:
    void changed();
    void sizeChanged(const QSize &size);

protected:
    int dataIndex(int column, int row) const { return m_columns * row + column; }
    // A column count of 0 is not a layout and must not be used as a divisor.
    int column(int index) const { return m_columns > 0 ? index % m_columns : 0; }
    int row(int index) const { return m_columns > 0 ? std::floor(index / m_columns) : 0; }

private:
    template<class T>
    const T& clamp(const T& v, const T& lo, const T& hi)
    {
        if (hi < lo) return lo;
        return (v < lo) ? lo : (hi < v) ? hi : v;
    }

    int m_columns;
    int m_rows;
    int m_updateDepth;
    QHash<int, QByteArray> m_roleNames;
    QVector<ViewportsLayoutItem *> m_items;
};
QML_DECLARE_TYPE(ViewportsLayoutModel)

#endif // VIEWPORTSLAYOUTMODEL_H
