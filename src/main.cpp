#include <QApplication>
#include <QStyleHints>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QtQml>
#include <QQuickWindow>
#include <QTranslator>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include "tvguidecatalog.h"
#include "youtubechannels.h"
#include "youtuberesolve.h"
#include <QSettings>
#include <QSslSocket>
#include <unistd.h>
#include <sys/types.h>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <QStandardPaths>
#include <QLatin1String>
#include <QDateTime>
#include <QTextStream>
#include <QMutex>
#include <QMutexLocker>

extern "C" {
#include <libavutil/log.h>
#include <libavformat/avformat.h>
}

#include "qmlavplayer.h"
#include "youtubempv.h"
#include "thumbnailprovider.h"
#include "context.h"
#include "stallwatch.h"
#include "playheadhold.h"
#include "hwdecode.h"
#include "recordersecrets.h"
#include "eventfilter.h"
#include "clipboard.h"
#include "singleapplication.h"
#include "singleinstance.h"
#include "windowlock.h"
#include "viewportslayoutscollectionmodel.h"
#include "hikvisionmanager.h"
#include "hikvisionprobe.h"
#include "hikvisionptzaim.h"
#include "nvrstatusmanager.h"
#include "hikvisionplayer.h"
#include "rtspaudiocompat.h"

#if QT_VERSION < QT_VERSION_CHECK(5, 14, 0)
template<typename T>
struct QmlSingletonHolder {
    static T *instance;
    static QObject *provider(QQmlEngine *, QJSEngine *) {
        QQmlEngine::setObjectOwnership(instance, QQmlEngine::CppOwnership);
        return instance;
    }
};
template<typename T>
T *QmlSingletonHolder<T>::instance = nullptr;

template<typename T>
int qmlRegisterSingletonInstance(const char *uri, int versionMajor, int versionMinor,
                                 const char *qmlName, T *instance)
{
    QmlSingletonHolder<T>::instance = instance;
    qmlRegisterSingletonType<T>(uri, versionMajor, versionMinor, qmlName,
                                &QmlSingletonHolder<T>::provider);
    return 0;
}
#endif

#include "systemstats.h"
#include "hikvisionarchiveplayer.h"
#include "hikvisionvcaoverlay.h"
#include "hikvisionisapi.h"
#include "hikvisiondownloader.h"
#include "hikvisiontalk.h"
#include "hikvisionevents.h"
#include "hikvisioneventlogger.h"
#include "hikvisionbackup.h"
#include "hikvisioncamerainfo.h"
#include "hikvisionrecordingspan.h"
#include "webbrowser.h"
#include "headlessevents.h"
#include "eventservice.h"
#include <QLockFile>
#include <memory>
#include "overlaytext.h"
#include "layoutbackups.h"
#include "hikvisionsetupcheck.h"

QFile *g_logFile = nullptr;
QMutex g_logMutex;

void initFileLogging() {
    QSettings settings(Context::config() ? Context::config()->fileName() : QSettings().fileName(), QSettings::IniFormat);
    if (settings.value("enableDiagnosticLogs", false).toBool()) {
        QString logDir = QFileInfo(settings.fileName()).absolutePath() + "/log";
        QDir().mkpath(logDir);
        QString logFilePath = logDir + "/kvision_diagnostic.log";
        QMutexLocker locker(&g_logMutex);
        if (!g_logFile) {
            g_logFile = new QFile(logFilePath);
            if (g_logFile->open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
                QTextStream out(g_logFile);
                out << "\n=== KVision Log Started at " << QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss") << " ===\n";
            } else {
                delete g_logFile;
                g_logFile = nullptr;
            }
        }
    }
}

const char *formatContextUrl(void *ptr)
{
    if (!ptr)
        return nullptr;
    const AVClass *cls = *static_cast<const AVClass *const *>(ptr);
    if (!cls || !cls->class_name || std::strcmp(cls->class_name, "AVFormatContext") != 0)
        return nullptr;
    return static_cast<AVFormatContext *>(ptr)->url;
}

