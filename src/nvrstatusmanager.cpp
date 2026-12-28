#include "nvrstatusmanager.h"
#include "nvrstatusschedule.h"
#include "hikvisionmanager.h"
#include "context.h"
#include "offlinerecorders.h"
#include "recordersecrets.h"
#include "statuslogin.h"
#include <QSettings>
#include <QDebug>
#include <QCoreApplication>
#include <QDateTime>
#include <QLocale>

NvrStatusManager* NvrStatusManager::m_instance = nullptr;

NvrStatusManager::NvrStatusManager(QObject *parent)
    : QObject(parent)
{
    m_instance = this;
    loadSettings();

    // The next wait is chosen when a check finishes. A clean result waits five
    // minutes. An error waits 15 seconds twice, then longer, up to five minutes.
    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    // Same check as Check now. A connection that succeeds turns the red button off.
    connect(m_timer, &QTimer::timeout, this, [this]() { startCheck(true); });

    // Run first check after a short delay (e.g., 5 seconds) to allow initial sessions to settle
    QTimer::singleShot(5000, this, [this]() {
        if (m_monitoringEnabled && hasConfiguredRecorders()) {
            startCheck();
        }
    });
}

NvrStatusManager::~NvrStatusManager()
{
    if (m_timer) {
        m_timer->stop();
    }
    m_instance = nullptr;
}

NvrStatusManager* NvrStatusManager::instance()
{
    return m_instance;
}

bool NvrStatusManager::hasConfiguredRecorders() const
{
    if (QCoreApplication::arguments().contains("--simulate-error")) {
        return true;
    }
    QString path = Context::config() ? Context::config()->fileName() : QSettings().fileName();
    QSettings settings(path, QSettings::IniFormat);
    QString jsonStr = settings.value("Hikvision/recordersJson", "[]").toString();
    QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
    return !doc.array().isEmpty();
}

void NvrStatusManager::setMonitoringEnabled(bool val)
{
    if (m_monitoringEnabled != val) {
        m_monitoringEnabled = val;
        emit monitoringEnabledChanged();
        saveSettings();
        onRecordersChanged();
    }
}

void NvrStatusManager::setCheckOffline(bool val)
{
    if (m_checkOffline != val) {
        m_checkOffline = val;
        emit checkOfflineChanged();
        saveSettings();
        startCheck();
    }
}

void NvrStatusManager::setCheckCpu(bool val)
{
    if (m_checkCpu != val) {
        m_checkCpu = val;
        emit checkCpuChanged();
        saveSettings();
        startCheck();
    }
}

void NvrStatusManager::setCheckHw(bool val)
{
    if (m_checkHw != val) {
        m_checkHw = val;
        emit checkHwChanged();
        saveSettings();
        startCheck();
    }
}

void NvrStatusManager::setCheckHdd(bool val)
{
    if (m_checkHdd != val) {
        m_checkHdd = val;
        emit checkHddChanged();
        saveSettings();
        startCheck();
    }
}

void NvrStatusManager::setCheckUnformatted(bool val)
{
    if (m_checkUnformatted != val) {
        m_checkUnformatted = val;
        emit checkUnformattedChanged();
        saveSettings();
        startCheck();
    }
}

void NvrStatusManager::setCheckFull(bool val)
{
    if (m_checkFull != val) {
        m_checkFull = val;
        emit checkFullChanged();
        saveSettings();
        startCheck();
    }
}

void NvrStatusManager::checkNow()
{
    startCheck(true);
}

void NvrStatusManager::onRecordersChanged()
{
    refreshOffline();
    emit hasConfiguredRecordersChanged();

    if (!hasConfiguredRecorders() || !m_monitoringEnabled) {
        m_timer->stop();
        m_errorStreak = 0;
        m_rawErrors.clear();
        m_rawCheckedRecorders.clear();
        m_errors.clear();
        emit errorsChanged();
        m_checkedRecorders.clear();
        emit checkedRecordersChanged();
        if (m_hasErrors) {
            m_hasErrors = false;
            emit hasErrorsChanged();
        }
    } else {
        startCheck();
    }
}

