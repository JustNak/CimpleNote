#include "MainWindow.h"

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QFontInfo>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QImage>
#include <QList>
#include <QGlyphRun>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPoint>
#include <QRawFont>
#include <QScreen>
#include <QStyle>
#include <QTest>

#include <cstdio>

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
    const int height = before.height() < after.height() ? before.height() : after.height();
    const int width = before.width() < after.width() ? before.width() : after.width();
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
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

QString hexCode(uint point)
{
    return QStringLiteral("%1").arg(point, 4, 16, QLatin1Char('0')).toUpper();
}

bool pixelIsInk(const QImage &image, int x, int y)
{
    const QRgb pixel = image.pixel(x, y);
    return (qRed(pixel) + qGreen(pixel) + qBlue(pixel)) < 600;
}

// A filled or outlined rectangle in the glyph's own bounding box.
// The 16x16 stretch is not used here: a narrow letter such as "l" fills
// that square and would look like a solid block. A thin stem is rejected
// by its aspect ratio. A round letter misses the sharp corners.
bool isRectangleBox(const QImage &image)
{
    int left = image.width();
    int top = image.height();
    int right = -1;
    int bottom = -1;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (!pixelIsInk(image, x, y)) {
                continue;
            }
            if (x < left) {
                left = x;
            }
            if (y < top) {
                top = y;
            }
            if (x > right) {
                right = x;
            }
            if (y > bottom) {
                bottom = y;
            }
        }
    }
    if (right < left || bottom < top) {
        return false;
    }
    const int width = right - left + 1;
    const int height = bottom - top + 1;
    if (width < 8 || height < 8) {
        return false;
    }
    const double aspect = static_cast<double>(width) / static_cast<double>(height);
    const bool squareEnough = aspect >= 0.65 && aspect <= 1.55;
    if (!squareEnough) {
        return false;
    }
    const bool corners = pixelIsInk(image, left, top) && pixelIsInk(image, right, top)
        && pixelIsInk(image, left, bottom) && pixelIsInk(image, right, bottom);
    if (!corners) {
        return false;
    }
    int topInk = 0;
    int bottomInk = 0;
    int leftInk = 0;
    int rightInk = 0;
    int ink = 0;
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            if (!pixelIsInk(image, x, y)) {
                continue;
            }
            ++ink;
            if (y == top) {
                ++topInk;
            }
            if (y == bottom) {
                ++bottomInk;
            }
            if (x == left) {
                ++leftInk;
            }
            if (x == right) {
                ++rightInk;
            }
        }
    }
    int inset = width < height ? width : height;
    inset = inset / 5;
    if (inset < 2) {
        inset = 2;
    }
    int interior = 0;
    int interiorInk = 0;
    if (width > inset * 2 && height > inset * 2) {
        for (int y = top + inset; y <= bottom - inset; ++y) {
            for (int x = left + inset; x <= right - inset; ++x) {
                ++interior;
                if (pixelIsInk(image, x, y)) {
                    ++interiorInk;
                }
            }
        }
    }
    const bool sides = topInk * 4 >= width * 3 && bottomInk * 4 >= width * 3
        && leftInk * 4 >= height * 3 && rightInk * 4 >= height * 3;
    const bool emptyInterior = interior > 0 && interiorInk * 5 <= interior;
    const bool filledInterior = interior > 0 && interiorInk * 20 >= interior * 17;
    const int area = width * height;
    const bool outlined = sides && emptyInterior;
    const bool filled = filledInterior && ink * 20 >= area * 17;
    return outlined || filled;
}

bool imageIsSingleColour(const QImage &image)
{
    if (image.isNull() || image.width() < 1 || image.height() < 1) {
        return true;
    }
    const QRgb first = image.pixel(0, 0);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (image.pixel(x, y) != first) {
                return false;
            }
        }
    }
    return true;
}

QImage rasterGlyph(const QFont &font, uint point)
{
    const QFontMetrics metrics(font);
    const char32_t unit = static_cast<char32_t>(point);
    const QString text = QString::fromUcs4(&unit, 1);
    int advance = metrics.horizontalAdvance(text);
    if (advance < 1) {
        advance = 8;
    }
    int width = advance + 4;
    int height = metrics.height() + 4;
    if (height < 8) {
        height = 8;
    }
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setFont(font);
    painter.setPen(Qt::black);
    painter.drawText(QPoint(2, metrics.ascent() + 2), text);
    return image;
}

