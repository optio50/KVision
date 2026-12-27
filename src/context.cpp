#include <QRandomGenerator>
#include <QFile>
#include <QDir>
#include <QSettings>
#include <QSaveFile>
#include <QRegularExpression>
#include <QFileInfo>
#include <QCoreApplication>
#include <QProcessEnvironment>
#include <QLocale>
#include <QFileDialog>
#include <QStandardPaths>
#include <QDesktopServices>
#include <QApplication>
#include <QWidget>
#include <QDebug>
#include <cstdio>
#include <unistd.h>
#include "context.h"
#include "recordersecrets.h"
#include "settingsseal.h"

Context::Context(QObject *parent) : QObject(parent)
{
    m_instances.append(this);
}

Context::~Context()
{
    m_instances.removeOne(this);
    if (m_instances.isEmpty()) {
        for (QProcess *process : m_childProcesses) {
            if (process->state() != QProcess::NotRunning) {
                process->terminate();
                process->waitForFinished(1000);
            }
        }
        delete m_config;
        m_config = nullptr;

        if (m_watcher) {
            delete m_watcher;
            m_watcher = nullptr;
        }
    }
}

void Context::init()
{
    QCommandLineOption configOption({{"c", "config"}, "Path to the configuration file.", "config"});
    QCommandLineOption presetOption({{"p", "preset"}, "Index of the current layout.", "preset"});
    QCommandLineOption fullScreenOption({{"f", "full-screen"}, "Force full-screen mode."});
    QCommandLineOption kioskModeOption({{"k", "kiosk"}, "Enable kiosk mode functionality."});
    QCommandLineOption auxiliaryOption(QStringList("auxiliary"), "Run as an auxiliary window.");
    QCommandLineOption auxiliaryIdOption("auxiliary-id", "Auxiliary window ID.", "id");
    QCommandLineOption verboseOption("verbose", "Show detailed logs in the console (verbose logging).");
    QCommandLineOption firstRunOption("first-run", "Force first-run assistant to launch.");
    QCommandLineOption simulateErrorOption("simulate-error", "Simulate an error for testing purposes.");
    QCommandLineOption mockNewVersionOption("mock-new-version", "Simulate a new version for testing purposes.");
    QCommandLineOption removeUpscaylOption("remove-upscayl", "Remove Upscayl.");
    QCommandLineOption removePictureOption("remove-picture", "Remove natural language picture search.");
    QCommandLineOption removeOtherOption("remove-other", "Remove the Other picture detector.");
    QCommandLineOption removeYoloLiveOption("remove-yolo-live", "Remove YOLO26n live boxes.");

    parseCommandLineOptions({configOption,
                             presetOption,
                             fullScreenOption,
                             kioskModeOption,
                             auxiliaryOption,
                             auxiliaryIdOption,
                             verboseOption,
                             firstRunOption,
                             simulateErrorOption,
                             mockNewVersionOption,
                             removeUpscaylOption,
                             removePictureOption,
                             removeOtherOption,
                             removeYoloLiveOption});

    const bool removeUpscayl = m_commandLineParser.isSet(removeUpscaylOption);
    const bool removePicture = m_commandLineParser.isSet(removePictureOption);
    const bool removeOther = m_commandLineParser.isSet(removeOtherOption);
    const bool removeYoloLive = m_commandLineParser.isSet(removeYoloLiveOption);
    const int removeCount = int(removeUpscayl) + int(removePicture) + int(removeOther) + int(removeYoloLive);
    if (removeCount > 1) {
        fprintf(stderr, "Use one remove command at a time.\n");
        fflush(stderr);
        _exit(2);
    }
    if (removeCount == 1) {
        const char *flag = removeUpscayl ? "--remove-upscayl"
            : (removePicture ? "--remove-picture"
                             : (removeOther ? "--remove-other" : "--remove-yolo-live"));
        const QString script = QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(QStringLiteral("../install.sh"));
        const QByteArray path = QFile::encodeName(script);
        if (!QFileInfo(script).isExecutable()) {
            fprintf(stderr, "The installer was not found.\n");
            fflush(stderr);
            _exit(1);
        }
        execl(path.constData(), path.constData(), flag, static_cast<char *>(nullptr));
        fprintf(stderr, "The installer could not be started.\n");
        fflush(stderr);
        _exit(1);
    }

    m_isAuxiliary = m_commandLineParser.isSet(auxiliaryOption);
    m_enableLogs = m_commandLineParser.isSet(verboseOption);
    m_mockNewVersion = m_commandLineParser.isSet(mockNewVersionOption);

    if (m_isAuxiliary && m_commandLineParser.isSet(auxiliaryIdOption)) {
        m_auxiliaryId = m_commandLineParser.value(auxiliaryIdOption).toInt();
    } else {
        m_auxiliaryId = 0;
    }

    bool firstRunDetected = false;
    if (m_commandLineParser.isSet(firstRunOption)) {
        firstRunDetected = true;
    } else {
        QString configPathToCheck;
        if (m_commandLineParser.isSet(configOption)) {
            configPathToCheck = m_commandLineParser.value(configOption);
        } else {
            configPathToCheck = QSettings().fileName();
        }

        if (!QFile::exists(configPathToCheck)) {
            if (!m_commandLineParser.isSet(configOption)) {
                QSettings oldSettings(QStringLiteral("CCTV Viewer"), QStringLiteral("CCTV Viewer"));
                if (!QFile::exists(oldSettings.fileName())) {
                    firstRunDetected = true;
                }
            } else {
                firstRunDetected = true;
            }
        }
    }
    m_isFirstRun = firstRunDetected;

    // A failed copy must not leave a new file. The next start tries the copy again.
    bool migrationCopyFailed = false;
    if (m_commandLineParser.isSet(configOption)) {
        m_config = new Config(m_commandLineParser.value(configOption));
    } else {
        // Auto-migration logic from old "CCTV Viewer" settings to "KVision" settings
        QString newConfigPath = QSettings().fileName();
        QSettings oldSettings(QStringLiteral("CCTV Viewer"), QStringLiteral("CCTV Viewer"));
        QString oldConfigPath = oldSettings.fileName();

        if (!QFile::exists(newConfigPath) && QFile::exists(oldConfigPath)) {
            QFileInfo newFileInfo(newConfigPath);
            QDir().mkpath(newFileInfo.absolutePath());
            if (QFile::copy(oldConfigPath, newConfigPath)) {
                qInfo() << "Migrated configuration file from" << oldConfigPath << "to" << newConfigPath;
                // Copy thumbnails subdirectory if it exists
                QFileInfo oldFileInfo(oldConfigPath);
                QDir oldDir(oldFileInfo.absolutePath());
                if (oldDir.exists("thumbnails")) {
                    QDir oldThumbnailsDir(oldDir.filePath("thumbnails"));
                    QDir newDir(newFileInfo.absolutePath());
                    newDir.mkdir("thumbnails");
                    QDir newThumbnailsDir(newDir.filePath("thumbnails"));
                    QStringList thumbnails = oldThumbnailsDir.entryList(QDir::Files);
                    for (const QString &thumb : thumbnails) {
                        QFile::copy(oldThumbnailsDir.filePath(thumb), newThumbnailsDir.filePath(thumb));
                    }
                    qInfo() << "Migrated" << thumbnails.size() << "camera thumbnails to new location.";
                }
            } else {
                QFile::remove(newConfigPath);
                migrationCopyFailed = true;
                qWarning() << "Failed to migrate configuration file from" << oldConfigPath << "to" << newConfigPath;
            }
        }
        m_config = new Config();
    }

    // Ensure the config file exists so we can watch it.
    // Skip that when the old-file copy failed, or the empty file would make the next start skip the copy.
    QString configPath = m_config->fileName();
    QFile file(configPath);
    if (!migrationCopyFailed && !file.exists()) {
        QFileInfo fileInfo(configPath);
        QDir().mkpath(fileInfo.absolutePath());
        if (file.open(QIODevice::WriteOnly)) {
            file.close();
        }
        restrictConfigFile(configPath);
    }

    // Configure the File Watcher
    if (!m_watcher) {
        m_watcher = new QFileSystemWatcher();
        m_watcher->addPath(configPath);
        QObject::connect(m_watcher, &QFileSystemWatcher::fileChanged, [](const QString &path) {
            // Force reload settings file cache
            QSettings settings;
            settings.sync();

            // Re-add to watcher in case the file was recreated/replaced
            if (m_watcher && !m_watcher->files().contains(path)) {
                m_watcher->addPath(path);
            }

            // Emit signal on all active Context instances
            for (Context *instance : m_instances) {
                emit instance->configFileChanged();
            }
        });
    }

    if (m_commandLineParser.isSet(presetOption)) {
        m_config->setCurrentIndex(m_commandLineParser.value(presetOption).toInt());
    }
    m_config->setFullScreen(m_commandLineParser.isSet(fullScreenOption));
    m_config->setKioskMode(m_commandLineParser.isSet(kioskModeOption));
}

