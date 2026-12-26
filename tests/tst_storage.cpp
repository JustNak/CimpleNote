#include "../src/storage/FileLoader.h"
#include "../src/storage/SafeWrite.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QTest>

#include <cstdio>
#include <cstring>
#include <string>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#include <unistd.h>
#endif

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace {

QByteArray sha256Of(const QByteArray &bytes)
{
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
}

QByteArray readAll(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.readAll();
}

bool writeRaw(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    return file.write(bytes) == static_cast<qint64>(bytes.size());
}

QStringList leftoverTemps(const QString &dirPath)
{
    QDir dir(dirPath);
    return dir.entryList(QStringList{QStringLiteral(".cn-*")},
                         QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
}

QByteArray repeatingAscii(qsizetype size)
{
    QByteArray out(size, 'a');
    for (qsizetype i = 80; i < size; i += 80) {
        out[i] = '\n';
    }
    return out;
}

QByteArray khmerEmoji()
{
    return QByteArrayLiteral("Hello \xE1\x9E\x9F\xE1\x9E\xBD\xE1\x9E\x9F\xE1\x9F\x92"
                             "\xE1\x9E\x8F\xE1\x9E\xB8 \xF0\x9F\x98\x80\n");
}

} // namespace

class StorageTest : public QObject
{
    Q_OBJECT

private slots:
    void sha256RoundTrip_data();
    void sha256RoundTrip();
    void invalidUtf8Rejected();
    void mixedLineEndings();
    void emptyFile();
    void permissionPreserved();
    void readOnlyDirectoryLeavesOriginal();
    void readOnlyTargetLeavesOriginal();
    void fifoIsRejectedWithoutBlocking();
    void symlinkTargetUntouched();
    void mixedLineEndingsPreservedOnEncode();
    void crashDuringSaveLeavesOriginal();
    void loadScalingAndPerf();
};

void StorageTest::sha256RoundTrip_data()
{
    QTest::addColumn<QByteArray>("bytes");
    QTest::addColumn<FileLoader::LineEnding>("ending");

    QTest::newRow("ascii-lf") << QByteArrayLiteral("plain ASCII\nline 2\n")
                              << FileLoader::LineEnding::Lf;
    QTest::newRow("ascii-crlf") << QByteArrayLiteral("plain ASCII\r\nline 2\r\n")
                                << FileLoader::LineEnding::Crlf;
    QTest::newRow("khmer-emoji") << khmerEmoji() << FileLoader::LineEnding::Lf;
}

void StorageTest::sha256RoundTrip()
{
    QFETCH(QByteArray, bytes);
    QFETCH(FileLoader::LineEnding, ending);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("note.txt"));
    QVERIFY(writeRaw(path, bytes));
    const QByteArray before = sha256Of(bytes);

    FileLoader::Load loaded;
    QString error;
    QVERIFY2(FileLoader::load(path, &loaded, &error), qPrintable(error));
    QCOMPARE(loaded.lineEnding, ending);
    QCOMPARE(sha256Of(loaded.utf8), before);

    QVERIFY2(SafeWrite::write(path, loaded.utf8, &error), qPrintable(error));
    QCOMPARE(leftoverTemps(dir.path()), QStringList());
    QCOMPARE(sha256Of(readAll(path)), before);
}

void StorageTest::invalidUtf8Rejected()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QList<QByteArray> samples = {
        QByteArray::fromHex("80"),
        QByteArray::fromHex("c080"),
        QByteArray::fromHex("eda080"),
        QByteArray::fromHex("f4908080"),
        QByteArray::fromHex("ff"),
        QByteArray::fromHex("e0"),
        QByteArray::fromHex("f0808080"),
    };
    int index = 0;
    for (const QByteArray &sample : samples) {
        const QString path = dir.filePath(QStringLiteral("bad-%1.bin").arg(index));
        ++index;
        QVERIFY(writeRaw(path, sample));
        FileLoader::Load loaded;
        loaded.utf8 = QByteArrayLiteral("sentinel");
        loaded.lineEnding = FileLoader::LineEnding::Crlf;
        QString error;
        QVERIFY(!FileLoader::load(path, &loaded, &error));
        QVERIFY(error.contains(QStringLiteral("UTF-8")));
        QCOMPARE(loaded.utf8, QByteArrayLiteral("sentinel"));
        QCOMPARE(loaded.lineEnding, FileLoader::LineEnding::Crlf);
        QVERIFY(!error.contains(QStringLiteral("FFFD")));
        QVERIFY(!error.contains(QChar(0xFFFD)));
    }
}