void custom_ffmpeg_log_callback(void* ptr, int level, const char* fmt, va_list vl)
{
    // A recorder announced AAC with a payload id that does not match its fmtp line.
    // One bad packet is ignored. A camera that keeps failing is offered the repair once.
    // The callback may be off the window thread.
    // The demuxer context carries the camera address. The password in that address is not kept.
    if (fmt && std::strstr(fmt, "Error parsing AU headers") != nullptr)
        RtspAudioCompat::noteAuHeaderError(formatContextUrl(ptr));
    bool diagnosticLogsEnabled = Context::enableLogs() || (g_logFile != nullptr);
    if (!diagnosticLogsEnabled || level > AV_LOG_WARNING) {
        return;
    }

    char message[1024];
    vsnprintf(message, sizeof(message), fmt, vl);
    QString msg = QString::fromUtf8(message).trimmed();
    if (msg.isEmpty()) return;

    if (msg.contains("PPS id out of range") ||
        msg.contains("non-existing PPS 0 referenced") ||
        msg.contains("no frame!") ||
        msg.contains("Skipping invalid undecodable NALU") ||
        msg.contains("reference picture missing during") ||
        msg.contains("missing picture in access unit") ||
        msg.contains("Could not find ref with POC") ||
        msg.contains("Error constructing the frame RPS") ||
        msg.contains("cabac_init_idc 32 overflow") ||
        msg.contains("Missing reference picture") ||
        msg.contains("Failed reading RTSP data: Immediate exit requested") ||
        msg.contains("top block unavailable for requested intra mode") ||
        msg.contains("error while decoding MB")) {
        return;
    }

    if (g_logFile) {
        QMutexLocker locker(&g_logMutex);
        if (g_logFile->isOpen()) {
            QTextStream out(g_logFile);
            out << QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz ") << "[FFmpeg] " << msg << "\n";
            out.flush();
        }
    } else {
        fprintf(stderr, "[FFmpeg] %s\n", qPrintable(msg));
    }
}

extern bool g_qmlav_enable_logs;

void customMessageHandler(QtMsgType type, const QMessageLogContext &context, const QString &msg)
{
    Q_UNUSED(context);
    bool diagnosticLogsEnabled = Context::enableLogs() || (g_logFile != nullptr);
    if (!diagnosticLogsEnabled) {
        if (type == QtDebugMsg || type == QtInfoMsg) {
            return;
        }
        if (type == QtWarningMsg) {
            const bool qmlHardError = msg.contains("is not a type")
                || msg.contains("Cannot assign") || msg.contains("is not defined")
                || msg.contains("non-existent property") || msg.contains("Unable to assign");
            if (qmlHardError) {
                // Let hard QML errors fall through so engine failure reasons reach stderr
            } else if (msg.contains("qrc:/") || msg.contains(".qml") || msg.contains("TypeError") ||
                msg.contains("QmlAVDecoder") || msg.contains("Unable send packet to decoder") ||
                msg.contains("Unable to read decoded frame") || msg.contains("Unable to open input file")) {
                return;
            }
        }
    } else {
        if (type == QtDebugMsg) {
            if (msg.contains("setVideoSurface old:") || msg.contains("QmlAVPlayer_QML") || msg.contains("QmlAVPlayer::bytesRead")) {
                return;
            }
        }
        if (type == QtWarningMsg) {
            if (msg.contains("Qml Binding:") || msg.contains("QmlAVDecoder") || msg.contains("Unable send packet to decoder") || msg.contains("TypeError")) {
                return;
            }
        }
    }

    QByteArray localMsg = msg.toLocal8Bit();
    QString levelStr;
    switch (type) {
    case QtDebugMsg:
        levelStr = "Debug";
        fprintf(stderr, "%s\n", localMsg.constData());
        break;
    case QtInfoMsg:
        levelStr = "Info";
        fprintf(stderr, "%s\n", localMsg.constData());
        break;
    case QtWarningMsg:
        levelStr = "Warning";
        fprintf(stderr, "Warning: %s\n", localMsg.constData());
        break;
    case QtCriticalMsg:
        levelStr = "Critical";
        fprintf(stderr, "Critical: %s\n", localMsg.constData());
        break;
    case QtFatalMsg:
        levelStr = "Fatal";
        fprintf(stderr, "Fatal: %s\n", localMsg.constData());
        break;
    }

    if (g_logFile) {
        QMutexLocker locker(&g_logMutex);
        if (g_logFile->isOpen()) {
            QTextStream out(g_logFile);
            out << QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz ") << levelStr << ": " << msg << "\n";
            out.flush();
        }
    }

    if (type == QtFatalMsg) {
        abort();
    }
}