void NvrStatusManager::startCheck(bool userRetry)
{
    if (m_isChecking) return;
    if (!m_monitoringEnabled || !hasConfiguredRecorders()) {
        m_timer->stop();
        m_errorStreak = 0;
        m_rawErrors.clear();
        m_rawCheckedRecorders.clear();
        m_errors.clear();
        emit errorsChanged();
        m_checkedRecorders.clear();
        emit checkedRecordersChanged();
        if (m_hasErrors) {
            m_hasErrors = false;
            emit hasErrorsChanged();
        }
        return;
    }

    m_timer->stop();
    m_isChecking = true;
    emit isCheckingChanged();

    // Read latest recorders Json from local config. Passwords live beside the ini.
    QString path = Context::config() ? Context::config()->fileName() : QSettings().fileName();
    QSettings settings(path, QSettings::IniFormat);
    QString jsonStr = RecorderSecrets::openRecorders(settings.value("Hikvision/recordersJson", "[]").toString(), path);
    QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
    QJsonArray recorders = doc.array();

    QVariantMap configs;
    configs["checkOffline"] = m_checkOffline;
    configs["checkCpu"] = m_checkCpu;
    configs["checkHw"] = m_checkHw;
    configs["checkHdd"] = m_checkHdd;
    configs["checkUnformatted"] = m_checkUnformatted;
    configs["checkFull"] = m_checkFull;
    configs["offline"] = QStringList(m_mutedRecorders.begin(), m_mutedRecorders.end());
    configs["userRetry"] = userRetry;

    QThread *thread = new QThread();
    NvrStatusWorker *worker = new NvrStatusWorker(recorders, configs);
    worker->moveToThread(thread);

    connect(thread, &QThread::started, worker, &NvrStatusWorker::run);
    connect(worker, &NvrStatusWorker::finished, this, &NvrStatusManager::onCheckFinished);
    connect(worker, &NvrStatusWorker::finished, thread, &QThread::quit);
    connect(worker, &NvrStatusWorker::finished, worker, &QObject::deleteLater);
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);

    thread->start();
}

void NvrStatusManager::onCheckFinished(const QVariantList &errors, const QVariantList &checkedRecorders)
{
    m_isChecking = false;
    emit isCheckingChanged();

    m_rawErrors = errors;
    m_rawCheckedRecorders = checkedRecorders;

    applyMuting();
    if (m_hasErrors)
        ++m_errorStreak;
    else
        m_errorStreak = 0;
    scheduleNextCheck();

    qDebug() << "[NvrStatusManager] Checked NVRs. Error count (raw/filtered):" << m_rawErrors.size() << "/" << m_errors.size()
             << "Checked count:" << m_checkedRecorders.size();
}

void NvrStatusManager::scheduleNextCheck()
{
    if (!m_monitoringEnabled || !hasConfiguredRecorders()) {
        m_timer->stop();
        return;
    }
    m_timer->start(nvrStatusNextWaitMs(m_errorStreak));
}

void NvrStatusManager::applyMuting()
{
    QVariantList filteredCheckedRecorders;
    QVariantList filteredErrors;

    for (const QVariant &v : m_rawCheckedRecorders) {
        QVariantMap rec = v.toMap();
        QString name = rec.value("name").toString();
        bool isMuted = m_mutedRecorders.contains(name);
        rec["muted"] = isMuted;
        rec["offline"] = isMuted;
        if (isMuted) {
            rec["hasError"] = false;
            rec["errors"] = QVariantList();
        }

        filteredCheckedRecorders.append(rec);
    }

    for (const QVariant &v : m_rawErrors) {
        QVariantMap err = v.toMap();
        QString recName = err.value("recorderName").toString();
        if (!m_mutedRecorders.contains(recName)) {
            filteredErrors.append(err);
        }
    }

    bool errorsChangedFlag = (m_errors != filteredErrors);
    m_errors = filteredErrors;

    bool checkedChangedFlag = (m_checkedRecorders != filteredCheckedRecorders);
    m_checkedRecorders = filteredCheckedRecorders;

    bool hadErrors = m_hasErrors;
    m_hasErrors = !m_errors.isEmpty();

    if (errorsChangedFlag) {
        emit errorsChanged();
    }
    if (checkedChangedFlag) {
        emit checkedRecordersChanged();
    }
    if (hadErrors != m_hasErrors) {
        emit hasErrorsChanged();
    }
}

