#include "../ci/perf/PerfMeasure.h"
#include "MainWindow.h"

#include <QFileInfo>
#include <QTest>

class PerfStartupTest : public QObject
{
    Q_OBJECT

private slots:
    void measuresColdStartupAndRss();
};

void PerfStartupTest::measuresColdStartupAndRss()
{
    const QString appPath = cimplenote_perf::findCimpleNote();
    QVERIFY2(!appPath.isEmpty(), "FAIL CimpleNote binary was not found");
    QVERIFY2(QFileInfo::exists(appPath), "FAIL CimpleNote binary is not usable");

    const QByteArray sha = cimplenote_perf::resolveSha(appPath);
    QVERIFY2(!sha.isEmpty(), "FAIL git SHA is empty");

    const int warmups = cimplenote_perf::warmupCount();
    const int measured = cimplenote_perf::measuredCount();
    std::vector<double> times;
    std::vector<double> rssValues;
    times.reserve(static_cast<size_t>(measured));
    rssValues.reserve(static_cast<size_t>(measured));

    const int total = warmups + measured;
    for (int i = 0; i < total; ++i) {
        const cimplenote_perf::SmokeSample sample = cimplenote_perf::runSmokeChild(appPath);
        QVERIFY2(sample.error.isEmpty(), sample.error.constData());
        QVERIFY2(cimplenote_perf::isMeasurable(sample.ms),
                 "FAIL cold startup time is unmeasurable");
        QVERIFY2(cimplenote_perf::isMeasurable(sample.rssKb),
                 "FAIL startup peak RSS is unmeasurable");
        if (i >= warmups) {
            times.push_back(sample.ms);
            rssValues.push_back(sample.rssKb);
        }
    }

    const double startupMs = cimplenote_perf::medianOf(times);
    const double rssKb = cimplenote_perf::medianOf(rssValues);
    QVERIFY2(cimplenote_perf::printPerf("tst_perf_startup", "cold_startup", startupMs, "ms", sha),
             "FAIL missing PERF line for cold_startup");
    QVERIFY2(cimplenote_perf::printPerf("tst_perf_startup", "peak_rss", rssKb, "kb", sha),
             "FAIL missing PERF line for peak_rss");
}

QTEST_MAIN(PerfStartupTest)
#include "tst_perf_startup.moc"