void registerQmlTypes()
{
    qmlRegisterSingletonType<Context>("CCTV_Viewer.Core", 1, 0, "Context",
                                      []([[maybe_unused]] QQmlEngine *engine,
                                         [[maybe_unused]] QJSEngine *scriptEngine) -> QObject * {
        return new Context();
    });
    qmlRegisterSingletonType<StallWatch>("CCTV_Viewer.Core", 1, 0, "StallWatch",
                                         []([[maybe_unused]] QQmlEngine *engine,
                                            [[maybe_unused]] QJSEngine *scriptEngine) -> QObject * {
        return new StallWatch();
    });
    qmlRegisterSingletonType<PlayheadHold>("CCTV_Viewer.Core", 1, 0, "PlayheadHold",
                                           []([[maybe_unused]] QQmlEngine *engine,
                                              [[maybe_unused]] QJSEngine *scriptEngine) -> QObject * {
        return new PlayheadHold();
    });
    qmlRegisterSingletonType<RecorderSecrets>("CCTV_Viewer.Core", 1, 0, "RecorderSecrets",
                                              []([[maybe_unused]] QQmlEngine *engine,
                                                 [[maybe_unused]] QJSEngine *scriptEngine) -> QObject * {
        return new RecorderSecrets();
    });
    qmlRegisterSingletonType<Clipboard>("CCTV_Viewer.Utils", 1, 0, "Clipboard",
                                                []([[maybe_unused]] QQmlEngine *engine,
                                                   [[maybe_unused]] QJSEngine *scriptEngine) -> QObject * {
                                                      return new Clipboard();
                                                  });

    qmlRegisterType<HikvisionPlayer>("CCTV_Viewer.Hikvision", 1, 0, "HikvisionPlayer");
    qmlRegisterType<HikvisionArchivePlayer>("CCTV_Viewer.Hikvision", 1, 0, "HikvisionArchivePlayer");
    qmlRegisterType<HikvisionVcaOverlay>("CCTV_Viewer.Hikvision", 1, 0, "HikvisionVcaOverlay");
    qmlRegisterType<HikvisionDownloader>("CCTV_Viewer.Hikvision", 1, 0, "HikvisionDownloader");

    qmlRegisterSingletonType<HikvisionISAPI>("CCTV_Viewer.Hikvision", 1, 0, "HikvisionISAPI",
                                             []([[maybe_unused]] QQmlEngine *engine,
                                                [[maybe_unused]] QJSEngine *scriptEngine) -> QObject * {
        return new HikvisionISAPI();
    });
    qmlRegisterSingletonType<RtspAudioCompat>("CCTV_Viewer.Hikvision", 1, 0, "RtspAudioCompat",
                                              []([[maybe_unused]] QQmlEngine *engine,
                                                 [[maybe_unused]] QJSEngine *scriptEngine) -> QObject * {
        return new RtspAudioCompat();
    });

    qmlRegisterType<QmlAVPlayer>("CCTV_Viewer.Multimedia", 1, 0, "QmlAVPlayer");
    qmlRegisterType<YoutubeMpvItem>("CCTV_Viewer.Multimedia", 1, 0, "YoutubeMpv");
    qmlRegisterType<ViewportsLayoutItem>("CCTV_Viewer.Models", 1, 0, "ViewportsLayoutItem");
    qmlRegisterType<ViewportsLayoutModel>("CCTV_Viewer.Models", 1, 0, "ViewportsLayoutModel");
    qmlRegisterType<ViewportsLayoutsCollectionModel>("CCTV_Viewer.Models", 1, 0, "ViewportsLayoutsCollectionModel");

    qmlRegisterType<EventFilter>("CCTV_Viewer.Utils", 1, 0, "EventFilter");

    qmlRegisterSingletonType<SystemStats>("CCTV_Viewer.Core", 1, 0, "SystemStats",
                                          []([[maybe_unused]] QQmlEngine *engine,
                                             [[maybe_unused]] QJSEngine *scriptEngine) -> QObject * {
        return new SystemStats();
    });
}

