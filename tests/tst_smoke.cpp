#include "MainWindow.h"

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QPalette>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QScreen>
#include <QStyle>
#include <QTest>

namespace {

int pixelsDifferentFromBase(const QImage &image, QRgb baseRgb)
{
    int different = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (image.pixel(x, y) != baseRgb) {
                ++different;
            }
        }
    }
    return different;
}

int pixelsIntroducedFromBase(const QImage &before, const QImage &after, QRgb baseRgb)
{
    int introduced = 0;
    for (int y = 0; y < before.height(); ++y) {
        for (int x = 0; x < before.width(); ++x) {
            const QRgb earlier = before.pixel(x, y);
            const QRgb later = after.pixel(x, y);
            if (earlier == baseRgb && later != baseRgb) {
                ++introduced;
            }
        }
    }
    return introduced;
}

QImage grabbedImage(const QPixmap &pixmap)
{
    return pixmap.toImage().convertToFormat(QImage::Format_RGB32);
}

void saveCocoaScreenGrab(MainWindow &window, const QString &directory)
{
    if (QGuiApplication::platformName() != QLatin1String("cocoa")) {
        qInfo().noquote() << "screen grab not attempted; platformName="
                          << QGuiApplication::platformName();
        return;
    }

    QScreen *screen = window.screen();
    if (screen == nullptr) {
        qInfo().noquote() << "QScreen::grabWindow failed: window.screen() is null";
        return;
    }

    const QPixmap screenGrab = screen->grabWindow(window.winId());
    if (screenGrab.isNull()) {
        qInfo().noquote() << "QScreen::grabWindow failed: returned a null pixmap";
        return;
    }

    const QString screenPath = QDir(directory).filePath(QStringLiteral("tst_smoke_screen.png"));
    if (!screenGrab.save(screenPath, "PNG")) {
        qInfo().noquote() << "QScreen::grabWindow failed: could not save" << screenPath;
        return;
    }

    qInfo().noquote() << "saved screen grab" << screenPath
                      << screenGrab.width() << "x" << screenGrab.height();
}

} // namespace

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
    QCOMPARE(static_cast<QWidget *>(editor), window.centralWidget());
    QCOMPARE(editor->toPlainText(), QStringLiteral(""));

    const QColor base = editor->palette().color(QPalette::Base);
    qInfo().noquote() << "platformName=" << QGuiApplication::platformName()
                      << "style=" << window.style()->name()
                      << "paletteBase=" << base.name(QColor::HexRgb);

    const QImage emptyImage = grabbedImage(window.grab());
    const QRgb baseRgb = base.rgb();
    const int emptyNonBasePixels = pixelsDifferentFromBase(emptyImage, baseRgb);
    qInfo().noquote() << "emptyNonBasePixels=" << emptyNonBasePixels;

    QTest::keyClicks(editor, QStringLiteral("CimpleNote grab"), Qt::NoModifier, 0);
    QCoreApplication::processEvents();

    const QPixmap grab = window.grab();
    QVERIFY(!grab.isNull());
    const QImage textImage = grabbedImage(grab);
    QCOMPARE(textImage.size(), emptyImage.size());

    const int nonBasePixels = pixelsDifferentFromBase(textImage, baseRgb);
    const int introducedPixels = pixelsIntroducedFromBase(emptyImage, textImage, baseRgb);
    qInfo().noquote() << "textNonBasePixels=" << nonBasePixels
                      << "pixelsDifferentFromBase=" << introducedPixels;
    QVERIFY2(nonBasePixels >= 50,
             "fewer than 50 pixels differ from the editor base colour");
    QVERIFY2(introducedPixels >= 50,
             "fewer than 50 pixels differ from the editor base colour");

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

    saveCocoaScreenGrab(window, directory);
}

QTEST_MAIN(SmokeTest)
#include "tst_smoke.moc"
