#ifndef CIMPLENOTE_FILELOADER_H
#define CIMPLENOTE_FILELOADER_H

#include <QByteArray>
#include <QFile>
#include <QList>
#include <QString>
#include <QtGlobal>

#include <cstring>
#include <limits>
#include <string>
#include <utility>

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

class FileLoader
{
public:
    enum class LineEnding {
        Lf,
        Crlf,
        Mixed
    };

    struct Load {
        QByteArray utf8;
        LineEnding lineEnding = LineEnding::Lf;
    };

    static constexpr qsizetype chunkBytes()
    {
        return 256 * 1024;
    }

    static bool load(const QString &path, Load *out, QString *error);
    static bool analyze(const QByteArray &utf8, LineEnding *lineEnding, QString *error);
    static QByteArray encode(const QString &text, LineEnding lineEnding);
    static QByteArray encode(const QString &text,
                             LineEnding lineEnding,
                             const QByteArray &originalUtf8);
    static QString lineEndingName(LineEnding lineEnding);

private:
    FileLoader() = delete;
};

namespace cimplenote_fileloader_detail {

inline void setError(QString *error, const QString &message)
{
    if (error != nullptr) {
        *error = message;
    }
}

inline bool sizeFitsArray(qint64 size, QString *error)
{
    if (size < 0) {
        setError(error, QStringLiteral("file size is negative"));
        return false;
    }
    if (size > static_cast<qint64>(std::numeric_limits<qsizetype>::max())) {
        setError(error, QStringLiteral("file is too large to load"));
        return false;
    }
    return true;
}

struct Utf8Scan {
    quint32 codepoint = 0;
    int need = 0;
    quint32 minCodepoint = 0;
    unsigned char nextMin = 0x80;
    unsigned char nextMax = 0xBF;
    bool prevCr = false;
    bool sawLf = false;
    bool sawCrlf = false;
    bool sawLoneCr = false;

    void noteByte(unsigned char byte)
    {
        if (byte == static_cast<unsigned char>('\n')) {
            if (prevCr) {
                sawCrlf = true;
                prevCr = false;
            } else {
                sawLf = true;
            }
            return;
        }
        if (prevCr) {
            sawLoneCr = true;
            prevCr = false;
        }
        if (byte == static_cast<unsigned char>('\r')) {
            prevCr = true;
        }
    }

    void finishEndings()
    {
        if (prevCr) {
            sawLoneCr = true;
            prevCr = false;
        }
    }

    FileLoader::LineEnding lineEnding() const
    {
        if (sawLoneCr || (sawLf && sawCrlf)) {
            return FileLoader::LineEnding::Mixed;
        }
        if (sawCrlf) {
            return FileLoader::LineEnding::Crlf;
        }
        return FileLoader::LineEnding::Lf;
    }

    bool feed(const char *data, qsizetype size, QString *error)
    {
        const auto *bytes = reinterpret_cast<const unsigned char *>(data);
        for (qsizetype i = 0; i < size; ++i) {
            const unsigned char byte = bytes[static_cast<size_t>(i)];
            noteByte(byte);
            if (need == 0) {
                if (byte <= 0x7Fu) {
                    continue;
                }
                if (byte < 0xC2u || byte > 0xF4u) {
                    setError(error, QStringLiteral("invalid UTF-8"));
                    return false;
                }
                if (byte < 0xE0u) {
                    need = 1;
                    codepoint = byte & 0x1Fu;
                    minCodepoint = 0x80u;
                    nextMin = 0x80u;
                    nextMax = 0xBFu;
                } else if (byte < 0xF0u) {
                    need = 2;
                    codepoint = byte & 0x0Fu;
                    minCodepoint = 0x800u;
                    if (byte == 0xE0u) {
                        nextMin = 0xA0u;
                        nextMax = 0xBFu;
                    } else if (byte == 0xEDu) {
                        nextMin = 0x80u;
                        nextMax = 0x9Fu;
                    } else {
                        nextMin = 0x80u;
                        nextMax = 0xBFu;
                    }
                } else {
                    need = 3;
                    codepoint = byte & 0x07u;
                    minCodepoint = 0x10000u;
                    if (byte == 0xF0u) {
                        nextMin = 0x90u;
                        nextMax = 0xBFu;
                    } else if (byte == 0xF4u) {
                        nextMin = 0x80u;
                        nextMax = 0x8Fu;
                    } else {
                        nextMin = 0x80u;
                        nextMax = 0xBFu;
                    }
                }
                continue;
            }
            if (byte < nextMin || byte > nextMax) {
                setError(error, QStringLiteral("invalid UTF-8"));
                return false;
            }
            codepoint = (codepoint << 6) | (byte & 0x3Fu);
            --need;
            nextMin = 0x80u;
            nextMax = 0xBFu;
            if (need == 0) {
                if (codepoint < minCodepoint || codepoint > 0x10FFFFu
                    || (codepoint >= 0xD800u && codepoint <= 0xDFFFu)) {
                    setError(error, QStringLiteral("invalid UTF-8"));
                    return false;
                }
            }
        }
        return true;
    }

