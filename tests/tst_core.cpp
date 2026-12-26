#include "../src/core/Document.h"
#include "../src/storage/FileLoader.h"
#include "MainWindow.h"

#include <QAction>
#include <QByteArray>
#include <QFile>
#include <QKeySequence>
#include <QPlainTextEdit>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QToolBar>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

class CoreTest : public QObject
{
    Q_OBJECT

private slots:
    void sizeModeThresholds();
    void sizeModeFromDocument();
    void dirtyStateAndSignal();
    void lineEndingRoundTrip();
    void fastModeNoticeAndLimits();
    void chromeFreeShortcuts();
    void mainWindowRejectsTruncatedUtf8();
    void mainWindowFastMode();
    void mainWindowMixedLineEndingsSave();
    void mainWindowSymlinkSaveLeavesTarget();
};

void CoreTest::sizeModeThresholds()
{
    QCOMPARE(Document::sizeModeForByteCount(0), Document::SizeMode::Normal);
    QCOMPARE(Document::sizeModeForByteCount(Document::largeThresholdBytes() - 1),
             Document::SizeMode::Normal);
    QCOMPARE(Document::sizeModeForByteCount(Document::largeThresholdBytes()),
             Document::SizeMode::Large);
    QCOMPARE(Document::sizeModeForByteCount(Document::fastThresholdBytes() - 1),
             Document::SizeMode::Large);
    QCOMPARE(Document::sizeModeForByteCount(Document::fastThresholdBytes()),
             Document::SizeMode::Fast);
}

void CoreTest::sizeModeFromDocument()
{
    Document document;
    QCOMPARE(document.sizeMode(), Document::SizeMode::Normal);

    QSignalSpy spy(&document, &Document::sizeModeChanged);
    document.setUtf8(QByteArray(static_cast<qsizetype>(Document::largeThresholdBytes()), 'a'),
                     FileLoader::LineEnding::Lf);
    QCOMPARE(document.sizeMode(), Document::SizeMode::Large);
    QCOMPARE(spy.size(), 1);

    document.setUtf8(QByteArray(static_cast<qsizetype>(Document::fastThresholdBytes()), 'b'),
                     FileLoader::LineEnding::Lf);
    QCOMPARE(document.sizeMode(), Document::SizeMode::Fast);
    QCOMPARE(spy.size(), 2);
}

void CoreTest::dirtyStateAndSignal()
{
    Document document;
    QVERIFY(!document.isDirty());
    QSignalSpy spy(&document, &Document::dirtyChanged);
    document.setDirty(true);
    QVERIFY(document.isDirty());
    QCOMPARE(spy.size(), 1);
    QCOMPARE(spy.at(0).at(0).toBool(), true);
    document.setDirty(true);
    QCOMPARE(spy.size(), 1);
    document.setDirty(false);
    QVERIFY(!document.isDirty());
    QCOMPARE(spy.size(), 2);
}

void CoreTest::lineEndingRoundTrip()
{
    Document document;
    const QByteArray crlf = QByteArrayLiteral("one\r\ntwo\r\n");
    document.setUtf8(crlf, FileLoader::LineEnding::Crlf);
    QCOMPARE(document.lineEnding(), FileLoader::LineEnding::Crlf);
    QCOMPARE(document.utf8(), crlf);
    document.setText(QStringLiteral("one\ntwo\n"));
    QCOMPARE(document.utf8(), crlf);
}

void CoreTest::fastModeNoticeAndLimits()
{
    Document document;
    document.setUtf8(QByteArray(static_cast<qsizetype>(Document::fastThresholdBytes()), 'x'),
                     FileLoader::LineEnding::Lf);
    QCOMPARE(document.sizeMode(), Document::SizeMode::Fast);
    QVERIFY(!document.sizeModeNotice().isEmpty());
    QVERIFY(!document.highlightingEnabled());
    QCOMPARE(document.undoLimit(), 1);

    document.setUtf8(QByteArrayLiteral("small"), FileLoader::LineEnding::Lf);
    QCOMPARE(document.sizeMode(), Document::SizeMode::Normal);
    QVERIFY(document.sizeModeNotice().isEmpty());
    QVERIFY(document.highlightingEnabled());
    QCOMPARE(document.undoLimit(), -1);
}