void StorageTest::mixedLineEndings()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("mixed.txt"));
    const QByteArray bytes = QByteArrayLiteral("unix\nwindows\r\n");
    QVERIFY(writeRaw(path, bytes));
    FileLoader::Load loaded;
    QString error;
    QVERIFY2(FileLoader::load(path, &loaded, &error), qPrintable(error));
    QCOMPARE(loaded.lineEnding, FileLoader::LineEnding::Mixed);
    QCOMPARE(loaded.utf8, bytes);
}

void StorageTest::emptyFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("empty.txt"));
    QVERIFY(writeRaw(path, QByteArray()));
    FileLoader::Load loaded;
    QString error;
    QVERIFY2(FileLoader::load(path, &loaded, &error), qPrintable(error));
    QCOMPARE(loaded.utf8, QByteArray());
    QCOMPARE(loaded.lineEnding, FileLoader::LineEnding::Lf);
}

void StorageTest::permissionPreserved()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("mode.txt"));
    QVERIFY(writeRaw(path, QByteArrayLiteral("old")));

#ifdef Q_OS_UNIX
    QCOMPARE(::chmod(QFile::encodeName(path).constData(), static_cast<mode_t>(0750)), 0);
    QString error;
    QVERIFY2(SafeWrite::write(path, QByteArrayLiteral("new-bytes"), &error), qPrintable(error));
    QCOMPARE(leftoverTemps(dir.path()), QStringList());
    QCOMPARE(readAll(path), QByteArrayLiteral("new-bytes"));
    struct stat st {};
    QCOMPARE(::stat(QFile::encodeName(path).constData(), &st), 0);
    QCOMPARE(static_cast<int>(st.st_mode & 0777), 0750);
#else
    const std::wstring wide = QDir::toNativeSeparators(path).toStdWString();
    QVERIFY(SetFileAttributesW(wide.c_str(), FILE_ATTRIBUTE_HIDDEN) != 0);
    QString error;
    QVERIFY2(SafeWrite::write(path, QByteArrayLiteral("new-bytes"), &error), qPrintable(error));
    QCOMPARE(leftoverTemps(dir.path()), QStringList());
    QCOMPARE(readAll(path), QByteArrayLiteral("new-bytes"));
    const DWORD attributes = GetFileAttributesW(wide.c_str());
    QVERIFY((attributes & FILE_ATTRIBUTE_HIDDEN) != 0);
#endif
}

void StorageTest::readOnlyDirectoryLeavesOriginal()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("keep.txt"));
    const QByteArray original = QByteArrayLiteral("do-not-touch");
    QVERIFY(writeRaw(path, original));
    const QByteArray before = sha256Of(original);

#ifdef Q_OS_UNIX
    if (::geteuid() == 0) {
        QSKIP("root can write through mode 0555 directories");
    }
    QCOMPARE(::chmod(QFile::encodeName(dir.path()).constData(), static_cast<mode_t>(0555)), 0);
    QString error;
    const bool ok = SafeWrite::write(path, QByteArrayLiteral("replacement"), &error);
    QCOMPARE(::chmod(QFile::encodeName(dir.path()).constData(), static_cast<mode_t>(0755)), 0);
    QVERIFY(!ok);
    QVERIFY(!error.isEmpty());
    QCOMPARE(sha256Of(readAll(path)), before);
    QCOMPARE(leftoverTemps(dir.path()), QStringList());
#else
    const std::wstring wide = QDir::toNativeSeparators(path).toStdWString();
    QVERIFY(SetFileAttributesW(wide.c_str(), FILE_ATTRIBUTE_READONLY) != 0);
    QString error;
    const bool ok = SafeWrite::write(path, QByteArrayLiteral("replacement"), &error);
    QVERIFY(SetFileAttributesW(wide.c_str(), FILE_ATTRIBUTE_NORMAL) != 0);
    QVERIFY(!ok);
    QVERIFY(!error.isEmpty());
    QCOMPARE(sha256Of(readAll(path)), before);
    QCOMPARE(leftoverTemps(dir.path()), QStringList());
