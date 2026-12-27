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
#include <QCursor>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QEvent>
#include <QImage>
#include <QPixmap>
#include <QKeySequence>
#include <QPaintDevice>
#include <QLayout>
#include <QList>
#include <QMouseEvent>
#include <QPainter>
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
#include <QStringList>
#include <QToolButton>
#include <QUrl>
#include <QWidget>
#include <QWindow>
#include <QtMath>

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

int chromeTitleWidth(const QString &title, const QPaintDevice *device)
{
    QFont font = QApplication::font();
    font.setPixelSize(12);
    font.setWeight(QFont::Medium);
    return qCeil(QFontMetricsF(font, device).horizontalAdvance(title));
}

QRect deviceInkToLogical(int minX, int minY, int maxX, int maxY, qreal dpr, const QPoint &origin)
{
    const int left = qFloor(static_cast<qreal>(minX) / dpr) - origin.x();
    const int top = qFloor(static_cast<qreal>(minY) / dpr) - origin.y();
    const int right = qFloor(static_cast<qreal>(maxX + 1) / dpr) - origin.x() - 1;
    const int bottom = qFloor(static_cast<qreal>(maxY + 1) / dpr) - origin.y() - 1;
    return QRect(QPoint(left, top), QPoint(right, bottom));
}

QWidget *visibleMovingTab(QTabBar *tabBar)
{
    const QObjectList kids = tabBar->children();
    for (QObject *object : kids) {
        auto *widget = qobject_cast<QWidget *>(object);
        if (widget == nullptr || !widget->isVisible()) {
            continue;
        }
        if (qobject_cast<QAbstractButton *>(widget) != nullptr) {
            continue;
        }
        return widget;
    }
    return nullptr;
}

QRect mapTabRectToWindow(QWidget &window, QTabBar *tabBar, const QRect &tab)
{
    return QRect(tabBar->mapTo(&window, tab.topLeft()), tab.size());
}

bool isLightPillPixel(const QColor &pixel, const QColor &light, const QColor &base)
{
    return colorNear(pixel, light, 6) && colorDist2(pixel, light) <= colorDist2(pixel, base);
}

QRect scanPaintedPill(QWidget &window, QTabBar *tabBar, int index, const QImage &image)
{
    const QPalette palette = tabBar->palette();
    const QColor light = palette.color(QPalette::Light);
    const QColor base = palette.color(QPalette::Base);
    const QRect tab = tabBar->tabRect(index);
    const QRect inWindow = mapTabRectToWindow(window, tabBar, tab);
    const qreal dpr = image.devicePixelRatio();
    int minX = image.width();
    int minY = image.height();
    int maxX = -1;
    int maxY = -1;
    const int x0 = qBound(0, qRound(static_cast<qreal>(inWindow.left()) * dpr), image.width() - 1);
    const int y0 = qBound(0, qRound(static_cast<qreal>(inWindow.top()) * dpr), image.height() - 1);
    const int x1 = qBound(0, qRound(static_cast<qreal>(inWindow.right() + 1) * dpr), image.width());
    const int y1 = qBound(0, qRound(static_cast<qreal>(inWindow.bottom() + 1) * dpr), image.height());
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            if (!isLightPillPixel(image.pixelColor(px, py), light, base)) {
                continue;
            }
            minX = qMin(minX, px);
            minY = qMin(minY, py);
            maxX = qMax(maxX, px);
            maxY = qMax(maxY, py);
        }
    }
    if (maxX < minX) {
        return {};
    }
    const QPoint origin = tabBar->mapTo(&window, QPoint(0, 0));
    return deviceInkToLogical(minX, minY, maxX, maxY, dpr, origin);
}

bool isTitleInkPixel(const QColor &pixel, const QColor &text, const QColor &light, const QColor &frame)
{
    if (pixel.alpha() < 40) {
        return false;
    }
    if (isLightPillPixel(pixel, light, frame)) {
        return false;
    }
    if (colorNear(pixel, frame, 8)) {
        return false;
    }
    return colorDist2(pixel, text) < colorDist2(pixel, light)
        && colorDist2(pixel, text) < colorDist2(pixel, frame);
}

void scanTitleInkRange(QWidget &window, QTabBar *tabBar, int index, const QImage &image,
                       const QRect &slot, int *leftmost, int *rightmost)
{
    *leftmost = -1;
    *rightmost = -1;
    const QPalette palette = tabBar->palette();
    const QColor text = palette.color(QPalette::Active, QPalette::Text);
    const QColor light = palette.color(QPalette::Light);
    const QColor frame = Theme::frameBg(palette);
    const QRect tab = tabBar->tabRect(index);
    const QRect inWindow = mapTabRectToWindow(window, tabBar, tab);
    const qreal dpr = image.devicePixelRatio();
    const QPoint origin = tabBar->mapTo(&window, QPoint(0, 0));
    const int x0 = qBound(0, qRound(static_cast<qreal>(inWindow.left()) * dpr), image.width() - 1);
    const int y0 = qBound(0, qRound(static_cast<qreal>(inWindow.top()) * dpr), image.height() - 1);
    const int x1 = qBound(0, qRound(static_cast<qreal>(inWindow.right() + 1) * dpr), image.width());
    const int y1 = qBound(0, qRound(static_cast<qreal>(inWindow.bottom() + 1) * dpr), image.height());
    int minPx = image.width();
    int maxPx = -1;
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            const int tabX = qFloor(static_cast<qreal>(px) / dpr) - origin.x();
            const int tabY = qFloor(static_cast<qreal>(py) / dpr) - origin.y();
            if (slot.contains(tabX, tabY)) {
                continue;
            }
            if (!isTitleInkPixel(image.pixelColor(px, py), text, light, frame)) {
                continue;
            }
            minPx = qMin(minPx, px);
            maxPx = qMax(maxPx, px);
        }
    }
    if (maxPx < 0) {
        return;
    }
    *leftmost = qFloor(static_cast<qreal>(minPx) / dpr) - origin.x();
    *rightmost = qFloor(static_cast<qreal>(maxPx + 1) / dpr) - origin.x() - 1;
}

int countLightHits(QWidget &window, QTabBar *tabBar, const QRect &barRect, const QImage &image)
{
    const QPalette palette = tabBar->palette();
    const QColor light = palette.color(QPalette::Light);
    const QColor base = palette.color(QPalette::Base);
    const QRect inWindow = mapTabRectToWindow(window, tabBar, barRect);
    const qreal dpr = image.devicePixelRatio();
    int hits = 0;
    const int x0 = qBound(0, qRound(static_cast<qreal>(inWindow.left()) * dpr), image.width() - 1);
    const int y0 = qBound(0, qRound(static_cast<qreal>(inWindow.top()) * dpr), image.height() - 1);
    const int x1 = qBound(0, qRound(static_cast<qreal>(inWindow.right() + 1) * dpr), image.width());
    const int y1 = qBound(0, qRound(static_cast<qreal>(inWindow.bottom() + 1) * dpr), image.height());
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            if (isLightPillPixel(image.pixelColor(px, py), light, base)) {
                ++hits;
            }
        }
    }
    return hits;
}

QRect expectedDraggedTabRect(QTabBar *tabBar, int dragIndex, const QPoint &pointer, int grabOffsetX)
{
    QRect visual = tabBar->tabRect(dragIndex);
    visual.moveLeft(pointer.x() - grabOffsetX);
    const QRect bounds = tabBar->rect();
    if (visual.width() <= bounds.width()) {
        visual.moveLeft(qBound(bounds.left(), visual.x(), bounds.right() - visual.width() + 1));
    } else {
        visual.moveLeft(bounds.left());
    }
    return visual;
}

QRect slotOnVisualTab(const QRect &tab)
{
    const QRect pill = tab.adjusted(2, 4, -2, -4);
    return QRect(pill.right() + 1 - 24,
                 tab.top() + (tab.height() - 16) / 2,
                 16,
                 16);
}

QRect titleAreaOnTab(const QRect &tab)
{
    const QRect pill = tab.adjusted(2, 4, -2, -4);
    return QRect(pill.left() + 12, pill.top(), qMax(0, pill.width() - 42), pill.height());
}