bool NvrStatusManager::isRecorderMuted(const QString &name) const
{
    return m_mutedRecorders.contains(name);
}

void NvrStatusManager::setRecorderMuted(const QString &name, bool muted)
{
    if (muted) {
        m_mutedRecorders.insert(name);
    } else {
        m_mutedRecorders.remove(name);
    }
    saveSettings();
    qInfo() << "[Offline] recorder" << name << (muted ? "set offline: KVision stops connecting to its cameras"
                                                        : "back online: KVision connects to its cameras again");
    refreshOffline();
    startCheck();
    applyMuting();
}

void NvrStatusManager::refreshOffline()
{
    QString path = Context::config() ? Context::config()->fileName() : QSettings().fileName();
    QSettings settings(path, QSettings::IniFormat);
    const QString json = settings.value("Hikvision/recordersJson", "[]").toString();
    const QSet<QString> hosts = OfflineRecorders::offlineHosts(json, m_mutedRecorders);
    if (hosts == m_offlineHosts && m_offlineRevision > 0)
        return;
    m_offlineHosts = hosts;
    ++m_offlineRevision;
    emit offlineChanged();
}

bool NvrStatusManager::isAddressOffline(const QString &address) const
{
    return m_offlineHosts.contains(OfflineRecorders::hostOf(address));
}

QString NvrStatusManager::withoutOfflineRecorders(const QString &recordersJson) const
{
    return OfflineRecorders::withoutOffline(recordersJson, m_mutedRecorders);
}

void NvrStatusManager::loadSettings()
{
    QString path = Context::config() ? Context::config()->fileName() : QSettings().fileName();
    QSettings settings(path, QSettings::IniFormat);
    settings.beginGroup("NvrMonitoring");
    m_monitoringEnabled = settings.value("enabled", true).toBool();
    m_checkOffline = settings.value("checkOffline", true).toBool();
    m_checkCpu = settings.value("checkCpu", true).toBool();
    m_checkHw = settings.value("checkHw", true).toBool();
    m_checkHdd = settings.value("checkHdd", true).toBool();
    m_checkUnformatted = settings.value("checkUnformatted", true).toBool();
    m_checkFull = settings.value("checkFull", true).toBool();

    QStringList mutedList = settings.value("mutedRecorders").toStringList();
    m_mutedRecorders = QSet<QString>(mutedList.begin(), mutedList.end());

    settings.endGroup();
    refreshOffline();
}

void NvrStatusManager::saveSettings()
{
    QString path = Context::config() ? Context::config()->fileName() : QSettings().fileName();
    QSettings settings(path, QSettings::IniFormat);
    settings.beginGroup("NvrMonitoring");
    settings.setValue("enabled", m_monitoringEnabled);
    settings.setValue("checkOffline", m_checkOffline);
    settings.setValue("checkCpu", m_checkCpu);
    settings.setValue("checkHw", m_checkHw);
    settings.setValue("checkHdd", m_checkHdd);
    settings.setValue("checkUnformatted", m_checkUnformatted);
    settings.setValue("checkFull", m_checkFull);

    QStringList mutedList;
    for (const QString &name : m_mutedRecorders) {
        mutedList.append(name);
    }
    settings.setValue("mutedRecorders", mutedList);

    settings.endGroup();
}

