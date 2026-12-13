#ifndef CONFIG_H
#define CONFIG_H


#include <QObject>

#include "qmlavpropertyhelpers.h"

class Config : public QObject
{
    Q_OBJECT

public:
    QMLAV_PROPERTY_CONST(QString, fileName);
    QMLAV_PROPERTY(int, currentIndex, setCurrentIndex, currentIndexChanged) = -1;
    QMLAV_PROPERTY(bool, fullScreen, setFullScreen, fullScreenChanged) = false;
    QMLAV_PROPERTY(bool, kioskMode, setKioskMode, kioskModeChanged) = false;

public:
    explicit Config(QObject *parent = nullptr);
    explicit Config(const QString &fileName, QObject *parent = nullptr);
};

#endif // CONFIG_H
