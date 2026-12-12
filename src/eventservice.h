#ifndef EVENTSERVICE_H
#define EVENTSERVICE_H

#include <QString>
#include <QStringList>
#include <QVariantMap>

// Shared pieces of the background (headless) detection logger: where its files live, the "UI is running"
// handover lock, and the systemd user service that keeps it alive.
namespace EventService {

// The UI holds this lock while it runs; the background logger sees it and steps aside (option A: one writer).
QString lockPath(const QString &configDir);
// The background logger holds this for its whole life. A second logger that cannot take it must not open streams.
// The window does not take this lock.
QString loggerLockPath(const QString &configDir);
// The background logger writes its health here (JSON) about every ten seconds.
QString statusPath(const QString &configDir);
// True when a KVision window process holds the lock (read-only: never takes or disturbs it).
bool uiIsRunning(const QString &configDir);

// Installs/updates and enables (on = true), or disables and stops (on = false), the systemd user service
// "kvision-events.service" that runs `kvision --headless-events`. Returns an empty string, or an error message.
QString setServiceEnabled(bool on, const QString &configPath);
// Writes the unit if needed and (re)starts the service even if it was stopped by hand. Empty string or an error.
QString restartService(const QString &configPath);
// A one-line description of the background logger for the settings page.
QString statusText(const QString &configDir);

// Whether a connection (one entry of HikvisionEvents::connectionStates()) counts as working at time `now` (ms):
// data (a heartbeat comes about every 10 s) arrived in the last two minutes, or it was only just opened.
bool connectionAlive(const QVariantMap &state, qint64 now);
// Health of the background service as seen from its status file and systemd. Returns true when all is well
// (including "standing by while KVision is open"); text says what is going on either way.
// restartable (optional) is set when restarting the service could help: it is not running, or it has hung.
bool serviceHealth(const QString &configDir, QString *text, bool *restartable = nullptr);

// Systemd readiness/watchdog pings (no-ops when not started by systemd).
void notifySystemd(const char *message);

// Linux renames a running binary and leaves " (deleted)" on the end of /proc/self/exe.
// The process is still the old build until it exits.
inline bool executablePathWasReplaced(const QString &procExe)
{
    return procExe.endsWith(QLatin1String(" (deleted)"));
}

// start or restart, without waiting for the logger to report ready. The window used to wait
// eight seconds and then kill systemctl. On a busy computer the logger is not ready by then,
// so the start was abandoned and nothing was left when the window closed.
inline QStringList backgroundServiceJobArgs(bool restart)
{
    QStringList args;
    args << (restart ? QStringLiteral("restart") : QStringLiteral("start"));
    args << QStringLiteral("--no-block");
    return args;
}

// systemd's is-active text. A service that is still coming up is not down, and must not be
// started a second time.
inline bool backgroundServiceIsStarting(const QString &state)
{
    const QString s = state.trimmed();
    return s == QLatin1String("activating") || s == QLatin1String("reloading");
}

// The raw /proc/self/exe link, including the " (deleted)" mark when this build was replaced.
QString selfExecutableLink();

}

#endif // EVENTSERVICE_H