QRect scanLightBounds(QWidget &window, QTabBar *tabBar, const QRect &searchBarRect, const QImage &image)
{
    const QPalette palette = tabBar->palette();
    const QColor light = palette.color(QPalette::Light);
    const QColor base = palette.color(QPalette::Base);
    const QRect inWindow = mapTabRectToWindow(window, tabBar, searchBarRect);
    const qreal dpr = image.devicePixelRatio();
    int minX = image.width();
    int minY = image.height();
    int maxX = -1;
    int maxY = -1;
    const int x0 = qBound(0, qRound(static_cast<qreal>(inWindow.left()) * dpr), image.width() - 1);
    const int y0 = qBound(0, qRound(static_cast<qreal>(inWindow.top()) * dpr), image.height() - 1);
    const int x1 = qBound(0, qRound(static_cast<qreal>(inWindow.right() + 1) * dpr), image.width());
    const int y1 = qBound(0, qRound(static_cast<qreal>(inWindow.bottom() + 1) * dpr), image.height());
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            if (!isLightPillPixel(image.pixelColor(px, py), light, base)) {
                continue;
            }
            minX = qMin(minX, px);
            minY = qMin(minY, py);
            maxX = qMax(maxX, px);
            maxY = qMax(maxY, py);
        }
    }
    if (maxX < minX) {
        return {};
    }
    const QPoint origin = tabBar->mapTo(&window, QPoint(0, 0));
    return deviceInkToLogical(minX, minY, maxX, maxY, dpr, origin);
}

int titleInkHitsIn(QWidget &window, QTabBar *tabBar, const QRect &barRect, const QImage &image)
{
    const QPalette palette = tabBar->palette();
    const QColor text = palette.color(QPalette::Active, QPalette::Text);
    const QColor disabled = palette.color(QPalette::Disabled, QPalette::Text);
    const QColor light = palette.color(QPalette::Light);
    const QColor frame = Theme::frameBg(palette);
    const QRect inWindow = mapTabRectToWindow(window, tabBar, barRect);
    const qreal dpr = image.devicePixelRatio();
    int hits = 0;
    const int x0 = qBound(0, qRound(static_cast<qreal>(inWindow.left()) * dpr), image.width() - 1);
    const int y0 = qBound(0, qRound(static_cast<qreal>(inWindow.top()) * dpr), image.height() - 1);
    const int x1 = qBound(0, qRound(static_cast<qreal>(inWindow.right() + 1) * dpr), image.width());
    const int y1 = qBound(0, qRound(static_cast<qreal>(inWindow.bottom() + 1) * dpr), image.height());
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            const QColor pixel = image.pixelColor(px, py);
            if (isTitleInkPixel(pixel, text, light, frame)
                || isTitleInkPixel(pixel, disabled, light, frame)) {
                ++hits;
            }
        }
    }
    return hits;
}

int indexOfTabTitle(QTabBar *tabBar, const QString &title)
{
    for (int index = 0; index < tabBar->count(); ++index) {
        if (tabBar->tabText(index) == title) {
            return index;
        }
    }
    return -1;
}

QString tabTitlesJoined(QTabBar *tabBar)
{
    QStringList titles;
    for (int index = 0; index < tabBar->count(); ++index) {
        titles.append(tabBar->tabText(index));
    }
    return titles.join(QLatin1Char(','));
}

QString hoverPointerMismatch(QWidget &window, QTabBar *tabBar, const char *label)
{
    QCoreApplication::processEvents();
    const QImage image = window.grab().toImage();
    if (image.isNull()) {
        return QStringLiteral("%1 grab is null").arg(QLatin1String(label));
    }
    const QPoint pos = tabBar->mapFromGlobal(QCursor::pos());
    const int under = tabBar->tabAt(pos);
    const int current = tabBar->currentIndex();
    qInfo().noquote() << label << "cursor" << pos << "under" << under << "current" << current
                      << "titles" << tabTitlesJoined(tabBar);
    for (int index = 0; index < tabBar->count(); ++index) {
        const int hits = countLightHits(window, tabBar, tabBar->tabRect(index), image);
        auto *button = static_cast<TabButton *>(tabBar->tabButton(index, QTabBar::RightSide));
        if (button == nullptr) {
            return QStringLiteral("%1 tabButton missing at %2").arg(QLatin1String(label)).arg(index);
        }
        const bool selected = index == current;
        const bool pointerOn = index == under;
        const bool wantFill = selected || pointerOn;
        qInfo().noquote() << label << "tab" << index << tabBar->tabText(index) << "hits" << hits
                          << "marker" << button->markerState() << "wantFill" << wantFill;
        if (wantFill && hits <= 80) {
            return QStringLiteral("%1 %2 missing Light fill hits=%3")
                .arg(QLatin1String(label), tabBar->tabText(index))
                .arg(hits);
        }
        if (!wantFill && hits >= 50) {
            return QStringLiteral("%1 extra Light fill on %2 hits=%3 under=%4")
                .arg(QLatin1String(label), tabBar->tabText(index))
                .arg(hits)
                .arg(under);
        }
        if (!selected) {
            const bool xHover = button->markerState() == QLatin1String("x-on-mid");
            if (xHover != pointerOn) {
                return QStringLiteral("%1 × hover %2 on %3 pointerOn=%4")
                    .arg(QLatin1String(label), button->markerState(), tabBar->tabText(index))
                    .arg(pointerOn);
            }
            if ((hits > 80) != xHover) {
                return QStringLiteral("%1 pill and × disagree on %2 hits=%3 marker=%4")
                    .arg(QLatin1String(label), tabBar->tabText(index))
                    .arg(hits)
                    .arg(button->markerState());
            }
        }
    }
    return {};
}

QString midDragPaintMismatch(QWidget &window, QTabBar *tabBar, int dragIndex, const QPoint &pointer,
                             int grabOffsetX, int step, const char *label)
{
    const QString prefix =
        QStringLiteral("%1 step %2").arg(QLatin1String(label)).arg(step);
    if (dragIndex < 0 || dragIndex >= tabBar->count()) {
        return prefix + QStringLiteral(" dragged index %1 out of range (%2)")
                            .arg(dragIndex)
                            .arg(tabTitlesJoined(tabBar));
    }
    const QString dragged = tabBar->tabText(dragIndex);
    const QRect expected = expectedDraggedTabRect(tabBar, dragIndex, pointer, grabOffsetX);
    const QRect expectedPill = expected.adjusted(2, 4, -2, -4);
    const QRect wantSlot = slotOnVisualTab(expected);
    const QImage image = window.grab().toImage();
    if (image.isNull()) {
        return prefix + QStringLiteral(" grab is null");
    }
    qInfo().noquote() << prefix << "titles" << tabTitlesJoined(tabBar) << "pointer" << pointer
                      << "dragged" << dragged << "expected" << expected;
    auto *dragButton = static_cast<TabButton *>(tabBar->tabButton(dragIndex, QTabBar::RightSide));
    if (dragButton == nullptr) {
        return prefix + QStringLiteral(" TabButton missing for %1").arg(dragged);
    }
    const QRect button = dragButton->geometry();
    if (qAbs(button.left() - wantSlot.left()) > 1 || qAbs(button.top() - wantSlot.top()) > 1
        || qAbs(button.right() - wantSlot.right()) > 1
        || qAbs(button.bottom() - wantSlot.bottom()) > 1) {
        return prefix
            + QStringLiteral(" title %1 TabButton %2,%3 %4x%5 want slot %6,%7 %8x%9")
                  .arg(dragged)
                  .arg(button.x())
                  .arg(button.y())
                  .arg(button.width())
                  .arg(button.height())
                  .arg(wantSlot.x())
                  .arg(wantSlot.y())
                  .arg(wantSlot.width())
                  .arg(wantSlot.height());
    }
    const QRect paintedPill = scanLightBounds(window, tabBar, expected, image);
    if (!paintedPill.isValid()) {
        return prefix + QStringLiteral(" title %1 missing Light pill at expected %2,%3 %4x%5")
                            .arg(dragged)
                            .arg(expected.x())
                            .arg(expected.y())
                            .arg(expected.width())
                            .arg(expected.height());
    }
    if (qAbs(paintedPill.left() - expectedPill.left()) > 1
        || qAbs(paintedPill.top() - expectedPill.top()) > 1
        || qAbs(paintedPill.right() - expectedPill.right()) > 1
        || qAbs(paintedPill.bottom() - expectedPill.bottom()) > 1) {
        return prefix
            + QStringLiteral(" title %1 Light pill %2,%3 %4x%5 want %6,%7 %8x%9")
                  .arg(dragged)
                  .arg(paintedPill.x())
                  .arg(paintedPill.y())
                  .arg(paintedPill.width())
                  .arg(paintedPill.height())
                  .arg(expectedPill.x())
                  .arg(expectedPill.y())
                  .arg(expectedPill.width())
                  .arg(expectedPill.height());
    }
    for (int index = 0; index < tabBar->count(); ++index) {
        if (index == dragIndex) {
            continue;
        }
        const QString title = tabBar->tabText(index);
        const QRect titleArea = titleAreaOnTab(tabBar->tabRect(index));
        if (!titleArea.isValid() || expected.intersects(titleArea)) {
            continue;
        }
        const int hits = titleInkHitsIn(window, tabBar, titleArea, image);
        if (hits < 8) {
            return prefix
                + QStringLiteral(" title %1 missing ink at tabRect title area hits=%2 expectedDrag %3,%4 %5x%6")
                      .arg(title)
                      .arg(hits)
                      .arg(expected.x())
                      .arg(expected.y())
                      .arg(expected.width())
                      .arg(expected.height());
        }
    }
    return {};
}

