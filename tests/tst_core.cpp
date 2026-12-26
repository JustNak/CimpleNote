#include "../src/core/Document.h"
#include "../src/storage/FileLoader.h"
#include "MainWindow.h"

#include <QAction>
#include <QByteArray>
#include <QKeySequence>
#include <QPlainTextEdit>
#include <QSignalSpy>
#include <QTest>
#include <QToolBar>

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
    QCOMPARE(window.windowTitle(), QStringLiteral("CimpleNote"));
    QCOMPARE(window.objectName(), QStringLiteral("mainWindow"));
    QVERIFY(window.menuWidget() == nullptr);
    QVERIFY(window.findChildren<QToolBar *>().isEmpty());

    QAction *openAction = window.findChild<QAction *>(QStringLiteral("actionOpen"));
    QAction *saveAction = window.findChild<QAction *>(QStringLiteral("actionSave"));
    QAction *saveAsAction = window.findChild<QAction *>(QStringLiteral("actionSaveAs"));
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

QTEST_MAIN(CoreTest)
#include "tst_core.moc"