void Context::parseCommandLineOptions(const QList<QCommandLineOption> &options)
{
    m_commandLineParser.addHelpOption();
    m_commandLineParser.addVersionOption();

    m_commandLineParser.addOptions(options);

    QCoreApplication *app = QCoreApplication::instance();
    if (app) {
        m_commandLineParser.process(*app);
    }
}

void Context::startAuxiliaryProcess()
{
    QString exePath = QCoreApplication::applicationFilePath();
    QString mainConfigPath = m_config ? m_config->fileName() : QSettings().fileName();

    int nextId = 1;
    while (m_childIds.values().contains(nextId)) {
        nextId++;
    }

    QProcess *process = new QProcess();
    QStringList arguments;
    arguments << "-c" << mainConfigPath << "--auxiliary" << "--auxiliary-id" << QString::number(nextId);

    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), 
            [process](int exitCode, QProcess::ExitStatus exitStatus) {
        Q_UNUSED(exitCode);
        Q_UNUSED(exitStatus);
        m_childIds.remove(process);
        m_childProcesses.removeOne(process);
        process->deleteLater();
    });

    m_childIds[process] = nextId;
    m_childProcesses.append(process);
    process->setProcessChannelMode(QProcess::ForwardedChannels);
    // "same" leaves the session scale alone. 1, 1.5 and 2 are for a screen that is not the main window's.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString scale = readSetting(QString(), QStringLiteral("auxiliaryScale"), QStringLiteral("1")).toString();
    if (scale == QLatin1String("1") || scale == QLatin1String("1.5") || scale == QLatin1String("2"))
        env.insert(QStringLiteral("QT_SCALE_FACTOR"), scale);
    process->setProcessEnvironment(env);
    process->start(exePath, arguments);
}

