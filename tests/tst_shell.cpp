#include "Icons.h"
#include "MainWindow.h"
#include "MarkdownHighlighter.h"
#include "TabButton.h"
#include "Theme.h"
#include "../src/core/Document.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QCursor>
#include <QEvent>
#include <QImage>
#include <QKeySequence>
#include <QLayout>
#include <QMouseEvent>
#include <QPointF>
#include <QRegularExpression>
#include <QLayoutItem>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMargins>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPoint>
#include <QRegion>
#include <QScopeGuard>
#include <QScreen>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QAbstractTextDocumentLayout>
#include <QTextBrowser>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextLayout>
#include <QTimer>
#include <QStatusBar>
#include <QToolButton>
#include <QUrl>
#include <QWidget>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {

QString artifactDirectory()
{
    const QString fromEnvironment = qEnvironmentVariable("CIMPLENOTE_ARTIFACT_DIR");
    if (!fromEnvironment.isEmpty()) {
        return fromEnvironment;
    }
    return QDir::temp().filePath(QStringLiteral("cimplenote-theme"));
}

void clickBox(QMessageBox::StandardButton button, const QString &title)
{
    QWidget *modal = QApplication::activeModalWidget();
    auto *box = qobject_cast<QMessageBox *>(modal);
    QAbstractButton *target = box != nullptr ? box->button(button) : nullptr;
    const auto dismiss = qScopeGuard([box, target, modal]() {
        if (target != nullptr) {
            QTest::mouseClick(target, Qt::LeftButton);
            return;
        }
        if (box != nullptr) {
            box->reject();
            return;
        }
        if (modal != nullptr) {
            modal->close();
        }
    });
    QVERIFY2(box != nullptr, "FAIL expected a CimpleNote close prompt");
    QVERIFY2(target != nullptr, "FAIL expected a close-prompt button");
    QCOMPARE(box->text(), QStringLiteral("Save changes to \"%1\"?").arg(title));
#ifndef Q_OS_MACOS
    QCOMPARE(box->windowTitle(), QStringLiteral("CimpleNote"));
#endif
}

void clickWarning()
{
    QWidget *modal = QApplication::activeModalWidget();
    auto *box = qobject_cast<QMessageBox *>(modal);
    QAbstractButton *target = box != nullptr ? box->button(QMessageBox::Ok) : nullptr;
    const auto dismiss = qScopeGuard([box, target, modal]() {
        if (target != nullptr) {
            QTest::mouseClick(target, Qt::LeftButton);
            return;
        }
        if (box != nullptr) {
            box->reject();
            return;
        }
        if (modal != nullptr) {
            modal->close();
        }
    });
    QVERIFY2(box != nullptr, "FAIL expected a save-failure warning");
    QVERIFY2(target != nullptr, "FAIL expected an Ok button on the save-failure warning");
#ifndef Q_OS_MACOS
    QCOMPARE(box->windowTitle(), QStringLiteral("CimpleNote"));
#endif
}

void expandSidebar(QWidget &window)
{
    auto *open = window.findChild<QToolButton *>(QStringLiteral("sidebarOpenButton"));
    QVERIFY2(open != nullptr, "FAIL sidebarOpenButton missing");
    QVERIFY(open->isVisible());
    QTest::mouseClick(open, Qt::LeftButton);
    QCoreApplication::processEvents();
}

void collapseSidebar(QWidget &window)
{
    auto *close = window.findChild<QToolButton *>(QStringLiteral("sidebarCloseButton"));
    QVERIFY2(close != nullptr, "FAIL sidebarCloseButton missing");
    QVERIFY(close->isVisible());
    QTest::mouseClick(close, Qt::LeftButton);
    QCoreApplication::processEvents();
}

QByteArray sha256(const QByteArray &bytes)
{
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
}

QByteArray fileSha(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return sha256(file.readAll());
}

QColor sampleWindowPixel(QWidget &window, QWidget *widget, const QPoint &local)
{
    const QImage image = window.grab().toImage();
    if (widget == nullptr || image.isNull() || image.width() <= 0 || image.height() <= 0) {
        return {};
    }
    const QPoint mapped = widget->mapTo(&window, local);
    const qreal dpr = image.devicePixelRatio();
    const int x = qBound(0, qRound(static_cast<qreal>(mapped.x()) * dpr), image.width() - 1);
    const int y = qBound(0, qRound(static_cast<qreal>(mapped.y()) * dpr), image.height() - 1);
    return image.pixelColor(x, y);
}

bool colorNear(const QColor &got, const QColor &want, int slop)
{
    return qAbs(got.red() - want.red()) <= slop && qAbs(got.green() - want.green()) <= slop
        && qAbs(got.blue() - want.blue()) <= slop;
}

int countExactRgb(const QImage &image, const QColor &want)
{
    const QRgb target = want.rgb();
    int hits = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (image.pixel(x, y) == target) {
                ++hits;
            }
        }
    }
    return hits;
}

QString previewInsetError(QTextBrowser *preview, QPlainTextEdit *editor, Qt::ColorScheme scheme)
{
    Theme::apply(scheme);
    QTest::qWait(120);
    QCoreApplication::processEvents();
    if (preview == nullptr) {
        return QStringLiteral("FAIL markdownPreview is null");
    }
    QTextDocument *doc = preview->document();
    if (doc == nullptr || doc->rootFrame() == nullptr || doc->documentLayout() == nullptr) {
        return QStringLiteral("FAIL markdownPreview document is incomplete");
    }
    int wantLeft = 32;
    int wantTop = 28;
    if (editor != nullptr && editor->parentWidget() != nullptr
        && editor->parentWidget()->layout() != nullptr) {
        const QMargins pageMargins = editor->parentWidget()->layout()->contentsMargins();
        wantLeft = pageMargins.left();
        wantTop = pageMargins.top();
    }
    const QTextFrameFormat rootFormat = doc->rootFrame()->frameFormat();
    if (qAbs(rootFormat.leftMargin() - wantLeft) > 2
        || qAbs(rootFormat.topMargin() - wantTop) > 2) {
        return QStringLiteral("FAIL preview root margin left=%1 top=%2 want left=%3 top=%4")
            .arg(rootFormat.leftMargin())
            .arg(rootFormat.topMargin())
            .arg(wantLeft)
            .arg(wantTop);
    }
    const QTextBlock first = doc->firstBlock();
    if (!first.isValid()) {
        return QStringLiteral("FAIL markdownPreview has no first block");
    }
    const QRectF blockRect = doc->documentLayout()->blockBoundingRect(first);
    QTextCursor start(doc);
    start.movePosition(QTextCursor::Start);
    const QRect caret = preview->cursorRect(start);
    if (blockRect.left() + 0.5 < wantLeft || blockRect.top() + 0.5 < wantTop) {
        return QStringLiteral("FAIL preview first block rect x=%1 y=%2 want x>=%3 y>=%4")
            .arg(blockRect.left())
            .arg(blockRect.top())
            .arg(wantLeft)
            .arg(wantTop);
    }
    if (caret.x() < wantLeft || caret.y() < wantTop) {
        return QStringLiteral("FAIL preview cursorRect x=%1 y=%2 want x>=%3 y>=%4")
            .arg(caret.x())
            .arg(caret.y())
            .arg(wantLeft)
            .arg(wantTop);
    }
    const QImage grab = preview->grab().toImage();
    if (grab.isNull()) {
        return QStringLiteral("FAIL markdownPreview grab is null");
    }
    const QPalette pal = Theme::paletteFor(scheme);
    const QColor surface = Theme::surfaceBg(pal);
    const QRgb target = surface.rgb();
    const qreal dpr = qMax(grab.devicePixelRatio(), qreal(1));
    const int x0 = qBound(0, qRound(4 * dpr), grab.width() - 1);
    const int x1 = qBound(x0, qRound(24 * dpr), grab.width() - 1);
    const int y0 = qBound(0, qRound(4 * dpr), grab.height() - 1);
    const int y1 = qBound(y0, qRound(20 * dpr), grab.height() - 1);
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (grab.pixel(x, y) != target) {
                return QStringLiteral(
                           "FAIL preview inset strip x=%1 y=%2 got %3 want surfaceBg %4")
                    .arg(x)
                    .arg(y)
                    .arg(QColor::fromRgba(grab.pixel(x, y)).name())
                    .arg(surface.name());
            }
        }
    }
    return {};
}

QString previewChromeError(QTextBrowser *preview, QPlainTextEdit *editor, Qt::ColorScheme scheme)
{
    const QString inset = previewInsetError(preview, editor, scheme);
    if (!inset.isEmpty()) {
        return inset;
    }
    const QImage grab = preview->grab().toImage();
    if (grab.isNull()) {
        return QStringLiteral("FAIL markdownPreview grab is null");
    }
    const QPalette pal = Theme::paletteFor(scheme);
    const QColor surface = Theme::surfaceBg(pal);
    const QColor midlight = pal.color(QPalette::Active, QPalette::Midlight);
    const int surfaceHits = countExactRgb(grab, surface);
    const int hairlineHits = countExactRgb(grab, midlight);
    if (surfaceHits <= 0) {
        return QStringLiteral("FAIL preview surfaceBg %1 hits=%2")
            .arg(surface.name())
            .arg(surfaceHits);
    }
    if (hairlineHits <= 0) {
        return QStringLiteral("FAIL preview Midlight %1 hits=%2")
            .arg(midlight.name())
            .arg(hairlineHits);
    }
    return {};
}

QString isolatedQuoteMidlightError(QTextBrowser *preview,
                                   QPlainTextEdit *editor,
                                   Qt::ColorScheme scheme)
{
    const QString inset = previewInsetError(preview, editor, scheme);
    if (!inset.isEmpty()) {
        return inset;
    }
    const QImage grab = preview->grab().toImage();
    if (grab.isNull()) {
        return QStringLiteral("FAIL isolated blockquote grab is null");
    }
    const QColor midlight =
        Theme::paletteFor(scheme).color(QPalette::Active, QPalette::Midlight);
    const int hairlineHits = countExactRgb(grab, midlight);
    if (hairlineHits <= 0) {
        return QStringLiteral("FAIL isolated blockquote Midlight %1 hits=%2")
            .arg(midlight.name())
            .arg(hairlineHits);
    }
    return {};
}

int colorDist2(const QColor &a, const QColor &b)
{
    const int dr = a.red() - b.red();
    const int dg = a.green() - b.green();
    const int db = a.blue() - b.blue();
    return dr * dr + dg * dg + db * db;
}

void assertActiveTabPill(QWidget &window, Qt::ColorScheme scheme)
{
    const bool dark = scheme == Qt::ColorScheme::Dark;
    const QPalette palette = Theme::paletteFor(scheme);
    const QColor light = palette.color(QPalette::Light);
    const QColor base = palette.color(QPalette::Base);
    auto *titleRow = window.findChild<QWidget *>(QStringLiteral("titleRow"));
    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    QVERIFY(titleRow != nullptr);
    QVERIFY(tabBar != nullptr);
    QVERIFY(tabBar->count() > 0);
    const QRect tab = tabBar->tabRect(tabBar->currentIndex());
    QVERIFY(tab.isValid());
    QCOMPARE(tabBar->height(), titleRow->height());
    QVERIFY2(qAbs(tab.height() - titleRow->height()) <= 1,
             qPrintable(QStringLiteral("tabRect height %1 row %2").arg(tab.height()).arg(titleRow->height())));

    const QImage image = window.grab().toImage();
    QVERIFY2(!image.isNull(), "FAIL grab for tab pill scan");
    const qreal dpr = image.devicePixelRatio();
    const int sampleX = tab.center().x();
    auto isLightFill = [&](const QColor &pixel) {
        return colorNear(pixel, light, 6) && colorDist2(pixel, light) <= colorDist2(pixel, base);
    };
    int first = -1;
    int last = -1;
    for (int y = 0; y < titleRow->height(); ++y) {
        const QPoint inWindow = tabBar->mapTo(&window, QPoint(sampleX, y));
        const int px = qBound(0, qRound(static_cast<qreal>(inWindow.x()) * dpr), image.width() - 1);
        const int py = qBound(0, qRound(static_cast<qreal>(inWindow.y()) * dpr), image.height() - 1);
        const QColor pixel = image.pixelColor(px, py);
        if (isLightFill(pixel)) {
            if (first < 0) {
                first = y;
            }
            last = y;
        }
    }
    qInfo().noquote() << (dark ? "dark" : "light") << "pill span" << first << ".." << last
                      << "x" << sampleX << "row" << titleRow->height();
    QVERIFY2(first >= 0 && last >= first, "FAIL active tab has no Light pill pixels");
    const int expectedTop = 4;
    const int expectedBottom = titleRow->height() - 5;
    const int expectedHeight = titleRow->height() - 8;
    const int expectedCenter = titleRow->height() / 2;
    QVERIFY2(qAbs(first - expectedTop) <= 1,
             qPrintable(QStringLiteral("pill top %1 want %2").arg(first).arg(expectedTop)));
    QVERIFY2(qAbs(last - expectedBottom) <= 1,
             qPrintable(QStringLiteral("pill bottom %1 want %2").arg(last).arg(expectedBottom)));
    QVERIFY2(qAbs((last - first + 1) - expectedHeight) <= 1,
             qPrintable(QStringLiteral("pill height %1 want %2").arg(last - first + 1).arg(expectedHeight)));
    const int center = qRound(0.5 * static_cast<qreal>(first + last));
    QVERIFY2(qAbs(center - expectedCenter) <= 1,
             qPrintable(QStringLiteral("pill centre %1 want %2").arg(center).arg(expectedCenter)));

    const int fillY = expectedTop + 4;
    const QPoint fillWindow = tabBar->mapTo(&window, QPoint(sampleX, fillY));
    const int fx = qBound(0, qRound(static_cast<qreal>(fillWindow.x()) * dpr), image.width() - 1);
    const int fy = qBound(0, qRound(static_cast<qreal>(fillWindow.y()) * dpr), image.height() - 1);
    const QColor pillPx = image.pixelColor(fx, fy);
    qInfo().noquote() << (dark ? "dark" : "light") << "pill fill" << pillPx.name() << "at" << sampleX
                      << fillY;
    QVERIFY2(colorNear(pillPx, light, 6) && colorDist2(pillPx, light) <= colorDist2(pillPx, base),
             qPrintable(QStringLiteral("pill fill %1 want %2").arg(pillPx.name(), light.name())));
}

