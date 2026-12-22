#include "consolequiet.h"
#include "context.h"

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <thread>
#include <unistd.h>

namespace {

void writeAll(int fd, const char *data, size_t length)
{
    while (length > 0) {
        const ssize_t wrote = ::write(fd, data, length);
        if (wrote < 0) {
            if (errno == EINTR)
                continue;
            return;
        }
        data += wrote;
        length -= static_cast<size_t>(wrote);
    }
}

} // namespace

void installConsoleQuiet()
{
    static std::atomic<bool> installed{false};
    if (installed.exchange(true))
        return;

    int fds[2] = {-1, -1};
    if (::pipe(fds) != 0) {
        installed.store(false);
        return;
    }
    const int saved = ::dup(STDERR_FILENO);
    if (saved < 0) {
        ::close(fds[0]);
        ::close(fds[1]);
        installed.store(false);
        return;
    }
    std::fflush(stderr);
    if (::dup2(fds[1], STDERR_FILENO) < 0) {
        ::close(saved);
        ::close(fds[0]);
        ::close(fds[1]);
        installed.store(false);
        return;
    }
    ::close(fds[1]);
    ::fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    ::fcntl(saved, F_SETFD, FD_CLOEXEC);

    std::thread([readFd = fds[0], saved]() {
        std::string pending;
        char buf[4096];
        while (true) {
            const ssize_t n = ::read(readFd, buf, sizeof buf);
            if (n < 0) {
                if (errno == EINTR)
                    continue;
                break;
            }
            if (n == 0)
                break;
            pending.append(buf, buf + n);
            size_t nl;
            while ((nl = pending.find('\n')) != std::string::npos) {
                const std::string line = pending.substr(0, nl);
                pending.erase(0, nl + 1);
                if (!Context::enableLogs() && routineConsoleNoise(line.data(), line.size()))
                    continue;
                const std::string out = line + '\n';
                writeAll(saved, out.data(), out.size());
            }
        }
    }).detach();
}