void Context::writeSetting(const QString &category, const QString &key, const QVariant &value)
{
    QString path = m_config ? m_config->fileName() : QSettings().fileName();
    QVariant stored = value;
    if (category.isEmpty() && key == QLatin1String("overlayText")) {
        const QString sealed = RecorderSecrets::sealOverlay(value.toString(), path);
        if (sealed.isEmpty() && value.toString().contains(QStringLiteral("camPass")))
            return;
        if (!sealed.isEmpty())
            stored = sealed;
    }
    QSettings settings(path, QSettings::IniFormat);
    if (!category.isEmpty()) {
        settings.beginGroup(category);
    }
    settings.setValue(key, stored);
    if (!category.isEmpty()) {
        settings.endGroup();
    }
    settings.sync();
    restrictConfigFile(path);
}

static QString auxiliaryLayoutFilePath(int auxiliaryId)
{
    const QString configPath = Context::config() ? Context::config()->fileName() : QSettings().fileName();
    return QFileInfo(configPath).absolutePath() + QStringLiteral("/auxiliary-%1.layout").arg(auxiliaryId);
}

static bool auxiliaryLayoutUidOk(const QString &uid)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9]{1,32}$"));
    return re.match(uid).hasMatch();
}

void Context::writeAuxiliaryLayout(int auxiliaryId, int index, const QString &uid)
{
    if (auxiliaryId <= 0 || index < 0 || index > 10000 || !auxiliaryLayoutUidOk(uid))
        return;
    QSaveFile file(auxiliaryLayoutFilePath(auxiliaryId));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    const QByteArray body = QByteArrayLiteral("uid=") + uid.toLatin1()
            + QByteArrayLiteral("\nindex=") + QByteArray::number(index)
            + QByteArrayLiteral("\n");
    if (file.write(body) != body.size())
        return;
    file.commit();
}