void NvrStatusManager::reloadSettings()
{
    QString path = Context::config() ? Context::config()->fileName() : QSettings().fileName();
    QSettings settings(path, QSettings::IniFormat);
    settings.beginGroup("NvrMonitoring");
    bool newEnabled = settings.value("enabled", true).toBool();
    bool newCheckOffline = settings.value("checkOffline", true).toBool();
    bool newCheckCpu = settings.value("checkCpu", true).toBool();
    bool newCheckHw = settings.value("checkHw", true).toBool();
    bool newCheckHdd = settings.value("checkHdd", true).toBool();
    bool newCheckUnformatted = settings.value("checkUnformatted", true).toBool();
    bool newCheckFull = settings.value("checkFull", true).toBool();

    QStringList mutedList = settings.value("mutedRecorders").toStringList();
    QSet<QString> newMutedRecorders(mutedList.begin(), mutedList.end());

    settings.endGroup();

    bool enabledChanged = (m_monitoringEnabled != newEnabled);
    bool checkOfflineChangedFlag = (m_checkOffline != newCheckOffline);
    bool checkCpuChangedFlag = (m_checkCpu != newCheckCpu);
    bool checkHwChangedFlag = (m_checkHw != newCheckHw);
    bool checkHddChangedFlag = (m_checkHdd != newCheckHdd);
    bool checkUnformattedChangedFlag = (m_checkUnformatted != newCheckUnformatted);
    bool checkFullChangedFlag = (m_checkFull != newCheckFull);
    bool mutedChanged = (m_mutedRecorders != newMutedRecorders);

    m_monitoringEnabled = newEnabled;
    m_checkOffline = newCheckOffline;
    m_checkCpu = newCheckCpu;
    m_checkHw = newCheckHw;
    m_checkHdd = newCheckHdd;
    m_checkUnformatted = newCheckUnformatted;
    m_checkFull = newCheckFull;
    m_mutedRecorders = newMutedRecorders;
    refreshOffline();

    if (enabledChanged) {
        emit monitoringEnabledChanged();
    }
    if (checkOfflineChangedFlag) {
        emit checkOfflineChanged();
    }
    if (checkCpuChangedFlag) {
        emit checkCpuChanged();
    }
    if (checkHwChangedFlag) {
        emit checkHwChanged();
    }
    if (checkHddChangedFlag) {
        emit checkHddChanged();
    }
    if (checkUnformattedChangedFlag) {
        emit checkUnformattedChanged();
    }
    if (checkFullChangedFlag) {
        emit checkFullChanged();
    }

    if (enabledChanged) {
        onRecordersChanged();
    } else if (checkOfflineChangedFlag || checkCpuChangedFlag || checkHwChangedFlag ||
               checkHddChangedFlag || checkUnformattedChangedFlag || checkFullChangedFlag || mutedChanged) {
        startCheck();
    }
    if (mutedChanged) {
        applyMuting();
    }
}

// ── NvrStatusWorker Implementation ──────────────────────────────────────

NvrStatusWorker::NvrStatusWorker(const QJsonArray &recorders, const QVariantMap &configs, QObject *parent)
    : QObject(parent)
    , m_recorders(recorders)
    , m_configs(configs)
{
}