int countAuxiliaryProcesses()
{
    qint64 selfPid = getpid();
    uid_t myUid = getuid();
    QString selfExe = QFile::symLinkTarget(QString("/proc/%1/exe").arg(selfPid));

    int count = 0;
    QDir procDir("/proc");
    QStringList entries = procDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
        bool ok = false;
        qint64 pid = entry.toLongLong(&ok);
        if (!ok || pid == selfPid) continue;

        // Check UID
        QFile statusFile(QString("/proc/%1/status").arg(pid));
        uid_t procUid = -1;
        if (statusFile.open(QIODevice::ReadOnly)) {
            QByteArray content = statusFile.readAll();
            statusFile.close();
            int uidIdx = content.indexOf("Uid:");
            if (uidIdx != -1) {
                int lineEnd = content.indexOf('\n', uidIdx);
                QByteArray line = content.mid(uidIdx, lineEnd - uidIdx);
                QList<QByteArray> parts = line.split('\t');
                for (const QByteArray &p : parts) {
                    bool numOk = false;
                    uint val = p.trimmed().toUInt(&numOk);
                    if (numOk) {
                        procUid = val;
                        break;
                    }
                }
                if (procUid == -1) {
                    QList<QByteArray> partsSpace = line.split(' ');
                    for (const QByteArray &p : partsSpace) {
                        bool numOk = false;
                        uint val = p.trimmed().toUInt(&numOk);
                        if (numOk) {
                            procUid = val;
                            break;
                        }
                    }
                }
            }
        }
        if (procUid != myUid) continue;

        // Check executable path
        QString exePath = QFile::symLinkTarget(QString("/proc/%1/exe").arg(pid));
        if (exePath.isEmpty() || exePath != selfExe) {
            continue;
        }

        // Check cmdline
        QFile cmdFile(QString("/proc/%1/cmdline").arg(pid));
        if (cmdFile.open(QIODevice::ReadOnly)) {
            QByteArray cmdline = cmdFile.readAll();
            cmdFile.close();
            QList<QByteArray> args = cmdline.split('\0');
            bool isAux = false;
            for (const QByteArray &arg : args) {
                if (arg == "--auxiliary") {
                    isAux = true;
                    break;
                }
            }
            if (isAux) {
                count++;
            }
        }
    }
    return count;
}

// Fontconfig reads its config with the process's current directory. A launch from a folder that has
// since been deleted makes that read fail, and fontconfig reports the failure as "out of memory".
// The shell has already printed its own getcwd line by then; this puts the process somewhere real.
static void ensureWorkingDirectory()
{
    char buf[PATH_MAX];
    if (::getcwd(buf, sizeof(buf)) != nullptr)
        return;
    const char *home = std::getenv("HOME");
    if (home && *home && ::chdir(home) == 0)
        return;
    if (::chdir("/") != 0)
        return;
}

int main(int argc, char *argv[])
{
    ensureWorkingDirectory();
    // Background detection logger: no window, no QML, no video. Handled before anything else is set up.
    if (wantsHeadlessEvents(argc, argv))
        return runHeadlessEvents(argc, argv);

    qInstallMessageHandler(customMessageHandler);
    av_log_set_callback(custom_ffmpeg_log_callback);
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
#endif
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);

#if defined(APP_NAME)
    QCoreApplication::setApplicationName(QLatin1String(APP_NAME));
#endif
#if defined(APP_VERSION)
    QCoreApplication::setApplicationVersion(QLatin1String(APP_VERSION));
#endif
#if defined(ORG_NAME)
    QCoreApplication::setOrganizationName(QLatin1String(ORG_NAME));
#endif
#if defined(ORG_DOMAIN)
    QCoreApplication::setOrganizationDomain(QLatin1String(ORG_DOMAIN));