    bool finish(QString *error)
    {
        finishEndings();
        if (need != 0) {
            setError(error, QStringLiteral("invalid UTF-8"));
            return false;
        }
        return true;
    }
};

#ifdef Q_OS_WIN

inline QString winError(const QString &prefix)
{
    const DWORD code = GetLastError();
    return prefix + QStringLiteral(" (win32 ") + QString::number(code) + QLatin1Char(')');
}

class WinHandle {
public:
    HANDLE handle = INVALID_HANDLE_VALUE;

    ~WinHandle()
    {
        if (handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle);
        }
    }
};

inline bool readAllWindows(const QString &path, QByteArray *out, Utf8Scan *scan, QString *error)
{
    const std::wstring wide = path.toStdWString();
    WinHandle file;
    file.handle = CreateFileW(
        wide.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr);
    if (file.handle == INVALID_HANDLE_VALUE) {
        setError(error, winError(QStringLiteral("cannot open file")));
        return false;
    }
    if (GetFileType(file.handle) != FILE_TYPE_DISK) {
        setError(error, QStringLiteral("path is not a regular file"));
        return false;
    }

    LARGE_INTEGER size{};
    if (GetFileSizeEx(file.handle, &size) == 0) {
        setError(error, winError(QStringLiteral("cannot read file size")));
        return false;
    }
    if (!sizeFitsArray(size.QuadPart, error)) {
        return false;
    }

    const qsizetype total = static_cast<qsizetype>(size.QuadPart);
    out->resize(total);
    qsizetype offset = 0;
    while (offset < total) {
        const qsizetype remaining = total - offset;
        DWORD chunk = static_cast<DWORD>(FileLoader::chunkBytes());
        if (remaining < static_cast<qsizetype>(chunk)) {
            chunk = static_cast<DWORD>(remaining);
        }
        DWORD got = 0;
        const BOOL ok = ReadFile(file.handle, out->data() + offset, chunk, &got, nullptr);
        if (ok == 0 || got == 0) {
            out->clear();
            setError(error, winError(QStringLiteral("cannot read file")));
            return false;
        }
        if (!scan->feed(out->constData() + offset, static_cast<qsizetype>(got), error)) {
            out->clear();
            return false;
        }
        offset += static_cast<qsizetype>(got);
    }
    return true;
}

#else

inline QString posixError(const QString &prefix)
{
    return prefix + QStringLiteral(": ") + QString::fromLocal8Bit(std::strerror(errno));
}

class PosixFd {
public:
    int fd = -1;

    ~PosixFd()
    {
        if (fd >= 0) {
            ::close(fd);
        }
    }
};

