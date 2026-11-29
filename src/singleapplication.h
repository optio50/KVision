#ifndef SINGLEAPPLICATION_H
#define SINGLEAPPLICATION_H

#include <QObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QDir>
#include <QFileInfo>
#include <QCoreApplication>
#ifdef Q_OS_UNIX
#include <unistd.h>
#include <sys/types.h>
#endif

class SingleApplication : public QObject
{
    Q_OBJECT

public:
    explicit SingleApplication(QObject *parent = nullptr)
        : QObject(parent),
#ifdef Q_OS_UNIX
          m_socketName(QFileInfo(QCoreApplication::applicationFilePath()).fileName() + "-kvision-socket-" + QString::number(getuid()))
#else
          m_socketName(QFileInfo(QCoreApplication::applicationFilePath()).fileName() + "-kvision-socket")
#endif
    {
    }

    // Looks for a live window. Does not open the settings file and does not listen yet.
    void probe()
    {
        if (QCoreApplication::arguments().contains(QStringLiteral("--auxiliary"))) {
            m_running = false;
            return;
        }
        QLocalSocket socket;
        socket.connectToServer(m_socketName);
        if (socket.waitForConnected(100)) {
            m_running = true;
            socket.disconnectFromServer();
            return;
        }
        m_running = false;
    }

    // Becomes the single instance. Called only after the life lock is held and
    // single-instance mode is on, so a shutting-down window is already gone.
    void listen()
    {
        if (m_running || m_server)
            return;
        if (QCoreApplication::arguments().contains(QStringLiteral("--auxiliary")))
            return;
        QLocalServer::removeServer(m_socketName);
        m_server = new QLocalServer(this);
        connect(m_server, &QLocalServer::newConnection, this, &SingleApplication::handleNewConnection);
        m_server->listen(m_socketName);
    }

    ~SingleApplication() {
        if (m_server) {
            m_server->close();
            QLocalServer::removeServer(m_socketName);
        }
    }

    Q_INVOKABLE bool isRunning() { return m_running; }

signals:
    void messageReceived(const QString &message);

private slots:
    void handleNewConnection() {
        if (!m_server) return;
        QLocalSocket *socket = m_server->nextPendingConnection();
        if (socket) {
            connect(socket, &QLocalSocket::readyRead, this, [this, socket]() {
                QByteArray data = socket->readAll();
                QString msg = QString::fromUtf8(data);
                emit messageReceived(msg);
            });
            connect(socket, &QLocalSocket::disconnected, socket, &QLocalSocket::deleteLater);
        }
    }

private:
    QString m_socketName;
    QLocalServer *m_server = nullptr;
    bool m_running = false;
};

#endif // SINGLEAPPLICATION_H