void assertFloatingGeometry(QWidget &window)
{
    auto *shell = window.findChild<QWidget *>(QStringLiteral("shell"));
    auto *titleRow = window.findChild<QWidget *>(QStringLiteral("titleRow"));
    auto *sidebar = window.findChild<QWidget *>(QStringLiteral("sidebar"));
    auto *surface = window.findChild<QWidget *>(QStringLiteral("editorSurface"));
    auto *menuButton = window.findChild<QToolButton *>(QStringLiteral("menuButton"));
    auto *openButton = window.findChild<QToolButton *>(QStringLiteral("sidebarOpenButton"));
    auto *closeButton = window.findChild<QToolButton *>(QStringLiteral("sidebarCloseButton"));
    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    QVERIFY(shell != nullptr);
    QVERIFY(titleRow != nullptr);
    QVERIFY(sidebar != nullptr);
    QVERIFY(surface != nullptr);
    QVERIFY(menuButton != nullptr);
    QVERIFY(openButton != nullptr);
    QVERIFY(closeButton != nullptr);
    QVERIFY(tabBar != nullptr);

    const int top = titleRow->height() + 4;
    const int panelH = shell->height() - top - 8;
    const int clientW = shell->width();
    QCOMPARE(surface->mapTo(shell, QPoint(0, 0)).y(), top);
    QCOMPARE(surface->height(), panelH);
    if (sidebar->isVisible()) {
        const int w = sidebar->width();
        QCOMPARE(sidebar->mapTo(shell, QPoint(0, 0)), QPoint(8, top));
        QCOMPARE(sidebar->height(), panelH);
        QCOMPARE(surface->mapTo(shell, QPoint(0, 0)).x(), 8 + w + 8);
        QCOMPARE(surface->width(), clientW - (w + 24));
        QVERIFY(!openButton->isVisible());
        QVERIFY(menuButton->isVisible());
        QVERIFY(closeButton->isVisible());
        QCOMPARE(closeButton->mapTo(shell, QPoint(0, 0)).x(), 8 + w - 24);
        QCOMPARE(closeButton->mapTo(shell, QPoint(0, 0)).x() + closeButton->width(), 8 + w);
        QCOMPARE(tabBar->mapTo(shell, QPoint(0, 0)).x(), 8 + w + 8);
#ifndef Q_OS_MACOS
        QCOMPARE(menuButton->mapTo(shell, QPoint(0, 0)).x(), 8);
        QCOMPARE(menuButton->mapTo(shell, QPoint(0, 0)).x(), sidebar->mapTo(shell, QPoint(0, 0)).x());
#endif
    } else {
        QCOMPARE(surface->mapTo(shell, QPoint(0, 0)).x(), 8);
        QCOMPARE(surface->width(), clientW - 16);
        QVERIFY(openButton->isVisible());
        QVERIFY(!menuButton->isVisible());
        QVERIFY(!closeButton->isVisible());
#ifndef Q_OS_MACOS
        QCOMPARE(openButton->mapTo(shell, QPoint(0, 0)).x(), 8);
#endif
    }
}

void assertNoTitleRowDivider(QWidget &window, Qt::ColorScheme scheme)
{
    auto *titleRow = window.findChild<QWidget *>(QStringLiteral("titleRow"));
    auto *shell = window.findChild<QWidget *>(QStringLiteral("shell"));
    QVERIFY(titleRow != nullptr);
    QVERIFY(shell != nullptr);
    const QPalette palette = Theme::paletteFor(scheme);
    const QColor mid = palette.color(QPalette::Mid);
    const QColor midlight = palette.color(QPalette::Midlight);
    const QImage image = window.grab().toImage();
    QVERIFY2(!image.isNull(), "FAIL grab for titleRow divider scan");
    const qreal dpr = image.devicePixelRatio();
    const QPoint origin = titleRow->mapTo(&window, QPoint(0, titleRow->height()));
    const int y = origin.y();
    int hits = 0;
    const int x0 = 8;
    const int x1 = qMax(x0 + 1, shell->width() - 8);
    for (int x = x0; x < x1; ++x) {
        const int px = qBound(0, qRound(static_cast<qreal>(x) * dpr), image.width() - 1);
        const int py = qBound(0, qRound(static_cast<qreal>(y) * dpr), image.height() - 1);
        const QColor pixel = image.pixelColor(px, py);
        if (colorNear(pixel, mid, 8) || colorNear(pixel, midlight, 8)) {
            ++hits;
        }
    }
    QVERIFY2(hits < 4,
             qPrintable(QStringLiteral("full-width Mid/Midlight line under titleRow hits=%1").arg(hits)));
}

void assertRenderedScheme(QWidget &window, Qt::ColorScheme scheme)
{
    const bool dark = scheme == Qt::ColorScheme::Dark;
    const QPalette palette = Theme::paletteFor(scheme);
    const QColor frame = Theme::frameBg(palette);
    const QColor surfaceFill = Theme::surfaceBg(palette);
    const QColor rowFill = Theme::sidebarRowBg(palette);
    const QColor hairline = Theme::surfaceBorder(palette);
    auto *titleRow = window.findChild<QWidget *>(QStringLiteral("titleRow"));
    auto *drag = window.findChild<QWidget *>(QStringLiteral("dragRegion"));
    auto *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    auto *page = editor != nullptr ? editor->parentWidget() : nullptr;
    auto *sidebar = window.findChild<QWidget *>(QStringLiteral("sidebar"));
    auto *surface = window.findChild<QWidget *>(QStringLiteral("editorSurface"));
    QVERIFY(titleRow != nullptr);
    QVERIFY(drag != nullptr);
    QVERIFY(editor != nullptr);
    QVERIFY(page != nullptr);
    QVERIFY(sidebar != nullptr);
    QVERIFY(surface != nullptr);
    assertFloatingGeometry(window);

    const QColor titlePx = sampleWindowPixel(window, drag, QPoint(qMax(4, drag->width() / 2), qMax(4, drag->height() / 2)));
    const QColor editorPx = sampleWindowPixel(window, page, QPoint(12, 20));
    qInfo().noquote() << (dark ? "dark" : "light") << "titleRow" << titlePx.name() << "luma" << qGray(titlePx.rgb());
    qInfo().noquote() << (dark ? "dark" : "light") << "editor" << editorPx.name() << "luma" << qGray(editorPx.rgb());
    QVERIFY2(colorNear(titlePx, frame, 8),
             qPrintable(QStringLiteral("titleRow pixel %1 want frame %2").arg(titlePx.name(), frame.name())));
    QVERIFY2(colorNear(editorPx, surfaceFill, 8),
             qPrintable(QStringLiteral("editor pixel %1 want surface %2").arg(editorPx.name(), surfaceFill.name())));
    if (dark) {
        QVERIFY2(qGray(titlePx.rgb()) < 48, "FAIL titleRow stayed light after Dark apply");
        QVERIFY2(qGray(editorPx.rgb()) < 48, "FAIL editor canvas stayed light after Dark apply");
    } else {
        QVERIFY2(qGray(editorPx.rgb()) > 220, "FAIL editor canvas stayed dark after Light apply");
    }

    const int midY = qMax(12, surface->height() / 2);
    const int midX = qMax(12, surface->width() / 2);
    const QColor leftOfSurface = sampleWindowPixel(window, surface, QPoint(-2, midY));
    const QColor aboveSurface = sampleWindowPixel(window, surface, QPoint(midX, -2));
    const QColor belowSurface = sampleWindowPixel(window, surface, QPoint(midX, surface->height() + 1));
    QVERIFY2(colorNear(leftOfSurface, frame, 8),
             qPrintable(QStringLiteral("frame left of editorSurface %1 want %2")
                            .arg(leftOfSurface.name(), frame.name())));
    QVERIFY2(colorNear(aboveSurface, frame, 8),
             qPrintable(QStringLiteral("frame above editorSurface %1 want %2")
                            .arg(aboveSurface.name(), frame.name())));
    QVERIFY2(colorNear(belowSurface, frame, 8),
             qPrintable(QStringLiteral("frame below editorSurface %1 want %2")
                            .arg(belowSurface.name(), frame.name())));
    {
        const QImage image = window.grab().toImage();
        QVERIFY2(!image.isNull(), "FAIL grab for editorSurface hairline");
        const qreal dpr = image.devicePixelRatio();
        bool foundHairline = false;
        QColor cardEdge;
        for (int y = 16; y < surface->height() - 16 && !foundHairline; ++y) {
            for (int x = 0; x <= 1; ++x) {
                const QPoint mapped = surface->mapTo(&window, QPoint(x, y));
                const int px = qBound(0, qRound(static_cast<qreal>(mapped.x()) * dpr), image.width() - 1);
                const int py = qBound(0, qRound(static_cast<qreal>(mapped.y()) * dpr), image.height() - 1);
                cardEdge = image.pixelColor(px, py);
                if (colorNear(cardEdge, hairline, 12)) {
                    foundHairline = true;
                    break;
                }
            }
        }
        QVERIFY2(foundHairline,
                 qPrintable(QStringLiteral("editorSurface missing Midlight hairline, last %1 want %2")
                                .arg(cardEdge.name(), hairline.name())));
    }
    assertNoTitleRowDivider(window, scheme);
    assertActiveTabPill(window, scheme);

    if (!sidebar->isVisible()) {
        return;
    }
    const int sideMidY = qMax(12, sidebar->height() / 2);
    const QColor sidebarPx = sampleWindowPixel(window, sidebar, QPoint(4, sideMidY));
    qInfo().noquote() << (dark ? "dark" : "light") << "sidebar" << sidebarPx.name() << "luma"
                      << qGray(sidebarPx.rgb());
    QVERIFY2(colorNear(sidebarPx, frame, 8),
             qPrintable(QStringLiteral("sidebar interior %1 want frame %2")
                            .arg(sidebarPx.name(), frame.name())));
    if (dark) {
        QVERIFY2(qGray(sidebarPx.rgb()) < 48, "FAIL sidebar stayed light after Dark apply");
    }
    const QColor leftEdge = sampleWindowPixel(window, sidebar, QPoint(0, sideMidY));
    const QColor rightEdge = sampleWindowPixel(window, sidebar, QPoint(sidebar->width() - 1, sideMidY));
    const QColor topEdge = sampleWindowPixel(window, sidebar, QPoint(110, 0));
    const QColor bottomEdge = sampleWindowPixel(window, sidebar, QPoint(110, sidebar->height() - 1));
    QVERIFY2(!colorNear(leftEdge, hairline, 8),
             qPrintable(QStringLiteral("sidebar left edge is hairline %1").arg(leftEdge.name())));
    QVERIFY2(!colorNear(rightEdge, hairline, 8),
             qPrintable(QStringLiteral("sidebar right edge is hairline %1").arg(rightEdge.name())));
    QVERIFY2(!colorNear(topEdge, hairline, 8),
             qPrintable(QStringLiteral("sidebar top edge is hairline %1").arg(topEdge.name())));
    QVERIFY2(!colorNear(bottomEdge, hairline, 8),
             qPrintable(QStringLiteral("sidebar bottom edge is hairline %1").arg(bottomEdge.name())));
    QVERIFY2(colorNear(leftEdge, frame, 8),
             qPrintable(QStringLiteral("sidebar left edge %1 want frame %2")
                            .arg(leftEdge.name(), frame.name())));
    QVERIFY2(colorNear(rightEdge, frame, 8),
             qPrintable(QStringLiteral("sidebar right edge %1 want frame %2")
                            .arg(rightEdge.name(), frame.name())));
    const QColor leftOfSidebar = sampleWindowPixel(window, sidebar, QPoint(-2, sideMidY));
    const QColor aboveSidebar = sampleWindowPixel(window, sidebar, QPoint(110, -2));
    const QColor gutter = sampleWindowPixel(window, sidebar, QPoint(sidebar->width() + 4, sideMidY));
    QVERIFY2(colorNear(leftOfSidebar, frame, 8),
             qPrintable(QStringLiteral("frame left of sidebar %1 want %2")
                            .arg(leftOfSidebar.name(), frame.name())));
    QVERIFY2(colorNear(aboveSidebar, frame, 8),
             qPrintable(QStringLiteral("frame above sidebar %1 want %2")
                            .arg(aboveSidebar.name(), frame.name())));
    QVERIFY2(colorNear(gutter, frame, 8),
             qPrintable(QStringLiteral("frame gutter %1 want %2").arg(gutter.name(), frame.name())));

    auto *list = window.findChild<QListWidget *>(QStringLiteral("sidebarTabList"));
    QVERIFY(list != nullptr);
    QVERIFY(QTest::qWaitFor(
        [&]() {
            return list->currentItem() != nullptr
                && list->visualItemRect(list->currentItem()).isValid();
        },
        1000));
    QVERIFY(list->currentItem() != nullptr);
    {
        const QImage image = window.grab().toImage();
        QVERIFY2(!image.isNull(), "FAIL grab for selected sidebar row");
        const qreal dpr = image.devicePixelRatio();
        const QPoint origin = list->viewport()->mapTo(&window, QPoint(0, 0));
        int hits = 0;
        QColor sample;
        const int xMax = list->viewport()->width();
        const int yMax = list->viewport()->height();
        for (int y = 0; y < yMax; ++y) {
            for (int x = 0; x < xMax; x += 2) {
                const int px = qBound(0, qRound(static_cast<qreal>(origin.x() + x) * dpr), image.width() - 1);
                const int py = qBound(0, qRound(static_cast<qreal>(origin.y() + y) * dpr), image.height() - 1);
                sample = image.pixelColor(px, py);
                if (colorNear(sample, rowFill, 8)) {
                    ++hits;
                }
            }
        }
        QVERIFY2(hits > 40,
                 qPrintable(QStringLiteral("selected sidebar row AlternateBase hits=%1 last=%2 want %3")
                                .arg(hits)
                                .arg(sample.name(), rowFill.name())));
    }

    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    QVERIFY(tabBar != nullptr);
    const int savedTabCount = tabBar->count();
    const int savedTabIndex = tabBar->currentIndex();
    QPlainTextEdit *savedEditor = nullptr;
    const QList<QPlainTextEdit *> editors =
        window.findChildren<QPlainTextEdit *>(QStringLiteral("editor"));
    for (QPlainTextEdit *one : editors) {
        if (one != nullptr && one->isVisible()) {
            savedEditor = one;
            break;
        }
    }
    QVERIFY(savedEditor != nullptr);
    auto *newTabButton = window.findChild<QToolButton *>(QStringLiteral("newTabButton"));
    QVERIFY(newTabButton != nullptr);
    const bool addedTab = list->count() < 2;
    if (addedTab) {
        QTest::mouseClick(newTabButton, Qt::LeftButton);
        QCoreApplication::processEvents();
    }
    QVERIFY(list->count() >= 2);
    QListWidgetItem *hoverItem = nullptr;
    for (int i = 0; i < list->count(); ++i) {
        QListWidgetItem *item = list->item(i);
        if (item != nullptr && item != list->currentItem()) {
            hoverItem = item;
            break;
        }
    }
    QVERIFY(hoverItem != nullptr);
    QVERIFY(hoverItem != list->currentItem());
    const QRect hoverRect = list->visualItemRect(hoverItem);
    QVERIFY(hoverRect.isValid());
    const QPoint empty(hoverRect.x() + 4, hoverRect.center().y());
    QTest::mouseMove(drag, QPoint(qMax(4, drag->width() / 2), qMax(4, drag->height() / 2)));
    QCoreApplication::processEvents();
    const QColor beforeHover = sampleWindowPixel(window, list->viewport(), empty);
    QVERIFY(beforeHover != rowFill);
    QTest::mouseMove(list->viewport(), empty);
    QCoreApplication::processEvents();
    const QColor hoverPx = sampleWindowPixel(window, list->viewport(), empty);
    QCOMPARE(hoverPx, rowFill);
    if (addedTab) {
        QTest::keySequence(&window, QKeySequence(Qt::CTRL | Qt::Key_W));
        QCoreApplication::processEvents();
    }
    QCOMPARE(tabBar->count(), savedTabCount);
    QCOMPARE(tabBar->currentIndex(), savedTabIndex);
    QVERIFY(savedEditor->isVisible());
}

} // namespace

