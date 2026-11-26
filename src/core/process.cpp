#include "process.h"

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>

#include <fcntl.h>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>

namespace cpmedia {
namespace camera {
namespace detail {

namespace {

void closeFd(int &fd)
{
    if (fd >= 0) {
        ::close(fd);
        fd = -1;
    }
}

void setNonBlocking(int fd)
{
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags >= 0) {
        ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }
}

void drainFd(int fd, std::string *target, bool *open)
{
    if (!*open || fd < 0) {
        return;
    }
    char buffer[4096];
    for (;;) {
        const ssize_t count = ::read(fd, buffer, sizeof(buffer));
        if (count > 0) {
            target->append(buffer, static_cast<std::size_t>(count));
            continue;
        }
        if (count == 0) {
            *open = false;
            return;
        }
        if (errno == EINTR) {
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return;
        }
        *open = false;
        return;
    }
}

} // namespace

ProcessResult runProcess(const std::vector<std::string> &argv, int timeoutMs)
{
    ProcessResult result;
    if (argv.empty()) {
        return result;
    }

    int outPipe[2] = {-1, -1};
    int errPipe[2] = {-1, -1};
    if (::pipe(outPipe) != 0) {
        return result;
    }
    if (::pipe(errPipe) != 0) {
        closeFd(outPipe[0]);
        closeFd(outPipe[1]);
        return result;
    }

    // Build the C argv before forking: no allocation in the child.
    std::vector<char *> cargv;
    cargv.reserve(argv.size() + 1);
    for (const std::string &arg : argv) {
        cargv.push_back(const_cast<char *>(arg.c_str()));
    }
    cargv.push_back(nullptr);

    const pid_t pid = ::fork();
    if (pid < 0) {
        closeFd(outPipe[0]);
        closeFd(outPipe[1]);
        closeFd(errPipe[0]);
        closeFd(errPipe[1]);
        return result;
    }

    if (pid == 0) {
        ::dup2(outPipe[1], STDOUT_FILENO);
        ::dup2(errPipe[1], STDERR_FILENO);
        ::close(outPipe[0]);
        ::close(outPipe[1]);
        ::close(errPipe[0]);
        ::close(errPipe[1]);
        ::execvp(cargv[0], cargv.data());
        ::_exit(127);
    }

    result.started = true;
    ::close(outPipe[1]);
    ::close(errPipe[1]);
    setNonBlocking(outPipe[0]);
    setNonBlocking(errPipe[0]);

    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs > 0 ? timeoutMs : 1);
    bool outOpen = true;
    bool errOpen = true;

    while (outOpen || errOpen) {
        const int remaining = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                deadline - std::chrono::steady_clock::now())
                .count());
        if (remaining <= 0) {
            result.timedOut = true;
            ::kill(pid, SIGKILL);
            break;
        }

        pollfd fds[2];
        fds[0].fd = outOpen ? outPipe[0] : -1;
        fds[0].events = POLLIN;
        fds[0].revents = 0;
        fds[1].fd = errOpen ? errPipe[0] : -1;
        fds[1].events = POLLIN;
        fds[1].revents = 0;

        const int pollResult = ::poll(fds, 2, remaining);
        if (pollResult < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (pollResult == 0) {
            result.timedOut = true;
            ::kill(pid, SIGKILL);
            break;
        }

        if (outOpen) {
            drainFd(outPipe[0], &result.out, &outOpen);
        }
        if (errOpen) {
            drainFd(errPipe[0], &result.err, &errOpen);
        }
    }

    // Collect whatever is still buffered after the child exits.
    {
        bool keepOut = true;
        bool keepErr = true;
        drainFd(outPipe[0], &result.out, &keepOut);
        drainFd(errPipe[0], &result.err, &keepErr);
    }

    closeFd(outPipe[0]);
    closeFd(errPipe[0]);

    int status = 0;
    while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }

    if (WIFEXITED(status)) {
        result.exitCode = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        result.exitCode = 128 + WTERMSIG(status);
    } else {
        result.exitCode = -1;
    }

    return result;
}

} // namespace detail
} // namespace camera
} // namespace cpmedia
