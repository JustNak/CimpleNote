#include "../ci/perf/PerfMeasure.h"
#include "MainWindow.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QList>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTextCursor>
#include <QWidget>

#include <cstdio>

class PerfEditorTest : public QObject
{
    Q_OBJECT

private slots:
    void measuresEditor();
};

namespace {

QPlainTextEdit *editorOf(MainWindow *window)
{
    return window->findChild<QPlainTextEdit *>(QStringLiteral("editor"));
}

QString makeLineDocument(int lineCount)
{
    QString text;
    text.reserve(lineCount * 72);
    for (int i = 0; i < lineCount; ++i) {
        text.append(QStringLiteral("L%1 caf\u00e9 UTF-8 CimpleNote editor line.\n")
                        .arg(i, 5, 10, QLatin1Char('0')));
    }
    return text;
}

QByteArray makeFileLine(int lineIndex)
{
    QByteArray line;
    line.reserve(1024);
    line += "CimpleNote-perf-";
    line += QByteArray::number(lineIndex);
    line += ((lineIndex % 16) == 0) ? " caf\xC3\xA9 \xE2\x80\x94 UTF-8 " : " ascii ";
    while (line.size() < 1023) {
        line += 'x';
    }
    line += '\n';
    return line;
}

bool writeSizedUtf8File(const QString &path, qint64 sizeBytes)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    qint64 written = 0;
    int lineIndex = 0;
    while (written < sizeBytes) {
        const QByteArray line = makeFileLine(lineIndex);
        ++lineIndex;
        const qint64 remain = sizeBytes - written;
        if (remain >= static_cast<qint64>(line.size())) {
            if (file.write(line) != static_cast<qint64>(line.size())) {
                return false;
            }
            written += static_cast<qint64>(line.size());
            continue;
        }
        const QByteArray tail(static_cast<int>(remain), 'x');
        if (file.write(tail) != remain) {
            return false;
        }
        written += remain;
    }
    return file.flush();
}

bool flushThenArm(cimplenote_perf::PaintProbe *probe)
{
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    probe->arm();
    return true;
}

double paintTimeoutMs(qint64 fileBytes)
{
    if (fileBytes >= (static_cast<qint64>(40) * 1024 * 1024)) {
        return cimplenote_perf::reducedIterations() ? 120000.0 : 30000.0;
    }
    if (fileBytes >= (static_cast<qint64>(8) * 1024 * 1024)) {
        return cimplenote_perf::reducedIterations() ? 60000.0 : 15000.0;
    }
    return 5000.0;
}

double measureOpenMs(QPlainTextEdit *editor,
                     cimplenote_perf::PaintProbe *probe,
                     const QString &path,
                     qint64 sizeBytes,
                     QByteArray *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = QByteArray("FAIL could not open generated UTF-8 file");
        return 0.0;
    }
    const QByteArray bytes = file.readAll();
    if (static_cast<qint64>(bytes.size()) != sizeBytes) {
        *error = QByteArray("FAIL generated UTF-8 file size mismatch");
        return 0.0;
    }
    flushThenArm(probe);
    QElapsedTimer timer;
    timer.start();
    editor->setPlainText(QString::fromUtf8(bytes));
    const int timeout = static_cast<int>(paintTimeoutMs(sizeBytes));
    if (!cimplenote_perf::waitForPaint(probe, timeout)) {
        *error = QByteArray("FAIL editor paint after load did not arrive");
        return 0.0;
    }
    return cimplenote_perf::nsecsToMs(timer.nsecsElapsed());
}

} // namespace