class ShellTest : public QObject
{
    Q_OBJECT

private:
    void saveGrab(QWidget &window, const QString &fileName)
    {
        const QString directory = artifactDirectory();
        QVERIFY2(QDir().mkpath(directory), "FAIL could not create the shell grab directory");
        const QPixmap grab = window.grab();
        QVERIFY2(!grab.isNull(), "FAIL grab() returned a null pixmap");
        const QString path = QDir(directory).filePath(fileName);
        QVERIFY2(grab.save(path, "PNG"), "FAIL could not save shell grab PNG");
        const QFileInfo saved(path);
        QVERIFY2(saved.exists() && saved.size() > qint64{0}, "FAIL shell grab PNG is empty");
        qInfo().noquote() << "saved" << path;
    }

    QPlainTextEdit *editorAt(MainWindow &window, int index) const
    {
        auto *stack = window.findChild<QStackedWidget *>(QStringLiteral("editorStack"));
        if (stack == nullptr || index < 0 || index >= stack->count()) {
            return nullptr;
        }
        QWidget *page = stack->widget(index);
        if (page == nullptr) {
            return nullptr;
        }
        if (auto *editor = qobject_cast<QPlainTextEdit *>(page)) {
            return editor;
        }
        return page->findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    }

    TabButton *tabButtonAt(QTabBar *bar, int index) const
    {
        return static_cast<TabButton *>(bar->tabButton(index, QTabBar::RightSide));
    }

private slots:
    void initTestCase();
    void chromeAndMenu();
    void sizesAndElide();
    void tooltipsAndSaveEnabled();
    void tabMarkers();
    void closePromptCancelDiscardSave();
    void windowTitleAndLastTab();
    void tabReorderKeepsStack();
    void tabCycleWraps();
    void grabLightAndDark();
    void windowCloseDiscardThenCancel();
    void closeInactiveTabKeepsStack();
    void ctrlWAndCtrlQ();
    void duplicateOpenSwitches();
    void linuxDesktopChrome();
    void saveWriteFailure();
    void mouseClickSwitchesTab();
    void hidpiTabGlyphNotCropped();
    void u5bSidebarAndPreview();
    void section1010Polish();
    void section1011SidebarToggle();
};

void ShellTest::initTestCase()
{
    QApplication::setStyle("Fusion");
    Theme::apply(Qt::ColorScheme::Light);
}

void ShellTest::chromeAndMenu()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *shell = window.findChild<QWidget *>(QStringLiteral("shell"));
    QVERIFY(shell != nullptr);
    QCOMPARE(window.centralWidget(), shell);
    QVERIFY(window.menuWidget() == nullptr);
    QVERIFY(window.findChild<QStatusBar *>() == nullptr);
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("noteTitle")) == nullptr);

    auto *titleRow = window.findChild<QWidget *>(QStringLiteral("titleRow"));
    QVERIFY(titleRow != nullptr);
    auto *row = qobject_cast<QHBoxLayout *>(titleRow->layout());
    QVERIFY(row != nullptr);
    QVERIFY(row->count() >= 1);
    auto *openButton = qobject_cast<QToolButton *>(row->itemAt(0)->widget());
    QVERIFY(openButton != nullptr);
    QCOMPARE(openButton->objectName(), QStringLiteral("sidebarOpenButton"));
    QCOMPARE(openButton, window.findChild<QToolButton *>(QStringLiteral("sidebarOpenButton")));
    QCOMPARE(openButton->toolTip(),
             QStringLiteral("Expand Sidebar ")
                 + QKeySequence(Qt::CTRL | Qt::Key_Backslash).toString(QKeySequence::NativeText));
#ifdef Q_OS_MACOS
    QCOMPARE(openButton->toolTip(), QStringLiteral("Expand Sidebar \u2318\\"));
#else
    QCOMPARE(openButton->toolTip(), QStringLiteral("Expand Sidebar Ctrl+\\"));
#endif
    QCOMPARE(openButton->size(), QSize(24, 24));
    QCOMPARE(openButton->iconSize(), QSize(16, 16));

    auto *menuButton = window.findChild<QToolButton *>(QStringLiteral("menuButton"));
    auto *closeButton = window.findChild<QToolButton *>(QStringLiteral("sidebarCloseButton"));
    QVERIFY(menuButton != nullptr);
    QVERIFY(closeButton != nullptr);
    QCOMPARE(menuButton->popupMode(), QToolButton::InstantPopup);
    QVERIFY(openButton->isVisible());
    QVERIFY(!menuButton->isVisible());
    QVERIFY(!closeButton->isVisible());

    auto *newTabButton = window.findChild<QToolButton *>(QStringLiteral("newTabButton"));
    QVERIFY(newTabButton != nullptr);
    QVERIFY(newTabButton->parentWidget() == titleRow);

    const QList<QToolButton *> tools = titleRow->findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly);
    for (QToolButton *button : tools) {
        QVERIFY(button == openButton || button == menuButton || button == closeButton
                || button == newTabButton);
        QVERIFY(button->text() != QStringLiteral("Open"));
        QVERIFY(button->text() != QStringLiteral("Save"));
        QVERIFY(button->objectName() != QStringLiteral("openButton"));
        QVERIFY(button->objectName() != QStringLiteral("saveButton"));
    }

    auto *sidebar = window.findChild<QWidget *>(QStringLiteral("sidebar"));
    auto *sidebarList = window.findChild<QListWidget *>(QStringLiteral("sidebarTabList"));
    QVERIFY(sidebar != nullptr);
    QVERIFY(sidebarList != nullptr);
    QCOMPARE(sidebar->width(), 220);
    QVERIFY(!sidebar->isVisible());
    expandSidebar(window);
    QVERIFY(sidebar->isVisible());
    QCOMPARE(sidebar->width(), 220);
    QVERIFY(!openButton->isVisible());
    QVERIFY(menuButton->isVisible());
    QVERIFY(closeButton->isVisible());
    QCOMPARE(menuButton->toolTip(), QStringLiteral("Menu"));
    QCOMPARE(closeButton->toolTip(),
             QStringLiteral("Collapse Sidebar ")
                 + QKeySequence(Qt::CTRL | Qt::Key_Backslash).toString(QKeySequence::NativeText));
#ifdef Q_OS_MACOS
    QCOMPARE(closeButton->toolTip(), QStringLiteral("Collapse Sidebar \u2318\\"));
#else
    QCOMPARE(closeButton->toolTip(), QStringLiteral("Collapse Sidebar Ctrl+\\"));
#endif
    QCOMPARE(closeButton->mapTo(shell, QPoint(0, 0)).x() + closeButton->width(), 228);
    collapseSidebar(window);
    QVERIFY(!sidebar->isVisible());
    QVERIFY(openButton->isVisible());
    QVERIFY(!menuButton->isVisible());
    QVERIFY(!closeButton->isVisible());

    auto *menu = menuButton->menu();
    QVERIFY(menu != nullptr);
    const QList<QAction *> actions = menu->actions();
    QCOMPARE(actions.size(), 7);

    auto *newTabAction = window.findChild<QAction *>(QStringLiteral("newTabAction"));
    auto *openAction = window.findChild<QAction *>(QStringLiteral("openAction"));
    auto *saveAction = window.findChild<QAction *>(QStringLiteral("saveAction"));
    auto *saveAsAction = window.findChild<QAction *>(QStringLiteral("saveAsAction"));
    auto *closeTabAction = window.findChild<QAction *>(QStringLiteral("closeTabAction"));
    auto *quitAction = window.findChild<QAction *>(QStringLiteral("quitAction"));
    QVERIFY(newTabAction != nullptr);
    QVERIFY(openAction != nullptr);
    QVERIFY(saveAction != nullptr);
    QVERIFY(saveAsAction != nullptr);
    QVERIFY(closeTabAction != nullptr);
    QVERIFY(quitAction != nullptr);

    QCOMPARE(actions.at(0), newTabAction);
    QCOMPARE(newTabAction->text(), QStringLiteral("New tab"));
    QCOMPARE(newTabAction->shortcut(), QKeySequence::New);
    QCOMPARE(actions.at(1), openAction);
    QCOMPARE(openAction->text(), QStringLiteral("Open\u2026"));
    QCOMPARE(openAction->shortcut(), QKeySequence::Open);
    QCOMPARE(actions.at(2), saveAction);
    QCOMPARE(saveAction->text(), QStringLiteral("Save"));
    QCOMPARE(saveAction->shortcut(), QKeySequence::Save);
    QCOMPARE(actions.at(3), saveAsAction);
    QCOMPARE(saveAsAction->text(), QStringLiteral("Save As\u2026"));
    QCOMPARE(saveAsAction->shortcut(), QKeySequence::SaveAs);
    QVERIFY(actions.at(4)->isSeparator());
    QCOMPARE(actions.at(5), closeTabAction);
    QCOMPARE(closeTabAction->text(), QStringLiteral("Close tab"));
    const QKeySequence closeKey(Qt::CTRL | Qt::Key_W);
    const QKeySequence quitKey(Qt::CTRL | Qt::Key_Q);
    QCOMPARE(closeTabAction->shortcut(), closeKey);
    QVERIFY(closeTabAction->shortcuts().contains(closeKey));
    for (const QKeySequence &seq : QKeySequence::keyBindings(QKeySequence::Close)) {
        QVERIFY(closeTabAction->shortcuts().contains(seq));
    }
    QCOMPARE(actions.at(6), quitAction);
    QCOMPARE(quitAction->text(), QStringLiteral("Quit"));
    QCOMPARE(quitAction->shortcut(), quitKey);
    QVERIFY(quitAction->shortcuts().contains(quitKey));
    for (const QKeySequence &seq : QKeySequence::keyBindings(QKeySequence::Quit)) {
        QVERIFY(quitAction->shortcuts().contains(seq));
    }

    auto *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    QVERIFY(editor != nullptr);
    QVERIFY(!editor->document()->isModified());
    QVERIFY(!saveAction->isEnabled());
    QTest::keyClicks(editor, QStringLiteral("notes"));
    QVERIFY(editor->document()->isModified());
    QVERIFY(saveAction->isEnabled());

    expandSidebar(window);
    QVERIFY(sidebar->isVisible());
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("sidebarNewTab")) == nullptr);
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("sidebarOpen")) == nullptr);
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("sidebarSave")) == nullptr);
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("sidebarSaveAs")) == nullptr);
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("sidebarCloseTab")) == nullptr);
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("sidebarQuit")) == nullptr);
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("sidebarDivider")) == nullptr);
    QCOMPARE(menuButton->popupMode(), QToolButton::InstantPopup);
    auto *appMenu = menuButton->menu();
    QVERIFY(appMenu != nullptr);
    QVERIFY(!appMenu->actions().isEmpty());
    newTabAction->trigger();
    QCoreApplication::processEvents();
    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    QVERIFY(tabBar != nullptr);
    QCOMPARE(tabBar->count(), 2);
    QCOMPARE(tabBar->currentIndex(), 1);
    QVERIFY(sidebarList->item(0) != nullptr);
    QVERIFY(QTest::qWaitFor([&]() { return sidebarList->visualItemRect(sidebarList->item(0)).isValid(); }, 1000));
    const QRect first = sidebarList->visualItemRect(sidebarList->item(0));
    QTest::mouseClick(sidebarList->viewport(), Qt::LeftButton, Qt::NoModifier, first.center());
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->currentIndex(), 0);
}

void ShellTest::sizesAndElide()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *titleRow = window.findChild<QWidget *>(QStringLiteral("titleRow"));
    QVERIFY(titleRow != nullptr);
#ifdef Q_OS_MACOS
    QCOMPARE(titleRow->height(), 32);
#else
    QCOMPARE(titleRow->height(), 36);
#endif

    auto *menuButton = window.findChild<QToolButton *>(QStringLiteral("menuButton"));
    auto *newTabButton = window.findChild<QToolButton *>(QStringLiteral("newTabButton"));
    QVERIFY(menuButton != nullptr);
    QVERIFY(newTabButton != nullptr);
    QCOMPARE(menuButton->size(), QSize(24, 24));
    QCOMPARE(menuButton->iconSize(), QSize(16, 16));
    QCOMPARE(newTabButton->size(), QSize(24, 24));
    QCOMPARE(newTabButton->iconSize(), QSize(16, 16));

    auto *shell = window.findChild<QWidget *>(QStringLiteral("shell"));
    QVERIFY(shell != nullptr);
    auto *root = shell->layout();
    QVERIFY(root != nullptr);
    QCOMPARE(root->count(), 2);
    QCOMPARE(root->itemAt(0)->widget(), titleRow);
    auto *content = root->itemAt(1)->widget();
    QVERIFY(content != nullptr);
    QCOMPARE(content->objectName(), QStringLiteral("contentRow"));
    auto *sidebar = content->findChild<QWidget *>(QStringLiteral("sidebar"));
    QVERIFY(sidebar != nullptr);
    QVERIFY(!sidebar->isVisible());
    auto *surface = content->findChild<QWidget *>(QStringLiteral("editorSurface"));
    QVERIFY(surface != nullptr);
    QCOMPARE(surface->objectName(), QStringLiteral("editorSurface"));
    auto *splitter = surface->findChild<QSplitter *>(QStringLiteral("editorSplitter"));
    QVERIFY(splitter != nullptr);
    QCOMPARE(splitter->parentWidget(), surface);
    auto *stack = surface->findChild<QStackedWidget *>(QStringLiteral("editorStack"));
    QVERIFY(stack != nullptr);
    QCOMPARE(stack->objectName(), QStringLiteral("editorStack"));
    QCOMPARE(stack->parentWidget(), splitter);
    assertFloatingGeometry(window);
    expandSidebar(window);
    QVERIFY(sidebar->isVisible());
    assertFloatingGeometry(window);
    collapseSidebar(window);
    QVERIFY(!sidebar->isVisible());
    assertFloatingGeometry(window);

    auto *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    QVERIFY(editor != nullptr);
    QCOMPARE(editor->font().pixelSize(), 14);
    QCOMPARE(editor->frameWidth(), 0);
    auto *page = editor->parentWidget();
    QVERIFY(page != nullptr);
    QVERIFY(page->layout() != nullptr);
    QCOMPARE(page->layout()->contentsMargins(), QMargins(32, 28, 32, 28));
    QCOMPARE(qRound(editor->document()->documentMargin()), 0);
    QVERIFY(editor->placeholderText().isEmpty());

    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(tabBar->tabsClosable());
    QVERIFY(tabBar->isMovable());
    QVERIFY(tabBar->documentMode());
    QVERIFY(tabBar->usesScrollButtons());
    QCOMPARE(tabBar->elideMode(), Qt::ElideRight);

    QTest::keyClicks(editor, QString(300, QLatin1Char('W')));
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->tabText(0).size(), 300);
    QVERIFY(tabBar->tabRect(0).width() <= 200);
    QCOMPARE(tabBar->height(), titleRow->height());
    QCOMPARE(tabBar->tabRect(0).height(), titleRow->height());

    auto *button = tabButtonAt(tabBar, 0);
    QVERIFY(button != nullptr);
    QCOMPARE(button->size(), QSize(16, 16));
    const int buttonCenter = button->mapTo(titleRow, button->rect().center()).y();
    QVERIFY2(qAbs(buttonCenter - titleRow->height() / 2) <= 1,
             qPrintable(QStringLiteral("TabButton centre y=%1 want %2")
                            .arg(buttonCenter)
                            .arg(titleRow->height() / 2)));
}