QImage rasterGlyphIndex(const QRawFont &raw, quint32 index)
{
    int width = qRound(raw.averageCharWidth()) + 8;
    int height = qRound(raw.ascent() + raw.descent()) + 8;
    if (width < 16) {
        width = 16;
    }
    if (height < 16) {
        height = 16;
    }
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setPen(Qt::black);
    QGlyphRun run;
    run.setRawFont(raw);
    const QList<quint32> indexes{index};
    const QList<QPointF> positions{QPointF(4.0, raw.ascent() + 4.0)};
    run.setGlyphIndexes(indexes);
    run.setPositions(positions);
    painter.drawGlyphRun(QPointF(0.0, 0.0), run);
    return image;
}

int inkPixels(const QImage &image)
{
    int count = 0;
    const QRgb paper = qRgb(255, 255, 255);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (image.pixel(x, y) != paper) {
                ++count;
            }
        }
    }
    return count;
}

QImage normalizedInk(const QImage &image)
{
    const QRgb paper = qRgb(255, 255, 255);
    const QRgb ink = qRgb(0, 0, 0);
    QImage binary(image.size(), QImage::Format_RGB32);
    binary.fill(Qt::white);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = image.pixel(x, y);
            const int luminance = qRed(pixel) + qGreen(pixel) + qBlue(pixel);
            if (luminance < 600) {
                binary.setPixel(x, y, ink);
            }
        }
    }
    int left = binary.width();
    int top = binary.height();
    int right = -1;
    int bottom = -1;
    for (int y = 0; y < binary.height(); ++y) {
        for (int x = 0; x < binary.width(); ++x) {
            if (binary.pixel(x, y) == paper) {
                continue;
            }
            if (x < left) {
                left = x;
            }
            if (y < top) {
                top = y;
            }
            if (x > right) {
                right = x;
            }
            if (y > bottom) {
                bottom = y;
            }
        }
    }
    QImage canvas(16, 16, QImage::Format_RGB32);
    canvas.fill(Qt::white);
    if (right < left || bottom < top) {
        return canvas;
    }
    const QImage cropped = binary.copy(left, top, right - left + 1, bottom - top + 1);
    return cropped.scaled(16, 16, Qt::IgnoreAspectRatio, Qt::FastTransformation);
}

int differingPixels(const QImage &leftImage, const QImage &rightImage)
{
    int count = 0;
    const int height = leftImage.height() < rightImage.height() ? leftImage.height() : rightImage.height();
    const int width = leftImage.width() < rightImage.width() ? leftImage.width() : rightImage.width();
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (leftImage.pixel(x, y) != rightImage.pixel(x, y)) {
                ++count;
            }
        }
    }
    return count;
}