QString tabButtonHitMismatch(QWidget &window, QTabBar *tabBar, const char *label)
{
    for (int index = 0; index < tabBar->count(); ++index) {
        auto *button = static_cast<TabButton *>(tabBar->tabButton(index, QTabBar::RightSide));
        if (button == nullptr) {
            return QStringLiteral("%1 tabButton missing at %2").arg(QLatin1String(label)).arg(index);
        }
        if (!button->isVisible()) {
            return QStringLiteral("%1 tabButton %2 (%3) is hidden")
                .arg(QLatin1String(label))
                .arg(index)
                .arg(tabBar->tabText(index));
        }
        if (button->testAttribute(Qt::WA_TransparentForMouseEvents)) {
            return QStringLiteral("%1 tabButton %2 (%3) is WA_TransparentForMouseEvents")
                .arg(QLatin1String(label))
                .arg(index)
                .arg(tabBar->tabText(index));
        }
        const QPoint center = button->mapTo(&window, button->rect().center());
        QWidget *hit = window.childAt(center);
        if (hit != button) {
            return QStringLiteral("%1 childAt button %2 centre hit %3 want tabButton")
                .arg(QLatin1String(label))
                .arg(index)
                .arg(hit != nullptr ? hit->objectName() : QStringLiteral("null"));
        }
    }
    return {};
}

bool slotHasXInk(QWidget &window, QTabBar *tabBar, int /*index*/, const QImage &image, const QRect &slot)
{
    const QPalette palette = tabBar->palette();
    const QColor ink = palette.color(QPalette::Active, QPalette::ButtonText);
    const QColor light = palette.color(QPalette::Light);
    const QPoint origin = tabBar->mapTo(&window, QPoint(0, 0));
    const qreal dpr = image.devicePixelRatio();
    const QRect inWindow(origin + slot.topLeft(), slot.size());
    const int x0 = qBound(0, qRound(static_cast<qreal>(inWindow.left()) * dpr), image.width() - 1);
    const int y0 = qBound(0, qRound(static_cast<qreal>(inWindow.top()) * dpr), image.height() - 1);
    const int x1 = qBound(0, qRound(static_cast<qreal>(inWindow.right() + 1) * dpr), image.width());
    const int y1 = qBound(0, qRound(static_cast<qreal>(inWindow.bottom() + 1) * dpr), image.height());
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            const QColor pixel = image.pixelColor(px, py);
            if (pixel.alpha() < 40) {
                continue;
            }
            if (colorDist2(pixel, ink) < colorDist2(pixel, light) && !colorNear(pixel, light, 6)) {
                return true;
            }
        }
    }
    return false;
}

void assertPaintedTitleMatches(QWidget &window, QTabBar *tabBar, const QString &title,
                               const QImage &image, const QRect &expectedPill)
{
    const int maxTitle = qMax(0, expectedPill.width() - 42);
    const QRect titleArea(expectedPill.left() + 12, expectedPill.top(), maxTitle,
                          expectedPill.height());
    QFont font = QApplication::font();
    font.setPixelSize(12);
    font.setWeight(QFont::Medium);
    const qreal dpr = qMax(image.devicePixelRatio(), qreal(1));
    const QPalette palette = tabBar->palette();
    const QColor text = palette.color(QPalette::Active, QPalette::Text);
    const QColor light = palette.color(QPalette::Light);
    QImage reference(QSize(qMax(1, qCeil(static_cast<qreal>(titleArea.width()) * dpr)),
                           qMax(1, qCeil(static_cast<qreal>(titleArea.height()) * dpr))),
                     QImage::Format_ARGB32_Premultiplied);
    reference.setDevicePixelRatio(dpr);
    reference.fill(light);
    {
        QPainter painter(&reference);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::TextAntialiasing, true);
        painter.setFont(font);
        painter.setPen(text);
        painter.drawText(QRect(QPoint(0, 0), titleArea.size()),
                         Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, title);
    }
    const QPoint origin = tabBar->mapTo(&window, titleArea.topLeft());
    const int ox = qRound(static_cast<qreal>(origin.x()) * dpr);
    const int oy = qRound(static_cast<qreal>(origin.y()) * dpr);
    const QFontMetrics metrics(font, &reference);
    const QString lastGlyph = title.right(1);
    const int prefixWidth = qMax(0, metrics.horizontalAdvance(title.chopped(1)));
    const int lastWidth = qMax(1, metrics.horizontalAdvance(lastGlyph));
    const int lastLeft = qRound(static_cast<qreal>(prefixWidth) * dpr);
    const int lastRight = qMin(reference.width(),
                               qRound(static_cast<qreal>(prefixWidth + lastWidth) * dpr));
    int need = 0;
    int hits = 0;
    int lastNeed = 0;
    int lastHits = 0;
    for (int y = 0; y < reference.height(); ++y) {
        for (int x = 0; x < reference.width(); ++x) {
            const QColor ref = reference.pixelColor(x, y);
            if (colorDist2(ref, light) <= 36) {
                continue;
            }
            ++need;
            const bool inLast = x >= lastLeft && x < lastRight;
            if (inLast) {
                ++lastNeed;
            }
            const int gx = ox + x;
            const int gy = oy + y;
            if (gx < 0 || gy < 0 || gx >= image.width() || gy >= image.height()) {
                continue;
            }
            const QColor got = image.pixelColor(gx, gy);
            if (colorDist2(got, ref) > 70 * 70 && colorDist2(got, text) >= colorDist2(got, light)) {
                continue;
            }
            ++hits;
            if (inLast) {
                ++lastHits;
            }
        }
    }
    QVERIFY2(need > 0, qPrintable(QStringLiteral("%1 reference title has no ink").arg(title)));
    QVERIFY2(lastNeed > 0,
             qPrintable(QStringLiteral("%1 last glyph '%2' has no reference ink")
                            .arg(title, lastGlyph)));
    QVERIFY2(lastHits * 100 >= 90 * lastNeed,
             qPrintable(QStringLiteral(
                            "%1 last glyph '%2' columns do not match (hits %3 of %4) — elided or clipped")
                            .arg(title, lastGlyph)
                            .arg(lastHits)
                            .arg(lastNeed)));
    QVERIFY2(hits * 100 >= 90 * need,
             qPrintable(QStringLiteral(
                            "%1 painted title pixels do not match the full title at tabRect origin "
                            "(hits %2 of %3)")
                            .arg(title)
                            .arg(hits)
                            .arg(need)));
}