#endif
}

void StorageTest::readOnlyTargetLeavesOriginal()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("readonly.txt"));
    const QByteArray original = QByteArrayLiteral("byte-identical");
    QVERIFY(writeRaw(path, original));
    const QByteArray before = sha256Of(original);

#ifdef Q_OS_UNIX
    if (::geteuid() == 0) {
        QSKIP("root can write through mode 0444 files");
    }
    QCOMPARE(::chmod(QFile::encodeName(path).constData(), static_cast<mode_t>(0444)), 0);
    QString error;
    const bool ok = SafeWrite::write(path, QByteArrayLiteral("replacement"), &error);
    QCOMPARE(::chmod(QFile::encodeName(path).constData(), static_cast<mode_t>(0644)), 0);
    QVERIFY(!ok);
    QVERIFY(error.contains(QStringLiteral("not writable")));
    QCOMPARE(sha256Of(readAll(path)), before);
    QCOMPARE(leftoverTemps(dir.path()), QStringList());
#else
    const std::wstring wide = QDir::toNativeSeparators(path).toStdWString();
    QVERIFY(SetFileAttributesW(wide.c_str(), FILE_ATTRIBUTE_READONLY) != 0);
    QString error;
    const bool ok = SafeWrite::write(path, QByteArrayLiteral("replacement"), &error);
    QVERIFY(SetFileAttributesW(wide.c_str(), FILE_ATTRIBUTE_NORMAL) != 0);
    QVERIFY(!ok);
    QVERIFY(error.contains(QStringLiteral("not writable")));
    QCOMPARE(sha256Of(readAll(path)), before);
    QCOMPARE(leftoverTemps(dir.path()), QStringList());
#endif
}

void StorageTest::fifoIsRejectedWithoutBlocking()
{
#ifdef Q_OS_WIN
    QSKIP("POSIX FIFO open(O_NONBLOCK) is the hang we guard against");
#else
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("pipe.fifo"));
    QCOMPARE(::mkfifo(QFile::encodeName(path).constData(), static_cast<mode_t>(0600)), 0);
    FileLoader::Load loaded;
    loaded.utf8 = QByteArrayLiteral("sentinel");
    loaded.lineEnding = FileLoader::LineEnding::Crlf;
    QString error;
    QElapsedTimer timer;
    timer.start();
    QVERIFY(!FileLoader::load(path, &loaded, &error));
    QVERIFY(timer.elapsed() < 2000);
    QCOMPARE(error, QStringLiteral("path is not a regular file"));
    QCOMPARE(loaded.utf8, QByteArrayLiteral("sentinel"));
    QCOMPARE(loaded.lineEnding, FileLoader::LineEnding::Crlf);
    QVERIFY(QFile::remove(path));
#endif
}

void StorageTest::symlinkTargetUntouched()
{
#ifdef Q_OS_WIN
    QSKIP("POSIX symlink replace leaves the referent untouched");
#else
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString target = dir.filePath(QStringLiteral("real.txt"));
    const QString link = dir.filePath(QStringLiteral("link.txt"));
    const QByteArray original = QByteArrayLiteral("KEEP-TARGET");
    QVERIFY(writeRaw(target, original));
    QCOMPARE(::symlink(QFile::encodeName(target).constData(),
                       QFile::encodeName(link).constData()),
             0);
    QString error;
    QVERIFY2(SafeWrite::write(link, QByteArrayLiteral("NEW"), &error), qPrintable(error));
    QCOMPARE(readAll(target), original);
    QCOMPARE(readAll(link), QByteArrayLiteral("NEW"));
    QCOMPARE(leftoverTemps(dir.path()), QStringList());
#endif
}

void StorageTest::mixedLineEndingsPreservedOnEncode()
{
    const QByteArray original = QByteArrayLiteral("unix\nwindows\r\n");
    const QString text = QString::fromUtf8(original);
    QCOMPARE(FileLoader::encode(text, FileLoader::LineEnding::Mixed, original), original);
    const QString edited = QStringLiteral("UNIX\nwindows\n");
    QCOMPARE(FileLoader::encode(edited, FileLoader::LineEnding::Mixed, original),
             QByteArrayLiteral("UNIX\nwindows\r\n"));
}