bool glyphsAreRealText(const QFont &font, QString *error)
{
    const QFontMetrics metrics(font);
    const QString family = QFontInfo(font).family();
    const QRawFont raw = QRawFont::fromFont(font);
    if (!raw.isValid()) {
        *error = QStringLiteral("FAIL editor font \"%1\" has no raw font for a .notdef comparison").arg(family);
        return false;
    }

    const QImage notdefRaster = rasterGlyphIndex(raw, 0);
    const QImage notdefInk = normalizedInk(notdefRaster);
    const bool notdefBlank = inkPixels(notdefRaster) < 1;
    const QList<uint> points = QStringLiteral("CimpleNote grab").toUcs4();
    for (const uint point : points) {
        if (point == 0x20u) {
            continue;
        }
        if (!metrics.inFontUcs4(point)) {
            *error = QStringLiteral("FAIL editor font \"%1\" missing U+%2").arg(family, hexCode(point));
            return false;
        }
        const char32_t unit = static_cast<char32_t>(point);
        const QString text = QString::fromUcs4(&unit, 1);
        const QList<quint32> indexes = raw.glyphIndexesForString(text);
        if (indexes.isEmpty() || indexes.constFirst() == 0u) {
            *error = QStringLiteral("FAIL editor font \"%1\" glyph U+%2 renders as the .notdef box")
                         .arg(family, hexCode(point));
            return false;
        }
        const QImage glyph = rasterGlyphIndex(raw, indexes.constFirst());
        const QImage drawn = rasterGlyph(font, point);
        if (inkPixels(glyph) < 1 && inkPixels(drawn) < 1) {
            *error = QStringLiteral("FAIL editor font \"%1\" glyph U+%2 has no ink").arg(family, hexCode(point));
            return false;
        }
        // A blank .notdef makes the pixel compare useless: a rectangle is
        // far from an empty glyph, so it would look like real text.
        if (notdefBlank && (isRectangleBox(glyph) || isRectangleBox(drawn))) {
            *error = QStringLiteral("FAIL editor font \"%1\" glyph U+%2 renders as a rectangle box")
                         .arg(family, hexCode(point));
            return false;
        }
        // Binarized 16x16 ink. A copied .notdef outline differs by 0.
        // DejaVu Sans "CimpleNote grab" stays at 80 or more.
        const int different = differingPixels(normalizedInk(glyph), notdefInk);
        const int drawnDifferent = differingPixels(normalizedInk(drawn), notdefInk);
        const int closest = different < drawnDifferent ? different : drawnDifferent;
        if (closest < 12) {
            *error = QStringLiteral("FAIL editor font \"%1\" glyph U+%2 renders as the .notdef box (%3 pixels)")
                         .arg(family, hexCode(point))
                         .arg(closest);
            return false;
        }
    }
    return true;
}

