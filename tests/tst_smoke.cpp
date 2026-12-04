#include "MainWindow.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QTest>

class SmokeTest : public QObject
{
    Q_OBJECT

private slots:
    void showsEmptyEditor();
};

void SmokeTest::showsEmptyEditor()
{
    MainWindow window;
    window.resize(800, 600);
    window.show();

    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
    QVERIFY(window.isVisible());
    QCOMPARE(window.windowTitle(), QStringLiteral("CimpleNote"));

    QPlainTextEdit *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    QVERIFY(editor != nullptr);
    QCOMPARE(editor->objectName(), QStringLiteral("editor"));
    QCOMPARE(static_cast<QWidget *>(editor), window.centralWidget());
    QCOMPARE(editor->toPlainText(), QStringLiteral(""));

    const QPixmap grab = window.grab();
    QVERIFY(!grab.isNull());

    const QString fromEnvironment = qEnvironmentVariable("CIMPLENOTE_ARTIFACT_DIR");
    const QString directory = fromEnvironment.isEmpty()
        ? QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("artifacts"))
        : fromEnvironment;
    QVERIFY(QDir().mkpath(directory));

    const QString path = QDir(directory).filePath(QStringLiteral("tst_smoke.png"));
    QVERIFY(grab.save(path, "PNG"));

    const QFileInfo saved(path);
    QVERIFY(saved.exists());
    QVERIFY(saved.size() > qint64{0});
}

QTEST_MAIN(SmokeTest)
#include "tst_smoke.moc"
