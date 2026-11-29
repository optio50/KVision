#include "curlconfig.h"

#include "loginguard.h"

#include <QFile>
#include <QProcess>

namespace {
CurlConfigResult parseCurlOutput(const QByteArray &out, const QString &outputFile)
{
    CurlConfigResult answer;
    const int at = out.lastIndexOf("\n__HTTP__");
    if (at >= 0)
        answer.status = out.mid(at + 9).trimmed().toInt();
    if (!outputFile.isEmpty()) {
        QFile file(outputFile);
        if (file.open(QIODevice::ReadOnly))
            answer.body = file.readAll();
        return answer;
    }
    if (at >= 0)
        answer.body = out.left(at);
    return answer;
}
}

CurlConfigResult runCurlConfig(const CurlConfigRequest &request, int waitMs, const std::function<bool()> &stop)
{
    CurlConfigResult answer;
    QProcess process;
    process.start(QStringLiteral("curl"), request.args);
    if (!process.waitForStarted(2000))
        return answer;
    process.write(request.stdinConfig);
    process.closeWriteChannel();

    QString outputFile;
    const int outFlag = request.args.indexOf(QStringLiteral("-o"));
    if (outFlag >= 0 && outFlag + 1 < request.args.size())
        outputFile = request.args.at(outFlag + 1);

    int waited = 0;
    const int slice = 200;
    while (!process.waitForFinished(slice)) {
        waited += slice;
        if ((stop && stop()) || waited >= waitMs) {
            process.kill();
            process.waitForFinished(1000);
            return answer;
        }
    }
    return parseCurlOutput(process.readAllStandardOutput(), outputFile);
}

void startCurlConfig(QProcess *process, const CurlConfigRequest &request)
{
    if (!process)
        return;
    process->start(QStringLiteral("curl"), request.args);
    process->write(request.stdinConfig);
    process->closeWriteChannel();
}

CurlConfigResult curlAuthExchange(const QString &host, const QString &user, const QString &password,
                                  const CurlConfigRequest &request, int waitMs,
                                  const std::function<bool()> &stop)
{
    if (LoginGuard::instance().isRefused(host, user, password))
        return CurlConfigResult();
    const CurlConfigResult answer = runCurlConfig(request, waitMs, stop);
    if (LoginGuard::isHttpAuthRefusal(answer.status))
        LoginGuard::instance().refuse(host, user, password);
    return answer;
}
