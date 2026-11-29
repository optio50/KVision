#ifndef CURLCONFIG_H
#define CURLCONFIG_H

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <functional>

class QProcess;

// One curl command shape for every authenticated camera call.
// The password and any export key are written on stdin, never on the argument list.
struct CurlConfigRequest {
    QStringList args;
    QByteArray stdinConfig;
};

struct CurlConfigResult {
    int status = 0; // 0 when curl produced no HTTP status
    QByteArray body;
};

inline QString curlConfigQuoted(QString s)
{
    s.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    s.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return s;
}

// method empty or "GET" omits -X. bodyFile and inlineBody are mutually exclusive.
// extraHeader is one header value and is written only into stdinConfig.
// urlOnStdin writes the URL into that same document. A configuration export puts
// secretkey in the query string, which these cameras require, and the process
// list must not show that URL.
inline CurlConfigRequest planCurlConfig(const QString &user,
                                        const QString &password,
                                        const QString &url,
                                        const QString &method,
                                        int timeoutSec,
                                        const QString &bodyFile,
                                        const QByteArray &inlineBody,
                                        const QString &contentType,
                                        const QString &outputFile,
                                        const QString &extraHeader,
                                        bool urlOnStdin = false)
{
    CurlConfigRequest request;
    auto quotedLine = [](const QString &key, const QString &value) {
        return (key + QStringLiteral(" = \"") + value + QStringLiteral("\"\n")).toUtf8();
    };
    request.stdinConfig = quotedLine(QStringLiteral("user"), curlConfigQuoted(user + QLatin1Char(':') + password));
    if (urlOnStdin)
        request.stdinConfig += quotedLine(QStringLiteral("url"), curlConfigQuoted(url));
    if (!bodyFile.isEmpty())
        request.stdinConfig += quotedLine(QStringLiteral("data-binary"), QStringLiteral("@") + curlConfigQuoted(bodyFile));
    else if (!inlineBody.isEmpty())
        request.stdinConfig += quotedLine(QStringLiteral("data-binary"), curlConfigQuoted(QString::fromUtf8(inlineBody)));
    if (!contentType.isEmpty())
        request.stdinConfig += quotedLine(QStringLiteral("header"), QStringLiteral("Content-Type: ") + contentType);
    if (!extraHeader.isEmpty())
        request.stdinConfig += quotedLine(QStringLiteral("header"), curlConfigQuoted(extraHeader));

    request.args << QStringLiteral("-s") << QStringLiteral("-k") << QStringLiteral("--anyauth")
                 << QStringLiteral("-K") << QStringLiteral("-")
                 << QStringLiteral("--max-time") << QString::number(timeoutSec)
                 << QStringLiteral("-w") << QStringLiteral("\n__HTTP__%{http_code}");
    if (!outputFile.isEmpty())
        request.args << QStringLiteral("-o") << outputFile;
    if (!method.isEmpty() && method != QLatin1String("GET"))
        request.args << QStringLiteral("-X") << method;
    if (!urlOnStdin)
        request.args << url;
    return request;
}

// waitMs is how long to wait for curl to finish, matching the caller this replaces.
// stop is polled so a cancelled camera read can kill curl. Empty means wait the whole time.
CurlConfigResult runCurlConfig(const CurlConfigRequest &request, int waitMs,
                               const std::function<bool()> &stop = {});
void startCurlConfig(QProcess *process, const CurlConfigRequest &request);

// Returns at once when this host, user and password were already refused. Records HTTP 401 only.
CurlConfigResult curlAuthExchange(const QString &host, const QString &user, const QString &password,
                                  const CurlConfigRequest &request, int waitMs,
                                  const std::function<bool()> &stop = {});

#endif