QVariantMap Context::readAuxiliaryLayout(int auxiliaryId) const
{
    QVariantMap out;
    if (auxiliaryId <= 0)
        return out;
    QFile file(auxiliaryLayoutFilePath(auxiliaryId));
    if (!file.open(QIODevice::ReadOnly))
        return out;
    QString uid;
    int index = -1;
    const QStringList lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        if (line.startsWith(QLatin1String("uid=")))
            uid = line.mid(4).trimmed();
        else if (line.startsWith(QLatin1String("index=")))
            index = line.mid(6).trimmed().toInt();
    }
    if (!auxiliaryLayoutUidOk(uid) || index < 0 || index > 10000)
        return out;
    out.insert(QStringLiteral("uid"), uid);
    out.insert(QStringLiteral("index"), index);
    return out;
}

int Context::readAuxiliaryLayoutIndex(int auxiliaryId) const
{
    const QVariantMap saved = readAuxiliaryLayout(auxiliaryId);
    if (!saved.contains(QStringLiteral("index")))
        return -1;
    return saved.value(QStringLiteral("index")).toInt();
}

QVariant Context::readSetting(const QString &category, const QString &key, const QVariant &defaultValue) const
{
    QString path = m_config ? m_config->fileName() : QSettings().fileName();
    QSettings settings(path, QSettings::IniFormat);
    if (!category.isEmpty()) {
        settings.beginGroup(category);
    }
    QVariant val = settings.value(key, defaultValue);
    if (!category.isEmpty()) {
        settings.endGroup();
    }
    if (category.isEmpty() && key == QLatin1String("overlayText"))
        val = RecorderSecrets::openOverlay(val.toString(), path);
    
    // Coerce the returned QVariant to the same type as defaultValue
    // to prevent QML from receiving strings (e.g. "false") which are truthy in JavaScript.
    if (defaultValue.type() == QVariant::Bool) {
        return val.toBool();
    } else if (defaultValue.type() == QVariant::Int) {
        return val.toInt();
    } else if (defaultValue.type() == QVariant::Double) {
        return val.toDouble();
    }
    return val;
}

static QString getTransFileForLang(const QString &lang)
{
    Q_UNUSED(lang);
    // English is the only supported language.
    return QStringLiteral("kvision_en_US");
}

void Context::initLanguage()
{
    QSettings settings(m_config ? m_config->fileName() : QSettings().fileName(), QSettings::IniFormat);
    QString lang = settings.value("language", "system").toString();
    m_language = lang;
    
    if (m_translator) {
        QCoreApplication::removeTranslator(m_translator);
    }
    
    QString transFile = getTransFileForLang(lang);
    
    if (!transFile.isEmpty()) {
        if (!m_translator) {
            m_translator = new QTranslator(QCoreApplication::instance());
        }
        if (m_translator->load(transFile, ":/translations/")) {
            QCoreApplication::installTranslator(m_translator);
        }
    }
}

void Context::setLanguage(const QString &lang)
{
    m_language = lang;
    
    if (m_translator) {
        QCoreApplication::removeTranslator(m_translator);
    }
    
    QString transFile = getTransFileForLang(lang);
    
    if (!transFile.isEmpty()) {
        if (!m_translator) {
            m_translator = new QTranslator(QCoreApplication::instance());
        }
        if (m_translator->load(transFile, ":/translations/")) {
            QCoreApplication::installTranslator(m_translator);
        }
    }
    
    QSettings settings(m_config ? m_config->fileName() : QSettings().fileName(), QSettings::IniFormat);
    settings.setValue("language", lang);
    
    if (m_engine) {
        m_engine->retranslate();
    }
    emit languageChanged();
}

QString Context::getLanguage() const
{
    return m_language.isEmpty() ? "system" : m_language;
}

bool Context::mkpath(const QString &dirPath) const
{
    return QDir().mkpath(dirPath);
}

bool Context::dirExists(const QString &dirPath) const
{
    if (dirPath.isEmpty())
        return false;
    QFileInfo info(dirPath);
    return info.exists() && info.isDir() && info.isReadable();
}

QString Context::homePath() const
{
    return QDir::homePath();
}

