#ifndef CIMPLENOTE_PERF_MEASURE_H
#define CIMPLENOTE_PERF_MEASURE_H

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QtGlobal>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <psapi.h>
#if defined(_MSC_VER)
#pragma comment(lib, "psapi.lib")
#endif
#else
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#if defined(Q_OS_MACOS) || defined(Q_OS_DARWIN)
#include <libproc.h>
#endif

namespace cimplenote_perf {

inline bool reducedIterations()
{
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_UNDEFINED__)
    return true;
#elif defined(NDEBUG)
    return false;
#else
    return true;
#endif
}

inline int warmupCount()
{
    return 2;
}

inline int measuredCount()
{
    return 9;
}

inline int largeFileWarmups()
{
    return reducedIterations() ? 1 : warmupCount();
}

inline int largeFileMeasured()
{
    return reducedIterations() ? 3 : measuredCount();
}

inline double nsecsToMs(qint64 nsecs)
{
    return static_cast<double>(nsecs) / 1000000.0;
}

inline bool isMeasurable(double value)
{
    return std::isfinite(value) && value > 0.0;
}

inline double medianOf(std::vector<double> values)
{
    if (values.empty()) {
        return 0.0;
    }
    std::sort(values.begin(), values.end());
    const size_t n = values.size();
    if ((n % 2U) == 1U) {
        return values[n / 2U];
    }
    return (values[(n / 2U) - 1U] + values[n / 2U]) / 2.0;
}

inline double percentile(std::vector<double> values, double p)
{
    if (values.empty() || !(p >= 0.0) || !(p <= 1.0)) {
        return 0.0;
    }
    std::sort(values.begin(), values.end());
    const size_t n = values.size();
    if (n == 1U) {
        return values.front();
    }
    const double idx = p * static_cast<double>(n - 1U);
    const auto lo = static_cast<size_t>(idx);
    size_t hi = lo + 1U;
    if (hi >= n) {
        hi = n - 1U;
    }
    const double weight = idx - static_cast<double>(lo);
    return values[lo] * (1.0 - weight) + values[hi] * weight;
}

inline QByteArray runGitRevParse(const QString &root)
{
    if (root.isEmpty() || !QDir(root).exists()) {
        return {};
    }
    QProcess git;
    git.setWorkingDirectory(root);
    git.start(QStringLiteral("git"),
              QStringList{QStringLiteral("rev-parse"), QStringLiteral("HEAD")});
    if (!git.waitForStarted(3000) || !git.waitForFinished(5000)) {
        git.kill();
        git.waitForFinished(1000);
        return {};
    }
    if (git.exitStatus() != QProcess::NormalExit || git.exitCode() != 0) {
        return {};
    }
    return git.readAllStandardOutput().trimmed();
}

inline QByteArray shaFromWalk(const QString &start)
{
    QDir dir(start);
    for (int i = 0; i < 12; ++i) {
        if (dir.exists(QStringLiteral(".git"))) {
            const QByteArray sha = runGitRevParse(dir.absolutePath());
            if (!sha.isEmpty() && sha != "unknown") {
                return sha;
            }
        }
        if (!dir.cdUp()) {
            break;
        }
    }
    return {};
}

inline QByteArray shaFromVersion(const QString &appPath)
{
    if (appPath.isEmpty() || !QFileInfo::exists(appPath)) {
        return {};
    }
    QProcess proc;
    proc.start(appPath, QStringList{QStringLiteral("--version")});
    if (!proc.waitForStarted(3000) || !proc.waitForFinished(5000)) {
        proc.kill();
        proc.waitForFinished(1000);
        return {};
    }
    const QByteArray line = proc.readAllStandardOutput().trimmed();
    const qsizetype at = line.lastIndexOf(" git ");
    if (at < 0) {
        return {};
    }
    return line.mid(at + 5).trimmed();
}

inline QByteArray resolveSha(const QString &appPath)
{
    QByteArray sha = shaFromWalk(QDir::currentPath());
    if (sha.isEmpty()) {
        sha = shaFromWalk(QCoreApplication::applicationDirPath());
    }
    if (sha.isEmpty()) {
        const QByteArray file = QByteArray(__FILE__);
        const QFileInfo info(QString::fromUtf8(file));
        if (info.isAbsolute()) {
            sha = shaFromWalk(info.absolutePath());
        }
    }
    if (sha.isEmpty()) {
        QProcess git;
        git.start(QStringLiteral("git"),
                  QStringList{QStringLiteral("rev-parse"), QStringLiteral("HEAD")});
        if (git.waitForStarted(3000) && git.waitForFinished(5000)
            && git.exitStatus() == QProcess::NormalExit && git.exitCode() == 0) {
            sha = git.readAllStandardOutput().trimmed();
        }
    }
    if (sha.isEmpty()) {
        sha = shaFromVersion(appPath);
    }
    if (sha.isEmpty()) {
        const QByteArray env = qgetenv("GITHUB_SHA").trimmed();
        if (!env.isEmpty()) {
            sha = env;
        }
    }
    if (sha == "unknown") {
        return {};
    }
    return sha;
}