void ShellTest::tooltipsAndSaveEnabled()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *openButton = window.findChild<QToolButton *>(QStringLiteral("sidebarOpenButton"));
    auto *menuButton = window.findChild<QToolButton *>(QStringLiteral("menuButton"));
    auto *closeButton = window.findChild<QToolButton *>(QStringLiteral("sidebarCloseButton"));
    auto *newTabButton = window.findChild<QToolButton *>(QStringLiteral("newTabButton"));
    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    QVERIFY(openButton != nullptr);
    QVERIFY(menuButton != nullptr);
    QVERIFY(closeButton != nullptr);
    QVERIFY(newTabButton != nullptr);
    QVERIFY(tabBar != nullptr);
    QCOMPARE(openButton->toolTip(),
             QStringLiteral("Expand Sidebar ")
                 + QKeySequence(Qt::CTRL | Qt::Key_Backslash).toString(QKeySequence::NativeText));
#ifdef Q_OS_MACOS
    QCOMPARE(openButton->toolTip(), QStringLiteral("Expand Sidebar \u2318\\"));
#else
    QCOMPARE(openButton->toolTip(), QStringLiteral("Expand Sidebar Ctrl+\\"));
#endif
    QCOMPARE(menuButton->toolTip(), QStringLiteral("Menu"));
    QCOMPARE(closeButton->toolTip(),
             QStringLiteral("Collapse Sidebar ")
                 + QKeySequence(Qt::CTRL | Qt::Key_Backslash).toString(QKeySequence::NativeText));
#ifdef Q_OS_MACOS
    QCOMPARE(closeButton->toolTip(), QStringLiteral("Collapse Sidebar \u2318\\"));
#else
    QCOMPARE(closeButton->toolTip(), QStringLiteral("Collapse Sidebar Ctrl+\\"));
#endif
    QCOMPARE(newTabButton->toolTip(), QStringLiteral("New note"));
    auto *button = tabButtonAt(tabBar, 0);
    QVERIFY(button != nullptr);
    QCOMPARE(button->toolTip(), QStringLiteral("Close"));
}

void ShellTest::tabMarkers()
{
    MainWindow window;
    window.resize(800, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *newTabButton = window.findChild<QToolButton *>(QStringLiteral("newTabButton"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(newTabButton != nullptr);

    QTest::mouseClick(newTabButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 2);
    QCOMPARE(tabBar->currentIndex(), 1);

    TabButton *inactiveClean = tabButtonAt(tabBar, 0);
    TabButton *activeClean = tabButtonAt(tabBar, 1);
    QVERIFY(inactiveClean != nullptr);
    QVERIFY(activeClean != nullptr);
    QCOMPARE(inactiveClean->size(), QSize(16, 16));
    QCOMPARE(activeClean->size(), QSize(16, 16));

    QCOMPARE(inactiveClean->markerState(), QStringLiteral("hidden"));
    QCOMPARE(activeClean->markerState(), QStringLiteral("x"));

    QPlainTextEdit *second = editorAt(window, 1);
    QVERIFY(second != nullptr);
    QTest::keyClicks(second, QStringLiteral("active"));
    QCoreApplication::processEvents();
    QCOMPARE(activeClean->markerState(), QStringLiteral("disc"));

    QTest::mouseMove(activeClean, QPoint(8, 8));
    QCoreApplication::processEvents();
    QCOMPARE(activeClean->markerState(), QStringLiteral("x-on-mid"));

    QTest::mouseMove(&window, QPoint(400, 300));
    QCoreApplication::processEvents();
    QTest::mouseClick(tabBar, Qt::LeftButton, Qt::NoModifier, tabBar->tabRect(0).center());
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->currentIndex(), 0);
    QCOMPARE(activeClean->markerState(), QStringLiteral("disc"));

    QTest::mouseMove(activeClean, QPoint(8, 8));
    QCoreApplication::processEvents();
    QCOMPARE(activeClean->markerState(), QStringLiteral("x-on-mid"));
}

void ShellTest::closePromptCancelDiscardSave()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *closeTabAction = window.findChild<QAction *>(QStringLiteral("closeTabAction"));
    auto *newTabAction = window.findChild<QAction *>(QStringLiteral("newTabAction"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(closeTabAction != nullptr);
    QVERIFY(newTabAction != nullptr);

    QPlainTextEdit *editor = editorAt(window, 0);
    QVERIFY(editor != nullptr);
    QTest::keyClicks(editor, QStringLiteral("keep me"));
    const int cursor = editor->textCursor().position();
    QVERIFY(editor->document()->isUndoAvailable());
    QCOMPARE(editor->toPlainText(), QStringLiteral("keep me"));

    QTimer::singleShot(0, this, []() { clickBox(QMessageBox::Cancel, QStringLiteral("keep me")); });
    closeTabAction->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 1);
    QCOMPARE(editor->toPlainText(), QStringLiteral("keep me"));
    QCOMPARE(editor->textCursor().position(), cursor);
    QVERIFY(editor->document()->isUndoAvailable());

    newTabAction->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 2);
    tabBar->setCurrentIndex(0);
    QCoreApplication::processEvents();
    QTimer::singleShot(0, this, []() { clickBox(QMessageBox::Discard, QStringLiteral("keep me")); });
    closeTabAction->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 1);
    QPlainTextEdit *remaining = editorAt(window, 0);
    QVERIFY(remaining != nullptr);
    QCOMPARE(remaining->toPlainText(), QString());

    const QString path = dir.filePath(QStringLiteral("note.txt"));
    QVERIFY2(window.saveToPath(path, nullptr), "FAIL saveToPath for close-prompt Save");
    QTest::keyClicks(remaining, QStringLiteral("saved-body"));
    const QByteArray expected = remaining->toPlainText().toUtf8();
    QTimer::singleShot(0, this, []() { clickBox(QMessageBox::Save, QStringLiteral("saved-body")); });
    closeTabAction->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(fileSha(path), sha256(expected));
    QCOMPARE(tabBar->count(), 1);
    QCOMPARE(tabBar->tabText(0), QStringLiteral("Untitled"));
}

void ShellTest::windowTitleAndLastTab()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
    QCOMPARE(window.windowTitle(), QStringLiteral("Untitled - CimpleNote"));

    auto *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *closeTabAction = window.findChild<QAction *>(QStringLiteral("closeTabAction"));
    QVERIFY(editor != nullptr);
    QVERIFY(tabBar != nullptr);
    QVERIFY(closeTabAction != nullptr);
    QTest::keyClicks(editor, QStringLiteral("Meeting notes"));
    QCOMPARE(window.windowTitle(), QStringLiteral("Meeting notes - CimpleNote"));
    QCOMPARE(tabBar->tabText(0), QStringLiteral("Meeting notes"));

    QTimer::singleShot(0, this, []() { clickBox(QMessageBox::Discard, QStringLiteral("Meeting notes")); });
    closeTabAction->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 1);
    QCOMPARE(tabBar->tabText(0), QStringLiteral("Untitled"));
    QCOMPARE(window.windowTitle(), QStringLiteral("Untitled - CimpleNote"));
    QPlainTextEdit *fresh = editorAt(window, 0);
    QVERIFY(fresh != nullptr);
    QCOMPARE(fresh->toPlainText(), QString());
}

