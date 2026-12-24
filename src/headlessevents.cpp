#include "headlessevents.h"

#include "eventservice.h"
#include "hikvisioneventlogger.h"
#include "hikvisionevents.h"
#include "pictureindex.h"
#include "offlinerecorders.h"
#include "recordersecrets.h"
#include "overlaytext.h"

#include <QCoreApplication>
#include <QCommandLineParser>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QTimer>

#include <csignal>
#include <cstring>
#include <unistd.h>

namespace {
const int kTickMs = 5000;           // how often the loop checks for the UI, reads settings, and reports health
const int kYieldTickMs = 1000;      // while the window holds the streams, notice it closing within a second
const int kWatchdogEveryTicks = 2;  // systemd watchdog ping every two ticks (the unit allows 90 s)

QCoreApplication *g_app = nullptr;

void onSignal(int)
{
    if (g_app)
        QMetaObject::invokeMethod(g_app, "quit", Qt::QueuedConnection);
}

struct Settings {
    bool enabled = false;
    QString recorders;
    QString source = QStringLiteral("camera");
    QString kinds = QStringLiteral("motion,line,intrusion,enter,exit,face,other");
    QString targets = QStringLiteral("human,vehicle,animal,other");
    int pictures = 100;
    bool logMotion = false; // log motion reports that name no target
    bool pictureFace = false; // stills for a face report: at once, then 1 s and 3 s while it keeps reporting
    QString sourceOverrides = QStringLiteral("{}"); // where single cameras behind a recorder get their reports from
    QString pictureRules = QStringLiteral("[]"); // when one camera reports, ask another for one picture
};

Settings readSettings(const QString &configPath)
{
    Settings r;
    {
        QSettings s(configPath, QSettings::IniFormat);
        r.enabled = s.value(QStringLiteral("logDetectionEvents"), false).toBool();
        r.kinds = s.value(QStringLiteral("targetKinds"), r.kinds).toString();
        r.targets = s.value(QStringLiteral("targetTargets"), r.targets).toString();
        r.pictures = s.value(QStringLiteral("picturesPerCamera"), 100).toInt();
        r.logMotion = s.value(QStringLiteral("logUnlabelledMotion"), false).toBool();
        r.pictureFace = s.value(QStringLiteral("pictureFaceDetection"), false).toBool();
        r.pictureRules = s.value(QStringLiteral("pictureRules"), QStringLiteral("[]")).toString();
        r.sourceOverrides = s.value(QStringLiteral("targetSourceOverrides"), QStringLiteral("{}")).toString();
        r.source = s.value(QStringLiteral("targetSource"), QStringLiteral("camera")).toString();
        if (r.source != QLatin1String("camera") && r.source != QLatin1String("recorder"))
            r.source = QStringLiteral("camera");
    }
    // The settings object is gone, so migrating the ini cannot collide with it.
    r.recorders = RecorderSecrets::recordersFromConfig(configPath);
    r.recorders = OfflineRecorders::withoutOffline(r.recorders, OfflineRecorders::readNames(configPath));
    return r;
}

void writeStatus(const QString &configDir, const QString &state, HikvisionEvents &events, HikvisionEventLogger &logger)
{
    QJsonArray conns;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (const QVariant &v : events.connectionStates()) {
        const QVariantMap m = v.toMap();
        const qint64 last = m.value(QStringLiteral("lastDataMs")).toLongLong();
        const bool alive = EventService::connectionAlive(m, now);
        conns.append(QJsonObject{{QStringLiteral("ip"), m.value(QStringLiteral("ip")).toString()},
                                 {QStringLiteral("name"), m.value(QStringLiteral("name")).toString()},
                                 {QStringLiteral("open"), alive},
                                 {QStringLiteral("lastDataMs"), double(last)},
                                 {QStringLiteral("failures"), m.value(QStringLiteral("failures")).toInt()},
                                 {QStringLiteral("authFailed"), m.value(QStringLiteral("authFailed")).toBool()},
                                 {QStringLiteral("unsupported"), m.value(QStringLiteral("unsupported")).toBool()}});
    }
    QJsonObject o{{QStringLiteral("state"), state},
                  {QStringLiteral("version"), QStringLiteral(APP_VERSION)},
                  {QStringLiteral("pid"), double(::getpid())},
                  {QStringLiteral("updatedMs"), double(now)},
                  {QStringLiteral("watched"), logger.watchedCount()},
                  {QStringLiteral("connections"), conns}};
    QDir().mkpath(configDir + QStringLiteral("/logs"));
    QSaveFile f(EventService::statusPath(configDir));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
        f.commit();
    }
}
}

bool wantsHeadlessEvents(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--headless-events") == 0)
            return true;
    }
    return false;
}