inline QString readAppPathFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    const QString line = QString::fromUtf8(file.readAll().trimmed());
    if (line.isEmpty() || !QFileInfo::exists(line)) {
        return {};
    }
    return line;
}

inline QString findCimpleNote()
{
    const QString fromEnv = qEnvironmentVariable("CIMPLENOTE_APP");
    if (!fromEnv.isEmpty() && QFileInfo::exists(fromEnv)) {
        return fromEnv;
    }
    const QStringList searchDirs{
        QCoreApplication::applicationDirPath(),
        QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(QStringLiteral("..")),
        QDir::currentPath(),
        QDir(QDir::currentPath()).absoluteFilePath(QStringLiteral("..")),
    };
    for (const QString &dir : searchDirs) {
        const QString found = readAppPathFile(QDir(dir).filePath(QStringLiteral("cimplenote_app_path.txt")));
        if (!found.isEmpty()) {
            return found;
        }
    }
#ifdef Q_OS_WIN
    const QString exe = QStringLiteral("CimpleNote.exe");
#else
    const QString exe = QStringLiteral("CimpleNote");
#endif
    const QStringList relatives{
        QStringLiteral("../src/app/") + exe,
        QStringLiteral("../../src/app/") + exe,
        QStringLiteral("../src/app/Release/") + exe,
        QStringLiteral("../src/app/Debug/") + exe,
        QStringLiteral("../../src/app/Release/") + exe,
        QStringLiteral("../../src/app/Debug/") + exe,
        QStringLiteral("src/app/") + exe,
        exe,
    };
    for (const QString &dir : searchDirs) {
        for (const QString &rel : relatives) {
            const QString candidate = QDir(dir).absoluteFilePath(rel);
            if (QFileInfo::exists(candidate) && QFileInfo(candidate).isFile()) {
                return QFileInfo(candidate).absoluteFilePath();
            }
        }
    }
    return {};
}

inline double bytesToKb(qint64 bytes)
{
    if (bytes <= 0) {
        return 0.0;
    }
    return static_cast<double>(bytes) / 1024.0;
}

inline double readLinuxVmHwmKb(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return 0.0;
    }
    while (!file.atEnd()) {
        const QByteArray line = file.readLine();
        if (!line.startsWith("VmHWM:")) {
            continue;
        }
        const QByteArray rest = line.mid(6).trimmed();
        const QByteArray number = rest.split(' ').value(0);
        bool ok = false;
        const qlonglong kb = number.toLongLong(&ok);
        if (ok && kb > 0) {
            return static_cast<double>(kb);
        }
    }
    return 0.0;
}

inline double peakRssKb(qint64 pid)
{
#ifdef Q_OS_WIN
    HANDLE handle = nullptr;
    bool closeHandle = false;
    if (pid <= 0 || static_cast<DWORD>(pid) == GetCurrentProcessId()) {
        handle = GetCurrentProcess();
    } else {
        handle = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, static_cast<DWORD>(pid));
        closeHandle = handle != nullptr && handle != INVALID_HANDLE_VALUE;
        if (!closeHandle) {
            return 0.0;
        }
    }
    PROCESS_MEMORY_COUNTERS counters;
    std::memset(&counters, 0, sizeof(counters));
    counters.cb = sizeof(counters);
    const BOOL ok = GetProcessMemoryInfo(handle, &counters, sizeof(counters));
    if (closeHandle) {
        CloseHandle(handle);
    }
    if (ok == FALSE) {
        return 0.0;
    }
    const SIZE_T peak = counters.PeakWorkingSetSize;
    if (peak == 0) {
        return 0.0;
    }
    return bytesToKb(static_cast<qint64>(peak));
#else
    qint64 usePid = pid;
    if (usePid <= 0) {
        usePid = static_cast<qint64>(::getpid());
    }
    const double linuxHwm = readLinuxVmHwmKb(QStringLiteral("/proc/%1/status").arg(usePid));
    if (linuxHwm > 0.0) {
        return linuxHwm;
    }
    if (usePid == static_cast<qint64>(::getpid())) {
        struct rusage usage;
        std::memset(&usage, 0, sizeof(usage));
        if (::getrusage(RUSAGE_SELF, &usage) == 0 && usage.ru_maxrss > 0) {
#if defined(Q_OS_MACOS) || defined(Q_OS_DARWIN)
            return bytesToKb(static_cast<qint64>(usage.ru_maxrss));
#else
            return static_cast<double>(usage.ru_maxrss);
#endif
        }
    }