void assertRectNear(const QRect &got, const QRect &want, const char *label)
{
    QVERIFY2(qAbs(got.left() - want.left()) <= 1
                 && qAbs(got.top() - want.top()) <= 1
                 && qAbs(got.right() - want.right()) <= 1
                 && qAbs(got.bottom() - want.bottom()) <= 1,
             qPrintable(QStringLiteral("%1 scanned %2,%3 %4x%5 want %6,%7 %8x%9")
                            .arg(QLatin1String(label))
                            .arg(got.x())
                            .arg(got.y())
                            .arg(got.width())
                            .arg(got.height())
                            .arg(want.x())
                            .arg(want.y())
                            .arg(want.width())
                            .arg(want.height())));
}

void assertSection1013Tab(QWidget &window, QTabBar *tabBar, int index, const QString &title,
                          bool expectDirtyDisc, bool expectElided)
{
    QCOMPARE(tabBar->objectName(), QStringLiteral("tabBar"));
    QCOMPARE(tabBar->tabText(index), title);
    QCOMPARE(tabBar->currentIndex(), index);
    auto *button = static_cast<TabButton *>(tabBar->tabButton(index, QTabBar::RightSide));
    QVERIFY2(button != nullptr, qPrintable(QStringLiteral("tabButton missing for %1").arg(title)));
    QCOMPARE(button->objectName(), QStringLiteral("tabButton"));
    if (expectDirtyDisc) {
        QCOMPARE(button->markerState(), QStringLiteral("disc"));
    }

    const int titleWidth = chromeTitleWidth(title, tabBar);
    const int expectedWidth = qBound(80, titleWidth + 46, 200);
    const QRect tab = tabBar->tabRect(index);
    const QImage image = window.grab().toImage();
    QVERIFY2(!image.isNull(), qPrintable(QStringLiteral("FAIL grab for %1").arg(title)));
    const QRect expectedPill = tab.adjusted(2, 4, -2, -4);
    qInfo().noquote() << "section1013" << title << "titleWidth" << titleWidth << "expectedWidth"
                      << expectedWidth << "tabRect" << tab << "dpr" << image.devicePixelRatio();
    if (!expectElided) {
        assertPaintedTitleMatches(window, tabBar, title, image, expectedPill);
    }
    if (expectElided) {
        QCOMPARE(tab.width(), 200);
    } else {
        QCOMPARE(tab.width(), expectedWidth);
    }
    const QRect pill = scanPaintedPill(window, tabBar, index, image);
    qInfo().noquote() << "section1013" << title << "scannedPill" << pill << "expectedPill"
                      << expectedPill << "button" << button->geometry() << "dpr"
                      << image.devicePixelRatio();
    QVERIFY2(pill.isValid(), qPrintable(QStringLiteral("FAIL no Light pill for %1").arg(title)));
    assertRectNear(pill, expectedPill, qPrintable(title));

    const QRect slot(pill.right() + 1 - 24,
                     tab.top() + (tab.height() - 16) / 2,
                     16,
                     16);
    QCOMPARE(button->geometry(), slot);

    int leftInk = -1;
    int rightInk = -1;
    scanTitleInkRange(window, tabBar, index, image, slot, &leftInk, &rightInk);
    qInfo().noquote() << "section1013" << title << "titleInk" << leftInk << ".." << rightInk
                      << "originWant" << (pill.left() + 12) << "slotLeft" << slot.left();
    QVERIFY2(leftInk >= pill.left() + 12 && leftInk <= pill.left() + 14,
             qPrintable(QStringLiteral("%1 leftmost title ink %2 want %3..%4")
                            .arg(title)
                            .arg(leftInk)
                            .arg(pill.left() + 12)
                            .arg(pill.left() + 14)));
    QVERIFY2(rightInk >= leftInk,
             qPrintable(QStringLiteral("%1 title ink missing right edge").arg(title.left(16))));
    const int paintedWidth = rightInk - leftInk + 1;
    qInfo().noquote() << "section1013" << title.left(16) << "paintedWidth" << paintedWidth
                      << "titleWidth" << titleWidth;
    if (!expectElided) {
        if (tab.width() > 80) {
            QVERIFY2(rightInk >= slot.left() - 9 && rightInk <= slot.left() - 6,
                     qPrintable(QStringLiteral("%1 rightmost title ink %2 want %3..%4")
                                    .arg(title)
                                    .arg(rightInk)
                                    .arg(slot.left() - 9)
                                    .arg(slot.left() - 6)));
        }
        QVERIFY2(paintedWidth + 8 >= qMin(titleWidth, qMax(0, pill.width() - 42)),
                 qPrintable(QStringLiteral("%1 painted title too short %2 want near %3")
                                .arg(title)
                                .arg(paintedWidth)
                                .arg(titleWidth)));
    } else {
        QVERIFY2(paintedWidth < titleWidth - 20,
                 qPrintable(QStringLiteral("%1 painted full title width %2 of %3")
                                .arg(title.left(16))
                                .arg(paintedWidth)
                                .arg(titleWidth)));
        QVERIFY2(rightInk < slot.left() - 5,
                 qPrintable(QStringLiteral("%1 elided title ink %2 at or right of slot.left()-5=%3")
                                .arg(title.left(16))
                                .arg(rightInk)
                                .arg(slot.left() - 5)));
        const int titleRight = pill.left() + 12 + qMax(0, pill.width() - 42) - 1;
        QVERIFY2(rightInk <= titleRight,
                 qPrintable(QStringLiteral("%1 painted ink ends at %2 outside title area right %3")
                                .arg(title.left(16))
                                .arg(rightInk)
                                .arg(titleRight)));
    }
}