int runHeadlessEvents(int argc, char *argv[])
{
    QCoreApplication::setApplicationName(QStringLiteral(APP_NAME));
    QCoreApplication::setOrganizationName(QStringLiteral(ORG_NAME));
    QCoreApplication app(argc, argv);
    g_app = &app;
    std::signal(SIGTERM, onSignal);
    std::signal(SIGINT, onSignal);

    // The same config file the UI uses (or the one named with --config / -c).
    QString configPath = QSettings().fileName();
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--config") == 0 || std::strcmp(argv[i], "-c") == 0)
            configPath = QString::fromLocal8Bit(argv[i + 1]);
    }
    const QString configDir = QDir::fromNativeSeparators(QFileInfo(configPath).absolutePath());
    qInfo() << "[Headless] KVision background detection logger, version" << APP_VERSION << "config" << configPath;

    // Held until this function returns, which is after the streams are closed below.
    QLockFile eventsLock(EventService::loggerLockPath(configDir));
    eventsLock.setStaleLockTime(0);
    if (!eventsLock.tryLock(0))
        qWarning() << "[Headless] another detection logger already holds the cameras.";
    if (!headlessMayOpenEventStreams(eventsLock.isLocked(), false))
        return 0;

    HikvisionEvents events;
    HikvisionEventLogger logger(&events);

    // The MQTT overlay text while no window is open. The window itself runs it when it is open, so the service stops it then.
    // "whenClosed" in the overlay settings says what to do: keep updating (default), remove the text, or show a "--" marker.
    OverlayText overlay;
    overlay.setConfigFile(configPath);
    QString overlayActive;      // the settings the service is currently updating with (keep), empty when it is not
    QString overlayClosedDone;  // the settings a remove or stale action was already done for, so it happens once per close

    Settings current;
    QString state = QStringLiteral("starting");
    int tick = 0;
    bool started = false;
    QByteArray lastStatusLine;
    QTimer timer;

    auto step = [&]() {
        ++tick;
        // A cmake --build replaces this file. Restart=always only helps after this process exits.
        if (EventService::executablePathWasReplaced(EventService::selfExecutableLink())) {
            qInfo() << "[Headless] this build was replaced. Leaving so the new one can start.";
            app.quit();
            return;
        }
        const Settings s = readSettings(configPath);
        const bool ui = EventService::uiIsRunning(configDir);

        // Filters are cheap and idempotent: apply them every time so a change in the UI takes effect.
        events.setAllowedKinds(s.kinds);
        events.setAllowedTargets(s.targets);
        events.setMaxPictures(s.pictures);
        events.setUnlabelledMotion(s.logMotion, false);
        events.setFacePicture(s.pictureFace);
        events.setPictureRules(s.pictureRules);

        if (!s.enabled)
            state = QStringLiteral("disabled");
        else if (ui)
            state = QStringLiteral("yielding"); // a KVision window owns the cameras' event streams right now
        else if (headlessMayOpenEventStreams(eventsLock.isLocked(), ui))
            state = QStringLiteral("logging");
        else
            state = QStringLiteral("yielding");

        // One writer at a time. While the window is open the plan is built and the streams stay closed,
        // so the handoff does not wait on the recorder's camera list. Picture-rule cameras open first.
        const bool logging = state == QLatin1String("logging");
        logger.configure(s.enabled, s.recorders, s.source, configDir, s.sourceOverrides, logging, s.pictureRules);
        current = s;

        {
            // The MQTT overlay texts (a list of entries; the older single setting is converted when read).
            const QString raw = QSettings(configPath, QSettings::IniFormat).value(QStringLiteral("overlayText"), QStringLiteral("{}")).toString();
            const QString opened = RecorderSecrets::openOverlay(raw, configPath);
            const QJsonObject o = QJsonDocument::fromJson(OverlayText::migrate(opened).toUtf8()).object();
            const QString mode = o.value(QStringLiteral("whenClosed")).toString(QStringLiteral("keep"));
            bool anyOn = false;
            for (const QJsonValue &v : o.value(QStringLiteral("entries")).toArray())
                anyOn = anyOn || v.toObject().value(QStringLiteral("enabled")).toBool();
            if (ui || !anyOn) {
                if (!overlayActive.isEmpty()) {
                    overlay.stop();
                    overlayActive.clear();
                }
                overlayClosedDone.clear();
            } else if (mode == QLatin1String("remove") || mode == QLatin1String("stale")) {
                if (overlayClosedDone != raw) {
                    overlayClosedDone = raw;
                    overlay.stop();
                    overlayActive.clear();
                    qInfo() << "[Headless] overlay text:" << (mode == QLatin1String("remove") ? "removing it" : "marking it stale") << "(window closed)";
                    if (mode == QLatin1String("remove"))
                        overlay.clearAll(raw);
                    else
                        overlay.staleAll(raw);
                }
            } else if (overlayActive != raw) {
                overlayActive = raw;
                overlayClosedDone.clear();
                qInfo() << "[Headless] overlay text: keeping it up to date (window closed)";
                overlay.apply(raw);
            }
        }

        writeStatus(configDir, state, events, logger);
        // The "Status:" line of systemctl --user status: which build is running, and what it is doing.
        const QByteArray statusLine = (QStringLiteral("STATUS=KVision ") + QStringLiteral(APP_VERSION) + QStringLiteral(" - ") + state
                                       + QStringLiteral(", watching ") + QString::number(logger.watchedCount()) + QStringLiteral(" camera(s)")).toUtf8();
        if (!started) {
            started = true;
            EventService::notifySystemd(QByteArray("READY=1\n" + statusLine).constData());
        } else if (statusLine != lastStatusLine) {
            EventService::notifySystemd(statusLine.constData());
        }
        lastStatusLine = statusLine;
        if (tick % kWatchdogEveryTicks == 0)
            EventService::notifySystemd("WATCHDOG=1");
        const int want = state == QLatin1String("yielding") ? kYieldTickMs : kTickMs;
        if (timer.interval() != want)
            timer.setInterval(want);
    };

    timer.setInterval(kTickMs);
    QObject::connect(&timer, &QTimer::timeout, &app, step);
    timer.start();
    QTimer::singleShot(0, &app, step);

    PictureIndex pictureIndex;
    pictureIndex.setConfigFile(configPath);
    pictureIndex.startScheduler();

    const int rc = app.exec();
    logger.configure(false, QString(), QString(), QString());
    writeStatus(configDir, QStringLiteral("stopped"), events, logger);
    EventService::notifySystemd("STOPPING=1");
    return rc;
}