QUrl Context::pathToUrl(const QString &path) const
{
    QFileInfo info(path);
    if (info.exists() && info.isDir()) {
        QString p = path;
        if (!p.endsWith('/') && !p.endsWith('\\')) {
            p += '/';
        }
        return QUrl::fromLocalFile(p);
    }
    return QUrl::fromLocalFile(path);
}

QString Context::urlToLocalFile(const QString &urlOrPath) const
{
    if (urlOrPath.isEmpty())
        return QString();

    QString p = urlOrPath.trimmed();
    if (p.startsWith(QStringLiteral("file://"), Qt::CaseInsensitive)) {
        QUrl url(p);
        if (url.isLocalFile()) {
            p = url.toLocalFile();
        } else {
            p = p.mid(7);
        }
    }
    return QDir::fromNativeSeparators(p);
}

bool Context::openLocalFolder(const QString &fileOrDirPath) const
{
    QString clean = urlToLocalFile(fileOrDirPath);
    if (clean.isEmpty())
        return false;

    QFileInfo info(clean);
    QString dirPath;
    if (info.exists() && info.isDir()) {
        dirPath = info.absoluteFilePath();
    } else if (info.exists() && info.isFile()) {
        dirPath = info.absolutePath();
    } else {
        if (!info.suffix().isEmpty()) {
            dirPath = info.absolutePath();
        } else {
            dirPath = info.absoluteFilePath();
        }
    }

    if (dirPath.isEmpty())
        return false;

    QDir dir(dirPath);
    if (!dir.exists()) {
        dir.mkpath(dirPath);
    }

    if (QDesktopServices::openUrl(QUrl::fromLocalFile(dirPath))) {
        return true;
    }
    return false;
}

bool Context::isValidPlatformPath(const QString &path) const
{
    if (path.trimmed().isEmpty())
        return false;
    // Reject Windows drive-letter paths (e.g. "C:/Users/...") on Linux/Unix
    if (path.length() >= 2 && path[0].isLetter() && path[1] == ':')
        return false;
    if (!path.startsWith('/'))
        return false;
    return true;
}

QString Context::sanitizePlatformPath(const QString &path, const QString &fallbackPath) const
{
    QString cleaned = urlToLocalFile(path);
    if (isValidPlatformPath(cleaned)) {
        return cleaned;
    }
    return fallbackPath;
}

QString Context::defaultPicturesPath() const
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (base.isEmpty()) {
        base = QDir::homePath() + QStringLiteral("/Pictures");
    }
    return QDir::fromNativeSeparators(base) + QStringLiteral("/CCTV");
}

QString Context::defaultMoviesPath() const
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (base.isEmpty()) {
        base = QDir::homePath() + QStringLiteral("/Videos");
    }
    return QDir::fromNativeSeparators(base) + QStringLiteral("/CCTV");
}

QString Context::configDirPath() const
{
    QString path = m_config ? m_config->fileName() : QSettings().fileName();
    return QDir::fromNativeSeparators(QFileInfo(path).absolutePath());
}

QString Context::selectFolder(const QString &title, const QString &initialPath) const
{
    QWidget *parent = QApplication::activeWindow();
    QString dir = QFileDialog::getExistingDirectory(
        parent,
        title,
        initialPath,
        QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks
    );
    return QDir::fromNativeSeparators(dir);
}

QString Context::selectExportConfigFile(const QString &title, const QString &initialDir) const
{
    QWidget *parent = QApplication::activeWindow();
    QString startDir = initialDir.isEmpty() ? QDir::homePath() : initialDir;
    QString defaultFile = QDir(startDir).filePath(QStringLiteral("KVision.conf"));
    QString selected = QFileDialog::getSaveFileName(
        parent,
        title,
        defaultFile,
        QStringLiteral("KVision Configuration (*.conf *.ini);;All Files (*)")
    );
    if (!selected.isEmpty()) {
        QFileInfo fi(selected);
        if (fi.suffix().isEmpty()) {
            selected += QStringLiteral(".conf");
        }
    }
    return QDir::fromNativeSeparators(selected);
}

QString Context::selectImportConfigFile(const QString &title, const QString &initialDir) const
{
    QWidget *parent = QApplication::activeWindow();
    QString startDir = initialDir.isEmpty() ? QDir::homePath() : initialDir;
    QString selected = QFileDialog::getOpenFileName(
        parent,
        title,
        startDir,
        QStringLiteral("KVision Configuration (*.conf *.ini);;All Files (*)")
    );
    return QDir::fromNativeSeparators(selected);
}