void ShellTest::tabReorderKeepsStack()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *newTabAction = window.findChild<QAction *>(QStringLiteral("newTabAction"));
    auto *stack = window.findChild<QStackedWidget *>(QStringLiteral("editorStack"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(newTabAction != nullptr);
    QVERIFY(stack != nullptr);

    QTest::keyClicks(editorAt(window, 0), QStringLiteral("first"));
    newTabAction->trigger();
    QCoreApplication::processEvents();
    QTest::keyClicks(editorAt(window, 1), QStringLiteral("second"));
    QCOMPARE(tabBar->tabText(0), QStringLiteral("first"));
    QCOMPARE(tabBar->tabText(1), QStringLiteral("second"));

    const QRect from = tabBar->tabRect(0);
    const QRect to = tabBar->tabRect(1);
    QTest::mousePress(tabBar, Qt::LeftButton, Qt::NoModifier, from.center());
    const int steps = 12;
    for (int step = 1; step <= steps; ++step) {
        const QPoint pos = from.center() + QPoint(((to.center().x() + to.width()) - from.center().x()) * step / steps, 0);
        QTest::mouseMove(tabBar, pos);
        QCoreApplication::processEvents();
    }
    QTest::mouseRelease(tabBar, Qt::LeftButton, Qt::NoModifier, to.center() + QPoint(to.width(), 0));
    QTest::qWait(80);
    QCoreApplication::processEvents();

    QCOMPARE(tabBar->count(), 2);
    QCOMPARE(stack->count(), 2);
    auto *left = editorAt(window, 0);
    auto *right = editorAt(window, 1);
    QVERIFY(left != nullptr);
    QVERIFY(right != nullptr);
    QCOMPARE(left->toPlainText(), QStringLiteral("second"));
    QCOMPARE(right->toPlainText(), QStringLiteral("first"));
    QCOMPARE(tabBar->tabText(0), QStringLiteral("second"));
    QCOMPARE(tabBar->tabText(1), QStringLiteral("first"));
}

void ShellTest::tabCycleWraps()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *newTabAction = window.findChild<QAction *>(QStringLiteral("newTabAction"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(newTabAction != nullptr);
    newTabAction->trigger();
    newTabAction->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 3);
    QCOMPARE(tabBar->currentIndex(), 2);

    QTest::keySequence(&window, QKeySequence(QKeySequence::NextChild));
    QCOMPARE(tabBar->currentIndex(), 0);
    QTest::keySequence(&window, QKeySequence(QKeySequence::NextChild));
    QCOMPARE(tabBar->currentIndex(), 1);
    QTest::keySequence(&window, QKeySequence(QKeySequence::PreviousChild));
    QCOMPARE(tabBar->currentIndex(), 0);
    QTest::keySequence(&window, QKeySequence(QKeySequence::PreviousChild));
    QCOMPARE(tabBar->currentIndex(), 2);
}

void ShellTest::grabLightAndDark()
{
    MainWindow window;
    window.resize(800, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *newTabButton = window.findChild<QToolButton *>(QStringLiteral("newTabButton"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(newTabButton != nullptr);

    QTest::keyClicks(editorAt(window, 0), QStringLiteral("Shopping list"));
    QTest::mouseClick(newTabButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QPlainTextEdit *active = editorAt(window, 1);
    QVERIFY(active != nullptr);
    QTest::keyClicks(active, QStringLiteral("Meeting notes"));
    QTest::keyClick(active, Qt::Key_Return);
    QTest::keyClicks(active, QStringLiteral("Attendees: Rotanak, Atlas, Forge"));
    QTest::keyClick(active, Qt::Key_Return);
    QTest::keyClicks(active, QStringLiteral("- Pin Qt 6.12"));
    QCOMPARE(tabBar->count(), 2);
    QTest::mouseMove(active, QPoint(24, 40));
    QCoreApplication::processEvents();
    QCOMPARE(tabButtonAt(tabBar, 0)->markerState(), QStringLiteral("disc"));
    QCOMPARE(tabButtonAt(tabBar, 1)->markerState(), QStringLiteral("disc"));

    auto *menuButton = window.findChild<QToolButton *>(QStringLiteral("menuButton"));
    auto *sidebar = window.findChild<QWidget *>(QStringLiteral("sidebar"));
    auto *titleRow = window.findChild<QWidget *>(QStringLiteral("titleRow"));
    QVERIFY(menuButton != nullptr);
    QVERIFY(sidebar != nullptr);
    QVERIFY(titleRow != nullptr);
    QVERIFY(!sidebar->isVisible());

    Theme::apply(Qt::ColorScheme::Light);
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_shell_light.png"));
    assertRenderedScheme(window, Qt::ColorScheme::Light);
    expandSidebar(window);
    QVERIFY(sidebar->isVisible());
    QTest::mouseMove(active, QPoint(24, 40));
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_shell_sidebar_light.png"));
    assertRenderedScheme(window, Qt::ColorScheme::Light);
    auto *previewAction = window.findChild<QAction *>(QStringLiteral("previewAction"));
    QVERIFY(previewAction != nullptr);
    previewAction->setChecked(true);
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_shell_preview_light.png"));
    previewAction->setChecked(false);
    QCoreApplication::processEvents();
    collapseSidebar(window);
    QVERIFY(!sidebar->isVisible());

    Theme::apply(Qt::ColorScheme::Dark);
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_shell_dark.png"));
    assertRenderedScheme(window, Qt::ColorScheme::Dark);
    expandSidebar(window);
    QVERIFY(sidebar->isVisible());
    QTest::mouseMove(active, QPoint(24, 40));
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_shell_sidebar_dark.png"));
    assertRenderedScheme(window, Qt::ColorScheme::Dark);
    previewAction->setChecked(true);
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_shell_preview_dark.png"));
    previewAction->setChecked(false);
    QCoreApplication::processEvents();

    QCOMPARE(titleRow->palette().color(QPalette::Base),
             Theme::paletteFor(Qt::ColorScheme::Dark).color(QPalette::Base));
    QCOMPARE(sidebar->palette().color(QPalette::AlternateBase),
             Theme::paletteFor(Qt::ColorScheme::Dark).color(QPalette::AlternateBase));
    QCOMPARE(active->palette().color(QPalette::Text),
             Theme::paletteFor(Qt::ColorScheme::Dark).color(QPalette::Text));

    Theme::apply(Qt::ColorScheme::Light);
    QCoreApplication::processEvents();
    QCOMPARE(titleRow->palette().color(QPalette::Base),
             Theme::paletteFor(Qt::ColorScheme::Light).color(QPalette::Base));
    QCOMPARE(sidebar->palette().color(QPalette::AlternateBase),
             Theme::paletteFor(Qt::ColorScheme::Light).color(QPalette::AlternateBase));
    QCOMPARE(active->palette().color(QPalette::Text),
             Theme::paletteFor(Qt::ColorScheme::Light).color(QPalette::Text));
    assertRenderedScheme(window, Qt::ColorScheme::Light);
}

void ShellTest::windowCloseDiscardThenCancel()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *saveAction = window.findChild<QAction *>(QStringLiteral("saveAction"));
    auto *newTabAction = window.findChild<QAction *>(QStringLiteral("newTabAction"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(saveAction != nullptr);
    QVERIFY(newTabAction != nullptr);

    QTest::keyClicks(editorAt(window, 0), QStringLiteral("alpha"));
    newTabAction->trigger();
    QCoreApplication::processEvents();
    QTest::keyClicks(editorAt(window, 1), QStringLiteral("beta"));
    QCOMPARE(tabBar->count(), 2);
    QVERIFY(editorAt(window, 0)->document()->isModified());
    QVERIFY(editorAt(window, 1)->document()->isModified());

    QTimer::singleShot(0, this, []() {
        clickBox(QMessageBox::Discard, QStringLiteral("alpha"));
        QTimer::singleShot(0, []() { clickBox(QMessageBox::Cancel, QStringLiteral("beta")); });
    });
    QVERIFY(!window.close());
    QCoreApplication::processEvents();
    QVERIFY(window.isVisible());
    QCOMPARE(tabBar->count(), 2);
    QVERIFY(editorAt(window, 0)->document()->isModified());
    QCOMPARE(editorAt(window, 0)->toPlainText(), QStringLiteral("alpha"));
    QCOMPARE(editorAt(window, 1)->toPlainText(), QStringLiteral("beta"));
    tabBar->setCurrentIndex(0);
    QCoreApplication::processEvents();
    QVERIFY(saveAction->isEnabled());

    QTimer::singleShot(0, this, []() { clickBox(QMessageBox::Cancel, QStringLiteral("alpha")); });
    QVERIFY(!window.close());
    QCoreApplication::processEvents();
    QVERIFY(window.isVisible());
    QCOMPARE(tabBar->count(), 2);
    QVERIFY(editorAt(window, 0)->document()->isModified());
    QVERIFY(saveAction->isEnabled());
}

void ShellTest::closeInactiveTabKeepsStack()
{
    MainWindow window;
    window.resize(800, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *stack = window.findChild<QStackedWidget *>(QStringLiteral("editorStack"));
    auto *newTabAction = window.findChild<QAction *>(QStringLiteral("newTabAction"));
    auto *menuButton = window.findChild<QToolButton *>(QStringLiteral("menuButton"));
    auto *sidebar = window.findChild<QWidget *>(QStringLiteral("sidebar"));
    auto *sidebarList = window.findChild<QListWidget *>(QStringLiteral("sidebarTabList"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(stack != nullptr);
    QVERIFY(newTabAction != nullptr);
    QVERIFY(menuButton != nullptr);
    QVERIFY(sidebar != nullptr);
    QVERIFY(sidebarList != nullptr);

    QTest::keyClicks(editorAt(window, 0), QStringLiteral("one"));
    newTabAction->trigger();
    QCoreApplication::processEvents();
    QTest::keyClicks(editorAt(window, 1), QStringLiteral("two"));
    newTabAction->trigger();
    QCoreApplication::processEvents();
    QTest::keyClicks(editorAt(window, 2), QStringLiteral("three"));
    QCOMPARE(tabBar->count(), 3);
    QCOMPARE(tabBar->currentIndex(), 2);

    expandSidebar(window);
    QVERIFY(sidebar->isVisible());

    QTimer::singleShot(0, this, []() { clickBox(QMessageBox::Discard, QStringLiteral("one")); });
    QTest::mouseClick(tabButtonAt(tabBar, 0), Qt::LeftButton);
    QCoreApplication::processEvents();

    QCOMPARE(tabBar->count(), 2);
    QCOMPARE(stack->count(), 2);
    QCOMPARE(tabBar->currentIndex(), 1);
    QCOMPARE(stack->currentIndex(), 1);
    QWidget *page = stack->currentWidget();
    QVERIFY(page != nullptr);
    auto *visible = page->findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    QVERIFY(visible != nullptr);
    QCOMPARE(visible->toPlainText(), QStringLiteral("three"));
    QCOMPARE(editorAt(window, 1)->toPlainText(), QStringLiteral("three"));
    QCOMPARE(editorAt(window, tabBar->currentIndex()), visible);
    QCOMPARE(sidebarList->currentRow(), 1);
    QCOMPARE(window.windowTitle(), QStringLiteral("three - CimpleNote"));
}

void ShellTest::ctrlWAndCtrlQ()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
    window.activateWindow();
    QCoreApplication::processEvents();

    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *newTabAction = window.findChild<QAction *>(QStringLiteral("newTabAction"));
    auto *closeTabAction = window.findChild<QAction *>(QStringLiteral("closeTabAction"));
    auto *quitAction = window.findChild<QAction *>(QStringLiteral("quitAction"));
    auto *menuButton = window.findChild<QToolButton *>(QStringLiteral("menuButton"));
    auto *sidebar = window.findChild<QWidget *>(QStringLiteral("sidebar"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(newTabAction != nullptr);
    QVERIFY(closeTabAction != nullptr);
    QVERIFY(quitAction != nullptr);
    QVERIFY(menuButton != nullptr);
    QVERIFY(sidebar != nullptr);

    const QKeySequence closeKey(Qt::CTRL | Qt::Key_W);
    const QKeySequence quitKey(Qt::CTRL | Qt::Key_Q);
    QCOMPARE(closeTabAction->shortcut(), closeKey);
    QVERIFY(closeTabAction->shortcuts().contains(closeKey));
    for (const QKeySequence &seq : QKeySequence::keyBindings(QKeySequence::Close)) {
        QVERIFY(closeTabAction->shortcuts().contains(seq));
    }
    QCOMPARE(quitAction->shortcut(), quitKey);
    QVERIFY(quitAction->shortcuts().contains(quitKey));
    for (const QKeySequence &seq : QKeySequence::keyBindings(QKeySequence::Quit)) {
        QVERIFY(quitAction->shortcuts().contains(seq));
    }
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("sidebarCloseTab")) == nullptr);
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("sidebarQuit")) == nullptr);

    QVERIFY(!sidebar->isVisible());
    newTabAction->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 2);
    QCOMPARE(tabBar->currentIndex(), 1);
    QTest::keySequence(&window, closeKey);
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 1);

    expandSidebar(window);
    QVERIFY(sidebar->isVisible());
    newTabAction->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 2);
    QTest::keySequence(&window, closeKey);
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 1);

    QPlainTextEdit *dirty = editorAt(window, 0);
    QVERIFY(dirty != nullptr);
    QTest::keyClicks(dirty, QStringLiteral("keep-quit"));
    QVERIFY(dirty->document()->isModified());
    QTimer::singleShot(0, this, []() { clickBox(QMessageBox::Cancel, QStringLiteral("keep-quit")); });
    QTest::keySequence(&window, QKeySequence(QStringLiteral("Ctrl+Q")));
    QCoreApplication::processEvents();
    QVERIFY(window.isVisible());
    QCOMPARE(tabBar->count(), 1);
    QCOMPARE(dirty->toPlainText(), QStringLiteral("keep-quit"));
    QVERIFY(dirty->document()->isModified());
}

void ShellTest::duplicateOpenSwitches()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("shared.txt"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QVERIFY(file.write(QByteArrayLiteral("hello-shared")) > 0);
    file.close();

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *newTabAction = window.findChild<QAction *>(QStringLiteral("newTabAction"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(newTabAction != nullptr);

    QString error;
    QVERIFY2(window.loadFromPath(path, &error), qPrintable(error));
    QCOMPARE(tabBar->count(), 1);
    QCOMPARE(editorAt(window, 0)->toPlainText(), QStringLiteral("hello-shared"));
    QCOMPARE(window.documentPath(), QFileInfo(path).absoluteFilePath());

    newTabAction->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 2);
    QCOMPARE(tabBar->currentIndex(), 1);

    QVERIFY2(window.loadFromPath(path, &error), qPrintable(error));
    QCOMPARE(tabBar->count(), 2);
    QCOMPARE(tabBar->currentIndex(), 0);
    QCOMPARE(editorAt(window, 0)->toPlainText(), QStringLiteral("hello-shared"));
    QCOMPARE(window.documentPath(), QFileInfo(path).absoluteFilePath());
}

void ShellTest::linuxDesktopChrome()
{
#ifndef Q_OS_LINUX
    QSKIP("XDG_CURRENT_DESKTOP caption layout is Linux-only");
#else
    const QByteArray previousDesktop = qgetenv("XDG_CURRENT_DESKTOP");
    const QByteArray previousSession = qgetenv("XDG_SESSION_DESKTOP");
    const auto restore = qScopeGuard([&]() {
        if (previousDesktop.isEmpty()) {
            qunsetenv("XDG_CURRENT_DESKTOP");
        } else {
            qputenv("XDG_CURRENT_DESKTOP", previousDesktop);
        }
        if (previousSession.isEmpty()) {
            qunsetenv("XDG_SESSION_DESKTOP");
        } else {
            qputenv("XDG_SESSION_DESKTOP", previousSession);
        }
    });

    auto countNamed = [](MainWindow &window, const QString &name) {
        return window.findChildren<QAbstractButton *>(name).size();
    };

    auto assertTopBandAndPillClick = [](MainWindow &window, QWidget *frame) {
        QVERIFY(frame != nullptr);
        window.resize(800, 600);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
        QCoreApplication::processEvents();
        QVERIFY(frame->isVisible());
        const QRegion expected =
            QRegion(frame->rect()).subtracted(QRegion(frame->rect().adjusted(6, 4, -6, -6)));
        QCOMPARE(frame->mask(), expected);

        auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
        auto *newTabAction = window.findChild<QAction *>(QStringLiteral("newTabAction"));
        QVERIFY(tabBar != nullptr);
        QVERIFY(newTabAction != nullptr);
        newTabAction->trigger();
        QCoreApplication::processEvents();
        QCOMPARE(tabBar->count(), 2);
        QCOMPARE(tabBar->currentIndex(), 1);
        const QRect firstTab = tabBar->tabRect(0);
        QVERIFY(firstTab.isValid());
        const QPoint inBar(firstTab.center().x(), 5);
        const QPoint inWindow = tabBar->mapTo(&window, inBar);
        QWidget *hit = window.childAt(inWindow);
        QVERIFY2(hit != nullptr, "FAIL childAt(y=5) was null");
        QVERIFY2(hit == tabBar || tabBar->isAncestorOf(hit),
                 qPrintable(QStringLiteral("y=5 hit %1").arg(hit->objectName())));
        QVERIFY(hit != frame);
        QVERIFY(!frame->isAncestorOf(hit));
        QTest::mouseClick(tabBar, Qt::LeftButton, Qt::NoModifier, inBar);
        QCoreApplication::processEvents();
        QCOMPARE(tabBar->currentIndex(), 0);
    };

    {
        qputenv("XDG_CURRENT_DESKTOP", "KDE");
        qputenv("XDG_SESSION_DESKTOP", "KDE");
        MainWindow window;
        QCOMPARE(countNamed(window, QStringLiteral("captionMinimize")), 1);
        QCOMPARE(countNamed(window, QStringLiteral("captionMaximize")), 1);
        QCOMPARE(countNamed(window, QStringLiteral("captionClose")), 1);
        auto *frame = window.findChild<QWidget *>(QStringLiteral("resizeFrame"));
        assertTopBandAndPillClick(window, frame);
    }

    {
        qputenv("XDG_CURRENT_DESKTOP", "GNOME");
        qputenv("XDG_SESSION_DESKTOP", "gnome");
        MainWindow window;
        QCOMPARE(countNamed(window, QStringLiteral("captionMinimize")), 0);
        QCOMPARE(countNamed(window, QStringLiteral("captionMaximize")), 0);
        QCOMPARE(countNamed(window, QStringLiteral("captionClose")), 1);
        auto *frame = window.findChild<QWidget *>(QStringLiteral("resizeFrame"));
        assertTopBandAndPillClick(window, frame);
    }

    {
        qputenv("XDG_CURRENT_DESKTOP", "Hyprland");
        qputenv("XDG_SESSION_DESKTOP", "hyprland");
        MainWindow window;
        QCOMPARE(countNamed(window, QStringLiteral("captionMinimize")), 0);
        QCOMPARE(countNamed(window, QStringLiteral("captionMaximize")), 0);
        QCOMPARE(countNamed(window, QStringLiteral("captionClose")), 1);
        QVERIFY(window.findChild<QWidget *>(QStringLiteral("resizeFrame")) == nullptr);
    }
#endif
}

void ShellTest::saveWriteFailure()
{
#ifdef Q_OS_UNIX
    if (::geteuid() == 0) {
        QSKIP("root can write through mode 0444 files");
    }
#endif
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("readonly.txt"));
    const QByteArray original = QByteArrayLiteral("byte-identical");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QVERIFY(file.write(original) == original.size());
    file.close();
    const QByteArray before = sha256(original);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
    QString error;
    QVERIFY2(window.loadFromPath(path, &error), qPrintable(error));
    QPlainTextEdit *editor = editorAt(window, 0);
    QVERIFY(editor != nullptr);
    QTest::keyClicks(editor, QStringLiteral(" extra"));
    QVERIFY(editor->document()->isModified());
    auto *saveAction = window.findChild<QAction *>(QStringLiteral("saveAction"));
    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    QVERIFY(saveAction != nullptr);
    QVERIFY(tabBar != nullptr);
    QVERIFY(saveAction->isEnabled());

#ifdef Q_OS_UNIX
    QCOMPARE(::chmod(QFile::encodeName(path).constData(), static_cast<mode_t>(0444)), 0);
    const auto restoreMode = qScopeGuard([&]() {
        ::chmod(QFile::encodeName(path).constData(), static_cast<mode_t>(0644));
    });
#else
    QVERIFY(file.setPermissions(QFileDevice::ReadOwner | QFileDevice::ReadUser
                                | QFileDevice::ReadGroup | QFileDevice::ReadOther));
    const auto restoreMode = qScopeGuard([&]() {
        file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner
                            | QFileDevice::ReadUser | QFileDevice::WriteUser);
    });
#endif

    QTimer::singleShot(0, this, []() { clickWarning(); });
    saveAction->trigger();
    QCoreApplication::processEvents();
    QVERIFY(editor->document()->isModified());
    QVERIFY(saveAction->isEnabled());
    QCOMPARE(fileSha(path), before);

    const QString title = tabBar->tabText(0);
    QTimer::singleShot(0, this, [title]() {
        clickBox(QMessageBox::Save, title);
        QTimer::singleShot(0, []() { clickWarning(); });
    });
    QVERIFY(!window.close());
    QCoreApplication::processEvents();
    QVERIFY(window.isVisible());
    QVERIFY(editor->document()->isModified());
    QVERIFY(saveAction->isEnabled());
    QCOMPARE(fileSha(path), before);
}

void ShellTest::mouseClickSwitchesTab()
{
    MainWindow window;
    window.resize(800, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *stack = window.findChild<QStackedWidget *>(QStringLiteral("editorStack"));
    auto *newTabAction = window.findChild<QAction *>(QStringLiteral("newTabAction"));
    auto *menuButton = window.findChild<QToolButton *>(QStringLiteral("menuButton"));
    auto *sidebar = window.findChild<QWidget *>(QStringLiteral("sidebar"));
    auto *sidebarList = window.findChild<QListWidget *>(QStringLiteral("sidebarTabList"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(stack != nullptr);
    QVERIFY(newTabAction != nullptr);
    QVERIFY(menuButton != nullptr);
    QVERIFY(sidebar != nullptr);
    QVERIFY(sidebarList != nullptr);

    QTest::keyClicks(editorAt(window, 0), QStringLiteral("alpha"));
    newTabAction->trigger();
    QCoreApplication::processEvents();
    QTest::keyClicks(editorAt(window, 1), QStringLiteral("bravo"));
    QCOMPARE(tabBar->currentIndex(), 1);

    expandSidebar(window);
    QVERIFY(sidebar->isVisible());

    const QRect firstTab = tabBar->tabRect(0);
    QVERIFY(firstTab.isValid());
    QTest::mouseClick(tabBar, Qt::LeftButton, Qt::NoModifier, firstTab.center());
    QCoreApplication::processEvents();

    QCOMPARE(tabBar->currentIndex(), 0);
    QCOMPARE(stack->currentIndex(), 0);
    QWidget *page = stack->currentWidget();
    QVERIFY(page != nullptr);
    auto *visible = page->findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    QVERIFY(visible != nullptr);
    QCOMPARE(visible->toPlainText(), QStringLiteral("alpha"));
    QCOMPARE(sidebarList->currentRow(), 0);
    QCOMPARE(window.windowTitle(), QStringLiteral("alpha - CimpleNote"));
}

void ShellTest::hidpiTabGlyphNotCropped()
{
    qreal dpr = 1.0;
    if (QScreen *screen = QGuiApplication::primaryScreen()) {
        dpr = screen->devicePixelRatio();
    }
    if (dpr < 1.5) {
        QSKIP("QT_SCALE_FACTOR=2 required to prove the 12x12 close glyph is not cropped");
    }

    MainWindow window;
    window.resize(800, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *newTabButton = window.findChild<QToolButton *>(QStringLiteral("newTabButton"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(newTabButton != nullptr);

    QTest::keyClicks(editorAt(window, 0), QStringLiteral("hovered"));
    QTest::mouseClick(newTabButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 2);
    QCOMPARE(tabBar->currentIndex(), 1);

    TabButton *hovered = tabButtonAt(tabBar, 0);
    TabButton *activeClean = tabButtonAt(tabBar, 1);
    QVERIFY(hovered != nullptr);
    QVERIFY(activeClean != nullptr);
    QCOMPARE(activeClean->markerState(), QStringLiteral("x"));

    auto countInk = [](const QImage &image, int x0, int y0, int x1, int y1) {
        int n = 0;
        const int xMax = qMin(x1, image.width());
        const int yMax = qMin(y1, image.height());
        for (int y = qMax(0, y0); y < yMax; ++y) {
            for (int x = qMax(0, x0); x < xMax; ++x) {
                if (qAlpha(image.pixel(x, y)) > 40) {
                    ++n;
                }
            }
        }
        return n;
    };

    auto assertFullX = [&](QWidget *button, const QString &fileName, const char *label) {
        QVERIFY(button != nullptr);
        const QImage image = button->grab().toImage();
        QVERIFY2(!image.isNull(), label);
        const QString directory = artifactDirectory();
        QVERIFY2(QDir().mkpath(directory), "FAIL could not create the shell grab directory");
        const QString path = QDir(directory).filePath(fileName);
        QVERIFY2(image.save(path, "PNG"), "FAIL could not save HiDPI glyph PNG");
        const int origin = qRound(2.0 * dpr);
        const int size = qRound(12.0 * dpr);
        const int mid = origin + size / 2;
        const int end = origin + size;
        const int tl = countInk(image, origin, origin, mid, mid);
        const int tr = countInk(image, mid, origin, end, mid);
        const int bl = countInk(image, origin, mid, mid, end);
        const int br = countInk(image, mid, mid, end, end);
        qInfo().noquote() << label << "dpr" << dpr << "image" << image.size() << "quads" << tl << tr
                          << bl << br;
        QVERIFY2(tl > 8 && tr > 8 && bl > 8 && br > 8,
                 qPrintable(QStringLiteral("%1 glyph cropped tl=%2 tr=%3 bl=%4 br=%5")
                                .arg(QLatin1String(label))
                                .arg(tl)
                                .arg(tr)
                                .arg(bl)
                                .arg(br)));
    };

    QCOMPARE(activeClean->markerState(), QStringLiteral("x"));
    assertFullX(activeClean, QStringLiteral("tst_shell_hidpi_active_x.png"), "active clean tab x");

    QTest::mouseMove(hovered, QPoint(8, 8));
    QCoreApplication::processEvents();
    QCOMPARE(hovered->markerState(), QStringLiteral("x-on-mid"));
    assertFullX(hovered, QStringLiteral("tst_shell_hidpi_hover_x.png"), "hovered tab x");
    const QImage hoverImage = hovered->grab().toImage();
    QVERIFY2(!hoverImage.isNull(), "FAIL hovered HiDPI grab");
    const QColor stroke = hovered->palette().color(QPalette::Active, QPalette::ButtonText);
    const QColor fill = hovered->palette().color(QPalette::Light);
    auto countStroke = [&](int x0, int y0, int x1, int y1) {
        int n = 0;
        const int xMax = qMin(x1, hoverImage.width());
        const int yMax = qMin(y1, hoverImage.height());
        for (int y = qMax(0, y0); y < yMax; ++y) {
            for (int x = qMax(0, x0); x < xMax; ++x) {
                const QColor pixel = hoverImage.pixelColor(x, y);
                if (pixel.alpha() <= 40) {
                    continue;
                }
                if (colorDist2(pixel, fill) <= colorDist2(pixel, stroke)) {
                    continue;
                }
                ++n;
            }
        }
        return n;
    };
    const int origin = qRound(2.0 * dpr);
    const int size = qRound(12.0 * dpr);
    const int mid = origin + size / 2;
    const int end = origin + size;
    const int tl = countStroke(origin, origin, mid, mid);
    const int tr = countStroke(mid, origin, end, mid);
    const int bl = countStroke(origin, mid, mid, end);
    const int br = countStroke(mid, mid, end, end);
    qInfo().noquote() << "hovered tab x stroke quads" << tl << tr << bl << br;
    QVERIFY2(tl > 8 && tr > 8 && bl > 8 && br > 8,
             qPrintable(QStringLiteral("hovered glyph stroke cropped tl=%1 tr=%2 bl=%3 br=%4")
                            .arg(tl)
                            .arg(tr)
                            .arg(bl)
                            .arg(br)));
}

void ShellTest::u5bSidebarAndPreview()
{
    MainWindow window;
    window.resize(1200, 760);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *openButton = window.findChild<QToolButton *>(QStringLiteral("sidebarOpenButton"));
    auto *menuButton = window.findChild<QToolButton *>(QStringLiteral("menuButton"));
    auto *closeButton = window.findChild<QToolButton *>(QStringLiteral("sidebarCloseButton"));
    auto *sidebar = window.findChild<QWidget *>(QStringLiteral("sidebar"));
    auto *preview = window.findChild<QTextBrowser *>(QStringLiteral("markdownPreview"));
    auto *splitter = window.findChild<QSplitter *>(QStringLiteral("editorSplitter"));
    auto *timer = window.findChild<QTimer *>(QStringLiteral("previewDebounceTimer"));
    auto *previewAction = window.findChild<QAction *>(QStringLiteral("previewAction"));
    auto *newTabAction = window.findChild<QAction *>(QStringLiteral("newTabAction"));
    auto *openAction = window.findChild<QAction *>(QStringLiteral("openAction"));
    auto *saveAction = window.findChild<QAction *>(QStringLiteral("saveAction"));
    auto *saveAsAction = window.findChild<QAction *>(QStringLiteral("saveAsAction"));
    auto *closeTabAction = window.findChild<QAction *>(QStringLiteral("closeTabAction"));
    auto *quitAction = window.findChild<QAction *>(QStringLiteral("quitAction"));
    auto *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    QVERIFY(openButton != nullptr);
    QVERIFY(menuButton != nullptr);
    QVERIFY(closeButton != nullptr);
    QVERIFY(sidebar != nullptr);
    QVERIFY(preview != nullptr);
    QVERIFY(splitter != nullptr);
    QVERIFY(timer != nullptr);
    QVERIFY(previewAction != nullptr);
    QVERIFY(newTabAction != nullptr);
    QVERIFY(openAction != nullptr);
    QVERIFY(saveAction != nullptr);
    QVERIFY(saveAsAction != nullptr);
    QVERIFY(closeTabAction != nullptr);
    QVERIFY(quitAction != nullptr);
    QVERIFY(editor != nullptr);

    QVERIFY(!sidebar->isVisible());
    QVERIFY(openButton->isVisible());
    QVERIFY(!menuButton->isVisible());
    QVERIFY(!closeButton->isVisible());
    QVERIFY(!preview->isVisible());
    QCOMPARE(preview->openLinks(), false);
    QCOMPARE(splitter->handleWidth(), 1);
    QCOMPARE(timer->interval(), 120);
    QVERIFY(timer->isSingleShot());
    QCOMPARE(previewAction->shortcut(), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M));

    QVERIFY(window.actions().contains(newTabAction));
    QVERIFY(window.actions().contains(openAction));
    QVERIFY(window.actions().contains(saveAction));
    QVERIFY(window.actions().contains(saveAsAction));
    QVERIFY(window.actions().contains(closeTabAction));
    QVERIFY(window.actions().contains(quitAction));
    QVERIFY(window.actions().contains(previewAction));
    newTabAction->trigger();
    QCoreApplication::processEvents();
    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    QVERIFY(tabBar != nullptr);
    QCOMPARE(tabBar->count(), 2);
    closeTabAction->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 1);

    QVERIFY(!window.previewAllowsUrl(QUrl(QStringLiteral("file:///tmp/note.md"))));
    QVERIFY(!window.previewAllowsUrl(QUrl(QStringLiteral("javascript:alert(1)"))));
    QVERIFY(!window.previewAllowsUrl(QUrl(QStringLiteral("http:foo"))));
    QVERIFY(!window.previewAllowsUrl(QUrl(QStringLiteral("http://"))));
    QVERIFY(!window.previewAllowsUrl(QUrl(QStringLiteral("//attacker/share"))));
    QVERIFY(!window.previewAllowsUrl(QUrl(QStringLiteral("\\\\server\\share"))));
    QVERIFY(!window.previewAllowsUrl(QUrl(QStringLiteral("FILE:///etc/passwd"))));
    QVERIFY(!window.previewAllowsUrl(QUrl(QStringLiteral("JavaScript:alert(1)"))));
    QVERIFY(!window.previewAllowsUrl(QUrl(QStringLiteral("ms-msdt:foo"))));
    QVERIFY(!window.previewAllowsUrl(QUrl(QStringLiteral("data:text/html,hi"))));
    QVERIFY(window.previewAllowsUrl(QUrl(QStringLiteral("http://example.com"))));
    QVERIFY(window.previewAllowsUrl(QUrl(QStringLiteral("https://example.com"))));
    window.openPreviewAnchor(QUrl(QStringLiteral("file:///tmp/note.md")));
    window.openPreviewAnchor(QUrl(QStringLiteral("javascript:alert(1)")));

    const QString closedHtml = preview->toHtml();
    QTest::keyClicks(editor, QStringLiteral("# Closed"));
    QTest::qWait(200);
    QCoreApplication::processEvents();
    QVERIFY(!timer->isActive());
    QCOMPARE(preview->toHtml(), closedHtml);
    QVERIFY(!preview->isVisible());

    QTest::keySequence(&window, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M));
    QCoreApplication::processEvents();
    QVERIFY(previewAction->isChecked());
    QVERIFY(preview->isVisible());
    QCOMPARE(splitter->handleWidth(), 1);
    QCOMPARE(editor->parentWidget()->parentWidget()->minimumWidth(), 200);
    QCOMPARE(preview->minimumWidth(), 200);
    const QList<int> openSizes = splitter->sizes();
    QCOMPARE(openSizes.size(), 2);
    QVERIFY(openSizes.at(0) >= 200);
    QVERIFY(openSizes.at(1) >= 200);
    QVERIFY(qAbs(openSizes.at(0) - openSizes.at(1)) <= 2);
    QVERIFY(preview->toHtml().contains(QStringLiteral("Closed")));

    editor->setPlainText(QStringLiteral("**bold** *em*"));
    QCoreApplication::processEvents();
    QVERIFY(timer->isActive());
    const QString pendingHtml = preview->toHtml();
    QVERIFY(pendingHtml.contains(QStringLiteral("Closed")));
    QTest::qWait(50);
    QCoreApplication::processEvents();
    QCOMPARE(preview->toHtml(), pendingHtml);
    QVERIFY(QTest::qWaitFor([&]() { return preview->toHtml().contains(QStringLiteral("bold")); }, 400));
    QVERIFY(!timer->isActive());

    QTest::keySequence(&window, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M));
    QCoreApplication::processEvents();
    QVERIFY(!previewAction->isChecked());
    QVERIFY(!preview->isVisible());

    expandSidebar(window);
    QVERIFY(window.findChild<QObject *>(QStringLiteral("sidebarPreviewRow")) == nullptr);
    editor->setFocus(Qt::OtherFocusReason);
    QVERIFY(editor->hasFocus());
    QTest::keySequence(editor, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M));
    QCoreApplication::processEvents();
    QVERIFY(previewAction->isChecked());
    QVERIFY(preview->isVisible());
    QCOMPARE(window.minimumWidth(), 648);
    window.resize(window.minimumWidth(), 400);
    QCoreApplication::processEvents();
    const QList<int> minSizes = splitter->sizes();
    QCOMPARE(minSizes.size(), 2);
    QVERIFY2(minSizes.at(0) >= 200,
             qPrintable(QStringLiteral("editor pane %1 px at min width").arg(minSizes.at(0))));
    QVERIFY2(minSizes.at(1) >= 200,
             qPrintable(QStringLiteral("preview pane %1 px at min width").arg(minSizes.at(1))));
    collapseSidebar(window);
    QCOMPARE(window.minimumWidth(), 640);
    QVERIFY(preview->isVisible());

    auto *highlighter = window.findChild<MarkdownHighlighter *>(QStringLiteral("markdownHighlighter"));
    QVERIFY(highlighter != nullptr);
    QVERIFY(highlighter->isEnabled());
    editor->setPlainText(QStringLiteral("# Heading"));
    QCoreApplication::processEvents();
    QVERIFY(QTest::qWaitFor(
        [&]() {
            const QTextBlock block = editor->document()->firstBlock();
            return block.isValid() && block.layout() != nullptr && !block.layout()->formats().isEmpty();
        },
        1000));
    const QList<QTextLayout::FormatRange> ranges = editor->document()->firstBlock().layout()->formats();
    bool heading = false;
    for (const QTextLayout::FormatRange &range : ranges) {
        if (range.format.fontWeight() >= QFont::DemiBold) {
            heading = true;
        }
    }
    QVERIFY2(heading, "FAIL MarkdownHighlighter did not mark # Heading as a heading");

    editor->setPlainText(QStringLiteral(
        "# heading\n\n`code`\n\n> quote\n\n| a | b |\n| --- | --- |\n| c | d |\n\n"
        "[link](https://example.com)\n"));
    QVERIFY(QTest::qWaitFor(
        [&]() {
            QTextDocument *pdoc = preview->document();
            return pdoc != nullptr && pdoc->rootFrame() != nullptr
                && !pdoc->rootFrame()->childFrames().isEmpty()
                && preview->toPlainText().contains(QStringLiteral("heading"));
        },
        800));
    const QString darkChrome = previewChromeError(preview, editor, Qt::ColorScheme::Dark);
    QVERIFY2(darkChrome.isEmpty(), qPrintable(darkChrome));
    const QString lightChrome = previewChromeError(preview, editor, Qt::ColorScheme::Light);
    QVERIFY2(lightChrome.isEmpty(), qPrintable(lightChrome));

    editor->setPlainText(QStringLiteral("> quote\n"));
    QVERIFY(QTest::qWaitFor(
        [&]() {
            return !preview->toHtml().contains(QLatin1String("heading"))
                && preview->toPlainText().contains(QStringLiteral("quote"));
        },
        800));
    const QString darkQuote = isolatedQuoteMidlightError(preview, editor, Qt::ColorScheme::Dark);
    QVERIFY2(darkQuote.isEmpty(), qPrintable(darkQuote));
    const QString lightQuote = isolatedQuoteMidlightError(preview, editor, Qt::ColorScheme::Light);
    QVERIFY2(lightQuote.isEmpty(), qPrintable(lightQuote));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("huge.md"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QVERIFY(file.write(QByteArray(static_cast<qsizetype>(Document::fastThresholdBytes()), 'x'))
            == Document::fastThresholdBytes());
    file.close();

    {
        MainWindow fastWindow;
        QString error;
        QVERIFY2(fastWindow.loadFromPath(path, &error), qPrintable(error));
        QVERIFY(!fastWindow.highlightingEnabled());
        auto *fastHighlighter =
            fastWindow.findChild<MarkdownHighlighter *>(QStringLiteral("markdownHighlighter"));
        QVERIFY(fastHighlighter != nullptr);
        QVERIFY(!fastHighlighter->isEnabled());
        auto *fastPreviewAction = fastWindow.findChild<QAction *>(QStringLiteral("previewAction"));
        auto *fastPreview = fastWindow.findChild<QTextBrowser *>(QStringLiteral("markdownPreview"));
        QVERIFY(fastPreviewAction != nullptr);
        QVERIFY(fastPreview != nullptr);
        fastPreviewAction->setChecked(true);
        QCoreApplication::processEvents();
        QVERIFY(!fastPreview->isHidden());
        QVERIFY(fastPreview->toPlainText().contains(QStringLiteral("Preview unavailable for large files")));

        auto *fastEditor = fastWindow.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
        QVERIFY(fastEditor != nullptr);
        fastEditor->selectAll();
        fastEditor->insertPlainText(QStringLiteral("# shrunk loaded file"));
        QCoreApplication::processEvents();
        QVERIFY2(fastWindow.highlightingEnabled(),
                 "FAIL loaded Fast file stayed in Fast mode after shrinking below 50 MiB");
        QVERIFY2(fastHighlighter->isEnabled(),
                 "FAIL highlighter stayed disabled after shrinking a loaded Fast file");
        QVERIFY(QTest::qWaitFor(
            [&]() {
                const QString text = fastPreview->toPlainText();
                return !text.contains(QStringLiteral("Preview unavailable for large files"))
                    && text.contains(QStringLiteral("shrunk loaded file"));
            },
            400));
        QVERIFY2(!fastPreview->toPlainText().contains(
                     QStringLiteral("Preview unavailable for large files")),
                 "FAIL preview kept the large-file notice after shrinking a loaded Fast file");
        QVERIFY2(fastPreview->toPlainText().contains(QStringLiteral("shrunk loaded file"))
                     || fastPreview->toHtml().contains(QStringLiteral("<h1")),
                 "FAIL preview did not render the heading after shrinking a loaded Fast file");
    }

    {
        MainWindow pasteWindow;
        auto *pasteEditor = pasteWindow.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
        QVERIFY(pasteEditor != nullptr);
        pasteEditor->setPlainText(QString(static_cast<qsizetype>(Document::fastThresholdBytes()),
                                          QLatin1Char('x')));
        QCoreApplication::processEvents();
        QVERIFY(!pasteWindow.highlightingEnabled());
        auto *pasteHighlighter =
            pasteWindow.findChild<MarkdownHighlighter *>(QStringLiteral("markdownHighlighter"));
        QVERIFY(pasteHighlighter != nullptr);
        QVERIFY(!pasteHighlighter->isEnabled());
        auto *pastePreviewAction = pasteWindow.findChild<QAction *>(QStringLiteral("previewAction"));
        auto *pastePreview = pasteWindow.findChild<QTextBrowser *>(QStringLiteral("markdownPreview"));
        QVERIFY(pastePreviewAction != nullptr);
        QVERIFY(pastePreview != nullptr);
        pastePreviewAction->setChecked(true);
        QCoreApplication::processEvents();
        QVERIFY(!pastePreview->isHidden());
        QVERIFY(pastePreview->toPlainText().contains(
            QStringLiteral("Preview unavailable for large files")));
    }

    {
        MainWindow utfWindow;
        const QString utfPath = dir.filePath(QStringLiteral("utf8-fast.md"));
        QFile utfFile(utfPath);
        QVERIFY(utfFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QByteArray chunk;
        chunk.reserve(1024 * 1024);
        while (chunk.size() + 2 <= 1024 * 1024) {
            chunk.append('\xC2');
            chunk.append('\xA9');
        }
        qint64 remaining = Document::fastThresholdBytes();
        while (remaining > 0) {
            const qint64 n = qMin(remaining, static_cast<qint64>(chunk.size()));
            QVERIFY(utfFile.write(chunk.constData(), static_cast<int>(n)) == n);
            remaining -= n;
        }
        utfFile.close();
        QString utfError;
        QVERIFY2(utfWindow.loadFromPath(utfPath, &utfError), qPrintable(utfError));
        QVERIFY2(!utfWindow.highlightingEnabled(),
                 "FAIL 50 MiB multi-byte UTF-8 load left Fast mode");
        auto *utfEditor = utfWindow.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
        QVERIFY(utfEditor != nullptr);
        auto *utfDoc = utfWindow.findChild<Document *>();
        QVERIFY(utfDoc != nullptr);
        QVERIFY2(!utfDoc->isDirty(),
                 "FAIL Fast loadFromPath left Document dirty");
        QVERIFY2(!utfEditor->document()->isModified(),
                 "FAIL Fast loadFromPath left QTextDocument modified");
        QTextCursor cursor = utfEditor->textCursor();
        cursor.movePosition(QTextCursor::Start);
        cursor.insertText(QStringLiteral("x"));
        utfEditor->setTextCursor(cursor);
        QCoreApplication::processEvents();
        QVERIFY2(!utfWindow.highlightingEnabled(),
                 "FAIL 50 MiB multi-byte UTF-8 file left Fast mode after a 1-char edit");
        utfEditor->selectAll();
        utfEditor->insertPlainText(QStringLiteral("# shrunk"));
        QCoreApplication::processEvents();
        QVERIFY2(utfWindow.highlightingEnabled(),
                 "FAIL 50 MiB multi-byte UTF-8 file stayed in Fast mode after shrinking");
    }
}

int expectedSidebarMaxW(const QWidget &window, bool previewOpen)
{
    const int minEditorW = previewOpen ? 401 : 320;
    return qBound(180, qMin(360, window.width() - 24 - minEditorW), 360);
}

void dragSidebarBy(QWidget *handle, int dx)
{
    QVERIFY(handle != nullptr);
    const QPoint start = handle->rect().center();
    QTest::mousePress(handle, Qt::LeftButton, Qt::NoModifier, start);
    const QPoint dest = start + QPoint(dx, 0);
    QMouseEvent move(QEvent::MouseMove,
                     QPointF(dest),
                     QPointF(handle->mapToGlobal(dest)),
                     Qt::NoButton,
                     Qt::LeftButton,
                     Qt::NoModifier);
    QVERIFY(QCoreApplication::sendEvent(handle, &move));
    QTest::mouseRelease(handle, Qt::LeftButton, Qt::NoModifier, dest);
    QCoreApplication::processEvents();
}

void assertSidebarFlush(QWidget &window, int w)
{
    auto *shell = window.findChild<QWidget *>(QStringLiteral("shell"));
    auto *sidebar = window.findChild<QWidget *>(QStringLiteral("sidebar"));
    auto *surface = window.findChild<QWidget *>(QStringLiteral("editorSurface"));
    auto *closeButton = window.findChild<QToolButton *>(QStringLiteral("sidebarCloseButton"));
    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *handle = window.findChild<QWidget *>(QStringLiteral("sidebarResizeHandle"));
    auto *titleRow = window.findChild<QWidget *>(QStringLiteral("titleRow"));
    QVERIFY(shell != nullptr);
    QVERIFY(sidebar != nullptr);
    QVERIFY(surface != nullptr);
    QVERIFY(closeButton != nullptr);
    QVERIFY(tabBar != nullptr);
    QVERIFY(handle != nullptr);
    QVERIFY(titleRow != nullptr);
    QCOMPARE(sidebar->width(), w);
    QCOMPARE(sidebar->mapTo(shell, QPoint(0, 0)).x(), 8);
    QCOMPARE(handle->mapTo(shell, QPoint(0, 0)).x(), 8 + w);
    QCOMPARE(handle->width(), 8);
    QCOMPARE(handle->mapTo(shell, QPoint(0, 0)).y(), titleRow->height() + 4);
    QCOMPARE(handle->height(), shell->height() - titleRow->height() - 4 - 8);
    QCOMPARE(surface->mapTo(shell, QPoint(0, 0)).x(), 8 + w + 8);
    QCOMPARE(closeButton->mapTo(shell, QPoint(0, 0)).x(), 8 + w - 24);
    QCOMPARE(closeButton->mapTo(shell, QPoint(0, 0)).x() + closeButton->width(), 8 + w);
    QCOMPARE(tabBar->mapTo(shell, QPoint(0, 0)).x(), 8 + w + 8);
}

QString sidebarIconName(QListWidgetItem *item)
{
    return item != nullptr ? item->data(Qt::UserRole + 1).toString() : QString();
}

void ShellTest::section1010Polish()
{
    MainWindow window;
    window.resize(1200, 760);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *handle = window.findChild<QWidget *>(QStringLiteral("sidebarResizeHandle"));
    auto *sidebar = window.findChild<QWidget *>(QStringLiteral("sidebar"));
    auto *sidebarList = window.findChild<QListWidget *>(QStringLiteral("sidebarTabList"));
    auto *preview = window.findChild<QTextBrowser *>(QStringLiteral("markdownPreview"));
    auto *previewAction = window.findChild<QAction *>(QStringLiteral("previewAction"));
    auto *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    auto *surface = window.findChild<QWidget *>(QStringLiteral("editorSurface"));
    QVERIFY2(handle != nullptr, "FAIL sidebarResizeHandle missing");
    QVERIFY(sidebar != nullptr);
    QVERIFY(sidebarList != nullptr);
    QVERIFY(preview != nullptr);
    QVERIFY(previewAction != nullptr);
    QVERIFY(editor != nullptr);
    QVERIFY(surface != nullptr);

    QVERIFY(!sidebar->isVisible());
    QVERIFY(!handle->isVisible());
    QCOMPARE(handle->cursor().shape(), Qt::SplitHCursor);

    expandSidebar(window);
    QVERIFY(sidebar->isVisible());
    QVERIFY(handle->isVisible());
    QCOMPARE(sidebar->width(), 220);
    QCOMPARE(handle->width(), 8);
    QCOMPARE(handle->cursor().shape(), Qt::SplitHCursor);
    assertSidebarFlush(window, 220);

    QVERIFY(sidebarList->count() >= 1);
    QListWidgetItem *untitled = sidebarList->item(0);
    QVERIFY(untitled != nullptr);
    QVERIFY2(!untitled->icon().isNull(), "FAIL untitled sidebarTabList row icon is null");
    QVERIFY(!untitled->icon().pixmap(QSize(14, 14)).isNull());
    QCOMPARE(untitled->icon().pixmap(QSize(14, 14)).size(),
             Icons::fileText().pixmap(QSize(14, 14)).size());
    QCOMPARE(sidebarIconName(untitled), QStringLiteral("file-text"));
    QVERIFY(!untitled->text().startsWith(QStringLiteral("\u2022")));
    QVERIFY(!untitled->text().contains(QStringLiteral("\u2022")));
    QVERIFY(!untitled->data(Qt::UserRole).toBool());
    QVERIFY(!editor->document()->isModified());

    QTest::keyClicks(editor, QStringLiteral("dirty-note"));
    QVERIFY(editor->document()->isModified());
    untitled = sidebarList->item(0);
    QVERIFY(untitled != nullptr);
    QVERIFY2(!untitled->icon().isNull(), "FAIL modified untitled icon was replaced");
    QCOMPARE(sidebarIconName(untitled), QStringLiteral("file-text"));
    QVERIFY(untitled->data(Qt::UserRole).toBool());
    QVERIFY(!untitled->text().startsWith(QStringLiteral("\u2022")));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QString error;
    const QString txtPath = dir.filePath(QStringLiteral("note.txt"));
    QVERIFY2(window.saveToPath(txtPath, &error), qPrintable(error));
    QVERIFY(!editor->document()->isModified());
    untitled = sidebarList->item(0);
    QVERIFY(untitled != nullptr);
    QCOMPARE(sidebarIconName(untitled), QStringLiteral("file-text"));
    QVERIFY(!untitled->icon().isNull());
    QVERIFY(!untitled->data(Qt::UserRole).toBool());

    QTest::keyClicks(editor, QStringLiteral("-edit"));
    QVERIFY(editor->document()->isModified());
    untitled = sidebarList->item(0);
    QVERIFY(untitled != nullptr);
    QCOMPARE(sidebarIconName(untitled), QStringLiteral("file-text"));
    QVERIFY(!untitled->icon().isNull());
    QVERIFY(untitled->data(Qt::UserRole).toBool());

    const QString mdPath = dir.filePath(QStringLiteral("note.md"));
    QVERIFY2(window.saveToPath(mdPath, &error), qPrintable(error));
    untitled = sidebarList->item(0);
    QVERIFY(untitled != nullptr);
    QCOMPARE(sidebarIconName(untitled), QStringLiteral("file-code"));
    QVERIFY(!untitled->icon().isNull());
    QVERIFY(!untitled->data(Qt::UserRole).toBool());

    auto *newTabAction = window.findChild<QAction *>(QStringLiteral("newTabAction"));
    QVERIFY(newTabAction != nullptr);
    const struct {
        const char *name;
        const char *icon;
        const char *body;
    } files[] = {
        {"readme.markdown", "file-code", "markdown body"},
        {"UPPER.MD", "file-code", "md body"},
        {"notes.mdown", "file-code", "mdown body"},
        {"page.mkd", "file-code", "mkd body"},
        {"plain.rst", "file-text", "rst body"},
    };
    for (const auto &file : files) {
        newTabAction->trigger();
        QCoreApplication::processEvents();
        const QString path = dir.filePath(QString::fromLatin1(file.name));
        QFile out(path);
        QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QVERIFY(out.write(file.body) > 0);
        out.close();
        QVERIFY2(window.loadFromPath(path, &error), qPrintable(error));
        QListWidgetItem *item = sidebarList->currentItem();
        QVERIFY(item != nullptr);
        QVERIFY2(!item->icon().isNull(),
                 qPrintable(QStringLiteral("FAIL %1 icon is null").arg(file.name)));
        QCOMPARE(sidebarIconName(item), QString::fromLatin1(file.icon));
        QVERIFY(!item->text().startsWith(QStringLiteral("\u2022")));
        QVERIFY(!item->data(Qt::UserRole).toBool());
    }

    auto *stack = window.findChild<QStackedWidget *>(QStringLiteral("editorStack"));
    QVERIFY(stack != nullptr);
    editor = editorAt(window, stack->currentIndex());
    QVERIFY(editor != nullptr);
    editor->setPlainText(QStringLiteral(
        "# heading\n\n`code`\n\n> quote\n\n| a | b |\n| --- | --- |\n| c | d |\n"));
    QCoreApplication::processEvents();
    previewAction->setChecked(true);
    QCoreApplication::processEvents();
    QVERIFY(preview->isVisible());
    QVERIFY(QTest::qWaitFor(
        [&]() {
            QTextDocument *doc = preview->document();
            return doc != nullptr && doc->rootFrame() != nullptr
                && !doc->rootFrame()->childFrames().isEmpty()
                && preview->toPlainText().contains(QStringLiteral("heading"));
        },
        800));
    QTextDocument *pdoc = preview->document();
    QVERIFY(pdoc != nullptr);
    QCOMPARE(pdoc->defaultFont().pixelSize(), 14);
    const QString css = pdoc->defaultStyleSheet();
    QVERIFY2(css.contains(QStringLiteral("14px")), "FAIL markdownPreview stylesheet missing 14px");
    QVERIFY2(!css.contains(QRegularExpression(QStringLiteral("\\d+\\s*pt\\b"))),
             "FAIL markdownPreview stylesheet uses pt");
    QVERIFY(css.contains(QStringLiteral("13px")));
    QVERIFY(css.contains(QStringLiteral("22px")));
    QVERIFY(css.contains(QStringLiteral("18px")));
    QVERIFY(css.contains(QStringLiteral("16px")));
    const QString chrome = previewChromeError(preview, editor, Qt::ColorScheme::Light);
    QVERIFY2(chrome.isEmpty(), qPrintable(chrome));

    Theme::apply(Qt::ColorScheme::Light);
    QCoreApplication::processEvents();

    previewAction->setChecked(false);
    QCoreApplication::processEvents();
    QVERIFY(!preview->isVisible());

    dragSidebarBy(handle, 40);
    const int dragged = sidebar->width();
    QVERIFY(dragged > 220);
    QVERIFY(dragged >= 180);
    QVERIFY(dragged <= expectedSidebarMaxW(window, false));
    assertSidebarFlush(window, dragged);

    collapseSidebar(window);
    QVERIFY(!sidebar->isVisible());
    QVERIFY(!handle->isVisible());
    expandSidebar(window);
    QVERIFY(handle->isVisible());
    QCOMPARE(sidebar->width(), dragged);
    assertSidebarFlush(window, dragged);

    dragSidebarBy(handle, -2000);
    QCOMPARE(sidebar->width(), 180);
    assertSidebarFlush(window, 180);

    dragSidebarBy(handle, 2000);
    QCOMPARE(sidebar->width(), expectedSidebarMaxW(window, false));
    assertSidebarFlush(window, expectedSidebarMaxW(window, false));

    window.resize(640, 400);
    QCoreApplication::processEvents();
    const int maxAt640 = expectedSidebarMaxW(window, false);
    QCOMPARE(maxAt640, qBound(180, qMin(360, 640 - 24 - 320), 360));
    QVERIFY(sidebar->width() <= maxAt640);
    QCOMPARE(sidebar->width(), maxAt640);
    assertSidebarFlush(window, sidebar->width());

    window.resize(700, 500);
    QCoreApplication::processEvents();
    dragSidebarBy(handle, 2000);
    QCOMPARE(sidebar->width(), expectedSidebarMaxW(window, false));
    previewAction->setChecked(true);
    QCoreApplication::processEvents();
    const int maxPreview = expectedSidebarMaxW(window, true);
    QCOMPARE(maxPreview, qBound(180, qMin(360, window.width() - 24 - 401), 360));
    QCOMPARE(sidebar->width(), maxPreview);
    assertSidebarFlush(window, maxPreview);
    QVERIFY(surface->mapTo(window.findChild<QWidget *>(QStringLiteral("shell")), QPoint(0, 0)).x()
            == 8 + sidebar->width() + 8);
}

void ShellTest::section1011SidebarToggle()
{
    MainWindow window;
    window.resize(1200, 760);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
    window.activateWindow();
    QCoreApplication::processEvents();

    auto *sidebar = window.findChild<QWidget *>(QStringLiteral("sidebar"));
    auto *sidebarList = window.findChild<QListWidget *>(QStringLiteral("sidebarTabList"));
    auto *heading = window.findChild<QWidget *>(QStringLiteral("sidebarHeading"));
    auto *openButton = window.findChild<QToolButton *>(QStringLiteral("sidebarOpenButton"));
    auto *closeButton = window.findChild<QToolButton *>(QStringLiteral("sidebarCloseButton"));
    auto *handle = window.findChild<QWidget *>(QStringLiteral("sidebarResizeHandle"));
    auto *preview = window.findChild<QTextBrowser *>(QStringLiteral("markdownPreview"));
    auto *previewAction = window.findChild<QAction *>(QStringLiteral("previewAction"));
    auto *toggleSidebarAction = window.findChild<QAction *>(QStringLiteral("toggleSidebarAction"));
    auto *appMenu = window.findChild<QMenu *>(QStringLiteral("appMenu"));
    auto *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    QVERIFY(sidebar != nullptr);
    QVERIFY(sidebarList != nullptr);
    QVERIFY(heading != nullptr);
    QVERIFY(openButton != nullptr);
    QVERIFY(closeButton != nullptr);
    QVERIFY(handle != nullptr);
    QVERIFY(preview != nullptr);
    QVERIFY(previewAction != nullptr);
    QVERIFY(toggleSidebarAction != nullptr);
    QVERIFY(appMenu != nullptr);
    QVERIFY(editor != nullptr);

    QVERIFY(!sidebar->isVisible());
    QVERIFY(window.findChild<QObject *>(QStringLiteral("sidebarPreviewRow")) == nullptr);
    QVERIFY(window.findChild<QObject *>(QStringLiteral("sidebarPreviewShortcut")) == nullptr);

    expandSidebar(window);
    QVERIFY(sidebar->isVisible());
    QVERIFY(window.findChild<QObject *>(QStringLiteral("sidebarPreviewRow")) == nullptr);
    QVERIFY(window.findChild<QObject *>(QStringLiteral("sidebarPreviewShortcut")) == nullptr);

    QLayout *sidebarLayout = sidebar->layout();
    QVERIFY(sidebarLayout != nullptr);
    QCOMPARE(sidebarLayout->count(), 2);
    QVERIFY(sidebarLayout->itemAt(0) != nullptr);
    QVERIFY(sidebarLayout->itemAt(1) != nullptr);
    QCOMPARE(sidebarLayout->itemAt(0)->widget(), heading);
    QCOMPARE(sidebarLayout->itemAt(0)->widget()->objectName(), QStringLiteral("sidebarHeading"));
    QCOMPARE(sidebarLayout->itemAt(1)->widget(), sidebarList);
    QCOMPARE(sidebarLayout->itemAt(1)->widget()->objectName(), QStringLiteral("sidebarTabList"));
    QCOMPARE(sidebarList->geometry().bottom() + 1, sidebar->height() - 12);

    collapseSidebar(window);
    QVERIFY(!sidebar->isVisible());
    QVERIFY(window.findChild<QObject *>(QStringLiteral("sidebarPreviewRow")) == nullptr);
    QVERIFY(window.findChild<QObject *>(QStringLiteral("sidebarPreviewShortcut")) == nullptr);

    QVERIFY(window.actions().contains(previewAction));
    QCOMPARE(previewAction->shortcut(), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M));
    editor->setFocus(Qt::OtherFocusReason);
    QVERIFY(editor->hasFocus());
    QVERIFY(!preview->isVisible());
    QTest::keySequence(editor, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M));
    QCoreApplication::processEvents();
    QVERIFY(preview->isVisible());
    QCOMPARE(preview->objectName(), QStringLiteral("markdownPreview"));
    QTest::keySequence(editor, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M));
    QCoreApplication::processEvents();
    QVERIFY(!preview->isVisible());

    expandSidebar(window);
    editor->setFocus(Qt::OtherFocusReason);
    QVERIFY(editor->hasFocus());
    QTest::keySequence(editor, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M));
    QCoreApplication::processEvents();
    QVERIFY(preview->isVisible());
    QTest::keySequence(editor, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M));
    QCoreApplication::processEvents();
    QVERIFY(!preview->isVisible());
    collapseSidebar(window);

    const QList<QAction *> menuActions = appMenu->actions();
    QCOMPARE(menuActions.size(), 7);
    QCOMPARE(menuActions.at(0)->text(), QStringLiteral("New tab"));
    QCOMPARE(menuActions.at(1)->text(), QStringLiteral("Open\u2026"));
    QCOMPARE(menuActions.at(2)->text(), QStringLiteral("Save"));
    QCOMPARE(menuActions.at(3)->text(), QStringLiteral("Save As\u2026"));
    QVERIFY(menuActions.at(4)->isSeparator());
    QCOMPARE(menuActions.at(5)->text(), QStringLiteral("Close tab"));
    QCOMPARE(menuActions.at(6)->text(), QStringLiteral("Quit"));
    QVERIFY(!menuActions.contains(previewAction));
    QVERIFY(!menuActions.contains(toggleSidebarAction));

    QVERIFY(window.actions().contains(toggleSidebarAction));
    QCOMPARE(toggleSidebarAction->objectName(), QStringLiteral("toggleSidebarAction"));
    QCOMPARE(toggleSidebarAction->shortcuts(),
             (QList<QKeySequence>{QKeySequence(Qt::CTRL | Qt::Key_Backslash)}));
    QCOMPARE(toggleSidebarAction->shortcutContext(), Qt::WindowShortcut);
    QCOMPARE(toggleSidebarAction->autoRepeat(), false);
    const QKeySequence toggleKey(Qt::CTRL | Qt::Key_Backslash);
    const QList<QAction *> windowActions = window.findChildren<QAction *>();
    for (QAction *action : windowActions) {
        if (action == toggleSidebarAction) {
            continue;
        }
        QVERIFY(!action->shortcuts().contains(toggleKey));
    }

    QTest::keyClicks(editor, QStringLiteral("keep-backslash"));
    QCOMPARE(editor->toPlainText(), QStringLiteral("keep-backslash"));
    editor->setFocus(Qt::OtherFocusReason);
    QVERIFY(editor->hasFocus());
    QVERIFY(!sidebar->isVisible());
    QVERIFY(openButton->isVisible());
    QVERIFY(!closeButton->isVisible());
    QVERIFY(!handle->isVisible());
    QTest::keySequence(editor, QKeySequence(Qt::CTRL | Qt::Key_Backslash));
    QCoreApplication::processEvents();
    QVERIFY(sidebar->isVisible());
    QVERIFY(closeButton->isVisible());
    QVERIFY(handle->isVisible());
    QVERIFY(!openButton->isVisible());
    QCOMPARE(editor->toPlainText(), QStringLiteral("keep-backslash"));
    QVERIFY(editor->hasFocus());
    QTest::keySequence(editor, QKeySequence(Qt::CTRL | Qt::Key_Backslash));
    QCoreApplication::processEvents();
    QVERIFY(!sidebar->isVisible());
    QVERIFY(!closeButton->isVisible());
    QVERIFY(!handle->isVisible());
    QVERIFY(openButton->isVisible());
    QCOMPARE(editor->toPlainText(), QStringLiteral("keep-backslash"));
    QVERIFY(editor->hasFocus());

    QTest::keySequence(editor, QKeySequence(Qt::CTRL | Qt::Key_Backslash));
    QCoreApplication::processEvents();
    QVERIFY(sidebar->isVisible());
    QCOMPARE(sidebar->width(), 220);
    dragSidebarBy(handle, 40);
    QCOMPARE(sidebar->width(), 260);
    editor->setFocus(Qt::OtherFocusReason);
    QVERIFY(editor->hasFocus());
    QTest::keySequence(editor, QKeySequence(Qt::CTRL | Qt::Key_Backslash));
    QCoreApplication::processEvents();
    QVERIFY(!sidebar->isVisible());
    QCOMPARE(editor->toPlainText(), QStringLiteral("keep-backslash"));
    QVERIFY(editor->hasFocus());
    QTest::keySequence(editor, QKeySequence(Qt::CTRL | Qt::Key_Backslash));
    QCoreApplication::processEvents();
    QVERIFY(sidebar->isVisible());
    QCOMPARE(sidebar->width(), 260);
    QCOMPARE(editor->toPlainText(), QStringLiteral("keep-backslash"));
    QVERIFY(editor->hasFocus());

    const QString nativeToggle =
        QKeySequence(Qt::CTRL | Qt::Key_Backslash).toString(QKeySequence::NativeText);
    QCOMPARE(openButton->toolTip(), QStringLiteral("Expand Sidebar ") + nativeToggle);
    QCOMPARE(closeButton->toolTip(), QStringLiteral("Collapse Sidebar ") + nativeToggle);
#ifdef Q_OS_MACOS
    QCOMPARE(openButton->toolTip(), QStringLiteral("Expand Sidebar \u2318\\"));
    QCOMPARE(closeButton->toolTip(), QStringLiteral("Collapse Sidebar \u2318\\"));
#else
    QCOMPARE(openButton->toolTip(), QStringLiteral("Expand Sidebar Ctrl+\\"));
    QCOMPARE(closeButton->toolTip(), QStringLiteral("Collapse Sidebar Ctrl+\\"));
#endif

    dragSidebarBy(handle, -2000);
    QCOMPARE(sidebar->width(), 180);
}

QTEST_MAIN(ShellTest)
#include "tst_shell.moc"
