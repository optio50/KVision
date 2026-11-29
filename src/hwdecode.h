#ifndef HWDECODE_H
#define HWDECODE_H

#include <QObject>
#include <QVariantMap>

#include "hwdecode_decision.h"

// Machine-local hardware decode. The probe result is not written into a layout.
class HwDecode : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)

public:
    explicit HwDecode(QObject *parent = nullptr);

    bool available() const { return m_available; }

    // Keys to merge into one tile. Empty of hardware keys unless Auto and the probe succeeded.
    Q_INVOKABLE QVariantMap optionsFor(const QString &setting, const QVariantMap &userOptions);

    // The QML tile calls this so a reconnect uses the same rule as the test.
    Q_INVOKABLE bool hardwareRejectedForOpen(bool alreadyRejected, bool openingAgain) const
    {
        return ::hardwareRejectedForOpen(alreadyRejected, openingAgain);
    }

    // Blocks the calling thread for at most two seconds. Call it from the GUI thread.
    void probe();

signals:
    void availableChanged();

private:
    bool m_available = false;
    bool m_probed = false;
};

#endif
