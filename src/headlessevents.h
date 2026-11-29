#ifndef HEADLESSEVENTS_H
#define HEADLESSEVENTS_H

#include <QString>

// `kvision --headless-events`: a small, window-less process that keeps the detection log going while the UI is
// closed. It runs no QML and no video; it reads the recorder list and detection settings from the config file,
// listens to every camera's event stream through the same HikvisionEvents/HikvisionEventLogger the UI uses, and
// steps aside (closes its connections) whenever a KVision window process is running. It also holds
// kvision-events.lock for its whole life, so a second headless process does not open those streams.
// Returns the process exit code.
int runHeadlessEvents(int argc, char *argv[]);

// True when the command line asks for the headless mode.
bool wantsHeadlessEvents(int argc, char *argv[]);

// Detection streams open only when this process holds the logger lock and no window is running.
inline bool headlessMayOpenEventStreams(bool eventsLockHeld, bool uiRunning)
{
    return eventsLockHeld && !uiRunning;
}

#endif // HEADLESSEVENTS_H