namespace {

bool replaceExportAfterSync(const QString &tempPath, const QString &dstPath)
{
    if (!QFile::exists(dstPath))
        return QFile::rename(tempPath, dstPath);
    const QString hold = dstPath + QStringLiteral(".hold");
    QFile::remove(hold);
    if (!QFile::rename(dstPath, hold))
        return false;
    if (!QFile::rename(tempPath, dstPath)) {
        QFile::rename(hold, dstPath);
        return false;
    }
    QFile::remove(hold);
    return true;
}

bool writeSafetyBackup(const QString &dstPath, const QString &bakPath)
{
    const QString part = bakPath + QStringLiteral(".part");
    if (QFile::exists(part) && !QFile::remove(part))
        return false;
    if (!QFile::copy(dstPath, part))
        return false;
    if (QFile::exists(bakPath) && !QFile::remove(bakPath)) {
        QFile::remove(part);
        return false;
    }
    if (!QFile::rename(part, bakPath))
        return false;
    return true;
}

} // namespace

bool Context::exportSettings(const QString &targetFilePath)
{
    QString dstPath = urlToLocalFile(targetFilePath);
    if (dstPath.isEmpty())
        return false;

    QString srcPath = m_config ? m_config->fileName() : QSettings().fileName();
    QFileInfo srcInfo(srcPath);
    QFileInfo dstInfo(dstPath);

    const QString recordersKey = QStringLiteral("Hikvision/recordersJson");
    if (srcInfo.exists() && dstInfo.exists() && srcInfo.canonicalFilePath() == dstInfo.canonicalFilePath()) {
        QSettings src(srcPath, QSettings::IniFormat);
        if (src.contains(recordersKey)) {
            const QString stored = src.value(recordersKey).toString();
            const QString sealed = RecorderSecrets::sealRecorders(RecorderSecrets::openRecorders(stored, srcPath), srcPath);
            if (sealed.isEmpty())
                return false;
            if (sealed != stored)
                src.setValue(recordersKey, sealed);
        }
        src.sync();
        return src.status() == QSettings::NoError;
    }

    QDir().mkpath(dstInfo.absolutePath());

    QSettings src(srcPath, QSettings::IniFormat);
    src.sync();

    // Seal before replacing the destination. A lock failure must leave the previous export in place.
    const QStringList keys = src.allKeys();
    QString sealedRecorders;
    if (src.contains(recordersKey)) {
        const QString stored = src.value(recordersKey).toString();
        sealedRecorders = RecorderSecrets::sealRecorders(RecorderSecrets::openRecorders(stored, srcPath), srcPath);
        if (sealedRecorders.isEmpty())
            return false;
    }

    // The previous export stays in place until the new file has synced.
    const QString tempPath = dstPath + QStringLiteral(".exporting");
    QFile::remove(tempPath);
    bool wrote = false;
    {
        QSettings dst(tempPath, QSettings::IniFormat);
        dst.clear();
        for (const QString &key : keys) {
            if (key == recordersKey) {
                dst.setValue(key, sealedRecorders);
                continue;
            }
            if (key.startsWith(QStringLiteral("CameraLogins")))
                continue;
            if (key == QLatin1String("overlayText")) {
                const QString sealed = RecorderSecrets::sealOverlay(src.value(key).toString(), srcPath);
                dst.setValue(key, sealed.isEmpty() ? src.value(key) : sealed);
                continue;
            }
            dst.setValue(key, src.value(key));
        }
        dst.sync();
        wrote = dst.status() == QSettings::NoError;
    }
    if (!wrote) {
        QFile::remove(tempPath);
        return false;
    }
    if (!replaceExportAfterSync(tempPath, dstPath))
        return false;
    restrictConfigFile(dstPath);
    return QFileInfo::exists(dstPath);
}