void assertActiveTabPill(QWidget &window, Qt::ColorScheme scheme)
{
    const bool dark = scheme == Qt::ColorScheme::Dark;
    const QPalette palette = Theme::paletteFor(scheme);
    const QColor light = palette.color(QPalette::Light);
    const QColor base = palette.color(QPalette::Base);
    auto *titleRow = window.findChild<QWidget *>(QStringLiteral("titleRow"));
    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *shell = window.findChild<QWidget *>(QStringLiteral("shell"));
    auto *surface = window.findChild<QWidget *>(QStringLiteral("editorSurface"));
    QVERIFY(titleRow != nullptr);
    QVERIFY(tabBar != nullptr);
    QVERIFY(shell != nullptr);
    QVERIFY(surface != nullptr);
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

#ifdef Q_OS_MACOS
    const int top = 32;
#else
    const int top = 36;
#endif
    const int above = first;
    const int surfaceTop = surface->mapTo(shell, QPoint(0, 0)).y();
    const int below = surfaceTop - (last + 1);
    qInfo().noquote() << (dark ? "dark" : "light") << "pill gap above" << above << "below" << below
                      << "surfaceTop" << surfaceTop;
    QVERIFY2(qAbs(above - 4) <= 1,
             qPrintable(QStringLiteral("pill gap above %1 want 4").arg(above)));
    QVERIFY2(qAbs(below - 4) <= 1,
             qPrintable(QStringLiteral("pill gap below %1 want 4").arg(below)));
    QVERIFY2(qAbs(above - below) <= 1,
             qPrintable(QStringLiteral("pill gap above %1 below %2").arg(above).arg(below)));
    const QRect specPill = tab.adjusted(2, 4, -2, -4);
    const QRect pillInShell(tabBar->mapTo(shell, specPill.topLeft()), specPill.size());
    QCOMPARE(pillInShell.top(), 4);
    QCOMPARE(pillInShell.bottom() + 1 + 4, top);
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
    auto *handle = window.findChild<QWidget *>(QStringLiteral("sidebarResizeHandle"));
    auto *content = window.findChild<QWidget *>(QStringLiteral("contentRow"));
    QVERIFY(shell != nullptr);
    QVERIFY(titleRow != nullptr);
    QVERIFY(sidebar != nullptr);
    QVERIFY(surface != nullptr);
    QVERIFY(menuButton != nullptr);
    QVERIFY(openButton != nullptr);
    QVERIFY(closeButton != nullptr);
    QVERIFY(tabBar != nullptr);
    QVERIFY(handle != nullptr);
    QVERIFY(content != nullptr);
    QVERIFY(content->layout() != nullptr);
    QCOMPARE(content->layout()->contentsMargins(), QMargins(8, 0, 8, 8));

#ifdef Q_OS_MACOS
    const int top = 32;
#else
    const int top = 36;
#endif
    const int H = shell->height();
    const int W = shell->width();
    const int panelH = H - top - 8;
    QCOMPARE(titleRow->height(), top);
    QCOMPARE(QRect(titleRow->mapTo(shell, QPoint(0, 0)), titleRow->size()), QRect(0, 0, W, top));
    if (sidebar->isVisible()) {
        const int w = sidebar->width();
        QCOMPARE(QRect(sidebar->mapTo(shell, QPoint(0, 0)), sidebar->size()),
                 QRect(8, top, w, panelH));
        QCOMPARE(QRect(handle->mapTo(shell, QPoint(0, 0)), handle->size()),
                 QRect(8 + w, top, 8, panelH));
        QCOMPARE(QRect(surface->mapTo(shell, QPoint(0, 0)), surface->size()),
                 QRect(8 + w + 8, top, W - w - 24, panelH));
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
        QCOMPARE(QRect(surface->mapTo(shell, QPoint(0, 0)), surface->size()),
                 QRect(8, top, W - 16, panelH));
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
    auto *sidebar = window.findChild<QWidget *>(QStringLiteral("sidebar"));
    auto *surface = window.findChild<QWidget *>(QStringLiteral("editorSurface"));
    QVERIFY(titleRow != nullptr);
    QVERIFY(shell != nullptr);
    QVERIFY(sidebar != nullptr);
    QVERIFY(surface != nullptr);
    const QPalette palette = Theme::paletteFor(scheme);
    const QColor mid = palette.color(QPalette::Mid);
    const QColor midlight = palette.color(QPalette::Midlight);
    const QImage image = window.grab().toImage();
    QVERIFY2(!image.isNull(), "FAIL grab for titleRow divider scan");
    const qreal dpr = image.devicePixelRatio();
    const int y = titleRow->mapTo(&window, QPoint(0, titleRow->height() - 1)).y();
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
    if (!sidebar->isVisible()) {
        return;
    }
    const int expandedY = titleRow->mapTo(&window, QPoint(0, titleRow->height())).y();
    const int expandedX1 = surface->mapTo(&window, QPoint(0, 0)).x();
    QVERIFY2(expandedX1 > x0, "FAIL expanded divider scan x range is empty");
    int expandedHits = 0;
    for (int x = x0; x < expandedX1; ++x) {
        const int px = qBound(0, qRound(static_cast<qreal>(x) * dpr), image.width() - 1);
        const int py = qBound(0, qRound(static_cast<qreal>(expandedY) * dpr), image.height() - 1);
        const QColor pixel = image.pixelColor(px, py);
        if (colorNear(pixel, mid, 8) || colorNear(pixel, midlight, 8)) {
            ++expandedHits;
        }
    }
    QVERIFY2(expandedHits < 4,
             qPrintable(QStringLiteral("expanded Mid/Midlight line under titleRow hits=%1")
                            .arg(expandedHits)));
}

void assertNewTabButtonMatchesTitleRow(QWidget &window)
{
    auto *plus = window.findChild<QToolButton *>(QStringLiteral("newTabButton"));
    auto *titleRow = window.findChild<QWidget *>(QStringLiteral("titleRow"));
    QVERIFY2(plus != nullptr, "FAIL newTabButton missing");
    QVERIFY2(titleRow != nullptr, "FAIL titleRow missing");
    const QPixmap grab = window.grab();
    QVERIFY2(!grab.isNull(), "FAIL grab() returned a null pixmap");
    const QImage image = grab.toImage();
    QVERIFY2(!image.isNull() && image.width() > 0 && image.height() > 0,
             "FAIL grab image is empty");
    const qreal dpr = image.devicePixelRatio();
    const QPoint rowPt = titleRow->mapTo(&window, QPoint(8, 8));
    const QPoint plusPt = plus->mapTo(&window, QPoint(2, 2));
    const int rx = qBound(0, qRound(static_cast<qreal>(rowPt.x()) * dpr), image.width() - 1);
    const int ry = qBound(0, qRound(static_cast<qreal>(rowPt.y()) * dpr), image.height() - 1);
    const int px = qBound(0, qRound(static_cast<qreal>(plusPt.x()) * dpr), image.width() - 1);
    const int py = qBound(0, qRound(static_cast<qreal>(plusPt.y()) * dpr), image.height() - 1);
    const QColor plusColor = image.pixelColor(px, py);
    const QColor rowColor = image.pixelColor(rx, ry);
    QVERIFY2(plusColor == rowColor,
             qPrintable(QStringLiteral("newTabButton background %1 != titleRow %2")
                            .arg(plusColor.name(), rowColor.name())));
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

    void fillFourDirtyTabs(MainWindow &window)
    {
        auto *newTabAction = window.findChild<QAction *>(QStringLiteral("newTabAction"));
        QVERIFY(newTabAction != nullptr);
        QTest::keyClicks(editorAt(window, 0), QStringLiteral("one"));
        newTabAction->trigger();
        QCoreApplication::processEvents();
        QTest::keyClicks(editorAt(window, 1), QStringLiteral("two"));
        newTabAction->trigger();
        QCoreApplication::processEvents();
        QTest::keyClicks(editorAt(window, 2), QStringLiteral("three"));
        newTabAction->trigger();
        QCoreApplication::processEvents();
        QTest::keyClicks(editorAt(window, 3), QStringLiteral("four"));
        QCoreApplication::processEvents();
    }

    void assertFourTabDragEveryStep(MainWindow &window, QTabBar *tabBar, const QPoint &from,
                                    const QPoint &to, const QString &draggedTitle, const char *label,
                                    bool saveShot)
    {
        const int pressIndex = tabBar->tabAt(from);
        QVERIFY2(pressIndex >= 0, qPrintable(QStringLiteral("%1 press is not on a tab").arg(QLatin1String(label))));
        const int grabOffsetX = from.x() - tabBar->tabRect(pressIndex).x();
        QTest::mousePress(tabBar, Qt::LeftButton, Qt::NoModifier, from);
        auto releaseDrag = qScopeGuard([&]() {
            QTest::mouseRelease(tabBar, Qt::LeftButton, Qt::NoModifier, to);
        });
        const int steps = 16;
        bool saved = false;
        for (int step = 1; step <= steps; ++step) {
            const QPoint pos = from + QPoint((to.x() - from.x()) * step / steps, 0);
            QTest::mouseMove(tabBar, pos);
            QCoreApplication::processEvents();
            if ((pos - from).manhattanLength() <= QApplication::startDragDistance()) {
                continue;
            }
            const int dragIndex = indexOfTabTitle(tabBar, draggedTitle);
            QVERIFY2(dragIndex >= 0,
                     qPrintable(QStringLiteral("%1 step %2 missing dragged title %3 (%4)")
                                    .arg(QLatin1String(label))
                                    .arg(step)
                                    .arg(draggedTitle, tabTitlesJoined(tabBar))));
            const QString dragError =
                midDragPaintMismatch(window, tabBar, dragIndex, pos, grabOffsetX, step, label);
            QVERIFY2(dragError.isEmpty(), qPrintable(dragError));
            if (saveShot && !saved && step >= steps / 2) {
                saveGrab(window, QStringLiteral("tst_shell_tab_mid_drag.png"));
                saved = true;
            }
        }
        QTest::mouseRelease(tabBar, Qt::LeftButton, Qt::NoModifier, to);
        releaseDrag.dismiss();
        QTest::qWait(80);
        QCoreApplication::processEvents();
        for (int index = 0; index < tabBar->count(); ++index) {
            auto *button = tabButtonAt(tabBar, index);
            QVERIFY2(button != nullptr && button->isVisible(),
                     qPrintable(QStringLiteral("%1 tabButton %2 hidden after drag")
                                    .arg(QLatin1String(label))
                                    .arg(index)));
        }
        const QString hitError = tabButtonHitMismatch(window, tabBar, label);
        QVERIFY2(hitError.isEmpty(), qPrintable(hitError));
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
    void tabHoverFollowsPointerAndFourTabDrag();
    void fourTabDragPaintsEveryTab();
    void tabButtonHitTargetAndWindowClose();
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
    void section1013TabClosePlacement();
    void section1013HidpiTabLayout();
    void section1014TitleRowGap();

private:
    void assertSection1013Window(MainWindow &window);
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
    const QPoint pressAt = from.center();
    const int grabOffsetX = pressAt.x() - from.left();
    const QPoint drop = to.center() + QPoint(to.width(), 0);
    QTest::mousePress(tabBar, Qt::LeftButton, Qt::NoModifier, pressAt);
    auto releaseDrag = qScopeGuard([&]() {
        QTest::mouseRelease(tabBar, Qt::LeftButton, Qt::NoModifier, drop);
    });
    const int steps = 12;
    bool sawMidDrag = false;
    for (int step = 1; step <= steps; ++step) {
        const QPoint pos =
            from.center()
            + QPoint(((to.center().x() + to.width()) - from.center().x()) * step / steps, 0);
        QTest::mouseMove(tabBar, pos);
        QCoreApplication::processEvents();
        if (step != steps / 2) {
            continue;
        }
        sawMidDrag = true;
        const int dragIndex = indexOfTabTitle(tabBar, QStringLiteral("first"));
        QVERIFY2(dragIndex >= 0, "FAIL dragged tab title missing mid-drag");
        const QString dragError =
            midDragPaintMismatch(window, tabBar, dragIndex, pos, grabOffsetX, step,
                                 "tabReorderKeepsStack-mid-drag");
        QVERIFY2(dragError.isEmpty(), qPrintable(dragError));
    }
    QVERIFY2(sawMidDrag, "FAIL drag loop never reached the mid-drag check");
    QTest::mouseRelease(tabBar, Qt::LeftButton, Qt::NoModifier, drop);
    releaseDrag.dismiss();
    QTest::qWait(80);
    QCoreApplication::processEvents();
    QVERIFY2(visibleMovingTab(tabBar) == nullptr, "FAIL moving tab widget left after release");
    for (int i = 0; i < tabBar->count(); ++i) {
        auto *button = tabButtonAt(tabBar, i);
        QVERIFY(button != nullptr);
        const QRect tab = tabBar->tabRect(i);
        const QRect pill = tab.adjusted(2, 4, -2, -4);
        const QRect slot(pill.right() + 1 - 24,
                         tab.top() + (tab.height() - 16) / 2,
                         16,
                         16);
        QCOMPARE(button->geometry(), slot);
    }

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

void ShellTest::tabHoverFollowsPointerAndFourTabDrag()
{
    Theme::apply(Qt::ColorScheme::Light);
    {
        MainWindow window;
        window.resize(800, 600);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

        auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
        auto *newTabAction = window.findChild<QAction *>(QStringLiteral("newTabAction"));
        QVERIFY(tabBar != nullptr);
        QVERIFY(newTabAction != nullptr);

        QTest::keyClicks(editorAt(window, 0), QStringLiteral("A"));
        newTabAction->trigger();
        QCoreApplication::processEvents();
        QTest::keyClicks(editorAt(window, 1), QStringLiteral("Bravo"));
        QTest::mouseClick(tabBar, Qt::LeftButton, Qt::NoModifier, tabBar->tabRect(0).center());
        QCoreApplication::processEvents();
        QCOMPARE(tabBar->currentIndex(), 0);
        QCOMPARE(tabBar->tabText(0), QStringLiteral("A"));
        QCOMPARE(tabBar->tabText(1), QStringLiteral("Bravo"));

        const QRect bravo = tabBar->tabRect(1);
        QTest::mouseMove(tabBar, QPoint(bravo.left() + 18, bravo.center().y()));
        QCoreApplication::processEvents();
        QString hoverError = hoverPointerMismatch(window, tabBar, "hover-bravo");
        QVERIFY2(hoverError.isEmpty(), qPrintable(hoverError));

        QPlainTextEdit *firstEditor = editorAt(window, 0);
        QVERIFY(firstEditor != nullptr);
        firstEditor->setFocus();
        QTest::keyClicks(firstEditor, QStringLiteral("AAAAAAAAAAAAAAA"));
        QCoreApplication::processEvents();
        QCOMPARE(tabBar->tabText(0), QStringLiteral("AAAAAAAAAAAAAAAA"));
        hoverError = hoverPointerMismatch(window, tabBar, "hover-stale-after-title-grow");
        QVERIFY2(hoverError.isEmpty(), qPrintable(hoverError));
        const QString hitError = tabButtonHitMismatch(window, tabBar, "hover-after-title-grow");
        QVERIFY2(hitError.isEmpty(), qPrintable(hitError));
        // mouseMove left the pointer on Bravo at global (138,17), which is
        // newTabButton of the next 1-tab window. Park it off the chrome so
        // later slots do not inherit QSS :hover on plus.
        QTest::mouseMove(&window, QPoint(400, 300));
        QCoreApplication::processEvents();
    }
}

void ShellTest::fourTabDragPaintsEveryTab()
{
    Theme::apply(Qt::ColorScheme::Light);
    {
        MainWindow window;
        window.resize(800, 600);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
        auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
        QVERIFY(tabBar != nullptr);
        fillFourDirtyTabs(window);
        if (QTest::currentTestFailed()) {
            return;
        }
        QCOMPARE(tabTitlesJoined(tabBar), QStringLiteral("one,two,three,four"));
        QTest::mouseClick(tabBar, Qt::LeftButton, Qt::NoModifier, tabBar->tabRect(0).center());
        QCoreApplication::processEvents();
        QCOMPARE(tabBar->currentIndex(), 0);
        const QPoint fromRight = tabBar->tabRect(0).center();
        const QPoint toRight(tabBar->tabRect(3).right() - 4, tabBar->tabRect(3).center().y());
        assertFourTabDragEveryStep(window, tabBar, fromRight, toRight, QStringLiteral("one"),
                                   "four-tab-drag-right", true);
        if (QTest::currentTestFailed()) {
            return;
        }
        QCOMPARE(tabTitlesJoined(tabBar), QStringLiteral("two,three,four,one"));
        const QString hoverError =
            hoverPointerMismatch(window, tabBar, "hover-stale-after-drag");
        QVERIFY2(hoverError.isEmpty(), qPrintable(hoverError));
    }
    {
        MainWindow window;
        window.resize(800, 600);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
        auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
        QVERIFY(tabBar != nullptr);
        fillFourDirtyTabs(window);
        if (QTest::currentTestFailed()) {
            return;
        }
        QCOMPARE(tabTitlesJoined(tabBar), QStringLiteral("one,two,three,four"));
        QCOMPARE(tabBar->currentIndex(), 3);
        const QPoint fromLeft = tabBar->tabRect(3).center();
        const QPoint toLeft(tabBar->tabRect(0).left() + 4, tabBar->tabRect(0).center().y());
        assertFourTabDragEveryStep(window, tabBar, fromLeft, toLeft, QStringLiteral("four"),
                                   "four-tab-drag-left", false);
        if (QTest::currentTestFailed()) {
            return;
        }
        QCOMPARE(tabTitlesJoined(tabBar), QStringLiteral("four,one,two,three"));
        const QString hoverError =
            hoverPointerMismatch(window, tabBar, "hover-stale-after-drag-left");
        QVERIFY2(hoverError.isEmpty(), qPrintable(hoverError));
    }
}

void ShellTest::tabButtonHitTargetAndWindowClose()
{
    Theme::apply(Qt::ColorScheme::Light);
    MainWindow window;
    window.resize(800, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *newTabAction = window.findChild<QAction *>(QStringLiteral("newTabAction"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(newTabAction != nullptr);
    QCOMPARE(tabBar->count(), 1);
    newTabAction->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 2);

    const QString hitError = tabButtonHitMismatch(window, tabBar, "pre-close");
    QVERIFY2(hitError.isEmpty(), qPrintable(hitError));

    auto *button = tabButtonAt(tabBar, 0);
    QVERIFY(button != nullptr);
    QWindow *handle = window.windowHandle();
    QVERIFY2(handle != nullptr, "FAIL windowHandle missing");
    const QPoint local = handle->mapFromGlobal(button->mapToGlobal(button->rect().center()));
    QTest::mouseClick(handle, Qt::LeftButton, Qt::NoModifier, local);
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 1);
    const QString afterError = tabButtonHitMismatch(window, tabBar, "post-close");
    QVERIFY2(afterError.isEmpty(), qPrintable(afterError));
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
    assertNewTabButtonMatchesTitleRow(window);
    assertRenderedScheme(window, Qt::ColorScheme::Light);
    expandSidebar(window);
    QVERIFY(sidebar->isVisible());
    QTest::mouseMove(active, QPoint(24, 40));
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_shell_sidebar_light.png"));
    assertNewTabButtonMatchesTitleRow(window);
    assertRenderedScheme(window, Qt::ColorScheme::Light);
    auto *previewAction = window.findChild<QAction *>(QStringLiteral("previewAction"));
    QVERIFY(previewAction != nullptr);
    previewAction->setChecked(true);
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_shell_preview_light.png"));
    assertNewTabButtonMatchesTitleRow(window);
    previewAction->setChecked(false);
    QCoreApplication::processEvents();
    collapseSidebar(window);
    QVERIFY(!sidebar->isVisible());

    Theme::apply(Qt::ColorScheme::Dark);
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_shell_dark.png"));
    assertNewTabButtonMatchesTitleRow(window);
    assertRenderedScheme(window, Qt::ColorScheme::Dark);
    expandSidebar(window);
    QVERIFY(sidebar->isVisible());
    QTest::mouseMove(active, QPoint(24, 40));
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_shell_sidebar_dark.png"));
    assertNewTabButtonMatchesTitleRow(window);
    assertRenderedScheme(window, Qt::ColorScheme::Dark);
    previewAction->setChecked(true);
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_shell_preview_dark.png"));
    assertNewTabButtonMatchesTitleRow(window);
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
        window.resize(800, 600);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
        QCoreApplication::processEvents();
        assertFloatingGeometry(window);
        expandSidebar(window);
        assertFloatingGeometry(window);
        collapseSidebar(window);
        assertFloatingGeometry(window);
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
#ifdef Q_OS_MACOS
    const int top = 32;
#else
    const int top = 36;
#endif
    QCOMPARE(QRect(handle->mapTo(shell, QPoint(0, 0)), handle->size()),
             QRect(8 + w, top, 8, shell->height() - top - 8));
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

void ShellTest::assertSection1013Window(MainWindow &window)
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString longPath = dir.filePath(QStringLiteral("long-title.txt"));
    {
        QFile file(longPath);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QVERIFY(file.write(QByteArray(300, 'W')) == 300);
    }

    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *newTabAction = window.findChild<QAction *>(QStringLiteral("newTabAction"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(newTabAction != nullptr);
    QCOMPARE(tabBar->objectName(), QStringLiteral("tabBar"));
    QCOMPARE(tabBar->tabText(0), QStringLiteral("Untitled"));

    QTest::mouseMove(&window, QPoint(400, 300));
    QCoreApplication::processEvents();
    assertSection1013Tab(window, tabBar, 0, QStringLiteral("Untitled"), false, false);

    newTabAction->trigger();
    QCoreApplication::processEvents();
    QString error;
    QVERIFY2(window.loadFromPath(longPath, &error), qPrintable(error));
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->currentIndex(), 1);
    QCOMPARE(tabBar->tabText(1).size(), 300);
    QTest::mouseMove(&window, QPoint(400, 300));
    QCoreApplication::processEvents();
    assertSection1013Tab(window, tabBar, 1, QString(300, QLatin1Char('W')), false, true);

    newTabAction->trigger();
    QCoreApplication::processEvents();
    QPlainTextEdit *monday = editorAt(window, 2);
    QVERIFY(monday != nullptr);
    QTest::keyClicks(monday, QStringLiteral("Notes for Monday"));
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->tabText(2), QStringLiteral("Notes for Monday"));
    QCOMPARE(tabBar->currentIndex(), 2);
    QTest::mouseMove(&window, QPoint(400, 300));
    QCoreApplication::processEvents();
    auto *mondayButton = tabButtonAt(tabBar, 2);
    QVERIFY(mondayButton != nullptr);
    QCOMPARE(mondayButton->markerState(), QStringLiteral("disc"));
    assertSection1013Tab(window, tabBar, 2, QStringLiteral("Notes for Monday"), true, false);
    const QRect dirtySlot = mondayButton->geometry();

    QTest::mouseClick(tabBar, Qt::LeftButton, Qt::NoModifier, tabBar->tabRect(0).center());
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->currentIndex(), 0);
    QCOMPARE(mondayButton->geometry(), dirtySlot);
    QCOMPARE(mondayButton->markerState(), QStringLiteral("disc"));

    newTabAction->trigger();
    QCoreApplication::processEvents();
    const int aIndex = tabBar->currentIndex();
    QPlainTextEdit *shortEditor = editorAt(window, aIndex);
    QVERIFY(shortEditor != nullptr);
    QTest::keyClicks(shortEditor, QStringLiteral("a"));
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->tabText(aIndex), QStringLiteral("a"));
    QTest::mouseMove(&window, QPoint(400, 300));
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->tabRect(aIndex).width(), 80);
    assertSection1013Tab(window, tabBar, aIndex, QStringLiteral("a"), true, false);

    const int stableIndex = 0;
    QTest::mouseClick(tabBar, Qt::LeftButton, Qt::NoModifier, tabBar->tabRect(stableIndex).center());
    QCoreApplication::processEvents();
    QTest::mouseMove(&window, QPoint(400, 300));
    QCoreApplication::processEvents();
    const QRect beforeHoverTab = tabBar->tabRect(stableIndex);
    const QRect beforeHoverButton = tabButtonAt(tabBar, stableIndex)->geometry();
    QTest::mouseMove(tabBar, tabBar->tabRect(stableIndex).center());
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->tabRect(stableIndex), beforeHoverTab);
    QCOMPARE(tabButtonAt(tabBar, stableIndex)->geometry(), beforeHoverButton);
    QTest::mouseMove(&window, QPoint(400, 300));
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->tabRect(stableIndex), beforeHoverTab);
    QCOMPARE(tabButtonAt(tabBar, stableIndex)->geometry(), beforeHoverButton);

    QPlainTextEdit *untitledEditor = editorAt(window, stableIndex);
    QVERIFY(untitledEditor != nullptr);
    QCOMPARE(untitledEditor->toPlainText(), QString());
    QVERIFY(!untitledEditor->document()->isModified());
    QCOMPARE(tabBar->tabText(stableIndex), QStringLiteral("Untitled"));
    const QRect beforeDirtyTab = tabBar->tabRect(stableIndex);
    const QRect beforeDirtyButton = tabButtonAt(tabBar, stableIndex)->geometry();
    untitledEditor->setFocus();
    QTest::keyClick(untitledEditor, Qt::Key_Space);
    QVERIFY(untitledEditor->document()->isModified());
    QCOMPARE(tabBar->tabText(stableIndex), QStringLiteral("Untitled"));
    QCOMPARE(tabButtonAt(tabBar, stableIndex)->markerState(), QStringLiteral("disc"));
    QCOMPARE(tabBar->tabRect(stableIndex), beforeDirtyTab);
    QCOMPARE(tabButtonAt(tabBar, stableIndex)->geometry(), beforeDirtyButton);
    QVERIFY2(window.saveToPath(dir.filePath(QStringLiteral("dirty-toggle.txt")), &error),
             qPrintable(error));
    QCoreApplication::processEvents();
    QVERIFY(!untitledEditor->document()->isModified());
    QCOMPARE(tabBar->tabText(stableIndex), QStringLiteral("Untitled"));
    QCOMPARE(tabBar->tabRect(stableIndex), beforeDirtyTab);
    QCOMPARE(tabButtonAt(tabBar, stableIndex)->geometry(), beforeDirtyButton);

    const QRect beforeSelectTab = tabBar->tabRect(stableIndex);
    const QRect beforeSelectButton = tabButtonAt(tabBar, stableIndex)->geometry();
    QTest::mouseClick(tabBar, Qt::LeftButton, Qt::NoModifier, tabBar->tabRect(1).center());
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->currentIndex(), 1);
    QCOMPARE(tabBar->tabRect(stableIndex), beforeSelectTab);
    QCOMPARE(tabButtonAt(tabBar, stableIndex)->geometry(), beforeSelectButton);
}