#if defined(Q_OS_MACOS) || defined(Q_OS_DARWIN)
    struct proc_taskinfo info;
    std::memset(&info, 0, sizeof(info));
    const int got = proc_pidinfo(static_cast<int>(usePid),
                                 PROC_PIDTASKINFO,
                                 0,
                                 &info,
                                 static_cast<int>(sizeof(info)));
    if (got == static_cast<int>(sizeof(info)) && info.pti_resident_size > 0) {
        return bytesToKb(static_cast<qint64>(info.pti_resident_size));
    }
#endif
    return 0.0;
#endif
}

struct SmokeSample {
    double ms = 0.0;
    double rssKb = 0.0;
    QByteArray error;
};

#ifndef Q_OS_WIN
inline double rssFromRusage(const struct rusage &usage)
{
    if (usage.ru_maxrss <= 0) {
        return 0.0;
    }
#if defined(Q_OS_MACOS) || defined(Q_OS_DARWIN)
    return bytesToKb(static_cast<qint64>(usage.ru_maxrss));
#else
    return static_cast<double>(usage.ru_maxrss);
#endif
}
#endif

inline SmokeSample runSmokeChild(const QString &appPath)
{
    SmokeSample sample;
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
#ifndef Q_OS_WIN
        ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
#else
        qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
#endif
    }

#ifdef Q_OS_WIN
    QProcess proc;
    proc.setProcessChannelMode(QProcess::SeparateChannels);
    QElapsedTimer timer;
    timer.start();
    proc.start(appPath, QStringList{QStringLiteral("--smoke")});
    if (!proc.waitForStarted(10000)) {
        proc.kill();
        proc.waitForFinished(2000);
        sample.error = QByteArray("FAIL CimpleNote --smoke failed to start");
        return sample;
    }
    QByteArray out;
    bool seenSmoke = false;
    qint64 startupNsecs = -1;
    QElapsedTimer wall;
    wall.start();
    while (wall.elapsed() < 30000) {
        const qint64 pid = proc.processId();
        if (pid > 0) {
            const double now = peakRssKb(pid);
            if (now > sample.rssKb) {
                sample.rssKb = now;
            }
        }
        out += proc.readAllStandardOutput();
        if (!seenSmoke && out.contains("CimpleNote smoke: shown title=Untitled - CimpleNote")) {
            startupNsecs = timer.nsecsElapsed();
            seenSmoke = true;
        }
        if (proc.state() == QProcess::NotRunning) {
            out += proc.readAllStandardOutput();
            break;
        }
        proc.waitForReadyRead(1);
    }
    if (proc.state() != QProcess::NotRunning) {
        proc.kill();
        proc.waitForFinished(2000);
        sample.error = QByteArray("FAIL CimpleNote --smoke timed out");
        return sample;
    }
    proc.waitForFinished(2000);
    out += proc.readAllStandardOutput();
    if (!seenSmoke && out.contains("CimpleNote smoke: shown title=Untitled - CimpleNote")) {
        startupNsecs = timer.nsecsElapsed();
        seenSmoke = true;
    }
    if (!seenSmoke) {
        sample.error = QByteArray("FAIL CimpleNote --smoke did not report an exposed window");
        return sample;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        sample.error = QByteArray("FAIL CimpleNote --smoke exit status is not 0");
        return sample;
    }
    sample.ms = nsecsToMs(startupNsecs);
    if (!isMeasurable(sample.rssKb)) {
        sample.error = QByteArray("FAIL startup peak RSS is unmeasurable");
    }
    return sample;