void StorageTest::crashDuringSaveLeavesOriginal()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("crash.txt"));
    const QByteArray original = QByteArrayLiteral("KEEPME");
    QVERIFY(writeRaw(path, original));
    const QByteArray before = sha256Of(original);

    QProcess process;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QString::fromLatin1(SafeWrite::abortEnvVar()), QStringLiteral("after_fsync"));
    env.insert(QStringLiteral("ASAN_OPTIONS"), QStringLiteral("detect_leaks=0:abort_on_error=0"));
    process.setProcessEnvironment(env);
    process.start(QCoreApplication::applicationFilePath(),
                  QStringList{QStringLiteral("--cimplenote-crash-write"),
                              path,
                              QStringLiteral("NEWDATA")});
    QVERIFY2(process.waitForStarted(10000), "crash child failed to start");
    QVERIFY2(process.waitForFinished(10000), "crash child did not finish");
    QCOMPARE(process.exitStatus(), QProcess::NormalExit);
    QCOMPARE(process.exitCode(), 33);

    QCOMPARE(sha256Of(readAll(path)), before);
    const QStringList temps = leftoverTemps(dir.path());
    for (const QString &name : temps) {
        QVERIFY(name != QStringLiteral("crash.txt"));
        QVERIFY(name.startsWith(QStringLiteral(".cn-")));
        QVERIFY(QFile::remove(dir.filePath(name)));
    }
}

void StorageTest::loadScalingAndPerf()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const qsizetype oneMb = 1024 * 1024;
    const qsizetype tenMb = 10 * 1024 * 1024;
    const QString path1 = dir.filePath(QStringLiteral("one.bin"));
    const QString path10 = dir.filePath(QStringLiteral("ten.bin"));
    QVERIFY(writeRaw(path1, repeatingAscii(oneMb)));
    QVERIFY(writeRaw(path10, repeatingAscii(tenMb)));

    FileLoader::Load loaded;
    QString error;
    QVERIFY2(FileLoader::load(path1, &loaded, &error), qPrintable(error));

    QElapsedTimer timer;
    timer.start();
    QVERIFY2(FileLoader::load(path1, &loaded, &error), qPrintable(error));
    const qint64 ns1 = timer.nsecsElapsed();
    QCOMPARE(loaded.utf8.size(), oneMb);

    timer.restart();
    QVERIFY2(FileLoader::load(path10, &loaded, &error), qPrintable(error));
    const qint64 ns10 = timer.nsecsElapsed();
    QCOMPARE(loaded.utf8.size(), tenMb);

    const double ms1 = static_cast<double>(ns1) / 1000000.0;
    const double ms10 = static_cast<double>(ns10) / 1000000.0;
    const double denom = ms1 < 0.001 ? 0.001 : ms1;
    const double ratio = ms10 / denom;
    std::fprintf(stdout, "cimplenote-perf load_1mb_ms=%.3f load_10mb_ms=%.3f ratio=%.3f\n",
                 ms1, ms10, ratio);
    std::fflush(stdout);

    QVERIFY2(ratio <= 15.0, qPrintable(QStringLiteral("O(N) ratio %1 > 15").arg(ratio)));

#if defined(__linux__) && defined(NDEBUG) && !defined(__SANITIZE_ADDRESS__)
    QVERIFY2(ms10 < 150.0, qPrintable(QStringLiteral("10 MB load %1 ms >= 150").arg(ms10)));
#else
    QVERIFY2(ms10 < 5000.0, qPrintable(QStringLiteral("10 MB load %1 ms is unreasonably slow").arg(ms10)));
#endif
}

int runCrashWrite(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    if (argc < 4) {
        return 2;
    }
    const QString path = QString::fromLocal8Bit(argv[2]);
    const QByteArray payload(argv[3]);
    QString error;
    if (!SafeWrite::write(path, payload, &error)) {
        return 3;
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 2 && std::strcmp(argv[1], "--cimplenote-crash-write") == 0) {
        return runCrashWrite(argc, argv);
    }
    QCoreApplication application(argc, argv);
    StorageTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_storage.moc"