void NvrStatusWorker::run()
{
    QVariantList errors;
    QVariantList checkedRecorders;
    QString lastCheckTime = QLocale::c().toString(QDateTime::currentDateTime(), "d MMM yyyy hh:mm:ss");

    bool simulateError = QCoreApplication::arguments().contains("--simulate-error");
    if (simulateError) {
        if (m_recorders.isEmpty()) {
            // Mockup simulation with no recorders
            QVariantMap mockRec;
            mockRec["name"] = tr("LNG_00516");
            mockRec["ip"] = "192.168.1.100";
            mockRec["lastCheck"] = lastCheckTime;
            mockRec["hasError"] = true;

            QVariantList recErrors;
            QVariantMap err1;
            err1["target"] = tr("LNG_00515");
            err1["details"] = tr("LNG_00514");
            recErrors.append(err1);

            QVariantMap err2;
            err2["target"] = "";
            err2["details"] = tr("LNG_00513");
            recErrors.append(err2);

            mockRec["errors"] = recErrors;
            checkedRecorders.append(mockRec);

            // Add to global errors as well
            QVariantMap gErr1 = err1;
            gErr1["recorderName"] = mockRec["name"];
            gErr1["recorderIp"] = mockRec["ip"];
            gErr1["type"] = "hdd";
            errors.append(gErr1);

            QVariantMap gErr2 = err2;
            gErr2["recorderName"] = mockRec["name"];
            gErr2["recorderIp"] = mockRec["ip"];
            gErr2["type"] = "offline";
            errors.append(gErr2);
        } else {
            // Simulated error on each configured recorder
            for (int i = 0; i < m_recorders.size(); ++i) {
                QJsonObject recorder = m_recorders[i].toObject();
                QString ip = recorder.value("ip").toString();
                QString name = recorder.value("name").toString();
                if (name.isEmpty()) name = ip;

                QVariantMap rec;
                rec["name"] = name;
                rec["ip"] = ip;
                rec["lastCheck"] = lastCheckTime;
                rec["hasError"] = true;

                QVariantList recErrors;
                QVariantMap err1;
                err1["target"] = tr("LNG_00515");
                err1["details"] = tr("LNG_00514");
                recErrors.append(err1);

                QVariantMap err2;
                err2["target"] = "";
                err2["details"] = tr("LNG_00513");
                recErrors.append(err2);

                rec["errors"] = recErrors;
                checkedRecorders.append(rec);

                QVariantMap gErr1 = err1;
                gErr1["recorderName"] = name;
                gErr1["recorderIp"] = ip;
                gErr1["type"] = "hdd";
                errors.append(gErr1);

                QVariantMap gErr2 = err2;
                gErr2["recorderName"] = name;
                gErr2["recorderIp"] = ip;
                gErr2["type"] = "offline";
                errors.append(gErr2);
            }
        }
        emit finished(errors, checkedRecorders);
        return;
    }

    bool checkOffline = m_configs.value("checkOffline", true).toBool();
    const bool userRetry = m_configs.value(QStringLiteral("userRetry")).toBool();
    bool checkCpu = m_configs.value("checkCpu", true).toBool();
    bool checkHw = m_configs.value("checkHw", true).toBool();
    bool checkHdd = m_configs.value("checkHdd", true).toBool();
    bool checkUnformatted = m_configs.value("checkUnformatted", true).toBool();
    bool checkFull = m_configs.value("checkFull", true).toBool();
    const QStringList offlineList = m_configs.value("offline").toStringList();
    const QSet<QString> offlineNames(offlineList.begin(), offlineList.end());

    for (int i = 0; i < m_recorders.size(); ++i) {
        QJsonObject recorder = m_recorders[i].toObject();
        if (recorder.value(QStringLiteral("kind")).toString() == QLatin1String("rtsp"))
            continue; // a pasted stream is not a recorder to log in to
        QString ip = recorder.value("ip").toString();
        int port = recorder.value("port").toInt(8000);
        QString username = recorder.value("username").toString();
        QString password = recorder.value("password").toString();
        QString name = recorder.value("name").toString();
        if (name.isEmpty()) name = ip;
        const int cameraCount = recorder.value(QStringLiteral("cameras")).toArray().size();
        // No list, an empty list, and one or two channels are a camera.
        // A missing value is an empty array here. A larger list is a recorder.
        const bool standaloneCamera = cameraCount <= 2;

        QVariantMap rec;
        rec["name"] = name;
        rec["ip"] = ip;
        rec["lastCheck"] = lastCheckTime;
        rec["hasError"] = false;
        QVariantList recErrors;

        // Set offline by the user: never contact it. It stays in the list so it can be switched back on.
        if (offlineNames.contains(name)) {
            rec["lastCheck"] = QString();
            rec["offline"] = true;
            rec["errors"] = recErrors;
            checkedRecorders.append(rec);
            continue;
        }

        // Try to fetch existing connection session, or open a new cached session.
        // Hold the SDK lock across the work-state read too: getSession locks on
        // its own, and releasing it before GetDVRWorkState lets another login in between.
        LONG lUserID = -1;
        DWORD workStateError = 0;
        NET_DVR_WORKSTATE_V30 workState;
        std::memset(&workState, 0, sizeof(NET_DVR_WORKSTATE_V30));
        bool gotWorkState = false;
        HikvisionManager::instance()->withSdkLock([&]() {
            auto readWork = [&]() {
                lUserID = HikvisionManager::instance()->getSession(ip, port, username, password, userRetry);
                gotWorkState = false;
                workStateError = 0;
                if (lUserID < 0)
                    return;
                std::memset(&workState, 0, sizeof(NET_DVR_WORKSTATE_V30));
                gotWorkState = NET_DVR_GetDVRWorkState_V30(lUserID, &workState);
                // Last error belongs to this call, and only while the SDK lock is still held.
                if (!gotWorkState)
                    workStateError = NET_DVR_GetLastError();
            };
            readWork();
            // A login opened while the network was still coming up stays cached.
            // Read once more on a new private login. A shared login stays, because
            // playback is holding that user id. "Not supported" fails again.
            if (lUserID >= 0 && !gotWorkState && workStateError != NET_DVR_NOSUPPORT) {
                if (workStateError == NET_DVR_NETWORK_RECV_TIMEOUT)
                    qWarning() << "[NvrStatus]" << ip << "status reply timed out, logging in again";
                else
                    qWarning() << "[NvrStatus]" << ip << "status read failed, SDK error" << workStateError << ", trying a new login";
                const LONG failedId = lUserID;
                lUserID = HikvisionManager::instance()->openStatusRetryLogin(ip, port, username, password, failedId, userRetry);
                gotWorkState = false;
                workStateError = 0;
                if (lUserID >= 0) {
                    std::memset(&workState, 0, sizeof(NET_DVR_WORKSTATE_V30));
                    gotWorkState = NET_DVR_GetDVRWorkState_V30(lUserID, &workState);
                    if (!gotWorkState)
                        workStateError = NET_DVR_GetLastError();
                }
            }
        });
        if (lUserID < 0) {
            if (checkOffline) {
                QVariantMap err;
                err["recorderName"] = name;
                err["recorderIp"] = ip;
                err["type"] = "offline";
                err["target"] = "";
                err["details"] = tr("LNG_00512");
                errors.append(err);

                QVariantMap localErr;
                localErr["target"] = "";
                localErr["details"] = err["details"];
                recErrors.append(localErr);
            }
            rec["hasError"] = !recErrors.isEmpty();
            rec["errors"] = recErrors;
            checkedRecorders.append(rec);
            continue;
        }

        if (!gotWorkState) {
            // The login already succeeded, so the device is online. A one- or two-channel
            // camera stays off the red button when this read fails. A larger recorder still alarms.
            const bool notSupported = workStateError == NET_DVR_NOSUPPORT;
            const bool cameraHasNoRecorderPage = notSupported || standaloneCamera;
            if (cameraHasNoRecorderPage && !notSupported) {
                if (workStateError == NET_DVR_NETWORK_RECV_TIMEOUT)
                    qWarning() << "[NvrStatus]" << ip << "camera is online, status reply timed out";
                else
                    qWarning() << "[NvrStatus]" << ip << "camera is online, status read failed, SDK error" << workStateError;
            }
            if (markRecorderOfflineAfterStatus(gotWorkState, standaloneCamera, notSupported, checkOffline)) {
                if (workStateError == NET_DVR_NETWORK_RECV_TIMEOUT)
                    qWarning() << "[NvrStatus]" << ip << "status reply timed out";
                else
                    qWarning() << "[NvrStatus]" << ip << "work state failed, SDK error" << workStateError;
                QVariantMap err;
                err["recorderName"] = name;
                err["recorderIp"] = ip;
                err["type"] = "offline";
                err["target"] = "";
                err["details"] = tr("LNG_00511");
                errors.append(err);

                QVariantMap localErr;
                localErr["target"] = "";
                localErr["details"] = err["details"];
                recErrors.append(localErr);
            }
            rec["hasError"] = !recErrors.isEmpty();
            rec["errors"] = recErrors;
            checkedRecorders.append(rec);
            continue;
        }

        // Check Device CPU Overload
        if (checkCpu && workState.dwDeviceStatic == 1) {
            QVariantMap err;
            err["recorderName"] = name;
            err["recorderIp"] = ip;
            err["type"] = "cpu";
            err["target"] = "";
            err["details"] = tr("LNG_00510");
            errors.append(err);

            QVariantMap localErr;
            localErr["target"] = "";
            localErr["details"] = err["details"];
            recErrors.append(localErr);
        }

        // Check Device Hardware Error
        if (checkHw && workState.dwDeviceStatic == 2) {
            QVariantMap err;
            err["recorderName"] = name;
            err["recorderIp"] = ip;
            err["type"] = "hw";
            err["target"] = "";
            err["details"] = tr("LNG_00509");
            errors.append(err);

            QVariantMap localErr;
            localErr["target"] = "";
            localErr["details"] = err["details"];
            recErrors.append(localErr);
        }

        // Check Hard Disks
        for (int d = 0; d < MAX_DISKNUM_V30; ++d) {
            NET_DVR_DISKSTATE disk = workState.struHardDiskStatic[d];
            if (disk.dwVolume > 0) {
                QString diskLabel = tr("LNG_00508").arg(d + 1);

                // Disk abnormal/sleep error/can't connect/other exception
                if (checkHdd && (disk.dwHardDiskStatic == 2 || disk.dwHardDiskStatic == 3 || disk.dwHardDiskStatic == 5 || disk.dwHardDiskStatic == 8)) {
                    QVariantMap err;
                    err["recorderName"] = name;
                    err["recorderIp"] = ip;
                    err["type"] = "hdd";
                    err["target"] = diskLabel;
                    err["details"] = tr("LNG_00507");
                    errors.append(err);

                    QVariantMap localErr;
                    localErr["target"] = diskLabel;
                    localErr["details"] = err["details"];
                    recErrors.append(localErr);
                }
                // Disk unformatted
                else if (checkUnformatted && disk.dwHardDiskStatic == 4) {
                    QVariantMap err;
                    err["recorderName"] = name;
                    err["recorderIp"] = ip;
                    err["type"] = "unformatted";
                    err["target"] = diskLabel;
                    err["details"] = tr("LNG_00506");
                    errors.append(err);

                    QVariantMap localErr;
                    localErr["target"] = diskLabel;
                    localErr["details"] = err["details"];
                    recErrors.append(localErr);
                }
                // Disk full (non-looping coverage)
                else if (checkFull && disk.dwHardDiskStatic == 7) {
                    QVariantMap err;
                    err["recorderName"] = name;
                    err["recorderIp"] = ip;
                    err["type"] = "full";
                    err["target"] = diskLabel;
                    err["details"] = tr("LNG_00505");
                    errors.append(err);

                    QVariantMap localErr;
                    localErr["target"] = diskLabel;
                    localErr["details"] = err["details"];
                    recErrors.append(localErr);
                }
            }
        }

        rec["hasError"] = !recErrors.isEmpty();
        rec["errors"] = recErrors;
        checkedRecorders.append(rec);
    }

    emit finished(errors, checkedRecorders);
}
