#include "config.h"
#include "settingsseal.h"

#include <QLoggingCategory>
#include <QSettings>

Config::Config(QObject *parent)
    : Config(QSettings().fileName(), parent)
{
}

Config::Config(const QString &fileName, QObject *parent)
    : QObject(parent),
      m_fileName(fileName)
{
    // Camera logins leave the ini before today's daily copy is made.
    prepareSettingsOnStartup(m_fileName);

    qSetMessagePattern("%{message}");
    // Info stays on. Debug stays off. Nothing on the command line changes this.
    QLoggingCategory::setFilterRules(QStringLiteral("qmlav.critical=true\n"
                                                    "qmlav.warning=true\n"
                                                    "qmlav.info=true\n"
                                                    "qmlav.debug=false"));
}