#else
    int outpipe[2];
    if (::pipe(outpipe) != 0) {
        sample.error = QByteArray("FAIL pipe for CimpleNote --smoke");
        return sample;
    }
    const QByteArray app = QFile::encodeName(appPath);
    QElapsedTimer timer;
    timer.start();
    const pid_t pid = ::fork();
    if (pid < 0) {
        ::close(outpipe[0]);
        ::close(outpipe[1]);
        sample.error = QByteArray("FAIL fork for CimpleNote --smoke");
        return sample;
    }
    if (pid == 0) {
        ::close(outpipe[0]);
        if (::dup2(outpipe[1], STDOUT_FILENO) < 0) {
            _exit(127);
        }
        ::close(outpipe[1]);
        ::execl(app.constData(), app.constData(), "--smoke", static_cast<char *>(nullptr));
        _exit(127);
    }
    ::close(outpipe[1]);
    const int flags = ::fcntl(outpipe[0], F_GETFL, 0);
    if (flags >= 0) {
        ::fcntl(outpipe[0], F_SETFL, flags | O_NONBLOCK);
    }

    QByteArray out;
    bool seenSmoke = false;
    qint64 startupNsecs = -1;
    bool reaped = false;
    int status = 0;
    struct rusage usage;
    std::memset(&usage, 0, sizeof(usage));
    QElapsedTimer wall;
    wall.start();
    while (wall.elapsed() < 30000) {
        const double now = peakRssKb(static_cast<qint64>(pid));
        if (now > sample.rssKb) {
            sample.rssKb = now;
        }
        char buf[4096];
        const ssize_t n = ::read(outpipe[0], buf, sizeof(buf));
        if (n > 0) {
            out.append(buf, static_cast<int>(n));
            if (!seenSmoke && out.contains("CimpleNote smoke: shown title=Untitled - CimpleNote")) {
                startupNsecs = timer.nsecsElapsed();
                seenSmoke = true;
            }
        }
        const pid_t waited = ::wait4(pid, &status, WNOHANG, &usage);
        if (waited == pid) {
            reaped = true;
            break;
        }
        struct pollfd pfd;
        std::memset(&pfd, 0, sizeof(pfd));
        pfd.fd = outpipe[0];
        pfd.events = POLLIN;
        ::poll(&pfd, 1, 5);
    }
    if (!reaped) {
        ::kill(pid, SIGKILL);
        ::wait4(pid, &status, 0, &usage);
        ::close(outpipe[0]);
        sample.error = QByteArray("FAIL CimpleNote --smoke timed out");
        return sample;
    }
    for (;;) {
        char buf[4096];
        const ssize_t n = ::read(outpipe[0], buf, sizeof(buf));
        if (n > 0) {
            out.append(buf, static_cast<int>(n));
        } else {
            break;
        }
    }
    ::close(outpipe[0]);
    if (!seenSmoke && out.contains("CimpleNote smoke: shown title=Untitled - CimpleNote")) {
        startupNsecs = timer.nsecsElapsed();
        seenSmoke = true;
    }
    if (!seenSmoke) {
        sample.error = QByteArray("FAIL CimpleNote --smoke did not report an exposed window");
        return sample;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        sample.error = QByteArray("FAIL CimpleNote --smoke exit status is not 0");
        return sample;
    }
    const double waitRss = rssFromRusage(usage);
    if (waitRss > sample.rssKb) {
        sample.rssKb = waitRss;
    }
    sample.ms = nsecsToMs(startupNsecs);
    if (!isMeasurable(sample.rssKb)) {
        sample.error = QByteArray("FAIL startup peak RSS is unmeasurable");
    }
    return sample;
#endif
}

inline bool printPerf(const char *name,
                      const char *metric,
                      double value,
                      const char *unit,
                      const QByteArray &sha)
{
    if (name == nullptr || metric == nullptr || unit == nullptr) {
        return false;
    }
    if (sha.isEmpty() || sha == "unknown") {
        std::fprintf(stderr, "FAIL PERF %s/%s sha is empty\n", name, metric);
        std::fflush(stderr);
        return false;
    }
    if (!isMeasurable(value)) {
        std::fprintf(stderr, "FAIL PERF %s/%s unmeasurable value\n", name, metric);
        std::fflush(stderr);
        return false;
    }
    std::fprintf(stdout,
                 "PERF name=%s metric=%s value=%.3f unit=%s sha=%s\n",
                 name,
                 metric,
                 value,
                 unit,
                 sha.constData());
    std::fflush(stdout);
    return true;
}

class PaintProbe final : public QObject
{
public:
    explicit PaintProbe(QObject *parent = nullptr)
        : QObject(parent)
    {
    }

    void arm()
    {
        m_sawPaint = false;
        m_paintNsecs = -1;
        m_clock.restart();
    }

    qint64 paintNsecs() const
    {
        return m_paintNsecs;
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Paint) {
            m_sawPaint = true;
        }
        return QObject::eventFilter(watched, event);
    }

    // Call after processEvents returns so the stamp includes paintEvent.
    void stampAfterPaint()
    {
        if (m_paintNsecs < 0 && m_sawPaint) {
            m_paintNsecs = m_clock.nsecsElapsed();
        }
    }

private:
    QElapsedTimer m_clock;
    qint64 m_paintNsecs = -1;
    bool m_sawPaint = false;
};

inline bool waitForPaint(PaintProbe *probe, int timeoutMs)
{
    if (probe == nullptr) {
        return false;
    }
    QElapsedTimer wait;
    wait.start();
    while (probe->paintNsecs() < 0) {
        if (wait.elapsed() > timeoutMs) {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 16);
        probe->stampAfterPaint();
    }
    return true;
}

} // namespace cimplenote_perf

#endif
