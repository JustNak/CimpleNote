#ifndef CIMPLENOTE_SAFEWRITE_H
#define CIMPLENOTE_SAFEWRITE_H

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QUuid>

#include <cstdlib>
#include <cstring>
#include <string>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

class SafeWrite
{
public:
    static constexpr const char *abortEnvVar()
    {
        return "CIMPLENOTE_SAFEWRITE_ABORT";
    }

    static bool write(const QString &path, const QByteArray &bytes, QString *error);

private:
    SafeWrite() = delete;
};

namespace cimplenote_safewrite_detail {

inline void setError(QString *error, const QString &message)
{
    if (error != nullptr) {
        *error = message;
    }
}

inline void abortIfRequested(const char *stage)
{
    const QByteArray wanted = qgetenv(SafeWrite::abortEnvVar());
    if (wanted.isEmpty()) {
        return;
    }
    if (wanted == QByteArray(stage)) {
        std::_Exit(33);
    }
}

#ifdef Q_OS_WIN

inline QString winError(const QString &prefix)
{
    const DWORD code = GetLastError();
    return prefix + QStringLiteral(" (win32 ") + QString::number(code) + QLatin1Char(')');
}

inline bool writeFully(HANDLE handle, const QByteArray &bytes, QString *error)
{
    const char *data = bytes.constData();
    qint64 left = bytes.size();
    while (left > 0) {
        DWORD chunk = 256u * 1024u;
        if (left < static_cast<qint64>(chunk)) {
            chunk = static_cast<DWORD>(left);
        }
        DWORD written = 0;
        if (WriteFile(handle, data, chunk, &written, nullptr) == 0 || written == 0) {
            setError(error, winError(QStringLiteral("cannot write temporary file")));
            return false;
        }
        data += written;
        left -= static_cast<qint64>(written);
    }
    return true;
}

class WinTemp {
public:
    std::wstring path;
    HANDLE handle = INVALID_HANDLE_VALUE;
    bool keep = false;

    ~WinTemp()
    {
        if (handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle);
            handle = INVALID_HANDLE_VALUE;
        }
        if (!keep && !path.empty()) {
            DeleteFileW(path.c_str());
        }
    }
};

inline bool targetIsReadOnly(DWORD attributes)
{
    return (attributes & FILE_ATTRIBUTE_READONLY) != 0;
}