int textInkOverlapPercent(const QImage &before, const QImage &after, const QImage &screen, QRgb baseRgb)
{
    QList<QPoint> ink;
    const int height = before.height() < after.height() ? before.height() : after.height();
    const int width = before.width() < after.width() ? before.width() : after.width();
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (before.pixel(x, y) == baseRgb && after.pixel(x, y) != baseRgb) {
                ink.append(QPoint(x, y));
            }
        }
    }
    if (ink.isEmpty()) {
        return 0;
    }
    int best = 0;
    const int maxShift = 24;
    for (int dy = -maxShift; dy <= maxShift; ++dy) {
        for (int dx = -maxShift; dx <= maxShift; ++dx) {
            int hits = 0;
            for (const QPoint &point : ink) {
                const int sx = point.x() + dx;
                const int sy = point.y() + dy;
                if (sx < 0 || sy < 0 || sx >= screen.width() || sy >= screen.height()) {
                    continue;
                }
                if (screen.pixel(sx, sy) != baseRgb) {
                    ++hits;
                }
            }
            if (hits > best) {
                best = hits;
            }
        }
    }
    return (best * 100) / static_cast<int>(ink.size());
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
    QCOMPARE(window.windowTitle(), QStringLiteral("Untitled - CimpleNote"));
    QCOMPARE(window.objectName(), QStringLiteral("mainWindow"));

    QWidget *shell = window.findChild<QWidget *>(QStringLiteral("shell"));
    QVERIFY(shell != nullptr);
    QCOMPARE(window.centralWidget(), shell);

    QPlainTextEdit *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    QVERIFY(editor != nullptr);
    QVERIFY(shell->isAncestorOf(editor));
    QCOMPARE(editor->toPlainText(), QStringLiteral(""));

    QString fontError;
    const QColor base = editor->palette().color(QPalette::Base);
    qInfo().noquote() << "platformName=" << QGuiApplication::platformName()
                      << "style=" << window.style()->name()
                      << "paletteBase=" << base.name(QColor::HexRgb)
                      << "fontFamily=" << QFontInfo(editor->font()).family();

    const QImage emptyImage = grabbedImage(window.grab());
    const QRgb baseRgb = base.rgb();
    const int emptyNonBasePixels = pixelsDifferentFromBase(emptyImage, baseRgb);
    qInfo().noquote() << "emptyNonBasePixels=" << emptyNonBasePixels;

    QTest::keyClicks(editor, QStringLiteral("CimpleNote grab"), Qt::NoModifier, 0);
    QCoreApplication::processEvents();
    QCOMPARE(editor->toPlainText(), QStringLiteral("CimpleNote grab"));

    const bool glyphsOk = glyphsAreRealText(editor->font(), &fontError);
    const QByteArray glyphErrorBytes = fontError.toUtf8();
    QVERIFY2(glyphsOk, glyphErrorBytes.constData());

    const QPixmap grab = window.grab();
    QVERIFY2(!grab.isNull(), "FAIL grab() returned a null pixmap");
    const QImage textImage = grabbedImage(grab);
    QCOMPARE(textImage.size(), emptyImage.size());

    const int nonBasePixels = pixelsDifferentFromBase(textImage, baseRgb);
    const int introducedPixels = pixelsIntroducedFromBase(emptyImage, textImage, baseRgb);
    qInfo().noquote() << "textNonBasePixels=" << nonBasePixels
                      << "pixelsIntroducedFromBase=" << introducedPixels;
    QVERIFY2(nonBasePixels >= 50,
             "FAIL grab() has fewer than 50 pixels different from the editor base colour");
    QVERIFY2(introducedPixels >= 50,
             "FAIL grab() introduced fewer than 50 pixels that were the editor base colour before typing");

    const QString fromEnvironment = qEnvironmentVariable("CIMPLENOTE_ARTIFACT_DIR");
    const QString directory = fromEnvironment.isEmpty()
        ? QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("artifacts"))
        : fromEnvironment;
    QVERIFY2(QDir().mkpath(directory), "FAIL could not create the artifact directory");

    const QString path = QDir(directory).filePath(QStringLiteral("tst_smoke.png"));
    QVERIFY2(grab.save(path, "PNG"), "FAIL could not save grab() tst_smoke.png");

    const QFileInfo saved(path);
    QVERIFY2(saved.exists(), "FAIL grab() tst_smoke.png was not written");
    QVERIFY2(saved.size() > qint64{0}, "FAIL grab() tst_smoke.png is empty");

    QScreen *screen = window.screen();
    QVERIFY2(screen != nullptr, "FAIL QScreen::grabWindow has no window.screen()");
    const QPixmap screenGrab = screen->grabWindow(window.winId());
    QVERIFY2(!screenGrab.isNull(), "FAIL QScreen::grabWindow returned a null pixmap");
    const QImage screenImage = grabbedImage(screenGrab);
    const int overlap = textInkOverlapPercent(emptyImage, textImage, screenImage, baseRgb);
    qInfo().noquote() << "screenGrab=" << screenImage.width() << "x" << screenImage.height()
                      << "textInkOverlapPercent=" << overlap;
    // On the offscreen platform, grabWindow reads the same backing store as
    // QWidget::grab(). It is not a second capture of a monitor. A solid
    // frame still has to fail: every non-base pixel would otherwise "overlap".
    QVERIFY2(!imageIsSingleColour(screenImage), "FAIL QScreen::grabWindow is a single colour");
    QVERIFY2(overlap >= 40, "FAIL QScreen::grabWindow is missing the typed text ink");

    const QString screenPath = QDir(directory).filePath(QStringLiteral("tst_smoke_screen.png"));
    QVERIFY2(screenGrab.save(screenPath, "PNG"), "FAIL could not save QScreen grab tst_smoke_screen.png");
    const QFileInfo screenSaved(screenPath);
    QVERIFY2(screenSaved.exists(), "FAIL QScreen grab tst_smoke_screen.png was not written");
    QVERIFY2(screenSaved.size() > qint64{0}, "FAIL QScreen grab tst_smoke_screen.png is empty");

    const QByteArray platform = QGuiApplication::platformName().toUtf8();
    const QByteArray family = QFontInfo(editor->font()).family().toUtf8();
    const QByteArray plain = editor->toPlainText().toUtf8();
    std::fprintf(stdout,
                 "cimplenote-smoke-log platform=%s font=%s plainText=%s overlap=%d\n",
                 platform.constData(),
                 family.constData(),
                 plain.constData(),
                 overlap);
    std::fflush(stdout);
}

QTEST_MAIN(SmokeTest)
#include "tst_smoke.moc"