bool Context::importSettings(const QString &sourceFilePath)
{
    QString srcPath = urlToLocalFile(sourceFilePath);
    if (srcPath.isEmpty() || !QFileInfo::exists(srcPath))
        return false;

    QSettings src(srcPath, QSettings::IniFormat);
    src.sync();
    if (src.status() != QSettings::NoError)
        return false;

    const QStringList keys = src.allKeys();
    if (keys.isEmpty())
        return false;

    QString dstPath = m_config ? m_config->fileName() : QSettings().fileName();
    QFileInfo dstInfo(dstPath);
    QDir().mkpath(dstInfo.absolutePath());

    // A failed safety copy must leave the current file and the old backup alone.
    if (QFile::exists(dstPath)) {
        if (!writeSafetyBackup(dstPath, dstPath + QStringLiteral(".bak")))
            return false;
    }

    QSettings dst(dstPath, QSettings::IniFormat);
    for (const QString &key : keys) {
        // Preserve the currently open SidebarWindow geometry/visibility
        if (key.startsWith(QStringLiteral("SidebarWindow/"))) {
            continue;
        }
        QVariant val = src.value(key);
        if (key == QStringLiteral("snapshotPath")) {
            QString sanitized = sanitizePlatformPath(val.toString(), defaultPicturesPath());
            QDir().mkpath(sanitized);
            val = sanitized;
        } else if (key == QStringLiteral("videoPath")) {
            QString sanitized = sanitizePlatformPath(val.toString(), defaultMoviesPath());
            QDir().mkpath(sanitized);
            val = sanitized;
        }
        dst.setValue(key, val);
    }
    const QString recordersKey = QStringLiteral("Hikvision/recordersJson");
    if (dst.contains(recordersKey)) {
        const QString stored = dst.value(recordersKey).toString();
        const QString sealed = RecorderSecrets::sealRecorders(RecorderSecrets::openRecorders(stored, dstPath), dstPath);
        if (!sealed.isEmpty() && sealed != stored)
            dst.setValue(recordersKey, sealed);
        else if (sealed.isEmpty())
            qWarning() << "[Settings] Recorder passwords stayed in the imported settings; they will move on the next open";
    }
    dst.sync();
    migrateSettingsTree(dstPath);
    restrictConfigFile(dstPath);

    if (dst.status() != QSettings::NoError)
        return false;

    if (m_watcher && !m_watcher->files().contains(dstPath)) {
        m_watcher->addPath(dstPath);
    }

    for (Context *instance : m_instances) {
        emit instance->configFileChanged();
    }

    return true;
}

QString Context::readLocalFile(const QString &filePath) const
{
    QString path = filePath;
    if (path.startsWith("qrc:/")) {
        path = path.mid(3); // convert "qrc:/..." to ":/..."
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    return QString::fromUtf8(file.readAll());
}

#ifdef __linux__
#include <malloc.h>

static qint64 getCurrentRSS()
{
    QFile file(QStringLiteral("/proc/self/status"));
    if (file.open(QIODevice::ReadOnly)) {
        QByteArray content = file.readAll();
        file.close();
        int idx = content.indexOf("VmRSS:");
        if (idx != -1) {
            int endIdx = content.indexOf('\n', idx);
            if (endIdx != -1) {
                QByteArray line = content.mid(idx, endIdx - idx);
                int colonIdx = line.indexOf(':');
                if (colonIdx != -1) {
                    QByteArray valStr = line.mid(colonIdx + 1).trimmed();
                    int spaceIdx = valStr.indexOf(' ');
                    if (spaceIdx != -1) {
                        valStr = valStr.left(spaceIdx);
                    }
                    return valStr.toLongLong() * 1024; // convert kB to bytes
                }
            }
        }
    }
    return 0;
}
#endif

void Context::trimMemory()
{
    qint64 rssBefore = 0;
#ifdef __linux__
    rssBefore = getCurrentRSS();
#endif

    if (m_engine) {
        qDebug() << "[Context] Aggressively trimming QML component cache, singletons, and collecting JS garbage...";
        m_engine->collectGarbage();
        m_engine->trimComponentCache();
    }
#ifdef __linux__
    malloc_trim(0);
    qint64 rssAfter = getCurrentRSS();
    qint64 freedBytes = rssBefore - rssAfter;
    if (freedBytes > 0 && Context::enableLogs()) {
        fprintf(stderr, "[Memory] GC & Manual memory trim released %.2f MB to the operating system kernel.\n",
                static_cast<double>(freedBytes) / (1024.0 * 1024.0));
        fflush(stderr);
    }
#endif
}