inline bool writeWindows(const QString &path, const QByteArray &bytes, QString *error)
{
    const QFileInfo info(path);
    const QString targetPath = info.absoluteFilePath();
    const QString dirPath = info.absolutePath();
    if (targetPath.isEmpty() || dirPath.isEmpty()) {
        setError(error, QStringLiteral("path is empty"));
        return false;
    }

    const std::wstring targetWide = QDir::toNativeSeparators(targetPath).toStdWString();
    const DWORD attributes = GetFileAttributesW(targetWide.c_str());
    const bool targetExists = attributes != INVALID_FILE_ATTRIBUTES;
    if (targetExists && targetIsReadOnly(attributes)) {
        setError(error, QStringLiteral("target is not writable"));
        return false;
    }

    const QString tempName = dirPath + QLatin1Char('/') + QStringLiteral(".cn-")
        + QUuid::createUuid().toString(QUuid::Id128) + QStringLiteral(".tmp");
    WinTemp temp;
    temp.path = QDir::toNativeSeparators(tempName).toStdWString();

    temp.handle = CreateFileW(
        temp.path.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_NEW,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (temp.handle == INVALID_HANDLE_VALUE) {
        setError(error, winError(QStringLiteral("cannot create temporary file")));
        return false;
    }
    if (!writeFully(temp.handle, bytes, error)) {
        return false;
    }
    if (FlushFileBuffers(temp.handle) == 0) {
        setError(error, winError(QStringLiteral("cannot flush temporary file")));
        return false;
    }

    if (targetExists) {
        const DWORD preserved = attributes & ~FILE_ATTRIBUTE_READONLY;
        if (SetFileAttributesW(temp.path.c_str(), preserved) == 0) {
            setError(error, winError(QStringLiteral("cannot preserve file attributes")));
            return false;
        }
        if (FlushFileBuffers(temp.handle) == 0) {
            setError(error, winError(QStringLiteral("cannot flush file attributes")));
            return false;
        }
    }

    abortIfRequested("after_fsync");

    CloseHandle(temp.handle);
    temp.handle = INVALID_HANDLE_VALUE;

    constexpr DWORD kMoveFlags = MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH;
    if (targetExists) {
        if (ReplaceFileW(targetWide.c_str(), temp.path.c_str(), nullptr, 0, nullptr, nullptr) == 0) {
            if (MoveFileExW(temp.path.c_str(), targetWide.c_str(), kMoveFlags) == 0) {
                setError(error, winError(QStringLiteral("cannot replace file")));
                return false;
            }
        }
    } else if (MoveFileExW(temp.path.c_str(), targetWide.c_str(), kMoveFlags) == 0) {
        setError(error, winError(QStringLiteral("cannot replace file")));
        return false;
    }

    temp.keep = true;
    abortIfRequested("after_rename");
    return true;
}

#else

inline QString posixError(const QString &prefix)
{
    return prefix + QStringLiteral(": ") + QString::fromLocal8Bit(std::strerror(errno));
}

inline bool writeFully(int fd, const QByteArray &bytes, QString *error)
{
    const char *data = bytes.constData();
    qint64 left = bytes.size();
    while (left > 0) {
        size_t chunk = 256u * 1024u;
        if (left < static_cast<qint64>(chunk)) {
            chunk = static_cast<size_t>(left);
        }
        const ssize_t written = ::write(fd, data, chunk);
        if (written < 0) {
            if (errno == EINTR) {
                continue;
            }
            setError(error, posixError(QStringLiteral("cannot write temporary file")));
            return false;
        }
        if (written == 0) {
            setError(error, QStringLiteral("cannot write temporary file: short write"));
            return false;
        }
        data += written;
        left -= static_cast<qint64>(written);
    }
    return true;
}

inline bool fsyncFd(int fd, QString *error)
{
    while (::fsync(fd) != 0) {
        if (errno == EINTR) {
            continue;
        }
        setError(error, posixError(QStringLiteral("cannot flush temporary file")));
        return false;
    }
#ifdef F_FULLFSYNC
    if (::fcntl(fd, F_FULLFSYNC) == -1 && errno != EINTR) {
        // F_FULLFSYNC is best-effort on macOS; fsync already succeeded.
    }
#endif
    return true;
}

class PosixTemp {
public:
    QByteArray path;
    int fd = -1;
    bool keep = false;

    ~PosixTemp()
    {
        if (fd >= 0) {
            ::close(fd);
            fd = -1;
        }
        if (!keep && !path.isEmpty()) {
            ::unlink(path.constData());
        }
    }
};

inline bool posixTargetNotWritable(const QByteArray &target, const struct stat &st)
{
    if (S_ISLNK(st.st_mode)) {
        return false;
    }
    if (!S_ISREG(st.st_mode)) {
        return false;
    }
    if ((st.st_mode & 0222) == 0) {
        return true;
    }
    return ::access(target.constData(), W_OK) != 0;
}

inline bool writePosix(const QString &path, const QByteArray &bytes, QString *error)
{
    const QFileInfo info(path);
    const QString targetPath = info.absoluteFilePath();
    const QString dirPath = info.absolutePath();
    if (targetPath.isEmpty() || dirPath.isEmpty()) {
        setError(error, QStringLiteral("path is empty"));
        return false;
    }

    const QByteArray target = QFile::encodeName(targetPath);
    const QByteArray dir = QFile::encodeName(dirPath);

    struct stat existing {};
    const bool targetExists = ::lstat(target.constData(), &existing) == 0;
    if (targetExists && posixTargetNotWritable(target, existing)) {
        setError(error, QStringLiteral("target is not writable"));
        return false;
    }

    PosixTemp temp;
    temp.path = dir + "/.cn-XXXXXX";
    temp.fd = ::mkstemp(temp.path.data());
    if (temp.fd < 0) {
        setError(error, posixError(QStringLiteral("cannot create temporary file")));
        temp.path.clear();
        return false;
    }
    const int flags = ::fcntl(temp.fd, F_GETFD);
    if (flags >= 0) {
        ::fcntl(temp.fd, F_SETFD, flags | FD_CLOEXEC);
    }

    if (!writeFully(temp.fd, bytes, error)) {
        return false;
    }
    if (!fsyncFd(temp.fd, error)) {
        return false;
    }

    if (targetExists && S_ISREG(existing.st_mode)) {
        if (::fchmod(temp.fd, existing.st_mode & 07777) != 0) {
            setError(error, posixError(QStringLiteral("cannot preserve file permissions")));
            return false;
        }
        if (!fsyncFd(temp.fd, error)) {
            return false;
        }
    }

    abortIfRequested("after_fsync");

    if (::close(temp.fd) != 0) {
        temp.fd = -1;
        setError(error, posixError(QStringLiteral("cannot close temporary file")));
        return false;
    }
    temp.fd = -1;

    struct stat now {};
    if (::lstat(target.constData(), &now) == 0 && posixTargetNotWritable(target, now)) {
        setError(error, QStringLiteral("target is not writable"));
        return false;
    }

    if (::rename(temp.path.constData(), target.constData()) != 0) {
        setError(error, posixError(QStringLiteral("cannot replace file")));
        return false;
    }
    temp.keep = true;
    abortIfRequested("after_rename");

    int dirFd = ::open(dir.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (dirFd < 0) {
        setError(error, posixError(QStringLiteral("cannot open parent directory to flush")));
        return false;
    }
    bool dirOk = true;
    QString dirError;
    if (!fsyncFd(dirFd, &dirError)) {
        dirOk = false;
        setError(error, dirError);
    }
    ::close(dirFd);
    return dirOk;
}

#endif

} // namespace cimplenote_safewrite_detail

inline bool SafeWrite::write(const QString &path, const QByteArray &bytes, QString *error)
{
    if (path.isEmpty()) {
        cimplenote_safewrite_detail::setError(error, QStringLiteral("path is empty"));
        return false;
    }
#ifdef Q_OS_WIN
    return cimplenote_safewrite_detail::writeWindows(path, bytes, error);
#else
    return cimplenote_safewrite_detail::writePosix(path, bytes, error);
#endif
}

#endif