inline bool readAllPosix(const QString &path, QByteArray *out, Utf8Scan *scan, QString *error)
{
    const QByteArray encoded = QFile::encodeName(path);
    PosixFd file;
    file.fd = ::open(encoded.constData(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if (file.fd < 0) {
        setError(error, posixError(QStringLiteral("cannot open file")));
        return false;
    }

    struct stat st {};
    if (::fstat(file.fd, &st) != 0) {
        setError(error, posixError(QStringLiteral("cannot read file size")));
        return false;
    }
    if (!S_ISREG(st.st_mode)) {
        setError(error, QStringLiteral("path is not a regular file"));
        return false;
    }
    if (!sizeFitsArray(static_cast<qint64>(st.st_size), error)) {
        return false;
    }

    const int flags = ::fcntl(file.fd, F_GETFL);
    if (flags >= 0) {
        ::fcntl(file.fd, F_SETFL, flags & ~O_NONBLOCK);
    }

#if defined(POSIX_FADV_SEQUENTIAL)
    ::posix_fadvise(file.fd, 0, 0, POSIX_FADV_SEQUENTIAL);
#endif

    const qsizetype total = static_cast<qsizetype>(st.st_size);
    out->resize(total);
    qsizetype offset = 0;
    while (offset < total) {
        qsizetype remaining = total - offset;
        if (remaining > FileLoader::chunkBytes()) {
            remaining = FileLoader::chunkBytes();
        }
        const ssize_t got = ::read(file.fd, out->data() + offset, static_cast<size_t>(remaining));
        if (got < 0) {
            if (errno == EINTR) {
                continue;
            }
            out->clear();
            setError(error, posixError(QStringLiteral("cannot read file")));
            return false;
        }
        if (got == 0) {
            out->clear();
            setError(error, QStringLiteral("file shrank while reading"));
            return false;
        }
        if (!scan->feed(out->constData() + offset, static_cast<qsizetype>(got), error)) {
            out->clear();
            return false;
        }
        offset += static_cast<qsizetype>(got);
    }
    return true;
}

#endif

inline QByteArray encodeCrlf(const QByteArray &utf8)
{
    qsizetype extra = 0;
    for (qsizetype i = 0; i < utf8.size(); ++i) {
        if (utf8.at(i) == '\n' && (i == 0 || utf8.at(i - 1) != '\r')) {
            ++extra;
        }
    }
    QByteArray out;
    out.resize(utf8.size() + extra);
    qsizetype o = 0;
    for (qsizetype i = 0; i < utf8.size(); ++i) {
        if (utf8.at(i) == '\n' && (i == 0 || utf8.at(i - 1) != '\r')) {
            out[o] = '\r';
            ++o;
        }
        out[o] = utf8.at(i);
        ++o;
    }
    return out;
}

inline QByteArray encodeMixed(const QString &text, const QByteArray &originalUtf8)
{
    if (!originalUtf8.isEmpty() && QString::fromUtf8(originalUtf8) == text) {
        return originalUtf8;
    }

    QList<QByteArray> endings;
    const char *p = originalUtf8.constData();
    const char *const end = p + originalUtf8.size();
    while (p < end) {
        if (*p == '\r' && (p + 1) < end && *(p + 1) == '\n') {
            endings.append(QByteArrayLiteral("\r\n"));
            p += 2;
        } else if (*p == '\n' || *p == '\r') {
            endings.append(QByteArray(1, *p));
            ++p;
        } else {
            ++p;
        }
    }

    const QByteArray utf8 = text.toUtf8();
    QByteArray out;
    out.reserve(utf8.size() + endings.size());
    qsizetype lineIndex = 0;
    qsizetype start = 0;
    for (qsizetype i = 0; i <= utf8.size(); ++i) {
        if (i != utf8.size() && utf8.at(i) != '\n') {
            continue;
        }
        out.append(utf8.constData() + start, i - start);
        if (i < utf8.size()) {
            if (lineIndex < endings.size()) {
                out.append(endings.at(lineIndex));
            } else {
                out.append('\n');
            }
            ++lineIndex;
        }
        start = i + 1;
    }
    return out;
}

} // namespace cimplenote_fileloader_detail

inline bool FileLoader::analyze(const QByteArray &utf8, LineEnding *lineEnding, QString *error)
{
    cimplenote_fileloader_detail::Utf8Scan scan;
    if (!scan.feed(utf8.constData(), utf8.size(), error)) {
        return false;
    }
    if (!scan.finish(error)) {
        return false;
    }
    if (lineEnding != nullptr) {
        *lineEnding = scan.lineEnding();
    }
    return true;
}

inline bool FileLoader::load(const QString &path, Load *out, QString *error)
{
    if (out == nullptr) {
        cimplenote_fileloader_detail::setError(error, QStringLiteral("load output is null"));
        return false;
    }
    if (path.isEmpty()) {
        cimplenote_fileloader_detail::setError(error, QStringLiteral("path is empty"));
        return false;
    }

    QByteArray bytes;
    cimplenote_fileloader_detail::Utf8Scan scan;
#ifdef Q_OS_WIN
    if (!cimplenote_fileloader_detail::readAllWindows(path, &bytes, &scan, error)) {
        return false;
    }
#else
    if (!cimplenote_fileloader_detail::readAllPosix(path, &bytes, &scan, error)) {
        return false;
    }
#endif
    if (!scan.finish(error)) {
        return false;
    }
    out->utf8 = std::move(bytes);
    out->lineEnding = scan.lineEnding();
    return true;
}

inline QByteArray FileLoader::encode(const QString &text, LineEnding lineEnding)
{
    return encode(text, lineEnding, QByteArray());
}

inline QByteArray FileLoader::encode(const QString &text,
                                     LineEnding lineEnding,
                                     const QByteArray &originalUtf8)
{
    if (lineEnding == LineEnding::Mixed) {
        return cimplenote_fileloader_detail::encodeMixed(text, originalUtf8);
    }
    const QByteArray utf8 = text.toUtf8();
    if (lineEnding == LineEnding::Crlf) {
        return cimplenote_fileloader_detail::encodeCrlf(utf8);
    }
    return utf8;
}

inline QString FileLoader::lineEndingName(LineEnding lineEnding)
{
    switch (lineEnding) {
    case LineEnding::Lf:
        return QStringLiteral("LF");
    case LineEnding::Crlf:
        return QStringLiteral("CRLF");
    case LineEnding::Mixed:
        return QStringLiteral("Mixed");
    }
    return QStringLiteral("LF");
}

#endif