void ShellTest::section1013TabClosePlacement()
{
    Theme::apply(Qt::ColorScheme::Light);
    {
        MainWindow window;
        window.resize(800, 600);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
        assertSection1013Window(window);
    }

    MainWindow shots;
    shots.resize(800, 600);
    shots.show();
    shots.raise();
    shots.activateWindow();
    QVERIFY(QTest::qWaitForWindowExposed(&shots, 5000));
    auto *shotBar = shots.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *shotNew = shots.findChild<QToolButton *>(QStringLiteral("newTabButton"));
    QVERIFY(shotBar != nullptr);
    QVERIFY(shotNew != nullptr);
    QCOMPARE(shotBar->tabText(0), QStringLiteral("Untitled"));
    auto *activeButton = tabButtonAt(shotBar, 0);
    QVERIFY(activeButton != nullptr);
    QTest::mouseMove(&shots, QPoint(400, 300));
    QCoreApplication::processEvents();
    QCOMPARE(activeButton->markerState(), QStringLiteral("x"));

    auto grabAndCheck = [&](const QString &fileName, int index) {
        saveGrab(shots, fileName);
        const QImage image = shots.grab().toImage();
        QVERIFY2(!image.isNull(), qPrintable(fileName));
        const QRect tab = shotBar->tabRect(index);
        const QRect pill = scanPaintedPill(shots, shotBar, index, image);
        QVERIFY2(pill.isValid(), qPrintable(QStringLiteral("FAIL Light pill missing in %1").arg(fileName)));
        const QRect expected = tab.adjusted(2, 4, -2, -4);
        assertRectNear(pill, expected, qPrintable(fileName));
        const QColor light = shots.palette().color(QPalette::Light);
        const QPoint fill = shotBar->mapTo(&shots, QPoint(expected.left() + 8, expected.top() + 4));
        const qreal dpr = image.devicePixelRatio();
        const int fx = qBound(0, qRound(static_cast<qreal>(fill.x()) * dpr), image.width() - 1);
        const int fy = qBound(0, qRound(static_cast<qreal>(fill.y()) * dpr), image.height() - 1);
        QVERIFY2(colorNear(image.pixelColor(fx, fy), light, 6),
                 qPrintable(QStringLiteral("%1 pill fill %2 want %3")
                                .arg(fileName, image.pixelColor(fx, fy).name(), light.name())));
        auto *button = tabButtonAt(shotBar, index);
        QVERIFY(button != nullptr);
        QVERIFY2(slotHasXInk(shots, shotBar, index, image, button->geometry()),
                 qPrintable(QStringLiteral("%1 missing x ink in slot").arg(fileName)));
        const int current = shotBar->currentIndex();
        auto *currentButton = tabButtonAt(shotBar, current);
        QVERIFY2(currentButton != nullptr,
                 qPrintable(QStringLiteral("%1 current tabButton missing").arg(fileName)));
        QVERIFY2(slotHasXInk(shots, shotBar, current, image, currentButton->geometry()),
                 qPrintable(QStringLiteral("%1 missing x ink in current tab slot index %2")
                                .arg(fileName)
                                .arg(current)));
    };

    Theme::apply(Qt::ColorScheme::Light);
    QCoreApplication::processEvents();
    QTest::mouseMove(&shots, QPoint(400, 300));
    QCoreApplication::processEvents();
    QCOMPARE(activeButton->markerState(), QStringLiteral("x"));
    grabAndCheck(QStringLiteral("tst_shell_tab_active_light.png"), 0);

    QTest::mouseClick(shotNew, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(shotBar->count(), 2);
    QCOMPARE(shotBar->currentIndex(), 1);
    auto *hoverButton = tabButtonAt(shotBar, 0);
    QVERIFY(hoverButton != nullptr);
    QTest::mouseMove(hoverButton, QPoint(8, 8));
    QCoreApplication::processEvents();
    QCOMPARE(hoverButton->markerState(), QStringLiteral("x-on-mid"));
    grabAndCheck(QStringLiteral("tst_shell_tab_hover_light.png"), 0);

    Theme::apply(Qt::ColorScheme::Dark);
    QCoreApplication::processEvents();
    QTest::mouseClick(shotBar, Qt::LeftButton, Qt::NoModifier, shotBar->tabRect(0).center());
    QCoreApplication::processEvents();
    QCOMPARE(shotBar->currentIndex(), 0);
    QTest::mouseMove(&shots, QPoint(400, 300));
    QCoreApplication::processEvents();
    QCOMPARE(tabButtonAt(shotBar, 0)->markerState(), QStringLiteral("x"));
    grabAndCheck(QStringLiteral("tst_shell_tab_active_dark.png"), 0);

    QTest::mouseClick(shotBar, Qt::LeftButton, Qt::NoModifier, shotBar->tabRect(1).center());
    QCoreApplication::processEvents();
    QCOMPARE(shotBar->currentIndex(), 1);
    QTest::mouseMove(tabButtonAt(shotBar, 0), QPoint(8, 8));
    QCoreApplication::processEvents();
    QCOMPARE(tabButtonAt(shotBar, 0)->markerState(), QStringLiteral("x-on-mid"));
    grabAndCheck(QStringLiteral("tst_shell_tab_hover_dark.png"), 0);

    Theme::apply(Qt::ColorScheme::Light);
    QTest::mouseMove(&shots, QPoint(400, 300));
    QCoreApplication::processEvents();
}

void ShellTest::section1013HidpiTabLayout()
{
    qreal dpr = 1.0;
    if (QScreen *screen = QGuiApplication::primaryScreen()) {
        dpr = screen->devicePixelRatio();
    }
    if (dpr < 1.5) {
        if (!qEnvironmentVariable("QT_SCALE_FACTOR").isEmpty()) {
            QFAIL("section1013HidpiTabLayout cannot skip: devicePixelRatio is below 1.5 "
                  "with QT_SCALE_FACTOR set");
        }
        QSKIP("devicePixelRatio >= 1.5 required to prove §10.13 tab layout at HiDPI");
    }

    Theme::apply(Qt::ColorScheme::Light);
    MainWindow window;
    window.resize(800, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
    qInfo().noquote() << "section1013HidpiTabLayout dpr" << dpr;
    assertSection1013Window(window);
}

void ShellTest::section1014TitleRowGap()
{
    Theme::apply(Qt::ColorScheme::Light);
    MainWindow window;
    window.resize(800, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    assertFloatingGeometry(window);
    expandSidebar(window);
    assertFloatingGeometry(window);
    collapseSidebar(window);
    assertFloatingGeometry(window);

    window.showMaximized();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
    QCoreApplication::processEvents();
    QVERIFY(window.isMaximized());
    assertFloatingGeometry(window);
    expandSidebar(window);
    assertFloatingGeometry(window);
    collapseSidebar(window);
    assertFloatingGeometry(window);
    window.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
    QCoreApplication::processEvents();

    window.showFullScreen();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
    QCoreApplication::processEvents();
    QVERIFY(window.isFullScreen());
    assertFloatingGeometry(window);
    expandSidebar(window);
    assertFloatingGeometry(window);
    collapseSidebar(window);
    assertFloatingGeometry(window);
    window.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
    QCoreApplication::processEvents();
    assertFloatingGeometry(window);

    Theme::apply(Qt::ColorScheme::Light);
    QTest::mouseMove(&window, QPoint(400, 300));
    QCoreApplication::processEvents();
}

QTEST_MAIN(ShellTest)
#include "tst_shell.moc"