void PerfEditorTest::measuresEditor()
{
    MainWindow window;
    window.resize(800, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    QPlainTextEdit *editor = editorOf(&window);
    QVERIFY2(editor != nullptr, "FAIL editor QPlainTextEdit is missing");
    editor->setFocus();
    QVERIFY2(QTest::qWaitForWindowActive(&window, 5000) || editor->hasFocus() || window.isActiveWindow()
                 || QGuiApplication::platformName() == QStringLiteral("offscreen"),
             "FAIL editor window is not ready");

    cimplenote_perf::PaintProbe probe;
    QWidget *viewport = editor->viewport();
    QVERIFY2(viewport != nullptr, "FAIL editor viewport is missing");
    viewport->installEventFilter(&probe);

    const QByteArray sha = cimplenote_perf::resolveSha(cimplenote_perf::findCimpleNote());
    QVERIFY2(!sha.isEmpty(), "FAIL git SHA is empty");

    const QString lines = makeLineDocument(10000);
    QVERIFY2(!lines.isEmpty(), "FAIL 10000-line document is empty");
    flushThenArm(&probe);
    editor->setPlainText(lines);
    QVERIFY2(cimplenote_perf::waitForPaint(&probe, 15000),
             "FAIL 10000-line document did not paint");
    QVERIFY2(editor->document()->blockCount() >= 10000,
             "FAIL generated document does not have 10000 lines");

    editor->moveCursor(QTextCursor::End);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);

    const int keyWarm = cimplenote_perf::warmupCount();
    const int keyRounds = cimplenote_perf::measuredCount();
    const int keysPerRound = cimplenote_perf::reducedIterations() ? 8 : 20;
    std::vector<double> keySamples;
    keySamples.reserve(static_cast<size_t>(keyRounds * keysPerRound));
    const QList<Qt::Key> keys{Qt::Key_A, Qt::Key_B, Qt::Key_C, Qt::Key_Space, Qt::Key_X};
    const int keyTotal = keyWarm + (keyRounds * keysPerRound);
    for (int i = 0; i < keyTotal; ++i) {
        flushThenArm(&probe);
        const int keyIndex = i % static_cast<int>(keys.size());
        QTest::keyClick(editor, keys.at(keyIndex), Qt::NoModifier, 0);
        QVERIFY2(cimplenote_perf::waitForPaint(&probe, 5000),
                 "FAIL keystroke did not produce a paint event");
        const double ms = cimplenote_perf::nsecsToMs(probe.paintNsecs());
        QVERIFY2(cimplenote_perf::isMeasurable(ms), "FAIL keystroke-to-paint is unmeasurable");
        if (i >= keyWarm) {
            keySamples.push_back(ms);
        }
    }
    const double keyP99 = cimplenote_perf::percentile(keySamples, 0.99);
    QVERIFY2(cimplenote_perf::printPerf("tst_perf_editor", "keystroke_p99", keyP99, "ms", sha),
             "FAIL missing PERF line for keystroke_p99");

    QScrollBar *bar = editor->verticalScrollBar();
    QVERIFY2(bar != nullptr, "FAIL editor vertical scrollbar is missing");
    bar->setValue(bar->minimum());
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    QVERIFY2(bar->maximum() > bar->minimum(),
             "FAIL 10000-line document is not scrollable");
    int delta = bar->singleStep();
    if (delta < 1) {
        delta = bar->pageStep();
    }
    if (delta < 1) {
        delta = 1;
    }
    std::vector<double> scrollSamples;
    const int scrollWarm = cimplenote_perf::warmupCount();
    const int scrollN = cimplenote_perf::measuredCount();
    const int scrollTotal = scrollWarm + scrollN;
    for (int i = 0; i < scrollTotal; ++i) {
        const int before = bar->value();
        int next = before + delta;
        if (next > bar->maximum()) {
            next = bar->minimum();
        }
        if (next == before) {
            next = before + 1;
        }
        flushThenArm(&probe);
        bar->setValue(next);
        QVERIFY2(bar->value() != before, "FAIL scroll step did not move the viewport");
        QVERIFY2(cimplenote_perf::waitForPaint(&probe, 5000),
                 "FAIL scroll step did not produce a paint event");
        const double ms = cimplenote_perf::nsecsToMs(probe.paintNsecs());
        QVERIFY2(cimplenote_perf::isMeasurable(ms), "FAIL scroll step time is unmeasurable");
        if (i >= scrollWarm) {
            scrollSamples.push_back(ms);
        }
    }
    const double scrollMs = cimplenote_perf::medianOf(scrollSamples);
    QVERIFY2(cimplenote_perf::printPerf("tst_perf_editor", "scroll_step", scrollMs, "ms", sha),
             "FAIL missing PERF line for scroll_step");

    QTemporaryDir temp;
    QVERIFY2(temp.isValid(), "FAIL could not create a temp dir for generated files");
    struct SizedFile {
        const char *metric;
        qint64 bytes;
        bool large;
    };
    const SizedFile files[] = {
        {"open_1mb", static_cast<qint64>(1024) * 1024, false},
        {"open_10mb", static_cast<qint64>(10) * 1024 * 1024, true},
        {"open_50mb", static_cast<qint64>(50) * 1024 * 1024, true},
    };
    double rssAfterLarge = 0.0;
    for (const SizedFile &item : files) {
        const QString path = temp.filePath(QStringLiteral("%1.txt").arg(QLatin1String(item.metric)));
        QVERIFY2(writeSizedUtf8File(path, item.bytes), "FAIL could not write generated UTF-8 file");
        QVERIFY2(QFileInfo(path).size() == item.bytes, "FAIL generated UTF-8 file size is wrong");
        const int warm = item.large ? cimplenote_perf::largeFileWarmups() : cimplenote_perf::warmupCount();
        const int runs = item.large ? cimplenote_perf::largeFileMeasured() : cimplenote_perf::measuredCount();
        std::vector<double> opens;
        opens.reserve(static_cast<size_t>(runs));
        const int total = warm + runs;
        for (int i = 0; i < total; ++i) {
            editor->clear();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            QByteArray error;
            const double ms = measureOpenMs(editor, &probe, path, item.bytes, &error);
            QVERIFY2(error.isEmpty(), error.constData());
            QVERIFY2(cimplenote_perf::isMeasurable(ms), "FAIL open/load time is unmeasurable");
            if (i >= warm) {
                opens.push_back(ms);
            }
        }
        const double openMs = cimplenote_perf::medianOf(opens);
        QVERIFY2(cimplenote_perf::printPerf("tst_perf_editor", item.metric, openMs, "ms", sha),
                 "FAIL missing PERF line for an open/load metric");
        if (item.bytes == files[2].bytes) {
            rssAfterLarge = cimplenote_perf::peakRssKb(0);
        }
    }
    QVERIFY2(cimplenote_perf::isMeasurable(rssAfterLarge),
             "FAIL peak RSS after the large document is unmeasurable");
    QVERIFY2(cimplenote_perf::printPerf("tst_perf_editor", "peak_rss", rssAfterLarge, "kb", sha),
             "FAIL missing PERF line for peak_rss");
}

QTEST_MAIN(PerfEditorTest)
#include "tst_perf_editor.moc"
