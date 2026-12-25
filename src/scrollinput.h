#ifndef SCROLLINPUT_H
#define SCROLLINPUT_H

#include <QObject>

// Stops a scrolling list from gliding on after the wheel. The list moves with
// the wheel and stops when the wheel stops. Page Up and Page Down move one page.
class ScrollInput : public QObject
{
    Q_OBJECT
public:
    explicit ScrollInput(QObject *parent = nullptr);

    Q_INVOKABLE QString manualAnchor(const QString &title) const;
    Q_INVOKABLE void applyWheel(QObject *flick, int pixelX, int pixelY, int angleX, int angleY);

    bool eventFilter(QObject *watched, QEvent *event) override;
};

#endif