void CoreTest::chromeFreeShortcuts()
{
    MainWindow window;
    QCOMPARE(window.windowTitle(), QStringLiteral("Untitled - CimpleNote"));
    QCOMPARE(window.objectName(), QStringLiteral("mainWindow"));
    QVERIFY(window.menuWidget() == nullptr);
    QVERIFY(window.findChildren<QToolBar *>().isEmpty());

    QAction *openAction = window.findChild<QAction *>(QStringLiteral("openAction"));
    QAction *saveAction = window.findChild<QAction *>(QStringLiteral("saveAction"));
    QAction *saveAsAction = window.findChild<QAction *>(QStringLiteral("saveAsAction"));
    QVERIFY(openAction != nullptr);
    QVERIFY(saveAction != nullptr);
    QVERIFY(saveAsAction != nullptr);
    QCOMPARE(openAction->shortcut(), QKeySequence::Open);
    QCOMPARE(saveAction->shortcut(), QKeySequence::Save);
    QCOMPARE(saveAsAction->shortcut(), QKeySequence::SaveAs);
    QVERIFY(window.actions().contains(openAction));
    QVERIFY(window.actions().contains(saveAction));
    QVERIFY(window.actions().contains(saveAsAction));

    QPlainTextEdit *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    QVERIFY(editor != nullptr);
    QCOMPARE(editor->toPlainText(), QString());
}

namespace {

bool writeFile(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    return file.write(bytes) == static_cast<qint64>(bytes.size());
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.readAll();
}

} // namespace

void CoreTest::mainWindowRejectsTruncatedUtf8()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("trunc.txt"));
    QVERIFY(writeFile(path, QByteArray::fromHex("e0")));
    MainWindow window;
    QString error;
    QVERIFY(!window.loadFromPath(path, &error));
    QVERIFY(error.contains(QStringLiteral("UTF-8")));
    QPlainTextEdit *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    QVERIFY(editor != nullptr);
    QCOMPARE(editor->toPlainText(), QString());
}

void CoreTest::mainWindowFastMode()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("fast.txt"));
    QVERIFY(writeFile(path, QByteArray(static_cast<qsizetype>(Document::fastThresholdBytes()), 'x')));
    MainWindow window;
    QString error;
    QVERIFY2(window.loadFromPath(path, &error), qPrintable(error));
    QCOMPARE(window.undoLimit(), 1);
    QVERIFY(!window.highlightingEnabled());
    QVERIFY(!window.sizeModeNotice().isEmpty());
    QPlainTextEdit *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    QVERIFY(editor != nullptr);
    QVERIFY(!editor->isUndoRedoEnabled());
    QCOMPARE(editor->property("sizeModeNotice").toString(), window.sizeModeNotice());
}

void CoreTest::mainWindowMixedLineEndingsSave()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("mixed.txt"));
    const QByteArray original = QByteArrayLiteral("unix\nwindows\r\n");
    QVERIFY(writeFile(path, original));
    MainWindow window;
    QString error;
    QVERIFY2(window.loadFromPath(path, &error), qPrintable(error));
    QVERIFY2(window.saveToPath(path, &error), qPrintable(error));
    QCOMPARE(readFile(path), original);

    QPlainTextEdit *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    QVERIFY(editor != nullptr);
    editor->setPlainText(QStringLiteral("UNIX\nwindows\n"));
    QVERIFY2(window.saveToPath(path, &error), qPrintable(error));
    QCOMPARE(readFile(path), QByteArrayLiteral("UNIX\nwindows\r\n"));
}

void CoreTest::mainWindowSymlinkSaveLeavesTarget()
{
#ifdef Q_OS_WIN
    QSKIP("POSIX symlink save is the QSaveFile follow-through case");
#else
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString target = dir.filePath(QStringLiteral("real.txt"));
    const QString link = dir.filePath(QStringLiteral("link.txt"));
    const QByteArray original = QByteArrayLiteral("KEEP-TARGET");
    QVERIFY(writeFile(target, original));
    QCOMPARE(::symlink(QFile::encodeName(target).constData(),
                       QFile::encodeName(link).constData()),
             0);
    MainWindow window;
    QString error;
    QVERIFY2(window.loadFromPath(target, &error), qPrintable(error));
    QPlainTextEdit *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    QVERIFY(editor != nullptr);
    editor->setPlainText(QStringLiteral("NEW"));
    QVERIFY2(window.saveToPath(link, &error), qPrintable(error));
    QCOMPARE(readFile(target), original);
    QCOMPARE(readFile(link), QByteArrayLiteral("NEW"));
#endif
}

QTEST_MAIN(CoreTest)
#include "tst_core.moc"