#endif
    QApplication::setDesktopFileName(QStringLiteral("kvision"));

    registerQmlTypes();

    QApplication app(argc, argv);
    // The camera SDK loads OpenSSL 1.1. Qt was built with OpenSSL 3 and, once
    // both are in the process, may bind the older one. That choice is then
    // stuck, and every guide request fails. Bind Qt's OpenSSL before the SDK starts.
    QSslSocket::supportsSsl();
    // A menu row learns the pointer is on it only while hover effects are on.
    // MATE's Qt theme turns them off, so a submenu stayed closed until the row
    // was clicked. This program is used with a mouse.
    app.styleHints()->setUseHoverEffects(true);
    app.setFont(QFont("DejaVu Sans Condensed"));
    app.setDesktopFileName(QStringLiteral("kvision"));

    QIcon appIcon;
    appIcon.addFile(QStringLiteral(":/images/kvision.ico"));
    appIcon.addFile(QStringLiteral(":/images/128.png"), QSize(128, 128));
    appIcon.addFile(QStringLiteral(":/images/256.png"), QSize(256, 256));
    appIcon.addFile(QStringLiteral(":/images/512.png"), QSize(512, 512));
    app.setWindowIcon(appIcon);

    const QString instanceConfig = startupConfigPath(app.arguments(),
                                                     QStandardPaths::writableLocation(QStandardPaths::ConfigLocation),
                                                     QCoreApplication::organizationName(),
                                                     QCoreApplication::applicationName());
    SingleApplication singleApp;
    singleApp.setConfigPath(instanceConfig);
    const bool auxiliary = app.arguments().contains(QStringLiteral("--auxiliary"));
    const bool headless = app.arguments().contains(QStringLiteral("--headless-events"));
    // A live window still holds its socket. That start shows the warning below and does not sit on the life lock.
    if (!auxiliary && !headless)
        singleApp.probe();
    if (singleApp.isRunning()) {
        Context::init();
        initFileLogging();
        g_qmlav_enable_logs = Context::enableLogs();
        qInfo() << "KVision version:" << APP_VERSION;
        Context::initLanguage();
        QQmlApplicationEngine engine;
        Context::setEngine(&engine);
        auto *hikvisionManager = new HikvisionManager();
        qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "HikvisionManager", hikvisionManager);
        engine.addImportPath(":/src/imports");
        const QUrl url(QStringLiteral("qrc:/src/SingleInstanceWarning.qml"));
        QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &app, [url](QObject *obj, const QUrl &objUrl) {
            if (!obj && url == objUrl)
                QCoreApplication::exit(-1);
        }, Qt::QueuedConnection);
        engine.load(url);
        return app.exec();
    }

    // The socket is free. A window that is still shutting down may still hold the settings file.
    // Wait until that process is gone before opening the file. A dead process does not block.
    QLockFile *lifeLock = nullptr;
    if (!auxiliary && !headless) {
        lifeLock = new QLockFile(QFileInfo(instanceConfig).absolutePath() + QStringLiteral("/kvision-window.lock")); // kept for the life of the process
        lifeLock->setStaleLockTime(0);
        if (!lifeLock->tryLock(0)) {
            qWarning() << "[Startup] waiting for the previous KVision window to finish.";
            lifeLock->lock();
        }
    }
    if (!windowMayOpenSettings(lifeLock && lifeLock->isLocked(), true, auxiliary, headless)) {
        qWarning() << "[Startup] the previous KVision window still holds the settings lock.";
        return 1;
    }

    Context::init();
    initFileLogging();
    g_qmlav_enable_logs = Context::enableLogs();
    qInfo() << "KVision version:" << APP_VERSION;
    Context::initLanguage();

    if (Context::isAuxiliary()) {
        QString configPath = Context::config() ? Context::config()->fileName() : QSettings().fileName();
        QSettings settings(configPath, QSettings::IniFormat);
        int limit = settings.value("auxiliaryLimit", 1).toInt();
        if (limit < 0) limit = 0;
        if (limit > 3) limit = 3;

        int activeAuxCount = countAuxiliaryProcesses();
        fprintf(stderr, "[Limit Check] Auxiliary process starting (PID: %lld). Active aux windows: %d, Limit: %d\n", 
                (long long)getpid(), activeAuxCount, limit);
        fflush(stderr);

        if (activeAuxCount >= limit) {
            fprintf(stderr, "[Limit Check] Limit reached! Loading warning popup...\n");
            fflush(stderr);
            QQmlApplicationEngine engine;
            Context::setEngine(&engine);
            engine.addImportPath(":/src/imports");
            const QUrl url(QStringLiteral("qrc:/src/AuxiliaryLimitWarning.qml"));
            QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &app, [url](QObject *obj, const QUrl &objUrl) {
                if (!obj && url == objUrl) {
                    fprintf(stderr, "[Limit Check] Failed to load AuxiliaryLimitWarning.qml from resources!\n");
                    fflush(stderr);
                    QCoreApplication::exit(-1);
                }
            }, Qt::QueuedConnection);
            engine.load(url);
            return app.exec();
        }
    }

    // Single-instance mode off: this lock is not needed, so a second window can start.
    // Otherwise the lock stays held until this process is gone, and the socket starts listening now.
    if (lifeLock) {
        if (!readSingleApplication(instanceConfig)) {
            lifeLock->unlock();
            delete lifeLock;
            lifeLock = nullptr;
        } else {
            singleApp.listen();
        }
    }

    // While this window process runs it holds a lock file, so the background detection logger (if it is
    // running) sees it and steps aside: only one of them holds a camera's event stream at a time.
    std::unique_ptr<QLockFile> uiLock;
    if (!Context::isAuxiliary()) {
        const QString cfg = Context::config() ? Context::config()->fileName() : QSettings().fileName();
        uiLock.reset(new QLockFile(EventService::lockPath(QFileInfo(cfg).absolutePath())));
        uiLock->setStaleLockTime(0); // a lock is stale as soon as its process is gone
        if (!uiLock->tryLock(0)) {
            qWarning() << "[Events] waiting for the event-stream lock.";
            uiLock->lock();
        }
    }
    if (!windowMayOpenEventStreams(uiLock && uiLock->isLocked(), Context::isAuxiliary())) {
        qWarning() << "[Events] could not take the event-stream lock.";
        return 1;
    }

    QQmlApplicationEngine engine;
    Context::setEngine(&engine);
    engine.rootContext()->setContextProperty("SingleApplication", &singleApp);

    auto *hikvisionManager = new HikvisionManager();
    qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "HikvisionManager", hikvisionManager);
    qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "HikvisionProbe", new HikvisionProbe(&app));
    qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "HikvisionPtzAim", new HikvisionPtzAim(&app));

    auto *hikvisionTalk = new HikvisionTalk(
        [hikvisionManager](const QString &ip, int port, const QString &user, const QString &pass) -> LONG {
            return hikvisionManager->getSession(ip, port, user, pass);
        });
    qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "HikvisionTalk", hikvisionTalk);

    auto *hikvisionEvents = new HikvisionEvents();
    qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "HikvisionEvents", hikvisionEvents);

    auto *webBrowser = new WebBrowser();
    qmlRegisterSingletonInstance("CCTV_Viewer.Utils", 1, 0, "WebBrowser", webBrowser);

    auto *hikvisionRecordingSpan = new HikvisionRecordingSpan();
    qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "HikvisionRecordingSpan", hikvisionRecordingSpan);

    auto *hikvisionCameraInfo = new HikvisionCameraInfo();
    qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "HikvisionCameraInfo", hikvisionCameraInfo);

    auto *hikvisionBackup = new HikvisionBackup();
    qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "HikvisionBackup", hikvisionBackup);

    auto *hikvisionEventLogger = new HikvisionEventLogger(hikvisionEvents);
    qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "HikvisionEventLogger", hikvisionEventLogger);

    {
        const QString cfgFile = Context::config() ? Context::config()->fileName() : QSettings().fileName();
        qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "LayoutBackups",
                                     new LayoutBackups(QFileInfo(cfgFile).absolutePath()));
        qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "YouTubeChannels",
                                     new YouTubeChannels(cfgFile));
    }

    qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "YouTubeResolve",
                                 new YouTubeResolve());

    qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "TvGuideCatalog",
                                 new TvGuideCatalog());

    auto *overlayText = new OverlayText();
    qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "OverlayText", overlayText);

    auto *hikvisionSetupCheck = new HikvisionSetupCheck();
    hikvisionSetupCheck->setEvents(hikvisionEvents);
    qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "HikvisionSetupCheck", hikvisionSetupCheck);

    auto *nvrStatusManager = new NvrStatusManager();
    qmlRegisterSingletonInstance("CCTV_Viewer.Hikvision", 1, 0, "NvrStatusManager", nvrStatusManager);

    // Thumbnail provider for camera previews
    auto *thumbnailProvider = new ThumbnailProvider();
    qmlRegisterSingletonInstance("CCTV_Viewer.Utils", 1, 0, "ThumbnailProvider", thumbnailProvider);
    engine.addImageProvider(QStringLiteral("thumbnail"), new ThumbnailImageProvider(thumbnailProvider));

    // Probe before the first live tile. Off skips it. A stuck driver is abandoned after two seconds.
    auto *hwDecode = new HwDecode();
    QString hardwareDecode = QStringLiteral("auto");
    if (Context::config()) {
        QSettings hwSettings(Context::config()->fileName(), QSettings::IniFormat);
        hardwareDecode = hwSettings.value(QStringLiteral("hardwareDecode"), QStringLiteral("auto")).toString();
    }
    if (hardwareDecode == QLatin1String("auto"))
        hwDecode->probe();
    else
        fprintf(stderr, "Hardware decode: off\n");
        fflush(stderr);
    qmlRegisterSingletonInstance("CCTV_Viewer.Core", 1, 0, "HwDecode", hwDecode);

    engine.addImportPath(":/src/imports");
    const QUrl url(QStringLiteral("qrc:/src/RootWindow.qml"));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &app, [url](QObject *obj, const QUrl &objUrl) {
        if (!obj && url == objUrl)
            QCoreApplication::exit(-1);
    }, Qt::QueuedConnection);
    engine.load(url);

    // NOTE: Debug
    // Testing Right-to-left User Interfaces...
    // (This code must be removed!!!)
//    QGuiApplication::setLayoutDirection(Qt::RightToLeft);

    return app.exec();
}
