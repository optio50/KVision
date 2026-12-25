#include "scrollinput.h"

#include "scrollstep.h"

#include <QCursor>
#include <QEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMetaObject>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStyleHints>
#include <QVariant>
#include <QWheelEvent>

namespace {

bool isFlickable(QObject *object)
{
    for (const QMetaObject *meta = object ? object->metaObject() : nullptr; meta; meta = meta->superClass()) {
        if (qstrcmp(meta->className(), "QQuickFlickable") == 0)
            return true;
    }
    return false;
}

bool isTextEdit(QObject *object)
{
    for (const QMetaObject *meta = object ? object->metaObject() : nullptr; meta; meta = meta->superClass()) {
        if (qstrcmp(meta->className(), "QQuickTextEdit") == 0)
            return true;
    }
    return false;
}

qreal prop(QObject *object, const char *name, qreal fallback)
{
    const QVariant value = object->property(name);
    return value.isValid() ? value.toReal() : fallback;
}

// A list that does not take the wheel itself is left to its own handler.
bool plainScrollTarget(QObject *flick)
{
    if (!isFlickable(flick))
        return false;
    return flick->property("interactive").toBool();
}

void stopCoasting(QObject *flick)
{
    if (flick->property("scrollPlain").toBool())
        return;
    flick->setProperty("maximumFlickVelocity", 0);
    flick->setProperty("boundsBehavior", 0);
    flick->setProperty("scrollPlain", true);
}

bool canScroll(QObject *flick)
{
    const double width = prop(flick, "width", 0);
    const double height = prop(flick, "height", 0);
    return prop(flick, "contentHeight", 0) > height + 1 || prop(flick, "contentWidth", 0) > width + 1;
}

bool moveFlick(QObject *flick, double dx, double dy)
{
    const double width = prop(flick, "width", 0);
    const double height = prop(flick, "height", 0);
    const double contentWidth = prop(flick, "contentWidth", 0);
    const double contentHeight = prop(flick, "contentHeight", 0);
    bool taken = false;
    if (dy != 0 && contentHeight > height + 1) {
        const double top = prop(flick, "originY", 0);
        const double y = prop(flick, "contentY", 0);
        flick->setProperty("contentY", scrollClamp(y, dy, top, top + (contentHeight - height)));
        taken = true;
    }
    if (dx != 0 && contentWidth > width + 1) {
        const double left = prop(flick, "originX", 0);
        const double x = prop(flick, "contentX", 0);
        flick->setProperty("contentX", scrollClamp(x, dx, left, left + (contentWidth - width)));
        taken = true;
    }
    if (taken)
        QMetaObject::invokeMethod(flick, "cancelFlick");
    return taken;
}

int scrollLines()
{
    const int lines = QGuiApplication::styleHints()->wheelScrollLines();
    return lines > 0 ? lines : 3;
}

bool windowOwnsPageKey(QObject *window, int key)
{
    if (!window)
        return false;
    const QObjectList objects = window->findChildren<QObject *>();
    for (QObject *object : objects) {
        if (qstrcmp(object->metaObject()->className(), "QQuickShortcut") != 0)
            continue;
        if (!object->property("enabled").toBool())
            continue;
        const QVariant sequence = object->property("sequence");
        QKeySequence keys;
        if (sequence.type() == QVariant::String)
            keys = QKeySequence::fromString(sequence.toString());
        else if (sequence.canConvert<QKeySequence>())
            keys = sequence.value<QKeySequence>();
        if (!keys.isEmpty() && keys[0] == key)
            return true;
    }
    return false;
}

QQuickItem *deepestItem(QQuickItem *item, QPointF local)
{
    while (item) {
        QQuickItem *child = item->childAt(local.x(), local.y());
        if (!child)
            return item;
        local = child->mapFromItem(item, local);
        item = child;
    }
    return item;
}

QObject *flickUnderPointer(QQuickWindow *window)
{
    if (!window || !window->contentItem())
        return nullptr;
    const QPointF local = window->contentItem()->mapFromGlobal(QCursor::pos());
    if (!window->contentItem()->contains(local))
        return nullptr;
    for (QQuickItem *item = deepestItem(window->contentItem(), local); item; item = item->parentItem()) {
        if (plainScrollTarget(item))
            return item;
    }
    return nullptr;
}

bool scrollPage(QQuickWindow *window, int key)
{
    QObject *flick = flickUnderPointer(window);
    if (!flick)
        return false;
    stopCoasting(flick);
    const double height = prop(flick, "height", 0);
    if (height < 1)
        return false;
    const double delta = key == Qt::Key_PageUp ? -height : height;
    return moveFlick(flick, 0, delta);
}

} // namespace

ScrollInput::ScrollInput(QObject *parent)
    : QObject(parent)
{
}

QString ScrollInput::manualAnchor(const QString &title) const
{
    return ::manualAnchor(title);
}

void ScrollInput::applyWheel(QObject *flick, int pixelX, int pixelY, int angleX, int angleY)
{
    if (!flick)
        return;
    stopCoasting(flick);
    const ScrollDelta delta = scrollContentDelta(pixelX, pixelY, angleX, angleY, scrollLines());
    moveFlick(flick, delta.x, delta.y);
}

bool ScrollInput::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Wheel) {
        if (!plainScrollTarget(watched) || !canScroll(watched))
            return false;
        auto *wheel = static_cast<QWheelEvent *>(event);
        stopCoasting(watched);
        if (wheel->phase() == Qt::ScrollBegin || wheel->phase() == Qt::ScrollMomentum) {
            QMetaObject::invokeMethod(watched, "cancelFlick");
            event->accept();
            return true;
        }
        const QPoint pixels = wheel->pixelDelta();
        const QPoint angle = wheel->angleDelta();
        const ScrollDelta delta = scrollContentDelta(pixels.x(), pixels.y(), angle.x(), angle.y(), scrollLines());
        if (delta.x == 0 && delta.y == 0)
            return false;
        if (!moveFlick(watched, delta.x, delta.y))
            return false;
        event->accept();
        return true;
    }

    if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::TouchBegin) {
        if (plainScrollTarget(watched))
            stopCoasting(watched);
        return false;
    }

    if (event->type() != QEvent::KeyPress)
        return false;
    auto *key = static_cast<QKeyEvent *>(event);
    if (key->key() != Qt::Key_PageUp && key->key() != Qt::Key_PageDown)
        return false;
    if (key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        return false;

    QQuickWindow *window = qobject_cast<QQuickWindow *>(watched);
    if (window) {
        if (window->activeFocusItem() || windowOwnsPageKey(window, key->key()))
            return false;
        if (!scrollPage(window, key->key()))
            return false;
        event->accept();
        return true;
    }

    auto *item = qobject_cast<QQuickItem *>(watched);
    if (!item || !item->window())
        return false;
    if (isTextEdit(item) || windowOwnsPageKey(item->window(), key->key()))
        return false;
    if (!scrollPage(item->window(), key->key()))
        return false;
    event->accept();
    return true;
}
